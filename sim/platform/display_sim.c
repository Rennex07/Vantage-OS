/* SDL2 platform backend for the Vantage-OS simulator.
 *
 * Implements the seam declared in vantage/kernel/platform.h. Built only by
 * sim/CMakeLists.txt; this file is never compiled into kernel8.img.
 */

#include <vantage/kernel/platform.h>
#include <vantage/platform/pi4/io.h>
#include <vantage/abi/console.h>
#include <vantage/abi/graphics.h>
#include "display_sim.h"

#include "SDL2/SDL.h"

#ifdef VANTAGE_WINDOWS_TOUCHPAD
void sim_install_touchpad(SDL_Window* window);
static Uint32 workspace_event;

void sim_post_workspace(uint32_t command) {
    if (!workspace_event || workspace_event == (Uint32)-1) return;
    SDL_Event event;
    SDL_zero(event);
    event.type = workspace_event;
    event.user.code = (Sint32)command;
    SDL_PushEvent(&event);
}
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#endif

/* Without this the process is DPI-unaware, so Windows bitmap-stretches the
 * entire window by the system scale factor: a 480x800 canvas becomes 720x1200
 * on a 150% display and overflows the screen. Marking the process per-monitor
 * aware and pairing it with SDL_WINDOW_ALLOW_HIGHDPI makes the window that many
 * real pixels regardless of the desktop scale setting. */
static void claim_dpi_awareness(void) {
#if defined(_WIN32)
    /* Windows 10 1703+. Falls back below if unavailable. */
    if (SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        return;
    }
    SetProcessDPIAware();
#endif
}

static uint32_t* backBuffer;
static uint32_t canvasW;
static uint32_t canvasH;
static uint32_t renderScale = 1;

static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Texture* texture;
static uint32_t lastFrame;
static int windowUnits;

typedef struct {
    SDL_TouchID device;
    SDL_FingerID finger;
    int active;
    int x, y;
} TouchSlot;

static TouchSlot touchSlots[TOUCH_CONTACTS_MAX];
static uint32_t coordinateOverlay = 1;
static char* display_mode_path;

#define INPUT_QUEUE_SIZE 128U
static KeyEvent keys[INPUT_QUEUE_SIZE];
static TouchContact touches[INPUT_QUEUE_SIZE];
static uint32_t keyHead, keyCount, touchHead, touchCount, discardKeyLine;

void sim_set_coordinate_overlay(uint32_t enabled) { coordinateOverlay = enabled != 0; }

void sim_enable_hd(void) { renderScale = CANVAS_MAX_SCALE; }
uint32_t fb_canvas_scale(void) { return renderScale; }

uint64_t sim_backbuffer_bytes(void) {
    return (uint64_t)canvasW * canvasH * renderScale * renderScale * sizeof(uint32_t);
}

uint32_t sim_load_display_mode(void) {
    if (!display_mode_path) {
        const char filename[] = "display-mode";
        char* folder = SDL_GetPrefPath("Vantage OS", "Simulator");
        if (!folder) return DISPLAY_MODE_HORIZONTAL;
        size_t length = strlen(folder);
        display_mode_path = SDL_malloc(length + sizeof(filename));
        if (display_mode_path) {
            memcpy(display_mode_path, folder, length);
            memcpy(display_mode_path + length, filename, sizeof(filename));
        }
        SDL_free(folder);
    }
    if (!display_mode_path) return DISPLAY_MODE_HORIZONTAL;
    SDL_RWops* file = SDL_RWFromFile(display_mode_path, "rb");
    if (!file) return DISPLAY_MODE_HORIZONTAL;
    uint8_t stored = 0;
    SDL_RWread(file, &stored, sizeof(stored), 1);
    SDL_RWclose(file);
    return stored == DISPLAY_MODE_PORTRAIT ? DISPLAY_MODE_PORTRAIT : DISPLAY_MODE_HORIZONTAL;
}

int sim_save_display_mode(uint32_t mode) {
    if (!display_mode_path) return 0;
    /* Overwrite the single-byte record in place so closing or reopening the
     * simulator never depends on which working directory it starts in. */
    SDL_RWops* file = SDL_RWFromFile(display_mode_path, "r+b");
    if (!file) file = SDL_RWFromFile(display_mode_path, "wb");
    if (!file) return 0;
    uint8_t stored = (uint8_t)mode;
    size_t written = SDL_RWwrite(file, &stored, sizeof(stored), 1);
    int closed = SDL_RWclose(file);
    return written == 1 && !closed;
}

