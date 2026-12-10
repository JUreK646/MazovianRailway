#include "sim/coach_visual.h"
#include "sim/train_visual.h"
#include "core/log.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace sim {

namespace {
constexpr float kPivot = 9.5f;      // czopy wozkow od srodka wagonu
constexpr float kWheelR = 0.46f;
const char* kFiles[2] = {"wagon_ic_158a", "wagon_ic_159a"};

glm::mat4 frame(const glm::vec3& p, glm::vec3 X, const glm::vec3& up) {
    X = glm::normalize(X);
    glm::vec3 Z = glm::normalize(glm::cross(X, up));
    glm::vec3 Y = glm::cross(Z, X);
    glm::mat4 M(1.f);
    M[0] = glm::vec4(X, 0.f);
    M[1] = glm::vec4(Y, 0.f);
    M[2] = glm::vec4(Z, 0.f);
    M[3] = glm::vec4(p, 1.f);
    return M;
}
}  // namespace

void CoachVisual::init(gfx::Renderer& r, const std::string& assetsDir) {
    r_ = &r;
    dir_ = assetsDir;
}

bool CoachVisual::loadTypes() {
    if (tried_) return types_[0].ok || types_[1].ok;
    tried_ = true;
    for (int t = 0; t < 2; ++t) {
        types_[t].full = loadModelCached(dir_ + "/models/" + kFiles[t] + ".glb", *r_);
        types_[t].lod = loadModelCached(dir_ + "/models/" + kFiles[t] + "_lod1.glb", *r_);
        types_[t].ok = bool(types_[t].full);
        if (!types_[t].lod) types_[t].lod = types_[t].full;
        LOGI("Wagon %s: %s", kFiles[t], types_[t].ok ? "wczytany" : "BRAK MODELU");
    }
    if (!types_[0].ok && types_[1].ok) types_[0] = types_[1];
    if (!types_[1].ok && types_[0].ok) types_[1] = types_[0];
    return types_[0].ok;
}

CoachVisual::Nodes CoachVisual::resolve(assets::ModelInstance& inst) {
    Nodes n;
    const assets::Model& M = *inst.model();
    for (size_t i = 0; i < M.nodes.size(); ++i) {
        const std::string& nm = M.nodes[i].name;
        if (M.nodes[i].parent < 0 && nm.rfind("WAGON_IC_", 0) == 0) n.root = int(i);
        if (nm.rfind("LGT_Koncowe_2_", 0) == 0) n.tailRear.push_back(int(i));
        else if (nm.rfind("LGT_Koncowe_1_", 0) == 0) n.tailFront.push_back(int(i));
        else if (nm.rfind("LGT_Wnetrze_", 0) == 0 || nm.rfind("LGT_LED_", 0) == 0) n.cabinLights.push_back(int(i));
    }
    if (n.root < 0)
        for (size_t i = 0; i < M.nodes.size(); ++i)
            if (M.nodes[i].parent < 0) n.root = int(i);
    // drobne elementy (najwiekszy wymiar siatki < 0.25 m) - ukrywane z daleka
    for (size_t i = 0; i < M.nodes.size(); ++i) {
        const assets::Node& nd = M.nodes[i];
        if (nd.mesh < 0 || nd.name.rfind("LGT_", 0) == 0) continue;
        gfx::AABB b;
        for (const auto& p : M.meshes[size_t(nd.mesh)]) b.extend(p.bounds.min), b.extend(p.bounds.max);
        glm::vec3 e = b.max - b.min;
        if (b.valid() && std::max(e.x, std::max(e.y, e.z)) < 0.25f) n.small.push_back(int(i));
    }
    static const char* dn[4] = {"DOOR_1_Ym", "DOOR_1_Yp", "DOOR_2_Ym", "DOOR_2_Yp"};
    for (int k = 0; k < 4; ++k) n.door[k] = M.findNode(dn[k]);
    n.bogie[0] = M.findNode("Bogie1");
    n.bogie[1] = M.findNode("Bogie2");
    n.interior = M.findNode("Body_Int");
    static const char* ws[4] = {"Bogie1_WS1", "Bogie1_WS2", "Bogie2_WS1", "Bogie2_WS2"};
    inst.setRoot(glm::mat4(1.f));
    inst.updateWorld();
    for (int k = 0; k < 4; ++k) {
        n.ws[k] = M.findNode(ws[k]);
        // zestawy wozka 2 maja lokalny obrot 180 st. - os obrotu w swiecie musi byc ta sama dla wszystkich
        if (n.ws[k] >= 0) n.wsSign[k] = inst.world(n.ws[k])[2].z >= 0.f ? 1.f : -1.f;
    }
    return n;
}

