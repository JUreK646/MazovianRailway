// ============================================================================
//  SWIAT - tekstury proceduralne (tluczen, trawa, beton, blacha, dachowka, drzewa...), atlas czcionki
//  (Noto Sans Bold przez stb_truetype z ImGui) i materialy.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace world::detail {

namespace {

struct Img {
    int w, h;
    std::vector<float> c;  // RGBA float 0..1 (sRGB)
    Img(int W_, int H_) : w(W_), h(H_), c(size_t(W_) * H_ * 4, 0.f) {}
    float* px(int x, int y) {
        x = ((x % w) + w) % w;
        y = ((y % h) + h) % h;
        return &c[(size_t(y) * w + x) * 4];
    }
    void set(int x, int y, glm::vec4 v) {
        float* p = px(x, y);
        p[0] = v.r; p[1] = v.g; p[2] = v.b; p[3] = v.a;
    }
    glm::vec4 get(int x, int y) {
        float* p = px(x, y);
        return {p[0], p[1], p[2], p[3]};
    }
    gfx::ImageData toImage(const std::string& name) const {
        gfx::ImageData d;
        d.width = w;
        d.height = h;
        d.debugName = name;
        d.pixels.resize(size_t(w) * h * 4);
        for (size_t i = 0; i < c.size(); ++i) d.pixels[i] = uint8_t(std::clamp(c[i], 0.f, 1.f) * 255.f + 0.5f);
        return d;
    }
};

// Szum kafelkowy (okres P komorek).
float tnoise(float x, float y, int P, int seed) {
    float fx = std::floor(x), fy = std::floor(y);
    int ix = int(fx), iy = int(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    auto H = [&](int a, int b) { return hashF(((a % P) + P) % P, ((b % P) + P) % P, seed); };
    return lerpf(lerpf(H(ix, iy), H(ix + 1, iy), tx), lerpf(H(ix, iy + 1), H(ix + 1, iy + 1), tx), ty);
}
float tfbm(float u, float v, int P, int oct, int seed) {
    float s = 0, a = 0.5f, n = 0;
    for (int i = 0; i < oct; ++i) {
        s += a * tnoise(u * float(P << i), v * float(P << i), P << i, seed + i * 7);
        n += a;
        a *= 0.5f;
    }
    return s / n;
}

// Voronoi kafelkowy: zwraca F1, F2 i id komorki.
void voronoi(float u, float v, int cells, int seed, float& f1, float& f2, uint32_t& id) {
    float x = u * cells, y = v * cells;
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    f1 = f2 = 1e9f;
    id = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ix + dx, cy = iy + dy;
            int wx = ((cx % cells) + cells) % cells, wy = ((cy % cells) + cells) % cells;
            float px = float(cx) + 0.15f + 0.7f * hashF(wx, wy, seed);
            float py = float(cy) + 0.15f + 0.7f * hashF(wx, wy, seed + 1);
            float d = std::sqrt((px - x) * (px - x) + (py - y) * (py - y));
            if (d < f1) {
                f2 = f1;
                f1 = d;
                id = hash3(wx, wy, seed + 2);
            } else if (d < f2) f2 = d;
        }
}

Img normalFromHeight(const Img& hgt, float strength) {
    Img n(hgt.w, hgt.h);
    Img& H = const_cast<Img&>(hgt);
    for (int y = 0; y < hgt.h; ++y)
        for (int x = 0; x < hgt.w; ++x) {
            float dx = (H.px(x + 1, y)[0] - H.px(x - 1, y)[0]) * strength;
            float dy = (H.px(x, y + 1)[0] - H.px(x, y - 1)[0]) * strength;
            glm::vec3 nn = glm::normalize(glm::vec3(-dx, -dy, 1.f));
            n.set(x, y, {nn.x * 0.5f + 0.5f, nn.y * 0.5f + 0.5f, nn.z * 0.5f + 0.5f, 1.f});
        }
    return n;
}

gfx::TextureId upload(gfx::Renderer& r, const Img& im, const std::string& name, bool srgb = true) {
    return r.createTexture(im.toImage(name), srgb, true);
}

// --- liscie / igly na karcie (alfa)
void drawLeafCluster(Img& im, int x0, int y0, int W, int H, int seed, bool needles) {
    Rng rng{uint64_t(seed)};
    // galazki
    int cxm = x0 + W / 2;
    auto splat = [&](float px, float py, float rx, float ry, float ang, glm::vec3 col) {
        float ca = std::cos(ang), sa = std::sin(ang);
        int ext = int(std::max(rx, ry)) + 2;
        for (int yy = int(py) - ext; yy <= int(py) + ext; ++yy)
            for (int xx = int(px) - ext; xx <= int(px) + ext; ++xx) {
                if (xx < x0 || xx >= x0 + W || yy < y0 || yy >= y0 + H) continue;
                float dx = float(xx) - px, dy = float(yy) - py;
                float lx = (dx * ca + dy * sa) / rx, ly = (-dx * sa + dy * ca) / ry;
                float d = lx * lx + ly * ly;
                if (d < 1.f) {
                    float shade = 0.75f + 0.25f * (1.f - d) + 0.15f * lx;
                    im.set(xx, yy, {col.r * shade, col.g * shade, col.b * shade, 1.f});
                }
            }
    };
    // pedy
    for (int b = 0; b < 7; ++b) {
        float ang = -kPi / 2 + rng.range(-1.1f, 1.1f);
        float len = rng.range(0.3f, 0.48f) * float(H);
        float bx = float(cxm) + rng.range(-0.1f, 0.1f) * W, by = float(y0 + H) - 4.f;
        for (float t = 0; t < len; t += 1.f) {
            int xx = int(bx + std::cos(ang) * t), yy = int(by + std::sin(ang) * t);
            for (int k = -1; k <= 1; ++k)
                if (xx + k >= x0 && xx + k < x0 + W && yy >= y0 && yy < y0 + H)
                    im.set(xx + k, yy, {0.25f, 0.18f, 0.1f, 1.f});
        }
    }
    // pelne (alfa = 1) wnetrze kepy o postrzepionym brzegu - mipmapy nie "zjadaja" korony z odleglosci
    for (int yy = y0; yy < y0 + H; ++yy)
        for (int xx = x0; xx < x0 + W; ++xx) {
            float dx = (float(xx - x0) / W - 0.5f) / 0.46f, dy = (float(yy - y0) / H - 0.48f) / 0.44f;
            float ang = std::atan2(dy, dx);
            float rim = 0.78f + 0.12f * std::sin(ang * 7.f + float(seed)) + 0.08f * std::sin(ang * 13.f + 2.f * float(seed));
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < rim) {
                float sh = 0.55f + 0.25f * (1.f - d) - 0.15f * dy;
                glm::vec3 c = needles ? glm::vec3(0.10f, 0.17f, 0.07f) : glm::vec3(0.12f, 0.22f, 0.06f);
                im.set(xx, yy, {c.r * sh, c.g * sh, c.b * sh, 1.f});
            }
        }
    int count = needles ? 3200 : 1300;
    for (int i = 0; i < count; ++i) {
        // rozklad w elipsie
        float a = rng.range(0, kTwoPi), rr = std::sqrt(rng.f());
        float px = float(x0) + W * (0.5f + 0.46f * rr * std::cos(a));
        float py = float(y0) + H * (0.5f + 0.44f * rr * std::sin(a)) - 0.02f * H;
        float g = rng.range(0.f, 1.f);
        glm::vec3 col;
        if (needles) col = glm::mix(glm::vec3(0.13f, 0.22f, 0.09f), glm::vec3(0.26f, 0.36f, 0.14f), g);
        else col = glm::mix(glm::vec3(0.16f, 0.30f, 0.08f), glm::vec3(0.42f, 0.55f, 0.18f), g * g);
        float edge = rr;  // brzeg jasniejszy (swiatlo)
        col *= 0.8f + 0.35f * (1.f - edge) * 0.5f + 0.2f * (py < y0 + H * 0.5f ? 1.f : 0.f);
        if (needles) splat(px, py, rng.range(5.f, 9.f), 1.0f, rng.range(0, kPi), col);
        else splat(px, py, rng.range(4.5f, 7.5f), rng.range(2.4f, 3.6f), rng.range(0, kPi), col);
    }
}

