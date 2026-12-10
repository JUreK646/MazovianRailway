// ============================================================================
//  Potok klatki renderera G1 (URP-podobny forward+):
//   culling -> kaskady cieni (CSM) -> prepass (glebokosc, normalne, ruch) -> GTAO -> oswietlenie (PBR, klastry)
//   -> niebo -> przezroczyste (posortowane) -> TAA -> bloom + ekspozycja -> maska podswietlen
//   -> kompozycja (tonemapping, gradacja, obrys) -> [FXAA] -> FB 0
// ============================================================================
#include "gfx/renderer_impl.h"
#include "core/log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gfx {

namespace {
float halton(int i, int b) {
    float f = 1.f, r = 0.f;
    while (i > 0) {
        f /= float(b);
        r += f * float(i % b);
        i /= b;
    }
    return r;
}

struct Frustum {
    glm::vec4 p[6];
    void fromMatrix(const glm::mat4& M) {
        glm::vec4 r0(M[0][0], M[1][0], M[2][0], M[3][0]), r1(M[0][1], M[1][1], M[2][1], M[3][1]);
        glm::vec4 r2(M[0][2], M[1][2], M[2][2], M[3][2]), r3(M[0][3], M[1][3], M[2][3], M[3][3]);
        p[0] = r3 + r0;
        p[1] = r3 - r0;
        p[2] = r3 + r1;
        p[3] = r3 - r1;
        p[4] = r3 + r2;
        p[5] = r3 - r2;
        for (auto& q : p) q /= glm::length(glm::vec3(q));
    }
    bool sphere(const glm::vec3& c, float r) const {
        for (const auto& q : p)
            if (glm::dot(glm::vec3(q), c) + q.w < -r) return false;
        return true;
    }
};

glm::mat4 reverseZ(const glm::mat4& P, float& nearOut) {
    glm::mat4 R = P;
    if (std::abs(P[2][3] + 1.f) < 1e-4f && std::abs(P[3][3]) < 1e-6f) {
        float n = P[3][2] / (P[2][2] - 1.f);
        if (!(n > 0.f) || !std::isfinite(n)) n = 0.05f;
        nearOut = n;
        R[0][2] = 0.f;
        R[1][2] = 0.f;
        R[2][2] = 0.f;
        R[3][2] = n;
    } else {
        nearOut = 0.05f;
        for (int c = 0; c < 4; ++c) R[c][2] = 0.5f * P[c][3] - 0.5f * P[c][2];
    }
    return R;
}

const glm::mat4 kBiasXY = glm::mat4(0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 1, 0, 0.5f, 0.5f, 0, 1);
}  // namespace

// ---------------------------------------------------------------------------
void Renderer::Impl::timerBeginFrame() {
    if (!timersOk) return;
    auto t0 = std::chrono::steady_clock::now();
    struct W {
        std::chrono::steady_clock::time_point t;
        float* out;
        ~W() { *out = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t).count(); }
    } w{t0, &timerWaitMs};
    int slot = timers.frame % GpuTimers::kRing;
    int n = timers.n[slot];
    if (n > 1) {
        // wynik sprzed kRing klatek; jesli GPU jeszcze nie skonczylo - czekamy (dziala jak dlawienie kolejki)
        {
            GLuint64 t[GpuTimers::kMax];
            for (int i = 0; i < n; ++i) glGetQueryObjectui64v(timers.q[slot][i], GL_QUERY_RESULT, &t[i]);
            bool same = timers.lastN == n - 1;
            timers.lastN = n - 1;
            float a = same ? 0.1f : 1.f;   // wygladzanie wykladnicze
            for (int i = 0; i < n - 1; ++i) {
                same = same && timers.lastNames[i] == timers.names[slot][i];
                timers.lastNames[i] = timers.names[slot][i];
                float v = float(double(t[i + 1] - t[i]) / 1e6);
                timers.lastMs[i] = same ? timers.lastMs[i] + (v - timers.lastMs[i]) * a : v;
            }
            float tot = float(double(t[n - 1] - t[0]) / 1e6);
            timers.total = tot;
            timers.smoothTotal = timers.smoothTotal > 0.f ? timers.smoothTotal + (tot - timers.smoothTotal) * 0.1f : tot;
        }
    }
    timers.n[slot] = 0;
}

void Renderer::Impl::timerMark(const char* name) {
    if (!timersOk) return;
    int slot = timers.frame % GpuTimers::kRing;
    int& n = timers.n[slot];
    if (n >= GpuTimers::kMax) return;
    glQueryCounter(timers.q[slot][n], GL_TIMESTAMP);
    timers.names[slot][n] = name;
    ++n;
}

// ---------------------------------------------------------------------------
void Renderer::Impl::destroyTargets() {
    Targets& t = T;
    for (GLuint* x : {&t.depth, &t.normal, &t.velocity, &t.hdr, &t.ao[0], &t.ao[1], &t.hist[0], &t.hist[1], &t.lum, &t.expo[0],
                      &t.expo[1], &t.mask, &t.maskBlur[0], &t.maskBlur[1], &t.ldr})
        glu::destroyTex(*x);
    for (GLuint* x : {&t.fboPre, &t.fboLit, &t.fboAo[0], &t.fboAo[1], &t.fboHist[0], &t.fboHist[1], &t.fboLum, &t.fboExpo[0],
                      &t.fboExpo[1], &t.fboMask, &t.fboMaskBlur[0], &t.fboMaskBlur[1], &t.fboLdr})
        glu::destroyFbo(*x);
    for (auto& b : t.bloom) glu::destroyTex(b);
    for (auto& f : t.fboBloom) glu::destroyFbo(f);
    t.bloom.clear();
    t.fboBloom.clear();
    t.bloomSize.clear();
    t.w = t.h = t.ow = t.oh = 0;
}

