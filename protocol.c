#include "protocol.h"
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>

int send_raw_message(int fd, const char *msg) {
    size_t len = strlen(msg);
    ssize_t written = 0;

    while (written < (ssize_t)len) {
        ssize_t n = write(fd, msg + written, len - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("write");
            return -1;
        }
        if (n == 0) break;
        written += n;
    }
    return 0;
}

/*
 * Very simple OPEN parser.
 * Expects: 0|LL|OPEN|Name|
 * Not fully robust yet, but good enough to get going.
 */
int recv_open(int fd, char *name_out, size_t name_size) {
    char buf[256];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    if (n <= 0) {
        if (n < 0) perror("read");
        return -1;
    }

    buf[n] = '\0';

    char *saveptr = NULL;
    char *version = strtok_r(buf, "|", &saveptr);
    char *len_str = strtok_r(NULL, "|", &saveptr);
    char *type    = strtok_r(NULL, "|", &saveptr);
    char *name    = strtok_r(NULL, "|", &saveptr);

    if (!version || !len_str || !type || !name) {
        fprintf(stderr, "recv_open: malformed message\n");
        return -1;
    }

    if (strcmp(type, "OPEN") != 0) {
        fprintf(stderr, "recv_open: expected OPEN, got %s\n", type);
        return -1;
    }

    strncpy(name_out, name, name_size - 1);
    name_out[name_size - 1] = '\0';
    return 0;
}

static int send_with_length(int fd, const char *type_and_fields) {
    // type_and_fields looks like: "WAIT|" or "NAME|1|Bob|"
    char msg[512];
    int len = (int)strlen(type_and_fields);

    // Build: "0|LL|<type_and_fields>"
    int written = snprintf(msg, sizeof(msg), "0|%02d|%s", len, type_and_fields);
    if (written < 0 || written >= (int)sizeof(msg)) {
        fprintf(stderr, "send_with_length: message too long\n");
        return -1;
    }

    return send_raw_message(fd, msg);
}

int send_wait(int fd) {
    // WAIT has no extra fields: "WAIT|"
    return send_with_length(fd, "WAIT|");
}

int send_name(int fd, int player_num, const char *opponent) {
    char body[256];
    int n = snprintf(body, sizeof(body), "NAME|%d|%s|", player_num, opponent);
    if (n < 0 || n >= (int)sizeof(body)) {
        fprintf(stderr, "send_name: body too long\n");
        return -1;
    }
    return send_with_length(fd, body);
}

int send_play(int fd, int next_player, const char *board_state) {
    char body[256];
    int n = snprintf(body, sizeof(body), "PLAY|%d|%s|", next_player, board_state);
    if (n < 0 || n >= (int)sizeof(body)) {
        fprintf(stderr, "send_play: body too long\n");
        return -1;
    }
    return send_with_length(fd, body);
}

/*
 * Very simple MOVE parser.
 * Expects: 0|LL|MOVE|pile|count|
 */
int recv_move(int fd, int *pile_out, int *count_out) {
    char buf[256];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    if (n <= 0) {
        if (n < 0) perror("read");
        return -1;
    }

    buf[n] = '\0';

    char *saveptr = NULL;
    char *version = strtok_r(buf, "|", &saveptr);
    char *len_str = strtok_r(NULL, "|", &saveptr);
    char *type    = strtok_r(NULL, "|", &saveptr);
    char *pile_s  = strtok_r(NULL, "|", &saveptr);
    char *count_s = strtok_r(NULL, "|", &saveptr);

    if (!version || !len_str || !type || !pile_s || !count_s) {
        fprintf(stderr, "recv_move: malformed message\n");
        return -1;
    }

    if (strcmp(type, "MOVE") != 0) {
        fprintf(stderr, "recv_move: expected MOVE, got %s\n", type);
        return -1;
    }

    *pile_out  = atoi(pile_s);
    *count_out = atoi(count_s);

    return 0;
}

int send_over(int fd, int winner_num, const char *board_state, int forfeit_flag) {
    char body[256];
    const char *flag = forfeit_flag ? "Forfeit" : "";

    // Format: OVER|<winner>|<board>|<flag>|
    int n = snprintf(body, sizeof(body), "OVER|%d|%s|%s|",
                     winner_num, board_state, flag);
    if (n < 0 || n >= (int)sizeof(body)) {
        fprintf(stderr, "send_over: body too long\n");
        return -1;
    }
    return send_with_length(fd, body);
}

int send_fail(int fd, int code, const char *reason) {
    char body[256];

    // Format: FAIL|<code> <reason>|
    // Example: "FAIL|32 Pile Index|"
    int n = snprintf(body, sizeof(body), "FAIL|%d %s|", code, reason);
    if (n < 0 || n >= (int)sizeof(body)) {
        fprintf(stderr, "send_fail: body too long\n");
        return -1;
    }
    return send_with_length(fd, body);
}

