#include "game/controls.h"
#include "core/log.h"

#include <array>
#include <cstring>
#include <fstream>
#include <sstream>

namespace game {

namespace {
using K = core::Key;

const ActionInfo kInfo[kActionCount] = {
    {"bateria", "Bateria 110 V (zał./wył.)", "Układy", "Bateria", false},
    {"klucz", "Klucz kabiny - aktywacja pulpitu", "Układy", "KluczKabiny", false},
    {"pantograf_gora", "Pantograf - podnieś (drugi raz: oba)", "Układy", "PantografGora", false},
    {"pantograf_dol", "Pantografy - opuść", "Układy", "PantografDol", false},
    {"ws_zal", "Wyłącznik szybki - załącz", "Układy", "WSZal", false},
    {"ws_wyl", "Wyłącznik szybki - wyłącz", "Układy", "WSWyl", false},
    {"przetwornica", "Przetwornica (zał./wył.)", "Układy", "Przetwornica", false},
    {"sprezarka", "Sprężarka główna (auto/wył.)", "Układy", "Sprezarka", false},
    {"swiatla", "Światła czołowe: wył. / Pc1 dzienne / drogowe", "Układy", "Swiatla", false},
    {"oswietlenie", "Oświetlenie przedziałów", "Układy", "Oswietlenie", false},
    {"kierunek_przod", "Kierunek jazdy: w stronę PRZÓD", "Układy", "Kierunek", false},
    {"kierunek_tyl", "Kierunek jazdy: w stronę TYŁ", "Układy", "Kierunek", false},
    {"ham_postojowy", "Hamulec postojowy (zahamuj/odhamuj)", "Układy", "HamPostojowy", false},
    {"drzwi_lewe", "Drzwi lewe - odblokuj", "Układy", "DrzwiL", false},
    {"drzwi_prawe", "Drzwi prawe - odblokuj", "Układy", "DrzwiP", false},
    {"drzwi_zamknij", "Drzwi - zamknij wszystkie", "Układy", "DrzwiZamknij", false},
    {"syrena", "Syrena - ton wysoki (przytrzymaj)", "Układy", "Syrena", false},
    {"syrena_niska", "Syrena - ton niski (przytrzymaj)", "Układy", "Syrena", false},
    {"czuwak", "Czuwak / SHP - potwierdzenie", "Układy", "Czuwak", false},
    {"piasecznica", "Piasecznica (przytrzymaj)", "Układy", nullptr, false},
    {"wycieraczki", "Wycieraczki", "Układy", "Wycieraczki", false},
    {"nastawnik_plus", "Nastawnik + (jazda / mniej hamowania)", "Jazda", "Nastawnik", true},
    {"nastawnik_minus", "Nastawnik - (mniej jazdy / hamowanie ED)", "Jazda", "Nastawnik", true},
    {"nastawnik_zero", "Nastawnik na 0", "Jazda", "Nastawnik", false},
    {"zawor_hamowanie", "Zawór hamulca: w stronę hamowania", "Jazda", "ZaworHamulca", true},
    {"zawor_luzowanie", "Zawór hamulca: w stronę luzowania/jazdy", "Jazda", "ZaworHamulca", true},
    {"hamowanie_nagle", "Hamowanie nagłe", "Jazda", "ZaworHamulca", false},
    {"szybki_rozruch", "Szybki rozruch (automatyczny)", "Jazda", nullptr, false},
    {"kamera_kabina", "Kamera: kabina maszynisty", "Kamery i interfejs", nullptr, false},
    {"kamera_orbita", "Kamera: zewnętrzna orbita", "Kamery i interfejs", nullptr, false},
    {"kamera_poscigowa", "Kamera: pościgowa", "Kamery i interfejs", nullptr, false},
    {"kamera_przytorowa", "Kamera: przy torze", "Kamery i interfejs", nullptr, false},
    {"kamera_swobodna", "Kamera: swobodna (PPM + WSAD/QE)", "Kamery i interfejs", nullptr, false},
    {"kamera_pieszo", "Pieszo: WSAD, Shift - bieg, Spacja - skok, PPM - rozgladanie", "Kamery i interfejs", nullptr, false},
    {"zmiana_kabiny", "Przejdź do drugiej kabiny (A/B)", "Kamery i interfejs", nullptr, false},
    {"pomoc", "Pomoc - lista skrótów", "Kamery i interfejs", nullptr, false},
    {"poradnik", "Poradnik wł./wył.", "Kamery i interfejs", nullptr, false},
    {"statystyki", "Statystyki", "Kamery i interfejs", nullptr, false},
    {"mapa", "Pełna mapa toru", "Kamery i interfejs", nullptr, false},
    {"pelny_ekran", "Pełny ekran", "Kamery i interfejs", nullptr, false},
    {"zrzut", "Zrzut ekranu do shots/", "Kamery i interfejs", nullptr, false},
    {"menu", "Menu / pauza", "Kamery i interfejs", nullptr, false},
    {"poradnik_dalej", "Poradnik: pomiń krok", "Poradnik", nullptr, false},
    {"poradnik_wstecz", "Poradnik: poprzedni krok", "Poradnik", nullptr, false},
    {"poradnik_ok", "Poradnik: potwierdź / dalej", "Poradnik", nullptr, false},
};

KeyCombo C(K k, bool ctrl = false, bool shift = false) { return KeyCombo{k, ctrl, shift, false}; }

std::array<std::array<KeyCombo, 2>, kActionCount> g_bind;
std::array<float, kActionCount> g_hold{};
std::array<bool, kActionCount> g_trig{};

void defaults() {
    g_bind = {};
    auto set = [](Action a, KeyCombo k0, KeyCombo k1 = {}) { g_bind[size_t(a)] = {k0, k1}; };
    set(Action::Battery, C(K::B));
    set(Action::CabKey, C(K::K));
    set(Action::PantoUp, C(K::P));
    set(Action::PantoDown, C(K::P, false, true));
    set(Action::WsOn, C(K::W));
    set(Action::WsOff, C(K::W, false, true));
    set(Action::Converter, C(K::O));
    set(Action::Compressor, C(K::C));
    set(Action::Lights, C(K::L));
    set(Action::Interior, C(K::L, false, true));
    set(Action::DirFwd, C(K::R));
    set(Action::DirBack, C(K::R, false, true));
    set(Action::Parking, C(K::N));
    set(Action::DoorsLeft, C(K::LeftBracket));
    set(Action::DoorsRight, C(K::RightBracket));
    set(Action::DoorsClose, C(K::LeftBracket, false, true), C(K::RightBracket, false, true));
    set(Action::Horn, C(K::H));
    set(Action::HornLow, C(K::G), C(K::H, false, true));
    set(Action::Vigilance, C(K::Space));
    set(Action::Sand, C(K::X));
    set(Action::Wipers, C(K::Y));
    set(Action::CtrlUp, C(K::Up), C(K::A));
    set(Action::CtrlDown, C(K::Down), C(K::D));
    set(Action::CtrlZero, C(K::KP0), C(K::Num0));
    set(Action::BrakeMore, C(K::KPAdd), C(K::Equal));
    set(Action::BrakeLess, C(K::KPSubtract), C(K::Minus));
    set(Action::Emergency, C(K::Backspace));
    set(Action::QuickStart, C(K::S, true, true));
    set(Action::CamCab, C(K::Num1));
    set(Action::CamOrbit, C(K::Num2));
    set(Action::CamChase, C(K::Num3));
    set(Action::CamTrackside, C(K::Num4));
    set(Action::CamFree, C(K::Num5));
    set(Action::CamWalk, C(K::Num6));
    set(Action::SwitchCab, C(K::Tab));
    set(Action::Help, C(K::F1));
    set(Action::Tutorial, C(K::F2));
    set(Action::Stats, C(K::F3));
    set(Action::Map, C(K::M));
    set(Action::Fullscreen, C(K::F11));
    set(Action::Screenshot, C(K::F12));
    set(Action::Menu, C(K::Escape));
    set(Action::TutNext, C(K::PageDown));
    set(Action::TutPrev, C(K::PageUp));
    set(Action::TutConfirm, C(K::Enter), C(K::KPEnter));
}

struct Init {
    Init() { defaults(); }
} g_init;

bool modsMatch(const KeyCombo& k) {
    return k.ctrl == core::ctrlDown() && k.shift == core::shiftDown() && k.alt == core::altDown();
}

const char* prettyKey(K k) {
    switch (k) {
        case K::Up: return "Strz. w górę";
        case K::Down: return "Strz. w dół";
        case K::Left: return "Strz. w lewo";
        case K::Right: return "Strz. w prawo";
        default: return core::keyName(k);
    }
}

K keyFromName(const std::string& s) {
    for (int i = 1; i < int(K::Count); ++i)
        if (s == core::keyName(K(i))) return K(i);
    return K::Unknown;
}
}  // namespace

const ActionInfo& actionInfo(Action a) { return kInfo[size_t(a)]; }
KeyCombo& binding(Action a, int slot) { return g_bind[size_t(a)][size_t(slot & 1)]; }

std::string comboName(const KeyCombo& k) {
    if (!k.valid()) return "";
    std::string s;
    if (k.ctrl) s += "Ctrl+";
    if (k.alt) s += "Alt+";
    if (k.shift) s += "Shift+";
    return s + prettyKey(k.key);
}

std::string keyHint(Action a) {
    std::string s = comboName(binding(a, 0));
    std::string t = comboName(binding(a, 1));
    if (!t.empty()) s += s.empty() ? t : " / " + t;
    return s;
}

void resetBindings() { defaults(); }

bool saveBindings(const std::string& path) {
    std::ofstream f(path);
    if (!f) return false;
    f << "# Mazovian Railway - przypisania klawiszy (akcja=klawisz[,klawisz2]; modyfikatory: Ctrl+ Shift+ Alt+)\n";
    for (int i = 0; i < kActionCount; ++i) {
        f << kInfo[i].id << "=";
        for (int sl = 0; sl < 2; ++sl) {
            const KeyCombo& k = g_bind[size_t(i)][size_t(sl)];
            if (!k.valid()) continue;
            if (sl) f << ",";
            if (k.ctrl) f << "Ctrl+";
            if (k.alt) f << "Alt+";
            if (k.shift) f << "Shift+";
            f << core::keyName(k.key);
        }
        f << "\n";
    }
    return true;
}

bool loadBindings(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    int n = 0;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string id = line.substr(0, eq), val = line.substr(eq + 1);
        int ai = -1;
        for (int i = 0; i < kActionCount; ++i)
            if (id == kInfo[i].id) ai = i;
        if (ai < 0) continue;
        std::array<KeyCombo, 2> combos{};
        std::stringstream ss(val);
        std::string part;
        int sl = 0;
        while (std::getline(ss, part, ',') && sl < 2) {
            KeyCombo k;
            for (;;) {
                if (part.rfind("Ctrl+", 0) == 0) { k.ctrl = true; part = part.substr(5); }
                else if (part.rfind("Shift+", 0) == 0) { k.shift = true; part = part.substr(6); }
                else if (part.rfind("Alt+", 0) == 0) { k.alt = true; part = part.substr(4); }
                else break;
            }
            k.key = keyFromName(part);
            if (k.valid()) combos[size_t(sl++)] = k;
        }
        g_bind[size_t(ai)] = combos;
        ++n;
    }
    LOGI("Wczytano %d przypisań klawiszy z %s", n, path.c_str());
    return true;
}

