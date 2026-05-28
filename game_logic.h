#ifndef GAME_LOGIC_H
#define GAME_LOGIC_H

#include <stddef.h>

#define NUM_PILES 5

typedef struct {
    int piles[NUM_PILES];  // 5 piles, like [1,3,5,7,9]
} Board;

/* Initialize board to [1, 3, 5, 7, 9]. */
void init_board(Board *b);

/*
 * Check if removing `count` stones from pile index `pile`
 * is a legal Nim move.
 * Returns 1 if valid, 0 if invalid.
 */
int is_valid_move(const Board *b, int pile, int count);

/*
 * Apply a move (assumes it is valid).
 */
void apply_move(Board *b, int pile, int count);

/*
 * Return 1 if game is over (all piles empty), else 0.
 */
int is_game_over(const Board *b);

/*
 * Debug helper: print board to stdout.
 */
void print_board(const Board *b);

void board_to_string(const Board *b, char *buf, size_t buf_size);


#endif
