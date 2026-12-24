#include "server_state.h"
#include <stdlib.h>
#include <string.h>

void conn_bd_init(conn_bd *b) {
    if (b == NULL) return;
    b->conns = NULL;
    b->size = 0;
    b->capacity = 0;
}

void conn_bd_free(conn_bd *b) {
    if (b == NULL) return;
    if (b->conns != NULL) {
        for (size_t i = 0; i < b->size; i++) {
            str_free(&b->conns[i].name);
            identity_free(&b->conns[i].identity);
        }
        free(b->conns);
    }
    b->conns = NULL;
    b->size = 0;
    b->capacity = 0;
}

int conn_bd_grow(conn_bd *b) {
    if (b == NULL) return 0;
    if (b->capacity > SIZE_MAX / (2 * sizeof(conn_t))) return 0;
    size_t new_cap = b->capacity ? b->capacity * 2 : 4;
    conn_t *tmp = (conn_t *) realloc(b->conns, new_cap * sizeof(conn_t));
    if (!tmp) return 0;
    b->conns = tmp;
    b->capacity = new_cap;
    return 1;
}

conn_t *conn_bd_add(conn_bd *b) {
    if (b == NULL) return NULL;
    if (b->size >= b->capacity && !conn_bd_grow(b)) return NULL;
    conn_t *c = &b->conns[b->size++];
    memset(c, 0, sizeof(*c));
    str_init(&c->name);
    identity_init(&c->identity);
    c->active = 1;
    return c;
}

conn_t *conn_bd_find_by_identity(conn_bd *b, const identity_t *id) {
    if (b == NULL || b->conns == NULL || id == NULL || id->data == NULL) return NULL;
    for (size_t i = 0; i < b->size; i++) {
        if (b->conns[i].active && b->conns[i].identity.data != NULL &&
            b->conns[i].identity.len == id->len && memcmp(b->conns[i].identity.data, id->data, id->len) == 0)
            return &b->conns[i];
    }
    return NULL;
}

conn_t *conn_bd_find_by_uid(conn_bd *b, int64_t uid) {
    if (b == NULL || b->conns == NULL) return NULL;
    for (size_t i = 0; i < b->size; i++)
        if (b->conns[i].active && b->conns[i].uid == uid)
            return &b->conns[i];
    return NULL;
}

void conn_bd_remove(conn_bd *b, size_t index) {
    if (b == NULL || b->conns == NULL || index >= b->size) return;
    str_free(&b->conns[index].name);
    identity_free(&b->conns[index].identity);
    b->conns[index].active = 0;
}

void match_bd_init(match_bd *b) {
    if (b == NULL) return;
    b->matches = NULL;
    b->size = 0;
    b->capacity = 0;
}

void match_bd_free(match_bd *b) {
    if (b == NULL) return;
    free(b->matches);
    b->matches = NULL;
    b->size = 0;
    b->capacity = 0;
}

int match_bd_grow(match_bd *b) {
    if (b == NULL) return 0;
    if (b->capacity > SIZE_MAX / (2 * sizeof(match_t))) return 0;
    size_t new_cap = b->capacity ? b->capacity * 2 : 4;
    match_t *tmp = (match_t *) realloc(b->matches, new_cap * sizeof(match_t));
    if (!tmp) return 0;
    b->matches = tmp;
    b->capacity = new_cap;
    return 1;
}

match_t *match_bd_add(match_bd *b, int64_t room_id) {
    if (b == NULL) return NULL;
    if (b->size >= b->capacity && !match_bd_grow(b)) return NULL;
    match_t *m = &b->matches[b->size++];
    m->room_id = room_id;
    m->finished = 0;
    game_field_init(&m->board[0]);
    game_field_init(&m->board[1]);
    return m;
}

match_t *match_bd_find_by_room(match_bd *b, int64_t room_id) {
    if (b == NULL || b->matches == NULL) return NULL;
    for (size_t i = 0; i < b->size; i++)
        if (b->matches[i].room_id == room_id)
            return &b->matches[i];
    return NULL;
}
