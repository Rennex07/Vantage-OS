#include <vantage/kernel/canvas.h>
#include <vantage/kernel/platform.h>
#include "blend.h"
#include "raster_batch.h"
#include "rounded.h"

#include <vantage/platform/pi4/io.h>
#ifndef VANTAGE_SIM
#include <vantage/platform/pi4/display.h>
#endif
#include "../../drivers/video/font8x16.h"

extern const uint8_t vantage_contours[480 * 800], vantage_contours_landscape[800 * 480];
extern const uint32_t vantage_contours_palette[256], vantage_contours_landscape_palette[256];

static uint32_t canvasWidth;
static uint32_t canvasHeight;
static uint32_t canvasColor = 0x00FFFFFF;

static void draw_glyph(uint32_t x, uint32_t y, uint32_t c, uint32_t scale) {
    if (c < 32 || c > 126) c = '?';
#ifdef VANTAGE_SIM
    if (sim_draw_glyph(x, y, c, scale, canvasColor)) return;
#endif
    for (uint32_t row = 0; row < TEXT_CELL_HEIGHT; row++) {
        uint32_t bits = font8x16[c - 32][row];
        for (uint32_t bit = 0; bit < TEXT_CELL_WIDTH;) {
            uint32_t start = bit;
            if (!(bits & (1U << bit))) { bit++; continue; }
            while (bit < TEXT_CELL_WIDTH && (bits & (1U << bit))) bit++;
            fill_rect(x + start * scale, y + row * scale, (bit - start) * scale, scale, canvasColor);
        }
    }
}

static void plot(int x, int y) {
    if (x < 0 || y < 0 || x >= (int)canvasWidth || y >= (int)canvasHeight) {
        return;
    }
    put_pixel(x, y, canvasColor);
}

static void hline(int x0, int x1, int y) {
    if (x0 > x1) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y < 0 || y >= (int)canvasHeight || x1 < 0 || x0 >= (int)canvasWidth) {
        return;
    }
    if (x0 < 0) {
        x0 = 0;
    }
    if (x1 >= (int)canvasWidth) {
        x1 = canvasWidth - 1;
    }
    fill_rect(x0, y, x1 - x0 + 1, 1, canvasColor);
}

void canvas_init(uint32_t width, uint32_t height) {
    canvasWidth = width;
    canvasHeight = height;
#ifdef VANTAGE_SIM
    fb_init(width, height);
#else
    fb_set_landscape(width > height);
    fb_init(800, 480);
#endif

    uart_writeText("[OK] Vantage graphics driver...\n");
}

uint32_t canvas_resize(uint32_t width, uint32_t height) {
    if (!fb_resize_canvas(width, height)) return 0;
    canvasWidth = width;
    canvasHeight = height;
    return 1;
}

void canvas_set_color(uint32_t color) {
    canvasColor = color;
}

void canvas_clear(void) {
    fill_rect(0, 0, canvasWidth, canvasHeight, canvasColor);
}

