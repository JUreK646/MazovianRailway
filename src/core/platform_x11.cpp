#ifndef _WIN32
// Linux: okno Xlib + kontekst OpenGL 4.6 core przez EGL. Tryb headless: EGL surfaceless (Mesa) + pbuffer.
#include "core/platform.h"
#include "core/input.h"
#include "core/log.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <clocale>
#include <cstring>
#include <ctime>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif
#ifndef EGL_PLATFORM_X11_KHR
#define EGL_PLATFORM_X11_KHR 0x31D5
#endif

namespace core {
namespace {

struct PlatformState {
    PlatformConfig cfg;
    Display* dpy = nullptr;
    Window win = 0;
    Colormap cmap = 0;
    Atom wmDelete = 0, netWmState = 0, netWmStateFullscreen = 0, netWmName = 0, utf8String = 0;
    XIM xim = nullptr;
    XIC xic = nullptr;
    Cursor invisibleCursor = 0;
    EGLDisplay egl = EGL_NO_DISPLAY;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLSurface surf = EGL_NO_SURFACE;
    int width = 0, height = 0;
    bool headless = false;
    bool focused = true;
    bool captured = false;
    bool fullscreen = false;
    bool quit = false;
    float lastX = 0, lastY = 0;
    bool haveLast = false;
    timespec t0{};
} g;

Key mapKeysym(KeySym s) {
    if (s >= XK_a && s <= XK_z) return static_cast<Key>(static_cast<int>(Key::A) + int(s - XK_a));
    if (s >= XK_A && s <= XK_Z) return static_cast<Key>(static_cast<int>(Key::A) + int(s - XK_A));
    if (s >= XK_0 && s <= XK_9) return static_cast<Key>(static_cast<int>(Key::Num0) + int(s - XK_0));
    if (s >= XK_F1 && s <= XK_F12) return static_cast<Key>(static_cast<int>(Key::F1) + int(s - XK_F1));
    if (s >= XK_KP_0 && s <= XK_KP_9) return static_cast<Key>(static_cast<int>(Key::KP0) + int(s - XK_KP_0));
    switch (s) {
        case XK_Escape: return Key::Escape;
        case XK_Return: return Key::Enter;
        case XK_Tab: case XK_ISO_Left_Tab: return Key::Tab;
        case XK_BackSpace: return Key::Backspace;
        case XK_space: return Key::Space;
        case XK_Left: return Key::Left;
        case XK_Right: return Key::Right;
        case XK_Up: return Key::Up;
        case XK_Down: return Key::Down;
        case XK_Prior: return Key::PageUp;
        case XK_Next: return Key::PageDown;
        case XK_Home: return Key::Home;
        case XK_End: return Key::End;
        case XK_Insert: return Key::Insert;
        case XK_Delete: return Key::Delete;
        case XK_Shift_L: return Key::LShift;
        case XK_Shift_R: return Key::RShift;
        case XK_Control_L: return Key::LCtrl;
        case XK_Control_R: return Key::RCtrl;
        case XK_Alt_L: case XK_Meta_L: return Key::LAlt;
        case XK_Alt_R: case XK_Meta_R: case XK_ISO_Level3_Shift: return Key::RAlt;
        case XK_minus: return Key::Minus;
        case XK_equal: return Key::Equal;
        case XK_bracketleft: return Key::LeftBracket;
        case XK_bracketright: return Key::RightBracket;
        case XK_semicolon: return Key::Semicolon;
        case XK_apostrophe: return Key::Apostrophe;
        case XK_comma: return Key::Comma;
        case XK_period: return Key::Period;
        case XK_slash: return Key::Slash;
        case XK_backslash: return Key::Backslash;
        case XK_grave: return Key::Grave;
        case XK_KP_Add: return Key::KPAdd;
        case XK_KP_Subtract: return Key::KPSubtract;
        case XK_KP_Multiply: return Key::KPMultiply;
        case XK_KP_Divide: return Key::KPDivide;
        case XK_KP_Enter: return Key::KPEnter;
        case XK_KP_Decimal: case XK_KP_Separator: return Key::KPDecimal;
        default: return Key::Unknown;
    }
}

Key translateKey(unsigned keycode) {
    KeySym s0 = XkbKeycodeToKeysym(g.dpy, keycode, 0, 0);
    // Klawiatura numeryczna bez NumLock daje KP_Home itd. - wtedy bierzemy symbol z poziomu 1 (cyfre).
    if (s0 >= XK_KP_Space && s0 <= XK_KP_Delete) {
        KeySym s1 = XkbKeycodeToKeysym(g.dpy, keycode, 0, 1);
        Key k1 = mapKeysym(s1);
        if (k1 != Key::Unknown) return k1;
    }
    return mapKeysym(s0);
}

const char* eglErr() {
    switch (eglGetError()) {
        case EGL_SUCCESS: return "EGL_SUCCESS";
        case EGL_BAD_MATCH: return "EGL_BAD_MATCH";
        case EGL_BAD_CONFIG: return "EGL_BAD_CONFIG";
        case EGL_BAD_ATTRIBUTE: return "EGL_BAD_ATTRIBUTE";
        case EGL_BAD_DISPLAY: return "EGL_BAD_DISPLAY";
        case EGL_NOT_INITIALIZED: return "EGL_NOT_INITIALIZED";
        case EGL_BAD_ALLOC: return "EGL_BAD_ALLOC";
        default: return "EGL_error";
    }
}

bool createContext(EGLConfig cfg) {
    const int versions[][2] = {{4, 6}, {4, 5}, {4, 3}};
    for (auto& v : versions) {
        EGLint attrs[] = {
            EGL_CONTEXT_MAJOR_VERSION, v[0],
            EGL_CONTEXT_MINOR_VERSION, v[1],
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
#ifdef ER75_DEBUG
            EGL_CONTEXT_OPENGL_DEBUG, EGL_TRUE,
#endif
            EGL_NONE};
        g.ctx = eglCreateContext(g.egl, cfg, EGL_NO_CONTEXT, attrs);
        if (g.ctx != EGL_NO_CONTEXT) {
            LOGI("Kontekst OpenGL %d.%d core utworzony", v[0], v[1]);
            return true;
        }
    }
    LOGE("Nie udalo sie utworzyc kontekstu OpenGL 4.x core (%s)", eglErr());
    return false;
}

bool initHeadless() {
    auto getPlatformDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    if (getPlatformDisplay) g.egl = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (g.egl == EGL_NO_DISPLAY) g.egl = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj = 0, min = 0;
    if (!eglInitialize(g.egl, &maj, &min)) {
        LOGE("eglInitialize (headless) nie powiodlo sie: %s", eglErr());
        return false;
    }
    eglBindAPI(EGL_OPENGL_API);
    EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                      EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                      EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(g.egl, attrs, &cfg, 1, &n) || n == 0) {
        LOGE("Brak konfiguracji EGL pbuffer: %s", eglErr());
        return false;
    }
    if (!createContext(cfg)) return false;
    EGLint pb[] = {EGL_WIDTH, g.cfg.width, EGL_HEIGHT, g.cfg.height, EGL_NONE};
    g.surf = eglCreatePbufferSurface(g.egl, cfg, pb);
    if (g.surf == EGL_NO_SURFACE) {
        LOGE("eglCreatePbufferSurface: %s", eglErr());
        return false;
    }
    if (!eglMakeCurrent(g.egl, g.surf, g.surf, g.ctx)) {
        LOGE("eglMakeCurrent: %s", eglErr());
        return false;
    }
    g.width = g.cfg.width;
    g.height = g.cfg.height;
    g.headless = true;
    LOGI("Tryb headless (EGL %d.%d), %dx%d", maj, min, g.width, g.height);
    return true;
}

void sendFullscreen(bool on) {
    XEvent ev{};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g.win;
    ev.xclient.message_type = g.netWmState;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = on ? 1 : 0;  // _NET_WM_STATE_ADD / REMOVE
    ev.xclient.data.l[1] = static_cast<long>(g.netWmStateFullscreen);
    ev.xclient.data.l[2] = 0;
    ev.xclient.data.l[3] = 1;
    XSendEvent(g.dpy, DefaultRootWindow(g.dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(g.dpy);
    g.fullscreen = on;
}

bool initWindow() {
    std::setlocale(LC_CTYPE, "");
    XSetLocaleModifiers("");
    g.dpy = XOpenDisplay(nullptr);
    if (!g.dpy) {
        LOGE("Nie mozna otworzyc ekranu X11 (DISPLAY). Uzyj --headless do pracy bez okna.");
        return false;
    }
    g.egl = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(g.dpy));
    EGLint maj = 0, min = 0;
    if (g.egl == EGL_NO_DISPLAY || !eglInitialize(g.egl, &maj, &min)) {
        LOGE("eglInitialize nie powiodlo sie: %s", eglErr());
        return false;
    }
    eglBindAPI(EGL_OPENGL_API);
    EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                      EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0,
                      EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(g.egl, attrs, &cfg, 1, &n) || n == 0) {
        LOGE("Brak konfiguracji EGL dla okna: %s", eglErr());
        return false;
    }
    EGLint visualId = 0;
    eglGetConfigAttrib(g.egl, cfg, EGL_NATIVE_VISUAL_ID, &visualId);
    XVisualInfo tmpl{};
    tmpl.visualid = static_cast<VisualID>(visualId);
    int nvis = 0;
    XVisualInfo* vi = XGetVisualInfo(g.dpy, VisualIDMask, &tmpl, &nvis);
    Window root = DefaultRootWindow(g.dpy);
    Visual* visual = vi ? vi->visual : DefaultVisual(g.dpy, DefaultScreen(g.dpy));
    int depth = vi ? vi->depth : DefaultDepth(g.dpy, DefaultScreen(g.dpy));
    g.cmap = XCreateColormap(g.dpy, root, visual, AllocNone);
    XSetWindowAttributes swa{};
    swa.colormap = g.cmap;
    swa.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                     StructureNotifyMask | FocusChangeMask | ExposureMask | EnterWindowMask | LeaveWindowMask;
    g.win = XCreateWindow(g.dpy, root, 0, 0, g.cfg.width, g.cfg.height, 0, depth, InputOutput, visual,
                          CWColormap | CWEventMask, &swa);
    if (vi) XFree(vi);
    if (!g.win) {
        LOGE("XCreateWindow nie powiodlo sie");
        return false;
    }
    g.wmDelete = XInternAtom(g.dpy, "WM_DELETE_WINDOW", False);
    g.netWmState = XInternAtom(g.dpy, "_NET_WM_STATE", False);
    g.netWmStateFullscreen = XInternAtom(g.dpy, "_NET_WM_STATE_FULLSCREEN", False);
    g.netWmName = XInternAtom(g.dpy, "_NET_WM_NAME", False);
    g.utf8String = XInternAtom(g.dpy, "UTF8_STRING", False);
    XSetWMProtocols(g.dpy, g.win, &g.wmDelete, 1);
    XClassHint* ch = XAllocClassHint();
    ch->res_name = const_cast<char*>("er75sim");
    ch->res_class = const_cast<char*>("ER75Sim");
    XSetClassHint(g.dpy, g.win, ch);
    XFree(ch);
    platformSetTitle(g.cfg.title);
    XMapWindow(g.dpy, g.win);
    XkbSetDetectableAutoRepeat(g.dpy, True, nullptr);

    // Metoda wprowadzania (polskie znaki w polach tekstowych UI).
    g.xim = XOpenIM(g.dpy, nullptr, nullptr, nullptr);
    if (g.xim)
        g.xic = XCreateIC(g.xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, g.win,
                          XNFocusWindow, g.win, nullptr);

    // Niewidoczny kursor do trybu przechwyconej myszy.
    char empty[8] = {0};
    Pixmap pm = XCreateBitmapFromData(g.dpy, g.win, empty, 8, 8);
    XColor black{};
    g.invisibleCursor = XCreatePixmapCursor(g.dpy, pm, pm, &black, &black, 0, 0);
    XFreePixmap(g.dpy, pm);

    if (!createContext(cfg)) return false;
    g.surf = eglCreateWindowSurface(g.egl, cfg, static_cast<EGLNativeWindowType>(g.win), nullptr);
    if (g.surf == EGL_NO_SURFACE) {
        LOGE("eglCreateWindowSurface: %s", eglErr());
        return false;
    }
    if (!eglMakeCurrent(g.egl, g.surf, g.surf, g.ctx)) {
        LOGE("eglMakeCurrent: %s", eglErr());
        return false;
    }
    eglSwapInterval(g.egl, g.cfg.vsync ? 1 : 0);
    g.width = g.cfg.width;
    g.height = g.cfg.height;
    if (g.cfg.fullscreen) sendFullscreen(true);
    LOGI("Okno X11 + EGL %d.%d, %dx%d", maj, min, g.width, g.height);
    return true;
}

void handleEvent(XEvent& ev) {
    switch (ev.type) {
        case KeyPress:
        case KeyRelease: {
            Key k = translateKey(ev.xkey.keycode);
            inputKey(k, ev.type == KeyPress);
            if (ev.type == KeyPress) {
                char buf[64];
                KeySym sym;
                Status st;
                int len = g.xic ? Xutf8LookupString(g.xic, &ev.xkey, buf, sizeof(buf) - 1, &sym, &st)
                                : XLookupString(&ev.xkey, buf, sizeof(buf) - 1, &sym, nullptr);
                buf[len > 0 ? len : 0] = 0;
                // dekodowanie UTF-8 -> punkty kodowe
                const unsigned char* p = reinterpret_cast<const unsigned char*>(buf);
                while (*p) {
                    uint32_t cp = 0;
                    int extra = 0;
                    if (*p < 0x80) { cp = *p; }
                    else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; extra = 1; }
                    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; extra = 2; }
                    else { cp = *p & 0x07; extra = 3; }
                    ++p;
                    for (int i = 0; i < extra && *p; ++i, ++p) cp = (cp << 6) | (*p & 0x3F);
                    if (cp >= 32 && cp != 127) inputChar(cp);
                }
            }
            break;
        }
        case ButtonPress:
        case ButtonRelease: {
            bool down = ev.type == ButtonPress;
            switch (ev.xbutton.button) {
                case Button1: inputMouseButton(MouseButton::Left, down); break;
                case Button2: inputMouseButton(MouseButton::Middle, down); break;
                case Button3: inputMouseButton(MouseButton::Right, down); break;
                case Button4: if (down) inputWheel(1.f); break;
                case Button5: if (down) inputWheel(-1.f); break;
                default: break;
            }
            break;
        }
        case MotionNotify: {
            float x = static_cast<float>(ev.xmotion.x), y = static_cast<float>(ev.xmotion.y);
            if (g.captured) {
                float cx = static_cast<float>(g.width / 2), cy = static_cast<float>(g.height / 2);
                if (x == cx && y == cy) break;  // zdarzenie od naszego XWarpPointer
                inputMouseMove(mouseX(), mouseY(), x - cx, y - cy);
                XWarpPointer(g.dpy, None, g.win, 0, 0, 0, 0, g.width / 2, g.height / 2);
            } else {
                float dx = g.haveLast ? x - g.lastX : 0.f, dy = g.haveLast ? y - g.lastY : 0.f;
                inputMouseMove(x, y, dx, dy);
                g.lastX = x;
                g.lastY = y;
                g.haveLast = true;
            }
            break;
        }
        case ConfigureNotify:
            if (ev.xconfigure.width != g.width || ev.xconfigure.height != g.height) {
                g.width = ev.xconfigure.width;
                g.height = ev.xconfigure.height;
            }
            break;
        case FocusIn:
            g.focused = true;
            if (g.xic) XSetICFocus(g.xic);
            inputFocus(true);
            if (g.captured) platformSetMouseCaptured(true);
            break;
        case FocusOut:
            g.focused = false;
            if (g.xic) XUnsetICFocus(g.xic);
            inputReleaseAll();
            inputFocus(false);
            if (g.captured) XUngrabPointer(g.dpy, CurrentTime);
            break;
        case ClientMessage:
            if (static_cast<Atom>(ev.xclient.data.l[0]) == g.wmDelete) g.quit = true;
            break;
        default: break;
    }
}

}  // namespace

