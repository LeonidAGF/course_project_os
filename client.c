#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>

#include <zmq.h>

#include "src/net.h"

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} str_t;

static void str_init(str_t *s) {
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
}

static void str_free(str_t *s) {
    free(s->data);
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
}

static int str_reserve(str_t *s, size_t add) {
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

    char *p = (char *)realloc(s->data, nc);
    if (p == NULL)
        return 0;

    s->data = p;
    s->cap = nc;
    return 1;
}

static int str_cat_bytes(str_t *s, const char *src, size_t n) {
    if (!str_reserve(s, n))
        return 0;

    memcpy(s->data + s->len, src, n);
    s->len += n;
    s->data[s->len] = '\0';
    return 1;
}

static int str_cat_cstr(str_t *s, const char *src) {
    return str_cat_bytes(s, src, strlen(src));
}

static int str_cat_char(str_t *s, char ch) {
    return str_cat_bytes(s, &ch, 1);
}

static int str_cat_int(str_t *s, int value) {
    int n = snprintf(NULL, 0, "%d", value);
    if (n < 0) return 0;
    if (!str_reserve(s, (size_t)n)) return 0;
    snprintf(s->data + s->len, (size_t)(n + 1), "%d", value);
    s->len += (size_t)n;
    s->data[s->len] = '\0';
    return 1;
}

static void read_line(str_t *line) {
    line->len = 0;

    if (line->data != NULL)
        line->data[0] = '\0';

    for (;;) {
        int ch = getchar();

        if (ch == EOF || ch == '\n')
            break;

        if (ch == '\r')
            continue;

        if (!str_cat_char(line, (char)ch))
            break;
    }
}

