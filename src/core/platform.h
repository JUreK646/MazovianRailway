#pragma once
// Warstwa platformy: okno, kontekst OpenGL 4.6 core (EGL), zdarzenia wejscia, czas.
// Implementacja: platform_x11.cpp (Linux, Xlib + EGL). Windows: do dopisania (Win32 + WGL) z tym samym API.
#include <string>

namespace core {

struct PlatformConfig {
    int width = 1600;
    int height = 900;
    bool fullscreen = false;
    bool headless = false;  // bez okna: EGL surfaceless + pbuffer (do automatycznych testow i zrzutow)
    bool vsync = true;
    std::string title = "Mazovian Railway";
};

bool platformInit(const PlatformConfig& cfg);
void platformShutdown();

// Przetwarza zdarzenia systemowe i wypelnia stan wejscia (core/input.h).
// Zwraca false, gdy uzytkownik zamknal okno.
bool platformPumpEvents();
void platformSwap();

int platformWidth();   // rozmiar framebuffera w pikselach
int platformHeight();
bool platformIsHeadless();
bool platformHasFocus();

double platformTime();  // sekundy od startu (monotoniczny zegar)

// Przechwycenie myszy: kursor ukryty, ruch wzgledny (rozgladanie sie w kabinie / kamera swobodna).
void platformSetMouseCaptured(bool captured);
bool platformMouseCaptured();

void platformToggleFullscreen();
void platformSetTitle(const std::string& title);
void platformSetVsync(bool on);

}  // namespace core
