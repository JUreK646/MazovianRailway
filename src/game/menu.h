#pragma once
// Ekran startowy (przelot kamery nad skladem), menu pauzy, ustawienia (z lista/zmiana klawiszy).
#include "game/context.h"

namespace game {

enum class MenuResult : uint8_t { None, FreeDrive, Tutorial, Resume, MainMenu, Quit };
MenuResult drawMenu(Context& c, bool paused);
void drawSettings(Context& c);
void menuOpenConfig(Context& c, bool tutorial);  // ekran "Nowa jazda" (sceneria, tabor, warunki, podglad 3D)
bool settingsCapturing();

}  // namespace game