void canvas_line(int x0, int y0, int x1, int y1) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    while (1) {
        plot(x0, y0);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void canvas_rect(int x, int y, int w, int h) {
    canvas_line(x, y, x + w - 1, y);
    canvas_line(x, y + h - 1, x + w - 1, y + h - 1);
    canvas_line(x, y, x, y + h - 1);
    canvas_line(x + w - 1, y, x + w - 1, y + h - 1);
}

void canvas_fill_rect(int x, int y, int w, int h) {
    int x1 = x + w;
    int y1 = y + h;

    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    if (x1 > (int)canvasWidth) {
        x1 = canvasWidth;
    }
    if (y1 > (int)canvasHeight) {
        y1 = canvasHeight;
    }
    if (x1 <= x || y1 <= y) {
        return;
    }
    fill_rect(x, y, x1 - x, y1 - y, canvasColor);
}

void canvas_circle(int cx, int cy, int r) {
    int x = r;
    int y = 0;
    int err = 1 - r;

    while (x >= y) {
        plot(cx + x, cy + y);
        plot(cx - x, cy + y);
        plot(cx + x, cy - y);
        plot(cx - x, cy - y);
        plot(cx + y, cy + x);
        plot(cx - y, cy + x);
        plot(cx + y, cy - x);
        plot(cx - y, cy - x);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void canvas_fill_circle(int cx, int cy, int r) {
    int x = r;
    int y = 0;
    int err = 1 - r;

    while (x >= y) {
        hline(cx - x, cx + x, cy + y);
        hline(cx - x, cx + x, cy - y);
        hline(cx - y, cx + y, cy + x);
        hline(cx - y, cx + y, cy - x);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void canvas_present(void) {
    fb_swap();
}

uint32_t canvas_text_columns(void) { return canvasWidth / TEXT_CELL_WIDTH; }
uint32_t canvas_text_rows(void) { return canvasHeight / TEXT_CELL_HEIGHT; }

uint32_t canvas_text_row_at(uint32_t x, const TextRow* row) {
    uint32_t i, old_color = canvasColor;
    uint32_t top;
    if (!row || row->row >= canvas_text_rows() || row->length > TEXT_MAX_COLUMNS ||
        x >= canvasWidth || row->length > (canvasWidth - x) / TEXT_CELL_WIDTH ||
        (row->cursor != TEXT_NO_CURSOR && row->cursor >= row->length)) return 0;
    top = row->row * TEXT_CELL_HEIGHT;
    if (row->background != TEXT_TRANSPARENT_BACKGROUND) {
        canvas_set_color(row->background);
        fill_rect(x, top, row->length * TEXT_CELL_WIDTH, TEXT_CELL_HEIGHT, canvasColor);
    }
    canvas_set_color(row->foreground);
    for (i = 0; i < row->length; i++)
        draw_glyph(x + i * TEXT_CELL_WIDTH, top, (uint8_t)row->text[i], 1);
    if (row->cursor != TEXT_NO_CURSOR)
        fill_rect(x + row->cursor * TEXT_CELL_WIDTH, top + TEXT_CELL_HEIGHT - 2,
                  TEXT_CELL_WIDTH, 2, canvasColor);
    canvasColor = old_color;
    return 1;
}

uint32_t canvas_text_row(const TextRow* row) { return canvas_text_row_at(0, row); }

#ifdef VANTAGE_SIM
static void draw_hd_button_face(const CanvasButton* b, uint32_t scale) {
    if (!b->radius) {
        fill_rect(b->x, b->y, b->width, b->height, b->background);
        return;
    }
    CanvasRaster canvas = fb_canvas_raster();
    uint32_t width = b->width * scale, height = b->height * scale;
    uint32_t* start = canvas.origin + b->y * scale * canvas.width + b->x * scale;
    for (uint32_t y = 0; y < height; y++) {
        uint32_t* row = start + y * canvas.width;
        for (uint32_t x = 0; x < width; x++) {
            uint32_t coverage = rounded_coverage(x, y, width, height, b->radius * scale);
            if (coverage) row[x] = blend_rgb(row[x], b->background, coverage);
        }
    }
}
#endif

static void draw_button_face(const CanvasButton* b) {
#ifdef VANTAGE_SIM
    uint32_t density = fb_canvas_scale();
    if (density > 1) {
        draw_hd_button_face(b, density);
        return;
    }
#endif
    canvas_set_color(b->background);
    for (uint32_t y = 0; y < b->height; y++) {
        uint32_t inset = 0;
        uint32_t edge = y < b->height / 2 ? y : b->height - 1 - y;
        if (edge < b->radius) {
            uint32_t dy = b->radius - 1 - edge;
            while (inset < b->radius) {
                uint32_t dx = b->radius - 1 - inset;
                if (dx * dx + dy * dy <= (b->radius - 1) * (b->radius - 1)) break;
                inset++;
            }
        }
        canvas_fill_rect((int)(b->x + inset), (int)(b->y + y), (int)(b->width - 2 * inset), 1);
    }
}

uint32_t canvas_button(const CanvasButton* b) {
    uint32_t length = 0, old_color = canvasColor;
    uint32_t scale;
    if (!b || !b->width || !b->height || b->x >= canvasWidth || b->y >= canvasHeight ||
        b->width > canvasWidth - b->x || b->height > canvasHeight - b->y ||
        b->radius > 16 || b->radius > b->width / 2 || b->radius > b->height / 2 ||
        b->text_scale > 2) return 0;
    scale = b->text_scale ? b->text_scale : 1;
    while (length < sizeof(b->label) && b->label[length]) length++;
    if (length == sizeof(b->label) || length * TEXT_CELL_WIDTH * scale > b->width ||
        (length && b->height < TEXT_CELL_HEIGHT * scale)) return 0;
    draw_button_face(b);
    if (length) {
        canvas_set_color(b->foreground);
        uint32_t text_x = b->x + (b->width - length * TEXT_CELL_WIDTH * scale) / 2;
        uint32_t text_y = b->y + (b->height - TEXT_CELL_HEIGHT * scale) / 2;
        for (uint32_t i = 0; i < length; i++)
            draw_glyph(text_x + i * TEXT_CELL_WIDTH * scale, text_y, (uint8_t)b->label[i], scale);
    }
    canvasColor = old_color;
    return 1;
}

typedef struct {
    CanvasRaster canvas;
    const uint8_t* wallpaper;
    const uint32_t* palette;
} Wallpaper;

static void wallpaper_rows(unsigned int part, unsigned int parts, void* context) {
    const Wallpaper* job = context;
    CanvasRaster canvas = job->canvas;
    uint32_t scale = fb_canvas_scale(), width = canvas.width / scale;
    uint32_t first = canvas.height * part / parts, end = canvas.height * (part + 1) / parts;
    for (uint32_t y = first; y < end; y++) {
        for (uint32_t x = 0; x < canvas.width; x++) {
            uint32_t index = (y / scale) * width + x / scale;
            canvas.origin[(int32_t)x * canvas.step_x + (int32_t)y * canvas.step_y] =
                job->palette[job->wallpaper[index]];
        }
    }
}

uint32_t canvas_wallpaper_color(uint32_t color) {
    uint32_t red = (color >> 16) & 255U, green = (color >> 8) & 255U, blue = color & 255U;
    uint32_t cool = RGB((3 * red + green) / 8, (3 * green + blue) / 5, blue);
    uint32_t warm = RGB(red, (3 * green + red) / 4, 3 * blue / 4);
    /* Keep the warm rings distinct from the navy shadows. */
    uint32_t warmth = red > blue ? (red - blue) * 6 : 0;
    return blend_rgb(cool, warm, warmth < 256 ? warmth : 256);
}

uint32_t canvas_wallpaper(void) {
#ifdef VANTAGE_SIM
    if (sim_draw_wallpaper()) return 1;
#endif
    CanvasRaster canvas = fb_canvas_raster();
    if (!canvas.origin) return 0;
    uint32_t scale = fb_canvas_scale();
    uint32_t palette[256];
    const uint32_t* original;
    Wallpaper job = { .canvas = canvas, .palette = palette };
    if (canvas.width == 800 * scale && canvas.height == 480 * scale) {
        job.wallpaper = vantage_contours_landscape;
        original = vantage_contours_landscape_palette;
    } else if (canvas.width == 480 * scale && canvas.height == 800 * scale) {
        job.wallpaper = vantage_contours;
        original = vantage_contours_palette;
    } else return 0;
    for (uint32_t i = 0; i < 256; i++) palette[i] = canvas_wallpaper_color(original[i]);
    fb_canvas_changed();
    raster_batch(canvas.width * canvas.height, wallpaper_rows, &job);
    return 1;
}

/* Artwork uses round-ended strokes at two units per logical pixel. */
typedef struct { uint8_t x0, y0, x1, y1; } Stroke;
static const Stroke console_strokes[] = {
    {3, 6, 29, 6}, {29, 6, 29, 26}, {29, 26, 3, 26}, {3, 26, 3, 6},
    {9, 12, 14, 16}, {14, 16, 9, 20}, {17, 20, 23, 20}
};
static const Stroke files_strokes[] = {
    {3, 25, 3, 8}, {3, 8, 12, 8}, {12, 8, 16, 12}, {16, 12, 29, 12},
    {29, 12, 29, 25}, {29, 25, 3, 25}, {3, 15, 29, 15}
};
static const Stroke wifi_strokes[] = {
    {3, 12, 9, 8}, {9, 8, 16, 7}, {16, 7, 23, 8}, {23, 8, 29, 12},
    {7, 17, 11, 14}, {11, 14, 16, 13}, {16, 13, 21, 14}, {21, 14, 25, 17},
    {12, 21, 16, 19}, {16, 19, 20, 21}, {16, 25, 16, 25}
};
static const Stroke bt_strokes[] = {
    {16, 3, 16, 29}, {16, 3, 23, 10}, {23, 10, 8, 23},
    {8, 9, 23, 22}, {23, 22, 16, 29}
};
static const Stroke peak_strokes[] = {
    {3, 24, 13, 9}, {13, 9, 20, 19}, {20, 19, 24, 13}, {24, 13, 29, 24},
    {3, 24, 29, 24}
};
static const Stroke usb_strokes[] = {
    {16, 27, 16, 6}, {12, 10, 16, 6}, {16, 6, 20, 10},
    {16, 22, 9, 17}, {9, 17, 9, 13},
    {16, 22, 23, 17}, {23, 17, 23, 12}, {22, 12, 24, 12}, {15, 27, 17, 27}
};
static const Stroke down_strokes[] = { {8, 13, 16, 21}, {16, 21, 24, 13} };
static const Stroke wordmark_strokes[] = {
    {4, 8, 11, 24}, {11, 24, 18, 8},
    {24, 24, 31, 8}, {31, 8, 38, 24}, {27, 18, 35, 18},
    {44, 24, 44, 8}, {44, 8, 58, 24}, {58, 24, 58, 8},
    {64, 8, 78, 8}, {71, 8, 71, 24},
    {84, 24, 91, 8}, {91, 8, 98, 24}, {87, 18, 95, 18},
    {118, 8, 108, 8}, {108, 8, 104, 12}, {104, 12, 104, 20},
    {104, 20, 108, 24}, {108, 24, 118, 24}, {118, 24, 118, 16}, {118, 16, 112, 16},
    {137, 8, 124, 8}, {124, 8, 124, 24}, {124, 16, 134, 16}, {124, 24, 137, 24}
};

#define SYMBOL(strokes) { strokes, sizeof(strokes) / sizeof(strokes[0]), 16, 38 }
static const struct { const Stroke* strokes; uint32_t count; uint8_t width, weight; } symbols[CANVAS_SYMBOL_COUNT] = {
    SYMBOL(console_strokes), SYMBOL(files_strokes), SYMBOL(wifi_strokes), SYMBOL(bt_strokes),
    SYMBOL(peak_strokes), SYMBOL(usb_strokes), SYMBOL(down_strokes),
    { wordmark_strokes, sizeof(wordmark_strokes) / sizeof(wordmark_strokes[0]), 71, 54 }
};
#undef SYMBOL

static uint32_t stroke_distance(const Stroke* stroke, int32_t x, int32_t y) {
    int32_t dx = ((int32_t)stroke->x1 - stroke->x0) * 32;
    int32_t dy = ((int32_t)stroke->y1 - stroke->y0) * 32;
    int32_t px = x - stroke->x0 * 32, py = y - stroke->y0 * 32;
    int32_t length = dx * dx + dy * dy;
    int32_t dot = px * dx + py * dy;
    if (dot > 0 && length) {
        if (dot > length) dot = length;
        px -= dx * dot / length;
        py -= dy * dot / length;
    }
    return (uint32_t)(px * px + py * py);
}

static uint32_t draw_symbol(const CanvasOverlay* overlay) {
    uint32_t scale = overlay->symbol.scale, id = overlay->symbol.id;
    if (!scale || scale > 3 || id >= CANVAS_SYMBOL_COUNT ||
        symbols[id].width * scale > canvasWidth - overlay->x ||
        16 * scale > canvasHeight - overlay->y) return 0;
    CanvasRaster canvas = fb_canvas_raster();
    if (!canvas.origin) return 0;
    uint32_t density = fb_canvas_scale(), size = 16 * scale * density;
    uint32_t width = symbols[id].width * scale * density;
    int32_t edge = (int32_t)(512 / size);
    int32_t weight = symbols[id].weight;
    uint32_t inner = (uint32_t)((weight - edge) * (weight - edge));
    uint32_t outer = (uint32_t)((weight + edge) * (weight + edge));
    fb_canvas_changed();
    uint32_t* start = canvas.origin + (int32_t)(overlay->x * density) * canvas.step_x +
                      (int32_t)(overlay->y * density) * canvas.step_y;
    for (uint32_t y = 0; y < size; y++) {
        uint32_t* row = start + (int32_t)y * canvas.step_y;
        int32_t py = (int32_t)((y * 1024 + 512) / size);
        for (uint32_t x = 0; x < width; x++) {
            int32_t px = (int32_t)((x * 1024 + 512) / size);
            uint32_t distance = outer;
            for (uint32_t i = 0; i < symbols[id].count; i++) {
                uint32_t candidate = stroke_distance(&symbols[id].strokes[i], px, py);
                if (candidate < distance) distance = candidate;
                if (distance <= inner) break;
            }
            if (distance == outer) continue;
            uint32_t alpha = distance <= inner ? 256 : (outer - distance) * 256 / (outer - inner);
            uint32_t* pixel = row + (int32_t)x * canvas.step_x;
            *pixel = blend_rgb(*pixel, overlay->foreground, alpha);
        }
    }
    return 1;
}

uint32_t canvas_overlay(const CanvasOverlay* overlay) {
    if (!overlay || overlay->kind > CANVAS_OVERLAY_SYMBOL ||
        overlay->x >= canvasWidth || overlay->y >= canvasHeight) return 0;
    if (overlay->kind == CANVAS_OVERLAY_SYMBOL) return draw_symbol(overlay);
    uint32_t scale = overlay->kind == CANVAS_OVERLAY_TEXT ? 1 : overlay->kind;
    uint32_t width = 16 * scale, length = 0;
    if (overlay->kind == CANVAS_OVERLAY_TEXT) {
        while (length < sizeof(overlay->text) && overlay->text[length]) length++;
        if (length == sizeof(overlay->text)) return 0;
        width = length * TEXT_CELL_WIDTH;
    }
    if (width > canvasWidth - overlay->x || TEXT_CELL_HEIGHT * scale > canvasHeight - overlay->y) return 0;

    uint32_t previous = canvasColor;
    canvas_set_color(overlay->foreground);
    if (overlay->kind == CANVAS_OVERLAY_TEXT) {
        for (uint32_t i = 0; i < length; i++)
            draw_glyph(overlay->x + i * TEXT_CELL_WIDTH, overlay->y, (uint8_t)overlay->text[i], 1);
    } else {
        for (uint32_t y = 0; y < TEXT_CELL_HEIGHT; y++) {
            for (uint32_t x = 0; x < 16; x++)
                if (overlay->icon[y] & (1U << x))
                    canvas_fill_rect((int)(overlay->x + x * scale), (int)(overlay->y + y * scale),
                                     (int)scale, (int)scale);
        }
    }
    canvasColor = previous;
    return 1;
}
