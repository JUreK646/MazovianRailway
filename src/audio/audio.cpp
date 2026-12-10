// ============================================================================
//  ER75 - silnik dzwieku (H3). Watek audio miksuje 16 zrodel 3D (linie opozniajace = doppler i czas
//  przelotu dzwieku), magistrale kabiny i poglos. Kazda warstwa: probka z assets/audio/samples albo synteza.
//  Zero alokacji w wywolaniu zwrotnym; stan z gry przez mutex (try_lock), zdarzenia przez kolejke SPSC.
// ============================================================================
#include "audio/audio.h"
#include "audio/audio_internal.h"
#include "core/log.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_PULSEAUDIO
#define MA_ENABLE_ALSA
#define MA_ENABLE_WASAPI
#define MINIAUDIO_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include <miniaudio.h>
#pragma GCC diagnostic pop

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace audio {
using namespace detail;

namespace {
constexpr float kSR = 48000.f;
constexpr float kTau = 6.2831853f;
constexpr int kBlk = 64;          // blok sterowania [probki]
constexpr int kDL = 32768;        // linia opozniajaca (~0.68 s = 234 m)
constexpr int kVoices = 48;
constexpr int kMaxJoints = 1024;
constexpr int kLines = 16;        // linie widma falownika na wozek

// ----------------------------------------------------------------- narzedzia DSP
float g_sin[4097];
inline float sinT(float ph) {
    float x = ph * 4096.f;
    int i = int(x);
    float f = x - float(i);
    return g_sin[i] + (g_sin[i + 1] - g_sin[i]) * f;
}
struct Osc {
    float ph = 0.f;
    float tick(float f) {
        ph += f * (1.f / kSR);
        ph -= std::floor(ph);
        return sinT(ph);
    }
};
struct Bq {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set(int type, float f, float q) {  // 0 lp, 1 hp, 2 bp
        f = std::clamp(f, 10.f, kSR * 0.45f);
        float w = kTau * f / kSR, cw = std::cos(w), al = std::sin(w) / (2.f * q), a0 = 1.f + al;
        if (type == 0) b0 = (1 - cw) * 0.5f, b1 = 1 - cw, b2 = b0;
        else if (type == 1) b0 = (1 + cw) * 0.5f, b1 = -(1 + cw), b2 = b0;
        else b0 = al, b1 = 0.f, b2 = -al;
        b0 /= a0, b1 /= a0, b2 /= a0;
        a1 = -2.f * cw / a0;
        a2 = (1.f - al) / a0;
    }
};
inline float opA(float f) { return 1.f - std::exp(-kTau * f / kSR); }
struct Op {
    float y = 0.f;
    float run(float x, float a) { return y += a * (x - y); }
};
struct Rng {
    uint32_t s = 0x9E3779B9u;
    float w() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(int32_t(s)) * (1.f / 2147483648.f);
    }
};
inline float smooth01(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}
inline float bell(float v, float lo, float mid, float hi) {
    if (v <= lo || v >= hi) return 0.f;
    return v < mid ? smooth01((v - lo) / (mid - lo)) : smooth01((hi - v) / (hi - mid));
}

// ----------------------------------------------------------------- probki
struct Sample {
    std::string name;
    std::vector<float> d;
    double len() const { return double(d.size()); }
    float at(double p) const {  // bez zawijania (jednorazowe)
        size_t i = size_t(p);
        if (i + 1 >= d.size()) return i < d.size() ? d[i] : 0.f;
        float f = float(p - double(i));
        return d[i] + (d[i + 1] - d[i]) * f;
    }
    float loopAt(double p) const {  // p w [0, len)
        size_t n = d.size(), i = size_t(p);
        if (i >= n) i = n - 1;
        size_t j = i + 1 == n ? 0 : i + 1;
        float f = float(p - double(i));
        return d[i] + (d[j] - d[i]) * f;
    }
};
std::vector<Sample> g_samples;  // tylko przy starcie

const Sample* findSample(const char* name) {
    for (const auto& s : g_samples)
        if (s.name == name) return &s;
    return nullptr;
}

bool decodeFile(const std::string& path, std::vector<float>& out) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, 48000);
    ma_decoder dec;
    if (ma_decoder_init_file(path.c_str(), &cfg, &dec) != MA_SUCCESS) return false;
    float buf[4096];
    for (;;) {
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&dec, buf, 4096, &got);
        if (got == 0) break;
        out.insert(out.end(), buf, buf + got);
    }
    ma_decoder_uninit(&dec);
    return !out.empty();
}

void loadSamples(const std::string& assetsDir) {
    g_samples.clear();
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = fs::path(assetsDir) / "audio" / "samples";
    if (!fs::is_directory(dir, ec)) {
        LOGW("Audio: brak katalogu %s - sama synteza", dir.string().c_str());
        return;
    }
    std::vector<std::pair<fs::path, std::string>> files;  // plik, prefiks nazwy ("" lub "x4e/")
    auto scan = [&](const fs::path& d, const std::string& prefix) {
        for (const auto& e : fs::directory_iterator(d, ec)) {
            std::string ext = e.path().extension().string();
            for (auto& ch : ext) ch = char(std::tolower(ch));
            if (ext == ".wav" || ext == ".ogg" || ext == ".flac" || ext == ".mp3") files.push_back({e.path(), prefix});
        }
    };
    scan(dir, "");
    if (fs::is_directory(dir / "x4e", ec)) scan(dir / "x4e", "x4e/");  // Vectron (osobny zestaw)
    std::sort(files.begin(), files.end());
    size_t bytes = 0;
    for (const auto& [p, prefix] : files) {
        Sample s;
        s.name = prefix + p.stem().string();
        if (findSample(s.name.c_str())) continue;  // ta sama nazwa w innym formacie
        if (!decodeFile(p.string(), s.d)) {
            LOGW("Audio: nie mozna wczytac %s", p.string().c_str());
            continue;
        }
        bytes += s.d.size() * 4;
        g_samples.push_back(std::move(s));
    }
    LOGI("Audio: %zu probek (%.1f MB) z %s", g_samples.size(), double(bytes) / 1e6, dir.string().c_str());
}

// zestaw probek kluczowanych predkoscia: prefiks_<v>[kmh]
struct SpeedSet {
    int n = 0;
    float v[8]{};
    const Sample* s[8]{};
    double pos[8][2]{};
    void build(const char* prefix) {
        n = 0;
        size_t pl = std::strlen(prefix);
        for (const auto& smp : g_samples) {
            if (smp.name.compare(0, pl, prefix) != 0 || n >= 8) continue;
            float kmh = float(std::atof(smp.name.c_str() + pl));
            if (kmh <= 0.f) continue;
            v[n] = kmh, s[n] = &smp;
            pos[n][0] = 0.0, pos[n][1] = smp.len() * 0.5;
            ++n;
        }
        for (int i = 0; i < n; ++i)  // sortowanie po predkosci
            for (int j = i + 1; j < n; ++j)
                if (v[j] < v[i]) std::swap(v[i], v[j]), std::swap(s[i], s[j]);
    }
    // miks dwoch sasiednich warstw; zwraca 0, gdy brak probek
    void mix(float kmh, float gain, float& L, float& R) {
        if (n == 0 || gain <= 0.f) return;
        int a = 0;
        while (a + 1 < n && v[a + 1] <= kmh) ++a;
        int b = std::min(a + 1, n - 1);
        float w = (a == b || kmh <= v[a]) ? 0.f : std::clamp((kmh - v[a]) / (v[b] - v[a]), 0.f, 1.f);
        float wa = std::cos(w * 1.5708f), wb = std::sin(w * 1.5708f);
        float lowGain = kmh < v[0] ? std::pow(std::max(kmh, 0.f) / v[0], 1.5f) : 1.f;
        float hiGain = kmh > v[n - 1] ? std::pow(kmh / v[n - 1], 1.5f) : 1.f;
        for (int k = 0; k < 2; ++k) {
            int i = k == 0 ? a : b;
            float wk = k == 0 ? wa : wb;
            if (wk < 1e-3f || (k == 1 && a == b)) continue;
            float rate = std::clamp(std::pow(std::max(kmh, 1.f) / v[i], 0.35f), 0.8f, 1.2f);
            for (int c = 0; c < 2; ++c) {
                double& p = pos[i][c];
                float x = s[i]->loopAt(p) * wk * gain * lowGain * hiGain;
                (c == 0 ? L : R) += x;
                p += rate;
                if (p >= s[i]->len()) p -= s[i]->len();
            }
        }
    }
};

// petla z obwiednia (sprezarka, klimatyzacja...)
struct LoopPlayer {
    const Sample* s = nullptr;
    double pos = 0.0;
    float next(float rate) {
        if (!s) return 0.f;
        float x = s->loopAt(pos);
        pos += rate;
        if (pos >= s->len()) pos -= s->len();
        return x;
    }
};

