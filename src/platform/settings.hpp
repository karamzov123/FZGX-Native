// What the player can choose, and the menu for it (F1, or Z and Start together).
#pragma once
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <dolphin/pad.h>

namespace settings {
void load(AuroraConfig& config);        // before aurora_initialize
void apply();                           // after it
void draw();                            // the menu, into the frame that is about to be shown
void event(const SDL_Event& event);
void follow_window();
void pads(PADStatus* four);             // the menu takes the controllers while it is open
int frame_rate();                       // pictures a second: 0 is the display's own rate
bool mods();                            // use them; counts at the start only
} // namespace settings