void drawBark(Img& im, int x0, int y0, int W, int H, int type) {
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float u = float(x) / W, v = float(y) / H;
            float n = tfbm(u, v * 0.25f, 8, 4, 11 + type);
            float streak = tnoise(u * 24.f, v * 3.f, 24, 3 + type);
            glm::vec3 c;
            if (type == 0) {  // sosna: gora pomaranczowa, dol szaro-brazowa
                glm::vec3 lo(0.30f, 0.22f, 0.17f), hi(0.62f, 0.36f, 0.20f);
                c = glm::mix(lo, hi, sat(1.f - v * 1.4f + 0.3f)) * (0.65f + 0.6f * n) * (0.8f + 0.3f * streak);
            } else if (type == 1) {  // brzoza
                float mark = tnoise(u * 6.f, v * 40.f, 6, 9) > 0.72f ? 1.f : 0.f;
                c = glm::mix(glm::vec3(0.86f, 0.85f, 0.80f), glm::vec3(0.12f, 0.11f, 0.10f), mark) * (0.85f + 0.2f * n);
            } else {  // dab/olcha
                c = glm::vec3(0.30f, 0.26f, 0.21f) * (0.6f + 0.6f * n) * (0.75f + 0.4f * streak);
            }
            im.set(x0 + x, y0 + y, {c.r, c.g, c.b, 1.f});
        }
}

