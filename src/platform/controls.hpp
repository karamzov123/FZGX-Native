// The page of the menu where the player chooses the buttons.
#pragma once
#include <string>

namespace controls {
struct Row { std::string title, text; };
int count();
Row row(int i);
void change(int i, int by);             // left and right
void press(int i);                      // A, or a click
bool busy();                            // waiting for the new button, or it may still be held
bool waiting();
void update();                          // each frame: gives up waiting after a while
void leave();
} // namespace controls
