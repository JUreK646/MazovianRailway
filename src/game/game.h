#pragma once
// ============================================================================
//  KONTRAKT GRY - wywolywany przez main.cpp (koordynator).
//  Wlasciciel implementacji: agent G3 (src/game/*, src/sim/*).
// ============================================================================
#include "gfx/renderer.h"
#include <map>
#include <memory>
#include <string>

namespace game {

struct GameOptions {
    std::string assetsDir = "assets";
    // Dowolne parametry z linii polecen: --set klucz=wartosc
    // (np. camera=cab|ext34|free, tutorial=1, time=13.5, autostart=1, s=120) - do testow i zrzutow.
    std::map<std::string, std::string> params;
    std::string param(const std::string& k, const std::string& def = "") const {
        auto it = params.find(k);
        return it == params.end() ? def : it->second;
    }
};

class Game {
public:
    Game();
    ~Game();
    bool init(gfx::Renderer& r, const GameOptions& opt);
    void update(float dt);                 // logika, symulacja, wejscie
    void render(gfx::Renderer& r);         // wysyla rysowanie sceny (miedzy beginFrame/endFrame)
    void ui();                             // ImGui: HUD, poradnik, menu (po endFrame)
    const gfx::Camera& camera() const;
    gfx::Environment environment() const;
    bool wantsQuit() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}  // namespace game
