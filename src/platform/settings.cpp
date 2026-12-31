// The settings: a text file of name=value lines in the folder of the saves. menu.cpp shows them.
#include "first_start.hpp"
#include "settings.hpp"
#include "menu.hpp"
#include "host.h"
#include "online.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <aurora/gfx.h>
#include <dolphin/gx.h>
#include <aurora/texture.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dolphin/gx/GXAurora.h>
#include <dolphin/vi.h>
#include <filesystem>
#include <string>
#include <vector>

extern "C" void port_sound_volume(float volume);
extern "C" void port_sound_low_latency(int how);
extern "C" void port_sound_mix_volume(float music, float sfx);

namespace settings {
namespace {
struct Choice { const char* text; int value; };
struct Setting {
  const char* name;             // in the file
  const char* title;            // in the menu
  int value;                    // an index into choices
  std::vector<Choice> choices;
  const char* help;
};
enum { SHAPE_WINDOW, SHAPE_4_3, SHAPE_16_9 };
const std::vector<Choice> kSwitch = {{"Off", 0}, {"On", 1}};

Setting s_all[COUNT] = {
    {"fullscreen", "Fullscreen", 0, kSwitch, "F11 does the same."},
    {"shape", "Picture shape", 0, {{"Fill the window", SHAPE_WINDOW}, {"4:3", SHAPE_4_3}, {"16:9", SHAPE_16_9}},
        "16:9 is the game's own wide mode. A wider window can show more at the sides."},
    {"scale", "Resolution", 0, {{"Window", 0}, {"1x (480p)", 1}, {"2x (960p)", 2}, {"3x (1440p)", 3}, {"4x (1920p)", 4}, {"6x (2880p)", 6}},
        "How finely the game draws. More than the window has looks smoother and costs speed."},
    {"fps", "Frame rate", 1, {{"30 fps", 30}, {"60 fps", 60}, {"90 fps", 90}, {"120 fps", 120}, {"144 fps", 144}, {"165 fps", 165}, {"240 fps", 240}, {"As the display", 0}},
        "The game itself always runs at 60 steps a second. Above that, the frames in between are added."},
    {"vsync", "Vertical sync", 1, kSwitch, "Stops the picture from tearing. The display's rate is then the limit."},
    {"smooth_edges", "Antialiasing", 0, {{"Off", 1}, {"On", 2}}, "Smooth edges. Draws at least four times the window's pixels."},
    {"anisotropy", "Distant textures", 4, {{"Off", 1}, {"2x", 2}, {"4x", 4}, {"8x", 8}, {"16x", 16}},
        "How sharp the road stays far ahead. Counts from the next start on."},
    {"filter", "Screen filter", 0, {{"None", SAMPLER_BILINEAR}, {"Area scaling", SAMPLER_AREA}, {"Scanlines", SAMPLER_SCANLINES}, {"CRT", SAMPLER_CRT}},
        "Scanlines and CRT look like an old television."},
    {"volume", "Volume", 10, {{"0%", 0}, {"10%", 10}, {"20%", 20}, {"30%", 30}, {"40%", 40}, {"50%", 50}, {"60%", 60}, {"70%", 70}, {"80%", 80}, {"90%", 90}, {"100%", 100}},
        "Master volume for music and effects."},
    {"music_volume", "Music volume", 10, {{"0%", 0}, {"10%", 10}, {"20%", 20}, {"30%", 30}, {"40%", 40}, {"50%", 50}, {"60%", 60}, {"70%", 70}, {"80%", 80}, {"90%", 90}, {"100%", 100}},
        "Streamed course and menu music."},
    {"sfx_volume", "Effects volume", 10, {{"0%", 0}, {"10%", 10}, {"20%", 20}, {"30%", 30}, {"40%", 40}, {"50%", 50}, {"60%", 60}, {"70%", 70}, {"80%", 80}, {"90%", 90}, {"100%", 100}},
        "Engine, boosts, menu and announcer sounds."},
    {"low_latency", "Low latency sound", 1, {{"Off", 0}, {"On", 1}, {"Direct", 2}},
        "Off: if the sound crackles; it comes later. Direct: the fastest, but thin on some devices."},
    {"show_fps", "Show the frame rate", 0, kSwitch, "In the corner of the screen."},
    {"textures", "Texture pack", 1, kSwitch, "Uses the pictures in the folder \"textures\", beside the settings."},
    {"mods", "Mods", 1, kSwitch, "Uses the folders in \"mods\", beside the settings. Counts from the next start on."},
    {"unlock", "Unlock all", 0, kSwitch, "Every cup, course, machine, part (including Gold Parts), remix and Story chapter. Your save is not changed."},
    {"cpu_pilot", "CPU pilot", 0, kSwitch, "Hands your machine to the computer driver in races (offline only)."},
    {"touch", "On-screen buttons", 0, {{"Automatic", TOUCH_AUTOMATIC}, {"Always", TOUCH_ON}, {"Never", TOUCH_OFF}},
        "Automatic: a touch shows them, a real controller hides them. A touch always shows the button for this menu."},
    {"region", "Game version", 0, {{"USA", 0}, {"Europe", 1}, {"Japan", 2}},
        "Counts from the next start on, which asks for your disc image if that version is not there yet."},
};
std::string s_file;             // empty: do not save
bool s_region_known;            // the file or the player says which
std::string s_pack;             // the folder of the texture pack
// Online, what the game itself notices is the same for everybody.
bool same_for_all(int which) { return online::on() && (which == SHAPE || which == UNLOCK || which == CPU_PILOT); }
int chosen(int which) { return s_all[which].choices[s_all[which].value].value; }
#ifdef __ANDROID__
constexpr bool kAlwaysFull = true;      // no window there
#else
constexpr bool kAlwaysFull = false;
#endif
int value(int which) {
  if (which == FULLSCREEN && kAlwaysFull) return 1;
  if (!same_for_all(which)) return chosen(which);
  return which == SHAPE ? SHAPE_16_9 : which == CPU_PILOT ? 0 : 1;
}

void set(const std::string& name, int wanted) {
  for (Setting& s : s_all)
    if (name == s.name)
      for (size_t i = 0; i < s.choices.size(); ++i)
        if (s.choices[i].value == wanted) s.value = int(i), s_region_known |= &s == &s_all[REGION];
}

void read_pairs(const std::string& text) {
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = std::min(text.find_first_of(" \n", at), text.size()), equal = text.find('=', at);
    if (equal < end) set(text.substr(at, equal - at), std::atoi(text.c_str() + equal + 1));
    at = end + 1;
  }
}

float window_aspect() {
  const AuroraWindowSize size = aurora_get_window_size();
  return size.native_fb_width && size.native_fb_height ? float(size.native_fb_width) / float(size.native_fb_height) : 4.f / 3.f;
}

// Aurora's own antialiasing cannot be used: with it, the game could not ask whether something is in front of the sun. The picture is
// drawn at least twice as large as the window instead, and made smaller for it.
void follow_size() {
  float scale = float(value(SCALE));
  if (value(EDGES) > 1) {
    {
      const AuroraWindowSize size = aurora_get_window_size();
      const float across = value(SHAPE) == SHAPE_4_3 ? 4.f / 3.f : value(SHAPE) == SHAPE_16_9 ? 16.f / 9.f : window_aspect();
      const float window = std::min(float(size.native_fb_height), size.native_fb_width / across) / 448.f;
      scale = std::min(6.f, std::max(scale, std::clamp(window, 1.f, 6.f) * float(value(EDGES))));
    }
  }
  VISetFrameBufferScale(scale);
}

int s_display_rate;             // 0: not known
bool too_many() { return s_display_rate > 0 && value(RATE) > std::max(s_display_rate, 60); }
} // namespace

