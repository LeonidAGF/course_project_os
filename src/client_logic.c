#include "client_logic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <zmq.h>

void clear_screen() {
    printf("\033[2J\033[H");
    fflush(stdout);
}

int recv_one(net_client *c, str_t *msg, int timeout_ms) {
    zmq_msg_t frame;
    msg->len = 0;
    if (msg->data != NULL)
        msg->data[0] = '\0';

    if (timeout_ms >= 0)
        zmq_setsockopt(c->socket, ZMQ_RCVTIMEO, &timeout_ms, sizeof(timeout_ms));

    zmq_msg_init(&frame);
    int rc = zmq_msg_recv(&frame, c->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&frame);
        return errno == EAGAIN ? 0 : -1;
    }

    int ok = str_cat_bytes(msg, (const char *) zmq_msg_data(&frame), zmq_msg_size(&frame));
    zmq_msg_close(&frame);
    return ok ? 1 : -1;
}

int send_text(net_client *c, const str_t *msg) {
    return zmq_send(c->socket, msg->data, msg->len, 0) < 0 ? -1 : 1;
}

void process_message(client_game_t *game, const char *msg) {
    if (strncmp(msg, "LOGIN_OK", 8) == 0) {
        printf("\r\033[KLogged in successfully!\n");
    }
    else if (strncmp(msg, "CREATED", 7) == 0) {
        long long r_id;
        int slot;
        sscanf(msg, "CREATED %lld %d", &r_id, &slot);
        game->state = STATE_LOBBY;
        game->room_id = r_id;
        game->my_slot = slot;
        printf("\r\033[K\nCreated lobby %lld as player %d. Waiting for opponent...\n", (long long) game->room_id, slot);
    }
    else if (strncmp(msg, "JOINED", 6) == 0) {
        long long r_id;
        int slot;
        sscanf(msg, "JOINED %lld %d", &r_id, &slot);
        game->state = STATE_LOBBY;
        game->room_id = r_id;
        game->my_slot = slot;
        printf("\r\033[K\nJoined lobby %lld as player %d. Waiting for opponent...\n", (long long) game->room_id, slot);
    }
    else if (strncmp(msg, "LOBBY_LIST", 10) == 0) {
        printf("\r\033[KAvailable lobbies: %s\n", msg + 10);
    }
    else if (strncmp(msg, "STARTED", 7) == 0) {
        long long r_id;
        int my_slot, turn_slot;
        char board_str[101] = {0};
        sscanf(msg, "STARTED %lld %d %d %100s", &r_id, &my_slot, &turn_slot, board_str);
        game->state = STATE_PLAYING;
        game->room_id = r_id;
        game->my_slot = my_slot;
        game->my_turn = (turn_slot == my_slot);
        client_game_reset_boards(game);
        int idx = 0;
        for (int y = 0; y < 10; y++) {
            for (int x = 0; x < 10; x++) {
                if (board_str[idx] == '1')
                    game->my_board.cells[y][x] = CELL_SHIP;
                else
                    game->my_board.cells[y][x] = CELL_EMPTY;
                idx++;
            }
        }
        clear_screen();
        printf("Game started! ");
        if (game->my_turn)
            printf("Your turn.\n");
        else
            printf("Opponent's turn.\n");
        client_game_print_boards(game);
    }
    else if (strncmp(msg, "HIT", 3) == 0 || strncmp(msg, "MISS", 4) == 0 || strncmp(msg, "SUNK", 4) == 0 ||strncmp(msg, "WIN", 3) == 0) {
        int x, y;
        char res[10] = {0};
        sscanf(msg, "%s %d %d", res, &x, &y);
        if (strcmp(res, "HIT") == 0)
            game->enemy_board.cells[y][x] = CELL_HIT;
        else if (strcmp(res, "MISS") == 0) {
            game->enemy_board.cells[y][x] = CELL_MISS;
            game->my_turn = 0;
        }
        else if (strcmp(res, "SUNK") == 0) {
            game->enemy_board.cells[y][x] = CELL_SUNK;
            game->enemy_ships_left--;
        }
        else if (strcmp(res, "WIN") == 0) {
            game->enemy_board.cells[y][x] = CELL_SUNK;
            printf("\n*** YOU WIN! ***\n");
            game->state = STATE_MENU;
            return;
        }

        if (strcmp(res, "MISS") == 0)
            game->my_turn = 0;
        else
            game->my_turn = 1;
        clear_screen();
        client_game_print_boards(game);
    }
    else if (strncmp(msg, "OPP_", 4) == 0) {
        int x, y;
        char res[10] = {0};
        sscanf(msg + 4, "%s %d %d", res, &x, &y);
        if (strcmp(res, "HIT") == 0)
            game->my_board.cells[y][x] = CELL_HIT;
        else if (strcmp(res, "MISS") == 0) {
            game->my_board.cells[y][x] = CELL_MISS;
            game->my_turn = 1;
        }
        else if (strcmp(res, "SUNK") == 0) {
            game->my_board.cells[y][x] = CELL_SUNK;
            game->my_ships_left--;
        }
        else if (strcmp(res, "WIN") == 0) {
            game->my_board.cells[y][x] = CELL_SUNK;
            printf("\n*** YOU LOSE! ***\n");
            game->state = STATE_MENU;
            return;
        }

        if (strcmp(res, "MISS") == 0)
            game->my_turn = 1;
        else
            game->my_turn = 0;
        clear_screen();
        client_game_print_boards(game);
    }
    else if (strcmp(msg, "INVITE_SENT") == 0) {
        printf("\r\033[KInvite sent successfully.\n");
    }
    else if (strncmp(msg, "INVITE ", 7) == 0) {
        char sender[64] = {0};
        long long r_id;
        sscanf(msg, "INVITE %63s %lld", sender, &r_id);
        printf("\r\033[K\n!!! Player '%s' invited you to game %lld. Type 'join %lld' to accept.\n", sender,(long long) r_id, (long long) r_id);
    }
    else if (strncmp(msg, "ERR", 3) == 0) {
        printf("\r\033[KServer error: %s\n", msg);
    }
    else if (strcmp(msg, "BYE") == 0) {
        printf("\r\033[KDisconnected from server.\n");
    }
    else {
        printf("\r\033[K<< %s\n", msg);
    }
}

int drain(net_client *c, client_game_t *game) {
    str_t msg;
    str_init(&msg);
    int received = 0;
    for (;;) {
        int rc = recv_one(c, &msg, 50);
        if (rc != 1)
            break;
        process_message(game, msg.data);
        received = 1;
    }
    str_free(&msg);
    return received;
}

void send_simple(net_client *c, const char *text) {
    str_t msg;
    str_init(&msg);
    str_cat_cstr(&msg, text);
    if (send_text(c, &msg) < 0)
        printf("send failed\n");
    str_free(&msg);
}

void send_word_arg(net_client *c, const char *word, const char *arg) {
    str_t msg;
    str_init(&msg);
    str_cat_cstr(&msg, word);
    str_cat_cstr(&msg, arg);
    str_cat_char(&msg, '\n');
    if (send_text(c, &msg) < 0)
        printf("send failed\n");
    str_free(&msg);
}

void send_move(net_client *c, int x, int y) {
    str_t msg;
    str_init(&msg);
    str_cat_cstr(&msg, "MOVE ");
    str_cat_int(&msg, x);
    str_cat_char(&msg, ' ');
    str_cat_int(&msg, y);
    str_cat_char(&msg, '\n');
    if (send_text(c, &msg) < 0)
        printf("send failed\n");
    str_free(&msg);
}
