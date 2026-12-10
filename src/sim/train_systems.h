#pragma once
// ============================================================================
//  ER75 - uklady pokladowe (uproszczona, ale wiarygodna logika EZT):
//  bateria 110 V, aktywacja pulpitu, pantografy (pneumatyczne), napiecie sieci,
//  wylacznik szybki (WS), przetwornica, sprezarki, PG/ZG/CH, hamulec postojowy,
//  kierunek, swiatla, drzwi z blokada, czuwak aktywny (CA) i SHP.
// ============================================================================
#include <cstdint>
#include <string>
#include <vector>

namespace sim {

enum class Cab : uint8_t { A = 0, B = 1 };
enum class Lights : uint8_t { Off = 0, Day = 1, Night = 2 };  // wyl. / Pc1 dzienne / Pc1 drogowe

// Pozycje zaworu hamulca zespolonego (PG)
enum Valve : int {
    VP_Napelnianie = 0,  // luzowanie / napelnianie uderzeniowe (PG ~5.4 bar)
    VP_Jazda,            // pozycja jazdy - PG 5.0 bar
    VP_Odciecie,         // odciecie (PG bez zmian)
    VP_Ham1,             // hamowanie sluzbowe stopien 1 (PG 4.6)
    VP_Ham2,             // stopien 2 (PG 4.2)
    VP_Ham3,             // stopien 3 (PG 3.8)
    VP_HamPelne,         // pelne hamowanie sluzbowe (PG 3.5)
    VP_Nagle,            // hamowanie nagle (PG -> 0)
    VP_Count
};
const char* valveName(int v);

constexpr int kCtrlNotches = 8;  // nastawnik: -8 (pelne hamowanie ED+EP) .. 0 .. +8 (pelna jazda)

enum class MsgLevel : uint8_t { Info = 0, Ok, Warn, Alarm };
struct Message {
    std::string text;
    MsgLevel level = MsgLevel::Info;
};

// Zdarzenia dla dzwieku/efektow (konsumowane i czyszczone przez gre co klatke).
enum class Ev : uint8_t {
    Click, PantoUpStart, PantoContact, PantoDown, WsClose, WsOpen, WsTrip, ConverterStart, ConverterStop,
    CompressorStart, CompressorStop, AuxCompressorStart, DoorOpen, DoorChime, DoorLocked, ParkingRelease,
    ParkingApply, AirRelease, VigilanceTest, Emergency, BatteryOn, BatteryOff
};

struct Pantograph {
    bool cmdUp = false;
    float travel = 0.f;   // 0 = opuszczony, 1 = dotyka przewodu (albo maks. wysuniecie)
    bool contact = false; // styk z przewodem jezdnym
    bool wireAbove = true; // czy nad pantografem jest siec (z toru)
    float sOffset = 29.f;  // odleglosc od sprzegu A wzdluz pociagu [m]
};

struct SysInputs {
    float speedKmh = 0.f;       // |v|
    float lineCurrent = 0.f;    // [A] pobor z sieci (ujemny = rekuperacja)
    float pneumaticSpeedup = 1.f; // przyspieszenie napelniania (szybki rozruch)
    float epCylTarget = 0.f;    // zadanie cisnienia CH od hamulca EP (nastawnik) [bar]
    float holdCylTarget = 0.f;  // hamulec postojowy "trzymajacy" EP na postoju [bar]
};

constexpr float kLocoBootS = 25.f;  // Vectron: uruchamianie komputerow po zalaczeniu baterii [s]

struct Systems {
    // --- lokomotywa (Vectron): inny rozruch niz EZT ---
    bool loco = false;
    float bootT = -1.f;    // <0 wylaczone, 0..kLocoBootS uruchamianie systemow
    int powerSys = 0;      // wybrany system zasilania: 0 brak, 1 = DC 3 kV (PL)
    bool bootDone() const { return !loco || bootT >= kLocoBootS; }
    // --- bateria / kabina ---
    bool battery = false;
    float batteryCharge = 0.93f;  // 0..1
    float batteryV = 0.f;          // pomiar [V]
    Cab activeCab = Cab::A;
    bool cabKey = false;
    bool cabActive() const { return battery && cabKey; }

