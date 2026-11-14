#include "render.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "gl.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace {

struct Glyph {
    float u0, v0, u1, v1;  // atlas UVs
    float w, h;            // quad size in pixels
    float xoff, yoff;      // quad offset from the pen position (top of the line)
    float adv;             // pen advance
};
struct Font {
    Glyph g[95];  // ASCII 32..126
    float lineH;
};

GLuint s_prog = 0, s_vao = 0, s_vbo = 0, s_tex = 0;
GLint s_uXf = -1, s_uTex = -1;
size_t s_vboBytes = 0;
Font s_fonts[FONT_COUNT];
Vec2 s_white = {0, 0};  // UV of a solid white texel in the atlas

const char* VS = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aCol;
uniform vec4 uXf;
out vec2 vUV;
out vec4 vCol;
void main() {
    vUV = aUV;
    vCol = aCol;
    gl_Position = vec4(aPos * uXf.xy + uXf.zw, 0.0, 1.0);
}
)";

const char* FS = R"(#version 330 core
in vec2 vUV;
in vec4 vCol;
uniform sampler2D uTex;
out vec4 oColor;
void main() {
    oColor = texture(uTex, vUV) * vCol;
}
)";

// Bakes ASCII glyphs of the three UI fonts into one 1024x1024 atlas with stb_truetype.
// Sizes are em heights in pixels, like the GDI fonts Hex Realms used.
bool build_font_atlas(float dpi, const std::string& dataDir) {
    const int AW = 1024, AH = 1024, RESERVED = 8;  // bottom rows hold the white block
    struct Spec {
        const char* file;
        float px;
    };
    const Spec specs[FONT_COUNT] = {
        {"fonts/Barlow-Regular.ttf", 17},   // FONT_UI
        {"fonts/Barlow-SemiBold.ttf", 18},  // FONT_BOLD
        {"fonts/Barlow-Bold.ttf", 28},      // FONT_BIG
    };
    std::vector<unsigned char> alpha((size_t)AW * AH, 0);
    stbtt_pack_context pc;
    if (!stbtt_PackBegin(&pc, alpha.data(), AW, AH - RESERVED, AW, 1, nullptr)) return false;
    stbtt_PackSetOversampling(&pc, 2, 1);  // sharper horizontal positioning of small text
    bool ok = true;
    for (int f = 0; f < FONT_COUNT && ok; ++f) {
        size_t size = 0;
        unsigned char* data = (unsigned char*)SDL_LoadFile((dataDir + specs[f].file).c_str(), &size);
        if (!data) {
            SDL_Log("Font missing: %s%s", dataDir.c_str(), specs[f].file);
            ok = false;
            break;
        }
        float px = std::round(specs[f].px * dpi);
        stbtt_fontinfo info;
        stbtt_InitFont(&info, data, stbtt_GetFontOffsetForIndex(data, 0));
        float sc = stbtt_ScaleForMappingEmToPixels(&info, px);
        int asc, desc, gap;
        stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
        const float ascent = asc * sc;
        s_fonts[f].lineH = std::ceil((asc - desc) * sc);

        stbtt_packedchar pcs[95];
        if (!stbtt_PackFontRange(&pc, data, 0, STBTT_POINT_SIZE(px), 32, 95, pcs)) ok = false;
        for (int i = 0; i < 95; ++i) {
            const stbtt_packedchar& p = pcs[i];
            Glyph& g = s_fonts[f].g[i];
            g.u0 = (float)p.x0 / AW;
            g.v0 = (float)p.y0 / AH;
            g.u1 = (float)p.x1 / AW;
            g.v1 = (float)p.y1 / AH;
            g.w = p.xoff2 - p.xoff;
            g.h = p.yoff2 - p.yoff;
            g.xoff = p.xoff;
            g.yoff = ascent + p.yoff;
            g.adv = p.xadvance;
        }
        SDL_free(data);
    }
    stbtt_PackEnd(&pc);
    if (!ok) return false;

    std::vector<uint32_t> pixels((size_t)AW * AH);
    for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = ((uint32_t)alpha[i] << 24) | 0x00FFFFFFu;
    for (int y = AH - 4; y < AH; ++y)
        for (int x = 0; x < 4; ++x) pixels[(size_t)y * AW + x] = 0xFFFFFFFFu;  // solid white block
    s_white = {2.0f / AW, (AH - 2.0f) / AH};

    glGenTextures(1, &s_tex);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, AW, AH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return true;
}

}  // namespace

