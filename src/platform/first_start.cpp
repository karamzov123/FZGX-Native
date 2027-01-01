// Finds the game's files before anything else starts, and prepares the mods. On Android, and in a build from the source, it also asks for
// the disc image; players on a PC get a whole game from the maker (src/maker/maker.cpp).
#include "first_start.hpp"
#include "game_files.hpp"
#include "mods.hpp"
#include "settings.hpp"
#ifdef __ANDROID__
#include "../android/android.hpp"
#include "../android/saves.hpp"
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
const Region& own() { return *region_of(FZGX_REGION); }          // this program's

void set_variable(const char* name, const std::string& text) {
#ifdef _WIN32
  _putenv_s(name, text.c_str());
#else
  setenv(name, text.c_str(), 1);
#endif
}

#ifdef __ANDROID__
constexpr const char* kTime = "about a minute";
#else
constexpr const char* kTime = "a few seconds";
#endif
bool s_own_saves;               // the player or a test says where they are

std::string ask(bool again, const Region* wanted) {
  if (std::getenv("FZGX_HEADLESS") || !SDL_InitSubSystem(SDL_INIT_VIDEO)) return {};
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "F-Zero GX",
      (std::string(again ? "This version of the port prepares the game's files better than before, so it has to do it again.\n" : "") + "Choose your disc image of " + (wanted ? std::string("the ") + wanted->name + " version" : "the game: USA, European or Japanese version") + " (.iso, .gcm or .rvz).\nIts files are prepared, which takes " + kTime + ".").c_str(), nullptr);
  static std::atomic<int> state;
  static std::string chosen;
  static const SDL_DialogFileFilter filter[] = {{"Disc images", "iso;gcm;rvz;wia;ciso;gcz"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog([](void*, const char* const* files, int) {
    if (files && *files) chosen = *files;
    state = 1;
  }, nullptr, nullptr, filter, 2, nullptr, false);
  while (!state) SDL_PumpEvents(), SDL_Delay(20);
#ifdef __ANDROID__
  if (!chosen.empty()) {
    const int fd = android::open_document(chosen.c_str());
    if (fd < 0) give_up("The chosen file could not be opened.");
    chosen = "fd:" + std::to_string(fd);
  }
#endif
  return chosen;
}

void warn(const std::string& text) {
  std::fprintf(stderr, "%s\n", text.c_str());
  if (!std::getenv("FZGX_HEADLESS")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "F-Zero GX", text.c_str(), nullptr);
}

#ifndef __ANDROID__
// With a file "portable.txt" beside the program, everything of the player's is in the folder "user" there: saves, settings, mods, textures.
bool is_portable() {
  std::error_code none;
  // Windows hides the ending of a name, so that a player who types it gets two.
  return fs::exists(here() / "portable.txt", none) || fs::exists(here() / "portable.txt.txt", none);
}
// The first time, what the player has elsewhere is copied. Textures can be gigabytes, and the rest is made again.
std::string own_folder() {
  const fs::path user = here() / "user", fresh = here() / "user.new";
  std::error_code wrong;
  if (!fs::exists(user, wrong)) {
    fs::remove_all(fresh, wrong);               // a copy that was stopped
    fs::create_directories(fresh, wrong);
    if (wrong) give_up("The game is portable (portable.txt), but its folder cannot be written to: " + here().string());
    char* data = SDL_GetPrefPath(nullptr, "fzgx");
    const fs::path before = data ? data : "";
    SDL_free(data);
    for (const char* name : {"card_a", "card_b", "mods", "mods-saves", "mods-off.txt", "settings.txt", "input.json", "last_host.txt"})
      if (!before.empty() && fs::exists(before / name, wrong)) {
        fs::copy(before / name, fresh / name, fs::copy_options::recursive, wrong);
        if (wrong) give_up("Your " + std::string(name) + " could not be copied to " + user.string() + ": " + wrong.message());
      }
    if (!before.empty() && fs::is_empty(before, wrong)) fs::remove(before, wrong);       // SDL made it just now
    fs::rename(fresh, user, wrong);
    if (wrong) give_up("The folder cannot be made: " + user.string());
    if (!before.empty() && fs::is_directory(before / "textures", wrong) && !fs::is_empty(before / "textures", wrong))
      warn("This game is portable now: your saves, settings and mods were copied to\n" + user.string() + "\n\nYour texture pack was not, because it can be large. Copy it from\n" + (before / "textures").string());
  }
  for (const char* name : {"mods", "textures"}) fs::create_directories(user / name, wrong);     // so that the player sees where they go
  return (user / "").string();
}
#endif
} // namespace

