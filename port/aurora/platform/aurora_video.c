#include "platform/platform.h"
#include "core/types.h"
#include <aurora_app.h>

static uint8_t *top_pixels;

/* Keep the SNES framebuffer at native pixel resolution.  Fractional
 * 256x224 -> 320x240 nearest-neighbour scaling made adjacent source pixels
 * occupy different numbers of LCD pixels, producing visibly uneven edges. */
#define EB_DISPLAY_WIDTH EB_VIEWPORT_WIDTH
#define EB_DISPLAY_HEIGHT EB_VIEWPORT_HEIGHT
#define EB_DISPLAY_X ((SCREEN_TOP_WIDTH - EB_DISPLAY_WIDTH) / 2)
#define EB_DISPLAY_Y ((SCREEN_HEIGHT - EB_DISPLAY_HEIGHT) / 2)

static void set_top_pixel(int x, int y, uint32_t rgb) {
    uint8_t *dst = top_pixels +
        (((size_t)x * SCREEN_HEIGHT) + (SCREEN_HEIGHT - 1 - y)) * 3;
    dst[0] = (uint8_t)rgb;
    dst[1] = (uint8_t)(rgb >> 8);
    dst[2] = (uint8_t)(rgb >> 16);
}

bool platform_video_init(void) {
    top_pixels = gfx_framebuffer(SCREEN_TOP);
    if (!top_pixels)
        return false;

    /* A quiet surround; the game image itself remains pixel-perfect. */
    for (int x = 0; x < SCREEN_TOP_WIDTH; ++x) {
        for (int y = 0; y < SCREEN_HEIGHT; ++y)
            set_top_pixel(x, y, 0x101018u);
    }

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
    if (!top_pixels || !pixels || y < 0 || y >= EB_DISPLAY_HEIGHT)
        return;

    for (int x = 0; x < EB_DISPLAY_WIDTH; ++x) {
        const uint32_t rgb = pixel_to_rgb888(pixels[x]);
        set_top_pixel(EB_DISPLAY_X + x, EB_DISPLAY_Y + y, rgb);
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
