#include "keyboard.h"
#include "terminal.h"
#include "desktop_controls.h"
#include <vantage/abi/graphics.h>
#include <vantage/abi/key.h>
#include <vantage/user.h>

static Terminal terminals[DESKTOP_COUNT];
static Terminal* terminal = terminals;
static uint32_t active_desktop;
static uint32_t editor_contact;
static uint32_t header_rows, header_contact, closed;
static uint32_t picker_contact, picker_slot;
static uint32_t display_columns, display_rows, desktop_palette;
static uint32_t text_x;

static const CanvasRect home_button = { 28, 22, 86, 30 };
enum { PICKER_RIGHT = 108, PICKER_TOP = 27 };

static uint32_t in_header(const TouchEvent* touch) {
    return touch->x >= (int)home_button.x &&
           touch->x < (int)(home_button.x + home_button.width) &&
           touch->y >= (int)home_button.y &&
           touch->y < (int)(home_button.y + home_button.height);
}

static uint32_t info(void* context, ConsoleInfo* out) {
    (void)context;
    return sys_console_info(out);
}

static void output(void* context, char character) {
    (void)context;
    sys_console_write(&character, 1);
}

static uint32_t console_background(void) {
    return desktop_palette ? DESKTOP_INK : RGB(16, 20, 28);
}

static void draw_backdrop(uint32_t rows) {
    uint32_t width = display_columns * TEXT_CELL_WIDTH;
    if (!desktop_palette || !sys_canvas_wallpaper()) {
        sys_canvas_set_color(console_background());
        sys_canvas_clear();
    }
    if (!header_rows) return;

    uint32_t body_y = header_rows * TEXT_CELL_HEIGHT;
    uint32_t body_height = rows * TEXT_CELL_HEIGHT;
    uint32_t card_inset = text_x - 14;
    CanvasGlass panel = { .x = card_inset, .y = 10, .width = width - 2 * card_inset,
                         .height = body_y + body_height + 1, .radius = 16,
                         .blur = CANVAS_BLUR_FROSTED, .tint = DESKTOP_GLASS, .opacity = 128,
                         .rim = CANVAS_RIM_SOFT };
    sys_canvas_glass(&panel);

    /* Each dirty row repaints against this same inset surface. The padding
     * stays in place on both sides, including after an orientation change. */
    uint32_t inset = text_x - 8;
    CanvasButton transcript = { .x = inset, .y = body_y - 6, .width = width - 2 * inset,
                                .height = body_height + 12, .radius = 9,
                                .background = console_background() };
    sys_canvas_button(&transcript);
    desktop_back_button(home_button, "Home", 0);
    CanvasOverlay title = { .x = 132, .y = 29, .foreground = DESKTOP_TEXT,
                            .kind = CANVAS_OVERLAY_TEXT, .text = "Console" };
    sys_canvas_overlay(&title);
    desktop_picker_draw(width - PICKER_RIGHT, PICKER_TOP, active_desktop, DESKTOP_COUNT);
}

static uint32_t app_layout(uint32_t reserved_rows) {
    ConsoleInfo settings;
    if (!sys_console_info(&settings)) {
        display_columns = 60;
        display_rows = 50;
    } else {
        display_columns = settings.columns;
        display_rows = settings.rows;
    }
    desktop_palette = reserved_rows != 0 || (display_columns > 60 && display_rows <= 30);
    editor_contact = header_contact = picker_contact = TOUCH_CONTACTS_MAX;
    uint32_t rows = display_rows < TERMINAL_MAX_ROWS ? display_rows : TERMINAL_MAX_ROWS;
    rows = keyboard_init(display_columns, rows);
    header_rows = display_columns >= 50 && rows > reserved_rows + 4 ? reserved_rows : 0;
    text_x = header_rows ? (display_columns > 60 ? 32 : 24) : 0;
    if (desktop_palette) keyboard_use_desktop_palette();
    rows -= header_rows + (header_rows != 0);
    draw_backdrop(rows);
    return rows;
}

