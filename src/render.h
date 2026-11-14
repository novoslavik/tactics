#pragma once
// Tiny 2D batch renderer for UI and text, carried over from Hex Realms: one shader, one
// texture atlas (fonts + a white pixel), everything is colored triangles. Shapes and text
// are appended to a Batch on the CPU and drawn with one draw call per batch.
// Coordinates are pixels with the origin at the top left.

#include <cstdint>
#include <vector>

#include "vecmath.h"

struct Color {
    uint8_t r, g, b, a;
};
inline uint8_t clamp8(float v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); }
inline Color rgba(int r, int g, int b, int a = 255) {
    return {(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a};
}
inline Color scale(Color c, float k) { return {clamp8(c.r * k), clamp8(c.g * k), clamp8(c.b * k), c.a}; }
inline Color with_alpha(Color c, int a) { return {c.r, c.g, c.b, clamp8((float)a)}; }
inline Color mix(Color a, Color b, float t) {
    return {clamp8(a.r + (b.r - a.r) * t), clamp8(a.g + (b.g - a.g) * t), clamp8(a.b + (b.b - a.b) * t),
            clamp8(a.a + (b.a - a.a) * t)};
}
inline Color hex_rgb(uint32_t rgb) { return rgba((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }

struct Vertex {
    float x, y, u, v;
    Color c;
};

enum FontId { FONT_UI, FONT_BOLD, FONT_BIG, FONT_COUNT };

struct Batch {
    std::vector<Vertex> v;

    void clear() { v.clear(); }
    void tri(Vec2 a, Vec2 b, Vec2 c, Color ca, Color cb, Color cc);
    void tri(Vec2 a, Vec2 b, Vec2 c, Color col) { tri(a, b, c, col, col, col); }
    void quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color ca, Color cb, Color cc, Color cd);
    void quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color col) { quad(a, b, c, d, col, col, col, col); }
    void rect(float x, float y, float w, float h, Color col);
    void rect_outline(float x, float y, float w, float h, float t, Color col);
    void line(Vec2 a, Vec2 b, float thickness, Color col);
    void circle(Vec2 c, float r, Color col, int seg = 24);
    void circle(Vec2 c, float r, Color inner, Color outer, int seg = 24);
    void ring(Vec2 c, float r0, float r1, Color col, int seg = 32);
    // Draws text with its top-left at (x,y). Returns the advance width.
    float text(FontId f, float x, float y, const char* s, Color col, float scale = 1.0f);
};

float text_width(FontId f, const char* s, float scale = 1.0f);
float font_height(FontId f);

// Loads the fonts from `dataDir`/fonts and sets up the shader. False if a font is missing.
bool render_init(float dpiScale, const char* dataDir);
void render_begin_frame(int width, int height, Color clear);  // clears color and depth
void render_draw_2d(const Batch& b, int width, int height);   // pixel coordinates, drawn on top
