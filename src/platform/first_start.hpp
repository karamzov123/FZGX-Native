// Finds the game's files, and makes them from a disc image when there are none yet.
#pragma once
#include <string>
std::string data_folder();                      // settings, prepared files and, but for Android, saves; ends with a /
void find_game_files(int argc, char** argv);    // sets FZGX_DISC, or ends the program; a disc of another region goes on in that one's program
void find_mods();                               // after it: sets FZGX_CHANGED_FILES, and FZGX_SAVES when records would not compare
