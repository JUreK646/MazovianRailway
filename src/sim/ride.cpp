#include "sim/ride.h"
#include "sim/dynamics.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace sim {

namespace {
constexpr float kTau = 6.2831853f;

float smooth01(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}

// tlumiony oscylator wymuszony kinematycznie (podstawa u, predkosc podstawy du)
void osc(float& x, float& v, float u, float du, float w, float zeta, float h) {
    float a = w * w * (u - x) + 2.f * zeta * w * (du - v);
    v += a * h;
    x += v * h;
}

const world::Track* g_tr = nullptr;
std::vector<TrackFeature> g_feat;
}  // namespace

const std::vector<TrackFeature>& trackFeatures(const world::Track& tr) {
    if (g_tr == &tr) return g_feat;
    g_tr = &tr;
    g_feat.clear();
    auto add = [](float s, float up, float lat, float w) { g_feat.push_back({s, up, lat, w}); };
    for (const auto& sg : tr.signals()) add(sg.s, -0.0025f, 0.f, 0.30f);  // styki izolowane obwodow torowych
    const float ls = tr.loopStartS();
    if (ls > 1.f) {
        for (float s = 12.5f; s < 330.f; s += 25.f) add(s, -0.0035f, 0.f, 0.30f);  // tor zajezdni na stykach (szyny 25 m)
        // rozjazd 1:9 w torze odstawczym: iglice (boczne szarpniecie), krzyzownica (podbicie), styk koncowy
        add(200.f, 0.001f, 0.006f, 0.6f);
        add(226.f, 0.0075f, 0.002f, 0.45f);
        add(236.f, -0.003f, 0.f, 0.30f);
        // rozjazd R1 1:12 na wjezdzie na petle
        add(ls - 48.f, 0.001f, 0.007f, 0.7f);
        add(ls - 16.f, 0.0085f, 0.0025f, 0.45f);
        add(ls - 2.f, -0.003f, 0.f, 0.30f);
    }
    std::sort(g_feat.begin(), g_feat.end(), [](const TrackFeature& a, const TrackFeature& b) { return a.s < b.s; });
    return g_feat;
}

namespace {
void featAt(const world::Track& tr, double s, float& up, float& lat) {
    up = lat = 0.f;
    const auto& F = trackFeatures(tr);
    const float x = float(trackWrap(tr, s));
    auto it = std::lower_bound(F.begin(), F.end(), x - 2.f, [](const TrackFeature& f, float v) { return f.s < v; });
    for (; it != F.end() && it->s < x + 2.f; ++it) {
        float d = (x - it->s) / it->width;
        float g = std::exp(-d * d);
        up += it->up * g;
        lat += it->lat * g * (d < 0.f ? -1.f : 1.f) * std::min(1.f, std::abs(d) * 2.f);  // iglica: zmiana kierunku
    }
}
}  // namespace

float trackVertFeat(const world::Track& tr, double s) {
    float up, lat;
    featAt(tr, s, up, lat);
    return up;
}

float trackVert(const world::Track& tr, double s) {
    const float x = float(trackWrap(tr, s));
    float z = 0.0016f * std::sin(kTau * x / 7.3f + 0.4f) + 0.0012f * std::sin(kTau * x / 13.7f + 1.3f) +
              0.0010f * std::sin(kTau * x / 31.0f + 2.1f) + 0.0005f * std::sin(kTau * x / 3.1f + 0.9f);
    return z + trackVertFeat(tr, s);
}

float trackLat(const world::Track& tr, double s) {
    const float x = float(trackWrap(tr, s));
    float up, lat;
    featAt(tr, s, up, lat);
    return 0.0014f * std::sin(kTau * x / 19.3f + 0.7f) + 0.0010f * std::sin(kTau * x / 43.f + 2.2f) +
           0.0006f * std::sin(kTau * x / 8.9f + 1.6f) + lat;
}

