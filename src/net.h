#pragma once
#include <stdint.h>
#include <stddef.h>

#define PORT "1111"

typedef struct  {
    void *c;
    void *socket;
} net_server;

typedef struct  {
    void *c;
    void *socket;
} net_client;

net_server *server_create(const char *endpoint);

void server_destroy(net_server *s);

int server_recv(net_server *s, unsigned char *identity, size_t *identity_len, size_t identity_cap, char *msg,size_t msg_cap, int timeout_ms);

int server_reply(net_server *s, const unsigned char *identity, size_t identity_len, const char *msg);

int server_push(net_server *s, const unsigned char *identity, size_t identity_len, const char *msg);

net_client *client_create(const char *endpoint, const char *identity_name);

void client_destroy(net_client *c);

int client_send(net_client *c, const char *msg);

int client_recv(net_client *c, char *msg, size_t cap, int timeout_ms);
