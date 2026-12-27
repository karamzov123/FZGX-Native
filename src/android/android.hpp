#pragma once
#include <string>
namespace android {
std::string folder();           // for the game's files, saves and settings; ends with /
void write_log();               // what a terminal shows on a PC goes to log.txt in that folder
std::string resources();        // the folder of initial_pipeline_cache.db, which has to be a file
void restart(bool online, const char* note);            // note: what the online page says then
} // namespace android
