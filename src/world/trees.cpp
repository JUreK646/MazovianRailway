// ============================================================================
//  SWIAT - drzewa: sosna, swierk, brzoza, dab/olcha. LOD0 = pien + galezie + kepy kart z liscmi/iglami
//  (maska alfa, normalne "sferyczne" korony), LOD1/LOD2 = krzyzowe sprite'y. Wszystko instancjonowane:
//  LOD0 w komorkach 100 m (<140 m), LOD1 w komorkach 100 m (140..1000 m), LOD2 w komorkach 400 m (>600 m).
//  Lasy: gestszy pas brzegowy (6.5 m), rzadsze wnetrze (11 m); szpalery przy drogach, olsy nad rzeka,
//  samotne deby na polach, drzewa w ogrodach.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>
#include <thread>

namespace world::detail {

namespace {
enum Species { kPine = 0, kSpruce, kBirch, kOak, kSpeciesN };

struct UvRect { float u0, v0, u1, v1; };
const UvRect kLeaf{0.f, 0.f, 0.5f, 0.5f}, kNeedle{0.5f, 0.f, 1.f, 0.5f}, kSpruceBr{0.375f, 0.5f, 0.625f, 1.f};
const UvRect kBark[3] = {{0.f, 0.5f, 0.125f, 1.f}, {0.125f, 0.5f, 0.25f, 1.f}, {0.25f, 0.5f, 0.375f, 1.f}};
const UvRect kFarLeaf{0.625f, 0.5f, 0.8125f, 1.f}, kFarCon{0.8125f, 0.5f, 1.f, 1.f};

void remapUv(MeshBuilder& mb, size_t from, const UvRect& r, float vRepeat = 1.f) {
    for (size_t i = from; i < mb.v.size(); ++i) {
        glm::vec2 uv = mb.v[i].uv0;
        float v = std::fmod(uv.y * vRepeat, 1.f);
        mb.v[i].uv0 = {r.u0 + std::clamp(uv.x, 0.f, 1.f) * (r.u1 - r.u0), r.v0 + v * (r.v1 - r.v0)};
    }
}

// Karta (dwustronna - dwie kopie z odwrotna kolejnoscia), normalne mieszane ze sferycznymi wzgl. srodka korony.
void card(MeshBuilder& mb, const glm::vec3& c, const glm::vec3& ax, const glm::vec3& ay, float w, float h, const UvRect& r,
          const glm::vec3& crown, const glm::vec4& col) {
    glm::vec3 p[4] = {c - ax * (w * 0.5f) - ay * (h * 0.5f), c + ax * (w * 0.5f) - ay * (h * 0.5f), c + ax * (w * 0.5f) + ay * (h * 0.5f),
                      c - ax * (w * 0.5f) + ay * (h * 0.5f)};
    glm::vec2 uv[4] = {{r.u0, r.v1}, {r.u1, r.v1}, {r.u1, r.v0}, {r.u0, r.v0}};
    glm::vec3 fn = glm::normalize(glm::cross(ax, ay));
    for (int side = 0; side < 2; ++side) {
        uint32_t b = uint32_t(mb.v.size());
        for (int k = 0; k < 4; ++k) {
            glm::vec3 sph = p[k] - crown;
            float l = glm::length(sph);
            sph = l > 1e-4f ? sph / l : glm::vec3(0, 1, 0);
            glm::vec3 n = glm::normalize(sph * 0.75f + (side ? -fn : fn) * 0.25f + glm::vec3(0, 0.15f, 0));
            mb.vert(p[k], n, uv[k], col);
        }
        if (side == 0) mb.quad(b, b + 1, b + 2, b + 3);
        else mb.quad(b, b + 3, b + 2, b + 1);
    }
}

MeshBuilder makeTree(int sp, uint32_t seed) {
    MeshBuilder mb;
    Rng rng(seed);
    glm::vec4 bark(1.f);
    if (sp == kPine) {
        size_t v0 = mb.v.size();
        mb.cylinder(glm::mat4(1.f), 0.24f, 0.07f, 15.5f, 6, bark, false);
        remapUv(mb, v0, kBark[0], 1.f);
        glm::vec3 crown(0, 13.2f, 0);
        for (int b = 0; b < 6; ++b) {
            float a = rng.range(0.f, kTwoPi), hh = rng.range(10.f, 14.5f);
            glm::vec3 s(0, hh, 0), e(std::cos(a) * 2.f, hh + 0.6f, std::sin(a) * 2.f);
            size_t vb = mb.v.size();
            mb.rod(s, e, 0.06f, 4, bark);
            remapUv(mb, vb, kBark[0], 0.2f);
        }
        for (int k = 0; k < 10; ++k) {
            float a = rng.range(0.f, kTwoPi), rr = rng.range(0.4f, 2.2f), hh = rng.range(10.4f, 15.8f);
            glm::vec3 c(std::cos(a) * rr, hh, std::sin(a) * rr);
            float sz = rng.range(3.4f, 4.4f);
            for (int q = 0; q < 3; ++q) {
                float b = a + q * kPi / 3.f;
                glm::vec3 ax(std::cos(b), 0.f, std::sin(b));
                card(mb, c, ax, glm::normalize(glm::vec3(0, 1, 0) + ax * 0.15f), sz, sz * 0.75f, kNeedle, crown, glm::vec4(1.f));
            }
            card(mb, c + glm::vec3(0, 0.3f, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), sz, sz, kNeedle, crown, glm::vec4(1.f));
        }
    } else if (sp == kSpruce) {
        size_t v0 = mb.v.size();
        mb.cylinder(glm::mat4(1.f), 0.26f, 0.05f, 17.5f, 6, bark, false);
        remapUv(mb, v0, kBark[2], 1.f);
        glm::vec3 crown(0, 8.f, 0);
        int tiers = 10;
        for (int t = 0; t < tiers; ++t) {
            float f = float(t) / float(tiers - 1);
            float hh = 1.8f + f * 15.5f, R = 3.3f * (1.f - f) + 0.35f;
            float a0 = rng.range(0.f, kTwoPi);
            int nb = t < tiers - 2 ? 4 : 3;
            for (int k = 0; k < nb; ++k) {
                float a = a0 + k * kTwoPi / nb;
                glm::vec3 dir(std::cos(a), 0.f, std::sin(a));
                glm::vec3 c = glm::vec3(0, hh, 0) + dir * (R * 0.5f) - glm::vec3(0, 0.35f * R / 3.f, 0);
                glm::vec3 ay = glm::normalize(dir + glm::vec3(0, -0.25f, 0));
                glm::vec3 ax = glm::normalize(glm::cross(glm::vec3(0, 1, 0), dir));
                // karta lezaca (galaz), lekko opadajaca
                card(mb, c, ax, ay, 1.8f + R * 0.35f, R, kSpruceBr, crown, glm::vec4(0.85f, 0.9f, 0.85f, 1.f));
            }
            // pionowe karty krzyzowe co drugi poziom - sylwetka stozka z boku
            if (t % 2 == 0) {
                for (int q = 0; q < 2; ++q) {
                    float b = a0 + q * kPi * 0.5f;
                    glm::vec3 ax(std::cos(b), 0.f, std::sin(b));
                    card(mb, glm::vec3(0, hh + 0.4f, 0), ax, glm::vec3(0, 1, 0), 2.f * R + 0.6f, 3.4f, kNeedle, crown,
                         glm::vec4(0.75f, 0.85f, 0.8f, 1.f));
                }
            }
        }
    } else if (sp == kBirch) {
        size_t v0 = mb.v.size();
        glm::mat4 lean = glm::rotate(glm::mat4(1.f), rng.range(-0.06f, 0.06f), glm::vec3(1, 0, 0));
        mb.cylinder(lean, 0.16f, 0.05f, 14.f, 6, bark, false);
        remapUv(mb, v0, kBark[1], 2.f);
        glm::vec3 crown(0, 10.5f, 0);
        for (int k = 0; k < 9; ++k) {
            float a = rng.range(0.f, kTwoPi), rr = rng.range(0.3f, 1.9f), hh = rng.range(6.5f, 14.5f);
            glm::vec3 c(std::cos(a) * rr, hh, std::sin(a) * rr);
            size_t vb = mb.v.size();
            mb.rod(glm::vec3(0, hh - 1.2f, 0), c, 0.04f, 4, bark);
            remapUv(mb, vb, kBark[1], 0.3f);
            float sz = rng.range(2.2f, 3.0f);
            for (int q = 0; q < 3; ++q) {
                float b = a + q * kPi / 3.f;
                glm::vec3 ax(std::cos(b), 0.f, std::sin(b));
                card(mb, c, ax, glm::normalize(glm::vec3(0, 1, 0) + ax * 0.1f), sz, sz * 1.15f, kLeaf, crown, glm::vec4(1.05f, 1.08f, 0.95f, 1.f));
            }
        }
    } else {  // dab / olcha
        size_t v0 = mb.v.size();
        mb.cylinder(glm::mat4(1.f), 0.38f, 0.22f, 6.5f, 7, bark, false);
        remapUv(mb, v0, kBark[2], 1.f);
        glm::vec3 crown(0, 9.2f, 0);
        for (int b = 0; b < 4; ++b) {
            float a = b * kTwoPi / 4.f + rng.range(-0.4f, 0.4f);
            glm::vec3 e(std::cos(a) * 2.6f, rng.range(9.f, 10.5f), std::sin(a) * 2.6f);
            size_t vb = mb.v.size();
            mb.tube({glm::vec3(0, 6.f, 0), glm::vec3(e.x * 0.4f, 7.8f, e.z * 0.4f), e}, 0.16f, 5, bark);
            remapUv(mb, vb, kBark[2], 0.3f);
        }
        for (int k = 0; k < 12; ++k) {
            float a = rng.range(0.f, kTwoPi), rr = std::sqrt(rng.f()), hh = rng.range(-1.f, 1.f);
            glm::vec3 c = crown + glm::vec3(std::cos(a) * rr * 4.f, hh * 2.6f, std::sin(a) * rr * 4.f);
            float sz = rng.range(3.0f, 3.9f);
            for (int q = 0; q < 3; ++q) {
                float b = a + q * kPi / 3.f;
                glm::vec3 ax(std::cos(b), 0.f, std::sin(b));
                card(mb, c, ax, glm::normalize(glm::vec3(0, 1, 0) + ax * 0.2f), sz, sz * 0.85f, kLeaf, crown, glm::vec4(0.92f, 0.95f, 0.9f, 1.f));
            }
            card(mb, c + glm::vec3(0, 0.4f, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), sz, sz, kLeaf, crown, glm::vec4(0.95f));
        }
    }
    return mb;
}

MeshBuilder makeSprite(int sp) {
    MeshBuilder mb;
    float w, h;
    UvRect r;
    glm::vec4 tint(1.f);
    switch (sp) {
        case kPine: w = 6.5f; h = 16.5f; r = kFarCon; break;
        case kSpruce: w = 7.f; h = 18.f; r = kFarCon; tint = glm::vec4(0.7f, 0.78f, 0.75f, 1.f); break;
        case kBirch: w = 5.5f; h = 15.f; r = kFarLeaf; tint = glm::vec4(1.1f, 1.12f, 0.95f, 1.f); break;
        default: w = 9.5f; h = 13.5f; r = kFarLeaf; break;
    }
    for (int q = 0; q < 2; ++q) {
        glm::vec3 ax = q ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        glm::vec3 p[4] = {-ax * (w * 0.5f), ax * (w * 0.5f), ax * (w * 0.5f) + glm::vec3(0, h, 0), -ax * (w * 0.5f) + glm::vec3(0, h, 0)};
        glm::vec2 uv[4] = {{r.u0, r.v1}, {r.u1, r.v1}, {r.u1, r.v0}, {r.u0, r.v0}};
        for (int side = 0; side < 2; ++side) {
            uint32_t b = uint32_t(mb.v.size());
            glm::vec3 fn = glm::cross(ax, glm::vec3(0, 1, 0)) * (side ? -1.f : 1.f);
            for (int k = 0; k < 4; ++k) {
                glm::vec3 n = glm::normalize(glm::vec3(0, 0.55f, 0) + fn * 0.45f + glm::vec3(p[k].x, 0.f, p[k].z) * 0.08f);
                mb.vert(p[k], n, uv[k], tint);
            }
            if (side == 0) mb.quad(b, b + 1, b + 2, b + 3);
            else mb.quad(b, b + 3, b + 2, b + 1);
        }
    }
    return mb;
}
}  // namespace

void buildTrees(WorldData& W, gfx::Renderer& r) {
    // ---- siatki gatunkow
    gfx::MeshId lod0[kSpeciesN], lod1[kSpeciesN];
    gfx::AABB b0[kSpeciesN], b1[kSpeciesN];
    for (int s = 0; s < kSpeciesN; ++s) {
        lod0[s] = W.makeShared(r, makeTree(s, 1000u + uint32_t(s) * 77u), "drzewo_lod0");
        lod1[s] = W.makeShared(r, makeSprite(s), "drzewo_lod1");
        b0[s] = r.meshBounds(lod0[s]);
        b1[s] = r.meshBounds(lod1[s]);
    }
    // ---- siatka lasu (8 m) + odleglosc od skraju
    const float half = W.terrainHalf, cs = 8.f;
    const int N = int(2.f * half / cs) + 1;
    std::vector<float> fm(size_t(N) * N, 0.f);
    {
        int nt = int(std::max(1u, std::min(8u, std::thread::hardware_concurrency())));
        std::vector<std::thread> th;
        for (int t = 0; t < nt; ++t)
            th.emplace_back([&, t]() {
                for (int j = t; j < N; j += nt)
                    for (int i = 0; i < N; ++i) fm[size_t(j) * N + i] = forestMask(W, -half + i * cs, -half + j * cs);
            });
        for (auto& x : th) x.join();
    }
    std::vector<float> edge(size_t(N) * N, 1e9f);
    for (size_t k = 0; k < fm.size(); ++k)
        if (fm[k] < 0.5f) edge[k] = 0.f;
    auto relax = [&](int i, int j, int di, int dj, float c) {
        int a = i + di, b = j + dj;
        if (a < 0 || b < 0 || a >= N || b >= N) return;
        float& e = edge[size_t(j) * N + i];
        e = std::min(e, edge[size_t(b) * N + a] + c);
    };
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            relax(i, j, -1, 0, cs); relax(i, j, 0, -1, cs); relax(i, j, -1, -1, cs * 1.414f); relax(i, j, 1, -1, cs * 1.414f);
        }
    for (int j = N - 1; j >= 0; --j)
        for (int i = N - 1; i >= 0; --i) {
            relax(i, j, 1, 0, cs); relax(i, j, 0, 1, cs); relax(i, j, 1, 1, cs * 1.414f); relax(i, j, -1, 1, cs * 1.414f);
        }
    auto sampleGrid = [&](const std::vector<float>& g, float x, float z) {
        int i = std::clamp(int(std::lround((x + half) / cs)), 0, N - 1), j = std::clamp(int(std::lround((z + half) / cs)), 0, N - 1);
        return g[size_t(j) * N + i];
    };

