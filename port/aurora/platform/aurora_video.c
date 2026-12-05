#include "platform/platform.h"
#include "core/types.h"
#include <aurora_app.h>
#include <string.h>

static uint8_t *top_pixels;

/* Stage scanlines in normal row-major order, then transpose them into
 * AuroraOS's column-major RGB framebuffer at frame end.  Writing the
 * display buffer one pixel at a time from the PPU scanline callback causes
 * a 720-byte stride between stores and is needlessly cache-unfriendly. */
#define EB_DISPLAY_WIDTH EB_VIEWPORT_WIDTH
#define EB_DISPLAY_HEIGHT EB_VIEWPORT_HEIGHT
#define EB_DISPLAY_X ((SCREEN_TOP_WIDTH - EB_DISPLAY_WIDTH) / 2)
#define EB_DISPLAY_Y ((SCREEN_HEIGHT - EB_DISPLAY_HEIGHT) / 2)

static pixel_t frame_pixels[EB_DISPLAY_WIDTH * EB_DISPLAY_HEIGHT];

/* RGB565 channel expansion tables. The PPU's pixels are already in
 * BGR565 on Aurora, so this avoids repeating masks and bit replication for
 * every output pixel. */
static uint32_t red_lut[32];
static uint32_t green_lut[64];
static uint32_t blue_lut[32];

static void set_top_pixel(int x, int y, uint32_t rgb) {
    uint8_t *dst = top_pixels +
        (((size_t)x * SCREEN_HEIGHT) + (SCREEN_HEIGHT - 1 - y)) * 3;
    dst[0] = (uint8_t)rgb;
    dst[1] = (uint8_t)(rgb >> 8);
    dst[2] = (uint8_t)(rgb >> 16);
}

static void init_rgb_lut(void) {
    for (unsigned i = 0; i < 32; ++i) {
        uint32_t c = (i << 3) | (i >> 2);
#ifdef EB_PIXEL_RGB565
        red_lut[i] = c << 16;
        blue_lut[i] = c;
#else
        red_lut[i] = c << 16;
        blue_lut[i] = c;
#endif
    }
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t c = (i << 2) | (i >> 4);
        green_lut[i] = c << 8;
    }
}

bool platform_video_init(void) {
    top_pixels = gfx_framebuffer(SCREEN_TOP);
    if (!top_pixels)
        return false;

    for (int x = 0; x < SCREEN_TOP_WIDTH; ++x) {
        for (int y = 0; y < SCREEN_HEIGHT; ++y)
            set_top_pixel(x, y, 0x101018u);
    }

    init_rgb_lut();
    memset(frame_pixels, 0, sizeof(frame_pixels));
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
    if (!pixels || y < 0 || y >= EB_DISPLAY_HEIGHT)
        return;

    memcpy(&frame_pixels[y * EB_DISPLAY_WIDTH], pixels,
           EB_DISPLAY_WIDTH * sizeof(pixel_t));
}

pixel_t *platform_video_get_framebuffer(void) {
    return NULL;
}

void platform_video_end_frame(void) {
    if (!top_pixels)
        return;

    /* Aurora stores columns contiguously, bottom-to-top. Compute each
     * column address once, then walk it with a fixed -3 byte step. */
    for (int x = 0; x < EB_DISPLAY_WIDTH; ++x) {
        uint8_t *dst = top_pixels +
            (((size_t)(EB_DISPLAY_X + x) * SCREEN_HEIGHT) +
             (SCREEN_HEIGHT - 1 - EB_DISPLAY_Y)) * 3;
        for (int y = 0; y < EB_DISPLAY_HEIGHT; ++y) {
            uint16_t px = frame_pixels[y * EB_DISPLAY_WIDTH + x];
#ifdef EB_PIXEL_RGB565
            uint32_t rgb = red_lut[(px >> 11) & 31] |
                           green_lut[(px >> 5) & 63] |
                           blue_lut[px & 31];
#else
            uint32_t rgb = red_lut[px & 31] |
                           green_lut[(px >> 5) & 63] |
                           blue_lut[(px >> 11) & 31];
#endif
            dst[0] = (uint8_t)rgb;
            dst[1] = (uint8_t)(rgb >> 8);
            dst[2] = (uint8_t)(rgb >> 16);
            dst -= 3;
        }
    }

    gfx_mark(SCREEN_TOP);
    gfx_present();
}

void platform_video_set_vsync(bool enabled) {
    (void)enabled;
}
