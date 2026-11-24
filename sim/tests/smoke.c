#include <vantage/kernel/window_manager.h>
#include <vantage/user.h>
#include <vantage/kernel/usb_media.h>
#include <vantage/kernel/platform.h>
#include <SDL2/SDL.h>
#include "../platform/display_sim.h"
#include "../platform/net_sim.h"
#include "../../user/apps/terminal/keyboard.h"
#include "../../user/apps/terminal/desktop_palette.h"

void home_app_init(void);
void home_app_step(void);
static void settle_motion(void);

static int check_pixel(SDL_Renderer* renderer, int x, int y, uint32_t expected) {
    SDL_Rect rect = { x, y, 1, 1 };
    uint32_t pixel = 0;

    if (SDL_RenderReadPixels(renderer, &rect, SDL_PIXELFORMAT_XRGB8888,
                             &pixel, sizeof(pixel)) != 0) {
        SDL_Log("Readback failed: %s", SDL_GetError());
        return 0;
    }
    if ((pixel & 0x00ffffffu) != expected) {
        SDL_Log("Unexpected pixel at (%d, %d): %08x", x, y, pixel);
        return 0;
    }
    return 1;
}

static int check_frosted_rim(SDL_Renderer* renderer, int x, int top) {
    SDL_Rect edge = {x, top, 1, 5};
    uint32_t pixels[5];
    if (SDL_RenderReadPixels(renderer, &edge, SDL_PIXELFORMAT_XRGB8888, pixels, sizeof(pixels[0])))
        return 0;
    uint32_t inside = (pixels[4] >> 16) & 255U;
    if (((pixels[0] >> 16) & 255U) > inside + 50 &&
        ((pixels[1] >> 16) & 255U) > inside + 50) return 1;
    SDL_Log("Expected two bright frost pixels at (%d, %d)", x, top);
    return 0;
}

static int push_click(int x, int y) {
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = x;
    event.button.y = y;
    if (SDL_PushEvent(&event) != 1) return 0;
    event.type = SDL_MOUSEBUTTONUP;
    return SDL_PushEvent(&event) == 1;
}

enum { NETWORK_ROW_WIDTH = 28 * TEXT_CELL_WIDTH };

static int read_ethernet_row(SDL_Renderer* renderer, uint32_t* pixels) {
    SDL_Rect rect = { 3 * TEXT_CELL_WIDTH, 12 * TEXT_CELL_HEIGHT,
                      NETWORK_ROW_WIDTH, TEXT_CELL_HEIGHT };
    return SDL_RenderReadPixels(renderer, &rect, SDL_PIXELFORMAT_XRGB8888,
                                pixels, NETWORK_ROW_WIDTH * sizeof(*pixels)) == 0;
}

static int test_network_refresh(SDL_Renderer* renderer) {
    uint32_t unplugged[NETWORK_ROW_WIDTH * TEXT_CELL_HEIGHT];
    uint32_t current[NETWORK_ROW_WIDTH * TEXT_CELL_HEIGHT];
    if (!push_click(278, 752)) return 0;
    home_app_step();
    settle_motion();
    if (!read_ethernet_row(renderer, unplugged)) return 0;

    for (int cable = 1; cable >= 0; cable--) {
        sim_net_set_cable(cable);
        uint32_t started = SDL_GetTicks();
        do {
            home_app_step();
            if (!read_ethernet_row(renderer, current)) return 0;
            if ((memcmp(current, unplugged, sizeof(current)) != 0) == cable) break;
            if (SDL_GetTicks() - started >= 2000) {
                SDL_Log("Network view did not update for cable state %d", cable);
                return 0;
            }
            SDL_Delay(10);
        } while (1);
    }
    if (!push_click(40, 50)) return 0;
    home_app_step();
    settle_motion();
    return 1;
}

static void put32(uint8_t* data, uint32_t value) {
    for (unsigned int i = 0; i < 4; i++) data[i] = (uint8_t)(value >> (i * 8));
}

static int usb_sector(void* context, uint32_t lba, void* output) {
    (void)context;
    uint8_t* data = output;
    memset(data, 0, USB_FILE_CHUNK);
    if (!lba) {
        data[12] = 2; data[13] = 1; data[14] = 32; data[16] = 1;
        put32(data + 32, 66100); put32(data + 36, 513); put32(data + 44, 2);
        data[510] = 0x55; data[511] = 0xaa;
    } else if (lba == 32) {
        put32(data + 8, 0x0fffffff); put32(data + 12, 4); put32(data + 16, 0x0fffffff);
    } else if (lba == 545) {
        memcpy(data, "HELLO   TXT", 11); data[26] = 3; put32(data + 28, 515);
    } else if (lba == 546) {
        memset(data, 'A', USB_FILE_CHUNK);
    } else if (lba == 547) {
        memcpy(data, "END", 3);
    } else return HW_IO;
    return HW_OK;
}