static uint32_t app_columns(void) {
    uint32_t columns = display_columns - 2 * text_x / TEXT_CELL_WIDTH;
    return columns < TEXT_MAX_COLUMNS ? columns : TEXT_MAX_COLUMNS;
}

static void app_init(uint32_t reserved_rows) {
    const char *boot_msg = "[USER] terminal_app_init reached\n";
    sys_console_write(boot_msg, 33);
    uint32_t rows = app_layout(reserved_rows);
    if (!terminal_init(terminal, app_columns(), rows, info, output, NULL)) {
        const char *msg = "[ERR] Failed to init terminal\n";
        sys_console_write(msg, 29);
        return;
    }

}

void terminal_app_init(void) {
    app_init(0);
    terminal_net_startup();
}

void terminal_app_open(void) {
    closed = 0;
    if (!terminal->columns) {
        app_init(4);
        return;
    }
    uint32_t rows = app_layout(4);
    if (rows != terminal->rows || app_columns() != terminal->columns)
        terminal_resize(terminal, app_columns(), rows);
    for (uint32_t row = 0; row < terminal->rows; row++) terminal->dirty[row] = 1;
}

void terminal_app_select_desktop(uint32_t desktop) {
    if (desktop >= DESKTOP_COUNT || desktop == active_desktop) return;
    terminal->edit_touch = ~0U;
    if (terminal->columns) keyboard_cancel_touches();
    active_desktop = desktop;
    terminal = &terminals[desktop];
}

void terminal_app_service_hidden(uint32_t visible) {
    for (uint32_t desktop = 0; desktop < DESKTOP_COUNT; desktop++)
        if (!visible || desktop != active_desktop) terminal_job_step(&terminals[desktop]);
}

uint32_t terminal_app_has_jobs(void) {
    for (uint32_t desktop = 0; desktop < DESKTOP_COUNT; desktop++)
        if (terminals[desktop].job.type) return 1;
    return 0;
}

uint32_t terminal_app_closed(void) { return closed; }

uint32_t terminal_app_needs_frame(void) {
    return terminal->job.type != NULL || keyboard_repeat_pending();
}

void terminal_app_cancel_touches(void) {
    terminal->edit_touch = ~0U;
    editor_contact = header_contact = picker_contact = TOUCH_CONTACTS_MAX;
    keyboard_cancel_touches();
}

static void close_app(void) {
    terminal_app_cancel_touches();
    closed = 1;
}