// ----------------------------------------------------------------- glosy jednorazowe
struct Voice {
    Shot shot = Shot::Click;
    uint8_t em = E_Int;
    bool on = false, intLP = false;
    float gain = 1.f, rate = 1.f, delay = 0.f, t = 0.f, intCopy = 0.f, f1 = 0.f, f2 = 0.f;
    double pos = 0.0;
    Rng rng;
};

const char* kShotName[size_t(Shot::Count)] = {
    "click", "relay", "contactor", "notch", "valve", "panto_up", "panto_contact", "panto_down", "ws_close", "ws_trip",
    "converter_start", "door_chime", "door_warning", "door_locked", "air_release_short", "air_release_long",
    "emergency", "beep", "joint_hit", "parking_release", "parking_apply", "mg_brake",
    "btn_push", "btn_push2", "key_turn", "battery_switch", "toggle_switch", "rotary_switch", "btn_ack",
    "step_gravel", "step_concrete"};

struct Spatial {
    float dl[kDL];
    uint32_t w = 0;
    float del = 0.f, delT = 0.f, gL = 0.f, gR = 0.f, gLT = 0.f, gRT = 0.f, lpA = 1.f;
    Op lp;
};

struct Reverb {
    float comb[4][2400]{};
    int cl[4] = {1687, 1601, 2053, 2251}, ci[4]{};
    float cf[4]{};
    float ap[4][400]{};
    int al[4] = {347, 113, 367, 131}, ai[4]{};
    void run(float x, float& L, float& R) {
        float s = 0.f;
        for (int k = 0; k < 4; ++k) {
            float y = comb[k][ci[k]];
            cf[k] += 0.35f * (y - cf[k]);
            comb[k][ci[k]] = x + cf[k] * 0.8f;
            if (++ci[k] >= cl[k]) ci[k] = 0;
            s += y;
        }
        s *= 0.25f;
        float o[2];
        for (int c = 0; c < 2; ++c) {
            float v = s;
            for (int k = c * 2; k < c * 2 + 2; ++k) {
                float b = ap[k][ai[k]];
                float y = -0.7f * v + b;
                ap[k][ai[k]] = v + 0.7f * y;
                if (++ai[k] >= al[k]) ai[k] = 0;
                v = y;
            }
            o[c] = v;
        }
        L += o[0], R += o[1];
    }
};

// ----------------------------------------------------------------- silnik
struct Engine {
    State st, pend;
    std::mutex mtx;
    bool fresh = false;
    float pendDt = 0.f;
    // zdarzenia (SPSC)
    Event q[256];
    std::atomic<uint32_t> qHead{0}, qTail{0};
    float joints[kMaxJoints]{};
    std::atomic<int> nJoints{0};

    Spatial sp[kEmit];
    Voice vox[kVoices];
    Reverb rev;
    Rng rng;
    const Sample* shotSmp[size_t(Shot::Count)]{};
    SpeedSet rollInt, rollExt, traction;
    LoopPlayer hvac[4], comp, conv, cabFan, flange[5], hornA[2], hornL[2];
    const Sample *hornHiA = nullptr, *hornHiL = nullptr, *hornLoA = nullptr, *hornLoL = nullptr, *hornHiR = nullptr;
    bool hornRel = false;      // trwa wybrzmienie (koniec syreny)
    double hornRelPos = 0.0;
    float hornRelX = 0.f;      // postep przejscia petla -> koniec
    // wygladzone parametry
    float speed = 0.f, trac = 0.f, ed = 0.f, cabMix = 1.f, master = 0.f, fx = 1.f, env = 1.f, hall = 0.f, plat = 0.f;
    float convEnv = 0.f, compEnv = 0.f, compPitch = 0.f, auxEnv = 0.f, hvacEnv = 0.f, doorEnv = 0.f, sandEnv = 0.f,
          cabFanEnv = 0.f, battEnv = 0.f;
    float brakeCyl = 0.f, dCH = 0.f, dPG = 0.f, curv = 0.f, hornEnv = 0.f;
    bool hornOn = false, hornLoop[2]{};
    double hornPos[2]{};
    float prevCH = 0.f, prevPG = 0.f;
    float tSince = 0.f;
    float axPrev[18]{};   // 9 slotow wozkow (5 pojazdu + 4 wagonow) x 2 osie
    int axLast[18];
    float axLastT[18]{};
    // falownik / silniki: [0] wozek 1, [1] wozek 5
    Osc lineOsc[2][kLines], gearOsc[2][4], motOsc[2][3];
    float lineF[2][kLines]{}, lineA[2][kLines]{}, lineAT[2][kLines]{};
    float gearF[2][4]{}, gearA[2][4]{}, gearAT[2][4]{}, motF[2][3]{}, motA[2][3]{}, motAT[2][3]{};
    int mode[2]{};
    float pwmEnv[2]{}, wander[2]{};
    // filtry
    Bq rollBpC[4], rollLpC[4], rollHpC[4];  // toczenie wozkow wagonow
    LoopPlayer hvacC[4];                     // klimatyzacja wagonow
    SpeedSet coachRoll;                      // nagrania przejazdow wagonow PKP IC (coach_roll_<km/h>)
    LoopPlayer coachBrk[4], coachSq[4];      // hamowanie tarczowe wagonow, piszczenie przy zatrzymaniu
    LoopPlayer flangeC[4];                   // piszczenie obrzezy kol wagonow w lukach
    float coachBrkEnv = 0.f, coachSqEnv = 0.f;
    float hvacEnvC = 0.f;
    Bq rollBp[5], rollLp[5], rollHp[5], windLp, windBp, intRollLp, hissBp, brkBp[5], fanLp, convFan, compBp;
    // lokomotywa: wentylatory silnikow trakcyjnych / chlodzenia (szum + ton lopatek)
    float blowEnv = 0.f, blowLvl = 0.f;
    Bq blowLp[2], blowBp[2];
    Osc blowOsc[2];
    Op cabLpL1, cabLpL2, cabLpR1, cabLpR2, intLpBus, tracIntLp, hornIntLp;
    Osc misc[24], hornOsc[10], beepOsc;
    double sclk = 0.0;
    float flangeGate[5]{}, sqWob = 0.f;
    float time = 0.f;
    // wyjscie offline
    bool offline = false;
    std::string offPath;
    std::vector<int16_t> rec;
    double offAcc = 0.0;
    float peak = 0.f;
    bool bad = false;

    // Zestaw probek pojazdu: Vectron bierze x4e/<nazwa>, a gdy jej brak - probke ER75.
    int setVeh = -1;
    bool hornNative = false;
    struct HornTone {
        const Sample *A = nullptr, *L = nullptr, *R = nullptr;  // poczatek / srodek (petla) / koniec
        float rate = 1.f;
        bool on = false, loop = false, rel = false;
        double pos = 0.0, relPos = 0.0;
        float env = 0.f, relX = 0.f;
    };
    HornTone tone[2];  // 0 = ton wysoki, 1 = ton niski
    const Sample* blowS = nullptr;
    LoopPlayer blowPl[2];
    void selectSet(int veh) {
        auto pick = [&](const char* n) -> const Sample* {
            if (veh == 1)
                if (const Sample* p = findSample((std::string("x4e/") + n).c_str())) return p;
            return findSample(n);
        };
        for (size_t i = 0; i < size_t(Shot::Count); ++i) shotSmp[i] = pick(kShotName[i]);
        for (size_t i = size_t(Shot::BtnPush); i < size_t(Shot::StepGravel); ++i)  // brak probki przycisku -> zwykly klik
            if (!shotSmp[i]) shotSmp[i] = shotSmp[size_t(Shot::Click)];
        for (auto& vo : vox) vo.on = false;
        comp.s = pick("compressor_loop"), comp.pos = 0.0;
        conv.s = pick("converter_loop"), conv.pos = 0.0;
        cabFan.s = pick("cab_fan_loop"), cabFan.pos = 0.0;
        hornHiA = pick("horn_hi_attack"), hornHiL = pick("horn_hi_loop"), hornHiR = pick("horn_hi_release");
        hornLoA = pick("horn_lo_attack"), hornLoL = pick("horn_lo_loop");
        hornPos[0] = hornPos[1] = 0.0, hornLoop[0] = hornLoop[1] = false, hornRel = false;
        hornNative = veh == 1 && findSample("x4e/horn_hi_loop");
        tone[0] = HornTone{}, tone[1] = HornTone{};
        tone[0].A = hornHiA, tone[0].L = hornHiL, tone[0].R = hornHiR;
        tone[1].A = pick("horn_lo_attack"), tone[1].L = pick("horn_lo_loop"), tone[1].R = pick("horn_lo_release");
        if (!tone[1].A || !tone[1].L) {  // brak nagrania tonu niskiego: ten sam dzwiek o tercje nizej
            tone[1].A = tone[0].A, tone[1].L = tone[0].L, tone[1].R = tone[0].R;
            tone[1].rate = 0.794f;
        }
        if (!tone[1].R) tone[1].R = tone[0].R;
        blowS = veh == 1 ? findSample("x4e/blower_loop") : nullptr;
        for (int k = 0; k < 2; ++k) blowPl[k].s = blowS, blowPl[k].pos = blowS ? blowS->len() * 0.43 * k : 0.0;
        setVeh = veh;
        if (veh == 1) LOGI("Audio: zestaw Vectron (x4e): syrena %s, wentylatory %s", hornNative ? "nagranie" : "ER75 nizej",
                           blowS ? "nagranie" : "synteza");
    }