static const uint8_t* coordinate_glyph(char c) {
    static const uint8_t digits[10][5] = {
        { 7, 5, 5, 5, 7 }, { 2, 6, 2, 2, 7 },
        { 7, 1, 7, 4, 7 }, { 7, 1, 7, 1, 7 },
        { 5, 5, 7, 1, 1 }, { 7, 4, 7, 1, 7 },
        { 7, 4, 7, 5, 7 }, { 7, 1, 1, 1, 1 },
        { 7, 5, 7, 5, 7 }, { 7, 5, 7, 1, 7 }
    };
    static const uint8_t x[5] = { 5, 5, 2, 5, 5 };
    static const uint8_t y[5] = { 5, 5, 2, 2, 2 };
    static const uint8_t colon[5] = { 0, 2, 0, 2, 0 };
    static const uint8_t minus[5] = { 0, 0, 7, 0, 0 };
    static const uint8_t blank[5] = { 0, 0, 0, 0, 0 };

    if (c >= '0' && c <= '9') return digits[c - '0'];
    if (c == 'X') return x;
    if (c == 'Y') return y;
    if (c == ':') return colon;
    if (c == '-') return minus;
    return blank;
}

static void draw_coordinates(void) {
    char text[64];
    SDL_Rect background;
    size_t i;
    int row, col;

    const TouchSlot* mouse = &touchSlots[TOUCH_CONTACT_MOUSE];
    snprintf(text, sizeof(text), "X:%d Y:%d", mouse->x, mouse->y);
    background.x = 6;
    background.y = 6;
    background.w = (int)strlen(text) * 12 + 12;
    background.h = 27;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderFillRect(renderer, &background);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    for (i = 0; text[i] != '\0'; i++) {
        const uint8_t* glyph = coordinate_glyph(text[i]);
        for (row = 0; row < 5; row++) {
            for (col = 0; col < 3; col++) {
                if (glyph[row] & (1 << (2 - col))) {
                    SDL_Rect pixel = { 12 + (int)i * 12 + col * 3,
                                       12 + row * 3, 3, 3 };
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
    }
}

void uart_writeText(const char* buffer) {
    SDL_Log("%s", buffer);
}

/* The two modes have ratios of 5:3 and 3:5. Work in whole ratio units so
 * both axes can stay exact regardless of which window edge the user drags. */
static int ratio_width(void) { return canvasW > canvasH ? 5 : 3; }
static int ratio_height(void) { return canvasW > canvasH ? 3 : 5; }

static int fit_window(int units) {
    SDL_Rect available;
    int display = window ? SDL_GetWindowDisplayIndex(window) : 0;
    if (SDL_GetDisplayUsableBounds(display, &available) == 0) {
        units = SDL_min(units, SDL_max(80, (available.w - 32) / ratio_width()));
        units = SDL_min(units, SDL_max(80, (available.h - 64) / ratio_height()));
    }
    return SDL_clamp(units, 80, 320);
}

static void set_window_units(int units) {
    windowUnits = fit_window(units);
    int width = windowUnits * ratio_width(), height = windowUnits * ratio_height();
    int actualWidth, actualHeight;
    SDL_GetWindowSize(window, &actualWidth, &actualHeight);
    if (width != actualWidth || height != actualHeight) SDL_SetWindowSize(window, width, height);
}

static SDL_Texture* create_texture(uint32_t width, uint32_t height) {
    return SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                             (int)(width * renderScale), (int)(height * renderScale));
}

static void present_texture(void) {
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    if (coordinateOverlay) draw_coordinates();
    SDL_RenderPresent(renderer);
}

uint32_t* fb_init(uint32_t width, uint32_t height) {
    canvasW = width;
    canvasH = height;

    claim_dpi_awareness();

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 0;
    }

    int windowWidth = (int)width, windowHeight = (int)height;
    uint32_t flags = SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI;
    if (renderScale > 1) {
        windowUnits = fit_window(240);
        windowWidth = windowUnits * ratio_width();
        windowHeight = windowUnits * ratio_height();
        flags |= SDL_WINDOW_RESIZABLE;
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    }
    window = SDL_CreateWindow("Vantage-OS", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              windowWidth, windowHeight, flags);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 0;
    }
#ifdef VANTAGE_WINDOWS_TOUCHPAD
    if (!workspace_event) workspace_event = SDL_RegisterEvents(1);
    sim_install_touchpad(window);
#endif

    renderer = SDL_CreateRenderer(window, -1,
                                  SDL_RENDERER_ACCELERATED |
                                      SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        return 0;
    }

    texture = create_texture(canvasW, canvasH);
    if (!texture) {
        SDL_Log("SDL_CreateTexture failed: %s", SDL_GetError());
        return 0;
    }

    if (renderScale > 1)
        SDL_RenderSetLogicalSize(renderer, (int)(canvasW * renderScale), (int)(canvasH * renderScale));
    backBuffer = (uint32_t*)calloc(1, (size_t)sim_backbuffer_bytes());
    keyHead = keyCount = touchHead = touchCount = discardKeyLine = 0;
    memset(touchSlots, 0, sizeof(touchSlots));
    SDL_StartTextInput();
    lastFrame = time_us();
    return backBuffer;
}

