// Niebo, atmosfera, chmury -> kostki; IBL (irradiancja + prefiltrowane odbicia), LUT BRDF; kolor slonca.
#include "gfx/renderer_impl.h"
#include "core/log.h"

#include <algorithm>
#include <cmath>

namespace gfx {

namespace {
// Te same stale co shaders/atmosphere.glsl
constexpr double kRg = 6360e3, kRt = 6420e3, kHR = 8000.0, kHM = 1200.0;
const glm::dvec3 kBetaR(5.802e-6, 13.558e-6, 33.1e-6);
const glm::dvec3 kBetaOzone(0.650e-6, 1.881e-6, 0.085e-6);

double mieBeta(double turb) { return 21e-6 * (0.35 + 0.65 * std::max(turb - 1.0, 0.2)); }

bool raySphere(const glm::dvec3& ro, const glm::dvec3& rd, double R, double& t0, double& t1) {
    double b = glm::dot(ro, rd), c = glm::dot(ro, ro) - R * R, h = b * b - c;
    if (h < 0.0) return false;
    h = std::sqrt(h);
    t0 = -b - h;
    t1 = -b + h;
    return true;
}

glm::vec3 transmittance(const glm::dvec3& dir, double turb, double height = 10.0) {
    glm::dvec3 ro(0.0, kRg + height, 0.0);
    double g0 = 0.0, g1 = 0.0;
    if (raySphere(ro, dir, kRg, g0, g1) && g0 > 0.0) return glm::vec3(0.f);
    double t0 = 0.0, t1 = 0.0;
    if (!raySphere(ro, dir, kRt, t0, t1)) return glm::vec3(1.f);
    const int N = 48;
    double ds = t1 / N, odR = 0.0, odM = 0.0;
    for (int i = 0; i < N; ++i) {
        glm::dvec3 p = ro + dir * (ds * (i + 0.5));
        double h = glm::length(p) - kRg;
        odR += std::exp(-h / kHR) * ds;
        odM += std::exp(-h / kHM) * ds;
    }
    glm::dvec3 tau = kBetaR * odR + glm::dvec3(mieBeta(turb) * 1.11 * odM) + kBetaOzone * odR * 0.6;
    return glm::vec3(glm::exp(-tau));
}
}  // namespace

void Renderer::Impl::computeSun() {
    glm::vec3 L = glm::length(env.sunDirection) > 1e-6f ? glm::normalize(env.sunDirection) : glm::vec3(0, 1, 0);
    glm::vec3 Ld = glm::normalize(glm::vec3(L.x, std::max(L.y, 0.002f), L.z));
    float vis = glm::smoothstep(-0.02f, 0.01f, L.y);
    glm::vec3 col = env.sunColor * env.sunIntensity;
    if (S.autoSunColor) {
        glm::vec3 T = transmittance(glm::dvec3(Ld), env.turbidity);
        glm::vec3 Tz = transmittance(glm::dvec3(0, 1, 0), env.turbidity);
        col *= T / glm::max(Tz, glm::vec3(1e-4f));
    }
    sunIllum = col * vis;
    sunVisible = vis;
    // oswietlenie chmur (warstwa ~1.8 km): mniejsza ekstynkcja, slonce widoczne dluzej po zachodzie
    {
        glm::vec3 Lc = glm::normalize(glm::vec3(L.x, std::max(L.y, -0.035f), L.z));
        glm::vec3 Tc = transmittance(glm::dvec3(Lc), env.turbidity, 1800.0);
        glm::vec3 Tz = transmittance(glm::dvec3(0, 1, 0), env.turbidity);
        float vc = glm::smoothstep(-0.05f, -0.01f, L.y);
        cloudSun = env.sunColor * env.sunIntensity * Tc / glm::max(Tz, glm::vec3(1e-4f)) * vc;
    }
}

void Renderer::Impl::createBrdfLut() {
    if (!brdfLut) brdfLut = glu::createTex2D(128, 128, GL_RG16F);
    const glu::Program* p = prog("fullscreen.vert.glsl", "brdf_lut.frag.glsl");
    if (!p) return;
    GLuint fbo = glu::createFbo(brdfLut, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, 128, 128);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glUseProgram(p->id);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glu::destroyFbo(fbo);
}

void Renderer::Impl::updateEnvironment(bool force) {
    if (!skyCube) {
        skyCube = glu::createCube(skySize, GL_RGBA16F, glu::mipCount(skySize, skySize));
        envCube = glu::createCube(envSize, GL_RGBA16F, glu::mipCount(envSize, envSize));
        irrCube = glu::createCube(irrSize, GL_RGBA16F, 1);
        prefCube = glu::createCube(prefSize, GL_RGBA16F, prefLevels);
        glCreateFramebuffers(1, &cubeFbo);
    }
    glm::vec3 L = glm::length(env.sunDirection) > 1e-6f ? glm::normalize(env.sunDirection) : glm::vec3(0, 1, 0);
    bool need = force || !envValid;
    need |= glm::dot(L, envSunDir) < std::cos(glm::radians(0.35f));
    need |= std::abs(env.turbidity - envTurb) > 0.05f;
    need |= std::abs(env.cloudCover - envCloud) > 0.01f;
    need |= std::abs(env.sunIntensity - envSunI) > 0.02f * std::max(envSunI, 0.05f);
    need |= std::abs(env.skyIntensity - envSkyI) > 0.02f * std::max(envSkyI, 0.05f);
    need |= S.clouds != envClouds;
    need |= S.clouds && (time - envTime) > 6.f;   // dryf chmur w odbiciach
    if (!need) return;
    envSunDir = L;
    envTurb = env.turbidity;
    envCloud = env.cloudCover;
    envSunI = env.sunIntensity;
    envSkyI = env.skyIntensity;
    envClouds = S.clouds;
    envTime = time;
    envValid = true;
    ++envUpdates;

    const glu::Program* pSky = prog("fullscreen.vert.glsl", "sky_cube.frag.glsl");
    const glu::Program* pEnv = prog("fullscreen.vert.glsl", "env_cube.frag.glsl");
    const glu::Program* pIrr = prog("fullscreen.vert.glsl", "irradiance.frag.glsl");
    const glu::Program* pPre = prog("fullscreen.vert.glsl", "prefilter.frag.glsl");
    if (!pSky || !pEnv || !pIrr || !pPre) return;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glBindVertexArray(emptyVao);
    glBindFramebuffer(GL_FRAMEBUFFER, cubeFbo);
    auto renderCube = [&](const glu::Program* p, GLuint cube, int size, int level) {
        glViewport(0, 0, size, size);
        glUseProgram(p->id);
        p->set1f("uSize", float(size));
        for (int f = 0; f < 6; ++f) {
            glNamedFramebufferTextureLayer(cubeFbo, GL_COLOR_ATTACHMENT0, cube, level, f);
            glNamedFramebufferDrawBuffer(cubeFbo, GL_COLOR_ATTACHMENT0);
            p->set1i("uFace", f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
    };
    // 1) atmosfera
    pSky->set1f("uSunE", env.sunIntensity * env.skyIntensity * 1.1f);
    renderCube(pSky, skyCube, skySize, 0);
    glGenerateTextureMipmap(skyCube);
    // 2) niebo + chmury + ziemia
    glBindTextureUnit(10, skyCube);
    glBindTextureUnit(14, noiseTex);
    pEnv->set1f("uClouds", S.clouds ? 1.f : 0.f);
    renderCube(pEnv, envCube, envSize, 0);
    glGenerateTextureMipmap(envCube);
    // 3) irradiancja
    glBindTextureUnit(0, envCube);
    renderCube(pIrr, irrCube, irrSize, 0);
    // 4) prefiltrowane odbicia
    pPre->set1f("uEnvSize", float(envSize));
    for (int l = 0; l < prefLevels; ++l) {
        int sz = std::max(prefSize >> l, 1);
        pPre->set1f("uRoughness", float(l) / float(prefLevels - 1));
        renderCube(pPre, prefCube, sz, l);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

}  // namespace gfx
