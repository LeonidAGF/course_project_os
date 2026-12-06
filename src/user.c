#include "user.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static bool name_ok(const char *name) {
    return name != NULL && name[0] != '\0';
}

void user_bd_init(user_bd *b) {
    if (b == NULL)
        return;
    b->capacity = 1;
    b->size = 0;
    b->next_id = 1;
    b->users = (user *) malloc(b->capacity * sizeof(user));
    if (b->users == NULL)
        b->capacity = 0;
}

void user_bd_free(user_bd *b) {
    if (b == NULL)
        return;
    for (size_t i = 0; i < (size_t) b->size; i++)
        free(b->users[i].name);
    free(b->users);
    b->users = NULL;
    b->capacity = 0;
    b->size = 0;
    b->next_id = 1;
}

bool grow(user_bd *b) {
    b->capacity = b->capacity >= 1 ? b->capacity * 2 : 1;
    user *tmp = (user *) realloc(b->users, (size_t) b->capacity * sizeof(user));
    b->users = tmp;
    return true;
}

int64_t user_login(user_bd *b, const char *name, const unsigned char *identity, size_t identity_len) {
    if (b == NULL || !name_ok(name) || identity == NULL)
        return 0;

    size_t n = identity_len > USER_IDENTITY_MAX ? USER_IDENTITY_MAX : identity_len;

    user *u = user_bd_find_by_name(b, name);
    if (u != NULL) {
        memcpy(u->identity, identity, n);
        u->identity_len = n;
        return u->id;
    }

    if ((b->size >= b->capacity || b->users == NULL)) {
        b->capacity = b->capacity >= 1 ? b->capacity * 2 : 1;
        user *tmp = (user *) realloc(b->users, (size_t) b->capacity * sizeof(user));
        b->users = tmp;
    }

    char *name_copy = (char *) malloc(strlen(name) + 1);
    int64_t id = b->next_id++;
    strcpy(name_copy, name);
    user *slot = &b->users[b->size];
    slot->id = id;
    slot->name = name_copy;
    slot->identity_len = n;
    if (n > 0)
        memcpy(slot->identity, identity, n);
    b->size++;
    return id;
}

void user_bd_logout(user_bd *b, const char *name) {
    if (b == NULL || !name_ok(name))
        return;
    for (size_t i = 0; i < (size_t) b->size; i++) {
        if (strcmp(b->users[i].name, name) != 0)
            continue;
        free(b->users[i].name);
        for (size_t j = i + 1; j < (size_t) b->size; j++)
            b->users[j - 1] = b->users[j];
        b->users[b->size - 1].name = NULL;
        b->users[b->size - 1].id = 0;
        b->size--;
        return;
    }
}

user *user_bd_find_by_name(user_bd *b, const char *name) {
    if (b == NULL || !name_ok(name))
        return NULL;
    for (size_t i = 0; i < (size_t) b->size; i++)
        if (strcmp(b->users[i].name, name) == 0)
            return b->users + i;
    return NULL;
}
