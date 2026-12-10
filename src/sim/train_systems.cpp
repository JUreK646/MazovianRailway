#include "sim/train_systems.h"
#include "sim/vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sim {

namespace {
float approach(float v, float target, float upRate, float downRate, float dt) {
    if (v < target) return std::min(target, v + upRate * dt);
    return std::max(target, v - downRate * dt);
}
std::string fmt1(const char* f, float v) {
    char b[160];
    std::snprintf(b, sizeof(b), f, double(v));
    return b;
}
}  // namespace

const char* valveName(int v) {
    static const char* n[VP_Count] = {"Napełnianie", "Jazda", "Odcięcie", "Hamowanie 1", "Hamowanie 2",
                                      "Hamowanie 3", "Hamowanie pełne", "Hamowanie nagłe"};
    return (v >= 0 && v < VP_Count) ? n[v] : "?";
}

bool Systems::pantoMoving() const {
    for (const auto& p : panto)
        if ((p.cmdUp && p.travel < 1.f) || (!p.cmdUp && p.travel > 0.f)) return true;
    return false;
}

// ---------------------------------------------------------------------------
// Polecenia
// ---------------------------------------------------------------------------
void Systems::toggleBattery() {
    ev(Ev::Click);
    battery = !battery;
    if (battery) {
        if (loco) {
            bootT = 0.f;
            msg(MsgLevel::Ok, "Bateria załączona - uruchamianie komputerów i wyświetlaczy lokomotywy (ok. 25 s)");
        } else {
            msg(MsgLevel::Ok, "Bateria 110 V załączona - obwody sterowania pod napięciem");
        }
        ev(Ev::BatteryOn);
    } else {
        bootT = -1.f;
        powerSys = 0;
        cabKey = false;
        if (ws) wsOff(nullptr);
        for (auto& p : panto) p.cmdUp = false;
        converterOn = false;
        converterT = 0.f;
        compressorRunning = false;
        auxCompressor = false;
        msg(MsgLevel::Info, "Bateria wyłączona - pantografy opadają, pulpit martwy");
        ev(Ev::BatteryOff);
    }
}

void Systems::toggleCabKey() {
    ev(Ev::Click);
    if (!battery && !cabKey) {
        msg(MsgLevel::Warn, "Brak zasilania pulpitu - najpierw załącz baterię (B)");
        return;
    }
    if (loco && !cabKey && !bootDone()) {
        msg(MsgLevel::Warn, fmt1("Trwa uruchamianie systemów lokomotywy - poczekaj jeszcze %.0f s", kLocoBootS - bootT));
        return;
    }
    cabKey = !cabKey;
    if (cabKey && loco) {
        msg(MsgLevel::Ok, std::string(activeCab == Cab::A ? "Kabina 2" : "Kabina 1") +
                              " aktywna - wybierz system zasilania DC 3 kV (O)");
        caTimer = 0.f;
    } else if (cabKey) {
        msg(MsgLevel::Ok, activeCab == Cab::A ? "Kabina A aktywna - pulpit gotowy" : "Kabina B aktywna - pulpit gotowy");
        caTimer = 0.f;
    } else {
        direction = 0;
        controller = 0;
        msg(MsgLevel::Info, "Pulpit dezaktywowany (klucz wyjęty)");
    }
}

