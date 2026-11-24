#include <vantage/kernel/canvas.h>
#include <vantage/kernel/platform.h>
#include "blend.h"
#include "raster_batch.h"
#include "rounded.h"

enum {
    KERNEL_RADIUS = 4,
    GRID_AXIS = 800 / 2 + 2 * KERNEL_RADIUS + 3,
    GRID_SIZE = GRID_AXIS * (480 / 2 + 2 * KERNEL_RADIUS + 3)
};

/* Core 0 owns the canvas and the scratch grid for the duration of the call. */
static uint32_t grid[GRID_SIZE];

static uint32_t* pixel(CanvasRaster canvas, uint32_t x, uint32_t y) {
    return canvas.origin + (int32_t)x * canvas.step_x + (int32_t)y * canvas.step_y;
}

static uint32_t clamp(int32_t coordinate, uint32_t length) {
    if (coordinate < 0) return 0;
    if ((uint32_t)coordinate >= length) return length - 1;
    return (uint32_t)coordinate;
}

static uint32_t sample(CanvasRaster canvas, int32_t x, int32_t y, uint32_t spacing) {
    int32_t offset = (int32_t)spacing / 3;
    uint32_t left = clamp(x - offset, canvas.width), right = clamp(x + offset, canvas.width);
    uint32_t top = clamp(y - offset, canvas.height), bottom = clamp(y + offset, canvas.height);
    return blend_rgb(blend_rgb(*pixel(canvas, left, top), *pixel(canvas, right, top), 128),
                     blend_rgb(*pixel(canvas, left, bottom), *pixel(canvas, right, bottom), 128), 128);
}

/* Separable binomial approximation of a Gaussian. Coarser sampling increases
 * the effective radius. Restore continuous color with bilinear interpolation. */
static void blur_line(uint32_t* start, uint32_t length, uint32_t stride) {
    static const uint16_t weights[] = { 1, 8, 28, 56, 70, 56, 28, 8, 1 };
    uint32_t line[GRID_AXIS];
    for (uint32_t i = 0; i < length; i++) line[i] = start[i * stride];
    for (uint32_t i = 0; i < length; i++) {
        uint32_t red = 0, green = 0, blue = 0;
        for (uint32_t j = 0; j < sizeof(weights) / sizeof(weights[0]); j++) {
            uint32_t color = line[clamp((int32_t)i + (int32_t)j - KERNEL_RADIUS, length)];
            red += ((color >> 16) & 255U) * weights[j];
            green += ((color >> 8) & 255U) * weights[j];
            blue += (color & 255U) * weights[j];
        }
        start[i * stride] = RGB((red + 128) >> 8, (green + 128) >> 8, (blue + 128) >> 8);
    }
}

typedef struct {
    CanvasRaster canvas;
    CanvasGlass glass;
    uint32_t columns, rows, spacing, scale;
} GlassJob;

static void glass_sample_rows(unsigned int part, unsigned int parts, void* context) {
    const GlassJob* job = context;
    const CanvasGlass* glass = &job->glass;
    uint32_t spacing = job->spacing, columns = job->columns;
    uint32_t first = job->rows * part / parts, end = job->rows * (part + 1) / parts;
    for (uint32_t row = first; row < end; row++) {
        int32_t y = (int32_t)glass->y + ((int32_t)row - KERNEL_RADIUS) * (int32_t)spacing;
        for (uint32_t column = 0; column < columns; column++) {
            int32_t x = (int32_t)glass->x + ((int32_t)column - KERNEL_RADIUS) * (int32_t)spacing;
            grid[row * columns + column] = sample(job->canvas, x, y, spacing);
        }
        blur_line(&grid[row * columns], columns, 1);
    }
}

static void glass_blur_columns(unsigned int part, unsigned int parts, void* context) {
    const GlassJob* job = context;
    uint32_t first = job->columns * part / parts, end = job->columns * (part + 1) / parts;
    for (uint32_t column = first; column < end; column++)
        blur_line(&grid[column], job->rows, job->columns);
}

static uint32_t blurred(uint32_t columns, uint32_t spacing, uint32_t x, uint32_t y) {
    uint32_t index = (KERNEL_RADIUS + y / spacing) * columns + KERNEL_RADIUS + x / spacing;
    uint32_t horizontal = (x % spacing) * 256 / spacing;
    uint32_t vertical = (y % spacing) * 256 / spacing;
    return blend_rgb(blend_rgb(grid[index], grid[index + 1], horizontal),
                     blend_rgb(grid[index + columns], grid[index + columns + 1], horizontal), vertical);
}

