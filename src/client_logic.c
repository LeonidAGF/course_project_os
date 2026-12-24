#include "client_logic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <zmq.h>

void clear_screen(void) {
    printf("\033[2J\033[H");
    fflush(stdout);
}

int recv_one(net_client *c, str_t *msg, int timeout_ms) {
    if (c == NULL || c->socket == NULL || msg == NULL) return -1;
    zmq_msg_t frame;
    msg->len = 0;
    if (msg->data != NULL) msg->data[0] = '\0';

    if (timeout_ms >= 0) {
        if (zmq_setsockopt(c->socket, ZMQ_RCVTIMEO, &timeout_ms, sizeof(timeout_ms)) != 0)
            return -1;
    }

    if (zmq_msg_init(&frame) != 0) return -1;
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
    if (c == NULL || c->socket == NULL || msg == NULL || msg->data == NULL) return -1;
    return zmq_send(c->socket, msg->data, msg->len, 0) < 0 ? -1 : 1;
}

void process_message(client_game_t *game, const char *msg) {
    if (game == NULL || msg == NULL) return;

    if (strncmp(msg, "LOGIN_OK", 8) == 0) {
        printf("\r\033[KLogged in successfully!\n");
    } else if (strncmp(msg, "CREATED", 7) == 0) {
        long long r_id = 0;
        int slot = -1;
        if (sscanf(msg, "CREATED %lld %d", &r_id, &slot) == 2) {
            game->state = STATE_LOBBY;
            game->room_id = r_id;
            game->my_slot = slot;
            printf("\r\033[K\nCreated lobby %lld as player %d. Waiting for opponent...\n", (long long) game->room_id,
                   slot);
        }
    } else if (strncmp(msg, "JOINED", 6) == 0) {
        long long r_id = 0;
        int slot = -1;
        if (sscanf(msg, "JOINED %lld %d", &r_id, &slot) == 2) {
            game->state = STATE_LOBBY;
            game->room_id = r_id;
            game->my_slot = slot;
            printf("\r\033[K\nJoined lobby %lld as player %d. Waiting for opponent...\n", (long long) game->room_id,
                   slot);
        }
    } else if (strncmp(msg, "LOBBY_LIST", 10) == 0) {
        printf("\r\033[KAvailable lobbies: %s\n", msg + 10);
    } else if (strncmp(msg, "STARTED", 7) == 0) {
        long long r_id = 0;
        int my_slot = -1, turn_slot = -1;
        char board_str[101] = {0};
        if (sscanf(msg, "STARTED %lld %d %d %100s", &r_id, &my_slot, &turn_slot, board_str) == 4) {
            game->state = STATE_PLAYING;
            game->room_id = r_id;
            game->my_slot = my_slot;
            game->my_turn = (turn_slot == my_slot);
            client_game_reset_boards(game);
            int idx = 0;
            for (int y = 0; y < GAME_FIELD_SIZE; y++) {
                for (int x = 0; x < GAME_FIELD_SIZE; x++) {
                    if (board_str[idx] == '1')
                        game->my_board.cells[y][x] = CELL_SHIP;
                    else
                        game->my_board.cells[y][x] = CELL_EMPTY;
                    idx++;
                }
            }
            clear_screen();
            printf("Game started! ");
            if (game->my_turn) printf("Your turn.\n");
            else printf("Opponent's turn.\n");
            client_game_print_boards(game);
        }
    } else if (strncmp(msg, "HIT", 3) == 0 || strncmp(msg, "MISS", 4) == 0 || strncmp(msg, "SUNK", 4) == 0 ||
               strncmp(msg, "WIN", 3) == 0) {
        int x = 0, y = 0;
        char res[10] = {0};
        if (sscanf(msg, "%9s %d %d", res, &x, &y) == 3 && in_bounds(x, y)) {
            if (strcmp(res, "HIT") == 0) game->enemy_board.cells[y][x] = CELL_HIT;
            else if (strcmp(res, "MISS") == 0) {
                game->enemy_board.cells[y][x] = CELL_MISS;
                game->my_turn = 0;
            } else if (strcmp(res, "SUNK") == 0) {
                game->enemy_board.cells[y][x] = CELL_SUNK;
                game->enemy_ships_left--;
            } else if (strcmp(res, "WIN") == 0) {
                game->enemy_board.cells[y][x] = CELL_SUNK;
                printf("\n*** YOU WIN! ***\n");
                game->state = STATE_MENU;
                return;
            }

            if (strcmp(res, "MISS") == 0) game->my_turn = 0;
            else game->my_turn = 1;
            clear_screen();
            client_game_print_boards(game);
        }
    } else if (strncmp(msg, "OPP_", 4) == 0) {
        int x = 0, y = 0;
        char res[10] = {0};
        if (sscanf(msg + 4, "%9s %d %d", res, &x, &y) == 3 && in_bounds(x, y)) {
            if (strcmp(res, "HIT") == 0) game->my_board.cells[y][x] = CELL_HIT;
            else if (strcmp(res, "MISS") == 0) {
                game->my_board.cells[y][x] = CELL_MISS;
                game->my_turn = 1;
            } else if (strcmp(res, "SUNK") == 0) {
                game->my_board.cells[y][x] = CELL_SUNK;
                game->my_ships_left--;
            } else if (strcmp(res, "WIN") == 0) {
                game->my_board.cells[y][x] = CELL_SUNK;
                printf("\n*** YOU LOSE! ***\n");
                game->state = STATE_MENU;
                return;
            }

            if (strcmp(res, "MISS") == 0) game->my_turn = 1;
            else game->my_turn = 0;
            clear_screen();
            client_game_print_boards(game);
        }
    } else if (strcmp(msg, "INVITE_SENT") == 0) {
        printf("\r\033[KInvite sent successfully.\n");
    } else if (strncmp(msg, "INVITE ", 7) == 0) {
        char sender[64] = {0};
        long long r_id = 0;
        if (sscanf(msg, "INVITE %63s %lld", sender, &r_id) == 2) {
            printf("\r\033[K\n!!! Player '%s' invited you to game %lld. Type 'join %lld' to accept.\n", sender,
                   (long long) r_id, (long long) r_id);
        }
    } else if (strncmp(msg, "ERR", 3) == 0) {
        printf("\r\033[KServer error: %s\n", msg);
    } else if (strcmp(msg, "BYE") == 0) {
        printf("\r\033[KDisconnected from server.\n");
    } else {
        printf("\r\033[K<< %s\n", msg);
    }
}

