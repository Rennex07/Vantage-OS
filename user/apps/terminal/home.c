#include "home.h"
#include "desktop_controls.h"
#include "desktop_palette.h"
#include "keyboard.h"
#include "terminal.h"
#include "workspace_gestures.h"
#include <vantage/user.h>

#define TEXT DESKTOP_TEXT
#define MUTED DESKTOP_MUTED
#define TILE DESKTOP_CONTROL
#define ACTIVE DESKTOP_ACTIVE

enum { HOME, TERMINAL, FILES, NETWORK, BLUETOOTH, USB_FILES, USB_PREVIEW, WIFI_PASSWORD };
enum { NONE, OPEN_TERMINAL, OPEN_FILES, OPEN_NETWORK, OPEN_BLUETOOTH,
       BACK, PREVIOUS, MORE, REFRESH, SCAN, OPEN_USB, USB_BACK, USB_PREVIOUS,
       USB_MORE, PREVIEW_MORE, WIFI_SCAN, WIFI_PREVIOUS, WIFI_MORE, WIFI_CANCEL,
       WIFI_JOIN, STATUS, CLOSE_STATUS, BT_PREVIOUS, BT_MORE,
       CHANGE_DESKTOP = 32, USB_ITEM = 64, WIFI_ITEM = 128 };
enum { FILE_ROWS = 12 };
enum { USB_ROWS = 12, USB_FIRST_ROW = 12, PREVIEW_FIRST_ROW = 12, PREVIEW_ROWS = 30,
       PREVIEW_COLUMNS = 54, WIFI_ROWS = 10, WIFI_FIRST_ROW = 22 };
enum { BT_POLL_US = 250000, BT_FIRST_DEVICE_ROW = 15 };
enum { PORTRAIT_WIDTH = 480, PORTRAIT_HEIGHT = 800, TOP_HEIGHT = 24,
       STATUS_WIDTH = 84, STATUS_HIT_HEIGHT = 44, DOCK_TILE = 64, DOCK_GAP = 12,
       DOCK_SIDE = 12, DOCK_INSET = 8, DOCK_WIDTH = 4 * DOCK_TILE + 3 * DOCK_GAP + 2 * DOCK_SIDE,
       DOCK_HEIGHT = DOCK_TILE + 2 * DOCK_INSET, DOCK_MARGIN = 8 };
enum { WIDE_WIDTH = 800, WIDE_HEIGHT = 480, WIDE_ROWS = 9, WIDE_PREVIEW_ROWS = 18,
       APP_X = 18, APP_Y = 40, APP_HEIGHT = 420, APP_WIDTH = 764,
       DETAIL_X = 276, DETAIL_WIDTH = 506, DETAIL_LIST_X = 292, DETAIL_LIST_Y = 112,
       QUICK_Y = 32, QUICK_WIDTH = 416, QUICK_HEIGHT = 214,
       PICKER_X = 123, PICKER_Y = 2 };

typedef struct {
    uint32_t action, x, y, width, height;
    const char* label;
} Control;

static const Control no_controls[] = {{0}};
static const uint32_t dock_actions[] = { OPEN_TERMINAL, OPEN_FILES, OPEN_NETWORK, OPEN_BLUETOOTH };
static const uint32_t quick_actions[] = { OPEN_NETWORK, OPEN_BLUETOOTH, OPEN_USB };
static const Control file_controls[] = {
    {BACK, 24, 32, 90, 40, "Home"},
    {OPEN_USB, 356, 32, 100, 40, "USB"},
    {PREVIOUS, 24, 704, 132, 48, "Prev"},
    {MORE, 324, 704, 132, 48, "Next"},
    {NONE, 0, 0, 0, 0, ""}
};
static const Control usb_controls[] = {
    {BACK, 24, 32, 90, 40, "Home"},
    {OPEN_FILES, 344, 32, 112, 40, "Device"},
    {USB_PREVIOUS, 24, 704, 132, 48, "Prev"},
    {USB_MORE, 324, 704, 132, 48, "Next"},
    {NONE, 0, 0, 0, 0, ""}
};
static const Control preview_controls[] = {
    {USB_BACK, 24, 32, 90, 40, "USB"},
    {PREVIEW_MORE, 324, 704, 132, 48, "Next"},
    {NONE, 0, 0, 0, 0, ""}
};
static const Control network_controls[] = {
    {BACK, 24, 32, 90, 40, "Home"},
    {REFRESH, 24, 288, 132, 48, "Refresh"},
    {WIFI_SCAN, 324, 288, 132, 48, "Scan"},
    {WIFI_PREVIOUS, 24, 704, 132, 48, "Prev"},
    {WIFI_MORE, 324, 704, 132, 48, "Next"},
    {NONE, 0, 0, 0, 0, ""}
};
static const Control password_controls[] = {
    {WIFI_CANCEL, 24, 32, 100, 40, "Back"},
    {WIFI_JOIN, 356, 32, 100, 40, "Join"},
    {NONE, 0, 0, 0, 0, ""}
};
static const Control bluetooth_controls[] = {
    {BACK, 24, 32, 90, 40, "Home"},
    {SCAN, 24, 176, 132, 48, "Scan"},
    {NONE, 0, 0, 0, 0, ""}
};

static const Control wide_files[] = {
    {BACK, 34, 54, 84, 44, "Home"}, {OPEN_USB, 654, 54, 108, 44, "USB"},
    {PREVIOUS, 292, 402, 104, 44, "Prev"}, {MORE, 658, 402, 104, 44, "Next"},
    {0}
};
static const Control wide_usb[] = {
    {BACK, 34, 54, 84, 44, "Home"}, {OPEN_FILES, 654, 54, 108, 44, "Device"},
    {USB_PREVIOUS, 292, 402, 104, 44, "Prev"}, {USB_MORE, 658, 402, 104, 44, "Next"},
    {0}
};
static const Control wide_preview[] = {
    {USB_BACK, 34, 54, 84, 44, "USB"}, {PREVIEW_MORE, 658, 402, 104, 44, "Next"},
    {0}
};
static const Control wide_network[] = {
    {BACK, 34, 54, 84, 44, "Home"}, {REFRESH, 34, 321, 104, 44, "Refresh"},
    {WIFI_SCAN, 654, 54, 108, 44, "Scan"},
    {WIFI_PREVIOUS, 292, 402, 104, 44, "Prev"}, {WIFI_MORE, 658, 402, 104, 44, "Next"},
    {0}
};
static const Control wide_password[] = {
    {WIFI_CANCEL, 34, 54, 84, 44, "Back"}, {WIFI_JOIN, 654, 54, 108, 44, "Join"},
    {0}
};
static const Control wide_bluetooth[] = {
    {BACK, 34, 54, 84, 44, "Home"}, {SCAN, 654, 54, 108, 44, "Scan"},
    {BT_PREVIOUS, 292, 402, 104, 44, "Prev"}, {BT_MORE, 658, 402, 104, 44, "Next"},
    {0}
};

typedef struct {
    uint32_t view, file_page, file_more, usb_page, wifi_page;
    uint32_t bluetooth_scan_failed, bluetooth_page;
    UsbFileCall preview;
    uint32_t preview_pos, preview_next;
    int preview_error;
    CanvasRect app_anchor, view_anchors[WIFI_PASSWORD + 1];
} Workspace;

static Workspace workspaces[DESKTOP_COUNT];
static Workspace* workspace = workspaces;
static uint32_t active_desktop;
static uint32_t dirty, pressed, contact_id;
static uint32_t landscape;
static uint32_t usb_generation, usb_state, usb_count, usb_scanning;
static NetStatus network_status;
static NetScan networks[NET_SCAN_LIMIT];
static uint32_t wifi_count, wifi_scanning, wifi_selected, password_length;
static int wifi_error, wifi_scan_done;
static char password[NET_PASSPHRASE_MAX + 1];
static uint64_t clock_minute;
static uint32_t clock_synced, status_open;
static BtStatus bluetooth_status;
static uint32_t bluetooth_polled;
enum { MOTION_STEPS = 1024, MOTION_US = 336000, SLIDE_US = 235000, FRAME_US = 16667 };
enum { OVERVIEW_OFF, OVERVIEW_OPENING, OVERVIEW_SHOWN, OVERVIEW_CLOSING };
enum { OVERVIEW_US = 250000, OVERVIEW_SCROLL_US = 180000 };
static WorkspaceGesture workspace_gesture;
static uint32_t pending_gesture;
static struct {
    uint32_t phase, started, last, contact, focus, dragging, scrolling, scroll_started;
    int32_t drag_start, offset, scroll_from;
} overview;
static struct {
    CanvasRect anchor, panel;
    uint32_t active, quick, started, from, to, last, tray_contact;
    int32_t slide_direction;
} transition;

static void text_at(uint32_t x, uint32_t y, const char* text, uint32_t color);

static uint32_t page_rows(uint32_t portrait_rows) { return landscape ? WIDE_ROWS : portrait_rows; }
static uint32_t desktop_width(void) { return landscape ? WIDE_WIDTH : PORTRAIT_WIDTH; }
static uint32_t desktop_height(void) { return landscape ? WIDE_HEIGHT : PORTRAIT_HEIGHT; }

static uint32_t in_rect(CanvasRect rect, uint32_t x, uint32_t y) {
    return x >= rect.x && x - rect.x < rect.width && y >= rect.y && y - rect.y < rect.height;
}

static void landscape_text(uint32_t row, const char* content, uint32_t color) {
    uint32_t x = 36, y = 110 + (row - 7) * TEXT_CELL_HEIGHT;
    uint32_t first = 0;
    if (workspace->view == FILES || workspace->view == USB_FILES) first = USB_FIRST_ROW;
    else if (workspace->view == USB_PREVIEW) first = PREVIEW_FIRST_ROW;
    else if (workspace->view == NETWORK) first = WIFI_FIRST_ROW;
    else if (workspace->view == BLUETOOTH) first = BT_FIRST_DEVICE_ROW;
    else if (workspace->view == WIFI_PASSWORD) first = 12;
    if (first && row >= first) {
        x = DETAIL_LIST_X;
        y = DETAIL_LIST_Y + (row - first) * TEXT_CELL_HEIGHT;
    }
    uint32_t width = x < DETAIL_X ? 26 : 47;
    char line[48];
    uint32_t i = 0;
    while (i < width && content[i]) { line[i] = content[i]; i++; }
    if (i == width && content[i]) line[i - 1] = '~';
    line[i] = 0;
    text_at(x, y, line, color);
}

