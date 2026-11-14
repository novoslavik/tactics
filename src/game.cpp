// The game layer: camera, input, the test level, squad movement and the HUD.
// Talks to the platform only through Input / PlatformRequests (platform.h).

#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "audio.h"
#include "map.h"
#include "render.h"
#include "render3d.h"

namespace {

constexpr int TEAM_SQUAD = 0, TEAM_ENEMY = 1;
constexpr int AP_PER_TURN = 12;
constexpr float WALL_H = 1.4f;
constexpr float WALK_SPEED = 4.0f;  // cells per second

const char* SQUAD_NAMES[4] = {"Vera", "Kostya", "Ilya", "Mira"};
const Color TEAM_COLOR[2] = {rgba(70, 150, 230), rgba(215, 70, 60)};

struct Unit {
    const char* name = "";
    int team = TEAM_SQUAD;
    GridPos pos;        // logical cell (already the destination while walking)
    Vec3 draw;          // drawn position
    float yaw = 0;      // facing; 0 looks towards +z
    int ap = AP_PER_TURN;
    std::vector<GridPos> walk;  // route being animated, including the start cell
    float walkT = 0;
    bool walking() const { return !walk.empty(); }
};

struct Camera {
    Vec3 target = {0, 0, 0};
    int quarter = 0;  // view direction in 90 degree steps
    float yaw = 0, pitch = 0.95f, dist = 15.0f, fovY = 0.62f;
    bool focusing = false;
    Vec3 focus = {0, 0, 0};
    // Derived every frame:
    Vec3 eye, fwd, right, up;
    Mat4 viewProj;
};

struct Game {
    std::string dataDir;
    Map map;
    std::vector<Unit> units;
    int selected = 0;
    int turn = 1;
    Camera cam;
    Mesh level, figure[2];
    MoveField field;
    bool fieldDirty = true;
    bool padMode = false;
    bool hoverValid = false;
    GridPos hover;
    std::vector<GridPos> preview;
    int previewCost = -1;
    MeshBuilder fx;
    Batch ui;
    std::string message;
    float messageT = 0;
    float fps = 0, fpsAcc = 0;
    int fpsFrames = 0;
    double time = 0;
};
Game G;

Vec3 cell_center(GridPos p) { return {p.x + 0.5f, 0.0f, p.y + 0.5f}; }

void show_message(const std::string& text) {
    G.message = text;
    G.messageT = 2.0f;
}

// ---------------------------------------------------------------- Meshes

uint32_t cell_hash(int x, int y) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ (h >> 15);
}

void build_level_mesh() {
    MeshBuilder b;
    const Map& m = G.map;
    for (int y = 0; y < m.H; ++y)
        for (int x = 0; x < m.W; ++x) {
            const Cell c = m.at(x, y);
            if (c == CELL_VOID) continue;
            const float fx = (float)x, fz = (float)y;
            if (c == CELL_WALL) {
                b.box({fx, 0, fz}, {fx + 1, WALL_H, fz + 1}, rgba(150, 148, 142), rgba(112, 110, 106));
                continue;
            }
            // Floor: a dark base with a lighter inset tile, so the grid reads without lines.
            const float shade = 0.94f + 0.06f * (cell_hash(x, y) & 255) / 255.0f;
            b.flat(fx, fz, fx + 1, fz + 1, 0.0f, rgba(46, 50, 56));
            b.flat(fx + 0.035f, fz + 0.035f, fx + 0.965f, fz + 0.965f, 0.001f, scale(rgba(96, 100, 106), shade));
            if (c == CELL_COVER)
                b.box({fx + 0.12f, 0, fz + 0.12f}, {fx + 0.88f, 0.55f, fz + 0.88f}, rgba(160, 120, 76),
                      rgba(124, 90, 58));
        }
    mesh_upload(G.level, b);
}

// Placeholder figure, built around its feet at the origin and facing +z. Will become a
// rig of rigid parts with code-defined animations.
void build_figure_mesh(Mesh& mesh, Color team) {
    MeshBuilder b;
    const Color dark = rgba(52, 54, 60), skin = rgba(214, 172, 140), metal = rgba(70, 72, 78);
    b.box({-0.17f, 0.00f, -0.08f}, {-0.03f, 0.48f, 0.08f}, dark, dark);   // legs
    b.box({0.03f, 0.00f, -0.08f}, {0.17f, 0.48f, 0.08f}, dark, dark);
    b.box({-0.21f, 0.48f, -0.11f}, {0.21f, 0.88f, 0.11f}, team, team);  // torso
    b.box({-0.10f, 0.91f, -0.09f}, {0.10f, 1.10f, 0.11f}, skin, skin);  // head
    b.box({0.13f, 0.62f, 0.05f}, {0.19f, 0.70f, 0.52f}, metal, metal);  // rifle, shows facing
    mesh_upload(mesh, b);
}