bool platformInit(const PlatformConfig& cfg) {
    g.cfg = cfg;
    clock_gettime(CLOCK_MONOTONIC, &g.t0);
    return cfg.headless ? initHeadless() : initWindow();
}

void platformShutdown() {
    if (g.egl != EGL_NO_DISPLAY) {
        eglMakeCurrent(g.egl, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g.surf != EGL_NO_SURFACE) eglDestroySurface(g.egl, g.surf);
        if (g.ctx != EGL_NO_CONTEXT) eglDestroyContext(g.egl, g.ctx);
        eglTerminate(g.egl);
    }
    if (g.dpy) {
        if (g.xic) XDestroyIC(g.xic);
        if (g.xim) XCloseIM(g.xim);
        if (g.invisibleCursor) XFreeCursor(g.dpy, g.invisibleCursor);
        if (g.win) XDestroyWindow(g.dpy, g.win);
        if (g.cmap) XFreeColormap(g.dpy, g.cmap);
        XCloseDisplay(g.dpy);
    }
    g = PlatformState{};
}

bool platformPumpEvents() {
    inputBeginFrame();
    if (g.headless) return !g.quit;
    while (XPending(g.dpy)) {
        XEvent ev;
        XNextEvent(g.dpy, &ev);
        if (XFilterEvent(&ev, None)) continue;
        handleEvent(ev);
    }
    return !g.quit;
}

