#include "sim/train_visual.h"
#include "sim/json_lite.h"
#include "core/log.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <sys/stat.h>
#include <algorithm>
#include <cmath>
#include <functional>

namespace sim {

namespace {
bool fileExists(const std::string& p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0 && st.st_size > 0;
}
// modele wczytane raz (zmiana pojazdu w menu nie laduje ich ponownie)
std::shared_ptr<assets::Model> cachedModel(const std::string& path, gfx::Renderer& r) {
    static std::map<std::string, std::shared_ptr<assets::Model>> cache;
    auto it = cache.find(path);
    if (it != cache.end()) return it->second;
    std::shared_ptr<assets::Model> m;
    if (fileExists(path)) m = assets::loadGltf(path, r);
    if (m) cache[path] = m;
    return m;
}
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
float smooth01(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}
glm::vec3 parseAxis(const jsonl::Value* v, glm::vec3 def) {
    if (!v) return def;
    if (v->isArr() && v->a.size() >= 3) {
        glm::vec3 a(float(v->a[0].asNum()), float(v->a[1].asNum()), float(v->a[2].asNum()));
        return glm::length(a) > 1e-6f ? glm::normalize(a) : def;
    }
    if (v->isStr() && !v->s.empty()) {
        float sg = v->s[0] == '-' ? -1.f : 1.f;
        char c = char(std::toupper(static_cast<unsigned char>(v->s.back())));
        if (c == 'X') return {sg, 0, 0};
        if (c == 'Y') return {0, sg, 0};
        if (c == 'Z') return {0, 0, sg};
    }
    return def;
}
}  // namespace

std::shared_ptr<assets::Model> loadModelCached(const std::string& path, gfx::Renderer& r) { return cachedModel(path, r); }

// ---------------------------------------------------------------------------
bool TrainVisual::init(gfx::Renderer& r, const std::string& assetsDir) {
    r_ = &r;
    const VehicleSpec& V = veh();
    nCars_ = V.nCars;
    const std::string path = assetsDir + "/models/" + V.model;
    model_ = cachedModel(path, r);
    if (!model_) {
        LOGE("Brak modelu %s - eksport z Blendera (G4) jest wymagany", path.c_str());
        return false;
    }
    const assets::Model& M = *model_;
    inst_.setModel(model_.get());
    inst_.setRoot(glm::mat4(1.f));
    inst_.updateWorld();

    // manifest (opcjonalny): tabela czas klipu -> wysokosc nakladek pantografu
    jsonl::Value man;
    bool haveMan = jsonl::parseFile(assetsDir + "/models/" + V.manifest, man);
    if (haveMan) LOGI("Wczytano %s (wersja %d, %s)", V.manifest, int(man.num("wersja", 0)), man.str("wygenerowano").c_str());

    for (int c = 0; c < 4; ++c) {
        car_[c] = carInt_[c] = -1;
        if (c >= nCars_) continue;
        if (V.loco) {
            car_[c] = M.findNode("X4E638");
            if (car_[c] < 0 && !M.nodes.empty()) car_[c] = 0;
            carInt_[c] = M.findNode("Body_Int");
            continue;
        }
        car_[c] = M.findNode("Car" + std::to_string(c + 1));
        carInt_[c] = M.findNode("Car" + std::to_string(c + 1) + "_Int");
    }
    for (int b = 0; b < 5; ++b) {
        bogie_[b] = V.bogieNode[b][0] ? M.findNode(V.bogieNode[b]) : -1;
        if (bogie_[b] < 0) continue;
        std::function<void(int)> rec = [&](int n) {
            for (int ch : M.nodes[size_t(n)].children) {
                if (M.nodes[size_t(ch)].name.find("_WS") != std::string::npos) wheelsets_.push_back({ch, b});
                else rec(ch);
            }
        };
        rec(bogie_[b]);
    }
    for (int i = 0; i < 2; ++i) {
        std::string pn = V.pantoNode[i];
        panto_[i] = M.findNode(pn);
        pantoClip_[i] = M.findClip(pn + "_Podnies");
        if (panto_[i] >= 0) pantoOffset_[i] = inst_.world(panto_[i])[3].x - V.xA;
    }
    // lokomotywa: pozostale pantografy (AC) zawsze zlozone
    if (V.loco)
        for (const char* pn : {"PANTO_A", "PANTO_D"})
            if (int cl = M.findClip(std::string(pn) + "_Podnies"); cl >= 0) foldClips_.push_back(cl);
    cam_[0] = M.findNode(V.camNode[0]);
    cam_[1] = M.findNode(V.camNode[1]);

    for (size_t i = 0; i < M.nodes.size(); ++i) {
        const assets::Node& n = M.nodes[i];
        const std::string& nm = n.name;
        if (V.loco && nm.rfind("DOOR_C", 0) == 0 && nm.size() == 10) {
            // DOOR_C{1|2}_{Yp|Ym}: drzwi kabiny na zawiasie (kabina 1 = B, kabina 2 = A)
            DoorLeaf d;
            d.node = int(i);
            d.hinge = true;
            d.cab = nm[6] == '1' ? 1 : 0;
            d.side = nm.find("_Ym") != std::string::npos ? 0 : 1;
            d.restT = n.t;
            d.restR = n.r;
            glm::mat3 P = n.parent >= 0 ? glm::mat3(inst_.world(n.parent)) : glm::mat3(1.f);
            d.axisLocal = glm::normalize(glm::inverse(P) * glm::vec3(0, 1, 0));
            float deg = 85.f;
            if (const jsonl::Value* dr = haveMan ? man.get("drzwi") : nullptr; dr && dr->isArr())
                for (const auto& dv : dr->a)
                    if (dv.str("nazwa") == nm) deg = float(dv.num("kat_otwarcia_deg", 85.0));
            d.angle = glm::radians(deg);
            doors_.push_back(d);
        } else if (nm.rfind("DOOR_", 0) == 0) {
            // DOOR_C{czlon}_{nr}_{Ym|Yp}_{a|b}
            bool yp = nm.find("_Yp") != std::string::npos, ym = nm.find("_Ym") != std::string::npos;
            if (!yp && !ym) continue;
            char leaf = nm.back();
            if ((leaf != 'a' && leaf != 'b') || nm.size() < 4 || nm[nm.size() - 2] != '_' || nm[nm.size() - 4] != 'Y') continue;
            DoorLeaf d;
            d.node = int(i);
            d.side = ym ? 0 : 1;
            d.restT = n.t;
            glm::vec3 outM(0.f, 0.f, ym ? 0.04f : -0.04f), slideM(leaf == 'a' ? -0.65f : 0.65f, 0.f, 0.f);
            glm::mat3 P = n.parent >= 0 ? glm::mat3(inst_.world(n.parent)) : glm::mat3(1.f);
            glm::mat3 Pi = glm::inverse(P);
            d.outLocal = Pi * outM;
            d.slideLocal = Pi * slideM;
            doors_.push_back(d);
        } else if (nm.rfind("CTL_", 0) == 0 || nm.rfind("IND_", 0) == 0) {
            auto us = nm.find_last_of('_');
            if (us == std::string::npos || us <= 4) continue;
            std::string sfx = nm.substr(us + 1);
            if (sfx != "A" && sfx != "B") continue;
            int cab = sfx == "A" ? 0 : 1;
            std::string base = nm.substr(4, us - 4);
            jsonl::Value ex;
            bool hasEx = !n.extras.empty() && jsonl::parse(n.extras, ex) && ex.isObj();
            auto deg = [](double d) { return float(d * 3.14159265358979 / 180.0); };
            if (nm[0] == 'C') {
                auto it = std::find_if(controls_.begin(), controls_.end(), [&](const Control& c) { return c.base == base; });
                if (it == controls_.end()) {
                    controls_.push_back(Control{});
                    it = controls_.end() - 1;
                    it->base = base;
                }
                Control& c = *it;
                c.node[cab] = int(i);
                c.restR[cab] = n.r;
                c.restT[cab] = n.t;
                if (hasEx) {
                    c.typ = ex.str("typ", c.typ);
                    c.opis = ex.str("opis", c.opis);
                    c.axis = parseAxis(ex.get("os"), c.axis);
                    c.katMin = deg(ex.num("kat_min", 0.0));
                    c.katMax = deg(ex.num("kat_max", 0.0));
                    c.skok = float(ex.num("skok", c.skok));
                    c.latching = ex.str("tryb") == "zatrzaskowy";
                    if (const jsonl::Value* pz = ex.get("pozycje"); pz && pz->isObj())
                        for (const auto& kv : pz->o) c.poz[kv.first] = deg(kv.second.asNum());
                }
                std::string t = c.typ;
                std::transform(t.begin(), t.end(), t.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
                bool button = t.find("przycisk") != std::string::npos || t.find("button") != std::string::npos ||
                              t.find("grzybek") != std::string::npos;
                c.kind = (!button && std::abs(c.katMax - c.katMin) > 1e-4f) ? CtlKind::Rotary : CtlKind::Button;
            } else {
                auto it = std::find_if(gauges_.begin(), gauges_.end(), [&](const Gauge& g) { return g.base == base; });
                if (it == gauges_.end()) {
                    gauges_.push_back(Gauge{});
                    it = gauges_.end() - 1;
                    it->base = base;
                    it->vMax = base == "Predkosc" ? 160.f : base == "Napiecie" ? 4000.f : 10.f;
                }
                Gauge& g = *it;
                g.node[cab] = int(i);
                g.restR[cab] = n.r;
                g.restS[cab] = n.s;
                if (hasEx) {
                    g.axis = parseAxis(ex.get("os"), g.axis);
                    g.katMin = deg(ex.num("kat_min", 0.0));
                    g.katMax = deg(ex.num("kat_max", 0.0));
                    g.vMin = float(ex.num("wartosc_min", ex.num("min", g.vMin)));
                    g.vMax = float(ex.num("wartosc_max", ex.num("zakres", ex.num("max", g.vMax))));
                    g.unit = ex.str("jednostka");
                    g.bar = ex.str("tryb") == "slupek";
                    g.sMin = float(ex.num("skala_min", 0.0));
                    g.sMax = float(ex.num("skala_max", 1.0));
                }
            }
        }
    }
    collectSwitchables();
    buildPantoTables();
    // opcjonalny LOD1 (sama bryla zewnetrzna) do widokow z daleka - te same nazwy wezlow
    const std::string lodPath = assetsDir + "/models/" + V.lod;
    if (fileExists(lodPath)) {
        lod_.model = cachedModel(lodPath, r);
        if (lod_.model) {
            lod_.inst.setModel(lod_.model.get());
            lod_.map.assign(M.nodes.size(), -1);
            int mapped = 0;
            for (size_t i = 0; i < M.nodes.size(); ++i) {
                lod_.map[i] = lod_.model->findNode(M.nodes[i].name);
                mapped += lod_.map[i] >= 0;
            }
            for (int i = 0; i < 2; ++i) lod_.clip[i] = lod_.model->findClip(std::string(V.pantoNode[i]) + "_Podnies");
            for (const auto& s2 : sw_)
                if (s2.group <= 4 && lod_.map[size_t(s2.node)] >= 0) lod_.lamps.push_back({lod_.map[size_t(s2.node)], s2.node});
            lod_.ok = true;
            LOGI("LOD1: %s (%d wspolnych wezlow)", lodPath.c_str(), mapped);
        }
    }
    if (haveMan) {
        if (const jsonl::Value* pa = man.get("pantografy"); pa && pa->isArr()) {
            for (const auto& pv : pa->a) {
                int i = pv.str("nazwa") == V.pantoNode[1] ? 1 : pv.str("nazwa") == V.pantoNode[0] ? 0 : -1;
                const jsonl::Value* tab = pv.get("tabela_t_wysokosc");
                if (i < 0 || !tab || !tab->isArr() || tab->a.size() < 2) continue;
                pantoT_[i].clear();
                pantoHt_[i].clear();
                for (const auto& row : tab->a)
                    if (row.isArr() && row.a.size() >= 2) {
                        pantoT_[i].push_back(float(row.a[0].asNum()));
                        pantoHt_[i].push_back(float(row.a[1].asNum()));
                    }
                LOGI("PANTO_%d: tabela wysokosci z manifestu (%zu punktow, %.3f..%.3f m)", i + 1, pantoHt_[i].size(),
                     double(pantoHt_[i].front()), double(pantoHt_[i].back()));
            }
        }
    }
    inst_.updateWorld();

    int nc = 0;
    for (auto& c : controls_) nc += (c.node[0] >= 0) + (c.node[1] >= 0);
    LOGI("%s: czlony %d/%d, wozki %d/5, zestawy kolowe %zu, pantografy %d/2 (klipy %d/2), drzwi %zu skrzydel, "
         "sterowniki %d, wskazniki %zu, swiatla/ekrany %zu",
         V.name, int(car_[0] >= 0) + (car_[1] >= 0) + (car_[2] >= 0) + (car_[3] >= 0), nCars_,
         int(bogie_[0] >= 0) + (bogie_[1] >= 0) + (bogie_[2] >= 0) + (bogie_[3] >= 0) + (bogie_[4] >= 0), wheelsets_.size(),
         int(panto_[0] >= 0) + (panto_[1] >= 0), int(pantoClip_[0] >= 0) + (pantoClip_[1] >= 0), doors_.size(), nc,
         gauges_.size(), sw_.size());
    return true;
}

void TrainVisual::collectSwitchables() {
    const assets::Model& M = *model_;
    for (size_t i = 0; i < M.nodes.size(); ++i) {
        const std::string& nm = M.nodes[i].name;
        Switchable s;
        s.node = int(i);
        int cab = nm.size() > 2 && nm[nm.size() - 2] == '_' ? (nm.back() == 'A' ? 0 : nm.back() == 'B' ? 1 : -1) : -1;
        if (veh().loco && nm.rfind("LGT_", 0) == 0)
            cab = nm.find("_1") != std::string::npos ? 1 : nm.find("_2") != std::string::npos ? 0 : -1;
        s.cab = cab;
        if (nm.rfind("LGT_Czolowe_", 0) == 0 || nm.rfind("LGT_Pozycyjne_", 0) == 0) s.group = 0;
        else if (nm.rfind("LGT_Gorne_", 0) == 0) s.group = 1;
        else if (nm.rfind("LGT_Koncowe_", 0) == 0) s.group = 2;
        else if (nm.rfind("LGT_Wnetrze_", 0) == 0) s.group = 3;
        else if (nm.rfind("LGT_Wyswietlacz_", 0) == 0) s.group = 4;
        else if (nm.rfind("SCR_", 0) == 0 && cab >= 0) s.group = 5;
        else continue;
        sw_.push_back(s);
        jsonl::Value ex;
        if (!M.nodes[i].extras.empty() && jsonl::parse(M.nodes[i].extras, ex))
            if (const jsonl::Value* l = ex.get("lampy"); l && l->isArr())
                for (const auto& p : l->a)
                    if (p.isArr() && p.a.size() >= 3)
                        lamps_[int(i)].push_back(glm::vec3(float(p.a[0].asNum()), float(p.a[1].asNum()), float(p.a[2].asNum())));
    }
    static const char* litBases[] = {"PantografGora", "PantografDol", "WSZal", "WSWyl", "Przetwornica", "Sprezarka", "HamPostojowy",
                                     "DrzwiL", "DrzwiP", "DrzwiZamknij", "Czuwak", "Bateria", "Oswietlenie"};
    for (size_t ci = 0; ci < controls_.size(); ++ci) {
        const Control& c = controls_[ci];
        if (c.kind != CtlKind::Button) continue;
        if (std::find_if(std::begin(litBases), std::end(litBases), [&](const char* b) { return c.base == b; }) == std::end(litBases)) continue;
        for (int cab = 0; cab < 2; ++cab) {
            if (c.node[cab] < 0) continue;
            Switchable s;
            s.node = c.node[cab];
            s.group = 6;
            s.cab = cab;
            s.ctl = int(ci);
            sw_.push_back(s);
        }
    }
}

void TrainVisual::buildPantoTables() {
    const assets::Model& M = *model_;
    std::function<float(int)> maxY = [&](int n) {
        float y = -1e9f;
        const assets::Node& nd = M.nodes[size_t(n)];
        if (nd.mesh >= 0)
            for (const auto& p : M.meshes[size_t(nd.mesh)]) {
                for (int k = 0; k < 8; ++k) {
                    glm::vec3 c((k & 1) ? p.bounds.max.x : p.bounds.min.x, (k & 2) ? p.bounds.max.y : p.bounds.min.y,
                                (k & 4) ? p.bounds.max.z : p.bounds.min.z);
                    y = std::max(y, (inst_.world(n) * glm::vec4(c, 1.f)).y);
                }
            }
        for (int ch : nd.children) y = std::max(y, maxY(ch));
        return y;
    };
    for (int i = 0; i < 2; ++i) {
        pantoT_[i].clear();
        pantoHt_[i].clear();
        if (panto_[i] < 0) continue;
        if (pantoClip_[i] < 0) {
            float h = maxY(panto_[i]);
            pantoT_[i] = {0.f};
            pantoHt_[i] = {h};
            continue;
        }
        float dur = std::max(M.clips[size_t(pantoClip_[i])].duration, 1e-3f);
        const int N = 48;
        for (int k = 0; k <= N; ++k) {
            float t = dur * float(k) / N;
            inst_.resetPose();
            inst_.applyClip(pantoClip_[i], t);
            inst_.updateWorld();
            pantoT_[i].push_back(t);
            pantoHt_[i].push_back(maxY(panto_[i]));
        }
        LOGI("PANTO_%d: klip %.2f s, wysokosc %.2f .. %.2f m nad glowka szyny, %.2f m od sprzegu A", i + 1, double(dur),
             double(pantoHt_[i].front()), double(pantoHt_[i].back()), double(pantoOffset_[i]));
    }
    inst_.resetPose();
    for (int i = 0; i < 2; ++i)
        if (pantoClip_[i] >= 0) inst_.applyClip(pantoClip_[i], 0.f);
    for (int cl : foldClips_) inst_.applyClip(cl, 0.f);
    inst_.updateWorld();
}

// ---------------------------------------------------------------------------
Control* TrainVisual::control(const std::string& base) {
    for (auto& c : controls_)
        if (c.base == base) return &c;
    return nullptr;
}

int TrainVisual::controlNode(const std::string& base, Cab c) const {
    for (const auto& k : controls_)
        if (k.base == base) return k.node[int(c)];
    if (base.rfind("IND_", 0) == 0 || base.rfind("SCR_", 0) == 0 || base.rfind("LGT_", 0) == 0)
        return model_->findNode(base + (c == Cab::A ? "_A" : "_B"));
    return -1;
}

const Control* TrainVisual::controlByNode(int node, Cab* cabOut) const {
    while (node >= 0) {
        for (const auto& c : controls_)
            for (int k = 0; k < 2; ++k)
                if (c.node[k] == node) {
                    if (cabOut) *cabOut = k == 0 ? Cab::A : Cab::B;
                    return &c;
                }
        node = model_->nodes[size_t(node)].parent;
    }
    return nullptr;
}

void TrainVisual::press(const std::string& base, Cab c) {
    if (Control* k = control(base)) k->pressT[int(c)] = 0.f;
}

void TrainVisual::setHeld(const std::string& base, Cab c, bool held) {
    if (Control* k = control(base)) k->held[int(c)] = held;
}

int TrainVisual::pickDoor(const glm::vec3& origin, const glm::vec3& dir, float* dist) const {
    float d = 0.f;
    int node = inst_.pick(origin, dir, "DOOR_", &d);
    if (node < 0) return -1;
    for (size_t i = 0; i < doors_.size(); ++i)
        if (doors_[i].node == node) {
            if (dist) *dist = d;
            return int(i);
        }
    return -1;
}

void TrainVisual::setDoorManual(int i, bool open) {
    if (i >= 0 && i < int(doors_.size())) doors_[size_t(i)].manTgt = open ? 1.f : 0.f;
}

bool TrainVisual::anyDoorMoving() const {
    for (const auto& d : doors_)
        if (std::abs(d.manPos - d.manPrev) > 1e-5f) return true;
    return false;
}

int TrainVisual::pickControl(const glm::vec3& origin, const glm::vec3& dir, float* dist) const {
    return inst_.pick(origin, dir, "CTL_", dist);
}

void TrainVisual::setHighlight(int node, float strength) {
    if (highlight_ >= 0 && highlight_ != node) inst_.setHighlight(highlight_, glm::vec4(0.f));
    highlight_ = node;
    highlightStr_ = strength;
    if (node >= 0) inst_.setHighlight(node, glm::vec4(1.0f, 0.85f, 0.1f, strength));
}

bool TrainVisual::inSubtree(int node, int root) const {
    while (node >= 0) {
        if (node == root) return true;
        node = model_->nodes[size_t(node)].parent;
    }
    return false;
}

glm::vec3 TrainVisual::nodePos(int node) const { return node >= 0 ? glm::vec3(inst_.world(node)[3]) : glm::vec3(0.f); }

glm::vec3 TrainVisual::nodeCenter(int node) const {
    if (node < 0) return glm::vec3(0.f);
    gfx::AABB box;
    std::function<void(int)> rec = [&](int n) {
        const assets::Node& nd = model_->nodes[size_t(n)];
        if (nd.mesh >= 0)
            for (const auto& p : model_->meshes[size_t(nd.mesh)]) {
                box.extend(glm::vec3(inst_.world(n) * glm::vec4(p.bounds.min, 1.f)));
                box.extend(glm::vec3(inst_.world(n) * glm::vec4(p.bounds.max, 1.f)));
            }
        for (int ch : nd.children) rec(ch);
    };
    rec(node);
    return box.valid() ? box.center() : nodePos(node);
}

bool TrainVisual::cabEye(Cab c, glm::vec3& eye, glm::vec3& fwd, glm::vec3& up) const {
    const glm::mat4& W = carWorld_[c == Cab::A ? 0 : nCars_ - 1];
    glm::vec3 X = glm::normalize(glm::vec3(W[0]));
    up = glm::normalize(glm::vec3(W[1]));
    fwd = c == Cab::A ? -X : X;
    int cn = cam_[int(c)];
    if (cn >= 0) {
        eye = nodePos(cn);
    } else {
        float lx = c == Cab::A ? -35.5f + 24.1615f : 35.5f - 24.1615f;
        eye = glm::vec3(W * glm::vec4(lx, 2.62f, 0.f, 1.f));
    }
    return true;
}

float TrainVisual::pantoMin(int i) const { return pantoHt_[i].empty() ? 4.3f : pantoHt_[i].front(); }
float TrainVisual::pantoMax(int i) const { return pantoHt_[i].empty() ? 6.16f : pantoHt_[i].back(); }

glm::vec3 TrainVisual::pantoHead(int i) const {
    const glm::mat4& W = carWorld_[veh().pantoCar[i]];
    if (panto_[i] < 0) return glm::vec3(W[3]) + glm::vec3(W[1]) * pantoH_[i];
    glm::vec3 p = nodePos(panto_[i]);
    glm::vec3 up = glm::normalize(glm::vec3(W[1]));
    float baseY = glm::dot(p - glm::vec3(W[3]), up);
    return p + up * (pantoH_[i] - baseY);
}

glm::vec3 TrainVisual::center() const {
    glm::vec3 p = 0.5f * (glm::vec3(bogieWorld_[0][3]) + glm::vec3(bogieWorld_[4][3]));
    return p + glm::vec3(bogieWorld_[2][1]) * 2.0f;
}

std::vector<std::string> TrainVisual::nodeReport() const {
    std::vector<std::string> out;
    for (const auto& n : model_->nodes) {
        const std::string& s = n.name;
        if (s.rfind("Car", 0) == 0 || s.rfind("Bogie", 0) == 0 || s.rfind("PANTO", 0) == 0 || s.rfind("DOOR_", 0) == 0 ||
            s.rfind("LGT_", 0) == 0 || s.rfind("CAM_", 0) == 0 || s.rfind("CTL_", 0) == 0 || s.rfind("IND_", 0) == 0 ||
            s.rfind("SCR_", 0) == 0)
            out.push_back(s + (n.extras.empty() ? "" : "  " + n.extras));
    }
    for (const auto& c : model_->clips) out.push_back("klip: " + c.name + " (" + std::to_string(c.duration) + " s)");
    return out;
}

// ---------------------------------------------------------------------------
void TrainVisual::update(float dt, const Systems& sys, const Dynamics& dyn, const world::Track& tr) {
    time_ += dt;
    const assets::Model& M = *model_;

    // --- wozki ---
    world::TrackSample ts[5];
    for (int i = 0; i < 5; ++i) {
        ts[i] = tr.sample(float(trackWrap(tr, dyn.bogieS(i))));
        glm::vec3 X = -float(dyn.orient) * ts[i].tangent;
        bogieWorld_[i] = frame(ts[i].pos, X, ts[i].up);
    }
    // --- pudla czlonow: cięciwa miedzy czopami, przechyl na zawieszeniu ---
    float spd = float(std::abs(dyn.v));
    float sf = std::clamp(spd / 25.f, 0.f, 1.f);
    const VehicleSpec& V = veh();
    for (int c = 0; c < nCars_; ++c) {
        const int ba = V.carBogie[c][0], bb = V.carBogie[c][1];
        glm::vec3 pa = ts[ba].pos, pb = ts[bb].pos;
        glm::vec3 X = pb - pa;
        if (glm::length(X) < 1e-3f) X = glm::vec3(bogieWorld_[c][0]);
        glm::vec3 up = glm::normalize(ts[ba].up + ts[bb].up);
        float curv = 0.5f * (ts[ba].curvature + ts[bb].curvature);
        glm::vec3 right = glm::normalize(ts[ba].right + ts[bb].right);
        glm::vec3 outward = (curv >= 0.f ? 1.f : -1.f) * right;
        float roll = std::abs(curv) > 1e-6f ? std::clamp(0.011f * dyn.latAccel, -0.03f, 0.03f) : 0.f;
        glm::vec3 upR = glm::normalize(up + outward * roll);
        // zawieszenie: nierownosci toru, styki, krzyzownice (podbicie), wezykowanie przy duzych predkosciach
        ride_[c].update(dt, tr, dyn.bogieS(ba), dyn.bogieS(bb), V.loco ? 1.5f : 1.35f, spd, float(c) * 1.9f);
        carWorld_[c] = frame(0.5f * (pa + pb), X, upR) * ride_[c].local();
        if (car_[c] >= 0) {
            const assets::Node& n = M.nodes[size_t(car_[c])];
            mirrorOverride(car_[c], carWorld_[c] * glm::mat4_cast(n.r) * glm::scale(glm::mat4(1.f), n.s));
        }
    }
    for (int b = 0; b < 5; ++b) {
        if (bogie_[b] < 0) continue;
        const assets::Node& n = M.nodes[size_t(bogie_[b])];
        mirrorOverride(bogie_[b], bogieWorld_[b] * glm::mat4_cast(n.r) * glm::scale(glm::mat4(1.f), n.s));
    }
    for (auto& [ws, b] : wheelsets_) {
        float ang = float(std::fmod(dyn.travelA / V.wheelR[b], 6.283185307179586));
        mirrorRotation(ws, M.nodes[size_t(ws)].r * glm::angleAxis(ang, glm::vec3(0, 0, 1)));
    }

    // --- pantografy ---
    for (int i = 0; i < 2; ++i) {
        if (panto_[i] < 0 || pantoClip_[i] < 0 || pantoHt_[i].size() < 2) continue;
        const auto& H = pantoHt_[i];
        const auto& T = pantoT_[i];
        float hMin = H.front(), hMax = H.back();
        double sp = trackWrap(tr, dyn.sA - dyn.orient * pantoOffset_[i]);
        float wire = tr.electrified(float(sp)) ? tr.contactWireHeight(float(sp)) : 1e9f;
        bool wireOk = wire <= hMax + 0.05f && wire >= hMin + 0.2f;
        float hTarget = wireOk ? std::min(wire, hMax) : hMax;
        const Pantograph& p = sys.panto[i];
        float h = hMin + (hTarget - hMin) * smooth01(p.travel);
        if (p.contact) h = std::min(hMax, wire + 0.004f * sf * std::sin(time_ * 11.f + float(i)));
        pantoH_[i] = h;
        float t = T.back();
        for (size_t k = 1; k < H.size(); ++k) {
            if (H[k] >= h) {
                float a = (h - H[k - 1]) / std::max(1e-5f, H[k] - H[k - 1]);
                t = T[k - 1] + (T[k] - T[k - 1]) * std::clamp(a, 0.f, 1.f);
                break;
            }
        }
        if (h <= H.front()) t = T.front();
        inst_.applyClip(pantoClip_[i], t);
        if (lod_.ok && lod_.clip[i] >= 0) lod_.inst.applyClip(lod_.clip[i], t);
        if (p.contact && !pantoContact_[i]) spark_[i] = true;
        pantoContact_[i] = p.contact;
    }

    // --- drzwi: odsuniecie 0.04 m, potem przesuw 0.65 m (3 s) ---
    for (DoorLeaf& d : doors_) {
        d.manPrev = d.manPos;
        d.manPos = d.manTgt > d.manPos ? std::min(d.manTgt, d.manPos + dt / (d.hinge ? 1.6f : 3.0f))
                                       : std::max(d.manTgt, d.manPos - dt / (d.hinge ? 1.2f : 3.0f));
        if (d.hinge) {  // drzwi kabiny: otwiera sie tylko kabina zajeta, po stronie zwolnionej
            float p = (d.cab == int(sys.activeCab) && !tailCovered) ? sys.doorPos[d.side] : 0.f;  // z wagonami: drzwi wagonow
            p = std::max(p, d.manPos);
            mirrorRotation(d.node, glm::angleAxis(d.angle * smooth01(p), d.axisLocal) * d.restR);
            continue;
        }
        float p = std::max(sys.doorPos[d.side], d.manPos);
        float fo = std::clamp(p / 0.2f, 0.f, 1.f);
        float fs = smooth01((p - 0.2f) / 0.8f);
        mirrorTranslation(d.node, d.restT + d.outLocal * smooth01(fo) + d.slideLocal * fs);
    }

    // --- sterowniki ---
    const int act = int(sys.activeCab);
    const bool pw = sys.battery;
    const bool blink = std::fmod(time_, 0.8f) < 0.45f;
    for (auto& c : controls_) {
        for (int k = 0; k < 2; ++k) {
            const bool mine = k == act;
            float tv = c.target[k];
            int lit = 0;
            const std::string& b = c.base;
            if (b == "KluczKabiny") tv = (mine && sys.cabKey) ? 1.f : 0.f;
            else if (b == "Bateria") { tv = sys.battery ? 1.f : 0.f; lit = pw ? 1 : 0; }
            else if (b == "Przetwornica") { tv = sys.converterCmd ? 1.f : 0.f; lit = sys.converterOn ? 1 : (sys.converterCmd && pw && blink ? 1 : 0); }
            else if (b == "Sprezarka") { tv = sys.compressorCmd ? 1.f : 0.f; lit = sys.compressorRunning ? 1 : 0; }
            else if (b == "Oswietlenie") { tv = sys.interior ? 1.f : 0.f; lit = (pw && sys.interior) ? 4 : 0; }
            else if (b == "HamPostojowy") { tv = sys.parkingApplied ? 1.f : 0.f; lit = (pw && sys.parkingAnim > 0.5f) ? 2 : 0; }
            else if (b == "Swiatla") tv = float(int(sys.lights)) / 2.f;
            else if (b == "Kierunek") tv = mine ? (float(sys.direction) + 1.f) * 0.5f : 0.5f;
            else if (b == "Nastawnik") tv = mine ? (float(sys.controller) + kCtrlNotches) / (2.f * kCtrlNotches) : 0.5f;
            else if (b == "ZaworHamulca") tv = float(mine ? sys.valve : int(VP_Odciecie)) / float(VP_Count - 1);
            else if (b == "Wycieraczki") tv = float(sys.wipers) / 3.f;
            else if (b == "PantografGora") lit = pw ? (sys.pantoContact() ? 5 : (sys.anyPantoUp() && blink ? 5 : 0)) : 0;
            else if (b == "PantografDol") lit = (pw && !sys.anyPantoUp()) ? 4 : 0;
            else if (b == "WSZal") lit = sys.ws ? 1 : 0;
            else if (b == "WSWyl") lit = (pw && !sys.ws) ? 2 : 0;
            else if (b == "DrzwiL" || b == "DrzwiP") {
                // L/P wzgledem kabiny: A - lewa = strona 0; B - lewa = strona 1
                int side = (b == "DrzwiL") == (k == 0) ? 0 : 1;
                lit = (pw && sys.doorReleased[side]) ? 4 : 0;
            } else if (b == "DrzwiZamknij") lit = (pw && sys.doorsClosing && blink) ? 3 : 0;
            else if (b == "Czuwak") lit = (mine && (sys.caStage() > 0 || sys.testT >= 0.f) && blink) ? 3 : 0;
            if (b == "Syrena") c.held[k] = mine && sys.horn;
            if (!mine && b != "Bateria" && b != "Swiatla" && b != "Oswietlenie" && b != "Wycieraczki" && b != "HamPostojowy") lit = 0;
            c.target[k] = tv;
            c.lit[k] = lit;
            if (c.kind != CtlKind::Rotary) c.shown[k] += (tv - c.shown[k]) * (1.f - std::exp(-dt * 9.f));
            c.pressT[k] += dt;
            int n = c.node[k];
            if (n < 0) continue;
            if (c.kind == CtlKind::Rotary) {
                // kat docelowy wg nazwanych pozycji (extras "pozycje"), animowany wykladniczo
                float want = rotaryAngle(c, k, sys);
                if (c.pressT[k] > 50.f) c.pressT[k] = 50.f;
                c.shown[k] = c.shown[k] + (want - c.shown[k]) * (1.f - std::exp(-dt * 10.f));
                inst_.setRotation(n, c.restR[k] * glm::angleAxis(c.shown[k], c.axis));
            } else {
                float pr = c.held[k] ? 1.f : (c.pressT[k] < 0.3f ? std::sin(3.14159f * c.pressT[k] / 0.3f) : 0.f);
                if (c.latching && tv > 0.5f) pr = std::max(pr, 0.55f);
                inst_.setTranslation(n, c.restT[k] + c.axis * (c.skok * pr));
            }
        }
    }
    // --- wskazniki ---
    for (auto& g : gauges_) {
        float val = 0.f;
        if (g.base == "Predkosc") val = pw ? dyn.speedKmh() : 0.f;
        else if (g.base == "PG") val = sys.brakePipe;
        else if (g.base == "ZG") val = sys.mainRes;
        else if (g.base == "CH") val = sys.brakeCyl;
        else if (g.base == "Napiecie") val = pw ? sys.lineVoltage : 0.f;
        else if (g.base == "Bateria") val = sys.batteryV;
        else if (g.base == "Prad") val = pw ? dyn.lineCurrent : 0.f;
        if (g.unit == "kV") val *= 0.001f;
        float f = std::clamp((val - g.vMin) / std::max(1e-3f, g.vMax - g.vMin), 0.f, 1.01f);
        for (int k = 0; k < 2; ++k) {
            g.shown[k] += (f - g.shown[k]) * (1.f - std::exp(-dt * 7.f));
            if (g.node[k] < 0) continue;
            if (g.bar) {
                float sy = g.sMin + (g.sMax - g.sMin) * g.shown[k];
                if (std::abs(sy) < 0.001f) sy = sy < 0.f ? -0.001f : 0.001f;
                inst_.setLocal(g.node[k], model_->nodes[size_t(g.node[k])].t, g.restR[k], glm::vec3(g.restS[k].x, sy, g.restS[k].z));
            } else {
                inst_.setRotation(g.node[k], g.restR[k] * glm::angleAxis(g.katMin + (g.katMax - g.katMin) * g.shown[k], g.axis));
            }
        }
    }
    // --- swiatla / ekrany ---
    for (auto& s : sw_) {
        int st = 0;
        bool front = s.cab == act;
        switch (s.group) {
            case 0:
            case 1: st = (pw && sys.lights != Lights::Off && front) ? (sys.lights == Lights::Night ? 2 : 1) : 0; break;
            case 2: st = (pw && sys.lights != Lights::Off && s.cab >= 0 && !front && !(tailCovered && s.cab == 1)) ? 1 : 0; break;
            case 3: st = (pw && sys.interior) ? (sys.converterOn ? 2 : 1) : 0; break;
            case 4: st = pw ? 1 : 0; break;
            case 5: st = (sys.cabActive() && front) ? 1 : 0; break;
            case 6: st = controls_[size_t(s.ctl)].lit[s.cab]; break;
        }
        s.state = st;
    }
    inst_.updateWorld();
}

float TrainVisual::rotaryAngle(const Control& c, int k, const Systems& sys) const {
    auto pos = [&](const char* name, float def) {
        auto it = c.poz.find(name);
        return it != c.poz.end() ? it->second : def;
    };
    auto lin = [&](float f) { return c.katMin + (c.katMax - c.katMin) * std::clamp(f, 0.f, 1.f); };
    const bool mine = k == int(sys.activeCab);
    const std::string& b = c.base;
    if (b == "Swiatla") {
        if (sys.lights == Lights::Day) return pos("dzienne", lin(0.66f));
        if (sys.lights == Lights::Night) return pos("drogowe", lin(1.f));
        return pos("wyl", lin(0.33f));
    }
    if (b == "ZaworHamulca") {
        int v = mine ? sys.valve : int(VP_Odciecie);
        float hMin = pos("hamowanie_min", lin(0.45f)), hMax = pos("hamowanie_max", lin(0.8f));
        switch (v) {
            case VP_Napelnianie: return pos("napelnianie", c.katMin);
            case VP_Jazda: return pos("jazda", lin(0.2f));
            case VP_Odciecie: return pos("odciecie", lin(0.33f));
            case VP_Ham1: return hMin;
            case VP_Ham2: return hMin + (hMax - hMin) / 3.f;
            case VP_Ham3: return hMin + 2.f * (hMax - hMin) / 3.f;
            case VP_HamPelne: return hMax;
            default: return pos("nagle", c.katMax);
        }
    }
    if (b == "Kierunek") {
        int d = mine ? sys.direction : 0;
        return d > 0 ? pos("przod", c.katMax) : d < 0 ? pos("tyl", c.katMin) : pos("zero", lin(0.5f));
    }
    if (b == "Nastawnik") {
        float f = mine ? float(sys.controller) / kCtrlNotches : 0.f;
        float z = pos("zero", lin(0.5f));
        return f >= 0.f ? z + (pos("jazda_max", c.katMax) - z) * f : z + (z - pos("hamowanie_max", c.katMin)) * f;
    }
    if (b == "Wycieraczki") {
        static const char* n[4] = {"wyl", "interwal", "wolno", "szybko"};
        int w = std::clamp(sys.wipers, 0, 3);
        return pos(n[w], lin(float(w) / 3.f));
    }
    if (b == "KluczKabiny") return (mine && sys.cabKey) ? pos("zal", c.katMax) : pos("wyl", c.katMin);
    if (b == "Bateria") return sys.battery ? pos("zal", c.katMax) : pos("wyl", c.katMin);
    if (b == "Oswietlenie") return sys.interior ? pos("zal", c.katMax) : pos("wyl", c.katMin);
    if (b == "Przetwornica") return sys.converterCmd ? pos("zal", c.katMax) : pos("wyl", c.katMin);
    if (b == "Sprezarka") return sys.compressorCmd ? pos("zal", c.katMax) : pos("wyl", c.katMin);
    if (b == "HamPostojowy") return sys.parkingApplied ? pos("zal", c.katMax) : pos("wyl", c.katMin);
    if (b == "Syrena") return c.held[k] ? c.katMax : c.katMin;
    return lin(c.target[k]);
}

// ---------------------------------------------------------------------------
gfx::MaterialId TrainVisual::variant(gfx::MaterialId base, int state, int group) {
    if (group == 6 && state == 0) return base;
    auto key = std::make_tuple(base, state, group);
    if (auto it = variants_.find(key); it != variants_.end()) return it->second;
    gfx::MaterialDesc d = r_->material(base);
    d.name += "_wariant";
    if (state == 0) {
        d.emissive = glm::vec3(0.f);
        d.emissiveTex = gfx::kInvalid;
        if (group == 5) {
            d.baseColor = {0.02f, 0.022f, 0.026f, 1.f};
            d.baseColorTex = gfx::kInvalid;
            d.roughness = 0.12f;
        } else {
            d.baseColor = glm::vec4(glm::vec3(d.baseColor) * 0.55f, d.baseColor.a);
        }
    } else {
        static const glm::vec3 litCol[6] = {{0, 0, 0}, {0.25f, 1.f, 0.35f}, {1.f, 0.12f, 0.08f}, {1.f, 0.78f, 0.1f}, {1.f, 1.f, 0.95f}, {0.3f, 0.55f, 1.f}};
        switch (group) {
            case 0:
            case 1: d.emissive = {1.f, 0.97f, 0.9f}; d.emissiveStrength = state == 2 ? 14.f : 6.f; break;
            case 2: d.emissive = {1.f, 0.06f, 0.03f}; d.emissiveStrength = 6.f; break;
            case 3: d.emissive = {1.f, 0.96f, 0.88f}; d.emissiveStrength = state == 2 ? 3.5f : 1.0f; break;
            case 4:
                if (glm::length(d.emissive) < 0.01f && d.emissiveTex == gfx::kInvalid) d.emissive = {1.f, 0.62f, 0.15f};
                d.emissiveStrength = std::max(d.emissiveStrength, 2.5f);
                break;
            case 5:
                if (d.emissiveTex == gfx::kInvalid && d.baseColorTex != gfx::kInvalid) d.emissiveTex = d.baseColorTex;
                if (glm::length(d.emissive) < 0.01f) d.emissive = d.emissiveTex != gfx::kInvalid ? glm::vec3(1.f) : glm::vec3(d.baseColor) * 0.8f;
                d.emissiveStrength = std::max(d.emissiveStrength, 1.4f);
                break;
            case 6: d.emissive = litCol[std::clamp(state, 0, 5)]; d.emissiveStrength = 3.5f; break;
        }
    }
    gfx::MaterialId id = r_->createMaterial(d);
    variants_[key] = id;
    return id;
}

void TrainVisual::drawSubtree(gfx::Renderer& r, int node, int state, int group, const gfx::DrawFlags& f) {
    const assets::Node& n = model_->nodes[size_t(node)];
    if (n.mesh >= 0) {
        gfx::DrawFlags ff = f;
        if (highlight_ >= 0 && inSubtree(node, highlight_)) ff.highlight = glm::vec4(1.0f, 0.85f, 0.1f, highlightStr_);
        for (const auto& p : model_->meshes[size_t(n.mesh)]) {
            gfx::MaterialId mt = (group == 5 || group == 4) && state == 1 ? variant(p.material, 1, group) : variant(p.material, state, group);
            r.draw(p.mesh, mt, inst_.world(node), ff);
        }
    }
    for (int ch : n.children) drawSubtree(r, ch, state, group, f);
}

void TrainVisual::mirrorOverride(int n, const glm::mat4& M) {
    inst_.setWorldOverride(n, M);
    if (lod_.ok && lod_.map[size_t(n)] >= 0) lod_.inst.setWorldOverride(lod_.map[size_t(n)], M);
}
void TrainVisual::mirrorRotation(int n, const glm::quat& q) {
    inst_.setRotation(n, q);
    if (lod_.ok && lod_.map[size_t(n)] >= 0) lod_.inst.setRotation(lod_.map[size_t(n)], q);
}
void TrainVisual::mirrorTranslation(int n, const glm::vec3& t) {
    inst_.setTranslation(n, t);
    if (lod_.ok && lod_.map[size_t(n)] >= 0) lod_.inst.setTranslation(lod_.map[size_t(n)], t);
}

void TrainVisual::draw(gfx::Renderer& r, const glm::vec3& camPos, bool cabView, Cab cab) {
    // z daleka (> 150 m, poza kabina): LOD1 - sama bryla zewnetrzna
    if (lod_.ok && !cabView && glm::length(center() - camPos) > lodDistance) {
        std::map<int, int> state;
        for (const auto& s : sw_) state[s.node] = s.state;
        for (const auto& [ln, mn] : lod_.lamps) lod_.inst.setVisible(ln, state[mn] > 0);
        lod_.inst.updateWorld();
        lod_.inst.draw(r);
        lodActive_ = true;
        return;
    }
    lodActive_ = false;
    bool intHidden[4] = {false, false, false, false};
    for (int c = 0; c < 4; ++c) {
        if (carInt_[c] < 0) continue;
        float d = glm::length(glm::vec3(carWorld_[c][3]) - camPos);
        intHidden[c] = cabView ? (c != (cab == Cab::A ? 0 : nCars_ - 1)) : d > 60.f;  // z kabiny pozostale wnetrza sa za sciana
        inst_.setVisible(carInt_[c], !intHidden[c]);
    }
    for (const auto& s : sw_) inst_.setVisible(s.node, false);
    inst_.updateWorld();
    inst_.draw(r);
    gfx::DrawFlags f;
    f.castShadow = false;
    for (const auto& s : sw_) {
        bool skip = false;
        for (int c = 0; c < 4; ++c)
            if (intHidden[c] && inSubtree(s.node, carInt_[c])) skip = true;
        if (s.group <= 4 && s.state == 0) skip = true;  // LGT_*: wylaczone = niewidoczne (siatki emisyjne)
        if (!skip) drawSubtree(r, s.node, s.state, s.group, f);
    }
    for (const auto& s : sw_) inst_.setVisible(s.node, true);
    inst_.updateWorld();
}

void TrainVisual::addLights(gfx::Renderer& r, const Systems& sys, bool night) const {
    const int act = int(sys.activeCab);
    const glm::mat4& W = carWorld_[act == 0 ? 0 : nCars_ - 1];
    glm::vec3 X = glm::normalize(glm::vec3(W[0])), up = glm::normalize(glm::vec3(W[1])), Z = glm::normalize(glm::vec3(W[2]));
    glm::vec3 fwd = act == 0 ? -X : X;
    glm::vec3 dir = glm::normalize(fwd - up * 0.035f);
    auto lampCenters = [&](int node, std::vector<glm::vec3>& out) {
        if (auto it = lamps_.find(node); it != lamps_.end()) {
            for (const auto& p : it->second) out.push_back(glm::vec3(inst_.world(node) * glm::vec4(p, 1.f)));
            return;
        }
        std::function<void(int)> rec = [&](int n) {
            const assets::Node& nd = model_->nodes[size_t(n)];
            if (nd.mesh >= 0)
                for (const auto& p : model_->meshes[size_t(nd.mesh)]) {
                    glm::vec3 c = glm::vec3(inst_.world(n) * glm::vec4(p.bounds.center(), 1.f));
                    glm::vec3 a = glm::vec3(inst_.world(n) * glm::vec4(p.bounds.min, 1.f));
                    glm::vec3 b = glm::vec3(inst_.world(n) * glm::vec4(p.bounds.max, 1.f));
                    float wz = std::abs(glm::dot(b - a, Z));
                    if (wz > 0.6f) {
                        out.push_back(c + Z * (wz * 0.5f - 0.12f));
                        out.push_back(c - Z * (wz * 0.5f - 0.12f));
                    } else {
                        out.push_back(c);
                    }
                }
            for (int ch : nd.children) rec(ch);
        };
        rec(node);
        if (out.empty()) out.push_back(nodePos(node));
    };
    for (const auto& s : sw_) {
        if (s.state == 0) continue;
        std::vector<glm::vec3> pts;
        if (s.group == 0 || s.group == 1) {
            lampCenters(s.node, pts);
            for (const auto& p : pts) {
                gfx::SpotLight L;
                L.position = p + fwd * 0.15f;
                L.direction = dir;
                L.color = {1.f, 0.96f, 0.88f};
                bool hi = s.state == 2;
                L.intensity = (hi ? 1100.f : 320.f) * (s.group == 1 ? 0.6f : 1.f) * (night ? 1.f : 0.6f);
                L.range = hi ? 380.f : 200.f;
                L.innerAngle = hi ? 0.08f : 0.12f;
                L.outerAngle = hi ? 0.24f : 0.32f;
                L.castShadow = false;
                r.addSpotLight(L);
            }
        } else if (s.group == 2) {
            lampCenters(s.node, pts);
            for (const auto& p : pts) {
                gfx::PointLight L;
                L.position = p - fwd * 0.3f;
                L.color = {1.f, 0.05f, 0.02f};
                L.intensity = 4.f;
                L.range = 5.f;
                r.addPointLight(L);
            }
        } else if (s.group == 3) {
            int c = std::clamp(s.node >= 0 ? (model_->nodes[size_t(s.node)].name.back() - '1') : 0, 0, 3);
            const glm::mat4& CW = carWorld_[c];
            for (float lx : {-6.5f, 0.f, 6.5f}) {
                gfx::PointLight L;
                L.position = glm::vec3(CW * glm::vec4(lx, 3.2f, 0.f, 1.f));
                L.color = {1.f, 0.95f, 0.86f};
                L.intensity = s.state == 2 ? 10.f : 3.f;
                L.range = 8.f;
                r.addPointLight(L);
            }
        }
    }
    // podswietlenie pulpitu
    if (sys.cabActive()) {
        glm::vec3 eye, f, u;
        cabEye(sys.activeCab, eye, f, u);
        gfx::PointLight L;
        L.position = eye + f * 0.7f - u * 0.45f;
        L.color = {0.75f, 0.85f, 1.f};
        L.intensity = night ? 0.8f : 0.3f;
        L.range = 1.6f;
        r.addPointLight(L);
    }
    (void)night;
}

}  // namespace sim
