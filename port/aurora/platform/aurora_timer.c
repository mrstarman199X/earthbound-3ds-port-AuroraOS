#include "platform/platform.h"
#include <aurora_app.h>

#define FRAME_US (1000000ULL / TARGET_FPS)

static uint64_t next_frame;
static uint64_t fps_window_start;
static uint32_t fps_frames;
static uint32_t fps_x10;

bool platform_timer_init(void) {
    next_frame = 0;
    fps_window_start = sys_micros();
    fps_frames = 0;
    fps_x10 = 0;
    return true;
}

void platform_timer_shutdown(void) {}

void platform_timer_frame_start(void) {
    next_frame = sys_micros() + FRAME_US;
}

void platform_timer_frame_end(void) {
    uint64_t now = sys_micros();
    if (next_frame == 0)
        next_frame = now + FRAME_US;

    if (now < next_frame) {
        uint64_t remaining = next_frame - now;
        if (remaining > 1800)
            sys_sleep((uint32_t)(remaining / 1000) - 1);
        while (sys_micros() < next_frame) {}
        next_frame += FRAME_US;
    } else {
        next_frame = now + FRAME_US;
    }
}

void platform_timer_update_fps(void) {
    ++fps_frames;
    uint64_t now = sys_micros();
    uint64_t elapsed = now - fps_window_start;
    if (elapsed >= 1000000) {
        fps_x10 = (uint32_t)(((uint64_t)fps_frames * 10000000ULL) / elapsed);
        fps_frames = 0;
        fps_window_start = now;
    }
}

void platform_timer_sleep_until(uint64_t deadline) {
    while (sys_micros() < deadline) {
        uint64_t remaining = deadline - sys_micros();
        if (remaining > 1800)
            sys_sleep((uint32_t)(remaining / 1000) - 1);
    }
}

uint64_t platform_timer_ticks(void) { return sys_micros(); }
uint64_t platform_timer_ticks_per_sec(void) { return 1000000ULL; }
uint32_t platform_timer_get_fps_tenths(void) { return fps_x10; }
