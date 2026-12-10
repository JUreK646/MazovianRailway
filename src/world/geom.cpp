// ============================================================================
//  SWIAT - narzedzia: szum, budowanie siatek, tekst 3D, kubelki (chunki) do rysowania.
// ============================================================================
#include "world/world_internal.h"

#include <algorithm>

namespace world::detail {

const LodRange kLodRanges[kLodCount] = {
    {0.f, 1e9f},      // kLodAll
    {0.f, 450.f},     // kLodNear
    {0.f, 1400.f},    // kLodMid
    {0.f, 3800.f},    // kLodFar
    {0.f, 150.f},     // kLodClose
    {0.f, 60.f},      // kLodVeryClose
    {450.f, 2600.f},  // kLodRailFar
};

// ---------------------------------------------------------------- szum
static inline float quint(float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); }

float valueNoise(float x, float y, int seed) {
    float fx = std::floor(x), fy = std::floor(y);
    int ix = int(fx), iy = int(fy);
    float tx = quint(x - fx), ty = quint(y - fy);
    float a = hashF(ix, iy, seed), b = hashF(ix + 1, iy, seed);
    float c = hashF(ix, iy + 1, seed), d = hashF(ix + 1, iy + 1, seed);
    return (lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty)) * 2.f - 1.f;
}

float fbm(float x, float y, int octaves, int seed) {
    float sum = 0.f, amp = 0.5f, norm = 0.f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise(x, y, seed + i * 131);
        norm += amp;
        // obrot oktaw - mniej widoczna siatka
        float nx = x * 1.6f - y * 1.2f, ny = x * 1.2f + y * 1.6f;
        x = nx + 17.3f;
        y = ny - 9.1f;
        amp *= 0.5f;
    }
    return sum / norm;
}

// ---------------------------------------------------------------- MeshBuilder
void MeshBuilder::quadP(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                        const glm::vec4& c, glm::vec2 uv0, glm::vec2 uv1) {
    glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
    float l = glm::length(n);
    n = l > 1e-12f ? n / l : glm::vec3(0, 1, 0);
    uint32_t a = vert(p0, n, {uv0.x, uv0.y}, c);
    uint32_t b = vert(p1, n, {uv1.x, uv0.y}, c);
    uint32_t cc = vert(p2, n, {uv1.x, uv1.y}, c);
    uint32_t d = vert(p3, n, {uv0.x, uv1.y}, c);
    quad(a, b, cc, d);
}

void MeshBuilder::box(const glm::mat4& M, const glm::vec3& mn, const glm::vec3& mx, const glm::vec4& c,
                      float uvScale, bool bottom) {
    glm::mat3 N = glm::transpose(glm::inverse(glm::mat3(M)));
    glm::vec3 sz = mx - mn;
    auto P = [&](float x, float y, float z) { return glm::vec3(M * glm::vec4(x, y, z, 1.f)); };
    // 6 scian: (normal lokalna, 4 rogi CCW)
    struct F {
        glm::vec3 n;
        glm::vec3 q[4];
        float du, dv;
    };
    F faces[6] = {
        {{1, 0, 0}, {{mx.x, mn.y, mx.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}}, sz.z, sz.y},
        {{-1, 0, 0}, {{mn.x, mn.y, mn.z}, {mn.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mn.x, mx.y, mn.z}}, sz.z, sz.y},
        {{0, 1, 0}, {{mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}}, sz.x, sz.z},
        {{0, -1, 0}, {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z}}, sz.x, sz.z},
        {{0, 0, 1}, {{mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}}, sz.x, sz.y},
        {{0, 0, -1}, {{mx.x, mn.y, mn.z}, {mn.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}}, sz.x, sz.y},
    };
    for (int f = 0; f < 6; ++f) {
        if (!bottom && f == 3) continue;
        glm::vec3 n = glm::normalize(N * faces[f].n);
        float u1 = uvScale > 0.f ? faces[f].du / uvScale : 1.f, v1 = uvScale > 0.f ? faces[f].dv / uvScale : 1.f;
        uint32_t b0 = vert(P(faces[f].q[0].x, faces[f].q[0].y, faces[f].q[0].z), n, {0, 0}, c);
        vert(P(faces[f].q[1].x, faces[f].q[1].y, faces[f].q[1].z), n, {u1, 0}, c);
        vert(P(faces[f].q[2].x, faces[f].q[2].y, faces[f].q[2].z), n, {u1, v1}, c);
        vert(P(faces[f].q[3].x, faces[f].q[3].y, faces[f].q[3].z), n, {0, v1}, c);
        quad(b0, b0 + 1, b0 + 2, b0 + 3);
    }
}

