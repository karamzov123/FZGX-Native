// The page of the menu about the machines: the values that the game keeps to itself, each as a bar among all 41.
#pragma once
#include "controls.hpp"

namespace machines {
bool choosing();                // the screen to choose a machine is shown
void look();                    // at the player's machine: the one under the cursor, or in the race
int count();
controls::Row row(int i);
bool change(int i, int by);     // another machine, in any row: so one value can be compared through all of them
} // namespace machines
