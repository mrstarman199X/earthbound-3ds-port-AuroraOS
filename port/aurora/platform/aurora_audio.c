#include "platform/platform.h"
#include "game/audio.h"
#include <audio.h>
#include <app_internal.h>
#include <string.h>

#define EB_AUDIO_RATE 32040u
#define EB_AUDIO_SAMPLES 534u /* 32040 Hz / 60 frames */

extern void os_cache_sync(void);

static int audio_started;
static int16_t stereo_frame[EB_AUDIO_SAMPLES * 2];

bool platform_audio_init(void) {
    /* Home Menu launches the app with Aurora's ARM11 audio core running. */
    if (!app_core())
        return false;

    audio_init();
    audio_started = 1;
    return true;
}

void platform_audio_pump(void) {
    if (!audio_started || !app_core())
        return;

    /* lakesnes advances exactly one 534-sample SPC/DSP frame per game frame.
     * Aurora's ARM11 audio core accepts signed mono PCM in shared FCRAM. */
    audio_generate_samples(stereo_frame, (int)EB_AUDIO_SAMPLES);

    int16_t *pcm = (int16_t *)AUDIO_PCM_ADDR;
    for (unsigned i = 0; i < EB_AUDIO_SAMPLES; ++i) {
        int32_t mixed = (int32_t)stereo_frame[i * 2] +
                        (int32_t)stereo_frame[i * 2 + 1];
        pcm[i] = (int16_t)(mixed / 2);
    }

    /* Make the shared PCM samples visible to the ARM11 before posting the
     * one-shot voice. One chunk is exactly one NTSC frame long. */
    os_cache_sync();
    app_core_post(AUDIO_CMD_VOICE,
                  0u | AUDIO_VOICE_PCM16 | AUDIO_VOICE_VOL(0x8000u),
                  AUDIO_PCM_ADDR, EB_AUDIO_SAMPLES * 2u, EB_AUDIO_RATE);
}

void platform_audio_shutdown(void) {
    if (audio_started) {
        if (app_core())
            app_core_post(AUDIO_CMD_VOICE_STOP, 1u, 0, 0, 0);
        audio_shutdown();
        audio_started = 0;
    }
}

void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}
