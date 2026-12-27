// make-fzero-gx: makes a whole game from the player's disc image. The game stands on its own: neither this program nor the image is needed
// afterwards. The folder "parts" beside it has what every game gets, and the program of each region.
//   make-fzero-gx                     asks for everything
//   make-fzero-gx IMAGE FOLDER        makes the game in FOLDER, a new one
//   make-fzero-gx --update FOLDER     gives a game that was made earlier the new program; its files stay
#include "../platform/game_files.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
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
constexpr const char* kMark = "region.txt";     // in the game's folder: which one it is

fs::path parts() { return here() / "parts"; }

// 0, 1 ...: the button; -1: closed
int choose(const std::string& text, const std::vector<const char*>& names) {
  std::vector<SDL_MessageBoxButtonData> buttons;
  for (int i = 0; i < int(names.size()); ++i) buttons.push_back({i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0u, i, names[i]});
  const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, nullptr, kTitle, text.c_str(), int(buttons.size()), buttons.data(), nullptr};
  int pressed = -1;
  return SDL_ShowMessageBox(&box, &pressed) ? pressed : -1;
}

std::atomic<int> s_answered;
std::string s_answer;
void SDLCALL answered(void*, const char* const* files, int) {
  s_answer = files && *files ? *files : "";
  s_answered = 1;
}
std::string answer() {
  while (!s_answered) SDL_PumpEvents(), SDL_Delay(20);
  s_answered = 0;
  return s_answer;
}
std::string ask_image() {
  static const SDL_DialogFileFilter filter[] = {{"Disc images", "iso;gcm;rvz;wia;ciso;gcz"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(answered, nullptr, nullptr, filter, 2, nullptr, false);
  return answer();
}
std::string ask_folder() {
  SDL_ShowOpenFolderDialog(answered, nullptr, nullptr, SDL_GetUserFolder(SDL_FOLDER_HOME), false);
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
  on_failure = [](const std::string& text) { throw std::runtime_error(text); };       // the message belongs to this thread
  static std::atomic<bool> done;
  static std::string wrong;
  static Work job = work;
  SDL_Window* window = nullptr;
  SDL_Renderer* pen = nullptr;
  SDL_CreateWindowAndRenderer(kTitle, 640, 160, 0, &window, &pen);
  SDL_Thread* const thread = SDL_CreateThread([](void*) {
    try { job(); } catch (const std::exception& e) { wrong = e.what(); }
    done = true;
    return 0;
  }, "work", nullptr);
  while (!done) {
    for (SDL_Event e; SDL_PollEvent(&e);) {}    // it cannot be closed half way
    SDL_SetRenderDrawColor(pen, 16, 16, 24, 255), SDL_RenderClear(pen);
    SDL_SetRenderScale(pen, 2, 2);
    SDL_SetRenderDrawColor(pen, 255, 255, 255, 255), SDL_RenderDebugText(pen, 16, 20, what.load());
    SDL_FRect bar{16, 44, 288, 10};
    SDL_RenderRect(pen, &bar);
    // Without a number, something moves.
    if (percent) bar.w = 2.88f * float(percent);
    else bar.x += float(SDL_GetTicks() / 8 % 248), bar.w = 40;
    SDL_RenderFillRect(pen, &bar);
    SDL_SetRenderScale(pen, 1, 1);
    SDL_RenderPresent(pen), SDL_Delay(15);
  }
  SDL_WaitThread(thread, nullptr);
  SDL_DestroyWindow(window);
  on_failure = nullptr;
  if (!wrong.empty()) give_up(wrong);
}

void ask_all() {
  if (!SDL_Init(SDL_INIT_VIDEO)) give_up(SDL_GetError());
  const int what = choose("This makes the game from your own disc image (.iso or .rvz; USA, Europe or Japan).\n"
                          "The game needs 1.7 GB. Afterwards, neither this program nor the disc image is needed to play.",
      {"Make the game", "Update a game", "Close"});
  fs::path game;
  if (what == 0) {
    const std::string image = ask_image();
    if (image.empty()) return;
    const Region* const r = region_of_disc(image);
    if (choose(std::string("This is the ") + r->name + " version.\nNow choose where the game's folder should be.", {"Choose", "Close"}) != 0) return;
    const std::string folder = ask_folder();
    if (folder.empty()) return;
    game = fs::path(folder) / (std::string(kTitle) + " (" + r->name + ")");
    with_window([=] { make(image, game); });
  } else if (what == 1) {
    const std::string folder = ask_folder();
    if (folder.empty()) return;
    game = folder;
    with_window([=] { update(game); });
  } else return;
  if (choose("Your game is ready:\n" + game.string() + "\n\nStart \"" + kProgram + "\" there. You can delete this program now.", {"Play", "Close"}) == 0) play(game);
}
} // namespace

int main(int argc, char** argv) {
  try {
    if (!fs::is_directory(parts())) give_up("The folder \"parts\" is missing. Unpack the whole download first.");
    if (argc == 3 && !std::strcmp(argv[1], "--update")) update(argv[2]);
    else if (argc == 3) make(argv[1], argv[2]);
    else if (argc == 1 && !std::getenv("FZGX_HEADLESS")) return ask_all(), 0;
    else give_up("make-fzero-gx IMAGE FOLDER, or make-fzero-gx --update FOLDER");
    std::printf("The game is ready: %s\n", argv[2]);
  } catch (const fs::filesystem_error& e) {     // no permission, disk full, a folder in use
    give_up(e.what());
  }
  return 0;
}