void Systems::pantoUp() {
    ev(Ev::Click);
    if (!cabActive()) {
        msg(MsgLevel::Warn, "Pulpit nieaktywny - załącz baterię (B) i przekręć klucz (K)");
        return;
    }
    if (loco && powerSys == 0) {
        msg(MsgLevel::Warn, "Nie wybrano systemu zasilania - wybierz DC 3 kV (O), lokomotywa dobierze pantograf");
        return;
    }
    // tylny pantograf wzgledem kabiny sterowniczej: A -> PANTO_2 (czlon 3), B -> PANTO_1 (czlon 2)
    int rear = activeCab == Cab::A ? 1 : 0;
    int front = 1 - rear;
    if (!panto[rear].cmdUp) {
        panto[rear].cmdUp = true;
        if (loco) msg(MsgLevel::Info, "Podnoszenie pantografu DC (tylny względem kabiny)");
        else msg(MsgLevel::Info, rear == 1 ? "Podnoszenie pantografu nr 2 (człon 3)" : "Podnoszenie pantografu nr 1 (człon 2)");
    } else if (!panto[front].cmdUp) {
        panto[front].cmdUp = true;
        msg(MsgLevel::Info, "Podnoszenie drugiego pantografu");
    } else {
        msg(MsgLevel::Info, "Oba pantografy są już podniesione");
        return;
    }
    ev(Ev::PantoUpStart);
    if (panAir < 4.2f) {
        auxCompressor = true;
        ev(Ev::AuxCompressorStart);
        msg(MsgLevel::Warn, fmt1("Ciśnienie w układzie pantografu %.1f bar < 4 bar - pracuje sprężarka pomocnicza (z baterii)", panAir));
    }
}

void Systems::pantoDown() {
    ev(Ev::Click);
    if (!anyPantoUp()) return;
    if (ws && (controller > 0)) msg(MsgLevel::Warn, "Opuszczanie pantografu pod obciążeniem!");
    for (auto& p : panto) p.cmdUp = false;
    msg(MsgLevel::Info, "Opuszczanie pantografów");
    ev(Ev::PantoDown);
}

void Systems::wsOn() {
    ev(Ev::Click);
    if (ws) return;
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny - WS nie może być załączony"); return; }
    if (!pantoContact()) { msg(MsgLevel::Warn, "Brak styku pantografu z siecią - podnieś pantograf (P) i poczekaj"); return; }
    if (lineVoltage < 2200.f) { msg(MsgLevel::Warn, "Brak napięcia w sieci trakcyjnej - WS nie załączy się"); return; }
    if (controller != 0) { msg(MsgLevel::Warn, "Nastawnik musi być w pozycji 0, aby załączyć WS"); return; }
    if (wsCloseDelay < 0.f) wsCloseDelay = 0.35f;
}

void Systems::wsOff(const char* reason, bool trip) {
    if (!ws) {
        wsCloseDelay = -1.f;
        return;
    }
    ws = false;
    wsCloseDelay = -1.f;
    ev(trip ? Ev::WsTrip : Ev::WsOpen);
    if (reason) msg(trip ? MsgLevel::Alarm : MsgLevel::Info, reason);
    else msg(MsgLevel::Info, "Wyłącznik szybki wyłączony");
}

void Systems::toggleConverter() {
    ev(Ev::Click);
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny"); return; }
    if (loco) {  // Vectron: przetwornice startuja same po WS; ten przycisk = wybor systemu zasilania
        if (powerSys == 1) { msg(MsgLevel::Info, "System zasilania DC 3 kV już wybrany"); return; }
        if (anyPantoUp() || ws) { msg(MsgLevel::Warn, "Zmiana systemu tylko przy opuszczonych pantografach"); return; }
        powerSys = 1;
        msg(MsgLevel::Ok, "Wybrany system zasilania: DC 3 kV (PL) - pantografy DC, podnieś pantograf (P)");
        return;
    }
    converterCmd = !converterCmd;
    if (converterCmd) {
        if (!ws) msg(MsgLevel::Warn, "Przetwornica włączona - wystartuje po załączeniu WS (potrzebne 3 kV)");
        else msg(MsgLevel::Info, "Rozruch przetwornicy...");
    } else {
        msg(MsgLevel::Info, "Przetwornica wyłączona");
    }
}

void Systems::toggleCompressor() {
    ev(Ev::Click);
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny"); return; }
    if (loco) {
        msg(MsgLevel::Info, "W Vectronie sprężarka główna pracuje automatycznie (regulator 8,5-10 bar) po załączeniu WS");
        return;
    }
    compressorCmd = !compressorCmd;
    if (compressorCmd && !converterOn)
        msg(MsgLevel::Warn, "Sprężarka główna w trybie auto - ruszy, gdy przetwornica da zasilanie 3x400 V");
    else
        msg(MsgLevel::Info, compressorCmd ? "Sprężarka główna: praca automatyczna (8,5-10 bar)" : "Sprężarka główna wyłączona");
}