void MeshBuilder::cylinder(const glm::mat4& M, float r0, float r1, float h, int sides, const glm::vec4& c, bool caps) {
    glm::mat3 N = glm::transpose(glm::inverse(glm::mat3(M)));
    uint32_t base = uint32_t(v.size());
    float slope = (r0 - r1) / std::max(h, 1e-4f);
    for (int i = 0; i <= sides; ++i) {
        float a = kTwoPi * float(i) / float(sides);
        float ca = std::cos(a), sa = std::sin(a);
        glm::vec3 n = glm::normalize(N * glm::normalize(glm::vec3(ca, slope, sa)));
        vert(glm::vec3(M * glm::vec4(r0 * ca, 0.f, r0 * sa, 1.f)), n, {float(i) / sides, 0.f}, c);
        vert(glm::vec3(M * glm::vec4(r1 * ca, h, r1 * sa, 1.f)), n, {float(i) / sides, 1.f}, c);
    }
    for (int i = 0; i < sides; ++i) {
        uint32_t a = base + 2 * i;
        quad(a, a + 1, a + 3, a + 2);
    }
    if (caps) {
        for (int e = 0; e < 2; ++e) {
            float y = e ? h : 0.f, r = e ? r1 : r0;
            if (r <= 1e-5f) continue;
            glm::vec3 n = glm::normalize(N * glm::vec3(0, e ? 1.f : -1.f, 0));
            uint32_t cb = uint32_t(v.size());
            vert(glm::vec3(M * glm::vec4(0, y, 0, 1)), n, {0.5f, 0.5f}, c);
            for (int i = 0; i < sides; ++i) {
                float a = kTwoPi * float(i) / float(sides);
                vert(glm::vec3(M * glm::vec4(r * std::cos(a), y, r * std::sin(a), 1)), n,
                     {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}, c);
            }
            for (int i = 0; i < sides; ++i) {
                uint32_t a = cb + 1 + i, b = cb + 1 + (i + 1) % sides;
                if (e) tri(cb, b, a);
                else tri(cb, a, b);
            }
        }
    }
}

