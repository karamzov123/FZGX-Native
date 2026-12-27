/* camera.c: online, each PC shows its own player's view on the whole screen (views.c). */
#pragma once
#include "types.h"
#include "dolphin/gx/GXFunc.h"
#include "dol/gxutil.h"
void port_view_viewport(f32 x, f32 y, f32 width, f32 height, f32 near_z, f32 far_z);
void port_view_scissor(u32 x, u32 y, u32 width, u32 height);
u8 port_car_volume(u32 car, s8 *pan, s8 *span, u8 *effects);
#define sound_calc_car_volume_and_pan port_car_volume
#define GXSetViewport port_view_viewport
#define gx_cache_set_scissor port_view_scissor
