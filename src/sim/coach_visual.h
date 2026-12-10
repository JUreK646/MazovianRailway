#pragma once
// ============================================================================
//  Wagony doczepione do lokomotywy (PKP IC 158A / 159A, modele z ~/Desktop/Wagony_PKP_IC):
//  ustawienie na torze za koncem B lokomotywy (wozki po luku, pudlo na cieciwie czopow),
//  obrot zestawow kolowych, swiatla koncowe ostatniego wagonu, oswietlenie wnetrza z przetwornicy,
//  LOD wg odleglosci (wnetrze tylko z bliska).
// ============================================================================
#include "assets/model.h"
#include "sim/dynamics.h"
#include "sim/ride.h"
#include "sim/train_systems.h"

#include <memory>
#include <string>
#include <vector>

namespace sim {

class CoachVisual {
public:
    void init(gfx::Renderer& r, const std::string& assetsDir);  // modele wczytywane dopiero przy pierwszym uzyciu
    void setCount(int n);                                        // 0 = lokomotywa luzem
    int count() const { return int(coaches_.size()); }
    // wozki wagonow (dla dzwieku): pozycja w swiecie i na torze (niezawinieta)
    int bogieCount() const { return 2 * count(); }
    glm::vec3 bogiePos(int i) const { return coaches_[size_t(i / 2)].bogiePos[i % 2]; }
    double bogieS(int i) const { return coaches_[size_t(i / 2)].bogieS[i % 2]; }
    float maxSlackSpeed() const;
    bool nearestDoor(const glm::vec3& p, glm::vec3& out) const;  // najblizsze drzwi wagonu (dzwiek drzwi)
    // drzwi otwierane recznie (tryb pieszy): k = 0 DOOR_1_Ym, 1 DOOR_1_Yp, 2 DOOR_2_Ym, 3 DOOR_2_Yp
    struct DoorHit {
        int coach = -1, door = -1;
        float dist = 1e30f;
    };
    DoorHit pickDoor(const glm::vec3& origin, const glm::vec3& dir) const;
    void setDoorManual(int coach, int door, bool open);
    bool doorManual(int coach, int door) const;
    float doorPos(int coach, int door) const;
    glm::vec3 doorWorld(int coach, int door) const;
    bool anyDoorMoving() const;
    int coachClass(int coach) const { return coaches_[size_t(coach)].type == 0 ? 1 : 2; }  // najszybsze przesuniecie w sprzegach (szarpniecie skladu) [m/s]
    void update(float dt, const Systems& sys, const Dynamics& dyn, const world::Track& tr, const glm::vec3& camPos);
    void draw(gfx::Renderer& r);
    float lodDistance = 60.f;       // dalej: model bez wnetrza (LOD1)
    float interiorDistance = 30.f;  // blizej: wnetrze widoczne
    float smallCullDistance = 110.f;  // dalej: drobne czesci (sruby, napisy, przewody) ukryte
    float shadowDistance = 90.f;      // dalej: wagon nie rzuca cienia

private:
    struct Nodes {
        int root = -1, bogie[2] = {-1, -1}, ws[4] = {-1, -1, -1, -1}, interior = -1;
        float wsSign[4] = {1.f, 1.f, 1.f, 1.f};
        std::vector<int> tailRear, tailFront, cabinLights, small;
        int door[4] = {-1, -1, -1, -1};  // DOOR_1_Ym, DOOR_1_Yp, DOOR_2_Ym, DOOR_2_Yp
    };
    struct Type {
        std::shared_ptr<assets::Model> full, lod;
        bool ok = false;
    };
    struct Inst {
        int type = 1;
        assets::ModelInstance full, lod;
        Nodes nf, nl;
        bool useLod = false, shadow = true;
        BodyRide ride;
        float slack = 0.f, slackV = 0.f;  // luz sprzegow: przesuniecie od lokomotywy [m]
        glm::vec3 bogiePos[2]{};
        glm::mat4 body{1.f};
        float manTgt[4]{}, manPos[4]{}, manPrev[4]{};
        float sideOpen[2]{};
        double bogieS[2]{};
    };
    bool loadTypes();
    static Nodes resolve(assets::ModelInstance& inst);
    void place(Inst& c, assets::ModelInstance& m, const Nodes& n, const glm::mat4& body, const glm::mat4 bogie[2],
               float wheelAng, bool tail, bool cabin, bool interior, bool hideSmall, const float doorOpen[4]);

    gfx::Renderer* r_ = nullptr;
    std::string dir_;
    Type types_[2];  // 0 = 158A (1 kl.), 1 = 159A (2 kl.)
    bool tried_ = false;
    std::vector<Inst> coaches_;
    float time_ = 0.f;
};

}  // namespace sim
