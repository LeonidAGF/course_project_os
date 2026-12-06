#pragma once
#include <stdbool.h>

#define GAME_FIELD_SIZE 10
#define GAME_FLEET_SHIPS 10

typedef enum {
    CELL_EMPTY, //вода
    CELL_MISS, //мимо
    CELL_SHIP, //палуба цела
    CELL_HIT, //палуба подбита корабль жив
    CELL_SUNK //палуба потопленного корабля
} game_cell;

//результат выстрела
typedef enum {
    SHOT_ALREADY, //сюда уже стреляли
    SHOT_MISS,
    SHOT_HIT,
    SHOT_SUNK, //корабль потоплен, игра продолжается
    SHOT_WIN //потоплен последний корабль
} game_shot;

typedef struct {
    enum game_cell cells[GAME_FIELD_SIZE][GAME_FIELD_SIZE];
    int ships_left;
} map;

void game_field_init(map *m);

bool game_place_ship(map *f, int x, int y, int len, bool horiz);

game_shot shoot(map *f, int x, int y);

const char *game_shot_name(game_shot s);
