// ============================================================================
//  ER75 Symulator - gra (G3): symulacja EZT, kabina, poradnik, skroty, kamery, HUD, menu, dzwiek.
// ============================================================================
#include "game/game.h"
#include <cstring>
#include <filesystem>
#include "audio/audio.h"
#include "core/input.h"
#include "core/log.h"
#include "core/platform.h"
#include "game/context.h"
#include "game/hud.h"
#include "game/menu.h"
#include "game/tutorial.h"
#include "ui/imgui_layer.h"

#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <sys/stat.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>

namespace game {

namespace {
const char* kBindFile = "er75_klawisze.cfg";

float paramF(const GameOptions& o, const char* k, float def) {
    std::string v = o.param(k);
    return v.empty() ? def : float(std::atof(v.c_str()));
}

void playEvents(Context& c) {
    bool night = c.settings.timeOfDay < 6.5f || c.settings.timeOfDay > 19.f;
    for (sim::Ev e : c.sys.events) {
        audio::onSimEvent(c, e);  // dzwiek 3D (H3)
        if (e == sim::Ev::PantoContact) {
            for (int i = 0; i < 2; ++i)
                if (c.sys.panto[i].contact) c.sparkPos = c.vis.pantoHead(i);
            if (night) c.sparkT = 0.18f;
        }
    }
    c.sys.events.clear();
    for (const auto& m : c.sys.messages) c.toast(m.text, m.level);
    c.sys.messages.clear();
}

// Stan "jak po wykonaniu krokow 1..n" poradnika - do testow, zrzutow i autostartu.
void instantState(Context& c, int steps) {
    auto& s = c.sys;
    const bool night = c.settings.timeOfDay < 6.5f || c.settings.timeOfDay > 19.f;
    if (steps >= 2) s.battery = true, s.batteryV = 111.f;
    if (steps >= 2 && s.loco) s.bootT = sim::kLocoBootS;
    if (steps >= 3) s.cabKey = true;
    if (steps >= 5 && s.loco) s.powerSys = 1;
    if (steps >= 5) {
        int rear = s.activeCab == sim::Cab::A ? 1 : 0;
        s.panAir = 6.f;
        s.panto[rear].cmdUp = true;
        s.panto[rear].travel = 1.f;
        s.panto[rear].contact = s.panto[rear].wireAbove;
        s.lineVoltage = s.panto[rear].contact ? 3250.f : 0.f;
    }
    if (steps >= 7) s.ws = s.lineVoltage > 2200.f;
    if (steps >= 8) s.converterCmd = true, s.converterOn = s.ws, s.converterT = 4.f;
    if (steps >= 9) s.compressorCmd = true, s.mainRes = 9.6f, s.panAir = 9.f;
    if (steps >= 10) s.lights = night ? sim::Lights::Night : sim::Lights::Day;
    if (steps >= 11) s.direction = 1;
    if (steps >= 12) s.parkingApplied = false, s.parkingAnim = 0.f;
    if (steps >= 13) s.valve = sim::VP_Jazda, s.brakePipe = 5.f, s.auxRes = 5.f, s.cylAuto = 0.f, s.brakeCyl = 0.f;
    if (steps >= 14) s.doorReleased[0] = s.doorReleased[1] = false, s.doorPos[0] = s.doorPos[1] = 0.f;
    if (steps >= 15) s.vigilanceTested = true;
}

// punkt startowy z ekranu "Nowa jazda": 0 = zajezdnia, 1.. = postoj przy peronie stacji
double startPointS(const Context& c, int p) {
    const auto& st = c.world.track().stations();
    if (p >= 1 && p <= int(st.size())) return st[size_t(p - 1)].stopS;
    return c.world.trainStartS();
}

// Zmiana pojazdu: model, animacje i parametry fizyki wg sim::vehicleSpec.
bool applyVehicle(Context& c, int id) {
    id = std::clamp(id, 0, sim::kVehicleCount - 1);
    if (id != sim::vehicleId() || !c.vis.model()) {
        sim::vehicleId() = id;
        c.vis = sim::TrainVisual{};
        if (!c.vis.init(*c.renderer, c.opt.assetsDir)) return false;
        c.dyn.tareT = sim::veh().tareT;
        c.dyn.powerLimitKW = sim::veh().powerMaxKW;
        c.dyn.motorHeat = 0.f;
    }
    // sklad: wagony IC tylko za lokomotywa
    const int n = sim::veh().loco ? std::clamp(c.start.coaches, 0, sim::kMaxCoaches) : 0;
    if (n != c.coaches.count()) c.coaches.setCount(n);
    sim::coachCount() = c.coaches.count();
    c.vis.tailCovered = sim::coachCount() > 0;
    return true;
}

void resetTrain(Context& c) {
    c.sys = sim::Systems{};
    c.sys.loco = sim::veh().loco;
    if (c.sys.loco) {  // lokomotywa: drzwi kabin zamkniete, brak blokady drzwi pasazerskich
        c.sys.doorReleased[0] = c.sys.doorReleased[1] = false;
        c.sys.doorPos[0] = c.sys.doorPos[1] = 0.f;
    }
    c.dyn.v = 0.0;
    c.dyn.sA = c.startS;
    c.dyn.accel = 0.f;
    c.dyn.tracDemand = c.dyn.brkDemand = 0.f;
    c.dyn.loadFrac = c.settings.load;
    c.pneumaticSpeedup = 1.f;
    c.toasts.clear();
}
}  // namespace

// ---------------------------------------------------------------------------
void perform(Context& c, Action a) {
    auto& s = c.sys;
    const float v = c.speedKmh();
    const sim::Cab cab = s.activeCab;
    auto pr = [&](const char* base) { c.vis.press(base, cab); };
    switch (a) {
        case Action::Battery: s.toggleBattery(); pr("Bateria"); audio::button(audio::Btn::Battery); break;
        case Action::CabKey: s.toggleCabKey(); audio::button(audio::Btn::Key); break;
        case Action::PantoUp: s.pantoUp(); pr("PantografGora"); audio::button(audio::Btn::Push); break;
        case Action::PantoDown: s.pantoDown(); pr("PantografDol"); audio::button(audio::Btn::Push); break;
        case Action::WsOn: s.wsOn(); pr("WSZal"); audio::button(audio::Btn::Push2); break;
        case Action::WsOff: s.ev(sim::Ev::Click); s.wsOff(nullptr); pr("WSWyl"); audio::button(audio::Btn::Push2); break;
        case Action::Converter: s.toggleConverter(); pr("Przetwornica"); audio::button(audio::Btn::Push); break;
        case Action::Compressor: s.toggleCompressor(); pr("Sprezarka"); audio::button(audio::Btn::Push); break;
        case Action::Lights: s.cycleLights(); audio::button(audio::Btn::Rotary); break;
        case Action::Interior: s.toggleInterior(); pr("Oswietlenie"); audio::button(audio::Btn::Toggle); break;
        case Action::DirFwd: s.dirStep(+1, v); audio::button(audio::Btn::Rotary); break;
        case Action::DirBack: s.dirStep(-1, v); audio::button(audio::Btn::Rotary); break;
        case Action::Parking: s.toggleParking(); pr("HamPostojowy"); audio::button(audio::Btn::Toggle); break;
        case Action::DoorsLeft: s.releaseDoors(c.doorSide(-1), v); pr("DrzwiL"); audio::button(audio::Btn::Push); break;
        case Action::DoorsRight: s.releaseDoors(c.doorSide(+1), v); pr("DrzwiP"); audio::button(audio::Btn::Push); break;
        case Action::DoorsClose: s.closeDoors(); pr("DrzwiZamknij"); audio::button(audio::Btn::Push2); break;
        case Action::Horn: c.hornClickT = 0.12f; pr("Syrena"); break;
        case Action::HornLow: c.hornLowClickT = 0.12f; pr("Syrena"); break;  // krotkie stukniecie = krotki sygnal (poczatek + koniec)
        case Action::Vigilance: s.vigilanceAck(v); pr("Czuwak"); audio::button(audio::Btn::Ack); break;
        case Action::Sand: break;
        case Action::Wipers: {
            s.ev(sim::Ev::Click);
            audio::button(audio::Btn::Rotary);
            s.wipers = (s.wipers + 1) % 4;
            static const char* n[] = {"Wycieraczki wyłączone", "Wycieraczki: praca przerywana", "Wycieraczki: wolno", "Wycieraczki: szybko"};
            c.toast(n[s.wipers]);
            break;
        }
        case Action::CtrlUp: s.controllerStep(+1); break;
        case Action::CtrlDown: s.controllerStep(-1); break;
        case Action::CtrlZero: s.controllerSet(0); break;
        case Action::BrakeMore:
        case Action::BrakeLess: {
            int old = s.valve;
            s.valveStep(a == Action::BrakeMore ? +1 : -1);
            if (s.valve != old) c.toast(std::string("Zawór hamulca: ") + sim::valveName(s.valve));
            break;
        }
        case Action::Emergency: if (s.cabActive()) s.valveSet(sim::VP_Nagle); else s.emergency("Hamowanie nagłe"); break;
        case Action::QuickStart: if (c.tutorial) c.tutorial->startQuick(c); break;
        case Action::CamCab: c.cam.setMode(CamMode::Cab); break;
        case Action::CamOrbit: c.cam.setMode(CamMode::Orbit); break;
        case Action::CamChase: c.cam.setMode(CamMode::Chase); break;
        case Action::CamTrackside: c.cam.setMode(CamMode::Trackside); break;
        case Action::CamFree: c.cam.setMode(CamMode::Free); break;
        case Action::CamWalk:
            if (c.cam.mode != CamMode::Walk) {
                c.cam.setMode(CamMode::Walk);
                c.toast("Pieszo: WSAD - chodzenie, Shift - bieg, Spacja - skok, PPM - rozglądanie, 1 - wróć do kabiny");
            }
            break;
        case Action::SwitchCab:
            if (v > 1.f) {
                c.toast("Zatrzymaj pociąg, aby przejść do drugiej kabiny", sim::MsgLevel::Warn);
            } else {
                s.switchCab(cab == sim::Cab::A ? sim::Cab::B : sim::Cab::A);
                c.cam.resetCabLook();
                if (c.cam.mode == CamMode::Cab) c.cam.setMode(CamMode::Cab);
            }
            break;
        case Action::Help: c.showHelp = !c.showHelp; break;
        case Action::Tutorial:
            if (sim::veh().loco && c.tutorial && !c.tutorial->active()) {
                c.toast("Poradnik krok po kroku jest dla ER75 - w Vectronie użyj szybkiego rozruchu lub pomocy (F1)", sim::MsgLevel::Warn);
            } else if (c.tutorial) {
                if (!c.tutorial->active()) c.tutorial->start(c);
                else c.showTutorial = !c.showTutorial;
            }
            break;
        case Action::Stats: c.showStats = !c.showStats; break;
        case Action::Map: c.fullMap = !c.fullMap; break;
        case Action::Fullscreen: core::platformToggleFullscreen(); break;
        case Action::Screenshot: c.screenshotPending = true; break;
        case Action::TutNext: if (c.tutorial) c.tutorial->skip(c); break;
        case Action::TutPrev: if (c.tutorial) c.tutorial->back(); break;
        case Action::TutConfirm: if (c.tutorial) c.tutorial->confirm(); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
struct Game::Impl {
    Context c;
    Tutorial tut;
    bool audioOn = false;
    int lastSignal = -1;
    float lastSignalDist = 1e9f;
    double lastPassedSig = -1e9;
    uint32_t rng = 12345u;
    StartConfig applied;  // konfiguracja pokazana w podgladzie 3D
};

Game::Game() : m(std::make_unique<Impl>()) {}
Game::~Game() {
    if (m) audio::shutdown();  // offline: zapis WAV
}

bool Game::init(gfx::Renderer& r, const GameOptions& opt) {
    Context& c = m->c;
    c.opt = opt;
    c.renderer = &r;
    c.tutorial = &m->tut;
    c.headless = core::platformIsHeadless();
    if (!c.world.build(r, opt.assetsDir)) return false;
    c.start.vehicle = int(paramF(opt, "vehicle", 0.f));
    c.start.coaches = int(paramF(opt, "coaches", float(c.start.coaches)));
    c.coaches.init(r, opt.assetsDir);
    if (!applyVehicle(c, c.start.vehicle)) return false;
    loadBindings(kBindFile);

    c.settings.quality = r.quality();
    c.settings.timeOfDay = paramF(opt, "time", c.world.timeOfDay());
    c.world.setTimeOfDay(c.settings.timeOfDay);
    c.settings.load = std::clamp(paramF(opt, "load", 0.15f), 0.f, 1.f);
    c.dyn.loadFrac = c.settings.load;
    c.settings.mouseSens = paramF(opt, "sens", 1.f);
    c.nightEvCut = paramF(opt, "night_ev_cut", c.nightEvCut);

    // pozycja startowa: przed brama hali postojowej (World::trainStartS), albo --set s=...
    const world::Track& tr = c.world.track();
    double start = c.world.trainStartS();
    if (!opt.param("s").empty()) start = paramF(opt, "s", float(start));
    c.startS = start;
    c.dyn.orient = c.world.trainStartDirection() < 0 ? -1 : 1;
    if (opt.param("orient") == "-1") c.dyn.orient = -c.dyn.orient;
    resetTrain(c);
    if (opt.param("cab") == "B") c.sys.activeCab = sim::Cab::B;

    // stany do testow / zrzutow
    int prep = 0;
    if (opt.param("autostart") == "1") prep = 15;
    int tstep = int(paramF(opt, "tutorial_step", 0.f));
    if (tstep > 1) prep = std::max(prep, tstep - 1);
    prep = int(paramF(opt, "prep", float(prep)));
    // pantografy: czy jest siec nad nimi
    for (int i = 0; i < 2; ++i) {
        double sp = sim::trackWrap(tr, c.dyn.sA - c.dyn.orient * c.vis.pantoOffset(i));
        float wh = tr.contactWireHeight(float(sp));
        c.sys.panto[i].wireAbove = tr.electrified(float(sp)) && wh <= c.vis.pantoMax(i) + 0.05f && wh >= c.vis.pantoMin(i) + 0.2f;
    }
    if (prep > 0) instantState(c, prep);
    if (!opt.param("speed").empty()) {
        float kmh = paramF(opt, "speed", 0.f);
        c.dyn.v = (c.sys.activeCab == sim::Cab::A ? 1.0 : -1.0) * kmh / 3.6;
        if (kmh > 1.f) c.sys.controller = int(paramF(opt, "ctrl", 3.f));
    }
    if (!opt.param("ctrl").empty()) c.sys.controller = int(paramF(opt, "ctrl", 0.f));
    if (!opt.param("valve").empty()) c.sys.valve = int(paramF(opt, "valve", float(sim::VP_Jazda)));
    if (opt.param("doors") == "open" || opt.param("doors") == "left") c.sys.doorReleased[0] = true, c.sys.doorPos[0] = 1.f;
    if (opt.param("doors") == "right") c.sys.doorReleased[1] = true, c.sys.doorPos[1] = 1.f;
    if (opt.param("alarm") == "1") c.sys.alarmT = 3.f;

    // ekran startowy / tryb kamery
    std::string cam = opt.param("camera");
    bool test = !cam.empty() || !opt.param("tutorial").empty() || prep > 0;
    c.screen = (opt.param("menu") == "1" || !test) ? Screen::Menu : Screen::Playing;
    if (opt.param("menu") == "0") c.screen = Screen::Playing;
    if (opt.param("menu") == "2" || opt.param("menu") == "3") {  // ekran "Nowa jazda" (test)
        c.screen = Screen::Menu;
        c.start.point = int(paramF(opt, "start_point", 0.f));
        c.start.ready = opt.param("start_ready") == "1";
        menuOpenConfig(c, opt.param("menu") == "3");
    }
    c.cam.setMenuTime(paramF(opt, "menu_t", 0.f));
    if (c.screen == Screen::Menu) c.cam.setMode(CamMode::Menu, true);
    else if (cam == "cab") c.cam.setMode(CamMode::Cab, true);
    else if (cam == "chase") c.cam.setMode(CamMode::Chase, true);
    else if (cam == "trackside") c.cam.setMode(CamMode::Trackside, true);
    else if (cam == "free") c.cam.setMode(CamMode::Free, true);
    else if (cam == "walk") c.cam.setMode(CamMode::Walk, true);
    else if (cam == "orbit") c.cam.setMode(CamMode::Orbit, true);
    else {
        c.cam.setMode(CamMode::Orbit, true);
        c.cam.presetExt34();
    }
    // zrzuty/miniatury: bez HUD, wlasne ujecie orbity, zachmurzenie
    c.hudVisible = opt.param("hud") != "0";
    if (!opt.param("orbit").empty()) {
        float o[4] = {-2.0f, 0.22f, 62.f, 0.f};
        std::sscanf(opt.param("orbit").c_str(), "%f,%f,%f,%f", &o[0], &o[1], &o[2], &o[3]);
        c.cam.setOrbit(o[0], o[1], o[2], o[3]);
    }
    if (!opt.param("clouds").empty()) c.settings.clouds = paramF(opt, "clouds", -1.f);
    if (!opt.param("orbit_dist").empty()) c.cam.setOrbit(paramF(opt, "orbit_yaw", -0.88f), paramF(opt, "orbit_pitch", 0.12f), paramF(opt, "orbit_dist", 31.f), paramF(opt, "focus", -24.f));
    if (!opt.param("yaw").empty() || !opt.param("pitch").empty()) c.cam.setCabLook(paramF(opt, "yaw", 0.f), paramF(opt, "pitch", -0.3f));
    if (opt.param("tutorial") == "1" || tstep > 0) {
        m->tut.start(c);
        if (tstep > 0) m->tut.setStep(tstep - 1);
    }
    if (opt.param("pause") == "1") c.screen = Screen::Paused;
    c.showHelp = opt.param("help") == "1";
    c.showStats = opt.param("stats") == "1";
    c.fullMap = opt.param("map") == "1";
    c.showSettings = opt.param("settings") == "1";
    if (opt.param("quickstart") == "1") m->tut.startQuick(c);

    if (!opt.param("audio_render").empty()) m->audioOn = audio::initOffline(opt.param("audio_render").c_str(), opt.assetsDir.c_str());
    else if (!c.headless && opt.param("audio") != "0") m->audioOn = audio::init(opt.assetsDir.c_str());
    if (!opt.param("audio_test").empty()) audio::renderTest(opt.param("audio_test").c_str(), 12.f);
    LOGI("Gra gotowa: start s=%.0f m, %zu stacji, %zu semaforow, tor %.0f m%s", start, tr.stations().size(), tr.signals().size(),
         double(tr.length()), tr.isLoop() ? " (petla)" : "");
    return true;
}

void Game::update(float dt) {
    Context& c = m->c;
    Tutorial& tut = m->tut;
    c.time += dt;
    c.frameMs = c.frameMs * 0.92f + dt * 1000.f * 0.08f;
    c.fps = c.frameMs > 0.f ? 1000.f / c.frameMs : 0.f;
    bindingsUpdate(dt);
    if (c.opt.param("perf") == "1") {
        static double last = core::platformTime(), acc = 0.0;
        static int frames = 0, total = 0;
        double now = core::platformTime();
        if (++total > 20) {  // pomijamy rozgrzewke (shadery, IBL)
            acc += now - last;
            ++frames;
        }
        last = now;
        if (frames == 60) {
            gfx::FrameStats fs = c.renderer->stats();
            LOGI("PERF: %.1f fps (%.1f ms/klatke)  GPU %.1f ms  CPU renderera %.1f ms  draw calls %d  trojkaty %.2f M  kamera %s",
                 60.0 / acc, acc / 60.0 * 1000.0, double(fs.gpuMs), double(fs.cpuMs), fs.drawCalls, fs.triangles / 1e6,
                 camModeName(c.cam.mode));
            frames = 0;
            acc = 0.0;
        }
    }
    const bool typing = ImGui::GetIO().WantTextInput;
    const bool capturing = settingsCapturing();

    // --- klawisze globalne ---
    if (!capturing && actionTriggered(Action::Menu)) {
        if (core::platformMouseCaptured()) core::platformSetMouseCaptured(false);
        else if (c.showSettings) c.showSettings = false;
        else if (c.showHelp) c.showHelp = false;
        else if (c.fullMap) c.fullMap = false;
        else if (c.screen == Screen::Playing) c.screen = Screen::Paused;
        else if (c.screen == Screen::Paused) c.screen = Screen::Playing;
    }
    if (!capturing && !typing) {
        if (actionTriggered(Action::Fullscreen)) perform(c, Action::Fullscreen);
        if (actionTriggered(Action::Screenshot)) perform(c, Action::Screenshot);
        if (actionTriggered(Action::Help)) perform(c, Action::Help);
    }

    const world::Track& tr = c.world.track();
    const int W = core::platformWidth(), H = core::platformHeight();
    CamInput ci;
    ci.dt = dt;
    ci.sens = c.settings.mouseSens;

    if (c.screen != Screen::Playing) {
        if (core::platformMouseCaptured()) core::platformSetMouseCaptured(false);
        c.hoverNode = -1;
        c.world.setTrainPosition(float(sim::trackWrap(tr, c.dyn.sA)), float(sim::trackWrap(tr, c.dyn.sA - c.dyn.orient * sim::trainLength())));
        c.world.update(dt);
        c.vis.update(c.screen == Screen::Menu ? dt : 0.f, c.sys, c.dyn, tr);
        c.coaches.update(c.screen == Screen::Menu ? dt : 0.f, c.sys, c.dyn, tr, c.cam.position());
        if (c.screen == Screen::Menu && c.cam.preview && !core::uiWantsMouse()) {
            ci.look = core::mouseDown(core::MouseButton::Left);
            ci.mdx = core::mouseDX();
            ci.mdy = core::mouseDY();
            ci.wheel = core::mouseWheel();
        }
        if (c.screen == Screen::Menu) c.cam.update(ci, c.vis, c.dyn, c.sys, c.world, W, H);
        else {
            ci.dt = 0.f;
            c.cam.update(ci, c.vis, c.dyn, c.sys, c.world, W, H);
        }
        audio::frame(c, dt);
        return;
    }

    c.route = sim::computeRoute(c.dyn, c.sys.activeCab, c.world);

    // --- mysz: PPM rozgladanie, LPM / kolko na sterownikach ---
    const bool uiMouse = core::uiWantsMouse();
    if (core::mousePressed(core::MouseButton::Right) && !uiMouse) core::platformSetMouseCaptured(true);
    if (core::mouseReleased(core::MouseButton::Right)) core::platformSetMouseCaptured(false);
    const bool look = core::platformMouseCaptured();
    const bool freeMove = c.cam.mode == CamMode::Free && look;
    float wheel = uiMouse ? 0.f : core::mouseWheel();

    c.hoverNode = -1;
    c.hoverName.clear();
    c.hoverKey.clear();
    if (c.cabView() && !look && !uiMouse) {
        glm::vec3 dir = c.cam.rayDir(core::mouseX(), core::mouseY());
        float dist = 0.f;
        int n = c.vis.pickControl(c.cam.position(), dir, &dist);
        sim::Cab pcab;
        const sim::Control* ctl = n >= 0 && dist < 2.5f ? c.vis.controlByNode(n, &pcab) : nullptr;
        if (ctl && pcab == c.sys.activeCab) {
            c.hoverNode = n;
            bool ok = false;
            Action a = actionForControl(ctl->base, 0, &ok);
            c.hoverName = !ctl->opis.empty() ? ctl->opis : ctl->base;
            if (ok) {
                c.hoverKey = keyHint(a);
                if (ctl->base == "Nastawnik") c.hoverKey = keyHint(Action::CtrlUp) + " / " + keyHint(Action::CtrlDown);
                if (ctl->base == "ZaworHamulca") c.hoverKey = keyHint(Action::BrakeLess) + " / " + keyHint(Action::BrakeMore);
                if (ctl->base == "Kierunek") c.hoverKey = keyHint(Action::DirFwd) + " / " + keyHint(Action::DirBack);
                if (core::mousePressed(core::MouseButton::Left)) perform(c, a);
                if (wheel != 0.f) {
                    Action wa = actionForControl(ctl->base, wheel > 0.f ? 1 : -1, &ok);
                    if (ok) perform(c, wa);
                }
            }
            wheel = 0.f;
        }
    }

    // --- pieszy: najechanie na drzwi i klikniecie (menu Otworz / Anuluj) ---
    if (c.cam.mode == CamMode::Walk && !look && !uiMouse && !c.doorMenu.open) {
        glm::vec3 dir = c.cam.rayDir(core::mouseX(), core::mouseY()), o = c.cam.position();
        auto ch = c.coaches.pickDoor(o, dir);
        float dl = 1e30f;
        int li = c.vis.pickDoor(o, dir, &dl);
        const bool coach = ch.coach >= 0 && ch.dist < 7.f && ch.dist <= dl;
        const bool loco = !coach && li >= 0 && dl < 7.f;
        if (coach || loco) {
            c.hoverNode = 1;
            c.hoverName = coach ? (c.coaches.coachClass(ch.coach) == 1 ? "Drzwi wagonu 1 klasy" : "Drzwi wagonu 2 klasy")
                                : (c.vis.doorIsCab(li) ? "Drzwi kabiny maszynisty" : "Drzwi");
            c.hoverKey = "LPM";
            if (core::mousePressed(core::MouseButton::Left)) {
                c.doorMenu.open = true;
                c.doorMenu.fresh = true;
                c.doorMenu.kind = coach ? 0 : 1;
                c.doorMenu.a = coach ? ch.coach : li;
                c.doorMenu.b = coach ? ch.door : -1;
                c.doorMenu.x = core::mouseX(), c.doorMenu.y = core::mouseY();
            }
        }
    }
    if (c.cam.mode != CamMode::Walk) c.doorMenu.open = false;
    // domkniete drzwi: dociśniecie (dzwiek)
    for (size_t i = 0; i < c.doorClosing.size();) {
        const auto& d = c.doorClosing[i];
        float p = d.kind == 0 ? c.coaches.doorPos(d.a, d.b) : c.vis.doorPos(d.a);
        if (p <= 0.001f) {
            glm::vec3 w = d.kind == 0 ? c.coaches.doorWorld(d.a, d.b) : c.vis.doorWorld(d.a);
            audio::doorSound(2, w.x, w.y, w.z);
            c.doorClosing.erase(c.doorClosing.begin() + long(i));
        } else {
            ++i;
        }
    }

    // --- akcje z klawiatury ---
    if (!capturing && !typing && !c.showSettings) {
        for (int i = 0; i < kActionCount; ++i) {
            Action a = Action(i);
            if (a == Action::Menu || a == Action::Fullscreen || a == Action::Screenshot || a == Action::Help) continue;
            if (!actionTriggered(a)) continue;
            if (c.cam.mode == CamMode::Walk) {  // pieszo: poza pociagiem - sterowanie pojazdem niedostepne
                const char* g = actionInfo(a).group;
                if (!std::strcmp(g, "Układy") || !std::strcmp(g, "Jazda")) continue;
            }
            if (freeMove) {
                bool movementKey = false;
                for (int sl = 0; sl < 2; ++sl) {
                    core::Key k = binding(a, sl).key;
                    if (k == core::Key::W || k == core::Key::A || k == core::Key::S || k == core::Key::D || k == core::Key::Q ||
                        k == core::Key::E)
                        movementKey = true;
                }
                if (movementKey) continue;
            }
            perform(c, a);
        }
    }
    c.hornClickT = std::max(0.f, c.hornClickT - dt);
    c.sys.horn = c.sys.cabActive() && (actionHeld(Action::Horn) || c.hornClickT > 0.f);
    c.hornLowClickT = std::max(0.f, c.hornLowClickT - dt);
    c.sys.hornLow = c.sys.cabActive() && (actionHeld(Action::HornLow) || c.hornLowClickT > 0.f);
    if (c.headless && c.opt.param("horn_test") == "1") {  // test: wysoki 2-5 s, niski 6-9 s, stukniecia 10 i 11 s
        const float t = c.time;
        c.sys.horn = c.sys.cabActive() && ((t > 2.f && t < 5.f) || (t > 10.f && t < 10.12f));
        c.sys.hornLow = c.sys.cabActive() && ((t > 6.f && t < 9.f) || (t > 11.f && t < 11.12f));
    }
    c.sys.sanding = c.sys.cabActive() && actionHeld(Action::Sand) && c.sys.mainRes > 3.f;
    c.vis.setHeld("Czuwak", c.sys.activeCab, actionHeld(Action::Vigilance));

    // --- autopilot testowy (--set autopilot=1): jazda wg ograniczen, zatrzymanie przy W4 nastepnej stacji ---
    if (c.opt.param("autopilot") == "1" && !tut.quickRunning() && c.sys.cabActive() && c.sys.direction != 0 &&
        c.sys.vigilanceTested) {
        static float ackT = 0.f, stopT = 0.f;
        static int lastStation = -1;
        if (c.sys.alarmT >= 0.f) {
            ackT += dt;
            if (ackT > 1.5f) {
                if (c.opt.param("log") == "1") LOGI("AUTOPILOT: potwierdzam %s", c.sys.alarmShp ? "SHP" : "CA");
                perform(c, Action::Vigilance);
                ackT = 0.f;
            }
        }
        float v = c.speedKmh();
        float vt = c.route.limitKmh - 5.f;
        if (c.route.nextLimitKmh > 0.f && c.route.nextLimitKmh < vt + 5.f) {
            float d = std::max(0.f, c.route.nextLimitDist - 30.f);
            vt = std::min(vt, 3.6f * std::sqrt(std::pow((c.route.nextLimitKmh - 5.f) / 3.6f, 2.f) + 2.f * 0.6f * d));
        }
        bool stopping = c.route.station >= 0 && c.route.station != lastStation && c.route.stationDist > -20.f;
        if (stopping) vt = std::min(vt, 3.6f * std::sqrt(2.f * 0.7f * std::max(0.f, c.route.stationDist - 1.f)) + 0.5f);
        if (c.route.signal >= 0 && tr.signals()[size_t(c.route.signal)].aspect == 0)
            vt = std::min(vt, 3.6f * std::sqrt(2.f * 0.7f * std::max(0.f, c.route.signalDist - 25.f)));
        int want = vt - v > 8.f ? 6 : vt - v > 2.f ? 3 : vt - v > -2.f ? 0 : vt - v > -8.f ? -3 : -6;
        if (stopping) {
            // hamowanie celowane: wymagane opoznienie v^2 / 2d (z zapasem na narastanie hamowania)
            float d = c.route.stationDist - 2.f, vm = v / 3.6f;
            float need = d > 0.5f ? vm * vm / (2.f * d) : 2.f;
            if (need > 0.45f || d < 3.f) want = v < 0.5f ? -4 : -std::clamp(int(std::ceil(need / 1.1f * 8.f)) + 1, 1, 8);
            else if (need > 0.3f) want = std::min(want, 0);
            if (v < 6.f && d > 8.f) want = 2;  // dociagniecie do W4
        }
        if (v < 0.3f && stopping && std::abs(c.route.stationDist) < 15.f) {
            stopT += dt;
            want = 0;
            if (stopT > 25.f) {
                lastStation = c.route.station;
                stopT = 0.f;
            }
        }
        c.sys.controllerSet(want);
    }

    // --- pantografy: siec nad nimi ---
    for (int i = 0; i < 2; ++i) {
        double sp = sim::trackWrap(tr, c.dyn.sA - c.dyn.orient * c.vis.pantoOffset(i));
        float wh = tr.contactWireHeight(float(sp));
        c.sys.panto[i].wireAbove = tr.electrified(float(sp)) && wh <= c.vis.pantoMax(i) + 0.05f && wh >= c.vis.pantoMin(i) + 0.2f;
    }

    // --- symulacja (podkroki) ---
    int steps = std::max(1, int(std::ceil(dt / 0.01f)));
    float h = dt / float(steps);
    for (int k = 0; k < steps; ++k) {
        sim::SysInputs in;
        in.speedKmh = c.dyn.speedKmh();
        in.lineCurrent = c.dyn.lineCurrent;
        in.pneumaticSpeedup = c.pneumaticSpeedup;
        in.epCylTarget = c.dyn.epCylTarget;
        in.holdCylTarget = c.dyn.holdCylTarget;
        c.sys.update(h, in);
        c.dyn.update(h, c.sys, tr);
    }
    c.route = sim::computeRoute(c.dyn, c.sys.activeCab, c.world);

    // --- SHP przy semaforach (200 m przed) i minięcie S1 ---
    {
        const auto& sigs = tr.signals();
        const int f = c.dyn.forwardS(c.sys.activeCab);
        double head = sim::trackWrap(tr, c.dyn.cabS(c.sys.activeCab));
        if (m->lastSignal >= 0 && m->lastSignal < int(sigs.size()) && c.dyn.speedKmh() > 1.f) {
            const auto& sg = sigs[size_t(m->lastSignal)];
            float d = sim::aheadDist(tr, head, sg.s, f);
            if (m->lastSignalDist > 200.f && d <= 200.f) {
                c.sys.triggerShp();
                if (c.opt.param("log") == "1") LOGI("SHP: 200 m przed semaforem %s (aspekt %d)", sg.name.c_str(), sg.aspect);
            }
            if (m->lastSignalDist > 0.f && d <= 0.f && sg.aspect == 0)
                c.toast("Minięto semafor " + sg.name + " wskazujący sygnał S1 «Stój»!", sim::MsgLevel::Alarm);
            m->lastSignalDist = d;
            if (d < -5.f) m->lastSignal = -1;
        }
        if (m->lastSignal < 0 && c.route.signal >= 0 && c.route.signalDist > 0.f) {
            m->lastSignal = c.route.signal;
            m->lastSignalDist = c.route.signalDist;
        }
    }

    // --- poradnik / szybki rozruch ---
    tut.update(c, dt);
    c.world.setStopAtStations(tut.active());  // w poradniku: wyjazdowy S1, az pociag postoi 20 s przy peronie

    // --- efekty: iskrzenie pantografu noca ---
    const bool night = c.settings.timeOfDay < 6.5f || c.settings.timeOfDay > 19.f;
    c.sparkT = std::max(0.f, c.sparkT - dt);
    if (night && c.sys.pantoContact() && c.dyn.speedKmh() > 30.f) {
        m->rng = m->rng * 1664525u + 1013904223u;
        float r = float(m->rng >> 8) / float(1u << 24);
        if (r < dt * 0.5f * c.dyn.speedKmh() / 160.f) {
            int i = c.sys.panto[1].contact ? 1 : 0;
            c.sparkPos = c.vis.pantoHead(i);
            c.sparkT = 0.07f;
        }
    }
    c.overspeedT = c.speedKmh() > c.route.limitKmh + 2.f ? c.overspeedT + dt : 0.f;

    if (c.opt.param("log") == "1") {
        static float acc = 0.f;
        acc += dt;
        for (const auto& mm : c.sys.messages) LOGI("  > %s", mm.text.c_str());
        if (acc >= 1.f) {
            acc -= 1.f;
            LOGI("t=%5.1f v=%5.1f km/h a=%+.2f ctl=%+d dir=%d bat=%d kab=%d pant=%.2f/%.2f U=%4.0f ws=%d prz=%d spr=%d ZG=%.2f PG=%.2f CH=%.2f "
                 "park=%d drzwi=%d valve=%d CA=%.0f alarm=%.1f qs=%d tut=%d s=%.0f W4=%.0f lim=%.0f sem=%s/%d@%.0f",
                 double(c.time), double(c.speedKmh()), double(c.dyn.accel), c.sys.controller, c.sys.direction, c.sys.battery,
                 c.sys.cabActive(), double(c.sys.panto[0].travel), double(c.sys.panto[1].travel), double(c.sys.lineVoltage), c.sys.ws,
                 c.sys.converterOn, c.sys.compressorRunning, double(c.sys.mainRes), double(c.sys.brakePipe), double(c.sys.brakeCyl),
                 c.sys.parkingApplied, c.sys.doorsClosedLocked(), c.sys.valve, double(c.sys.caTimer), double(c.sys.alarmT),
                 m->tut.quickRunning(), m->tut.stepIndex() + 1, c.dyn.sA, double(c.route.stationDist), double(c.route.limitKmh),
                 c.route.signal >= 0 ? tr.signals()[size_t(c.route.signal)].name.c_str() : "-",
                 c.route.signal >= 0 ? tr.signals()[size_t(c.route.signal)].aspect : -1, double(c.route.signalDist));
        }
    }
    playEvents(c);

    // --- swiat, wizualizacja, kamera ---
    // konce skladu (z wagonami za koncem B lokomotywy)
    const double endA = c.dyn.sA, endB = c.dyn.sA - c.dyn.orient * sim::trainLength();
    double sFront = sim::trackWrap(tr, c.sys.activeCab == sim::Cab::A ? endA : endB);
    double sRear = sim::trackWrap(tr, c.sys.activeCab == sim::Cab::A ? endB : endA);
    c.world.setTrainPosition(float(sFront), float(sRear));
    c.world.update(dt);
    c.vis.update(dt, c.sys, c.dyn, tr);
    c.coaches.update(dt, c.sys, c.dyn, tr, c.cam.position());

    ci.look = look;
    ci.mdx = core::mouseDX();
    ci.mdy = core::mouseDY();
    ci.wheel = wheel;
    if (freeMove) {
        ci.fwd = core::keyDown(core::Key::W);
        ci.back = core::keyDown(core::Key::S);
        ci.left = core::keyDown(core::Key::A);
        ci.right = core::keyDown(core::Key::D);
        ci.up = core::keyDown(core::Key::E);
        ci.down = core::keyDown(core::Key::Q);
        ci.fast = core::shiftDown();
    }
    if (c.cam.mode == CamMode::Walk) {  // chodzenie bez PPM; mysz rozglada sie z PPM
        ci.fwd = core::keyDown(core::Key::W);
        ci.back = core::keyDown(core::Key::S);
        ci.left = core::keyDown(core::Key::A);
        ci.right = core::keyDown(core::Key::D);
        ci.up = core::keyDown(core::Key::Space);
        ci.fast = core::shiftDown();
    }
    c.cam.update(ci, c.vis, c.dyn, c.sys, c.world, W, H);

    // --- dzwiek ---
    audio::frame(c, dt);
}

void Game::render(gfx::Renderer& r) {
    Context& c = m->c;
    const bool night = c.settings.timeOfDay < 6.5f || c.settings.timeOfDay > 19.f;
    c.world.draw(r, c.cam.camera());
    c.vis.draw(r, c.cam.position(), c.cabView(), c.sys.activeCab);
    c.coaches.draw(r);
    c.vis.addLights(r, c.sys, night);
    // objetosci wnetrz czlonow: przyciemnienie swiatla nieba w srodku (renderer G1)
    static const float offX[4] = {-2.49f, 0.f, 0.f, 2.49f}, halfX[4] = {10.2f, 7.8f, 7.8f, 10.2f};
    const bool loco = sim::veh().loco;
    for (int i = 0; i < c.vis.nCars(); ++i) {
        glm::mat4 box = c.vis.carWorld(i) * glm::translate(glm::mat4(1.f), glm::vec3(loco ? 0.f : offX[i], 2.15f, 0.f)) *
                        glm::scale(glm::mat4(1.f), glm::vec3(loco ? 8.6f : halfX[i], 1.3f, 1.3f));
        r.addAmbientVolume(box, 0.28f, 0.35f);
    }
    if (c.sparkT > 0.f) {
        gfx::PointLight L;
        L.position = c.sparkPos + glm::vec3(0, 0.05f, 0);
        L.color = {0.65f, 0.75f, 1.f};
        L.intensity = 2500.f * c.sparkT;
        L.range = 35.f;
        r.addPointLight(L);
    }
}

void Game::ui() {
    Context& c = m->c;
    if (c.screenshotPending) {
        c.screenshotPending = false;
        { std::error_code ec; std::filesystem::create_directories("shots", ec); }
        char name[96];
        std::time_t t = std::time(nullptr);
        std::strftime(name, sizeof(name), "shots/er75_%Y%m%d_%H%M%S.png", std::localtime(&t));
        if (c.renderer->saveScreenshot(name)) c.toast(std::string("Zrzut ekranu: ") + name, sim::MsgLevel::Ok);
    }
    const float dt = ImGui::GetIO().DeltaTime;
    // menu drzwi (tryb pieszy)
    if (c.doorMenu.open && c.screen == Screen::Playing) {
        auto& dm = c.doorMenu;
        const bool coach = dm.kind == 0;
        const bool isOpen = coach ? c.coaches.doorManual(dm.a, dm.b) : c.vis.doorManual(dm.a);
        const bool cabDoor = !coach && c.vis.doorIsCab(dm.a);
        const glm::vec3 w = coach ? c.coaches.doorWorld(dm.a, dm.b) : c.vis.doorWorld(dm.a);
        ImGui::SetNextWindowPos(ImVec2(dm.x + 14.f, dm.y + 8.f), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.92f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 8));
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(40, 46, 52, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(70, 168, 60, 255));
        ImGui::Begin("##menu_drzwi", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                                  ImGuiWindowFlags_NoSavedSettings);
        ImGui::PushFont(ui::font(1));
        ImGui::TextUnformatted(coach ? (c.coaches.coachClass(dm.a) == 1 ? "Drzwi wagonu 1 klasy" : "Drzwi wagonu 2 klasy")
                                     : cabDoor ? "Drzwi kabiny maszynisty" : "Drzwi");
        ImGui::PopFont();
        const ImVec2 bs(220.f, 34.f);
        bool close = false;
        if (!isOpen) {
            if (ImGui::Button("Otwórz", bs)) {
                if (c.speedKmh() > 0.5f) {
                    c.toast("Drzwi zablokowane - pociąg w ruchu", sim::MsgLevel::Warn);
                } else if (!c.sys.battery && coach) {
                    c.toast("Brak zasilania drzwi - pociąg wyłączony (bateria)", sim::MsgLevel::Warn);
                } else {
                    if (coach) c.coaches.setDoorManual(dm.a, dm.b, true);
                    else c.vis.setDoorManual(dm.a, true);
                    audio::doorSound(cabDoor ? 3 : 0, w.x, w.y, w.z);
                }
                close = true;
            }
        } else {
            if (cabDoor && ImGui::Button("Wejdź do kabiny", bs)) {
                const sim::Cab cab = c.vis.doorCab(dm.a) == 1 ? sim::Cab::B : sim::Cab::A;
                if (cab != c.sys.activeCab && c.speedKmh() < 1.f) c.sys.switchCab(cab);
                c.cam.resetCabLook();
                c.cam.setMode(CamMode::Cab);
                c.vis.setDoorManual(dm.a, false);  // maszynista zamyka za soba drzwi
                audio::doorSound(4, w.x, w.y, w.z);
                close = true;
            }
            if (ImGui::Button("Zamknij", bs)) {
                if (coach) c.coaches.setDoorManual(dm.a, dm.b, false);
                else c.vis.setDoorManual(dm.a, false);
                if (cabDoor) audio::doorSound(4, w.x, w.y, w.z);
                else audio::doorSound(1, w.x, w.y, w.z), c.doorClosing.push_back({dm.kind, dm.a, dm.b});
                close = true;
            }
        }
        if (ImGui::Button("Anuluj", bs) || core::keyPressed(core::Key::Escape)) close = true;
        const bool outside = !dm.fresh && core::mousePressed(core::MouseButton::Left) && !ImGui::IsWindowHovered();
        dm.fresh = false;
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
        if (close || outside) dm.open = false;
    }
    if (c.screen == Screen::Menu) {
        MenuResult r = drawMenu(c, false);
        if (c.start.point != m->applied.point || c.start.ready != m->applied.ready ||
            c.start.vehicle != m->applied.vehicle || c.start.coaches != m->applied.coaches) {  // podglad na zywo
            m->applied = c.start;
            applyVehicle(c, c.start.vehicle);
            c.startS = startPointS(c, c.start.point);
            resetTrain(c);
            if (c.start.ready) instantState(c, 15);
        }
        if (r == MenuResult::FreeDrive || r == MenuResult::Tutorial) {
            if (r == MenuResult::Tutorial) applyVehicle(c, c.start.vehicle = 0);
            c.startS = startPointS(c, r == MenuResult::Tutorial ? 0 : c.start.point);
            resetTrain(c);  // c.startS ustawione na ekranie "Nowa jazda"
            m->tut.stop(c);
            if (r == MenuResult::FreeDrive && c.start.ready) instantState(c, 15);
            c.screen = Screen::Playing;
            if (r == MenuResult::Tutorial) {
                c.cam.setMode(CamMode::Orbit);
                c.cam.presetExt34();
                m->tut.start(c);
            } else {
                c.cam.setMode(CamMode::Cab);
                c.toast(c.start.ready ? "Zespół gotowy do jazdy. Nastawnik: strzałka w górę, F1 - pomoc"
                                      : "Zespół jest zimny. F2 - poradnik, Ctrl+Shift+S - szybki rozruch, F1 - pomoc",
                        sim::MsgLevel::Info);
            }
        } else if (r == MenuResult::Quit) {
            c.quit = true;
        }
    } else {
        if (c.fullMap) {
            hud::drawFullMap(c);
        } else {
            if (c.hudVisible) {
                hud::draw(c, c.screen == Screen::Playing ? dt : 0.f);
                m->tut.ui(c);
            }
        }
        if (c.screen == Screen::Playing) hud::drawTooltip(c);
        if (c.showStats) {
            hud::drawStats(c);
            c.renderer->debugUi(&c.showStats);
        }
        if (c.screen == Screen::Paused) {
            MenuResult r = drawMenu(c, true);
            if (r == MenuResult::Resume) c.screen = Screen::Playing;
            else if (r == MenuResult::FreeDrive || r == MenuResult::Tutorial) {
                resetTrain(c);
                m->tut.stop(c);
                c.screen = Screen::Playing;
                if (r == MenuResult::Tutorial) {
                    c.cam.setMode(CamMode::Orbit);
                    c.cam.presetExt34();
                    m->tut.start(c);
                } else {
                    c.cam.setMode(CamMode::Cab);
                }
            } else if (r == MenuResult::MainMenu) {
                resetTrain(c);
                m->tut.stop(c);
                c.screen = Screen::Menu;
                c.cam.setMode(CamMode::Menu);
            } else if (r == MenuResult::Quit) {
                c.quit = true;
            }
        }
    }
    if (c.showHelp) hud::drawHelp(c);
    if (c.showSettings) drawSettings(c);
}

const gfx::Camera& Game::camera() const { return m->c.cam.camera(); }

gfx::Environment Game::environment() const {
    gfx::Environment e = m->c.world.environment();
    // noc: swiat podaje ~+3.5 EV, co z auto-ekspozycja daje "dzien w nocy" - obnizamy, by reflektory i latarnie robily wrazenie
    float tod = m->c.settings.timeOfDay;
    float night = tod < 5.f || tod > 21.f ? 1.f : tod < 6.5f ? (6.5f - tod) / 1.5f : tod > 19.5f ? (tod - 19.5f) / 1.5f : 0.f;
    e.exposureEV -= m->c.nightEvCut * night;
    if (m->c.settings.clouds >= 0.f) e.cloudCover = m->c.settings.clouds;
    return e;
}

bool Game::wantsQuit() const { return m->c.quit; }

}  // namespace game
