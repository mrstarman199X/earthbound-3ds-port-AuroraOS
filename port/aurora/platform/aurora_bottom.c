#include "aurora_bottom.h"

#include <aurora_app.h>
#include <stdio.h>
#include <string.h>

#include "game/battle.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/text.h"
#include "include/pad.h"
#include "include/constants.h"
#include "snes/ppu.h"

enum {
    PAGE_STATUS = 0,
    PAGE_ITEMS,
    PAGE_PSI,
    PAGE_BATTLE,
    PAGE_MAP,
    PAGE_COUNT
};

#define BOTTOM_W SCREEN_BOTTOM_WIDTH
#define BOTTOM_H SCREEN_HEIGHT

static uint8_t *bottom_fb;
static uint8_t active_page;
static uint8_t selected_character = 1;
static bool bottom_dirty = true;
static unsigned render_divider;
static uint8_t inventory_page;
static uint8_t selected_item_row;

static const char *const page_titles[PAGE_COUNT] = {
    "STATUS", "GOODS", "PSI", "BATTLE", "MAP"
};

static void pixel(int x, int y, uint32_t rgb) {
    size_t off;
    if (!bottom_fb || x < 0 || x >= BOTTOM_W || y < 0 || y >= BOTTOM_H)
        return;
    off = ((size_t)x * BOTTOM_H + (BOTTOM_H - 1 - y)) * 3u;
    bottom_fb[off + 0] = (uint8_t)rgb;
    bottom_fb[off + 1] = (uint8_t)(rgb >> 8);
    bottom_fb[off + 2] = (uint8_t)(rgb >> 16);
}

static void rect(int x, int y, int w, int h, uint32_t rgb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > BOTTOM_W) w = BOTTOM_W - x;
    if (y + h > BOTTOM_H) h = BOTTOM_H - y;
    if (w <= 0 || h <= 0) return;

    for (int xx = x; xx < x + w; ++xx) {
        size_t off = ((size_t)xx * BOTTOM_H + (BOTTOM_H - y - h)) * 3u;
        for (int yy = 0; yy < h; ++yy, off += 3u) {
            bottom_fb[off + 0] = (uint8_t)rgb;
            bottom_fb[off + 1] = (uint8_t)(rgb >> 8);
            bottom_fb[off + 2] = (uint8_t)(rgb >> 16);
        }
    }
}

static void eb_char(int x, int y, uint8_t code, uint8_t font_id,
                    uint32_t color) {
    uint8_t idx, width, height;
    const uint8_t *glyph;

    if (code < 0x50 || code >= 0x50 + FONT_CHAR_COUNT)
        return;
    idx = (uint8_t)(code - 0x50);
    glyph = font_get_glyph(font_id, idx);
    if (!glyph) return;

    width = font_get_width(font_id, idx);
    height = font_get_height(font_id);
    if (height > 16) height = 16;
    for (int row = 0; row < height; ++row) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < width && col < 8; ++col) {
            if (!(bits & (0x80u >> col)))
                pixel(x + col, y + row, color);
        }
    }
}

static int eb_string(int x, int y, const uint8_t *s, int max_len,
                     uint8_t font_id, uint32_t color) {
    int cx = x;
    if (!s) return 0;
    for (int i = 0; i < max_len && s[i]; ++i) {
        uint8_t code = s[i];
        if (code >= 0x50 && code < 0x50 + FONT_CHAR_COUNT) {
            eb_char(cx, y, code, font_id, color);
            cx += font_get_width(font_id, (uint8_t)(code - 0x50)) + 1;
        }
    }
    return cx - x;
}

static int ascii_string(int x, int y, const char *s, uint8_t font_id,
                        uint32_t color) {
    int cx = x;
    if (!s) return 0;
    while (*s) {
        uint8_t code = ascii_to_eb_char(*s++);
        if (code >= 0x50 && code < 0x50 + FONT_CHAR_COUNT) {
            eb_char(cx, y, code, font_id, color);
            cx += font_get_width(font_id, (uint8_t)(code - 0x50)) + 1;
        } else {
            cx += 5;
        }
    }
    return cx - x;
}

static void number_at(int x, int y, const char *label, unsigned value) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%s %u", label, value);
    ascii_string(x, y, buf, FONT_ID_TINY, 0xF0F0F0u);
}

