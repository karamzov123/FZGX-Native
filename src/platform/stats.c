/* The hidden stats of the machine under each player's cursor, on the screen to choose one. X shows and hides the player's own panel.
 * The panels stand in the corners beside the machines. Where a garage takes that place, they cover the player's pilot instead. */
#include <stdio.h>
#include "font.h"
#include "game/car_map.h"
#include "game/image_id.h"
#include "game/mode.h"
#include "game/pad_state.h"
#include "game/race_select.h"
#include "game/sound_id.h"
#include "game/sprite_flags.h"
#include "machines.h"
#include "rel/main_rel/globals.h"
#include "rel/main_rel/sel_static_disp_api.h"
#include "rel/main_rel/sound_se.h"
#include "rel/main_rel/font_api.h"
#include "rel/main_rel/sprite_api.h"
#include "rel/sel/sel_api.h"

f32 port_get_aspect_ratio(void);        /* settings.cpp */
s8 port_screen_is_wide(void);
extern u8 sel_garage_loaded_flags[0x10];
static u8 shown[4], due;

static int plays(int player) {
    return race_select.flags & SELECT_ONE_VIEW ? player == race_select.port : race_select.players[player].car >= 0;
}
void port_stats_frame(void) {           /* once for each step of the game */
    int i;
    if (!port_machine_choosing() || race_select.flags & SELECT_AX) return;
    for (i = 0; i < 4; i++) {
        if (!plays(i) || !PAD_BIT(pad_buttons[i].pressed.buttons, PAD_X)) continue;
        shown[i] ^= 1;
        sound_se_play(shown[i] ? SE_WINDOW_OPEN : SE_MENU_CANCEL);
    }
}

static void box(f32 x, f32 y, f32 z, f32 width, f32 height, GXColor color, f32 alpha) {
    FontDrawPacket packet = sprite_default_packet;
    packet.image = BMP_WHITE_MASK8X8;
    packet.x = x, packet.y = y, packet.z = z;
    packet.scale_x *= width / 8.0f, packet.scale_y *= height / 8.0f;
    packet.color = color, packet.alpha = alpha;
    SprToBuf(&packet);
}
#ifdef __ANDROID__
#define HINT "Stats: X, Z+Start"
#else
#define HINT "Stats: X, F1"
#endif
static void text(f32 x, f32 y, f32 size, f32 width, int align, GXColor color, const char *words) {
    font_reset();
    font_enable_flags(FONT_PROPORTIONAL);
    font_set_align(align | TEXT_MIDDLE);
    font_set_scale(size / 24.0f, size / 24.0f);
    font_set_space_scale(0.5f);
    font_set_pos(x, y);
    font_set_z(0.2f);
    font_set_color(color);
    font_printf_fit_width(width, "%s", words);
}

static const GXColor white = {255, 255, 255, 255}, yellow = {0xF0, 0xF2, 0, 255};
static void plate(f32 x, f32 y, f32 width, f32 height) {
    static const GXColor back = {0, 8, 32, 255}, line = {150, 160, 175, 255};
    box(x - 1.0f, y - 1.0f, 0.5f, width + 2.0f, height + 2.0f, line, 0.9f);
    box(x, y, 0.45f, width, height, back, 0.9f);
}

/* value: its place in PortMachine.values */
static const struct { const char *name, *format; int value; } rows[] = {
    {"Weight", "%.0f", 0}, {"Top speed", "%.3f", 3}, {"Accel", "%.2f", 2}, {"Boost", "%.1f", 4}, {"Boost time", "%.2f", 5},
    {"Steering", "%.0f", 6}, {"Grip", "%.3f", 7}, {"Slide limit", "%.2f", 12},
};
enum { ROWS = sizeof rows / sizeof rows[0] };
#define TITLE 15.0f
#define STEP 10.5f
#define HEIGHT (TITLE + ROWS * STEP + 3.0f)