uint32_t fb_resize_canvas(uint32_t width, uint32_t height) {
    if (!backBuffer || !texture || width != canvasH || height != canvasW) return 0;
    SDL_Texture* resized = create_texture(width, height);
    if (!resized) return 0;
    SDL_DestroyTexture(texture);
    texture = resized;
    canvasW = width;
    canvasH = height;
    if (renderScale > 1) {
        SDL_RenderSetLogicalSize(renderer, (int)(width * renderScale), (int)(height * renderScale));
        set_window_units(240);
    } else SDL_SetWindowSize(window, (int)width, (int)height);
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_FlushEvents(SDL_MOUSEMOTION, SDL_MOUSEBUTTONUP);
    SDL_FlushEvents(SDL_FINGERDOWN, SDL_FINGERMOTION);
    touchHead = touchCount = 0;
    for (uint32_t id = 0; id < TOUCH_CONTACTS_MAX; id++) touchSlots[id].active = 0;
    return 1;
}

void put_pixel(uint32_t x, uint32_t y, uint32_t color) {
    fill_rect(x, y, 1, 1, color);
}

CanvasRaster fb_canvas_raster(void) {
    uint32_t width = canvasW * renderScale, height = canvasH * renderScale;
    return (CanvasRaster){ backBuffer, 1, (int32_t)width, width, height };
}

void fb_canvas_changed(void) {}

void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    uint32_t i;
    uint32_t j;

    if (x >= canvasW || y >= canvasH) {
        return;
    }
    if (x + w > canvasW) {
        w = canvasW - x;
    }
    if (y + h > canvasH) {
        h = canvasH - y;
    }

    x *= renderScale;
    y *= renderScale;
    w *= renderScale;
    h *= renderScale;
    uint32_t stride = canvasW * renderScale;
    for (j = 0; j < h; j++) {
        uint32_t* row = backBuffer + (size_t)(y + j) * stride + x;
        for (i = 0; i < w; i++) {
            row[i] = color;
        }
    }
}

static int clamp_coordinate(int value, uint32_t size) {
    value /= (int)renderScale; /* SDL maps the mouse into renderer pixels. */
    if (value < 0 || size == 0) return 0;
    if ((uint32_t)value >= size) return (int)(size - 1);
    return value;
}

static void queue_key(KeyEvent key) {
    if (keyCount == INPUT_QUEUE_SIZE) {
        keyHead = keyCount = 0;
        discardKeyLine = 1;
    }
    if (discardKeyLine) {
        if (key.type != KEY_ENTER && key.type != KEY_CANCEL) return;
        discardKeyLine = 0;
        key.type = KEY_CANCEL; /* Never execute a truncated input line. */
        key.character = 0;
    }
    keys[(keyHead + keyCount++) % INPUT_QUEUE_SIZE] = key;
}

static void append_touch(uint32_t id, TouchEventType type) {
    const TouchSlot* slot = &touchSlots[id];
    touches[(touchHead + touchCount++) % INPUT_QUEUE_SIZE] =
        (TouchContact){ .event = {type, slot->x, slot->y}, .id = id };
}

static void queue_touch(uint32_t id, TouchEventType type) {
    if (touchCount < INPUT_QUEUE_SIZE) {
        append_touch(id, type);
        return;
    }

    /* An unread UP may be the only release for a contact already read by
     * the app. Recover queued IDs as well as contacts still held down. */
    uint32_t released = 1U << id;
    for (uint32_t i = 0; i < touchCount; i++)
        released |= 1U << touches[(touchHead + i) % INPUT_QUEUE_SIZE].id;
    touchHead = touchCount = 0;
    for (uint32_t i = 0; i < TOUCH_CONTACTS_MAX; i++) {
        if (touchSlots[i].active || (released & (1U << i))) {
            touchSlots[i].active = 0;
            append_touch(i, TOUCH_EVENT_UP);
        }
    }
}