static int click_and_step(int x, int y) {
    if (!push_click(x, y)) return 0;
    home_app_step();
    return 1;
}

static int open_and_settle(int x, int y) {
    if (!click_and_step(x, y)) return 0;
    settle_motion();
    return 1;
}

static int test_usb_files(SDL_Renderer* renderer) {
    UsbFat32Source source = { NULL, 66100, usb_sector };
    if (usb_media_attach(&source) != HW_OK || !(sys_event_wait(EVENT_USB, 0) & EVENT_USB))
        return 0;
    UsbFileCall status = { .operation = USB_FILES_STATUS };
    if (sys_usb_files(&status) || status.count != 1 ||
        !open_and_settle(202, 752) || !open_and_settle(400, 51) ||
        !open_and_settle(70, 200) || !check_pixel(renderer, 340, 720, DESKTOP_CONTROL))
        return 0;

    /* The first chunk is replayable after the UI reads it. The second comes
     * through the Next action and remount invalidates the original generation. */
    UsbFileCall read = { .operation = USB_FILES_READ, .generation = status.generation };
    if (sys_usb_files(&read) || read.length != 512 || read.data[511] != 'A' ||
        !click_and_step(350, 720)) return 0;
    read.offset = 512;
    if (sys_usb_files(&read) || read.length != 3 || memcmp(read.data, "END", 3) ||
        (fb_canvas_raster().origin[720 * 480 + 340] & 0xffffffU) == DESKTOP_CONTROL) return 0;
    usb_media_detach();
    home_app_step();
    if (sys_usb_files(&read) != FILE_UNAVAILABLE ||
        !open_and_settle(40, 51) || !open_and_settle(40, 51)) return 0;
    return 1;
}

static int test_wifi_and_clock(SDL_Renderer* renderer) {
    enum { CLOCK_WIDTH = 9 * TEXT_CELL_WIDTH };
    SDL_Rect clock = {204, 4, CLOCK_WIDTH, TEXT_CELL_HEIGHT};
    uint32_t before[CLOCK_WIDTH * TEXT_CELL_HEIGHT], after[CLOCK_WIDTH * TEXT_CELL_HEIGHT];
    if (SDL_RenderReadPixels(renderer, &clock, SDL_PIXELFORMAT_XRGB8888, before, CLOCK_WIDTH * 4)) return 0;
    if (!open_and_settle(278, 752) || !click_and_step(350, 310)) return 0;
    uint32_t started = SDL_GetTicks();
    while (SDL_GetTicks() - started < 850) {
        if (sys_event_wait(EVENT_NETWORK, 50 * 1000) < 0) return 0;
        home_app_step();
    }
    /* The strongest virtual network is the WPA2 demo AP. */
    if (!open_and_settle(65, 360)) return 0;
    SDL_Event event;
    SDL_zero(event); event.type = SDL_TEXTINPUT;
    memcpy(event.text.text, "vantage", sizeof("vantage"));
    if (SDL_PushEvent(&event) != 1) return 0;
    home_app_step();
    /* Use the touch symbol page to type the hyphen. */
    if (!click_and_step(100, 760) || !click_and_step(125, 610)) return 0;
    memcpy(event.text.text, "demo", sizeof("demo"));
    if (SDL_PushEvent(&event) != 1) return 0;
    home_app_step();
    if (!open_and_settle(380, 51)) return 0;
    started = SDL_GetTicks();
    NetTime time = {0};
    while (sys_net_time(&time) <= 0 && SDL_GetTicks() - started < 4000) {
        if (sys_event_wait(EVENT_NETWORK, 100000) < 0) return 0;
        home_app_step();
    }
    NetStatus status;
    if (!time.synced || sys_net_status(&status) || status.link != NET_LINK_UP ||
        status.configuration != NET_ADDRESS_BOUND || !open_and_settle(40, 51)) return 0;
    home_app_step();
    return !SDL_RenderReadPixels(renderer, &clock, SDL_PIXELFORMAT_XRGB8888, after, CLOCK_WIDTH * 4) &&
           memcmp(before, after, sizeof(before)) != 0;
}

static int test_glass(void) {
    CanvasRaster raster = fb_canvas_raster();
    for (uint32_t y = 0; y < 80; y++)
        for (uint32_t x = 0; x < 80; x++)
            raster.origin[y * raster.width + x] = x < 40 ? RGB(255, 0, 0) : RGB(0, 0, 255);

    CanvasGlass glass = { .x = 16, .y = 16, .width = 48, .height = 48, .radius = 16,
                          .blur = CANVAS_BLUR_HEAVY };
    if (!sys_canvas_glass(&glass)) return 0;
    uint32_t corner = raster.origin[16 * raster.width + 16];
    uint32_t seam = raster.origin[40 * raster.width + 39];
    if (corner != RGB(255, 0, 0) || !(seam >> 16) || !(seam & 255U)) return 0;
    glass.opacity = 256;
    if (sys_canvas_glass(&glass)) return 0;
    glass.opacity = 0;
    glass.x = raster.width;
    return !sys_canvas_glass(&glass);
}

