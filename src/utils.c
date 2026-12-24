#include "utils.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <limits.h>

void str_init(str_t *s) {
    if (s == NULL) return;
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
}

void str_free(str_t *s) {
    if (s == NULL) return;
    free(s->data);
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
}

int str_reserve(str_t *s, size_t add) {
    if (s == NULL) return 0;
    if (s->len >= SIZE_MAX - 1) return 0;
    if (add > SIZE_MAX - s->len - 1)
        return 0;
    size_t need = s->len + add + 1;
    if (need <= s->cap)
        return 1;
    size_t nc = s->cap ? s->cap : 64;
    while (nc < need) {
        if (nc > SIZE_MAX / 2)
            return 0;
        nc *= 2;
    }
    char *p = (char *) realloc(s->data, nc);
    if (p == NULL)
        return 0;
    s->data = p;
    s->cap = nc;
    return 1;
}

int str_cat_bytes(str_t *s, const char *src, size_t n) {
    if (s == NULL || src == NULL) return 0;
    if (!str_reserve(s, n))
        return 0;
    memcpy(s->data + s->len, src, n);
    s->len += n;
    s->data[s->len] = '\0';
    return 1;
}

int str_cat_cstr(str_t *s, const char *src) {
    if (s == NULL || src == NULL) return 0;
    return str_cat_bytes(s, src, strlen(src));
}

int str_cat_char(str_t *s, char ch) {
    if (s == NULL) return 0;
    return str_cat_bytes(s, &ch, 1);
}

int str_cat_int(str_t *s, int value) {
    if (s == NULL) return 0;
    int n = snprintf(NULL, 0, "%d", value);
    if (n < 0)
        return 0;
    if (!str_reserve(s, (size_t) n))
        return 0;
    if (snprintf(s->data + s->len, (size_t) (n + 1), "%d", value) < 0)
        return 0;
    s->len += (size_t) n;
    s->data[s->len] = '\0';
    return 1;
}

int str_cat_int64(str_t *s, int64_t value) {
    if (s == NULL) return 0;
    int n = snprintf(NULL, 0, "%lld", (long long) value);
    if (n < 0)
        return 0;
    if (!str_reserve(s, (size_t) n))
        return 0;
    if (snprintf(s->data + s->len, (size_t) (n + 1), "%lld", (long long) value) < 0)
        return 0;
    s->len += (size_t) n;
    s->data[s->len] = '\0';
    return 1;
}

int str_equals(const str_t *s, const char *text) {
    if (s == NULL || text == NULL) return 0;
    return s->data != NULL && strcmp(s->data, text) == 0;
}

void trim_eol(str_t *s) {
    if (s == NULL || s->data == NULL) return;
    while (s->len > 0) {
        char c = s->data[s->len - 1];
        if (c != '\n' && c != '\r')
            break;
        s->len--;
    }
    s->data[s->len] = '\0';
}

void scan_int64(const char *p, int64_t *out) {
    if (p == NULL || out == NULL) return;
    int64_t value = 0;
    int sign = 1;
    int have = 0;
    while (*p == ' ')
        p++;
    if (*p == '-') {
        sign = -1;
        p++;
    }
    while (*p >= '0' && *p <= '9') {
        int digit = *p - '0';
        if (value > (INT64_MAX - digit) / 10)
            value = INT64_MAX;
        else
            value = value * 10 + digit;
        have = 1;
        p++;
    }
    *out = have ? (value * sign) : 0;
}

int two_ints(const char *p, int *a, int *b) {
    if (p == NULL || a == NULL || b == NULL) return 0;
    int count = 0, value = 0, sign = 1, have = 0;
    *a = 0;
    *b = 0;
    for (;;) {
        unsigned char ch = (unsigned char) *p;
        if (ch == '\0')
            break;
        if (ch >= '0' && ch <= '9') {
            int digit = ch - '0';
            if (value > (INT_MAX - digit) / 10)
                value = INT_MAX;
            else
                value = value * 10 + digit;
            have = 1;
        } else if (ch == '-' && !have) {
            sign = -1;
        } else if (have) {
            if (count == 0)
                *a = value * sign;
            else if (count == 1)
                *b = value * sign;
            count++;
            if (count == 2)
                return 2;
            value = 0;
            sign = 1;
            have = 0;
        }
        p++;
    }
    if (have) {
        if (count == 0)
            *a = value * sign;
        else if (count == 1)
            *b = value * sign;
        count++;
    }
    return count;
}

void scan_name(str_t *dst, const char *p) {
    if (dst == NULL || p == NULL) return;
    while (*p == ' ')
        p++;
    while (*p != '\0' && *p != ' ' && *p != '\n' && *p != '\r') {
        if (!str_cat_char(dst, *p)) break;
        p++;
    }
}

void identity_init(identity_t *id) {
    if (id == NULL) return;
    id->data = NULL;
    id->len = 0;
    id->cap = 0;
}

void identity_free(identity_t *id) {
    if (id == NULL) return;
    free(id->data);
    id->data = NULL;
    id->len = 0;
    id->cap = 0;
}

int identity_copy(identity_t *id, const unsigned char *src, size_t n) {
    if (id == NULL || src == NULL) return 0;
    if (n == 0) {
        id->len = 0;
        return 1;
    }
    if (id->cap < n) {
        unsigned char *p = (unsigned char *) realloc(id->data, n);
        if (p == NULL)
            return 0;
        id->data = p;
        id->cap = n;
    }
    memcpy(id->data, src, n);
    id->len = n;
    return 1;
}
