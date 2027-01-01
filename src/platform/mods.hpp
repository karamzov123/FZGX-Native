// The page of the menu for the folders in "mods": what each one changes, and whether it is used. Counts from the next start on.
#pragma once
#include "controls.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace mods {
std::filesystem::path folder();
std::filesystem::path list_of_off();    // a file: the names of the mods that are off, one on each line
std::vector<std::string> names(bool used_only);         // as the game uses them: of two that change one file, the later name counts
void started();                         // the game runs with what is chosen now; find_mods made `about` say what each one changes
void look();                            // again, at what is in the folder
int count();
controls::Row row(int i);
bool change(int i, int by);
void press(int i);
} // namespace mods
