#pragma once

#include <vantage/base.h>
#include <vantage/abi/touch.h>

uint32_t* fb_init(uint32_t width, uint32_t height);
uint32_t fb_resize_canvas(uint32_t width, uint32_t height);

#ifdef VANTAGE_SIM
#define CANVAS_MAX_SCALE 2U
uint32_t fb_canvas_scale(void);
#else
#define CANVAS_MAX_SCALE 1U
static inline uint32_t fb_canvas_scale(void) { return 1; }
#endif

void put_pixel(uint32_t x, uint32_t y, uint32_t color);
void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);

/* CPU access between renderer operations on core 0. Raster dimensions use
 * physical pixels, with signed strides for the platform's orientation. */
typedef struct {
    uint32_t* origin;
    int32_t step_x, step_y;
    uint32_t width, height;
} CanvasRaster;

CanvasRaster fb_canvas_raster(void);
void fb_canvas_changed(void);

void fb_wait_frame(void);
void fb_swap(void);

uint32_t time_us(void);

#ifdef VANTAGE_SIM
/* Host backends have one address space: bounds for a syscall buffer. The Pi
 * resolves buffers through the calling process; see kernel/user_access.h. */
uint32_t user_buffer_valid(uintptr_t buffer, size_t size);
/* Host backend accounting; not part of the userspace ABI. */
uint64_t sim_backbuffer_bytes(void);
int sim_save_display_mode(uint32_t mode);
uint32_t sim_draw_wallpaper(void);
uint32_t sim_draw_glyph(uint32_t x, uint32_t y, uint32_t c, uint32_t size, uint32_t color);
void sim_event_delay(uint32_t microseconds);
#endif
