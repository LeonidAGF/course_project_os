#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>

#include <zmq.h>

#include "src/net.h"
#include "src/user.h"
#include "src/lobby.h"
#include "src/game.h"

#define MAX_CONN 64
#define MAX_MATCH 64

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

static int str_cat_int64(str_t *s, int64_t value) {
    int n = snprintf(NULL, 0, "%lld", (long long)value);
    if (n < 0) return 0;
    if (!str_reserve(s, (size_t)n)) return 0;
    snprintf(s->data + s->len, (size_t)(n + 1), "%lld", (long long)value);
    s->len += (size_t)n;
    s->data[s->len] = '\0';
    return 1;
}

static int str_equals(const str_t *s, const char *text) {
    return s->data != NULL && strcmp(s->data, text) == 0;
}

static void trim_eol(str_t *s) {
    while (s->len > 0) {
        char c = s->data[s->len - 1];
        if (c != '\n' && c != '\r')
            break;
        s->len--;
    }
    if (s->data != NULL)
        s->data[s->len] = '\0';
}

static void scan_int64(const char *p, int64_t *out) {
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
        value = value * 10 + (*p - '0');
        have = 1;
        p++;
    }

    *out = have ? (value * sign) : 0;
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

static void scan_name(str_t *dst, const char *p) {
    while (*p == ' ')
        p++;

    while (*p != '\0' && *p != ' ' && *p != '\n' && *p != '\r') {
        if (!str_cat_char(dst, *p))
            return;
        p++;
    }
}

typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} identity_t;

static void identity_init(identity_t *id) {
    id->data = NULL;
    id->len = 0;
    id->cap = 0;
}

static void identity_free(identity_t *id) {
    free(id->data);
    id->data = NULL;
    id->len = 0;
    id->cap = 0;
}

static int identity_reserve(identity_t *id, size_t add) {
    if (add > SIZE_MAX - id->len) return 0;
    size_t need = id->len + add;
    if (need <= id->cap) return 1;
    size_t nc = id->cap ? id->cap : 64;
    while (nc < need) {
        if (nc > SIZE_MAX / 2) return 0;
        nc *= 2;
    }
    unsigned char *p = (unsigned char *)realloc(id->data, nc);
    if (p == NULL) return 0;
    id->data = p;
    id->cap = nc;
    return 1;
}

static int identity_copy(identity_t *id, const unsigned char *src, size_t n) {
    if (!identity_reserve(id, n)) return 0;
    memcpy(id->data + id->len, src, n);
    id->len += n;
    return 1;
}

typedef struct {
    int active;
    str_t name;
    identity_t identity;
    int64_t uid;
    int64_t room;
    int slot;
} conn_t;

typedef struct {
    int64_t room_id;
    map board[2];
    int finished;
} match_t;

static user_bd users;
static lobby_bd lobbies;

static conn_t conns[MAX_CONN];
static int conn_count = 0;

static match_t matches[MAX_MATCH];
static int match_count = 0;

static int recv_request(
    net_server *s,
    identity_t *id,
    str_t *msg
) {
    zmq_msg_t frame;
    int rc;

    id->len = 0;
    msg->len = 0;
    if (msg->data != NULL)
        msg->data[0] = '\0';

    zmq_msg_init(&frame);
    rc = zmq_msg_recv(&frame, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&frame);
        return errno == EAGAIN ? 0 : -1;
    }

    size_t id_len = zmq_msg_size(&frame);
    if (!identity_copy(id, zmq_msg_data(&frame), id_len)) {
        zmq_msg_close(&frame);
        return -1;
    }
    zmq_msg_close(&frame);

    zmq_msg_init(&frame);
    rc = zmq_msg_recv(&frame, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&frame);
        return -1;
    }

    if (!str_cat_bytes(msg,
                       (const char *)zmq_msg_data(&frame),
                       zmq_msg_size(&frame))) {
        zmq_msg_close(&frame);
        return -1;
    }

    zmq_msg_close(&frame);

    int more = 0;
    size_t more_size = sizeof(more);
    zmq_getsockopt(s->socket, ZMQ_RCVMORE, &more, &more_size);

    while (more) {
        zmq_msg_init(&frame);
        rc = zmq_msg_recv(&frame, s->socket, 0);
        if (rc < 0) {
            zmq_msg_close(&frame);
            return -1;
        }

        zmq_msg_close(&frame);
        more = 0;
        zmq_getsockopt(s->socket, ZMQ_RCVMORE, &more, &more_size);
    }

    return 1;
}

