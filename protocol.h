#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>

/* Send a raw NGP message string over fd. Returns 0 on success, -1 on error. */
int send_raw_message(int fd, const char *msg);

/* Receive an OPEN message and extract the player name. */
int recv_open(int fd, char *name_out, size_t name_size);

/* WAIT, NAME, PLAY, MOVE helpers */
int send_wait(int fd);
int send_name(int fd, int player_num, const char *opponent);
int send_play(int fd, int next_player, const char *board_state);
int recv_move(int fd, int *pile_out, int *count_out);

/* NEW: send OVER message.
 * forfeit_flag: 0 = normal win, 1 = win by forfeit (adds "Forfeit" field)
 */
int send_over(int fd, int winner_num, const char *board_state, int forfeit_flag);

/* NEW: send FAIL message with code + reason string, e.g. 32 Pile Index */
int send_fail(int fd, int code, const char *reason);

#endif
