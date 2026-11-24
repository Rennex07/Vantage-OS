#pragma once

#include <vantage/abi/key.h>
#include <vantage/abi/touch.h>

/* Returns the number of rows available above the keyboard. */
uint32_t keyboard_init(uint32_t columns, uint32_t rows);
void keyboard_use_desktop_palette(void);
void keyboard_enable_symbols(void);
uint32_t keyboard_touch(const TouchContact* contact, KeyEvent* event);
uint32_t keyboard_repeat(KeyEvent* event);
uint32_t keyboard_repeat_pending(void);
void keyboard_cancel_touches(void);
uint32_t keyboard_contains(const TouchEvent* touch);
void keyboard_redraw(void);
uint32_t keyboard_draw(void);
