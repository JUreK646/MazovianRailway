#include "game/tutorial.h"
#include "game/hud.h"
#include "ui/imgui_layer.h"
#include "core/log.h"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace game {

namespace {
std::string f1(const char* fmt, double a) {
    char b[200];
    std::snprintf(b, sizeof(b), fmt, a);
    return b;
}
std::string f2(const char* fmt, double a, double b2) {
    char b[200];
    std::snprintf(b, sizeof(b), fmt, a, b2);
    return b;
}
}  // namespace

Tutorial::Tutorial() {
    steps_ = {
        {"Wejdź do kabiny",
         "Uruchomienie zespołu wykonuje się z kabiny sterowniczej - stąd obsługujesz wszystkie układy i widzisz przyrządy.",
         "Przełącz kamerę na kabinę maszynisty. Prawy przycisk myszy - rozglądanie się, lewy - klikanie sterowników.",
         nullptr, Action::CamCab, false, [](const Context& c) { return c.cam.mode == CamMode::Cab; },
         [](Context& c) { perform(c, Action::CamCab); }, nullptr, nullptr},
        {"Załącz baterię",
         "Bateria 110 V zasila obwody sterowania, styczniki, oświetlenie awaryjne i sprężarkę pomocniczą. Bez niej pulpit jest martwy.",
         "Przestaw przełącznik baterii w pozycję »załączony«.", "Bateria", Action::Battery, false,
         [](const Context& c) { return c.sys.battery; },
         [](Context& c) { if (!c.sys.battery) perform(c, Action::Battery); }, nullptr, nullptr},
        {"Aktywuj pulpit kluczem",
         "Klucz kabiny wybiera kabinę sterowniczą: tylko z aktywnego pulpitu można sterować pociągiem (druga kabina jest zablokowana).",
         "Przekręć klucz kabiny w prawo.", "KluczKabiny", Action::CabKey, false,
         [](const Context& c) { return c.sys.cabActive(); },
         [](Context& c) { if (!c.sys.cabActive()) perform(c, Action::CabKey); }, nullptr, nullptr},
        {"Sprawdź napięcie baterii",
         "Zbyt niskie napięcie baterii (poniżej ok. 100 V) może nie wystarczyć do podniesienia pantografu i załączenia WS.",
         "Odczytaj napięcie baterii na ekranie diagnostycznym (oraz w HUD). Powinno wynosić ok. 110 V. Potwierdź klawiszem Enter.",
         "SCR_TFT1", Action::TutConfirm, true, [](const Context& c) { return c.sys.batteryV > 100.f; }, nullptr,
         [](const Context& c) { return f1("Napięcie baterii: %.0f V", c.sys.batteryV); }, nullptr},
        {"Podnieś pantograf",
         "Pantograf odbiera napięcie 3 kV DC z sieci trakcyjnej. Podnosi go siłownik pneumatyczny - potrzeba min. 4 bar w zbiorniku "
         "pantografu; gdy powietrza brak, najpierw pompuje sprężarka pomocnicza zasilana z baterii.",
         "Naciśnij przycisk »Pantograf - podnieś« i poczekaj, aż ślizgacz dotknie przewodu jezdnego (ok. 7 s).", "PantografGora",
         Action::PantoUp, false, [](const Context& c) { return c.sys.pantoContact(); },
         [](Context& c) { if (!c.sys.anyPantoUp()) perform(c, Action::PantoUp); },
         [](const Context& c) {
             if (!c.sys.anyPantoUp()) return f1("Zbiornik pantografu: %.1f bar", c.sys.panAir);
             if (c.sys.auxCompressor && c.sys.panAir < 4.f) return f1("Sprężarka pomocnicza pompuje: %.1f / 4.0 bar", c.sys.panAir);
             float t = std::max(c.sys.panto[0].travel, c.sys.panto[1].travel);
             return f1("Podnoszenie pantografu: %.0f %%", t * 100.0);
         },
         [](const Context& c) {
             if (c.sys.auxCompressor && c.sys.panAir < 4.f) return c.sys.panAir / 4.f;
             return std::max(c.sys.panto[0].travel, c.sys.panto[1].travel);
         }},
        {"Sprawdź napięcie sieci",
         "Woltomierz sieci potwierdza, że w przewodzie jest napięcie (nominalnie 3 kV, w praktyce 2,7-3,6 kV). Bez napięcia "
         "nie wolno załączać wyłącznika szybkiego.",
         "Odczytaj woltomierz sieci trakcyjnej: ok. 3,2 kV. Potwierdź klawiszem Enter.", "IND_Napiecie", Action::TutConfirm, true,
         [](const Context& c) { return c.sys.lineVoltage > 2700.f; }, nullptr,
         [](const Context& c) { return f1("Napięcie sieci: %.2f kV", c.sys.lineVoltage / 1000.0); }, nullptr},
        {"Załącz wyłącznik szybki (WS)",
         "WS łączy pantograf z obwodami głównymi (falowniki trakcyjne, przetwornica). Chroni je przed zwarciem i przeciążeniem "
         "- przy przetężeniu wybija się samoczynnie. Załączać tylko przy nastawniku w pozycji 0.",
         "Naciśnij przycisk »WS - załącz«.", "WSZal", Action::WsOn, false, [](const Context& c) { return c.sys.ws; },
         [](Context& c) { if (!c.sys.ws) perform(c, Action::WsOn); }, nullptr, nullptr},
        {"Uruchom przetwornicę",
         "Przetwornica statyczna zamienia 3 kV DC na 3x400 V AC i 110 V DC: zasila sprężarkę, wentylatory, klimatyzację i "
         "ładuje baterię.",
         "Naciśnij przycisk »Przetwornica« i poczekaj na rozruch (ok. 4 s).", "Przetwornica", Action::Converter, false,
         [](const Context& c) { return c.sys.converterOn; },
         [](Context& c) { if (!c.sys.converterCmd) perform(c, Action::Converter); },
         [](const Context& c) {
             return c.sys.converterOn ? std::string("Przetwornica pracuje") : f1("Rozruch przetwornicy: %.1f s", c.sys.converterT);
         },
         [](const Context& c) { return c.sys.converterOn ? 1.f : c.sys.converterT / 3.5f; }},
        {"Sprężarka - napełnij zbiornik główny",
         "Sprężone powietrze zasila hamulce, zawieszenie pneumatyczne i hamulec postojowy. Regulator utrzymuje 8,5-10 bar w "
         "zbiorniku głównym (ZG).",
         "Załącz sprężarkę główną i poczekaj, aż ciśnienie w ZG przekroczy 8,5 bar.", "Sprezarka", Action::Compressor, false,
         [](const Context& c) { return c.sys.compressorCmd && c.sys.mainRes >= 8.5f; },
         [](Context& c) { if (!c.sys.compressorCmd) perform(c, Action::Compressor); },
         [](const Context& c) { return f1("Zbiornik główny ZG: %.1f / 8.5 bar", c.sys.mainRes); },
         [](const Context& c) { return c.sys.mainRes / 8.5f; }},
        {"Włącz światła czołowe",
         "Pociąg w ruchu musi mieć sygnał Pc1 (trzy białe światła z przodu) i sygnał końca pociągu Pc5 (czerwone z tyłu) - "
         "sterownik ustawia je automatycznie wg aktywnej kabiny.",
         "Ustaw przełącznik świateł na »dzienne« (w nocy: drugi raz - »drogowe«).", "Swiatla", Action::Lights, false,
         [](const Context& c) { return c.sys.lights != sim::Lights::Off; },
         [](Context& c) { if (c.sys.lights == sim::Lights::Off) perform(c, Action::Lights); }, nullptr, nullptr},
        {"Kierunek jazdy: przód",
         "Nastawnik kierunkowy ustala kolejność faz falowników - w którą stronę silniki będą ciągnąć. W pozycji 0 jazda jest "
         "zablokowana.",
         "Przestaw nastawnik kierunkowy w pozycję »przód«.", "Kierunek", Action::DirFwd, false,
         [](const Context& c) { return c.sys.direction == 1; },
         [](Context& c) {
             while (c.sys.direction < 1 && c.sys.cabActive()) {
                 int d = c.sys.direction;
                 perform(c, Action::DirFwd);
                 if (c.sys.direction == d) break;
             }
         },
         nullptr, nullptr},
        {"Odhamuj hamulec postojowy",
         "Hamulec postojowy jest sprężynowy: sprężyny hamują zawsze, a powietrze (min. 5 bar) je ściska i luzuje hamulec. Z "
         "zahamowanym postojowym jazda jest zablokowana.",
         "Naciśnij przycisk hamulca postojowego - czerwona lampka zgaśnie.", "HamPostojowy", Action::Parking, false,
         [](const Context& c) { return !c.sys.parkingApplied && c.sys.parkingAnim < 0.5f; },
         [](Context& c) { if (c.sys.parkingApplied) perform(c, Action::Parking); },
         [](const Context& c) {
             return std::string("Hamulec postojowy: ") + (c.sys.parkingApplied ? "ZAHAMOWANY" : "odhamowany") +
                    f1("   ZG: %.1f bar", c.sys.mainRes);
         },
         nullptr},
        {"Zawór hamulca: jazda, PG 5 bar",
         "Hamulec zespolony działa odwrotnie: spadek ciśnienia w przewodzie głównym (PG) hamuje pociąg. W pozycji »Jazda« kurek "
         "utrzymuje 5,0 bar - hamulce są wyluzowane, a zbiorniki pomocnicze naładowane.",
         "Przestaw kurek maszynisty z »Odcięcia« w pozycję »Jazda« i poczekaj, aż PG osiągnie 5 bar, a cylindry (CH) się "
         "wyluzują.",
         "ZaworHamulca", Action::BrakeLess, false,
         [](const Context& c) { return c.sys.valve == sim::VP_Jazda && c.sys.brakePipe >= 4.9f && c.sys.cylAuto < 0.3f; },
         [](Context& c) { c.sys.valveSet(sim::VP_Jazda); c.vis.press("ZaworHamulca", c.sys.activeCab); },
         [](const Context& c) { return f2("PG: %.2f / 5.0 bar    CH: %.1f bar", c.sys.brakePipe, c.sys.brakeCyl); },
         [](const Context& c) { return c.sys.brakePipe / 5.f; }},
        {"Zamknij drzwi",
         "Pętla bezpieczeństwa drzwi: dopóki choć jedne drzwi nie są zamknięte i zablokowane, napęd jest odcięty (blokada "
         "drzwiowa).",
         "Naciśnij »Drzwi - zamknij«. Zabrzmi sygnał ostrzegawczy, drzwi zamkną się w ok. 3 s.", "DrzwiZamknij", Action::DoorsClose,
         false, [](const Context& c) { return c.sys.doorsClosedLocked() && !c.sys.doorsClosing; },
         [](Context& c) { if (!c.sys.doorsClosedLocked() && !c.sys.doorsClosing) perform(c, Action::DoorsClose); }, nullptr,
         nullptr},
        {"Test czuwaka",
         "Czuwak aktywny (CA) co ok. 60 s jazdy zapala lampkę, potem włącza buczek; brak reakcji w 5 s = hamowanie nagłe. Przed "
         "jazdą sprawdza się, czy sygnalizacja działa.",
         "Naciśnij przycisk czuwaka - lampka i buczek potwierdzą sprawność.", "Czuwak", Action::Vigilance, false,
         [](const Context& c) { return c.sys.vigilanceTested; },
         [](Context& c) { if (!c.sys.vigilanceTested) perform(c, Action::Vigilance); }, nullptr, nullptr},
        {"Ruszaj: nastawnik na jazdę",
         "Nastawnik zadaje siłę pociągową (8 pozycji). Ruszaj łagodnie: 2-3 pozycja, potem więcej. Regulator ogranicza "
         "szarpnięcie i poślizg kół.",
         "Przesuń nastawnik od siebie (strzałka w górę lub A) na 2-3 pozycję i ruszaj. Pociąg przyspiesza do 1,2 m/s².", "Nastawnik", Action::CtrlUp,
         false, [](const Context& c) { return c.dyn.speedKmh() > 5.f; },
         [](Context& c) { if (c.sys.controller < 3) c.sys.controllerSet(3); },
         [](const Context& c) {
             const char* why = c.sys.tractionBlock();
             if (c.sys.controller > 0 && why) return std::string("Blokada jazdy: ") + why;
             return f2("Nastawnik: %+.0f    Prędkość: %.0f km/h", double(c.sys.controller), c.dyn.speedKmh());
         },
         nullptr},
        {"Jedź i zatrzymaj się przy W4",
         "Wskaźnik W4 przy peronie oznacza miejsce zatrzymania czoła pociągu. Hamowanie zaczynaj odpowiednio wcześnie: ER75 "
         "hamuje służbowo ok. 1 m/s² - z 100 km/h potrzeba ok. 400 m.",
         "Utrzymuj prędkość poniżej ograniczenia, co ~60 s potwierdzaj czuwak (Spacja). Przed stacją hamuj nastawnikiem do siebie "
         "(strzałka w dół lub D: hamowanie ED+EP) i zatrzymaj czoło przy W4.",
         "Nastawnik", Action::CtrlDown, false,
         [](const Context& c) {
             return c.route.station >= 0 && c.dyn.speedKmh() < 0.3f && std::abs(c.route.stationDist) < 15.f;
         },
         nullptr,
         [](const Context& c) {
             if (c.route.station < 0) return std::string("Brak stacji przed pociągiem");
             const auto& st = c.world.track().stations()[size_t(c.route.station)];
             return f2("Do W4: %.0f m    Ograniczenie: %.0f km/h", c.route.stationDist, c.route.limitKmh) + "\n" + st.name;
         },
         nullptr},
    };
    // --- Vectron: rozruch lokomotywy (inny niz EZT) ---
    stepsLoco_ = {
        steps_[0], steps_[1],
        {"Uruchomienie systemów",
         "Po załączeniu baterii startują komputery sterujące, wyświetlacze i radio - dopiero potem pulpit przyjmie polecenia.",
         "Poczekaj, aż systemy lokomotywy się uruchomią.", nullptr, Action::Count, false,
         [](const Context& c) { return c.sys.bootDone(); }, nullptr,
         [](const Context& c) { return f1("Uruchamianie systemów: %.0f %%", 100.0 * std::max(0.f, c.sys.bootT) / sim::kLocoBootS); },
         [](const Context& c) { return std::max(0.f, c.sys.bootT) / sim::kLocoBootS; }},
        steps_[2],
        {"Wybierz system zasilania DC 3 kV",
         "Vectron jeździ pod różnymi napięciami - przed podniesieniem pantografu trzeba wybrać system, żeby lokomotywa użyła pantografu DC.",
         "Wybierz system zasilania DC 3 kV (PL).", nullptr, Action::Converter, false,
         [](const Context& c) { return c.sys.powerSys == 1; },
         [](Context& c) { if (c.sys.powerSys == 0) perform(c, Action::Converter); }, nullptr, nullptr},
        steps_[4], steps_[6],
        {"Przetwornice i wentylatory",
         "Po załączeniu wyłącznika lokomotywa sama uruchamia przetwornice pomocnicze, wentylatory silników trakcyjnych i sprężarkę.",
         "Poczekaj na rozruch przetwornic pomocniczych.", nullptr, Action::Count, false,
         [](const Context& c) { return c.sys.converterOn; }, nullptr, nullptr, nullptr},
        {"Sprężarka napełnia zbiornik główny",
         "Do odhamowania hamulca sprężynowego potrzeba min. 5 bar w zbiorniku głównym.",
         "Poczekaj, aż ciśnienie w ZG wzrośnie.", nullptr, Action::Count, false,
         [](const Context& c) { return c.sys.mainRes >= 6.f; }, nullptr,
         [](const Context& c) { return f1("Zbiornik główny: %.1f bar", c.sys.mainRes); }, nullptr},
        steps_[9], steps_[10], steps_[11], steps_[12], steps_[14],
    };
}

