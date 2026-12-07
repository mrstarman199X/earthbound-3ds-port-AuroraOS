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

    for (int x = 0; x < SCREEN_TOP_WIDTH; ++x) {
        for (int y = 0; y < SCREEN_HEIGHT; ++y)
            set_top_pixel(x, y, 0x101018u);
    }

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

/* Four RGB24 pixels occupy twelve bytes. Pack them into three aligned word
 * stores instead of twelve byte stores on the ARM9 framebuffer path. */
static inline void store_rgb24x4(uint8_t *dst, uint32_t p0, uint32_t p1,
                                  uint32_t p2, uint32_t p3) {
    uint32_t w0 = (p0 & 0x00FFFFFFu) | ((p1 & 0xFFu) << 24);
    uint32_t w1 = ((p1 >> 8) & 0xFFFFu) | ((p2 & 0xFFFFu) << 16);
    uint32_t w2 = ((p2 >> 16) & 0xFFu) | ((p3 & 0x00FFFFFFu) << 8);
    /* The 400x240 column-major framebuffer gives each four-pixel run
     * a 4-byte-aligned address (720-byte columns, 24-byte tile-row steps). */
    typedef uint32_t __attribute__((may_alias)) u32_alias;
    u32_alias *out = (u32_alias *)__builtin_assume_aligned(dst, 4);
    out[0] = w0;
    out[1] = w1;
    out[2] = w2;
}

void platform_video_end_frame(void) {
    if (!top_pixels)
        return;

    /* Transpose in 8x8 tiles. The source is row-major and the display
     * framebuffer is column-major: a full-frame transpose reads one pixel
     * from each distant source row per store, thrashing the ARM9 data cache.
     * Loading each small tile row-wise keeps the source hot, then each output
     * column is written as one contiguous 24-byte run. */
    for (int ty = 0; ty < EB_DISPLAY_HEIGHT; ty += 8) {
        for (int tx = 0; tx < EB_DISPLAY_WIDTH; tx += 8) {
            pixel_t tile[8][8];
            for (int row = 0; row < 8; ++row) {
                const pixel_t *src =
                    &frame_pixels[(ty + row) * EB_DISPLAY_WIDTH + tx];
                memcpy(tile[row], src, sizeof(tile[row]));
            }

            for (int col = 0; col < 8; ++col) {
                uint8_t *dst = top_pixels +
                    (((size_t)(EB_DISPLAY_X + tx + col) * SCREEN_HEIGHT) +
                     (SCREEN_HEIGHT - 1 - (EB_DISPLAY_Y + ty + 7))) * 3;
                uint32_t p0 = pixel_to_rgb888(tile[7][col]);
                uint32_t p1 = pixel_to_rgb888(tile[6][col]);
                uint32_t p2 = pixel_to_rgb888(tile[5][col]);
                uint32_t p3 = pixel_to_rgb888(tile[4][col]);
                store_rgb24x4(dst, p0, p1, p2, p3);
                dst += 12;

                p0 = pixel_to_rgb888(tile[3][col]);
                p1 = pixel_to_rgb888(tile[2][col]);
                p2 = pixel_to_rgb888(tile[1][col]);
                p3 = pixel_to_rgb888(tile[0][col]);
                store_rgb24x4(dst, p0, p1, p2, p3);
            }
        }
    }

    gfx_mark(SCREEN_TOP);
    gfx_present();
}

void platform_video_set_vsync(bool enabled) {
    (void)enabled;
}
