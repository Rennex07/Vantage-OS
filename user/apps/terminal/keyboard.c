#include "keyboard.h"
#include "desktop_palette.h"
#include <vantage/user.h>

#define KEYBOARD_ROWS 17U
#define KEYBOARD_WIDE_ROWS 10U
#define KEYBOARD_WIDE_WIDTH 664U
#define FIRST_LETTER_KEY 10U
#define KEYBOARD_KEYS 43U
#define NO_KEY KEYBOARD_KEYS
#define ALL_KEYS ((1ULL << KEYBOARD_KEYS) - 1)

enum { SHIFT = 29, DELETE = 37, CANCEL = 38, SYMBOLS = 39, SPACE = 40, ENTER = 42 };

static uint32_t keyboard_columns, keyboard_top, keyboard_shift, panel_dirty, landscape, desktop_palette;
static uint32_t symbols_enabled, symbols_active;
static uint64_t dirty_keys;
static uint32_t point_key[TOUCH_CONTACTS_MAX];
static uint32_t key_holders[KEYBOARD_KEYS];
static uint32_t repeat_time[KEYBOARD_KEYS], repeat_delay[KEYBOARD_KEYS];

static uint32_t keyboard_rows(void) { return landscape ? KEYBOARD_WIDE_ROWS : KEYBOARD_ROWS; }
static uint32_t keyboard_first_key(void) { return landscape ? FIRST_LETTER_KEY : 0; }
static uint64_t keyboard_all_keys(void) { return ALL_KEYS & (~0ULL << keyboard_first_key()); }

static CanvasRect keyboard_bounds(void) {
    uint32_t width = keyboard_columns * TEXT_CELL_WIDTH;
    uint32_t panel_width = landscape && width > KEYBOARD_WIDE_WIDTH ? KEYBOARD_WIDE_WIDTH : width;
    return (CanvasRect){(width - panel_width) / 2, keyboard_top * TEXT_CELL_HEIGHT,
                        panel_width, keyboard_rows() * TEXT_CELL_HEIGHT};
}

uint32_t keyboard_contains(const TouchEvent* touch) {
    if (!keyboard_columns) return 0;
    CanvasRect bounds = keyboard_bounds();
    return (uint32_t)touch->x - bounds.x < bounds.width &&
           (uint32_t)touch->y - bounds.y < bounds.height;
}

uint32_t keyboard_init(uint32_t columns, uint32_t rows) {
    keyboard_columns = keyboard_shift = 0;
    symbols_active = 0;
    dirty_keys = panel_dirty = 0;
    for (uint32_t id = 0; id < TOUCH_CONTACTS_MAX; id++) point_key[id] = NO_KEY;
    for (uint32_t key = 0; key < KEYBOARD_KEYS; key++) key_holders[key] = 0;
    landscape = columns > 60 && rows <= 30;
    desktop_palette = landscape;
    symbols_enabled = landscape;
    uint32_t panel_rows = keyboard_rows();
    if (columns < 50 || rows < panel_rows + 4) return rows;

    keyboard_columns = columns;
    keyboard_top = rows - panel_rows;
    panel_dirty = 1;
    dirty_keys = keyboard_all_keys();
    return keyboard_top;
}

void keyboard_use_desktop_palette(void) { desktop_palette = 1; }
void keyboard_enable_symbols(void) { symbols_enabled = 1; }

