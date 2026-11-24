#pragma once
#include <vantage/base.h>

#define TEXT_CELL_WIDTH 8U
#define TEXT_CELL_HEIGHT 16U
#define TEXT_MAX_COLUMNS 96U
#define TEXT_TRANSPARENT_BACKGROUND 0x01000000U
#define TEXT_NO_CURSOR (~0U)

/* Fixed-size syscall payload: no nested user pointers. Coordinates are cells. */
typedef struct {
    uint32_t row;
    uint32_t length;
    uint32_t foreground;
    uint32_t background;
    uint32_t cursor;
    char text[TEXT_MAX_COLUMNS];
} TextRow;

/* The same text row with a pixel inset from the canvas's left edge. */
typedef struct {
    uint32_t x;
    TextRow row;
} TextRowAt;
