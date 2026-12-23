#pragma once
#include "net.h"
#include "utils.h"
#include "client_state.h"

int recv_one(net_client *c, str_t *msg, int timeout_ms);

int send_text(net_client *c, const str_t *msg);

void read_line(str_t *line);

void process_message(client_game_t *game, const char *msg);

int drain(net_client *c, client_game_t *game);

void send_simple(net_client *c, const char *text);

void send_word_arg(net_client *c, const char *word, const char *arg);

void send_move(net_client *c, int x, int y);
