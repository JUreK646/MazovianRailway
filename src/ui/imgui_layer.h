#pragma once
// Integracja Dear ImGui z wlasna warstwa platformy (core/input) + renderer OpenGL3 z ImGui.
struct ImFont;

namespace ui {
bool imguiInit(const char* assetsDir);
void imguiShutdown();
void imguiNewFrame(float dt, int width, int height);
void imguiRender();
// Czcionki (Noto Sans z polskimi znakami): 0 = normalna, 1 = pogrubiona, 2 = duza pogrubiona, 3 = monospace
ImFont* font(int i);
}  // namespace ui
