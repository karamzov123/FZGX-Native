/* The 2D parts that the game's own wide mode stretches: the course map, windows and their text, CHECK, FINAL LAP, the big numbers of the
 * result. The rest of the display has a "wide anchor", a place on the screen towards which it gets narrower to keep its shape
 * (sprite.c); here these get one too. */
#include "font.h"
#include "game/image_id.h"
#include "game/sprite_flags.h"
#include "rel/main_rel/camera_view.h"

int port_view_is_enlarged(void);        /* views.c */
void port_place_sprite(FontDrawPacket *packet, f32 width) {
    const u32 image = packet->flags & SPRITE_FONT_GLYPH ? 0 : packet->image;
    const u32 views = port_view_is_enlarged() ? 1 : camera_get_view_count();
    if (packet->flags & (SPRITE_WIDE_ANCHOR | SPRITE_PERSPECTIVE)) return;
    /* what covers the screen, and the small images that are blown up to do so */
    if (width >= 600.0f || (width < 64.0f && width * packet->scale_x >= 600.0f)) return;
    packet->flags |= SPRITE_WIDE_ANCHOR;
    if (image == BMP_RAC_CHECK || image == BMP_RES_CHECK) packet->wide_anchor_x = packet->x;      /* below the car it warns of */
    else if (views > 1 && image >> 8 == IMAGE_GROUP_RAC && (packet->x < 304.0f || packet->x > 336.0f)) packet->wide_anchor_x = packet->x < 320.0f ? 160.0f : 480.0f;
    else if (views < 2 && (image == BMP_RAC_POS_4P || (packet->flags & SPRITE_PIXELS && packet->x > 427.0f))) packet->wide_anchor_x = 544.0f;     /* the map */
    else packet->wide_anchor_x = 320.0f;      /* also the bar between two players' views */
}
