#pragma once
#include <string>
namespace android {
std::string folder();           // for the game's files and settings; ends with /
std::string media_folder();     // for the saves: other apps can reach it, and it needs no permission. Empty when there is none
void write_log();               // what a terminal shows on a PC goes to log.txt in that folder
std::string resources();        // the folder with what came with the app (GameActivity.unpack)
void show_work(const char* text);       // over everything, while nothing is drawn; NULL ends it
int open_document(const char* uri);     // of a file that the player chose: its number, or -1. Other programs that this one starts have it too
void use_library(const char* program);   // from the next start on: the game of another region, "fzgx-europe"
void restart(bool online, const char* note);            // note: what the online page says then
} // namespace android