static void text(uint32_t row, const char* content, uint32_t color) {
    if (landscape) { landscape_text(row, content, color); return; }
    TextRow output = { .row = row, .length = 60, .foreground = color,
                       .background = TEXT_TRANSPARENT_BACKGROUND, .cursor = TEXT_NO_CURSOR };
    uint32_t col = 0;
    while (col < output.length) output.text[col++] = ' ';
    col = 3;
    while (*content && col < output.length) {
        unsigned char ch = (unsigned char)*content++;
        output.text[col++] = ch >= 32 && ch <= 126 ? (char)ch : '?';
    }
    sys_canvas_text_row(&output);
}

static const Control* controls(void) {
    if (landscape) {
        if (workspace->view == FILES) return wide_files;
        if (workspace->view == USB_FILES) return wide_usb;
        if (workspace->view == USB_PREVIEW) return wide_preview;
        if (workspace->view == NETWORK) return wide_network;
        if (workspace->view == WIFI_PASSWORD) return wide_password;
        if (workspace->view == BLUETOOTH) return wide_bluetooth;
        return no_controls;
    }
    if (workspace->view == FILES) return file_controls;
    if (workspace->view == USB_FILES) return usb_controls;
    if (workspace->view == USB_PREVIEW) return preview_controls;
    if (workspace->view == NETWORK) return network_controls;
    if (workspace->view == WIFI_PASSWORD) return password_controls;
    if (workspace->view == BLUETOOTH) return bluetooth_controls;
    return no_controls;
}

static uint32_t enabled(uint32_t action) {
    if (action == SCAN) return bluetooth_status.state == BT_READY;
    if (action == USB_PREVIOUS) return workspace->usb_page != 0;
    if (action == USB_MORE) return (workspace->usb_page + 1) * page_rows(USB_ROWS) < usb_count;
    if (action == PREVIEW_MORE)
        return !workspace->preview_error && (workspace->preview_next < workspace->preview.length || workspace->preview.offset + workspace->preview.length < workspace->preview.size);
    if (action == WIFI_SCAN) return network_status.available && !wifi_scanning;
    if (action == WIFI_PREVIOUS) return workspace->wifi_page != 0;
    if (action == WIFI_MORE) return (workspace->wifi_page + 1) * page_rows(WIFI_ROWS) < wifi_count;
    if (action == BT_PREVIOUS) return workspace->bluetooth_page != 0;
    if (action == BT_MORE) return (workspace->bluetooth_page + 1) * WIDE_ROWS < bluetooth_status.count;
    if (action == WIFI_JOIN) return password_length >= NET_PASSPHRASE_MIN;
    return (action != PREVIOUS || workspace->file_page) && (action != MORE || workspace->file_more);
}

static void poll_usb(void) {
    UsbFileCall call = { .operation = USB_FILES_STATUS };
    if (sys_usb_files(&call) < 0) return;
    if (workspace->view == USB_PREVIEW && (workspace->preview.generation != call.generation || call.state != USB_MEDIA_READY)) {
        if (workspace->preview_error != FILE_UNAVAILABLE) dirty = 1;
        workspace->preview_error = FILE_UNAVAILABLE;
    }
    if (usb_generation != call.generation || usb_state != call.state ||
        usb_count != call.count || usb_scanning != call.scanning) dirty = 1;
    if (usb_generation != call.generation || usb_state != call.state) {
        workspace->usb_page = 0;
        if (workspace->view == USB_FILES) { pressed = NONE; contact_id = TOUCH_CONTACTS_MAX; }
    }
    usb_generation = call.generation;
    usb_state = call.state;
    usb_count = call.count;
    usb_scanning = call.scanning;
}

static void draw_usb_files(void) {
    text(7, "USB files", TEXT);
    if (usb_state == USB_MEDIA_ABSENT) { text(9, "Plug in a FAT32 USB drive", MUTED); return; }
    if (usb_state == USB_MEDIA_UNSUPPORTED) { text(9, "Unsupported volume. Use FAT32.", MUTED); return; }
    if (usb_state == USB_MEDIA_ERROR) { text(9, "Could not read the USB drive", MUTED); return; }
    text(9, usb_scanning ? "Reading the directory..." :
         usb_count ? "Read-only" : "No files in the root directory", MUTED);
    uint32_t rows = page_rows(USB_ROWS), first = workspace->usb_page * rows;
    for (uint32_t row = 0; row < rows && first + row < usb_count; row++) {
        UsbFileCall call = { .operation = USB_FILES_ENTRY, .generation = usb_generation,
                             .index = first + row };
        if (sys_usb_files(&call) == 0) text(USB_FIRST_ROW + row * 2, call.name, TEXT);
    }
}

static void draw_preview(void) {
    text(7, workspace->preview.name[0] ? workspace->preview.name : "USB file", TEXT);
    if (workspace->preview_error) {
        text(9, workspace->preview_error == FILE_UNAVAILABLE ? "USB drive removed" :
             terminal_file_error_text(workspace->preview_error), MUTED);
        return;
    }
    if (!workspace->preview.size) { text(9, "Empty file", MUTED); return; }
    uint32_t pos = workspace->preview_pos;
    uint32_t rows = landscape ? WIDE_PREVIEW_ROWS : PREVIEW_ROWS;
    uint32_t columns = landscape ? 47 : PREVIEW_COLUMNS;
    for (uint32_t row = 0; row < rows && pos < workspace->preview.length; row++) {
        char line[PREVIEW_COLUMNS + 1];
        uint32_t col = 0;
        while (col < columns && pos < workspace->preview.length) {
            uint8_t ch = workspace->preview.data[pos++];
            if (ch == '\n') break;
            if (ch != '\r') line[col++] = ch >= 32 && ch <= 126 ? (char)ch : '.';
        }
        line[col] = 0;
        text(PREVIEW_FIRST_ROW + row, line, TEXT);
    }
    workspace->preview_next = pos;
}

static void read_preview(uint32_t index, uint32_t offset, uint32_t generation) {
    workspace->preview = (UsbFileCall){ .operation = USB_FILES_READ, .generation = generation,
                             .index = index, .offset = offset };
    workspace->preview_error = sys_usb_files(&workspace->preview);
    workspace->preview_pos = workspace->preview_next = 0;
}

static void poll_clock(void) {
    NetTime time = {0};
    uint32_t synced = sys_net_time(&time) > 0 && time.synced;
    uint64_t minute = time.unix_seconds / 60U;
    if (synced != clock_synced || (synced && minute != clock_minute)) dirty = 1;
    clock_synced = synced;
    clock_minute = minute;
}

static void clock_text(char display[10]) {
    memcpy(display, "--:-- UTC", sizeof("--:-- UTC"));
    if (!clock_synced) return;
    uint32_t hour = (uint32_t)(clock_minute / 60U % 24U), minute = (uint32_t)(clock_minute % 60U);
    display[0] = (char)('0' + hour / 10U);
    display[1] = (char)('0' + hour % 10U);
    display[3] = (char)('0' + minute / 10U);
    display[4] = (char)('0' + minute % 10U);
}

static const uint32_t icon_colors[] = {
    DESKTOP_TEXT, DESKTOP_AMBER, DESKTOP_BLUE, RGB(178, 201, 233)
};

static void text_at(uint32_t x, uint32_t y, const char* text, uint32_t color) {
    CanvasOverlay overlay = { .x = x, .y = y, .foreground = color, .kind = CANVAS_OVERLAY_TEXT };
    for (uint32_t i = 0; i + 1 < sizeof(overlay.text) && text[i]; i++) overlay.text[i] = text[i];
    sys_canvas_overlay(&overlay);
}

static void draw_icon(uint32_t x, uint32_t y, uint32_t icon, uint32_t color, uint32_t scale) {
    CanvasOverlay overlay = { .x = x, .y = y, .foreground = color, .kind = CANVAS_OVERLAY_SYMBOL,
                              .symbol = {icon, scale} };
    sys_canvas_overlay(&overlay);
}

static void icon_at(uint32_t x, uint32_t y, uint32_t icon, uint32_t color) {
    draw_icon(x, y, icon, color, 1);
}

static void wallpaper(void) {
    if (!sys_canvas_wallpaper()) {
        sys_canvas_set_color(DESKTOP_INK);
        sys_canvas_clear();
    }
}

static void draw_top_bar(uint32_t width, const char* clock) {
    CanvasGlass bar = { .width = width, .height = TOP_HEIGHT, .blur = CANVAS_BLUR_STRONG,
                       .tint = DESKTOP_INK, .opacity = 58 };
    sys_canvas_glass(&bar);
    icon_at(8, 4, CANVAS_SYMBOL_PEAK, DESKTOP_BLUE);
    icon_at(28, 4, CANVAS_SYMBOL_WORDMARK, DESKTOP_TEXT);
    desktop_picker_draw(PICKER_X, PICKER_Y, active_desktop,
                        pressed >= CHANGE_DESKTOP ? pressed - CHANGE_DESKTOP : DESKTOP_COUNT);
    text_at((width - 9 * TEXT_CELL_WIDTH) / 2, 4, clock, clock_synced ? TEXT : MUTED);
    icon_at(width - 70, 4, CANVAS_SYMBOL_USB, usb_state == USB_MEDIA_READY ? DESKTOP_AMBER : MUTED);
    icon_at(width - 47, 4, CANVAS_SYMBOL_WIFI, network_status.link == NET_LINK_UP ? DESKTOP_BLUE : MUTED);
    icon_at(width - 24, 4, CANVAS_SYMBOL_DOWN, status_open ? DESKTOP_BLUE : MUTED);
}

static CanvasRect quick_panel(void) {
    return (CanvasRect){ desktop_width() - QUICK_WIDTH - 18, QUICK_Y, QUICK_WIDTH, QUICK_HEIGHT };
}

static CanvasRect quick_tile(uint32_t slot) {
    return (CanvasRect){ quick_panel().x + 14 + slot * 130, QUICK_Y + 49, 118, 110 };
}

