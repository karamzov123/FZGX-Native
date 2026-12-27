// The menu over the game (F1, or Z and Start together): pages of settings, the buttons, and the way to online play.
#pragma once
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <dolphin/pad.h>

namespace menu {
void load_font(const AuroraWindowSize* size);   // Aurora calls it when ImGui starts
void text_size(float pixels);                   // of what ImGui writes from now on
void show_hint();                               // for the first seconds: how to open the menu
bool is_open();
void toggle();
void event(const SDL_Event& event);
void pads(PADStatus* four);                     // the menu takes the controllers while it is open

struct Repeat {                                 // turns what is held into presses; a held direction counts again and again
  u16 last = 0;
  unsigned long long again = 0;
  u16 presses(u16 held);
};
u16 held_buttons(const PADStatus* four);        // of all controllers; the sticks count as directions
void draw();                                    // into the frame that is about to be shown
} // namespace menu