void Tutorial::start(Context& c) {
    active_ = true;
    finished_ = false;
    step_ = 0;
    totalT_ = 0.f;
    c.showTutorial = true;
    enterStep(c);
}

void Tutorial::stop(Context& c) {
    active_ = false;
    c.showTutorial = false;
    c.vis.setHighlight(-1, 0.f);
}

void Tutorial::setStep(int s) {
    step_ = std::clamp(s, 0, stepCount() - 1);
    stepT_ = 0.f;
    doneT_ = -1.f;
    confirmed_ = false;
    nudged_ = false;
    review_ = false;
}

void Tutorial::enterStep(Context& c) {
    stepT_ = 0.f;
    doneT_ = -1.f;
    confirmed_ = false;
    nudged_ = false;
    (void)c;
}

void Tutorial::skip(Context& c) {
    if (!active_ || finished_) return;
    const TutStep& s = steps_[size_t(step_)];
    if (s.autoDo) s.autoDo(c);
    if (step_ + 1 >= stepCount()) {
        finished_ = true;
    } else {
        ++step_;
        review_ = false;
        enterStep(c);
    }
}

void Tutorial::back() {
    if (!active_) return;
    finished_ = false;
    if (step_ > 0) --step_;
    stepT_ = 0.f;
    doneT_ = -1.f;
    confirmed_ = false;
    nudged_ = false;
    review_ = true;
}