    void loadAll() {
        for (size_t i = 0; i < size_t(Shot::Count); ++i) shotSmp[i] = findSample(kShotName[i]);
        rollInt.build("roll_int_");
        rollExt.build("roll_ext_");
        coachRoll.build("coach_roll_");
        {
            const Sample* cb = findSample("coach_brake_loop");
            const Sample* cs = findSample("coach_squeal_loop");
            for (int i = 0; i < 4; ++i) {
                coachBrk[i].s = cb, coachBrk[i].pos = cb ? cb->len() * 0.27 * i : 0.0;
                coachSq[i].s = cs, coachSq[i].pos = cs ? cs->len() * 0.31 * i : 0.0;
            }
        }
        traction.build("traction_");
        const Sample* hv = findSample("hvac_ext_loop");
        for (int i = 0; i < 4; ++i) hvac[i].s = hv, hvac[i].pos = hv ? hv->len() * 0.23 * i : 0.0;
        comp.s = findSample("compressor_loop");
        conv.s = findSample("converter_loop");
        cabFan.s = findSample("cab_fan_loop");
        const Sample* fl = findSample("flange_squeal_loop");
        for (int i = 0; i < 5; ++i) flange[i].s = fl, flange[i].pos = fl ? fl->len() * 0.17 * i : 0.0;
        for (int i = 0; i < 4; ++i) flangeC[i].s = fl, flangeC[i].pos = fl ? fl->len() * (0.09 + 0.23 * i) : 0.0;
        hornHiA = findSample("horn_hi_attack"), hornHiL = findSample("horn_hi_loop");
        hornHiR = findSample("horn_hi_release");
        hornLoA = findSample("horn_lo_attack"), hornLoL = findSample("horn_lo_loop");
        for (int i = 0; i < 18; ++i) axLast[i] = -1;
        for (int i = 0; i < 4; ++i) rollLpC[i].set(0, 150.f, 0.7f), rollHpC[i].set(1, 2400.f, 0.7f);
        for (int i = 0; i < 4; ++i) hvacC[i].s = hv, hvacC[i].pos = hv ? hv->len() * (0.11 + 0.21 * i) : 0.0;
        for (int i = 0; i < 5; ++i) rollLp[i].set(0, 160.f, 0.7f), rollHp[i].set(1, 2600.f, 0.7f);
        windLp.set(0, 700.f, 0.7f), windBp.set(2, 1900.f, 0.9f), intRollLp.set(0, 900.f, 0.7f);
        hissBp.set(2, 3200.f, 0.8f), fanLp.set(0, 900.f, 0.6f), convFan.set(0, 2200.f, 0.6f), compBp.set(2, 1300.f, 0.8f);
        for (int i = 0; i < 5; ++i) brkBp[i].set(2, 2600.f, 1.2f);
        int nl = 0;
        for (size_t i = 0; i < size_t(Shot::Count); ++i) nl += shotSmp[i] ? 1 : 0;
        LOGI("Audio: efekty z probek %d/%d, toczenie kabina %d warstw, zewn. %d, trakcja %d, syrena %s, klimatyzacja %s", nl,
             int(Shot::Count), rollInt.n, rollExt.n, traction.n, hornHiA && hornHiL ? "probka" : "synteza", hv ? "probka" : "synteza");
    }

    void spawn(const Event& e) {
        for (auto& vo : vox)
            if (!vo.on) {
                vo = Voice{};
                vo.on = true, vo.shot = e.shot, vo.em = e.em, vo.gain = e.gain, vo.rate = e.rate, vo.delay = e.delay;
                vo.intCopy = e.intCopy, vo.intLP = e.intLP;
                vo.rng.s = 0x1234567u + uint32_t(rng.w() * 1e6f);
                return;
            }
    }

    // synteza efektu, gdy brak probki; done = koniec
    float synthShot(Voice& vo, bool& done) {
        const float t = vo.t, n = vo.rng.w();
        auto ex = [&](float tau) { return std::exp(-t / tau); };
        auto sn = [&](float f) { return std::sin(kTau * f * t); };
        auto env = [&](float a, float d) { return t < a ? t / a : std::exp(-(t - a) / d); };
        auto hiss = [&](float a, float d) {  // szum gornoprzepustowy (wyplyw powietrza)
            vo.f1 += 0.12f * (n - vo.f1);
            return (n - vo.f1) * env(a, d);
        };
        float o = 0.f, end = 0.1f;
        switch (vo.shot) {
            case Shot::Click: o = (n * 0.4f + sn(2600.f)) * ex(0.004f) * 0.25f + sn(180.f) * ex(0.015f) * 0.15f; end = 0.06f; break;
            case Shot::StepGravel: {  // tluczen: kilka chrupniec kamieni + gluche dosiadanie stopy
                vo.f1 += 0.35f * (n - vo.f1);
                float g = 0.f;
                for (float d : {0.f, 0.017f, 0.036f, 0.061f, 0.088f}) {
                    float u = t - d;
                    if (u > 0.f) g += std::exp(-u / 0.006f) * (0.6f + 0.4f * vo.rng.w());
                }
                o = (n - vo.f1) * g * 0.35f + sn(85.f) * ex(0.03f) * 0.18f;
                end = 0.17f;
                break;
            }
            case Shot::StepConcrete:  // plyty peronu: twarde klapniecie podeszwy
                o = (n * 0.6f + sn(1700.f) * 0.4f) * ex(0.005f) * 0.22f + sn(120.f) * ex(0.022f) * 0.3f;
                end = 0.1f;
                break;
            case Shot::Relay: {
                float t2 = t - 0.007f;
                o = (n * 0.5f + sn(3300.f)) * ex(0.002f) * 0.15f + (t2 > 0.f ? n * std::exp(-t2 / 0.0015f) * 0.08f : 0.f);
                end = 0.04f;
                break;
            }
            case Shot::Contactor: o = n * ex(0.008f) * 0.5f + sn(120.f) * ex(0.05f) * 0.5f + sn(1700.f) * ex(0.02f) * 0.12f; end = 0.3f; break;
            case Shot::Notch: o = n * ex(0.003f) * 0.3f + sn(1400.f) * ex(0.006f) * 0.22f + sn(230.f) * ex(0.02f) * 0.22f; end = 0.08f; break;
            case Shot::Valve: o = n * ex(0.005f) * 0.25f + sn(900.f) * ex(0.008f) * 0.22f + sn(160.f) * ex(0.03f) * 0.2f; end = 0.1f; break;
            case Shot::PantoAir: o = hiss(0.05f, 0.5f) * 0.3f + sn(48.f) * env(0.3f, 0.8f) * 0.04f; end = 1.6f; break;
            case Shot::PantoClunk:
                o = sn(65.f) * ex(0.08f) * 0.6f + (sn(1250.f) + 0.6f * sn(2710.f)) * ex(0.25f) * 0.1f + n * ex(0.01f) * 0.3f +
                    (t < 0.15f ? n * n * n * 0.6f * ex(0.05f) : 0.f);
                end = 0.9f;
                break;
            case Shot::PantoDown: {
                o = hiss(0.02f, 0.9f) * 0.2f;
                float t2 = t - 1.8f;
                if (t2 > 0.f) o += std::sin(kTau * 55.f * t2) * std::exp(-t2 / 0.08f) * 0.5f + n * std::exp(-t2 / 0.01f) * 0.3f;
                end = 2.6f;
                break;
            }
            case Shot::WsClose:
                o = n * ex(0.01f) * 0.7f + sn(140.f) * ex(0.07f) * 0.6f + sn(62.f) * ex(0.12f) * 0.5f + sn(2100.f) * ex(0.05f) * 0.08f;
                end = 0.7f;
                break;
            case Shot::WsTrip:
                o = n * ex(0.012f) * 0.9f + sn(95.f) * ex(0.15f) * 0.8f + sn(48.f) * ex(0.2f) * 0.5f +
                    (t < 0.25f ? n * n * n * 1.2f * ex(0.08f) : 0.f);
                end = 1.f;
                break;
            case Shot::ConvStart: {
                float k = smooth01(t / 3.f);
                vo.f2 += (300.f + 2100.f * k) / kSR;
                vo.f2 -= std::floor(vo.f2);
                o = sinT(vo.f2) * 0.05f * std::min(1.f, t / 0.3f) * (t < 3.2f ? 1.f : std::exp(-(t - 3.2f) / 0.15f)) +
                    sn(97.5f) * 0.05f * smooth01(t / 2.f);
                end = 3.8f;
                break;
            }
            case Shot::DoorChime: {
                float tt = t < 0.38f ? t : t - 0.38f, f = t < 0.38f ? 1318.5f : 1046.5f;
                o = (std::sin(kTau * f * tt) + 0.25f * std::sin(kTau * 3.f * f * tt)) * std::exp(-tt / 0.45f) * 0.2f;
                end = 1.5f;
                break;
            }
            case Shot::DoorWarn: {
                bool onp = t < 2.6f || std::fmod(t - 2.6f, 0.3f) < 0.15f;
                o = onp ? (sn(1495.5f) + 0.4f * sn(2991.f) + 0.2f * sn(4486.5f)) * 0.12f : 0.f;
                end = 3.6f;
                break;
            }
            case Shot::DoorLocked: o = sn(110.f) * ex(0.04f) * 0.4f + n * ex(0.006f) * 0.3f; end = 0.25f; break;
            case Shot::AirShort: o = hiss(0.01f, 0.4f) * 0.35f; end = 1.8f; break;
            case Shot::AirLong: o = hiss(0.02f, 1.5f) * 0.35f; end = 5.f; break;
            case Shot::Emergency: o = hiss(0.02f, 1.8f) * 0.6f; end = 6.f; break;
            case Shot::Beep: o = t < 0.15f ? sn(1000.f) * 0.2f : 0.f; end = 0.16f; break;
            case Shot::Joint: o = n * ex(0.004f) * 0.6f + sn(180.f) * ex(0.03f) * 0.5f + sn(950.f) * ex(0.02f) * 0.2f; end = 0.15f; break;
            case Shot::ParkRelease: o = sn(90.f) * ex(0.06f) * 0.4f + n * ex(0.01f) * 0.3f; end = 0.4f; break;
            case Shot::ParkApply: o = sn(80.f) * ex(0.08f) * 0.3f + n * ex(0.015f) * 0.2f; end = 0.4f; break;
            case Shot::MgBrake: o = sn(45.f) * ex(0.1f) * 0.7f + n * ex(0.02f) * 0.5f + sn(800.f) * ex(0.06f) * 0.1f; end = 0.6f; break;
            default: break;
        }
        done = t > end;
        return o;
    }