static int two_ints(const char *p, int *a, int *b) {
    int count = 0;
    int value = 0;
    int sign = 1;
    int have = 0;

    *a = 0;
    *b = 0;

    for (;;) {
        unsigned char ch = (unsigned char)*p;

        if (ch == '\0')
            break;

        if (ch >= '0' && ch <= '9') {
            value = value * 10 + (ch - '0');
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

static char view[10][10];

static void view_reset(void) {
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 10; x++)
            view[y][x] = '.';
}

static void print_view(void) {
    printf("field:\n");
    for (int y = 0; y < 10; y++) {
        for (int x = 0; x < 10; x++)
            putchar(view[y][x]);
        putchar('\n');
    }
    fflush(stdout);
}

static int recv_one(net_client *c, str_t *msg, int timeout_ms) {
    zmq_msg_t frame;

    msg->len = 0;
    if (msg->data != NULL)
        msg->data[0] = '\0';

    if (timeout_ms >= 0)
        zmq_setsockopt(
            c->socket,
            ZMQ_RCVTIMEO,
            &timeout_ms,
            sizeof(timeout_ms)
        );

    zmq_msg_init(&frame);

    int rc = zmq_msg_recv(&frame, c->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&frame);
        return errno == EAGAIN ? 0 : -1;
    }

    int ok = str_cat_bytes(
        msg,
        (const char *)zmq_msg_data(&frame),
        zmq_msg_size(&frame)
    );

    zmq_msg_close(&frame);
    return ok ? 1 : -1;
}

static int send_text(net_client *c, const str_t *msg) {
    return zmq_send(c->socket, msg->data, msg->len, 0) < 0 ? -1 : 1;
}

static void update_view_from_message(const char *msg) {
    int x = 0;
    int y = 0;

    if (two_ints(msg, &x, &y) != 2)
        return;

    if (x < 0 || x >= 10 || y < 0 || y >= 10)
        return;

    if (strstr(msg, "MISS") != NULL)
        view[y][x] = 'o';
    else if (strstr(msg, "HIT") != NULL ||
             strstr(msg, "SUNK") != NULL ||
             strstr(msg, "WIN") != NULL) {
        view[y][x] = 'X';
    }
}

static void drain(net_client *c) {
    str_t msg;
    str_init(&msg);

    for (;;) {
        int rc = recv_one(c, &msg, 100);

        if (rc != 1)
            break;

        printf("<< %s\n", msg.data);
        update_view_from_message(msg.data);
    }

    str_free(&msg);
}

static void send_line(net_client *c, const str_t *line) {
    printf(">> %s\n", line->data);

    if (send_text(c, line) < 0) {
        printf("send failed\n");
        return;
    }

    drain(c);
    print_view();
}

static void send_login(net_client *c, const char *name) {
    str_t msg;
    str_init(&msg);

    str_cat_cstr(&msg, "LOGIN ");
    str_cat_cstr(&msg, name);
    str_cat_char(&msg, '\n');

    send_line(c, &msg);
    str_free(&msg);
}

static void send_move(net_client *c, int x, int y) {
    str_t msg;
    str_init(&msg);

    str_cat_cstr(&msg, "MOVE ");
    str_cat_int(&msg, x);
    str_cat_char(&msg, ' ');
    str_cat_int(&msg, y);
    str_cat_char(&msg, '\n');

    send_line(c, &msg);
    str_free(&msg);
}

static void send_word_arg(net_client *c, const char *word, const char *arg) {
    str_t msg;
    str_init(&msg);

    str_cat_cstr(&msg, word);
    str_cat_cstr(&msg, arg);
    str_cat_char(&msg, '\n');

    send_line(c, &msg);
    str_free(&msg);
}

static void send_simple(net_client *c, const char *text) {
    str_t msg;
    str_init(&msg);
    str_cat_cstr(&msg, text);
    send_line(c, &msg);
    str_free(&msg);
}

int main(int argc, char **argv) {
    const char *endpoint = argc > 1 ? argv[1] : "tcp://127.0.0.1:1111";

    str_t login_name;
    str_init(&login_name);

    if (argc > 2) {
        str_cat_cstr(&login_name, argv[2]);
    } else {
        printf("Enter your login: ");
        fflush(stdout);
        for (;;) {
            int ch = getchar();
            if (ch == EOF || ch == '\n') break;
            if (ch == '\r') continue;
            if (!str_cat_char(&login_name, (char)ch)) break;
        }
    }

    if (login_name.len == 0) {
        fprintf(stderr, "Login cannot be empty\n");
        str_free(&login_name);
        return 1;
    }

    net_client *c = client_create(endpoint, login_name.data);
    if (c == NULL) {
        fprintf(stderr, "connect failed: %s\n", endpoint);
        str_free(&login_name);
        return 1;
    }

    printf("connected %s as %s\n", endpoint, login_name.data);
    view_reset();

    send_login(c, login_name.data);
    str_free(&login_name);

    str_t line;
    str_init(&line);

    for (;;) {
        printf("> ");
        fflush(stdout);

        read_line(&line);

        if (line.data == NULL) {
            printf("input allocation failed\n");
            break;
        }

        if (line.len == 0 && feof(stdin))
            break;

        if (strcmp(line.data, "q") == 0 || strcmp(line.data, "quit") == 0) {
            send_simple(c, "QUIT\n");
            break;
        }

        if (strncmp(line.data, "login ", 6) == 0) {
            send_login(c, line.data + 6);
            continue;
        }

        if (strcmp(line.data, "create") == 0) {
            send_simple(c, "CREATE\n");
            continue;
        }

        if (strcmp(line.data, "list") == 0) {
            send_simple(c, "LIST\n");
            continue;
        }

        if (strncmp(line.data, "join ", 5) == 0) {
            send_word_arg(c, "JOIN ", line.data + 5);
            continue;
        }

        if (strncmp(line.data, "invite ", 7) == 0) {
            send_word_arg(c, "INVITE ", line.data + 7);
            continue;
        }

        if (line.data[0] >= '0' && line.data[0] <= '9') {
            int x = 0;
            int y = 0;

            if (two_ints(line.data, &x, &y) == 2) {
                send_move(c, x, y);
                continue;
            }
        }

        printf("login NAME | create | list | join ID | invite NAME | X Y | quit\n");
    }

    str_free(&line);
    client_destroy(c);
    return 0;
}