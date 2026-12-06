#include "user.h"
#include <time.h>
#include <stdlib.h>
#include <string.h>

void user_bd_init(user_bd *b) {
    b->capacity = 1;
    b->size = 0;
    b->next_id = 1;
    b->users = (user *) malloc(b->capacity * sizeof(user));
}

void user_bd_free(user_bd *b) {
    for (size_t i = 0; i < b->capacity; i++) {
        free(b->users[i].name);
        b->users[i].name = NULL;
    }
    free(b->users);
    b->users = NULL;
    b->capacity = 0;
    b->size = 0;
    b->next_id = 1;
}

int64_t user_login(user_bd *b, const char *name, const unsigned char *identity, size_t identity_len) {
    srand(time(NULL));
    int64_t id = rand();

    if (b->size >= b->capacity) {
        b->capacity = b->capacity * 2;
        realloc(b->users, b->capacity);
    }

    b->users[b->size].id = id;
    b->users[b->size].identity_len = identity_len;
    b->users[b->size].name = (char *) malloc(strlen(name) + 1);
    strcpy(b->users[b->size].name, name);
    for (size_t i = 0; i < identity_len; i++) {
        b->users[b->size].identity[i] = identity[i];
    }
    b->size++;
    return id;
}

void user_logout(user_bd *b, const char *name) {
    for (size_t i = 0; i < b->size; i++) {
        if (strcmp(b->users[i].name, name) == 0) {
            free(b->users[i].name);
            for (size_t j = i + 1; j < b->size; j++) {
                b->users[j - 1] = b->users[j];
            }
            break;
        }
    }
}

user *user_bd_find_by_name(user_bd *b, const char *name) {
    for (size_t i = 0; i < b->size; i++) {
        if (strcmp(b->users[i].name, name) == 0) {
            return b->users + i;
        }
    }
    return NULL;
}
