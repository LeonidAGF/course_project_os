#include "net.h"
#include <stdlib.h>
#include <string.h>
#include <zmq.h>

int net_set_int_opt(void *sock, int opt, int val) {
    if (sock == NULL) return -1;
    return zmq_setsockopt(sock, opt, &val, sizeof(val));
}

net_server *server_create(const char *endpoint) {
    if (endpoint == NULL) return NULL;
    net_server *s = (net_server *) calloc(1, sizeof(net_server));
    if (s == NULL) return NULL;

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

    if (net_set_int_opt(s->socket, ZMQ_LINGER, 0) != 0 || net_set_int_opt(s->socket, ZMQ_RCVTIMEO, -1) != 0) {
        zmq_close(s->socket);
        zmq_ctx_destroy(s->c);
        free(s);
        return NULL;
    }

    if (zmq_bind(s->socket, endpoint) != 0) {
        zmq_close(s->socket);
        zmq_ctx_destroy(s->c);
        free(s);
        return NULL;
    }
    return s;
}

void server_destroy(net_server *s) {
    if (s == NULL) return;
    if (s->socket != NULL) zmq_close(s->socket);
    if (s->c != NULL) zmq_ctx_destroy(s->c);
    free(s);
}

int server_reply(net_server *s, const unsigned char *identity, size_t identity_len, const char *msg) {
    if (s == NULL || s->socket == NULL || identity == NULL || msg == NULL) return -1;
    if (zmq_send(s->socket, identity, identity_len, ZMQ_SNDMORE) < 0) return -1;
    if (zmq_send(s->socket, "", 0, ZMQ_SNDMORE) < 0) return -1;
    return zmq_send(s->socket, msg, strlen(msg), 0) < 0 ? -1 : 1;
}

net_client *client_create(const char *endpoint, const char *identity_name) {
    if (endpoint == NULL) return NULL;
    net_client *c = (net_client *) calloc(1, sizeof(net_client));
    if (c == NULL) return NULL;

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

    if (net_set_int_opt(c->socket, ZMQ_LINGER, 0) != 0 || net_set_int_opt(c->socket, ZMQ_RCVTIMEO, -1) != 0) {
        zmq_close(c->socket);
        zmq_ctx_destroy(c->c);
        free(c);
        return NULL;
    }

    if (identity_name != NULL) {
        size_t n = strlen(identity_name);
        if (n > 255) n = 255;
        if (zmq_setsockopt(c->socket, ZMQ_IDENTITY, identity_name, n) != 0) {
            zmq_close(c->socket);
            zmq_ctx_destroy(c->c);
            free(c);
            return NULL;
        }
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
    if (c == NULL) return;
    if (c->socket != NULL) zmq_close(c->socket);
    if (c->c != NULL) zmq_ctx_destroy(c->c);
    free(c);
}

int client_send(net_client *c, const char *msg) {
    if (c == NULL || c->socket == NULL || msg == NULL) return -1;
    return zmq_send(c->socket, msg, strlen(msg), 0) < 0 ? -1 : 1;
}