void CoachVisual::setCount(int n) {
    n = std::clamp(n, 0, kMaxCoaches);
    if (n > 0 && !loadTypes()) n = 0;
    coaches_.clear();
    coaches_.resize(size_t(n));
    for (int i = 0; i < n; ++i) {
        Inst& c = coaches_[size_t(i)];
        c.type = (n >= 2 && i == 0) ? 0 : 1;  // przy lokomotywie 1 klasa, dalej 2 klasa
        c.full.setModel(types_[c.type].full.get());
        c.lod.setModel(types_[c.type].lod.get());
        c.nf = resolve(c.full);
        c.nl = resolve(c.lod);
    }
    if (n > 0) LOGI("Sklad: %d wagonow IC za lokomotywa (%.1f m)", n, double(veh().length + float(n) * kCoachLen));
}

void CoachVisual::place(Inst&, assets::ModelInstance& m, const Nodes& n, const glm::mat4& body, const glm::mat4 bogie[2],
                        float wheelAng, bool tail, bool cabin, bool interior, bool hideSmall, const float doorOpen[4]) {
    const assets::Model& M = *m.model();
    if (n.root >= 0) {
        const assets::Node& nd = M.nodes[size_t(n.root)];
        m.setWorldOverride(n.root, body * glm::mat4_cast(nd.r) * glm::scale(glm::mat4(1.f), nd.s));
    }
    for (int b = 0; b < 2; ++b) {
        if (n.bogie[b] < 0) continue;
        const assets::Node& nd = M.nodes[size_t(n.bogie[b])];
        m.setWorldOverride(n.bogie[b], bogie[b] * glm::mat4_cast(nd.r) * glm::scale(glm::mat4(1.f), nd.s));
    }
    for (int k = 0; k < 4; ++k)
        if (n.ws[k] >= 0)
            m.setRotation(n.ws[k], m.restRotation(n.ws[k]) * glm::angleAxis(wheelAng * n.wsSign[k], glm::vec3(0, 0, 1)));
    // drzwi odskokowo-przesuwne: najpierw odskok 0.05 m na zewnatrz, potem przesuw 0.80 m do srodka wagonu
    for (int k = 0; k < 4; ++k) {
        if (n.door[k] < 0) continue;
        const bool ym = (k & 1) == 0, end1 = k < 2;
        const float p = std::clamp(doorOpen[k], 0.f, 1.f);
        const float fo = std::clamp(p / 0.2f, 0.f, 1.f), fsl = std::clamp((p - 0.2f) / 0.8f, 0.f, 1.f);
        const float so = fo * fo * (3.f - 2.f * fo), ss = fsl * fsl * (3.f - 2.f * fsl);
        glm::vec3 off(end1 ? -0.80f * ss : 0.80f * ss, 0.f, (ym ? 0.05f : -0.05f) * so);
        m.setTranslation(n.door[k], m.restTranslation(n.door[k]) + off);
    }
    for (int i : n.tailRear) m.setVisible(i, tail);
    for (int i : n.tailFront) m.setVisible(i, false);
    for (int i : n.cabinLights) m.setVisible(i, cabin);
    if (n.interior >= 0) m.setVisible(n.interior, interior);
    for (int i : n.small) m.setVisible(i, !hideSmall);
    m.updateWorld();
}