void Systems::cycleLights() {
    ev(Ev::Click);
    if (!battery) { msg(MsgLevel::Warn, "Brak zasilania - załącz baterię"); return; }
    lights = lights == Lights::Off ? Lights::Day : lights == Lights::Day ? Lights::Night : Lights::Off;
    static const char* n[] = {"Światła czołowe wyłączone", "Światła: sygnał Pc1 (dzienne), z tyłu Pc5 czerwone",
                              "Światła: sygnał Pc1 drogowe (noc), z tyłu Pc5 czerwone"};
    msg(MsgLevel::Info, n[int(lights)]);
}

void Systems::toggleInterior() {
    ev(Ev::Click);
    if (!battery) { msg(MsgLevel::Warn, "Brak zasilania - załącz baterię"); return; }
    interior = !interior;
    msg(MsgLevel::Info, interior ? "Oświetlenie przedziałów włączone" : "Oświetlenie przedziałów wyłączone");
}

void Systems::dirStep(int d, float speedKmh) {
    ev(Ev::Click);
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny - nie można zmienić kierunku"); return; }
    if (speedKmh > 0.5f) { msg(MsgLevel::Warn, "Zmiana kierunku tylko na postoju"); return; }
    if (controller != 0) { msg(MsgLevel::Warn, "Ustaw nastawnik w pozycji 0"); return; }
    int nd = std::clamp(direction + d, -1, 1);
    if (nd == direction) return;
    direction = nd;
    msg(MsgLevel::Info, direction > 0 ? "Kierunek jazdy: PRZÓD" : direction < 0 ? "Kierunek jazdy: TYŁ" : "Kierunek jazdy: 0 (neutralny)");
}

void Systems::toggleParking() {
    ev(Ev::Click);
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny"); return; }
    if (parkingApplied) {
        if (mainRes < 5.0f) {
            msg(MsgLevel::Warn, fmt1("Za niskie ciśnienie w ZG (%.1f bar) - odhamowanie hamulca sprężynowego wymaga min. 5 bar", mainRes));
            return;
        }
        parkingApplied = false;
        mainRes -= 0.25f;
        ev(Ev::ParkingRelease);
        msg(MsgLevel::Ok, "Hamulec postojowy odhamowany");
    } else {
        parkingApplied = true;
        ev(Ev::ParkingApply);
        msg(MsgLevel::Info, "Hamulec postojowy zahamowany");
    }
}

void Systems::releaseDoors(int side, float speedKmh) {
    ev(Ev::Click);
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny"); return; }
    if (speedKmh > 0.5f) { msg(MsgLevel::Warn, "Odblokowanie drzwi możliwe tylko na postoju"); return; }
    if (doorReleased[side]) return;
    doorReleased[side] = true;
    doorsClosing = false;
    ev(Ev::DoorOpen);
    msg(MsgLevel::Info, "Drzwi odblokowane - pasażerowie mogą wsiadać");
}

void Systems::closeDoors() {
    ev(Ev::Click);
    if (!battery) { msg(MsgLevel::Warn, "Brak zasilania napędów drzwi"); return; }
    if (!doorReleased[0] && !doorReleased[1] && doorPos[0] <= 0.f && doorPos[1] <= 0.f) {
        msg(MsgLevel::Info, "Drzwi są już zamknięte");
        return;
    }
    doorReleased[0] = doorReleased[1] = false;
    doorsClosing = true;
    doorLockT = 0.f;
    ev(Ev::DoorChime);
    msg(MsgLevel::Info, "Zamykanie drzwi - sygnał ostrzegawczy");
}

