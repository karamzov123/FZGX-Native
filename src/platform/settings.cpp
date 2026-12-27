// The settings: a text file of name=value lines in the folder of the saves, and a menu over the game.
#include "settings.hpp"
#include "controls.hpp"
#include "online.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <aurora/gfx.h>
#include <aurora/imgui.h>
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

namespace settings {
namespace {
struct Choice { const char* text; int value; };
struct Setting {
  const char* name;             // in the file
  const char* title;            // in the menu
  int value;                    // an index into choices
  bool restart;                 // counts from the next start on
  std::vector<Choice> choices;
};
enum { FULLSCREEN, SHAPE, SCALE, RATE, VSYNC, EDGES, ANISOTROPY, FILTER, VOLUME, SHOW_FPS, TEXTURES, MODS, UNLOCK, COUNT };
enum { SHAPE_WINDOW, SHAPE_4_3, SHAPE_16_9 };

Setting s_all[COUNT] = {
    {"fullscreen", "Fullscreen", 0, false, {{"Off", 0}, {"On", 1}}},
    {"shape", "Picture shape", 0, false, {{"Fill the window", SHAPE_WINDOW}, {"4:3", SHAPE_4_3}, {"16:9", SHAPE_16_9}}},
    {"scale", "Resolution", 0, false, {{"Window", 0}, {"1x (480p)", 1}, {"2x (960p)", 2}, {"3x (1440p)", 3}, {"4x (1920p)", 4}, {"6x (2880p)", 6}}},
    {"fps", "Frame rate", 1, false, {{"30", 30}, {"60", 60}, {"90", 90}, {"120", 120}, {"144", 144}, {"165", 165}, {"240", 240}, {"As the display", 0}}},
    {"vsync", "Vertical sync", 1, false, {{"Off", 0}, {"On", 1}}},
    {"smooth_edges", "Antialiasing", 0, false, {{"Off", 1}, {"On", 2}}},
    {"anisotropy", "Sharp textures at a distance", 4, true, {{"Off", 1}, {"2x", 2}, {"4x", 4}, {"8x", 8}, {"16x", 16}}},
    {"filter", "Screen filter", 0, false, {{"None", SAMPLER_BILINEAR}, {"Area scaling", SAMPLER_AREA}, {"Scanlines", SAMPLER_SCANLINES}, {"CRT", SAMPLER_CRT}}},
    {"volume", "Volume", 10, false, {{"0%", 0}, {"10%", 10}, {"20%", 20}, {"30%", 30}, {"40%", 40}, {"50%", 50}, {"60%", 60}, {"70%", 70}, {"80%", 80}, {"90%", 90}, {"100%", 100}}},
    {"show_fps", "Show the frame rate", 0, false, {{"Off", 0}, {"On", 1}}},
    {"textures", "Texture pack", 1, false, {{"Off", 0}, {"On", 1}}},
    {"mods", "Mods", 1, true, {{"Off", 0}, {"On", 1}}},
    {"unlock", "Unlock all", 0, false, {{"Off", 0}, {"On", 1}}},
};
std::string s_file;             // empty: do not save
std::string s_pack;             // the folder of the texture pack
bool s_open, s_wait_release, s_started;
int s_row;                      // the chosen one
bool s_controls;                // the page of the buttons; its last row leads back
int rows() { return s_controls ? controls::count() + 1 : COUNT + 2; }
u16 s_held;
Uint64 s_hint_until;

// Online, what the game itself notices is the same for everybody.
int value(int which) {
  if (online::on() && which == SHAPE) return SHAPE_16_9;
  if (online::on() && which == UNLOCK) return 1;
  return s_all[which].choices[s_all[which].value].value;
}

void set(const std::string& name, int wanted) {
  for (Setting& s : s_all)
    if (name == s.name)
      for (size_t i = 0; i < s.choices.size(); ++i)
        if (s.choices[i].value == wanted) s.value = int(i);
}

void read_pairs(const std::string& text) {
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = std::min(text.find_first_of(" \n", at), text.size()), equal = text.find('=', at);
    if (equal < end) set(text.substr(at, equal - at), std::atoi(text.c_str() + equal + 1));
    at = end + 1;
  }
}

void save() {
  if (s_file.empty()) return;
  const std::string fresh = s_file + ".new";
  if (FILE* f = std::fopen(fresh.c_str(), "w")) {
    for (int i = 0; i < COUNT; ++i) std::fprintf(f, "%s=%d\n", s_all[i].name, value(i));
    if (std::fclose(f) == 0) std::rename(fresh.c_str(), s_file.c_str());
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
      scale = std::max(scale, std::clamp(window, 1.f, 6.f) * float(value(EDGES)));
    }
  }
  VISetFrameBufferScale(scale);
}

