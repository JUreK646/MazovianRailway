// ============================================================================
//  ER75 - mostek gra -> dzwiek (H3): co klatke zbiera stan symulacji, kamery i geometrii pociagu
//  (zrodla 3D) i wysyla do silnika; zdarzenia symulacji -> efekty jednorazowe w odpowiednich miejscach.
// ============================================================================
#include "audio/audio.h"
#include "audio/audio_internal.h"
#include "game/context.h"

#include <glm/gtc/matrix_inverse.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace audio {
using namespace detail;

namespace {
struct Prev {
    bool init = false, jointsSet = false;
    int ctrl = 0, valve = 0, dir = 0, pendingClicks = 0, btn = -1;
    bool slackHi = false;  // trwa szarpniecie w sprzegach wagonow
    int steps = -1;        // licznik krokow pieszego
    int doorQ[8]{}, doorN = 0;
    glm::vec3 doorSndPos{0.f};
    float doorSndT = 0.f;  // [s] zrodlo E_Door przypiete do drzwi klikniętych przez pieszego
    float coachCylPrev[8]{};
    bool coachRel[8]{};
    float doorPos[2]{};
} g_p;

glm::vec3 carPoint(const sim::TrainVisual& vis, int car, float x, float y, float z) {
    return glm::vec3(vis.carWorld(car) * glm::vec4(x, y, z, 1.f));
}

void ev(Shot s, uint8_t em, float gain = 1.f, float delay = 0.f, float rate = 1.f, float intCopy = 0.f, bool intLP = false) {
    Event e;
    e.shot = s, e.em = em, e.gain = gain, e.delay = delay, e.rate = rate, e.intCopy = intCopy, e.intLP = intLP;
    post(e);
}

void buildJoints(const game::Context& c) {
    const world::Track& tr = c.world.track();
    std::vector<float> j;
    for (const auto& sg : tr.signals()) j.push_back(sg.s);        // zlacza izolowane obwodow torowych
    for (float s = 12.5f; s < 330.f; s += 25.f) j.push_back(s);    // tor zajezdni na stykach (szyny 25 m)
    for (float s : {200.f, 226.f, 236.f}) j.push_back(s);          // rozjazd 1:9 w torze odstawczym: iglice, krzyzownica
    float ls = tr.loopStartS();
    if (ls > 1.f)
        for (float s : {ls - 48.f, ls - 16.f, ls - 2.f}) j.push_back(s);  // rozjazd R1 1:12
    std::sort(j.begin(), j.end());
    setJoints(j.data(), int(j.size()));
}
}  // namespace

