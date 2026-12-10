#pragma once
// ============================================================================
//  ER75 - wizualizacja: ustawienie przegubowego skladu na torze (wozki + pudla czlonow),
//  obrot zestawow kolowych, uginanie zawieszenia, pantografy (klipy), drzwi, swiatla,
//  animacja sterownikow CTL_* i wskazowek IND_*, wybor mysza, podswietlenie poradnika.
// ============================================================================
#include "assets/model.h"
#include "sim/dynamics.h"
#include "sim/ride.h"
#include "sim/train_systems.h"
#include "sim/vehicle.h"

#include <glm/gtc/quaternion.hpp>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace sim {

enum class CtlKind : uint8_t { Button, Rotary };

struct Control {
    std::string base;          // np. "Bateria" (bez CTL_ i sufiksu)
    int node[2] = {-1, -1};    // kabina A, B
    CtlKind kind = CtlKind::Button;
    std::string typ, opis;
    glm::vec3 axis{0, 0, 1};   // lokalna os obrotu / kierunek wcisniecia
    float katMin = 0.f, katMax = 0.f;  // radiany
    float skok = 0.006f;       // [m]
    bool latching = false;     // przycisk zatrzaskowy (pozostaje wcisniety, gdy aktywny)
    std::map<std::string, float> poz;  // nazwane pozycje [rad] (extras "pozycje")
    glm::quat restR[2];
    glm::vec3 restT[2]{};
    float target[2] = {0.f, 0.f};  // 0..1 (obrotowe)
    float shown[2] = {0.f, 0.f};
    float pressT[2] = {9.f, 9.f};  // czas od wcisniecia (animacja przycisku)
    bool held[2] = {false, false};
    int lit[2] = {0, 0};           // 0 = zgaszony, 1.. = kolor lampki
};

struct Gauge {
    std::string base;
    int node[2] = {-1, -1};
    glm::vec3 axis{0, 0, 1};
    float katMin = 0.f, katMax = 0.f, vMin = 0.f, vMax = 1.f;
    bool bar = false;          // "slupek": wartosc jako skala lokalnej osi Y
    float sMin = 0.f, sMax = 1.f;
    std::string unit;
    glm::vec3 restS[2]{glm::vec3(1.f), glm::vec3(1.f)};
    glm::quat restR[2];
    float shown[2] = {0.f, 0.f};
};

struct DoorLeaf {
    int node = -1;
    int side = 0;              // 0 = +Z modelu (Ym), 1 = -Z (Yp)
    glm::vec3 restT{0.f};
    glm::vec3 outLocal{0.f}, slideLocal{0.f};  // przesuniecia w ukladzie rodzica (0.04 m / 0.65 m)
    bool hinge = false;        // lokomotywa: drzwi kabiny na zawiasie
    int cab = -1;              // 0 = A, 1 = B (drzwi kabiny)
    glm::quat restR{1, 0, 0, 0};
    glm::vec3 axisLocal{0, 1, 0};
    float angle = 0.f;         // [rad] pelne otwarcie
    float manTgt = 0.f, manPos = 0.f, manPrev = 0.f;  // otwieranie reczne (tryb pieszy)
};

// Wczytanie modelu .glb raz na sciezke (wspolne dla lokomotyw i wagonow).
std::shared_ptr<assets::Model> loadModelCached(const std::string& path, gfx::Renderer& r);

class TrainVisual {
public:
    bool tailCovered = false;  // za koncem B doczepione wagony - swiatla koncowe tej strony zgaszone
    bool init(gfx::Renderer& r, const std::string& assetsDir);
    const assets::Model* model() const { return model_.get(); }
    int nCars() const { return nCars_; }
    assets::ModelInstance& instance() { return inst_; }

    void update(float dt, const Systems& sys, const Dynamics& dyn, const world::Track& tr);
    void draw(gfx::Renderer& r, const glm::vec3& camPos, bool cabView, Cab cab);
    void addLights(gfx::Renderer& r, const Systems& sys, bool night) const;

    // sterowniki
    Control* control(const std::string& base);
    int controlNode(const std::string& base, Cab c) const;
    const Control* controlByNode(int node, Cab* cabOut = nullptr) const;
    void press(const std::string& base, Cab c);
    void setHeld(const std::string& base, Cab c, bool held);
    int pickControl(const glm::vec3& origin, const glm::vec3& dir, float* dist = nullptr) const;
    void setHighlight(int node, float strength);  // -1 = brak
    int highlightNode() const { return highlight_; }
    // drzwi klikane w trybie pieszym: indeks skrzydla albo -1
    int pickDoor(const glm::vec3& origin, const glm::vec3& dir, float* dist) const;
    void setDoorManual(int i, bool open);
    bool doorManual(int i) const { return i >= 0 && i < int(doors_.size()) && doors_[size_t(i)].manTgt > 0.5f; }
    float doorPos(int i) const { return i >= 0 && i < int(doors_.size()) ? doors_[size_t(i)].manPos : 0.f; }
    bool doorIsCab(int i) const { return i >= 0 && i < int(doors_.size()) && doors_[size_t(i)].hinge; }
    int doorCab(int i) const { return i >= 0 && i < int(doors_.size()) ? doors_[size_t(i)].cab : -1; }
    glm::vec3 doorWorld(int i) const { return i >= 0 && i < int(doors_.size()) ? nodeCenter(doors_[size_t(i)].node) : glm::vec3(0.f); }
    bool anyDoorMoving() const;

