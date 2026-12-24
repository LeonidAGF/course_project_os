#include "server_logic.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <zmq.h>

int recv_request(net_server *s, identity_t *id, str_t *msg) {
    if (s == NULL || s->socket == NULL || id == NULL || msg == NULL) return -1;
    zmq_msg_t frame;
    int rc;

    id->len = 0;
    msg->len = 0;
    if (msg->data != NULL) msg->data[0] = '\0';

    if (zmq_msg_init(&frame) != 0) return -1;
    rc = zmq_msg_recv(&frame, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&frame);
        return errno == EAGAIN ? 0 : -1;
    }

    size_t id_len = zmq_msg_size(&frame);
    if (!identity_copy(id, (const unsigned char *) zmq_msg_data(&frame), id_len)) {
        zmq_msg_close(&frame);
        return -1;
    }
    zmq_msg_close(&frame);

    if (zmq_msg_init(&frame) != 0) return -1;
    rc = zmq_msg_recv(&frame, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&frame);
        return -1;
    }

    if (!str_cat_bytes(msg, (const char *) zmq_msg_data(&frame), zmq_msg_size(&frame))) {
        zmq_msg_close(&frame);
        return -1;
    }
    zmq_msg_close(&frame);

    int more = 0;
    size_t more_size = sizeof(more);
    if (zmq_getsockopt(s->socket, ZMQ_RCVMORE, &more, &more_size) != 0) more = 0;

    while (more) {
        if (zmq_msg_init(&frame) != 0) return -1;
        rc = zmq_msg_recv(&frame, s->socket, 0);
        if (rc < 0) {
            zmq_msg_close(&frame);
            return -1;
        }
        zmq_msg_close(&frame);
        more = 0;
        more_size = sizeof(more);
        if (zmq_getsockopt(s->socket, ZMQ_RCVMORE, &more, &more_size) != 0) more = 0;
    }
    return 1;
}

int send_to_identity(net_server *s, const identity_t *id, const char *msg) {
    if (s == NULL || s->socket == NULL || id == NULL || id->data == NULL || msg == NULL) return -1;
    if (zmq_send(s->socket, id->data, id->len, ZMQ_SNDMORE) < 0) return -1;
    return zmq_send(s->socket, msg, strlen(msg), 0) < 0 ? -1 : 1;
}

int send_to_conn(net_server *s, const conn_t *c, const char *msg) {
    if (c == NULL) return -1;
    return send_to_identity(s, &c->identity, msg);
}

void place_fleet(map *m) {
    if (m == NULL) return;
    static const int fleet[] = {4, 3, 3, 2, 2, 2, 1, 1, 1, 1};
    for (size_t i = 0; i < sizeof(fleet) / sizeof(fleet[0]);) {
        int horiz = rand() % 2;
        int x = rand() % GAME_FIELD_SIZE;
        int y = rand() % GAME_FIELD_SIZE;
        if (game_place_ship(m, x, y, fleet[i], horiz != 0))
            i++;
    }
}

int room_add_user(lobby_bd *b, int64_t room_id, int64_t uid) {
    if (b == NULL) return -1;
    lobby *l = lobby_bd_find_by_id(b, room_id);
    if (l == NULL) return -1;
    if (l->users_count < 0 || l->users_count > 2) return -2;
    for (int k = 0; k < l->users_count; k++)
        if (l->users[k] == uid) return -3;
    if (l->users_count >= 2) return -2;
    int slot = l->users_count;
    l->users[slot] = uid;
    l->users_count++;
    if (l->turn == -1) l->turn = 0;
    return slot;
}

void push_other(net_server *s, int64_t room_id, int slot, const char *msg) {
    if (s == NULL || msg == NULL) return;
    if (slot < 0 || slot > 1) return;
    lobby *l = lobby_bd_find_by_id(&lobbies, room_id);
    if (l == NULL || l->users_count != 2) return;
    int other = 1 - slot;
    conn_t *c = conn_bd_find_by_uid(&conns, l->users[other]);
    if (c != NULL) send_to_conn(s, c, msg);
}

void reply_static(net_server *s, const identity_t *id, const char *msg) {
    if (s == NULL || id == NULL || msg == NULL) return;
    send_to_identity(s, id, msg);
}
