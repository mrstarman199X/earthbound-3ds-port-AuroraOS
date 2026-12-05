#include "platform/platform.h"
#include "game_main.h"

bool platform_headless = false;
bool platform_skip_intro = false;
int platform_max_frames = 0;

int main(void) {
    if (!platform_video_init() || !platform_input_init() || !platform_timer_init())
        return 1;

    /* AuroraOS SDK 1.7 has WAV playback but no streaming PCM callback yet.
     * Keep the first baseline silent rather than introducing broken audio. */
    platform_audio_init();
    platform_save_init();

    game_init();
    platform_timer_frame_start();

    for (;;)
        game_logic_entry();

    return 0;
}
