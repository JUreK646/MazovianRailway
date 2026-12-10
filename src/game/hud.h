#pragma once
// HUD (ImGui DrawList, czcionki Noto), pomoc F1, statystyki F3, podpowiedzi, komunikaty, mapa.
#include "game/context.h"

namespace game::hud {

void keyCap(const char* text);  // klawisz w ramce (w oknie ImGui, w linii)
void draw(Context& c, float dt);
float hudScale();  // wspolczynnik skali HUD wzgledem 1600x900
void drawHelp(Context& c);
void drawStats(Context& c);
void drawTooltip(Context& c);
void drawFullMap(Context& c);

}  // namespace game::hud