void MeshBuilder::tube(const std::vector<glm::vec3>& pts, float r, int sides, const glm::vec4& c, bool caps) {
    if (pts.size() < 2) return;
    size_t n = pts.size();
    std::vector<glm::vec3> T(n);
    for (size_t i = 0; i < n; ++i) {
        glm::vec3 d = (i + 1 < n ? pts[i + 1] : pts[i]) - (i > 0 ? pts[i - 1] : pts[i]);
        float l = glm::length(d);
        T[i] = l > 1e-9f ? d / l : glm::vec3(0, 1, 0);
    }
    glm::vec3 ref = std::abs(T[0].y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 Nn = glm::normalize(glm::cross(ref, T[0]));
    uint32_t base = uint32_t(v.size());
    float along = 0.f;
    for (size_t i = 0; i < n; ++i) {
        if (i > 0) {
            // transport rownolegly
            glm::vec3 b = glm::cross(T[i - 1], T[i]);
            float bl = glm::length(b);
            if (bl > 1e-6f) {
                b /= bl;
                float ang = std::acos(std::clamp(glm::dot(T[i - 1], T[i]), -1.f, 1.f));
                glm::mat4 R = glm::rotate(glm::mat4(1.f), ang, b);
                Nn = glm::normalize(glm::vec3(R * glm::vec4(Nn, 0.f)));
            }
            along += glm::length(pts[i] - pts[i - 1]);
        }
        glm::vec3 B = glm::cross(T[i], Nn);
        for (int k = 0; k <= sides; ++k) {
            float a = kTwoPi * float(k) / float(sides);
            glm::vec3 dir = Nn * std::cos(a) + B * std::sin(a);
            vert(pts[i] + dir * r, dir, {float(k) / sides, along}, c);
        }
    }
    for (size_t i = 0; i + 1 < n; ++i) {
        for (int k = 0; k < sides; ++k) {
            uint32_t a = base + uint32_t(i * (sides + 1) + k);
            uint32_t b = a + uint32_t(sides + 1);
            quad(a, b, b + 1, a + 1);
        }
    }
    if (caps) {
        for (int e = 0; e < 2; ++e) {
            size_t i = e ? n - 1 : 0;
            glm::vec3 nn = e ? T[i] : -T[i];
            uint32_t cb = vert(pts[i], nn, {0.5f, 0.5f}, c);
            uint32_t ring = base + uint32_t(i * (sides + 1));
            for (int k = 0; k < sides; ++k) {
                uint32_t a = vert(v[ring + k].pos, nn, {0, 0}, c);
                uint32_t b = vert(v[ring + k + 1].pos, nn, {1, 0}, c);
                if (e) tri(cb, b, a);
                else tri(cb, a, b);
            }
        }
    }
}

void MeshBuilder::append(const MeshBuilder& o, const glm::mat4& M, const glm::vec4& tint) {
    glm::mat3 N = glm::transpose(glm::inverse(glm::mat3(M)));
    bool flip = glm::determinant(glm::mat3(M)) < 0.f;
    uint32_t base = uint32_t(v.size());
    v.reserve(v.size() + o.v.size());
    for (const auto& x : o.v) {
        gfx::Vertex y = x;
        y.pos = glm::vec3(M * glm::vec4(x.pos, 1.f));
        glm::vec3 n = N * x.normal;
        float l = glm::length(n);
        y.normal = l > 1e-12f ? n / l : glm::vec3(0, 1, 0);
        y.color = x.color * tint;
        v.push_back(y);
    }
    for (size_t i = 0; i + 2 < o.idx.size(); i += 3) {
        if (flip) tri(base + o.idx[i], base + o.idx[i + 2], base + o.idx[i + 1]);
        else tri(base + o.idx[i], base + o.idx[i + 1], base + o.idx[i + 2]);
    }
}

// ---------------------------------------------------------------- tekst
static uint32_t nextCodepoint(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 0; k < extra && i < s.size(); ++k) cp = (cp << 6) | ((unsigned char)s[i++] & 0x3F);
    return cp;
}

float Font::width(const std::string& utf8) const {
    float w = 0.f;
    for (size_t i = 0; i < utf8.size();) {
        uint32_t cp = nextCodepoint(utf8, i);
        auto it = glyphs.find(cp);
        if (it == glyphs.end()) it = glyphs.find('?');
        if (it != glyphs.end()) w += it->second.advance;
    }
    return w / std::max(ascent, 1.f);
}

