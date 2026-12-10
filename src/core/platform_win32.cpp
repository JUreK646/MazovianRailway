// ============================================================================
//  Platforma Windows: okno Win32 + kontekst WGL (OpenGL 4.6 core), klawiatura (VK + WM_CHAR, polskie znaki),
//  mysz (surowe wejscie przy przechwyceniu - rozgladanie sie), pelny ekran bez ramki, VSync, zegar QPC.
//  Odpowiednik platform_x11.cpp - ten sam interfejs core/platform.h.
// ============================================================================
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>

#include "core/input.h"
#include "core/log.h"
#include "core/platform.h"
#include "gfx/gl.h"

#include <algorithm>
#include <string>

namespace core {

namespace {
// WGL_ARB_create_context / WGL_EXT_swap_control
constexpr int WGL_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
constexpr int WGL_CONTEXT_MINOR_VERSION_ARB = 0x2092;
constexpr int WGL_CONTEXT_FLAGS_ARB = 0x2094;
constexpr int WGL_CONTEXT_PROFILE_MASK_ARB = 0x9126;
constexpr int WGL_CONTEXT_CORE_PROFILE_BIT_ARB = 0x00000001;
using PFNCreateCtx = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
using PFNSwapInterval = BOOL(WINAPI*)(int);

struct State {
    HINSTANCE inst = nullptr;
    HWND wnd = nullptr;
    HDC dc = nullptr;
    HGLRC rc = nullptr;
    HMODULE gl32 = nullptr;
    PFNSwapInterval swapInterval = nullptr;
    int width = 1600, height = 900;
    bool headless = false, focused = true, quit = false, captured = false, fullscreen = false;
    float lastX = 0.f, lastY = 0.f;
    bool haveLast = false;
    WINDOWPLACEMENT prevPlace{sizeof(WINDOWPLACEMENT)};
    LONG prevStyle = 0;
    LARGE_INTEGER t0{}, freq{};
    wchar_t pendingHigh = 0;  // UTF-16: pierwsza polowa pary zastepczej
} g;

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
    return w;
}

void* getProc(const char* name) {
    void* p = reinterpret_cast<void*>(wglGetProcAddress(name));
    const intptr_t v = reinterpret_cast<intptr_t>(p);
    if (v == 0 || v == 1 || v == 2 || v == 3 || v == -1) p = reinterpret_cast<void*>(GetProcAddress(g.gl32, name));
    return p;
}

Key mapVk(WPARAM vk, LPARAM lp) {
    const bool ext = (lp >> 24) & 1;
    const UINT scan = (lp >> 16) & 0xFF;
    if (vk >= 'A' && vk <= 'Z') return static_cast<Key>(static_cast<int>(Key::A) + int(vk - 'A'));
    if (vk >= '0' && vk <= '9') return static_cast<Key>(static_cast<int>(Key::Num0) + int(vk - '0'));
    if (vk >= VK_F1 && vk <= VK_F12) return static_cast<Key>(static_cast<int>(Key::F1) + int(vk - VK_F1));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return static_cast<Key>(static_cast<int>(Key::KP0) + int(vk - VK_NUMPAD0));
    switch (vk) {
        case VK_ESCAPE: return Key::Escape;
        case VK_RETURN: return ext ? Key::KPEnter : Key::Enter;
        case VK_TAB: return Key::Tab;
        case VK_BACK: return Key::Backspace;
        case VK_SPACE: return Key::Space;
        case VK_LEFT: return Key::Left;
        case VK_RIGHT: return Key::Right;
        case VK_UP: return Key::Up;
        case VK_DOWN: return Key::Down;
        case VK_PRIOR: return Key::PageUp;
        case VK_NEXT: return Key::PageDown;
        case VK_HOME: return Key::Home;
        case VK_END: return Key::End;
        case VK_INSERT: return Key::Insert;
        case VK_DELETE: return Key::Delete;
        case VK_SHIFT: return scan == 0x36 ? Key::RShift : Key::LShift;
        case VK_CONTROL: return ext ? Key::RCtrl : Key::LCtrl;
        case VK_MENU: return ext ? Key::RAlt : Key::LAlt;
        case VK_OEM_MINUS: return Key::Minus;
        case VK_OEM_PLUS: return Key::Equal;
        case VK_OEM_4: return Key::LeftBracket;
        case VK_OEM_6: return Key::RightBracket;
        case VK_OEM_1: return Key::Semicolon;
        case VK_OEM_7: return Key::Apostrophe;
        case VK_OEM_COMMA: return Key::Comma;
        case VK_OEM_PERIOD: return Key::Period;
        case VK_OEM_2: return Key::Slash;
        case VK_OEM_5: return Key::Backslash;
        case VK_OEM_3: return Key::Grave;
        case VK_ADD: return Key::KPAdd;
        case VK_SUBTRACT: return Key::KPSubtract;
        case VK_MULTIPLY: return Key::KPMultiply;
        case VK_DIVIDE: return Key::KPDivide;
        case VK_DECIMAL: return Key::KPDecimal;
        default: return Key::Unknown;
    }
}

void applyCapture() {
    if (!g.wnd) return;
    if (g.captured && g.focused) {
        RECT rc;
        GetClientRect(g.wnd, &rc);
        POINT a{rc.left, rc.top}, b{rc.right, rc.bottom};
        ClientToScreen(g.wnd, &a);
        ClientToScreen(g.wnd, &b);
        RECT clip{a.x, a.y, b.x, b.y};
        ClipCursor(&clip);
        while (ShowCursor(FALSE) >= 0) {}
    } else {
        ClipCursor(nullptr);
        while (ShowCursor(TRUE) < 0) {}
    }
}

LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE: g.quit = true; return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) g.width = std::max(1, int(LOWORD(lp))), g.height = std::max(1, int(HIWORD(lp)));
            return 0;
        case WM_SETFOCUS:
            g.focused = true;
            inputFocus(true);
            applyCapture();
            return 0;
        case WM_KILLFOCUS:
            g.focused = false;
            inputReleaseAll();
            inputFocus(false);
            ClipCursor(nullptr);
            while (ShowCursor(TRUE) < 0) {}
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
            Key k = mapVk(wp, lp);
            if (k != Key::Unknown) inputKey(k, down);
            if (wp == VK_F4 && (msg == WM_SYSKEYDOWN)) g.quit = true;  // Alt+F4
            if (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) return 0;  // bez menu okna po Alt
            break;
        }
        case WM_CHAR: {
            const wchar_t c = wchar_t(wp);
            if (c >= 0xD800 && c <= 0xDBFF) {
                g.pendingHigh = c;
                return 0;
            }
            uint32_t cp = c;
            if (c >= 0xDC00 && c <= 0xDFFF && g.pendingHigh) cp = 0x10000 + ((uint32_t(g.pendingHigh) - 0xD800) << 10) + (c - 0xDC00);
            g.pendingHigh = 0;
            if (cp >= 32 && cp != 127) inputChar(cp);
            return 0;
        }
        case WM_LBUTTONDOWN: case WM_LBUTTONUP:
            inputMouseButton(MouseButton::Left, msg == WM_LBUTTONDOWN);
            if (msg == WM_LBUTTONDOWN) SetCapture(h); else ReleaseCapture();
            return 0;
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: inputMouseButton(MouseButton::Right, msg == WM_RBUTTONDOWN); return 0;
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: inputMouseButton(MouseButton::Middle, msg == WM_MBUTTONDOWN); return 0;
        case WM_MOUSEWHEEL: inputWheel(float(GET_WHEEL_DELTA_WPARAM(wp)) / float(WHEEL_DELTA)); return 0;
        case WM_MOUSEMOVE:
            if (!g.captured) {
                const float x = float(GET_X_LPARAM(lp)), y = float(GET_Y_LPARAM(lp));
                const float dx = g.haveLast ? x - g.lastX : 0.f, dy = g.haveLast ? y - g.lastY : 0.f;
                inputMouseMove(x, y, dx, dy);
                g.lastX = x, g.lastY = y, g.haveLast = true;
            }
            return 0;
        case WM_INPUT: {  // surowe przesuniecia myszy - rozgladanie sie przy przechwyconym kursorze
            if (!g.captured) break;
            RAWINPUT ri;
            UINT sz = sizeof(ri);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                ri.header.dwType == RIM_TYPEMOUSE && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
                inputMouseMove(mouseX(), mouseY(), float(ri.data.mouse.lLastX), float(ri.data.mouse.lLastY));
            break;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && g.captured) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