void init_font(const AuroraWindowSize*) {
  ImFontConfig font;
  font.SizePixels = 26;         // drawn smaller or larger with the window
  ImGui::GetIO().Fonts->AddFontDefault(&font);
}

void open(bool on) {
  s_open = on;
  s_wait_release = true;
  if (on) s_row = 0;
  s_controls = false;
  controls::leave();
  s_hint_until = 0;
  if (!on) save();
}

int s_display_rate;             // 0: not known
bool too_many() { return s_display_rate > 0 && value(RATE) > std::max(s_display_rate, 60); }

void step(int which, int by) {
  Setting& s = s_all[which];
  const int count = int(s.choices.size());
  s.value = (s.value + by + count) % count;
  apply();
}

void turn_page(bool on) {
  s_controls = on;
  s_row = on ? 0 : COUNT;
}
void change(int i, int by) {
  if (s_controls ? i < controls::count() : i < COUNT) s_controls ? controls::change(i, by) : step(i, by);
}
void press(int i) {
  if (s_controls) i < controls::count() ? controls::press(i) : turn_page(false);
  else if (i == COUNT + 1) online::restart(!online::on());
  else i < COUNT ? step(i, 1) : turn_page(true);
}
} // namespace

extern "C" int port_everything_open() { return value(UNLOCK); }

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

void load(AuroraConfig& config) {
  if (!std::getenv("FZGX_HEADLESS")) {
    if (char* folder = SDL_GetPrefPath(nullptr, "fzgx")) s_file = std::string(folder) + "settings.txt", SDL_free(folder);
    if (FILE* f = std::fopen(s_file.c_str(), "r")) {
      char text[2048];
      read_pairs(std::string(text, std::fread(text, 1, sizeof text, f)));
      std::fclose(f);
    }
    s_hint_until = 1;
  } else {
    set("shape", SHAPE_4_3);
  }
  if (const char* text = std::getenv("FZGX_SET")) read_pairs(text), s_file.clear();
  config.vsync = value(VSYNC);
  config.maxTextureAnisotropy = value(ANISOTROPY);
  config.startFullscreen = value(FULLSCREEN);
  // FZGX_DUMP_TEXTURES=1 writes the game's textures to texture_dumps in the folder of the settings, with the names a pack has to use.
  config.allowTextureDumps = std::getenv("FZGX_DUMP_TEXTURES") != nullptr;
  if (char* folder = SDL_GetPrefPath(nullptr, "fzgx")) s_pack = std::string(folder) + "textures", SDL_free(folder);
  config.imGuiInitCallback = init_font;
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
  port_sound_volume(value(VOLUME) / 100.f);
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
  if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || controls::busy()) return;
  if (e.key.scancode == SDL_SCANCODE_F1 || (s_open && e.key.scancode == SDL_SCANCODE_ESCAPE)) open(!s_open);
  if (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT))) step(FULLSCREEN, 1), save();
}

// The window manager can change it too.
void follow_window() {
  if (value(EDGES) > 1) follow_size();
  if (aurora_get_window() && VIGetWindowFullscreen() != bool(value(FULLSCREEN)) && !s_open) s_all[FULLSCREEN].value = VIGetWindowFullscreen();
}

