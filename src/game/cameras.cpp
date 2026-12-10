#include "game/cameras.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace game {

namespace {
glm::quat lookRot(const glm::vec3& dir, const glm::vec3& up) {
    glm::vec3 d = glm::normalize(dir);
    glm::vec3 u = std::abs(glm::dot(d, glm::normalize(up))) > 0.995f ? glm::vec3(0, 0, 1) : up;
    return glm::quatLookAtRH(d, u);
}
float smooth01(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}
}  // namespace

const char* camModeName(CamMode m) {
    switch (m) {
        case CamMode::Cab: return "Kabina";
        case CamMode::Orbit: return "Orbita";
        case CamMode::Chase: return "Pościgowa";
        case CamMode::Trackside: return "Przy torze";
        case CamMode::Free: return "Swobodna";
        case CamMode::Menu: return "Menu";
        case CamMode::Walk: return "Pieszo";
    }
    return "";
}

void CameraRig::setMode(CamMode m, bool instant) {
    if (m == CamMode::Free) {
        freePos_ = curPos_;
        glm::vec3 f = curRot_ * glm::vec3(0, 0, -1);
        freePitch_ = std::asin(std::clamp(f.y, -1.f, 1.f));
        freeYaw_ = std::atan2(f.x, f.z);
    }
    if (m == CamMode::Trackside) trackValid_ = false;
    if (m == CamMode::Walk && mode != CamMode::Walk) {
        walkInit_ = false;
        walkFromCab_ = mode != CamMode::Free;  // z kamer pociagu: obok drzwi kabiny; ze swobodnej: tam gdzie kamera
    }
    if (m == CamMode::Chase) chaseInit_ = false;
    if (m == CamMode::Orbit && mode != CamMode::Orbit) orbFocusX_ = 0.f;
    if (!instant && started_ && m != mode) {
        fromPos_ = curPos_;
        fromRot_ = curRot_;
        fromFov_ = curFov_;
        blend_ = 0.f;
    } else if (instant) {
        blend_ = 1.f;
    }
    mode = m;
}

void CameraRig::presetExt34() {
    // strona prawa (wzgledem jazdy kabina A) - po lewej stoja hale zakladu
    orbYaw_ = -2.25f;
    orbPitch_ = 0.11f;
    orbDist_ = 30.f;
    orbFocusX_ = -22.f;
}

void CameraRig::nudgeToward(const glm::vec3& p, const sim::TrainVisual& vis, sim::Cab cab) {
    if (mode != CamMode::Cab) return;
    glm::vec3 eye, f, u;
    vis.cabEye(cab, eye, f, u);
    glm::vec3 r = glm::normalize(glm::cross(f, u));
    glm::vec3 d = glm::normalize(p - eye);
    nudgeYaw_ = std::clamp(std::atan2(glm::dot(d, -r), glm::dot(d, f)), -2.4f, 2.4f);
    nudgePitch_ = std::clamp(std::asin(std::clamp(glm::dot(d, u), -1.f, 1.f)) + 0.05f, -1.1f, 0.6f);
    nudgeT_ = 0.f;
}

glm::vec3 CameraRig::rayDir(float mx, float my) const {
    glm::mat4 inv = glm::inverse(cam_.proj * cam_.view);
    float W = viewW_ > 0 ? float(viewW_) : 1.f, H = viewH_ > 0 ? float(viewH_) : 1.f;
    glm::vec4 a = inv * glm::vec4(2.f * mx / W - 1.f, 1.f - 2.f * my / H, -1.f, 1.f);
    glm::vec4 b = inv * glm::vec4(2.f * mx / W - 1.f, 1.f - 2.f * my / H, 1.f, 1.f);
    return glm::normalize(glm::vec3(b) / b.w - glm::vec3(a) / a.w);
}

bool CameraRig::onScreen(const glm::vec3& p, float margin) const {
    glm::vec4 c = cam_.proj * cam_.view * glm::vec4(p, 1.f);
    if (c.w <= 0.05f) return false;
    glm::vec3 n = glm::vec3(c) / c.w;
    return std::abs(n.x) < margin && std::abs(n.y) < margin;
}

