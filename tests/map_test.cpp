// Headless tests for the map parser and movement rules. No window, GPU or sound card needed.
#include <cstdio>
#include <string>
#include <vector>

#include "map.h"

static int g_failed = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failed;                                                \
        }                                                              \
    } while (0)

static Map parse(const char* text) {
    Map m;
    std::string err;
    bool ok = map_parse(m, text, err);
    if (!ok) std::printf("parse error: %s\n", err.c_str());
    CHECK(ok);
    return m;
}

static void test_parse() {
    Map m = parse(
        "; a comment line\n"
        "#####\n"
        "#1.e#\r\n"
        "#o2.\n"
        "#####\n");
    CHECK(m.W == 5 && m.H == 4);
    CHECK(m.at(0, 0) == CELL_WALL);
    CHECK(m.at(1, 2) == CELL_COVER);
    CHECK(m.at(4, 2) == CELL_VOID);  // short row padded with nothing
    CHECK(m.squadCount == 2);
    CHECK(m.squadStart[0] == (GridPos{1, 1}));
    CHECK(m.squadStart[1] == (GridPos{2, 2}));
    CHECK(m.enemyStart.size() == 1 && m.enemyStart[0] == (GridPos{3, 1}));
    CHECK(m.walkable(1, 1) && !m.walkable(1, 2) && !m.walkable(-1, 0));

    Map bad;
    std::string err;
    CHECK(!map_parse(bad, "#.x#\n#1.#\n", err) && err.find('x') != std::string::npos);
    CHECK(!map_parse(bad, "....\n", err));          // no squad
    CHECK(!map_parse(bad, "1..1\n", err));          // duplicate start
    CHECK(!map_parse(bad, "1.3.\n", err));          // gap in numbering
}

static void test_costs() {
    Map m = parse(
        "1....\n"
        ".....\n"
        ".....\n");
    MoveField f;
    move_field(m, {0, 0}, 100, {}, f);
    CHECK(f.cost_at({0, 0}) == 0);
    CHECK(f.cost_at({1, 0}) == AP_STEP);
    CHECK(f.cost_at({1, 1}) == AP_DIAGONAL);
    CHECK(f.cost_at({4, 2}) == 2 * AP_DIAGONAL + 2 * AP_STEP);
    CHECK(f.cost_at({9, 9}) == -1);

    move_field(m, {0, 0}, 4, {}, f);  // budget limit
    CHECK(f.cost_at({2, 0}) == 4);
    CHECK(f.cost_at({3, 0}) == -1);
    CHECK(f.cost_at({2, 2}) == -1);  // 2 diagonals = 6 AP
}

static void test_walls_and_corners() {
    Map m = parse(
        "1#.\n"
        "...\n");
    MoveField f;
    move_field(m, {0, 0}, 100, {}, f);
    CHECK(f.cost_at({1, 0}) == -1);  // wall
    // (0,0) -> (1,1) diagonal would cut the wall's corner: must go down, then right.
    CHECK(f.cost_at({1, 1}) == 2 * AP_STEP);
    std::vector<GridPos> path;
    CHECK(move_path(f, {2, 0}, path));
    // Down, right, right, up: both diagonals would cut the wall's corners.
    CHECK(path.size() == 4 && path.front() == (GridPos{0, 1}) && path.back() == (GridPos{2, 0}));
    CHECK(f.cost_at({2, 0}) == 4 * AP_STEP);
    CHECK(!move_path(f, {1, 0}, path) && path.empty());
}

static void test_units_block() {
    Map m = parse(
        "###\n"
        "1.e\n"
        "###\n");
    MoveField f;
    move_field(m, {0, 1}, 100, {{1, 1}}, f);
    CHECK(f.cost_at({1, 1}) == -1);
    CHECK(f.cost_at({2, 1}) == -1);  // can't walk through a unit in a corridor
}

int main() {
    test_parse();
    test_costs();
    test_walls_and_corners();
    test_units_block();
    if (g_failed) {
        std::printf("%d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("all map tests passed\n");
    return 0;
}
