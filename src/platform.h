#pragma once
// Platform-independent snapshot of window and input state, handed to the game every frame.
// Only main_sdl.cpp knows about SDL; the game code talks to this struct.

#include <cstdint>
#include <string>

// Keys are physical positions (USB HID usage codes, the same values as SDL scancodes), so
// WASD stays WASD on AZERTY and other layouts.
enum Key {
    KEY_A = 4,  // 'A'..'Z' are KEY_A + (letter - 'A')
    KEY_D = 7,
    KEY_E = 8,
    KEY_M = 16,
    KEY_Q = 20,
    KEY_S = 22,
    KEY_W = 26,
    KEY_1 = 30,  // '1'..'9' are KEY_1 + (digit - 1); KEY_0 is 39
    KEY_ENTER = 40,
    KEY_ESCAPE = 41,
    KEY_BACKSPACE = 42,
    KEY_TAB = 43,
    KEY_SPACE = 44,
    KEY_MINUS = 45,
    KEY_EQUALS = 46,
    KEY_F1 = 58,  // F1..F12 are consecutive
    KEY_F11 = 68,
    KEY_HOME = 74,
    KEY_RIGHT = 79,
    KEY_LEFT = 80,
    KEY_DOWN = 81,
    KEY_UP = 82,
    KEY_KP_MINUS = 86,
    KEY_KP_PLUS = 87,
    KEY_COUNT = 512
};

enum MouseButton { MOUSE_LEFT = 0, MOUSE_RIGHT = 1, MOUSE_MIDDLE = 2 };

// Buttons named by position, so they read the same on Xbox, PlayStation and Steam Deck pads.
enum PadButton {
    PAD_SOUTH,  // A / Cross: confirm
    PAD_EAST,   // B / Circle: back
    PAD_WEST,
    PAD_NORTH,
    PAD_BACK,
    PAD_START,
    PAD_LSHOULDER,
    PAD_RSHOULDER,
    PAD_DPAD_UP,
    PAD_DPAD_DOWN,
    PAD_DPAD_LEFT,
    PAD_DPAD_RIGHT,
    PAD_LSTICK,
    PAD_RSTICK,
    PAD_COUNT
};

struct Gamepad {
    bool connected = false;
    float lx = 0, ly = 0, rx = 0, ry = 0;  // sticks, -1..1 with dead zone applied; +y is down
    float lt = 0, rt = 0;                  // triggers, 0..1
    bool down[PAD_COUNT] = {};
    bool pressed[PAD_COUNT] = {};  // went down this frame
};

struct Input {
    int width = 0, height = 0;  // drawable size in pixels
    float dpiScale = 1.0f;      // UI scale: 1.0 at 96 DPI on Windows
    float dt = 0.0f;            // seconds since last frame
    double time = 0.0;          // seconds since start
    uint32_t randomSeed = 1;
    bool minimized = false;

    int mouseX = 0, mouseY = 0;  // in pixels, like width/height
    bool mouseMoved = false;     // this frame; used to switch between mouse and gamepad cursor
    bool mouseDown[3] = {};
    bool mousePressed[3] = {};   // went down this frame
    bool mouseReleased[3] = {};  // went up this frame
    float wheel = 0.0f;          // wheel notches this frame (+ = away from user)

    bool keyDown[KEY_COUNT] = {};
    bool keyPressed[KEY_COUNT] = {};  // went down this frame (no auto-repeat)
    bool shift = false, ctrl = false;

    Gamepad pad;  // the most recently used gamepad
};

// Requests from the game to the platform layer, read after each frame.
struct PlatformRequests {
    bool quit = false;
    bool toggleFullscreen = false;
};

// Reads a whole file (UTF-8 path, works with non-ASCII user folders on Windows).
bool platform_load_file(const char* path, std::string& out);