void CameraRig::ideal(const CamInput& in, const sim::TrainVisual& vis, const sim::Dynamics& dyn, const sim::Systems& sys,
                      const world::World& w, glm::vec3& pos, glm::quat& rot, float& fov) {
    const world::Track& tr = w.track();
    const float dt = in.dt;
    const glm::mat4& B3 = vis.bogieWorld(2);
    const glm::vec3 tX = glm::normalize(glm::vec3(B3[0])), tY = glm::normalize(glm::vec3(B3[1])), tZ = glm::normalize(glm::vec3(B3[2]));
    auto clampGround = [&](glm::vec3& p, float minH) { p.y = std::max(p.y, w.groundHeight(p.x, p.z) + minH); };
    const float lookK = 0.0026f * in.sens;

    switch (mode) {
        case CamMode::Cab: {
            glm::vec3 eye, f, u;
            vis.cabEye(sys.activeCab, eye, f, u);
            glm::vec3 r = glm::normalize(glm::cross(f, u));
            if (in.look) {
                cabYaw_ -= in.mdx * lookK;
                cabPitch_ -= in.mdy * lookK;
                if (std::abs(in.mdx) + std::abs(in.mdy) > 2.f) nudgeT_ = -1.f;
            }
            if (nudgeT_ >= 0.f) {
                nudgeT_ += dt;
                float k = 1.f - std::exp(-dt * 3.2f);
                cabYaw_ += (nudgeYaw_ - cabYaw_) * k;
                cabPitch_ += (nudgePitch_ - cabPitch_) * k;
                if (nudgeT_ > 2.0f) nudgeT_ = -1.f;
            }
            cabYaw_ = std::clamp(cabYaw_, -2.6f, 2.6f);
            cabPitch_ = std::clamp(cabPitch_, -1.2f, 0.9f);
            if (in.wheel != 0.f) fovDeg = std::clamp(fovDeg - in.wheel * 4.f, 28.f, 80.f);
            // kolysanie glowy: przyspieszenie wzdluzne i poprzeczne + drgania
            float sf = std::clamp(dyn.speedKmh() / 100.f, 0.f, 1.f);
            float aF = dyn.accel * (sys.activeCab == sim::Cab::A ? 1.f : -1.f);
            float tx = std::clamp(dyn.latAccel, -1.2f, 1.2f) * 0.012f + 0.004f * sf * std::sin(time_ * 1.3f);
            float tz = std::clamp(-aF * 0.018f, -0.035f, 0.035f);
            swayX_ += (tx - swayX_) * (1.f - std::exp(-dt * 2.5f));
            swayZ_ += (tz - swayZ_) * (1.f - std::exp(-dt * 2.0f));
            float bob = sf * (0.0035f * std::sin(time_ * 7.1f) + 0.002f * std::sin(time_ * 12.3f));
            pos = eye + r * swayX_ + f * swayZ_ + u * bob;
            glm::vec3 d = glm::angleAxis(cabYaw_, u) * f;
            glm::vec3 r2 = glm::normalize(glm::cross(d, u));
            d = glm::angleAxis(cabPitch_, r2) * d;
            glm::vec3 upTilt = glm::normalize(u + r * (swayX_ * 0.5f));
            rot = lookRot(d, upTilt);
            fov = fovDeg;
            break;
        }
        case CamMode::Orbit:
        case CamMode::Menu: {
            if (mode == CamMode::Menu && preview) {
                // podglad 3D w menu "Nowa jazda": powolny ruch + obrot/zoom myszą
                menuT_ += dt;
                if (in.look) {
                    prevYaw_ -= in.mdx * lookK;
                    prevPitch_ = std::clamp(prevPitch_ + in.mdy * lookK, 0.f, 1.2f);
                }
                if (in.wheel != 0.f) prevDist_ = std::clamp(prevDist_ * std::pow(0.88f, in.wheel), 14.f, 130.f);
                float k = 1.f - std::exp(-dt * 3.f);
                orbYaw_ += (prevYaw_ + 0.5f * std::sin(menuT_ * 0.07f) - orbYaw_) * k;
                orbPitch_ += (prevPitch_ - orbPitch_) * k;
                orbDist_ += (prevDist_ - orbDist_) * k;
                orbFocusX_ += (prevFocus_ - orbFocusX_) * k;
            } else if (mode == CamMode::Menu) {
                menuT_ += dt;
                float t = menuT_;
                // przelot po otwartej stronie (prawej), od czola kabiny A wzdluz skladu
                orbYaw_ = -2.05f + 0.75f * std::sin(t * 0.06f);
                orbPitch_ = 0.09f + 0.07f * std::sin(t * 0.13f + 1.f);
                orbDist_ = 27.f + 8.f * std::sin(t * 0.085f);
                orbFocusX_ = -20.f + 10.f * std::sin(t * 0.045f);
            } else {
                if (in.look) {
                    orbYaw_ -= in.mdx * lookK;
                    orbPitch_ = std::clamp(orbPitch_ + in.mdy * lookK, -0.08f, 1.45f);
                }
                if (in.wheel != 0.f) orbDist_ = std::clamp(orbDist_ * std::pow(0.88f, in.wheel), 7.f, 260.f);
            }
            // krotszy pojazd (lokomotywa 19 m): kamera blizej i ognisko blizej srodka
            const float vFocus = sim::veh().length / 74.278f, vDist = sim::veh().loco ? 0.5f : 1.f;
            glm::vec3 focus = vis.center() + tX * (orbFocusX_ * vFocus) - tY * 0.4f;
            glm::vec3 off = (orbDist_ * vDist) * (std::cos(orbPitch_) * (std::sin(orbYaw_) * tX + std::cos(orbYaw_) * tZ) + std::sin(orbPitch_) * tY);
            pos = focus + off;
            clampGround(pos, 0.6f);
            rot = lookRot(focus - pos, glm::vec3(0, 1, 0));
            fov = mode == CamMode::Menu ? 50.f : 55.f;
            break;
        }
        case CamMode::Chase: {
            if (in.wheel != 0.f) chaseDist_ = std::clamp(chaseDist_ * std::pow(0.88f, in.wheel), 8.f, 150.f);
            int f = dyn.forwardS(sys.activeCab);
            // konce calego skladu (wagony za koncem B lokomotywy)
            const double endA = dyn.sA, endB = dyn.sA - dyn.orient * sim::trainLength();
            double tail = sys.activeCab == sim::Cab::A ? endB : endA;
            double head = sys.activeCab == sim::Cab::A ? endA : endB;
            world::TrackSample ts = tr.sample(float(sim::trackWrap(tr, tail - f * chaseDist_)));
            glm::vec3 want = ts.pos + ts.up * (3.6f + chaseDist_ * 0.07f) + ts.right * 1.2f;
            if (!chaseInit_) {
                chasePos_ = want;
                chaseInit_ = true;
            }
            chasePos_ += (want - chasePos_) * (1.f - std::exp(-dt * 8.f));
            pos = chasePos_;
            clampGround(pos, 1.0f);
            world::TrackSample hs = tr.sample(float(sim::trackWrap(tr, head)));
            glm::vec3 target = 0.5f * (hs.pos + vis.center()) + glm::vec3(0, 1.0f, 0);
            rot = lookRot(target - pos, glm::vec3(0, 1, 0));
            fov = 55.f;
            break;
        }
        case CamMode::Trackside: {
            int f = dyn.forwardS(sys.activeCab);
            if (std::abs(dyn.v) > 0.3) f = (dyn.v > 0 ? 1 : -1) * dyn.orient;
            double head = (f == dyn.orient) ? dyn.sA : dyn.sA - dyn.orient * sim::trainLength();  // czolo w kierunku ruchu
            float ahead = trackValid_ ? sim::aheadDist(tr, head, trackS_, f) : -1e9f;
            if (!trackValid_ || ahead < -sim::trainLength() - 140.f || ahead > 900.f) {
                trackS_ = sim::trackWrap(tr, head + f * (std::abs(dyn.v) > 3.0 ? 260.0 : 90.0));
                trackSide_ = -trackSide_;
                trackValid_ = true;
            }
            world::TrackSample ts = tr.sample(float(trackS_));
            pos = ts.pos + ts.right * (7.5f * float(trackSide_)) + ts.up * 1.65f;
            clampGround(pos, 1.6f);
            glm::vec3 target = vis.center() - glm::vec3(0, 0.6f, 0);
            float d = glm::length(target - pos);
            rot = lookRot(target - pos, glm::vec3(0, 1, 0));
            fov = std::clamp(glm::degrees(2.f * std::atan(30.f / std::max(d, 1.f))), 10.f, 62.f);
            break;
        }
        case CamMode::Walk: {
            const glm::vec3 Yup(0, 1, 0);
            if (!walkInit_) {
                glm::vec3 f = curRot_ * glm::vec3(0, 0, -1);
                walkPos_ = curPos_;
                if (walkFromCab_) {  // wyjscie z kabiny: obok lokomotywy, przy drzwiach kabiny
                    glm::vec3 eye, cf, cu;
                    vis.cabEye(sys.activeCab, eye, cf, cu);
                    walkPos_ = eye - cf * 1.2f + glm::normalize(glm::cross(cf, cu)) * 2.6f;
                    f = -glm::normalize(glm::cross(cf, cu));
                }
                walkPos_.y = w.groundHeight(walkPos_.x, walkPos_.z);
                walkYaw_ = std::atan2(f.x, f.z);
                walkPitch_ = 0.f;
                walkVy_ = 0.f;
                walkInit_ = true;
            }
            if (in.look) {
                walkYaw_ -= in.mdx * lookK;
                walkPitch_ = std::clamp(walkPitch_ - in.mdy * lookK, -1.45f, 1.45f);
            }
            const glm::vec3 fw(std::sin(walkYaw_), 0.f, std::cos(walkYaw_));
            const glm::vec3 rt = glm::normalize(glm::cross(fw, Yup));
            glm::vec3 mv(0.f);
            if (in.fwd) mv += fw;
            if (in.back) mv -= fw;
            if (in.right) mv += rt;
            if (in.left) mv -= rt;
            const bool moving = glm::length(mv) > 0.1f;
            const float sp = in.fast ? 4.8f : 1.55f;  // marsz / bieg [m/s]
            if (moving) walkPos_ += glm::normalize(mv) * sp * dt * (walkGround_ ? 1.f : 0.7f);
            // sklad jest przeszkoda: wypchniecie na bok (tez gdy pociag najezdza)
            {
                const world::Track& tr = w.track();
                const double a = dyn.sA, b = dyn.sA - dyn.orient * sim::trainLength();
                const double lo = std::min(a, b), hi = std::max(a, b);
                double best = lo;
                float bd = 1e30f;
                auto d2 = [&](double s) {
                    glm::vec3 q = tr.sample(float(sim::trackWrap(tr, s))).pos - walkPos_;
                    return q.x * q.x + q.z * q.z;
                };
                for (double s = lo; s <= hi + 0.01; s += 2.0)
                    if (float d = d2(s); d < bd) bd = d, best = s;
                for (double s = std::max(lo, best - 2.0); s <= std::min(hi, best + 2.0); s += 0.25)
                    if (float d = d2(s); d < bd) bd = d, best = s;
                if (bd < 25.f) {
                    world::TrackSample ts = tr.sample(float(sim::trackWrap(tr, best)));
                    glm::vec3 q = walkPos_ - ts.pos;
                    glm::vec3 t = glm::normalize(glm::vec3(ts.tangent.x, 0.f, ts.tangent.z));
                    glm::vec3 rr = glm::normalize(glm::vec3(ts.right.x, 0.f, ts.right.z));
                    float along = glm::dot(q, t), lat = glm::dot(q, rr);
                    const float R = 1.72f;  // pol szerokosci pudla + promien gracza
                    bool beside = (best > lo + 0.05 && best < hi - 0.05) || std::abs(along) < 0.4f;
                    if (beside && std::abs(lat) < R && walkPos_.y < ts.pos.y + 4.3f) walkPos_ += rr * ((lat >= 0.f ? R : -R) - lat);
                }
            }
            // perony (0.76 m nad glowka szyny, krawedz 1.725 m od osi toru, szerokosc 5.6 m): mozna na nich stac,
            // krawedzi nie da sie przejsc z poziomu toru - trzeba wskoczyc (skok)
            float g = w.groundHeight(walkPos_.x, walkPos_.z);
            walkSurface_ = 0;
            {
                const world::Track& tr = w.track();
                for (const auto& st : tr.stations()) {
                    float bestD = 1e30f, bestS = st.sStart;
                    for (float s = st.sStart; s <= st.sEnd; s += 4.f) {
                        glm::vec3 q = tr.sample(s).pos - walkPos_;
                        float d = q.x * q.x + q.z * q.z;
                        if (d < bestD) bestD = d, bestS = s;
                    }
                    if (bestD > 80.f * 80.f) continue;
                    for (float s = std::max(st.sStart, bestS - 4.f); s <= std::min(st.sEnd, bestS + 4.f); s += 0.5f) {
                        glm::vec3 q = tr.sample(s).pos - walkPos_;
                        float d = q.x * q.x + q.z * q.z;
                        if (d < bestD) bestD = d, bestS = s;
                    }
                    world::TrackSample ts = tr.sample(bestS);
                    glm::vec3 rr = glm::normalize(glm::vec3(ts.right.x, 0.f, ts.right.z));
                    glm::vec3 tt = glm::normalize(glm::vec3(ts.tangent.x, 0.f, ts.tangent.z));
                    glm::vec3 q = walkPos_ - ts.pos;
                    float lat = glm::dot(q, rr) * float(st.side), along = glm::dot(q, tt);
                    const bool within = (bestS > st.sStart + 0.3f && bestS < st.sEnd - 0.3f) || std::abs(along) < 0.3f;
                    if (!within || lat < 1.70f || lat > 7.35f) continue;
                    const float top = ts.pos.y + 0.76f;
                    if (walkPos_.y >= top - 0.45f || lat < 4.5f) {  // na peronie; od strony toru wchodzi sie na krawedz (0.76 m)
                        g = std::max(g, top);
                        walkSurface_ = 1;
                    } else {  // wysoka tylna sciana peronu (od strony terenu) - nie do przejscia
                        walkPos_ += rr * float(st.side) * (7.40f - lat);
                    }
                }
            }
            // grawitacja, skok, stanie na ziemi
            if (walkGround_ && in.up) walkVy_ = 3.4f, walkGround_ = false;
            walkVy_ -= 9.81f * dt;
            walkPos_.y += walkVy_ * dt;
            if (walkPos_.y <= g) {
                walkPos_.y = g;
                walkVy_ = 0.f;
                walkGround_ = true;
            } else if (walkPos_.y - g < 0.05f && walkVy_ <= 0.f) {
                walkGround_ = true;
            } else {
                walkGround_ = false;
            }
            // kolysanie glowy przy chodzeniu
            walkBobAmp_ += ((moving && walkGround_ ? (in.fast ? 1.f : 0.55f) : 0.f) - walkBobAmp_) * std::min(1.f, dt * 6.f);
            {
                const float before = walkBob_;
                walkBob_ += dt * (in.fast ? 15.5f : 10.f) * (moving && walkGround_ ? 1.f : 0.f);
                if (std::floor(walkBob_ / 3.14159265f) != std::floor(before / 3.14159265f)) ++walkSteps_;  // krok co pol okresu
                walkRun_ = in.fast;
            }
            const float by = 0.045f * walkBobAmp_ * std::sin(walkBob_), bx = 0.025f * walkBobAmp_ * std::sin(walkBob_ * 0.5f);
            pos = walkPos_ + glm::vec3(0.f, 1.70f + by, 0.f) + rt * bx;
            glm::vec3 look{std::cos(walkPitch_) * std::sin(walkYaw_), std::sin(walkPitch_), std::cos(walkPitch_) * std::cos(walkYaw_)};
            rot = lookRot(look, Yup);
            fov = 62.f;
            break;
        }
        case CamMode::Free: {
            if (in.look) {
                freeYaw_ -= in.mdx * lookK;
                freePitch_ = std::clamp(freePitch_ - in.mdy * lookK, -1.5f, 1.5f);
            }
            glm::vec3 fw{std::cos(freePitch_) * std::sin(freeYaw_), std::sin(freePitch_), std::cos(freePitch_) * std::cos(freeYaw_)};
            glm::vec3 rt = glm::normalize(glm::cross(fw, glm::vec3(0, 1, 0)));
            float sp = (in.fast ? 45.f : 9.f) * dt;
            if (in.fwd) freePos_ += fw * sp;
            if (in.back) freePos_ -= fw * sp;
            if (in.right) freePos_ += rt * sp;
            if (in.left) freePos_ -= rt * sp;
            if (in.up) freePos_.y += sp;
            if (in.down) freePos_.y -= sp;
            if (in.wheel != 0.f) freePos_ += fw * in.wheel * 3.f;
            clampGround(freePos_, 0.3f);
            pos = freePos_;
            rot = lookRot(fw, glm::vec3(0, 1, 0));
            fov = 60.f;
            break;
        }
    }
}

