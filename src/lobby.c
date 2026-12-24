#include "lobby.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

bool lobby_grow(lobby_bd *b) {
    if (b == NULL) return false;
    int64_t new_cap;
    if (b->capacity < 4)
        new_cap = 4;
    else if (b->capacity > INT64_MAX / 2)
        return false;
    else
        new_cap = b->capacity * 2;
    if (b->size < INT64_MAX && new_cap < b->size + 1)
        new_cap = b->size + 1;
    if ((size_t) new_cap > SIZE_MAX / sizeof(lobby)) return false;
    lobby *tmp = (lobby *) realloc(b->lobbys, (size_t) new_cap * sizeof(lobby));
    if (tmp == NULL)
        return false;
    b->lobbys = tmp;
    b->capacity = new_cap;
    return true;
}

lobby *lobby_find_by_id_internal(lobby_bd *b, int64_t id) {
    if (b == NULL || b->lobbys == NULL) return NULL;
    for (int64_t i = 0; i < b->size; i++)
        if (b->lobbys[i].id == id)
            return &b->lobbys[i];
    return NULL;
}

lobby *lobby_room_of_user(lobby_bd *b, int64_t user_id) {
    if (b == NULL || b->lobbys == NULL) return NULL;
    for (int64_t i = 0; i < b->size; i++)
        for (int k = 0; k < b->lobbys[i].users_count && k < 2; k++)
            if (b->lobbys[i].users[k] == user_id)
                return &b->lobbys[i];
    return NULL;
}

void lobby_bd_init(lobby_bd *b) {
    if (b == NULL) return;
    b->lobbys = NULL;
    b->size = 0;
    b->capacity = 0;
    b->next_id = 1;
}

void lobby_bd_free(lobby_bd *b) {
    if (b == NULL) return;
    free(b->lobbys);
    b->lobbys = NULL;
    b->size = 0;
    b->capacity = 0;
    b->next_id = 1;
}

int64_t lobby_create(lobby_bd *b) {
    if (b == NULL) return 0;
    if ((b->size >= b->capacity || b->lobbys == NULL) && !lobby_grow(b))
        return 0;

    lobby *l = &b->lobbys[b->size];
    l->id = b->next_id++;
    l->users_count = 0;
    l->turn = -1;
    memset(l->users, 0, sizeof(l->users));
    b->size++;
    return l->id;
}

int64_t lobby_delete(lobby_bd *b, int64_t lobby_id) {
    if (b == NULL || b->lobbys == NULL) return -1;
    lobby *l = lobby_find_by_id_internal(b, lobby_id);
    if (l == NULL) return -1;
    if (l->users_count != 0) return -2;

    size_t index = (size_t) (l - b->lobbys);
    b->size--;
    if ((size_t) b->size > index) {
        memmove(l, l + 1, (size_t) ((size_t) b->size - index) * sizeof(lobby));
    }
    return 0;
}

int64_t lobby_login(lobby_bd *b, int64_t user_id) {
    if (b == NULL || b->lobbys == NULL) return 0;
    lobby *l = lobby_room_of_user(b, user_id);
    if (l != NULL) return l->id;

    for (int64_t i = 0; i < b->size; i++) {
        lobby *r = &b->lobbys[i];
        if (r->users_count >= 2 || r->users_count < 0) continue;
        bool already = false;
        for (int k = 0; k < r->users_count; k++)
            if (r->users[k] == user_id)
                already = true;
        if (already) continue;
        r->users[r->users_count] = user_id;
        r->users_count++;
        if (r->turn == -1) r->turn = 0;
        return r->id;
    }
    return 0;
}

void lobby_logout(lobby_bd *b, int64_t user_id) {
    if (b == NULL) return;
    lobby *l = lobby_room_of_user(b, user_id);
    if (l == NULL) return;

    int slot = -1;
    for (int k = 0; k < l->users_count && k < 2; k++) {
        if (l->users[k] == user_id) slot = k;
    }
    if (slot == -1) return;

    l->users[slot] = 0;
    l->users_count--;
    if (l->turn == slot) {
        int other = (slot == 0) ? 1 : 0;
        l->turn = (l->users_count > 0 && l->users[other] != 0) ? other : -1;
    }
}

lobby *lobby_bd_find_by_id(lobby_bd *b, int64_t id) {
    if (b == NULL) return NULL;
    return lobby_find_by_id_internal(b, id);
}
