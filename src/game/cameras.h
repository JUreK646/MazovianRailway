#pragma once
// Kamery: kabina (rozgladanie sie, kolysanie glowy), orbita, poscigowa, przytorowa, swobodna,
// przelot w menu; plynne przejscia miedzy trybami.
#include "gfx/renderer.h"
#include "sim/dynamics.h"
#include "sim/train_visual.h"
#include "world/world.h"

#include <glm/gtc/quaternion.hpp>

namespace game {

enum class CamMode : uint8_t { Cab = 0, Orbit, Chase, Trackside, Free, Menu, Walk };
const char* camModeName(CamMode m);

struct CamInput {
    float dt = 0.f;
    float mdx = 0.f, mdy = 0.f, wheel = 0.f;
    bool look = false;  // PPM przytrzymany (mysz przechwycona)
    bool fwd = false, back = false, left = false, right = false, up = false, down = false, fast = false;
    float sens = 1.f;
};

class CameraRig {
public:
    CamMode mode = CamMode::Orbit;
    void setMode(CamMode m, bool instant = false);
    void presetExt34();
    void setMenuTime(float t) { menuT_ = t; }
    void setOrbit(float yaw, float pitch, float dist, float focusX) { orbYaw_ = yaw; orbPitch_ = pitch; orbDist_ = dist; orbFocusX_ = focusX; }  // widok 3/4 na czolo kabiny A
    void update(const CamInput& in, const sim::TrainVisual& vis, const sim::Dynamics& dyn, const sim::Systems& sys,
                const world::World& w, int width, int height);
    const gfx::Camera& camera() const { return cam_; }
    glm::vec3 position() const { return cam_.position; }
    glm::vec3 rayDir(float mx, float my) const;
    bool onScreen(const glm::vec3& p, float margin = 0.8f) const;
    void nudgeToward(const glm::vec3& p, const sim::TrainVisual& vis, sim::Cab cab);  // tylko w kabinie
    void resetCabLook() { cabYaw_ = 0.f; cabPitch_ = -0.36f; }
    void setCabLook(float yaw, float pitch) { cabYaw_ = yaw; cabPitch_ = pitch; }
    float fovDeg = 64.f;
    bool preview = false;  // menu "Nowa jazda": podglad 3D skladu (obrot myszą)
    // tryb pieszy: licznik krokow (dzwiek), nawierzchnia pod stopami (0 tluczen/ziemia, 1 peron), pozycja stop
    int walkSteps() const { return walkSteps_; }
    int walkSurface() const { return walkSurface_; }
    bool walkRunning() const { return walkRun_; }
    glm::vec3 walkFeet() const { return walkPos_; }

private:
    void ideal(const CamInput& in, const sim::TrainVisual& vis, const sim::Dynamics& dyn, const sim::Systems& sys,
               const world::World& w, glm::vec3& pos, glm::quat& rot, float& fov);

    gfx::Camera cam_;
    float prevYaw_ = -2.05f, prevPitch_ = 0.15f, prevDist_ = 42.f, prevFocus_ = -8.f;
    glm::vec3 curPos_{-30.f, 4.f, 20.f};
    glm::quat curRot_{1, 0, 0, 0};
    float curFov_ = 60.f;
    glm::vec3 fromPos_{0.f};
    glm::quat fromRot_{1, 0, 0, 0};
    float fromFov_ = 60.f;
    float blend_ = 1.f;
    bool started_ = false;

    float cabYaw_ = 0.f, cabPitch_ = -0.36f;
    float nudgeYaw_ = 0.f, nudgePitch_ = 0.f, nudgeT_ = -1.f;
    float orbYaw_ = -2.0f, orbPitch_ = 0.22f, orbDist_ = 62.f, orbFocusX_ = 0.f;
    float chaseDist_ = 13.f;
    glm::vec3 chasePos_{0.f};
    bool chaseInit_ = false;
    double trackS_ = 0.0;
    int trackSide_ = 1;
    bool trackValid_ = false;
    glm::vec3 freePos_{0.f};
    float freeYaw_ = 0.f, freePitch_ = 0.f;
    float menuT_ = 0.f;
    // tryb pieszy: stopy gracza na ziemi, predkosc pionowa (skok/upadek), kolysanie glowy
    glm::vec3 walkPos_{0.f};
    float walkYaw_ = 0.f, walkPitch_ = 0.f, walkVy_ = 0.f, walkBob_ = 0.f, walkBobAmp_ = 0.f;
    bool walkInit_ = false, walkFromCab_ = false, walkGround_ = true, walkRun_ = false;
    int walkSteps_ = 0, walkSurface_ = 0;
    float time_ = 0.f;
    float swayX_ = 0.f, swayZ_ = 0.f;
    int viewW_ = 1, viewH_ = 1;
};

}  // namespace game
