#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    int64_t id;
    int64_t users[2];
    int users_count;
    int turn;
} lobby;

typedef struct {
    lobby *lobbys;
    int64_t size;
    int64_t capacity;
    int64_t next_id;
} lobby_bd;

void lobby_bd_init(lobby_bd *b);

void lobby_bd_free(lobby_bd *b);

int64_t lobby_create(lobby_bd *b);

int64_t lobby_delete(lobby_bd *b, int64_t lobby_id);

int64_t lobby_login(lobby_bd *b, int64_t user_id);

void lobby_logout(lobby_bd *b, int64_t user_id);

lobby *lobby_bd_find_by_id(lobby_bd *b, int64_t id);

bool lobby_grow(lobby_bd *b);

lobby *lobby_find_by_id_internal(lobby_bd *b, int64_t id);

lobby *lobby_room_of_user(lobby_bd *b, int64_t user_id);
