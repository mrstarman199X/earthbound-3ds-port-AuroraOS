#include "platform/platform.h"
#include <aurora_app.h>
#include <app_internal.h>
#include <timer.h>

/* Use Aurora's native ARM9 timer ticks directly. sys_micros() converts the
 * 64-bit counter to microseconds with a multiply/divide on every call; the
 * frame pacer polls the clock in a tight loop, so that conversion was wasted
 * work hundreds of times per frame on the Old 3DS. */
static uint32_t ticks_per_second;
static uint64_t frame_period_base;
static uint32_t frame_period_extra;
static uint32_t frame_period_remainder;
static uint32_t spin_ticks;
static uint64_t next_frame;
static uint64_t fps_window_start;
static uint32_t fps_frames;
static uint32_t fps_x10;

static uint64_t next_frame_period(void) {
    uint64_t period = frame_period_base;
    frame_period_remainder += frame_period_extra;
    if (frame_period_remainder >= TARGET_FPS) {
        ++period;
        frame_period_remainder -= TARGET_FPS;
    }
    return period;
}

bool platform_timer_init(void) {
    ticks_per_second = timer_hz();
    if (!ticks_per_second)
        return false;

    /* Precompute the quotient, remainder and short-spin threshold once.
     * Avoid 64-bit division in the per-frame pacing path. */
    frame_period_base = ticks_per_second / TARGET_FPS;
    frame_period_extra = ticks_per_second % TARGET_FPS;
    spin_ticks = (uint32_t)(((uint64_t)ticks_per_second * 1800ULL) / 1000000ULL);

    next_frame = 0;
    frame_period_remainder = 0;
    fps_window_start = app_ticks64();
    fps_frames = 0;
    fps_x10 = 0;
    return true;
}

void platform_timer_shutdown(void) {}

void platform_timer_frame_start(void) {
    next_frame = app_ticks64() + next_frame_period();
}

void platform_timer_frame_end(void) {
    if (next_frame == 0)
        next_frame = app_ticks64() + next_frame_period();
    platform_timer_sleep_until(next_frame);
}

void platform_timer_update_fps(void) {
    ++fps_frames;
    uint64_t now = app_ticks64();
    uint64_t elapsed = now - fps_window_start;
    if (elapsed >= ticks_per_second) {
        fps_x10 = (uint32_t)(((uint64_t)fps_frames *
                              ticks_per_second * 10ULL) / elapsed);
        fps_frames = 0;
        fps_window_start = now;
    }
}

void platform_timer_sleep_until(uint64_t deadline) {
    uint64_t now = app_ticks64();
    while (now < deadline) {
        uint64_t remaining = deadline - now;
        if (remaining > spin_ticks)
            app_wait_ticks(remaining - spin_ticks);
        now = app_ticks64();
    }
}

uint64_t platform_timer_ticks(void) { return app_ticks64(); }
uint64_t platform_timer_ticks_per_sec(void) { return ticks_per_second; }
uint32_t platform_timer_get_fps_tenths(void) { return fps_x10; }
