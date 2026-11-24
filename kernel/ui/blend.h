#pragma once
#include <vantage/base.h>

static inline uint32_t blend_rgb(uint32_t background, uint32_t foreground, uint32_t alpha) {
    const uint32_t rb = 0x00ff00ffU, g = 0x0000ff00U;
    uint32_t keep = 256U - alpha;
    return ((((background & rb) * keep + (foreground & rb) * alpha) >> 8) & rb) |
           ((((background & g) * keep + (foreground & g) * alpha) >> 8) & g);
}