void onSimEvent(const game::Context& c, sim::Ev e) {
    const auto& s = c.sys;
    auto pantoIdx = [&](bool wantContact) {
        for (int i = 0; i < 2; ++i)
            if (s.panto[i].cmdUp && s.panto[i].contact == wantContact) return i;
        return s.activeCab == sim::Cab::A ? 1 : 0;
    };
    const float v = c.dyn.speedKmh();
    switch (e) {
        case sim::Ev::Click: ++g_p.pendingClicks; break;
        case sim::Ev::BatteryOn:
            for (int i = 0; i < 6; ++i) ev(Shot::Relay, E_Int, 0.6f + 0.1f * float(i % 3), 0.05f + 0.09f * float(i), 0.9f + 0.05f * float(i % 4));
            ev(Shot::Contactor, E_Int, 0.35f, 0.02f);
            break;
        case sim::Ev::BatteryOff:
            for (int i = 0; i < 3; ++i) ev(Shot::Relay, E_Int, 0.5f, 0.04f * float(i));
            break;
        case sim::Ev::PantoUpStart: ev(Shot::PantoAir, uint8_t(E_Panto0 + pantoIdx(false)), 0.8f, 0.f, 1.f, 0.1f); break;
        case sim::Ev::PantoContact: ev(Shot::PantoClunk, uint8_t(E_Panto0 + pantoIdx(true)), 1.f, 0.f, 1.f, 0.2f, true); break;
        case sim::Ev::PantoDown:
            for (int i = 0; i < 2; ++i) ev(Shot::PantoDown, uint8_t(E_Panto0 + i), 0.8f, 0.f, 1.f, 0.1f);
            break;
        case sim::Ev::WsClose: ev(Shot::WsClose, E_Conv, 1.f, 0.f, 1.f, 0.6f); break;
        case sim::Ev::WsOpen: ev(Shot::WsClose, E_Conv, 0.8f, 0.f, 0.9f, 0.5f); break;
        case sim::Ev::WsTrip: ev(Shot::WsTrip, E_Conv, 1.f, 0.f, 1.f, 0.7f); break;
        case sim::Ev::ConverterStart:
            ev(Shot::Contactor, E_Conv, 0.7f, 0.f, 1.f, 0.4f);
            ev(Shot::ConvStart, E_Conv, 1.f, 0.1f, 1.f, 0.3f);
            break;
        case sim::Ev::ConverterStop: ev(Shot::Contactor, E_Conv, 0.6f, 0.f, 0.9f, 0.4f); break;
        case sim::Ev::CompressorStart: ev(Shot::Contactor, E_Comp, 0.5f); break;
        case sim::Ev::CompressorStop:  // osuszacz powietrza: przedmuch po zatrzymaniu
            ev(Shot::Contactor, E_Comp, 0.4f);
            ev(Shot::AirShort, E_Comp, 0.9f, 1.2f, 1.1f);
            break;
        case sim::Ev::AuxCompressorStart: ev(Shot::Relay, E_Int, 0.6f); break;
        case sim::Ev::DoorOpen: ev(Shot::DoorChime, E_Door, 0.9f, 0.f, 1.f, 0.15f); break;
        case sim::Ev::DoorChime: ev(Shot::DoorWarn, E_Door, 0.9f, 0.f, 1.f, 0.25f); break;
        case sim::Ev::DoorLocked: ev(Shot::DoorLocked, E_Door, 1.f, 0.f, 1.f, 0.2f, true); break;
        case sim::Ev::ParkingRelease:
            for (int b : {1, 3}) ev(Shot::AirShort, uint8_t(E_Bogie0 + b), 0.7f, 0.f, 1.25f), ev(Shot::ParkRelease, uint8_t(E_Bogie0 + b), 0.8f, 0.15f);
            break;
        case sim::Ev::ParkingApply:
            for (int b : {1, 3}) ev(Shot::AirShort, uint8_t(E_Bogie0 + b), 0.5f, 0.f, 0.9f), ev(Shot::ParkApply, uint8_t(E_Bogie0 + b), 0.8f, 0.6f);
            break;
        case sim::Ev::AirRelease: ev(Shot::AirShort, uint8_t(E_Bogie0 + 2), 0.8f, 0.f, 1.f, 0.1f); break;
        case sim::Ev::VigilanceTest: ev(Shot::Beep, E_Int); break;
        case sim::Ev::Emergency:
            ev(Shot::Emergency, E_Int, 0.9f);  // zawor hamulca naglego w kabinie
            for (int b : {1, 2, 3}) ev(Shot::AirLong, uint8_t(E_Bogie0 + b), 0.8f, 0.1f * float(b), 0.95f + 0.05f * float(b));
            if (v > 5.f)
                for (int b : {1, 2, 3}) ev(Shot::MgBrake, uint8_t(E_Bogie0 + b), 1.f, 0.25f, 1.f, b == 1 ? 0.4f : 0.f, true);
            break;
        default: break;
    }
}

void button(Btn b) { g_p.btn = int(b); }

void doorSound(int what, float x, float y, float z) {
    if (g_p.doorN < 8) g_p.doorQ[g_p.doorN++] = what;
    g_p.doorSndPos = glm::vec3(x, y, z);
    g_p.doorSndT = 7.f;
}