// ---------------------------------------------------------------- Camera

void camera_update(const Input& in) {
    Camera& c = G.cam;
    const float targetYaw = (c.quarter * 90.0f + 45.0f) * PI / 180.0f;
    c.yaw += (targetYaw - c.yaw) * std::min(1.0f, in.dt * 12.0f);

    float zoom = -in.wheel * 0.12f + (in.pad.lt - in.pad.rt) * in.dt * 1.5f;
    if (in.keyDown[KEY_MINUS] || in.keyDown[KEY_KP_MINUS]) zoom += in.dt * 1.5f;
    if (in.keyDown[KEY_EQUALS] || in.keyDown[KEY_KP_PLUS]) zoom -= in.dt * 1.5f;
    c.dist = std::clamp(c.dist * std::exp(zoom), 6.0f, 32.0f);

    // Pan on the ground, relative to the view direction.
    const Vec3 fwdG = {-std::sin(c.yaw), 0, -std::cos(c.yaw)}, rightG = {std::cos(c.yaw), 0, -std::sin(c.yaw)};
    float px = in.pad.lx, pz = -in.pad.ly;
    if (in.keyDown[KEY_A] || in.keyDown[KEY_LEFT]) px -= 1;
    if (in.keyDown[KEY_D] || in.keyDown[KEY_RIGHT]) px += 1;
    if (in.keyDown[KEY_W] || in.keyDown[KEY_UP]) pz += 1;
    if (in.keyDown[KEY_S] || in.keyDown[KEY_DOWN]) pz -= 1;
    if (px != 0 || pz != 0) {
        c.focusing = false;
        const float speed = c.dist * 0.8f * in.dt;
        c.target += (rightG * px + fwdG * pz) * speed;
    }
    if (c.focusing) {
        c.target = lerp(c.target, c.focus, std::min(1.0f, in.dt * 8.0f));
        if (length(c.target - c.focus) < 0.01f) c.focusing = false;
    }
    c.target.x = std::clamp(c.target.x, 0.0f, (float)G.map.W);
    c.target.z = std::clamp(c.target.z, 0.0f, (float)G.map.H);

    const float cp = std::cos(c.pitch);
    c.eye = c.target + Vec3{std::sin(c.yaw) * cp, std::sin(c.pitch), std::cos(c.yaw) * cp} * c.dist;
    c.fwd = normalize(c.target - c.eye);
    c.right = normalize(cross(c.fwd, {0, 1, 0}));
    c.up = cross(c.right, c.fwd);
    const float aspect = (float)in.width / (float)std::max(1, in.height);
    c.viewProj = Mat4::perspective(c.fovY, aspect, 0.1f, 200.0f) * Mat4::look_at(c.eye, c.target, {0, 1, 0});
}

void camera_focus(GridPos p) {
    G.cam.focus = cell_center(p);
    G.cam.focusing = true;
}

// The floor cell under a screen pixel (the ray hits the ground plane y = 0).
bool pick_cell(const Input& in, float sx, float sy, GridPos& out) {
    const Camera& c = G.cam;
    const float aspect = (float)in.width / (float)std::max(1, in.height), t = std::tan(c.fovY * 0.5f);
    const float nx = 2.0f * sx / in.width - 1.0f, ny = 1.0f - 2.0f * sy / in.height;
    const Vec3 dir = c.fwd + c.right * (nx * t * aspect) + c.up * (ny * t);
    if (dir.y > -1e-4f) return false;
    const Vec3 p = c.eye + dir * (-c.eye.y / dir.y);
    out = {(int)std::floor(p.x), (int)std::floor(p.z)};
    return G.map.in(out.x, out.y);
}

bool project(Vec3 p, const Input& in, Vec2& out) {
    float clip[4];
    transform_point(G.cam.viewProj, p, clip);
    if (clip[3] <= 0.01f) return false;
    out = {(clip[0] / clip[3] * 0.5f + 0.5f) * in.width, (0.5f - clip[1] / clip[3] * 0.5f) * in.height};
    return true;
}

// ---------------------------------------------------------------- Rules glue

int unit_at(GridPos p) {
    for (size_t i = 0; i < G.units.size(); ++i)
        if (G.units[i].pos == p) return (int)i;
    return -1;
}

