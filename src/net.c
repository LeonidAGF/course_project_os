#include "net.h"
#include <stdlib.h>
#include <string.h>
#include <zmq.h>

int set_int(void *sock, int opt, int val) {
    return zmq_setsockopt(sock, opt, &val, sizeof(val));
}

void drain_more(void *sock) {
    zmq_msg_t m;
    while (zmq_msg_init(&m) == 0 && zmq_msg_recv(&m, sock, ZMQ_DONTWAIT) == 0) {
        int more = 0;
        size_t more_sz = sizeof(more);
        zmq_getsockopt(sock, ZMQ_RCVMORE, &more, &more_sz);
        zmq_msg_close(&m);
        if (!more)
            break;
    }
    zmq_msg_close(&m);
}

net_server *server_create(const char *endpoint) {
    net_server *s = (net_server *) calloc(1, sizeof(net_server));
    if (s == NULL)
        return NULL;
    s->c = zmq_ctx_new();
    if (s->c == NULL) {
        free(s);
        return NULL;
    }
    s->socket = zmq_socket(s->c, ZMQ_ROUTER);
    if (s->socket == NULL) {
        zmq_ctx_destroy(s->c);
        free(s);
        return NULL;
    }
    set_int(s->socket, ZMQ_LINGER, 0);
    set_int(s->socket, ZMQ_RCVTIMEO, -1);
    if (zmq_bind(s->socket, endpoint) != 0) {
        zmq_close(s->socket);
        zmq_ctx_destroy(s->c);
        free(s);
        return NULL;
    }
    return s;
}

void server_destroy(net_server *s) {
    if (s == NULL)
        return;
    zmq_close(s->socket);
    zmq_ctx_destroy(s->c);
    free(s);
}

int server_recv(net_server *s, unsigned char *identity, size_t *identity_len, size_t identity_cap, char *msg,
                size_t msg_cap, int timeout_ms) {
    zmq_msg_t part;
    int rc;

    if (s == NULL || identity == NULL || identity_len == NULL || msg == NULL)
        return -1;
    if (timeout_ms >= 0)
        set_int(s->socket, ZMQ_RCVTIMEO, timeout_ms);

    *identity_len = 0;
    msg[0] = '\0';

    zmq_msg_init(&part);
    rc = zmq_msg_recv(&part, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&part);
        return (errno == EAGAIN) ? 0 : -1;
    }
    size_t len = (size_t) zmq_msg_size(&part);
    if (len > identity_cap)
        len = identity_cap;
    memcpy(identity, zmq_msg_data(&part), len);
    *identity_len = len;
    zmq_msg_close(&part);

    zmq_msg_init(&part);
    rc = zmq_msg_recv(&part, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&part);
        return -1;
    }
    zmq_msg_close(&part);

    zmq_msg_init(&part);
    rc = zmq_msg_recv(&part, s->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&part);
        return -1;
    }

    len = (size_t) zmq_msg_size(&part);
    if (len >= msg_cap)
        len = msg_cap - 1;
    memcpy(msg, zmq_msg_data(&part), len);
    msg[len] = '\0';

    zmq_msg_close(&part);
    drain_more(s->socket);
    return 1;
}

int server_reply(net_server *s, const unsigned char *identity, size_t identity_len, const char *msg) {
    if (s == NULL || identity == NULL || msg == NULL)
        return -1;
    if (zmq_send(s->socket, identity, identity_len, ZMQ_SNDMORE) < 0)
        return -1;
    if (zmq_send(s->socket, "", 0, ZMQ_SNDMORE) < 0)
        return -1;
    return zmq_send(s->socket, msg, strlen(msg), 0) < 0 ? -1 : 1;
}

int server_push(net_server *s, const unsigned char *identity, size_t identity_len, const char *msg) {
    return server_reply(s, identity, identity_len, msg);
}


net_client *client_create(const char *endpoint, const char *identity_name) {
    net_client *c = (net_client *) calloc(1, sizeof(net_client));
    if (c == NULL)
        return NULL;
    c->c = zmq_ctx_new();
    if (c->c == NULL) {
        free(c);
        return NULL;
    }
    c->socket = zmq_socket(c->c, ZMQ_DEALER);
    if (c->socket == NULL) {
        zmq_ctx_destroy(c->c);
        free(c);
        return NULL;
    }
    set_int(c->socket, ZMQ_LINGER, 0);
    set_int(c->socket, ZMQ_RCVTIMEO, -1);
    if (identity_name != NULL) {
        size_t n = strlen(identity_name);
        if (n > 255)
            n = 255;
        zmq_setsockopt(c->socket, ZMQ_IDENTITY, identity_name, n);
    }
    if (zmq_connect(c->socket, endpoint) != 0) {
        zmq_close(c->socket);
        zmq_ctx_destroy(c->c);
        free(c);
        return NULL;
    }
    return c;
}

void client_destroy(net_client *c) {
    if (c == NULL)
        return;
    zmq_close(c->socket);
    zmq_ctx_destroy(c->c);
    free(c);
}

int client_send(net_client *c, const char *msg) {
    if (c == NULL || msg == NULL)
        return -1;
    return zmq_send(c->socket, msg, strlen(msg), 0) < 0 ? -1 : 1;
}

int client_recv(net_client *c, char *msg, size_t cap, int timeout_ms) {
    zmq_msg_t part;
    int rc;

    if (c == NULL || msg == NULL)
        return -1;
    if (timeout_ms >= 0)
        set_int(c->socket, ZMQ_RCVTIMEO, timeout_ms);
    msg[0] = '\0';

    zmq_msg_init(&part);
    rc = zmq_msg_recv(&part, c->socket, 0);
    if (rc < 0) {
        zmq_msg_close(&part);
        return (errno == EAGAIN) ? 0 : -1;
    }
    size_t len = (size_t) zmq_msg_size(&part);
    if (len >= cap) len = cap - 1;
    memcpy(msg, zmq_msg_data(&part), len);
    msg[len] = '\0';
    zmq_msg_close(&part);
    drain_more(c->socket);
    return 1;
}