const std::vector<TutStep>& Tutorial::qsSteps() const { return sim::veh().loco ? stepsLoco_ : steps_; }

void Tutorial::startQuick(Context& c) {
    if (c.dyn.speedKmh() > 1.f) {
        c.toast("Szybki rozruch tylko na postoju", sim::MsgLevel::Warn);
        return;
    }
    qs_ = 1;  // krok 0 (wejscie do kabiny) pomijamy - mozna ogladac z zewnatrz
    qsT_ = 0.f;
    qsActed_ = false;
    c.toast("Szybki rozruch - automatyczne uruchomienie zespołu", sim::MsgLevel::Ok);
}

void Tutorial::update(Context& c, float dt) {
    int hl = -1;
    // --- szybki rozruch ---
    if (qs_ >= 0) {
        c.pneumaticSpeedup = 6.f;
        const int last = qsLast();  // do testu czuwaka wlacznie
        const TutStep& s = qsSteps()[size_t(qs_)];
        qsT_ += dt;
        if (s.ctl) hl = c.vis.controlNode(s.ctl, c.sys.activeCab);
        bool ok = s.observe ? qsT_ > 0.7f : (s.done && s.done(c));
        if (!ok && !qsActed_ && qsT_ > 0.45f) {
            if (s.autoDo) s.autoDo(c);
            qsActed_ = true;
            if (s.title == steps_[9].title && (c.settings.timeOfDay < 6.5f || c.settings.timeOfDay > 19.f) &&
                c.sys.lights == sim::Lights::Day)
                perform(c, Action::Lights);
        }
        if (ok && qsT_ > 0.6f) {
            ++qs_;
            qsT_ = 0.f;
            qsActed_ = false;
            if (qs_ > last) {
                qs_ = -1;
                c.pneumaticSpeedup = 1.f;
                c.toast("Szybki rozruch zakończony - nastawnik w górę (strzałka w górę / A), aby ruszyć", sim::MsgLevel::Ok);
                if (active_ && step_ <= last) {
                    step_ = last + 1;
                    enterStep(c);
                }
            }
        } else if (qsT_ > 45.f) {
            c.toast(std::string("Szybki rozruch przerwany na kroku: ") + s.title, sim::MsgLevel::Alarm);
            qs_ = -1;
            c.pneumaticSpeedup = 1.f;
        }
    }
    // --- poradnik ---
    if (active_ && !finished_) {
        totalT_ += dt;
        stepT_ += dt;
        const TutStep& s = steps_[size_t(step_)];
        if (qs_ < 0 && s.ctl) hl = c.vis.controlNode(s.ctl, c.sys.activeCab);
        bool ok = s.done ? s.done(c) : true;
        if (s.observe) ok = ok && confirmed_;
        if (review_) {
            if (confirmed_) {
                review_ = false;
                if (step_ + 1 < stepCount()) {
                    ++step_;
                    enterStep(c);
                }
            }
        } else if (doneT_ < 0.f && ok && qs_ < 0) {
            doneT_ = 0.f;
            if (step_ == stepCount() - 1 && c.route.station >= 0) stopError_ = c.route.stationDist;
        }
        if (doneT_ >= 0.f) {
            doneT_ += dt;
            if (doneT_ > 1.1f) {
                if (step_ + 1 >= stepCount()) {
                    finished_ = true;
                    LOGI("Poradnik ukonczony: zatrzymanie %.1f m od W4, czas %.0f s", double(stopError_), double(totalT_));
                    c.toast("Poradnik ukończony - gratulacje!", sim::MsgLevel::Ok);
                }
                else {
                    ++step_;
                    enterStep(c);
                }
            }
        }
        // kamera: delikatny obrot w strone sterownika, jesli poza ekranem
        if (!nudged_ && stepT_ > 0.4f && hl >= 0 && c.cabView()) {
            glm::vec3 p = c.vis.nodeCenter(hl);
            if (!c.cam.onScreen(p, 0.82f)) c.cam.nudgeToward(p, c.vis, c.sys.activeCab);
            nudged_ = true;
        }
    }
    c.vis.setHighlight(hl, 1.0f);
    c.targetKey.clear();
    if (hl >= 0) {
        const TutStep& s = qs_ >= 0 ? qsSteps()[size_t(qs_)] : steps_[size_t(step_)];
        if (s.action != Action::Count) c.targetKey = comboName(binding(s.action, 0));
    }
}