    float voiceTick(Voice& vo) {
        if (vo.delay > 0.f) {
            vo.delay -= 1.f / kSR;
            return 0.f;
        }
        float o;
        bool done = false;
        if (const Sample* s = shotSmp[size_t(vo.shot)]) {
            o = s->at(vo.pos);
            vo.pos += vo.rate;
            done = vo.pos >= s->len();
        } else {
            o = synthShot(vo, done);
        }
        vo.t += vo.rate / kSR;
        if (done) vo.on = false;
        return o * vo.gain;
    }

    // --- falownik trakcyjny (IGBT, 3 kV DC): PWM asynchroniczne -> tryby synchroniczne -> 1 impuls ---
    // Wzorzec zmierzony na FLIRT 3 kV (Elron): nosna 795 Hz do ok. 30 km/h, potem rosnace "schodki" synchroniczne.
    struct Line {
        float cm, k, a;
    };
    void tractionControl(int m, float load, float sign, bool pulsing) {
        static const Line kAsync[] = {{1, 0, 1.f},    {1, -2, .35f}, {1, 2, .35f},  {2, 0, .3f},   {2, -1, .3f},
                                      {2, 1, .3f},    {2, -3, .12f}, {2, 3, .12f},  {3, 0, .6f},   {3, -2, .45f},
                                      {3, 2, .45f},   {3, -4, .22f}, {3, 4, .22f}};
        static const Line kSync[] = {{1, -2, .8f}, {1, 2, .6f}, {2, -1, .45f}, {2, 1, .45f}, {1, 0, .25f}, {3, -2, .2f}, {3, 2, .2f}};
        static const Line kOne[] = {{0, 5, .5f}, {0, 7, .35f}, {0, 11, .2f}, {0, 13, .15f}, {0, 17, .08f}, {0, 19, .06f}};
        static const float kLo[] = {0.f, 40.f, 56.f, 80.f, 110.f, 145.f};  // progi czestotliwosci stojana [Hz]
        static const int kN[] = {0, 15, 9, 5, 3, 1};
        const bool loco = st.vehicle == 1;  // Vectron: kolo 1250, przekladnia ~4.4, wieksza moc
        const float fr = speed * (loco ? 0.311f : 0.617f) * (m ? 1.026f : 1.f);  // obroty silnika [Hz] (przekladnia ~6, kolo 860)
        const float fs = std::max(0.4f, 2.f * fr + 2.f * sign * load);  // stojan: 2 pary biegunow + poslizg
        int& md = mode[m];
        while (md < 5 && fs > kLo[md + 1] + 1.5f) ++md;
        while (md > 0 && fs < kLo[md] - 1.5f) --md;
        pwmEnv[m] += ((pulsing ? 1.f : 0.f) - pwmEnv[m]) * 0.08f;
        const float lowBoost = 1.f + 0.6f * (1.f - smooth01(speed / 40.f));
        const float A = (loco ? 0.065f : 0.045f) * (0.2f + 0.8f * load) * pwmEnv[m] * lowBoost * (md == 0 ? 1.f : md == 5 ? 0.35f : 0.6f);
        const Line* L = md == 0 ? kAsync : md == 5 ? kOne : kSync;
        int nL = md == 0 ? 13 : md == 5 ? 6 : 7;
        float fc = md == 0 ? (loco ? 480.f : 795.f) : float(kN[md]) * fs;
        for (int i = 0; i < kLines; ++i) {
            float f = 0.f, a = 0.f;
            if (i < nL) {
                f = L[i].cm * fc + L[i].k * fs;
                a = L[i].a * A / (1.f + f / 4500.f);
                if (md > 0 && md < 5 && f < 1.6f * fs) a = 0.f;
                if (f < 25.f || f > 14000.f) a = 0.f;
            }
            lineF[m][i] = f;
            lineAT[m][i] = a;
        }
        // przekladnia: zebnik 21 z (pomiar ER75: linia ~20.5 x obroty), harmoniczna 2, wstegi od kola
        wander[m] += (rng.w() * 0.5f - wander[m]) * 0.02f;
        const float g = (loco ? 0.03f : 0.022f) * smooth01(speed / 50.f) * (0.35f + 0.65f * std::max(load, 0.15f)) * (1.f + 0.4f * wander[m]);
        const float fm = (loco ? 23.f : 21.f) * fr, fw = fr / (loco ? 4.4f : 6.f);
        gearF[m][0] = fm, gearAT[m][0] = g;
        gearF[m][1] = 2.f * fm, gearAT[m][1] = g * 0.35f;
        gearF[m][2] = fm - fw, gearAT[m][2] = g * 0.15f;
        gearF[m][3] = fm + fw, gearAT[m][3] = g * 0.15f;
        // magnetyczny szum silnika: 2fs, 4fs, 6fs (pod obciazeniem) + niewywazenie wirnika
        const float mg = 0.02f * load * pwmEnv[m];
        motF[m][0] = 2.f * fs, motAT[m][0] = mg;
        motF[m][1] = 6.f * fs, motAT[m][1] = mg * 0.45f;
        motF[m][2] = fr, motAT[m][2] = 0.012f * smooth01(speed / 30.f);
    }
    float tractionTick(int m) {
        float s = 0.f;
        constexpr float k = 1.f / kBlk;
        for (int i = 0; i < kLines; ++i) {
            lineA[m][i] += (lineAT[m][i] - lineA[m][i]) * k;
            if (lineA[m][i] > 1e-6f) s += lineA[m][i] * lineOsc[m][i].tick(lineF[m][i]);
        }
        for (int i = 0; i < 4; ++i) {
            gearA[m][i] += (gearAT[m][i] - gearA[m][i]) * k;
            if (gearA[m][i] > 1e-6f) s += gearA[m][i] * gearOsc[m][i].tick(gearF[m][i]);
        }
        for (int i = 0; i < 3; ++i) {
            motA[m][i] += (motAT[m][i] - motA[m][i]) * k;
            if (motA[m][i] > 1e-6f) s += motA[m][i] * motOsc[m][i].tick(motF[m][i]);
        }
        return s;
    }

