#include "game_logic.h"
#include <stdio.h>

void init_board(Board *b) {
    if (!b) return;
    b->piles[0] = 1;
    b->piles[1] = 3;
    b->piles[2] = 5;
    b->piles[3] = 7;
    b->piles[4] = 9;
}

int is_valid_move(const Board *b, int pile, int count) {
    if (!b) return 0;
    if (pile < 0 || pile >= NUM_PILES) return 0;
    if (count <= 0) return 0;
    if (b->piles[pile] < count) return 0;
    return 1;
}

void apply_move(Board *b, int pile, int count) {
    if (!b) return;
    if (!is_valid_move(b, pile, count)) return;
    b->piles[pile] -= count;
}

int is_game_over(const Board *b) {
    if (!b) return 0;
    for (int i = 0; i < NUM_PILES; i++) {
        if (b->piles[i] > 0) return 0;
    }
    return 1;
}

void print_board(const Board *b) {
    if (!b) return;
    printf("Board: ");
    for (int i = 0; i < NUM_PILES; i++) {
        printf("%d ", b->piles[i]);
    }
    printf("\n");
}

void board_to_string(const Board *b, char *buf, size_t buf_size) {
    if (!b || !buf || buf_size == 0) return;

    // Format: "1 3 5 7 9"
    int written = snprintf(buf, buf_size, "%d %d %d %d %d",
                           b->piles[0], b->piles[1], b->piles[2],
                           b->piles[3], b->piles[4]);

    if (written < 0 || (size_t)written >= buf_size) {
        // Truncated; not ideal, but good enough for now.
    }
}