void save() {
  if (s_file.empty()) return;
  const std::string fresh = s_file + ".new";
  if (FILE* f = std::fopen(fresh.c_str(), "w")) {
    for (int i = 0; i < COUNT; ++i) std::fprintf(f, "%s=%d\n", s_all[i].name, chosen(i));
    if (std::fclose(f) == 0) host_replace(fresh.c_str(), s_file.c_str());      // rename() replaces nothing on Windows
  }
}

controls::Row row(Id which) {
  const Setting& s = s_all[which];
  if (same_for_all(which)) return {s.title, which == SHAPE ? "16:9" : which == CPU_PILOT ? "Off" : "On", "The same for everybody online.", true, true};
  controls::Row out{s.title, s.choices[s.value].text, s.help, true};
  if (which == RATE && too_many()) out.help = "Your display shows " + std::to_string(s_display_rate) + " frames a second: more only cost speed.";
  return out;
}

bool step(Id which, int by) {
  if (same_for_all(which)) return false;
  Setting& s = s_all[which];
  const int count = int(s.choices.size()), before = s.value;
  const bool clamped = which == VOLUME || which == MUSIC_VOLUME || which == SFX_VOLUME;
  s.value = clamped ? std::clamp(s.value + by, 0, count - 1) : (s.value + by + count) % count;
  apply();
  return s.value != before;
}

int touch_buttons() { return value(TOUCH); }
bool show_fps() { return value(SHOW_FPS); }

extern "C" int port_everything_open() { return value(UNLOCK); }
extern "C" int port_cpu_pilot() { return value(CPU_PILOT); }