void platformSwap() { eglSwapBuffers(g.egl, g.surf); }
int platformWidth() { return g.width; }
int platformHeight() { return g.height; }
bool platformIsHeadless() { return g.headless; }
bool platformHasFocus() { return g.focused; }

double platformTime() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec - g.t0.tv_sec) + double(t.tv_nsec - g.t0.tv_nsec) * 1e-9;
}

void platformSetMouseCaptured(bool captured) {
    if (g.headless) return;
    g.captured = captured;
    if (captured) {
        XGrabPointer(g.dpy, g.win, True, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync,
                     GrabModeAsync, g.win, g.invisibleCursor, CurrentTime);
        XWarpPointer(g.dpy, None, g.win, 0, 0, 0, 0, g.width / 2, g.height / 2);
    } else {
        XUngrabPointer(g.dpy, CurrentTime);
        g.haveLast = false;
    }
    XFlush(g.dpy);
}

bool platformMouseCaptured() { return g.captured; }

void platformToggleFullscreen() {
    if (!g.headless) sendFullscreen(!g.fullscreen);
}

void platformSetTitle(const std::string& title) {
    if (!g.dpy || !g.win) return;
    XStoreName(g.dpy, g.win, title.c_str());
    XChangeProperty(g.dpy, g.win, g.netWmName, g.utf8String, 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(title.c_str()), static_cast<int>(title.size()));
}

void platformSetVsync(bool on) {
    if (g.egl != EGL_NO_DISPLAY) eglSwapInterval(g.egl, on ? 1 : 0);
}

}  // namespace core
#endif  // !_WIN32
