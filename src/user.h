#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    int64_t id;
    char *name;
    unsigned char *identity;
    size_t identity_len;
    size_t identity_cap;
} user;

typedef struct {
    user *users;
    int64_t size;
    int64_t capacity;
    int64_t next_id;
} user_bd;

void user_bd_init(user_bd *b);

void user_bd_free(user_bd *b);

int64_t user_login(user_bd *b, const char *name, const unsigned char *identity, size_t identity_len);

void user_logout(user_bd *b, const char *name);

user *user_bd_find_by_name(user_bd *b, const char *name);

bool user_name_ok(const char *name);
