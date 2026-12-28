// The port reads a folder that tools/import_disc.py wrote. This unpacks a disc image (.iso, .gcm, .rvz and others that nod reads) if
// it has to and runs that tool. On Android an image is "fd:N", a file that is open.
#include "game_files.hpp"
#ifdef __ANDROID__
#include "../android/android.hpp"
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <SDL3/SDL.h>
#include <nod.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace fs = std::filesystem;

void (*on_failure)(const std::string& text);
void (*on_progress)(const char* what, int percent);

const Region* region_of(const std::string& code) {
  for (const Region& r : kRegions)
    if (code == r.code) return &r;
  return nullptr;
}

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
  if (on_failure) on_failure(text);
  std::fprintf(stderr, "%s\n", text.c_str());
  if (!std::getenv("FZGX_HEADLESS")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "F-Zero GX", text.c_str(), nullptr);
  std::exit(1);
}

namespace {
// Shows how far the work is, where no terminal does.
void show_progress(const char* what, int percent) {
  if (on_progress) return on_progress(what, percent);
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

std::string first_bytes(const std::string& image, size_t count) {          // of the file as it is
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

// "GFZE01", also from an image that is packed.
std::string disc_code(const std::string& image, bool packed) {
  if (!packed) return first_bytes(image, 6);
  NodDiscOptions options{};
  NodHandle* opened = nullptr;
  if (open_disc(image, &options, &opened) != NOD_RESULT_OK) give_up(image + ": " + nod_error_message());
  const std::unique_ptr<NodHandle, decltype(&nod_free)> disc(opened, nod_free);
  std::string code(6, '\0');
  size_t have = 0;
  for (int64_t n; have < code.size() && (n = nod_read(disc.get(), reinterpret_cast<uint8_t*>(code.data()) + have, code.size() - have)) > 0;) have += size_t(n);
  return code;
}

} // namespace

fs::path here() {
  const char* const folder = SDL_GetBasePath();
  return folder ? folder : ".";
}

// The downloads bring their own Python.
std::string python() {
#ifdef __ANDROID__
  if (const char* own = std::getenv("FZGX_PYTHON")) return own;         // the app's, see GameActivity.java
#endif
  for (const char* own : {"python/python.exe", "python/bin/python3", "parts/python/python.exe", "parts/python/bin/python3"})     // "parts": the maker's
    if (fs::exists(here() / own)) return (here() / own).string();
  return "python3";
}

fs::path tool() {
#ifdef __ANDROID__
  return android::resources() + "tools/import_disc.py";
#endif
  for (const char* own : {"tools/import_disc.py", "parts/tools/import_disc.py"})
    if (fs::exists(here() / own)) return here() / own;
  return fs::path(FZGX_SOURCE_DIR) / "tools/import_disc.py";
}

#ifdef __ANDROID__      // SDL starts no programs there
const char* const kMore = "log.txt in the app's folder says more.";
int run(std::vector<const char*> command) {
  std::string line;
  for (const char* word : command) {
    if (!word) continue;
    line += '\'';
    for (const char* p = word; *p; ++p) line += *p == '\'' ? "'\\''" : std::string(1, *p);
    line += "' ";
  }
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
const char* const kMore = "The terminal says more.";
int run(std::vector<const char*> command) {
  int result = -1;
  if (SDL_Process* child = SDL_CreateProcess(command.data(), false)) {
    SDL_WaitProcess(child, true, &result);
    SDL_DestroyProcess(child);
  }
  return result;
}
#endif

static bool is_packed(const std::string& image) {
#ifdef __ANDROID__      // the name says nothing there
  const std::string start = first_bytes(image, 0x20);
  return start.size() < 0x20 || start.compare(0x1C, 4, "\xC2\x33\x9F\x3D");
#else
  const std::string kind = fs::path(image).extension().string();
  return SDL_strcasecmp(kind.c_str(), ".iso") && SDL_strcasecmp(kind.c_str(), ".gcm");
#endif
}

const Region* region_of_disc(const std::string& image) {
#ifndef __ANDROID__
  if (!fs::exists(image)) give_up(image + " does not exist");
#endif
  const Region* const r = region_of(disc_code(image, is_packed(image)));
  if (!r) give_up("This is not a disc image of F-Zero GX.");
  return r;
}

void prepare_disc(const std::string& image, const fs::path& folder) {
  std::error_code none;
  if (fs::exists(folder, none) && !is_game(folder) && !fs::is_empty(folder, none))
    give_up(folder.string() + " is a folder with other files. Name another place for the game's files.");
  std::string plain = image;
  const fs::path unpacked = folder.string() + ".unpacked.iso", fresh = folder.string() + ".new";
  fs::create_directories(fs::absolute(folder).parent_path());
  const bool packed = is_packed(image);
  if (packed) {
    std::printf("Unpacking %s\n", image.c_str());
    unpack(image, unpacked);
    plain = unpacked.string();
  }
  std::printf("Preparing the game's files\n");
  const std::string program = python(), script = tool().string(), to = fresh.string();
  const int result = run({program.c_str(), script.c_str(), plain.c_str(), to.c_str(), nullptr});
  if (packed) fs::remove(unpacked);
  if (result != 0) {
    fs::remove_all(fresh, none);
    give_up(std::string("The game's files could not be prepared. It takes 2 GB of space, and the disc image has to be whole. ") + kMore);
  }
  const fs::path old = folder.string() + ".old";
  const bool again = is_game(folder);
  if (is_game(old)) fs::remove_all(old);        // the program was stopped below, the last time
  if (again) fs::rename(folder, old);
  else fs::remove(folder, none);                // empty
  fs::rename(fresh, folder);
  if (again) fs::remove_all(old);
}
