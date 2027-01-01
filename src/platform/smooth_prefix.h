/* Forced into the files that compute vertices themselves (sparks, lines, scenery sprites, the 2D parts): smooth.cpp hears of each one.
 * SMOOTH_KEY says what is drawn, where a file knows it: things with other keys are never taken for the same. */
#pragma once
#include "types.h"
#include "dolphin/gx.h"
#include "dolphin/GXVert.h"
#include "dolphin/gx/GXFunc.h"      /* the declarations have to come before the macros */
#if defined SMOOTH_EFFECTS || defined SMOOTH_COLLECTED
#include "game/main_rel/sprites.h"
#endif
void port_smooth_begin(u32 primitive, u32 count, u32 kind, u32 key);
void port_smooth_vertex(f32 x, f32 y, f32 z);
void port_smooth_quad(s32 index);
void port_smooth_sprite(s32 index);
s32 port_smooth_quad_added(s32 added);
s32 port_smooth_sprite_added(s32 added);
#if defined SMOOTH_SCREEN      /* in pixels; it names the packet that is drawn */
#define GXBegin(primitive, format, count) ((GXBegin)(primitive, format, count), \
    port_smooth_begin(primitive, count, 1, SMOOTH_SCREEN->image * 31 + (u32)(s32)(SMOOTH_SCREEN->u0 * 4096.0f) * 8191 + (u32)(s32)(SMOOTH_SCREEN->v0 * 4096.0f)))
#elif defined SMOOTH_WORLD
#define GXBegin(primitive, format, count) ((GXBegin)(primitive, format, count), port_smooth_begin(primitive, count, 0, __LINE__))
#endif
#if defined SMOOTH_SCREEN || defined SMOOTH_WORLD
#define GXPosition3f32(x, y, z) port_smooth_vertex(x, y, z)
#endif
#ifdef SMOOTH_EFFECTS          /* effect.c collects them, ptclput.c draws them later */
#define ptclput_add_quad(quad, model) port_smooth_quad_added((ptclput_add_quad)(quad, model))
#define ptclput_add_sprite(sprite) port_smooth_sprite_added((ptclput_add_sprite)(sprite))
#endif
#ifdef SMOOTH_COLLECTED
#define bg_draw_quad_nostate(quad) (port_smooth_quad(i), (bg_draw_quad_nostate)(quad), port_smooth_quad(-1))
#define bg_draw_sprite_nostate(sprite) (port_smooth_sprite(i), (bg_draw_sprite_nostate)(sprite), port_smooth_sprite(-1))
#endif
