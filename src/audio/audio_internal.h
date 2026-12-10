#pragma once
// Wewnetrzny kontrakt miedzy mostkiem gry (audio_bridge.cpp, watek gry) a silnikiem (audio.cpp, watek audio).
#include <cstdint>
#include <glm/vec3.hpp>

namespace audio::detail {

constexpr int kEmit = 21;  // zrodla 3D na pociagu (+ kroki pieszego)
enum : uint8_t {
    E_Bogie0 = 0,   // 0..4 wozki (1 i 5 napedne)
    E_Panto0 = 5,   // 5, 6 pantografy
    E_Comp = 7,     // sprezarka (pod czlonem 1)
    E_Hvac0 = 8,    // 8..11 klimatyzacja na dachach czlonow
    E_HornA = 12,   // syrena kabiny A
    E_HornB = 13,   // syrena kabiny B
    E_Door = 14,    // drzwi najblizszego czlonu (strona sluchacza)
    E_Conv = 15,    // przetwornica / WS / falowniki (dach czlonu 2)
    E_Coach0 = 16,  // 16..19 wozki wagonow najblizej sluchacza
    E_Walk = 20,    // kroki gracza (tryb pieszy)
    E_Int = 255     // tylko wnetrze kabiny (bez pozycji)
};

enum class Shot : uint8_t {
    Click, Relay, Contactor, Notch, Valve, PantoAir, PantoClunk, PantoDown, WsClose, WsTrip, ConvStart, DoorChime,
    DoorWarn, DoorLocked, AirShort, AirLong, Emergency, Beep, Joint, ParkRelease, ParkApply, MgBrake,
    BtnPush, BtnPush2, KeyTurn, BattSwitch, Toggle, Rotary, BtnAck, StepGravel, StepConcrete, Count
};

struct Event {
    Shot shot = Shot::Click;
    uint8_t em = E_Int;
    float gain = 1.f, delay = 0.f, rate = 1.f;
    float intCopy = 0.f;  // dodatkowa kopia do kabiny (0..1)
    bool intLP = false;   // kopia do kabiny przez filtr "konstrukcji" (gluche uderzenie)
};

struct State {
    bool paused = true, inCab = true;
    int cab = 0;  // 0 = A, 1 = B
    glm::vec3 lisPos{0.f}, lisFwd{0.f, 0.f, -1.f}, lisRight{1.f, 0.f, 0.f};
    glm::vec3 em[kEmit]{};
    float bogieS[5]{};  // pozycja wozkow na torze [m] (zawinieta)
    float vS = 0.f;     // ds/dt [m/s]
    float speed = 0.f;  // km/h
    float trac = 0.f, ed = 0.f;  // 0..1
    float brakeCyl = 0.f, brakePipe = 0.f, curvature = 0.f;
    bool hornLow = false;
    bool converter = false, compressor = false, auxComp = false, horn = false, buzzer = false, overspeed = false,
         sanding = false, battery = false, ws = false, doorsMoving = false;
    float hall = 0.f, platform = 0.f;
    int vehicle = 0;                       // 0 = ER75, 1 = Vectron (lokomotywa)
    float coachS[4]{};                     // wozki wagonow (najblizsze sluchaczowi): pozycja na torze
    float coachW[4]{};                     // 1 = slot zajety
    bool hvacRoof = true;                  // klimatyzacja na dachach (EZT); lokomotywa: brak
    bool coachHvac = false;                // klimatyzacja wagonow (pod podloga)
    float coachCyl = 0.f;                  // srednie cisnienie w cylindrach hamulcowych wagonow [bar]
    float bogieW[5]{1.f, 1.f, 1.f, 1.f, 1.f};  // waga slotu wozka (0 = punkt posredni, bez kol)
    float volMaster = 0.8f, volFx = 1.f, volEnv = 1.f;
};

void pushState(const State& s, float dt);
void post(const Event& e);
void setJoints(const float* s, int n);  // pozycje stykow / krzyzownic (posortowane)

}  // namespace audio::detail