    void takeState() {
        if (offline) return;  // offline: stan ustawiany bezposrednio
        if (mtx.try_lock()) {
            if (fresh) applyState(pend, pendDt);
            fresh = false;
            mtx.unlock();
        }
    }
    void applyState(const State& s, float dt) {
        if (s.vehicle != setVeh) selectSet(s.vehicle);
        if (dt > 1e-4f) {
            dCH = (s.brakeCyl - prevCH) / dt;
            dPG = (s.brakePipe - prevPG) / dt;
        }
        prevCH = s.brakeCyl, prevPG = s.brakePipe;
        st = s;
        tSince = 0.f;
    }

    // przejazd osi przez styki szyn / krzyzownice
    void axleJoints() {
        int nj = nJoints.load(std::memory_order_acquire);
        if (nj == 0 || st.paused) return;
        for (int b = 0; b < 9; ++b)
            for (int a = 0; a < 2; ++a) {
                const bool coach = b >= 5;  // sloty 5..8: wozki wagonow
                if ((coach ? st.coachW[b - 5] : st.bogieW[b]) <= 0.f) continue;  // punkt posredni / brak wagonu
                int ax = b * 2 + a;
                const float hb = coach ? 1.25f : st.vehicle == 1 ? 1.5f : 1.35f;  // pol bazy wozka
                float s = (coach ? st.coachS[b - 5] : st.bogieS[b]) + st.vS * tSince + (a ? hb : -hb);
                float p = axPrev[ax];
                axPrev[ax] = s;
                axLastT[ax] += kBlk / kSR;
                float ds = s - p;
                if (std::abs(ds) > 30.f || std::abs(ds) < 1e-5f || ds * st.vS < 0.f) continue;
                float lo = std::min(p, s), hi = std::max(p, s);
                const float* it = std::lower_bound(joints, joints + nj, lo);
                if (it == joints + nj || *it > hi) continue;
                int j = int(it - joints);
                if (j == axLast[ax] && axLastT[ax] < 1.5f) continue;
                axLast[ax] = j, axLastT[ax] = 0.f;
                float kmh = speed;
                Event e;
                e.shot = Shot::Joint;
                e.em = uint8_t(coach ? E_Coach0 + (b - 5) : E_Bogie0 + b);
                e.gain = std::clamp(0.25f + kmh / 90.f, 0.f, 1.6f) * (0.85f + 0.3f * rng.w()) * (coach ? 1.35f : 1.f);
                e.rate = 0.9f + 0.1f * std::min(1.f, kmh / 100.f) + 0.04f * rng.w();
                int cabB = st.cab == 0 ? 0 : 4;
                e.intCopy = coach ? 0.f : (b == cabB ? 0.55f : std::abs(b - cabB) == 1 ? 0.15f : 0.f);
                e.intLP = true;
                spawn(e);
            }
    }

    void control() {
        constexpr float kc = 1.f - 0.9867f;  // ~ 75 ms przy blokach 64
        const State& s = st;
        const bool run = !s.paused;
        speed += ((run ? s.speed : 0.f) - speed) * 0.08f;
        trac += ((run ? s.trac : 0.f) - trac) * 0.05f;
        ed += ((run ? s.ed : 0.f) - ed) * 0.05f;
        cabMix += ((s.inCab ? 1.f : 0.f) - cabMix) * 0.1f;
        master += ((run ? s.volMaster : 0.f) - master) * kc * 2.f;
        fx += (s.volFx - fx) * kc;
        env += (s.volEnv - env) * kc;
        hall += (s.hall - hall) * kc * 0.5f;
        plat += (s.platform - plat) * kc * 0.5f;
        brakeCyl += (s.brakeCyl - brakeCyl) * 0.05f;
        curv += (s.curvature - curv) * 0.05f;
        auto envf = [&](float& e, bool on, float up, float dn) { e += ((on ? 1.f : 0.f) - e) * (on ? up : dn); };
        envf(convEnv, run && s.converter, 0.0035f, 0.006f);
        envf(compPitch, run && s.compressor, 0.045f, 0.012f);
        envf(compEnv, run && s.compressor, 0.06f, 0.01f);
        envf(auxEnv, run && s.auxComp, 0.05f, 0.02f);
        envf(hvacEnv, run && s.converter && s.hvacRoof, 0.0012f, 0.004f);
        envf(hvacEnvC, run && s.converter && s.coachHvac, 0.0012f, 0.004f);
        {   // wagony: szum hamulca tarczowego (cisnienie w CH x predkosc), piszczenie tuz przed zatrzymaniem
            const bool coaches = s.coachW[0] > 0.f;
            const float ch = std::clamp((s.coachCyl - 0.35f) / 3.0f, 0.f, 1.f);
            const float tb = coaches && run ? ch * smooth01(speed / 8.f) * (0.55f + 0.45f * smooth01(speed / 90.f)) : 0.f;
            // piszczenie tarcz: slyszalne od 35 km/h, pelne ponizej ~22 km/h, gasnie dopiero przy samym zatrzymaniu
            const float sqV = (0.25f + 0.75f * smooth01((35.f - speed) / 13.f)) * (speed < 35.f ? 1.f : 0.f) * smooth01(speed / 0.8f);
            const float ts = coaches && run && s.coachCyl > 0.3f ? sqV * std::min(1.f, (s.coachCyl - 0.3f) / 1.0f) : 0.f;
            coachBrkEnv += (tb - coachBrkEnv) * 0.03f;
            coachSqEnv += (ts - coachSqEnv) * (ts > coachSqEnv ? 0.05f : 0.02f);
        }
        envf(cabFanEnv, run && s.converter, 0.002f, 0.004f);
        envf(doorEnv, run && s.doorsMoving, 0.15f, 0.05f);
        envf(sandEnv, run && s.sanding && speed > 0.5f, 0.1f, 0.05f);
        envf(battEnv, run && s.battery, 0.05f, 0.05f);
        envf(blowEnv, run && s.vehicle == 1 && s.ws && s.converter, 0.004f, 0.0025f);
        blowLvl += ((0.35f + 0.65f * std::max(s.trac, s.ed)) - blowLvl) * 0.01f;
        for (int k = 0; k < 2; ++k) blowLp[k].set(0, 700.f + 500.f * blowLvl, 0.7f), blowBp[k].set(2, 230.f + 60.f * blowLvl, 1.6f);
        // syrena: kazdy ton osobno - wcisniecie = poczatek, trzymanie = srodek w petli, puszczenie = koniec
        for (int k = 0; k < 2; ++k) {
            HornTone& t = tone[k];
            const bool want = (k == 0 ? s.horn : s.hornLow) && run;
            if (want && !t.on) {
                if (t.env < 0.05f || t.rel) t.pos = 0.0, t.loop = false;
                t.rel = false;
                t.on = true;
            }
            if (!want && t.on) {
                t.on = false;
                if (t.A && t.L && t.R && t.env > 0.2f) t.rel = true, t.relPos = 0.0, t.relX = 0.f;
            }
        }
        // falownik: impulsy tylko przy sile (jazda lub ED); wybieg = zablokowany
        const float load = std::max(trac, ed);
        const float sign = trac >= ed ? 1.f : -1.f;
        const bool pulsing = run && s.ws && s.converter && load > 0.02f;
        tractionControl(0, load, sign, pulsing);
        tractionControl(1, load, sign, pulsing);
        // przestrzen: kazde zrodlo
        for (int e = 0; e < kEmit; ++e) {
            Spatial& z = sp[e];
            glm::vec3 d = s.em[e] - s.lisPos;
            float dist = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            glm::vec3 dir = dist > 1e-3f ? d / dist : glm::vec3(0.f, 0.f, -1.f);
            float pan = std::clamp(dir.x * s.lisRight.x + dir.y * s.lisRight.y + dir.z * s.lisRight.z, -1.f, 1.f);
            float front = dir.x * s.lisFwd.x + dir.y * s.lisFwd.y + dir.z * s.lisFwd.z;
            float g = std::min(1.f, 5.f / std::max(dist, 0.1f)) * (0.82f + 0.18f * (0.5f + 0.5f * front));
            float ang = (pan + 1.f) * 0.785398f;
            z.gLT = g * std::cos(ang) * 1.4142f * (s.inCab ? 0.85f : 1.f);
            z.gRT = g * std::sin(ang) * 1.4142f * (s.inCab ? 0.85f : 1.f);
            if (s.inCab) z.gLT = z.gRT = g;  // w kabinie: zewnetrze zlewa sie w obudowie
            z.delT = std::min(dist / 343.f * kSR, float(kDL - 4 * kBlk));
            z.lpA = opA(std::max(1500.f, 18000.f / (1.f + dist / 40.f)));
        }
        // polozenie kolnierza w luku (R<700 m) - losowe "zapiski"
        for (int b = 0; b < 5; ++b) flangeGate[b] += ((rng.w() > 0.2f ? 1.f : 0.f) - flangeGate[b]) * 0.01f;
        for (int b = 0; b < 5; ++b) rollBp[b].set(2, std::clamp(speed / 3.6f / 0.045f, 120.f, 2200.f), 0.7f);
        for (int b = 0; b < 4; ++b) rollBpC[b].set(2, std::clamp(speed / 3.6f / 0.048f, 110.f, 2000.f), 0.7f);
        time += kBlk / kSR;
        tSince += kBlk / kSR;
    }

