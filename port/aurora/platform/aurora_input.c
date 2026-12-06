#include "platform/platform.h"
#include "include/pad.h"
#include <aurora_app.h>
#include "aurora_bottom.h"

static uint16_t pad_state;
static uint16_t pad_new;
static uint16_t aux_state;

static uint16_t map_keys(uint32_t keys) {
    uint16_t pad = 0;
    if (keys & (KEY_UP | KEY_CPAD_UP))       pad |= PAD_UP;
    if (keys & (KEY_DOWN | KEY_CPAD_DOWN))   pad |= PAD_DOWN;
    if (keys & (KEY_LEFT | KEY_CPAD_LEFT))   pad |= PAD_LEFT;
    if (keys & (KEY_RIGHT | KEY_CPAD_RIGHT)) pad |= PAD_RIGHT;
    if (keys & KEY_A)      pad |= PAD_A;
    if (keys & KEY_B)      pad |= PAD_B;
    if (keys & KEY_X)      pad |= PAD_X;
    if (keys & KEY_Y)      pad |= PAD_Y;
    if (keys & KEY_L)      pad |= PAD_L;
    if (keys & KEY_R)      pad |= PAD_R;
    if (keys & KEY_START)  pad |= PAD_START;
    if (keys & KEY_SELECT) pad |= PAD_SELECT;
    return pad;
}

bool platform_input_init(void) {
    pad_state = 0;
    pad_new = 0;
    aux_state = 0;
    hid_scan();
    return true;
}

void platform_input_shutdown(void) {}

void platform_input_poll(void) {
    hid_scan();
    uint32_t held = hid_keys_held();
    uint32_t pressed = hid_keys_down();

    /* L+R is an out-of-game diagnostic shortcut on the Old 3DS. Holding
     * both shoulder buttons toggles the built-in LOG/PPU/FPS overlay.
     * Suppress the two game buttons only while the chord is held. */
    bool profile_chord = (held & (KEY_L | KEY_R)) == (KEY_L | KEY_R);
    uint16_t touch_pad = aurora_bottom_touch();
    pad_state = map_keys(held) | touch_pad;
    pad_new = map_keys(pressed);
    if (hid_touch_down())
        pad_new |= touch_pad;
    if (profile_chord) {
        pad_state &= (uint16_t)~(PAD_L | PAD_R);
        pad_new &= (uint16_t)~(PAD_L | PAD_R);
        aux_state = AUX_FPS_TOGGLE;
    } else {
        aux_state = 0;
    }
}

uint16_t platform_input_get_pad(void) { return pad_state; }
uint16_t platform_input_get_pad_new(void) { return pad_new; }
uint16_t platform_input_get_aux(void) { return aux_state; }
bool platform_input_quit_requested(void) { return false; }
void platform_request_quit(void) { app_quit(); }
