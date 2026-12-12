#ifndef BALDA_BOARD_MASKS_H
#define BALDA_BOARD_MASKS_H

#include "game.h"
#include <stdint.h>

#if BOARD_SIZE < 1 || BOARD_SIZE > 5
#error "Board cell masks require a square board with 1 to 5 rows."
#endif

#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
#include <intrin.h>
#define BALDA_MASK_INLINE static __inline
#else
#define BALDA_MASK_INLINE static inline
#endif

typedef uint32_t BoardCellMask;

#define BALDA_ALL_CELLS (UINT32_MAX >> (32 - BOARD_SIZE * BOARD_SIZE))
#define BALDA_FIRST_COLUMN (BALDA_ALL_CELLS / ((UINT32_C(1) << BOARD_SIZE) - 1))
#define BALDA_LAST_COLUMN (BALDA_FIRST_COLUMN << (BOARD_SIZE - 1))

/* Always read the supplied position, including simulated Hard positions. */
BALDA_MASK_INLINE BoardCellMask boardOccupiedMask(
    const struct Cell position[BOARD_SIZE][BOARD_SIZE]) {
    BoardCellMask occupied = 0;
    BoardCellMask bit = UINT32_C(1);
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (position[row][col].letter != 0) occupied |= bit;
            bit <<= 1;
        }
    }
    return occupied;
}

BALDA_MASK_INLINE BoardCellMask boardLegalMaskFromOccupied(BoardCellMask occupied) {
    occupied &= BALDA_ALL_CELLS;
    BoardCellMask adjacent = (occupied << BOARD_SIZE) | (occupied >> BOARD_SIZE) |
        ((occupied & ~BALDA_FIRST_COLUMN) >> 1) |
        ((occupied & ~BALDA_LAST_COLUMN) << 1);
    return adjacent & ~occupied & BALDA_ALL_CELLS;
}

BALDA_MASK_INLINE BoardCellMask boardLegalCellMask(
    const struct Cell position[BOARD_SIZE][BOARD_SIZE]) {
    return boardLegalMaskFromOccupied(boardOccupiedMask(position));
}

/* Ascending bit positions preserve row-major order. Empty input is safe. */
BALDA_MASK_INLINE int boardTakeFirstCell(BoardCellMask* cells) {
    BoardCellMask remaining = *cells;
    if (remaining == 0) return -1;
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    unsigned long index;
    _BitScanForward(&index, (unsigned long)remaining);
#else
    unsigned long index = 0;
    BoardCellMask scan = remaining;
    while ((scan & UINT32_C(1)) == 0) {scan >>= 1; index++;}
#endif
    *cells = remaining & (remaining - UINT32_C(1));
    return (int)index;
}

#undef BALDA_MASK_INLINE
#endif