static int test_motion_content_size(void) {
    CanvasRaster raster = fb_canvas_raster();
    sys_canvas_set_color(0);
    sys_canvas_clear();
    const CanvasMotion before = { .operation = CANVAS_MOTION_CAPTURE_HOME };
    const CanvasMotion after = { .operation = CANVAS_MOTION_CAPTURE_PANEL };
    if (!sys_canvas_motion(&before)) return 0;
    for (uint32_t y = 105; y < 108; y++) raster.origin[y * raster.width + 80] = 0x00ffffffU;
    if (!sys_canvas_motion(&after)) return 0;
    CanvasMotion paint = { .operation = CANVAS_MOTION_DRAW, .source = { 40, 80, 120, 70 },
                           .destination = { 70, 90, 48, 40 }, .layer_alpha = 256,
                           .content_dx = 3, .content_dy = 4 };
    if (!sys_canvas_motion(&paint)) return 0;
    uint32_t pixel = 109 * raster.width + 83;
    return raster.origin[pixel] == 0x00ffffffU && raster.origin[pixel - 1] == 0 &&
           raster.origin[pixel + 1] == 0 && raster.origin[pixel + raster.width * 2] == 0x00ffffffU;
}

static int test_slide(void) {
    CanvasRaster raster = fb_canvas_raster();
    uint32_t second = raster.width / 2;
    sys_canvas_set_color(RGB(120, 30, 50));
    sys_canvas_clear();
    CanvasMotion frame = { .operation = CANVAS_MOTION_CAPTURE_HOME };
    if (!sys_canvas_motion(&frame)) return 0;
    sys_canvas_set_color(RGB(30, 80, 140));
    sys_canvas_clear();
    frame.operation = CANVAS_MOTION_CAPTURE_PANEL;
    if (!sys_canvas_motion(&frame)) return 0;
    frame.operation = CANVAS_MOTION_SLIDE;
    frame.content_dx = (int32_t)second;
    if (!sys_canvas_motion(&frame) || raster.origin[second - 1] != RGB(120, 30, 50) ||
        raster.origin[second] != RGB(30, 80, 140)) return 0;
    frame.content_dx = -(int32_t)second;
    if (!sys_canvas_motion(&frame) || raster.origin[second - 1] != RGB(30, 80, 140) ||
        raster.origin[second] != RGB(120, 30, 50)) return 0;
    frame.content_dx = (int32_t)raster.width + 1;
    return !sys_canvas_motion(&frame);
}

static int capture_frame(SDL_Renderer* renderer, const char* path) {
    int width, height;
    if (SDL_GetRendererOutputSize(renderer, &width, &height)) return 0;
    SDL_Surface* frame = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_XRGB8888);
    if (!frame) return 0;
    int success = !SDL_RenderReadPixels(renderer, NULL, frame->format->format, frame->pixels, frame->pitch)
                  && !SDL_SaveBMP(frame, path);
    SDL_FreeSurface(frame);
    return success;
}

static uint32_t frame_signature(void) {
    CanvasRaster raster = fb_canvas_raster();
    uint32_t signature = 2166136261U;
    for (uint32_t i = 0; i < raster.width * raster.height; i += 13)
        signature = (signature ^ raster.origin[i]) * 16777619U;
    return signature;
}

static void settle_motion(void) {
    uint32_t start = SDL_GetTicks();
    do {
        sys_event_wait(0, 10000);
        home_app_step();
    } while (SDL_GetTicks() - start < 350);
}

static int capture_desktop(SDL_Renderer* renderer, const char* prefix, const char* name) {
    if (!prefix) return 1;
    char path[1024];
    if (SDL_snprintf(path, sizeof(path), "%s-%s.bmp", prefix, name) >= (int)sizeof(path)) return 0;
    return capture_frame(renderer, path);
}

static int type_text(const char* text) {
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_TEXTINPUT;
    SDL_strlcpy(event.text.text, text, sizeof(event.text.text));
    if (SDL_PushEvent(&event) != 1) return 0;
    home_app_step();
    return 1;
}

static int press_key(SDL_Keycode key) {
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = key;
    if (SDL_PushEvent(&event) != 1) return 0;
    home_app_step();
    return 1;
}

static int finger(uint32_t type, unsigned int id, int x, int y) {
    SDL_Event event;
    SDL_zero(event);
    event.type = type;
    event.tfinger.fingerId = id;
    event.tfinger.touchId = 1;
    event.tfinger.x = ((float)x + 0.5f) / 800;
    event.tfinger.y = ((float)y + 0.5f) / 480;
    return SDL_PushEvent(&event) == 1;
}

