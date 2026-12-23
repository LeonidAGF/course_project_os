#include "client_state.h"
#include <stdio.h>
#include <string.h>

void client_game_init(client_game_t *g) {
    g->state = STATE_MENU;
    g->room_id = 0;
    g->my_slot = -1;
    g->my_turn = 0;
    client_game_reset_boards(g);
}

void client_game_reset_boards(client_game_t *g) {
    game_field_init(&g->my_board);
    game_field_init(&g->enemy_board);
    g->my_ships_left = GAME_FLEET_SHIPS;
    g->enemy_ships_left = GAME_FLEET_SHIPS;
}

void client_game_print_boards(client_game_t *g) {
    printf("\n");


    printf("        MY BOARD                        ENEMY BOARD\n");

    printf("    ");
    for (int x = 0; x < GAME_FIELD_SIZE; x++)
        printf("%d ", x);
    printf("             ");
    for (int x = 0; x < GAME_FIELD_SIZE; x++)
        printf("%d ", x);
    printf("\n");

    for (int y = 0; y < GAME_FIELD_SIZE; y++) {

        printf(" %d |", y);
        for (int x = 0; x < GAME_FIELD_SIZE; x++) {
            game_cell c = g->my_board.cells[y][x];
            char ch = '.';
            if (c == CELL_SHIP)
                ch = '#';
            else if (c == CELL_HIT)
                ch = 'X';
            else if (c == CELL_MISS)
                ch = 'o';
            else if (c == CELL_SUNK)
                ch = 'S';
            printf("%c ", ch);
        }
        printf("|        ");

        printf(" %d |", y);
        for (int x = 0; x < GAME_FIELD_SIZE; x++) {
            game_cell c = g->enemy_board.cells[y][x];
            char ch = '.';
            if (c == CELL_HIT)
                ch = 'X';
            else if (c == CELL_MISS)
                ch = 'o';
            else if (c == CELL_SUNK)
                ch = 'S';
            printf("%c ", ch);
        }
        printf("|\n");
    }
    printf("\n");
}