void bindingsUpdate(float dt) {
    for (int i = 0; i < kActionCount; ++i) {
        bool trig = false, held = false;
        for (const KeyCombo& k : g_bind[size_t(i)]) {
            if (!k.valid()) continue;
            if (core::keyPressed(k.key) && modsMatch(k)) trig = true;
            if (core::keyDown(k.key) && (modsMatch(k) || kInfo[i].repeat)) held = true;
        }
        if (kInfo[i].repeat) {
            if (held) {
                g_hold[size_t(i)] += dt;
                if (!trig && g_hold[size_t(i)] > 0.38f) {
                    trig = true;
                    g_hold[size_t(i)] -= 0.14f;
                }
            } else {
                g_hold[size_t(i)] = 0.f;
            }
        }
        g_trig[size_t(i)] = trig;
    }
}

bool actionTriggered(Action a) { return g_trig[size_t(a)]; }

bool actionHeld(Action a) {
    for (const KeyCombo& k : g_bind[size_t(a)])
        if (k.valid() && core::keyDown(k.key) && (k.shift == core::shiftDown() || !k.shift) && k.ctrl == core::ctrlDown()) return true;
    return false;
}

bool captureBinding(Action a, int slot) {
    for (int i = 1; i < int(K::Count); ++i) {
        K k = K(i);
        if (k == K::LShift || k == K::RShift || k == K::LCtrl || k == K::RCtrl || k == K::LAlt || k == K::RAlt) continue;
        if (core::keyPressed(k)) {
            KeyCombo c{k, core::ctrlDown(), core::shiftDown(), core::altDown()};
            binding(a, slot) = c;
            return true;
        }
    }
    return false;
}

