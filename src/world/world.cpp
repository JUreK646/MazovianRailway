// ============================================================================
//  SWIAT - "Tor probny Siedlce": budowa, rysowanie (odrzucanie poza ostroslupem widzenia + LOD),
//  srodowisko (slonce wg pory dnia, 52.2 N, koniec sierpnia), dynamiczne lampy semaforow i przejazdow.
// ============================================================================
#include "world/world.h"
#include "world/world_internal.h"
#include "core/log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>

namespace world {

using namespace detail;

World::World() : m(std::make_unique<Impl>()) {}
World::~World() = default;

bool World::build(gfx::Renderer& r, const std::string& assetsDir) {
    auto t0 = std::chrono::steady_clock::now();
    auto lap = [&](const char* what) {
        float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        LOGI("Swiat: %-22s %7.0f ms", what, ms);
    };
    WorldData& W = *m;
    buildTextures(W, r, assetsDir);
    buildMaterials(W, r);
    lap("tekstury");
    buildTrackLayout(W.track, [](float x, float z) { return naturalHeight(x, z); });
    buildExtraPaths(W.track, W.extra);
    buildTrackField(W);
    lap("geometria toru");
    buildGeography(W);
    lap("geografia");
    buildTerrain(W, r);
    lap("teren");
    buildTrackMeshes(W, r);
    lap("nawierzchnia");
    buildCatenary(W, r);
    lap("siec trakcyjna");
    buildStations(W, r);
    buildSignals(W, r);
    lap("stacje i semafory");
    buildScenery(W, r);
    lap("scenografia");
    buildTrees(W, r);
    lap("drzewa");
    buildMapTexture(W);
    lap("mapa");
    // wspolne siatki dynamiczne
    {
        MeshBuilder d;
        d.cylinder(glm::rotate(glm::mat4(1.f), -kPi * 0.5f, glm::vec3(1, 0, 0)), 0.07f, 0.07f, 0.01f, 12, glm::vec4(1.f), true);
        W.lampDisc = r.createMesh(d.data("lampa_semafora"));
        MeshBuilder g;
        g.quadP({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, glm::vec4(1.f));
        W.glowQuad = r.createMesh(g.data("poswiata"));
    }
    updateSignals(W, 0.f);
    LOGI("Swiat gotowy: %zu obiektow, %d trojkatow statycznych, tor %.0f m", W.drawables.size(), W.totalTris,
         W.track.length());
    return true;
}

void World::update(float dt) {
    WorldData& W = *m;
    W.time += dt;
    // predkosc pociagu (do postoju na stacjach) z przyrostu pozycji czola
    if (W.trainSet && dt > 0.f) {
        float d = W.trainFront - m->prevFront;
        if (std::abs(d) < 200.f) W.trainSpeed = W.trainSpeed * 0.8f + 0.2f * (d / dt);
        m->prevFront = W.trainFront;
    }
    updateSignals(W, dt);
    // przejazdy: sygnalizacja i rogatki
    for (auto& lc : W.crossings) {
        bool act = false;
        if (W.trainSet) {
            float f = W.track.wrapS(W.trainFront), rr = W.track.wrapS(W.trainRear);
            float lo = std::min(f, rr), hi = std::max(f, rr);
            float dFront = W.track.wrapS(lc.s - f + W.track.length() * 4.f);
            (void)dFront;
            float ahead = lc.s - hi;
            if (ahead < 0.f && lc.s >= W.track.Ls) ahead += W.track.Lloop;
            act = (ahead >= 0.f && ahead < 1300.f) || (lc.s >= lo - 3.f && lc.s <= hi + 3.f);
        }
        lc.active = act;
        float target = act ? 0.f : 1.5f;
        float sp = 0.25f * dt;
        if (lc.angle < target) lc.angle = std::min(target, lc.angle + sp);
        else lc.angle = std::max(target, lc.angle - sp);
    }
}

namespace {
struct Frustum {
    glm::vec4 pl[6];
    explicit Frustum(const glm::mat4& vp) {
        glm::vec4 row[4];
        for (int i = 0; i < 4; ++i) row[i] = glm::vec4(vp[0][i], vp[1][i], vp[2][i], vp[3][i]);
        pl[0] = row[3] + row[0];
        pl[1] = row[3] - row[0];
        pl[2] = row[3] + row[1];
        pl[3] = row[3] - row[1];
        pl[4] = row[3] + row[2];
        pl[5] = row[3] - row[2];
        for (auto& p : pl) p /= glm::length(glm::vec3(p));
    }
    bool visible(const gfx::AABB& b) const {
        for (const auto& p : pl) {
            glm::vec3 v(p.x > 0 ? b.max.x : b.min.x, p.y > 0 ? b.max.y : b.min.y, p.z > 0 ? b.max.z : b.min.z);
            if (glm::dot(glm::vec3(p), v) + p.w < 0.f) return false;
        }
        return true;
    }
};
float boxDist(const gfx::AABB& b, const glm::vec3& p) {
    glm::vec3 q = glm::clamp(p, b.min, b.max);
    return glm::length(q - p);
}
}  // namespace

void World::draw(gfx::Renderer& r, const gfx::Camera& cam) {
    WorldData& W = *m;
    Frustum fr(cam.proj * cam.view);
    const glm::vec3 cp = cam.position;
    int tris = 0;
    for (const auto& d : W.drawables) {
        float dist = boxDist(d.box, cp);
        if (dist < d.minD || dist >= d.maxD) continue;
        if (!fr.visible(d.box)) continue;
        if (d.set != gfx::kInvalid) r.drawInstanceSet(d.set);
        else r.draw(d.mesh, d.mat, glm::mat4(1.f), d.flags);
        tris += d.tris;
    }
    float el = sunElevationDeg(W.tod);
    bool night = el < 4.f;
    float glowScaleBase = std::tan(cam.fovY * 0.5f) * 2.f / 900.f;  // ~piksel na metr przy d=1
    glm::vec3 camRight(cam.view[0][0], cam.view[1][0], cam.view[2][0]);
    glm::vec3 camUp(cam.view[0][1], cam.view[1][1], cam.view[2][1]);
    auto glow = [&](const glm::vec3& p, int matIdx, float minPx, float size, gfx::MaterialId mat) {
        float d = glm::length(p - cp);
        float sz = std::max(size, d * glowScaleBase * minPx);
        glm::mat4 M(1.f);
        M[0] = glm::vec4(camRight * sz, 0.f);
        M[1] = glm::vec4(camUp * sz, 0.f);
        M[2] = glm::vec4(glm::normalize(cp - p), 0.f);
        M[3] = glm::vec4(p + glm::normalize(cp - p) * 0.05f, 1.f);
        gfx::DrawFlags fl;
        fl.castShadow = false;
        (void)matIdx;
        r.draw(W.glowQuad, mat, M, fl);
    };
    // ---- lampy semaforow (stan zalezy od aspektu)
    bool blink = std::fmod(W.time, 1.0f) < 0.55f;
    for (const auto& sv : W.sigVis) {
        const Signal& g = W.track.sig[size_t(sv.signal)];
        glm::vec3 c = sv.lampPos[2];
        float dist = glm::length(c - cp);
        if (dist > 2500.f) continue;
        gfx::AABB bb;
        bb.extend(c - glm::vec3(1.5f));
        bb.extend(c + glm::vec3(1.5f));
        if (!fr.visible(bb)) continue;
        bool on[5] = {};
        switch (g.aspect) {
            case 0: on[2] = true; break;
            case 1: on[0] = true; break;
            case 2: on[1] = true; break;
            case 3: on[0] = true; on[4] = true; break;
            case 4: on[1] = true; on[4] = true; break;
            case 5: on[2] = true; on[3] = blink; break;
        }
        glm::vec3 f = sv.facing;
        glm::vec3 x = glm::normalize(glm::cross(glm::vec3(0, 1, 0), f));
        glm::mat4 B = basis(x, glm::vec3(0, 1, 0), f, glm::vec3(0.f));
        for (int i = 0; i < 5; ++i) {
            if (!sv.hasLamp[i]) continue;
            glm::mat4 M = B;
            M[3] = glm::vec4(sv.lampPos[i], 1.f);
            if (dist < 400.f) r.draw(W.lampDisc, on[i] ? W.mat.lamp[i] : W.mat.lampOff, M);
            if (on[i]) {
                glm::vec3 toCam = glm::normalize(cp - sv.lampPos[i]);
                float facing = glm::dot(toCam, f);
                if (facing > 0.2f) glow(sv.lampPos[i] + f * 0.05f, i, night ? 7.f : 4.f, night ? 0.5f : 0.22f, W.mat.glow[i]);
            }
        }
    }
    // ---- przejazdy: rogatki i sygnalizatory
    for (const auto& lc : W.crossings) {
        float dist = glm::length(lc.lightPos[0] - cp);
        if (dist > 1500.f) continue;
        if (lc.barriers && W.boomMesh != gfx::kInvalid) {
            for (int k = 0; k < 2; ++k) {
                glm::mat4 M = glm::translate(glm::mat4(1.f), lc.boomPivot[k]);
                M = glm::rotate(M, lc.angle * (k == 0 ? 1.f : 1.f), lc.boomAxis[k]);
                glm::vec3 d = lc.boomDir[k];
                glm::vec3 y(0, 1, 0);
                glm::vec3 z = glm::normalize(glm::cross(d, y));
                M = M * basis(d, y, z, glm::vec3(0.f));
                r.draw(W.boomMesh, W.boomMat, M);
            }
        }
        if (lc.active) {
            bool ph = std::fmod(W.time, 1.0f) < 0.5f;
            for (int k = 0; k < 4; ++k) {
                bool on = (k % 2 == 0) == ph;
                if (!on) continue;
                glm::mat4 M = basis(glm::normalize(glm::cross(glm::vec3(0, 1, 0), lc.lightFacing[k])), glm::vec3(0, 1, 0),
                                    lc.lightFacing[k], lc.lightPos[k]);
                r.draw(W.lampDisc, W.mat.lamp[2], M * glm::scale(glm::mat4(1.f), glm::vec3(1.4f)));
                glow(lc.lightPos[k] + lc.lightFacing[k] * 0.06f, 2, 4.f, 0.35f, W.mat.glow[2]);
            }
        }
    }
    // ---- swiatla w nocy: latarnie na peronach, hala, przejazdy
    if (night) {
        std::vector<std::pair<float, const LampPost*>> near;
        for (const auto& l : W.lamps) {
            float d = glm::length(l.pos - cp);
            if (d < 400.f) near.push_back({d, &l});
        }
        std::sort(near.begin(), near.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < near.size() && i < 24; ++i) {  // limit G1: 64 swiatla/klatke - reszta dla pociagu
            gfx::PointLight pl;
            pl.position = near[i].second->pos;
            pl.color = near[i].second->color;
            pl.intensity = near[i].second->intensity;
            pl.range = near[i].second->range;
            r.addPointLight(pl);
        }
        for (const auto& l : W.lamps) {
            float d = glm::length(l.pos - cp);
            if (d < 1800.f) glow(l.pos - glm::vec3(0, 0.15f, 0), 0, 5.f, 0.6f, W.mat.glowWarm);
        }
    }
    if (night != (m->lastSunEl < 4.f)) {
        gfx::MaterialDesc d = r.material(W.mat.windowLit);
        d.emissiveStrength = night ? 1.6f : 0.f;
        r.updateMaterial(W.mat.windowLit, d);
    }
    m->lastSunEl = el;
    W.visibleTris = tris;
}

const Track& World::track() const { return m->track; }

// ---------------------------------------------------------------- srodowisko
namespace detail {
static void sunPos(float tod, float& elDeg, float& azDeg) {
    const float lat = 52.17f * kPi / 180.f, lon = 22.29f;
    const int day = 237;  // 25 sierpnia
    const float tz = 2.f;  // CEST
    float B = kTwoPi * float(day - 81) / 364.f;
    float eot = 9.87f * std::sin(2 * B) - 7.53f * std::cos(B) - 1.5f * std::sin(B);  // min
    float solar = tod - tz + lon / 15.f + eot / 60.f;
    float decl = 23.44f * kPi / 180.f * std::sin(kTwoPi * float(284 + day) / 365.f);
    float H = (15.f * (solar - 12.f)) * kPi / 180.f;
    float se = std::sin(lat) * std::sin(decl) + std::cos(lat) * std::cos(decl) * std::cos(H);
    float el = std::asin(std::clamp(se, -1.f, 1.f));
    float As = std::atan2(std::sin(H), std::cos(H) * std::sin(lat) - std::tan(decl) * std::cos(lat));
    elDeg = el * 180.f / kPi;
    azDeg = As * 180.f / kPi + 180.f;
}

float sunElevationDeg(float tod) {
    float e, a;
    sunPos(tod, e, a);
    return e;
}

gfx::Environment computeEnvironment(float tod) {
    gfx::Environment E;
    float el, az;
    sunPos(tod, el, az);
    float elr = el * kPi / 180.f, azr = az * kPi / 180.f;
    glm::vec3 sun(std::sin(azr) * std::cos(elr), std::sin(elr), -std::cos(azr) * std::cos(elr));
    E.timeOfDay = tod;
    E.turbidity = 2.8f;
    E.cloudCover = 0.32f;
    // transmitancja (Kasten-Young)
    float elc = std::max(el, -1.5f);
    float am = 1.f / (std::sin(std::max(elc, 0.f) * kPi / 180.f) + 0.50572f * std::pow(elc + 6.07995f, -1.6364f));
    (void)am;
    // Renderer G1 sam liczy ekstynkcje atmosfery (czerwienienie przy horyzoncie) - slonce podajemy prawie biale,
    // pelne natezenie az do horyzontu, wygaszane dopiero ~3 stopnie ponizej.
    float nightW = 1.f - sstep(-10.f, -3.f, el);
    if (el > -3.f) {
        E.sunDirection = glm::normalize(sun);
        E.sunColor = glm::vec3(1.f, 0.985f, 0.96f);
        E.sunIntensity = 6.f * sstep(-3.f, 0.5f, el);
    } else {
        // noc: ksiezyc (chlodne, slabe swiatlo kierunkowe)
        glm::vec3 moon = glm::normalize(glm::vec3(-sun.x, 0.6f, -sun.z));
        E.sunDirection = moon;
        E.sunColor = glm::vec3(0.70f, 0.78f, 1.0f);
        E.sunIntensity = 0.22f * sstep(-3.f, -8.f, el);
    }
    E.skyIntensity = glm::mix(0.12f, 1.f, sstep(-10.f, 2.f, el));
    E.exposureEV = 3.5f * nightW + 1.2f * (1.f - sstep(-2.f, 10.f, el)) * (1.f - nightW);
    // mgla poranna (5-8), lekka wieczorna
    float morning = sstep(4.5f, 6.0f, tod) * (1.f - sstep(7.5f, 9.5f, tod));
    float evening = sstep(19.5f, 21.f, tod);
    E.fogDensity = 0.00026f + 0.0009f * morning + 0.00015f * evening + 0.0001f * nightW;
    return E;
}
}  // namespace detail

gfx::Environment World::environment() const { return computeEnvironment(m->tod); }
void World::setTimeOfDay(float h) {
    h = std::fmod(h, 24.f);
    if (h < 0.f) h += 24.f;
    m->tod = h;
}
float World::timeOfDay() const { return m->tod; }

float World::groundHeight(float x, float z) const { return groundHeightAt(*m, x, z); }

void World::setTrainPosition(float frontS, float rearS) {
    WorldData& W = *m;
    W.trainFront = frontS;
    W.trainRear = rearS;
    W.trainSet = true;
}

float World::trainStartS() const { return m->track.sTrainStart; }
int World::trainStartDirection() const { return 1; }

int World::nextSignalIndex(float s, int dir) const {
    const TestTrack& T = m->track;
    s = T.wrapS(s);
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < T.sig.size(); ++i) {
        float gs = T.sig[i].s;
        float d = dir >= 0 ? distanceAlong(s, gs) : distanceAlong(gs, s);
        if (dir >= 0 && gs < T.Ls && s >= T.Ls) continue;  // semafor zajezdni nieosiagalny z petli
        if (d >= 0.f && d < bd) { bd = d; best = int(i); }
    }
    return best;
}

int World::nextStationIndex(float s, int dir) const {
    const TestTrack& T = m->track;
    s = T.wrapS(s);
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < T.st.size(); ++i) {
        float gs = T.st[i].stopS;
        float d = dir >= 0 ? distanceAlong(s, gs) : distanceAlong(gs, s);
        if (d >= -5.f && d < bd) { bd = d; best = int(i); }
    }
    return best;
}

float World::distanceAlong(float a, float b) const {
    const TestTrack& T = m->track;
    a = T.wrapS(a);
    b = T.wrapS(b);
    if (b >= a) return b - a;
    if (a >= T.Ls && b >= T.Ls) return (T.length() - a) + (b - T.Ls);
    if (a >= T.Ls && b < T.Ls) return -1.f;  // z petli nie wraca sie do zajezdni
    return b - a;
}

void World::setStopAtStations(bool on) { m->stopAtStations = on; }
int World::builtTriangles() const { return m->totalTris; }
int World::visibleTriangles() const { return m->visibleTris; }

}  // namespace world
