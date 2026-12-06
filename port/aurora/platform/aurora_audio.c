#include "platform/platform.h"
#include "game/audio.h"
#include <audio.h>
#include <app_internal.h>
#include <string.h>

#define EB_AUDIO_RATE 32040u
#define EB_AUDIO_FRAME_SAMPLES 534u
/* Submit two adjacent SPC frames as one voice buffer.  SPC work still runs
 * once per game frame; batching only halves mailbox/voice restarts. */
#define EB_AUDIO_BATCH_FRAMES 2u
#define EB_AUDIO_SAMPLES (EB_AUDIO_FRAME_SAMPLES * EB_AUDIO_BATCH_FRAMES)

extern void os_dcache_clean_range(const void *addr, uint32_t len);

static int audio_started;
static unsigned audio_pending_frames;
static int audio_voice_supported;
static int16_t stereo_batch[EB_AUDIO_SAMPLES * 2];

/* AuroraOS may not have its audio core ready during the app's first
 * startup call. Retry from the frame pump so a transient early failure does
 * not leave the game permanently silent for the whole session. */
static int audio_try_start(void) {
    if (audio_started)
        return 1;
    if (!app_from_home() || !app_core())
        return 0;

    /* Voice playback was added after the original PCM command. Keep the
     * older PCM path available for AuroraOS cores predating voice support. */
    audio_voice_supported = audio_version() >= AUDIO_VOICE_VERSION;
    audio_init();
    if (!audio_engine_ready()) {
        audio_shutdown();
        return 0;
    }
    audio_pending_frames = 0;
    audio_started = 1;
    return 1;
}

bool platform_audio_init(void) {
    return audio_try_start() != 0;
}

void platform_audio_pump(void) {
    if (!audio_try_start() || !app_core())
        return;

    /* Keep the SPC/APU timeline in step with game frames.  Only the final
     * output submission is batched, avoiding a synchronous mailbox request
     * on every single frame. */
    int16_t *frame = stereo_batch +
        audio_pending_frames * EB_AUDIO_FRAME_SAMPLES * 2u;
    audio_generate_samples(frame, (int)EB_AUDIO_FRAME_SAMPLES);
    audio_pending_frames++;

    if (audio_pending_frames < EB_AUDIO_BATCH_FRAMES)
        return;

    int16_t *pcm = (int16_t *)AUDIO_PCM_ADDR;
    for (unsigned i = 0; i < EB_AUDIO_SAMPLES; ++i) {
        int32_t mixed = (int32_t)stereo_batch[i * 2] +
                        (int32_t)stereo_batch[i * 2 + 1];
        pcm[i] = (int16_t)(mixed / 2);
    }

    /* Flush only the PCM range the ARM11 voice will read. A full cache sync
     * here every two frames needlessly evicts the PPU and game hot paths. */
    os_dcache_clean_range(pcm, EB_AUDIO_SAMPLES * sizeof(int16_t));
    if (audio_voice_supported) {
        app_core_post(AUDIO_CMD_VOICE,
                      AUDIO_VOICE_PCM16 | AUDIO_VOICE_VOL(0x8000u),
                      AUDIO_PCM_ADDR, EB_AUDIO_SAMPLES * 2u, EB_AUDIO_RATE);
    } else {
        /* Legacy cores read the same shared PCM buffer through AUDIO_CMD_PCM. */
        app_core_post(AUDIO_CMD_PCM, 0u, EB_AUDIO_SAMPLES,
                      EB_AUDIO_RATE, 16u);
    }
    audio_pending_frames = 0;
}

void platform_audio_shutdown(void) {
    if (audio_started) {
        if (app_core())
            app_core_post(AUDIO_CMD_VOICE_STOP, 1u, 0, 0, 0);
        audio_shutdown();
        audio_pending_frames = 0;
        audio_started = 0;
    }
}

void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}