    void render(float* out, int frames) {
        takeState();
        for (uint32_t h = qHead.load(std::memory_order_acquire), t = qTail.load(std::memory_order_relaxed); t != h; ++t) {
            spawn(q[t & 255]);
            qTail.store(t + 1, std::memory_order_release);
        }
        int done = 0;
        while (done < frames) {
            int n = std::min(kBlk, frames - done);
            control();
            axleJoints();
            mixBlock(out + 2 * done, n);
            done += n;
        }
    }

    void mixBlock(float* out, int n) {
        const State& s = st;
        const float fxv = fx, envv = env;
        const float v = speed, vr = std::max(0.f, v / 100.f);
        const float rollA = 0.25f * std::pow(vr, 1.5f) * envv;  // ~30 dB/dekade predkosci
        const float fw = v / 3.6f / (kTau * 0.43f);  // obroty kola
        const int cb = s.cab == 0 ? 0 : 1;            // wozek napedny pod kabina
        const float intOn = cabMix, extToCab = 0.1f * cabMix;
        const float cabLp = opA(750.f), intLpA = opA(380.f), tracLpA = opA(4200.f), hornLpA = opA(2500.f);
        const float windA = 0.035f * std::pow(std::max(0.f, v / 160.f), 2.5f) * envv;
        const float flangeAmt = smooth01((curv - 1.f / 800.f) / (1.f / 300.f - 1.f / 800.f)) * bell(v, 3.f, 25.f, 75.f) * fxv;
        const float squealAmt = smooth01((brakeCyl - 0.7f) / 1.5f) * bell(v, 0.3f, 4.f, 12.f) * fxv;
        const float rubAmt = std::min(1.f, brakeCyl / 3.5f) * std::min(1.f, v / 20.f) * 0.012f * fxv;
        const float hissCH = std::clamp(-dCH / 1.2f, 0.f, 1.f) * 0.06f * fxv;
        const float hissPG = (std::clamp(-dPG / 0.8f, 0.f, 1.f) + 0.25f * std::clamp(dPG / 1.f, 0.f, 1.f)) * 0.08f * fxv;
        auto toneLive = [](const HornTone& t) { return t.on || t.rel || t.env > 1e-4f; };
        const bool hornLive = toneLive(tone[0]) || toneLive(tone[1]);
        const int hornEm = s.cab == 0 ? E_HornA : E_HornB;
        const bool useTracSmp = traction.n > 0;
        float e[kEmit];
        for (int i = 0; i < n; ++i) {
            for (int k = 0; k < kEmit; ++k) e[k] = 0.f;
            float iL = 0.f, iR = 0.f, iLP = 0.f;
            // --- trakcja (falownik + silnik + przekladnia) na wozkach 1 i 5
            float tr[2];
            for (int m = 0; m < 2; ++m) tr[m] = tractionTick(m) * fxv;
            if (useTracSmp) {  // zamiennik: probki traction_<v> (gain = obciazenie)
                float L = 0.f, R = 0.f;
                traction.mix(v, (0.25f + 0.75f * std::max(trac, ed)) * fxv * smooth01(v / 3.f), L, R);
                tr[0] = L, tr[1] = R;
            }
            e[E_Bogie0] += tr[0] * 2.5f;
            e[E_Bogie0 + 4] += tr[1] * 2.5f;
            if (blowEnv > 1e-3f) {  // wentylatory lokomotywy (boki pudla)
                for (int k = 0; k < 2; ++k) {
                    if (blowS) {  // nagranie wentylatorow Vectrona: rozpedzanie = wyzsza predkosc odtwarzania
                        float b = blowPl[k].next(0.7f + 0.3f * blowEnv + 0.04f * blowLvl) * 0.32f * blowEnv *
                                  (0.6f + 0.4f * blowLvl) * fxv;
                        e[E_Bogie0 + 1 + 2 * k] += b;
                        iL += b * 0.45f, iR += b * 0.45f;
                        continue;
                    }
                    float nz = rng.w();
                    float b = (blowLp[k].run(nz) * 0.9f + blowBp[k].run(nz) * 0.6f +
                               0.18f * blowOsc[k].tick((150.f + 90.f * blowLvl) * (k ? 1.031f : 1.f))) *
                              0.06f * blowEnv * blowLvl * fxv;
                    e[E_Bogie0 + 1 + 2 * k] += b;
                    iL += b * 0.08f, iR += b * 0.08f;
                }
            }
            float ti = tracIntLp.run(tr[cb] * 0.38f + tr[1 - cb] * 0.05f, tracLpA);  // przez podloge kabiny
            iL += ti, iR += ti;
            // --- toczenie: kazdy wozek (synteza lub roll_ext_*)
            if (v > 0.2f) {
                float wmod = 1.f + 0.12f * misc[0].tick(fw);
                if (rollExt.n > 0) {
                    float L = 0.f, R = 0.f;
                    rollExt.mix(v, envv, L, R);
                    for (int b = 0; b < 5; ++b) e[E_Bogie0 + b] += (b & 1 ? L : R) * wmod * st.bogieW[b];
                } else {
                    for (int b = 0; b < 5; ++b) {
                        float nz = rng.w();
                        float r = rollBp[b].run(nz) * 1.0f + rollLp[b].run(nz) * 0.25f + rollHp[b].run(nz) * 0.45f;
                        e[E_Bogie0 + b] += r * rollA * wmod * st.bogieW[b];
                    }
                }
                // wagony: toczenie 4 najblizszych wozkow - nagrania przejazdow wagonow IC (wg predkosci) + szum syntezy
                {
                    float cL = 0.f, cR = 0.f;
                    const bool smp = coachRoll.n > 0 && st.coachW[0] > 0.f;
                    if (smp) coachRoll.mix(v, envv * smooth01(v / 4.f), cL, cR);
                    for (int k = 0; k < 4; ++k) {
                        if (st.coachW[k] <= 0.f) continue;
                        float nz = rng.w();
                        float r = rollBpC[k].run(nz) * 0.9f + rollLpC[k].run(nz) * 0.3f + rollHpC[k].run(nz) * 0.35f;
                        e[E_Coach0 + k] += r * rollA * wmod * (smp ? 0.15f : 1.1f) + (k & 1 ? cR : cL) * wmod * 2.9f;
                    }
                }
                // hamulec cierny, piszczenie przy zatrzymaniu, kolnierz w luku
                if (rubAmt > 1e-5f || squealAmt > 1e-4f || flangeAmt > 1e-4f) {
                    sqWob += 0.00002f * rng.w();
                    float sq = squealAmt * (misc[1].tick(3420.f * (1.f + 0.004f * misc[2].tick(5.3f))) +
                                            0.4f * misc[3].tick(6840.f)) * 0.025f;
                    float fl = flangeAmt * (misc[4].tick(2870.f + 30.f * misc[5].tick(0.7f)) + 0.5f * misc[6].tick(5230.f)) * 0.03f;
                    for (int b = 0; b < 5; ++b) {
                        float x = brkBp[b].run(rng.w()) * rubAmt + sq * (b == 2 ? 1.f : 0.6f);
                        if (flange[b].s) fl = flange[b].next(1.f) * flangeAmt * 0.3f;
                        x += fl * flangeGate[b] * (b == 0 || b == 4 ? 1.f : 0.5f);
                        e[E_Bogie0 + b] += x * st.bogieW[b];
                    }
                    iL += sq * 0.25f, iR += sq * 0.25f;
                }
                // wagony: piszczenie obrzezy w ciasnych lukach (kazdy wozek inna wysokosc i przerywanie)
                if (flangeAmt > 1e-4f) {
                    for (int k = 0; k < 4; ++k) {
                        if (st.coachW[k] <= 0.f) continue;
                        float fc = flangeC[k].s ? flangeC[k].next(0.94f + 0.05f * float(k)) * 0.3f
                                                : (misc[4].tick(2870.f * (0.93f + 0.05f * float(k))) + 0.5f * misc[6].tick(5230.f)) * 0.03f;
                        e[E_Coach0 + k] += fc * flangeAmt * flangeGate[k & 3] * 0.9f;
                    }
                }
            }
            // --- wnetrze: szum toczenia z ER75 (probki) lub synteza, wiatr
            if (v > 0.2f && intOn > 0.01f) {
                float L = 0.f, R = 0.f;
                if (rollInt.n > 0) rollInt.mix(v, 1.0f * envv, L, R);
                else {
                    float r = intRollLp.run(rng.w()) * rollA * 0.5f;
                    L = R = r;
                }
                float w = (windLp.run(rng.w()) * 0.8f + windBp.run(rng.w()) * 0.4f) * windA;
                iL += L + w, iR += R + w * 0.9f;
            }
            // --- powietrze: wydech zaworu hamulca w kabinie (PG) i cylindrow (CH)
            if (hissPG > 1e-4f) {
                float h = hissBp.run(rng.w()) * hissPG;
                iL += h, iR += h;
            }
            if (hissCH > 1e-4f) {
                float h = (rng.w() - 0.5f * rng.w()) * hissCH;
                e[E_Bogie0 + 1] += h, e[E_Bogie0 + 3] += h * 0.8f;
            }
            if (sandEnv > 1e-3f) {
                float h = hissBp.run(rng.w()) * sandEnv * 0.015f * fxv;
                e[E_Bogie0] += h, e[E_Bogie0 + 4] += h;
            }
            // --- przetwornica statyczna (3x400 V): buczenie 97.5 Hz i harmoniczne, wentylator
            if (convEnv > 1e-3f) {
                float c;
                if (conv.s) c = conv.next(1.f) * 0.25f;
                else
                    c = (misc[7].tick(97.5f) + 0.6f * misc[8].tick(195.f) + 0.5f * misc[9].tick(292.5f) +
                         0.25f * misc[10].tick(390.f)) * 0.012f +
                        misc[11].tick(3600.f) * 0.0005f + convFan.run(rng.w()) * 0.02f;
                c *= convEnv * fxv;
                e[E_Conv] += c;
                iL += c * 0.3f, iR += c * 0.3f;
            }
            // --- sprezarka srubowa (rozruch/wybieg zmienia obroty) i pomocnicza tlokowa
            if (compEnv > 1e-3f) {
                float p = 0.3f + 0.7f * compPitch, c;
                if (comp.s) c = comp.next(p);
                else
                    c = (misc[12].tick(245.f * p) * 0.6f + misc[13].tick(490.f * p) * 0.35f + misc[14].tick(735.f * p) * 0.2f) * 0.03f +
                        compBp.run(rng.w()) * 0.05f * p + misc[15].tick(100.f) * 0.01f;
                e[E_Comp] += c * compEnv * fxv;
            }
            if (auxEnv > 1e-3f) {
                float pulse = std::pow(0.5f + 0.5f * misc[16].tick(24.f), 6.f);
                float a = auxEnv * pulse * (misc[17].tick(160.f) + rng.w() * 0.5f) * 0.05f * fxv;
                e[E_Conv] += a;
                iL += a * 0.35f, iR += a * 0.35f;  // sprezarka pomocnicza slychac w kabinie
            }
            // --- klimatyzacja na dachach, wentylator kabiny
            if (hvacEnv > 1e-3f) {
                for (int k = 0; k < 4; ++k) {
                    float h = hvac[k].s ? hvac[k].next(1.f) * 0.5f : fanLp.run(rng.w()) * 0.03f + misc[18].tick(118.f) * 0.004f;
                    e[E_Hvac0 + k] += h * hvacEnv * envv;
                }
            }
            if (coachBrkEnv > 1e-3f || coachSqEnv > 1e-3f) {  // hamulce wagonow (nagrania wjazdow na stacje)
                const float rate = 0.85f + 0.25f * std::min(1.f, v / 60.f);
                for (int k = 0; k < 4; ++k) {
                    if (st.coachW[k] <= 0.f) continue;
                    float b = coachBrk[k].s ? coachBrk[k].next(rate) * coachBrkEnv * 3.0f : 0.f;
                    float q = coachSq[k].s ? coachSq[k].next(0.97f + 0.02f * float(k)) * coachSqEnv * 3.4f : 0.f;
                    e[E_Coach0 + k] += (b + q) * fxv;
                }
            }
            if (hvacEnvC > 1e-3f) {  // klimatyzacja wagonow (agregat pod podloga)
                for (int k = 0; k < 4; ++k) {
                    if (st.coachW[k] <= 0.f) continue;
                    float h = hvacC[k].s ? hvacC[k].next(0.93f + 0.03f * float(k)) * 0.45f : fanLp.run(rng.w()) * 0.03f;
                    e[E_Coach0 + k] += h * hvacEnvC * envv;
                }
            }
            if (cabFanEnv > 1e-3f || battEnv > 1e-3f) {
                float f = cabFan.s ? cabFan.next(1.f) * 0.3f : fanLp.run(rng.w()) * 0.035f;
                f = f * cabFanEnv + misc[19].tick(50.f) * 0.0015f * battEnv;
                iL += f * envv, iR += f * envv;
            }
            // --- drzwi: silniki przesuwu
            if (doorEnv > 1e-3f) {
                float d = (misc[20].tick(140.f) * 0.5f + misc[21].tick(280.f) * 0.2f + rng.w() * 0.3f) * 0.03f * doorEnv * fxv;
                e[E_Door] += d;
                iL += d * 0.1f, iR += d * 0.1f;
            }
            // --- syrena dwutonowa (ton wysoki = probka FLIRT 694 Hz, niski = ta sama probka x0.794)
            if (hornLive) {
                float h = 0.f;
                for (int k = 0; k < 2; ++k) {
                    HornTone& t = tone[k];
                    if (!toneLive(t)) continue;
                    if (t.rel) t.env = 1.f;  // przy koncu glosnosc niesie sama probka konca
                    else t.env += ((t.on ? 1.f : 0.f) - t.env) * (t.on ? 0.01f : 0.0012f);
                    float x = 0.f;
                    if (t.A && t.L) {
                        if (!t.loop) {
                            x = t.A->at(t.pos);
                            t.pos += t.rate;
                            if (t.pos >= t.A->len()) t.pos = 0.0, t.loop = true;
                        } else {
                            x = t.L->loopAt(t.pos);
                            t.pos += t.rate;
                            if (t.pos >= t.L->len()) t.pos -= t.L->len();
                        }
                        if (t.rel && t.R) {  // przejscie srodek -> koniec (25 ms), potem sam koniec
                            t.relX = std::min(1.f, t.relX + 1.f / (0.025f * float(kSR)));
                            float r = t.R->at(t.relPos);
                            t.relPos += t.rate;
                            x = x * (1.f - t.relX) + r * t.relX;
                            if (t.relPos >= t.R->len()) t.rel = false, t.env = 0.f;
                        }
                        x *= 0.8f;
                    } else {
                        static const float hk[5] = {1.f, .55f, .35f, .2f, .12f};
                        const float f0 = k == 0 ? 694.f : 551.f;
                        for (int j = 0; j < 5; ++j) x += hk[j] * hornOsc[k * 5 + j].tick(f0 * float(j + 1));
                        x *= 0.06f * smooth01(t.env * 4.f);
                    }
                    h += x * t.env;
                }
                h *= fxv;
                e[hornEm] += h;
                float hi = hornIntLp.run(h, hornLpA) * 0.3f;
                iL += hi, iR += hi;
            }
            // --- sygnaly w kabinie
            if (s.buzzer && !s.paused) {  // brzeczyk czuwaka/SHP: chropowaty, ciagly
                float b = (misc[22].tick(470.f) > 0.f ? 0.035f : -0.035f) * (0.75f + 0.25f * misc[23].tick(25.f)) * fxv;
                iL += b, iR += b;
            }
            sclk += 1.0 / kSR;
            if (s.overspeed && !s.paused && std::fmod(sclk, 0.6) < 0.12) {
                float b = beepOsc.tick(1500.f) * 0.06f * fxv;
                iL += b, iR += b;
            }
            // --- glosy jednorazowe
            for (auto& vo : vox) {
                if (!vo.on) continue;
                float o = voiceTick(vo) * fxv;
                if (vo.em == E_Int) {
                    iL += o, iR += o;
                    continue;
                }
                e[vo.em] += o;
                if (vo.intCopy > 0.f) (vo.intLP ? iLP : iL) += o * vo.intCopy;
                if (vo.intCopy > 0.f && !vo.intLP) iR += o * vo.intCopy;
            }
            float lp = intLpBus.run(iLP * 3.f, intLpA);
            iL += lp, iR += lp;
            // --- przestrzen: linie opozniajace (doppler), tlumienie powietrza, panorama
            float eL = 0.f, eR = 0.f;
            for (int k = 0; k < kEmit; ++k) {
                Spatial& z = sp[k];
                z.dl[z.w & (kDL - 1)] = e[k];
                z.del += (z.delT - z.del) * 0.0006f;
                float rp = float(z.w) - z.del;
                ++z.w;
                if (z.gL < 1e-5f && z.gLT < 1e-5f && z.gR < 1e-5f) continue;
                int ip = int(std::floor(rp));
                float fr = rp - float(ip);
                float a = z.dl[uint32_t(ip) & (kDL - 1)], b = z.dl[uint32_t(ip + 1) & (kDL - 1)];
                float x = z.lp.run(a + (b - a) * fr, z.lpA);
                z.gL += (z.gLT - z.gL) * (1.f / kBlk);
                z.gR += (z.gRT - z.gR) * (1.f / kBlk);
                eL += x * z.gL, eR += x * z.gR;
            }
            // poglos hali / peronu
            float send = (hall * 0.45f + plat * 0.12f) * envv;
            if (send > 1e-3f) rev.run((eL + eR) * 0.5f * send, eL, eR);
            // kabina: zewnetrze przez sciany (dolnoprzepustowo, ciszej)
            float cL = cabLpL2.run(cabLpL1.run(eL, cabLp), cabLp), cR = cabLpR2.run(cabLpR1.run(eR, cabLp), cabLp);
            float oL = eL * (1.f - cabMix) * 2.f + cL * extToCab + iL * intOn;  // na zewnatrz +6 dB
            float oR = eR * (1.f - cabMix) * 2.f + cR * extToCab + iR * intOn;
            oL *= master, oR *= master;
            auto sat = [](float x) {
                x = std::clamp(x, -3.f, 3.f);
                return x * (27.f + x * x) / (27.f + 9.f * x * x);
            };
            out[2 * i] = sat(oL);
            out[2 * i + 1] = sat(oR);
        }
    }