void Systems::vigilanceAck(float speedKmh) {
    ev(Ev::Click);
    if (alarmT >= 0.f) {
        alarmT = -1.f;
        caTimer = 0.f;
        msg(MsgLevel::Ok, alarmShp ? "SHP potwierdzone" : "Czuwak potwierdzony");
        alarmShp = false;
        return;
    }
    caTimer = 0.f;
    if (cabActive() && speedKmh < 1.f) {
        testT = 0.f;
        if (!vigilanceTested) msg(MsgLevel::Ok, "Test czuwaka: lampka i buczek działają - urządzenie sprawne");
        vigilanceTested = true;
        ev(Ev::VigilanceTest);
    }
}

void Systems::controllerStep(int d) {
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny - nastawnik zablokowany"); return; }
    int nv = std::clamp(controller + d, -kCtrlNotches, kCtrlNotches);
    if (nv == controller) return;
    controllerSet(nv);
}

void Systems::controllerSet(int v) {
    if (!cabActive()) return;
    int old = controller;
    controller = std::clamp(v, -kCtrlNotches, kCtrlNotches);
    if (controller != old) ev(Ev::Click);
    if (controller > 0 && old <= 0) {
        if (const char* why = tractionBlock()) msg(MsgLevel::Warn, std::string("Brak jazdy: ") + why);
    }
}

void Systems::valveStep(int d) {
    if (!cabActive()) { msg(MsgLevel::Warn, "Pulpit nieaktywny - zawór hamulca nie działa"); return; }
    // kolejnosc fizyczna kurka (jak FV4a): Napelnianie, Jazda, Odciecie, Ham1..HamPelne, Nagle
    valveSet(std::clamp(valve + d, 0, VP_Count - 1));
}

void Systems::valveSet(int v) {
    if (v == valve) return;
    valve = v;
    ev(Ev::Click);
    if (valve == VP_Nagle) emergency("Hamowanie nagłe (zawór hamulca)");
}

void Systems::emergency(const char* why) {
    if (!emergencyVent) {
        emergencyVent = true;
        ev(Ev::Emergency);
        msg(MsgLevel::Alarm, why ? why : "Hamowanie nagłe");
    }
    controller = std::min(controller, 0);
}

void Systems::triggerShp() {
    if (cabActive() && alarmT < 0.f) {
        alarmT = 0.f;
        alarmShp = true;
    }
}

void Systems::switchCab(Cab c) {
    if (c == activeCab) return;
    activeCab = c;
    cabKey = false;
    direction = 0;
    controller = 0;
    alarmT = -1.f;
    msg(MsgLevel::Info, c == Cab::A ? "Przejście do kabiny A - aktywuj pulpit kluczem (K)" : "Przejście do kabiny B - aktywuj pulpit kluczem (K)");
}

const char* Systems::tractionBlock() const {
    if (!cabActive()) return "pulpit nieaktywny";
    if (direction == 0) return "kierunek jazdy w pozycji 0";
    if (emergencyVent || valve == VP_Nagle) return "hamowanie nagłe";
    if (!ws) return "wyłącznik szybki wyłączony";
    if (lineVoltage < 2000.f) return "brak napięcia w sieci";
    if (!converterOn) return "przetwornica nie pracuje";
    if ((!loco || coachCount() > 0) && !doorsClosedLocked()) return "drzwi niezamknięte (blokada drzwiowa)";
    if (parkingApplied || mainRes < 3.8f) return "hamulec postojowy zahamowany";
    if (brakePipe < 4.5f) return "za niskie ciśnienie w przewodzie głównym (PG)";
    if (cylAuto > 0.4f) return "hamulec zespolony zahamowany";
    return nullptr;
}

