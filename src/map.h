#pragma once
// Tactical map and movement rules. No rendering or platform code here (unit-tested headless).
//
// Maps are ASCII text, one character per cell:
//   .  floor             #  wall (blocks movement and sight)
//   o  low cover (crate, barrier: blocks movement, not sight)
//   1-4  squad member start (on floor)     e  enemy start (on floor)
//   space or _  nothing (outside the level)
// Lines starting with ';' are comments. Rows may have different lengths.

#include <cstdint>
#include <string>
#include <vector>

enum Cell : uint8_t { CELL_VOID, CELL_FLOOR, CELL_WALL, CELL_COVER };

struct GridPos {
    int x = 0, y = 0;
    bool operator==(const GridPos& o) const { return x == o.x && y == o.y; }
    bool operator!=(const GridPos& o) const { return !(*this == o); }
};

struct Map {
    int W = 0, H = 0;
    std::vector<Cell> cells;          // W * H, row-major
    GridPos squadStart[4];            // valid for the first squadCount entries
    int squadCount = 0;
    std::vector<GridPos> enemyStart;

    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }
    Cell at(int x, int y) const { return in(x, y) ? cells[(size_t)y * W + x] : CELL_VOID; }
    bool walkable(int x, int y) const { return at(x, y) == CELL_FLOOR; }
};

// Parses map text. On failure returns false and explains why in `error`.
bool map_parse(Map& m, const std::string& text, std::string& error);

// Action points: an orthogonal step costs 2, a diagonal one 3 (~1.5x the distance).
constexpr int AP_STEP = 2;
constexpr int AP_DIAGONAL = 3;

// Every cell a unit at `origin` can reach with `budget` AP, with the cheapest cost and the
// previous cell on that route. Cells in `occupied` (other units) can't be entered or crossed.
// Diagonal steps may not cut the corner of a wall or cover.
struct MoveField {
    int W = 0, H = 0;
    GridPos origin;
    std::vector<int> cost;  // AP to reach the cell, -1 if unreachable within the budget
    std::vector<int> prev;  // index of the previous cell, -1 for the origin / unreachable

    int cost_at(GridPos p) const { return p.x >= 0 && p.y >= 0 && p.x < W && p.y < H ? cost[(size_t)p.y * W + p.x] : -1; }
};
void move_field(const Map& m, GridPos origin, int budget, const std::vector<GridPos>& occupied, MoveField& out);

// The route from the field's origin to `target`: the cells to step into, in order (origin
// excluded, target included). Returns false if `target` is unreachable.
bool move_path(const MoveField& f, GridPos target, std::vector<GridPos>& path);