    void push(const Event& e) {
        uint32_t h = qHead.load(std::memory_order_relaxed);
        if (h - qTail.load(std::memory_order_acquire) >= 256) return;  // pelna kolejka - pomijamy
        q[h & 255] = e;
        qHead.store(h + 1, std::memory_order_release);
    }
};

Engine* g_eng = nullptr;
ma_device g_dev;
bool g_dev_ok = false;

void callback(ma_device*, void* out, const void*, ma_uint32 frames) {
    if (g_eng) g_eng->render(static_cast<float*>(out), int(frames));
    else std::fill_n(static_cast<float*>(out), frames * 2, 0.f);
}

bool createEngine(const char* assetsDir) {
    if (g_eng) return true;
    for (int i = 0; i <= 4096; ++i) g_sin[i] = std::sin(kTau * float(i) / 4096.f);
    loadSamples(assetsDir ? assetsDir : "assets");
    g_eng = new Engine();
    g_eng->loadAll();
    return true;
}

void writeWav(const std::string& path, const std::vector<int16_t>& pcm) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    uint32_t bytes = uint32_t(pcm.size() * 2);
    std::fwrite("RIFF", 1, 4, f), w32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16), w16(1), w16(2), w32(48000), w32(48000 * 4), w16(4), w16(16);
    std::fwrite("data", 1, 4, f), w32(bytes);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
}

