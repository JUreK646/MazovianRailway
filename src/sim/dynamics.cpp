#include "sim/dynamics.h"

#include <algorithm>
#include <cmath>

namespace sim {

namespace {
constexpr float g = 9.81f;
float approach(float v, float target, float upRate, float downRate, float dt) {
    if (v < target) return std::min(target, v + upRate * dt);
    return std::max(target, v - downRate * dt);
}
}  // namespace

// Pozycje skladu sa trzymane BEZ zawijania (ciagla droga), zawijane dopiero przy probkowaniu toru:
// dzieki temu po okrazeniu "lasso" tyl pociagu jest na koncu petli, a nie na torze odstawczym.
double trackWrap(const world::Track& tr, double s) {
    if (s < 0.0) return tr.isLoop() && tr.loopStartS() <= 0.f ? double(tr.wrapS(float(s))) : 0.0;
    return double(tr.wrapS(float(s)));
}

float aheadDist(const world::Track& tr, double from, double to, int dir) {
    const double L = tr.length(), a = tr.loopStartS();
    from = trackWrap(tr, from);
    to = trackWrap(tr, to);
    if (dir < 0) return float(from - to);
    if (to >= from) return float(to - from);
    if (from - to < 300.0 || !tr.isLoop() || to < a) return float(to - from);  // tuz za nami / tor odstawczy
    return float((L - from) + (to - a));                                       // przez koniec petli
}

float Dynamics::maxTractiveForce(float vms) const {
    float P = powerLimitKW * 1000.f;
    return std::min(veh().maxTE, P / std::max(vms, 0.5f));
}

void Dynamics::update(float dt, Systems& sys, const world::Track& tr) {
    if (dt <= 0.f) return;
    const float m = massKg();
    const float mEff = m * 1.06f;   // masy wirujace
    const float mAdh = veh().loco ? massLocoKg() : m * 0.52f;   // nacisk osi napednych (ER75: wozki 1 i 5; lokomotywa: wszystkie osie)
    const float vAbs = float(std::abs(v));
    const float vKmh = vAbs * 3.6f;

    // --- tor pod wozkami ---
    float grade = 0.f, curv = 0.f, cant = 0.f;
    for (int i = 0; i < 5; ++i) {
        world::TrackSample ts = tr.sample(float(trackWrap(tr, bogieS(i))));
        grade += ts.grade;
        curv += ts.curvature;
        cant += std::asin(std::clamp(ts.right.y, -0.3f, 0.3f));  // przechylka
    }
    grade *= 0.2f;
    curv *= 0.2f;
    cant *= 0.2f;
    gradeAvg = grade * float(orient);  // wzniesienie w kierunku A
    curveRadius = std::abs(curv) > 1e-6f ? 1.f / std::abs(curv) : 0.f;
    // niezrownowazone przysp. poprzeczne (do przechylu pudla): + na zewnatrz luku
    latAccel = float(v * v) * std::abs(curv) - g * std::sin(std::abs(cant)) * (curv != 0.f ? 1.f : 0.f);

    Fgrade = -m * g * gradeAvg;
    float curveR = 0.f;
    if (curveRadius > 0.f) {
        float R = curveRadius;
        float r = R >= 300.f ? 650.f / (R - 55.f) : 500.f / std::max(R - 30.f, 5.f);  // Rockl [N/kN]
        curveR = r * 0.001f * m * g;
    }
    float davis = (1800.f + 18.f * vKmh + 0.42f * vKmh * vKmh);  // [N]
    davis += float(coachCount()) * (700.f + 8.f * vKmh + 0.06f * vKmh * vKmh);  // wagony: toczenie + opor powietrza wagonu w skladzie
    Fres = (vAbs > 0.01f ? davis : 0.f) + (vAbs > 0.01f ? curveR : 0.f);
    float staticRes = 1800.f + curveR;

    // --- trakcja ---
    const int cabSign = sys.activeCab == Cab::A ? 1 : -1;
    const int tracSign = sys.direction * cabSign;
    const char* block = sys.tractionBlock();
    float tTarget = (sys.controller > 0 && !block) ? float(sys.controller) / kCtrlNotches : 0.f;
    float bTarget = sys.controller < 0 ? float(-sys.controller) / kCtrlNotches : 0.f;
    if (sys.emergencyVent || sys.valve == VP_Nagle) tTarget = 0.f;
    // ograniczenie szarpniecia: ~0.55 m/s^3
    tracDemand = approach(tracDemand, tTarget, 0.35f, block ? 2.0f : 0.8f, dt);
    brkDemand = approach(brkDemand, bTarget, 0.6f, 1.0f, dt);

    // moc trwala/godzinowa: ogrzewanie silnikow
    float vmaxCut = std::clamp((162.f - vKmh) / 4.f, 0.f, 1.f);  // regulator Vmax
    float Favail = maxTractiveForce(vAbs);
    float Ft = tracDemand * Favail * vmaxCut;
    if (tracSign == 0) Ft = 0.f;
    // regulator trakcji: pozycje nastawnika = zadane przyspieszenie (maks. 1,2 m/s^2) z kompensacja oporow i wzniesien
    float aCap = 1.2f * mEff * tracDemand + Fres + std::max(0.f, -Fgrade * float(tracSign)) + 1500.f;
    Ft = std::min(Ft, aCap);
    float mu = adhesionDry + (sys.sanding ? 0.05f : 0.f);
    float Fadh = mu * mAdh * g;
    slipping = false;
    if (Ft > Fadh) {
        slipping = true;
        Ft = Fadh * 0.95f;  // regulator poslizgu
    }

    // --- hamowanie ED + EP ---
    const float mLoco = massLocoKg();
    const float mCtl = veh().loco ? mLoco : m;  // nastawnik (ED + EP) hamuje lokomotywe; wagony tylko zaworem (PG)
    float Fbdem = brkDemand * 1.1f * mCtl;
    float FedMax = 0.f;
    if (sys.edAvailable()) {
        FedMax = std::min(veh().edMaxN, veh().powerMaxKW * 1000.f / std::max(vAbs, 0.5f));
        FedMax *= std::clamp((vKmh - 2.f) / 4.f, 0.f, 1.f);  // zanikanie ED ponizej ~6 km/h
        FedMax = std::min(FedMax, Fadh);
    }
    Fed = std::min(Fbdem, FedMax);
    epCylTarget = Fbdem > Fed ? (Fbdem - Fed) / (1.1f * mCtl) * 3.8f : 0.f;
    bool standing = vKmh < 0.5f;
    holdCylTarget = (standing && (sys.controller <= 0 || Ft < 15000.f) && sys.cabActive()) ? 1.5f : 0.f;

    Fpn = mLoco * 1.1f * std::clamp(sys.brakeCyl / 3.8f, 0.f, 1.2f);
    {
        const float mc = (kCoachMassT + loadFrac * kCoachLoadT) * 1000.f;
        for (int i = 0; i < std::min(coachCount(), 8); ++i) Fpn += mc * 1.1f * std::clamp(sys.coachCyl[i] / 3.8f, 0.f, 1.2f);
    }
    if (sys.magneticBrake) Fpn += m * 0.3f;
    Fpark = sys.parkingAnim * mLoco * 0.35f;  // hamulec sprezynowy tylko w pojezdzie trakcyjnym

    // --- moc elektryczna, prad, temperatura ---
    float Pmech = Ft * vAbs;
    float Pregen = Fed * vAbs;
    powerKW = (Pmech - Pregen) * 0.001f;
    float Paux = sys.converterOn ? (45000.f + (sys.compressorRunning ? 22000.f : 0.f) + (sys.interior ? 30000.f : 0.f)) : 0.f;
    if (sys.ws) Paux += float(coachCount()) * 35000.f;  // zasilanie pociagu 3 kV: klimatyzacja i oswietlenie wagonow
    float Pel = Pmech / 0.88f - Pregen * 0.85f + Paux;
    lineCurrent = sys.ws ? Pel / std::max(sys.lineVoltage, 1500.f) : 0.f;
    if (Pmech > veh().powerContKW * 1000.f) motorHeat += dt * (Pmech - veh().powerContKW * 1000.f) / (600000.f * 90.f);
    else motorHeat -= dt / 240.f;
    motorHeat = std::clamp(motorHeat, 0.f, 1.f);
    powerLimitKW = veh().powerMaxKW - (veh().powerMaxKW - veh().powerContKW) * motorHeat;
    sys.motorTempC = approach(sys.motorTempC, 30.f + 55.f * (Pmech / (veh().powerMaxKW * 1000.f)) + 50.f * motorHeat, 0.6f, 0.3f, dt);

    // --- calkowanie ---
    Ftrac = float(tracSign) * Ft;
    float Fdrive = Ftrac + Fgrade;
    float Fopp = Fed + Fpn + Fpark + Fres;
    float aPrev = accel;
    if (std::abs(v) < 0.02) {
        float holdCap = Fed + Fpn + Fpark + staticRes;
        if (std::abs(Fdrive) <= holdCap) {
            v = 0.0;
            accel = 0.f;
        } else {
            float sgn = Fdrive > 0.f ? 1.f : -1.f;
            accel = (Fdrive - sgn * holdCap) / mEff;
            v += accel * dt;
        }
    } else {
        float sgn = v > 0 ? 1.f : -1.f;
        accel = (Fdrive - sgn * Fopp) / mEff;
        double vn = v + double(accel) * dt;
        if ((vn > 0) != (v > 0)) {
            // przejscie przez zero - sily oporu nie odwracaja ruchu
            if (std::abs(Fdrive) <= Fed + Fpn + Fpark + staticRes) vn = 0.0;
        }
        v = vn;
    }
    jerk = jerk * 0.9f + 0.1f * (accel - aPrev) / dt;
    slipShow = slipping ? 0.6f : std::max(0.f, slipShow - dt);

    double ds = v * dt;
    sA += ds * orient;
    odometer += std::abs(ds);
    travelA += ds;

    // --- konce toru ---
    bufferHit = false;
    if (!tr.isLoop()) {
        double L = tr.length();  // tor otwarty: kozly na obu koncach
        double sB = sA - orient * trainLength();
        double lo = std::min(sA, sB), hi = std::max(sA, sB);
        double shift = 0.0;
        if (lo < 3.0) shift = 3.0 - lo;
        if (hi > L - 3.0) shift = (L - 3.0) - hi;
        if (shift != 0.0) {
            sA += shift;
            if (std::abs(v) * 3.6 > 3.0) {
                bufferHit = true;
                sys.msg(MsgLevel::Alarm, "Najechanie na kozioł oporowy!");
            }
            v = 0.0;
            accel = 0.f;
        }
    }
    if (tr.isLoop() && tr.loopStartS() > 0.f) {
        // lasso: kozioł oporowy w hali (s = 0), petla bez konca - renormalizacja co okrazenie
        double sB = sA - orient * trainLength();
        double lo = std::min(sA, sB);
        if (lo < 3.0) {
            sA += 3.0 - lo;
            if (std::abs(v) * 3.6 > 3.0) {
                bufferHit = true;
                sys.msg(MsgLevel::Alarm, "Najechanie na kozioł oporowy!");
            }
            v = 0.0;
            accel = 0.f;
        }
        double lap = double(tr.length()) - tr.loopStartS();
        if (lo > tr.length() + 200.0) sA -= lap;
    } else if (tr.isLoop()) {
        double lo = std::min(sA, sA - orient * trainLength());
        if (lo > tr.length() + 200.0) sA -= tr.length();
        if (std::max(sA, sA - orient * trainLength()) < -200.0) sA += tr.length();
    }
}

RouteInfo computeRoute(const Dynamics& d, Cab cab, const world::World& w) {
    const world::Track& tr = w.track();
    RouteInfo r;
    const int f = d.forwardS(cab);
    // czolo skladu w kierunku jazdy z danej kabiny (z wagonami za koncem B: kabina B pcha wagony)
    const double headU = cab == Cab::A ? d.sA : d.sA - d.orient * trainLength();  // niezawiniete
    const double head = trackWrap(tr, headU);
    // ograniczenie na dlugosci skladu
    float lim = 1e9f;
    for (float x = 0.f; x <= trainLength() + 0.1f; x += 8.f) lim = std::min(lim, tr.speedLimitKmh(float(trackWrap(tr, headU - f * x))));
    r.limitKmh = lim < 1e8f ? lim : 160.f;
    // nastepne ograniczenie
    float best = 1e9f;
    for (const auto& sl : tr.speedLimits()) {
        float startEdge = f > 0 ? sl.sStart : sl.sEnd;
        float dd = aheadDist(tr, head, startEdge, f);
        if (dd > 1.f && dd < best && std::abs(sl.kmh - tr.speedLimitKmh(float(head))) > 0.5f) {
            best = dd;
            r.nextLimitKmh = sl.kmh;
            r.nextLimitDist = dd;
        }
    }
    // semafor (API swiata: kolejnosc na "lasso")
    const auto& sigs = tr.signals();
    int si = w.nextSignalIndex(float(head), f);
    if (si >= 0 && si < int(sigs.size())) {
        float dd = f > 0 ? w.distanceAlong(float(head), sigs[size_t(si)].s) : aheadDist(tr, head, sigs[size_t(si)].s, f);
        if (dd >= 0.f) {
            r.signal = si;
            r.signalDist = dd;
        }
    }
    // stacja (W4)
    best = 1e9f;
    const auto& st = tr.stations();
    for (size_t i = 0; i < st.size(); ++i) {
        float dd = aheadDist(tr, head, st[i].stopS, f);
        if (dd > -30.f && dd < best) {
            best = dd;
            r.station = int(i);
            r.stationDist = dd;
        }
    }
    if (r.station >= 0) {
        const auto& s = st[size_t(r.station)];
        double tail = trackWrap(tr, headU - f * trainLength());
        auto inside = [&](double x) { return x >= s.sStart - 1.0 && x <= s.sEnd + 1.0; };
        r.atPlatform = inside(head) && inside(tail);
        r.platformSide = s.side * f;
    }
    return r;
}

}  // namespace sim
