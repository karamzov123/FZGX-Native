// What the player can choose; menu.cpp shows it.
#pragma once
#include "controls.hpp"
#include <aurora/aurora.h>
#include <aurora/event.h>

namespace settings {
enum Id { FULLSCREEN, SHAPE, SCALE, RATE, VSYNC, EDGES, ANISOTROPY, FILTER, VOLUME, SHOW_FPS, TEXTURES, MODS, UNLOCK, TOUCH, COUNT };
enum { TOUCH_AUTOMATIC, TOUCH_ON, TOUCH_OFF };
void load(AuroraConfig& config);        // before aurora_initialize
void apply();                           // after it
void save();
controls::Row row(Id which);            // for the menu
bool step(Id which, int by);            // the next choice, or the one before; false: it stays
void event(const SDL_Event& event);
void follow_window();
int frame_rate();                       // pictures a second: 0 is the display's own rate
bool show_fps();
int touch_buttons();                    // on the screen: one of TOUCH_...
bool mods();                            // use them; counts at the start only
} // namespace settings
