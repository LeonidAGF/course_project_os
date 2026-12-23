#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} str_t;

void str_init(str_t *s);

void str_free(str_t *s);

int str_reserve(str_t *s, size_t add);

int str_cat_bytes(str_t *s, const char *src, size_t n);

int str_cat_cstr(str_t *s, const char *src);

int str_cat_char(str_t *s, char ch);

int str_cat_int(str_t *s, int value);

int str_cat_int64(str_t *s, int64_t value);

int str_equals(const str_t *s, const char *text);

void trim_eol(str_t *s);

void scan_int64(const char *p, int64_t *out);

int two_ints(const char *p, int *a, int *b);

void scan_name(str_t *dst, const char *p);

typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} identity_t;

void identity_init(identity_t *id);

void identity_free(identity_t *id);

int identity_copy(identity_t *id, const unsigned char *src, size_t n);
