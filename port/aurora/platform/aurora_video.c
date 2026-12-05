#include "platform/platform.h"
#include "core/types.h"
#include <aurora_app.h>

static uint8_t *top_pixels;

/* Fill the complete 400x240 top display. Nearest-neighbour scaling keeps the
 * original SNES pixels crisp; the modest aspect stretch avoids letterboxing. */
bool platform_video_init(void) {
    top_pixels = gfx_framebuffer(SCREEN_TOP);
    if (!top_pixels)
        return false;
    gfx_clear(SCREEN_TOP, COLOR_BLACK);
    gfx_clear(SCREEN_BOTTOM, COLOR_BLACK);
    gfx_mark(SCREEN_TOP);
    gfx_mark(SCREEN_BOTTOM);
    return true;
}

void platform_video_shutdown(void) {
    top_pixels = NULL;
}

void platform_video_begin_frame(void) {}

void platform_video_send_scanline(int y, const pixel_t *pixels) {
    if (!top_pixels || !pixels || y < 0 || y >= EB_VIEWPORT_HEIGHT)
        return;

    /* Map each source scanline to one or more destination rows. */
    const int y0 = (y * SCREEN_HEIGHT) / EB_VIEWPORT_HEIGHT;
    const int y1 = ((y + 1) * SCREEN_HEIGHT) / EB_VIEWPORT_HEIGHT;
    for (int screen_y = y0; screen_y < y1; ++screen_y) {
        for (int screen_x = 0; screen_x < SCREEN_TOP_WIDTH; ++screen_x) {
            const int x = (screen_x * EB_VIEWPORT_WIDTH) / SCREEN_TOP_WIDTH;
            const uint32_t rgb = pixel_to_rgb888(pixels[x]);
            /* Aurora framebuffer: column-major BGR24, ((x * 240) + (239-y)) * 3. */
            uint8_t *dst = top_pixels +
                (((size_t)screen_x * SCREEN_HEIGHT) +
                 (SCREEN_HEIGHT - 1 - screen_y)) * 3;
            dst[0] = (uint8_t)rgb;
            dst[1] = (uint8_t)(rgb >> 8);
            dst[2] = (uint8_t)(rgb >> 16);
        }
    }
}

pixel_t *platform_video_get_framebuffer(void) {
    return NULL;
}

void platform_video_end_frame(void) {
    if (top_pixels) {
        gfx_mark(SCREEN_TOP);
        gfx_present();
    }
}

void platform_video_set_vsync(bool enabled) {
    (void)enabled;
}
