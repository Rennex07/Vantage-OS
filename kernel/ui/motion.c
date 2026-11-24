#include <vantage/kernel/canvas.h>
#include <vantage/kernel/platform.h>
#include "blend.h"
#include "raster_batch.h"
#include "rounded.h"

enum { MAX_AXIS = 800 * CANVAS_MAX_SCALE, MAX_PIXELS = 480 * CANVAS_MAX_SCALE * MAX_AXIS };

/* Core 0 owns both snapshots. Capturing avoids re-blurring or rerendering app
 * content at each animation tick, and neither snapshot is shared with DMA. */
static uint32_t frames[2][MAX_PIXELS];
static uint32_t available[2], frame_width, frame_height;
/* A quarter of each axis, kept independently of temporary animation frames. */
enum { PREVIEW_SCALE = 4, MAX_PREVIEW_PIXELS = MAX_PIXELS / (PREVIEW_SCALE * PREVIEW_SCALE) };
static uint32_t previews[CANVAS_WORKSPACE_FULL_FRAME][MAX_PREVIEW_PIXELS];
static uint32_t preview_available[CANVAS_WORKSPACE_FULL_FRAME];

static uint32_t rect_valid(uint32_t width, uint32_t height, CanvasRect rect) {
    return rect.width && rect.height && rect.x < width && rect.y < height &&
           rect.width <= width - rect.x && rect.height <= height - rect.y;
}

typedef struct { CanvasRaster canvas; CanvasMotion motion; uint32_t scale; } MotionJob;

static void capture_rows(unsigned int part, unsigned int parts, void* context) {
    const MotionJob* job = context;
    CanvasRaster canvas = job->canvas;
    uint32_t first = canvas.height * part / parts, end = canvas.height * (part + 1) / parts;
    uint32_t* destination = frames[job->motion.operation] + first * canvas.width;
    for (uint32_t y = first; y < end; y++) {
        const uint32_t* row = canvas.origin + (int32_t)y * canvas.step_y;
        if (canvas.step_x == 1) memcpy(destination, row, (size_t)canvas.width * sizeof(*row));
        else for (uint32_t x = 0; x < canvas.width; x++) destination[x] = row[(int32_t)x * canvas.step_x];
        destination += canvas.width;
    }
}

static void animate_rows(unsigned int part, unsigned int parts, void* context) {
    const MotionJob* job = context;
    CanvasRaster canvas = job->canvas;
    const CanvasMotion* motion = &job->motion;
    CanvasRect from = motion->source, to = motion->destination;
    uint32_t alpha = motion->layer_alpha, background = motion->backdrop_alpha;
    uint32_t spread = 12 * job->scale;
    uint32_t first_row = canvas.height * part / parts, stop = canvas.height * (part + 1) / parts;
    for (uint32_t y = first_row; y < stop; y++) {
        uint32_t* row = canvas.origin + (int32_t)y * canvas.step_y;
        const uint32_t* home = frames[0] + y * canvas.width;
        const uint32_t* panel = frames[1] + y * canvas.width;
        if ((background == 256 && alpha == 256 && !motion->surface_alpha) ||
            (!background && !alpha && !motion->surface_alpha)) {
            const uint32_t* final = background ? panel : home;
            if (canvas.step_x == 1) memcpy(row, final, (size_t)canvas.width * sizeof(*row));
            else for (uint32_t x = 0; x < canvas.width; x++) row[(int32_t)x * canvas.step_x] = final[x];
            continue;
        }

        uint32_t first = 0, end = 0, local_y = 0, sheen = 0;
        if ((alpha || motion->surface_alpha) && y >= to.y && y - to.y < to.height) {
            local_y = y - to.y;
            first = to.x;
            end = to.x + to.width;
            sheen = 36U * (to.height - 1 - local_y) / to.height;
        }
        uint32_t top = y > spread ? y - spread : 0;
        uint32_t bottom = y + spread < canvas.height ? y + spread : canvas.height - 1;
        const uint32_t* above = frames[0] + top * canvas.width;
        const uint32_t* below = frames[0] + bottom * canvas.width;

        uint32_t source_row = y >= from.y && y - from.y < from.height;
        int32_t content_y = (int32_t)y - motion->content_dy;
        const uint32_t* content = NULL;
        if (content_y >= (int32_t)from.y && content_y < (int32_t)(from.y + from.height))
            content = frames[1] + (uint32_t)content_y * canvas.width;
        for (uint32_t x = 0; x < canvas.width; x++) {
            uint32_t color = home[x];
            if (background && (!source_row || x < from.x || x - from.x >= from.width))
                color = blend_rgb(color, panel[x], background);
            if (x >= first && x < end) {
                uint32_t coverage = rounded_coverage(x - first, local_y, to.width, to.height, motion->radius);
                if (coverage && motion->surface_alpha) {
                    uint32_t left = x > spread ? x - spread : 0;
                    uint32_t right = x + spread < canvas.width ? x + spread : canvas.width - 1;
                    uint32_t horizontal = blend_rgb(home[left], home[right], 128);
                    uint32_t vertical = blend_rgb(above[x], below[x], 128);
                    uint32_t glass = blend_rgb(blend_rgb(horizontal, vertical, 128), motion->tint, 148);
                    glass = blend_rgb(glass, RGB(248, 243, 255), sheen);
                    if (local_y < job->scale || coverage < 256)
                        glass = blend_rgb(glass, 0x00ffffff, 58);
                    color = blend_rgb(color, glass, motion->surface_alpha * coverage / 256);
                }
                int32_t content_x = (int32_t)x - motion->content_dx;
                if (content && alpha && content_x >= (int32_t)from.x &&
                    content_x < (int32_t)(from.x + from.width))
                    color = blend_rgb(color, content[content_x], alpha * coverage / 256);
            }
            row[(int32_t)x * canvas.step_x] = color;
        }
    }
}

