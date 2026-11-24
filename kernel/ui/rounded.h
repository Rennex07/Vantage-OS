#pragma once
#include <vantage/base.h>

/* Coverage of a pixel centered in a rounded rectangle. Radius is in raster
 * pixels. The corner distance uses half-pixel integer units. */
static inline uint32_t rounded_coverage(uint32_t x, uint32_t y, uint32_t width,
                                        uint32_t height, uint32_t radius) {
    if (x >= radius && x < width - radius) return 256;
    if (y >= radius && y < height - radius) return 256;
    uint32_t horizontal = x < width / 2 ? x : width - 1 - x;
    uint32_t vertical = y < height / 2 ? y : height - 1 - y;
    uint32_t diameter = 2 * radius;
    uint32_t dx = diameter - 2 * horizontal - 1, dy = diameter - 2 * vertical - 1;
    uint32_t distance = dx * dx + dy * dy;
    uint32_t inner = (diameter - 1) * (diameter - 1);
    uint32_t outer = (diameter + 1) * (diameter + 1);
    if (distance <= inner) return 256;
    if (distance >= outer) return 0;
    return (outer - distance) * 256 / (outer - inner);
}
