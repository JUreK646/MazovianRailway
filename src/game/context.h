#pragma once
// Wspolny stan gry (symulacja + swiat + kamera + UI) przekazywany miedzy modulami src/game/*.
#include "game/cameras.h"
#include "game/controls.h"
#include "game/game.h"
#include "sim/coach_visual.h"
#include "sim/dynamics.h"
#include "sim/train_systems.h"
#include "sim/train_visual.h"
#include "world/world.h"

#include <string>
#include <vector>

namespace game {

class Tutorial;

enum class Screen : uint8_t { Menu, Playing, Paused };

struct Toast {
    std::string text;
    sim::MsgLevel level = sim::MsgLevel::Info;
    float age = 0.f;
};

struct Settings {
    gfx::Quality quality = gfx::Quality::High;
    bool vsync = true;
    float timeOfDay = 13.f;
    float mouseSens = 1.f;
    float volume = 0.8f;
    float volFx = 1.f, volEnv = 1.f;  // dzwiek: efekty / otoczenie (H3)
    float load = 0.15f;  // obciazenie pasazerami 0..1
    bool minimap = true;
    float clouds = -1.f;  // zachmurzenie 0..1 (-1 = wg swiata)
};

// Konfiguracja nowej jazdy wybrana na ekranie "Nowa jazda" (menu).
struct StartConfig {
    int point = 0;       // 0 = zajezdnia, 1.. = stacje (stopS)
    bool ready = false;  // true = zespol gotowy do jazdy (stan po rozruchu)
    int vehicle = 0;     // 0 = ER75 FLIRT, 1 = Vectron X4E (sim::vehicleSpec)
    int coaches = 5;     // wagony PKP IC za lokomotywa (0 = luzem; tylko lokomotywy)
};

struct Context {
    GameOptions opt;
    gfx::Renderer* renderer = nullptr;
    world::World world;
    sim::Systems sys;
    sim::Dynamics dyn;
    sim::TrainVisual vis;
    sim::CoachVisual coaches;  // wagony doczepione do lokomotywy
    sim::RouteInfo route;
    CameraRig cam;
    Settings settings;
    StartConfig start;
    Screen screen = Screen::Menu;
    std::vector<Toast> toasts;

    bool showHelp = false, showTutorial = false, showStats = false, fullMap = false, showSettings = false;
    bool quit = false;
    bool hudVisible = true;
    float pneumaticSpeedup = 1.f;  // szybki rozruch
    int hoverNode = -1;
    std::string hoverName, hoverKey;
    std::string targetKey;  // klawisz biezacego kroku poradnika (znacznik na ekranie)
    // tryb pieszy: menu klikniętych drzwi (kind 0 = wagon [a = wagon, b = drzwi], 1 = pojazd [a = skrzydlo])
    struct DoorMenu {
        bool open = false, fresh = false;  // fresh: klikniecie otwierajace (nie zamyka menu)
        int kind = 0, a = -1, b = -1;
        float x = 0.f, y = 0.f;
    } doorMenu;
    struct DoorWatch {
        int kind, a, b;
    };
    std::vector<DoorWatch> doorClosing;  // zamykane drzwi - dzwiek dociśniecia po domknieciu
    float time = 0.f, fps = 60.f, frameMs = 16.f;
    float overspeedT = 0.f;
    float hornClickT = 0.f;  // krotki sygnal po kliknieciu syreny
    float hornLowClickT = 0.f;
    float sparkT = 0.f;
    glm::vec3 sparkPos{0.f};
    double startS = 0.0;
    bool headless = false;
    bool screenshotPending = false;
    float nightEvCut = 1.5f;  // o ile EV przyciemnic noc wzgledem swiata
    Tutorial* tutorial = nullptr;

    float speedKmh() const { return dyn.speedKmh(); }
    bool cabView() const { return cam.mode == CamMode::Cab; }
    void toast(const std::string& t, sim::MsgLevel l = sim::MsgLevel::Info) {
        if (!toasts.empty() && toasts.back().text == t) {
            toasts.back().age = 0.f;
            return;
        }
        toasts.push_back({t, l, 0.f});
        if (toasts.size() > 6) toasts.erase(toasts.begin());
    }
    // indeks bezwzgledny strony drzwi dla strony wzgledem kabiny (-1 lewa, +1 prawa)
    int doorSide(int rel) const {
        bool a = sys.activeCab == sim::Cab::A;
        return rel < 0 ? (a ? 0 : 1) : (a ? 1 : 0);
    }
};

// Wykonanie akcji maszynisty / interfejsu (klawiatura, mysz, poradnik, szybki rozruch).
void perform(Context& c, Action a);

}  // namespace game