static int swipe_workspace(int dx) {
    for (unsigned int i = 0; i < 3; i++)
        if (!finger(SDL_FINGERDOWN, i, 320 + 100 * (int)i, 110 + 40 * (int)i)) return 0;
    for (unsigned int i = 0; i < 3; i++)
        if (!finger(SDL_FINGERMOTION, i, 320 + 100 * (int)i + dx, 115 + 40 * (int)i)) return 0;
    home_app_step();
    for (unsigned int i = 0; i < 3; i++)
        if (!finger(SDL_FINGERUP, i, 320 + 100 * (int)i + dx, 115 + 40 * (int)i)) return 0;
    settle_motion();
    return 1;
}

static int pinch_workspace(int moved_left, int moved_right) {
    if (!finger(SDL_FINGERDOWN, 1, 250, 160) || !finger(SDL_FINGERDOWN, 2, 550, 160) ||
        !finger(SDL_FINGERMOTION, 1, 250 + moved_left, 160) ||
        !finger(SDL_FINGERMOTION, 2, 550 + moved_right, 160)) return 0;
    home_app_step();
    if (!finger(SDL_FINGERUP, 1, 250 + moved_left, 160) ||
        !finger(SDL_FINGERUP, 2, 550 + moved_right, 160)) return 0;
    settle_motion();
    return 1;
}

static int wheel_workspace(int direction) {
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_MOUSEWHEEL;
    event.wheel.y = -direction;
    if (SDL_PushEvent(&event) != 1) return 0;
    home_app_step();
    settle_motion();
    return 1;
}

static int layout_matches(SDL_Window* window, int mode, int width, int height) {
    int actual_width, actual_height;
    SDL_GetWindowSize(window, &actual_width, &actual_height);
    ConsoleInfo info;
    return actual_width == width && actual_height == height &&
           sys_display_mode(DISPLAY_MODE_CURRENT) == mode && sys_console_info(&info) &&
           info.columns == (uint32_t)width / TEXT_CELL_WIDTH &&
           info.rows == (uint32_t)height / TEXT_CELL_HEIGHT;
}

static int test_display_mode(SDL_Window* window) {
    if (!open_and_settle(286, 432) ||
        !type_text("mode portrait") || !press_key(SDLK_RETURN) ||
        !layout_matches(window, DISPLAY_MODE_PORTRAIT, 480, 800)) return 0;
    if (!type_text("mode horizontal extra") || !press_key(SDLK_RETURN) ||
        !layout_matches(window, DISPLAY_MODE_PORTRAIT, 480, 800)) return 0;
    if (!press_key(SDLK_ESCAPE)) return 0;
    settle_motion();
    if (!open_and_settle(126, 752) ||
        !type_text("mode landscape") || !press_key(SDLK_RETURN) ||
        !layout_matches(window, DISPLAY_MODE_HORIZONTAL, 800, 480)) return 0;
    if (!type_text("mode horizontal ") || !press_key(SDLK_RETURN) ||
        !layout_matches(window, DISPLAY_MODE_HORIZONTAL, 800, 480)) return 0;
    if (!press_key(SDLK_ESCAPE)) return 0;
    settle_motion();
    return 1;
}

static int test_workspaces(SDL_Renderer* renderer, const char* prefix) {
    if (!open_and_settle(286, 432) || !type_text("echo first workspace")) return 0;
    uint32_t first_terminal = frame_signature();
    if (!capture_desktop(renderer, prefix, "workspace-one")) return 0;
    if (!swipe_workspace(-72)) return 0;
    if (!open_and_settle(286, 432) || !type_text("echo second workspace") ||
        !press_key(SDLK_RETURN)) return 0;
    uint32_t second_terminal = frame_signature();
    if (!capture_desktop(renderer, prefix, "workspace-two")) return 0;
    if (first_terminal == second_terminal || !swipe_workspace(72)) return 0;
    if (frame_signature() != first_terminal) {
        capture_desktop(renderer, prefix, "workspace-one-restored");
        SDL_Log("Workspace 1 did not restore its pending Console input");
        return 0;
    }
    if (!pinch_workspace(72, 72) || frame_signature() != first_terminal) {
        SDL_Log("Parallel two-finger movement triggered a pinch");
        return 0;
    }
    if (!pinch_workspace(56, -56) || frame_signature() == first_terminal ||
        !check_pixel(renderer, 12, 20, 0) || !capture_desktop(renderer, prefix, "overview")) return 0;
    uint32_t first_preview = frame_signature();
    if (!wheel_workspace(1) || frame_signature() == first_preview) return 0;
    uint32_t second_preview = frame_signature();
    if (!wheel_workspace(1) || frame_signature() == second_preview || !click_and_step(400, 238)) return 0;
    settle_motion();
    if (!open_and_settle(362, 432) || !check_frosted_rim(renderer, 74, 54)) {
        capture_desktop(renderer, prefix, "workspace-three");
        return 0;
    }
    uint32_t files = frame_signature();
    if (!press_key(SDLK_F4)) return 0;
    settle_motion();
    if (frame_signature() == files || !capture_desktop(renderer, prefix, "overview-saved")) return 0;
    uint32_t last_preview = frame_signature();
    if (!finger(SDL_FINGERDOWN, 0, 340, 210) || !finger(SDL_FINGERMOTION, 0, 520, 210) ||
        !finger(SDL_FINGERUP, 0, 520, 210)) return 0;
    home_app_step();
    settle_motion();
    if (frame_signature() == last_preview || !press_key(SDLK_ESCAPE)) return 0;
    settle_motion();
    if (frame_signature() != files) { SDL_Log("Closing overview did not restore Files"); return 0; }
    if (!press_key(SDLK_F2)) return 0;
    settle_motion();
    if (frame_signature() != second_terminal) {
        capture_desktop(renderer, prefix, "workspace-two-restored");
        SDL_Log("Workspace 2 did not restore its Console output");
        return 0;
    }
    if (!press_key(SDLK_F3)) return 0;
    settle_motion();
    if (frame_signature() == files) return 1;
    SDL_Log("Workspace 3 did not restore Files");
    return 0;
}

