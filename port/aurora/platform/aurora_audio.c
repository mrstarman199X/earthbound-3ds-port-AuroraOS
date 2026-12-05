#include "platform/platform.h"
#include "game/audio.h"
#include <audio.h>
#include <string.h>

#define EB_AUDIO_RATE 32040u
#define EB_AUDIO_SAMPLES 534u /* 32040 Hz / 60 frames */

static int audio_started;
static int16_t stereo_frame[EB_AUDIO_SAMPLES * 2];

bool platform_audio_init(void) {
    /* Home Menu normally leaves the Aurora ARM11 audio core running. Wait for
     * its command mailbox before asking it to play the first PCM frame. */
    if (!audio_wait_ready(1500))
        return false;

    audio_init();
    audio_started = 1;
    return true;
}

void platform_audio_pump(void) {
    if (!audio_started)
        return;

    /* lakesnes advances exactly one 534-sample SPC/DSP frame per game frame.
     * Aurora's app voice API accepts signed mono PCM in shared FCRAM. Mix the
     * DSP's stereo output to mono; the 3DS speaker path is centred. */
    audio_generate_samples(stereo_frame, (int)EB_AUDIO_SAMPLES);

    int16_t *pcm = (int16_t *)AUDIO_PCM_ADDR;
    for (unsigned i = 0; i < EB_AUDIO_SAMPLES; ++i) {
        int32_t mixed = (int32_t)stereo_frame[i * 2] +
                        (int32_t)stereo_frame[i * 2 + 1];
        pcm[i] = (int16_t)(mixed / 2);
    }

    /* Voice zero is reserved for the continuous music stream. Each one-shot
     * is exactly one NTSC frame long, so consecutive calls remain contiguous. */
    audio_voice_play(0, AUDIO_PCM_ADDR, EB_AUDIO_SAMPLES, EB_AUDIO_RATE, 0);
}

void platform_audio_shutdown(void) {
    if (audio_started) {
        audio_voices_stop_mask(1u);
        audio_shutdown();
        audio_started = 0;
    }
}

void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}
