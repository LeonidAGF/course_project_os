#include "user.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

bool user_name_ok(const char *name) {
    return name != NULL && name[0] != '\0';
}

void user_bd_init(user_bd *b) {
    if (b == NULL) return;
    b->capacity = 1;
    b->size = 0;
    b->next_id = 1;
    b->users = (user *) malloc((size_t) b->capacity * sizeof(user));
    if (b->users == NULL)
        b->capacity = 0;
}

void user_bd_free(user_bd *b) {
    if (b == NULL) return;
    for (size_t i = 0; i < (size_t) b->size; i++) {
        free(b->users[i].name);
        b->users[i].name = NULL;
        free(b->users[i].identity);
        b->users[i].identity = NULL;
    }
    free(b->users);
    b->users = NULL;
    b->capacity = 0;
    b->size = 0;
    b->next_id = 1;
}

int64_t user_login(user_bd *b, const char *name, const unsigned char *identity, size_t identity_len) {
    if (b == NULL || !user_name_ok(name) || identity == NULL) return 0;

    user *u = user_bd_find_by_name(b, name);
    if (u != NULL) {
        if (identity_len > u->identity_cap) {
            unsigned char *tmp = (unsigned char *) realloc(u->identity, identity_len);
            if (tmp == NULL) return 0;
            u->identity = tmp;
            u->identity_cap = identity_len;
        }
        if (identity_len > 0)
            memcpy(u->identity, identity, identity_len);
        u->identity_len = identity_len;
        return u->id;
    }

    if ((b->size >= b->capacity || b->users == NULL)) {
        int64_t new_cap;
        if (b->capacity < 1)
            new_cap = 1;
        else if (b->capacity > INT64_MAX / 2)
            return 0;
        else
            new_cap = b->capacity * 2;
        if ((size_t) new_cap > SIZE_MAX / sizeof(user)) return 0;
        user *tmp = (user *) realloc(b->users, (size_t) new_cap * sizeof(user));
        if (tmp == NULL) return 0;
        b->users = tmp;
        b->capacity = new_cap;
    }

    size_t name_len = strlen(name);
    char *name_copy = (char *) malloc(name_len + 1);
    if (name_copy == NULL) return 0;

    int64_t id = b->next_id++;
    memcpy(name_copy, name, name_len + 1);

    user *slot = &b->users[b->size];
    slot->id = id;
    slot->name = name_copy;
    slot->identity = NULL;
    slot->identity_len = identity_len;
    slot->identity_cap = identity_len;
    if (identity_len > 0) {
        slot->identity = (unsigned char *) malloc(identity_len);
        if (slot->identity == NULL) {
            free(name_copy);
            slot->name = NULL;
            slot->id = 0;
            return 0;
        }
        memcpy(slot->identity, identity, identity_len);
    }
    b->size++;
    return id;
}

void user_logout(user_bd *b, const char *name) {
    if (b == NULL || !user_name_ok(name)) return;
    for (size_t i = 0; i < (size_t) b->size; i++) {
        if (b->users[i].name == NULL) continue;
        if (strcmp(b->users[i].name, name) != 0) continue;
        free(b->users[i].name);
        free(b->users[i].identity);
        for (size_t j = i + 1; j < (size_t) b->size; j++)
            b->users[j - 1] = b->users[j];
        b->users[b->size - 1].name = NULL;
        b->users[b->size - 1].identity = NULL;
        b->users[b->size - 1].id = 0;
        b->size--;
        return;
    }
}

user *user_bd_find_by_name(user_bd *b, const char *name) {
    if (b == NULL || !user_name_ok(name)) return NULL;
    for (size_t i = 0; i < (size_t) b->size; i++) {
        if (b->users[i].name != NULL && strcmp(b->users[i].name, name) == 0)
            return b->users + i;
    }
    return NULL;
}
