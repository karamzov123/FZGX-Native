/* prog.c and prog_b.c, which hold the game's own versions; sprite.c and font.c, which ask for the mode by number. */
#pragma once
#ifdef SCREEN_OWN_VERSIONS
#undef screen_is_wide
#undef get_aspect_ratio
#else
#include "rel/main_rel/screen.h"
#define screen_get_mode() (port_screen_is_wide() ? SCREEN_WIDE : SCREEN_NORMAL)
struct FontDrawPacket;
void port_place_sprite(struct FontDrawPacket *packet, f32 width);   /* hud.c */
#undef SPRITE_PLACE
#define SPRITE_PLACE(packet, width) port_place_sprite((struct FontDrawPacket *)(packet), width);
#endif