Action actionForControl(const std::string& b, int wheel, bool* ok) {
    *ok = true;
    if (b == "Bateria") return Action::Battery;
    if (b == "KluczKabiny") return Action::CabKey;
    if (b == "PantografGora") return Action::PantoUp;
    if (b == "PantografDol") return Action::PantoDown;
    if (b == "WSZal") return Action::WsOn;
    if (b == "WSWyl") return Action::WsOff;
    if (b == "Przetwornica") return Action::Converter;
    if (b == "Sprezarka") return Action::Compressor;
    if (b == "Swiatla") return Action::Lights;
    if (b == "Oswietlenie") return Action::Interior;
    if (b == "Kierunek") return wheel < 0 ? Action::DirBack : Action::DirFwd;
    if (b == "HamPostojowy") return Action::Parking;
    if (b == "DrzwiL") return Action::DoorsLeft;
    if (b == "DrzwiP") return Action::DoorsRight;
    if (b == "DrzwiZamknij") return Action::DoorsClose;
    if (b == "Syrena") return Action::Horn;
    if (b == "Czuwak") return Action::Vigilance;
    if (b == "Wycieraczki") return Action::Wipers;
    if (b == "Nastawnik") return wheel > 0 ? Action::CtrlUp : wheel < 0 ? Action::CtrlDown : Action::CtrlZero;
    if (b == "ZaworHamulca") return wheel > 0 ? Action::BrakeLess : wheel < 0 ? Action::BrakeMore : Action::BrakeLess;
    *ok = false;
    return Action::Count;
}

}  // namespace game