static uint8_t first_party_character(void) {
    for (unsigned i = 0; i < game_state.player_controlled_party_count &&
                         i < TOTAL_PARTY_COUNT; ++i) {
        uint8_t id = game_state.player_controlled_party_members[i];
        if (id >= 1 && id <= PLAYER_CHAR_COUNT)
            return id;
    }
    for (unsigned i = 0; i < game_state.party_count &&
                         i < TOTAL_PARTY_COUNT; ++i) {
        uint8_t id = game_state.party_members[i];
        if (id >= 1 && id <= PLAYER_CHAR_COUNT)
            return id;
    }
    return 1;
}


static uint32_t snes_color(uint16_t c) {
    uint32_t r = (uint32_t)(c & 31u) * 255u / 31u;
    uint32_t g = (uint32_t)((c >> 5) & 31u) * 255u / 31u;
    uint32_t b = (uint32_t)((c >> 10) & 31u) * 255u / 31u;
    return (r << 16) | (g << 8) | b;
}

static void snes_tile(int x, int y, unsigned tile, bool flip_h, bool flip_v) {
    uint32_t base = (uint32_t)VRAM_TEXT_LAYER_TILES * 2u + tile * 16u;
    if (base + 16u > VRAM_SIZE) return;
    for (int py = 0; py < 8; ++py) {
        int sy = flip_v ? 7 - py : py;
        uint8_t p0 = ppu.vram[base + (unsigned)sy];
        uint8_t p1 = ppu.vram[base + 8u + (unsigned)sy];
        for (int px = 0; px < 8; ++px) {
            int sx = flip_h ? 7 - px : px;
            unsigned color = ((p0 >> (7 - sx)) & 1u) |
                             (((p1 >> (7 - sx)) & 1u) << 1);
            pixel(x + px, y + py, snes_color(ppu.cgram[28u + color]));
        }
    }
}

/* The four frame pieces are the real TEXT_WINDOW_GFX tiles used by
 * EarthBound's RENDER_WINDOW_FRAME routine (0x10 corner, 0x11 edge,
 * 0x12 side). This keeps the companion panels in the game's own UI style. */
static void earthbound_window(int x, int y, int w, int h) {
    uint32_t base = (uint32_t)VRAM_TEXT_LAYER_TILES * 2u;
    bool loaded = false;
    for (unsigned i = 0; i < 16u * 16u; ++i) {
        if (ppu.vram[base + 0x10u * 16u + i]) {
            loaded = true;
            break;
        }
    }
    /* Do not substitute generic UI if the authentic border tiles are absent. */
    if (!loaded) return;

    rect(x + 8, y + 8, w - 16, h - 16, snes_color(ppu.cgram[28]));
    snes_tile(x, y, 0x10, false, false);
    snes_tile(x + w - 8, y, 0x10, true, false);
    snes_tile(x, y + h - 8, 0x10, false, true);
    snes_tile(x + w - 8, y + h - 8, 0x10, true, true);
    for (int xx = x + 8; xx < x + w - 8; xx += 8) {
        snes_tile(xx, y, 0x11, false, false);
        snes_tile(xx, y + h - 8, 0x11, false, true);
    }
    for (int yy = y + 8; yy < y + h - 8; yy += 8) {
        snes_tile(x, yy, 0x12, false, false);
        snes_tile(x + w - 8, yy, 0x12, true, false);
    }
}

static void draw_tabs(void) {
    const int tab_w = (BOTTOM_W - 16) / PAGE_COUNT;
    for (int i = 0; i < PAGE_COUNT; ++i) {
        int x = 8 + i * tab_w;
        earthbound_window(x, 6, tab_w - 2, 26);
        ascii_string(x + 5, 15, page_titles[i], FONT_ID_TINY,
                     (i == active_page) ? 0xFFFFFFu : 0xC8C8D8u);
    }
}

static void draw_character_tabs(void) {
    unsigned count = game_state.player_controlled_party_count;
    if (count > TOTAL_PARTY_COUNT) count = TOTAL_PARTY_COUNT;
    if (!count) return;
    const int tab_w = (BOTTOM_W - 24) / (int)count;
    int shown = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint8_t id = game_state.player_controlled_party_members[i];
        if (id < 1 || id > PLAYER_CHAR_COUNT) continue;
        int x = 12 + shown * tab_w;
        earthbound_window(x, 35, tab_w - 3, 22);
        eb_string(x + 6, 42, party_characters[id - 1].name, 5,
                  FONT_ID_TINY, id == selected_character ? 0xFFF0A0u : 0xFFFFFFu);
        shown++;
    }
}