static int send_to_identity(
    net_server *s,
    const identity_t *id,
    const char *msg
) {
    if (zmq_send(s->socket, id->data, id->len, ZMQ_SNDMORE) < 0)
        return -1;

    return zmq_send(s->socket, msg, strlen(msg), 0) < 0 ? -1 : 1;
}

static int send_to_conn(net_server *s, const conn_t *c, const char *msg) {
    return send_to_identity(s, &c->identity, msg);
}

static conn_t *conn_by_identity(const identity_t *id) {
    for (int i = 0; i < conn_count; i++) {
        if (!conns[i].active)
            continue;

        if (conns[i].identity.len == id->len &&
            memcmp(conns[i].identity.data, id->data, id->len) == 0)
            return &conns[i];
    }

    return NULL;
}

static conn_t *conn_by_uid(int64_t uid) {
    for (int i = 0; i < conn_count; i++)
        if (conns[i].active && conns[i].uid == uid)
            return &conns[i];

    return NULL;
}

static match_t *match_by_room(int64_t room_id) {
    for (int i = 0; i < match_count; i++)
        if (matches[i].room_id == room_id)
            return &matches[i];

    return NULL;
}

static void place_fleet(map *m) {
    static const int fleet[] = {4, 3, 3, 2, 2, 2, 1, 1, 1, 1};

    for (size_t i = 0; i < sizeof(fleet) / sizeof(fleet[0]);) {
        int horiz = rand() % 2;
        int x = rand() % GAME_FIELD_SIZE;
        int y = rand() % GAME_FIELD_SIZE;

        if (game_place_ship(m, x, y, fleet[i], horiz != 0))
            i++;
    }
}

static int room_add_user(lobby_bd *b, int64_t room_id, int64_t uid) {
    lobby *l = lobby_bd_find_by_id(b, room_id);
    if (l == NULL)
        return -1;

    for (int k = 0; k < l->users_count; k++)
        if (l->users[k] == uid)
            return -3;

    if (l->users_count >= 2)
        return -2;

    int slot = l->users_count;
    l->users[slot] = uid;
    l->users_count++;

    if (l->turn == -1)
        l->turn = 0;

    return slot;
}

static void push_room(
    net_server *s,
    int64_t room_id,
    const char *msg
) {
    lobby *l = lobby_bd_find_by_id(&lobbies, room_id);
    if (l == NULL)
        return;

    for (int k = 0; k < l->users_count; k++) {
        conn_t *c = conn_by_uid(l->users[k]);
        if (c != NULL)
            send_to_conn(s, c, msg);
    }
}

static void push_other(
    net_server *s,
    int64_t room_id,
    int slot,
    const char *msg
) {
    lobby *l = lobby_bd_find_by_id(&lobbies, room_id);
    if (l == NULL || l->users_count != 2)
        return;

    int other = 1 - slot;
    conn_t *c = conn_by_uid(l->users[other]);
    if (c != NULL)
        send_to_conn(s, c, msg);
}

static void reply_static(
    net_server *s,
    const identity_t *id,
    const char *msg
) {
    send_to_identity(s, id, msg);
}

static int reply_joined(
    net_server *s,
    const identity_t *id,
    int64_t room_id,
    int slot
) {
    str_t out;
    str_init(&out);

    str_cat_cstr(&out, "JOINED ");
    str_cat_int64(&out, room_id);
    str_cat_char(&out, ' ');
    str_cat_int64(&out, slot);
    str_cat_char(&out, '\n');

    int rc = send_to_identity(s, id, out.data);
    str_free(&out);
    return rc;
}

