#include "ui/imgui_layer.h"
#include "core/input.h"
#include "core/log.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <string>

namespace ui {
namespace {
ImFont* g_fonts[4] = {};

ImGuiKey mapKey(core::Key k) {
    using core::Key;
    if (k >= Key::A && k <= Key::Z) return static_cast<ImGuiKey>(ImGuiKey_A + (int(k) - int(Key::A)));
    if (k >= Key::Num0 && k <= Key::Num9) return static_cast<ImGuiKey>(ImGuiKey_0 + (int(k) - int(Key::Num0)));
    if (k >= Key::F1 && k <= Key::F12) return static_cast<ImGuiKey>(ImGuiKey_F1 + (int(k) - int(Key::F1)));
    if (k >= Key::KP0 && k <= Key::KP9) return static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (int(k) - int(Key::KP0)));
    switch (k) {
        case Key::Escape: return ImGuiKey_Escape;
        case Key::Enter: return ImGuiKey_Enter;
        case Key::Tab: return ImGuiKey_Tab;
        case Key::Backspace: return ImGuiKey_Backspace;
        case Key::Space: return ImGuiKey_Space;
        case Key::Left: return ImGuiKey_LeftArrow;
        case Key::Right: return ImGuiKey_RightArrow;
        case Key::Up: return ImGuiKey_UpArrow;
        case Key::Down: return ImGuiKey_DownArrow;
        case Key::PageUp: return ImGuiKey_PageUp;
        case Key::PageDown: return ImGuiKey_PageDown;
        case Key::Home: return ImGuiKey_Home;
        case Key::End: return ImGuiKey_End;
        case Key::Insert: return ImGuiKey_Insert;
        case Key::Delete: return ImGuiKey_Delete;
        case Key::LShift: return ImGuiKey_LeftShift;
        case Key::RShift: return ImGuiKey_RightShift;
        case Key::LCtrl: return ImGuiKey_LeftCtrl;
        case Key::RCtrl: return ImGuiKey_RightCtrl;
        case Key::LAlt: return ImGuiKey_LeftAlt;
        case Key::RAlt: return ImGuiKey_RightAlt;
        case Key::Minus: return ImGuiKey_Minus;
        case Key::Equal: return ImGuiKey_Equal;
        case Key::LeftBracket: return ImGuiKey_LeftBracket;
        case Key::RightBracket: return ImGuiKey_RightBracket;
        case Key::Semicolon: return ImGuiKey_Semicolon;
        case Key::Apostrophe: return ImGuiKey_Apostrophe;
        case Key::Comma: return ImGuiKey_Comma;
        case Key::Period: return ImGuiKey_Period;
        case Key::Slash: return ImGuiKey_Slash;
        case Key::Backslash: return ImGuiKey_Backslash;
        case Key::Grave: return ImGuiKey_GraveAccent;
        case Key::KPAdd: return ImGuiKey_KeypadAdd;
        case Key::KPSubtract: return ImGuiKey_KeypadSubtract;
        case Key::KPMultiply: return ImGuiKey_KeypadMultiply;
        case Key::KPDivide: return ImGuiKey_KeypadDivide;
        case Key::KPEnter: return ImGuiKey_KeypadEnter;
        case Key::KPDecimal: return ImGuiKey_KeypadDecimal;
        default: return ImGuiKey_None;
    }
}

void applyStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 8.f;
    s.FrameRounding = 5.f;
    s.GrabRounding = 5.f;
    s.PopupRounding = 6.f;
    s.ScrollbarRounding = 6.f;
    s.WindowBorderSize = 1.f;
    s.WindowPadding = ImVec2(14, 12);
    s.FramePadding = ImVec2(8, 5);
    s.ItemSpacing = ImVec2(8, 7);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.07f, 0.08f, 0.88f);
    c[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.32f, 0.16f, 0.95f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.12f, 0.45f, 0.22f, 1.f);
    c[ImGuiCol_Border] = ImVec4(0.28f, 0.66f, 0.24f, 0.45f);
    c[ImGuiCol_Button] = ImVec4(0.15f, 0.45f, 0.22f, 0.85f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.60f, 0.30f, 1.f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.94f, 0.75f, 0.0f, 1.f);
    c[ImGuiCol_Header] = ImVec4(0.15f, 0.45f, 0.22f, 0.6f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.60f, 0.30f, 0.8f);
    c[ImGuiCol_CheckMark] = ImVec4(0.94f, 0.75f, 0.0f, 1.f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.94f, 0.75f, 0.0f, 1.f);
    c[ImGuiCol_PlotHistogram] = ImVec4(0.94f, 0.75f, 0.0f, 1.f);
}
}  // namespace