static void draw_quick_settings(const char* clock) {
    CanvasRect bounds = quick_panel();
    CanvasGlass panel = { .x = bounds.x, .y = bounds.y, .width = bounds.width, .height = bounds.height,
                          .radius = 22, .blur = CANVAS_BLUR_FROSTED,
                          .tint = DESKTOP_GLASS, .opacity = 128, .rim = CANVAS_RIM_SOFT };
    sys_canvas_glass(&panel);
    text_at(bounds.x + 16, bounds.y + 16, "Quick settings", TEXT);
    const uint32_t icons[] = { CANVAS_SYMBOL_WIFI, CANVAS_SYMBOL_BT, CANVAS_SYMBOL_USB };
    const char* labels[] = { "Wi-Fi", "Bluetooth", "USB" };
    const char* details[] = {
        !network_status.available ? "Unavailable" : network_status.link == NET_LINK_UP ? "Connected" : "Disconnected",
        bluetooth_status.state == BT_READY ? "Ready" : bluetooth_status.state == BT_SCANNING ? "Scanning..." : "Unavailable",
        usb_state == USB_MEDIA_READY ? "Read-only" : usb_state == USB_MEDIA_ABSENT ? "No drive" : "Check drive"
    };
    const uint32_t online[] = { network_status.link == NET_LINK_UP, bluetooth_status.state == BT_READY,
                                usb_state == USB_MEDIA_READY };
    for (uint32_t slot = 0; slot < 3; slot++) {
        CanvasRect rect = quick_tile(slot);
        uint32_t accent = slot == 2 ? DESKTOP_AMBER : DESKTOP_BLUE;
        CanvasGlass tile = { .x = rect.x, .y = rect.y, .width = rect.width, .height = rect.height,
                             .radius = 19, .tint = accent,
                             .opacity = pressed == quick_actions[slot] ? 94 : online[slot] ? 42 : 16 };
        sys_canvas_glass(&tile);
        draw_icon(rect.x + 11, rect.y + 12, icons[slot], accent, 2);
        text_at(rect.x + 11, rect.y + 57, labels[slot], TEXT);
        text_at(rect.x + 11, rect.y + 77, details[slot], MUTED);
    }
    text_at(bounds.x + 16, bounds.y + 178, clock_synced ? clock : "Clock waiting for network", MUTED);
}

static CanvasRect dock_bounds(void) {
    return (CanvasRect){ (desktop_width() - DOCK_WIDTH) / 2, desktop_height() - DOCK_HEIGHT - DOCK_MARGIN,
                         DOCK_WIDTH, DOCK_HEIGHT };
}

static CanvasRect dock_item(uint32_t slot) {
    CanvasRect dock = dock_bounds();
    return (CanvasRect){ dock.x + DOCK_SIDE + slot * (DOCK_TILE + DOCK_GAP),
                         dock.y + DOCK_INSET, DOCK_TILE, DOCK_TILE };
}

static void draw_desktop(void) {
    wallpaper();
    char clock[10];
    clock_text(clock);
    draw_top_bar(desktop_width(), clock);
    CanvasRect bounds = dock_bounds();
    CanvasGlass dock = { .x = bounds.x, .y = bounds.y, .width = bounds.width, .height = bounds.height,
                         .radius = 31, .blur = CANVAS_BLUR_HEAVY,
                         .tint = RGB(145, 169, 211), .opacity = 40, .rim = CANVAS_RIM_SOFT };
    sys_canvas_glass(&dock);
    for (uint32_t slot = 0; slot < 4; slot++) {
        uint32_t active = pressed == dock_actions[slot];
        uint32_t inset = active ? 3 : 0;
        CanvasRect rect = dock_item(slot);
        CanvasGlass button = { .x = rect.x + inset, .y = rect.y + inset, .width = rect.width - 2 * inset,
                               .height = rect.height - 2 * inset, .radius = 21, .rim = CANVAS_RIM_SOFT,
                               .tint = active ? icon_colors[slot] : RGB(125, 151, 194),
                               .opacity = active ? 85 : 32 };
        sys_canvas_glass(&button);
        draw_icon(rect.x + (rect.width - 48) / 2, rect.y + (rect.height - 48) / 2,
                  slot, icon_colors[slot], 3);
    }
    if (status_open) draw_quick_settings(clock);
}

static void draw_controls(void) {
    for (const Control* control = controls(); control->action; control++) {
        if (!enabled(control->action)) continue;
        if (control->action == BACK || control->action == USB_BACK || control->action == WIFI_CANCEL) {
            CanvasRect bounds = {control->x, control->y, control->width, control->height};
            desktop_back_button(bounds, control->label, control->action == pressed);
            continue;
        }
        CanvasButton button = { .x = control->x, .y = control->y,
                                .width = control->width, .height = control->height,
                                .radius = 10, .foreground = TEXT,
                                .background = control->action == pressed ? ACTIVE : TILE };
        uint32_t length = 0;
        while (control->label[length]) length++;
        if (length < sizeof(button.label)) memcpy(button.label, control->label, length);
        sys_canvas_button(&button);
        if (length < sizeof(button.label)) continue;

        /* Center labels wider than the ABI field using adjacent text segments. */
        if (length * TEXT_CELL_WIDTH > button.width) continue;
        button.x += (button.width - length * TEXT_CELL_WIDTH) / 2;
        button.y += (button.height - TEXT_CELL_HEIGHT) / 2;
        button.height = TEXT_CELL_HEIGHT;
        button.radius = 0;
        for (uint32_t offset = 0; offset < length;) {
            uint32_t count = length - offset;
            if (count >= sizeof(button.label)) count = sizeof(button.label) - 1;
            memcpy(button.label, control->label + offset, count);
            button.label[count] = '\0';
            button.width = count * TEXT_CELL_WIDTH;
            sys_canvas_button(&button);
            button.x += button.width;
            offset += count;
        }
    }
}

static void draw_files(void) {
    text(7, "Files", TEXT);
    text(9, "Device storage", MUTED);
    FileDirectoryLong request = { .operation = DIRECTORY_LIST, .path = "/ram" };
    int result = 0;
    uint32_t shown = 0;
    uint32_t rows = page_rows(FILE_ROWS), first = workspace->file_page * rows;
    workspace->file_more = 0;

    for (uint32_t i = 0; i < first + rows + 1; i++) {
        result = sys_file_directory_long(&request);
        if (result <= 0) break;
        if (i < first) continue;
        if (shown == rows) { workspace->file_more = 1; break; }
        text(12 + shown * 2, request.entry, TEXT);
        shown++;
    }
    if (result < 0) text(12, terminal_file_error_text(result), MUTED);
    else if (!shown) text(12, "No files in device storage", MUTED);
}

static void address_text(uint32_t address, char output[16]) {
    unsigned int used = 0;
    for (unsigned int part = 0; part < 4; part++) {
        unsigned int octet = (address >> (24 - part * 8)) & 255U;
        if (part) output[used++] = '.';
        if (octet >= 100) output[used++] = (char)('0' + octet / 100);
        if (octet >= 10) output[used++] = (char)('0' + octet / 10 % 10);
        output[used++] = (char)('0' + octet % 10);
    }
    output[used] = '\0';
}

static void poll_network(void) {
    NetStatus status = {0};
    if (sys_net_status(&status) < 0) status = (NetStatus){0};
    status.ssid[NET_SSID_MAX] = '\0';
    uint32_t connected = status.available && status.link == NET_LINK_UP;
    uint32_t was_connected = network_status.available && network_status.link == NET_LINK_UP;
    uint32_t bound = status.configuration == NET_ADDRESS_BOUND;

    if (status.available != network_status.available || connected != was_connected ||
        status.link != network_status.link || status.error != network_status.error ||
        (connected && memcmp(status.ssid, network_status.ssid, NET_SSID_MAX)) ||
        status.ethernet != network_status.ethernet || status.configuration != network_status.configuration ||
        (bound && status.address != network_status.address)) dirty = 1;
    network_status = status;
}

static void fetch_networks(void) {
    if (!wifi_scanning) return;
    NetScan request = { .operation = NET_SCAN_RESULT, .cursor = wifi_count };
    while (wifi_count < NET_SCAN_LIMIT) {
        int result = sys_net_scan(&request);
        if (result == NET_AGAIN) return;
        if (result <= 0) {
            wifi_error = result;
            break;
        }
        if (!request.ssid_length || request.ssid_length > NET_SSID_MAX) {
            wifi_error = NET_BAD;
            break;
        }
        request.ssid[request.ssid_length] = 0;
        networks[wifi_count++] = request;
    }
    wifi_scan_done = 1;
    wifi_scanning = 0;
    dirty = 1;
}

static int supported_network(uint32_t security) {
    return security == NET_SECURITY_OPEN || security == NET_SECURITY_WPA2 || security == NET_SECURITY_WPA2_WPA3;
}

static void clear_password(void) {
    volatile char* bytes = password;
    for (uint32_t i = 0; i < sizeof(password); i++) bytes[i] = 0;
    password_length = 0;
    if (workspace->view == WIFI_PASSWORD) keyboard_cancel_touches();
}

static void join_network(void) {
    wifi_error = sys_net_join(networks[wifi_selected].ssid, password, 0);
    clear_password();
    workspace->view = NETWORK;
    poll_network();
}

static void select_network(uint32_t index) {
    if (index >= wifi_count || wifi_scanning) return;
    wifi_selected = index;
    const NetScan* selected = &networks[index];
    wifi_error = 0;
    for (uint32_t i = 0; i < selected->ssid_length; i++)
        if (!selected->ssid[i]) { wifi_error = NET_UNSUPPORTED; return; }
    if (!supported_network(selected->security)) { wifi_error = NET_UNSUPPORTED; return; }
    clear_password();
    if (selected->security == NET_SECURITY_OPEN) { join_network(); return; }
    ConsoleInfo info = {0};
    sys_console_info(&info);
    keyboard_init(info.columns, info.rows);
    keyboard_use_desktop_palette();
    keyboard_enable_symbols();
    workspace->view = WIFI_PASSWORD;
}