static void update_touch(uint32_t id, TouchEventType type, int x, int y) {
    TouchSlot* slot = &touchSlots[id];
    if (type == TOUCH_EVENT_MOVE && x == slot->x && y == slot->y) return;
    slot->active = type != TOUCH_EVENT_UP;
    slot->x = x;
    slot->y = y;
    queue_touch(id, type);
}

static void release_touches(void) {
    for (uint32_t id = 0; id < TOUCH_CONTACTS_MAX; id++) {
        TouchSlot* slot = &touchSlots[id];
        if (slot->active) update_touch(id, TOUCH_EVENT_UP, slot->x, slot->y);
    }
}

static int finger_coordinate(float normalized, uint32_t size) {
    /* SDL's renderer normalizes touch to its logical viewport already. */
    if (!(normalized > 0.0f) || size == 0) return 0;
    if (normalized >= 1.0f) return (int)(size - 1);
    return (int)((double)normalized * size);
}

static void handle_finger(const SDL_TouchFingerEvent* event) {
    if (event->touchId == SDL_MOUSE_TOUCHID) return;

    uint32_t id = 0, freeSlot = TOUCH_CONTACT_MOUSE;
    for (; id < TOUCH_CONTACT_MOUSE; id++) {
        const TouchSlot* slot = &touchSlots[id];
        if (slot->active) {
            if (slot->device == event->touchId && slot->finger == event->fingerId) break;
        } else if (freeSlot == TOUCH_CONTACT_MOUSE) {
            freeSlot = id;
        }
    }

    TouchEventType type;
    if (event->type == SDL_FINGERDOWN) {
        if (id < TOUCH_CONTACT_MOUSE || freeSlot == TOUCH_CONTACT_MOUSE) return;
        id = freeSlot;
        touchSlots[id].device = event->touchId;
        touchSlots[id].finger = event->fingerId;
        type = TOUCH_EVENT_DOWN;
    } else {
        if (id == TOUCH_CONTACT_MOUSE) return;
        type = event->type == SDL_FINGERUP ? TOUCH_EVENT_UP : TOUCH_EVENT_MOVE;
    }
    update_touch(id, type, finger_coordinate(event->x, canvasW),
                 finger_coordinate(event->y, canvasH));
}

static int is_sim_window(Uint32 id, Uint32 windowID) {
    /* A zero window ID can occur for indirect touch and injected events. */
    return !id || id == windowID;
}