// The language a new save of the European game starts with, in the numbers of game/language.h; the game has its own setting for it.
extern "C" int port_language() {
  static const char* const names[] = {"en", "de", "fr", "es", "it"};
  int count = 0, found = 0;
  if (online::on()) return 0;
  if (SDL_Locale** wanted = SDL_GetPreferredLocales(&count)) {
    for (int i = count; i-- > 0;)       // the first one known counts
      for (int k = 0; k < 5; ++k)
        if (!std::strcmp(wanted[i]->language, names[k])) found = k;
    SDL_free(wanted);
  }
  return found;
}

void read() {
  if (!std::getenv("FZGX_HEADLESS")) {
    s_file = data_folder() + "settings.txt";
    if (FILE* f = std::fopen(s_file.c_str(), "r")) {
      char text[2048];
      read_pairs(std::string(text, std::fread(text, 1, sizeof text, f)));
      std::fclose(f);
    }
    menu::show_hint();
  } else {
    set("shape", SHAPE_4_3);
  }
  if (const char* text = std::getenv("FZGX_SET")) read_pairs(text), s_file.clear();
}
int region() { return s_region_known ? chosen(REGION) : -1; }
void set_region(int which) {
  if (region() == which) return;
  set("region", which);
  save();
}

void load(AuroraConfig& config) {
  config.vsync = value(VSYNC);
  config.maxTextureAnisotropy = value(ANISOTROPY);
  config.startFullscreen = value(FULLSCREEN);
  // FZGX_DUMP_TEXTURES=1 writes the game's textures to texture_dumps in the folder of the settings, with the names a pack has to use.
  config.allowTextureDumps = std::getenv("FZGX_DUMP_TEXTURES") != nullptr;
  s_pack = data_folder() + "textures";
  config.imGuiInitCallback = menu::load_font;
}

void apply() {
  switch (value(SHAPE)) {
  case SHAPE_4_3: VILockAspectRatio(4, 3); break;
  case SHAPE_16_9: VILockAspectRatio(16, 9); break;
  default: VIUnlockAspectRatio();
  }
  AuroraSetViewportPolicy(value(SHAPE) == SHAPE_WINDOW ? AURORA_VIEWPORT_STRETCH : AURORA_VIEWPORT_FIT);
  follow_size();
  aurora_set_resampler(AuroraSampler(value(FILTER)));
  port_sound_low_latency(value(LOW_LATENCY));
  port_sound_volume(value(VOLUME) / 100.f);
  port_sound_mix_volume(value(MUSIC_VOLUME) / 100.f, value(SFX_VOLUME) / 100.f);
  if (aurora_get_window() && VIGetWindowFullscreen() != bool(value(FULLSCREEN))) VISetWindowFullscreen(value(FULLSCREEN));
  static int pack = 0;
  static aurora::texture::ReplacementGroup textures;
  if (pack != value(TEXTURES)) {
    pack = value(TEXTURES);
    std::error_code none;
    if (!pack) aurora::texture::unregister_replacements(textures), textures = {};
    else if (std::filesystem::is_directory(s_pack, none)) textures = aurora::texture::load_replacement_directory(s_pack);
  }
  static int vsync = -1;
  if (vsync != value(VSYNC)) aurora_enable_vsync(vsync = value(VSYNC));
}

bool mods() { return value(MODS); }

int frame_rate() {
  int rate = value(RATE);
  int& display = s_display_rate;
  static Uint64 asked;
  if (aurora_get_window() && (!asked || SDL_GetTicks() - asked > 1000)) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(aurora_get_window()));
    display = mode ? int(std::lround(mode->refresh_rate)) : 0;
    asked = SDL_GetTicks();
  }
  if (rate == 0) rate = display > 0 ? display : 60;
  // With vertical sync, more pictures than the display takes would hold up the game.
  if (value(VSYNC) && display > 0) rate = std::min(rate, std::max(display, 60));
  return rate;
}

void event(const SDL_Event& e) {
  if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat) return;
  if (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT))) step(FULLSCREEN, 1), save();
}

// The window manager can change it too.
void follow_window() {
  if (value(EDGES) > 1) follow_size();
  if (!kAlwaysFull && aurora_get_window() && VIGetWindowFullscreen() != bool(value(FULLSCREEN)) && !menu::is_open()) s_all[FULLSCREEN].value = VIGetWindowFullscreen();
}
} // namespace settings

extern "C" {
// The game's wide mode is drawn for 16:9. A wider window shows more at the sides, and what keeps its shape is narrowed to match.
float port_get_aspect_ratio() {
  switch (settings::value(settings::SHAPE)) {
  case settings::SHAPE_4_3: return 4.f / 3.f;
  case settings::SHAPE_16_9: return 16.f / 9.f;
  default: return std::clamp(settings::window_aspect(), 1.f, 4.f);
  }
}
s8 port_screen_is_wide() { return port_get_aspect_ratio() > 1.5f; }
float port_sprite_wide_scale() { return 4.f / 3.f / port_get_aspect_ratio(); }
}