float emitText(MeshBuilder& mb, const Font& f, const std::string& utf8, const glm::vec3& origin, const glm::vec3& xdir,
               const glm::vec3& ydir, float capH, const glm::vec4& color, int align) {
    if (!f.ok) return 0.f;
    float scale = capH / std::max(f.ascent, 1.f);  // metry na piksel
    float w = f.width(utf8) * capH;
    float x = align == 1 ? -w * 0.5f : (align == 2 ? -w : 0.f);
    glm::vec3 n = glm::normalize(glm::cross(xdir, ydir));
    for (size_t i = 0; i < utf8.size();) {
        uint32_t cp = nextCodepoint(utf8, i);
        auto it = f.glyphs.find(cp);
        if (it == f.glyphs.end()) it = f.glyphs.find('?');
        if (it == f.glyphs.end()) continue;
        const Glyph& g = it->second;
        if (g.x1 > g.x0) {
            float gx0 = x + g.x0 * scale, gx1 = x + g.x1 * scale;
            float gy0 = -g.y1 * scale, gy1 = -g.y0 * scale;  // y w gore
            glm::vec3 p0 = origin + xdir * gx0 + ydir * gy0, p1 = origin + xdir * gx1 + ydir * gy0;
            glm::vec3 p2 = origin + xdir * gx1 + ydir * gy1, p3 = origin + xdir * gx0 + ydir * gy1;
            uint32_t a = mb.vert(p0, n, {g.u0, g.v1}, color);
            mb.vert(p1, n, {g.u1, g.v1}, color);
            mb.vert(p2, n, {g.u1, g.v0}, color);
            mb.vert(p3, n, {g.u0, g.v0}, color);
            mb.quad(a, a + 1, a + 2, a + 3);
        }
        x += g.advance * scale;
    }
    return w;
}

// ---------------------------------------------------------------- kubelki
MeshBuilder& Buckets::get(gfx::MaterialId mat, int lod, const glm::vec3& p, uint32_t extra) {
    Key k{int(std::floor(p.x / cell_)), int(std::floor(p.z / cell_)), mat, lod, extra};
    return map_[k];
}

void addDrawable(WorldData& W, gfx::Renderer& r, const MeshBuilder& mb, gfx::MaterialId mat, int lod,
                 const std::string& name, bool castShadow) {
    if (mb.empty()) return;
    Drawable d;
    d.mesh = r.createMesh(mb.data(name));
    d.mat = mat;
    for (const auto& v : mb.v) d.box.extend(v.pos);
    d.minD = kLodRanges[lod].minD;
    d.maxD = kLodRanges[lod].maxD;
    d.flags.castShadow = castShadow;
    d.tris = int(mb.tris());
    W.totalTris += d.tris;
    W.drawables.push_back(d);
}

void Buckets::flush(gfx::Renderer& r, WorldData& W, const std::string& name, bool castShadow) {
    for (auto& [k, mb] : map_) {
        // dziel bardzo duze siatki (bezpiecznie dla iGPU) - tu wystarczy calosc
        addDrawable(W, r, mb, k.mat, k.lod, name, castShadow);
    }
    map_.clear();
}

void Buckets::inst(gfx::MeshId mesh, gfx::MaterialId mat, int lod, const glm::mat4& M, const gfx::AABB& mb,
                   float cell) {
    float c = cell > 0.f ? cell : cell_;
    glm::vec3 p(M[3]);
    IKey k{int(std::floor(p.x / c)), int(std::floor(p.z / c)), mesh, mat, lod};
    auto& v = imap_[k];
    v.m.push_back(M);
    // AABB instancji: 8 rogow
    for (int i = 0; i < 8; ++i) {
        glm::vec3 q((i & 1) ? mb.max.x : mb.min.x, (i & 2) ? mb.max.y : mb.min.y, (i & 4) ? mb.max.z : mb.min.z);
        v.box.extend(glm::vec3(M * glm::vec4(q, 1.f)));
    }
}

void Buckets::flushInst(gfx::Renderer& r, WorldData& W, bool castShadow) {
    for (auto& [k, val] : imap_) {
        if (val.m.empty()) continue;
        Drawable d;
        gfx::DrawFlags fl;
        fl.castShadow = castShadow;
        d.set = r.createInstanceSet(k.mesh, k.mat, val.m, fl);
        d.mesh = k.mesh;
        d.mat = k.mat;
        d.box = val.box;
        d.minD = kLodRanges[k.lod].minD;
        d.maxD = kLodRanges[k.lod].maxD;
        d.flags = fl;
        auto it = W.meshTris.find(k.mesh);
        d.tris = it == W.meshTris.end() ? 0 : it->second * int(val.m.size());
        W.totalTris += d.tris;
        W.drawables.push_back(d);
    }
    imap_.clear();
}

}  // namespace world::detail
