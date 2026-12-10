#pragma once
// Tabela skrotow klawiszowych (konfigurowalna, zapis do er75_klawisze.cfg) i akcje maszynisty.
#include "core/input.h"

#include <string>

namespace game {

enum class Action : uint8_t {
    Battery, CabKey, PantoUp, PantoDown, WsOn, WsOff, Converter, Compressor, Lights, Interior,
    DirFwd, DirBack, Parking, DoorsLeft, DoorsRight, DoorsClose, Horn, HornLow, Vigilance, Sand, Wipers,
    CtrlUp, CtrlDown, CtrlZero, BrakeMore, BrakeLess, Emergency, QuickStart,
    CamCab, CamOrbit, CamChase, CamTrackside, CamFree, CamWalk, SwitchCab,
    Help, Tutorial, Stats, Map, Fullscreen, Screenshot, Menu, TutNext, TutPrev, TutConfirm,
    Count
};
constexpr int kActionCount = int(Action::Count);

struct KeyCombo {
    core::Key key = core::Key::Unknown;
    bool ctrl = false, shift = false, alt = false;
    bool valid() const { return key != core::Key::Unknown; }
};

struct ActionInfo {
    const char* id;      // do pliku konfiguracyjnego
    const char* name;    // nazwa PL
    const char* group;   // grupa w pomocy
    const char* ctl;     // sterownik CTL_<ctl>_A/B (lub nullptr)
    bool repeat;         // autopowtarzanie przy przytrzymaniu
};

const ActionInfo& actionInfo(Action a);
KeyCombo& binding(Action a, int slot);  // slot 0/1
std::string comboName(const KeyCombo& k);
std::string keyHint(Action a);          // "P" albo "Strzałka w górę / A"
void resetBindings();
bool loadBindings(const std::string& path);
bool saveBindings(const std::string& path);

// Stan klawiatury: czy akcja zostala wyzwolona w tej klatce (z autopowtarzaniem), czy jest trzymana.
void bindingsUpdate(float dt);
bool actionTriggered(Action a);
bool actionHeld(Action a);
// Przechwycenie klawisza do zmiany przypisania (ustawienia). Zwraca true, gdy przypisano.
bool captureBinding(Action a, int slot);

// Akcja dla sterownika w kabinie (klikniecie LPM / kolko myszy: dir = +1/-1, 0 = klik).
Action actionForControl(const std::string& base, int wheelDir, bool* ok);

}  // namespace game