static void copy_span(uint32_t* destination, int32_t stride, const uint32_t* source, uint32_t length) {
    if (stride == 1) memcpy(destination, source, (size_t)length * sizeof(*source));
    else for (uint32_t x = 0; x < length; x++) destination[(int32_t)x * stride] = source[x];
}

static void slide_rows(unsigned int part, unsigned int parts, void* context) {
    const MotionJob* job = context;
    CanvasRaster canvas = job->canvas;
    int32_t offset = job->motion.content_dx;
    uint32_t distance = (uint32_t)(offset < 0 ? -offset : offset);
    uint32_t first = offset < 0 ? distance : canvas.width - distance;
    uint32_t first_frame = offset < 0 ? 1 : 0;
    uint32_t first_x = canvas.width - first;
    for (uint32_t y = canvas.height * part / parts; y < canvas.height * (part + 1) / parts; y++) {
        uint32_t* row = canvas.origin + (int32_t)y * canvas.step_y;
        uint32_t start = y * canvas.width;
        if (first) copy_span(row, canvas.step_x, &frames[first_frame][start + first_x], first);
        if (first < canvas.width)
            copy_span(row + (int32_t)first * canvas.step_x, canvas.step_x,
                      &frames[1 - first_frame][start], canvas.width - first);
    }
}

static CanvasRect scale_rect(CanvasRect rect, uint32_t scale) {
    return (CanvasRect){rect.x * scale, rect.y * scale, rect.width * scale, rect.height * scale};
}

static void capture_preview_rows(unsigned int part, unsigned int parts, void* context) {
    const MotionJob* job = context;
    CanvasRaster canvas = job->canvas;
    uint32_t width = canvas.width / PREVIEW_SCALE, height = canvas.height / PREVIEW_SCALE;
    uint32_t* preview = previews[job->motion.workspace];
    for (uint32_t y = height * part / parts; y < height * (part + 1) / parts; y++) {
        const uint32_t* row = canvas.origin + (int32_t)(y * PREVIEW_SCALE + 1) * canvas.step_y;
        for (uint32_t x = 0; x < width; x++)
            preview[y * width + x] = row[(int32_t)(x * PREVIEW_SCALE + 1) * canvas.step_x];
    }
}

static void zoom_rows(unsigned int part, unsigned int parts, void* context) {
    const MotionJob* job = context;
    CanvasRaster canvas = job->canvas;
    const CanvasMotion* motion = &job->motion;
    CanvasRect rect = motion->destination;
    int32_t left = (int32_t)rect.x + motion->content_dx;
    int32_t right = left + (int32_t)rect.width;
    if (right <= 0 || left >= (int32_t)canvas.width) return;
    uint32_t first = left < 0 ? (uint32_t)-left : 0;
    uint32_t end = right > (int32_t)canvas.width ? rect.width - (uint32_t)(right - (int32_t)canvas.width) : rect.width;
    uint32_t full = motion->workspace == CANVAS_WORKSPACE_FULL_FRAME;
    const uint32_t* source = full ? frames[0] : previews[motion->workspace];
    uint32_t width = full ? canvas.width : canvas.width / PREVIEW_SCALE;
    uint32_t height = full ? canvas.height : canvas.height / PREVIEW_SCALE;
    uint32_t step_x = (width << 16) / rect.width, step_y = (height << 16) / rect.height;
    for (uint32_t y = rect.height * part / parts; y < rect.height * (part + 1) / parts; y++) {
        const uint32_t* row = source + ((y * step_y + step_y / 2) >> 16) * width;
        uint32_t* dest = canvas.origin + (int32_t)(rect.y + y) * canvas.step_y + (left + (int32_t)first) * canvas.step_x;
        for (uint32_t x = first, sample = first * step_x + step_x / 2; x < end; x++, sample += step_x) {
            uint32_t coverage = rounded_coverage(x, y, rect.width, rect.height, motion->radius);
            uint32_t alpha = coverage * motion->surface_alpha / 256;
            uint32_t* pixel = dest + (int32_t)(x - first) * canvas.step_x;
            if (alpha == 256) *pixel = row[sample >> 16];
            else if (alpha) *pixel = blend_rgb(*pixel, row[sample >> 16], alpha);
        }
    }
}

