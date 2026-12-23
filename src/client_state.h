#pragma once
#include <stdint.h>

#include "game.h"

typedef enum {
    STATE_MENU,
    STATE_LOBBY,
    STATE_PLAYING
} client_state_t;

typedef struct {
    client_state_t state;
    int64_t room_id;
    int my_slot;
    int my_turn;
    map my_board;
    map enemy_board;
    int enemy_ships_left;
    int my_ships_left;
} client_game_t;

void client_game_init(client_game_t *g);

void client_game_reset_boards(client_game_t *g);

void client_game_print_boards(client_game_t *g);