bool imguiInit(const char* assetsDir) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.BackendPlatformName = "er75_x11";

    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x0100, 0x017F, 0x2000, 0x206F, 0x2190, 0x21FF, 0x25A0, 0x25FF, 0};
    std::string dir = assetsDir;
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    g_fonts[0] = io.Fonts->AddFontFromFileTTF((dir + "/fonts/NotoSans-Regular.ttf").c_str(), 18.f, &cfg, ranges);
    g_fonts[1] = io.Fonts->AddFontFromFileTTF((dir + "/fonts/NotoSans-Bold.ttf").c_str(), 18.f, &cfg, ranges);
    g_fonts[2] = io.Fonts->AddFontFromFileTTF((dir + "/fonts/NotoSans-Bold.ttf").c_str(), 30.f, &cfg, ranges);
    g_fonts[3] = io.Fonts->AddFontFromFileTTF((dir + "/fonts/NotoSansMono-Regular.ttf").c_str(), 17.f, &cfg, ranges);
    for (auto& f : g_fonts)
        if (!f) {
            LOGW("Brak czcionek w %s/fonts - uzywam domyslnej ImGui", assetsDir);
            f = io.Fonts->AddFontDefault();
        }
    applyStyle();
    if (!ImGui_ImplOpenGL3_Init("#version 460 core")) {
        LOGE("ImGui_ImplOpenGL3_Init nie powiodlo sie");
        return false;
    }
    return true;
}

void imguiShutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext();
}

void imguiNewFrame(float dt, int width, int height) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(width), float(height));
    io.DeltaTime = dt > 0.f ? dt : 1.f / 60.f;
    for (const core::InputEvent& e : core::inputEvents()) {
        switch (e.type) {
            case core::InputEvent::Type::Key: {
                ImGuiKey k = mapKey(e.key);
                if (k != ImGuiKey_None) io.AddKeyEvent(k, e.down);
                if (e.key == core::Key::LCtrl || e.key == core::Key::RCtrl) io.AddKeyEvent(ImGuiMod_Ctrl, core::ctrlDown());
                if (e.key == core::Key::LShift || e.key == core::Key::RShift) io.AddKeyEvent(ImGuiMod_Shift, core::shiftDown());
                if (e.key == core::Key::LAlt || e.key == core::Key::RAlt) io.AddKeyEvent(ImGuiMod_Alt, core::altDown());
                break;
            }
            case core::InputEvent::Type::Char: io.AddInputCharacter(e.codepoint); break;
            case core::InputEvent::Type::MouseButton: io.AddMouseButtonEvent(int(e.button) == 0 ? 0 : int(e.button) == 1 ? 1 : 2, e.down); break;
            case core::InputEvent::Type::MouseMove: io.AddMousePosEvent(e.x, e.y); break;
            case core::InputEvent::Type::Wheel: io.AddMouseWheelEvent(0.f, e.y); break;
            case core::InputEvent::Type::Focus: io.AddFocusEvent(e.down); break;
        }
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    core::setUiCapture(io.WantCaptureKeyboard, io.WantCaptureMouse);
}

void imguiRender() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

ImFont* font(int i) { return (i >= 0 && i < 4) ? g_fonts[i] : nullptr; }

}  // namespace ui
