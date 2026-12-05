#include "platform/platform.h"

/* The engine produces a continuous SPC700/DSP PCM stream. AuroraOS SDK 1.7
 * only exposes WAV-file playback, not a streaming PCM callback. */
bool platform_audio_init(void) { return true; }
void platform_audio_shutdown(void) {}
void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}
