#include "platform/platform.h"
#include "core/types.h"
#include "aurora_bottom.h"
#include <aurora_app.h>
#include <string.h>

static uint8_t *top_pixels;

/* Stage scanlines in row-major order, then transpose them into AuroraOS's
 * column-major RGB framebuffer. */
#define EB_DISPLAY_WIDTH EB_VIEWPORT_WIDTH
#define EB_DISPLAY_HEIGHT EB_VIEWPORT_HEIGHT
#define EB_DISPLAY_X ((SCREEN_TOP_WIDTH - EB_DISPLAY_WIDTH) / 2)
#define EB_DISPLAY_Y ((SCREEN_HEIGHT - EB_DISPLAY_HEIGHT) / 2)

/* Small tiles keep the row-major staging reads in cache while preserving
 * contiguous writes to AuroraOS's column-major display buffer. */
#define EB_TRANSPOSE_TILE_W 16
#define EB_TRANSPOSE_TILE_H 8

static pixel_t frame_pixels[EB_DISPLAY_WIDTH * EB_DISPLAY_HEIGHT] __attribute__((aligned(32)));
static bool crt_intro_active;
static uint16_t crt_row_scale[EB_DISPLAY_HEIGHT];
static uint16_t crt_col_scale[EB_DISPLAY_WIDTH];

/* Precompute a restrained barrel curve once. Fixed-point scale tables keep
 * the intro-only effect cheap enough for the Old 3DS hot path. */
static void init_crt_curve(void) {
    for (int y = 0; y < EB_DISPLAY_HEIGHT; ++y) {
        int dy = y * 2 - (EB_DISPLAY_HEIGHT - 1);
        unsigned norm2 = (unsigned)(dy * dy) * 256u /
                         (unsigned)((EB_DISPLAY_HEIGHT - 1) * (EB_DISPLAY_HEIGHT - 1));
        crt_row_scale[y] = (uint16_t)(256u - (norm2 * 20u / 256u));
    }
    for (int x = 0; x < EB_DISPLAY_WIDTH; ++x) {
        int dx = x * 2 - (EB_DISPLAY_WIDTH - 1);
        unsigned norm2 = (unsigned)(dx * dx) * 256u /
                         (unsigned)((EB_DISPLAY_WIDTH - 1) * (EB_DISPLAY_WIDTH - 1));
        crt_col_scale[x] = (uint16_t)(256u - (norm2 * 20u / 256u));
    }
}

void platform_video_set_crt(bool enabled) {
    crt_intro_active = enabled;
}

/* Expand RGB565 channels once through lookup tables rather than repeating
 * bit replication arithmetic for every output pixel. */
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
        red_lut[i] = c << 16;
        blue_lut[i] = c;
    }
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t c = (i << 2) | (i >> 4);
        green_lut[i] = c << 8;
    }
}