bool createGL() {
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = ChoosePixelFormat(g.dc, &pfd);
    if (!pf || !SetPixelFormat(g.dc, pf, &pfd)) {
        LOGE("Nie mozna ustawic formatu pikseli");
        return false;
    }
    HGLRC tmp = wglCreateContext(g.dc);
    if (!tmp || !wglMakeCurrent(g.dc, tmp)) {
        LOGE("Nie mozna utworzyc kontekstu OpenGL (sterownik karty graficznej?)");
        return false;
    }
    auto createCtx = reinterpret_cast<PFNCreateCtx>(reinterpret_cast<void*>(wglGetProcAddress("wglCreateContextAttribsARB")));
    g.swapInterval = reinterpret_cast<PFNSwapInterval>(reinterpret_cast<void*>(wglGetProcAddress("wglSwapIntervalEXT")));
    if (!createCtx) {
        LOGE("Brak WGL_ARB_create_context - wymagany OpenGL 4.3+");
        return false;
    }
    static const int vers[][2] = {{4, 6}, {4, 5}, {4, 3}};
    for (const auto& v : vers) {
        const int attr[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, v[0], WGL_CONTEXT_MINOR_VERSION_ARB, v[1], WGL_CONTEXT_PROFILE_MASK_ARB,
                            WGL_CONTEXT_CORE_PROFILE_BIT_ARB, WGL_CONTEXT_FLAGS_ARB, 0, 0};
        g.rc = createCtx(g.dc, nullptr, attr);
        if (g.rc) {
            LOGI("Kontekst OpenGL %d.%d core utworzony (WGL)", v[0], v[1]);
            break;
        }
    }
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(tmp);
    if (!g.rc || !wglMakeCurrent(g.dc, g.rc)) {
        LOGE("Nie mozna utworzyc kontekstu OpenGL 4.3+ core - zaktualizuj sterownik karty graficznej");
        return false;
    }
    g.gl32 = LoadLibraryA("opengl32.dll");
    const char* miss = nullptr;
    if (!er75LoadGL(getProc, &miss)) LOGW("Brak funkcji OpenGL: %s (i moze innych)", miss ? miss : "?");
    LOGI("GL: %s | %s", reinterpret_cast<const char*>(glGetString(GL_RENDERER)), reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    return true;
}
}  // namespace

