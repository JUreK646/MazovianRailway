#pragma once
// ============================================================================
//  ER75 - dynamika wzdluzna: sila pociagowa (200 kN do 47 km/h, potem stala moc 2600/2000 kW),
//  opory Davisa, pochylenie i luki z toru, hamulec ED (nastawnik) + EP/zespolony (CH),
//  ograniczenie szarpniecia, przyczepnosc z piasecznica, ograniczenie Vmax przez regulator.
// ============================================================================
#include "sim/train_systems.h"
#include "sim/vehicle.h"
#include "world/world.h"
#include <cmath>

namespace sim {


double trackWrap(const world::Track& tr, double s);

struct Dynamics {
    double sA = 120.0;     // pozycja sprzegu A na torze [m]
    int orient = +1;       // +1: czolo A zwrocone w strone rosnacego s
    double v = 0.0;        // [m/s], + = w strone kabiny A
    double odometer = 0.0;
    double travelA = 0.0;  // droga ze znakiem (obrot kol)
    float accel = 0.f;     // [m/s^2] ze znakiem jak v
    float jerk = 0.f;

    float tareT = 118.f;
    float loadFrac = 0.15f;
    float adhesionDry = 0.33f;

    // sily [N]
    float Ftrac = 0.f;     // ze znakiem (+ w strone A)
    float Fed = 0.f;       // hamulec ED (modul)
    float Fpn = 0.f;       // hamulec cierny + Mg (modul)
    float Fpark = 0.f;
    float Fres = 0.f;      // opory (modul)
    float Fgrade = 0.f;    // ze znakiem
    float tracDemand = 0.f, brkDemand = 0.f;  // po ograniczeniu szarpniecia [0..1]
    float powerKW = 0.f;   // moc na kolach (+ jazda, - hamowanie ED)
    float lineCurrent = 0.f;
    float powerLimitKW = 2600.f;
    float motorHeat = 0.f;
    bool slipping = false;
    float slipShow = 0.f;
    float epCylTarget = 0.f, holdCylTarget = 0.f;
    float gradeAvg = 0.f;   // promile * 0.001 w kierunku jazdy do A
    float curveRadius = 0.f; // 0 = prosta
    float latAccel = 0.f;   // niezrownowazone przyspieszenie poprzeczne [m/s^2]
    bool bufferHit = false;

    float massLocoKg() const { return (tareT + loadFrac * veh().fullLoadT) * 1000.f; }
    float massKg() const { return massLocoKg() + float(coachCount()) * (kCoachMassT + loadFrac * kCoachLoadT) * 1000.f; }
    float speedKmh() const { return float(std::abs(v) * 3.6); }
    float maxTractiveForce(float vms) const;
    double bogieS(int i) const { return sA - orient * veh().bogieDist[i]; }
    double cabS(Cab c) const { return c == Cab::A ? sA : sA - orient * veh().length; }
    // kierunek osi s przy jezdzie "do przodu" z danej kabiny
    int forwardS(Cab c) const { return c == Cab::A ? orient : -orient; }
    // predkosc ze znakiem wzgledem kabiny (+ do przodu)
    float speedFromCab(Cab c) const { return float(c == Cab::A ? v : -v); }

    void update(float dt, Systems& sys, const world::Track& tr);
};

// Informacje o trasie przed czolem pociagu (dla HUD, poradnika, SHP).
struct RouteInfo {
    float limitKmh = 160.f;        // najostrzejsze ograniczenie na dlugosci skladu
    float nextLimitKmh = -1.f;     // nastepna zmiana ograniczenia
    float nextLimitDist = 0.f;
    int signal = -1;
    float signalDist = 0.f;
    int station = -1;
    float stationDist = 0.f;       // do W4 (stopS) od czola
    bool atPlatform = false;       // pociag w calosci przy peronie
    int platformSide = 0;          // strona peronu wzgledem kabiny: -1 lewa, +1 prawa
};
RouteInfo computeRoute(const Dynamics& d, Cab cab, const world::World& w);
// Odleglosc od a do b w kierunku dir (+1/-1), z uwzglednieniem petli; ujemna = za nami.
float aheadDist(const world::Track& tr, double from, double to, int dir);

}  // namespace sim