int drain(net_client *c, client_game_t *game) {
    if (c == NULL || game == NULL) return 0;
    str_t msg;
    str_init(&msg);
    int received = 0;
    for (;;) {
        int rc = recv_one(c, &msg, 50);
        if (rc != 1) break;
        if (msg.data != NULL) {
            process_message(game, msg.data);
        }
        received = 1;
    }
    str_free(&msg);
    return received;
}

void send_simple(net_client *c, const char *text) {
    if (c == NULL || text == NULL) return;
    str_t msg;
    str_init(&msg);
    if (!str_cat_cstr(&msg, text)) {
        str_free(&msg);
        return;
    }
    if (send_text(c, &msg) < 0) printf("send failed\n");
    str_free(&msg);
}

void send_word_arg(net_client *c, const char *word, const char *arg) {
    if (c == NULL || word == NULL || arg == NULL) return;
    str_t msg;
    str_init(&msg);
    if (!str_cat_cstr(&msg, word) || !str_cat_cstr(&msg, arg) || !str_cat_char(&msg, '\n')) {
        str_free(&msg);
        return;
    }
    if (send_text(c, &msg) < 0) printf("send failed\n");
    str_free(&msg);
}

void send_move(net_client *c, int x, int y) {
    if (c == NULL) return;
    str_t msg;
    str_init(&msg);
    if (!str_cat_cstr(&msg, "MOVE ") || !str_cat_int(&msg, x) || !str_cat_char(&msg, ' ') || !str_cat_int(&msg, y) ||
        !str_cat_char(&msg, '\n')) {
        str_free(&msg);
        return;
    }
    if (send_text(c, &msg) < 0) printf("send failed\n");
    str_free(&msg);
}
