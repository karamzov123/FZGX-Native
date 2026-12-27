// The port reads a folder that tools/import_disc.py wrote. Given a disc image (.iso, .gcm, .rvz and others that nod reads), or
// asked for one on the first start, this unpacks it if it has to and runs that tool. On Android an image is "fd:N", a file that is open.
#include "first_start.hpp"
#ifdef __ANDROID__
#include "../android/android.hpp"
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <SDL3/SDL.h>
#include <nod.h>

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
struct Region { const char *code, *name, *folder, *program; };
constexpr Region kRegions[] = {
    {"GFZE01", "USA", "disc", "fzgx"}, {"GFZP01", "European", "disc-europe", "fzgx-europe"}, {"GFZJ01", "Japanese", "disc-japan", "fzgx-japan"}};
const Region& region() {
  for (const Region& r : kRegions)
    if (!std::strcmp(r.code, FZGX_REGION)) return r;
  return kRegions[0];
}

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

bool is_game(const fs::path& folder) { return fs::is_directory(folder / "init") && fs::is_directory(folder / "port"); }

// Of what tools/import_disc.py writes (FORMAT there). It goes up when files that were prepared earlier are wrong.
constexpr int kFormat = 2;
bool is_current(const fs::path& folder) {
  int format = 0;
  if (FILE* file = std::fopen((folder / "port/format").string().c_str(), "r")) {
    if (std::fscanf(file, "%d", &format) != 1) format = 0;
    std::fclose(file);
  }
  return is_game(folder) && format >= kFormat;
}

[[noreturn]] void give_up(const std::string& text) {
  std::fprintf(stderr, "%s\n", text.c_str());
  if (!std::getenv("FZGX_HEADLESS")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "F-Zero GX", text.c_str(), nullptr);
  std::exit(1);
}