static void draw_password(void) {
    text(7, "Join Wi-Fi", TEXT);
    text(9, networks[wifi_selected].ssid, TEXT);
    text(12, "Enter Wi-Fi password", MUTED);
    char hidden[NET_PASSPHRASE_MAX + 1];
    for (uint32_t i = 0; i < password_length; i++) hidden[i] = '*';
    hidden[password_length] = 0;
    uint32_t columns = landscape ? 47 : 54;
    if (password_length > columns) {
        text(15, hidden + columns, TEXT);
        hidden[columns] = 0;
    }
    text(14, hidden, TEXT);
    keyboard_redraw();
    keyboard_draw();
}

static void draw_network(void) {
    text(7, "Network", TEXT);
    const NetStatus* status = &network_status;

    if (!status->available) text(9, "Wi-Fi unavailable", MUTED);
    else if (status->link == NET_LINK_UP) {
        text(9, "Wi-Fi connected", TEXT);
        text(10, status->ssid, MUTED);
    } else if (status->link == NET_LINK_JOINING) text(9, "Joining Wi-Fi...", TEXT);
    else if (status->link == NET_LINK_RETRYING) text(9, "Reconnecting to Wi-Fi...", TEXT);
    else text(9, "Wi-Fi disconnected", MUTED);

    text(12, status->ethernet == NET_ETHERNET_UP ? "Ethernet connected" :
             status->ethernet == NET_ETHERNET_NO_CABLE ? "Ethernet cable unplugged" :
             "Ethernet unavailable", MUTED);

    if (status->configuration == NET_ADDRESS_BOUND) {
        char address[16];
        address_text(status->address, address);
        text(14, "IP address", TEXT);
        text(15, address, MUTED);
    } else text(14, status->configuration == NET_ADDRESS_CONFIGURING ? "Requesting IP address..." :
                "No IP address", MUTED);
    int error = wifi_error ? wifi_error : status->error;
    if (error) text(16, error == NET_AUTH ? "Wi-Fi authentication failed" :
                       error == NET_UNSUPPORTED ? "This network requires unsupported security" :
                       "Wi-Fi operation failed. Try again.", MUTED);
    if (wifi_scanning) { text(WIFI_FIRST_ROW, "Scanning...", MUTED); return; }
    if (wifi_scan_done && !wifi_count && !wifi_error) text(WIFI_FIRST_ROW, "No networks found", MUTED);
    uint32_t rows = page_rows(WIFI_ROWS), first = workspace->wifi_page * rows;
    for (uint32_t row = 0; row < rows && first + row < wifi_count; row++) {
        const NetScan* entry = &networks[first + row];
        char label[48];
        memcpy(label, entry->ssid, entry->ssid_length);
        const char* kind = entry->security == NET_SECURITY_OPEN ? "  (Open)" :
                           supported_network(entry->security) ? "  (WPA2)" : "  (Unavailable)";
        uint32_t end = entry->ssid_length;
        do { label[end++] = *kind; } while (*kind++);
        text(WIFI_FIRST_ROW + row * 2, label, TEXT);
    }
}

static void poll_bluetooth(uint32_t now) {
    BtStatus status = { .state = BT_DISABLED };
    if (sys_bt_status(&status) <= 0) status = (BtStatus){ .state = BT_DISABLED };
    if (status.state != bluetooth_status.state || status.count != bluetooth_status.count ||
        status.state == BT_SCANNING) dirty = 1;
    if (workspace->bluetooth_page * WIDE_ROWS >= status.count) workspace->bluetooth_page = 0;
    bluetooth_status = status;
    bluetooth_polled = now;
}

static void bluetooth_device_text(const BtDevice* device, char* detail) {
    const char* hex = "0123456789ABCDEF";
    for (uint32_t i = sizeof(device->address); i > 0; i--) {
        uint8_t byte = device->address[i - 1];
        *detail++ = hex[byte >> 4];
        *detail++ = hex[byte & 15];
        if (i > 1) *detail++ = ':';
    }
    if (device->rssi == 127) {
        memcpy(detail, "  RSSI unavailable", sizeof("  RSSI unavailable"));
        return;
    }
    *detail++ = ' ';
    *detail++ = ' ';
    uint32_t magnitude = (uint32_t)device->rssi, divisor = 1;
    if (device->rssi < 0) {
        *detail++ = '-';
        magnitude = 0U - magnitude;
    }
    while (magnitude / divisor >= 10) divisor *= 10;
    do {
        *detail++ = (char)('0' + magnitude / divisor % 10);
        divisor /= 10;
    } while (divisor);
    memcpy(detail, " dBm", sizeof(" dBm"));
}

static void draw_bluetooth(void) {
    text(7, "Bluetooth", TEXT);
    switch (bluetooth_status.state) {
        case BT_BOOTING: text(9, "Starting Bluetooth...", MUTED); break;
        case BT_READY: text(9, "Ready to scan", TEXT); break;
        case BT_SCANNING: text(9, "Scanning for BLE devices...", TEXT); break;
        case BT_FAILED: text(9, "Bluetooth failed", MUTED); break;
        default: text(9, "Bluetooth unavailable", MUTED); break;
    }
    if (workspace->bluetooth_scan_failed) text(10, "Could not start scan", MUTED);
    uint32_t shown = 0;
    uint32_t first = landscape ? workspace->bluetooth_page * WIDE_ROWS : 0;
    uint32_t end = first + (landscape ? WIDE_ROWS : BT_DEVICE_LIMIT);
    for (uint32_t i = first; i < end && i < bluetooth_status.count && i < BT_DEVICE_LIMIT; i++) {
        BtDevice device = {0};
        if (sys_bt_device(i, &device) <= 0) continue;
        char name[sizeof(device.name) + 1];
        char detail[sizeof("00:00:00:00:00:00  RSSI unavailable")];
        memcpy(name, device.name, sizeof(device.name));
        name[sizeof(device.name)] = '\0';
        bluetooth_device_text(&device, detail);
        uint32_t row = BT_FIRST_DEVICE_ROW + shown * 2;
        text(row, name[0] ? name : "Unnamed device", TEXT);
        text(row + 1, detail, MUTED);
        shown++;
    }
    if (!shown && bluetooth_status.state == BT_READY) text(BT_FIRST_DEVICE_ROW, "No BLE devices found", MUTED);
}

static void draw_wide_app(void) {
    const char* heading = workspace->view == FILES ? "Local files" : workspace->view == USB_FILES ? "FAT32 root" :
                          workspace->view == USB_PREVIEW ? "File preview" : workspace->view == NETWORK ? "Nearby networks" :
                          workspace->view == BLUETOOTH ? "Discovered devices" : "Passphrase";
    uint32_t height = workspace->view == WIFI_PASSWORD ? 200 : APP_HEIGHT;
    uint32_t accent = workspace->view == FILES || workspace->view == USB_FILES || workspace->view == USB_PREVIEW
        ? RGB(44, 49, 67) : DESKTOP_GLASS;
    wallpaper();
    char clock[10];
    clock_text(clock);
    draw_top_bar(WIDE_WIDTH, clock);
    CanvasGlass info = { .x = APP_X, .y = APP_Y, .width = 242, .height = height,
                         .radius = 22, .blur = CANVAS_BLUR_FROSTED,
                         .tint = accent, .opacity = 115, .rim = 1 };
    CanvasGlass details = { .x = DETAIL_X, .y = APP_Y, .width = DETAIL_WIDTH, .height = height,
                            .radius = 22, .blur = CANVAS_BLUR_FROSTED,
                            .tint = DESKTOP_GLASS, .opacity = 128, .rim = CANVAS_RIM_SOFT };
    sys_canvas_glass(&info);
    sys_canvas_glass(&details);
    text_at(DETAIL_LIST_X, 68, heading, TEXT);
}

static void draw_scene(void) {
    if (workspace->view == HOME) draw_desktop();
    else {
        if (landscape) draw_wide_app();
        else {
            wallpaper();
            char clock[10];
            clock_text(clock);
            draw_top_bar(PORTRAIT_WIDTH, clock);
            CanvasGlass panel = { .x = 12, .y = 24, .width = PORTRAIT_WIDTH - 24,
                                  .height = workspace->view == WIFI_PASSWORD ? 480 : PORTRAIT_HEIGHT - 36,
                                  .radius = 20, .blur = CANVAS_BLUR_FROSTED,
                                  .tint = DESKTOP_GLASS, .opacity = 132, .rim = CANVAS_RIM_SOFT };
            sys_canvas_glass(&panel);
        }
        if (workspace->view == FILES) draw_files();
        else if (workspace->view == USB_FILES) draw_usb_files();
        else if (workspace->view == USB_PREVIEW) draw_preview();
        else if (workspace->view == NETWORK) draw_network();
        else if (workspace->view == WIFI_PASSWORD) draw_password();
        else if (workspace->view == BLUETOOTH) draw_bluetooth();
        draw_controls();
    }
    dirty = 0;
}

static void draw(void) {
    draw_scene();
    sys_canvas_present();
}

static CanvasRect control_rect(const Control* control) {
    return (CanvasRect){ control->x, control->y, control->width, control->height };
}

static CanvasRect transition_anchor(uint32_t action) {
    if (action == STATUS || action == CLOSE_STATUS)
        return (CanvasRect){ desktop_width() - STATUS_WIDTH + 8, 3, STATUS_WIDTH - 16, TOP_HEIGHT - 6 };
    if (action == BACK && workspace->view != HOME) {
        if (workspace->app_anchor.width) return workspace->app_anchor;
        uint32_t slot = workspace->view == TERMINAL ? 0 : workspace->view == BLUETOOTH ? 3 :
                        workspace->view == NETWORK || workspace->view == WIFI_PASSWORD ? 2 : 1;
        return dock_item(slot);
    }
    if ((action == USB_BACK || action == WIFI_CANCEL || action == WIFI_JOIN) && workspace->view_anchors[workspace->view].width)
        return workspace->view_anchors[workspace->view];
    if (workspace->view == HOME) {
        if (status_open) {
            if (action == OPEN_NETWORK) return quick_tile(0);
            if (action == OPEN_BLUETOOTH) return quick_tile(1);
            if (action == OPEN_USB) return quick_tile(2);
        }
        for (uint32_t slot = 0; slot < 4; slot++) {
            if (dock_actions[slot] == action) return dock_item(slot);
        }
    }
    for (const Control* control = controls(); control->action; control++)
        if (control->action == action) return control_rect(control);
    if ((workspace->view == NETWORK && action >= WIFI_ITEM) || (workspace->view == USB_FILES && action >= USB_ITEM)) {
        uint32_t row = action - (workspace->view == NETWORK ? WIFI_ITEM : USB_ITEM);
        if (row < page_rows(workspace->view == NETWORK ? WIFI_ROWS : USB_ROWS)) {
            if (landscape) return (CanvasRect){ DETAIL_LIST_X, DETAIL_LIST_Y + row * 32, DETAIL_WIDTH - 34, 30 };
            uint32_t first_row = workspace->view == NETWORK ? WIFI_FIRST_ROW : USB_FIRST_ROW;
            return (CanvasRect){ 24, (first_row + row * 2) * TEXT_CELL_HEIGHT, 432, 30 };
        }
    }
    return (CanvasRect){ 34, 54, 84, 44 };
}