void drawFarSprite(Img& im, int x0, int y0, int W, int H, bool conifer, int seed) {
    Rng rng{uint64_t(seed)};
    // pien
    for (int y = int(H * 0.55f); y < H; ++y)
        for (int x = W / 2 - 3; x <= W / 2 + 3; ++x) im.set(x0 + x, y0 + y, {0.28f, 0.2f, 0.14f, 1.f});
    int blobs = conifer ? 90 : 120;
    for (int i = 0; i < blobs; ++i) {
        float t = rng.f();
        float cx, cy, r;
        if (conifer) {  // sosna: korona w gornej czesci, nieregularna
            cy = H * (0.06f + 0.42f * t);
            float wv = 0.38f * (0.5f + 0.5f * std::sin(t * 3.1f));
            cx = W * (0.5f + rng.range(-wv, wv));
            r = W * rng.range(0.07f, 0.13f);
        } else {
            float a = rng.range(0, kTwoPi), rr = std::sqrt(rng.f());
            cx = W * (0.5f + 0.38f * rr * std::cos(a));
            cy = H * (0.36f + 0.30f * rr * std::sin(a));
            r = W * rng.range(0.07f, 0.14f);
        }
        float g = rng.f();
        glm::vec3 col = conifer ? glm::mix(glm::vec3(0.12f, 0.2f, 0.09f), glm::vec3(0.22f, 0.32f, 0.13f), g)
                                : glm::mix(glm::vec3(0.16f, 0.28f, 0.08f), glm::vec3(0.34f, 0.46f, 0.15f), g);
        for (int y = int(cy - r); y <= int(cy + r); ++y)
            for (int x = int(cx - r); x <= int(cx + r); ++x) {
                if (x < 0 || x >= W || y < 0 || y >= H) continue;
                float d = std::hypot(float(x) - cx, float(y) - cy) / r;
                if (d < 1.f) {
                    float sh = 0.75f + 0.3f * (1.f - d) - 0.25f * float(y) / H + 0.1f * (cx - x) / r;
                    im.set(x0 + x, y0 + y, {col.r * sh, col.g * sh, col.b * sh, 1.f});
                }
            }
    }
}

}  // namespace