void CameraRig::update(const CamInput& in, const sim::TrainVisual& vis, const sim::Dynamics& dyn, const sim::Systems& sys,
                       const world::World& w, int width, int height) {
    time_ += in.dt;
    viewW_ = width;
    viewH_ = height;
    glm::vec3 pos;
    glm::quat rot;
    float fov = 60.f;
    ideal(in, vis, dyn, sys, w, pos, rot, fov);
    if (!started_) {
        started_ = true;
        blend_ = 1.f;
    }
    if (blend_ < 1.f) {
        blend_ = std::min(1.f, blend_ + in.dt / 0.85f);
        float e = smooth01(blend_);
        curPos_ = glm::mix(fromPos_, pos, e);
        curRot_ = glm::slerp(fromRot_, rot, e);
        curFov_ = fromFov_ + (fov - fromFov_) * e;
    } else {
        curPos_ = pos;
        curRot_ = rot;
        curFov_ = fov;
    }
    cam_.position = curPos_;
    cam_.aspect = height > 0 ? float(width) / float(height) : 1.f;
    cam_.fovY = glm::radians(curFov_);
    cam_.nearZ = mode == CamMode::Cab ? 0.03f : 0.1f;
    cam_.farZ = 6000.f;
    cam_.view = glm::mat4_cast(glm::conjugate(curRot_)) * glm::translate(glm::mat4(1.f), -curPos_);
    cam_.proj = glm::perspective(cam_.fovY, cam_.aspect, cam_.nearZ, cam_.farZ);
}

}  // namespace game
