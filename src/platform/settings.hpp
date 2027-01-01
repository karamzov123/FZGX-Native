// What the player can choose; menu.cpp shows it.
#pragma once
#include "controls.hpp"
#include <aurora/aurora.h>
#include <aurora/event.h>

namespace settings {
enum Id {
  FULLSCREEN, SHAPE, SCALE, RATE, VSYNC, EDGES, ANISOTROPY, FILTER,
  VOLUME, MUSIC_VOLUME, SFX_VOLUME, LOW_LATENCY, SHOW_FPS, TEXTURES, MODS, UNLOCK, CPU_PILOT, TOUCH, REGION, COUNT
};
enum { TOUCH_AUTOMATIC, TOUCH_ON, TOUCH_OFF };
void read();                            // the file; before anything else here
void load(AuroraConfig& config);        // before aurora_initialize
int region();                           // of the game: 0 USA, 1 Europe, 2 Japan; -1: never chosen
void set_region(int which);             // and remember it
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
