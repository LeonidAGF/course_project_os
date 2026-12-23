#pragma once
#include <stdbool.h>

#define GAME_FIELD_SIZE 10
#define GAME_FLEET_SHIPS 10

typedef enum {
    CELL_EMPTY,
    CELL_MISS,
    CELL_SHIP,
    CELL_HIT,
    CELL_SUNK
} game_cell;

typedef enum {
    SHOT_ALREADY,
    SHOT_MISS,
    SHOT_HIT,
    SHOT_SUNK,
    SHOT_WIN
} game_shot;

typedef struct {
    game_cell cells[GAME_FIELD_SIZE][GAME_FIELD_SIZE];
    int ships_left;
} map;

void game_field_init(map *m);

bool game_place_ship(map *f, int x, int y, int len, bool horiz);

game_shot shoot(map *f, int x, int y);

const char *game_shot_name(game_shot s);

bool in_bounds(int x, int y);

bool cell_is_buildable(const map *f, int x, int y);

bool ship_fits(const map *f, int x, int y, int len, bool horiz);

void ship_mark_sunk(map *f, int x, int y);

int ship_alive_cells(const map *f, int x, int y);