static uint32_t transition_fraction(uint32_t now) {
    uint32_t elapsed = now - transition.started;
    uint32_t duration = transition.slide_direction ? SLIDE_US : MOTION_US;
    if (elapsed >= duration) return transition.to;
    uint32_t distance = elapsed * MOTION_STEPS / duration;
    if (transition.from <= transition.to)
        return distance < transition.to - transition.from ? transition.from + distance : transition.to;
    return distance < transition.from - transition.to ? transition.from - distance : transition.to;
}

static uint32_t lerp(uint32_t first, uint32_t last, uint32_t progress) {
    return (first * (MOTION_STEPS - progress) + last * progress + MOTION_STEPS / 2) / MOTION_STEPS;
}

static uint32_t ease(uint32_t progress) {
    return progress * progress * (3 * MOTION_STEPS - 2 * progress) / (MOTION_STEPS * MOTION_STEPS);
}

static uint32_t eased_phase(uint32_t progress, uint32_t first, uint32_t last) {
    if (progress <= first) return 0;
    if (progress >= last) return MOTION_STEPS;
    return ease((progress - first) * MOTION_STEPS / (last - first));
}

static uint32_t place_axis(uint32_t center, uint32_t size, uint32_t limit) {
    uint32_t start = center > size / 2 ? center - size / 2 : 0;
    return start > limit - size ? limit - size : start;
}

static void render_workspace(void) {
    if (workspace->view == TERMINAL) {
        terminal_app_open();
        terminal_app_render();
    } else draw_scene();
}

static void save_workspace_preview(void) {
    if (workspace->view == WIFI_PASSWORD) return;
    CanvasMotion capture = { .operation = CANVAS_MOTION_CAPTURE_WORKSPACE, .workspace = active_desktop };
    sys_canvas_motion(&capture);
}

static CanvasRect overview_card(void) {
    uint32_t width = desktop_width(), height = desktop_height();
    uint32_t card_width = width * 73 / 100;
    uint32_t card_height = card_width * height / width;
    return (CanvasRect){(width - card_width) / 2, (height - card_height) / 2,
                        card_width, card_height};
}

static int32_t overview_stride(void) { return (int32_t)overview_card().width + 20; }

static const char* workspace_title(uint32_t view) {
    switch (view) {
        case TERMINAL: return "Console";
        case FILES: case USB_FILES: case USB_PREVIEW: return "Files";
        case NETWORK: case WIFI_PASSWORD: return "Wi-Fi";
        case BLUETOOTH: return "Bluetooth";
        default: return "Home";
    }
}

static void draw_overview(uint32_t progress) {
    uint32_t width = desktop_width(), height = desktop_height();
    sys_canvas_set_color(0);
    sys_canvas_clear();
    uint32_t alpha = progress / 4;
    CanvasRect card = overview_card();
    for (uint32_t slot = 0; slot < DESKTOP_COUNT; slot++) {
        if (!alpha || (overview.phase != OVERVIEW_SHOWN && slot == active_desktop)) continue;
        int32_t offset = ((int32_t)slot - (int32_t)overview.focus) * overview_stride() + overview.offset;
        int32_t x = (int32_t)card.x + offset;
        if (x >= (int32_t)width || x + (int32_t)card.width <= 0) continue;
        CanvasMotion picture = {
            .operation = CANVAS_MOTION_DRAW_WORKSPACE,
            .workspace = slot == active_desktop ? CANVAS_WORKSPACE_FULL_FRAME : slot,
            .surface_alpha = alpha, .destination = card, .radius = 12, .content_dx = offset
        };
        if (!sys_canvas_motion(&picture)) {
            picture.workspace = CANVAS_WORKSPACE_WALLPAPER;
            sys_canvas_motion(&picture);
        }
    }
    if (overview.phase != OVERVIEW_SHOWN) {
        CanvasMotion zoom = {
            .operation = CANVAS_MOTION_DRAW_WORKSPACE, .workspace = CANVAS_WORKSPACE_FULL_FRAME,
            .destination = { lerp(0, card.x, progress), lerp(0, card.y, progress),
                             lerp(width, card.width, progress), lerp(height, card.height, progress) },
            .surface_alpha = 256, .radius = lerp(0, 12, progress)
        };
        sys_canvas_motion(&zoom);
    }
    if (progress >= 3 * MOTION_STEPS / 4) {
        text_at((width - 10 * TEXT_CELL_WIDTH) / 2, card.y - 30, "Workspaces", TEXT);
        if (!overview.offset && progress == MOTION_STEPS) {
            CanvasGlass rim = { .x = card.x, .y = card.y, .width = card.width, .height = card.height,
                                .radius = 12, .rim = CANVAS_RIM_SOFT };
            sys_canvas_glass(&rim);
        }
        const char* label = workspace_title(workspaces[overview.focus].view);
        uint32_t length = 0;
        while (label[length]) length++;
        text_at((width - length * TEXT_CELL_WIDTH) / 2, card.y + card.height + 7, label, TEXT);
        desktop_picker_draw((width - DESKTOP_COUNT * DESKTOP_PICKER_CELL) / 2, height - 28,
                            overview.focus, DESKTOP_COUNT);
    }
    sys_canvas_present();
}

static uint32_t capture_overview_frame(void) {
    CanvasMotion capture = { .operation = CANVAS_MOTION_CAPTURE_HOME };
    return sys_canvas_motion(&capture);
}

static void open_overview(void) {
    if (overview.phase || workspace->view == WIFI_PASSWORD) return;
    transition.active = status_open = pressed = 0;
    contact_id = TOUCH_CONTACTS_MAX;
    if (workspace->view == TERMINAL) {
        terminal_app_cancel_touches();
        terminal_app_render();
    } else draw_scene();
    save_workspace_preview();
    if (!capture_overview_frame()) { sys_canvas_present(); return; }
    overview.phase = OVERVIEW_OPENING;
    overview.started = sys_time_us();
    overview.last = ~0U;
    overview.contact = TOUCH_CONTACTS_MAX;
    overview.focus = active_desktop;
    overview.dragging = overview.scrolling = 0;
    overview.offset = 0;
    wallpaper();
    CanvasMotion backdrop = { .operation = CANVAS_MOTION_CAPTURE_WORKSPACE, .workspace = CANVAS_WORKSPACE_WALLPAPER };
    sys_canvas_motion(&backdrop);
}

static void present_transition(void) {
    uint32_t fraction = transition_fraction(sys_time_us());
    if (transition.slide_direction) {
        if (fraction != transition.last) {
            int32_t distance = (int32_t)lerp(0, desktop_width(), ease(fraction));
            CanvasMotion slide = { .operation = CANVAS_MOTION_SLIDE,
                                   .content_dx = distance * transition.slide_direction };
            if (!sys_canvas_motion(&slide)) {
                render_workspace();
                fraction = transition.to;
            }
            sys_canvas_present();
            transition.last = fraction;
        }
        if (fraction == transition.to) transition.active = 0;
        return;
    }
    if (fraction != transition.last) {
        CanvasRect a = transition.anchor, b = transition.panel;
        /* Release a tight tile first, carry it at a fixed size, then let it
         * open at its destination. Closing plays these phases in reverse. */
        uint32_t compress = eased_phase(fraction, 0, 135);
        uint32_t travel = eased_phase(fraction, 135, 519);
        uint32_t unfold = eased_phase(fraction, 519, MOTION_STEPS);
        uint32_t compact_width = a.width * 3 / 4, compact_height = a.height * 2 / 3;
        if (compact_width > 48) compact_width = 48;
        if (compact_height > 40) compact_height = 40;
        if (!compact_width) compact_width = 1;
        if (!compact_height) compact_height = 1;
        uint32_t width = lerp(a.width, compact_width, compress);
        uint32_t height = lerp(a.height, compact_height, compress);
        uint32_t center_x = lerp(a.x + a.width / 2, b.x + b.width / 2, travel);
        uint32_t center_y = lerp(a.y + a.height / 2, b.y + b.height / 2, travel);
        CanvasRect current = { .width = lerp(width, b.width, unfold),
                               .height = lerp(height, b.height, unfold) };
        current.x = place_axis(center_x, current.width, desktop_width());
        current.y = place_axis(center_y, current.height, desktop_height());
        uint32_t radius = lerp(12, 22, unfold);
        if (radius > current.width / 2) radius = current.width / 2;
        if (radius > current.height / 2) radius = current.height / 2;
        uint32_t reveal = eased_phase(fraction, 685, 1008);
        uint32_t surface = eased_phase(fraction, 0, 135) * (MOTION_STEPS - reveal) / MOTION_STEPS;
        uint32_t shift = 8 * (MOTION_STEPS - reveal) / MOTION_STEPS;
        int32_t dy = a.y > b.y ? (int32_t)shift : -(int32_t)shift;
        int32_t dx = a.x > b.x ? (int32_t)(shift / 3) : -(int32_t)(shift / 3);
        CanvasMotion motion = { .operation = CANVAS_MOTION_DRAW, .source = b, .destination = current,
                                .layer_alpha = reveal / 4, .backdrop_alpha = eased_phase(fraction, 519, MOTION_STEPS) / 4,
                                .surface_alpha = surface / 4, .radius = radius,
                                .tint = RGB(lerp(78, 27, travel), lerp(56, 44, travel), lerp(37, 77, travel)),
                                .content_dx = dx, .content_dy = dy };
        if (!sys_canvas_motion(&motion)) {
            transition.active = 0;
            if (workspace->view == TERMINAL) {
                terminal_app_open();
                terminal_app_render();
                sys_canvas_present();
            } else draw();
            return;
        }
        sys_canvas_present();
        transition.last = fraction;
    }
    if (fraction == transition.to) transition.active = 0;
}

