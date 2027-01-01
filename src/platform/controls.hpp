// The page of the menu where the player chooses the buttons.
#pragma once
#include <string>
#include <dolphin/pad.h>

namespace controls {
struct Row {                            // of any page of the menu
  std::string title, text, help;
  bool choice = false;                  // left and right change it
  bool locked = false;                  // but not now
  const char* heading = nullptr;        // above the row
  float bar = -1;                       // 0 to 1: a bar before the text
};
int count();
Row row(int i);
bool change(int i, int by);             // left and right; false: nothing to change
void press(int i);                      // A, or a click
std::string key_for(u16 button);        // PAD_BUTTON_A, B, PAD_TRIGGER_L or R on the keyboard; empty: a controller is used
bool busy();                            // waiting for the new button, or it may still be held
bool waiting();
void update();                          // each frame: gives up waiting after a while
void leave();
} // namespace controls