void frame(const game::Context& c, float dt) {
    const auto& sys = c.sys;
    const auto& dyn = c.dyn;
    const auto& vis = c.vis;
    const world::Track& tr = c.world.track();
    if (!active()) return;
    if (!g_p.jointsSet) buildJoints(c), g_p.jointsSet = true;
    if (!g_p.init) {
        g_p.init = true;
        g_p.ctrl = sys.controller, g_p.valve = sys.valve, g_p.dir = sys.direction;
        g_p.doorPos[0] = sys.doorPos[0], g_p.doorPos[1] = sys.doorPos[1];
    }
    // klikniecia: rozpoznanie zrodla (nastawnik, kurek, kierunek) - reszta to zwykle przyciski
    if (sys.controller != g_p.ctrl) ev(Shot::Notch, E_Int, 0.9f, 0.f, 0.95f + 0.02f * float(sys.controller & 3)), --g_p.pendingClicks;
    if (sys.valve != g_p.valve) ev(Shot::Valve, E_Int), --g_p.pendingClicks;
    if (sys.direction != g_p.dir) ev(Shot::Contactor, E_Int, 0.5f), ev(Shot::Contactor, E_Conv, 0.6f, 0.05f), --g_p.pendingClicks;
    if (g_p.btn >= 0) {  // konkretny przycisk/przelacznik zamiast zwyklego kliku
        static const Shot kBtn[] = {Shot::BtnPush, Shot::BtnPush2, Shot::KeyTurn, Shot::BattSwitch, Shot::Toggle, Shot::Rotary, Shot::BtnAck};
        static uint32_t n = 0;
        ev(kBtn[g_p.btn], E_Int, 1.f, 0.f, 0.97f + 0.02f * float(++n % 4));
        --g_p.pendingClicks;
        g_p.btn = -1;
    }
    for (int i = 0; i < std::min(g_p.pendingClicks, 3); ++i) ev(Shot::Click, E_Int, 1.f, 0.03f * float(i));
    g_p.pendingClicks = 0;
    g_p.ctrl = sys.controller, g_p.valve = sys.valve, g_p.dir = sys.direction;
    bool doorsMoving = std::abs(sys.doorPos[0] - g_p.doorPos[0]) + std::abs(sys.doorPos[1] - g_p.doorPos[1]) > 1e-5f;
    g_p.doorPos[0] = sys.doorPos[0], g_p.doorPos[1] = sys.doorPos[1];

    State s;
    s.paused = c.screen != game::Screen::Playing;
    s.inCab = c.cabView();
    s.cab = sys.activeCab == sim::Cab::A ? 0 : 1;
    glm::mat4 inv = glm::inverse(c.cam.camera().view);
    s.lisPos = glm::vec3(inv[3]);
    s.lisRight = glm::normalize(glm::vec3(inv[0]));
    s.lisFwd = -glm::normalize(glm::vec3(inv[2]));
    for (int b = 0; b < 5; ++b) {
        s.em[E_Bogie0 + b] = glm::vec3(vis.bogieWorld(b)[3]) + glm::vec3(0.f, 0.3f, 0.f);
        s.bogieS[b] = float(sim::trackWrap(tr, dyn.bogieS(b)));
    }
    s.vS = float(dyn.v) * float(dyn.orient);
    for (int i = 0; i < 2; ++i) s.em[E_Panto0 + i] = vis.pantoHead(i);
    s.em[E_Comp] = carPoint(vis, 0, 2.f, 0.7f, 0.f);
    for (int i = 0; i < 4; ++i) s.em[E_Hvac0 + i] = carPoint(vis, i, 0.f, 4.1f, 0.f);
    for (int k = 0; k < 2; ++k) {
        glm::vec3 eye, fwd, up;
        if (vis.cabEye(k == 0 ? sim::Cab::A : sim::Cab::B, eye, fwd, up)) s.em[E_HornA + k] = eye + up * 1.4f + fwd * 0.5f;
        else s.em[E_HornA + k] = carPoint(vis, k == 0 ? 0 : 3, k == 0 ? -10.f : 10.f, 4.f, 0.f);
    }
    int near = 0;
    float best = 1e30f;
    for (int i = 0; i < 4; ++i) {
        glm::vec3 d = carPoint(vis, i, 0.f, 1.2f, 0.f) - s.lisPos;
        float dd = glm::dot(d, d);
        if (dd < best) best = dd, near = i;
    }
    glm::vec3 side = glm::normalize(glm::vec3(vis.carWorld(near)[2]));
    float sgn = glm::dot(s.lisPos - carPoint(vis, near, 0.f, 1.2f, 0.f), side) >= 0.f ? 1.f : -1.f;
    s.em[E_Door] = carPoint(vis, near, 0.f, 1.2f, 0.f) + side * (1.4f * sgn);
    if (glm::vec3 dp; c.coaches.count() > 0 && c.coaches.nearestDoor(s.lisPos, dp)) s.em[E_Door] = dp;  // drzwi wagonu IC
    if (g_p.doorSndT > 0.f) {  // drzwi obslugiwane przez pieszego
        g_p.doorSndT -= dt;
        s.em[E_Door] = g_p.doorSndPos;
    }
    for (int i = 0; i < g_p.doorN; ++i) {
        switch (g_p.doorQ[i]) {
            case 0: ev(Shot::DoorChime, E_Door, 1.1f); break;
            case 1: ev(Shot::DoorWarn, E_Door, 1.0f); break;
            case 2: ev(Shot::DoorLocked, E_Door, 1.1f); break;
            case 3: ev(Shot::Toggle, E_Door, 1.2f, 0.f, 0.75f), ev(Shot::DoorLocked, E_Door, 0.25f, 0.06f, 1.6f); break;
            case 4: ev(Shot::DoorLocked, E_Door, 1.0f, 0.f, 0.82f); break;
            default: break;
        }
    }
    g_p.doorN = 0;
    s.em[E_Conv] = carPoint(vis, 1, 0.f, 3.9f, 0.f);

    s.speed = dyn.speedKmh();
    s.trac = std::clamp(std::abs(dyn.Ftrac) / sim::veh().maxTE, 0.f, 1.f);
    s.ed = std::clamp(dyn.Fed / 150000.f, 0.f, 1.f);
    s.brakeCyl = sys.brakeCyl, s.brakePipe = sys.brakePipe;
    s.curvature = dyn.curveRadius > 1.f ? 1.f / dyn.curveRadius : 0.f;
    s.converter = sys.converterOn, s.compressor = sys.compressorRunning, s.auxComp = sys.auxCompressor;
    s.horn = sys.horn, s.hornLow = sys.hornLow, s.sanding = sys.sanding, s.battery = sys.battery, s.ws = sys.ws, s.doorsMoving = doorsMoving || c.coaches.anyDoorMoving();
    s.buzzer = sys.caStage() >= 2 || (sys.testT > 0.3f && sys.testT < 1.2f);
    s.overspeed = c.overspeedT > 0.5f;
    // poglos: sluchacz przy pociagu stojacym w hali (s < 130 m); peron - lagodnie
    int nb = 0;
    float bd = 1e30f;
    for (int b = 0; b < 5; ++b) {
        glm::vec3 d = s.em[E_Bogie0 + b] - s.lisPos;
        if (glm::dot(d, d) < bd) bd = glm::dot(d, d), nb = b;
    }
    s.hall = (s.bogieS[nb] < 128.f && std::sqrt(bd) < 25.f) ? 1.f : 0.f;
    s.platform = (c.route.atPlatform && !s.inCab) ? 1.f : 0.f;
    s.vehicle = sim::vehicleId();
    // kroki pieszego (tryb Pieszo): tluczen/ziemia albo plyty peronu
    s.em[E_Walk] = c.cam.walkFeet() + glm::vec3(0.f, 0.05f, 0.f);
    if (c.cam.mode == game::CamMode::Walk) {
        const int st = c.cam.walkSteps();
        if (g_p.steps >= 0 && st != g_p.steps && c.screen == game::Screen::Playing) {
            static uint32_t r = 12345u;
            r = r * 1664525u + 1013904223u;
            const float jit = float(r >> 24) / 255.f;
            ev(c.cam.walkSurface() == 1 ? Shot::StepConcrete : Shot::StepGravel, E_Walk,
               (c.cam.walkRunning() ? 1.0f : 0.65f) * (0.85f + 0.3f * jit), 0.f, 0.9f + 0.2f * jit);
        }
        g_p.steps = st;
    } else {
        g_p.steps = -1;
    }
    s.hvacRoof = !sim::veh().loco;
    // wagony: 4 wozki najblizej sluchacza dostaja zrodla dzwieku (toczenie, styki, klimatyzacja)
    {
        const auto& cv = c.coaches;
        const int nb = cv.bogieCount();
        int pick[4] = {-1, -1, -1, -1};
        if (nb > 0) {
            std::vector<std::pair<float, int>> d;
            for (int i = 0; i < nb; ++i) {
                glm::vec3 q = cv.bogiePos(i) - s.lisPos;
                d.push_back({glm::dot(q, q), i});
            }
            std::sort(d.begin(), d.end());
            std::vector<int> sel;
            for (size_t k = 0; k < d.size() && k < 4; ++k) sel.push_back(d[k].second);
            std::sort(sel.begin(), sel.end());  // stabilna kolejnosc slotow
            for (size_t k = 0; k < sel.size(); ++k) pick[k] = sel[k];
        }
        for (int k = 0; k < 4; ++k) {
            if (pick[k] < 0) {
                s.coachW[k] = 0.f;
                s.em[E_Coach0 + k] = s.lisPos + glm::vec3(0.f, 500.f, 0.f);
                continue;
            }
            s.coachW[k] = 1.f;
            s.coachS[k] = float(sim::trackWrap(tr, cv.bogieS(pick[k])));
            s.em[E_Coach0 + k] = cv.bogiePos(pick[k]) + glm::vec3(0.f, 0.35f, 0.f);
        }
        s.coachHvac = nb > 0;
        const int ncoach = std::min(c.coaches.count(), 8);
        s.coachCyl = sys.coachCylAvg(ncoach);
        // luzowanie hamulca: kazdy wagon odpuszcza swoj cylinder - syk przechodzi wzdluz skladu
        for (int i = 0; i < ncoach; ++i) {
            const float cy = sys.coachCyl[i];
            const bool rel = cy < g_p.coachCylPrev[i] - 1e-4f && g_p.coachCylPrev[i] > 0.7f;
            if (rel && !g_p.coachRel[i] && c.screen == game::Screen::Playing) {
                int slot = -1;  // zrodlo dzwieku przy tym wagonie (jesli jest wsrod 4 najblizszych wozkow)
                for (int k = 0; k < 4; ++k)
                    if (pick[k] >= 0 && pick[k] / 2 == i) slot = k;
                if (slot >= 0) ev(Shot::AirShort, uint8_t(E_Coach0 + slot), 0.65f, 0.f, 0.9f + 0.04f * float(i % 4));
            }
            g_p.coachRel[i] = rel;
            g_p.coachCylPrev[i] = cy;
        }
        // szarpniecie skladu (luz sprzegow) - stuk zderzakow/sprzegow przechodzacy wzdluz pociagu
        const float sv = cv.maxSlackSpeed();
        if (nb > 0 && !g_p.slackHi && sv > 0.05f && c.screen == game::Screen::Playing) {
            g_p.slackHi = true;
            for (int k = 0; k < std::min(4, nb); ++k)
                ev(Shot::Joint, uint8_t(E_Coach0 + k), 0.45f + 0.5f * std::min(1.f, sv / 0.2f), 0.08f * float(k), 0.62f, k == 0 ? 0.1f : 0.f, true);
        }
        if (sv < 0.02f) g_p.slackHi = false;
    }
    for (int b = 0; b < 5; ++b) s.bogieW[b] = sim::veh().realBogie[b] ? (sim::veh().loco ? 1.3f : 1.f) : 0.f;
    s.volMaster = c.settings.volume, s.volFx = c.settings.volFx, s.volEnv = c.settings.volEnv;
    pushState(s, dt);
}

}  // namespace audio