void CoachVisual::update(float dt, const Systems& sys, const Dynamics& dyn, const world::Track& tr, const glm::vec3& camPos) {
    time_ += dt;
    if (coaches_.empty()) return;
    const float L = veh().length;
    const float spd = float(std::abs(dyn.v));
    const float sf = std::clamp(spd / 25.f, 0.f, 1.f);
    const float trav = float(dyn.travelA);
    (void)sf, (void)trav;
    const float wheelAng = float(std::fmod(dyn.travelA / kWheelR, 6.283185307179586));
    const bool tailOn = sys.battery && sys.lights != Lights::Off;
    const bool cabin = sys.converterOn;  // zasilanie pociagu 3 kV z lokomotywy
    const int n = int(coaches_.size());
    // strony drzwi: wagony stoja odwrotnie niz lokomotywa (+X wagonu do lokomotywy), wiec
    // strona Ym wagonu (+Z glTF) = strona 1 ukladow lokomotywy, Yp = strona 0
    const float sideOpen[2] = {sys.doorPos[1], sys.doorPos[0]};
    for (int i = 0; i < n; ++i) {
        Inst& c = coaches_[size_t(i)];
        // luz sprzegow i zderzakow: przy ciagnieciu wagony odstaja, przy hamowaniu dosuwaja sie (fala wzdluz skladu)
        if (dt > 0.f) {
            const float tgt = float(i + 1) * 0.018f * std::clamp(dyn.accel / 0.6f, -1.f, 1.f);
            const int ns = std::max(1, int(std::ceil(dt / 0.005f)));
            const float h = dt / float(ns), w = 6.2831853f * (1.25f - 0.08f * float(i)), z = 0.12f;
            for (int k = 0; k < ns; ++k) {
                c.slackV += (w * w * (tgt - c.slack) - 2.f * z * w * c.slackV) * h;
                c.slack += c.slackV * h;
            }
        }
        const double centre = dyn.sA - dyn.orient * double(L + float(i) * kCoachLen + 0.5f * kCoachLen + c.slack);
        const double sb[2] = {centre + dyn.orient * kPivot, centre - dyn.orient * kPivot};  // Bogie1 (+X, do lokomotywy), Bogie2
        world::TrackSample ts[2];
        glm::mat4 bw[2];
        for (int k = 0; k < 2; ++k) {
            ts[k] = tr.sample(float(trackWrap(tr, sb[k])));
            bw[k] = frame(ts[k].pos, float(dyn.orient) * ts[k].tangent, ts[k].up);
        }
        for (int k = 0; k < 2; ++k) c.bogiePos[k] = ts[k].pos, c.bogieS[k] = sb[k];
        glm::vec3 X = ts[0].pos - ts[1].pos;
        if (glm::length(X) < 1e-3f) X = glm::vec3(bw[0][0]);
        glm::vec3 up = glm::normalize(ts[0].up + ts[1].up);
        glm::vec3 right = glm::normalize(ts[0].right + ts[1].right);
        float curv = 0.5f * (ts[0].curvature + ts[1].curvature);
        float roll = std::abs(curv) > 1e-6f ? std::clamp(0.011f * dyn.latAccel, -0.03f, 0.03f) * (curv >= 0.f ? 1.f : -1.f) : 0.f;
        glm::vec3 upR = glm::normalize(up + right * roll);
        c.ride.update(dt, tr, sb[0], sb[1], 1.25f, spd, 3.7f + float(i) * 2.3f);
        glm::mat4 body = frame(0.5f * (ts[0].pos + ts[1].pos), X, upR) * c.ride.local();
        float dist = glm::length(glm::vec3(body[3]) - camPos);
        c.useLod = dist > lodDistance;
        c.shadow = dist < shadowDistance;
        const bool tail = tailOn && i == n - 1;
        c.body = body;
        // drzwi: zwolnione przez maszyniste (strona) albo otwarte recznie (pieszy) - 3 s ruchu skrzydla
        float doorOpen[4];
        for (int k = 0; k < 4; ++k) {
            c.manPrev[k] = c.manPos[k];
            const float rate = dt / 3.0f;
            c.manPos[k] = c.manTgt[k] > c.manPos[k] ? std::min(c.manTgt[k], c.manPos[k] + rate) : std::max(c.manTgt[k], c.manPos[k] - rate);
            doorOpen[k] = std::max(sideOpen[(k & 1) == 0 ? 0 : 1], c.manPos[k]);
        }
        c.sideOpen[0] = sideOpen[0], c.sideOpen[1] = sideOpen[1];
        if (c.useLod) place(c, c.lod, c.nl, body, bw, wheelAng, tail, cabin, false, dist > smallCullDistance, doorOpen);
        else place(c, c.full, c.nf, body, bw, wheelAng, tail, cabin, dist < interiorDistance, false, doorOpen);
    }
}

