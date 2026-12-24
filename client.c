#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <zmq.h>
#include <pthread.h>
#include <unistd.h>

#include "net.h"
#include "game.h"
#include "utils.h"
#include "client_state.h"
#include "client_logic.h"

typedef struct {
    str_t line;
    int has_line;
    pthread_mutex_t lock;
} InputState;

InputState input_state;

static void input_cleanup(void *arg) {
    str_t *buf = (str_t *) arg;
    if (buf != NULL)
        str_free(buf);
}

void *input_thread_func(void *arg) {
    (void) arg;
    str_t buf;
    str_init(&buf);
    pthread_cleanup_push(input_cleanup, &buf);

    while (1) {
        int ch = 0;

        while ((ch = getchar()) != EOF) {
            if (ch == '\n') {
                break;
            }
            if (ch == '\r') {
                continue;
            }
            if (!str_cat_char(&buf, (char) ch)) {
                break;
            }
        }

        if (ch == EOF && buf.len == 0) {
            break;
        }

        pthread_mutex_lock(&input_state.lock);
        if (input_state.has_line) {
            str_free(&input_state.line);
        }
        input_state.line = buf;
        input_state.has_line = 1;
        pthread_mutex_unlock(&input_state.lock);

        str_init(&buf);
    }

    pthread_cleanup_pop(1);
    return NULL;
}

void process_command(net_client *c, client_game_t *game, const str_t *line_buf) {
    if (c == NULL || game == NULL || line_buf == NULL) return;
    const char *data = (line_buf->data != NULL) ? line_buf->data : "";

    if (game->state == STATE_MENU) {
        if (strcmp(data, "create") == 0)
            send_simple(c, "CREATE\n");
        else if (strcmp(data, "list") == 0)
            send_simple(c, "LIST\n");
        else if (strncmp(data, "join ", 5) == 0)
            send_word_arg(c, "JOIN ", data + 5);
        else
            printf("Unknown command for menu.\n");
    } else if (game->state == STATE_LOBBY) {
        if (strncmp(data, "invite ", 7) == 0)
            send_word_arg(c, "INVITE ", data + 7);
        else
            printf("Unknown command for lobby.\n");
    } else if (game->state == STATE_PLAYING) {
        if (strncmp(data, "move ", 5) == 0 || (data[0] >= '0' && data[0] <= '9')) {
            if (!game->my_turn) {
                printf("It's not your turn!\n");
                return;
            }
            int x = -1, y = -1;
            const char *ptr = data;
            if (strncmp(ptr, "move ", 5) == 0)
                ptr += 5;
            if (sscanf(ptr, "%d %d", &x, &y) == 2) {
                if (x >= 0 && x < 10 && y >= 0 && y < 10)
                    send_move(c, x, y);
                else
                    printf("Coordinates must be 0-9.\n");
            } else
                printf("Invalid format. Use: MOVE X Y\n");
        } else {
            printf("Unknown command for game.\n");
        }
    }
}

