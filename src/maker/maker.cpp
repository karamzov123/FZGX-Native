// make-fzero-gx: makes a whole game from the player's disc image. The game stands on its own: neither this program nor the image is needed
// afterwards. The folder "parts" beside it has what every game gets, and the program of each region.
//   make-fzero-gx                     asks for everything
//   make-fzero-gx IMAGE FOLDER        makes the game in FOLDER, a new one
//   make-fzero-gx --update FOLDER     gives a game that was made earlier the new program; its files stay
#include "../platform/game_files.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {
constexpr const char* kTitle = "F-Zero GX";
#ifdef _WIN32
constexpr const char* kProgram = "F-Zero GX.exe";
constexpr const char* kEnding = ".exe";
#else
constexpr const char* kProgram = "F-Zero GX";
constexpr const char* kEnding = "";
#endif
constexpr const char* kWhole = "The folder \"parts\" is missing. Unpack the whole download first.";
constexpr const char* kMark = "region.txt";     // in the game's folder: which one it is

fs::path parts() { return here() / "parts"; }

// The window. It draws its pages itself: on Linux, SDL's message boxes need another program that may not be there.
SDL_Window* s_window;
SDL_Renderer* s_pen;
constexpr int kLetter = 16, kColumns = 60, kWidth = (kColumns + 4) * kLetter, kHeight = 480;

void open_window() {
  if (!SDL_Init(SDL_INIT_VIDEO) || !SDL_CreateWindowAndRenderer(kTitle, kWidth, kHeight, 0, &s_window, &s_pen)) give_up(SDL_GetError());
}
void ink(int light) { SDL_SetRenderDrawColor(s_pen, Uint8(light), Uint8(light), Uint8(light), 255); }
void write(float x, float y, const std::string& text) {
  SDL_SetRenderScale(s_pen, 2, 2), SDL_RenderDebugText(s_pen, x / 2, y / 2, text.c_str()), SDL_SetRenderScale(s_pen, 1, 1);
}
void draw_text(const std::string& text) {       // breaks lines between words, and words that are too long
  SDL_SetRenderDrawColor(s_pen, 16, 18, 30, 255), SDL_RenderClear(s_pen), ink(255);
  float y = 2 * kLetter;
  for (size_t at = 0; at < text.size(); y += 1.5f * kLetter) {
    size_t end = std::min(text.find('\n', at), text.size());
    if (end - at > kColumns) {
      const size_t space = text.rfind(' ', at + kColumns);
      end = space != std::string::npos && space > at ? space : at + kColumns;
    }
    write(2 * kLetter, y, text.substr(at, end - at));
    at = end + (end < text.size() && (text[end] == ' ' || text[end] == '\n'));
  }
}

// Shows a page until a button is chosen: 0, 1 ...; -1: the window was closed. A file may be dropped instead, if `dropped` wants it: 0.
int choose(const std::string& text, const std::vector<const char*>& names, std::string* dropped = nullptr) {
  int now = 0, count = int(names.size());
  std::vector<SDL_FRect> places;
  float x = 2 * kLetter;
  for (const char* name : names) {
    const float width = float(std::strlen(name) + 2) * kLetter;
    places.push_back({x, kHeight - 5 * kLetter, width, 3 * kLetter}), x += width + kLetter;
  }
  for (;; SDL_Delay(10)) {
    for (SDL_Event e; SDL_PollEvent(&e);) {
      if (e.type == SDL_EVENT_QUIT) return -1;
      if (e.type == SDL_EVENT_DROP_FILE && dropped) return *dropped = e.drop.data, 0;
      if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const SDL_FPoint at = e.type == SDL_EVENT_MOUSE_MOTION ? SDL_FPoint{e.motion.x, e.motion.y} : SDL_FPoint{e.button.x, e.button.y};
        for (int i = 0; i < count; ++i)
          if (SDL_PointInRectFloat(&at, &places[i])) {
            now = i;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) return i;
          }
      }
      if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat) continue;
      if (e.key.key == SDLK_ESCAPE) return -1;
      if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) return now;
      if (e.key.key == SDLK_RIGHT || e.key.key == SDLK_TAB) now = (now + 1) % count;
      if (e.key.key == SDLK_LEFT) now = (now + count - 1) % count;
    }
    draw_text(text);
    for (int i = 0; i < count; ++i) {
      if (i == now) ink(255), SDL_RenderFillRect(s_pen, &places[i]), ink(0);
      else ink(150), SDL_RenderRect(s_pen, &places[i]);
      write(places[i].x + kLetter, places[i].y + kLetter, names[i]);
    }
    SDL_RenderPresent(s_pen);
  }
}