void pads(PADStatus* four) {
  u16 held = 0;
  int x = 0, y = 0;
  for (int i = 0; i < 4; ++i)
    if (four[i].err == PAD_ERR_NONE) {
      held |= four[i].button;
      if (std::abs(four[i].stickX) > 40) x = four[i].stickX;
      if (std::abs(four[i].stickY) > 40) y = four[i].stickY;
    }
  const u16 both = PAD_TRIGGER_Z | PAD_BUTTON_START;
  const bool opened = !controls::busy() && (held & both) == both && (s_held & both) != both;
  const u16 pressed = held & ~s_held;
  s_held = held;
  if (opened) open(!s_open);
  else if (s_open && (pressed & PAD_BUTTON_B) && !s_wait_release && !controls::busy()) {
    if (s_controls) turn_page(false);
    else open(false);
  }
  if (s_open) {
    if (y > 0) held |= PAD_BUTTON_UP;
    if (y < 0) held |= PAD_BUTTON_DOWN;
    if (x < 0) held |= PAD_BUTTON_LEFT;
    if (x > 0) held |= PAD_BUTTON_RIGHT;
    // the keyboard comes this way too: it is controller 1
    static u16 last;
    static Uint64 again;
    const u16 moves = PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT;
    u16 now = held & ~last;
    if (now) again = SDL_GetTicks() + 400;
    else if ((held & moves) && SDL_GetTicks() >= again) now = held & moves, again = SDL_GetTicks() + 120;
    last = held;
    s_row = std::min(s_row, rows() - 1);
    if (controls::busy()) {
      again = SDL_GetTicks() + 400;
    } else if (!s_wait_release) {
      if (now & PAD_BUTTON_UP) s_row = (s_row + rows() - 1) % rows();
      else if (now & PAD_BUTTON_DOWN) s_row = (s_row + 1) % rows();
      else if (now & PAD_BUTTON_LEFT) change(s_row, -1);
      else if (now & PAD_BUTTON_RIGHT) change(s_row, 1);
      else if (now & PAD_BUTTON_A) press(s_row);
    }
  }
  if (s_open || s_wait_release) {
    if (!s_open && !held && !x && !y) s_wait_release = false;
    if (s_open && !(held & (both | PAD_BUTTON_B))) s_wait_release = false;
    for (int i = 0; i < 4; ++i) {
      const s8 err = four[i].err;
      four[i] = {};
      four[i].err = err;
    }
  }
}

void draw() {
  if (!ImGui::GetCurrentContext() || !ImGui::GetFrameCount()) return;
  ImGuiIO& io = ImGui::GetIO();
  const ImVec2 size = io.DisplaySize;
  const float unit = size.y / 720.f;    // 1 on a window of 720 lines
  io.FontGlobalScale = unit * 0.75f;
  if (s_hint_until == 1) s_hint_until = SDL_GetTicks() + 8000;
  const ImGuiWindowFlags plain = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize;
  if (value(SHOW_FPS)) {
    ImGui::SetNextWindowPos({size.x - 8 * unit, 8 * unit}, 0, {1, 0});
    ImGui::SetNextWindowBgAlpha(0.5f);
    ImGui::Begin("fps", nullptr, plain);
    ImGui::Text("%.0f", aurora_get_fps());
    ImGui::End();
  }
  if (SDL_GetTicks() < s_hint_until && !s_open) {
    ImGui::SetNextWindowPos({size.x / 2, size.y - 8 * unit}, 0, {0.5f, 1});
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("hint", nullptr, plain);
    ImGui::TextUnformatted("Settings: F1, or Z and Start");
    ImGui::End();
  }
  controls::update();
  online::draw();
  if (!s_open) return;

  ImGui::SetNextWindowPos({size.x / 2, size.y / 2}, 0, {0.5f, 0.5f});
  ImGui::SetNextWindowSize({620 * unit, 0});
  ImGui::SetNextWindowBgAlpha(0.92f);
  ImGui::SetNextWindowFocus();
  ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
  const float right = ImGui::GetContentRegionMax().x;
  for (int i = 0; i < rows(); ++i) {
    controls::Row row{"Buttons and sticks", ">"};
    if (s_controls) row = i < controls::count() ? controls::row(i) : controls::Row{"Back", ""};
    else if (i == COUNT + 1) row = {online::on() ? "Leave the online game" : "Play online", ">"};
    else if (i < COUNT) row = {s_all[i].title, std::string("< ") + s_all[i].choices[s_all[i].value].text + " >" + (i == RATE && too_many() ? " *" : "")};
    const bool clicked = ImGui::Selectable(("##" + std::to_string(i)).c_str(), i == s_row, ImGuiSelectableFlags_AllowOverlap);
    ImGui::SameLine(8 * unit);
    ImGui::TextUnformatted(row.title.c_str());
    ImGui::SameLine(right - ImGui::CalcTextSize(row.text.c_str()).x);
    ImGui::TextUnformatted(row.text.c_str());
    if (clicked && !controls::busy()) {
      press(s_row = i);
      break;                    // the rows may be others now
    }
  }
  ImGui::Separator();
  ImGui::PushTextWrapPos();
  if (s_controls) ImGui::TextDisabled("A: choose a new button for the row. Esc: keep the old one.");
  else ImGui::TextDisabled("Up, down: choose. Left, right: change. B or Esc: close. Sharp textures and mods count from the next start on. "
                           "\"Unlock all\" does not change your save.");
  if (!s_controls && too_many()) ImGui::Text("* Your display shows %d pictures a second: more only cost speed.", s_display_rate);
  ImGui::PopTextWrapPos();
  ImGui::End();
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