static int tap_wide_key(int x, int y, uint32_t expected_type, uint32_t expected_char) {
    TouchContact contact = { .event = {TOUCH_EVENT_DOWN, x, y} };
    KeyEvent event = {0};
    if (keyboard_touch(&contact, &event)) return 0;
    contact.event.type = TOUCH_EVENT_UP;
    if (keyboard_touch(&contact, &event) != (uint32_t)(expected_type != KEY_NONE)) return 0;
    return event.type == expected_type && event.character == expected_char;
}

static int test_wide_keyboard(void) {
    if (keyboard_init(100, 30) != 20 || !keyboard_draw()) return 0;
    return tap_wide_key(108, 343, KEY_TEXT, 'q') &&
           tap_wide_key(205, 457, KEY_NONE, 0) &&
           tap_wide_key(108, 343, KEY_TEXT, '1') &&
           tap_wide_key(121, 419, KEY_NONE, 0) &&
           tap_wide_key(108, 343, KEY_TEXT, '!') &&
           tap_wide_key(205, 457, KEY_NONE, 0) &&
           tap_wide_key(108, 343, KEY_TEXT, 'q') &&
           tap_wide_key(659, 457, KEY_ENTER, 0);
}

static int test_high_density(void) {
    sim_enable_hd();
    env_Init(800, 480);
    sim_set_coordinate_overlay(0);
    SDL_Window* window = SDL_GetWindowFromID(1);
    if (!window || sim_backbuffer_bytes() != 1600U * 960U * 4U) return 1;
    int width, height;
    SDL_GetWindowSize(window, &width, &height);
    if (width <= 800 || width * 3 != height * 5) return 1;
    SDL_Event click;
    SDL_zero(click);
    click.type = SDL_MOUSEBUTTONDOWN;
    click.button.windowID = SDL_GetWindowID(window);
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = width / 2;
    click.button.y = height / 2;
    if (SDL_PushEvent(&click) != 1) return 1;
    TouchEvent touch;
    if (!sys_touch_read(&touch) || touch.type != TOUCH_EVENT_DOWN ||
        touch.x < 399 || touch.x > 400 || touch.y < 239 || touch.y > 240) {
        SDL_Log("HD window click mapped to (%d, %d)", touch.x, touch.y);
        return 1;
    }
    if (!sys_canvas_wallpaper()) return 1;
    CanvasRaster raster = fb_canvas_raster();
    uint32_t separate_pixels = 0;
    for (uint32_t x = 400; x < 1200; x += 2)
        separate_pixels += raster.origin[600 * raster.width + x] != raster.origin[600 * raster.width + x + 1];
    if (separate_pixels < 50) { SDL_Log("HD wallpaper fell back to the Pi raster"); return 1; }

    sys_canvas_set_color(0);
    sys_canvas_clear();
    CanvasOverlay text = { .kind = CANVAS_OVERLAY_TEXT, .text = "A", .foreground = 0xffffff };
    if (!sys_canvas_overlay(&text)) return 1;
    uint32_t shaded_pixels = 0;
    for (uint32_t y = 0; y < 32; y++) {
        const uint32_t* line = raster.origin + y * raster.width;
        for (uint32_t x = 0; x < 16; x++) shaded_pixels += line[x] > 0 && line[x] < 0xffffff;
    }
    if (!shaded_pixels) { SDL_Log("HD font did not draw antialiased glyphs"); return 1; }
    if (sys_display_mode(DISPLAY_MODE_PORTRAIT) != DISPLAY_MODE_VOLATILE ||
        !sys_canvas_wallpaper()) return 1;
    raster = fb_canvas_raster();
    SDL_GetWindowSize(window, &width, &height);
    if (raster.width != 960 || raster.height != 1600 || width * 5 != height * 3) return 1;
    SDL_Quit();
    return 0;
}