    // --- pneumatyka [bar] ---
    float panAir = 2.1f;      // zbiornik pomocniczy pantografu
    float mainRes = 2.4f;     // ZG - zbiornik glowny
    float brakePipe = 0.f;    // PG - przewod glowny
    float auxRes = 0.f;       // ZP - zbiorniki pomocnicze rozdzielaczy
    float brakeCyl = 0.f;     // CH - cylindry hamulcowe (wypadkowe)
    float cylAuto = 0.f;      // skladowa od hamulca zespolonego
    // wagony (sklad z lokomotywa): wlasne cylindry, sygnal z PG dochodzi z opoznieniem wzdluz skladu,
    // hamulec UIC "P": napelnianie ~4 s, luzowanie ~17 s
    float coachCyl[8]{};
    float coachSeen[8]{};
    float coachCylAvg(int n) const {
        float s = 0.f;
        for (int i = 0; i < n; ++i) s += coachCyl[i];
        return n > 0 ? s / float(n) : 0.f;
    }
    bool auxCompressor = false;
    bool compressorCmd = false, compressorRunning = false;
    int valve = VP_Odciecie;
    bool emergencyVent = false;  // otwarty zawor hamulca naglego (CA/SHP/Backspace)
    bool magneticBrake = false;

    // --- WN / zasilanie ---
    Pantograph panto[2];
    float lineVoltage = 0.f;   // na pantografie [V]
    bool ws = false;
    float wsCloseDelay = -1.f;
    float underVoltT = 0.f;
    bool converterCmd = false, converterOn = false;
    float converterT = 0.f;    // postep rozruchu przetwornicy
    float motorTempC = 25.f;

    // --- jazda ---
    int direction = 0;   // -1 tyl, 0, +1 przod
    int controller = 0;  // nastawnik -8..+8
    bool parkingApplied = true;   // hamulec postojowy sprezynowy
    float parkingAnim = 1.f;      // 1 = zahamowany
    bool sanding = false;
    bool horn = false;      // ton wysoki
    bool hornLow = false;   // ton niski
    int wipers = 0;

    // --- swiatla ---
    Lights lights = Lights::Off;
    bool interior = false;

    // --- drzwi (indeks strony: 0 = strona +Z modelu (Blender -Y, "Ym"), 1 = strona -Z ("Yp")) ---
    bool doorReleased[2] = {false, true};
    float doorPos[2] = {0.f, 1.f};  // 0 zamkniete .. 1 otwarte
    bool doorsClosing = false;
    float doorLockT = 0.f;
    bool doorsClosedLocked() const { return doorPos[0] <= 0.f && doorPos[1] <= 0.f && !doorReleased[0] && !doorReleased[1]; }

    // --- czuwak (CA) / SHP ---
    float caTimer = 0.f;     // czas od ostatniego potwierdzenia
    float alarmT = -1.f;     // >=0: trwa alarm (sekundy)
    bool alarmShp = false;   // alarm wywolany przez SHP (nie CA)
    bool vigilanceTested = false;
    float testT = -1.f;
    int caStage() const { return alarmT < 0.f ? 0 : (alarmT < 2.5f ? 1 : 2); }  // 1 = lampka, 2 = lampka + buczek

    float time = 0.f;
    std::vector<Message> messages;  // nowe komunikaty (konsumuje HUD)
    std::vector<Ev> events;

    // --- polecenia maszynisty (zwracaja false, gdy odmowa; komunikat w messages) ---
    void toggleBattery();
    void toggleCabKey();
    void pantoUp();          // podnosi pantograf tylny (wzgl. kabiny); ponowne - oba
    void pantoDown();        // opuszcza wszystkie
    void wsOn();
    void wsOff(const char* reason = nullptr, bool trip = false);
    void toggleConverter();
    void toggleCompressor();
    void cycleLights();
    void toggleInterior();
    void dirStep(int d, float speedKmh);
    void toggleParking();
    void releaseDoors(int side, float speedKmh);  // side: 0/1 (indeks bezwzgledny)
    void closeDoors();
    void vigilanceAck(float speedKmh);
    void controllerStep(int d);
    void controllerSet(int v);
    void valveStep(int d);
    void valveSet(int v);
    void emergency(const char* why);
    void triggerShp();
    void switchCab(Cab c);

    // Krok symulacji ukladow.
    void update(float dt, const SysInputs& in);

    // Powod blokady jazdy (nullptr = jazda dozwolona).
    const char* tractionBlock() const;
    bool edAvailable() const { return ws && converterOn && lineVoltage > 2000.f; }
    bool anyPantoUp() const { return panto[0].cmdUp || panto[1].cmdUp; }
    bool pantoContact() const { return panto[0].contact || panto[1].contact; }
    bool pantoMoving() const;

    void msg(MsgLevel l, const std::string& t) { messages.push_back({t, l}); }
    void ev(Ev e) { events.push_back(e); }

private:
    bool releasing_ = false;
};

}  // namespace sim
