#pragma once
#include "utils.h"
#include "game.h"
#include "lobby.h"
#include <stdint.h>

typedef struct {
    int active;
    str_t name;
    identity_t identity;
    int64_t uid;
    int64_t room;
    int slot;
} conn_t;

typedef struct {
    conn_t *conns;
    size_t size;
    size_t capacity;
} conn_bd;

void conn_bd_init(conn_bd *b);

void conn_bd_free(conn_bd *b);

conn_t *conn_bd_add(conn_bd *b);

conn_t *conn_bd_find_by_identity(conn_bd *b, const identity_t *id);

conn_t *conn_bd_find_by_uid(conn_bd *b, int64_t uid);

void conn_bd_remove(conn_bd *b, size_t index);

typedef struct {
    int64_t room_id;
    map board[2];
    int finished;
} match_t;

typedef struct {
    match_t *matches;
    size_t size;
    size_t capacity;
} match_bd;

void match_bd_init(match_bd *b);

void match_bd_free(match_bd *b);

match_t *match_bd_add(match_bd *b, int64_t room_id);

match_t *match_bd_find_by_room(match_bd *b, int64_t room_id);

int conn_bd_grow(conn_bd *b);

int match_bd_grow(match_bd *b);
