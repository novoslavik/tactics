#include "map.h"

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>

bool map_parse(Map& m, const std::string& text, std::string& error) {
    m = Map();
    std::vector<std::string> rows;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] != ';') rows.push_back(line);
        start = end + 1;
    }
    while (!rows.empty() && rows.back().find_first_not_of(" _") == std::string::npos) rows.pop_back();
    while (!rows.empty() && rows.front().find_first_not_of(" _") == std::string::npos) rows.erase(rows.begin());
    if (rows.empty()) {
        error = "the map is empty";
        return false;
    }

    m.H = (int)rows.size();
    for (const std::string& r : rows) m.W = std::max(m.W, (int)r.size());
    m.cells.assign((size_t)m.W * m.H, CELL_VOID);
    bool squadSeen[4] = {};
    for (int y = 0; y < m.H; ++y)
        for (int x = 0; x < (int)rows[y].size(); ++x) {
            char c = rows[y][x];
            Cell& cell = m.cells[(size_t)y * m.W + x];
            switch (c) {
                case ' ':
                case '_': cell = CELL_VOID; break;
                case '.': cell = CELL_FLOOR; break;
                case '#': cell = CELL_WALL; break;
                case 'o': cell = CELL_COVER; break;
                case 'e':
                    cell = CELL_FLOOR;
                    m.enemyStart.push_back({x, y});
                    break;
                case '1':
                case '2':
                case '3':
                case '4': {
                    int i = c - '1';
                    if (squadSeen[i]) {
                        error = std::string("squad start ") + c + " appears twice";
                        return false;
                    }
                    squadSeen[i] = true;
                    cell = CELL_FLOOR;
                    m.squadStart[i] = {x, y};
                    break;
                }
                default:
                    error = std::string("unknown character '") + c + "' in row " + std::to_string(y + 1);
                    return false;
            }
        }
    for (int i = 0; i < 4; ++i) {
        if (!squadSeen[i]) break;
        m.squadCount = i + 1;
    }
    for (int i = m.squadCount; i < 4; ++i)
        if (squadSeen[i]) {
            error = "squad starts must be numbered from 1 without gaps";
            return false;
        }
    if (m.squadCount == 0) {
        error = "the map has no squad start (1-4)";
        return false;
    }
    return true;
}

void move_field(const Map& m, GridPos origin, int budget, const std::vector<GridPos>& occupied, MoveField& f) {
    f.W = m.W;
    f.H = m.H;
    f.origin = origin;
    f.cost.assign((size_t)m.W * m.H, -1);
    f.prev.assign((size_t)m.W * m.H, -1);
    if (!m.in(origin.x, origin.y)) return;

    std::vector<uint8_t> blocked((size_t)m.W * m.H, 0);
    for (const GridPos& p : occupied)
        if (m.in(p.x, p.y)) blocked[(size_t)p.y * m.W + p.x] = 1;
    auto free_cell = [&](int x, int y) { return m.walkable(x, y) && !blocked[(size_t)y * m.W + x]; };

    using Node = std::pair<int, int>;  // (cost, index)
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    const int o = origin.y * m.W + origin.x;
    f.cost[o] = 0;
    open.push({0, o});
    static const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1}, DY[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty()) {
        auto [c, i] = open.top();
        open.pop();
        if (c != f.cost[i]) continue;  // stale entry
        const int x = i % m.W, y = i / m.W;
        for (int d = 0; d < 8; ++d) {
            const int nx = x + DX[d], ny = y + DY[d];
            if (!free_cell(nx, ny)) continue;
            const bool diagonal = d >= 4;
            // No squeezing past the corner of a wall, crate or another unit.
            if (diagonal && (!free_cell(nx, y) || !free_cell(x, ny))) continue;
            const int nc = c + (diagonal ? AP_DIAGONAL : AP_STEP);
            if (nc > budget) continue;
            const int ni = ny * m.W + nx;
            if (f.cost[ni] < 0 || nc < f.cost[ni]) {
                f.cost[ni] = nc;
                f.prev[ni] = i;
                open.push({nc, ni});
            }
        }
    }
}

bool move_path(const MoveField& f, GridPos target, std::vector<GridPos>& path) {
    path.clear();
    if (f.cost_at(target) < 0) return false;
    for (int i = target.y * f.W + target.x; i >= 0 && i != f.origin.y * f.W + f.origin.x; i = f.prev[i])
        path.push_back({i % f.W, i / f.W});
    std::reverse(path.begin(), path.end());
    return true;
}