static void pump_input(void) {
    SDL_Event e;
    uint32_t count;
    Uint32 windowID = SDL_GetWindowID(window);
    const TouchSlot* mouse = &touchSlots[TOUCH_CONTACT_MOUSE];

    SDL_PumpEvents();
    for (count = 0; count < 256 && SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) > 0; count++) {
        KeyEvent key = {KEY_NONE, 0};
        switch (e.type) {
            case SDL_QUIT:
                SDL_Quit();
                exit(0);
                break;
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                if (e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT &&
                    is_sim_window(e.button.windowID, windowID)) {
                    int down = e.type == SDL_MOUSEBUTTONDOWN;
                    if (down != mouse->active)
                        update_touch(TOUCH_CONTACT_MOUSE, down ? TOUCH_EVENT_DOWN : TOUCH_EVENT_UP,
                                     clamp_coordinate(e.button.x, canvasW), clamp_coordinate(e.button.y, canvasH));
                }
                break;
            case SDL_MOUSEMOTION:
                if (mouse->active && e.motion.which != SDL_TOUCH_MOUSEID &&
                    is_sim_window(e.motion.windowID, windowID))
                    update_touch(TOUCH_CONTACT_MOUSE, TOUCH_EVENT_MOVE,
                                 clamp_coordinate(e.motion.x, canvasW), clamp_coordinate(e.motion.y, canvasH));
                break;
            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
            case SDL_FINGERUP:
                if (is_sim_window(e.tfinger.windowID, windowID)) handle_finger(&e.tfinger);
                break;
            case SDL_MOUSEWHEEL: {
                if (!is_sim_window(e.wheel.windowID, windowID)) break;
                int direction = e.wheel.x ? e.wheel.x : -e.wheel.y;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) direction = -direction;
                if (SDL_GetModState() & KMOD_CTRL) {
                    if (direction > 0) queue_key((KeyEvent){KEY_WORKSPACE, KEY_WORKSPACE_SHOW});
                } else if (direction)
                    queue_key((KeyEvent){KEY_WORKSPACE, direction > 0 ? KEY_WORKSPACE_SCROLL_NEXT : KEY_WORKSPACE_SCROLL_PREVIOUS});
                break;
            }
            case SDL_WINDOWEVENT:
                if (!is_sim_window(e.window.windowID, windowID)) break;
                if (e.window.event == SDL_WINDOWEVENT_CLOSE) {
                    SDL_Quit();
                    exit(0);
                } else if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    release_touches();
                }
                if (renderScale > 1 && e.window.event == SDL_WINDOWEVENT_RESIZED) {
                    int width, height;
                    SDL_GetWindowSize(window, &width, &height);
                    width /= ratio_width();
                    height /= ratio_height();
                    int units = SDL_abs(width - windowUnits) >= SDL_abs(height - windowUnits) ? width : height;
                    set_window_units(units);
                }
                if (e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                    present_texture();
                break;
            case SDL_TEXTINPUT: {
                size_t i;
                for (i = 0; i < sizeof(e.text.text) && e.text.text[i]; i++) {
                    unsigned char c = (unsigned char)e.text.text[i];
                    if (c >= 32 && c <= 126) {
                        key.type = KEY_TEXT;
                        key.character = c;
                        queue_key(key);
                    }
                }
                break;
            }
            case SDL_KEYDOWN:
                if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) key.type = KEY_ENTER;
                else if (e.key.keysym.sym == SDLK_BACKSPACE) key.type = KEY_BACKSPACE;
                else if (e.key.keysym.sym == SDLK_ESCAPE) key.type = KEY_HOME;
                else if (!e.key.repeat && e.key.keysym.sym >= SDLK_F1 && e.key.keysym.sym <= SDLK_F4)
                    key = (KeyEvent){KEY_WORKSPACE, (uint32_t)(e.key.keysym.sym - SDLK_F1)};
                else if ((e.key.keysym.mod & KMOD_CTRL) && e.key.keysym.sym == SDLK_l) key.type = KEY_CLEAR;
                else if ((e.key.keysym.mod & KMOD_CTRL) && e.key.keysym.sym == SDLK_c) key.type = KEY_CANCEL;
                if (key.type != KEY_NONE) queue_key(key);
                break;
            default:
#ifdef VANTAGE_WINDOWS_TOUCHPAD
                if (e.type == workspace_event)
                    queue_key((KeyEvent){KEY_WORKSPACE, (uint32_t)e.user.code});
#endif
                break;
        }
    }
}

uint32_t key_read(KeyEvent* event) {
    if (!event) return 0;
    pump_input();
    event->type = KEY_NONE;
    event->character = 0;
    if (!keyCount) return 0;
    *event = keys[keyHead++ % INPUT_QUEUE_SIZE];
    keyCount--;
    return 1;
}

void sim_event_delay(uint32_t microseconds) { SDL_Delay((microseconds + 999U) / 1000U); }

void fb_wait_frame(void) {
    uint32_t elapsed = time_us() - lastFrame;

    if (elapsed < 16667u) {
        SDL_Delay((16667u - elapsed + 999u) / 1000u);
    }
    lastFrame = time_us();
}

void fb_swap(void) {
    if (!texture) {
        return;
    }
    SDL_UpdateTexture(texture, NULL, backBuffer,
                      (int)(canvasW * renderScale * sizeof(uint32_t)));
    present_texture();
}

uint32_t time_us(void) {
    static Uint64 freq = 0;

    if (freq == 0) {
        freq = SDL_GetPerformanceFrequency();
        if (freq == 0) {
            return 0;
        }
    }
    return (uint32_t)((SDL_GetPerformanceCounter() * 1000000ULL) / freq);
}

uint32_t touch_init(void) {
    memset(touchSlots, 0, sizeof(touchSlots));
    touchHead = touchCount = 0;
    return 1;
}

uint32_t touch_read(TouchContact* contact) {
    pump_input();
    if (!touchCount) {
        const TouchSlot* mouse = &touchSlots[TOUCH_CONTACT_MOUSE];
        *contact = (TouchContact){ .event = {TOUCH_EVENT_NONE, mouse->x, mouse->y} };
        return 0;
    }
    *contact = touches[touchHead++ % INPUT_QUEUE_SIZE];
    touchCount--;
    return 1;
}

uint32_t user_buffer_valid(uintptr_t buffer, size_t size) {
    /* The desktop process owns its pointers; reject null and wrapped buffers. */
    return buffer != 0 && size <= (uintptr_t)-1 - buffer;
}