void renderOffline(Engine& E, int frames) {
    static float buf[2 * 4096];
    while (frames > 0) {
        int n = std::min(frames, 4096);
        E.render(buf, n);
        for (int i = 0; i < 2 * n; ++i) {
            float x = buf[i];
            if (!std::isfinite(x)) E.bad = true, x = 0.f;
            E.peak = std::max(E.peak, std::abs(x));
            E.rec.push_back(int16_t(std::clamp(x, -1.f, 1.f) * 32767.f));
        }
        frames -= n;
    }
}
}  // namespace

// ----------------------------------------------------------------- API
namespace detail {
void pushState(const State& s, float dt) {
    if (!g_eng) return;
    Engine& E = *g_eng;
    if (E.offline) {
        E.applyState(s, dt);
        E.offAcc += double(dt) * 48000.0;
        int n = int(E.offAcc);
        E.offAcc -= n;
        renderOffline(E, n);
        return;
    }
    std::lock_guard<std::mutex> lk(E.mtx);
    E.pend = s;
    E.pendDt = E.fresh ? E.pendDt + dt : dt;
    E.fresh = true;
}
void post(const Event& e) {
    if (g_eng) g_eng->push(e);
}
void setJoints(const float* s, int n) {
    if (!g_eng) return;
    n = std::min(n, kMaxJoints);
    g_eng->nJoints.store(0, std::memory_order_release);
    std::copy(s, s + n, g_eng->joints);
    g_eng->nJoints.store(n, std::memory_order_release);
}
}  // namespace detail

bool init(const char* assetsDir) {
    if (g_dev_ok) return true;
    createEngine(assetsDir);
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 48000;
    cfg.dataCallback = callback;
    cfg.periodSizeInMilliseconds = 20;
    if (ma_device_init(nullptr, &cfg, &g_dev) != MA_SUCCESS) {
        LOGW("Audio: brak urządzenia odtwarzania - gra bez dźwięku");
        return false;
    }
    if (ma_device_start(&g_dev) != MA_SUCCESS) {
        LOGW("Audio: nie można uruchomić urządzenia - gra bez dźwięku");
        ma_device_uninit(&g_dev);
        return false;
    }
    g_dev_ok = true;
    LOGI("Audio: %s, %u Hz", g_dev.playback.name, g_dev.sampleRate);
    return true;
}

bool initOffline(const char* wavPath, const char* assetsDir) {
    createEngine(assetsDir);
    g_eng->offline = true;
    g_eng->offPath = wavPath;
    g_eng->rec.reserve(48000 * 2 * 120);
    LOGI("Audio: renderowanie offline do %s", wavPath);
    return true;
}

void shutdown() {
    if (g_dev_ok) ma_device_uninit(&g_dev);
    g_dev_ok = false;
    if (g_eng && g_eng->offline && !g_eng->rec.empty()) {
        writeWav(g_eng->offPath, g_eng->rec);
        LOGI("Audio offline: %s, %.1f s, szczyt %.2f%s", g_eng->offPath.c_str(), double(g_eng->rec.size()) / 96000.0,
             double(g_eng->peak), g_eng->bad ? ", BLAD: NaN/Inf!" : "");
        g_eng->rec.clear();
    }
}

bool active() { return g_dev_ok || (g_eng && g_eng->offline); }

void play(Sfx s) {
    static const Shot map[size_t(Sfx::Count)] = {Shot::Click,    Shot::PantoAir,  Shot::PantoClunk, Shot::PantoDown,  Shot::WsClose,
                                                 Shot::WsTrip,   Shot::DoorWarn,  Shot::DoorChime,  Shot::DoorLocked, Shot::AirShort,
                                                 Shot::ParkRelease, Shot::ParkApply, Shot::ConvStart, Shot::Beep,     Shot::Emergency};
    Event e;
    e.shot = map[size_t(s)];
    post(e);
}

bool renderTest(const char* path, float seconds) {
    createEngine("assets");
    Engine& E = *g_eng;
    bool wasOff = E.offline;
    std::string wasPath = E.offPath;
    std::vector<int16_t> keep;
    keep.swap(E.rec);
    E.offline = true;
    State s;
    s.paused = false, s.inCab = true, s.converter = true, s.ws = true, s.battery = true;
    for (int k = 0; k < kEmit; ++k) s.em[k] = glm::vec3(float(k) * 4.f - 30.f, 1.f, 0.f);
    const float dt = 0.02f;
    for (float t = 0.f; t < seconds; t += dt) {
        s.speed = std::min(140.f, t * 12.f);
        s.trac = t < seconds * 0.6f ? 0.9f : 0.f;
        s.compressor = t < 3.f;
        s.horn = t > 1.f && t < 2.f;
        s.buzzer = t > 4.f && t < 5.f;
        pushState(s, dt);
    }
    writeWav(path, E.rec);
    LOGI("Test audio: %s, %.1f s, szczyt %.2f%s", path, double(seconds), double(E.peak), E.bad ? ", BLAD: NaN/Inf!" : "");
    bool ok = !E.bad;
    E.rec.swap(keep);
    E.offline = wasOff, E.offPath = wasPath;
    return ok;
}

}  // namespace audio

#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"  // implementacja dekodera OGG (po kodzie silnika)
