#pragma once
#include <vantage/abi/touch.h>

enum { GESTURE_PASS, GESTURE_HELD, GESTURE_LEFT, GESTURE_RIGHT, GESTURE_OVERVIEW };

typedef struct {
    struct { int32_t x, y, start_x, start_y; } fingers[TOUCH_CONTACT_MOUSE];
    uint32_t down, eligible, captured, finished;
} WorkspaceGesture;

static inline uint32_t workspace_gesture_touch(WorkspaceGesture* gesture, const TouchContact* contact,
                                              uint32_t eligible) {
    uint32_t id = contact->id;
    if (id >= TOUCH_CONTACT_MOUSE) return GESTURE_PASS;
    const TouchEvent* event = &contact->event;
    uint32_t bit = 1U << id;
    if (event->type == TOUCH_EVENT_UP) {
        uint32_t held = gesture->captured;
        if (!(gesture->down & bit)) return held ? GESTURE_HELD : GESTURE_PASS;
        gesture->down &= ~bit;
        gesture->eligible &= ~bit;
        /* A swipe with a lifted finger cannot be reinterpreted as a pinch. */
        gesture->finished = gesture->down && held;
        if (!gesture->down) gesture->captured = 0;
        return held ? GESTURE_HELD : GESTURE_PASS;
    }
    if (event->type != TOUCH_EVENT_DOWN && !(gesture->down & bit)) return GESTURE_PASS;
    gesture->fingers[id].x = event->x;
    gesture->fingers[id].y = event->y;

    uint32_t start = event->type == TOUCH_EVENT_DOWN;
    if (start) {
        gesture->down |= bit;
        if (eligible) gesture->eligible |= bit;
        else gesture->eligible &= ~bit;
    }
    if (gesture->finished || gesture->down != gesture->eligible)
        return gesture->captured ? GESTURE_HELD : GESTURE_PASS;

    uint32_t ids[3], count = 0;
    for (uint32_t finger = 0; finger < TOUCH_CONTACT_MOUSE; finger++) {
        if (!(gesture->down & (1U << finger))) continue;
        if (count == 3) {
            gesture->finished = 1;
            break;
        }
        ids[count++] = finger;
        if (start) {
            gesture->fingers[finger].start_x = gesture->fingers[finger].x;
            gesture->fingers[finger].start_y = gesture->fingers[finger].y;
        }
    }
    if (count < 2) return GESTURE_PASS;
    gesture->captured = 1;
    if (start || gesture->finished) return GESTURE_HELD;

    uint32_t action = GESTURE_HELD;
    if (count == 3) {
        uint32_t left = 1, right = 1;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t finger = ids[i];
            int dx = gesture->fingers[finger].x - gesture->fingers[finger].start_x;
            int dy = gesture->fingers[finger].y - gesture->fingers[finger].start_y;
            int vertical = dy < 0 ? -dy : dy;
            left &= -dx >= 48 && -dx >= vertical * 2;
            right &= dx >= 48 && dx >= vertical * 2;
        }
        if (left) action = GESTURE_LEFT;
        else if (right) action = GESTURE_RIGHT;
    } else {
        uint32_t a = ids[0], b = ids[1];
        int x = gesture->fingers[b].start_x - gesture->fingers[a].start_x;
        int y = gesture->fingers[b].start_y - gesture->fingers[a].start_y;
        int moved_a = x * (gesture->fingers[a].x - gesture->fingers[a].start_x) +
                      y * (gesture->fingers[a].y - gesture->fingers[a].start_y);
        int moved_b = x * (gesture->fingers[b].start_x - gesture->fingers[b].x) +
                      y * (gesture->fingers[b].start_y - gesture->fingers[b].y);
        int dx = gesture->fingers[b].x - gesture->fingers[a].x;
        int dy = gesture->fingers[b].y - gesture->fingers[a].y;
        int separation = x * x + y * y;
        /* Both fingers move inward and finish within 80 percent of the original distance. */
        if (separation >= 48 * 48 && moved_a > separation / 16 && moved_b > separation / 16 &&
            (dx * dx + dy * dy) * 25 <= separation * 16)
            action = GESTURE_OVERVIEW;
    }
    if (action != GESTURE_HELD) gesture->finished = 1;
    return action;
}
