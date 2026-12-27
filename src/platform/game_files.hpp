// From the player's disc image to the folder that the game reads. The game and the maker share it.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

struct Region { const char *code, *name, *folder, *program; };
inline constexpr Region kRegions[] = {          // in the order of the setting
    {"GFZE01", "USA", "disc", "fzgx"}, {"GFZP01", "European", "disc-europe", "fzgx-europe"}, {"GFZJ01", "Japanese", "disc-japan", "fzgx-japan"}};
const Region* region_of(const std::string& code);
const Region* region_of_disc(const std::string& image);         // ends the program when it is no disc of this game

bool is_game(const std::filesystem::path& folder);              // it has the game's files
bool is_current(const std::filesystem::path& folder);           // and they need not be prepared again
void prepare_disc(const std::string& image, const std::filesystem::path& folder);       // writes the folder, or ends the program

[[noreturn]] void give_up(const std::string& text);
extern void (*on_failure)(const std::string& text);      // instead of a message and the end; it throws
extern void (*on_progress)(const char* what, int percent);      // who wants to show it
std::filesystem::path here();                   // of this program, with Python and the tools
std::string python();
std::filesystem::path tool();
int run(std::vector<const char*> command);      // and its result
extern const char* const kMore;                 // where to read what went wrong
