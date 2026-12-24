#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
#include <zmq.h>

#include "net.h"
#include "user.h"
#include "lobby.h"
#include "game.h"
#include "utils.h"
#include "server_state.h"
#include "server_logic.h"

user_bd users;
lobby_bd lobbies;
conn_bd conns;
match_bd matches;

int main(int argc, char **argv) {
    const char *endpoint = argc > 1 ? argv[1] : "tcp://*:1111";

    user_bd_init(&users);
    lobby_bd_init(&lobbies);
    conn_bd_init(&conns);
    match_bd_init(&matches);
    srand((unsigned) time(NULL));

    net_server *s = server_create(endpoint);
    if (s == NULL) {
        fprintf(stderr, "bind failed: %s\n", endpoint);

        user_bd_free(&users);
        lobby_bd_free(&lobbies);
        conn_bd_free(&conns);
        match_bd_free(&matches);
        return 1;
    }

    int timeout = 100;
    if (zmq_setsockopt(s->socket, ZMQ_RCVTIMEO, &timeout, sizeof(timeout)) != 0) {
        fprintf(stderr, "setsockopt failed\n");

        server_destroy(s);
        user_bd_free(&users);
        lobby_bd_free(&lobbies);
        conn_bd_free(&conns);
        match_bd_free(&matches);
        return 1;
    }

    printf("server on %s\n", endpoint);
    fflush(stdout);

    str_t msg;
    str_init(&msg);
    identity_t identity;
    identity_init(&identity);

    for (;;) {
        int rc = recv_request(s, &identity, &msg);
        if (rc == 0)
            continue;
        if (rc < 0) {
            fprintf(stderr, "receive error\n");
            break;
        }

        trim_eol(&msg);
        if (msg.data == NULL)
            continue;

        conn_t *c = conn_bd_find_by_identity(&conns, &identity);

        if (strncmp(msg.data, "LOGIN ", 6) == 0) {
            if (c != NULL) {
                str_t out;
                str_init(&out);
                if (str_cat_cstr(&out, "LOGIN_OK ") && str_cat_int64(&out, c->uid) && str_cat_char(&out, ' ') &&
                    (c->name.data == NULL || str_cat_cstr(&out, c->name.data)) && str_cat_char(&out, '\n') &&
                    out.data != NULL)
                    reply_static(s, &identity, out.data);
                str_free(&out);
                continue;
            }

            str_t name;
            str_init(&name);
            scan_name(&name, msg.data + 6);
            if (name.len == 0 || name.data == NULL) {
                reply_static(s, &identity, "ERR BAD_NAME\n");
                str_free(&name);
                continue;
            }

            user *existing = user_bd_find_by_name(&users, name.data);
            if (existing != NULL && conn_bd_find_by_uid(&conns, existing->id) != NULL) {
                reply_static(s, &identity, "ERR NAME_BUSY\n");
                str_free(&name);
                continue;
            }

            int64_t uid = user_login(&users, name.data, identity.data, identity.len);
            if (uid == 0) {
                reply_static(s, &identity, "ERR INTERNAL\n");
                str_free(&name);
                continue;
            }

            c = conn_bd_add(&conns);
            if (!c) {
                reply_static(s, &identity, "ERR FULL\n");
                str_free(&name);
                continue;
            }

            c->uid = uid;
            c->slot = -1;
            c->room = 0;
            if (!str_cat_cstr(&c->name, name.data) || !identity_copy(&c->identity, identity.data, identity.len)) {
                conn_bd_remove(&conns, (size_t) (c - conns.conns));
                reply_static(s, &identity, "ERR INTERNAL\n");
                str_free(&name);
                continue;
            }

            str_t out;
            str_init(&out);
            if (str_cat_cstr(&out, "LOGIN_OK ") && str_cat_int64(&out, uid) && str_cat_char(&out, ' ') &&
                str_cat_cstr(&out, name.data) && str_cat_char(&out, '\n') && out.data != NULL)
                reply_static(s, &identity, out.data);
            str_free(&out);
            str_free(&name);
            continue;
        }

        if (c == NULL) {
            reply_static(s, &identity, "ERR LOGIN_FIRST\n");
            continue;
        }

        if (str_equals(&msg, "CREATE")) {
            int64_t room_id = lobby_create(&lobbies);
            if (room_id == 0) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }

            int slot = room_add_user(&lobbies, room_id, c->uid);
            if (slot < 0) {
                reply_static(s, &identity, "ERR INTERNAL\n");
                continue;
            }
            c->room = room_id;
            c->slot = slot;

            match_t *m = match_bd_add(&matches, room_id);
            if (!m) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }

            place_fleet(&m->board[0]);
            place_fleet(&m->board[1]);

            str_t out;
            str_init(&out);
            if (str_cat_cstr(&out, "CREATED ") && str_cat_int64(&out, room_id) && str_cat_char(&out, ' ') &&
                str_cat_int(&out, slot) && str_cat_char(&out, '\n') && out.data != NULL)
                reply_static(s, &identity, out.data);
            str_free(&out);
            continue;
        }

        if (str_equals(&msg, "LIST")) {
            str_t out;
            str_init(&out);
            if (str_cat_cstr(&out, "LOBBY_LIST")) {
                for (int64_t i = 0; lobbies.lobbys != NULL && i < lobbies.size; i++) {
                    lobby *l = &lobbies.lobbys[i];
                    if (l->users_count < 2) {
                        match_t *m = match_bd_find_by_room(&matches, l->id);
                        if (m && m->finished)
                            continue;
                        if (!str_cat_char(&out, ' ') || !str_cat_int64(&out, l->id))
                            break;
                    }
                }
                if (str_cat_char(&out, '\n') && out.data != NULL)
                    reply_static(s, &identity, out.data);
            }
            str_free(&out);
            continue;
        }

        if (strncmp(msg.data, "JOIN ", 5) == 0) {
            if (c->room != 0) {
                reply_static(s, &identity, "ERR ALREADY_IN_LOBBY\n");
                continue;
            }
            int64_t room_id = 0;
            scan_int64(msg.data + 5, &room_id);
            lobby *l = lobby_bd_find_by_id(&lobbies, room_id);
            if (l == NULL) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }

            match_t *m = match_bd_find_by_room(&matches, room_id);
            if (m && m->finished) {
                reply_static(s, &identity, "ERR GAME_FINISHED\n");
                continue;
            }

            int slot = room_add_user(&lobbies, room_id, c->uid);
            if (slot < 0) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }

            c->room = room_id;
            c->slot = slot;

            str_t joined;
            str_init(&joined);
            if (str_cat_cstr(&joined, "JOINED ") && str_cat_int64(&joined, room_id) && str_cat_char(&joined, ' ') &&
                str_cat_int(&joined, slot) && str_cat_char(&joined, '\n') && joined.data != NULL)
                reply_static(s, &identity, joined.data);
            str_free(&joined);

            if (l->users_count == 2 && m != NULL) {
                for (int k = 0; k < 2; k++) {
                    conn_t *player_conn = conn_bd_find_by_uid(&conns, l->users[k]);
                    if (player_conn) {
                        str_t start_msg;
                        str_init(&start_msg);
                        int ok = str_cat_cstr(&start_msg, "STARTED ") && str_cat_int64(&start_msg, room_id) &&
                                 str_cat_char(&start_msg, ' ') && str_cat_int(&start_msg, k) &&
                                 str_cat_char(&start_msg, ' ') && str_cat_int(&start_msg, l->turn) &&
                                 str_cat_char(&start_msg, ' ');
                        for (int y = 0; ok && y < 10; y++) {
                            for (int x = 0; ok && x < 10; x++) {
                                ok = str_cat_char(&start_msg, m->board[k].cells[y][x] == CELL_SHIP ? '1' : '0');
                            }
                        }
                        if (ok && str_cat_char(&start_msg, '\n') && start_msg.data != NULL)
                            send_to_conn(s, player_conn, start_msg.data);
                        str_free(&start_msg);
                    }
                }
            }
            continue;
        }

        if (strncmp(msg.data, "INVITE ", 7) == 0) {
            if (c->room == 0) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }
            str_t to_name;
            str_init(&to_name);
            scan_name(&to_name, msg.data + 7);
            if (to_name.data == NULL) {
                reply_static(s, &identity, "ERR BAD_NAME\n");
                str_free(&to_name);
                continue;
            }
            user *u = user_bd_find_by_name(&users, to_name.data);
            if (u == NULL || conn_bd_find_by_uid(&conns, u->id) == NULL) {
                reply_static(s, &identity, "ERR NO_USER\n");
                str_free(&to_name);
                continue;
            }
            str_t invite;
            str_init(&invite);
            if (str_cat_cstr(&invite, "INVITE ") &&
                (c->name.data == NULL || str_cat_cstr(&invite, c->name.data)) && str_cat_char(&invite, ' ') &&
                str_cat_int64(&invite, c->room) && str_cat_char(&invite, '\n')) {
                conn_t *to = conn_bd_find_by_uid(&conns, u->id);
                if (to != NULL && invite.data != NULL)
                    send_to_conn(s, to, invite.data);
            }
            reply_static(s, &identity, "INVITE_SENT\n");
            str_free(&invite);
            str_free(&to_name);
            continue;
        }

        if (strncmp(msg.data, "MOVE ", 5) == 0) {
            if (c->room == 0) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }
            int x = -1, y = -1;
            if (two_ints(msg.data + 5, &x, &y) != 2 || x < 0 || x >= GAME_FIELD_SIZE || y < 0 || y >= GAME_FIELD_SIZE) {
                reply_static(s, &identity, "ERR BAD_MOVE\n");
                continue;
            }
            lobby *l = lobby_bd_find_by_id(&lobbies, c->room);
            match_t *m = match_bd_find_by_room(&matches, c->room);
            if (l == NULL || m == NULL || m->finished || l->users_count != 2) {
                reply_static(s, &identity, "ERR NO_GAME\n");
                continue;
            }
            if (c->slot < 0 || c->slot > 1) {
                reply_static(s, &identity, "ERR NO_GAME\n");
                continue;
            }
            if (l->turn != c->slot) {
                reply_static(s, &identity, "ERR NOT_YOUR_TURN\n");
                continue;
            }

            game_shot result = shoot(&m->board[1 - c->slot], x, y);
            const char *word = game_shot_name(result);

            str_t rep;
            str_init(&rep);
            if (str_cat_cstr(&rep, word) && str_cat_char(&rep, ' ') && str_cat_int(&rep, x) &&
                str_cat_char(&rep, ' ') && str_cat_int(&rep, y) && str_cat_char(&rep, '\n') && rep.data != NULL)
                reply_static(s, &identity, rep.data);

            str_t other;
            str_init(&other);
            if (str_cat_cstr(&other, "OPP_") && str_cat_cstr(&other, word) && str_cat_char(&other, ' ') &&
                str_cat_int(&other, x) && str_cat_char(&other, ' ') && str_cat_int(&other, y) &&
                str_cat_char(&other, '\n') && other.data != NULL)
                push_other(s, c->room, c->slot, other.data);

            if (result == SHOT_WIN) {
                m->finished = 1;
                l->turn = -1;
            } else if (result == SHOT_MISS) {
                l->turn = 1 - c->slot;
            }

            str_free(&rep);
            str_free(&other);
            continue;
        }

        if (str_equals(&msg, "QUIT")) {
            if (c->name.data != NULL)
                user_logout(&users, c->name.data);
            lobby_logout(&lobbies, c->uid);
            size_t idx = (size_t) (c - conns.conns);
            conn_bd_remove(&conns, idx);
            reply_static(s, &identity, "BYE\n");
            continue;
        }

        reply_static(s, &identity, "ERR UNKNOWN_CMD\n");
    }

    conn_bd_free(&conns);
    match_bd_free(&matches);
    str_free(&msg);
    identity_free(&identity);
    server_destroy(s);
    user_bd_free(&users);
    lobby_bd_free(&lobbies);
    return 0;
}