float trackCross(const world::Track& tr, double s) {
    const float x = float(trackWrap(tr, s));
    return 0.0009f * std::sin(kTau * x / 11.3f + 0.3f) + 0.0005f * std::sin(kTau * x / 27.1f + 1.9f);
}

void BodyRide::update(float dt, const world::Track& tr, double sFront, double sRear, float halfWB, float speedMs, float seed) {
    if (dt <= 0.f) return;
    const float half = std::max(1.f, float(std::abs(sFront - sRear)) * 0.5f);
    auto axles = [&](float (*f)(const world::Track&, double), double sb) { return 0.5f * (f(tr, sb + halfWB) + f(tr, sb - halfWB)); };
    const float zf = axles(trackVert, sFront), zr = axles(trackVert, sRear);
    const float yf = axles(trackLat, sFront), yr = axles(trackLat, sRear);
    const float kmh = speedMs * 3.6f;
    // wezykowanie wozkow (dlugosc fali kinematycznej ~17 m) - wyrazne powyzej ~70 km/h
    huntPh = std::fmod(huntPh + kTau * speedMs / 17.f * dt, kTau * 64.f);
    const float hs = smooth01((kmh - 70.f) / 90.f);
    const float hunt = (0.0045f * std::sin(huntPh + seed) + 0.0018f * std::sin(huntPh * 0.37f + seed * 2.1f)) * hs;
    const float nuz = 0.5f * (zf + zr);
    const float nup = (zf - zr) / (2.f * half);
    const float nuy = 0.5f * (yf + yr) + hunt;
    const float nur = 0.5f * (trackCross(tr, sFront) + trackCross(tr, sRear)) / 1.5f + nuy * 1.6f;  // kolysanie wymusza przechyl
    if (!init) {
        uz = z = nuz, up = p = nup, uy = y = nuy, ur = r = nur;
        init = true;
    }
    const float duz = (nuz - uz) / dt, dup = (nup - up) / dt, duy = (nuy - uy) / dt, dur = (nur - ur) / dt;
    const int n = std::max(1, int(std::ceil(dt / 0.004f)));
    const float h = dt / float(n);
    for (int i = 0; i < n; ++i) {
        const float a = float(i + 1) / float(n);
        osc(z, zv, uz + (nuz - uz) * a, duz, kTau * 1.15f, 0.22f, h);  // podskok ~1.15 Hz
        osc(p, pv, up + (nup - up) * a, dup, kTau * 1.35f, 0.28f, h);  // galopowanie ~1.35 Hz
        osc(y, yv, uy + (nuy - uy) * a, duy, kTau * 0.75f, 0.16f, h);  // kolysanie boczne ~0.75 Hz
        osc(r, rv, ur + (nur - ur) * a, dur, kTau * 0.85f, 0.18f, h);  // przechyl ~0.85 Hz
    }
    uz = nuz, up = nup, uy = nuy, ur = nur;
    // podbicie od krzyzownic/stykow przechodzi czesciowo bez filtracji (sztywne usprezynowanie I st.)
    const float kf = 0.5f * (trackVertFeat(tr, sFront + halfWB) + trackVertFeat(tr, sFront - halfWB));
    const float kr = 0.5f * (trackVertFeat(tr, sRear + halfWB) + trackVertFeat(tr, sRear - halfWB));
    kick += (0.45f * 0.5f * (kf + kr) - kick) * std::min(1.f, dt * 40.f);
}

glm::mat4 BodyRide::local() const {
    // wzmocnienie x1.6: odczuwalne w kamerze kabiny (realnie ~0.3-0.6 m/s^2 przyspieszen pudla)
    glm::mat4 M = glm::translate(glm::mat4(1.f), glm::vec3(0.f, 1.6f * z + kick, 1.6f * y));
    M = glm::rotate(M, 1.6f * p, glm::vec3(0, 0, 1));
    M = glm::rotate(M, 1.6f * r, glm::vec3(1, 0, 0));
    return M;
}

}  // namespace sim
