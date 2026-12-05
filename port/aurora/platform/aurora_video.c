#include "platform/platform.h"
#include "core/types.h"
#include <aurora_app.h>

static uint8_t *top_pixels;

#define EB_DISPLAY_WIDTH 320
#define EB_DISPLAY_X ((SCREEN_TOP_WIDTH - EB_DISPLAY_WIDTH) / 2)

/* Present the SNES picture in its intended 4:3 display geometry.
 * The 320x240 viewport fills the screen vertically; the remaining 80
 * horizontal pixels form a restrained dark surround instead of stretching
 * the original image to the 5:3 LCD shape. */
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

    /* Quiet side gutters with a subtle inset edge; no text or fake UI. */
    for (int x = 0; x < SCREEN_TOP_WIDTH; ++x) {
        uint32_t shade = (x == EB_DISPLAY_X - 1 ||
                          x == EB_DISPLAY_X + EB_DISPLAY_WIDTH)
                             ? 0x282631u : 0x101018u;
        for (int y = 0; y < SCREEN_HEIGHT; ++y)
            set_top_pixel(x, y, shade);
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
    if (!top_pixels || !pixels || y < 0 || y >= EB_VIEWPORT_HEIGHT)
        return;

    const int screen_y0 = (y * SCREEN_HEIGHT) / EB_VIEWPORT_HEIGHT;
    const int screen_y1 = ((y + 1) * SCREEN_HEIGHT) / EB_VIEWPORT_HEIGHT;

    for (int screen_y = screen_y0; screen_y < screen_y1; ++screen_y) {
        for (int screen_x = 0; screen_x < EB_DISPLAY_WIDTH; ++screen_x) {
            /* 4:3 output correction: preserve the complete 256x224 frame. */
            const int source_x = (screen_x * EB_VIEWPORT_WIDTH) / EB_DISPLAY_WIDTH;
            const uint32_t rgb = pixel_to_rgb888(pixels[source_x]);
            set_top_pixel(EB_DISPLAY_X + screen_x, screen_y, rgb);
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