void Renderer::Impl::ensureTargets() {
    int ow = std::max(outW, 1), oh = std::max(outH, 1);
    float sc = std::clamp(S.renderScale, 0.5f, 1.f);
    int w = std::max(1, int(std::lround(ow * sc))), h = std::max(1, int(std::lround(oh * sc)));
    int nb = std::clamp(S.bloomLevels, 2, 8);
    if (T.w == w && T.h == h && T.ow == ow && T.oh == oh && int(T.bloom.size()) == nb) return;
    destroyTargets();
    T.w = w;
    T.h = h;
    T.ow = ow;
    T.oh = oh;
    T.depth = glu::createTex2D(w, h, GL_DEPTH_COMPONENT32F, 1, GL_NEAREST, GL_NEAREST);
    T.normal = glu::createTex2D(w, h, GL_RG16F, 1, GL_NEAREST, GL_NEAREST);
    T.velocity = glu::createTex2D(w, h, GL_RG16F, 1, GL_NEAREST, GL_NEAREST);
    T.hdr = glu::createTex2D(w, h, GL_R11F_G11F_B10F);
    T.fboPre = glu::createFbo(T.normal, T.velocity, T.depth);
    T.fboLit = glu::createFbo(T.hdr, 0, T.depth);
    int hw = (w + 1) / 2, hh = (h + 1) / 2;
    for (int i = 0; i < 2; ++i) {
        T.ao[i] = glu::createTex2D(hw, hh, GL_RG16F, 1, GL_NEAREST, GL_NEAREST);
        T.fboAo[i] = glu::createFbo(T.ao[i], 0, 0);
        T.hist[i] = glu::createTex2D(w, h, GL_RGBA16F);
        T.fboHist[i] = glu::createFbo(T.hist[i], 0, 0);
        T.expo[i] = glu::createTex2D(1, 1, GL_R32F, 1, GL_NEAREST, GL_NEAREST);
        T.fboExpo[i] = glu::createFbo(T.expo[i], 0, 0);
    }
    int bw = hw, bh = hh;
    for (int i = 0; i < nb; ++i) {
        GLuint t = glu::createTex2D(bw, bh, GL_R11F_G11F_B10F);
        T.bloom.push_back(t);
        T.fboBloom.push_back(glu::createFbo(t, 0, 0));
        T.bloomSize.push_back({bw, bh});
        bw = std::max(1, bw / 2);
        bh = std::max(1, bh / 2);
    }
    T.lumLevels = glu::mipCount(64, 32);
    T.lum = glu::createTex2D(64, 32, GL_R16F, T.lumLevels, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
    T.fboLum = glu::createFbo(T.lum, 0, 0);
    T.mask = glu::createTex2D(ow, oh, GL_RGBA8);
    T.fboMask = glu::createFbo(T.mask, 0, 0);
    int qw = std::max(1, ow / 4), qh = std::max(1, oh / 4);
    for (int i = 0; i < 2; ++i) {
        T.maskBlur[i] = glu::createTex2D(qw, qh, GL_RGBA8);
        T.fboMaskBlur[i] = glu::createFbo(T.maskBlur[i], 0, 0);
    }
    T.ldr = glu::createTex2D(ow, oh, GL_RGBA8);
    T.fboLdr = glu::createFbo(T.ldr, 0, 0);
    T.histValid = false;
    T.expoValid = false;
    LOGI("Renderer: cele %dx%d (wyjscie %dx%d)", w, h, ow, oh);
}

void Renderer::Impl::ensureShadowMaps() {
    int res = S.shadows ? std::clamp(S.shadowResolution, 256, 8192) : 16;
    if (res != shadowRes) {
        if (shadowTex) glDeleteTextures(1, &shadowTex);
        for (auto& f : shadowFbo) glu::destroyFbo(f);
        glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &shadowTex);
        glTextureStorage3D(shadowTex, 1, GL_DEPTH_COMPONENT32F, res, res, 4);
        glTextureParameteri(shadowTex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(shadowTex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(shadowTex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTextureParameteri(shadowTex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        float border[4] = {1, 1, 1, 1};
        glTextureParameterfv(shadowTex, GL_TEXTURE_BORDER_COLOR, border);
        glTextureParameteri(shadowTex, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTextureParameteri(shadowTex, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        for (int i = 0; i < 4; ++i) {
            glCreateFramebuffers(1, &shadowFbo[i]);
            glNamedFramebufferTextureLayer(shadowFbo[i], GL_DEPTH_ATTACHMENT, shadowTex, 0, i);
            glNamedFramebufferDrawBuffer(shadowFbo[i], GL_NONE);
            glNamedFramebufferReadBuffer(shadowFbo[i], GL_NONE);
        }
        shadowRes = res;
    }
    int sres = S.spotShadows ? std::clamp(S.spotShadowResolution, 128, 4096) : 16;
    if (sres != spotRes) {
        if (spotTex) glDeleteTextures(1, &spotTex);
        for (auto& f : spotFbo) glu::destroyFbo(f);
        glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &spotTex);
        glTextureStorage3D(spotTex, 1, GL_DEPTH_COMPONENT32F, sres, sres, kMaxSpotShadows);
        glTextureParameteri(spotTex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(spotTex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(spotTex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(spotTex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(spotTex, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTextureParameteri(spotTex, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        for (int i = 0; i < kMaxSpotShadows; ++i) {
            glCreateFramebuffers(1, &spotFbo[i]);
            glNamedFramebufferTextureLayer(spotFbo[i], GL_DEPTH_ATTACHMENT, spotTex, 0, i);
            glNamedFramebufferDrawBuffer(spotFbo[i], GL_NONE);
            glNamedFramebufferReadBuffer(spotFbo[i], GL_NONE);
        }
        spotRes = sres;
    }
}

void Renderer::Impl::uploadMaterialsIfDirty() {
    if (materials.empty()) {
        MaterialDesc d;
        d.name = "default";
        MatRec mr;
        mr.desc = d;
        mr.texSet = texSetFor(d);
        materials.push_back(mr);
        gpuMaterials.push_back(packMaterial(d));
        materialsDirty = true;
    }
    if (materialsDirty) {
        size_t bytes = gpuMaterials.size() * sizeof(GpuMaterial);
        if (bytes > materialsCap) {
            materialsCap = bytes * 2;
            glNamedBufferData(ssboMaterials, GLsizeiptr(materialsCap), nullptr, GL_DYNAMIC_DRAW);
        }
        glNamedBufferSubData(ssboMaterials, 0, GLsizeiptr(bytes), gpuMaterials.data());
        materialsDirty = false;
    }
    if (instancesDirty) {
        size_t bytes = std::max<size_t>(instances.size(), 1) * sizeof(glm::mat4);
        if (bytes > instancesCap) {
            instancesCap = bytes;
            glNamedBufferData(ssboInstances, GLsizeiptr(bytes), nullptr, GL_STATIC_DRAW);
        }
        if (!instances.empty()) glNamedBufferSubData(ssboInstances, 0, GLsizeiptr(instances.size() * sizeof(glm::mat4)), instances.data());
        instancesDirty = false;
    }
}

// ---------------------------------------------------------------------------
void Renderer::Impl::renderFrame() {
    timerBeginFrame();
    timerMark("cpu->gpu");
    if (acmrTris > 0.0 && frameIndex == 0)
        LOGI("Optymalizacja siatek: ACMR %.3f -> %.3f (%.2fM trojkatow)", acmrBefore / acmrTris, acmrAfter / acmrTris, acmrTris / 1e6);
    ensureTargets();
    ensureShadowMaps();
    uploadMaterialsIfDirty();
    computeSun();
    const int W = T.w, H = T.h;

    // ---------------- kamera ----------------
    float projNear = 0.05f;
    glm::mat4 view = cam.view;
    glm::mat4 projStd = cam.proj;
    glm::mat4 projRev = reverseZ(projStd, projNear);
    glm::vec2 jit(0.f);
    bool useTaa = S.taa;
    if (useTaa) {
        int ji = int(frameIndex % 8) + 1;
        jit = glm::vec2(halton(ji, 2) - 0.5f, halton(ji, 3) - 0.5f);
    }
    glm::vec2 jitNdc = jit * glm::vec2(2.f / W, 2.f / H);
    glm::mat4 projJ = projRev;
    if (std::abs(projRev[2][3] + 1.f) < 1e-4f) {
        projJ[2][0] -= jitNdc.x;
        projJ[2][1] -= jitNdc.y;
    } else {
        projJ[3][0] += jitNdc.x;
        projJ[3][1] += jitNdc.y;
    }
    glm::mat4 viewProj = projJ * view;
    glm::mat4 viewProjNJ = projRev * view;
    if (!havePrev) prevViewProjNJ = viewProjNJ;
    glm::mat4 invView = glm::inverse(view);
    glm::vec3 camPos = glm::vec3(invView[3]);
    glm::vec3 camFwd = -glm::vec3(invView[2]);

    // ---------------- culling ----------------
    Frustum fr;
    fr.fromMatrix(projStd * view);
    std::vector<uint32_t> opaqueIdx, blendIdx, maskIdx;
    opaqueIdx.reserve(items.size());
    const float smallCull = S.smallObjectCull;
    for (uint32_t i = 0; i < items.size(); ++i) {
        DrawItem& it = items[i];
        const MatRec& mr = materials[it.mat];
        it.viewDepth = glm::dot(it.center - camPos, camFwd);
        bool vis = fr.sphere(it.center, it.radius);
        if (vis && it.highlight) maskIdx.push_back(i);
        if (vis && smallCull > 0.f && !it.highlight) {
            float d = glm::length(it.center - camPos);
            if (d > it.radius && it.radius < d * smallCull) vis = false;
        }
        it.visible = vis;
        if (!vis) continue;
        (mr.blend ? blendIdx : opaqueIdx).push_back(i);
    }

    // ---------------- objetosci wnetrz: obiekty calkowicie wewnatrz objetosci, w ktorej nie ma kamery,
    // nie rzucaja cieni do kaskad >= 1 (zamkniete pudlo i tak rzuca cien) ----------------
    std::vector<uint8_t> enclosed(items.size(), 0);
    if (!volumes.empty()) {
        uint32_t camIn = 0;
        for (size_t v = 0; v < volumes.size(); ++v) {
            glm::vec3 q = glm::vec3(volumes[v].first * glm::vec4(camPos, 1.f));
            if (std::abs(q.x) < 1.f && std::abs(q.y) < 1.f && std::abs(q.z) < 1.f) camIn |= 1u << v;
        }
        for (size_t v = 0; v < volumes.size(); ++v) {
            if (camIn & (1u << v)) continue;
            const glm::mat4& inv = volumes[v].first;
            for (size_t i = 0; i < items.size(); ++i) {
                if (enclosed[i] || (gpuDraws[i].flags & DF_INSTANCED)) continue;
                // szybki test sfery srodka, potem 8 naroznikow AABB siatki
                glm::vec3 q = glm::vec3(inv * glm::vec4(items[i].center, 1.f));
                if (std::abs(q.x) > 1.f || std::abs(q.y) > 1.f || std::abs(q.z) > 1.f) continue;
                const AABB& b = meshes[items[i].mesh].bounds;
                glm::mat4 M = inv * gpuDraws[i].model;
                bool in = true;
                for (int k = 0; k < 8 && in; ++k) {
                    glm::vec3 p((k & 1) ? b.max.x : b.min.x, (k & 2) ? b.max.y : b.min.y, (k & 4) ? b.max.z : b.min.z);
                    glm::vec3 w = glm::vec3(M * glm::vec4(p, 1.f));
                    in = std::abs(w.x) <= 1.f && std::abs(w.y) <= 1.f && std::abs(w.z) <= 1.f;
                }
                if (in) enclosed[i] = 1;
            }
        }
    }

    // ---------------- kaskady cieni ----------------
    int nc = S.shadows ? std::clamp(S.shadowCascades, 1, 4) : 0;
    glm::vec4 splits(1e9f), texels(1.f);
    glm::vec3 L = glm::length(env.sunDirection) > 1e-6f ? glm::normalize(env.sunDirection) : glm::vec3(0, 1, 0);
    if (sunVisible <= 0.f) nc = 0;
    if (glm::dot(L, cascSunDir) < 0.99999f || shadowRes != cascResPrev) cascValid = false;
    glm::mat4 lightViews[4];
    float cascR[4] = {};
    bool cascadeUpdate[4] = {true, true, true, true};
    if (S.shadowStagger && cascValid && nc == cascCountPrev) {
        // dalekie kaskady na zmiane (co druga klatka) - stabilne dzieki przyciaganiu do teksli
        if (nc >= 3) cascadeUpdate[2] = (frameIndex & 1) == 0;
        if (nc >= 4) cascadeUpdate[3] = (frameIndex & 1) == 1;
    }
    if (nc > 0) {
        float n = std::max(projNear, 0.1f), f = std::max(S.shadowDistance, n + 1.f);
        float tanX = 1.f / projStd[0][0], tanY = 1.f / projStd[1][1];
        float k2 = tanX * tanX + tanY * tanY;
        glm::vec3 up = std::abs(L.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        glm::mat4 lightRot = glm::lookAt(glm::vec3(0.f), -L, up);
        float prev = n;
        for (int c = 0; c < nc; ++c) {
            float t = float(c + 1) / float(nc);
            float lg = n * std::pow(f / n, t), un = n + (f - n) * t;
            float sp = S.cascadeLambda * lg + (1.f - S.cascadeLambda) * un;
            if (c == nc - 1) sp = f;
            splits[c] = sp;
            float z0 = prev, z1 = sp;
            float zc = (1.f + k2) * (z1 + z0) * 0.5f;
            float r;
            if (zc >= z1) {
                zc = z1;
                r = z1 * std::sqrt(k2);
            } else {
                r = std::sqrt((z1 - zc) * (z1 - zc) + z1 * z1 * k2);
            }
            r = std::ceil(r * 16.f) / 16.f;
            glm::vec3 centerW = glm::vec3(invView * glm::vec4(0.f, 0.f, -zc, 1.f));
            glm::vec3 cLS = glm::vec3(lightRot * glm::vec4(centerW, 1.f));
            float texel = 2.f * r / float(shadowRes);
            cLS.x = std::floor(cLS.x / texel) * texel;
            cLS.y = std::floor(cLS.y / texel) * texel;
            glm::mat4 lv = glm::translate(glm::mat4(1.f), -cLS) * lightRot;
            float back = r + 120.f;
            glm::mat4 lp = glm::orthoRH_ZO(-r, r, -r, r, -back, r);
            if (cascadeUpdate[c]) {
                cascadeVP[c] = lp * lv;
                cascadeLV[c] = lv;
            }
            lightViews[c] = cascadeLV[c];
            cascR[c] = r;
            texels[c] = texel;
            ubo.shadowMat[c] = kBiasXY * cascadeVP[c];
            prev = sp;
        }
    }

    // ---------------- swiatla + klastry ----------------
    struct Cand {
        GpuLight g;
        glm::vec3 c;
        float r, score;
        bool spot, shadow;
        const SpotLight* sl;
    };
    std::vector<Cand> cands;
    cands.reserve(pointLights.size() + spotLights.size());
    for (const PointLight& p : pointLights) {
        if (p.range <= 0.f || p.intensity <= 0.f || !fr.sphere(p.position, p.range)) continue;
        Cand cd;
        cd.g.posRange = glm::vec4(p.position, p.range);
        cd.g.colorType = glm::vec4(p.color * p.intensity, 0.f);
        cd.g.dirShadow = glm::vec4(0, -1, 0, -1.f);
        cd.g.spot = glm::vec4(0.f);
        cd.c = p.position;
        cd.r = p.range;
        cd.score = std::max(glm::length(p.position - camPos) - p.range, 0.f) / std::sqrt(p.intensity);
        cd.spot = false;
        cd.shadow = false;
        cd.sl = nullptr;
        cands.push_back(cd);
    }
    for (const SpotLight& s : spotLights) {
        if (s.range <= 0.f || s.intensity <= 0.f) continue;
        glm::vec3 d = glm::length(s.direction) > 1e-6f ? glm::normalize(s.direction) : glm::vec3(0, 0, -1);
        float outer = std::clamp(s.outerAngle, 0.01f, 1.55f), inner = std::clamp(s.innerAngle, 0.f, outer - 0.001f);
        Cand cd;
        if (outer > 0.785f) {
            cd.c = s.position;
            cd.r = s.range;
        } else {
            float co = std::cos(outer);
            cd.r = s.range / (2.f * co * co);
            cd.c = s.position + d * cd.r;
        }
        if (!fr.sphere(cd.c, cd.r)) continue;
        cd.g.posRange = glm::vec4(s.position, s.range);
        cd.g.colorType = glm::vec4(s.color * s.intensity, 1.f);
        cd.g.dirShadow = glm::vec4(d, -1.f);
        float co = std::cos(outer), ci = std::cos(inner);
        cd.g.spot = glm::vec4(co, 1.f / std::max(ci - co, 1e-4f), 0.f, 0.f);
        cd.score = std::max(glm::length(cd.c - camPos) - cd.r, 0.f) / std::sqrt(s.intensity);
        cd.spot = true;
        cd.shadow = s.castShadow;
        cd.sl = &s;
        cands.push_back(cd);
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    if (cands.size() > size_t(kMaxLights)) cands.resize(kMaxLights);
    spotCount = 0;
    std::vector<GpuLight> glights(cands.size());
    for (size_t i = 0; i < cands.size(); ++i) {
        Cand& cd = cands[i];
        if (cd.spot && cd.shadow && S.spotShadows && spotCount < kMaxSpotShadows) {
            const SpotLight& s = *cd.sl;
            glm::vec3 d = glm::vec3(cd.g.dirShadow);
            glm::vec3 up = std::abs(d.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
            float fov = std::min(2.f * std::clamp(s.outerAngle, 0.01f, 1.4f) + 0.05f, 3.0f);
            spotVP[spotCount] = glm::perspectiveRH_ZO(fov, 1.f, 0.15f, s.range) * glm::lookAt(s.position, s.position + d, up);
            ubo.spotShadowMat[spotCount] = kBiasXY * spotVP[spotCount];
            cd.g.dirShadow.w = float(spotCount);
            ++spotCount;
        }
        glights[i] = cd.g;
    }
    std::vector<glm::uvec2> clusters(size_t(kClusterX) * kClusterY * kClusterZ, glm::uvec2(0u));
    const float czScale = float(kClusterZ) / std::log(kClusterFar / kClusterNear);
    const float czBias = -std::log(kClusterNear) * czScale;
    for (size_t i = 0; i < cands.size(); ++i) {
        glm::vec3 cv = glm::vec3(view * glm::vec4(cands[i].c, 1.f));
        float r = cands[i].r;
        float zmin = -cv.z - r, zmax = -cv.z + r;
        if (zmax < kClusterNear) continue;
        int s0 = std::clamp(int(std::floor(std::log(std::max(zmin, kClusterNear)) * czScale + czBias)), 0, kClusterZ - 1);
        int s1 = std::clamp(int(std::floor(std::log(std::max(zmax, kClusterNear)) * czScale + czBias)), 0, kClusterZ - 1);
        int tx0 = 0, tx1 = kClusterX - 1, ty0 = 0, ty1 = kClusterY - 1;
        if (zmin > projNear * 2.f) {
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (int k = 0; k < 8; ++k) {
                glm::vec3 p = cv + glm::vec3((k & 1) ? r : -r, (k & 2) ? r : -r, (k & 4) ? r : -r);
                p.z = std::min(p.z, -projNear * 2.f);
                glm::vec4 cp = projStd * glm::vec4(p, 1.f);
                glm::vec2 ndc = glm::vec2(cp) / cp.w;
                lo = glm::min(lo, ndc);
                hi = glm::max(hi, ndc);
            }
            if (hi.x < -1.f || lo.x > 1.f || hi.y < -1.f || lo.y > 1.f) continue;
            tx0 = std::clamp(int(std::floor((lo.x * 0.5f + 0.5f) * kClusterX)), 0, kClusterX - 1);
            tx1 = std::clamp(int(std::floor((hi.x * 0.5f + 0.5f) * kClusterX)), 0, kClusterX - 1);
            ty0 = std::clamp(int(std::floor((lo.y * 0.5f + 0.5f) * kClusterY)), 0, kClusterY - 1);
            ty1 = std::clamp(int(std::floor((hi.y * 0.5f + 0.5f) * kClusterY)), 0, kClusterY - 1);
        }
        uint32_t bit = 1u << (i & 31);
        int word = int(i >> 5);
        for (int s = s0; s <= s1; ++s)
            for (int y = ty0; y <= ty1; ++y)
                for (int x = tx0; x <= tx1; ++x) clusters[size_t(x + y * kClusterX + s * kClusterX * kClusterY)][word] |= bit;
    }

    // ---------------- pakiety rysowania ----------------
    std::vector<IndirectCmd> cmds;
    cmds.reserve(items.size() * 3);
    int tris = 0;
    auto emit = [&](uint32_t idx) {
        const DrawItem& it = items[idx];
        const MeshRec& mr = meshes[it.mesh];
        cmds.push_back({mr.indexCount, it.instCount, mr.firstIndex, int32_t(mr.baseVertex), idx});
        tris += int(mr.indexCount / 3 * it.instCount);
    };
    auto build = [&](std::vector<uint32_t>& idx, auto keyFn, auto progFn, bool sortDepth, std::vector<Batch>& out) {
        std::vector<std::pair<uint64_t, uint32_t>> keyed(idx.size());
        for (size_t i = 0; i < idx.size(); ++i) keyed[i] = {keyFn(idx[i]), idx[i]};
        if (sortDepth)
            std::sort(keyed.begin(), keyed.end(), [&](auto& a, auto& b) {
                return a.first != b.first ? a.first < b.first : items[a.second].viewDepth < items[b.second].viewDepth;
            });
        else
            std::sort(keyed.begin(), keyed.end(), [](auto& a, auto& b) { return a.first < b.first; });
        size_t i = 0;
        while (i < keyed.size()) {
            Batch b;
            b.key = keyed[i].first;
            const MatRec& mr = materials[items[keyed[i].second].mat];
            b.prog = progFn(mr);
            b.texSet = mr.texSet;
            b.cull = !(mr.desc.doubleSided || mr.desc.shading == Shading::Glass);
            b.cmdOffset = uint32_t(cmds.size());
            size_t j = i;
            while (j < keyed.size() && keyed[j].first == b.key) emit(keyed[j++].second);
            b.cmdCount = uint32_t(j - i);
            out.push_back(b);
            i = j;
        }
    };
    auto dsBit = [&](const MatRec& mr) -> uint64_t { return (mr.desc.doubleSided || mr.desc.shading == Shading::Glass) ? 1u : 0u; };

    // cienie
    std::vector<Batch> shadowBatches[4];
    const glu::Program* pShadow = prog("mesh.vert.glsl", "shadow.frag.glsl", "SHADOW");
    const glu::Program* pShadowMask = prog("mesh.vert.glsl", "shadow.frag.glsl", "SHADOW ALPHA_MASK");
    for (int c = 0; c < nc; ++c) {
        std::vector<uint32_t> idx;
        float r = cascR[c], minR = texels[c] * (c == 0 ? 1.5f : c == 1 ? 4.f : 8.f);
        if (!cascadeUpdate[c]) continue;
        for (uint32_t i = 0; i < items.size(); ++i) {
            const DrawItem& it = items[i];
            const MatRec& mr = materials[it.mat];
            if (!it.castShadow || mr.blend || mr.noCast) continue;
            if (it.radius < minR || (c > 0 && enclosed[i])) continue;
            glm::vec3 p = glm::vec3(lightViews[c] * glm::vec4(it.center, 1.f));
            if (std::abs(p.x) > r + it.radius || std::abs(p.y) > r + it.radius || p.z < -r - it.radius) continue;
            idx.push_back(i);
        }
        build(
            idx, [&](uint32_t i) { const MatRec& mr = materials[items[i].mat]; return mr.mask ? (uint64_t(1) << 40) | mr.texSet : 0; },
            [&](const MatRec& mr) { return mr.mask ? pShadowMask : pShadow; }, false, shadowBatches[c]);
        for (auto& b : shadowBatches[c]) b.cull = false;
    }
    std::vector<Batch> spotBatches[kMaxSpotShadows];
    for (int s = 0; s < spotCount; ++s) {
        Frustum sf;
        sf.fromMatrix(spotVP[s]);
        std::vector<uint32_t> idx;
        for (uint32_t i = 0; i < items.size(); ++i) {
            const DrawItem& it = items[i];
            if (!it.castShadow || materials[it.mat].blend || !sf.sphere(it.center, it.radius)) continue;
            idx.push_back(i);
        }
        build(
            idx, [&](uint32_t i) { const MatRec& mr = materials[items[i].mat]; return mr.mask ? (uint64_t(1) << 40) | mr.texSet : 0; },
            [&](const MatRec& mr) { return mr.mask ? pShadowMask : pShadow; }, false, spotBatches[s]);
        for (auto& b : spotBatches[s]) b.cull = false;
    }
    // prepass
    std::vector<Batch> preBatches, litBatches, transBatches, maskBatches;
    const glu::Program* pPre = prog("mesh.vert.glsl", "prepass.frag.glsl", "PREPASS");
    const glu::Program* pPreMask = prog("mesh.vert.glsl", "prepass.frag.glsl", "PREPASS ALPHA_MASK");
    build(
        opaqueIdx,
        [&](uint32_t i) { const MatRec& mr = materials[items[i].mat]; return (uint64_t(mr.mask) << 41) | (dsBit(mr) << 40) | mr.texSet; },
        [&](const MatRec& mr) { return mr.mask ? pPreMask : pPre; }, true, preBatches);
    // oswietlenie
    auto litProg = [&](const MatRec& mr) {
        return prog("mesh.vert.glsl", "lit.frag.glsl", "SHADING=" + std::to_string(int(mr.desc.shading)));
    };
    build(
        opaqueIdx,
        [&](uint32_t i) {
            const MatRec& mr = materials[items[i].mat];
            return (uint64_t(mr.desc.shading) << 44) | (dsBit(mr) << 40) | mr.texSet;
        },
        litProg, false, litBatches);
    // przezroczyste: od tylu do przodu, laczone kolejne o tym samym stanie
    std::sort(blendIdx.begin(), blendIdx.end(), [&](uint32_t a, uint32_t b) { return items[a].viewDepth > items[b].viewDepth; });
    for (size_t i = 0; i < blendIdx.size();) {
        const MatRec& mr = materials[items[blendIdx[i]].mat];
        Batch b;
        b.key = (uint64_t(mr.desc.shading) << 44) | (dsBit(mr) << 40) | mr.texSet;
        b.prog = prog("mesh.vert.glsl", "lit.frag.glsl", "TRANSPARENT SHADING=" + std::to_string(int(mr.desc.shading)));
        b.texSet = mr.texSet;
        b.cull = !(mr.desc.doubleSided || mr.desc.shading == Shading::Glass);
        b.cmdOffset = uint32_t(cmds.size());
        size_t j = i;
        while (j < blendIdx.size()) {
            const MatRec& m2 = materials[items[blendIdx[j]].mat];
            uint64_t k2 = (uint64_t(m2.desc.shading) << 44) | (dsBit(m2) << 40) | m2.texSet;
            if (k2 != b.key) break;
            emit(blendIdx[j++]);
        }
        b.cmdCount = uint32_t(j - i);
        transBatches.push_back(b);
        i = j;
    }
    // maska podswietlen
    const glu::Program* pMask = prog("mesh.vert.glsl", "mask.frag.glsl", "MASK");
    build(
        maskIdx, [&](uint32_t i) { return dsBit(materials[items[i].mat]); }, [&](const MatRec&) { return pMask; }, false,
        maskBatches);
    for (auto& b : maskBatches) b.cull = false;

    // ---------------- UBO ----------------
    FrameUBO& U = ubo;
    U.view = view;
    U.proj = projJ;
    U.viewProj = viewProj;
    U.invView = invView;
    U.invProj = glm::inverse(projJ);
    U.invViewProj = glm::inverse(viewProj);
    U.viewProjNJ = viewProjNJ;
    U.prevViewProjNJ = prevViewProjNJ;
    for (size_t i = 0; i < volumes.size(); ++i) {
        U.volumes[i] = volumes[i].first;
        U.volParams[i] = glm::vec4(volumes[i].second, 0.f, 0.f);
    }
    U.cascadeSplits = splits;
    U.cascadeTexel = texels;
    U.shadowParams = glm::vec4(float(std::clamp(S.shadowPcfTaps, 1, 32)), S.shadowSoftness / float(shadowRes), float(nc),
                               nc > 0 ? splits[nc - 1] : 0.f);
    U.camPos = glm::vec4(camPos, time);
    U.sunDir = glm::vec4(L, sunVisible);
    U.sunColor = glm::vec4(sunIllum, env.skyIntensity);
    U.fogParams = glm::vec4(env.fogDensity, 0.0035f, 0.f, S.fog ? 1.f : 0.f);
    U.screen = glm::vec4(float(W), float(H), 1.f / float(W), 1.f / float(H));
    U.jitter = glm::vec4(jitNdc, float(T.ow), float(T.oh));
    float baseExposure = kBaseExposure * std::exp2(env.exposureEV);
    U.misc = glm::vec4(float(frameIndex % 1024), std::clamp(env.cloudCover, 0.f, 1.f), baseExposure, S.ssaoStrength);
    U.cluster = glm::vec4(float(kClusterX), float(kClusterY), float(kClusterZ), float(cands.size()));
    U.clusterZ = glm::vec4(czScale, czBias, projNear, 0.f);
    U.flags = glm::vec4(S.ssao ? 1.f : 0.f, nc > 0 ? 1.f : 0.f, S.debugCascades ? 1.f : 0.f, (S.cloudShadows && S.clouds) ? 1.f : 0.f);
    U.skyParams = glm::vec4(env.turbidity, time, std::exp2(-0.6f * std::max(env.exposureEV, 0.f)), float(prefLevels - 1));
    U.counts = glm::vec4(float(volumes.size()), float(spotCount), float(S.debugView), 0.f);
    U.cloudSun = glm::vec4(cloudSun, 0.f);
    glNamedBufferSubData(uboFrame, 0, sizeof(FrameUBO), &U);

    // ---------------- upload ----------------
    {
        size_t bytes = std::max<size_t>(gpuDraws.size(), 1) * sizeof(GpuDraw);
        if (bytes > drawsCap) {
            drawsCap = bytes * 3 / 2;
            glNamedBufferData(ssboDraws, GLsizeiptr(drawsCap), nullptr, GL_STREAM_DRAW);
        } else {
            glInvalidateBufferData(ssboDraws);
        }
        if (!gpuDraws.empty()) glNamedBufferSubData(ssboDraws, 0, GLsizeiptr(gpuDraws.size() * sizeof(GpuDraw)), gpuDraws.data());
        size_t cb = std::max<size_t>(cmds.size(), 1) * sizeof(IndirectCmd);
        if (cb > indirectCap) {
            indirectCap = cb * 3 / 2;
            glNamedBufferData(indirectBuf, GLsizeiptr(indirectCap), nullptr, GL_STREAM_DRAW);
        } else {
            glInvalidateBufferData(indirectBuf);
        }
        if (!cmds.empty()) glNamedBufferSubData(indirectBuf, 0, GLsizeiptr(cmds.size() * sizeof(IndirectCmd)), cmds.data());
        if (!glights.empty()) glNamedBufferSubData(ssboLights, 0, GLsizeiptr(glights.size() * sizeof(GpuLight)), glights.data());
        glNamedBufferSubData(ssboClusters, 0, GLsizeiptr(clusters.size() * sizeof(glm::uvec2)), clusters.data());
    }
    st.triangles = tris;

    // ---------------- stan globalny ----------------
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, uboFrame);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ssboLights);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, ssboClusters);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, ssboMaterials);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, ssboDraws);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, ssboInstances);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, indirectBuf);
    glBindTextureUnit(14, noiseTex);
    glBindTextureUnit(13, detailTex);

    timerMark("env");
    updateEnvironment(false);

    auto drawBatches = [&](const std::vector<Batch>& bs, bool bindTex) {
        glBindVertexArray(vao);
        const glu::Program* cur = nullptr;
        int cullState = -1;
        uint32_t curTs = ~0u;
        for (const Batch& b : bs) {
            if (!b.prog || b.cmdCount == 0) continue;
            if (b.prog != cur) {
                glUseProgram(b.prog->id);
                cur = b.prog;
            }
            if (int(b.cull) != cullState) {
                if (b.cull) glEnable(GL_CULL_FACE);
                else glDisable(GL_CULL_FACE);
                cullState = int(b.cull);
            }
            if (bindTex && b.texSet != curTs) {
                bindTexSet(b.texSet);
                curTs = b.texSet;
            }
            glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, (const void*)(uintptr_t(b.cmdOffset) * sizeof(IndirectCmd)),
                                        GLsizei(b.cmdCount), sizeof(IndirectCmd));
            st.drawCalls += int(b.cmdCount);
        }
    };
    auto fullscreen = [&]() {
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    };

    // ---------------- cienie ----------------
    timerMark("shadows");
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_DEPTH_CLAMP);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 2.f);
    glCullFace(GL_BACK);
    glViewport(0, 0, shadowRes, shadowRes);
    const float one = 1.f;
    for (int c = 0; c < nc; ++c) {
        if (!cascadeUpdate[c]) continue;
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo[c]);
        glClearNamedFramebufferfv(shadowFbo[c], GL_DEPTH, 0, &one);
        if (pShadow) pShadow->setMat4("uLightViewProj", cascadeVP[c]);
        if (pShadowMask) pShadowMask->setMat4("uLightViewProj", cascadeVP[c]);
        drawBatches(shadowBatches[c], true);
    }
    glDisable(GL_DEPTH_CLAMP);
    cascValid = nc > 0;
    cascCountPrev = nc;
    cascSunDir = L;
    cascResPrev = shadowRes;
    if (spotCount > 0) {
        glViewport(0, 0, spotRes, spotRes);
        glPolygonOffset(1.5f, 4.f);
        for (int s = 0; s < spotCount; ++s) {
            glBindFramebuffer(GL_FRAMEBUFFER, spotFbo[s]);
            glClearNamedFramebufferfv(spotFbo[s], GL_DEPTH, 0, &one);
            if (pShadow) pShadow->setMat4("uLightViewProj", spotVP[s]);
            if (pShadowMask) pShadowMask->setMat4("uLightViewProj", spotVP[s]);
            drawBatches(spotBatches[s], true);
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL);

    // ---------------- prepass ----------------
    timerMark("prepass");
    glViewport(0, 0, W, H);
    glBindFramebuffer(GL_FRAMEBUFFER, T.fboPre);
    const float zero = 0.f;
    const float zeros4[4] = {0, 0, 0, 0};
    glClearNamedFramebufferfv(T.fboPre, GL_DEPTH, 0, &zero);
    glClearNamedFramebufferfv(T.fboPre, GL_COLOR, 0, zeros4);
    glClearNamedFramebufferfv(T.fboPre, GL_COLOR, 1, zeros4);
    glDepthFunc(GL_GREATER);
    glDepthMask(GL_TRUE);
    drawBatches(preBatches, true);

    // ---------------- SSAO ----------------
    timerMark("ssao");
    GLuint aoTex = whiteTex;
    if (S.ssao) {
        const glu::Program* pAO = prog("fullscreen.vert.glsl", "ssao.frag.glsl");
        const glu::Program* pBlur = prog("fullscreen.vert.glsl", "ssao_blur.frag.glsl");
        if (pAO && pBlur) {
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            int hw = (W + 1) / 2, hh = (H + 1) / 2;
            glViewport(0, 0, hw, hh);
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboAo[0]);
            glUseProgram(pAO->id);
            pAO->set4f("uAO", glm::vec4(S.ssaoRadius, float(std::clamp(S.ssaoSlices, 1, 4)), float(std::clamp(S.ssaoSteps, 2, 8)),
                                        0.12f * float(H)));
            glBindTextureUnit(0, T.depth);
            glBindTextureUnit(1, T.normal);
            fullscreen();
            glUseProgram(pBlur->id);
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboAo[1]);
            pBlur->set2f("uDir", 1.f, 0.f);
            pBlur->set1f("uPower", 1.f);
            glBindTextureUnit(0, T.ao[0]);
            fullscreen();
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboAo[0]);
            pBlur->set2f("uDir", 0.f, 1.f);
            pBlur->set1f("uPower", 1.f);
            glBindTextureUnit(0, T.ao[1]);
            fullscreen();
            aoTex = T.ao[0];
        }
    }

    // ---------------- oswietlenie ----------------
    timerMark("opaque");
    glViewport(0, 0, W, H);
    glBindFramebuffer(GL_FRAMEBUFFER, T.fboLit);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    glBindTextureUnit(5, shadowTex);
    glBindTextureUnit(6, irrCube);
    glBindTextureUnit(7, prefCube);
    glBindTextureUnit(8, brdfLut);
    glBindTextureUnit(9, aoTex);
    glBindTextureUnit(10, skyCube);
    glBindTextureUnit(11, spotTex);
    drawBatches(litBatches, true);

    // ---------------- niebo ----------------
    timerMark("sky");
    if (const glu::Program* pSky = prog("fullscreen.vert.glsl", "sky.frag.glsl")) {
        glDisable(GL_CULL_FACE);
        glUseProgram(pSky->id);
        pSky->set1f("uClouds", S.clouds ? 1.f : 0.f);
        fullscreen();
    }

    // ---------------- przezroczyste ----------------
    timerMark("transparent");
    if (!transBatches.empty()) {
        glDepthFunc(GL_GEQUAL);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_SRC1_COLOR);
        drawBatches(transBatches, true);
        glDisable(GL_BLEND);
    }
    if (!lines.empty()) {
        if (const glu::Program* pl = prog("line.vert.glsl", "line.frag.glsl")) {
            glDepthFunc(GL_GEQUAL);
            glUseProgram(pl->id);
            size_t bytes = lines.size() * sizeof(float);
            glNamedBufferData(lineVbo, GLsizeiptr(bytes), lines.data(), GL_STREAM_DRAW);
            glBindVertexArray(lineVao);
            glDrawArrays(GL_LINES, 0, GLsizei(lines.size() / 7));
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    // ---------------- TAA ----------------
    timerMark("taa");
    GLuint resolved = T.hdr;
    if (useTaa) {
        if (const glu::Program* p = prog("fullscreen.vert.glsl", "taa.frag.glsl")) {
            int cur = T.histIdx ^ 1;
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboHist[cur]);
            glUseProgram(p->id);
            p->set1f("uReset", T.histValid ? 0.f : 1.f);
            p->set1f("uFeedback", 0.9f);
            glBindTextureUnit(0, T.hdr);
            glBindTextureUnit(1, T.hist[T.histIdx]);
            glBindTextureUnit(2, T.velocity);
            glBindTextureUnit(3, T.depth);
            fullscreen();
            T.histIdx = cur;
            T.histValid = true;
            resolved = T.hist[cur];
        }
    } else {
        T.histValid = false;
    }

    // ---------------- bloom + ekspozycja ----------------
    timerMark("bloom");
    int nb = int(T.bloom.size());
    const glu::Program* pDown = prog("fullscreen.vert.glsl", "bloom_down.frag.glsl");
    const glu::Program* pUp = prog("fullscreen.vert.glsl", "bloom_up.frag.glsl");
    const glu::Program* pLum = prog("fullscreen.vert.glsl", "lum.frag.glsl");
    const glu::Program* pExp = prog("fullscreen.vert.glsl", "exposure.frag.glsl");
    bool bloomOn = S.bloom && pDown && pUp;
    if (bloomOn || S.autoExposure) {
        if (pDown) {
            glUseProgram(pDown->id);
            int lv = bloomOn ? nb : std::min(nb, 3);
            for (int i = 0; i < lv; ++i) {
                GLuint src = i == 0 ? resolved : T.bloom[i - 1];
                glm::vec2 ss = i == 0 ? glm::vec2(W, H) : glm::vec2(T.bloomSize[i - 1]);
                glBindFramebuffer(GL_FRAMEBUFFER, T.fboBloom[i]);
                glViewport(0, 0, T.bloomSize[i].x, T.bloomSize[i].y);
                pDown->set2f("uSrcTexel", 1.f / ss.x, 1.f / ss.y);
                pDown->set1f("uKaris", i == 0 ? 1.f : 0.f);
                glBindTextureUnit(0, src);
                fullscreen();
            }
        }
    }
    // luminancja (przed upsamplingiem, z poziomu 2)
    GLuint expoTex = 0;
    {
        int cur = T.expoIdx ^ 1;
        if (pLum && pExp) {
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboLum);
            glViewport(0, 0, 64, 32);
            glUseProgram(pLum->id);
            glBindTextureUnit(0, (bloomOn || S.autoExposure) && nb > 2 ? T.bloom[2] : resolved);
            fullscreen();
            glGenerateTextureMipmap(T.lum);
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboExpo[cur]);
            glViewport(0, 0, 1, 1);
            glUseProgram(pExp->id);
            pExp->set1f("uBase", baseExposure);
            pExp->set1f("uAuto", S.autoExposure ? 1.f : 0.f);
            pExp->set1f("uDt", std::max(dt, 0.f));
            pExp->set1f("uReset", T.expoValid ? 0.f : 1.f);
            pExp->set1f("uMaxLod", float(T.lumLevels - 1));
            glBindTextureUnit(0, T.lum);
            glBindTextureUnit(1, T.expo[T.expoIdx]);
            fullscreen();
            T.expoIdx = cur;
            T.expoValid = true;
            expoTex = T.expo[cur];
        }
    }
    if (bloomOn) {
        glUseProgram(pUp->id);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = nb - 1; i >= 1; --i) {
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboBloom[i - 1]);
            glViewport(0, 0, T.bloomSize[i - 1].x, T.bloomSize[i - 1].y);
            pUp->set2f("uSrcTexel", 1.f / float(T.bloomSize[i].x), 1.f / float(T.bloomSize[i].y));
            pUp->set1f("uRadius", 1.f);
            pUp->set1f("uWeight", 1.f);
            glBindTextureUnit(0, T.bloom[i]);
            fullscreen();
        }
        glDisable(GL_BLEND);
    }

    // ---------------- maska podswietlen ----------------
    timerMark("highlight");
    bool haveMask = false;
    if (!maskBatches.empty() && pMask) {
        glBindFramebuffer(GL_FRAMEBUFFER, T.fboMask);
        glViewport(0, 0, T.ow, T.oh);
        glClearNamedFramebufferfv(T.fboMask, GL_COLOR, 0, zeros4);
        glEnable(GL_BLEND);
        glBlendEquation(GL_MAX);
        glBlendFunc(GL_ONE, GL_ONE);
        pMask->setMat4("uMaskViewProj", viewProjNJ);
        glBindTextureUnit(12, T.depth);
        drawBatches(maskBatches, false);
        glBlendEquation(GL_FUNC_ADD);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        if (const glu::Program* pb = prog("fullscreen.vert.glsl", "mask_blur.frag.glsl")) {
            int qw = std::max(1, T.ow / 4), qh = std::max(1, T.oh / 4);
            glViewport(0, 0, qw, qh);
            glUseProgram(pb->id);
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboMaskBlur[0]);
            pb->set2f("uTexelDir", 1.4f / float(qw), 0.f);
            glBindTextureUnit(0, T.mask);
            fullscreen();
            glBindFramebuffer(GL_FRAMEBUFFER, T.fboMaskBlur[1]);
            pb->set2f("uTexelDir", 0.f, 1.4f / float(qh));
            glBindTextureUnit(0, T.maskBlur[0]);
            fullscreen();
        }
        haveMask = true;
    }

    // ---------------- kompozycja ----------------
    timerMark("post");
    bool fxaa = !useTaa && S.fxaa;
    if (const glu::Program* p = prog("fullscreen.vert.glsl", "final.frag.glsl")) {
        glBindFramebuffer(GL_FRAMEBUFFER, fxaa ? T.fboLdr : 0);
        glViewport(0, 0, T.ow, T.oh);
        glUseProgram(p->id);
        float sharpen = (useTaa || W != T.ow) ? S.sharpen : 0.f;
        p->set4f("uPost", glm::vec4(bloomOn ? S.bloomStrength : 0.f, sharpen, S.vignette ? 0.22f : 0.f, S.filmGrain ? 0.035f : 0.f));
        p->set4f("uGrade", glm::vec4(S.contrast, S.saturation, float(S.tonemapper), haveMask ? 1.f : 0.f));
        p->set4f("uOut", glm::vec4(float(T.ow), float(T.oh), 1.f / float(T.ow), 1.f / float(T.oh)));
        p->set1i("uDebugView", S.debugView >= 1 && S.debugView <= 4 ? S.debugView : 0);
        p->set1f("uLumaAlpha", fxaa ? 1.f : 0.f);
        p->set1f("uBloomNorm", 1.f / float(std::max(nb, 1)));
        glBindTextureUnit(0, resolved);
        glBindTextureUnit(1, bloomOn ? T.bloom[0] : blackTex);
        glBindTextureUnit(2, expoTex ? expoTex : whiteTex);
        glBindTextureUnit(3, haveMask ? T.mask : blackTex);
        glBindTextureUnit(4, haveMask ? T.maskBlur[1] : blackTex);
        GLuint dbg = S.debugView == 1 ? T.normal : S.debugView == 2 ? aoTex : S.debugView == 3 ? T.velocity : T.depth;
        glBindTextureUnit(5, dbg);
        fullscreen();
    }
    if (fxaa) {
        if (const glu::Program* p = prog("fullscreen.vert.glsl", "fxaa.frag.glsl")) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glUseProgram(p->id);
            p->set2f("uTexel", 1.f / float(T.ow), 1.f / float(T.oh));
            glBindTextureUnit(0, T.ldr);
            fullscreen();
        }
    }
    timerMark("end");
    timers.frame++;
    st.gpuMs = timers.total;

    // ---------------- przywrocenie stanu ----------------
    glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, T.ow, T.oh);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    glUseProgram(0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    glActiveTexture(GL_TEXTURE0);

    if (frameIndex < 3 || (frameIndex % 600) == 0) {
        GLenum e = glGetError();
        if (e != GL_NO_ERROR) LOGW("Renderer: blad GL 0x%x (klatka %u)", e, frameIndex);
    }
    prevViewProjNJ = viewProjNJ;
    havePrev = true;
    ++frameIndex;
}

}  // namespace gfx