bool platformInit(const PlatformConfig& cfg) {
    g.headless = cfg.headless;
    g.width = cfg.width, g.height = cfg.height;
    QueryPerformanceFrequency(&g.freq);
    QueryPerformanceCounter(&g.t0);
    SetProcessDPIAware();
    g.inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = g.inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.lpszClassName = L"MazovianRailwayWnd";
    RegisterClassExW(&wc);
    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT r{0, 0, cfg.width, cfg.height};
    AdjustWindowRect(&r, style, FALSE);
    g.wnd = CreateWindowExW(0, wc.lpszClassName, widen(cfg.title).c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                            r.bottom - r.top, nullptr, nullptr, g.inst, nullptr);
    if (!g.wnd) {
        LOGE("Nie mozna utworzyc okna");
        return false;
    }
    g.dc = GetDC(g.wnd);
    if (!createGL()) return false;
    RAWINPUTDEVICE rid{0x01, 0x02, 0, g.wnd};  // mysz
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    platformSetVsync(cfg.vsync);
    if (!g.headless) {
        ShowWindow(g.wnd, SW_SHOW);
        SetForegroundWindow(g.wnd);
        if (cfg.fullscreen) platformToggleFullscreen();
    }
    RECT cr;
    GetClientRect(g.wnd, &cr);
    if (cr.right > 0) g.width = cr.right, g.height = cr.bottom;
    LOGI("Okno Win32 + WGL, %dx%d", g.width, g.height);
    return true;
}

void platformShutdown() {
    ClipCursor(nullptr);
    if (g.rc) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(g.rc);
    }
    if (g.wnd) {
        ReleaseDC(g.wnd, g.dc);
        DestroyWindow(g.wnd);
    }
    g = State{};
}

bool platformPumpEvents() {
    inputBeginFrame();
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) g.quit = true;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return !g.quit;
}

void platformSwap() { SwapBuffers(g.dc); }
int platformWidth() { return g.width; }
int platformHeight() { return g.height; }
bool platformIsHeadless() { return g.headless; }
bool platformHasFocus() { return g.focused; }

double platformTime() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart - g.t0.QuadPart) / double(g.freq.QuadPart);
}

void platformSetMouseCaptured(bool captured) {
    if (g.headless) return;
    g.captured = captured;
    if (!captured) g.haveLast = false;
    applyCapture();
}

bool platformMouseCaptured() { return g.captured; }

void platformToggleFullscreen() {
    if (!g.wnd || g.headless) return;
    if (!g.fullscreen) {  // pelny ekran bez ramki na monitorze okna
        g.prevStyle = GetWindowLongW(g.wnd, GWL_STYLE);
        GetWindowPlacement(g.wnd, &g.prevPlace);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(g.wnd, MONITOR_DEFAULTTOPRIMARY), &mi);
        SetWindowLongW(g.wnd, GWL_STYLE, g.prevStyle & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(g.wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g.fullscreen = true;
    } else {
        SetWindowLongW(g.wnd, GWL_STYLE, g.prevStyle);
        SetWindowPlacement(g.wnd, &g.prevPlace);
        SetWindowPos(g.wnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g.fullscreen = false;
    }
    applyCapture();
}

void platformSetTitle(const std::string& title) {
    if (g.wnd) SetWindowTextW(g.wnd, widen(title).c_str());
}

void platformSetVsync(bool on) {
    if (g.swapInterval) g.swapInterval(on ? 1 : 0);
}

}  // namespace core
#endif  // _WIN32