std::atomic<int> s_answered;
std::string s_answer;
bool s_no_dialog;
void SDLCALL answered(void*, const char* const* files, int) {
  s_answer = files && *files ? *files : "";
  s_no_dialog = !files;
  s_answered = 1;
}
std::string answer() {
  while (!s_answered) SDL_PumpEvents(), SDL_Delay(20);
  s_answered = 0;
  if (s_no_dialog) give_up(std::string("Your system shows no window to choose files: ") + SDL_GetError() + ".\nIn a terminal, this makes the game too:\nmake-fzero-gx IMAGE FOLDER");
  return s_answer;
}
std::string ask_image() {
  static const SDL_DialogFileFilter filter[] = {{"Disc images", "iso;gcm;rvz;wia;ciso;gcz"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(answered, nullptr, s_window, filter, 2, nullptr, false);
  return answer();
}
std::string ask_folder() {
  SDL_ShowOpenFolderDialog(answered, nullptr, s_window, SDL_GetUserFolder(SDL_FOLDER_HOME), false);
  return answer();
}

// Everything but the game's files, which may be there already. The new program comes last: until then the old one is whole.
void copy_parts(const Region& r, const fs::path& game) {
  constexpr auto kOver = fs::copy_options::recursive | fs::copy_options::overwrite_existing;
  for (const fs::directory_entry& part : fs::directory_iterator(parts())) {
    const std::string name = part.path().filename().string();
    bool program = false;
    for (const Region& other : kRegions) program |= name == other.program + std::string(kEnding);
    if (!program) fs::copy(part.path(), game / name, kOver);
  }
  const fs::path fresh = game / (std::string(kProgram) + ".new");
  fs::copy_file(parts() / (r.program + std::string(kEnding)), fresh, fs::copy_options::overwrite_existing);
  fs::rename(fresh, game / kProgram);
  if (FILE* f = std::fopen((game / kMark).string().c_str(), "w")) std::fprintf(f, "%s\n", r.code), std::fclose(f);
}

const Region* region_of_game(const fs::path& game) {
  char code[7] = {};
  if (FILE* f = std::fopen((game / kMark).string().c_str(), "r")) {
    if (std::fscanf(f, "%6s", code) != 1) code[0] = 0;
    std::fclose(f);
  }
  return is_game(game / "game") ? region_of(code) : nullptr;
}

void make(const std::string& image, const fs::path& game) {
  const Region* const r = region_of_disc(image);
  std::error_code none;
  if (fs::exists(game, none) && !fs::is_empty(game, none)) give_up(game.string() + " is there already.");
  fs::create_directories(game);
  prepare_disc(image, game / "game");
  copy_parts(*r, game);
}

void update(const fs::path& game) {
  const Region* const r = region_of_game(game);
  if (!r) give_up(game.string() + " is not a game that was made with this program.");
  if (!is_current(game / "game")) give_up("This version prepares the game's files better than before. Make the game again from your disc image.");
  copy_parts(*r, game);
}

void play(const fs::path& game) {
  const std::string program = (game / kProgram).string();
  const char* const command[] = {program.c_str(), nullptr};
  if (!SDL_CreateProcess(command, false)) give_up(program + ": " + SDL_GetError());
}

// The work runs beside this, so that the window answers.
template <class Work> void with_window(Work work) {
  static std::atomic<const char*> what{"Preparing the game's files"};
  static std::atomic<int> percent;
  on_progress = [](const char* now, int part) { what = now, percent = part; };
  static std::atomic<bool> done;
  static std::string wrong;
  static Work job = work;
  SDL_Thread* const thread = SDL_CreateThread([](void*) {
    try { job(); } catch (const std::exception& e) { wrong = e.what(); }
    done = true;
    return 0;
  }, "work", nullptr);
  if (!thread) give_up(SDL_GetError());
  while (!done) {
    for (SDL_Event e; SDL_PollEvent(&e);) {}    // it cannot be closed half way
    draw_text(std::string(what.load()) + " ...\n\nThis can take a few minutes on a slow disk.");
    SDL_FRect bar{2 * kLetter, kHeight - 5 * kLetter, kColumns * kLetter, 2 * kLetter};
    SDL_RenderRect(s_pen, &bar);
    // Without a number, something moves.
    if (percent > 0 && percent < 100) bar.w *= float(percent) / 100;
    else bar.x += float(SDL_GetTicks() / 4 % Uint64(bar.w - 100)), bar.w = 100;
    SDL_RenderFillRect(s_pen, &bar);
    SDL_RenderPresent(s_pen), SDL_Delay(15);
  }
  SDL_WaitThread(thread, nullptr);
  if (!wrong.empty()) give_up(wrong);
}

void ask_all() {
  if (!fs::is_directory(parts())) give_up(kWhole);
  std::string image;
  const int what = choose("This makes the game from your own disc image: .iso or .rvz, from the USA, Europe or Japan.\n\n"
                          "The game takes 1.7 GB. Afterwards you can play without this program and without the disc image.\n\n"
                          "Choose your disc image, or drop it here.",
      {"Choose image", "Update a game", "Close"}, &image);
  fs::path game;
  if (what == 0) {
    if (image.empty()) image = ask_image();
    if (image.empty()) return;
    const Region* const r = region_of_disc(image);
    if (choose(std::string("This is the ") + r->name + " version.\n\nNow choose where to put the game. It gets a folder of its own there.", {"Choose folder", "Close"}) != 0) return;
    const std::string folder = ask_folder();
    if (folder.empty()) return;
    game = fs::path(folder) / (std::string(kTitle) + " (" + r->name + ")");
    with_window([=] { make(image, game); });
  } else if (what == 1) {
    if (choose("Choose the folder of a game that was made earlier. It gets the new version; its files stay, and your saves too.", {"Choose folder", "Close"}) != 0) return;
    const std::string folder = ask_folder();
    if (folder.empty()) return;
    game = folder;
    with_window([=] { update(game); });
  } else return;
  if (choose("Your game is ready:\n\n" + game.string() + "\n\nStart \"" + kProgram + "\" there. You can delete this program now.", {"Play", "Close"}) == 0) play(game);
}
} // namespace

int main(int argc, char** argv) {
  try {
    const bool window = argc == 1 && !std::getenv("FZGX_HEADLESS");
    if (!window && !fs::is_directory(parts())) give_up(kWhole);
    if (argc == 3 && !std::strcmp(argv[1], "--update")) update(argv[2]);
    else if (argc == 3) make(argv[1], argv[2]);
    else if (window) {
      open_window();
      on_failure = [](const std::string& text) { throw std::runtime_error(text); };
      try { ask_all(); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()), choose(e.what(), {"Close"}); }
      return 0;
    }
    else give_up("make-fzero-gx IMAGE FOLDER, or make-fzero-gx --update FOLDER");
    std::printf("The game is ready: %s\n", argv[2]);
  } catch (const fs::filesystem_error& e) {     // no permission, disk full, a folder in use
    give_up(e.what());
  }
  return 0;
}