std::string data_folder() {
#ifdef __ANDROID__
  return android::folder();
#else
  static const std::string place = [] {
    if (is_portable()) return own_folder();
    char* data = SDL_GetPrefPath(nullptr, "fzgx");
    const std::string home = data ? data : "./";
    SDL_free(data);
    return home;
  }();
  return place;
#endif
}

// Where card_a and card_b are. On Android another folder than the rest, so that other apps can back them up and sync them.
static fs::path save_folder() {
#ifdef __ANDROID__
  static const fs::path place = [] {
    const fs::path old = data_folder(), now = android::media_folder();
    if (now.empty() && android::saves_moved(old)) give_up("Your saves cannot be reached. Start the device again, and then the app.");
    return !now.empty() && (android::saves_moved(old) || android::move_saves(old, now)) ? now : old;
  }();
  return place;
#else
  return data_folder();
#endif
}

namespace {

// Records and ghosts of a changed course or machine say nothing about the real ones.
bool changes_records(const fs::path& ready) {
  std::error_code none;
  if (fs::exists(ready / "game/cardata.lz", none)) return true;
  if (FILE* rules = std::fopen((ready / "rules.txt").string().c_str(), "r")) {          // as game.c reads it
    char name[32];
    int value, grip = 0;
    while (std::fscanf(rules, "%31s %d", name, &value) == 2) if (!std::strcmp(name, "grip")) grip = value;
    std::fclose(rules);
    if (grip) return true;
  }
  for (const fs::directory_entry& file : fs::directory_iterator(ready / "stage", none))
    if (file.path().filename().string().rfind("COLI_COURSE", 0) == 0) return true;
  return false;
}
} // namespace

static fs::path ready_mods() { return fs::path(data_folder()) / (std::string("mods-ready-") + own().code); }
std::string about_mods() { return (ready_mods() / "mods.txt").string(); }

// Mods are folders in "mods" beside the settings, with files as on the console's disc. The game reads them in place of the disc's.
void find_mods() {
  std::error_code none;
  const fs::path mods = mods::folder(), ready = ready_mods();
  fs::create_directories(mods, none);
  mods::look();
  for (const char* loose : {"rules.txt", "rules.txt.txt"})
    if (fs::is_regular_file(mods / loose, none))
      warn(std::string("\"") + loose + "\" lies in the folder \"mods\" itself, so it is not used. Make a folder for it there, for example \"Perfect handling\", and move it into that.");
  if (mods::names(false).empty()) return;
  const std::string program = python(), script = tool().string(), from = mods.string(), disc = std::getenv("FZGX_DISC"), to = ready.string();
  const int result = run({program.c_str(), script.c_str(), "--mods", from.c_str(), disc.c_str(), to.c_str(), nullptr});
  if (result != 0 && result != 2) return warn(std::string("The mods could not be prepared, so the game starts without them. ") + kMore);
  if (result == 2) {
    std::string text = "Some files of your mods are left out:\n\n";
    if (FILE* file = std::fopen((ready / "problems.txt").string().c_str(), "r")) {
      char part[1500];
      text.append(part, std::fread(part, 1, sizeof part, file));
      std::fclose(file);
    }
    warn(text);
  }
  if (mods::names(true).empty()) return;
  set_variable("FZGX_CHANGED_FILES", ready.string());
  if (!changes_records(ready) || s_own_saves) return;
  const fs::path cards = save_folder(), saves = cards / "mods-saves";
  if (!fs::exists(saves, none)) {
    fs::create_directories(saves, none);
    for (const char* card : {"card_a", "card_b"})
      if (fs::is_directory(cards / card, none)) fs::copy(cards / card, saves / card, fs::copy_options::recursive, none);
  }
  set_variable("FZGX_SAVES", saves.string());
}