    Buckets near(100.f), mid(100.f), far(400.f);
    int count = 0;
    std::vector<int> perSp(kSpeciesN, 0);
    auto place = [&](float x, float z, int sp, float scale, Rng& rng) {
        float g = groundHeightAt(W, x, z);
        float sxz = scale * rng.range(0.85f, 1.15f), sy = scale;
        glm::mat4 M = glm::translate(glm::mat4(1.f), {x, g - 0.15f, z});
        M = glm::rotate(M, rng.range(0.f, kTwoPi), glm::vec3(0, 1, 0));
        M = glm::scale(M, {sxz, sy, sxz});
        near.inst(lod0[sp], W.mat.tree, kLodClose, M, b0[sp]);
        glm::mat4 Ms = glm::scale(glm::rotate(glm::translate(glm::mat4(1.f), {x, g - 0.15f, z}), rng.range(0.f, kTwoPi), glm::vec3(0, 1, 0)), {sxz, sy, sxz});
        mid.inst(lod1[sp], W.mat.tree, kLodNear, Ms, b1[sp]);
        far.inst(lod1[sp], W.mat.tree, kLodNear, Ms, b1[sp]);
        ++count;
        ++perSp[size_t(sp)];
        if (count % 7 == 0) W.forestPts.push_back({x, z});
    };
    auto clearOf = [&](float x, float z, float dTrack, float dRoad) {
        if (std::abs(x) > half - 10.f || std::abs(z) > half - 10.f) return false;
        if (nearestTrack(W, x, z, 80.f).d < dTrack) return false;
        if (distToRoad(W, x, z) < dRoad) return false;
        if (inPlant(W, x, z, 8.f)) return false;
        for (const auto& q : W.buildings2d) {
            glm::vec2 c = 0.25f * (q[0] + q[1] + q[2] + q[3]);
            float rad = 0.5f * glm::length(q[0] - q[2]) + 6.f;
            if (glm::length(c - glm::vec2(x, z)) < rad) return false;
        }
        return true;
    };
    // ---- lasy
    {
        Rng rng(99);
        for (int pass = 0; pass < 2; ++pass) {
            float step = pass == 0 ? 6.5f : 11.f;
            for (float z = -half + 5.f; z < half - 5.f; z += step)
                for (float x = -half + 5.f; x < half - 5.f; x += step) {
                    float jx = x + rng.range(-0.4f, 0.4f) * step, jz = z + rng.range(-0.4f, 0.4f) * step;
                    float m = sampleGrid(fm, jx, jz);
                    if (m < 0.5f) continue;
                    float e = sampleGrid(edge, jx, jz);
                    bool edgeBand = e < 26.f;
                    if ((pass == 0) != edgeBand) continue;
                    if (rng.f() > m) continue;
                    if (!clearOf(jx, jz, 34.f, 7.f)) continue;
                    // gatunki wg regionu
                    float reg = fbm(jx / 900.f, jz / 900.f, 2, 515);
                    float u = rng.f();
                    int sp;
                    if (reg > 0.1f) sp = u < 0.72f ? kPine : (u < 0.82f ? kSpruce : (u < 0.94f ? kBirch : kOak));
                    else sp = u < 0.3f ? kPine : (u < 0.42f ? kSpruce : (u < 0.72f ? kBirch : kOak));
                    if (edgeBand && e < 9.f && rng.f() < 0.35f) sp = rng.f() < 0.6f ? kBirch : kOak;  // skraj: liscaste
                    float sc = rng.range(0.78f, 1.15f) * (edgeBand ? 1.f : 1.08f);
                    place(jx, jz, sp, sc, rng);
                }
        }
    }
    int forestTrees = count;
    // ---- szpalery przy drogach
    {
        Rng rng(123);
        for (const auto& rd : W.roads) {
            float acc = 0.f, next = rng.range(8.f, 14.f);
            for (size_t i = 1; i + 1 < rd.pts.size(); ++i) {
                acc += 2.f;
                if (acc < next) continue;
                acc = 0.f;
                next = rng.range(8.f, 16.f);
                glm::vec2 p(rd.pts[i].x, rd.pts[i].z);
                glm::vec2 d = glm::normalize(glm::vec2(rd.pts[i + 1].x - rd.pts[i - 1].x, rd.pts[i + 1].z - rd.pts[i - 1].z));
                glm::vec2 n(-d.y, d.x);
                for (float side : {-1.f, 1.f}) {
                    if (rng.f() < 0.35f) continue;
                    glm::vec2 q = p + n * (side * (rd.width * 0.5f + rng.range(3.5f, 5.5f)));
                    if (!clearOf(q.x, q.y, 40.f, rd.width * 0.5f + 2.5f) || distToRiver(W, q.x, q.y) < W.riverHalfWidth + 3.f) continue;
                    if (sampleGrid(fm, q.x, q.y) > 0.5f) continue;
                    place(q.x, q.y, rng.f() < 0.55f ? kBirch : kOak, rng.range(0.75f, 1.05f), rng);
                }
            }
        }
    }
    // ---- olsy i wierzby nad rzeka
    {
        Rng rng(321);
        const auto& R = W.river;
        for (size_t i = 1; i + 1 < R.size(); i += 2) {
            if (rng.f() > 0.55f) continue;
            glm::vec2 d = glm::normalize(R[i + 1] - R[i - 1]);
            glm::vec2 n(-d.y, d.x);
            float side = rng.f() < 0.5f ? -1.f : 1.f;
            glm::vec2 q = R[i] + n * (side * (W.riverHalfWidth + rng.range(4.f, 12.f)));
            if (!clearOf(q.x, q.y, 32.f, 6.f)) continue;
            place(q.x, q.y, rng.f() < 0.7f ? kOak : kBirch, rng.range(0.7f, 1.0f), rng);
        }
    }
    // ---- samotne drzewa na polach i w ogrodach
    {
        Rng rng(555);
        for (int k = 0; k < 260; ++k) {
            float x = rng.range(-half + 50.f, half - 50.f), z = rng.range(-half + 50.f, half - 50.f);
            if (sampleGrid(fm, x, z) > 0.2f || !clearOf(x, z, 60.f, 8.f) || distToRiver(W, x, z) < 20.f) continue;
            place(x, z, kOak, rng.range(0.9f, 1.3f), rng);
        }
        for (const auto& q : W.buildings2d) {
            glm::vec2 c = 0.25f * (q[0] + q[1] + q[2] + q[3]);
            if (inPlant(W, c.x, c.y, 30.f)) continue;
            for (int k = 0; k < 2; ++k) {
                glm::vec2 p = c + glm::vec2(rng.range(-22.f, 22.f), rng.range(-22.f, 22.f));
                bool ok = true;
                for (const auto& q2 : W.buildings2d) {
                    glm::vec2 c2 = 0.25f * (q2[0] + q2[1] + q2[2] + q2[3]);
                    if (glm::length(c2 - p) < 0.5f * glm::length(q2[0] - q2[2]) + 3.f) ok = false;
                }
                if (!ok || nearestTrack(W, p.x, p.y, 60.f).d < 40.f || distToRoad(W, p.x, p.y) < 5.f) continue;
                place(p.x, p.y, rng.f() < 0.7f ? kOak : kBirch, rng.range(0.45f, 0.7f), rng);
            }
        }
    }
    // zakresy LOD (komorki): LOD0 < 150 m, LOD1 150..1000 m, LOD2 > 600 m
    near.flushInst(r, W, true);
    size_t a = W.drawables.size();
    mid.flushInst(r, W, true);
    size_t b = W.drawables.size();
    far.flushInst(r, W, true);
    for (size_t i = a; i < W.drawables.size(); ++i) {
        Drawable& d = W.drawables[i];
        if (i < b) { d.minD = 150.f; d.maxD = 1000.f; }
        else { d.minD = 600.f; d.maxD = 4200.f; }
    }
    LOGI("Drzewa: %d (las %d, sosna %d, swierk %d, brzoza %d, dab %d)", count, forestTrees, perSp[0], perSp[1], perSp[2], perSp[3]);
}

}  // namespace world::detail
