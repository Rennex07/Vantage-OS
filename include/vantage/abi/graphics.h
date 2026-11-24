#pragma once
#include <vantage/abi/text.h>

/* Display mode queries return the active layout. Changes return zero when
 * saved, DISPLAY_MODE_VOLATILE when applied for this boot, or a negative error. */
enum { DISPLAY_MODE_CURRENT, DISPLAY_MODE_HORIZONTAL, DISPLAY_MODE_PORTRAIT };
enum { DISPLAY_MODE_ERROR = -1, DISPLAY_MODE_VOLATILE = 1 };

#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

struct circle_args {
    int x;
    int y;
    int r;
};

/* Bounded pixel-coordinate UI primitive; label is inline, not a user pointer. */
typedef struct {
    uint32_t x, y, width, height, radius;
    uint32_t foreground, background;
    uint32_t text_scale; /* 0/1: native 8x16, 2: double size. */
    char label[8];
} CanvasButton;

enum { CANVAS_BLUR_NONE, CANVAS_BLUR_SOFT, CANVAS_BLUR_STRONG, CANVAS_BLUR_HEAVY,
       CANVAS_BLUR_FROSTED };
enum { CANVAS_RIM_NONE, CANVAS_RIM_SOFT, CANVAS_RIM_FROSTED };

/* Sample the current canvas behind a rounded rectangle, optionally blur it,
 * blend a tint over it, and add a translucent rim. Draw foreground afterward. */
typedef struct {
    uint32_t x, y, width, height, radius;
    uint32_t blur, tint, opacity, rim;
} CanvasGlass;

enum {
    CANVAS_OVERLAY_TEXT, CANVAS_OVERLAY_ICON, CANVAS_OVERLAY_ICON_LARGE,
    CANVAS_OVERLAY_ICON_JUMBO, CANVAS_OVERLAY_SYMBOL
};
enum {
    CANVAS_SYMBOL_CONSOLE, CANVAS_SYMBOL_FILES, CANVAS_SYMBOL_WIFI, CANVAS_SYMBOL_BT,
    CANVAS_SYMBOL_PEAK, CANVAS_SYMBOL_USB, CANVAS_SYMBOL_DOWN, CANVAS_SYMBOL_WORDMARK,
    CANVAS_SYMBOL_COUNT
};

typedef struct {
    uint32_t x, y, foreground, kind;
    union {
        char text[48];
        uint16_t icon[16]; /* 16x16 mask, bit 0 at the left edge. */
        struct { uint32_t id, scale; } symbol; /* Built-in outline, scales 1..3. */
    };
} CanvasOverlay;

typedef struct {
    uint32_t x, y, width, height;
} CanvasRect;

enum { CANVAS_MOTION_CAPTURE_HOME, CANVAS_MOTION_CAPTURE_PANEL,
       CANVAS_MOTION_DRAW, CANVAS_MOTION_SLIDE,
       CANVAS_MOTION_CAPTURE_WORKSPACE, CANVAS_MOTION_DRAW_WORKSPACE };
enum { CANVAS_WORKSPACE_COUNT = 3, CANVAS_WORKSPACE_WALLPAPER = CANVAS_WORKSPACE_COUNT,
       CANVAS_WORKSPACE_FULL_FRAME };

/* Captures use the current draw surface. DRAW reveals the panel at its native
 * scale, clipped by the moving destination shape. All alpha fields use 0..256.
 * SLIDE joins the two full scenes using content_dx as signed travel in pixels.
 * CAPTURE_WORKSPACE saves a thumbnail in workspace. DRAW_WORKSPACE scales a
 * thumbnail (or the full home snapshot) into destination using surface_alpha
 * and clipping signed horizontal travel from content_dx. */
typedef struct {
    uint32_t operation;
    CanvasRect source, destination;
    union { uint32_t layer_alpha, workspace; };
    uint32_t backdrop_alpha, surface_alpha, radius, tint;
    int32_t content_dx, content_dy;
} CanvasMotion;
