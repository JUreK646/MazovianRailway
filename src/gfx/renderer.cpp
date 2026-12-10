// ============================================================================
//  RENDERER G1 - API, zasoby (siatki, tekstury, materialy, instancje), presety.
//  Potok klatki: renderer_frame.cpp, niebo/IBL: renderer_env.cpp, UI: renderer_ui.cpp.
// ============================================================================
#include "gfx/renderer_impl.h"
#include "core/input.h"
#include "core/log.h"

#include <glm/gtc/matrix_transform.hpp>
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gfx {

// ---------------------------------------------------------------------------
// Presety jakosci
// ---------------------------------------------------------------------------
void applyQualityPreset(RenderSettings& s, Quality q) {
    RenderSettings d;  // domyslne (High)
    s = d;
    switch (q) {
        case Quality::Low:
            s.renderScale = 0.75f;
            s.shadowResolution = 1024;
            s.shadowCascades = 2;
            s.shadowDistance = 160.f;
            s.shadowPcfTaps = 4;
            s.shadowSoftness = 1.2f;
            s.ssao = false;
            s.taa = false;
            s.fxaa = true;
            s.sharpen = 0.15f;
            s.bloomLevels = 5;
            s.cloudShadows = false;
            s.anisotropy = 4.f;
            s.smallObjectCull = 0.003f;
            break;
        case Quality::Medium:
            s.renderScale = 0.85f;
            s.shadowResolution = 1536;
            s.shadowCascades = 3;
            s.shadowDistance = 260.f;
            s.shadowPcfTaps = 6;
            s.ssaoSlices = 1;
            s.ssaoSteps = 4;
            s.sharpen = 0.3f;
            s.anisotropy = 8.f;
            s.smallObjectCull = 0.002f;
            break;
        case Quality::High:
            break;
        case Quality::Ultra:
            s.shadowResolution = 4096;
            s.shadowPcfTaps = 12;
            s.ssaoSlices = 3;
            s.ssaoSteps = 6;
            s.spotShadows = true;
            s.ssr = true;
            s.anisotropy = 16.f;
            s.smallObjectCull = 0.0008f;
            s.sharpen = 0.15f;
            break;
    }
}

// ---------------------------------------------------------------------------
// Pomocnicze
// ---------------------------------------------------------------------------
uint32_t packSnorm(const glm::vec4& v) {
    auto f = [](float x, int bits) -> uint32_t {
        int maxv = (1 << (bits - 1)) - 1;
        int i = static_cast<int>(std::lround(std::clamp(x, -1.f, 1.f) * float(maxv)));
        return static_cast<uint32_t>(i) & ((1u << bits) - 1u);
    };
    return f(v.x, 10) | (f(v.y, 10) << 10) | (f(v.z, 10) << 20) | (f(v.w, 2) << 30);
}

static uint32_t packUnorm4(const glm::vec4& c) {
    auto u = [](float x) { return static_cast<uint32_t>(std::lround(std::clamp(x, 0.f, 1.f) * 255.f)); };
    return u(c.r) | (u(c.g) << 8) | (u(c.b) << 16) | (u(c.a) << 24);
}

static float srgbToLin(float c) {
    c = std::max(c, 0.f);
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
static glm::vec3 srgbToLin(const glm::vec3& c) { return {srgbToLin(c.r), srgbToLin(c.g), srgbToLin(c.b)}; }

void computeTangentsFor(std::vector<Vertex>& v, const std::vector<uint32_t>& idx) {
    std::vector<glm::vec3> tan(v.size(), glm::vec3(0.f)), bit(v.size(), glm::vec3(0.f));
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
        if (a >= v.size() || b >= v.size() || c >= v.size()) continue;
        glm::vec3 e1 = v[b].pos - v[a].pos, e2 = v[c].pos - v[a].pos;
        glm::vec2 d1 = v[b].uv0 - v[a].uv0, d2 = v[c].uv0 - v[a].uv0;
        float r = d1.x * d2.y - d2.x * d1.y;
        if (std::abs(r) < 1e-12f) continue;
        float f = 1.f / r;
        glm::vec3 t = (e1 * d2.y - e2 * d1.y) * f;
        glm::vec3 bt = (e2 * d1.x - e1 * d2.x) * f;
        // waga = pole (dlugosc t ~ skala), normalizacja na koncu
        for (uint32_t k : {a, b, c}) {
            tan[k] += t;
            bit[k] += bt;
        }
    }
    for (size_t i = 0; i < v.size(); ++i) {
        glm::vec3 n = glm::length(v[i].normal) > 1e-8f ? glm::normalize(v[i].normal) : glm::vec3(0, 1, 0);
        glm::vec3 t = tan[i] - n * glm::dot(n, tan[i]);
        if (glm::length(t) < 1e-8f) {
            glm::vec3 up = std::abs(n.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            t = glm::cross(up, n);
        }
        t = glm::normalize(t);
        float w = glm::dot(glm::cross(n, t), bit[i]) < 0.f ? -1.f : 1.f;
        v[i].tangent = glm::vec4(t, w);
    }
}

// ---------------------------------------------------------------------------
const glu::Program* Renderer::Impl::prog(const std::string& vs, const std::string& fs, const std::string& defines) {
    std::string key = vs + "|" + fs + "|" + defines;
    auto it = programs.find(key);
    if (it != programs.end()) return it->second.id ? &it->second : nullptr;
    glu::Program p;
    p.vs = vs;
    p.fs = fs;
    p.defines = defines;
    std::string err;
    p.id = glu::buildProgram(vs, fs, defines, err);
    if (!p.id) {
        LOGE("%s", err.c_str());
        lastShaderError = err;
    }
    auto& ref = programs[key] = std::move(p);
    return ref.id ? &ref : nullptr;
}

uint32_t Renderer::Impl::texSetFor(const MaterialDesc& d) {
    auto valid = [&](TextureId t) { return t < textures.size() ? t : kInvalid; };
    std::array<TextureId, 5> ids = {valid(d.baseColorTex), valid(d.normalTex), valid(d.metalRoughTex), valid(d.emissiveTex),
                                    valid(d.occlusionTex)};
    auto it = texSetLookup.find(ids);
    if (it != texSetLookup.end()) return it->second;
    uint32_t idx = static_cast<uint32_t>(texSets.size());
    texSets.push_back({ids});
    texSetLookup[ids] = idx;
    return idx;
}

void Renderer::Impl::bindTexSet(uint32_t ts) {
    const TexSet& s = texSets[ts];
    GLuint t[5];
    for (int i = 0; i < 5; ++i) {
        TextureId id = s.ids[i];
        t[i] = id != kInvalid ? textures[id].tex : (i == 1 ? flatNormalTex : (i == 3 ? blackTex : whiteTex));
    }
    glBindTextures(0, 5, t);
}

GpuMaterial Renderer::Impl::packMaterial(const MaterialDesc& d) const {
    GpuMaterial g{};
    g.baseColor = glm::vec4(srgbToLin(glm::vec3(d.baseColor)), d.baseColor.a);
    g.emissive = glm::vec4(srgbToLin(d.emissive) * d.emissiveStrength * kEmissiveScale, d.normalScale);
    g.pbr = glm::vec4(d.metallic, d.roughness, d.occlusionStrength, d.alphaCutoff);
    int flags = 0;
    auto ok = [&](TextureId t) { return t != kInvalid && t < textures.size(); };
    if (ok(d.baseColorTex)) flags |= 1;
    if (ok(d.normalTex)) flags |= 2;
    if (ok(d.metalRoughTex)) flags |= 4;
    if (ok(d.emissiveTex)) flags |= 8;
    if (ok(d.occlusionTex)) flags |= 16;
    g.info = glm::ivec4(int(d.shading), int(d.alphaMode), flags, d.doubleSided ? 1 : 0);
    for (int i = 0; i < 4; ++i) g.params[i] = d.params[i];
    return g;
}

// ---------------------------------------------------------------------------
Renderer::Renderer() : m(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

static GLuint makeSolidTex(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    GLuint t = glu::createTex2D(1, 1, GL_RGBA8, 1, GL_NEAREST, GL_NEAREST, GL_REPEAT);
    uint8_t px[4] = {r, g, b, a};
    glTextureSubImage2D(t, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return t;
}

// Tekstura szumu 256x256 (kafelkowalna): R - szum wartosci 16 komorek, G - 32, B - 64, A - bialy szum
static GLuint makeNoiseTex() {
    const int N = 256;
    std::vector<uint8_t> px(size_t(N) * N * 4);
    auto lattice = [](int x, int y, int period, uint32_t seed) {
        x = ((x % period) + period) % period;
        y = ((y % period) + period) % period;
        uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return float(h & 0xFFFFFF) / float(0xFFFFFF);
    };
    auto smooth = [&](float fx, float fy, int period, uint32_t seed) {
        int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
        float tx = fx - float(x0), ty = fy - float(y0);
        // kwintyczna interpolacja
        tx = tx * tx * tx * (tx * (tx * 6.f - 15.f) + 10.f);
        ty = ty * ty * ty * (ty * (ty * 6.f - 15.f) + 10.f);
        float a = lattice(x0, y0, period, seed), b = lattice(x0 + 1, y0, period, seed);
        float c = lattice(x0, y0 + 1, period, seed), d = lattice(x0 + 1, y0 + 1, period, seed);
        return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
    };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float u = float(x) / N, v = float(y) / N;
            float r = smooth(u * 16.f, v * 16.f, 16, 1u) * 0.7f + smooth(u * 32.f, v * 32.f, 32, 7u) * 0.3f;
            float g = smooth(u * 32.f, v * 32.f, 32, 2u) * 0.7f + smooth(u * 64.f, v * 64.f, 64, 9u) * 0.3f;
            float b = smooth(u * 64.f, v * 64.f, 64, 3u);
            float a = lattice(x, y, N, 4u);
            uint8_t* p = &px[(size_t(y) * N + x) * 4];
            p[0] = uint8_t(std::clamp(r, 0.f, 1.f) * 255.f + 0.5f);
            p[1] = uint8_t(std::clamp(g, 0.f, 1.f) * 255.f + 0.5f);
            p[2] = uint8_t(std::clamp(b, 0.f, 1.f) * 255.f + 0.5f);
            p[3] = uint8_t(a * 255.f + 0.5f);
        }
    GLuint t = glu::createTex2D(N, N, GL_RGBA8, glu::mipCount(N, N), GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    glTextureSubImage2D(t, 0, 0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateTextureMipmap(t);
    return t;
}

// Tekstura detalu 256x256 (kafelkowalna): A - wysokosc (fbm), RG - gradient wysokosci (0.5 = 0), B - drugi szum
static GLuint makeDetailTex() {
    const int N = 256;
    std::vector<float> h(size_t(N) * N), h2(size_t(N) * N);
    auto lat = [](int x, int y, int p, uint32_t s) {
        x = ((x % p) + p) % p;
        y = ((y % p) + p) % p;
        uint32_t v = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
        v = (v ^ (v >> 13)) * 1274126177u;
        v ^= v >> 16;
        return float(v & 0xFFFFFF) / float(0xFFFFFF);
    };
    auto vn = [&](float fx, float fy, int p, uint32_t s) {
        int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
        float tx = fx - x0, ty = fy - y0;
        tx = tx * tx * (3.f - 2.f * tx);
        ty = ty * ty * (3.f - 2.f * ty);
        float a = lat(x0, y0, p, s), b = lat(x0 + 1, y0, p, s), c = lat(x0, y0 + 1, p, s), d = lat(x0 + 1, y0 + 1, p, s);
        return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
    };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float u = float(x) / N, v = float(y) / N, sum = 0.f, amp = 0.5f, tot = 0.f, s2 = 0.f;
            for (int o = 0; o < 5; ++o) {
                int p = 8 << o;
                sum += vn(u * p, v * p, p, 11u + o) * amp;
                s2 += vn(u * p + 0.5f, v * p + 0.5f, p, 31u + o) * amp;
                tot += amp;
                amp *= 0.55f;
            }
            h[size_t(y) * N + x] = sum / tot;
            h2[size_t(y) * N + x] = s2 / tot;
        }
    std::vector<uint8_t> px(size_t(N) * N * 4);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            auto H = [&](int xx, int yy) { return h[size_t(((yy % N) + N) % N) * N + ((xx % N) + N) % N]; };
            float gx = (H(x + 1, y) - H(x - 1, y)) * 0.5f * N / 64.f, gy = (H(x, y + 1) - H(x, y - 1)) * 0.5f * N / 64.f;
            uint8_t* p = &px[(size_t(y) * N + x) * 4];
            p[0] = uint8_t(std::clamp(0.5f + gx * 0.5f, 0.f, 1.f) * 255.f + 0.5f);
            p[1] = uint8_t(std::clamp(0.5f + gy * 0.5f, 0.f, 1.f) * 255.f + 0.5f);
            p[2] = uint8_t(std::clamp(h2[size_t(y) * N + x], 0.f, 1.f) * 255.f + 0.5f);
            p[3] = uint8_t(std::clamp(h[size_t(y) * N + x], 0.f, 1.f) * 255.f + 0.5f);
        }
    GLuint t = glu::createTex2D(N, N, GL_RGBA8, glu::mipCount(N, N), GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    glTextureSubImage2D(t, 0, 0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateTextureMipmap(t);
    glTextureParameterf(t, GL_TEXTURE_MAX_ANISOTROPY, 8.f);
    return t;
}

bool Renderer::init(int width, int height, Quality q) {
    Impl& r = *m;
    r.outW = width;
    r.outH = height;
    r.q = q;
    applyQualityPreset(r.S, q);
    LOGI("GL: %s | %s", (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));
    glu::shaderDir();

    // geometria
    glCreateVertexArrays(1, &r.vao);
    r.vtxCap = 1u << 18;
    r.idxCap = 1u << 20;
    glCreateBuffers(1, &r.vbo);
    glNamedBufferData(r.vbo, GLsizeiptr(r.vtxCap) * sizeof(GpuVertex), nullptr, GL_STATIC_DRAW);
    glCreateBuffers(1, &r.ibo);
    glNamedBufferData(r.ibo, GLsizeiptr(r.idxCap) * sizeof(uint32_t), nullptr, GL_STATIC_DRAW);
    GLuint vao = r.vao;
    glVertexArrayVertexBuffer(vao, 0, r.vbo, 0, sizeof(GpuVertex));
    glVertexArrayElementBuffer(vao, r.ibo);
    auto attr = [&](GLuint i, GLint n, GLenum type, GLboolean norm, GLuint off) {
        glEnableVertexArrayAttrib(vao, i);
        glVertexArrayAttribFormat(vao, i, n, type, norm, off);
        glVertexArrayAttribBinding(vao, i, 0);
    };
    attr(0, 3, GL_FLOAT, GL_FALSE, offsetof(GpuVertex, px));
    attr(1, 4, GL_INT_2_10_10_10_REV, GL_TRUE, offsetof(GpuVertex, n));
    attr(2, 4, GL_INT_2_10_10_10_REV, GL_TRUE, offsetof(GpuVertex, t));
    attr(3, 2, GL_FLOAT, GL_FALSE, offsetof(GpuVertex, u0));
    attr(4, 2, GL_FLOAT, GL_FALSE, offsetof(GpuVertex, u1));
    attr(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(GpuVertex, c));

    glCreateBuffers(1, &r.uboFrame);
    glNamedBufferData(r.uboFrame, sizeof(FrameUBO), nullptr, GL_DYNAMIC_DRAW);
    GLuint bufs[6];
    glCreateBuffers(6, bufs);
    r.ssboMaterials = bufs[0];
    r.ssboDraws = bufs[1];
    r.ssboInstances = bufs[2];
    r.ssboLights = bufs[3];
    r.ssboClusters = bufs[4];
    r.indirectBuf = bufs[5];
    glNamedBufferData(r.ssboLights, sizeof(GpuLight) * kMaxLights, nullptr, GL_DYNAMIC_DRAW);
    glNamedBufferData(r.ssboClusters, sizeof(uint32_t) * 2 * kClusterX * kClusterY * kClusterZ, nullptr, GL_DYNAMIC_DRAW);
    glNamedBufferData(r.ssboInstances, sizeof(glm::mat4), nullptr, GL_STATIC_DRAW);
    r.instancesCap = 1;

    glCreateVertexArrays(1, &r.emptyVao);
    glCreateVertexArrays(1, &r.lineVao);
    glCreateBuffers(1, &r.lineVbo);
    glNamedBufferData(r.lineVbo, 1024, nullptr, GL_STREAM_DRAW);
    glVertexArrayVertexBuffer(r.lineVao, 0, r.lineVbo, 0, 7 * sizeof(float));
    glEnableVertexArrayAttrib(r.lineVao, 0);
    glVertexArrayAttribFormat(r.lineVao, 0, 3, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(r.lineVao, 0, 0);
    glEnableVertexArrayAttrib(r.lineVao, 1);
    glVertexArrayAttribFormat(r.lineVao, 1, 4, GL_FLOAT, GL_FALSE, 3 * sizeof(float));
    glVertexArrayAttribBinding(r.lineVao, 1, 0);

    r.whiteTex = makeSolidTex(255, 255, 255, 255);
    r.flatNormalTex = makeSolidTex(128, 128, 255, 255);
    r.blackTex = makeSolidTex(0, 0, 0, 255);
    r.noiseTex = makeNoiseTex();
    r.detailTex = makeDetailTex();
    r.texSetFor(MaterialDesc{});  // zestaw 0 = brak tekstur

    // domyslny material (indeks 0 nie jest zarezerwowany - kontrakt nie wymaga)
    glCreateQueries(GL_TIMESTAMP, GpuTimers::kRing * GpuTimers::kMax, &r.timers.q[0][0]);
    r.timersOk = true;

    r.createBrdfLut();
    // kompilacja podstawowych programow z gory (bledy widoczne od razu)
    bool ok = true;
    ok &= r.prog("mesh.vert.glsl", "prepass.frag.glsl", "PREPASS") != nullptr;
    ok &= r.prog("mesh.vert.glsl", "shadow.frag.glsl", "SHADOW") != nullptr;
    ok &= r.prog("mesh.vert.glsl", "lit.frag.glsl", "SHADING=0") != nullptr;
    ok &= r.prog("fullscreen.vert.glsl", "final.frag.glsl") != nullptr;
    ok &= r.prog("fullscreen.vert.glsl", "sky.frag.glsl") != nullptr;
    if (!ok) LOGE("Renderer: czesc shaderow nie skompilowala sie - sprawdz log powyzej");
    LOGI("Renderer G1 gotowy (%dx%d, jakosc %d, skala %.2f)", width, height, int(q), r.S.renderScale);
    return true;
}

void Renderer::shutdown() {
    Impl& r = *m;
    r.destroyTargets();
    for (auto& [k, p] : r.programs)
        if (p.id) glDeleteProgram(p.id);
    r.programs.clear();
    for (auto& t : r.textures) glu::destroyTex(t.tex);
    r.textures.clear();
}

void Renderer::resize(int width, int height) {
    m->outW = width;
    m->outH = height;
}
void Renderer::setQuality(Quality q) {
    m->q = q;
    applyQualityPreset(m->S, q);
}
Quality Renderer::quality() const { return m->q; }
RenderSettings& Renderer::settings() { return m->S; }
void Renderer::setRenderScale(float s) { m->S.renderScale = std::clamp(s, 0.5f, 1.f); }

// ---------------------------------------------------------------------------
// Siatki
// ---------------------------------------------------------------------------
static void growBuffer(GLuint& buf, size_t oldBytes, size_t newBytes) {
    GLuint nb = 0;
    glCreateBuffers(1, &nb);
    glNamedBufferData(nb, GLsizeiptr(newBytes), nullptr, GL_STATIC_DRAW);
    if (oldBytes) glCopyNamedBufferSubData(buf, nb, 0, 0, GLsizeiptr(oldBytes));
    glDeleteBuffers(1, &buf);
    buf = nb;
}

void Renderer::Impl::uploadMesh(MeshRec& mr, const MeshData& d) {
    Impl& r = *this;
    std::vector<Vertex> verts = d.vertices;
    std::vector<uint32_t> indices = d.indices;
    bool needT = d.computeTangents;
    if (needT && !verts.empty()) computeTangentsFor(verts, indices);
    if (indices.size() >= 192 * 3) {
        double nt = double(indices.size() / 3);
        r.acmrBefore += simulateAcmr(indices, verts.size(), 24) * nt;
        optimizeMesh(verts, indices);
        r.acmrAfter += simulateAcmr(indices, verts.size(), 24) * nt;
        r.acmrTris += nt;
    }
    std::vector<GpuVertex> gv(verts.size());
    mr.bounds = AABB{};
    for (size_t i = 0; i < verts.size(); ++i) {
        const Vertex& v = verts[i];
        GpuVertex& g = gv[i];
        g.px = v.pos.x;
        g.py = v.pos.y;
        g.pz = v.pos.z;
        glm::vec3 n = glm::length(v.normal) > 1e-8f ? glm::normalize(v.normal) : glm::vec3(0, 1, 0);
        g.n = packSnorm(glm::vec4(n, 0.f));
        glm::vec3 t = glm::length(glm::vec3(v.tangent)) > 1e-8f ? glm::normalize(glm::vec3(v.tangent)) : glm::vec3(1, 0, 0);
        g.t = packSnorm(glm::vec4(t, v.tangent.w < 0.f ? -1.f : 1.f));
        g.u0 = v.uv0.x;
        g.v0 = v.uv0.y;
        g.u1 = v.uv1.x;
        g.v1 = v.uv1.y;
        g.c = packUnorm4(v.color);
        mr.bounds.extend(v.pos);
    }
    uint32_t nv = static_cast<uint32_t>(gv.size()), ni = static_cast<uint32_t>(indices.size());
    if (nv > mr.vtxCap || ni > mr.idxCap) {
        // nowy zakres na koncu wspolnych buforow
        if (r.vtxUsed + nv > r.vtxCap) {
            uint32_t nc = std::max(r.vtxCap * 2, r.vtxUsed + nv + (1u << 16));
            growBuffer(r.vbo, size_t(r.vtxUsed) * sizeof(GpuVertex), size_t(nc) * sizeof(GpuVertex));
            r.vtxCap = nc;
            glVertexArrayVertexBuffer(r.vao, 0, r.vbo, 0, sizeof(GpuVertex));
        }
        if (r.idxUsed + ni > r.idxCap) {
            uint32_t nc = std::max(r.idxCap * 2, r.idxUsed + ni + (1u << 18));
            growBuffer(r.ibo, size_t(r.idxUsed) * sizeof(uint32_t), size_t(nc) * sizeof(uint32_t));
            r.idxCap = nc;
            glVertexArrayElementBuffer(r.vao, r.ibo);
        }
        mr.baseVertex = r.vtxUsed;
        mr.firstIndex = r.idxUsed;
        mr.vtxCap = nv;
        mr.idxCap = ni;
        r.vtxUsed += nv;
        r.idxUsed += ni;
    }
    if (nv) glNamedBufferSubData(r.vbo, GLintptr(mr.baseVertex) * sizeof(GpuVertex), GLsizeiptr(nv) * sizeof(GpuVertex), gv.data());
    if (ni) glNamedBufferSubData(r.ibo, GLintptr(mr.firstIndex) * sizeof(uint32_t), GLsizeiptr(ni) * sizeof(uint32_t), indices.data());
    mr.vertexCount = nv;
    mr.indexCount = ni - ni % 3;
    if (mr.bounds.valid()) {
        mr.center = mr.bounds.center();
        mr.radius = glm::length(mr.bounds.extent());
    } else {
        mr.center = glm::vec3(0.f);
        mr.radius = 0.f;
    }
}

MeshId Renderer::createMesh(const MeshData& d) {
    MeshRec mr;
    m->uploadMesh(mr, d);
    m->meshes.push_back(mr);
    m->prevModels.emplace_back();
    m->curModels.emplace_back();
    m->occ.push_back(0);
    return static_cast<MeshId>(m->meshes.size() - 1);
}

void Renderer::updateMesh(MeshId id, const MeshData& d) {
    if (id >= m->meshes.size()) return;
    m->uploadMesh(m->meshes[id], d);
}

AABB Renderer::meshBounds(MeshId id) const { return id < m->meshes.size() ? m->meshes[id].bounds : AABB{}; }

// ---------------------------------------------------------------------------
TextureId Renderer::createTexture(const ImageData& img, bool srgb, bool mipmaps) {
    TexRec t;
    t.w = std::max(img.width, 1);
    t.h = std::max(img.height, 1);
    t.mips = mipmaps;
    int levels = mipmaps ? glu::mipCount(t.w, t.h) : 1;
    t.tex = glu::createTex2D(t.w, t.h, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, levels,
                             mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR, GL_LINEAR, GL_REPEAT);
    if (img.pixels.size() >= size_t(t.w) * t.h * 4) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(t.tex, 0, 0, 0, t.w, t.h, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    if (mipmaps) glGenerateTextureMipmap(t.tex);
    glTextureParameterf(t.tex, GL_TEXTURE_MAX_ANISOTROPY, m->S.anisotropy);
    m->textures.push_back(t);
    return static_cast<TextureId>(m->textures.size() - 1);
}

void Renderer::updateTexture(TextureId id, const ImageData& img) {
    if (id >= m->textures.size() || img.pixels.size() < size_t(std::max(img.width, 1)) * std::max(img.height, 1) * 4) return;
    TexRec& t = m->textures[id];
    if (img.width != t.w || img.height != t.h) {
        GLint fmt = GL_SRGB8_ALPHA8;
        glGetTextureLevelParameteriv(t.tex, 0, GL_TEXTURE_INTERNAL_FORMAT, &fmt);
        glDeleteTextures(1, &t.tex);
        t.w = std::max(img.width, 1);
        t.h = std::max(img.height, 1);
        int levels = t.mips ? glu::mipCount(t.w, t.h) : 1;
        t.tex = glu::createTex2D(t.w, t.h, static_cast<GLenum>(fmt), levels,
                                 t.mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR, GL_LINEAR, GL_REPEAT);
        glTextureParameterf(t.tex, GL_TEXTURE_MAX_ANISOTROPY, m->S.anisotropy);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(t.tex, 0, 0, 0, t.w, t.h, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (t.mips) glGenerateTextureMipmap(t.tex);
}

MaterialId Renderer::createMaterial(const MaterialDesc& d) {
    MatRec mr;
    mr.desc = d;
    m->materials.push_back(mr);
    MaterialId id = static_cast<MaterialId>(m->materials.size() - 1);
    updateMaterial(id, d);
    return id;
}

void Renderer::updateMaterial(MaterialId id, const MaterialDesc& d) {
    if (id >= m->materials.size()) return;
    MatRec& mr = m->materials[id];
    mr.desc = d;
    mr.texSet = m->texSetFor(d);
    mr.blend = d.alphaMode == AlphaMode::Blend || d.shading == Shading::Glass;
    mr.mask = d.alphaMode == AlphaMode::Mask;
    // teren i tluczen nie rzucaja cieni slonca (koszt wypelniania calej kaskady, pomijalny efekt wizualny)
    mr.noCast = d.shading == Shading::Terrain || d.shading == Shading::Ballast;
    if (m->gpuMaterials.size() < m->materials.size()) m->gpuMaterials.resize(m->materials.size());
    m->gpuMaterials[id] = m->packMaterial(d);
    m->materialsDirty = true;
}

const MaterialDesc& Renderer::material(MaterialId id) const {
    static MaterialDesc dflt;
    return id < m->materials.size() ? m->materials[id].desc : dflt;
}

// ---------------------------------------------------------------------------
// Instancje: podzial na kawalki przestrzenne (siatka 48 m) do cullingu
// ---------------------------------------------------------------------------
InstanceSetId Renderer::createInstanceSet(MeshId mesh, MaterialId mat, const std::vector<glm::mat4>& tr, const DrawFlags& flags) {
    Impl& r = *m;
    InstSetRec s;
    s.mesh = mesh;
    s.mat = mat;
    s.flags = flags;
    s.offset = static_cast<uint32_t>(r.instances.size());
    s.count = static_cast<uint32_t>(tr.size());
    if (mesh >= r.meshes.size()) {
        r.instSets.push_back(s);
        return static_cast<InstanceSetId>(r.instSets.size() - 1);
    }
    const MeshRec& mr = r.meshes[mesh];
    struct Inst {
        glm::vec3 c;
        float rad;
        uint32_t src;
        int64_t key;
    };
    std::vector<Inst> v(tr.size());
    const float cell = std::max(48.f, mr.radius * 6.f);
    for (size_t i = 0; i < tr.size(); ++i) {
        const glm::mat4& M = tr[i];
        glm::vec3 c = glm::vec3(M * glm::vec4(mr.center, 1.f));
        float sc = std::max({glm::length(glm::vec3(M[0])), glm::length(glm::vec3(M[1])), glm::length(glm::vec3(M[2]))});
        int64_t ix = int64_t(std::floor(c.x / cell)), iz = int64_t(std::floor(c.z / cell)), iy = int64_t(std::floor(c.y / (cell * 4)));
        v[i] = {c, mr.radius * sc, uint32_t(i), ((ix + (1 << 20)) << 42) ^ ((iz + (1 << 20)) << 20) ^ (iy + 512)};
    }
    std::stable_sort(v.begin(), v.end(), [](const Inst& a, const Inst& b) { return a.key < b.key; });
    const uint32_t kMaxChunk = 256;
    size_t i = 0;
    while (i < v.size()) {
        size_t j = i;
        while (j < v.size() && v[j].key == v[i].key && j - i < kMaxChunk) ++j;
        InstChunk ch;
        ch.first = static_cast<uint32_t>(i);
        ch.count = static_cast<uint32_t>(j - i);
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (size_t k = i; k < j; ++k) {
            lo = glm::min(lo, v[k].c - v[k].rad);
            hi = glm::max(hi, v[k].c + v[k].rad);
        }
        ch.center = (lo + hi) * 0.5f;
        float rr = 0.f;
        for (size_t k = i; k < j; ++k) rr = std::max(rr, glm::length(v[k].c - ch.center) + v[k].rad);
        ch.radius = rr;
        s.chunks.push_back(ch);
        i = j;
    }
    for (auto& in : v) r.instances.push_back(tr[in.src]);
    r.instancesDirty = true;
    r.instSets.push_back(std::move(s));
    return static_cast<InstanceSetId>(r.instSets.size() - 1);
}

// ---------------------------------------------------------------------------
// Klatka: zbieranie polecen
// ---------------------------------------------------------------------------
void Renderer::beginFrame(const Camera& cam, const Environment& env, float dt) {
    Impl& r = *m;
    r.cpuStart = std::chrono::steady_clock::now();
    r.cam = cam;
    r.env = env;
    r.dt = dt;
    r.time += dt;
    r.items.clear();
    r.gpuDraws.clear();
    r.lines.clear();
    r.pointLights.clear();
    r.spotLights.clear();
    r.volumes.clear();
    r.st = FrameStats{};
    // poprzednie macierze: cur -> prev
    for (MeshId id : r.touchedPrev) r.prevModels[id].clear();
    for (MeshId id : r.touchedCur) {
        std::swap(r.prevModels[id], r.curModels[id]);
        r.curModels[id].clear();
        r.occ[id] = 0;
    }
    std::swap(r.touchedPrev, r.touchedCur);
    r.touchedCur.clear();
    if (core::keyPressed(core::Key::F5)) reloadShaders();
}

static float maxScale(const glm::mat4& M) {
    return std::sqrt(std::max({glm::dot(glm::vec3(M[0]), glm::vec3(M[0])), glm::dot(glm::vec3(M[1]), glm::vec3(M[1])),
                               glm::dot(glm::vec3(M[2]), glm::vec3(M[2]))}));
}

void Renderer::draw(MeshId mesh, MaterialId mat, const glm::mat4& model, const DrawFlags& f) {
    Impl& r = *m;
    if (mesh >= r.meshes.size() || r.meshes[mesh].indexCount == 0) return;
    if (mat >= r.materials.size()) {
        if (r.materials.empty()) {
            MaterialDesc d;
            d.name = "default";
            createMaterial(d);
        }
        mat = 0;
    }
    const MeshRec& mr = r.meshes[mesh];
    DrawItem it;
    it.mesh = mesh;
    it.mat = mat;
    it.instCount = 1;
    it.center = glm::vec3(model * glm::vec4(mr.center, 1.f));
    it.radius = mr.radius * maxScale(model);
    it.viewDepth = 0.f;
    it.castShadow = f.castShadow;
    it.highlight = f.highlight.a > 0.f;
    it.visible = true;
    GpuDraw g;
    g.model = model;
    // poprzednia macierz wg kolejnosci wystapien tej siatki
    uint32_t k = r.occ[mesh]++;
    if (k == 0) r.touchedCur.push_back(mesh);
    const auto& pv = r.prevModels[mesh];
    g.prevModel = k < pv.size() ? pv[k] : model;
    r.curModels[mesh].push_back(model);
    g.highlight = f.highlight;
    g.material = mat;
    g.flags = (f.receiveShadow ? 0u : DF_NO_SHADOW_RECV) | (it.highlight ? DF_HIGHLIGHT : 0u);
    g.instanceOffset = 0;
    g.objectId = f.objectId;
    r.items.push_back(it);
    r.gpuDraws.push_back(g);
}

void Renderer::drawInstanceSet(InstanceSetId set) {
    Impl& r = *m;
    if (set >= r.instSets.size()) return;
    const InstSetRec& s = r.instSets[set];
    if (s.mesh >= r.meshes.size() || s.mat >= r.materials.size()) return;
    for (const InstChunk& ch : s.chunks) {
        DrawItem it;
        it.mesh = s.mesh;
        it.mat = s.mat;
        it.instCount = ch.count;
        it.center = ch.center;
        it.radius = ch.radius;
        it.viewDepth = 0.f;
        it.castShadow = s.flags.castShadow;
        it.highlight = s.flags.highlight.a > 0.f;
        it.visible = true;
        GpuDraw g;
        g.model = glm::mat4(1.f);
        g.prevModel = g.model;
        g.highlight = s.flags.highlight;
        g.material = s.mat;
        g.flags = DF_INSTANCED | (s.flags.receiveShadow ? 0u : DF_NO_SHADOW_RECV) | (it.highlight ? DF_HIGHLIGHT : 0u);
        g.instanceOffset = s.offset + ch.first;
        g.objectId = s.flags.objectId;
        r.items.push_back(it);
        r.gpuDraws.push_back(g);
    }
}

void Renderer::addPointLight(const PointLight& l) { m->pointLights.push_back(l); }
void Renderer::addSpotLight(const SpotLight& l) { m->spotLights.push_back(l); }
void Renderer::addAmbientVolume(const glm::mat4& boxToWorld, float skyVisibility, float fade) {
    if (m->volumes.size() >= size_t(kMaxVolumes)) return;
    glm::mat4 inv = glm::inverse(boxToWorld);
    float he = (glm::length(glm::vec3(boxToWorld[0])) + glm::length(glm::vec3(boxToWorld[1])) + glm::length(glm::vec3(boxToWorld[2]))) / 3.f;
    m->volumes.push_back({inv, glm::vec2(std::clamp(skyVisibility, 0.f, 1.f), std::max(fade, 0.01f) / std::max(he, 0.01f))});
}

void Renderer::drawDebugLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& c) {
    float v[14] = {a.x, a.y, a.z, c.r, c.g, c.b, c.a, b.x, b.y, b.z, c.r, c.g, c.b, c.a};
    m->lines.insert(m->lines.end(), v, v + 14);
}

void Renderer::endFrame() {
    m->renderFrame();
    m->st.cpuMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - m->cpuStart).count() - m->timerWaitMs;
}

bool Renderer::saveScreenshot(const std::string& path) {
    int w = m->outW, h = m->outH;
    std::vector<uint8_t> px(size_t(w) * h * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    std::vector<uint8_t> flipped(px.size());
    size_t row = size_t(w) * 4;
    for (int y = 0; y < h; ++y) std::memcpy(&flipped[y * row], &px[(h - 1 - y) * row], row);
    for (size_t i = 3; i < flipped.size(); i += 4) flipped[i] = 255;
    bool ok = stbi_write_png(path.c_str(), w, h, 4, flipped.data(), static_cast<int>(row)) != 0;
    LOGI("Zrzut ekranu %s: %s", ok ? "zapisany" : "NIEUDANY", path.c_str());
    return ok;
}

FrameStats Renderer::stats() const { return m->st; }

int Renderer::gpuPassTimings(const char** names, float* ms, int maxCount) const {
    int n = std::min(maxCount, m->timers.lastN);
    for (int i = 0; i < n; ++i) {
        if (names) names[i] = m->timers.lastNames[i];
        if (ms) ms[i] = m->timers.lastMs[i];
    }
    return n;
}

void Renderer::reloadShaders() {
    Impl& r = *m;
    int ok = 0, fail = 0;
    for (auto& [k, p] : r.programs) {
        std::string err;
        GLuint id = glu::buildProgram(p.vs, p.fs, p.defines, err);
        if (id) {
            if (p.id) glDeleteProgram(p.id);
            p.id = id;
            p.locs.clear();
            ++ok;
        } else {
            LOGE("%s", err.c_str());
            r.lastShaderError = err;
            ++fail;
        }
    }
    r.envValid = false;
    r.createBrdfLut();
    LOGI("Przeladowano shadery: %d OK, %d bledow", ok, fail);
}

}  // namespace gfx