    // geometria
    glm::vec3 nodePos(int node) const;
    glm::vec3 nodeCenter(int node) const;  // srodek bryl (AABB) w swiecie
    const glm::mat4& carWorld(int car) const { return carWorld_[car < nCars_ ? car : nCars_ - 1]; }
    const glm::mat4& bogieWorld(int b) const { return bogieWorld_[b]; }
    bool cabEye(Cab c, glm::vec3& eye, glm::vec3& fwd, glm::vec3& up) const;
    glm::vec3 center() const;
    float pantoOffset(int i) const { return pantoOffset_[i]; }  // od sprzegu A [m]
    float pantoHeight(int i) const { return pantoH_[i]; }
    float pantoMin(int i) const;
    float pantoMax(int i) const;
    glm::vec3 pantoHead(int i) const;
    bool pantoSparkPending(int i) { bool b = spark_[i]; spark_[i] = false; return b; }
    std::vector<std::string> nodeReport() const;
    float lodDistance = 150.f;  // odleglosc przelaczenia na er75_lod1.glb [m]
    bool lodActive() const { return lodActive_; }

private:
    struct Switchable {
        int node = -1;
        int group = 0;  // 0 czolowe, 1 gorne, 2 koncowe, 3 wnetrze, 4 wyswietlacz, 5 ekran, 6 sterownik
        int cab = 0;    // 0 = A, 1 = B, -1 = n/d
        int ctl = -1;   // indeks w controls_ (group 6)
        int state = 0;  // 0 = wylaczone, 1.. = wlaczone (kolor/natezenie)
    };
    gfx::MaterialId variant(gfx::MaterialId base, int state, int group);
    void drawSubtree(gfx::Renderer& r, int node, int state, int group, const gfx::DrawFlags& f);
    void collectSwitchables();
    void buildPantoTables();
    bool inSubtree(int node, int root) const;

    gfx::Renderer* r_ = nullptr;
    std::shared_ptr<assets::Model> model_;
    int nCars_ = 4;
    assets::ModelInstance inst_;
    struct Lod {
        std::shared_ptr<assets::Model> model;
        assets::ModelInstance inst;
        std::vector<int> map;  // wezel modelu glownego -> wezel LOD1
        int clip[2] = {-1, -1};
        std::vector<std::pair<int, int>> lamps;  // (wezel LOD1, wezel glowny) swiatel LGT_*
        bool ok = false;
    } lod_;
    bool lodActive_ = false;
    void mirrorOverride(int n, const glm::mat4& M);
    void mirrorRotation(int n, const glm::quat& q);
    void mirrorTranslation(int n, const glm::vec3& t);
    std::map<int, std::vector<glm::vec3>> lamps_;  // LGT_*: pozycje lamp (lokalne, z extras "lampy")
    float rotaryAngle(const Control& c, int cab, const Systems& sys) const;

    int car_[4] = {-1, -1, -1, -1}, carInt_[4] = {-1, -1, -1, -1};
    int bogie_[5] = {-1, -1, -1, -1, -1};
    std::vector<std::pair<int, int>> wheelsets_;  // (wezel, wozek)
    int panto_[2] = {-1, -1}, pantoClip_[2] = {-1, -1};
    std::vector<int> foldClips_;  // pantografy nieuzywane (zawsze zlozone)
    std::vector<float> pantoT_[2], pantoHt_[2];  // tabela czas -> wysokosc
    float pantoOffset_[2] = {29.07f, 45.21f};
    float pantoH_[2] = {4.3f, 4.3f};
    bool pantoContact_[2] = {false, false}, spark_[2] = {false, false};
    int cam_[2] = {-1, -1};
    std::vector<DoorLeaf> doors_;
    std::vector<Control> controls_;
    std::vector<Gauge> gauges_;
    std::vector<Switchable> sw_;
    std::map<std::tuple<gfx::MaterialId, int, int>, gfx::MaterialId> variants_;
    int highlight_ = -1;
    float highlightStr_ = 0.f;
    float time_ = 0.f;

    BodyRide ride_[4];  // zawieszenie pudel: styki, rozjazdy, kolysanie
    glm::mat4 carWorld_[4]{glm::mat4(1.f), glm::mat4(1.f), glm::mat4(1.f), glm::mat4(1.f)};
    glm::mat4 bogieWorld_[5]{glm::mat4(1.f), glm::mat4(1.f), glm::mat4(1.f), glm::mat4(1.f), glm::mat4(1.f)};
    glm::vec3 fwdA_{-1, 0, 0};
};

}  // namespace sim