static uint32_t rim_coverage(const CanvasGlass* glass, uint32_t x, uint32_t y,
                            uint32_t outer, uint32_t border) {
    if (x < border || glass->width - 1 - x < border ||
        y < border || glass->height - 1 - y < border)
        return 256;
    uint32_t radius = glass->radius > border ? glass->radius - border : 0;
    uint32_t inner = rounded_coverage(x - border, y - border, glass->width - 2 * border,
                                      glass->height - 2 * border, radius);
    return inner < outer ? (outer - inner) * 256 / outer : 0;
}

static void glass_paint_rows(unsigned int part, unsigned int parts, void* context) {
    const GlassJob* job = context;
    const CanvasGlass* glass = &job->glass;
    uint32_t opacity = glass->opacity + (glass->opacity == 255);
    uint32_t frosted = glass->rim == CANVAS_RIM_FROSTED;
    uint32_t border = job->scale * (frosted ? 2 : 1);
    uint32_t first = glass->height * part / parts, stop = glass->height * (part + 1) / parts;
    for (uint32_t y = first; y < stop; y++) {
        /* Frost catches more diffuse light near the upper edge. */
        uint32_t sheen = glass->rim && glass->blur
            ? (frosted ? 44U : 29U) * (glass->height - 1 - y) / glass->height : 0;
        uint32_t rim = frosted ? 97U + 63U * (glass->height - 1 - y) / glass->height
                               : y < glass->height / 2 ? 76U : 31U;
        for (uint32_t x = 0; x < glass->width; x++) {
            uint32_t coverage = rounded_coverage(x, y, glass->width, glass->height, glass->radius);
            if (!coverage) continue;
            uint32_t* destination = pixel(job->canvas, glass->x + x, glass->y + y);
            uint32_t color = glass->blur ? blurred(job->columns, job->spacing, x, y) : *destination;
            color = blend_rgb(color, glass->tint, opacity);
            if (sheen) color = blend_rgb(color, RGB(248, 243, 255), sheen);
            if (glass->rim) {
                uint32_t edge = rim_coverage(glass, x, y, coverage, border);
                if (edge) color = blend_rgb(color, 0x00ffffffU, rim * edge / 256);
            }
            *destination = blend_rgb(*destination, color, coverage);
        }
    }
}

uint32_t canvas_glass(const CanvasGlass* glass) {
    if (!glass || !glass->width || !glass->height || glass->blur > CANVAS_BLUR_FROSTED ||
        glass->opacity > 255 || glass->rim > CANVAS_RIM_FROSTED || glass->radius > 64 ||
        glass->radius > glass->width / 2 || glass->radius > glass->height / 2) return 0;
    CanvasRaster canvas = fb_canvas_raster();
    uint32_t scale = fb_canvas_scale(), width = canvas.width / scale, height = canvas.height / scale;
    if (!canvas.origin || glass->x >= width || glass->y >= height ||
        glass->width > width - glass->x || glass->height > height - glass->y) return 0;

    GlassJob job = { .canvas = canvas, .glass = *glass, .scale = scale };
    job.glass.x *= scale;
    job.glass.y *= scale;
    job.glass.width *= scale;
    job.glass.height *= scale;
    job.glass.radius *= scale;
    if (glass->blur) {
        static const uint32_t sample_spacing[] = { 0, 4, 16, 27, 34 };
        job.spacing = sample_spacing[glass->blur] * scale;
        job.columns = job.glass.width / job.spacing + 2 * KERNEL_RADIUS + 2;
        job.rows = job.glass.height / job.spacing + 2 * KERNEL_RADIUS + 2;
        if (job.columns > GRID_AXIS || job.rows > GRID_AXIS || job.columns * job.rows > GRID_SIZE) return 0;
        raster_batch(job.columns * job.rows, glass_sample_rows, &job);
        raster_batch(job.columns * job.rows, glass_blur_columns, &job);
    }
    fb_canvas_changed();
    raster_batch(job.glass.width * job.glass.height, glass_paint_rows, &job);
    return 1;
}