void Tutorial::ui(Context& c) {
    if (qs_ >= 0) {
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        float w = 460.f, x = io.DisplaySize.x * 0.5f - w * 0.5f, y = 70.f;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 58.f), IM_COL32(12, 16, 20, 225), 10.f);
        dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + 58.f), IM_COL32(240, 192, 0, 160), 10.f, 0, 1.5f);
        dl->AddText(ui::font(1), 16.f, ImVec2(x + 14, y + 8), IM_COL32(240, 192, 0, 255), "SZYBKI ROZRUCH");
        char b[160];
        std::snprintf(b, sizeof(b), "%d/%d  %s", qs_, qsLast(), qsSteps()[size_t(qs_)].title);
        dl->AddText(ui::font(0), 17.f, ImVec2(x + 150, y + 8), IM_COL32(235, 238, 240, 255), b);
        float p = float(qs_ - 1) / float(qsLast());
        dl->AddRectFilled(ImVec2(x + 14, y + 38), ImVec2(x + w - 14, y + 46), IM_COL32(255, 255, 255, 30), 4.f);
        dl->AddRectFilled(ImVec2(x + 14, y + 38), ImVec2(x + 14 + (w - 28) * p, y + 46), IM_COL32(240, 192, 0, 255), 4.f);
    }
    if (!active_ || !c.showTutorial) return;
    ImGuiIO& io = ImGui::GetIO();
    const float W = 452.f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - W - 16.f, 16.f), ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(W, 0), ImVec2(W, std::max(200.f, io.DisplaySize.y - 16.f - 282.f)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.045f, 0.06f, 0.07f, 0.93f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.94f, 0.75f, 0.f, 0.55f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav |
                          ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                          ImGuiWindowFlags_NoScrollbar;
    if (ImGui::Begin("##poradnik", nullptr, fl)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        dl->AddRectFilled(wp, ImVec2(wp.x + 5.f, wp.y + ImGui::GetWindowHeight()), IM_COL32(240, 192, 0, 255), 12.f,
                          ImDrawFlags_RoundCornersLeft);
        ImGui::PushFont(ui::font(1));
        ImGui::TextColored(ImVec4(0.94f, 0.75f, 0.f, 1.f), "PORADNIK: URUCHOMIENIE ER75");
        ImGui::PopFont();
        const int n = stepCount();
        if (finished_) {
            ImGui::Spacing();
            ImGui::PushFont(ui::font(2));
            ImGui::TextUnformatted("Gratulacje!");
            ImGui::PopFont();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 36.f);
            ImGui::TextWrapped("Uruchomiłeś elektryczny zespół trakcyjny ER75 i zatrzymałeś pociąg przy wskaźniku W4.");
            ImGui::Spacing();
            ImGui::Text("Dokładność zatrzymania: %.1f m %s", double(std::abs(stopError_)), stopError_ >= 0.f ? "przed W4" : "za W4");
            ImGui::Text("Czas poradnika: %d min %02d s", int(totalT_) / 60, int(totalT_) % 60);
            ImGui::Spacing();
            ImGui::TextWrapped("Teraz odblokuj drzwi po stronie peronu ([ lewe, ] prawe), a po wymianie pasażerów zamknij je "
                               "(Shift+[) i jedź dalej. Ograniczenia prędkości i semafory widzisz w HUD i na mapie (M).");
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            if (ImGui::Button("Zakończ poradnik", ImVec2(W - 36.f, 34))) stop(c);
        } else {
            const TutStep& s = steps_[size_t(step_)];
            ImGui::SameLine(W - 110.f);
            ImGui::TextDisabled("Krok %d / %d", step_ + 1, n);
            // pasek postepu poradnika
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            float bw = W - 36.f;
            dl->AddRectFilled(p0, ImVec2(p0.x + bw, p0.y + 6), IM_COL32(255, 255, 255, 28), 3.f);
            float pf = (float(step_) + (doneT_ >= 0.f ? 1.f : 0.f)) / float(n);
            dl->AddRectFilled(p0, ImVec2(p0.x + bw * pf, p0.y + 6), IM_COL32(240, 192, 0, 255), 3.f);
            for (int i = 1; i < n; ++i) dl->AddLine(ImVec2(p0.x + bw * float(i) / n, p0.y), ImVec2(p0.x + bw * float(i) / n, p0.y + 6), IM_COL32(10, 12, 14, 255));
            ImGui::Dummy(ImVec2(bw, 10));
            ImGui::PushFont(ui::font(2));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + bw);
            ImGui::TextWrapped("%s", s.title);
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + bw);
            ImGui::PushFont(ui::font(1));
            ImGui::TextColored(ImVec4(0.55f, 0.75f, 0.95f, 1.f), "DLACZEGO?");
            ImGui::PopFont();
            ImGui::TextColored(ImVec4(0.80f, 0.84f, 0.88f, 1.f), "%s", s.why);
            ImGui::Spacing();
            ImGui::PushFont(ui::font(1));
            ImGui::TextColored(ImVec4(0.94f, 0.75f, 0.f, 1.f), "CO ZROBIĆ:");
            ImGui::PopFont();
            ImGui::TextWrapped("%s", s.what);
            ImGui::PopTextWrapPos();
            if (s.action != Action::Count) {
                ImGui::Spacing();
                ImGui::TextUnformatted("Klawisz:");
                ImGui::SameLine();
                std::string hint = keyHint(s.action);
                size_t st = 0;
                bool first = true;
                while (st <= hint.size()) {
                    size_t e = hint.find(" / ", st);
                    std::string part = hint.substr(st, e == std::string::npos ? std::string::npos : e - st);
                    if (!part.empty()) {
                        if (!first) {
                            ImGui::SameLine();
                            ImGui::TextDisabled("lub");
                            ImGui::SameLine();
                        }
                        hud::keyCap(part.c_str());
                        first = false;
                    }
                    if (e == std::string::npos) break;
                    st = e + 3;
                }
                if (s.ctl && s.ctl[0] >= 'A' && s.ctl[0] <= 'Z' && !(s.ctl[0] == 'I' && s.ctl[1] == 'N' && s.ctl[2] == 'D') &&
                    !(s.ctl[0] == 'S' && s.ctl[1] == 'C')) {
                    ImGui::SameLine();
                    ImGui::TextDisabled(" albo kliknij żółty element");
                }
            }
            if (s.status) {
                ImGui::Spacing();
                ImGui::PushFont(ui::font(3));
                ImGui::TextColored(ImVec4(0.6f, 0.95f, 0.65f, 1.f), "%s", s.status(c).c_str());
                ImGui::PopFont();
            }
            if (s.progress) {
                float pr = std::clamp(s.progress(c), 0.f, 1.f);
                ImVec2 q = ImGui::GetCursorScreenPos();
                dl->AddRectFilled(q, ImVec2(q.x + bw, q.y + 8), IM_COL32(255, 255, 255, 25), 4.f);
                dl->AddRectFilled(q, ImVec2(q.x + bw * pr, q.y + 8), IM_COL32(80, 200, 110, 255), 4.f);
                ImGui::Dummy(ImVec2(bw, 12));
            }
            if (doneT_ >= 0.f || review_) {
                ImGui::Spacing();
                ImVec2 q = ImGui::GetCursorScreenPos();
                float a = std::min(1.f, (review_ ? 1.f : doneT_) * 4.f);
                dl->AddRectFilled(q, ImVec2(q.x + bw, q.y + 40), IM_COL32(30, 130, 60, int(200 * a)), 8.f);
                ImVec2 cc(q.x + 22, q.y + 20);
                dl->AddCircleFilled(cc, 13.f, IM_COL32(255, 255, 255, int(255 * a)));
                dl->AddPolyline(std::array<ImVec2, 3>{ImVec2(cc.x - 6, cc.y), ImVec2(cc.x - 1.5f, cc.y + 5), ImVec2(cc.x + 7, cc.y - 5)}.data(), 3,
                                IM_COL32(30, 130, 60, int(255 * a)), 0, 3.f);
                dl->AddText(ui::font(1), 20.f, ImVec2(q.x + 46, q.y + 9), IM_COL32(255, 255, 255, int(255 * a)),
                            review_ ? "Ten krok jest już wykonany" : "Dobrze!");
                ImGui::Dummy(ImVec2(bw, 42));
            }
            ImGui::Spacing();
            float bwid = (bw - 16.f) / 3.f;
            ImGui::BeginDisabled(step_ == 0);
            if (ImGui::Button("« Wstecz", ImVec2(bwid, 30))) back();
            ImGui::EndDisabled();
            ImGui::SameLine();
            bool needOk = s.observe || review_;
            ImGui::BeginDisabled(!needOk);
            if (ImGui::Button(review_ ? "Dalej »" : "OK (Enter)", ImVec2(bwid, 30))) confirm();
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Pomiń »", ImVec2(bwid, 30))) skip(c);
            ImGui::TextDisabled("PgUp / PgDn - krok wstecz / pomiń,  F2 - ukryj");
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

}  // namespace game