bool render_init(float dpiScale, const char* dataDir) {
    s_prog = gl_program(VS, FS);
    if (!s_prog) return false;
    s_uXf = glGetUniformLocation(s_prog, "uXf");
    s_uTex = glGetUniformLocation(s_prog, "uTex");

    glGenVertexArrays(1, &s_vao);
    glBindVertexArray(s_vao);
    glGenBuffers(1, &s_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)8);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)16);

    if (!build_font_atlas(dpiScale, dataDir)) return false;
    glEnable(GL_MULTISAMPLE);
    return true;
}

void render_begin_frame(int width, int height, Color c) {
    glViewport(0, 0, width, height);
    glDepthMask(GL_TRUE);
    glClearColor(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void render_draw_2d(const Batch& b, int width, int height) {
    if (b.v.empty()) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(s_prog);
    glUniform4f(s_uXf, 2.0f / width, -2.0f / height, -1.0f, 1.0f);
    glUniform1i(s_uTex, 0);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glBindVertexArray(s_vao);
    glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    size_t bytes = b.v.size() * sizeof(Vertex);
    if (bytes > s_vboBytes) s_vboBytes = bytes * 2;
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s_vboBytes, nullptr, GL_STREAM_DRAW);  // orphan
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, b.v.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)b.v.size());
}

// ---------------------------------------------------------------- Batch

void Batch::tri(Vec2 a, Vec2 b, Vec2 c, Color ca, Color cb, Color cc) {
    v.push_back({a.x, a.y, s_white.x, s_white.y, ca});
    v.push_back({b.x, b.y, s_white.x, s_white.y, cb});
    v.push_back({c.x, c.y, s_white.x, s_white.y, cc});
}

void Batch::quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color ca, Color cb, Color cc, Color cd) {
    tri(a, b, c, ca, cb, cc);
    tri(a, c, d, ca, cc, cd);
}

void Batch::rect(float x, float y, float w, float h, Color col) {
    quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, col);
}

void Batch::rect_outline(float x, float y, float w, float h, float t, Color col) {
    rect(x, y, w, t, col);
    rect(x, y + h - t, w, t, col);
    rect(x, y + t, t, h - 2 * t, col);
    rect(x + w - t, y + t, t, h - 2 * t, col);
}

void Batch::line(Vec2 a, Vec2 b, float th, Color col) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-6f) return;
    float nx = -dy / len * th * 0.5f, ny = dx / len * th * 0.5f;
    quad({a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}, col);
}

void Batch::circle(Vec2 c, float r, Color col, int seg) { circle(c, r, col, col, seg); }

void Batch::circle(Vec2 c, float r, Color inner, Color outer, int seg) {
    float step = 2 * PI / seg;
    Vec2 prev = {c.x + r, c.y};
    for (int i = 1; i <= seg; ++i) {
        Vec2 p = {c.x + r * cosf(i * step), c.y + r * sinf(i * step)};
        tri(c, prev, p, inner, outer, outer);
        prev = p;
    }
}

void Batch::ring(Vec2 c, float r0, float r1, Color col, int seg) {
    float step = 2 * PI / seg;
    for (int i = 0; i < seg; ++i) {
        float a0 = i * step, a1 = (i + 1) * step;
        Vec2 i0 = {c.x + r0 * cosf(a0), c.y + r0 * sinf(a0)}, i1 = {c.x + r0 * cosf(a1), c.y + r0 * sinf(a1)};
        Vec2 o0 = {c.x + r1 * cosf(a0), c.y + r1 * sinf(a0)}, o1 = {c.x + r1 * cosf(a1), c.y + r1 * sinf(a1)};
        quad(i0, o0, o1, i1, col);
    }
}

float Batch::text(FontId fid, float x, float y, const char* s, Color col, float sc) {
    const Font& f = s_fonts[fid];
    float pen = floorf(x + 0.5f), top = floorf(y + 0.5f), start = pen;
    for (; *s; ++s) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const Glyph& g = f.g[ch - 32];
        if (ch != ' ') {
            float x0 = pen + g.xoff * sc, y0 = top + g.yoff * sc, x1 = x0 + g.w * sc, y1 = y0 + g.h * sc;
            v.push_back({x0, y0, g.u0, g.v0, col});
            v.push_back({x1, y0, g.u1, g.v0, col});
            v.push_back({x1, y1, g.u1, g.v1, col});
            v.push_back({x0, y0, g.u0, g.v0, col});
            v.push_back({x1, y1, g.u1, g.v1, col});
            v.push_back({x0, y1, g.u0, g.v1, col});
        }
        pen += g.adv * sc;
    }
    return pen - start;
}

float text_width(FontId fid, const char* s, float sc) {
    const Font& f = s_fonts[fid];
    float w = 0;
    for (; *s; ++s) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        w += f.g[ch - 32].adv * sc;
    }
    return w;
}

float font_height(FontId f) { return s_fonts[f].lineH; }
