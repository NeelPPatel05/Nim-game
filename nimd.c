#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <signal.h>
#include <pthread.h>

#include "game_logic.h"
#include "protocol.h"

#define MAX_ACTIVE_PLAYERS 256
#define MAX_NAME_LEN       72   

/* Global active-player name table (shared by all threads). */
static char active_names[MAX_ACTIVE_PLAYERS][MAX_NAME_LEN + 1];
static int  active_used[MAX_ACTIVE_PLAYERS];
static pthread_mutex_t active_lock = PTHREAD_MUTEX_INITIALIZER;

static int create_listening_socket(int port);

/* Struct passed to each game thread. */
typedef struct {
    int  p1_fd;
    int  p2_fd;
    char name1[80];
    char name2[80];
} GameArgs;


static void *game_thread(void *arg);

/* ----- Active player helpers (shared across all games) ----- */

static int name_in_use(const char *name) {
    int in_use = 0;
    pthread_mutex_lock(&active_lock);
    for (int i = 0; i < MAX_ACTIVE_PLAYERS; i++) {
        if (active_used[i] && strcmp(active_names[i], name) == 0) {
            in_use = 1;
            break;
        }
    }
    pthread_mutex_unlock(&active_lock);
    return in_use;
}

static int add_active_name(const char *name) {
    int result = -1;
    pthread_mutex_lock(&active_lock);
    for (int i = 0; i < MAX_ACTIVE_PLAYERS; i++) {
        if (!active_used[i]) {
            active_used[i] = 1;
            strncpy(active_names[i], name, MAX_NAME_LEN);
            active_names[i][MAX_NAME_LEN] = '\0';
            result = 0;
            break;
        }
    }
    pthread_mutex_unlock(&active_lock);
    return result;
}

static void remove_active_name(const char *name) {
    pthread_mutex_lock(&active_lock);
    for (int i = 0; i < MAX_ACTIVE_PLAYERS; i++) {
        if (active_used[i] && strcmp(active_names[i], name) == 0) {
            active_used[i] = 0;
            active_names[i][0] = '\0';
        }
    }
    pthread_mutex_unlock(&active_lock);
}

/* --------------------- main server --------------------- */

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return 1;
    }

    int server_fd = create_listening_socket(port);
    if (server_fd < 0) {
        fprintf(stderr, "Failed to create listening socket.\n");
        return 1;
    }

    
    signal(SIGPIPE, SIG_IGN);

    /* Clear active list. */
    memset(active_used, 0, sizeof(active_used));
    memset(active_names, 0, sizeof(active_names));

    printf("nimd: listening on port %d\n", port);
    fflush(stdout);

    /* Simple matchmaking: keep at most one waiting player at a time. */
    int  waiting_fd   = -1;
    char waiting_name[80];

    while (1) {
        struct sockaddr_in addr;
        socklen_t addrlen = sizeof(addr);

        printf("nimd: waiting for a connection...\n");
        int client_fd = accept(server_fd, (struct sockaddr *)&addr, &addrlen);
        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        /* Receive OPEN + name from this client. */
        char name[80];
        if (recv_open(client_fd, name, sizeof(name)) < 0) {
            fprintf(stderr, "nimd: failed to receive OPEN from new client\n");
            close(client_fd);
            continue;
        }

        /* Enforce maximum name length (72 chars, per spec). */
        if ((int)strlen(name) > MAX_NAME_LEN) {
            fprintf(stderr, "nimd: name too long: %s\n", name);
            send_fail(client_fd, 21, "Long Name");
            close(client_fd);
            continue;
        }

        /* Enforce "Already Playing": name can't be in any active game. */
        if (name_in_use(name)) {
            fprintf(stderr, "nimd: name already playing: %s\n", name);
            send_fail(client_fd, 22, "Already Playing");
            close(client_fd);
            continue;
        }

        /* Add this name to the global active list. */
        if (add_active_name(name) < 0) {
            fprintf(stderr, "nimd: active player table full; rejecting %s\n", name);
            send_fail(client_fd, 22, "Already Playing");
            close(client_fd);
            continue;
        }

        /* If no one is waiting, this player becomes "waiting for opponent". */
        if (waiting_fd == -1) {
            waiting_fd = client_fd;
            strncpy(waiting_name, name, sizeof(waiting_name) - 1);
            waiting_name[sizeof(waiting_name) - 1] = '\0';

            printf("nimd: player 1 connected; waiting for opponent. Name=%s\n", waiting_name);
        } else {
            /* We have a waiting player and a new player; start a game thread. */
            printf("nimd: player 2 connected. Starting game: %s vs %s\n",
                   waiting_name, name);

            GameArgs *args = malloc(sizeof(GameArgs));
            if (!args) {
                fprintf(stderr, "nimd: malloc failed for GameArgs\n");
                /* Clean up and remove names. */
                send_fail(client_fd, 22, "Already Playing");
                close(client_fd);
                remove_active_name(name);
                
                close(waiting_fd);
                remove_active_name(waiting_name);
                waiting_fd = -1;
                continue;
            }

            args->p1_fd = waiting_fd;
            args->p2_fd = client_fd;
            strncpy(args->name1, waiting_name, sizeof(args->name1) - 1);
            args->name1[sizeof(args->name1) - 1] = '\0';
            strncpy(args->name2, name, sizeof(args->name2) - 1);
            args->name2[sizeof(args->name2) - 1] = '\0';

            waiting_fd = -1;  

            pthread_t tid;
            if (pthread_create(&tid, NULL, game_thread, args) != 0) {
                fprintf(stderr, "nimd: pthread_create failed\n");
                /* Clean up on failure to start game thread. */
                close(args->p1_fd);
                close(args->p2_fd);
                remove_active_name(args->name1);
                remove_active_name(args->name2);
                free(args);
                continue;
            }

            // Detatch
            pthread_detach(tid);
        }
    }

    close(server_fd);
    return 0;
}

