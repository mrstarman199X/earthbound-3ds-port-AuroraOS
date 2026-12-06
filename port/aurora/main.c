#include "platform/platform.h"
#include "game_main.h"
#include "platform/aurora_bottom.h"

bool platform_headless = false;
bool platform_skip_intro = false;
int platform_max_frames = 0;

int main(void) {
    if (!platform_video_init() || !platform_input_init() || !platform_timer_init())
        return 1;

    /* Start the SPC700/DSP engine and AuroraOS's frame-synchronous PCM output. */
    platform_audio_init();
    platform_save_init();

    game_init();
    aurora_bottom_init();
    platform_timer_frame_start();

    for (;;)
        game_logic_entry();

    return 0;
}
