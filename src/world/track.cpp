// ============================================================================
//  SWIAT - geometria toru probnego Siedlce (plan: proste + klotoidy + luki; profil; przechylka),
//  stacje, semafory, ograniczenia predkosci, samoczynna blokada liniowa.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>
#include <numeric>

namespace world::detail {

// ---------------------------------------------------------------- SampledPath
PathSample SampledPath::at(float s) const {
    if (tab.empty()) return {};
    s = std::clamp(s, 0.f, len);
    float f = s / ds;
    size_t i = size_t(f);
    if (i >= tab.size() - 1) return tab.back();
    float t = f - float(i);
    const PathSample& a = tab[i];
    const PathSample& b = tab[i + 1];
    PathSample r;
    r.pos = glm::mix(a.pos, b.pos, t);
    r.t = glm::normalize(glm::mix(a.t, b.t, t));
    r.up = glm::normalize(glm::mix(a.up, b.up, t));
    r.right = glm::normalize(glm::cross(r.t, r.up));
    r.up = glm::normalize(glm::cross(r.right, r.t));
    r.k = lerpf(a.k, b.k, t);
    r.grade = lerpf(a.grade, b.grade, t);
    r.cant = lerpf(a.cant, b.cant, t);
    return r;
}
glm::vec3 SampledPath::dirH(float s) const {
    glm::vec3 t = at(s).t;
    t.y = 0.f;
    return glm::normalize(t);
}
glm::vec3 SampledPath::rightH(float s) const {
    glm::vec3 d = dirH(s);
    return glm::vec3(-d.z, 0.f, d.x);
}

// ---------------------------------------------------------------- Track
TrackSample TestTrack::sample(float s) const {
    PathSample p = path.at(wrapS(s));
    TrackSample t;
    t.pos = p.pos;
    t.tangent = p.t;
    t.up = p.up;
    t.right = p.right;
    t.curvature = p.k;
    t.grade = p.grade;
    return t;
}

float TestTrack::speedLimitKmh(float s) const {
    s = wrapS(s);
    for (const auto& l : lim)
        if (s >= l.sStart && s < l.sEnd) return l.kmh;
    return 160.f;
}

namespace {
struct Raw {
    double x, z, th;
    float k, cant, u;
};

void addStraight(std::vector<Elem>& e, float L) { e.push_back({L, 0.f, 0.f, 0.f, 0.f}); }
// Luk z klotoidami: R [m], kat [deg] (+ w lewo), Lt = dlugosc krzywej przejsciowej, cant [m].
void addCurve(std::vector<Elem>& e, float R, float angDeg, float Lt, float cant) {
    float sg = angDeg >= 0.f ? 1.f : -1.f;
    float k = sg / R;
    float th = std::abs(angDeg) * kPi / 180.f;
    float La = R * th - Lt;
    float c = sg * cant;
    if (Lt > 0.f) e.push_back({Lt, 0.f, k, 0.f, c});
    e.push_back({La, k, k, c, c});
    if (Lt > 0.f) e.push_back({Lt, k, 0.f, c, 0.f});
}

void integrate(const std::vector<Elem>& els, double x0, double z0, double th0, float u0, std::vector<Raw>& out,
               std::vector<float>* starts) {
    double x = x0, z = z0, th = th0;
    float u = u0;
    if (out.empty()) out.push_back({x, z, th, els.empty() ? 0.f : els[0].k0, els.empty() ? 0.f : els[0].c0, u});
    for (const auto& e : els) {
        if (starts) starts->push_back(u);
        int n = std::max(1, int(std::ceil(e.len / 0.25f)));
        double h = double(e.len) / n;
        for (int j = 0; j < n; ++j) {
            double tm = (j + 0.5) / n;
            double km = e.k0 + (e.k1 - e.k0) * tm;
            double thm = th + 0.5 * h * km;
            x += h * std::cos(thm);
            z -= h * std::sin(thm);
            th += h * km;
            u += float(h);
            float te = float(j + 1) / float(n);
            out.push_back({x, z, th, lerpf(e.k0, e.k1, te), lerpf(e.c0, e.c1, te), u});
        }
    }
}

// Indeksy elementow petli (do rozwiazania zamkniecia).
enum { kS1b = 0 };
}  // namespace

void buildTrackLayout(TestTrack& T, const std::function<float(float, float)>& natural) {
    // ---------------- petla (od rozjazdu R1 na prostej poludniowej, kierunek wschod, przeciwnie do zegara)
    std::vector<Elem> loop;
    std::vector<int> mark;  // indeks pierwszego elementu kazdej czesci
    auto M = [&]() { mark.push_back(int(loop.size())); };
    M(); addStraight(loop, 750.f);                    // 0 S1b (stacja Siedlce Zaklad, przejazd 1)
    M(); addCurve(loop, 1200.f, 90.f, 130.f, 0.100f);  // 1 C1 (SE)
    M(); addStraight(loop, 550.f);                    // 2 S2 (Mazowsze Test Wschod)
    M(); addCurve(loop, 1300.f, 90.f, 120.f, 0.095f);  // 3 C2 (NE)
    M(); addStraight(loop, 150.f);                    // 4 S3a
    M(); addCurve(loop, 1400.f, -8.f, 70.f, 0.080f);   // 5 SB1 (luk S, w prawo)
    M(); addStraight(loop, 70.f);                     // 6 SBs (most nad Muchawka)
    M(); addCurve(loop, 1400.f, 8.f, 70.f, 0.080f);    // 7 SB2
    M(); addStraight(loop, 170.f);                    // 8 S3b (przejazd 2) - dlugosc z zamkniecia
    M(); addCurve(loop, 1200.f, 90.f, 130.f, 0.100f);  // 9 C3 (NW, drugi most)
    M(); addStraight(loop, 680.f);                    // 10 S4 (Mazowsze Test Zachod) - z zamkniecia
    M(); addCurve(loop, 1200.f, 90.f, 130.f, 0.100f);  // 11 C4 (SW)
    M(); addStraight(loop, 350.f);                    // 12 S1a
    M();
    int iS3b = mark[8], iS4 = mark[10];
    std::vector<Raw> rl;
    std::vector<float> lstarts;
    for (int it = 0; it < 4; ++it) {
        rl.clear();
        lstarts.clear();
        integrate(loop, 0.0, 0.0, 0.0, 0.f, rl, &lstarts);
        double ex = rl.back().x - rl.front().x, ez = rl.back().z - rl.front().z;
        loop[iS3b].len += float(ex);
        loop[iS4].len -= float(ez);
    }
    float Lloop = rl.back().u;
    LOGI("Tor: petla %.1f m, blad zamkniecia (%.4f, %.4f) m, kat %.5f rad, S3b=%.1f S4=%.1f", Lloop,
         rl.back().x - rl.front().x, rl.back().z - rl.front().z, rl.back().th - kTwoPi, loop[iS3b].len,
         loop[iS4].len);

    // ---------------- tor odstawczy: hala zajezdni -> luk R300 -> rozjazd Rz 60E1-500-1:12 -> R1
    std::vector<Elem> spur;
    const float turnAng = std::atan(1.f / 12.f) * 180.f / kPi;  // 4.764 deg
    const float depotAng = 25.f;
    addStraight(spur, 330.f);
    addCurve(spur, 300.f, -(depotAng - turnAng), 0.f, 0.f);
    addStraight(spur, 25.f);
    addCurve(spur, 500.f, -turnAng, 0.f, 0.f);
    std::vector<Raw> rs;
    integrate(spur, 0.0, 0.0, double(depotAng) * kPi / 180.0, 0.f, rs, nullptr);
    float Ls = rs.back().u;
    double dx = -rs.back().x, dz = -rs.back().z;
    for (auto& r : rs) {
        r.x += dx;
        r.z += dz;
    }
    // laczenie: spur [0, Ls] + petla [Ls, Ls+Lloop]
    std::vector<Raw> raw = rs;
    for (size_t i = 1; i < rl.size(); ++i) {
        Raw r = rl[i];
        r.u += Ls;
        raw.push_back(r);
    }
    for (auto& s : lstarts) s += Ls;
    // centrowanie petli w poczatku ukladu
    double mnx = 1e9, mxx = -1e9, mnz = 1e9, mxz = -1e9;
    for (const auto& r : rl) {
        mnx = std::min(mnx, r.x); mxx = std::max(mxx, r.x);
        mnz = std::min(mnz, r.z); mxz = std::max(mxz, r.z);
    }
    double cx = 0.5 * (mnx + mxx), cz = 0.5 * (mnz + mxz);
    for (auto& r : raw) {
        r.x -= cx;
        r.z -= cz;
    }

    // ---------------- profil podluzny (wg terenu naturalnego, wygladzony, perony i rozjazd poziomo)
    const float hu = 0.25f;
    size_t N = raw.size();
    std::vector<float> y(N);
    for (size_t i = 0; i < N; ++i) y[i] = natural(float(raw[i].x), float(raw[i].z)) + 1.3f;
    size_t i0 = rs.size() - 1;  // indeks T (poczatek petli) w raw
    size_t NL = N - i0 - 1;     // probki petli (bez powtorzonego T na koncu? ostatnia = T)
    auto loopIdx = [&](long j) { long n = long(NL); j %= n; if (j < 0) j += n; return size_t(long(i0) + j); };
    auto boxSmooth = [&](std::vector<float>& v, float window) {
        long w = long(window / hu / 2.f);
        std::vector<float> tmp(NL);
        double acc = 0.0;
        for (long j = -w; j <= w; ++j) acc += v[loopIdx(j)];
        for (long j = 0; j < long(NL); ++j) {
            tmp[size_t(j)] = float(acc / double(2 * w + 1));
            acc += v[loopIdx(j + w + 1)] - v[loopIdx(j - w)];
        }
        for (long j = 0; j < long(NL); ++j) v[loopIdx(j)] = tmp[size_t(j)];
    };
    boxSmooth(y, 1100.f);
    boxSmooth(y, 600.f);
    float yT = y[i0];
    auto uRel = [&](float u) { return u - Ls; };  // u wzgledem T
    // strefy poziome: [a, b] w u wzglednym petli
    struct Flat { float a, b; };
    float s2 = lstarts[size_t(mark[2])] - Ls, s4 = lstarts[size_t(mark[10])] - Ls;
    std::vector<Flat> flats = {{-470.f, 520.f}, {s2 + 60.f, s2 + 500.f}, {s4 + 120.f, s4 + 560.f}};
    for (const auto& f : flats) {
        double acc = 0;
        int cnt = 0;
        for (long j = long(f.a / hu); j <= long(f.b / hu); ++j) { acc += y[loopIdx(j)]; ++cnt; }
        float m = f.a < 0.f ? yT : float(acc / cnt);
        for (long j = long(f.a / hu); j <= long(f.b / hu); ++j) y[loopIdx(j)] = m;
    }
    // zachowaj poziomy rozjazd, wygladz przejscia
    std::vector<float> keep = y;
    boxSmooth(y, 260.f);
    for (const auto& f : flats) {
        for (long j = long((f.a + 90.f) / hu); j <= long((f.b - 90.f) / hu); ++j) y[loopIdx(j)] = keep[loopIdx(j)];
    }
    boxSmooth(y, 120.f);
    // ograniczenie pochylenia 7.5 promila
    float gmax = 0.f;
    for (long j = 0; j < long(NL); ++j) gmax = std::max(gmax, std::abs(y[loopIdx(j + 1)] - y[loopIdx(j)]) / hu);
    yT = y[i0];
    if (gmax > 0.0075f) {
        float sc = 0.0075f / gmax;
        for (long j = 0; j < long(NL); ++j) y[loopIdx(j)] = yT + (y[loopIdx(j)] - yT) * sc;
    }
    y[N - 1] = y[i0];
    for (size_t i = 0; i < i0; ++i) y[i] = y[i0];  // tor odstawczy poziomo
    (void)uRel;

    // ---------------- reparametryzacja po dlugosci luku 3D
    std::vector<double> sc(N, 0.0);
    for (size_t i = 1; i < N; ++i) {
        double ddx = raw[i].x - raw[i - 1].x, ddz = raw[i].z - raw[i - 1].z, ddy = double(y[i] - y[i - 1]);
        sc[i] = sc[i - 1] + std::sqrt(ddx * ddx + ddz * ddz + ddy * ddy);
    }
    auto u2s = [&](float u) {
        float f = u / hu;
        size_t i = std::min(size_t(std::max(0.f, f)), N - 2);
        float t = std::clamp(f - float(i), 0.f, 1.f);
        return float(sc[i] + (sc[i + 1] - sc[i]) * t);
    };
    float L = float(sc.back());
    T.Ls = u2s(Ls);
    T.Lloop = L - T.Ls;
    SampledPath& P = T.path;
    P.ds = 0.5f;
    P.len = L;
    size_t NS = size_t(std::floor(L / P.ds)) + 1;
    P.tab.resize(NS + 1);
    size_t ri = 0;
    for (size_t j = 0; j <= NS; ++j) {
        double s = std::min(double(j) * P.ds, double(L));
        while (ri + 2 < N && sc[ri + 1] < s) ++ri;
        double t = (s - sc[ri]) / std::max(1e-9, sc[ri + 1] - sc[ri]);
        t = std::clamp(t, 0.0, 1.0);
        const Raw& a = raw[ri];
        const Raw& b = raw[ri + 1];
        PathSample& ps = P.tab[j];
        double th = a.th + (b.th - a.th) * t;
        ps.pos = glm::vec3(float(a.x + (b.x - a.x) * t), y[ri] + (y[ri + 1] - y[ri]) * float(t),
                           float(a.z + (b.z - a.z) * t));
        ps.k = lerpf(a.k, b.k, float(t));
        ps.cant = lerpf(a.cant, b.cant, float(t));
        glm::vec3 dh(float(std::cos(th)), 0.f, float(-std::sin(th)));
        ps.grade = 0.f;
        ps.t = dh;
    }
    // pochylenie i ramki
    for (size_t j = 0; j <= NS; ++j) {
        size_t a = j > 2 ? j - 2 : 0, b = std::min(NS, j + 2);
        float dy = P.tab[b].pos.y - P.tab[a].pos.y;
        float dsx = float(b - a) * P.ds;
        PathSample& ps = P.tab[j];
        ps.grade = dsx > 0.f ? dy / dsx : 0.f;
        glm::vec3 t = glm::normalize(glm::vec3(ps.t.x, ps.grade, ps.t.z));
        glm::vec3 r0 = glm::normalize(glm::cross(t, glm::vec3(0, 1, 0)));
        glm::vec3 u0 = glm::cross(r0, t);
        float phi = std::asin(std::clamp(ps.cant / 1.5f, -0.2f, 0.2f));
        glm::vec3 up = glm::normalize(u0 * std::cos(phi) - r0 * std::sin(phi));
        ps.t = t;
        ps.up = up;
        ps.right = glm::normalize(glm::cross(t, up));
    }
    T.loopElemS.clear();
    for (int m : mark) {
        float u = m < int(lstarts.size()) ? lstarts[size_t(m)] : Ls + Lloop;
        T.loopElemS.push_back(u2s(u));
    }
    float gm = 0.f;
    for (size_t j = 1; j <= NS; ++j) gm = std::max(gm, std::abs(P.tab[j].grade));
    LOGI("Tor: dlugosc %.1f m (odstawczy %.1f + petla %.1f), max pochylenie %.2f promila, wys. %.1f..", L, T.Ls,
         T.Lloop, gm * 1000.f, yT);

    // ---------------- stacje
    const auto& E = T.loopElemS;
    float sLs = T.Ls;
    T.st.clear();
    {
        Station a;
        a.name = "Siedlce Zakład";
        a.sStart = sLs + 150.f;
        a.sEnd = a.sStart + 200.f;
        a.side = 1;
        a.stopS = a.sEnd - 12.f;
        T.st.push_back(a);
        Station b;
        b.name = "Mazowsze Test Wschód";
        b.sStart = E[2] + 175.f;
        b.sEnd = b.sStart + 200.f;
        b.side = 1;
        b.stopS = b.sEnd - 12.f;
        T.st.push_back(b);
        Station c;
        c.name = "Mazowsze Test Zachód";
        c.sStart = E[10] + 240.f;
        c.sEnd = c.sStart + 200.f;
        c.side = -1;
        c.stopS = c.sEnd - 12.f;
        T.st.push_back(c);
    }
    // ---------------- obiekty
    T.sBridge0 = 0.5f * (E[6] + E[7]) - 18.f;
    T.sBridge1 = T.sBridge0 + 36.f;
    T.sBridgeB0 = E[9] + 760.f;
    T.sBridgeB1 = T.sBridgeB0 + 30.f;
    T.sCrossing1 = sLs + 620.f;
    T.sCrossing2 = 0.5f * (E[8] + E[9]);
    T.sHallEnd = 130.f;
    T.sTrainStart = 215.f;

    // ---------------- semafory
    T.sig.clear();
    auto addSig = [&](const std::string& plate, const std::string& station, float s, int type) {
        Signal g;
        g.plate = plate;
        g.station = station;
        g.s = s;
        g.side = 1;
        g.type = type;
        g.aspect = 1;
        g.name = station.empty() ? ("SBL " + plate) : (station + " " + plate);
        T.sig.push_back(g);
    };
    addSig("M", "Siedlce Zakład", 305.f, kSigDepot);
    addSig("F", "Siedlce Zakład", T.st[0].sEnd + 35.f, kSigExit);
    addSig("A", "Mazowsze Test Wschód", T.st[1].sStart - 450.f, kSigEntry);
    addSig("F", "Mazowsze Test Wschód", T.st[1].sEnd + 35.f, kSigExit);
    addSig("A", "Mazowsze Test Zachód", T.st[2].sStart - 450.f, kSigEntry);
    addSig("F", "Mazowsze Test Zachód", T.st[2].sEnd + 35.f, kSigExit);
    addSig("A", "Siedlce Zakład", L - 420.f, kSigEntry);
    // SBL w lukach > 2.4 km (petla, cyklicznie)
    {
        std::vector<Signal> loopSig(T.sig.begin() + 1, T.sig.end());
        std::vector<Signal> add;
        for (size_t i = 0; i < loopSig.size(); ++i) {
            float a = loopSig[i].s;
            float b = loopSig[(i + 1) % loopSig.size()].s;
            float gap = b > a ? b - a : (L - a) + (b - sLs);
            int n = int(std::ceil(gap / 2050.f)) - 1;
            for (int k = 1; k <= n; ++k) {
                float s = a + gap * float(k) / float(n + 1);
                if (s > L) s = sLs + (s - L);
                // unikaj mostow i przejazdow
                for (float avoid : {T.sBridge0, T.sBridge1, T.sBridgeB0, T.sBridgeB1, T.sCrossing1, T.sCrossing2})
                    if (std::abs(s - avoid) < 40.f) s = avoid - 45.f;
                int km = int(std::lround(s / 100.f));
                if (km % 2 == 0) km += 1;
                Signal g;
                g.plate = std::to_string(km);
                g.s = s;
                g.side = 1;
                g.type = kSigBlock;
                g.aspect = 1;
                g.name = "SBL " + g.plate;
                add.push_back(g);
            }
        }
        T.sig.insert(T.sig.end(), add.begin(), add.end());
        std::sort(T.sig.begin(), T.sig.end(), [](const Signal& a, const Signal& b) { return a.s < b.s; });
    }

    // ---------------- ograniczenia predkosci
    T.lim.clear();
    auto zone = [&](float a, float b, float v) { T.lim.push_back({a, b, v}); };
    zone(0.f, sLs - 75.f, 40.f);
    zone(sLs - 75.f, sLs, 60.f);
    zone(sLs, T.st[0].sEnd + 60.f, 100.f);
    // luki
    struct Z { float a, b, v; };
    std::vector<Z> zs = {
        {E[1] - 30.f, E[2] + 30.f, 120.f},
        {E[3] - 30.f, E[4] + 30.f, 140.f},
        {E[5] - 40.f, E[8] + 40.f, 100.f},
        {E[9] - 30.f, E[10] + 30.f, 120.f},
        {E[11] - 30.f, E[12] + 30.f, 140.f},
    };
    float cur = T.st[0].sEnd + 60.f;
    for (const auto& z : zs) {
        if (z.a > cur) zone(cur, z.a, 160.f);
        zone(z.a, z.b, z.v);
        cur = z.b;
    }
    if (cur < L) zone(cur, L + 1.f, 160.f);
    // krotkie odcinki 160 km/h miedzy lukami nie maja sensu (pociag nie zdazy przyspieszyc) - wyrownaj
    for (size_t i = 1; i < T.lim.size(); ++i) {
        SpeedLimit& z = T.lim[i];
        if (z.kmh >= 160.f && z.sEnd - z.sStart < 450.f) {
            float a = T.lim[i - 1].kmh, b = i + 1 < T.lim.size() ? T.lim[i + 1].kmh : 100.f;
            z.kmh = std::max(std::max(a, b), 100.f);
            if (z.kmh > 140.f) z.kmh = 140.f;
        }
    }
    for (size_t i = 1; i < T.lim.size();) {
        if (T.lim[i].kmh == T.lim[i - 1].kmh && i - 1 >= 2) {
            T.lim[i - 1].sEnd = T.lim[i].sEnd;
            T.lim.erase(T.lim.begin() + long(i));
        } else ++i;
    }
    LOGI("Tor: %zu stacje, %zu semaforow, %zu stref predkosci", T.st.size(), T.sig.size(), T.lim.size());
    {
        std::string e;
        for (float v : T.loopElemS) e += std::to_string(int(v)) + " ";
        LOGI("Tor: elementy petli s = %s", e.c_str());
        for (const auto& s : T.st) LOGI("Tor: stacja %s %.0f..%.0f stop %.0f strona %d", s.name.c_str(), s.sStart, s.sEnd, s.stopS, s.side);
        for (const auto& g : T.sig) LOGI("Tor: semafor %-28s s=%.0f typ %d", g.name.c_str(), g.s, g.type);
        for (const auto& l : T.lim) LOGI("Tor: ograniczenie %.0f..%.0f %3.0f km/h", l.sStart, l.sEnd, l.kmh);
        LOGI("Tor: mosty %.0f-%.0f, %.0f-%.0f; przejazdy %.0f, %.0f", T.sBridge0, T.sBridge1, T.sBridgeB0, T.sBridgeB1, T.sCrossing1, T.sCrossing2);
    }
}

// ---------------------------------------------------------------- tory wizualne (zajezdnia)
void buildExtraPaths(const TestTrack& T, std::vector<SampledPath>& out) {
    out.clear();
    // Tor 2 w hali: rownolegle 5.5 m po lewej, rozjazd 1:9 R300 w torze odstawczym ~s=200..285.
    const SampledPath& P = T.path;
    glm::vec3 p0 = P.at(0.f).pos;
    glm::vec3 d = P.dirH(0.f);
    glm::vec3 lft(d.z, 0.f, -d.x);
    std::vector<Elem> e;
    const float a = std::atan(1.f / 9.f) * 180.f / kPi;
    // odsuniecie 5.5 m = 2R(1-cos a) + Ls*sin a
    float ar = a * kPi / 180.f;
    float Lst = (5.5f - 2.f * 300.f * (1.f - std::cos(ar))) / std::sin(ar);
    addStraight(e, 200.f);
    addCurve(e, 300.f, -a, 0.f, 0.f);
    addStraight(e, Lst);
    addCurve(e, 300.f, a, 0.f, 0.f);
    addStraight(e, 6.f);
    std::vector<Raw> r;
    double th0 = std::atan2(-double(d.z), double(d.x));
    glm::vec3 st = p0 + lft * 5.5f;
    integrate(e, st.x, st.z, th0, 0.f, r, nullptr);
    SampledPath sp;
    sp.ds = 0.5f;
    sp.len = r.back().u;
    size_t n = size_t(sp.len / sp.ds) + 1;
    sp.tab.resize(n + 1);
    size_t ri = 0;
    for (size_t j = 0; j <= n; ++j) {
        float s = std::min(float(j) * sp.ds, sp.len);
        while (ri + 2 < r.size() && r[ri + 1].u < s) ++ri;
        float t = std::clamp((s - r[ri].u) / std::max(1e-6f, r[ri + 1].u - r[ri].u), 0.f, 1.f);
        PathSample& ps = sp.tab[j];
        double th = r[ri].th + (r[ri + 1].th - r[ri].th) * t;
        ps.pos = glm::vec3(float(r[ri].x + (r[ri + 1].x - r[ri].x) * t), p0.y,
                           float(r[ri].z + (r[ri + 1].z - r[ri].z) * t));
        ps.t = glm::vec3(float(std::cos(th)), 0.f, float(-std::sin(th)));
        ps.up = glm::vec3(0, 1, 0);
        ps.right = glm::normalize(glm::cross(ps.t, ps.up));
        ps.k = lerpf(r[ri].k, r[ri + 1].k, t);
    }
    out.push_back(sp);
}

// ---------------------------------------------------------------- samoczynna blokada liniowa
void updateSignals(WorldData& W, float dt) {
    TestTrack& T = W.track;
    auto& sig = T.sig;
    if (sig.empty()) return;
    const float L = T.length();
    if (W.dwell.size() != T.st.size()) W.dwell.assign(T.st.size(), 0.f);
    // punkty pociagu
    std::vector<float> pts;
    if (W.trainSet) {
        float a = W.trainRear, b = W.trainFront;
        if (a > b) std::swap(a, b);
        float len = std::min(b - a, 400.f);
        for (float x = 0.f; x <= len + 0.01f; x += 4.f) pts.push_back(T.wrapS(a + x));
        pts.push_back(T.wrapS(b));
    }
    // bloki: semafor i -> nastepny (petla cyklicznie; M -> pierwszy semafor petli)
    int nS = int(sig.size());
    std::vector<int> nextIdx(size_t(nS), -1);
    std::vector<int> loopIds;
    for (int i = 0; i < nS; ++i)
        if (sig[size_t(i)].s >= T.Ls) loopIds.push_back(i);
    for (size_t k = 0; k < loopIds.size(); ++k) nextIdx[size_t(loopIds[k])] = loopIds[(k + 1) % loopIds.size()];
    for (int i = 0; i < nS; ++i)
        if (sig[size_t(i)].s < T.Ls) nextIdx[size_t(i)] = loopIds.empty() ? -1 : loopIds.front();
    auto inBlock = [&](int i, float s) {
        int j = nextIdx[size_t(i)];
        if (j < 0) return false;
        float a = sig[size_t(i)].s, b = sig[size_t(j)].s;
        if (a < T.Ls) {  // z toru odstawczego: [a, Ls) + [Ls, b)
            return (s >= a && s < T.Ls) || (s >= T.Ls && s < b);
        }
        if (b > a) return s >= a && s < b;
        return (s >= a && s <= L) || (s >= T.Ls && s < b);
    };
    std::vector<bool> occ(size_t(nS), false);
    for (int i = 0; i < nS; ++i)
        for (float p : pts)
            if (inBlock(i, p)) { occ[size_t(i)] = true; break; }
    // postoj na stacjach
    float front = W.trainSet ? T.wrapS(W.trainFront) : -1.f;
    std::vector<bool> hold(size_t(nS), false);
    for (size_t k = 0; k < T.st.size(); ++k) {
        const Station& st = T.st[k];
        int ex = -1;
        for (int i = 0; i < nS; ++i)
            if (sig[size_t(i)].type == kSigExit && sig[size_t(i)].station == st.name) ex = i;
        if (ex < 0) continue;
        bool atPlatform = front >= st.sStart && front <= sig[size_t(ex)].s;
        if (atPlatform && std::abs(W.trainSpeed) < 0.2f) W.dwell[k] += dt;
        if (!atPlatform && front > sig[size_t(ex)].s + 5.f) W.dwell[k] = 0.f;
        if (W.stopAtStations && atPlatform && W.dwell[k] < 20.f) hold[size_t(ex)] = true;
    }
    // aspekty (kilka iteracji - zaleznosc od nastepnego)
    std::vector<int> asp(size_t(nS), 1);
    for (int it = 0; it < 4; ++it) {
        for (int i = nS - 1; i >= 0; --i) {
            const Signal& g = sig[size_t(i)];
            int a;
            int j = nextIdx[size_t(i)];
            bool nextStop = j >= 0 && (asp[size_t(j)] == 0 || asp[size_t(j)] == 5);
            if (occ[size_t(i)] || hold[size_t(i)]) a = 0;
            else if (g.type == kSigDepot) {
                // przebieg z zajezdni ustawiony tylko, gdy pociag stoi przed semaforem M
                bool before = W.trainSet ? (front <= g.s + 1.f && front < T.Ls) : true;
                a = before ? (nextStop ? 4 : 3) : 0;
            } else a = nextStop ? 2 : 1;
            asp[size_t(i)] = a;
        }
    }
    for (int i = 0; i < nS; ++i) sig[size_t(i)].aspect = asp[size_t(i)];
}

}  // namespace world::detail
