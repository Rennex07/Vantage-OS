#include <vantage/kernel/window_manager.h>
#include <vantage/kernel/events.h>
#include <vantage/kernel/platform.h>
#ifndef VANTAGE_SIM
#include <vantage/kernel/files.h>
#if VANTAGE_USB
#include <vantage/platform/pi4/usb_input.h>
#endif
#endif

#define EDGE_ZONE 100
#define MIN_HEIGHT 200
#define DRAG_IDLE 0
#define DRAG_IGNORE 1
#define DRAG_ACTIVE 2

static uint32_t touchStatus;
static uint32_t display_mode;

#ifndef VANTAGE_SIM
static const char display_mode_path[] = "/ram/.display-mode";
static const uint64_t display_mode_owner = (uint64_t)-1;
#endif

void env_Init(uint32_t width, uint32_t height) {
    display_mode = width > height ? DISPLAY_MODE_HORIZONTAL : DISPLAY_MODE_PORTRAIT;
    canvas_init(width, height);
#ifndef VANTAGE_SIM
    touch_set_landscape(width > height);
#endif
    touchStatus = touch_init();
}

static int apply_display_mode(uint32_t mode) {
    if (mode == display_mode) return 1;
    uint32_t wide = mode == DISPLAY_MODE_HORIZONTAL;
    uint32_t width = wide ? 800 : 480, height = wide ? 480 : 800;
    if (!canvas_resize(width, height)) return 0;
#ifndef VANTAGE_SIM
    touch_set_landscape(wide);
#if VANTAGE_USB
    pi4_usb_input_resize((int)width, (int)height);
#endif
#endif
    event_discard_touch();
    display_mode = mode;
    return 1;
}

#ifndef VANTAGE_SIM
void env_restore_display_mode(void) {
    int64_t handle = files_open(display_mode_owner, display_mode_path, FILE_READ);
    if (handle < 0) return;
    uint8_t stored;
    int length = files_read(display_mode_owner, (uint64_t)handle, &stored, sizeof(stored));
    files_close(display_mode_owner, (uint64_t)handle);
    if (length == sizeof(stored) && (stored == DISPLAY_MODE_HORIZONTAL || stored == DISPLAY_MODE_PORTRAIT))
        apply_display_mode(stored);
}
#endif

int env_display_mode(uint64_t mode) {
    if (mode == DISPLAY_MODE_CURRENT) return (int)display_mode;
    if ((mode != DISPLAY_MODE_HORIZONTAL && mode != DISPLAY_MODE_PORTRAIT) ||
        !apply_display_mode((uint32_t)mode)) return DISPLAY_MODE_ERROR;
#ifdef VANTAGE_SIM
    return sim_save_display_mode((uint32_t)mode) ? 0 : DISPLAY_MODE_VOLATILE;
#else
    int64_t handle = files_open(display_mode_owner, display_mode_path, FILE_WRITE | FILE_CREATE);
    if (handle < 0) return DISPLAY_MODE_VOLATILE;
    uint8_t stored = (uint8_t)mode;
    int length = files_write(display_mode_owner, (uint64_t)handle, &stored, sizeof(stored));
    int closed = files_close(display_mode_owner, (uint64_t)handle);
    return length == sizeof(stored) && !closed ? 0 : DISPLAY_MODE_VOLATILE;
#endif
}

void env_DrawWindow(Window* window) {
    canvas_set_color(window->bgColor);
    canvas_fill_rect(window->x, window->y, window->w, window->h);
}

void env_ListenTouch(Window* window, const TouchEvent* event) {
    int tx = event->x;
    int ty = event->y;

    if (event->type == TOUCH_EVENT_UP) {
        if (window->dragState == DRAG_ACTIVE) {
            window->x = window->fullX;
            window->y = window->fullY;
            window->w = window->fullW;
            window->h = window->fullH;
        }
        window->dragState = DRAG_IDLE;
        return;
    }

    if (event->type == TOUCH_EVENT_DOWN && window->dragState == DRAG_IDLE) {
        int inside = tx >= window->x && tx < window->x + window->w;
        int inZone = ty >= window->y + window->h - EDGE_ZONE && ty < window->y + window->h;

        if (inside && inZone) {
            window->dragState = DRAG_ACTIVE;
            window->fullX = window->x;
            window->fullY = window->y;
            window->fullW = window->w;
            window->fullH = window->h;
            window->startTouchY = ty;
            window->grabX = (tx - window->x) * 1000 / window->w;
            window->grabY = (ty - window->y) * 1000 / window->h;
        } else {
            window->dragState = DRAG_IGNORE;
        }
        return;
    }

    if (event->type == TOUCH_EVENT_MOVE && window->dragState == DRAG_ACTIVE) {
        int distance = window->startTouchY - ty;
        int maxDistance = window->fullH - MIN_HEIGHT;

        if (distance < 0) {
            distance = 0;
        }
        if (distance > maxDistance) {
            distance = maxDistance;
        }

        window->h = window->fullH - distance;
        window->w = window->fullW - distance / 2;
        window->x = tx - window->grabX * window->w / 1000;
        window->y = ty - window->grabY * window->h / 1000;
    }
}