void buildTextures(WorldData& W, gfx::Renderer& r, const std::string& assetsDir) {
    Textures& T = W.tex;
    // ---- trawa / detal terenu (kafelek 4 m, srednio ~0.85 - mnozony przez kolor wierzcholka)
    {
        Img im(512, 512);
        for (int y = 0; y < 512; ++y)
            for (int x = 0; x < 512; ++x) {
                float u = x / 512.f, v = y / 512.f;
                float n1 = tfbm(u, v, 8, 5, 1), n2 = tnoise(u * 128, v * 128, 128, 2), n3 = tnoise(u * 64, v * 16, 64, 3);
                float l = 0.62f + 0.45f * n1 + 0.18f * n2 + 0.08f * n3;
                float yel = tfbm(u, v, 4, 3, 5);
                glm::vec3 c = glm::vec3(l) * glm::mix(glm::vec3(0.95f, 1.0f, 0.9f), glm::vec3(1.08f, 1.0f, 0.82f), yel);
                im.set(x, y, {c.r, c.g, c.b, 1.f});
            }
        T.grass = upload(r, im, "world_grass");
    }
    // ---- tluczen (kafelek 1 m), + mapa normalnych
    {
        Img im(512, 512), hg(512, 512);
        for (int y = 0; y < 512; ++y)
            for (int x = 0; x < 512; ++x) {
                float u = x / 512.f, v = y / 512.f, f1, f2;
                uint32_t id;
                voronoi(u, v, 22, 7, f1, f2, id);
                float edge = f2 - f1;
                float h = sat(edge * 3.2f);
                h = std::sqrt(h);
                float tone = float(id & 255) / 255.f;
                float tone2 = float((id >> 8) & 255) / 255.f;
                glm::vec3 c = glm::mix(glm::vec3(0.36f, 0.35f, 0.34f), glm::vec3(0.66f, 0.64f, 0.60f), tone);
                if (tone2 > 0.8f) c *= glm::vec3(0.75f, 0.68f, 0.60f);  // rdzawe/brazowe kamienie
                float grain = tnoise(u * 256, v * 256, 256, 9);
                c *= (0.55f + 0.5f * h) * (0.85f + 0.3f * grain);
                if (edge < 0.05f) c *= 0.35f;
                im.set(x, y, {c.r, c.g, c.b, 1.f});
                hg.set(x, y, {h + 0.05f * grain, 0, 0, 1});
            }
        T.ballast = upload(r, im, "world_ballast");
        T.ballastN = upload(r, normalFromHeight(hg, 6.f), "world_ballast_n", false);
    }
    // ---- beton (kafelek 1 m)
    {
        Img im(256, 256);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                float u = x / 256.f, v = y / 256.f;
                float n = tfbm(u, v, 4, 5, 21), g = tnoise(u * 128, v * 128, 128, 22);
                float l = 0.78f + 0.22f * n + 0.08f * g;
                if (tnoise(u * 64, v * 64, 64, 23) > 0.93f) l *= 0.7f;  // pory
                im.set(x, y, {l, l * 0.99f, l * 0.96f, 1.f});
            }
        T.concrete = upload(r, im, "world_concrete");
    }
    // ---- plyty peronowe (kafelek 2 m: plyty 0.5 x 0.5)
    {
        Img im(512, 512);
        for (int y = 0; y < 512; ++y)
            for (int x = 0; x < 512; ++x) {
                float u = x / 512.f, v = y / 512.f;
                int cx = x / 128, cy = y / 128;
                int gx = x % 128, gy = y % 128;
                float tone = 0.9f + 0.12f * hashF(cx, cy, 31);
                float n = tfbm(u, v, 8, 4, 32);
                float l = tone * (0.8f + 0.25f * n);
                if (gx < 3 || gy < 3) l *= 0.45f;
                im.set(x, y, {l * 0.98f, l * 0.97f, l * 0.94f, 1.f});
            }
        T.paving = upload(r, im, "world_paving");
    }
    // ---- blacha trapezowa (kafelek 1 m, 5 fal)
    {
        Img im(256, 256), hg(256, 256);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                float u = x / 256.f, v = y / 256.f;
                float ph = std::fmod(u * 5.f, 1.f);
                float h = ph < 0.35f ? 1.f : (ph < 0.5f ? 1.f - (ph - 0.35f) / 0.15f : (ph < 0.85f ? 0.f : (ph - 0.85f) / 0.15f));
                float n = tfbm(u, v, 4, 3, 41);
                float l = 0.86f + 0.08f * n - 0.06f * (1.f - h);
                float dirt = sat(v * v * 0.5f) * tfbm(u, v, 8, 3, 42) * 0.3f;  // zacieki od dolu
                l -= dirt;
                im.set(x, y, {l, l, l * 1.01f, 1.f});
                hg.set(x, y, {h, 0, 0, 1});
            }
        T.cladding = upload(r, im, "world_cladding");
        T.claddingN = upload(r, normalFromHeight(hg, 3.f), "world_cladding_n", false);
    }
    // ---- dachowka ceramiczna (kafelek 1 m)
    {
        Img im(256, 256);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                int row = y / 32;
                int off = (row & 1) * 16;
                int col = (x + off) / 32;
                float gy = float(y % 32) / 32.f, gx = float((x + off) % 32) / 32.f;
                float tone = 0.85f + 0.2f * hashF(col, row, 51);
                float sh = 0.6f + 0.4f * gy;  // cien zakladki
                float round = 1.f - 0.4f * std::pow(std::abs(gx - 0.5f) * 2.f, 3.f);
                glm::vec3 c = glm::vec3(0.62f, 0.27f, 0.17f) * tone * sh * round;
                if (gx < 0.04f) c *= 0.5f;
                im.set(x, y, {c.r, c.g, c.b, 1.f});
            }
        T.roof = upload(r, im, "world_rooftile");
    }
    // ---- okno (rama + 2x2 szyby)
    {
        Img im(128, 128);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                bool frame = x < 8 || x > 119 || y < 8 || y > 119 || std::abs(x - 64) < 4 || std::abs(y - 56) < 3;
                glm::vec3 c;
                if (frame) c = glm::vec3(0.92f);
                else {
                    float g = float(y) / 128.f;
                    c = glm::mix(glm::vec3(0.42f, 0.5f, 0.58f), glm::vec3(0.12f, 0.15f, 0.18f), g);
                    if ((x + y) % 60 < 6) c += glm::vec3(0.12f);
                }
                im.set(x, y, {c.r, c.g, c.b, 1.f});
            }
        T.window = upload(r, im, "world_window");
    }
    // ---- drzewa (atlas 1024)
    {
        Img im(1024, 1024);
        drawLeafCluster(im, 0, 0, 512, 512, 3, false);     // lisciaste
        drawLeafCluster(im, 512, 0, 512, 512, 5, true);    // sosna
        drawBark(im, 0, 512, 128, 512, 0);                  // kora sosny
        drawBark(im, 128, 512, 128, 512, 1);                // brzoza
        drawBark(im, 256, 512, 128, 512, 2);                // dab
        drawLeafCluster(im, 384, 512, 256, 512, 8, true);   // swierk (galaz)
        drawFarSprite(im, 640, 512, 192, 512, false, 9);    // daleki lisciasty
        drawFarSprite(im, 832, 512, 192, 512, true, 10);    // daleki iglasty
        // krawedzie kart przezroczyste (mipmapy) - kolor wypelnienia = sredni zielony
        for (auto& v : im.c) (void)v;
        for (int y = 0; y < 1024; ++y)
            for (int x = 0; x < 1024; ++x) {
                float* p = im.px(x, y);
                if (p[3] < 0.5f) {
                    p[0] = 0.18f; p[1] = 0.26f; p[2] = 0.1f; p[3] = 0.f;
                }
            }
        T.tree = upload(r, im, "world_trees");
    }
    // ---- siatka ogrodzenia (panel zgrzewany, kafelek 1 m)
    {
        Img im(128, 128);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                bool w = (x % 26) < 3 || (y % 64) < 3;
                im.set(x, y, w ? glm::vec4(0.9f, 0.9f, 0.9f, 1.f) : glm::vec4(0.5f, 0.5f, 0.5f, 0.f));
            }
        T.fence = upload(r, im, "world_fence");
    }
    // ---- poswiata (radialna)
    {
        Img im(64, 64);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float d = std::hypot(x - 31.5f, y - 31.5f) / 31.5f;
                float a = sat(1.f - d);
                a = a * a * (0.4f + 0.6f * a * a);
                im.set(x, y, {1, 1, 1, a});
            }
        T.glow = upload(r, im, "world_glow");
    }
    // ---- asfalt, zwir, tynk, drewno, sloma
    {
        Img a(256, 256), g(256, 256), p(256, 256), w(256, 256), s(256, 256);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                float u = x / 256.f, v = y / 256.f;
                float n = tfbm(u, v, 8, 4, 61), sp = tnoise(u * 256, v * 256, 256, 62);
                float la = 0.32f + 0.1f * n + (sp > 0.85f ? 0.15f : 0.f);
                a.set(x, y, {la, la, la * 1.02f, 1});
                float lg = 0.55f + 0.2f * n + 0.25f * (sp - 0.5f);
                g.set(x, y, {lg * 1.0f, lg * 0.95f, lg * 0.85f, 1});
                float lp = 0.88f + 0.08f * tfbm(u, v, 16, 3, 63) + 0.04f * sp;
                p.set(x, y, {lp, lp, lp, 1});
                int plank = x / 32;
                float lw = (0.5f + 0.2f * hashF(plank, 0, 64)) * (0.8f + 0.3f * tnoise(u * 8, v * 64, 8, 65));
                if (x % 32 < 2) lw *= 0.4f;
                w.set(x, y, {lw * 0.85f, lw * 0.72f, lw * 0.55f, 1});
                float ls = 0.75f + 0.25f * tnoise(u * 64, v * 8, 64, 66);
                s.set(x, y, {ls * 0.92f, ls * 0.8f, ls * 0.48f, 1});
            }
        T.asphalt = upload(r, a, "world_asphalt");
        T.gravel = upload(r, g, "world_gravel");
        T.plaster = upload(r, p, "world_plaster");
        T.wood = upload(r, w, "world_wood");
        T.straw = upload(r, s, "world_straw");
    }

    // ---- czcionka (atlas)
    {
        std::string path = assetsDir + "/fonts/NotoSans-Bold.ttf";
        std::ifstream f(path, std::ios::binary);
        std::vector<unsigned char> ttf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Font& F = W.font;
        if (ttf.empty()) {
            LOGW("Swiat: brak czcionki %s - napisy wylaczone", path.c_str());
        } else {
            const int AW = 1024, AH = 1024;
            std::vector<unsigned char> bmp(size_t(AW) * AH, 0);
            stbtt_pack_context pc;
            stbtt_PackBegin(&pc, bmp.data(), AW, AH, 0, 2, nullptr);
            stbtt_PackSetOversampling(&pc, 2, 2);
            std::vector<int> cps;
            for (int c = 32; c < 127; ++c) cps.push_back(c);
            for (int c : {0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141, 0x142, 0x143, 0x144, 0xD3, 0xF3, 0x15A,
                          0x15B, 0x179, 0x17A, 0x17B, 0x17C, 0xB7, 0x2013, 0xB0})
                cps.push_back(c);
            std::vector<stbtt_packedchar> pcs(cps.size());
            stbtt_pack_range rg{};
            rg.font_size = 64.f;
            rg.array_of_unicode_codepoints = cps.data();
            rg.num_chars = int(cps.size());
            rg.chardata_for_range = pcs.data();
            stbtt_PackFontRanges(&pc, ttf.data(), 0, &rg, 1);
            stbtt_PackEnd(&pc);
            stbtt_fontinfo info;
            stbtt_InitFont(&info, ttf.data(), 0);
            float sc = stbtt_ScaleForPixelHeight(&info, 64.f);
            int x0, y0, x1, y1;
            stbtt_GetCodepointBox(&info, 'H', &x0, &y0, &x1, &y1);
            F.ascent = float(y1) * sc;
            F.pixelHeight = 64.f;
            for (size_t i = 0; i < cps.size(); ++i) {
                const stbtt_packedchar& p = pcs[i];
                Glyph g;
                g.x0 = p.xoff;
                g.y0 = p.yoff;
                g.x1 = p.xoff2;
                g.y1 = p.yoff2;
                g.u0 = p.x0 / float(AW);
                g.v0 = p.y0 / float(AH);
                g.u1 = p.x1 / float(AW);
                g.v1 = p.y1 / float(AH);
                g.advance = p.xadvance;
                F.glyphs[uint32_t(cps[i])] = g;
            }
            gfx::ImageData img;
            img.width = AW;
            img.height = AH;
            img.debugName = "world_font";
            img.pixels.resize(size_t(AW) * AH * 4);
            for (size_t i = 0; i < bmp.size(); ++i) {
                img.pixels[i * 4 + 0] = 255;
                img.pixels[i * 4 + 1] = 255;
                img.pixels[i * 4 + 2] = 255;
                img.pixels[i * 4 + 3] = bmp[i];
            }
            F.tex = r.createTexture(img, true, true);
            F.ok = true;
        }
    }
}