static int test_landscape(const char* prefix) {
    env_Init(800, 480);
    sim_set_coordinate_overlay(0);
    sim_net_attach();
    SDL_Window* window = SDL_GetWindowFromID(1);
    SDL_Renderer* renderer = window ? SDL_GetRenderer(window) : NULL;
    int width, height;
    if (!renderer) return 1;
    SDL_GetWindowSize(window, &width, &height);
    if (width != 800 || height != 480 || !test_motion_content_size() || !test_slide()) return 1;
    home_app_init();
    home_app_step();
    uint32_t home = frame_signature();
    uint32_t wallpaper_pixel = fb_canvas_raster().origin[302 * 800 + 38] & 0xffffff;
    if (!click_and_step(112, 99) || frame_signature() != home) return 1;
    if (!capture_desktop(renderer, prefix, "home") || !click_and_step(748, 12)) return 1;
    SDL_Delay(95);
    home_app_step();
    uint32_t partial = frame_signature();
    if (partial == home || !capture_desktop(renderer, prefix, "opening") ||
        !click_and_step(748, 12)) return 1;
    settle_motion();
    if (frame_signature() != home) { SDL_Log("Quick settings did not reverse onto Home"); return 1; }

    if (!click_and_step(748, 12)) return 1;
    settle_motion();
    if (frame_signature() == partial || !capture_desktop(renderer, prefix, "quick") ||
        !click_and_step(420, 124)) return 1;
    settle_motion();
    if (!click_and_step(709, 76)) return 1;
    uint32_t started = SDL_GetTicks();
    while (SDL_GetTicks() - started < 900) {
        if (sys_event_wait(EVENT_NETWORK, 50000) < 0) return 1;
        home_app_step();
    }
    if (!capture_desktop(renderer, prefix, "network") || !click_and_step(350, 126)) return 1;
    settle_motion();
    if (!capture_desktop(renderer, prefix, "password") || !type_text("vantage-demo") ||
        !click_and_step(708, 76)) return 1;
    settle_motion();
    started = SDL_GetTicks();
    NetTime time = {0};
    while (sys_net_time(&time) <= 0 && SDL_GetTicks() - started < 4000) {
        if (sys_event_wait(EVENT_NETWORK, 100000) < 0) return 1;
        home_app_step();
    }
    NetStatus status;
    if (!time.synced || sys_net_status(&status) || status.link != NET_LINK_UP ||
        status.configuration != NET_ADDRESS_BOUND) {
        SDL_Log("Landscape Wi-Fi failed to associate and sync");
        return 1;
    }
    if (!click_and_step(55, 76)) return 1;
    settle_motion();

    UsbFat32Source source = { NULL, 66100, usb_sector };
    if (usb_media_attach(&source) != HW_OK) return 1;
    home_app_step();
    if (!click_and_step(352, 441)) return 1;
    settle_motion();
    if (!click_and_step(704, 76)) return 1;
    settle_motion();
    if (!click_and_step(350, 126)) return 1;
    settle_motion();
    if (!capture_desktop(renderer, prefix, "files") || !click_and_step(704, 420)) return 1;
    UsbFileCall usb = { .operation = USB_FILES_STATUS };
    if (sys_usb_files(&usb)) return 1;
    UsbFileCall read = { .operation = USB_FILES_READ, .generation = usb.generation, .offset = 512 };
    if (sys_usb_files(&read) || read.length != 3 || memcmp(read.data, "END", 3)) {
        SDL_Log("Landscape Files failed to read across a sector");
        return 1;
    }
    if (!click_and_step(55, 76)) return 1;
    settle_motion();
    if (!click_and_step(55, 76)) return 1;
    settle_motion();
    if (!click_and_step(514, 432)) return 1;
    settle_motion();
    if (!capture_desktop(renderer, prefix, "bluetooth") || !click_and_step(55, 76)) return 1;
    settle_motion();
    if (!click_and_step(286, 432)) return 1;
    settle_motion();
    if (!type_text("help") || !press_key(SDLK_RETURN) ||
        !capture_desktop(renderer, prefix, "console")) return 1;
    /* The transcript surface is padded on both sides of the 800px canvas. */
    if (!check_frosted_rim(renderer, 71, 22) ||
        !check_pixel(renderer, 30, 270, DESKTOP_INK) ||
        !check_pixel(renderer, 769, 270, DESKTOP_INK) ||
        !click_and_step(60, 36)) return 1;
    settle_motion();
    if (!check_pixel(renderer, 38, 302, wallpaper_pixel)) return 1;
    if (!test_display_mode(window) || !check_pixel(renderer, 38, 302, wallpaper_pixel)) {
        SDL_Log("Live display mode switch failed");
        return 1;
    }
    if (!test_workspaces(renderer, prefix)) { SDL_Log("Workspace views or Console input did not resume"); return 1; }
    if (!test_wide_keyboard()) { SDL_Log("Landscape keyboard switching failed"); return 1; }
    SDL_Quit();
    return 0;
}

