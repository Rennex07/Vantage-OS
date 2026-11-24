#include <vantage/kernel/platform.h>
#include <vantage/kernel/canvas.h>
#include <vantage/abi/text.h>
#include <SDL2/SDL.h>

/* The simulator draws into its 2x raster before SDL fits it to the window. */
enum { GLYPH_WIDTH = 2 * TEXT_CELL_WIDTH, GLYPH_HEIGHT = 2 * TEXT_CELL_HEIGHT };
static uint8_t glyphs[95 * GLYPH_WIDTH * GLYPH_HEIGHT * (1 + 4)];
static uint32_t glyphs_ready;
static SDL_Surface *wallpaper, *crop;

static char* asset_path(const char* name) {
    char* base = SDL_GetBasePath();
    if (!base) return NULL;
    size_t capacity = strlen(base) + strlen(name) + 1;
    char* path = SDL_malloc(capacity);
    if (path) SDL_snprintf(path, capacity, "%s%s", base, name);
    SDL_free(base);
    return path;
}

static uint32_t load_glyphs(void) {
    char* path = asset_path("desktop-glyphs.a8");
    SDL_RWops* file = path ? SDL_RWFromFile(path, "rb") : NULL;
    SDL_free(path);
    if (!file) return 0;
    uint32_t loaded = SDL_RWread(file, glyphs, sizeof(glyphs), 1) == 1;
    SDL_RWclose(file);
    return loaded;
}

uint32_t sim_draw_glyph(uint32_t x, uint32_t y, uint32_t c, uint32_t size, uint32_t color) {
    if (fb_canvas_scale() != 2) return 0;
    if (!glyphs_ready) glyphs_ready = load_glyphs() ? 1 : 2;
    if (glyphs_ready != 1) return 0;
    CanvasRaster canvas = fb_canvas_raster();
    uint32_t width = GLYPH_WIDTH * size, height = GLYPH_HEIGHT * size;
    uint32_t offset = size == 2 ? 95 * GLYPH_WIDTH * GLYPH_HEIGHT : 0;
    const uint8_t* mask = glyphs + offset + (c - 32) * width * height;
    uint32_t* row = canvas.origin + y * 2 * canvas.width + x * 2;
    const uint32_t rb = 0x00ff00ffU, g = 0x0000ff00U;
    for (uint32_t j = 0; j < height; j++, row += canvas.width) {
        for (uint32_t i = 0; i < width; i++) {
            uint32_t alpha = *mask++;
            if (!alpha) continue;
            uint32_t back = row[i], keep = 256 - alpha - (alpha == 255);
            alpha = 256 - keep;
            row[i] = (((((back & rb) * keep + (color & rb) * alpha) >> 8) & rb) |
                      ((((back & g) * keep + (color & g) * alpha) >> 8) & g));
        }
    }
    return 1;
}

static uint32_t load_wallpaper(void) {
    char* path = asset_path("desktop-wallpaper.bmp");
    SDL_Surface* bitmap = path ? SDL_LoadBMP(path) : NULL;
    SDL_free(path);
    if (!bitmap) return 0;
    wallpaper = SDL_ConvertSurfaceFormat(bitmap, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(bitmap);
    return wallpaper != NULL;
}

static uint32_t prepare_crop(int width, int height) {
    if (crop && crop->w == width && crop->h == height) return 1;
    if (!wallpaper && !load_wallpaper()) return 0;
    SDL_Rect source = { 0, 0, wallpaper->w, wallpaper->h };
    if ((int64_t)source.w * height > (int64_t)source.h * width) {
        source.w = (int)((int64_t)source.h * width / height);
        source.x = (wallpaper->w - source.w) / 2;
    } else {
        source.h = (int)((int64_t)source.w * height / width);
        source.y = (wallpaper->h - source.h) / 2;
    }
    SDL_Surface* next = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!next) return 0;
    if (SDL_SoftStretchLinear(wallpaper, &source, next, NULL)) {
        SDL_FreeSurface(next);
        return 0;
    }
    for (int y = 0; y < height; y++) {
        uint32_t* row = (uint32_t*)((uint8_t*)next->pixels + (size_t)y * next->pitch);
        for (int x = 0; x < width; x++) row[x] = canvas_wallpaper_color(row[x]);
    }
    SDL_FreeSurface(crop);
    crop = next;
    return 1;
}

uint32_t sim_draw_wallpaper(void) {
    if (fb_canvas_scale() == 1) return 0;
    CanvasRaster canvas = fb_canvas_raster();
    if (!canvas.origin || !prepare_crop((int)canvas.width, (int)canvas.height)) return 0;
    for (uint32_t y = 0; y < canvas.height; y++) {
        const uint32_t* source = (const uint32_t*)((const uint8_t*)crop->pixels + y * (size_t)crop->pitch);
        uint32_t* destination = canvas.origin + y * canvas.width;
        for (uint32_t x = 0; x < canvas.width; x++) destination[x] = source[x] & 0x00ffffffU;
    }
    return 1;
}