static void start_transition(CanvasRect anchor, uint32_t panel_view, uint32_t closing, uint32_t quick) {
    if (workspace->view == TERMINAL) terminal_app_render();
    else draw_scene();
    CanvasMotion capture = { .operation = closing ? CANVAS_MOTION_CAPTURE_HOME : CANVAS_MOTION_CAPTURE_PANEL };
    if (!sys_canvas_motion(&capture)) { sys_canvas_present(); return; }
    transition.anchor = anchor;
    if (quick) transition.panel = quick_panel();
    else if (panel_view == TERMINAL)
        transition.panel = (CanvasRect){ 0, 0, desktop_width(), desktop_height() };
    else if (!landscape) transition.panel = (CanvasRect){ 12, 24, PORTRAIT_WIDTH - 24, PORTRAIT_HEIGHT - 36 };
    else if (panel_view == WIFI_PASSWORD) transition.panel = (CanvasRect){ 0, APP_Y, WIDE_WIDTH, WIDE_HEIGHT - APP_Y };
    else transition.panel = (CanvasRect){ APP_X, APP_Y, APP_WIDTH, APP_HEIGHT };
    transition.active = 1;
    transition.quick = quick;
    transition.slide_direction = 0;
    transition.started = sys_time_us();
    transition.from = closing ? MOTION_STEPS : 0;
    transition.to = closing ? 0 : MOTION_STEPS;
    transition.last = ~0U;
    transition.tray_contact = TOUCH_CONTACTS_MAX;
}

static uint32_t can_transition(uint32_t action) {
    return (action == BACK && workspace->view != HOME) || action == STATUS || action == CLOSE_STATUS ||
           (action >= OPEN_TERMINAL && action <= OPEN_BLUETOOTH) || action == OPEN_USB ||
           action == USB_BACK || action == WIFI_CANCEL || action == WIFI_JOIN || action >= USB_ITEM;
}

static void select_workspace(uint32_t slot) {
    if (workspace->view == WIFI_PASSWORD) {
        /* The Wi-Fi scan belongs to the device. Discard a passphrase when
         * leaving its prompt so a scan on another desktop cannot retarget it. */
        clear_password();
        workspace->view = NETWORK;
    }
    active_desktop = slot;
    workspace = &workspaces[slot];
    terminal_app_select_desktop(slot);

    transition.active = 0;
    status_open = 0;
    contact_id = TOUCH_CONTACTS_MAX;
    pressed = NONE;
    poll_clock();
    poll_network();
    poll_usb();
    if (workspace->usb_page * page_rows(USB_ROWS) >= usb_count) workspace->usb_page = 0;
    if (workspace->wifi_page * page_rows(WIFI_ROWS) >= wifi_count) workspace->wifi_page = 0;
    if (workspace->view == BLUETOOTH) poll_bluetooth(sys_time_us());
}

static void switch_workspace(uint32_t slot) {
    if (slot >= DESKTOP_COUNT || slot == active_desktop) return;
    if (!transition.active) save_workspace_preview();
    CanvasMotion capture = { .operation = CANVAS_MOTION_CAPTURE_HOME };
    uint32_t captured = sys_canvas_motion(&capture);
    int32_t direction = slot > active_desktop ? 1 : -1;
    select_workspace(slot);
    render_workspace();
    capture.operation = CANVAS_MOTION_CAPTURE_PANEL;
    if (!captured || !sys_canvas_motion(&capture)) {
        sys_canvas_present();
        return;
    }
    transition.active = 1;
    transition.quick = 0;
    transition.slide_direction = direction;
    transition.started = sys_time_us();
    transition.from = 0;
    transition.to = MOTION_STEPS;
    transition.last = ~0U;
}

static void close_overview(uint32_t slot) {
    if (slot >= DESKTOP_COUNT) return;
    if (slot != active_desktop) {
        select_workspace(slot);
        render_workspace();
        if (!capture_overview_frame()) {
            overview.phase = OVERVIEW_OFF;
            sys_canvas_present();
            return;
        }
    }
    overview.phase = OVERVIEW_CLOSING;
    overview.started = sys_time_us();
    overview.last = ~0U;
    overview.focus = active_desktop;
    overview.offset = 0;
    overview.scrolling = 0;
}

static void activate(uint32_t action) {
    if (!action || !enabled(action)) return;
    if (action >= CHANGE_DESKTOP && action - CHANGE_DESKTOP < DESKTOP_COUNT) {
        uint32_t slot = action - CHANGE_DESKTOP;
        if (slot == active_desktop) open_overview();
        else switch_workspace(slot);
        return;
    }
    uint32_t previous_view = workspace->view, previous_status = status_open;
    uint32_t quick = action == STATUS || action == CLOSE_STATUS;
    uint32_t closing = (quick && status_open) || action == BACK || action == USB_BACK ||
                       action == WIFI_CANCEL || action == WIFI_JOIN;
    CanvasRect anchor = {0};
    uint32_t captured = 0;
    if (can_transition(action)) {
        anchor = transition_anchor(action);
        CanvasMotion capture = { .operation = closing ? CANVAS_MOTION_CAPTURE_PANEL : CANVAS_MOTION_CAPTURE_HOME };
        captured = sys_canvas_motion(&capture);
    }
    if (workspace->view == USB_FILES && action >= USB_ITEM && action < USB_ITEM + page_rows(USB_ROWS)) {
        read_preview(workspace->usb_page * page_rows(USB_ROWS) + action - USB_ITEM, 0, usb_generation);
        workspace->view = USB_PREVIEW;
    } else if (workspace->view == NETWORK && action >= WIFI_ITEM && action < WIFI_ITEM + page_rows(WIFI_ROWS)) {
        select_network(workspace->wifi_page * page_rows(WIFI_ROWS) + action - WIFI_ITEM);
    }
    switch (action) {
        case OPEN_TERMINAL: workspace->view = TERMINAL; terminal_app_open(); break;
        case OPEN_FILES: workspace->view = FILES; workspace->file_page = 0; break;
        case OPEN_USB: workspace->view = USB_FILES; workspace->usb_page = 0; poll_usb(); break;
        case USB_BACK: workspace->view = USB_FILES; poll_usb(); break;
        case USB_PREVIOUS: workspace->usb_page--; break;
        case USB_MORE: workspace->usb_page++; break;
        case PREVIEW_MORE:
            if (workspace->preview_next < workspace->preview.length) workspace->preview_pos = workspace->preview_next;
            else read_preview(workspace->preview.index, workspace->preview.offset + workspace->preview.length, workspace->preview.generation);
            break;
        case OPEN_NETWORK: workspace->view = NETWORK; poll_network(); break;
        case OPEN_BLUETOOTH:
            workspace->view = BLUETOOTH;
            workspace->bluetooth_scan_failed = 0;
            workspace->bluetooth_page = 0;
            poll_bluetooth(sys_time_us());
            break;
        case BACK: workspace->view = HOME; break;
        case STATUS:
            status_open = !status_open;
            if (status_open) {
                poll_network();
                poll_usb();
                poll_bluetooth(sys_time_us());
            }
            break;
        case CLOSE_STATUS: status_open = 0; break;
        case PREVIOUS: workspace->file_page--; break;
        case MORE: workspace->file_page++; break;
        case REFRESH: poll_network(); break;
        case WIFI_SCAN: {
            NetScan scan = { .operation = NET_SCAN_START };
            wifi_error = sys_net_scan(&scan);
            wifi_count = workspace->wifi_page = wifi_scan_done = 0;
            wifi_scanning = wifi_error == 0;
            break;
        }
        case WIFI_PREVIOUS: workspace->wifi_page--; break;
        case WIFI_MORE: workspace->wifi_page++; break;
        case WIFI_CANCEL: clear_password(); workspace->view = NETWORK; break;
        case WIFI_JOIN: join_network(); break;
        case SCAN:
            workspace->bluetooth_page = 0;
            workspace->bluetooth_scan_failed = sys_bt_scan_start() <= 0;
            poll_bluetooth(sys_time_us());
            break;
        case BT_PREVIOUS: workspace->bluetooth_page--; break;
        case BT_MORE: workspace->bluetooth_page++; break;
    }
    if (workspace->view != HOME) status_open = 0;
    contact_id = TOUCH_CONTACTS_MAX;
    pressed = NONE;
    dirty = 1;
    if (captured && (workspace->view != previous_view || status_open != previous_status)) {
        if (!closing && workspace->view != previous_view) {
            workspace->view_anchors[workspace->view] = anchor;
            if (previous_view == HOME) workspace->app_anchor = anchor;
        }
        start_transition(anchor, closing ? previous_view : workspace->view, closing, quick);
    }
}

