// SDL3 platform layer: window, OpenGL 3.3 core context, input (keyboard, mouse, gamepad),
// fullscreen and the main loop. The only file besides audio_sdl.cpp and settings.cpp that
// talks to SDL. Runs on Windows and Linux (Steam Deck) unchanged.

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include "audio.h"
#include "game.h"
#include "gl.h"
#include "platform.h"
#include "settings.h"

namespace {

constexpr const char* TITLE = "Tactics";

Input g_in;
SDL_Window* g_window = nullptr;
SDL_Gamepad* g_pad = nullptr;  // the most recently used pad

[[noreturn]] void fatal(const char* msg) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, msg, g_window);
    SDL_Quit();
    std::exit(1);
}

// SDL reports mouse positions in window coordinates; the game works in pixels.
void update_sizes() {
    SDL_GetWindowSizeInPixels(g_window, &g_in.width, &g_in.height);
    float scale = SDL_GetWindowDisplayScale(g_window);
    g_in.dpiScale = scale > 0.25f ? scale : 1.0f;
}

void set_mouse(float x, float y) {
    float density = SDL_GetWindowPixelDensity(g_window);
    if (density <= 0) density = 1;
    g_in.mouseX = (int)lroundf(x * density);
    g_in.mouseY = (int)lroundf(y * density);
    g_in.mouseMoved = true;
}

int mouse_index(Uint8 sdlButton) {
    switch (sdlButton) {
        case SDL_BUTTON_LEFT: return MOUSE_LEFT;
        case SDL_BUTTON_RIGHT: return MOUSE_RIGHT;
        case SDL_BUTTON_MIDDLE: return MOUSE_MIDDLE;
    }
    return -1;
}

void toggle_fullscreen() {
    bool full = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN) != 0;
    SDL_SetWindowFullscreen(g_window, !full);  // borderless desktop fullscreen
}

// Radial dead zone, rescaled so the usable range still starts at 0.
void stick(Sint16 rawX, Sint16 rawY, float& outX, float& outY) {
    const float DEAD = 0.2f;
    float x = rawX / 32767.0f, y = rawY / 32767.0f;
    float len = sqrtf(x * x + y * y);
    if (len < DEAD) {
        outX = outY = 0;
        return;
    }
    float k = (fminf(len, 1.0f) - DEAD) / (1.0f - DEAD) / len;
    outX = x * k;
    outY = y * k;
}

void poll_gamepad() {
    Gamepad& p = g_in.pad;
    bool prev[PAD_COUNT];
    memcpy(prev, p.down, sizeof(prev));
    p = Gamepad();
    if (!g_pad) return;
    p.connected = true;
    stick(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTY), p.lx,
          p.ly);
    stick(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTX), SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTY),
          p.rx, p.ry);
    p.lt = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 32767.0f;
    p.rt = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.0f;
    static const SDL_GamepadButton MAP[PAD_COUNT] = {
        SDL_GAMEPAD_BUTTON_SOUTH,         SDL_GAMEPAD_BUTTON_EAST,          SDL_GAMEPAD_BUTTON_WEST,
        SDL_GAMEPAD_BUTTON_NORTH,         SDL_GAMEPAD_BUTTON_BACK,          SDL_GAMEPAD_BUTTON_START,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_DPAD_UP,
        SDL_GAMEPAD_BUTTON_DPAD_DOWN,     SDL_GAMEPAD_BUTTON_DPAD_LEFT,     SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
        SDL_GAMEPAD_BUTTON_LEFT_STICK,    SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    };
    for (int b = 0; b < PAD_COUNT; ++b) {
        p.down[b] = SDL_GetGamepadButton(g_pad, MAP[b]);
        p.pressed[b] = p.down[b] && !prev[b];
    }
}

void handle_event(const SDL_Event& e, bool& running) {
    switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: update_sizes(); break;
        case SDL_EVENT_WINDOW_MINIMIZED: g_in.minimized = true; break;
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED: g_in.minimized = false; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            memset(g_in.keyDown, 0, sizeof(g_in.keyDown));
            for (bool& b : g_in.mouseDown) b = false;
            break;
        case SDL_EVENT_MOUSE_MOTION: set_mouse(e.motion.x, e.motion.y); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            int b = mouse_index(e.button.button);
            if (b < 0) break;
            bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (down && !g_in.mouseDown[b]) g_in.mousePressed[b] = true;
            if (!down && g_in.mouseDown[b]) g_in.mouseReleased[b] = true;
            g_in.mouseDown[b] = down;
            set_mouse(e.button.x, e.button.y);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL:
            g_in.wheel += e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)) {  // Alt+Enter
                if (!e.key.repeat) toggle_fullscreen();
                break;
            }
            if ((int)e.key.scancode < KEY_COUNT) {
                if (!e.key.repeat) g_in.keyPressed[e.key.scancode] = true;
                g_in.keyDown[e.key.scancode] = true;
            }
            break;
        case SDL_EVENT_KEY_UP:
            if ((int)e.key.scancode < KEY_COUNT) g_in.keyDown[e.key.scancode] = false;
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) g_pad = p;
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (g_pad && SDL_GetGamepadID(g_pad) == e.gdevice.which) {
                SDL_CloseGamepad(g_pad);
                g_pad = nullptr;
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            // Whichever pad was touched last is the active one.
            if (SDL_Gamepad* p = SDL_GetGamepadFromID(e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? e.gbutton.which
                                                                                              : e.gaxis.which))
                g_pad = p;
            break;
    }
}

}  // namespace