uint32_t canvas_motion(const CanvasMotion* motion) {
    if (!motion || motion->operation > CANVAS_MOTION_DRAW_WORKSPACE) return 0;
    CanvasRaster canvas = fb_canvas_raster();
    if (!canvas.origin || !canvas.width || !canvas.height ||
        canvas.width > MAX_AXIS || canvas.height > MAX_AXIS ||
        canvas.width * canvas.height > MAX_PIXELS) return 0;
    if (canvas.width != frame_width || canvas.height != frame_height) {
        available[0] = available[1] = 0;
        memset(preview_available, 0, sizeof(preview_available));
        frame_width = canvas.width;
        frame_height = canvas.height;
    }
    uint32_t scale = fb_canvas_scale(), area = canvas.width * canvas.height;
    MotionJob job = { .canvas = canvas, .motion = *motion, .scale = scale };
    if (motion->operation == CANVAS_MOTION_CAPTURE_WORKSPACE) {
        if (motion->workspace >= CANVAS_WORKSPACE_FULL_FRAME || canvas.width < PREVIEW_SCALE ||
            canvas.height < PREVIEW_SCALE) return 0;
        raster_batch(area / (PREVIEW_SCALE * PREVIEW_SCALE), capture_preview_rows, &job);
        preview_available[motion->workspace] = 1;
        return 1;
    }
    if (motion->operation == CANVAS_MOTION_DRAW_WORKSPACE) {
        int32_t limit = (int32_t)(2 * canvas.width / scale);
        if (motion->workspace > CANVAS_WORKSPACE_FULL_FRAME ||
            (motion->workspace == CANVAS_WORKSPACE_FULL_FRAME ? !available[0] : !preview_available[motion->workspace]) ||
            !rect_valid(canvas.width / scale, canvas.height / scale, motion->destination) ||
            motion->surface_alpha > 256 || motion->radius > 32 ||
            motion->content_dx < -limit || motion->content_dx > limit ||
            motion->radius > motion->destination.width / 2 || motion->radius > motion->destination.height / 2) return 0;
        job.motion.destination = scale_rect(motion->destination, scale);
        job.motion.radius *= scale;
        job.motion.content_dx *= (int32_t)scale;
        fb_canvas_changed();
        raster_batch(job.motion.destination.width * job.motion.destination.height, zoom_rows, &job);
        return 1;
    }
    if (motion->operation <= CANVAS_MOTION_CAPTURE_PANEL) {
        raster_batch(area, capture_rows, &job);
        available[motion->operation] = 1;
        return 1;
    }
    if (!available[0] || !available[1]) return 0;
    if (motion->operation == CANVAS_MOTION_SLIDE) {
        int32_t width = (int32_t)(canvas.width / scale);
        if (motion->content_dx < -width || motion->content_dx > width) return 0;
        job.motion.content_dx *= (int32_t)scale;
        fb_canvas_changed();
        raster_batch(area, slide_rows, &job);
        return 1;
    }
    if (motion->layer_alpha > 256 || motion->backdrop_alpha > 256 ||
        motion->surface_alpha > 256 || motion->content_dx < -32 || motion->content_dx > 32 ||
        motion->content_dy < -32 || motion->content_dy > 32 ||
        !rect_valid(canvas.width / scale, canvas.height / scale, motion->source) ||
        !rect_valid(canvas.width / scale, canvas.height / scale, motion->destination) ||
        motion->radius > 64 || motion->radius > motion->destination.width / 2 ||
        motion->radius > motion->destination.height / 2) return 0;
    job.motion.source = scale_rect(motion->source, scale);
    job.motion.destination = scale_rect(motion->destination, scale);
    job.motion.radius *= scale;
    job.motion.content_dx *= (int32_t)scale;
    job.motion.content_dy *= (int32_t)scale;
    fb_canvas_changed();
    raster_batch(area, animate_rows, &job);
    return 1;
}
