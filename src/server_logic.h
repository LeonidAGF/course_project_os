#pragma once
#include "net.h"
#include "utils.h"
#include "server_state.h"
#include "lobby.h"
#include "game.h"
#include "user.h"

extern user_bd users;
extern lobby_bd lobbies;
extern conn_bd conns;
extern match_bd matches;

int recv_request(net_server *s, identity_t *id, str_t *msg);

int send_to_identity(net_server *s, const identity_t *id, const char *msg);

int send_to_conn(net_server *s, const conn_t *c, const char *msg);

void place_fleet(map *m);

int room_add_user(lobby_bd *b, int64_t room_id, int64_t uid);

void push_other(net_server *s, int64_t room_id, int slot, const char *msg);

void reply_static(net_server *s, const identity_t *id, const char *msg);
