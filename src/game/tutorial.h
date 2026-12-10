#pragma once
// Poradnik "Uruchomienie ER75" (krok po kroku, podswietlenie sterownika na zolto)
// oraz "Szybki rozruch" (Ctrl+Shift+S) wykonujacy te same kroki automatycznie.
#include "game/context.h"

#include <functional>
#include <string>
#include <vector>

namespace game {

struct TutStep {
    const char* title;
    const char* why;     // dlaczego (prawdziwy powod)
    const char* what;    // co zrobic
    const char* ctl;     // sterownik do podswietlenia (CTL_<ctl>_A/B, albo IND_/SCR_...) lub nullptr
    Action action;       // klawisz (Action::Count = brak)
    bool observe;        // krok obserwacyjny - potwierdzenie Enter
    std::function<bool(const Context&)> done;
    std::function<void(Context&)> autoDo;
    std::function<std::string(const Context&)> status;
    std::function<float(const Context&)> progress;  // 0..1 lub <0 (brak paska)
};

class Tutorial {
public:
    Tutorial();
    void start(Context& c);
    void stop(Context& c);
    bool active() const { return active_; }
    int stepIndex() const { return step_; }
    int stepCount() const { return int(steps_.size()); }
    void setStep(int s);
    void update(Context& c, float dt);
    void ui(Context& c);
    void skip(Context& c);
    void back();
    void confirm() { confirmed_ = true; }

    void startQuick(Context& c);
    bool quickRunning() const { return qs_ >= 0; }

private:
    void enterStep(Context& c);
    std::vector<TutStep> steps_;
    std::vector<TutStep> stepsLoco_;  // szybki rozruch lokomotywy (Vectron)
    const std::vector<TutStep>& qsSteps() const;
    int qsLast() const { return int(qsSteps().size()) - 1; }
    bool active_ = false;
    int step_ = 0;
    float stepT_ = 0.f;
    float doneT_ = -1.f;   // >=0: krok zaliczony, pokazujemy "Dobrze!"
    bool review_ = false;  // krok cofniety - bez automatycznego przejscia
    bool confirmed_ = false;
    bool nudged_ = false;
    float totalT_ = 0.f;
    float stopError_ = 0.f;
    bool finished_ = false;
    // szybki rozruch
    int qs_ = -1;
    float qsT_ = 0.f;
    bool qsActed_ = false;
};

}  // namespace game