bool CoachVisual::nearestDoor(const glm::vec3& p, glm::vec3& out) const {
    float best = 1e30f;
    for (const auto& c : coaches_)
        for (float x : {12.19f, -12.19f})
            for (float z : {1.45f, -1.45f}) {
                glm::vec3 q = glm::vec3(c.body * glm::vec4(x, 1.3f, z, 1.f));
                float d = glm::dot(q - p, q - p);
                if (d < best) best = d, out = q;
            }
    return best < 1e29f;
}

CoachVisual::DoorHit CoachVisual::pickDoor(const glm::vec3& origin, const glm::vec3& dir) const {
    DoorHit h;
    for (size_t i = 0; i < coaches_.size(); ++i) {
        const Inst& c = coaches_[i];
        const assets::ModelInstance& m = c.useLod ? c.lod : c.full;
        const Nodes& n = c.useLod ? c.nl : c.nf;
        float d = 0.f;
        int node = m.pick(origin, dir, "DOOR_", &d);
        if (node < 0 || d >= h.dist) continue;
        for (int k = 0; k < 4; ++k)
            if (n.door[k] == node) h.coach = int(i), h.door = k, h.dist = d;
    }
    return h;
}

void CoachVisual::setDoorManual(int coach, int door, bool open) {
    if (coach < 0 || coach >= count() || door < 0 || door > 3) return;
    coaches_[size_t(coach)].manTgt[door] = open ? 1.f : 0.f;
}

bool CoachVisual::doorManual(int coach, int door) const {
    if (coach < 0 || coach >= count() || door < 0 || door > 3) return false;
    const Inst& c = coaches_[size_t(coach)];
    return c.manTgt[door] > 0.5f || c.sideOpen[(door & 1) == 0 ? 0 : 1] > 0.5f;
}

float CoachVisual::doorPos(int coach, int door) const {
    if (coach < 0 || coach >= count() || door < 0 || door > 3) return 0.f;
    const Inst& c = coaches_[size_t(coach)];
    return std::max(c.manPos[door], c.sideOpen[(door & 1) == 0 ? 0 : 1]);
}

glm::vec3 CoachVisual::doorWorld(int coach, int door) const {
    if (coach < 0 || coach >= count()) return glm::vec3(0.f);
    const float x = door < 2 ? 12.19f : -12.19f, z = (door & 1) == 0 ? 1.45f : -1.45f;
    return glm::vec3(coaches_[size_t(coach)].body * glm::vec4(x, 1.3f, z, 1.f));
}

bool CoachVisual::anyDoorMoving() const {
    for (const auto& c : coaches_)
        for (int k = 0; k < 4; ++k)
            if (std::abs(c.manPos[k] - c.manPrev[k]) > 1e-5f) return true;
    return false;
}

float CoachVisual::maxSlackSpeed() const {
    float m = 0.f;
    for (const auto& c : coaches_) m = std::max(m, std::abs(c.slackV));
    return m;
}

void CoachVisual::draw(gfx::Renderer& r) {
    for (auto& c : coaches_) {
        gfx::DrawFlags f;
        f.castShadow = c.shadow;
        (c.useLod ? c.lod : c.full).draw(r, f);
    }
}

}  // namespace sim