static inline uint32_t expand_pixel(uint16_t px) {
#ifdef EB_PIXEL_RGB565
    return red_lut[(px >> 11) & 31] |
           green_lut[(px >> 5) & 63] |
           blue_lut[px & 31];
#else
    return red_lut[px & 31] |
           green_lut[(px >> 5) & 63] |
           blue_lut[(px >> 11) & 31];
#endif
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
    init_crt_curve();
    crt_intro_active = false;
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

/* Normal gameplay never uses the CRT path. Keep its framebuffer conversion
 * branch-free: the intro effect must not add a per-pixel test or coordinate
 * math to the 96,000-pixel gameplay frame. */
static void video_present_normal(void) {
    for (int tile_y = 0; tile_y < EB_DISPLAY_HEIGHT;
         tile_y += EB_TRANSPOSE_TILE_H) {
        int tile_y_end = tile_y + EB_TRANSPOSE_TILE_H;
        if (tile_y_end > EB_DISPLAY_HEIGHT)
            tile_y_end = EB_DISPLAY_HEIGHT;

        for (int tile_x = 0; tile_x < EB_DISPLAY_WIDTH;
             tile_x += EB_TRANSPOSE_TILE_W) {
            int tile_x_end = tile_x + EB_TRANSPOSE_TILE_W;
            if (tile_x_end > EB_DISPLAY_WIDTH)
                tile_x_end = EB_DISPLAY_WIDTH;

            for (int x = tile_x; x < tile_x_end; ++x) {
                uint8_t *dst = top_pixels +
                    (((size_t)(EB_DISPLAY_X + x) * SCREEN_HEIGHT) +
                     (SCREEN_HEIGHT - 1 - (EB_DISPLAY_Y + tile_y))) * 3;
                /* Four vertically adjacent RGB24 pixels occupy 12 bytes.
                 * On Aurora's 400x240 framebuffer the first byte is 4-byte
                 * aligned for each 4-row group, so pack them into three word
                 * stores instead of twelve byte stores. The source order is
                 * reversed because the panel framebuffer stores columns
                 * bottom-to-top. */
                for (int y = tile_y; y < tile_y_end; y += 4) {
                    const uint16_t *src =
                        &frame_pixels[(y + 3) * EB_DISPLAY_WIDTH + x];
                    uint8_t *out = top_pixels +
                        (((size_t)(EB_DISPLAY_X + x) * SCREEN_HEIGHT) +
                         (SCREEN_HEIGHT - 1 - (EB_DISPLAY_Y + y + 3))) * 3;
                    uint32_t c0 = expand_pixel(src[0]);
                    uint32_t c1 = expand_pixel(src[-EB_DISPLAY_WIDTH]);
                    uint32_t c2 = expand_pixel(src[-2 * EB_DISPLAY_WIDTH]);
                    uint32_t c3 = expand_pixel(src[-3 * EB_DISPLAY_WIDTH]);

                    if (((uintptr_t)out & 3u) == 0) {
                        typedef uint32_t __attribute__((may_alias)) u32_alias;
                        u32_alias *words = (u32_alias *)out;
                        words[0] = (c0 & 0x00FFFFFFu) | ((c1 & 0xFFu) << 24);
                        words[1] = ((c1 >> 8) & 0xFFFFu) | ((c2 & 0xFFFFu) << 16);
                        words[2] = ((c2 >> 16) & 0xFFu) | (c3 << 8);
                    } else {
                        /* Keep a safe path if a future viewport changes the
                         * alignment assumptions. */
                        uint32_t colors[4] = {c0, c1, c2, c3};
                        for (int i = 0; i < 4; ++i) {
                            out[0] = (uint8_t)colors[i];
                            out[1] = (uint8_t)(colors[i] >> 8);
                            out[2] = (uint8_t)(colors[i] >> 16);
                            out += 3;
                        }
                    }
                }
            }
        }
    }
}

void platform_video_end_frame(void) {
    if (!top_pixels)
        return;

    if (!crt_intro_active) {
        video_present_normal();
        gfx_mark(SCREEN_TOP);
        aurora_bottom_render();
        gfx_present();
        return;
    }

    for (int tile_y = 0; tile_y < EB_DISPLAY_HEIGHT;
         tile_y += EB_TRANSPOSE_TILE_H) {
        int tile_y_end = tile_y + EB_TRANSPOSE_TILE_H;
        if (tile_y_end > EB_DISPLAY_HEIGHT)
            tile_y_end = EB_DISPLAY_HEIGHT;

        for (int tile_x = 0; tile_x < EB_DISPLAY_WIDTH;
             tile_x += EB_TRANSPOSE_TILE_W) {
            int tile_x_end = tile_x + EB_TRANSPOSE_TILE_W;
            if (tile_x_end > EB_DISPLAY_WIDTH)
                tile_x_end = EB_DISPLAY_WIDTH;

            for (int x = tile_x; x < tile_x_end; ++x) {
                uint8_t *dst = top_pixels +
                    (((size_t)(EB_DISPLAY_X + x) * SCREEN_HEIGHT) +
                     (SCREEN_HEIGHT - 1 - (EB_DISPLAY_Y + tile_y))) * 3;

                /* Walk the row-major source with a fixed stride. This
                 * avoids a multiply/index calculation for every pixel while
                 * keeping the destination writes contiguous in Aurora's
                 * column-major RGB24 framebuffer. */
                const uint16_t *src = &frame_pixels[tile_y * EB_DISPLAY_WIDTH + x];
                for (int y = tile_y; y < tile_y_end; ++y) {
                    uint16_t px = *src;
                    if (crt_intro_active) {
                        int ox = x - (EB_DISPLAY_WIDTH / 2);
                        int oy = y - (EB_DISPLAY_HEIGHT / 2);
                        int sx = (EB_DISPLAY_WIDTH / 2) +
                                 ((ox * (int)crt_col_scale[x]) >> 8);
                        int sy = (EB_DISPLAY_HEIGHT / 2) +
                                 ((oy * (int)crt_row_scale[y]) >> 8);
                        if (sx < 0) sx = 0;
                        if (sx >= EB_DISPLAY_WIDTH) sx = EB_DISPLAY_WIDTH - 1;
                        if (sy < 0) sy = 0;
                        if (sy >= EB_DISPLAY_HEIGHT) sy = EB_DISPLAY_HEIGHT - 1;
                        px = frame_pixels[sy * EB_DISPLAY_WIDTH + sx];
                    }
                    uint32_t rgb = expand_pixel(px);
                    if (crt_intro_active) {
                        /* Scanline shadow plus gentle edge falloff. */
                        unsigned shade = ((y & 1) ? 218u : 256u);
                        int edge_x = x < EB_DISPLAY_WIDTH - 1 - x ? x : EB_DISPLAY_WIDTH - 1 - x;
                        int edge_y = y < EB_DISPLAY_HEIGHT - 1 - y ? y : EB_DISPLAY_HEIGHT - 1 - y;
                        if (edge_x < 36) shade = shade * (220u + (unsigned)edge_x) / 256u;
                        if (edge_y < 24) shade = shade * (232u + (unsigned)edge_y) / 256u;
                        rgb = (((rgb & 0xFFu) * shade / 256u)) |
                              (((((rgb >> 8) & 0xFFu) * shade / 256u)) << 8) |
                              (((((rgb >> 16) & 0xFFu) * shade / 256u)) << 16);
                    }
                    dst[0] = (uint8_t)rgb;
                    dst[1] = (uint8_t)(rgb >> 8);
                    dst[2] = (uint8_t)(rgb >> 16);
                    src += EB_DISPLAY_WIDTH;
                    dst -= 3;
                }
            }
        }
    }

    gfx_mark(SCREEN_TOP);
    aurora_bottom_render();
    gfx_present();
}

void platform_video_set_vsync(bool enabled) {
    (void)enabled;
}
