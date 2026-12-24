#include "game.h"
#include <string.h>

bool in_bounds(int x, int y) {
    return x >= 0 && x < GAME_FIELD_SIZE && y >= 0 && y < GAME_FIELD_SIZE;
}

void game_field_init(map *m) {
    if (m == NULL) return;
    memset(m, 0, sizeof(*m));
}

bool cell_is_buildable(const map *f, int x, int y) {
    if (f == NULL) return false;
    if (!in_bounds(x, y) || f->cells[y][x] != CELL_EMPTY)
        return false;

    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (dx == 0 && dy == 0) continue;
            int nx = x + dx, ny = y + dy;
            if (in_bounds(nx, ny) && f->cells[ny][nx] == CELL_SHIP)
                return false;
        }
    return true;
}

bool ship_fits(const map *f, int x, int y, int len, bool horiz) {
    if (f == NULL) return false;
    for (int i = 0; i < len; i++) {
        int cx = horiz ? x + i : x;
        int cy = horiz ? y : y + i;
        if (!cell_is_buildable(f, cx, cy))
            return false;
    }
    return true;
}

bool game_place_ship(map *f, int x, int y, int len, bool horiz) {
    if (f == NULL) return false;
    if (len < 1 || len > GAME_FIELD_SIZE) return false;
    if (!ship_fits(f, x, y, len, horiz)) return false;
    for (int i = 0; i < len; i++) {
        int cx = horiz ? x + i : x;
        int cy = horiz ? y : y + i;
        f->cells[cy][cx] = CELL_SHIP;
    }
    f->ships_left++;
    return true;
}

int ship_alive_cells(const map *f, int x, int y) {
    if (f == NULL || !in_bounds(x, y)) return 0;
    int stack[GAME_FIELD_SIZE * GAME_FIELD_SIZE][2];
    int top = 0;
    bool seen[GAME_FIELD_SIZE][GAME_FIELD_SIZE];

    if (f->cells[y][x] != CELL_HIT && f->cells[y][x] != CELL_SHIP)
        return 0;
    memset(seen, 0, sizeof(seen));
    stack[top][0] = x;
    stack[top][1] = y;
    top++;

    int alive_count = 0;

    while (top > 0) {
        top--;
        int cx = stack[top][0], cy = stack[top][1];
        if (seen[cy][cx]) continue;
        seen[cy][cx] = true;
        if (f->cells[cy][cx] == CELL_SHIP) alive_count++;

        for (int d = 0; d < 4; d++) {
            static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            int nx = cx + dirs[d][0], ny = cy + dirs[d][1];
            if (in_bounds(nx, ny) && !seen[ny][nx] &&
                (f->cells[ny][nx] == CELL_SHIP || f->cells[ny][nx] == CELL_HIT)) {
                if (top >= GAME_FIELD_SIZE * GAME_FIELD_SIZE) break;
                stack[top][0] = nx;
                stack[top][1] = ny;
                top++;
            }
        }
    }
    return alive_count;
}

void ship_mark_sunk(map *f, int x, int y) {
    if (f == NULL || !in_bounds(x, y)) return;
    int stack[GAME_FIELD_SIZE * GAME_FIELD_SIZE][2];
    int top = 0;
    bool seen[GAME_FIELD_SIZE][GAME_FIELD_SIZE];

    memset(seen, 0, sizeof(seen));
    stack[top][0] = x;
    stack[top][1] = y;
    top++;
    while (top > 0) {
        top--;
        int cx = stack[top][0], cy = stack[top][1];
        if (seen[cy][cx]) continue;
        seen[cy][cx] = true;
        f->cells[cy][cx] = CELL_SUNK;
        for (int d = 0; d < 4; d++) {
            static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            int nx = cx + dirs[d][0], ny = cy + dirs[d][1];
            if (in_bounds(nx, ny) && !seen[ny][nx] && f->cells[ny][nx] == CELL_HIT) {
                if (top >= GAME_FIELD_SIZE * GAME_FIELD_SIZE) break;
                stack[top][0] = nx;
                stack[top][1] = ny;
                top++;
            }
        }
    }
}

game_shot shoot(map *f, int x, int y) {
    if (f == NULL || !in_bounds(x, y)) return SHOT_ALREADY;
    game_cell c = f->cells[y][x];
    if (c == CELL_MISS || c == CELL_HIT || c == CELL_SUNK)
        return SHOT_ALREADY;
    if (c == CELL_EMPTY) {
        f->cells[y][x] = CELL_MISS;
        return SHOT_MISS;
    }

    f->cells[y][x] = CELL_HIT;
    if (ship_alive_cells(f, x, y) > 0)
        return SHOT_HIT;

    ship_mark_sunk(f, x, y);
    f->ships_left--;
    return f->ships_left <= 0 ? SHOT_WIN : SHOT_SUNK;
}

const char *game_shot_name(game_shot s) {
    static const char *names[] = {
        [SHOT_ALREADY] = "ALREADY", [SHOT_MISS] = "MISS", [SHOT_HIT] = "HIT", [SHOT_SUNK] = "SUNK", [SHOT_WIN] = "WIN"
    };
    if ((unsigned) s >= (unsigned) (sizeof(names) / sizeof(names[0]))) return "UNKNOWN";
    return names[s];
}