static char keyboard_character(uint32_t key) {
    char c;
    if (symbols_active && key < DELETE && key != SHIFT) {
        if (landscape) {
            if (key < 20) return (keyboard_shift ? "!@#$%^&*()" : "1234567890")[key - FIRST_LETTER_KEY];
            if (key < SHIFT) return (keyboard_shift ? "_+{}|:\"<>" : "-=[]\\;',.")[key - 20];
            return "/?`~@:_"[key - (SHIFT + 1)];
        }
        static const char symbols[] = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~0123";
        return symbols[key - (key > SHIFT)];
    }
    if (key < 10) return (keyboard_shift ? "!@#$%^&*()" : "1234567890")[key];
    if (key < 20) c = "qwertyuiop"[key - 10];
    else if (key < 29) c = "asdfghjkl"[key - 20];
    else if (key >= 30 && key <= 36) c = "zxcvbnm"[key - 30];
    else return key == 39 ? (keyboard_shift ? '/' : ',') : key == 41 ? '.' : ' ';
    if (keyboard_shift && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return c;
}

/* Layout units keep rendering and hit testing identical at any supported width. */
static CanvasButton keyboard_button(uint32_t key) {
    CanvasButton b = {0};
    CanvasRect panel = keyboard_bounds();
    uint32_t row, left, right, width = panel.width;
    const char* label = NULL;
    if (key < 20) { row = key / 10; left = (key % 10) * 100; right = left + 100; }
    else if (key < 29) { row = 2; left = 50 + (key - 20) * 100; right = left + 100; }
    else if (key < 38) {
        row = 3;
        if (key == 29) { left = 0; right = 140; label = "Shift"; }
        else if (key == 37) { left = 840; right = 1000; label = "Del"; }
        else { left = 140 + (key - 30) * 100; right = left + 100; }
    } else {
        const uint32_t edges[] = {0, 150, 250, 700, 800, 1000};
        row = 4; left = edges[key - 38]; right = edges[key - 37];
        if (key == 38) label = "Cancel";
        else if (key == SYMBOLS && symbols_enabled) label = symbols_active ? "ABC" : landscape ? "123" : "Sym";
        else if (key == 40) label = "Space";
        else if (key == 42) label = "Enter";
    }
    b.x = panel.x + 8 + left * (width - 16) / 1000 + 3;
    b.width = (right * (width - 16) / 1000) - (left * (width - 16) / 1000) - 6;
    b.y = panel.y + (landscape ? 6 + (row - 1) * 38 : 12 + row * 50);
    b.height = landscape ? 34 : 42;
    b.radius = 7;
    b.text_scale = label ? 1 : 2;
    b.foreground = RGB(232, 238, 248);
    b.background = key == 42 ? RGB(40, 105, 205) : key == 29 || key >= 37 ? RGB(49, 61, 80) : RGB(63, 76, 96);
    if (key == 29 && keyboard_shift) b.background = RGB(40, 105, 205);
    if (key_holders[key]) b.background = RGB(83, 148, 236);
    if (landscape) {
        b.foreground = DESKTOP_TEXT;
        b.background = key == ENTER ? DESKTOP_ACTIVE : label ? DESKTOP_CONTROL : RGB(25, 41, 69);
        if ((key == SHIFT && keyboard_shift) || key_holders[key]) b.background = RGB(66, 98, 153);
    } else if (desktop_palette) {
        b.foreground = DESKTOP_TEXT;
        b.background = key == ENTER || (key == SHIFT && keyboard_shift) ? DESKTOP_ACTIVE :
                       key == SHIFT || key >= DELETE ? DESKTOP_CONTROL : RGB(25, 41, 69);
        if (key_holders[key]) b.background = RGB(66, 98, 153);
    }
    if (label) { uint32_t i = 0; while (label[i] && i < sizeof(b.label) - 1) { b.label[i] = label[i]; i++; } }
    else b.label[0] = keyboard_character(key);
    if (key == 37 || key == 40 || (key == 42 && b.width >= 80)) b.text_scale = 2;
    if (landscape) b.text_scale = 1;
    return b;
}

static uint32_t keyboard_hit(int x, int y) {
    uint32_t key;
    if (x < 0 || y < 0) return NO_KEY;
    for (key = keyboard_first_key(); key < KEYBOARD_KEYS; key++) {
        CanvasButton b = keyboard_button(key);
        if ((uint32_t)x >= b.x && (uint32_t)x - b.x < b.width &&
            (uint32_t)y >= b.y && (uint32_t)y - b.y < b.height) return key;
    }
    return NO_KEY;
}

static uint32_t repeatable(uint32_t key) { return key == DELETE || key == SPACE; }

static void key_event(uint32_t key, KeyEvent* event) {
    event->type = key == DELETE ? KEY_BACKSPACE :
                  key == ENTER ? KEY_ENTER : key == CANCEL ? KEY_CANCEL : KEY_TEXT;
    event->character = event->type == KEY_TEXT ? (uint32_t)keyboard_character(key) : 0;
    if (event->type == KEY_TEXT && keyboard_shift) {
        keyboard_shift = 0;
        dirty_keys = keyboard_all_keys();
    }
}

static void release(uint32_t id) {
    uint32_t key = point_key[id];
    if (key == NO_KEY) return;
    point_key[id] = NO_KEY;
    if (--key_holders[key] == 0) dirty_keys |= 1ULL << key;
}

void keyboard_cancel_touches(void) {
    for (uint32_t id = 0; id < TOUCH_CONTACTS_MAX; id++) release(id);
}

uint32_t keyboard_touch(const TouchContact* contact, KeyEvent* event) {
    uint32_t id = contact->id;
    if (!keyboard_columns || id >= TOUCH_CONTACTS_MAX) return 0;

    const TouchEvent* touch = &contact->event;
    uint32_t key = keyboard_hit(touch->x, touch->y);
    uint32_t pressed = point_key[id];
    if (touch->type == TOUCH_EVENT_DOWN) {
        release(id);
        if (key == NO_KEY) return 0;
        point_key[id] = key;
        if (key_holders[key]++ != 0) return 0;
        dirty_keys |= 1ULL << key;
        if (!repeatable(key)) return 0;
        repeat_time[key] = sys_time_us();
        repeat_delay[key] = 400000;
        key_event(key, event);
        return 1;
    }
    if (pressed == NO_KEY) return 0;
    if (touch->type == TOUCH_EVENT_MOVE) {
        if (key != pressed) release(id);
        return 0;
    }
    if (touch->type != TOUCH_EVENT_UP) return 0;

    release(id);
    if (pressed != key || key_holders[key] || repeatable(key)) return 0;
    if (key == SYMBOLS && symbols_enabled) {
        symbols_active = !symbols_active;
        keyboard_shift = 0;
        dirty_keys = keyboard_all_keys();
        return 0;
    }
    if (key == SHIFT) {
        if (symbols_active && !landscape) return 0;
        keyboard_shift = !keyboard_shift;
        dirty_keys = keyboard_all_keys();
        return 0;
    }
    key_event(key, event);
    return 1;
}

uint32_t keyboard_repeat_pending(void) {
    return key_holders[DELETE] || key_holders[SPACE];
}

uint32_t keyboard_repeat(KeyEvent* event) {
    static const uint32_t keys[] = {DELETE, SPACE};
    uint32_t now = sys_time_us();
    for (uint32_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        uint32_t key = keys[i];
        if (!key_holders[key] || now - repeat_time[key] < repeat_delay[key]) continue;
        key_event(key, event);
        /* Drop overdue repeats instead of emitting a burst after a stall. */
        repeat_time[key] = now;
        repeat_delay[key] = 70000;
        return 1;
    }
    return 0;
}

static uint32_t keyboard_draw_key(uint32_t key) {
    CanvasButton button = keyboard_button(key);
    if (landscape) return sys_canvas_button(&button);
    CanvasButton shadow = button;
    shadow.y += 3;
    shadow.background = RGB(10, 15, 23);
    shadow.label[0] = 0;
    return sys_canvas_button(&shadow) && sys_canvas_button(&button);
}

void keyboard_redraw(void) {
    if (!keyboard_columns) return;
    panel_dirty = 1;
    dirty_keys = keyboard_all_keys();
}

uint32_t keyboard_draw(void) {
    if (!dirty_keys) return 0;
    if (panel_dirty) {
        if (desktop_palette) {
            CanvasRect bounds = keyboard_bounds();
            uint32_t inset = landscape ? 0 : 7;
            CanvasGlass panel = { .x = bounds.x + inset, .y = bounds.y + 1,
                                  .width = bounds.width - 2 * inset, .height = bounds.height - 3,
                                  .radius = 14, .blur = CANVAS_BLUR_FROSTED,
                                  .tint = DESKTOP_GLASS,
                                  .opacity = landscape ? 110 : 131, .rim = CANVAS_RIM_SOFT };
            if (!sys_canvas_glass(&panel)) return 0;
        } else {
            CanvasButton panel = {0};
            panel.y = keyboard_top * TEXT_CELL_HEIGHT;
            panel.width = keyboard_columns * TEXT_CELL_WIDTH;
            panel.height = KEYBOARD_ROWS * TEXT_CELL_HEIGHT;
            panel.background = RGB(24, 31, 43);
            if (!sys_canvas_button(&panel)) return 0;
        }
        panel_dirty = 0;
    }
    uint32_t changed = 0;
    for (uint32_t key = keyboard_first_key(); key < KEYBOARD_KEYS; key++) {
        uint64_t bit = 1ULL << key;
        if ((dirty_keys & bit) && keyboard_draw_key(key)) {
            dirty_keys &= ~bit;
            changed = 1;
        }
    }
    return changed;
}
