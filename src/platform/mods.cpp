#include "mods.hpp"
#include "first_start.hpp"
#include "online.hpp"
#include "settings.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace fs = std::filesystem;

namespace mods {
namespace {
struct Mod { std::string name, about; bool on; };
std::vector<Mod> s_mods;
std::set<std::string> s_used;   // since the start

// Names are UTF-8 here and in the files; the system's own letters may be others.
std::string text_of(const fs::path& p) {
  const auto text = p.u8string();
  return {text.begin(), text.end()};
}
std::string short_folder() {                    // one line of the help
  const std::string path = text_of(folder());
  size_t from = path.size() > 60 ? path.size() - 58 : 0;
  while (from && from < path.size() && (path[from] & 0xC0) == 0x80) ++from;             // not through a letter
  return (from ? ".." : "") + path.substr(from);
}
std::string small(std::string text) {           // as import_disc.py sorts them
  for (char& c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return text;
}

std::vector<std::string> lines_of(const fs::path& path) {
  std::vector<std::string> out;
  if (FILE* file = std::fopen(path.string().c_str(), "rb")) {
    std::string text;
    char part[4096];
    for (size_t n; (n = std::fread(part, 1, sizeof part, file)) > 0;) text.append(part, n);
    std::fclose(file);
    for (size_t at = 0; at < text.size();) {
      const size_t end = std::min(text.find('\n', at), text.size());
      std::string line = text.substr(at, end - at);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty()) out.push_back(line);
      at = end + 1;
    }
  }
  return out;
}

fs::path path_of(const Mod& m, bool on) {
  const std::string name = (on ? "" : ".") + m.name;
  return folder() / fs::path(std::u8string(name.begin(), name.end()));
}
bool rename_to(Mod& m, bool on) {
  std::error_code wrong;
  const fs::path to = path_of(m, on);
  if (fs::exists(to, wrong)) { m.about = "There is another folder named " + text_of(to.filename()) + "."; return false; }
  fs::rename(path_of(m, m.on), to, wrong);
  if (wrong) { m.about = "Its folder cannot be renamed: " + wrong.message(); return false; }
  m.on = on;
  return true;
}
// v0.2.8 had a list of those that are off.
void take_old_list() {
  const fs::path list = fs::path(data_folder()) / "mods-off.txt";
  std::error_code none;
  if (std::getenv("FZGX_MODS") || !fs::exists(list, none)) return;
  for (const std::string& name : lines_of(list)) {
    Mod m{name, "", true};
    if (fs::is_directory(path_of(m, true), none)) rename_to(m, false);
  }
  fs::remove(list, none);
}

std::set<std::string> chosen() {
  std::set<std::string> out;
  if (settings::mods()) for (const Mod& m : s_mods) if (m.on) out.insert(m.name);
  return out;
}

// The rows: the switch for all, one for each mod, and what can be done.
enum Action { ALL, ONE, NONE, FOLDER, RESTART };
struct Place { Action what; int mod; };
Place place(int i) {
  const int mods = int(s_mods.size());
  if (i == 0) return {ALL, 0};
  if (i <= mods) return {ONE, i - 1};
  i -= 1 + mods;
  if (!mods) { if (i == 0) return {NONE, 0}; --i; }
#ifndef __ANDROID__
  if (i == 0) return {FOLDER, 0};
#endif
  return {RESTART, 0};
}
} // namespace

fs::path folder() {
  const char* named = std::getenv("FZGX_MODS");
  return named ? fs::path(named) : fs::path(data_folder()) / "mods";
}

void look() {
  take_old_list();
  std::map<std::string, std::string> about;
  if (const std::string file = about_mods(); !file.empty())
    for (const std::string& line : lines_of(file))
      if (const size_t tab = line.find('\t'); tab != std::string::npos) about[line.substr(0, tab)] = line.substr(tab + 1);
  s_mods.clear();
  std::error_code none;
  for (const fs::directory_entry& entry : fs::directory_iterator(folder(), none)) {
    std::string name = text_of(entry.path().filename());
    if (!entry.is_directory(none) || name.starts_with(".git") || name.starts_with(".Trash")) continue;
    const bool on = name[0] != '.';
    if (!on) name.erase(0, 1);
    s_mods.push_back({name, about[name], on});
  }
  std::sort(s_mods.begin(), s_mods.end(), [](const Mod& a, const Mod& b) { return small(a.name) < small(b.name); });
}

std::vector<std::string> names(bool used_only) {
  std::vector<std::string> out;
  for (const Mod& m : s_mods) if (m.on || !used_only) out.push_back(m.name);
  return out;
}

void started() { look(), s_used = chosen(); }

int count() {
#ifdef __ANDROID__
  constexpr int kActions = 1;
#else
  constexpr int kActions = 2;
#endif
  return 1 + std::max(int(s_mods.size()), 1) + kActions;
}

controls::Row row(int i) {
  const Place at = place(i);
  switch (at.what) {
  case ALL: {
    controls::Row r = settings::row(settings::MODS);
    r.title = "Use mods";
    r.help = "Off: the game as it is on the disc, whatever is chosen below. Counts from the next start on.";
    return r;
  }
  case ONE: {
    const Mod& m = s_mods[at.mod];
    std::string title = m.name;
    if (title.size() > 44) {
      size_t end = 42;
      while (end && (title[end] & 0xC0) == 0x80) --end;         // not through a letter
      title = title.substr(0, end) + "..";
    }
    controls::Row r{title, m.on ? "On" : "Off", m.about.empty() ? "New: the next start with mods on shows what it changes." : m.about, true, !settings::mods()};
    if (at.mod == 0) r.heading = "In the folder \"mods\"";
    return r;
  }
  case NONE: {
    controls::Row r{"No mods yet", "", "Put a folder for each mod into " + short_folder()};
    r.heading = "In the folder \"mods\"";
    return r;
  }
  case FOLDER: {
    controls::Row r{"Open the folder", "", short_folder()};
    r.heading = "";
    return r;
  }
  default: {
    const bool other = chosen() != s_used;
    controls::Row r{"Restart the game", other ? "to use the changes" : "", "The game starts again with the mods that are chosen now. What you have not saved is lost.", false, online::on()};
    if (online::on()) r.help = "Leave the online game first.";
#ifdef __ANDROID__
    r.heading = "";
#endif
    return r;
  }
  }
}

bool change(int i, int by) {
  const Place at = place(i);
  if (at.what == ALL) return settings::step(settings::MODS, by);
  if (at.what != ONE || !settings::mods()) return false;
  return rename_to(s_mods[at.mod], !s_mods[at.mod].on);
}

void press(int i) {
  switch (place(i).what) {
  case FOLDER: {
    std::string path = text_of(fs::absolute(folder())), url = "file://";
    if (path[0] != '/') url += '/';             // file:///C:/...
    for (const char c : path) {
      char code[4];
      if (c == '\\') url += '/';
      else if (std::isalnum(static_cast<unsigned char>(c)) || std::strchr("/:-_.~", c)) url += c;
      else std::snprintf(code, sizeof code, "%%%02X", static_cast<unsigned char>(c)), url += code;
    }
    if (!SDL_OpenURL(url.c_str())) std::fprintf(stderr, "%s: %s\n", url.c_str(), SDL_GetError());
    break;
  }
  case RESTART:
    if (online::on()) break;
    settings::save();
    online::restart(false);
    break;
  default: break;
  }
}
} // namespace mods