bool anyone_walking() {
    for (const Unit& u : G.units)
        if (u.walking()) return true;
    return false;
}

void refresh_field() {
    if (!G.fieldDirty) return;
    const Unit& u = G.units[G.selected];
    std::vector<GridPos> occupied;
    for (size_t i = 0; i < G.units.size(); ++i)
        if ((int)i != G.selected) occupied.push_back(G.units[i].pos);
    move_field(G.map, u.pos, u.ap, occupied, G.field);
    G.fieldDirty = false;
}

void select_unit(int i, bool focus) {
    G.selected = i;
    G.fieldDirty = true;
    if (focus) camera_focus(G.units[i].pos);
}

void select_next_squad_member() {
    const int n = (int)G.units.size();
    for (int k = 1; k <= n; ++k) {
        int i = (G.selected + k) % n;
        if (G.units[i].team == TEAM_SQUAD) {
            select_unit(i, true);
            return;
        }
    }
}

void end_turn() {
    ++G.turn;
    for (Unit& u : G.units)
        if (u.team == TEAM_SQUAD) u.ap = AP_PER_TURN;
    G.fieldDirty = true;
    char buf[32];
    std::snprintf(buf, sizeof buf, "Turn %d", G.turn);
    show_message(buf);
}

void order_move() {
    Unit& u = G.units[G.selected];
    if (G.preview.empty() || G.previewCost < 0) return;
    u.walk.clear();
    u.walk.push_back(u.pos);
    u.walk.insert(u.walk.end(), G.preview.begin(), G.preview.end());
    u.walkT = 0;
    u.ap -= G.previewCost;
    u.pos = G.preview.back();
    G.fieldDirty = true;
    G.preview.clear();
}

void animate_units(float dt) {
    for (Unit& u : G.units) {
        if (!u.walking()) {
            u.draw = cell_center(u.pos);
            continue;
        }
        u.walkT += dt * WALK_SPEED;
        const float last = (float)(u.walk.size() - 1);
        if (u.walkT >= last) {
            u.draw = cell_center(u.walk.back());
            u.walk.clear();
            continue;
        }
        const int seg = (int)u.walkT;
        const Vec3 a = cell_center(u.walk[seg]), b = cell_center(u.walk[seg + 1]);
        u.draw = lerp(a, b, u.walkT - seg);
        u.yaw = std::atan2(b.x - a.x, b.z - a.z);
    }
}

// ---------------------------------------------------------------- Input

void handle_input(const Input& in, PlatformRequests& req) {
    const Gamepad& pad = in.pad;
    if (in.mouseMoved || in.mousePressed[MOUSE_LEFT]) G.padMode = false;
    if (pad.connected) {
        bool any = pad.lx != 0 || pad.ly != 0 || pad.lt > 0.1f || pad.rt > 0.1f;
        for (bool b : pad.pressed) any = any || b;
        if (any) G.padMode = true;
    }

    if (in.keyPressed[KEY_ESCAPE] || pad.pressed[PAD_BACK]) req.quit = true;  // a pause menu comes later
    if (in.keyPressed[KEY_F11]) req.toggleFullscreen = true;
    if (in.keyPressed[KEY_Q] || pad.pressed[PAD_LSHOULDER]) G.cam.quarter -= 1;
    if (in.keyPressed[KEY_E] || pad.pressed[PAD_RSHOULDER]) G.cam.quarter += 1;
    if (in.keyPressed[KEY_M]) {
        audio_set_muted(!audio_muted());
        show_message(audio_muted() ? "Music off" : "Music on");
    }
    if (in.keyPressed[KEY_HOME] || pad.pressed[PAD_EAST]) camera_focus(G.units[G.selected].pos);

    camera_update(in);

    // Hovered cell: under the mouse, or under the screen centre with a gamepad.
    G.hoverValid = G.padMode ? pick_cell(in, in.width * 0.5f, in.height * 0.5f, G.hover)
                             : pick_cell(in, (float)in.mouseX, (float)in.mouseY, G.hover);

    G.preview.clear();
    G.previewCost = -1;
    if (anyone_walking()) return;  // orders wait until the move animation is done

    if (in.keyPressed[KEY_TAB] || pad.pressed[PAD_NORTH]) select_next_squad_member();
    if (in.keyPressed[KEY_SPACE] || in.keyPressed[KEY_ENTER] || pad.pressed[PAD_START]) end_turn();

    refresh_field();
    const Unit& sel = G.units[G.selected];
    if (G.hoverValid && sel.team == TEAM_SQUAD && G.hover != sel.pos && move_path(G.field, G.hover, G.preview))
        G.previewCost = G.field.cost_at(G.hover);

    const bool confirm = (!G.padMode && in.mousePressed[MOUSE_LEFT]) || pad.pressed[PAD_SOUTH];
    if (confirm && G.hoverValid) {
        int other = unit_at(G.hover);
        if (other >= 0 && G.units[other].team == TEAM_SQUAD)
            select_unit(other, false);
        else
            order_move();
    }
}