std::string ask(bool again) {
  if (std::getenv("FZGX_HEADLESS") || !SDL_InitSubSystem(SDL_INIT_VIDEO)) return {};
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "F-Zero GX",
      (std::string(again ? "This version of the port prepares the game's files better than before, so it has to do it again.\n" : "") + std::string("Choose your disc image of the ") + region().name + " version (.iso, .gcm or .rvz).\nIts files are prepared, which takes " + kTime + ".").c_str(), nullptr);
  static std::atomic<int> state;
  static std::string chosen;
  static const SDL_DialogFileFilter filter[] = {{"Disc images", "iso;gcm;rvz;wia;ciso;gcz"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog([](void*, const char* const* files, int) {
    if (files && *files) chosen = *files;
    state = 1;
  }, nullptr, nullptr, filter, 2, nullptr, false);
  while (!state) SDL_PumpEvents(), SDL_Delay(20);
#ifdef __ANDROID__
  if (!chosen.empty()) chosen = "fd:" + std::to_string(android::open_document(chosen.c_str()));
#endif
  return chosen;
}

// Shows how far the work is, where no terminal does.
void show_progress(const char* what, int percent) {
#ifdef __ANDROID__
  static int shown = -1;
  if (percent == shown) return;
  shown = percent;
  android::show_work((std::string(what) + "\n" + std::to_string(percent) + "%").c_str());
#else
  (void)what, (void)percent;
#endif
}

#ifdef __ANDROID__
int number_of(const std::string& image) { return std::atoi(image.c_str() + 3); }
NodResult open_disc(const std::string& image, const NodDiscOptions* options, NodHandle** out) {
  NodDiscStream stream{};
  stream.user_data = reinterpret_cast<void*>(intptr_t(number_of(image)));
  stream.read_at = [](void* file, uint64_t at, void* to, size_t size) { return int64_t(pread64(int(intptr_t(file)), to, size, off64_t(at))); };
  stream.stream_len = [](void* file) {
    struct stat64 about{};
    return fstat64(int(intptr_t(file)), &about) ? int64_t(-1) : int64_t(about.st_size);
  };
  stream.close = [](void*) {};
  return nod_disc_open_stream(&stream, options, out);
}
#else
NodResult open_disc(const std::string& image, const NodDiscOptions* options, NodHandle** out) { return nod_disc_open(image.c_str(), options, out); }
#endif

std::string first_bytes(const std::string& image, size_t count) {
  std::string bytes(count, '\0');
  size_t have = 0;
#ifdef __ANDROID__
  if (image.rfind("fd:", 0) == 0) return bytes.resize(size_t(std::max<ssize_t>(pread(number_of(image), bytes.data(), count, 0), 0))), bytes;
#endif
  if (FILE* file = std::fopen(image.c_str(), "rb")) {
    have = std::fread(bytes.data(), 1, count, file);
    std::fclose(file);
  }
  bytes.resize(have);
  return bytes;
}

// Everything but a plain image is unpacked to one first.
void unpack(const std::string& image, const fs::path& to) {
  NodDiscOptions options{};
  NodHandle* opened = nullptr;
  if (open_disc(image, &options, &opened) != NOD_RESULT_OK) give_up(image + ": " + nod_error_message());
  const std::unique_ptr<NodHandle, decltype(&nod_free)> disc(opened, nod_free);
  std::unique_ptr<FILE, decltype(&std::fclose)> file(std::fopen(to.string().c_str(), "wb"), std::fclose);
  if (!file) give_up("Cannot write " + to.string());
  const auto stop = [&] {
    std::error_code none;
    std::fclose(file.release()), fs::remove(to, none);          // it would take 1.4 GB for nothing
    give_up("Unpacking " + image + " stopped: disk full or damaged image");
  };
  std::vector<uint8_t> part(1 << 20);
  uint64_t done = 0;
  const uint64_t size = nod_disc_size(disc.get());
  for (int64_t n; (n = nod_read(disc.get(), part.data(), part.size())) != 0; done += uint64_t(n)) {
    if (n < 0 || std::fwrite(part.data(), 1, size_t(n), file.get()) != size_t(n)) stop();
    if (size) show_progress("Unpacking the disc image", int(done * 100 / size));
  }
  if (std::fflush(file.get()) || done != size) stop();
}

// What is wrong with the image, if anything.
std::string wrong_disc(const std::string& image) {
  const std::string code = first_bytes(image, 6);
  if (code == region().code) return {};
  for (const Region& r : kRegions)
    if (code == r.code)
      return std::string("This is the ") + r.name + " version of the game: start " + r.program + " instead. This program is for the " + region().name + " one.";
  return "This is not a disc image of F-Zero GX.";
}

fs::path here() {
  const char* const folder = SDL_GetBasePath();
  return folder ? folder : ".";
}

// The download for Windows brings its own Python.
std::string python() {
#ifdef __ANDROID__
  if (const char* own = std::getenv("FZGX_PYTHON")) return own;         // the app's, see GameActivity.java
#endif
  const fs::path own = here() / "python/python.exe";
  return fs::exists(own) ? own.string() : "python3";
}

fs::path tool() {
#ifdef __ANDROID__
  return android::resources() + "tools/import_disc.py";
#endif
  const fs::path beside = here() / "tools/import_disc.py";
  return fs::exists(beside) ? beside : fs::path(FZGX_SOURCE_DIR) / "tools/import_disc.py";
}

#ifdef __ANDROID__      // SDL starts no programs there
constexpr const char* kMore = "log.txt in the app's folder says more.";
int run(const std::vector<const char*>& command) {
  std::string line;
  for (const char* word : command)
    if (word) line += "'" + std::string(word) + "' ";           // none of these paths has a quote
  show_progress("Preparing the game's files", 0);
  FILE* const out = popen((line + "2>&1").c_str(), "r");
  char text[4096];
  int percent;
  while (out && std::fgets(text, sizeof text, out))
    if (std::sscanf(text, "progress %d", &percent) == 1) show_progress("Preparing the game's files", percent);
    else std::fputs(text, stderr);
  const int result = out ? pclose(out) : -1;
  android::show_work(nullptr);
  return WIFEXITED(result) ? WEXITSTATUS(result) : -1;
}
#else
constexpr const char* kMore = "This needs Python 3; the terminal says more.";
int run(std::vector<const char*> command) {
  int result = -1;
  if (SDL_Process* child = SDL_CreateProcess(command.data(), false)) {
    SDL_WaitProcess(child, true, &result);
    SDL_DestroyProcess(child);
  }
  return result;
}
#endif

void warn(const std::string& text) {
  std::fprintf(stderr, "%s\n", text.c_str());
  if (!std::getenv("FZGX_HEADLESS")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "F-Zero GX", text.c_str(), nullptr);
}

} // namespace

std::string data_folder() {
#ifdef __ANDROID__
  return android::folder();
#else
  char* data = SDL_GetPrefPath(nullptr, "fzgx");
  const std::string home = data ? data : "./";
  SDL_free(data);
  return home;
#endif
}

namespace {

// Records and ghosts of a changed course or machine say nothing about the real ones.
bool changes_records(const fs::path& ready) {
  std::error_code none;
  if (fs::exists(ready / "game/cardata.lz", none)) return true;
  for (const fs::directory_entry& file : fs::directory_iterator(ready / "stage", none))
    if (file.path().filename().string().rfind("COLI_COURSE", 0) == 0) return true;
  return false;
}
} // namespace