/* Full: more than all others. As on the menu's page (machines.cpp). */
static f32 share(int value, f32 mine) {
    f32 below = 0.0f;
    PortMachine other;
    int i;
    for (i = 0; i < 41; i++) {
        if (!port_machine(i, &other)) return 0.0f;
        below += other.values[value] < mine ? 1.0f : other.values[value] == mine ? 0.5f : 0.0f;
    }
    return below / 41.0f;
}
static void panel(int player, int order, f32 x, f32 y, f32 width) {
    static const GXColor dark = {40, 60, 100, 255}, bar = {70, 190, 255, 255};
    const int solo = (race_select.flags & SELECT_ONE_VIEW) != 0, wide = width >= 105.0f;
    const f32 bar_x = x + (wide ? 50.0f : 36.0f), bar_width = x + width - (wide ? 30.0f : 3.0f) - bar_x;
    s16 col, row;
    PortMachine machine;
    char number[16];
    int i;
    if (!port_machine_under_cursor(player, &machine)) return;
    sel_find_car_cell(&col, &row, race_select.players[player].car, 0);
    plate(x, y, width, HEIGHT);
    if (!solo) {                                        /* the same mark as on the player's window */
        FontDrawPacket packet = sprite_default_packet;
        sprite_set_cell_grid(0, 0, 24, 20, 2, 2);
        packet.image = BMP_SEL4P_PLAYER;
        packet.x = x + 10.0f, packet.y = y + 8.0f, packet.z = 0.3f;
        packet.scale_x *= 0.7f, packet.scale_y *= 0.7f;
        packet.flags = SPRITE_CENTER;
        sprite_set_cell(&packet, packet.image, order % 2, order / 2);
        SprToBuf(&packet);
    }
    const int secret = (sel_car_map[row][col].flags & CELL_UNAVAILABLE) != 0;
    const f32 left = x + (solo ? 3.0f : 20.0f);
    text(left, y + 8.0f, 11.0f, x + width - 3.0f - left, TEXT_LEFT, yellow, secret ? "????" : machine.name);
    for (i = 0; i < ROWS; i++) {
        const f32 at = y + TITLE + (i + 0.5f) * STEP, value = machine.values[rows[i].value];
        text(x + 3.0f, at, 9.0f, bar_x - x - 5.0f, TEXT_LEFT, white, rows[i].name);
        box(bar_x, at - 2.0f, 0.4f, bar_width, 4.0f, dark, 1.0f);
        if (secret) continue;
        box(bar_x, at - 2.0f, 0.35f, bar_width * share(rows[i].value, value), 4.0f, bar, 1.0f);
        if (!wide) continue;
        snprintf(number, sizeof number, rows[i].format, value);
        text(x + width - 3.0f, at, 9.0f, 26.0f, TEXT_RIGHT, white, number);
    }
}

void port_disp_message_bar(const void *message) {       /* selb_prefix.h */
    sels_disp_message_bar(message);
    due = port_machine_choosing() && !(race_select.flags & SELECT_AX);
}
/* After the game's own sprites were drawn, and before the fade (views.c). Each character is a sprite, and sprite.c has room to sort only
 * 420 at a time (SceneWork.sorted_packets): so each panel is drawn for itself. */
void port_stats_draw(void) {
    const f32 half = port_screen_is_wide() ? 240.0f * get_aspect_ratio() : 320.0f;      /* of the screen, as the game counts */
    const f32 edge = 320.0f - (half > 426.0f ? 426.0f : half) + 2.0f;
    int i;
    if (!due) return;
    due = 0;
    plate(282.0f, 462.0f, 76.0f, 14.0f);
    text(320.0f, 469.5f, 11.0f, 72.0f, TEXT_CENTER, yellow, HINT);
    sprite_draw_buffer();
    for (i = 0; i < 4; i++) {
        const int order = sels_get_player_order(i), right = order & 1;
        const int solo = (race_select.flags & SELECT_ONE_VIEW) != 0;
        f32 inner = (right ? sel_garage_loaded_flags[0] : sel_is_slot_a_garage_loaded) ? 12.0f : 62.0f, width = inner - edge;
        if (!shown[i] || !plays(i) || race_select.players[i].car < 0) continue;
        if (width < 56.0f) {
            if (solo) panel(i, 0, 506.0f, 320.0f, 130.0f);
            else panel(i, order, 20.0f + 150.0f * order, 340.0f, 146.0f);
        } else {
            if (width > 150.0f) width = 150.0f;
            panel(i, order, right ? 640.0f - edge - width : edge, 66.0f + (order / 2) * (HEIGHT + 6.0f), width);
        }
        sprite_draw_buffer();
    }
}
