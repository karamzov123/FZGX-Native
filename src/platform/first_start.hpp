// Finds the game's files, and makes them from a disc image when there are none yet.
#pragma once
void find_game_files(int argc, char** argv);    // sets FZGX_DISC, or ends the program
void find_mods();                               // after it: sets FZGX_CHANGED_FILES, and FZGX_SAVES when records would not compare
