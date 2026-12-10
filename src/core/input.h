#pragma once
// Stan klawiatury i myszy dla biezacej klatki. Wypelniany przez warstwe platformy.
#include <cstdint>
#include <vector>

namespace core {

enum class Key : uint16_t {
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Escape, Enter, Tab, Backspace, Space,
    Left, Right, Up, Down, PageUp, PageDown, Home, End, Insert, Delete,
    LShift, RShift, LCtrl, RCtrl, LAlt, RAlt,
    Minus, Equal, LeftBracket, RightBracket, Semicolon, Apostrophe, Comma, Period, Slash, Backslash, Grave,
    KP0, KP1, KP2, KP3, KP4, KP5, KP6, KP7, KP8, KP9,
    KPAdd, KPSubtract, KPMultiply, KPDivide, KPEnter, KPDecimal,
    Count
};

enum class MouseButton : uint8_t { Left = 0, Right, Middle, Count };

// --- odczyt (gra) ---
bool keyDown(Key k);       // trzymany
bool keyPressed(Key k);    // wcisniety w tej klatce
bool keyReleased(Key k);   // puszczony w tej klatce
bool ctrlDown();
bool shiftDown();
bool altDown();

bool mouseDown(MouseButton b);
bool mousePressed(MouseButton b);
bool mouseReleased(MouseButton b);
float mouseX();   // pozycja w pikselach okna
float mouseY();
float mouseDX();  // przesuniecie w tej klatce (dziala tez przy przechwyconej myszy)
float mouseDY();
float mouseWheel();  // +1 / -1 na "zabek" w tej klatce

const char* keyName(Key k);  // nazwa do UI, np. "P", "Ctrl", "Num +"

// Kolejka zdarzen w tej klatce (dla ImGui, ktore potrzebuje kolejnosci zdarzen).
struct InputEvent {
    enum class Type : uint8_t { Key, Char, MouseButton, MouseMove, Wheel, Focus } type;
    Key key = Key::Unknown;
    MouseButton button = MouseButton::Left;
    bool down = false;
    uint32_t codepoint = 0;
    float x = 0, y = 0;
};
const std::vector<InputEvent>& inputEvents();

// Gdy ImGui chce klawiature/mysz (np. kursor nad oknem poradnika), gra moze to sprawdzic:
void setUiCapture(bool keyboard, bool mouse);
bool uiWantsKeyboard();
bool uiWantsMouse();

// --- zapis (tylko warstwa platformy) ---
void inputBeginFrame();
void inputKey(Key k, bool down);
void inputChar(uint32_t codepoint);
void inputMouseButton(MouseButton b, bool down);
void inputMouseMove(float x, float y, float dx, float dy);
void inputWheel(float delta);
void inputFocus(bool focused);
void inputReleaseAll();

}  // namespace core
