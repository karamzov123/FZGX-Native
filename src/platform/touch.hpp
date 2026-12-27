// The controller's buttons on the screen, for devices that have none.
#pragma once
#include <SDL3/SDL.h>
#include <dolphin/pad.h>

namespace touch {
void event(const SDL_Event& event);
void click(const SDL_Event& event);     // for the pages: the first finger is the mouse
void add(PADStatus& pad);               // what is touched counts as pressed on this controller
void hide();                            // a real controller is used
void draw();
bool shown();
} // namespace touch