int main(int argc, char **argv) {
    str_t endpoint_str;
    str_init(&endpoint_str);
    const char *endpoint = NULL;

    if (argc > 1) {
        endpoint = argv[1];
    } else {
        printf("Enter server address (e.g. 127.0.0.1:1111): ");
        fflush(stdout);

        int ch;
        while ((ch = getchar()) != EOF && ch != '\n') {
            if (ch == '\r')
                continue;
            if (!str_cat_char(&endpoint_str, (char) ch))
                break;
        }

        if (endpoint_str.len == 0) {
            if (!str_cat_cstr(&endpoint_str, "127.0.0.1:1111")) {
                str_free(&endpoint_str);
                return 1;
            }
        }

        if (endpoint_str.data == NULL || strncmp(endpoint_str.data, "tcp://", 6) != 0) {
            str_t tmp;
            str_init(&tmp);
            if (!str_cat_cstr(&tmp, "tcp://")) {
                str_free(&tmp);
                str_free(&endpoint_str);
                return 1;
            }
            if (endpoint_str.data) {
                if (!str_cat_cstr(&tmp, endpoint_str.data)) {
                    str_free(&tmp);
                    str_free(&endpoint_str);
                    return 1;
                }
            }
            str_free(&endpoint_str);
            endpoint_str = tmp;
        }
        endpoint = endpoint_str.data;
    }

    str_t login_name;
    str_init(&login_name);

    printf("Enter your login: ");
    fflush(stdout);

    int ch;
    while ((ch = getchar()) != EOF && ch != '\n') {
        if (ch == '\r')
            continue;
        if (!str_cat_char(&login_name, (char) ch))
            break;
    }

    if (login_name.len == 0 || login_name.data == NULL) {
        fprintf(stderr, "Login cannot be empty\n");
        str_free(&endpoint_str);
        str_free(&login_name);
        return 1;
    }

    if (endpoint == NULL) {
        fprintf(stderr, "Endpoint is NULL\n");
        str_free(&endpoint_str);
        str_free(&login_name);
        return 1;
    }

    printf("Connecting to %s as '%s'...\n", endpoint, login_name.data);
    net_client *c = client_create(endpoint, login_name.data);
    if (c == NULL) {
        fprintf(stderr, "Failed to connect to %s\n", endpoint);
        str_free(&endpoint_str);
        str_free(&login_name);
        return 1;
    }

    printf("Connected successfully!\n");
    str_free(&endpoint_str);

    client_game_t game;
    client_game_init(&game);

    if (pthread_mutex_init(&input_state.lock, NULL) != 0) {
        fprintf(stderr, "Failed to init input mutex\n");
        client_destroy(c);
        str_free(&login_name);
        return 1;
    }
    str_init(&input_state.line);
    input_state.has_line = 0;

    pthread_t tid;
    if (pthread_create(&tid, NULL, input_thread_func, NULL) != 0) {
        fprintf(stderr, "Failed to create input thread\n");
        str_free(&input_state.line);
        pthread_mutex_destroy(&input_state.lock);
        client_destroy(c);
        str_free(&login_name);
        return 1;
    }

    str_t msg;
    str_init(&msg);
    if (str_cat_cstr(&msg, "LOGIN ") && str_cat_cstr(&msg, login_name.data) && str_cat_char(&msg, '\n')) {
        if (send_text(c, &msg) < 0)
            printf("send failed\n");
    }
    str_free(&msg);
    str_free(&login_name);

    int prompt_printed = 0;

    while (1) {
        int msg_received = drain(c, &game);

        if (msg_received) {
            prompt_printed = 0;
        }

        if (!prompt_printed) {
            if (game.state == STATE_PLAYING) {
                if (game.my_turn)
                    printf("\nYour turn. Enter MOVE X Y (0-9) or 'quit': ");
                else
                    printf("\nOpponent's turn. Waiting... ('quit' to exit): ");
            } else if (game.state == STATE_LOBBY) {
                printf("\nIn lobby %lld. Commands: invite <name>, quit: ", (long long) game.room_id);
            } else {
                printf("\nMenu: create | list | join <ID> | quit\n> ");
            }
            fflush(stdout);
            prompt_printed = 1;
        }

        usleep(50000);

        pthread_mutex_lock(&input_state.lock);
        if (input_state.has_line) {
            input_state.has_line = 0;
            str_t line_buf = input_state.line;
            str_init(&input_state.line);
            pthread_mutex_unlock(&input_state.lock);

            printf("\n");

            if (line_buf.data != NULL && (str_equals(&line_buf, "quit") || str_equals(&line_buf, "q"))) {
                send_simple(c, "QUIT\n");
                str_free(&line_buf);
                break;
            }
            process_command(c, &game, &line_buf);
            str_free(&line_buf);
            prompt_printed = 0;
        } else {
            pthread_mutex_unlock(&input_state.lock);
        }
    }

    if (pthread_cancel(tid) != 0) {
        fprintf(stderr, "Failed to stop input thread\n");
    }
    if (pthread_join(tid, NULL) != 0) {
        fprintf(stderr, "Failed to join input thread\n");
    }

    str_free(&input_state.line);
    pthread_mutex_destroy(&input_state.lock);

    client_destroy(c);
    return 0;
}