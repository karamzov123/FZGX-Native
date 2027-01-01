/* Online, every PC runs the split screen of all players, for the game must be the same everywhere, but shows only its own player's
 * part, on the whole screen. The game places what belongs to a part inside a quarter of the screen: here that quarter is enlarged. */
#include "font.h"
#include "dol/gxutil.h"
#include "dolphin/gx/GXFunc.h"
#include "game/game_camera.h"
#include "game/game_main.h"
#include "game/image_id.h"
#include "game/sprite_flags.h"
#include "port.h"
#include "rel/main_rel/camera.h"
#include "rel/main_rel/camera_view.h"
#include "rel/main_rel/font.h"
#include "rel/main_rel/globals.h"
#include "rel/main_rel/car_api.h"
#include "rel/main_rel/screen.h"
#include "rel/main_rel/sound_api.h"
#include "rel/main_rel/sprite_api.h"

void car_get_pos(s32 index, Vec3 *pos);
f32 port_get_aspect_ratio(void);        /* settings.cpp */
void port_stats_draw(void);              /* stats.c */
static int in_view = -1;        /* the view that is being drawn */
static u16 first, done;         /* its first sprite, and the first one after all views */
static f32 viewport[6];         /* as the game set it */

static int enlarged(void) { return port_online() && camera_manager && camera_manager->mode == VIEWS_FOUR; }

/* Once a frame, before anything is drawn: a quarter for each player, also for two and three. Quarters have the screen's shape. */
void port_view_layout(void) {
    CameraManager *const m = camera_manager;
    u32 i;
    done = 0;
    if (!port_online() || !m || m->mode < VIEWS_TWO_STACKED || m->mode > VIEWS_THREE) return;
    m->view_count = m->mode <= VIEWS_TWO_SIDE_BY_SIDE ? 2 : 3;
    m->mode = VIEWS_FOUR;
    for (i = 0; i < m->view_count; i++) game_camera_entries[i].asp = get_aspect_ratio();
}

/* Moves a part towards a point of the screen and makes it smaller by as much. */
static void shrink(FontDrawPacket *p, f32 scale, f32 x, f32 y) {
    p->x = x + (p->x - x) * scale;
    p->y = y + (p->y - y) * scale;
    p->scale_x *= scale;
    p->scale_y *= scale;
    if (p->flags & SPRITE_WIDE_ANCHOR) p->wide_anchor_x = x + (p->wide_anchor_x - x) * scale;
}

/* A quarter twice as large fills the screen, but its display is made for a small part of it: then it gets the size and the
 * margins that it has for one player. */
static int enlarge(FontDrawPacket *p) {
    const f32 left = in_view & 1 ? 320.0f : 0.0f, top = in_view & 2 ? 240.0f : 0.0f;
    const u32 image = p->flags & SPRITE_FONT_GLYPH ? 0 : p->image;
    if (image == BMP_RAC_PARTITION) return 0;
    p->x = (p->x - left) * 2.0f;
    p->y = (p->y - top) * 2.0f;
    p->scale_x *= 2.0f;
    p->scale_y *= 2.0f;
    if (p->flags & SPRITE_WIDE_ANCHOR) p->wide_anchor_x = (p->wide_anchor_x - left) * 2.0f;
    if (p->flags & SPRITE_WIDE_ANCHOR && image >> 8 == IMAGE_GROUP_RAC)      /* in a corner: energy, lap, place, speed */
        shrink(p, 0.6f, p->wide_anchor_x > 320.0f ? 570.0f : 73.0f, p->y < 240.0f ? 5.0f : 470.0f);
    else if (image == BMP_RAC_CHECK || image == BMP_REVERSE) shrink(p, 0.625f, p->x, p->y);
    else shrink(p, 0.625f, 320.0f, 150.0f);     /* messages: the game makes them 0.8 times as large in split screen */
    return 1;
}

/* camera.c sets the viewport when a view begins and puts it back when it ends. */
void port_view_viewport(f32 x, f32 y, f32 width, f32 height, f32 near_z, f32 far_z) {
    const f32 full_width = screen_get_fb_width(), full_height = screen_get_xfb_height();
    if (enlarged() && width < full_width) {
        in_view = camera_manager->current_view;
        first = sprite_buf_count;
        viewport[0] = x, viewport[1] = y, viewport[2] = width, viewport[3] = height, viewport[4] = near_z, viewport[5] = far_z;
        GXSetViewport(0.0f, 0.0f, full_width, full_height, near_z, far_z);
        return;
    }
    if (in_view >= 0) {
        u16 i;
        if (in_view != port_online_view()) sprite_buf_count = first;
        else for (i = first; i < sprite_buf_count; i++) if (!enlarge(&sprite_buf[i])) sprite_buf[i].alpha = 0.0f;
        in_view = -1;
        done = sprite_buf_count;
    }
    GXSetViewport(x, y, width, height, near_z, far_z);
}
void port_view_scissor(u32 x, u32 y, u32 width, u32 height) {
    if (in_view < 0) gx_cache_set_scissor(x, y, width, height);
    else if (in_view == port_online_view()) gx_cache_set_scissor(0, 0, screen_get_fb_width(), screen_get_xfb_height());
    else gx_cache_set_scissor(screen_get_fb_width(), screen_get_xfb_height(), 2, 2);    /* outside: nothing of it is seen */
}

/* sprite.c places things in the view that it believes to be drawing. */
void port_get_viewport(f32 *out) {
    int i;
    if (in_view < 0) GXGetViewportv(out);
    else for (i = 0; i < 6; i++) out[i] = viewport[i];
}

/* _prolog.c: these belong to a view but are drawn after all of them. */
void port_draw_sprites(void) {
    if (enlarged() && done) {
        u16 i;
        for (i = done; i < sprite_buf_count; i++) {
            FontDrawPacket *const p = &sprite_buf[i];
            if (p->flags & (SPRITE_FONT_GLYPH | SPRITE_PIXELS)) continue;
            if (p->image != BMP_REVERSE && (p->image < BMP_RAC_ENERGY_LIGHT0 || p->image > BMP_RAC_ENERGY_LIGHT6)) continue;
            in_view = (p->x >= 320.0f) | (p->y >= 240.0f) << 1;
            if (in_view == port_online_view()) enlarge(p);
            else p->alpha = 0.0f;
        }
        in_view = -1, done = 0;
    }
    sprite_draw_buffer();
    port_stats_draw();
}
/* camera.c: in split screen everybody's engine is as loud as in its own part. Here the others' get quieter with their distance. */
u8 port_car_volume(u32 car, s8 *pan, s8 *span, u8 *effects) {
    const int me = port_online_view();
    const u8 volume = sound_calc_car_volume_and_pan(car, pan, span, effects);
    f32 gain, x, y, z;
    const GameCamera *camera;
    Vec3 pos;
    if (!enlarged() || in_view < 0 || in_view == me) return volume;
    camera = &game_camera_entries[me];
    car_get_pos(car, &pos);
    x = pos.x - camera->pos.x, y = pos.y - camera->pos.y, z = pos.z - camera->pos.z;
    gain = (s32)car == camera->car_index ? 0.0f : 1.0f - (x * x + y * y + z * z) / 90000.0f;
    if (gain < 0.0f) gain = 0.0f;
    *effects = (u8)(*effects * gain);
    return (u8)(volume * gain);
}
int port_view_is_enlarged(void) { return enlarged(); }
