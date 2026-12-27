/* _prolog.c only: game.c has its own version. */
#pragma weak main_load_car_data
/* views.c */
#include "rel/main_rel/sprite_api.h"
void port_draw_sprites(void);
#define sprite_draw_buffer port_draw_sprites
