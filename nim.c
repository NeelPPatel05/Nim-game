#define _POSIX_C_SOURCE 200809L

#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "protocol.h"

#define MAX_NAME 72

static int connect_to(const char *host, const char *port) {
    struct addrinfo hints, *list;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    int err = getaddrinfo(host, port, &hints, &list);
    if (err != 0) {
        fprintf(stderr, "nim: %s: %s\n", host, gai_strerror(err));
        return -1;
    }

    int fd = -1;
    for (struct addrinfo *a = list; a != NULL; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);

    if (fd < 0) fprintf(stderr, "nim: can't connect to %s on port %s\n", host, port);
    return fd;
}

static int read_all(int fd, char *buf, size_t len) {
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, buf + got, len - got);
        if (n <= 0) return -1;
        got += n;
    }
    return 0;
}

/* Several messages can arrive together, so use the length to read exactly one. */
static int read_message(int fd, char *body, size_t size) {
    char head[6];
    if (read_all(fd, head, 5) < 0) return -1;
    head[5] = '\0';

    int len;
    if (sscanf(head, "0|%2d|", &len) != 1 || len <= 0 || (size_t)len >= size) return -1;
    if (read_all(fd, body, len) < 0) return -1;
    body[len] = '\0';
    return 0;
}

static int send_message(int fd, const char *body) {
    char msg[128];
    snprintf(msg, sizeof(msg), "0|%02d|%s", (int)strlen(body), body);
    return send_raw_message(fd, msg);
}

static void show_board(const char *board) {
    int p[5];
    if (sscanf(board, "%d %d %d %d %d", &p[0], &p[1], &p[2], &p[3], &p[4]) != 5) return;

    printf("\n");
    for (int i = 0; i < 5; i++) {
        printf("  %d  ", i + 1);
        for (int j = 0; j < p[i]; j++) printf("o ");
        printf("\n");
    }
}

/* Returns -1 if the player quits. */
static int ask_move(int fd) {
    char line[64];
    int pile, count;

    while (1) {
        printf("Your turn (pile, then how many): ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin) || line[0] == 'q') return -1;
        if (sscanf(line, "%d %d", &pile, &count) == 2) break;
        printf("Type two numbers, like 5 3. Type q to quit.\n");
    }

    /* the server counts piles from 0 */
    char body[64];
    snprintf(body, sizeof(body), "MOVE|%d|%d|", pile - 1, count);
    return send_message(fd, body);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <host> <port> <name>\n", argv[0]);
        return 1;
    }

    const char *name = argv[3];
    if (name[0] == '\0' || strlen(name) > MAX_NAME || strchr(name, '|')) {
        fprintf(stderr, "nim: names can be up to %d characters, with no |\n", MAX_NAME);
        return 1;
    }

    int fd = connect_to(argv[1], argv[2]);
    if (fd < 0) return 1;

    char body[128];
    snprintf(body, sizeof(body), "OPEN|%s|", name);
    if (send_message(fd, body) < 0) return 1;
    printf("Waiting for an opponent...\n");

    int me = 0;
    char opponent[MAX_NAME + 1] = "your opponent";

    while (read_message(fd, body, sizeof(body)) == 0) {
        int turn, winner, code;
        char board[32], text[64];

        if (sscanf(body, "NAME|%d|%72[^|]|", &me, opponent) == 2) {
            printf("You're playing %s. Take the last stone to win.\n", opponent);
        } else if (sscanf(body, "PLAY|%d|%31[^|]|", &turn, board) == 2) {
            show_board(board);
            if (turn != me) {
                printf("Waiting for %s...\n", opponent);
            } else if (ask_move(fd) < 0) {
                close(fd);
                return 0;
            }
        } else if (sscanf(body, "OVER|%d|", &winner) == 1) {
            if (strstr(body, "Forfeit")) printf("\n%s left the game. ", opponent);
            printf("%s\n", winner == me ? "You win!" : "You lose.");
            close(fd);
            return 0;
        } else if (sscanf(body, "FAIL|%d %63[^|]|", &code, text) == 2) {
            if (code == 32) printf("That pile doesn't exist.\n");
            else if (code == 33) printf("You can't take that many from that pile.\n");
            else if (code == 22) printf("Someone is already playing as %s. Try another name.\n", name);
            else printf("Server said: %s\n", text);
        }
    }

    close(fd);
    return 1;
}