int main(int argc, char* argv[]) {
    if (argc > 1 && !strcmp(argv[1], "--hd")) return test_high_density();
    if (argc > 1 && !strcmp(argv[1], "--landscape")) return test_landscape(argc > 2 ? argv[2] : NULL);
    SDL_Event event;
    SDL_Window* window;
    SDL_Renderer* renderer;
    TouchEvent touch;
    int width, height;
    Window test_window = { 0 };

    env_Init(480, 800);
    window = SDL_GetWindowFromID(1);
    renderer = window ? SDL_GetRenderer(window) : NULL;
    if (!renderer) {
        SDL_Log("Simulator initialization failed: %s", SDL_GetError());
        return 1;
    }
    SDL_GetWindowSize(window, &width, &height);
    if (width != 480 || height != 800 || sys_touch_read(&touch) != 0 ||
        touch.type != TOUCH_EVENT_NONE) {
        return 1;
    }
    if (sys_event_wait(EVENT_ALL + 1, 0) != -1 ||
        sys_event_wait(0, EVENT_WAIT_MAX_US + 1) != -1 ||
        sys_event_wait(EVENT_TOUCH, 0) != 0 || sys_event_wait(0, 2000) != 0) return 1;

    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 120;
    event.button.y = 240;
    if (SDL_PushEvent(&event) != 1 || sys_event_wait(EVENT_TOUCH, 0) != EVENT_TOUCH ||
        sys_event_wait(EVENT_TOUCH, 8000) != EVENT_TOUCH || sys_touch_read(&touch) != 1 ||
        touch.type != TOUCH_EVENT_DOWN || touch.x != 120 || touch.y != 240) {
        SDL_Log("Mouse press did not reach the syscall dispatcher");
        return 1;
    }

    sys_canvas_set_color(RGB(10, 10, 30));
    sys_canvas_clear();
    sys_canvas_set_color(RGB(255, 255, 255));
    sys_canvas_fill_circle(touch.x, touch.y, 12);
    sys_canvas_present();
    if (!check_pixel(renderer, 0, 0, RGB(10, 10, 30)) ||
        !check_pixel(renderer, 120, 240, RGB(255, 255, 255)) ||
        !check_pixel(renderer, 140, 240, RGB(10, 10, 30)) ||
        !check_pixel(renderer, 12, 12, RGB(255, 255, 255)) ||
        !check_pixel(renderer, 36, 12, RGB(0, 0, 0)) ||
        !check_pixel(renderer, 39, 12, RGB(255, 255, 255))) {
        return 1;
    }

    SDL_zero(event);
    event.type = SDL_MOUSEMOTION;
    event.motion.x = 200;
    event.motion.y = 300;
    if (sys_touch_read(&touch) != 0 || touch.type != TOUCH_EVENT_NONE ||
        SDL_PushEvent(&event) != 1 || sys_touch_read(&touch) != 1 ||
        touch.type != TOUCH_EVENT_MOVE || touch.x != 200 || touch.y != 300) {
        SDL_Log("Move failed: type=%d at %d,%d", touch.type, touch.x, touch.y);
        return 1;
    }
    sys_canvas_present();
    if (!check_pixel(renderer, 36, 12, RGB(255, 255, 255)) ||
        !check_pixel(renderer, 108, 21, RGB(0, 0, 0))) {
        SDL_Log("Coordinate overlay did not update");
        return 1;
    }

    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONUP;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 220;
    event.button.y = 320;
    if (SDL_PushEvent(&event) != 1 || sys_touch_read(&touch) != 1 ||
        touch.type != TOUCH_EVENT_UP || touch.x != 220 || touch.y != 320 ||
        sys_touch_read(&touch) != 0 || touch.type != TOUCH_EVENT_NONE) {
        SDL_Log("Release failed: type=%d at %d,%d", touch.type, touch.x, touch.y);
        return 1;
    }

    /* Press and release within one frame must not disappear. */
    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 40;
    event.button.y = 50;
    if (SDL_PushEvent(&event) != 1) return 1;
    event.type = SDL_MOUSEBUTTONUP;
    if (SDL_PushEvent(&event) != 1) return 1;
    sys_canvas_present();
    if (!sys_touch_read(&touch) || touch.type != TOUCH_EVENT_DOWN ||
        touch.x != 40 || touch.y != 50 ||
        !sys_touch_read(&touch) || touch.type != TOUCH_EVENT_UP ||
        touch.x != 40 || touch.y != 50 ||
        sys_touch_read(&touch) || touch.type != TOUCH_EVENT_NONE) {
        SDL_Log("Quick click failed: type=%d at %d,%d", touch.type, touch.x, touch.y);
        return 1;
    }
    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 60;
    event.button.y = 70;
    if (SDL_PushEvent(&event) != 1) return 1;
    SDL_zero(event);
    event.type = SDL_WINDOWEVENT;
    event.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    if (SDL_PushEvent(&event) != 1 ||
        !sys_touch_read(&touch) || touch.type != TOUCH_EVENT_DOWN ||
        !sys_touch_read(&touch) || touch.type != TOUCH_EVENT_UP ||
        touch.x != 60 || touch.y != 70) return 1;

    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = -10;
    event.button.y = -20;
    if (SDL_PushEvent(&event) != 1 || !sys_touch_read(&touch) ||
        touch.type != TOUCH_EVENT_DOWN || touch.x != 0 || touch.y != 0) return 1;
    SDL_zero(event);
    event.type = SDL_MOUSEMOTION;
    event.motion.x = width + 120;
    event.motion.y = height + 100;
    if (SDL_PushEvent(&event) != 1 || !sys_touch_read(&touch) ||
        touch.type != TOUCH_EVENT_MOVE || touch.x != width - 1 ||
        touch.y != height - 1) return 1;
    event.motion.x = width + 220;
    event.motion.y = height + 200;
    if (SDL_PushEvent(&event) != 1 || sys_touch_read(&touch) ||
        touch.type != TOUCH_EVENT_NONE || touch.x != width - 1 ||
        touch.y != height - 1) return 1;
    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONUP;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = -50;
    event.button.y = height + 100;
    if (SDL_PushEvent(&event) != 1 || !sys_touch_read(&touch) ||
        touch.type != TOUCH_EVENT_UP || touch.x != 0 ||
        touch.y != height - 1) return 1;
    sys_canvas_set_color(RGB(10, 10, 30));
    sys_canvas_clear();
    sys_canvas_present();
    if (!check_pixel(renderer, 120, 240, RGB(10, 10, 30))) {
        return 1;
    }

    test_window.w = 480;
    test_window.h = 800;
    touch.type = TOUCH_EVENT_DOWN;
    touch.x = 100;
    touch.y = 750;
    env_ListenTouch(&test_window, &touch);
    touch.type = TOUCH_EVENT_MOVE;
    touch.y = 650;
    env_ListenTouch(&test_window, &touch);
    if (test_window.h != 700 || test_window.w != 430) return 1;
    touch.type = TOUCH_EVENT_NONE;
    env_ListenTouch(&test_window, &touch);
    if (test_window.h != 700) return 1;
    touch.type = TOUCH_EVENT_UP;
    env_ListenTouch(&test_window, &touch);
    if (test_window.x != 0 || test_window.y != 0 ||
        test_window.w != 480 || test_window.h != 800) return 1;

    sim_set_coordinate_overlay(0);
    if (!test_glass()) { SDL_Log("Backdrop blur or rounded clipping failed"); return 1; }
    sim_net_attach();
    home_app_init();
    home_app_step();
    uint32_t home_signature = frame_signature();
    uint32_t home_sample = fb_canvas_raster().origin[200 * 480 + 30] & 0xffffff;
    if (argc == 2 && !capture_frame(renderer, argv[1])) return 1;
    if (!click_and_step(64, 54) || frame_signature() != home_signature) return 1;

    if (!open_and_settle(450, 12) ||
        !open_and_settle(108, 124) || !check_frosted_rim(renderer, 69, 32) ||
        !open_and_settle(40, 50)) return 1;

    if (!test_network_refresh(renderer)) return 1;
    if (!test_usb_files(renderer)) { SDL_Log("USB Files workflow failed"); return 1; }
    if (!test_wifi_and_clock(renderer)) { SDL_Log("Wi-Fi join or network clock failed"); return 1; }

    if (!open_and_settle(354, 752) || !check_frosted_rim(renderer, 69, 32) ||
        !open_and_settle(40, 50) || !check_pixel(renderer, 30, 200, home_sample)) return 1;

    SDL_zero(event);
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_RETURN;
    if (SDL_PushEvent(&event) != 1) return 1;
    home_app_step();
    settle_motion();
    if (!check_frosted_rim(renderer, 71, 22)) return 1;
    event.key.keysym.sym = SDLK_ESCAPE;
    if (SDL_PushEvent(&event) != 1) return 1;
    home_app_step();
    settle_motion();
    if (!check_pixel(renderer, 30, 200, home_sample)) return 1;

    SDL_Quit();
    return 0;
}