// Saves the frame just drawn (before the swap) as a PNG.
static bool save_screenshot(const char* path) {
    const int w = g_in.width, h = g_in.height;
    std::string pixels((size_t)w * h * 4, '\0'), flipped(pixels.size(), '\0');
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (int y = 0; y < h; ++y)  // OpenGL rows go bottom-up
        memcpy(&flipped[(size_t)y * w * 4], &pixels[(size_t)(h - 1 - y) * w * 4], (size_t)w * 4);
    SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, flipped.data(), w * 4);
    if (!s) return false;
    bool ok = SDL_SavePNG(s, path);
    SDL_DestroySurface(s);
    return ok;
}

bool platform_load_file(const char* path, std::string& out) {
    size_t size = 0;
    void* data = SDL_LoadFile(path, &size);
    if (!data) return false;
    out.assign((const char*)data, size);
    SDL_free(data);
    return true;
}

int main(int argc, char** argv) {
    SDL_SetAppMetadata(TITLE, "0.1", nullptr);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) fatal(SDL_GetError());

    Settings settings;
    settings_load(settings);

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    // 75% of the usable desktop area, centered.
    SDL_Rect usable = {0, 0, 1280, 800};
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable);
    const SDL_WindowFlags flags =
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    // Try 4x MSAA first, then without.
    for (int samples : {4, 0}) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);
        g_window = SDL_CreateWindow(TITLE, usable.w * 3 / 4, usable.h * 3 / 4, flags);
        if (g_window) break;
    }
    if (!g_window) fatal(SDL_GetError());
    SDL_GLContext ctx = SDL_GL_CreateContext(g_window);
    if (!ctx) fatal("Could not create an OpenGL 3.3 context. Please update your graphics driver.");
    SDL_GL_MakeCurrent(g_window, ctx);
    if (!gl_load()) fatal("Missing OpenGL 3.3 functions in the graphics driver.");
    // Set TACTICS_NOVSYNC=1 to run uncapped (benchmarking only).
    const bool benchmark = SDL_getenv("TACTICS_NOVSYNC") != nullptr;
    const bool vsync = !benchmark && SDL_GL_SetSwapInterval(1);
    if (benchmark) SDL_GL_SetSwapInterval(0);

    if (settings.fullscreen) SDL_SetWindowFullscreen(g_window, true);
    SDL_ShowWindow(g_window);
    update_sizes();
    g_in.randomSeed = (uint32_t)SDL_GetPerformanceCounter() ^ (uint32_t)(SDL_GetTicksNS() >> 7);

    std::string dataDir = std::string(SDL_GetBasePath() ? SDL_GetBasePath() : "") + "data/";
    const char* error = nullptr;
    if (!game_init(g_in, dataDir.c_str(), &error)) fatal(error ? error : "Game initialization failed.");
    audio_init(g_in.randomSeed);  // no audio device -> the game simply runs silent
    audio_set_volume(settings.musicVolume);
    audio_set_muted(settings.musicMuted);

    const double freq = (double)SDL_GetPerformanceFrequency();
    Uint64 last = SDL_GetPerformanceCounter();
    const char* shotPath = SDL_getenv("TACTICS_SCREENSHOT");
    int frame = 0;
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) handle_event(e, running);
        if (!running) break;
        if (g_in.minimized || g_in.width <= 0 || g_in.height <= 0) {
            SDL_WaitEventTimeout(nullptr, 50);  // don't burn the battery while minimized
            last = SDL_GetPerformanceCounter();
            continue;
        }

        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)((now - last) / freq);
        last = now;
        g_in.dt = dt > 0.1f ? 0.1f : dt;
        g_in.time += g_in.dt;
        SDL_Keymod mod = SDL_GetModState();
        g_in.shift = (mod & SDL_KMOD_SHIFT) != 0;
        g_in.ctrl = (mod & SDL_KMOD_CTRL) != 0;
        poll_gamepad();

        PlatformRequests req;
        game_frame(g_in, req);
        // TACTICS_SCREENSHOT=file.png: save the frame once things have settled, then quit.
        if (shotPath && ++frame == 90) {
            if (!save_screenshot(shotPath)) SDL_Log("Screenshot failed: %s", SDL_GetError());
            req.quit = true;
        }
        SDL_GL_SwapWindow(g_window);
        if (req.quit) running = false;
        if (req.toggleFullscreen) toggle_fullscreen();

        if (!vsync && !benchmark) {  // crude 60 FPS cap when vsync is unavailable
            double spent = (SDL_GetPerformanceCounter() - now) / freq;
            if (spent < 1.0 / 60.0) SDL_DelayNS((Uint64)((1.0 / 60.0 - spent) * 1e9));
        }

        for (int b = 0; b < 3; ++b) g_in.mousePressed[b] = g_in.mouseReleased[b] = false;
        memset(g_in.keyPressed, 0, sizeof(g_in.keyPressed));
        g_in.wheel = 0;
        g_in.mouseMoved = false;
    }

    settings.fullscreen = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN) != 0;
    settings.musicVolume = audio_volume();
    settings.musicMuted = audio_muted();
    settings_save(settings);

    game_shutdown();
    audio_shutdown();
    if (g_pad) SDL_CloseGamepad(g_pad);
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    return 0;
}
