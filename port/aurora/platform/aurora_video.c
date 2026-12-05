#include "platform/platform.h"
#include "core/types.h"
#include <aurora_app.h>

#define EB_SCREEN_X ((SCREEN_TOP_WIDTH - SNES_WIDTH) / 2)
#define EB_SCREEN_Y ((SCREEN_HEIGHT - SNES_HEIGHT) / 2)

static uint8_t *top_pixels;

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

    const int screen_y = EB_SCREEN_Y + y;
    if (screen_y < 0 || screen_y >= SCREEN_HEIGHT)
        return;

    for (int x = 0; x < EB_VIEWPORT_WIDTH; ++x) {
        const int screen_x = EB_SCREEN_X + x;
        if (screen_x < 0 || screen_x >= SCREEN_TOP_WIDTH)
            continue;

        /* Aurora framebuffer: column-major BGR24, ((x * 240) + (239-y)) * 3. */
        uint8_t *dst = top_pixels +
            (((size_t)screen_x * SCREEN_HEIGHT) + (SCREEN_HEIGHT - 1 - screen_y)) * 3;
        const uint32_t rgb = pixel_to_rgb888(pixels[x]);
        dst[0] = (uint8_t)rgb;
        dst[1] = (uint8_t)(rgb >> 8);
        dst[2] = (uint8_t)(rgb >> 16);
    }
}

pixel_t *platform_video_get_framebuffer(void) {
    return NULL;
}

void platform_video_end_frame(void) {
    if (top_pixels) {
        gfx_mark(SCREEN_TOP);
        /* Aurora only transfers marked framebuffers at a present boundary.
         * The game owns its frame loop, so present here instead of relying on
         * app_loop(), which this port deliberately does not call. */
        gfx_present();
    }
}

void platform_video_set_vsync(bool enabled) {
    (void)enabled;
}
