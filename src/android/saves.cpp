// The saves of versions up to 0.2.2 were in Android/data, which no other app may read. This copies them to where they are now.
#include "saves.hpp"
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace android {
namespace {
std::string contents(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

// Not only in the memory of the system: after a power cut the note must not be there without the saves.
void flush(const fs::path& file) {
  const int number = open(file.c_str(), O_RDONLY | O_CLOEXEC);
  const bool done = number >= 0 && fsync(number) == 0;
  const std::error_code why(errno, std::generic_category());
  if (number >= 0) close(number);
  if (!done) throw fs::filesystem_error("not written", file, why);
}
} // namespace

bool saves_moved(const fs::path& from) { return fs::exists(from / kSavesNote); }

bool move_saves(const fs::path& from, const fs::path& to) {
  std::vector<std::pair<fs::path, fs::path>> parts;
  size_t placed = 0;
  try {
    fs::create_directories(to);
    for (const char* folder : {"card_a", "card_b", "mods-saves"}) {
      if (!fs::is_directory(from / folder)) continue;
      fs::create_directories(to / folder);
      for (const fs::directory_entry& entry : fs::recursive_directory_iterator(from / folder)) {
        const fs::path target = to / entry.path().lexically_relative(from);
        if (entry.is_directory()) fs::create_directories(target);
        if (!entry.is_regular_file() || fs::exists(target)) continue;           // one that is there came from another device
        parts.emplace_back(target.string() + ".new", target);
        const fs::path& part = parts.back().first;
        fs::copy_file(entry.path(), part, fs::copy_options::overwrite_existing);
        flush(part);
        if (contents(part) != contents(entry.path())) throw fs::filesystem_error("not the same", part, std::make_error_code(std::errc::io_error));
      }
    }
    for (; placed < parts.size(); ++placed) fs::rename(parts[placed].first, parts[placed].second);
    const fs::path note = from / kSavesNote, fresh = note.string() + ".new";
    std::ofstream out(fresh);
    out << "Your saves are in " << to.string() << " now.\nThe ones in this folder are a copy from before the move. The game does not use them any more.\n";
    out.close();
    if (!out) throw fs::filesystem_error("not written", fresh, std::make_error_code(std::errc::io_error));
    flush(fresh);
    fs::rename(fresh, note);
    return true;
  } catch (const fs::filesystem_error& e) {
    // The game goes on with the old ones, so none of these may be taken for the newer one next time.
    std::error_code none;
    for (size_t i = 0; i < parts.size(); ++i) fs::remove(i < placed ? parts[i].second : parts[i].first, none);
    std::fprintf(stderr, "The saves could not be moved and stay where they are: %s\n", e.what());
    return false;
  }
}
} // namespace android
