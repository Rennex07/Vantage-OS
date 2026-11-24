#pragma once
#include "desktop_palette.h"
#include <vantage/user.h>

enum { DESKTOP_COUNT = CANVAS_WORKSPACE_COUNT, DESKTOP_PICKER_CELL = 25, DESKTOP_PICKER_HEIGHT = 20 };

static inline uint32_t desktop_picker_hit(uint32_t x, uint32_t y, const TouchEvent* touch) {
    if (touch->x < (int)x || touch->y < (int)y) return DESKTOP_COUNT;
    uint32_t offset = (uint32_t)touch->x - x;
    return (uint32_t)touch->y - y < DESKTOP_PICKER_HEIGHT && offset < DESKTOP_COUNT * DESKTOP_PICKER_CELL
        ? offset / DESKTOP_PICKER_CELL : DESKTOP_COUNT;
}

static inline void desktop_picker_draw(uint32_t x, uint32_t y, uint32_t active, uint32_t pressed) {
    for (uint32_t slot = 0; slot < DESKTOP_COUNT; slot++) {
        uint32_t button_x = x + slot * DESKTOP_PICKER_CELL + 1;
        CanvasGlass face = { .x = button_x, .y = y, .width = DESKTOP_PICKER_CELL - 3,
                             .height = DESKTOP_PICKER_HEIGHT, .radius = 6,
                             .tint = DESKTOP_BLUE,
                             .opacity = slot == active ? 95U : slot == pressed ? 69U : 20U,
                             .rim = slot == active ? CANVAS_RIM_SOFT : CANVAS_RIM_NONE };
        CanvasOverlay label = { .x = button_x + 7, .y = y + 2,
                                .foreground = slot == active ? DESKTOP_TEXT : DESKTOP_MUTED,
                                .kind = CANVAS_OVERLAY_TEXT };
        label.text[0] = (char)('1' + slot);
        sys_canvas_glass(&face);
        sys_canvas_overlay(&label);
        if (slot == active) {
            CanvasGlass indicator = { .x = button_x + 7, .y = y + 17, .width = 8, .height = 2,
                                      .radius = 1, .tint = DESKTOP_AMBER, .opacity = 185 };
            sys_canvas_glass(&indicator);
        }
    }
}

static inline void desktop_back_button(CanvasRect bounds, const char* label, uint32_t pressed) {
    CanvasGlass face = { .x = bounds.x, .y = bounds.y, .width = bounds.width,
                         .height = bounds.height, .radius = 12, .blur = CANVAS_BLUR_STRONG,
                         .tint = pressed ? DESKTOP_ACTIVE : RGB(106, 132, 177),
                         .opacity = pressed ? 182U : 95U, .rim = CANVAS_RIM_FROSTED };
    CanvasOverlay text = { .foreground = DESKTOP_TEXT, .kind = CANVAS_OVERLAY_TEXT };
    uint32_t length = 0;
    while (label[length] && length + 1 < sizeof(text.text)) {
        text.text[length] = label[length];
        length++;
    }
    if (length * TEXT_CELL_WIDTH > bounds.width || bounds.height < TEXT_CELL_HEIGHT) return;
    text.x = bounds.x + (bounds.width - length * TEXT_CELL_WIDTH) / 2;
    text.y = bounds.y + (bounds.height - TEXT_CELL_HEIGHT) / 2;
    sys_canvas_glass(&face);
    sys_canvas_overlay(&text);
}