static uint32_t hit(const TouchEvent* event) {
    if (event->x < 0 || event->y < 0) return NONE;
    uint32_t x = (uint32_t)event->x, y = (uint32_t)event->y;
    uint32_t picked_desktop = desktop_picker_hit(PICKER_X, PICKER_Y, event);
    if (picked_desktop < DESKTOP_COUNT) return CHANGE_DESKTOP + picked_desktop;
    if (workspace->view == HOME) {
        uint32_t width = desktop_width();
        if (x >= width - STATUS_WIDTH && x < width && y < STATUS_HIT_HEIGHT) return STATUS;
        if (status_open) {
            if (!in_rect(quick_panel(), x, y)) return CLOSE_STATUS;
            for (uint32_t slot = 0; slot < 3; slot++)
                if (in_rect(quick_tile(slot), x, y)) return quick_actions[slot];
        } else {
            for (uint32_t slot = 0; slot < 4; slot++)
                if (in_rect(dock_item(slot), x, y)) return dock_actions[slot];
        }
        return NONE;
    }
    for (const Control* control = controls(); control->action; control++) {
        if (enabled(control->action) && x >= control->x && x - control->x < control->width &&
            y >= control->y && y - control->y < control->height) return control->action;
    }
    if (landscape && x >= DETAIL_LIST_X && x < DETAIL_X + DETAIL_WIDTH - 10 && y >= DETAIL_LIST_Y) {
        uint32_t row = (y - DETAIL_LIST_Y) / (2 * TEXT_CELL_HEIGHT);
        if (row < WIDE_ROWS) {
            if (workspace->view == USB_FILES && usb_state == USB_MEDIA_READY && workspace->usb_page * WIDE_ROWS + row < usb_count)
                return USB_ITEM + row;
            if (workspace->view == NETWORK && !wifi_scanning && workspace->wifi_page * WIDE_ROWS + row < wifi_count)
                return WIFI_ITEM + row;
        }
    } else if (!landscape && x >= 24 && x < 456) {
        if (workspace->view == USB_FILES && usb_state == USB_MEDIA_READY && y >= USB_FIRST_ROW * TEXT_CELL_HEIGHT) {
            uint32_t row = (y - USB_FIRST_ROW * TEXT_CELL_HEIGHT) / (2U * TEXT_CELL_HEIGHT);
            if (row < USB_ROWS && workspace->usb_page * USB_ROWS + row < usb_count) return USB_ITEM + row;
        }
        if (workspace->view == NETWORK && !wifi_scanning && y >= WIFI_FIRST_ROW * TEXT_CELL_HEIGHT) {
            uint32_t row = (y - WIFI_FIRST_ROW * TEXT_CELL_HEIGHT) / (2U * TEXT_CELL_HEIGHT);
            if (row < WIFI_ROWS && workspace->wifi_page * WIFI_ROWS + row < wifi_count) return WIFI_ITEM + row;
        }
    }
    return NONE;
}

static void password_key(const KeyEvent* key) {
    if (key->type == KEY_HOME || key->type == KEY_CANCEL) activate(WIFI_CANCEL);
    else if (key->type == KEY_ENTER) activate(WIFI_JOIN);
    else if (key->type == KEY_BACKSPACE && password_length) {
        password[--password_length] = 0;
        dirty = 1;
    } else if (key->type == KEY_TEXT && key->character >= 32 && key->character <= 126 &&
               password_length < NET_PASSPHRASE_MAX) {
        password[password_length++] = (char)key->character;
        password[password_length] = 0;
        dirty = 1;
    }
}

static void handle_touch(const TouchContact* contact) {
    const TouchEvent* event = &contact->event;
    uint32_t action = hit(event);
    if (workspace->view == WIFI_PASSWORD) {
        KeyEvent key;
        if (keyboard_touch(contact, &key)) password_key(&key);
        if (workspace->view != WIFI_PASSWORD) return;
    }
    if (event->type == TOUCH_EVENT_DOWN && contact_id == TOUCH_CONTACTS_MAX && action) {
        contact_id = contact->id;
        pressed = action;
        dirty = 1;
    } else if (contact->id == contact_id) {
        if (event->type == TOUCH_EVENT_MOVE && action != pressed) { pressed = NONE; dirty = 1; }
        if (event->type == TOUCH_EVENT_UP) {
            if (action == pressed) activate(action);
            contact_id = TOUCH_CONTACTS_MAX;
            pressed = NONE;
            dirty = 1;
        }
    }
}

static uint32_t filter_workspace_touch(const TouchContact* contact, uint32_t eligible) {
    const TouchEvent* event = &contact->event;
    if (event->type != TOUCH_EVENT_UP &&
        ((uint32_t)event->x >= desktop_width() || (uint32_t)event->y >= desktop_height()))
        return TOUCH_FILTER_SKIP;
    uint32_t was_captured = workspace_gesture.captured;
    uint32_t action = workspace_gesture_touch(&workspace_gesture, contact, eligible);
    if (action == GESTURE_PASS) return TOUCH_FILTER_PASS;
    if (!was_captured) {
        pressed = NONE;
        contact_id = transition.tray_contact = TOUCH_CONTACTS_MAX;
        if (workspace->view == TERMINAL) terminal_app_cancel_touches();
        dirty = 1;
    }
    if (action == GESTURE_HELD) return TOUCH_FILTER_SKIP;
    pending_gesture = action;
    return TOUCH_FILTER_DEFER;
}

static void handle_workspace_gesture(void) {
    if (pending_gesture == GESTURE_OVERVIEW) open_overview();
    else if (pending_gesture == GESTURE_LEFT && active_desktop + 1 < DESKTOP_COUNT)
        switch_workspace(active_desktop + 1);
    else if (pending_gesture == GESTURE_RIGHT && active_desktop > 0)
        switch_workspace(active_desktop - 1);
    pending_gesture = GESTURE_PASS;
}

static uint32_t neighboring_workspace(uint32_t slot, int direction) {
    if (direction < 0 && slot > 0) return slot - 1;
    if (direction > 0 && slot + 1 < DESKTOP_COUNT) return slot + 1;
    return slot;
}

static void handle_workspace_key(uint32_t command) {
    if (command == KEY_WORKSPACE_OVERVIEW || command == KEY_WORKSPACE_SHOW) open_overview();
    else if (command == KEY_WORKSPACE_PREVIOUS || command == KEY_WORKSPACE_NEXT)
        switch_workspace(neighboring_workspace(active_desktop, command == KEY_WORKSPACE_NEXT ? 1 : -1));
    else if (command < DESKTOP_COUNT) switch_workspace(command);
}

static void scroll_overview(uint32_t slot) {
    overview.offset += ((int32_t)slot - (int32_t)overview.focus) * overview_stride();
    overview.focus = slot;
    if (!overview.offset) return;
    overview.scroll_from = overview.offset;
    overview.scroll_started = sys_time_us();
    overview.scrolling = 1;
}

static uint32_t overview_hit(const TouchEvent* touch) {
    uint32_t x = (desktop_width() - DESKTOP_COUNT * DESKTOP_PICKER_CELL) / 2;
    uint32_t picked = desktop_picker_hit(x, desktop_height() - 28, touch);
    if (picked < DESKTOP_COUNT) return picked;
    CanvasRect card = overview_card();
    card.height += 25;
    for (uint32_t slot = 0; slot < DESKTOP_COUNT; slot++) {
        int32_t dx = ((int32_t)slot - (int32_t)overview.focus) * overview_stride();
        if (touch->x >= 0 && in_rect(card, (uint32_t)(touch->x - dx), (uint32_t)touch->y)) return slot;
    }
    return DESKTOP_COUNT;
}

static void step_overview(void) {
    if (overview.phase != OVERVIEW_SHOWN) {
        uint32_t elapsed = sys_time_us() - overview.started;
        uint32_t progress = elapsed >= OVERVIEW_US ? MOTION_STEPS : ease(elapsed * MOTION_STEPS / OVERVIEW_US);
        uint32_t closing = overview.phase == OVERVIEW_CLOSING;
        if (progress != overview.last) {
            draw_overview(closing ? MOTION_STEPS - progress : progress);
            overview.last = progress;
        }
        if (progress == MOTION_STEPS) overview.phase = closing ? OVERVIEW_OFF : OVERVIEW_SHOWN;
        return;
    }
    if (overview.scrolling) {
        uint32_t elapsed = sys_time_us() - overview.scroll_started;
        uint32_t remaining = elapsed >= OVERVIEW_SCROLL_US ? 0
            : MOTION_STEPS - ease(elapsed * MOTION_STEPS / OVERVIEW_SCROLL_US);
        overview.offset = overview.scroll_from * (int32_t)remaining / MOTION_STEPS;
        overview.scrolling = remaining != 0;
        draw_overview(MOTION_STEPS);
        return;
    }
    KeyEvent key;
    for (uint32_t i = 0; i < 64 && sys_key_read(&key); i++) {
        if (key.type == KEY_HOME || key.type == KEY_CANCEL ||
            (key.type == KEY_WORKSPACE && key.character == KEY_WORKSPACE_OVERVIEW)) {
            close_overview(active_desktop);
            return;
        }
        if (key.type == KEY_WORKSPACE && key.character < DESKTOP_COUNT) {
            close_overview(key.character);
            return;
        }
        if (key.type == KEY_WORKSPACE &&
            (key.character == KEY_WORKSPACE_PREVIOUS || key.character == KEY_WORKSPACE_NEXT ||
             key.character == KEY_WORKSPACE_SCROLL_PREVIOUS || key.character == KEY_WORKSPACE_SCROLL_NEXT)) {
            int next = key.character == KEY_WORKSPACE_NEXT || key.character == KEY_WORKSPACE_SCROLL_NEXT;
            scroll_overview(neighboring_workspace(overview.focus, next ? 1 : -1));
            break;
        }
        if (key.type == KEY_ENTER) {
            close_overview(overview.focus);
            return;
        }
        if (key.type == KEY_TEXT && key.character >= '1' && key.character < '1' + DESKTOP_COUNT) {
            close_overview(key.character - '1');
            return;
        }
    }
    if (overview.scrolling) return;
    int32_t previous = overview.offset;
    TouchContact contact;
    for (uint32_t i = 0; i < 64 && sys_touch_contact_read(&contact); i++) {
        if (contact.id >= TOUCH_CONTACTS_MAX || filter_workspace_touch(&contact, 0) != TOUCH_FILTER_PASS) continue;
        const TouchEvent* touch = &contact.event;
        if (touch->type == TOUCH_EVENT_DOWN && overview.contact == TOUCH_CONTACTS_MAX) {
            overview.contact = contact.id;
            overview.drag_start = touch->x;
            overview.dragging = 0;
        } else if (contact.id == overview.contact) {
            int32_t dx = touch->x - overview.drag_start;
            if (touch->type == TOUCH_EVENT_MOVE && (overview.dragging || dx <= -12 || dx >= 12)) {
                overview.dragging = 1;
                int32_t stride = overview_stride();
                if (dx < -stride) dx = -stride;
                if (dx > stride) dx = stride;
                if ((dx > 0 && overview.focus == 0) || (dx < 0 && overview.focus + 1 == DESKTOP_COUNT)) dx /= 3;
                overview.offset = dx;
            }
            if (touch->type == TOUCH_EVENT_UP) {
                overview.contact = TOUCH_CONTACTS_MAX;
                if (overview.dragging) {
                    scroll_overview(neighboring_workspace(overview.focus, dx < -56 ? 1 : dx > 56 ? -1 : 0));
                    break;
                }
                uint32_t slot = overview_hit(touch);
                if (slot == overview.focus) {
                    close_overview(slot);
                    return;
                }
                if (slot < DESKTOP_COUNT) {
                    scroll_overview(slot);
                    break;
                }
            }
        }
    }
    if (previous != overview.offset) draw_overview(MOTION_STEPS);
}