// A game that the maker made has its files beside the program; one that was built from the source keeps them with the saves.
static fs::path folder_of(const Region& r) {
#ifndef __ANDROID__
  if (is_game(here() / "game")) return here() / "game";
#endif
  return is_game(r.folder) ? fs::path(r.folder) : fs::path(data_folder()) / r.folder;
}

#ifdef __ANDROID__
// The app holds the program of each region, and goes on in the one that fits the player's disc.
[[noreturn]] static void become(const Region& r, int argc, char** argv) {
  android::use_library(r.program);              // from now on; the activity loads it
  android::restart(argc > 1 && !std::strcmp(argv[1], "--online"), std::getenv("FZGX_ONLINE_NOTE"));
  std::_Exit(0);
}
#endif

// Which version to play when no image is named: on Android the one of the settings, or whichever is there.
static const Region* wanted_region() {
#ifdef __ANDROID__
  if (settings::region() >= 0) return &kRegions[settings::region()];
  if (is_game(folder_of(own()))) return &own();
  for (const Region& r : kRegions) if (is_game(folder_of(r))) return &r;
  return nullptr;
#else
  return &own();
#endif
}

static void prepare_files(int argc, char** argv) {
  s_own_saves = std::getenv("FZGX_SAVES") || std::getenv("FZGX_HEADLESS");
  const char* named = std::getenv("FZGX_DISC");
  // A folder that is named, as tests do, belongs to this program unless an image says something else.
  const Region* which = named ? &own() : wanted_region();
  const auto place = [&] { return named ? fs::path(named) : folder_of(which ? *which : own()); };
  fs::path folder = place();
  std::string image = argc > 1 && argv[1][0] != '-' ? argv[1] : "";
  if (image.empty() && !is_current(folder)) {
    image = ask(is_game(folder), which);
    if (image.empty() && !is_game(folder) && !named)            // then the version that was there before
      for (const Region& r : kRegions) if (is_game(folder_of(r))) { which = &r, folder = place(); break; }
  }
#ifdef __ANDROID__
  if (image.empty() && !is_game(folder)) give_up("There are no game files yet. Open the app again to choose your disc image.");
#else
  if (image.empty() && !is_game(folder)) give_up("No game files. The maker makes a whole game from your disc image; this program is only a part of it.");
#endif
  if (!image.empty()) {
    which = region_of_disc(image);
#ifndef __ANDROID__
    if (which != &own()) give_up("This program is the " + std::string(own().name) + " version, and the disc image is the " + which->name + " one.");
#endif
    folder = place();
    if (is_current(folder)) std::printf("The game's files are in %s already: the disc image is not read. Another FZGX_DISC folder takes another image.\n", folder.string().c_str());
    else prepare_disc(image, folder);
  }
  if (!is_current(folder))
    std::fprintf(stderr, "%s was prepared by an older version, and some sounds in it are wrong. Start with your disc image to prepare it again.\n", folder.string().c_str());
#ifdef __ANDROID__
  settings::set_region(int(which - kRegions));
  if (which != &own()) become(*which, argc, argv);
#endif
  set_variable("FZGX_DISC", folder.string());
#if defined(_WIN32) || defined(__ANDROID__)
  if (!std::getenv("FZGX_SAVES")) set_variable("FZGX_SAVES", save_folder().string());
#else
  if (!std::getenv("FZGX_SAVES") && is_portable()) set_variable("FZGX_SAVES", save_folder().string());
#endif
}

void find_game_files(int argc, char** argv) {
  try {
    prepare_files(argc, argv);
  } catch (const fs::filesystem_error& e) {     // no permission, disk full, a folder in use
    give_up(std::string("The game's files could not be prepared: ") + e.what());
  }
}