int main(int argc, char **argv) {
    const char *endpoint = argc > 1 ? argv[1] : "tcp://*:1111";

    user_bd_init(&users);
    lobby_bd_init(&lobbies);
    srand((unsigned)time(NULL));

    net_server *s = server_create(endpoint);
    if (s == NULL) {
        fprintf(stderr, "bind failed: %s\n", endpoint);
        user_bd_free(&users);
        lobby_bd_free(&lobbies);
        return 1;
    }

    int timeout = 100;
    zmq_setsockopt(s->socket, ZMQ_RCVTIMEO, &timeout, sizeof(timeout));

    printf("server on %s\n", endpoint);
    fflush(stdout);

    str_t msg;
    str_init(&msg);
    identity_t identity;
    identity_init(&identity);

    for (;;) {
        int rc = recv_request(s, &identity, &msg);

        if (rc == 0)
            continue;

        if (rc < 0) {
            fprintf(stderr, "receive error\n");
            break;
        }

        trim_eol(&msg);

        conn_t *c = conn_by_identity(&identity);

        if (strncmp(msg.data, "LOGIN ", 6) == 0) {
            if (c != NULL) {
                str_t out;
                str_init(&out);
                str_cat_cstr(&out, "LOGIN_OK ");
                str_cat_int64(&out, c->uid);
                str_cat_char(&out, ' ');
                str_cat_cstr(&out, c->name.data);
                str_cat_char(&out, '\n');
                reply_static(s, &identity, out.data);
                str_free(&out);
                continue;
            }

            if (conn_count >= MAX_CONN) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }

            str_t name;
            str_init(&name);
            scan_name(&name, msg.data + 6);

            if (name.len == 0) {
                reply_static(s, &identity, "ERR BAD_NAME\n");
                str_free(&name);
                continue;
            }

            user *existing = user_bd_find_by_name(&users, name.data);
            if (existing != NULL && conn_by_uid(existing->id) != NULL) {
                reply_static(s, &identity, "ERR NAME_BUSY\n");
                str_free(&name);
                continue;
            }

            int64_t uid = user_login(
                &users,
                name.data,
                identity.data,
                identity.len
            );

            if (uid == 0) {
                reply_static(s, &identity, "ERR INTERNAL\n");
                str_free(&name);
                continue;
            }

            c = &conns[conn_count++];
            memset(c, 0, sizeof(*c));
            c->active = 1;
            c->uid = uid;
            c->slot = -1;
            c->room = 0;
            str_init(&c->name);
            str_cat_cstr(&c->name, name.data);

            c->identity.cap = 0;
            c->identity.len = 0;
            c->identity.data = NULL;
            identity_copy(&c->identity, identity.data, identity.len);

            str_t out;
            str_init(&out);
            str_cat_cstr(&out, "LOGIN_OK ");
            str_cat_int64(&out, uid);
            str_cat_char(&out, ' ');
            str_cat_cstr(&out, name.data);
            str_cat_char(&out, '\n');

            reply_static(s, &identity, out.data);

            str_free(&out);
            str_free(&name);
            continue;
        }

        if (c == NULL) {
            reply_static(s, &identity, "ERR LOGIN_FIRST\n");
            continue;
        }

        if (str_equals(&msg, "CREATE")) {
            if (match_count >= MAX_MATCH) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }

            int64_t room_id = lobby_create(&lobbies);
            if (room_id == 0) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }

            match_t *m = &matches[match_count++];
            m->room_id = room_id;
            m->finished = 0;
            game_field_init(&m->board[0]);
            game_field_init(&m->board[1]);
            place_fleet(&m->board[0]);
            place_fleet(&m->board[1]);

            str_t out;
            str_init(&out);
            str_cat_cstr(&out, "CREATED ");
            str_cat_int64(&out, room_id);
            str_cat_char(&out, '\n');
            reply_static(s, &identity, out.data);
            str_free(&out);
            continue;
        }

        if (str_equals(&msg, "LIST")) {
            str_t out;
            str_init(&out);
            str_cat_cstr(&out, "LOBBY_LIST");

            for (int64_t i = 0; i < lobbies.size; i++) {
                str_cat_char(&out, ' ');
                str_cat_int64(&out, lobbies.lobbys[i].id);
            }

            str_cat_char(&out, '\n');
            reply_static(s, &identity, out.data);
            str_free(&out);
            continue;
        }

        if (strncmp(msg.data, "JOIN ", 5) == 0) {
            if (c->room != 0) {
                reply_static(s, &identity, "ERR ALREADY_IN_LOBBY\n");
                continue;
            }

            int64_t room_id = 0;
            scan_int64(msg.data + 5, &room_id);

            lobby *l = lobby_bd_find_by_id(&lobbies, room_id);
            if (l == NULL) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }

            int slot = room_add_user(&lobbies, room_id, c->uid);
            if (slot == -2) {
                reply_static(s, &identity, "ERR FULL\n");
                continue;
            }
            if (slot == -3) {
                reply_static(s, &identity, "ERR ALREADY_IN_LOBBY\n");
                continue;
            }
            if (slot < 0) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }

            c->room = room_id;
            c->slot = slot;

            reply_joined(s, &identity, room_id, slot);

            l = lobby_bd_find_by_id(&lobbies, room_id);
            if (l != NULL && l->users_count == 2) {
                str_t start;
                str_init(&start);
                str_cat_cstr(&start, "STARTED ");
                str_cat_int64(&start, room_id);
                str_cat_char(&start, '\n');

                push_room(s, room_id, start.data);
                str_free(&start);
            }

            continue;
        }

        if (strncmp(msg.data, "INVITE ", 7) == 0) {
            if (c->room == 0) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }

            str_t to_name;
            str_init(&to_name);
            scan_name(&to_name, msg.data + 7);

            user *u = user_bd_find_by_name(&users, to_name.data);
            if (u == NULL || conn_by_uid(u->id) == NULL) {
                reply_static(s, &identity, "ERR NO_USER\n");
                str_free(&to_name);
                continue;
            }

            str_t invite;
            str_init(&invite);
            str_cat_cstr(&invite, "INVITE ");
            str_cat_cstr(&invite, c->name.data);
            str_cat_char(&invite, ' ');
            str_cat_int64(&invite, c->room);
            str_cat_char(&invite, '\n');

            conn_t *to = conn_by_uid(u->id);
            if (to != NULL)
                send_to_conn(s, to, invite.data);

            reply_static(s, &identity, "INVITE_SENT\n");

            str_free(&invite);
            str_free(&to_name);
            continue;
        }

        if (strncmp(msg.data, "MOVE ", 5) == 0) {
            if (c->room == 0) {
                reply_static(s, &identity, "ERR NO_LOBBY\n");
                continue;
            }

            int x = -1;
            int y = -1;
            if (two_ints(msg.data + 5, &x, &y) != 2 ||
                x < 0 || x >= GAME_FIELD_SIZE ||
                y < 0 || y >= GAME_FIELD_SIZE) {
                reply_static(s, &identity, "ERR BAD_MOVE\n");
                continue;
            }

            lobby *l = lobby_bd_find_by_id(&lobbies, c->room);
            match_t *m = match_by_room(c->room);

            if (l == NULL || m == NULL || m->finished || l->users_count != 2) {
                reply_static(s, &identity, "ERR NO_GAME\n");
                continue;
            }

            if (l->turn != c->slot) {
                reply_static(s, &identity, "ERR NOT_YOUR_TURN\n");
                continue;
            }

            game_shot result = shoot(
                &m->board[1 - c->slot],
                x,
                y
            );

            const char *word = game_shot_name(result);

            str_t reply;
            str_init(&reply);
            str_cat_cstr(&reply, word);
            str_cat_char(&reply, ' ');
            str_cat_int64(&reply, x);
            str_cat_char(&reply, ' ');
            str_cat_int64(&reply, y);
            str_cat_char(&reply, '\n');

            reply_static(s, &identity, reply.data);

            str_t other;
            str_init(&other);
            str_cat_cstr(&other, "OPP_");
            str_cat_cstr(&other, word);
            str_cat_char(&other, ' ');
            str_cat_int64(&other, x);
            str_cat_char(&other, ' ');
            str_cat_int64(&other, y);
            str_cat_char(&other, '\n');

            push_other(s, c->room, c->slot, other.data);

            if (result == SHOT_WIN) {
                m->finished = 1;
                l->turn = -1;
            } else if (result == SHOT_HIT || result == SHOT_SUNK) {
                l->turn = 1 - c->slot;
            }

            str_free(&reply);
            str_free(&other);
            continue;
        }

        if (str_equals(&msg, "QUIT")) {
            user_logout(&users, c->name.data);
            lobby_logout(&lobbies, c->uid);
            c->active = 0;
            c->room = 0;
            c->slot = -1;

            reply_static(s, &identity, "BYE\n");
            continue;
        }

        reply_static(s, &identity, "ERR UNKNOWN_CMD\n");
    }

    for (int i = 0; i < conn_count; i++) {
        str_free(&conns[i].name);
        identity_free(&conns[i].identity);
    }

    str_free(&msg);
    identity_free(&identity);
    server_destroy(s);
    user_bd_free(&users);
    lobby_bd_free(&lobbies);
    return 0;
}