void home_app_init(void) {
    terminal_net_startup();
    memset(workspaces, 0, sizeof(workspaces));
    active_desktop = 0;
    workspace = workspaces;
    terminal_app_select_desktop(0);
    ConsoleInfo info = {0};
    landscape = sys_console_info(&info) && info.columns > 60 && info.rows <= 30;
    dirty = 1;
    contact_id = TOUCH_CONTACTS_MAX;
    pressed = NONE;
    status_open = 0;
    overview.phase = OVERVIEW_OFF;
    workspace_gesture = (WorkspaceGesture){0};
    pending_gesture = GESTURE_PASS;
    transition.active = 0;
    clear_password();
    wifi_count = workspace->wifi_page = wifi_scanning = wifi_scan_done = 0;
    wifi_error = 0;
    poll_clock();
}

static void reverse_quick_settings(uint32_t open) {
    uint32_t now = sys_time_us();
    transition.from = transition_fraction(now);
    transition.to = open ? MOTION_STEPS : 0;
    transition.started = now;
    status_open = open;
}

static void quick_transition_input(void) {
    TouchContact contact;
    KeyEvent key;
    for (uint32_t i = 0; i < 64 && sys_key_read(&key); i++) {
        if (key.type == KEY_WORKSPACE) {
            if (key.character <= KEY_WORKSPACE_SHOW) { handle_workspace_key(key.character); return; }
        } else if (key.type == KEY_HOME || key.type == KEY_CANCEL) reverse_quick_settings(0);
        else if (key.type == KEY_TEXT && key.character == 'i') reverse_quick_settings(!status_open);
    }
    for (uint32_t i = 0; i < 64 && sys_touch_contact_read(&contact); i++) {
        if (contact.id >= TOUCH_CONTACTS_MAX) continue;
        uint32_t filter = filter_workspace_touch(&contact, 1);
        if (filter == TOUCH_FILTER_DEFER) { handle_workspace_gesture(); return; }
        if (filter == TOUCH_FILTER_SKIP) continue;
        uint32_t tray = hit(&contact.event) == STATUS;
        if (contact.event.type == TOUCH_EVENT_DOWN && tray) transition.tray_contact = contact.id;
        else if (contact.id == transition.tray_contact && contact.event.type != TOUCH_EVENT_DOWN) {
            if (contact.event.type == TOUCH_EVENT_UP && tray) reverse_quick_settings(!status_open);
            if (contact.event.type == TOUCH_EVENT_UP || !tray) transition.tray_contact = TOUCH_CONTACTS_MAX;
        }
    }
}

static void step(int refresh_network, int bluetooth_changed, int usb_changed) {
    if (transition.active) {
        if (transition.quick) quick_transition_input();
        if (transition.active) present_transition();
        if (transition.active) return;
    }
    if (overview.phase) {
        terminal_app_service_hidden(0);
        step_overview();
        return;
    }
    terminal_app_service_hidden(workspace->view == TERMINAL);
    if (workspace->view == HOME) {
        if (refresh_network) { poll_clock(); poll_network(); }
        if (usb_changed) poll_usb();
    }
    if (workspace->view == NETWORK && refresh_network) { poll_network(); fetch_networks(); }
    if ((workspace->view == USB_FILES || workspace->view == USB_PREVIEW) && usb_changed) poll_usb();
    if (workspace->view == BLUETOOTH || (workspace->view == HOME && status_open)) {
        uint32_t now = sys_time_us();
        if (bluetooth_changed || now - bluetooth_polled >= BT_POLL_US) poll_bluetooth(now);
        if (bluetooth_changed) dirty = 1;
    }
    if (workspace->view != TERMINAL) {
        KeyEvent key;
        TouchContact contact;
        for (uint32_t i = 0; i < 64 && !transition.active && !overview.phase &&
             workspace->view != TERMINAL && sys_key_read(&key); i++) {
            if (key.type == KEY_WORKSPACE) {
                handle_workspace_key(key.character);
                if (overview.phase || transition.active) break;
            } else if (workspace->view == WIFI_PASSWORD) password_key(&key);
            else if (workspace->view == HOME && key.type == KEY_TEXT && key.character == 'i') activate(STATUS);
            else if (workspace->view == HOME && status_open && (key.type == KEY_HOME || key.type == KEY_CANCEL))
                activate(CLOSE_STATUS);
            else if (workspace->view == USB_PREVIEW && (key.type == KEY_CANCEL || key.type == KEY_HOME)) activate(USB_BACK);
            else if (key.type == KEY_CANCEL || key.type == KEY_HOME) activate(BACK);
            else if (workspace->view == HOME && (key.type == KEY_ENTER ||
                     (key.type == KEY_TEXT && key.character == '1'))) activate(OPEN_TERMINAL);
            else if (workspace->view == HOME && key.type == KEY_TEXT && key.character == '2') activate(OPEN_FILES);
            else if (workspace->view == HOME && key.type == KEY_TEXT && key.character == '3') activate(OPEN_NETWORK);
            else if (workspace->view == HOME && key.type == KEY_TEXT && key.character == '4') activate(OPEN_BLUETOOTH);
            else if (workspace->view == BLUETOOTH && key.type == KEY_ENTER) activate(SCAN);
            else if (workspace->view == FILES && key.type == KEY_TEXT && key.character == 'u') activate(OPEN_USB);
            else if (workspace->view == NETWORK && key.type == KEY_TEXT && key.character == 's') activate(WIFI_SCAN);
        }
        for (uint32_t i = 0; i < 64 && !transition.active && !overview.phase &&
             workspace->view != TERMINAL && sys_touch_contact_read(&contact); i++) {
            if (contact.id >= TOUCH_CONTACTS_MAX) continue;
            uint32_t filter = filter_workspace_touch(&contact, workspace->view != WIFI_PASSWORD);
            if (filter == TOUCH_FILTER_DEFER) handle_workspace_gesture();
            else if (filter == TOUCH_FILTER_PASS) handle_touch(&contact);
        }
    }
    if (overview.phase) { step_overview(); return; }
    if (transition.active) { present_transition(); return; }
    if (workspace->view == TERMINAL) {
        uint32_t result = terminal_app_step_filtered(filter_workspace_touch);
        if (result == TERMINAL_STEP_RESIZED) {
            landscape = sys_display_mode(DISPLAY_MODE_CURRENT) == DISPLAY_MODE_HORIZONTAL;
            workspace_gesture = (WorkspaceGesture){0};
            for (uint32_t slot = 0; slot < DESKTOP_COUNT; slot++) {
                workspaces[slot].app_anchor = (CanvasRect){0};
                memset(workspaces[slot].view_anchors, 0, sizeof(workspaces[slot].view_anchors));
                workspaces[slot].wifi_page = workspaces[slot].usb_page = workspaces[slot].bluetooth_page = 0;
            }
        } else if (result == TERMINAL_STEP_GESTURE) {
            handle_workspace_gesture();
        } else if (result >= TERMINAL_STEP_DESKTOP) {
            handle_workspace_key(result - TERMINAL_STEP_DESKTOP);
        }
        if (workspace->view == TERMINAL && terminal_app_closed()) activate(BACK);
    }
    if (overview.phase) { step_overview(); return; }
    if (transition.active) { present_transition(); return; }
    if (workspace->view == WIFI_PASSWORD) {
        KeyEvent key;
        if (keyboard_repeat(&key)) password_key(&key);
    }
    if (workspace->view != TERMINAL && dirty) draw();
    else if (workspace->view == WIFI_PASSWORD && keyboard_draw()) sys_canvas_present();
}

void home_app_step(void) {
    step(1, 0, 1);
}

void user_task(void) {
    home_app_init();
    int ready = 0;
    for (;;) {
        /* A timeout also resamples status if the view opened before its first wait. */
        step(!ready || (ready & EVENT_NETWORK), ready & EVENT_BLUETOOTH, !ready || (ready & EVENT_USB));

        uint32_t interests = EVENT_KEY | EVENT_TOUCH;
        uint32_t timeout = EVENT_WAIT_MAX_US;
        if (overview.phase == OVERVIEW_OPENING || overview.phase == OVERVIEW_CLOSING || overview.scrolling) {
            timeout = FRAME_US;
            interests = 0;
        } else if (overview.phase == OVERVIEW_SHOWN) {
            /* The preview is idle until input or a hidden Console job. */
        } else if (transition.active) {
            timeout = FRAME_US;
            if (!transition.quick) interests = 0;
        }
        else if (workspace->view == TERMINAL && terminal_app_needs_frame()) timeout = FRAME_US;
        else if (workspace->view == NETWORK) interests |= EVENT_NETWORK;
        else if (workspace->view == HOME) interests |= EVENT_NETWORK | EVENT_USB | (status_open ? EVENT_BLUETOOTH : 0);
        else if (workspace->view == USB_FILES || workspace->view == USB_PREVIEW) interests |= EVENT_USB;
        else if (workspace->view == WIFI_PASSWORD && keyboard_repeat_pending()) timeout = FRAME_US;
        else if (workspace->view == BLUETOOTH) {
            interests |= EVENT_BLUETOOTH;
            if (bluetooth_status.state == BT_BOOTING || bluetooth_status.state == BT_SCANNING)
                timeout = BT_POLL_US;
        }
        if (timeout > FRAME_US && terminal_app_has_jobs()) timeout = FRAME_US;

        ready = sys_event_wait(interests, timeout);
        if (ready < 0) {
            static const char message[] = "[ERR] Home event wait failed\n";
            sys_console_write(message, sizeof(message) - 1);
            sys_task_exit(ready);
            return;
        }
    }
}