// ---------------------------------------------------------------------------
// Symulacja
// ---------------------------------------------------------------------------
void Systems::update(float dt, const SysInputs& in) {
    time += dt;
    const float spd = in.speedKmh;
    const float k = in.pneumaticSpeedup;

    // --- bateria ---
    float load = battery ? 0.00002f + (auxCompressor ? 0.00012f : 0.f) + (lights != Lights::Off ? 0.00001f : 0.f) : 0.f;
    if (battery && converterOn) batteryCharge = std::min(1.f, batteryCharge + 0.0004f * dt);
    else batteryCharge = std::max(0.f, batteryCharge - load * dt);
    float bv = 0.f;
    if (battery) bv = converterOn ? 117.5f : 100.f + 12.f * batteryCharge - (auxCompressor ? 3.5f : 0.f);
    batteryV = approach(batteryV, bv, 60.f, 60.f, dt);
    if (battery && batteryCharge < 0.03f) {
        msg(MsgLevel::Alarm, "Bateria rozładowana - zasilanie sterowania odłączone");
        toggleBattery();
    }

    // --- lokomotywa: uruchamianie komputerow, automatyka pomocnicza po WS ---
    if (loco) {
        if (battery && bootT >= 0.f && bootT < kLocoBootS) {
            bootT += dt * k;
            if (bootT >= kLocoBootS) {
                bootT = kLocoBootS;
                msg(MsgLevel::Ok, "Systemy lokomotywy uruchomione - aktywuj pulpit kluczem (K)");
                ev(Ev::VigilanceTest);  // krotki sygnal wyswietlacza
            }
        }
        if (ws && !converterCmd) {
            converterCmd = compressorCmd = true;
            msg(MsgLevel::Info, "Przetwornice pomocnicze startują automatycznie - wentylatory, pompy, sprężarka");
        }
        if (!battery) converterCmd = compressorCmd = false;
    }

    // --- sprezarka pomocnicza (pantograf) ---
    if (auxCompressor) {
        if (!battery || panAir >= 5.5f) auxCompressor = false;
        else panAir += 0.17f * k * dt;
    }
    // zawor zwrotny ZG -> uklad pantografu
    if (mainRes > panAir + 0.05f) panAir = approach(panAir, mainRes - 0.05f, 0.6f, 0.f, dt);
    panAir = std::max(0.f, panAir - 0.0015f * dt);

    // --- pantografy ---
    for (auto& p : panto) {
        if (!battery) p.cmdUp = false;
        bool wasContact = p.contact;
        if (p.cmdUp) {
            bool canLift = panAir >= 4.0f || (p.travel > 0.f && panAir >= 3.2f);
            if (canLift && p.travel < 1.f) {
                p.travel = std::min(1.f, p.travel + dt / 7.0f);
                panAir -= 0.02f * dt;
            } else if (!canLift && p.travel > 0.f && panAir < 3.2f) {
                p.travel = std::max(0.f, p.travel - dt / 4.f);
            }
        } else if (p.travel > 0.f) {
            p.travel = std::max(0.f, p.travel - dt / 4.5f);
        }
        p.contact = p.cmdUp && p.travel >= 1.f && p.wireAbove;
        if (p.contact && !wasContact) {
            ev(Ev::PantoContact);
            msg(MsgLevel::Ok, "Pantograf w styku z przewodem jezdnym");
        }
    }

    // --- napiecie sieci ---
    float U = 0.f;
    if (pantoContact()) {
        float t = time;
        float U0 = 3250.f + 55.f * std::sin(0.13f * t) + 24.f * std::sin(0.71f * t + 1.f) + 7.f * std::sin(3.7f * t + 0.3f);
        U = U0 - in.lineCurrent * 0.09f;
        U = std::clamp(U, 0.f, 3900.f);
    }
    lineVoltage = U;

    // --- WS ---
    if (wsCloseDelay >= 0.f) {
        wsCloseDelay -= dt;
        if (wsCloseDelay < 0.f) {
            if (cabActive() && lineVoltage > 2200.f && controller == 0) {
                ws = true;
                ev(Ev::WsClose);
                msg(MsgLevel::Ok, "Wyłącznik szybki załączony - 3 kV na obwodach głównych");
            }
            wsCloseDelay = -1.f;
        }
    }
    if (ws) {
        if (!battery) wsOff("WS wyłączony - brak napięcia sterowania", true);
        else if (std::abs(in.lineCurrent) > 1500.f) wsOff("WS WYBITY: zabezpieczenie nadprądowe!", true);
        else {
            if (lineVoltage < 1800.f) underVoltT += dt;
            else underVoltT = 0.f;
            if (underVoltT > 0.15f) wsOff("WS wyłączony: zabezpieczenie podnapięciowe (brak napięcia w sieci)", true);
        }
    }

    // --- przetwornica ---
    bool hv = ws && lineVoltage > 2200.f;
    if (converterCmd && hv) {
        if (!converterOn) {
            if (converterT == 0.f) ev(Ev::ConverterStart);
            converterT += dt;
            if (converterT >= 3.5f) {
                converterOn = true;
                msg(MsgLevel::Ok, "Przetwornica pracuje: 3x400 V AC, ładowanie baterii 110 V");
            }
        }
    } else {
        if (converterOn) {
            ev(Ev::ConverterStop);
            if (converterCmd) msg(MsgLevel::Warn, "Przetwornica zatrzymana - brak wysokiego napięcia");
        }
        converterOn = false;
        converterT = 0.f;
    }

    // --- sprezarka glowna ---
    bool wasRun = compressorRunning;
    if (compressorCmd && converterOn) {
        if (mainRes < 8.5f) compressorRunning = true;
        if (mainRes >= 10.f) compressorRunning = false;
    } else {
        compressorRunning = false;
    }
    if (compressorRunning && !wasRun) ev(Ev::CompressorStart);
    if (!compressorRunning && wasRun) {
        ev(Ev::CompressorStop);
        if (mainRes >= 9.9f) msg(MsgLevel::Ok, "Sprężarka: ciśnienie w ZG 10 bar - wyłączenie przez regulator");
    }
    if (compressorRunning) mainRes += 0.40f * (1.f - mainRes / 12.f) * k * dt;
    mainRes = std::max(0.f, mainRes - 0.0015f * dt);

    // --- przewod glowny PG ---
    if (emergencyVent && spd < 0.5f && alarmT < 0.f && valve != VP_Nagle) {
        emergencyVent = false;
        msg(MsgLevel::Info, "Hamowanie nagłe zakończone - zawór w pozycję jazdy napełni PG");
    }
    float pgBefore = brakePipe;
    if (emergencyVent || (valve == VP_Nagle && cabActive())) {
        brakePipe = std::max(0.f, brakePipe - 3.0f * dt);
    } else if (cabActive()) {
        float target = brakePipe;
        float up = 0.5f, down = 0.35f;
        switch (valve) {
            case VP_Napelnianie: target = 5.4f; up = 1.1f; break;
            case VP_Jazda: target = 5.0f; down = brakePipe > 5.0f ? 0.04f : 0.35f; break;
            case VP_Ham1: target = 4.6f; break;
            case VP_Ham2: target = 4.2f; break;
            case VP_Ham3: target = 3.8f; break;
            case VP_HamPelne: target = 3.5f; break;
            default: break;  // odciecie: bez zmian
        }
        float limit = std::max(0.f, mainRes - 0.15f);
        if (target > brakePipe) target = std::min(target, std::max(brakePipe, limit));
        brakePipe = approach(brakePipe, target, up * k, down, dt);
    }
    brakePipe = std::max(0.f, brakePipe - 0.001f * dt);
    float dPg = brakePipe - pgBefore;
    if (dPg > 0.f) mainRes = std::max(0.f, mainRes - dPg * 0.30f);

    // zbiorniki pomocnicze (ZP) ladowane z PG
    if (brakePipe > auxRes) {
        float d = std::min(brakePipe - auxRes, 0.8f * k * dt);
        auxRes += d;
    }

    // rozdzielacz: hamulec zespolony
    float autoTarget = 0.f;
    if (brakePipe < 4.85f) autoTarget = std::clamp((5.0f - brakePipe) * 2.6f, 0.f, 3.8f);
    if (brakePipe < 2.0f) autoTarget = 3.8f;
    autoTarget = std::min(autoTarget, auxRes * 0.78f);
    cylAuto = approach(cylAuto, autoTarget, 1.4f, 1.0f, dt);

    // wagony: rozdzielacze kazdego wagonu (sygnal PG wedruje wzdluz skladu ~0.15 s na wagon)
    {
        const int nc = std::min(coachCount(), 8);
        // zrodlo: rozdzielacz (PG) albo sterowanie EP z nastawnika (bez hamulca trzymajacego - tylko pojazd trakcyjny)
        const float epCoach = (cabActive() && mainRes > 1.f) ? std::min(in.epCylTarget, std::max(0.f, mainRes - 0.3f)) : 0.f;
        float prev = std::max(cylAuto, epCoach);
        for (int i = 0; i < nc; ++i) {
            coachSeen[i] += (prev - coachSeen[i]) * std::min(1.f, dt / 0.15f);
            prev = coachSeen[i];
            float tgt = std::min(coachSeen[i], auxRes * 0.78f + 0.02f);
            if (emergencyVent || (valve == VP_Nagle && cabActive())) tgt = std::max(tgt, std::min(3.8f, auxRes * 0.78f));
            coachCyl[i] = approach(coachCyl[i], tgt, 0.95f * k, 0.22f * k, dt);
        }
        for (int i = nc; i < 8; ++i) coachCyl[i] = coachSeen[i] = 0.f;
    }
    // CH wypadkowe: max(zespolony, EP z nastawnika, trzymajacy)
    float epT = 0.f;
    if (cabActive() && mainRes > 1.f) epT = std::min(std::max(in.epCylTarget, in.holdCylTarget), std::max(0.f, mainRes - 0.3f));
    float target = std::max(cylAuto, epT);
    float before = brakeCyl;
    brakeCyl = approach(brakeCyl, target, 1.6f, 1.1f, dt);
    if (brakeCyl > before) mainRes = std::max(0.f, mainRes - (brakeCyl - before) * 0.10f);
    bool nowReleasing = brakeCyl < before - 1e-4f && before > 0.8f;
    if (nowReleasing && !releasing_) ev(Ev::AirRelease);
    releasing_ = nowReleasing;
    magneticBrake = battery && spd > 10.f && (emergencyVent || valve == VP_Nagle);

    // --- hamulec postojowy (sprezynowy) ---
    bool springOn = parkingApplied || mainRes < 3.8f;
    parkingAnim = approach(parkingAnim, springOn ? 1.f : 0.f, 0.7f, 0.7f, dt);

    // --- drzwi ---
    if (battery) {
        for (int s = 0; s < 2; ++s) {
            if (doorReleased[s]) doorPos[s] = std::min(1.f, doorPos[s] + dt / 3.0f);
            else doorPos[s] = std::max(0.f, doorPos[s] - dt / 3.0f);
        }
        if (doorsClosing && doorPos[0] <= 0.f && doorPos[1] <= 0.f) {
            doorLockT += dt;
            if (doorLockT > 0.4f) {
                doorsClosing = false;
                ev(Ev::DoorLocked);
                msg(MsgLevel::Ok, "Drzwi zamknięte i zablokowane - pętla bezpieczeństwa drzwi zamknięta");
            }
        }
    }

    // --- czuwak aktywny CA ---
    if (cabActive() && spd > 2.f) caTimer += dt;
    if (!cabActive()) {
        alarmT = -1.f;
        caTimer = 0.f;
    }
    if (caTimer > 60.f && alarmT < 0.f) {
        alarmT = 0.f;
        alarmShp = false;
    }
    if (alarmT >= 0.f) {
        alarmT += dt;
        if (alarmT > 5.f) {
            alarmT = 5.f;
            if (!emergencyVent) emergency(alarmShp ? "Brak reakcji na SHP - hamowanie nagłe!" : "Brak reakcji na czuwak - hamowanie nagłe!");
        }
    }
    if (testT >= 0.f) {
        testT += dt;
        if (testT > 1.4f) testT = -1.f;
    }
}

}  // namespace sim
