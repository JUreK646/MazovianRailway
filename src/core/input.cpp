#include "core/input.h"
#include <array>

namespace core {
namespace {
constexpr size_t kKeys = static_cast<size_t>(Key::Count);
constexpr size_t kButtons = static_cast<size_t>(MouseButton::Count);

struct State {
    std::array<bool, kKeys> down{}, pressed{}, released{};
    std::array<bool, kButtons> mDown{}, mPressed{}, mReleased{};
    float mx = 0, my = 0, dx = 0, dy = 0, wheel = 0;
    std::vector<InputEvent> events;
    bool uiKeyboard = false, uiMouse = false;
} g;

size_t ki(Key k) { return static_cast<size_t>(k); }
size_t bi(MouseButton b) { return static_cast<size_t>(b); }
}  // namespace

bool keyDown(Key k) { return g.down[ki(k)]; }
bool keyPressed(Key k) { return g.pressed[ki(k)]; }
bool keyReleased(Key k) { return g.released[ki(k)]; }
bool ctrlDown() { return keyDown(Key::LCtrl) || keyDown(Key::RCtrl); }
bool shiftDown() { return keyDown(Key::LShift) || keyDown(Key::RShift); }
bool altDown() { return keyDown(Key::LAlt) || keyDown(Key::RAlt); }

bool mouseDown(MouseButton b) { return g.mDown[bi(b)]; }
bool mousePressed(MouseButton b) { return g.mPressed[bi(b)]; }
bool mouseReleased(MouseButton b) { return g.mReleased[bi(b)]; }
float mouseX() { return g.mx; }
float mouseY() { return g.my; }
float mouseDX() { return g.dx; }
float mouseDY() { return g.dy; }
float mouseWheel() { return g.wheel; }

const std::vector<InputEvent>& inputEvents() { return g.events; }
void setUiCapture(bool keyboard, bool mouse) { g.uiKeyboard = keyboard; g.uiMouse = mouse; }
bool uiWantsKeyboard() { return g.uiKeyboard; }
bool uiWantsMouse() { return g.uiMouse; }

void inputBeginFrame() {
    g.pressed.fill(false);
    g.released.fill(false);
    g.mPressed.fill(false);
    g.mReleased.fill(false);
    g.dx = g.dy = g.wheel = 0;
    g.events.clear();
}

void inputKey(Key k, bool down) {
    if (k == Key::Unknown) return;
    size_t i = ki(k);
    if (down && !g.down[i]) g.pressed[i] = true;
    if (!down && g.down[i]) g.released[i] = true;
    g.down[i] = down;
    InputEvent e{InputEvent::Type::Key};
    e.key = k;
    e.down = down;
    g.events.push_back(e);
}

void inputChar(uint32_t cp) {
    InputEvent e{InputEvent::Type::Char};
    e.codepoint = cp;
    g.events.push_back(e);
}

void inputMouseButton(MouseButton b, bool down) {
    size_t i = bi(b);
    if (down && !g.mDown[i]) g.mPressed[i] = true;
    if (!down && g.mDown[i]) g.mReleased[i] = true;
    g.mDown[i] = down;
    InputEvent e{InputEvent::Type::MouseButton};
    e.button = b;
    e.down = down;
    g.events.push_back(e);
}

void inputMouseMove(float x, float y, float dx, float dy) {
    g.mx = x;
    g.my = y;
    g.dx += dx;
    g.dy += dy;
    InputEvent e{InputEvent::Type::MouseMove};
    e.x = x;
    e.y = y;
    g.events.push_back(e);
}

void inputWheel(float d) {
    g.wheel += d;
    InputEvent e{InputEvent::Type::Wheel};
    e.y = d;
    g.events.push_back(e);
}

void inputFocus(bool focused) {
    InputEvent e{InputEvent::Type::Focus};
    e.down = focused;
    g.events.push_back(e);
}

void inputReleaseAll() {
    for (size_t i = 0; i < kKeys; ++i)
        if (g.down[i]) inputKey(static_cast<Key>(i), false);
    for (size_t i = 0; i < kButtons; ++i)
        if (g.mDown[i]) inputMouseButton(static_cast<MouseButton>(i), false);
}

const char* keyName(Key k) {
    static const char* names[kKeys] = {
        "?",
        "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
        "Esc", "Enter", "Tab", "Backspace", "Spacja",
        "Lewo", "Prawo", "Gora", "Dol", "PgUp", "PgDn", "Home", "End", "Insert", "Delete",
        "Shift", "Prawy Shift", "Ctrl", "Prawy Ctrl", "Alt", "AltGr",
        "-", "=", "[", "]", ";", "'", ",", ".", "/", "\\", "`",
        "Num 0", "Num 1", "Num 2", "Num 3", "Num 4", "Num 5", "Num 6", "Num 7", "Num 8", "Num 9",
        "Num +", "Num -", "Num *", "Num /", "Num Enter", "Num ,",
    };
    size_t i = ki(k);
    return i < kKeys && names[i] ? names[i] : "?";
}

}  // namespace core