// Mods are folders in "mods" beside the settings, with files as on the console's disc. The game reads them in place of the disc's.
void find_mods() {
  std::error_code none;
  const fs::path home = data_folder();
  const char* named = std::getenv("FZGX_MODS");
  const fs::path mods = named ? fs::path(named) : home / "mods", ready = home / (std::string("mods-ready-") + region().code);
  fs::create_directories(mods, none);
  bool any = false;
  for (const fs::directory_entry& mod : fs::directory_iterator(mods, none)) any |= mod.is_directory(none);
  if (!any) return;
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
  set_variable("FZGX_CHANGED_FILES", ready.string());
  if (!changes_records(ready) || s_own_saves) return;
  const fs::path saves = home / "mods-saves";
  if (!fs::exists(saves, none)) {
    fs::create_directories(saves, none);
    for (const char* card : {"card_a", "card_b"})
      if (fs::is_directory(home / card, none)) fs::copy(home / card, saves / card, fs::copy_options::recursive, none);
  }
  set_variable("FZGX_SAVES", saves.string());
}

static void prepare_files(int argc, char** argv) {
  const fs::path home = data_folder();
  s_own_saves = std::getenv("FZGX_SAVES") || std::getenv("FZGX_HEADLESS");
  const char* named = std::getenv("FZGX_DISC");
  const fs::path folder = named ? fs::path(named) : is_game(region().folder) ? fs::path(region().folder) : home / region().folder;
  std::string image = argc > 1 && argv[1][0] != '-' ? argv[1] : "";
  if (image.empty() && !is_current(folder)) image = ask(is_game(folder));
#ifdef __ANDROID__
  if (image.empty() && !is_game(folder)) give_up("There are no game files yet. Open the app again to choose your disc image.");
#else
  if (image.empty() && !is_game(folder)) give_up("No game files. Start it with your disc image: " + std::string(region().program) + " path/to/game.iso");
#endif
  if (image.empty() && !is_current(folder))
    std::fprintf(stderr, "%s was prepared by an older version, and some sounds in it are wrong. Start with your disc image to prepare it again.\n", folder.string().c_str());
  if (!image.empty() && is_current(folder)) std::printf("The game's files are in %s already: the disc image is not read. Another FZGX_DISC folder takes another image.\n", folder.string().c_str());
  if (!image.empty() && !is_current(folder)) {
    if (std::error_code none; fs::exists(folder, none) && !is_game(folder) && !fs::is_empty(folder, none))
      give_up(folder.string() + " is a folder with other files. Name another place for the game's files with FZGX_DISC.");
    std::string plain = image;
    const fs::path unpacked = folder.string() + ".unpacked.iso", fresh = folder.string() + ".new";
#ifdef __ANDROID__      // the name says nothing there
    const std::string start = first_bytes(image, 0x20);
    const bool packed = start.size() < 0x20 || start.compare(0x1C, 4, "\xC2\x33\x9F\x3D");
#else
    if (!fs::exists(image)) give_up(image + " does not exist");
    const std::string kind = fs::path(image).extension().string();
    const bool packed = SDL_strcasecmp(kind.c_str(), ".iso") && SDL_strcasecmp(kind.c_str(), ".gcm");
#endif
    fs::create_directories(fs::absolute(folder).parent_path());
    if (packed) {
      std::printf("Unpacking %s\n", image.c_str());
      unpack(image, unpacked);
      plain = unpacked.string();
    }
    if (const std::string wrong = wrong_disc(plain); !wrong.empty()) {
      if (packed) fs::remove(unpacked);
      give_up(wrong);
    }
    std::printf("Preparing the game's files\n");
    const std::string program = python(), script = tool().string(), from = plain, to = fresh.string();
    const int result = run({program.c_str(), script.c_str(), from.c_str(), to.c_str(), nullptr});
    if (packed) fs::remove(unpacked);
    if (result != 0) {
      std::error_code none;
      fs::remove_all(fresh, none);
      give_up(std::string("The game's files could not be prepared. It takes 2 GB of space, and the disc image has to be whole. ") + kMore);
    }
    const fs::path old = folder.string() + ".old";
    const bool again = is_game(folder);
    if (is_game(old)) fs::remove_all(old);      // the program was stopped below, the last time
    if (again) fs::rename(folder, old);
    fs::rename(fresh, folder);
    if (again) fs::remove_all(old);
  }
  set_variable("FZGX_DISC", folder.string());
#if defined(_WIN32) || defined(__ANDROID__)
  if (!std::getenv("FZGX_SAVES")) set_variable("FZGX_SAVES", home.string());
#endif
}

void find_game_files(int argc, char** argv) {
  try {
    prepare_files(argc, argv);
  } catch (const fs::filesystem_error& e) {     // no permission, disk full, a folder in use
    give_up(std::string("The game's files could not be prepared: ") + e.what());
  }
}