// ---------------------------------------------------------------- Drawing

void draw_world() {
    render3d_begin(G.cam.viewProj);
    mesh_draw(G.level, Mat4::identity());
    for (const Unit& u : G.units)
        mesh_draw(G.figure[u.team], Mat4::translate(u.draw) * Mat4::rotate_y(u.yaw));

    // Highlights: reachable cells, the path preview, the hovered cell and the selection.
    MeshBuilder& b = G.fx;
    b.clear();
    const Unit& sel = G.units[G.selected];
    if (!anyone_walking() && sel.team == TEAM_SQUAD) {
        for (int y = 0; y < G.map.H; ++y)
            for (int x = 0; x < G.map.W; ++x) {
                int c = G.field.cost_at({x, y});
                if (c <= 0) continue;
                // Blue: half the turn's AP or less. Amber: the rest ("dash" range).
                Color col = c * 2 <= AP_PER_TURN ? rgba(80, 160, 255, 60) : rgba(255, 190, 70, 50);
                b.flat(x + 0.05f, y + 0.05f, x + 0.95f, y + 0.95f, 0.01f, col);
            }
        for (size_t i = 0; i < G.preview.size(); ++i) {
            const GridPos p = G.preview[i];
            const float r = i + 1 == G.preview.size() ? 0.0f : 0.36f;
            if (r > 0)
                b.flat(p.x + r, p.y + r, p.x + 1 - r, p.y + 1 - r, 0.02f, rgba(255, 255, 255, 170));
        }
    }
    const float ss = 0.5f + 0.5f * (float)std::sin(G.time * 6.0);
    b.flat_outline(sel.draw.x - 0.5f, sel.draw.z - 0.5f, sel.draw.x + 0.5f, sel.draw.z + 0.5f, 0.02f, 0.06f,
                   rgba(255, 220, 90, 200 + (int)(55 * ss)));
    if (G.hoverValid && G.map.at(G.hover.x, G.hover.y) != CELL_VOID) {
        bool ok = G.previewCost >= 0 || G.hover == sel.pos;
        b.flat_outline((float)G.hover.x, (float)G.hover.y, G.hover.x + 1.0f, G.hover.y + 1.0f, 0.03f, 0.05f,
                       ok ? rgba(255, 255, 255, 230) : rgba(255, 90, 80, 200));
    }
    mesh_draw_stream(b, Mat4::identity(), 0.0f, true);
}