void buildMaterials(WorldData& W, gfx::Renderer& r) {
    Materials& M = W.mat;
    const Textures& T = W.tex;
    auto mk = [&](const char* name, glm::vec3 col, float metal, float rough, gfx::TextureId tex = gfx::kInvalid,
                  gfx::Shading sh = gfx::Shading::Standard) {
        gfx::MaterialDesc d;
        d.name = name;
        d.baseColor = glm::vec4(col, 1.f);
        d.metallic = metal;
        d.roughness = rough;
        d.baseColorTex = tex;
        d.shading = sh;
        return d;
    };
    {
        // Teren (Shading::Terrain, G1): params[0] = trawa sRGB + skala makro, [1] = ziemia + prog nachylenia,
        // [2] = zwir + gestosc detalu, [3] = (normalne detalu, zmiennosc trawy, suche laty, wilgoc).
        // uv1.x = waga zwiru (pobocze toru), uv1.y = waga ziemi. Kolor wierzcholka tylko dla renderera startowego.
        struct TP { const char* n; glm::vec3 g, d; float var, dry, wet, slope; };
        const TP tp[kSurfCount] = {
            {"Swiat_Teren_Pobocze", {0.40f, 0.47f, 0.24f}, {0.45f, 0.38f, 0.28f}, 0.5f, 0.45f, 0.f, 0.22f},
            {"Swiat_Teren_Laka", {0.36f, 0.48f, 0.20f}, {0.42f, 0.35f, 0.26f}, 0.55f, 0.3f, 0.f, 0.22f},
            {"Swiat_Teren_LakaWilgotna", {0.30f, 0.45f, 0.20f}, {0.32f, 0.27f, 0.2f}, 0.5f, 0.08f, 0.3f, 0.22f},
            {"Swiat_Teren_Pszenica", {0.76f, 0.66f, 0.42f}, {0.50f, 0.42f, 0.30f}, 0.2f, 0.02f, 0.f, 0.3f},
            {"Swiat_Teren_Jeczmien", {0.82f, 0.75f, 0.52f}, {0.52f, 0.44f, 0.32f}, 0.18f, 0.02f, 0.f, 0.3f},
            {"Swiat_Teren_Podorywka", {0.40f, 0.32f, 0.24f}, {0.36f, 0.28f, 0.20f}, 0.25f, 0.02f, 0.f, 0.3f},
            {"Swiat_Teren_Kukurydza", {0.22f, 0.33f, 0.12f}, {0.36f, 0.29f, 0.21f}, 0.3f, 0.05f, 0.f, 0.3f},
            {"Swiat_Teren_Ziemniaki", {0.30f, 0.40f, 0.17f}, {0.40f, 0.32f, 0.23f}, 0.45f, 0.1f, 0.f, 0.3f},
            {"Swiat_Teren_Odlog", {0.50f, 0.52f, 0.28f}, {0.45f, 0.38f, 0.28f}, 0.55f, 0.6f, 0.f, 0.3f},
            {"Swiat_Teren_Buraki", {0.20f, 0.38f, 0.12f}, {0.38f, 0.30f, 0.22f}, 0.3f, 0.02f, 0.f, 0.3f},
            {"Swiat_Teren_Talerzowane", {0.58f, 0.50f, 0.35f}, {0.45f, 0.37f, 0.27f}, 0.35f, 0.02f, 0.f, 0.3f},
            {"Swiat_Teren_Las", {0.25f, 0.28f, 0.14f}, {0.30f, 0.24f, 0.17f}, 0.6f, 0.5f, 0.f, 0.22f},
            {"Swiat_Teren_PlacZakladu", {0.50f, 0.50f, 0.48f}, {0.46f, 0.45f, 0.43f}, 0.12f, 0.01f, 0.f, 0.9f},
        };
        for (int i = 0; i < kSurfCount; ++i) {
            auto d = mk(tp[i].n, {1, 1, 1}, 0.f, 0.95f, T.grass, gfx::Shading::Terrain);
            d.params[0] = glm::vec4(tp[i].g, 0.012f);
            d.params[1] = glm::vec4(tp[i].d, tp[i].slope);
            d.params[2] = glm::vec4(0.55f, 0.53f, 0.50f, 1.f);
            d.params[3] = glm::vec4(0.6f, tp[i].var, tp[i].dry, tp[i].wet);
            M.surf[i] = r.createMaterial(d);
        }
        M.terrain = M.surf[kSurfVerge];
        auto d = mk("Swiat_Teren_Horyzont", {1, 1, 1}, 0.f, 0.95f, T.grass, gfx::Shading::Terrain);
        d.params[0] = glm::vec4(0.46f, 0.50f, 0.28f, 0.004f);
        d.params[3] = glm::vec4(0.3f, 0.6f, 0.45f, 0.f);
        M.terrainFar = r.createMaterial(d);
    }
    {
        // Tluczen (Shading::Ballast, G1): params[0] = kolor sRGB + rozmiar kamienia [m],
        // params[1] = (udzial rdzawych, wypuklosc, jasnosc szczelin, zabrudzenie).
        auto d = mk("Swiat_Tluczen", {1, 1, 1}, 0.f, 0.9f, T.ballast, gfx::Shading::Ballast);
        d.normalTex = T.ballastN;
        d.params[0] = glm::vec4(0.50f, 0.49f, 0.47f, 0.045f);
        d.params[1] = glm::vec4(0.15f, 1.f, 0.35f, 0.12f);
        M.ballast = r.createMaterial(d);
    }
    M.railHead = r.createMaterial(mk("Swiat_SzynaGlowka", {0.66f, 0.65f, 0.63f}, 1.f, 0.22f));
    M.railBody = r.createMaterial(mk("Swiat_SzynaRdza", {0.42f, 0.30f, 0.22f}, 0.35f, 0.78f));
    M.sleeper = r.createMaterial(mk("Swiat_Podklad", {0.68f, 0.67f, 0.64f}, 0.f, 0.86f, T.concrete));
    M.fastening = r.createMaterial(mk("Swiat_Przytwierdzenie", {0.24f, 0.23f, 0.22f}, 0.7f, 0.55f));
    M.pad = r.createMaterial(mk("Swiat_Przekladka", {0.08f, 0.08f, 0.08f}, 0.f, 0.7f));
    M.steel = r.createMaterial(mk("Swiat_StalOcynk", {0.62f, 0.63f, 0.64f}, 0.85f, 0.48f));
    M.steelDark = r.createMaterial(mk("Swiat_StalCiemna", {0.30f, 0.31f, 0.32f}, 0.6f, 0.55f));
    M.copper = r.createMaterial(mk("Swiat_PrzewodJezdny", {0.55f, 0.40f, 0.30f}, 1.f, 0.42f));
    M.bronze = r.createMaterial(mk("Swiat_LinaNosna", {0.45f, 0.40f, 0.33f}, 1.f, 0.5f));
    M.insulator = r.createMaterial(mk("Swiat_Izolator", {0.42f, 0.20f, 0.10f}, 0.f, 0.18f));
    M.concrete = r.createMaterial(mk("Swiat_Beton", {0.72f, 0.71f, 0.68f}, 0.f, 0.88f, T.concrete));
    M.concreteDark = r.createMaterial(mk("Swiat_BetonCiemny", {0.52f, 0.51f, 0.49f}, 0.f, 0.9f, T.concrete));
    M.paving = r.createMaterial(mk("Swiat_PlytyPeronu", {0.78f, 0.77f, 0.74f}, 0.f, 0.82f, T.paving));
    M.yellowLine = r.createMaterial(mk("Swiat_LiniaZolta", {0.95f, 0.78f, 0.05f}, 0.f, 0.6f));
    {
        auto d = mk("Swiat_Farba", {1, 1, 1}, 0.15f, 0.5f);
        M.paint = r.createMaterial(d);
    }
    M.signFace = r.createMaterial(mk("Swiat_Tablica", {1, 1, 1}, 0.f, 0.35f));
    {
        auto d = mk("Swiat_Napis", {1, 1, 1}, 0.f, 0.5f, W.font.tex);
        d.alphaMode = gfx::AlphaMode::Blend;  // cienkie litery nie znikaja na dalszych mipmapach
        M.text = r.createMaterial(d);
    }
    M.lampOff = r.createMaterial(mk("Swiat_LampaZgaszona", {0.05f, 0.05f, 0.06f}, 0.f, 0.15f));
    M.lampGlass = r.createMaterial(mk("Swiat_KloszLampy", {0.85f, 0.85f, 0.8f}, 0.f, 0.2f));
    const glm::vec3 lc[5] = {{0.1f, 1.f, 0.45f}, {1.f, 0.55f, 0.05f}, {1.f, 0.06f, 0.04f}, {0.95f, 0.95f, 1.f},
                             {1.f, 0.55f, 0.05f}};
    for (int i = 0; i < 5; ++i) {
        auto d = mk("Swiat_LampaSemafora", lc[i], 0.f, 0.3f, gfx::kInvalid, gfx::Shading::Emissive);
        d.emissive = lc[i];
        d.emissiveStrength = 6.f;
        M.lamp[i] = r.createMaterial(d);
        auto g = mk("Swiat_Poswiata", lc[i], 0.f, 1.f, T.glow, gfx::Shading::Emissive);
        g.emissive = lc[i];
        g.emissiveStrength = 3.f;
        g.emissiveTex = T.glow;
        g.alphaMode = gfx::AlphaMode::Blend;
        g.doubleSided = true;
        M.glow[i] = r.createMaterial(g);
    }
    {
        auto g = mk("Swiat_PoswiataLatarni", {1.f, 0.82f, 0.55f}, 0.f, 1.f, T.glow, gfx::Shading::Emissive);
        g.emissive = {1.f, 0.82f, 0.55f};
        g.emissiveStrength = 2.f;
        g.emissiveTex = T.glow;
        g.alphaMode = gfx::AlphaMode::Blend;
        g.doubleSided = true;
        M.glowWarm = r.createMaterial(g);
        auto e = mk("Swiat_SwiatloBiale", {1, 1, 1}, 0.f, 0.3f, gfx::kInvalid, gfx::Shading::Emissive);
        e.emissive = {1.f, 0.97f, 0.9f};
        e.emissiveStrength = 4.f;
        M.emissiveWhite = r.createMaterial(e);
        e.name = "Swiat_SwiatloCieple";
        e.emissive = {1.f, 0.8f, 0.5f};
        M.emissiveWarm = r.createMaterial(e);
    }
    M.asphalt = r.createMaterial(mk("Swiat_Asfalt", {0.75f, 0.75f, 0.75f}, 0.f, 0.85f, T.asphalt));
    M.gravel = r.createMaterial(mk("Swiat_Zwir", {0.85f, 0.82f, 0.76f}, 0.f, 0.95f, T.gravel));
    {
        auto d = mk("Swiat_Woda", {0.10f, 0.16f, 0.15f}, 0.f, 0.06f);
        M.water = r.createMaterial(d);
    }
    M.wall = r.createMaterial(mk("Swiat_Tynk", {1, 1, 1}, 0.f, 0.9f, T.plaster));
    {
        auto d = mk("Swiat_Blacha", {1, 1, 1}, 0.4f, 0.5f, T.cladding);
        d.normalTex = T.claddingN;
        M.cladding = r.createMaterial(d);
    }
    M.roofTile = r.createMaterial(mk("Swiat_Dachowka", {1, 1, 1}, 0.f, 0.7f, T.roof));
    M.roofMetal = r.createMaterial(mk("Swiat_DachBlacha", {1, 1, 1}, 0.5f, 0.45f, T.cladding));
    M.window = r.createMaterial(mk("Swiat_Okno", {1, 1, 1}, 0.1f, 0.12f, T.window));
    {
        auto d = mk("Swiat_OknoNoc", {1, 1, 1}, 0.f, 0.3f, T.window);
        d.emissive = {1.f, 0.78f, 0.45f};
        d.emissiveStrength = 0.f;
        d.emissiveTex = T.window;
        M.windowLit = r.createMaterial(d);
    }
    M.wood = r.createMaterial(mk("Swiat_Drewno", {1, 1, 1}, 0.f, 0.85f, T.wood));
    {
        auto d = mk("Swiat_Drzewa", {1, 1, 1}, 0.f, 0.8f, T.tree);
        d.alphaMode = gfx::AlphaMode::Mask;
        d.alphaCutoff = 0.5f;
        d.doubleSided = false;  // karty sa zdublowane (normalne sferyczne korony po obu stronach)
        M.tree = r.createMaterial(d);
    }
    M.straw = r.createMaterial(mk("Swiat_Sloma", {1, 1, 1}, 0.f, 0.95f, T.straw));
    {
        auto d = mk("Swiat_Ogrodzenie", {0.25f, 0.30f, 0.27f}, 0.4f, 0.5f, T.fence);
        d.alphaMode = gfx::AlphaMode::Mask;
        d.alphaCutoff = 0.4f;
        d.doubleSided = true;
        M.fence = r.createMaterial(d);
    }
    {
        auto d = mk("Swiat_Szyba", {0.55f, 0.62f, 0.66f}, 0.f, 0.05f, gfx::kInvalid, gfx::Shading::Glass);
        d.baseColor.a = 0.35f;
        M.glass = r.createMaterial(d);
    }
    M.rubber = r.createMaterial(mk("Swiat_Guma", {0.1f, 0.1f, 0.1f}, 0.f, 0.8f));
}

}  // namespace world::detail
