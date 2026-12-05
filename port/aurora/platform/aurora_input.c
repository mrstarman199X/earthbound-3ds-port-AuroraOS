#include "platform/platform.h"
#include "include/pad.h"
#include <aurora_app.h>

static uint16_t pad_state;
static uint16_t pad_new;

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
    hid_scan();
    return true;
}

void platform_input_shutdown(void) {}

void platform_input_poll(void) {
    hid_scan();
    pad_state = map_keys(hid_keys_held());
    pad_new = map_keys(hid_keys_down());
}

uint16_t platform_input_get_pad(void) { return pad_state; }
uint16_t platform_input_get_pad_new(void) { return pad_new; }
uint16_t platform_input_get_aux(void) { return 0; }
bool platform_input_quit_requested(void) { return false; }
void platform_request_quit(void) { app_quit(); }