void draw_ui(const Input& in) {
    Batch& u = G.ui;
    u.clear();
    const float s = in.dpiScale, pad = 16 * s;
    const Color text = rgba(235, 238, 242), dim = rgba(160, 168, 178), panel = rgba(12, 14, 18, 190);
    char buf[128];

    // Squad panel, top left.
    float y = pad;
    std::snprintf(buf, sizeof buf, "TURN %d", G.turn);
    const float rowH = std::max(26 * s, font_height(FONT_BOLD) + 6 * s);
    u.rect(pad - 8 * s, y - 6 * s, 230 * s, 36 * s + rowH * G.map.squadCount + 6 * s, panel);
    u.text(FONT_BIG, pad, y - 2 * s, buf, text);
    y += 36 * s;
    for (size_t i = 0; i < G.units.size(); ++i) {
        const Unit& un = G.units[i];
        if (un.team != TEAM_SQUAD) continue;
        const bool on = (int)i == G.selected;
        if (on) u.rect(pad - 8 * s, y - 3 * s, 4 * s, 22 * s, rgba(255, 220, 90));
        u.text(on ? FONT_BOLD : FONT_UI, pad + 4 * s, y, un.name, on ? text : dim);
        for (int k = 0; k < AP_PER_TURN / AP_STEP; ++k) {  // one pip per orthogonal step
            const bool full = k * AP_STEP < un.ap;
            u.rect(pad + 90 * s + k * 18 * s, y + 5 * s, 14 * s, 10 * s,
                   full ? (on ? rgba(90, 170, 255) : rgba(70, 120, 170)) : rgba(60, 64, 72));
        }
        y += rowH;
    }

    // AP cost next to the hovered cell.
    if (G.previewCost >= 0) {
        Vec2 p;
        if (project(cell_center(G.hover) + Vec3{0, 0.1f, 0}, in, p)) {
            std::snprintf(buf, sizeof buf, "%d AP", G.previewCost);
            float w = text_width(FONT_BOLD, buf) + 14 * s;
            u.rect(p.x - w / 2, p.y - 40 * s, w, 24 * s, panel);
            u.text(FONT_BOLD, p.x - w / 2 + 7 * s, p.y - 38 * s, buf, text);
        }
    }

    // Help line, bottom.
    const char* help = G.padMode ? "A move   Y next unit   LB/RB rotate   LT/RT zoom   B center   Start end turn   "
                                   "View quit"
                                 : "Click move   Tab next unit   WASD pan   Q/E rotate   Wheel zoom   Space end turn   "
                                   "M music   F11 fullscreen   Esc quit";
    const float hh = font_height(FONT_UI) + 12 * s;
    u.rect(0, in.height - hh, (float)in.width, hh, panel);
    u.text(FONT_UI, pad, in.height - hh + 6 * s, help, dim);

    // FPS, top right.
    std::snprintf(buf, sizeof buf, "%.0f fps", G.fps);
    u.text(FONT_UI, in.width - pad - text_width(FONT_UI, buf), pad, buf, dim);

    // Centered message ("Turn 2", "Music off").
    if (G.messageT > 0) {
        const int a = (int)(255 * std::min(1.0f, G.messageT * 2));
        const float w = text_width(FONT_BIG, G.message.c_str());
        u.text(FONT_BIG, (in.width - w) / 2, in.height * 0.22f, G.message.c_str(), with_alpha(text, a));
    }
    render_draw_2d(u, in.width, in.height);
}

}  // namespace

// ---------------------------------------------------------------- Entry points

bool game_init(const Input& in, const char* dataDir, const char** error) {
    G.dataDir = dataDir;
    if (!render_init(in.dpiScale, dataDir) || !render3d_init()) {
        *error = "Could not set up graphics (shaders or fonts in the data folder).";
        return false;
    }
    std::string text, err;
    static std::string s_err;
    if (!platform_load_file((G.dataDir + "maps/test.txt").c_str(), text)) {
        s_err = "Map missing: " + G.dataDir + "maps/test.txt";
        *error = s_err.c_str();
        return false;
    }
    if (!map_parse(G.map, text, err)) {
        s_err = "Map error: " + err;
        *error = s_err.c_str();
        return false;
    }
    for (int i = 0; i < G.map.squadCount; ++i) {
        Unit u;
        u.name = SQUAD_NAMES[i];
        u.team = TEAM_SQUAD;
        u.pos = G.map.squadStart[i];
        u.yaw = PI * 0.75f;  // looking into the level
        G.units.push_back(u);
    }
    for (GridPos p : G.map.enemyStart) {
        Unit u;
        u.name = "Enemy";
        u.team = TEAM_ENEMY;
        u.pos = p;
        u.yaw = -PI * 0.25f;
        G.units.push_back(u);
    }
    for (Unit& u : G.units) u.draw = cell_center(u.pos);

    build_level_mesh();
    build_figure_mesh(G.figure[TEAM_SQUAD], TEAM_COLOR[TEAM_SQUAD]);
    build_figure_mesh(G.figure[TEAM_ENEMY], TEAM_COLOR[TEAM_ENEMY]);
    G.cam.target = G.cam.focus = cell_center(G.units[0].pos);
    G.cam.yaw = 45.0f * PI / 180.0f;
    audio_set_track(AUDIO_TRACK_GAME);
    return true;
}

void game_frame(const Input& in, PlatformRequests& req) {
    G.time = in.time;
    G.fpsAcc += in.dt;
    if (++G.fpsFrames >= 30) {
        G.fps = G.fpsFrames / std::max(1e-4f, G.fpsAcc);
        G.fpsAcc = 0;
        G.fpsFrames = 0;
    }
    G.messageT -= in.dt;

    handle_input(in, req);
    animate_units(in.dt);

    render_begin_frame(in.width, in.height, rgba(24, 27, 33));
    draw_world();
    draw_ui(in);
}

void game_shutdown() {
    mesh_free(G.level);
    mesh_free(G.figure[0]);
    mesh_free(G.figure[1]);
}