static void draw_status(void) {
    ascii_string(13, 62, "PARTY STATUS", FONT_ID_TINY, 0xFFF0A0u);
    int row = 0;
    for (unsigned i = 0; i < game_state.party_count &&
                         i < TOTAL_PARTY_COUNT && row < 4; ++i) {
        uint8_t id = game_state.party_members[i];
        if (id < 1 || id > PLAYER_CHAR_COUNT) continue;
        CharStruct *ch = &party_characters[id - 1];
        int y = 78 + row * 35;
        eb_string(14, y, ch->name, 5, FONT_ID_NORMAL, 0xFFFFFFu);
        number_at(92, y + 2, "LV", ch->level);
        number_at(142, y + 2, "HP", ch->current_hp);
        number_at(213, y + 2, "PP", ch->current_pp);
        number_at(142, y + 15, "/", ch->max_hp);
        number_at(213, y + 15, "/", ch->max_pp);
        row++;
    }
    if (!row)
        ascii_string(14, 82, "WAITING FOR PARTY", FONT_ID_TINY, 0xC8C8D8u);
}

static void draw_items(void) {
    uint8_t id = selected_character;
    if (id < 1 || id > PLAYER_CHAR_COUNT) id = first_party_character();
    ascii_string(13, 62, "INVENTORY", FONT_ID_TINY, 0xFFF0A0u);
    eb_string(112, 62, party_characters[id - 1].name, 5,
              FONT_ID_TINY, 0xFFFFFFu);

    if (!ensure_item_config()) {
        ascii_string(14, 84, "ITEM DATA UNAVAILABLE", FONT_ID_TINY, 0xFFAAAAu);
        return;
    }

    int row = 0;
    for (unsigned slot = 1 + inventory_page * 7; slot <= ITEM_INVENTORY_SIZE && row < 7; ++slot) {
        uint16_t item_id = get_character_item(id, (uint16_t)slot);
        const ItemConfig *item;
        if (!item_id) continue;
        item = get_item_entry(item_id);
        if (!item) continue;
        ascii_string(14, 82 + row * 18, row == selected_item_row ? ">" : " ", FONT_ID_TINY, 0xFFF0A0u);
        eb_string(28, 80 + row * 18, item->name, ITEM_NAME_LEN,
                  FONT_ID_TINY, 0xFFFFFFu);
        row++;
    }
    if (!row)
        ascii_string(14, 84, "NO ITEMS", FONT_ID_TINY, 0xC8C8D8u);
    ascii_string(18, 211, inventory_page ? "< PREVIOUS" : " ", FONT_ID_TINY, 0xFFF0A0u);
    ascii_string(218, 211, inventory_page ? " " : "NEXT >", FONT_ID_TINY, 0xFFF0A0u);
}

static void draw_psi(void) {
    static const uint8_t categories[] = {
        PSI_CAT_OFFENSE, PSI_CAT_RECOVER, PSI_CAT_ASSIST, PSI_CAT_OTHER
    };
    static const char *const labels[] = {
        "OFFENSE", "RECOVERY", "ASSIST", "OTHER"
    };
    uint8_t id = selected_character;
    if (id < 1 || id > PLAYER_CHAR_COUNT) id = first_party_character();

    ascii_string(13, 62, "PSI COMPANION", FONT_ID_TINY, 0xFFF0A0u);
    eb_string(150, 62, party_characters[id - 1].name, 5,
              FONT_ID_TINY, 0xFFFFFFu);
    for (int i = 0; i < 4; ++i) {
        bool available = check_character_has_psi_ability(
            id, PSI_USE_BATTLE, categories[i]) != 0;
        ascii_string(20, 82 + i * 24, labels[i], FONT_ID_TINY, 0xFFFFFFu);
        ascii_string(230, 82 + i * 24, available ? "AVAILABLE" : "---",
                     FONT_ID_TINY, available ? 0x9CFFA0u : 0x888899u);
    }
    ascii_string(14, 190, "OPEN PSI IN GAME TO CAST", FONT_ID_TINY, 0xC8C8D8u);
}