//Game Thread

static void *game_thread(void *arg) {
    GameArgs *g = (GameArgs *)arg;
    int p1_fd = g->p1_fd;
    int p2_fd = g->p2_fd;
    const char *name1 = g->name1;
    const char *name2 = g->name2;

    printf("nimd: starting game between %s (P1) and %s (P2)\n", name1, name2);

    /* Send WAIT to both players. */
    if (send_wait(p1_fd) < 0) {
        fprintf(stderr, "nimd: failed to send WAIT to player 1\n");
    }
    if (send_wait(p2_fd) < 0) {
        fprintf(stderr, "nimd: failed to send WAIT to player 2\n");
    }

    /* Send NAME to both players. */
    if (send_name(p1_fd, 1, name2) < 0) {
        fprintf(stderr, "nimd: failed to send NAME to player 1\n");
    }
    if (send_name(p2_fd, 2, name1) < 0) {
        fprintf(stderr, "nimd: failed to send NAME to player 2\n");
    }

    /* Initialize board and run game loop. */
    Board board;
    init_board(&board);

    int current_player = 1;   /* 1 or 2 */
    int winner = 0;
    int game_aborted = 0;
    char board_str[64];

    while (!is_game_over(&board)) {
        board_to_string(&board, board_str, sizeof(board_str));

        /* Send PLAY to both, indicating whose turn it is. */
        if (send_play(p1_fd, current_player, board_str) < 0) {
            fprintf(stderr, "nimd: failed to send PLAY to player 1\n");
            game_aborted = 1;
            break;
        }
        if (send_play(p2_fd, current_player, board_str) < 0) {
            fprintf(stderr, "nimd: failed to send PLAY to player 2\n");
            game_aborted = 1;
            break;
        }

        int pile = 0;
        int count = 0;
        int move_fd  = (current_player == 1) ? p1_fd : p2_fd;
        int other_fd = (current_player == 1) ? p2_fd : p1_fd;
        int other_player = (current_player == 1) ? 2 : 1;

        printf("nimd: waiting for MOVE from player %d\n", current_player);

        /* recv_move returns pile as 0-based index (0..NUM_PILES-1). */
        if (recv_move(move_fd, &pile, &count) < 0) {
            /* Treat as disconnect/forfeit. */
            fprintf(stderr, "nimd: player %d disconnected during game (forfeit)\n",
                    current_player);

            board_to_string(&board, board_str, sizeof(board_str));
            if (send_over(other_fd, other_player, board_str, 1) < 0) {
                fprintf(stderr, "nimd: failed to send OVER (forfeit) to remaining player\n");
            }

            game_aborted = 1;
            break;
        }

        int pile_index = pile;  /* already 0-based */
        printf("nimd: player %d MOVE: pile_index=%d (displayed as %d), count=%d\n",
               current_player, pile_index, pile_index + 1, count);

        /* Validate move using game logic. */
        if (!is_valid_move(&board, pile_index, count)) {
            if (pile_index < 0 || pile_index >= NUM_PILES) {
                fprintf(stderr, "nimd: player %d invalid pile index %d\n",
                        current_player, pile_index);
                send_fail(move_fd, 32, "Pile Index");
            } else {
                fprintf(stderr, "nimd: player %d invalid quantity %d (or too many)\n",
                        current_player, count);
                send_fail(move_fd, 33, "Quantity");
            }
            // Try Again after fail
            continue;
        }

        //Valid moves
        apply_move(&board, pile_index, count);

        if (is_game_over(&board)) {
            winner = current_player;
            break;
        }

        //Switch Turns
        current_player = (current_player == 1) ? 2 : 1;
    }

    if (!game_aborted && winner != 0) {
        board_to_string(&board, board_str, sizeof(board_str));
        printf("nimd: game over. Winner: player %d\n", winner);

        if (send_over(p1_fd, winner, board_str, 0) < 0) {
            fprintf(stderr, "nimd: failed to send OVER to player 1\n");
        }
        if (send_over(p2_fd, winner, board_str, 0) < 0) {
            fprintf(stderr, "nimd: failed to send OVER to player 2\n");
        }
    } else if (game_aborted) {
        printf("nimd: game aborted due to disconnect or error.\n");
    }

    //remove names game over
    remove_active_name(name1);
    remove_active_name(name2);

    close(p1_fd);
    close(p2_fd);
    free(g);

    return NULL;
}

//socket setup

static int create_listening_socket(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(fd);
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(fd);
        return -1;
    }

    if (listen(fd, 10) < 0) {
        perror("listen");
        close(fd);
        return -1;
    }

    return fd;
}
