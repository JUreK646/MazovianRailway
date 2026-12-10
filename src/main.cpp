// ER75 Symulator - punkt wejscia (koordynator). Petla: zdarzenia -> gra -> renderer -> UI -> swap.
#include "core/log.h"
#include "core/platform.h"
#include "core/input.h"
#include "game/game.h"
#include "gfx/gl.h"
#include "gfx/renderer.h"
#include "ui/imgui_layer.h"

#include <imgui.h>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
void printHelp() {
    std::printf(
        "Mazovian Railway - symulator EZT ER75 (wlasny silnik)\n"
        "  --width N --height N     rozdzielczosc okna (domyslnie 1600x900)\n"
        "  --fullscreen             pelny ekran\n"
        "  --quality low|medium|high|ultra\n"
        "  --no-vsync               bez synchronizacji pionowej\n"
        "  --assets DIR             katalog zasobow (domyslnie ./assets)\n"
        "  --headless               bez okna (EGL surfaceless) - testy automatyczne\n"
        "  --frames N               zakoncz po N klatkach\n"
        "  --screenshot PLIK.png    zapisz zrzut ekranu w ostatniej klatce\n"
        "  --dt S                   staly krok czasu (np. 0.0333) - powtarzalne testy\n"
        "  --set klucz=wartosc      parametry gry (camera=cab|ext34|free, tutorial=1, time=13.5, ...)\n");
}
}  // namespace

int main(int argc, char** argv) {
    core::PlatformConfig pc;
    game::GameOptions go;
    gfx::Quality quality = gfx::Quality::High;
    int maxFrames = -1;
    float fixedDt = 0.f;
    std::string screenshot;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--help" || a == "-h") { printHelp(); return 0; }
        else if (a == "--width") pc.width = std::atoi(next().c_str());
        else if (a == "--height") pc.height = std::atoi(next().c_str());
        else if (a == "--fullscreen") pc.fullscreen = true;
        else if (a == "--no-vsync") pc.vsync = false;
        else if (a == "--headless") pc.headless = true;
        else if (a == "--frames") maxFrames = std::atoi(next().c_str());
        else if (a == "--screenshot") screenshot = next();
        else if (a == "--dt") fixedDt = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--assets") go.assetsDir = next();
        else if (a == "--quality") {
            std::string q = next();
            quality = q == "low" ? gfx::Quality::Low : q == "medium" ? gfx::Quality::Medium : q == "ultra" ? gfx::Quality::Ultra : gfx::Quality::High;
        } else if (a == "--set") {
            std::string kv = next();
            auto eq = kv.find('=');
            if (eq != std::string::npos) go.params[kv.substr(0, eq)] = kv.substr(eq + 1);
        } else {
            LOGW("Nieznana opcja: %s (uzyj --help)", a.c_str());
        }
    }

    if (!core::platformInit(pc)) return 1;
    gfx::Renderer renderer;
    if (!renderer.init(core::platformWidth(), core::platformHeight(), quality)) return 2;
    if (!ui::imguiInit(go.assetsDir.c_str())) return 3;
    game::Game game;
    if (!game.init(renderer, go)) {
        LOGE("Inicjalizacja gry nie powiodla sie");
        return 4;
    }

    int frame = 0;
    int lastW = core::platformWidth(), lastH = core::platformHeight();
    double last = core::platformTime();
    while (core::platformPumpEvents() && !game.wantsQuit()) {
        double now = core::platformTime();
        float dt = fixedDt > 0.f ? fixedDt : static_cast<float>(now - last);
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        int w = core::platformWidth(), h = core::platformHeight();
        if (w != lastW || h != lastH) {
            renderer.resize(w, h);
            lastW = w;
            lastH = h;
        }

        ui::imguiNewFrame(dt, w, h);
        game.update(dt);
        renderer.beginFrame(game.camera(), game.environment(), dt);
        game.render(renderer);
        renderer.endFrame();
        game.ui();
        ui::imguiRender();

        ++frame;
        bool lastFrame = maxFrames > 0 && frame >= maxFrames;
        if (lastFrame && !screenshot.empty()) renderer.saveScreenshot(screenshot);
        core::platformSwap();
        if (lastFrame) break;
    }

    ui::imguiShutdown();
    renderer.shutdown();
    core::platformShutdown();
    return 0;
}