uint32_t terminal_app_step_filtered(uint32_t (*filter)(const TouchContact*, uint32_t eligible)) {
    KeyEvent key;
    TouchContact contact;
    uint32_t count;
    for (count = 0; count < 64 && !terminal->layout_changed && sys_key_read(&key); count++) {
        if (header_rows && key.type == KEY_HOME) { close_app(); return 0; }
        if (header_rows && key.type == KEY_WORKSPACE && key.character <= KEY_WORKSPACE_SHOW &&
            key.character != active_desktop) return TERMINAL_STEP_DESKTOP + key.character;
        terminal_key(terminal, &key);
    }
    for (count = 0; count < 64 && !terminal->layout_changed && sys_touch_contact_read(&contact); count++) {
        if (contact.id >= TOUCH_CONTACTS_MAX) continue;
        const TouchEvent* touch = &contact.event;
        if (filter) {
            uint32_t result = filter(&contact, !keyboard_contains(touch));
            if (result == TOUCH_FILTER_DEFER) return TERMINAL_STEP_GESTURE;
            if (result == TOUCH_FILTER_SKIP) continue;
        }
        if (header_rows) {
            uint32_t slot = desktop_picker_hit(display_columns * TEXT_CELL_WIDTH - PICKER_RIGHT, PICKER_TOP, touch);
            if (touch->type == TOUCH_EVENT_DOWN && slot < DESKTOP_COUNT && picker_contact == TOUCH_CONTACTS_MAX) {
                picker_contact = contact.id;
                picker_slot = slot;
                continue;
            }
            if (contact.id == picker_contact) {
                if (touch->type == TOUCH_EVENT_UP || slot != picker_slot) picker_contact = TOUCH_CONTACTS_MAX;
                if (touch->type == TOUCH_EVENT_UP && slot == picker_slot)
                    return TERMINAL_STEP_DESKTOP + (slot == active_desktop ? KEY_WORKSPACE_OVERVIEW : slot);
                continue;
            }
            if (touch->type == TOUCH_EVENT_DOWN && in_header(touch)) header_contact = contact.id;
            if (contact.id == header_contact && touch->type != TOUCH_EVENT_DOWN) {
                if (touch->type == TOUCH_EVENT_UP && in_header(touch)) {
                    close_app();
                    return 0;
                }
                if (touch->type == TOUCH_EVENT_UP || !in_header(touch)) header_contact = TOUCH_CONTACTS_MAX;
            }
        }
        TouchEvent body_touch = *touch;
        body_touch.x -= (int)text_x;
        body_touch.y -= (int)(header_rows * TEXT_CELL_HEIGHT);
        if (touch->type == TOUCH_EVENT_DOWN && editor_contact == TOUCH_CONTACTS_MAX &&
            (uint32_t)body_touch.x < terminal->columns * TEXT_CELL_WIDTH &&
            (uint32_t)body_touch.y < terminal->rows * TEXT_CELL_HEIGHT) {
            editor_contact = contact.id;
        }
        if (contact.id == editor_contact) {
            terminal_touch(terminal, &body_touch);
            if (touch->type == TOUCH_EVENT_UP) editor_contact = TOUCH_CONTACTS_MAX;
        }
        if (keyboard_touch(&contact, &key)) terminal_key(terminal, &key);
    }
    terminal_job_step(terminal);
    if (!terminal->layout_changed && keyboard_repeat(&key)) terminal_key(terminal, &key);
    uint32_t resized = terminal->layout_changed;
    if (resized) {
        uint32_t rows = app_layout(header_rows);
        terminal_resize(terminal, app_columns(), rows);
        terminal->layout_changed = 0;
    }
    if (terminal_app_render()) sys_canvas_present();
    return resized ? TERMINAL_STEP_RESIZED : TERMINAL_STEP_IDLE;
}

uint32_t terminal_app_step(void) {
    return terminal_app_step_filtered(NULL);
}

uint32_t terminal_app_render(void) {
    /* The tray samples the desktop surface before transcript glyphs go down.
     * Its color then stays stable as text changes or a workspace is restored. */
    uint32_t row, col, changed = keyboard_draw();
    for (row = 0; row < terminal->rows; row++) {
        TextRow text;
        if (!terminal->dirty[row]) continue;
        text.row = row + header_rows;
        text.length = terminal->columns;
        text.foreground = desktop_palette ? DESKTOP_TEXT : RGB(220, 230, 238);
        text.background = console_background();
        if (terminal->editing) {
            if (terminal_editor_selected(terminal, row))
                text.background = desktop_palette ? DESKTOP_ACTIVE : RGB(35, 63, 91);
            else if (row >= terminal->rows - 6)
                text.background = desktop_palette ? DESKTOP_CONTROL : RGB(49, 61, 80);
        }
        text.cursor = !terminal->editing && row == terminal->row && terminal->column < terminal->columns ? terminal->column : TEXT_NO_CURSOR;
        for (col = 0; col < TEXT_MAX_COLUMNS; col++) text.text[col] = col < terminal->columns ? terminal->cells[row][col] : ' ';
        uint32_t drawn = text_x ? sys_canvas_text_row_at(text_x, &text) : sys_canvas_text_row(&text);
        if (drawn) {
            terminal->dirty[row] = 0;
            changed = 1;
        }
    }
    return changed;
}