static void draw_battle(void) {
    static const char *const commands[] = {
        "FIGHT", "PSI", "GOODS", "DEFEND", "AUTO FIGHT", "RUN"
    };
    ascii_string(13, 62, "BATTLE COMMANDS", FONT_ID_TINY, 0xFFF0A0u);
    for (int i = 0; i < 6; ++i) {
        int x = 14 + (i % 2) * 146;
        int y = 82 + (i / 2) * 31;
        earthbound_window(x, y, 140, 27);
        ascii_string(x + 10, y + 9, commands[i], FONT_ID_TINY, 0xFFFFFFu);
    }
}

static void draw_map(void) {
    ascii_string(13, 62, "WORLD POSITION", FONT_ID_TINY, 0xFFF0A0u);
    number_at(18, 92, "X", game_state.leader_x_coord);
    number_at(160, 92, "Y", game_state.leader_y_coord);
    ascii_string(18, 128, "PARTY", FONT_ID_TINY, 0xFFF0A0u);
    for (unsigned i = 0; i < game_state.party_count &&
                         i < TOTAL_PARTY_COUNT && i < 4; ++i) {
        uint8_t id = game_state.party_members[i];
        if (id >= 1 && id <= PLAYER_CHAR_COUNT)
            eb_string(18 + (int)i * 70, 149,
                      party_characters[id - 1].name, 5,
                      FONT_ID_TINY, 0xFFFFFFu);
    }
    ascii_string(18, 190, "WORLD MAP COMPANION", FONT_ID_TINY, 0xC8C8D8u);
}

void aurora_bottom_init(void) {
    bottom_fb = gfx_framebuffer(SCREEN_BOTTOM);
    active_page = PAGE_STATUS;
    selected_character = first_party_character();
    inventory_page = 0;
    selected_item_row = 0;
    bottom_dirty = true;
    render_divider = 0;
}

void aurora_bottom_render(void) {
    if (!bottom_fb)
        bottom_fb = gfx_framebuffer(SCREEN_BOTTOM);
    if (!bottom_fb)
        return;
    if (!bottom_dirty && ++render_divider < 24)
        return;
    render_divider = 0;
    bottom_dirty = false;

    rect(0, 0, BOTTOM_W, BOTTOM_H, snes_color(ppu.cgram[28]));
    earthbound_window(5, 3, BOTTOM_W - 10, 234);
    draw_tabs();
    draw_character_tabs();

    switch (active_page) {
    case PAGE_ITEMS:  draw_items(); break;
    case PAGE_PSI:    draw_psi(); break;
    case PAGE_BATTLE: draw_battle(); break;
    case PAGE_MAP:    draw_map(); break;
    default:          draw_status(); break;
    }

    gfx_mark(SCREEN_BOTTOM);
}

uint16_t aurora_bottom_touch(void) {
    int x, y;
    if (!hid_touch_down())
        return 0;
    x = hid_touch_x();
    y = hid_touch_y();
    if (y >= 6 && y <= 32 && x >= 8 && x < BOTTOM_W - 8) {
        /* The touch panel is a companion display: taps never inject game keys. */
        active_page = (uint8_t)((x - 8) / ((BOTTOM_W - 16) / PAGE_COUNT));
        if (active_page >= PAGE_COUNT) active_page = PAGE_COUNT - 1;
        bottom_dirty = true;
        return 0;
    }

    if (y >= 35 && y <= 58) {
        unsigned count = game_state.player_controlled_party_count;
        if (count > TOTAL_PARTY_COUNT) count = TOTAL_PARTY_COUNT;
        if (count) {
            unsigned tab_w = (BOTTOM_W - 24) / count;
            unsigned index = (unsigned)(x > 12 ? x - 12 : 0) / tab_w;
            if (index < count) {
                uint8_t id = game_state.player_controlled_party_members[index];
                if (id >= 1 && id <= PLAYER_CHAR_COUNT) {
                    selected_character = id;
                    inventory_page = 0;
                    selected_item_row = 0;
                    bottom_dirty = true;
                }
            }
        }
        return 0;
    }

    if (active_page == PAGE_ITEMS && y >= 194 && y <= 232) {
        inventory_page = (x < BOTTOM_W / 2) ? 0 : 1;
        selected_item_row = 0;
        bottom_dirty = true;
    } else if (active_page == PAGE_ITEMS && y >= 80 && y < 194) {
        selected_item_row = (uint8_t)((y - 80) / 18);
        if (selected_item_row > 6) selected_item_row = 6;
        bottom_dirty = true;
    }
    return 0;
}
