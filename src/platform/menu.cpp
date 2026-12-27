#include "menu.hpp"
#include "controls.hpp"
#include "online.hpp"
#include "settings.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <aurora/gfx.h>
#include <aurora/imgui.h>
#include <cmath>
#include <string>
#include <vector>

#include "../../extern/fzgx/include/game/sound_id.h"
#include "menu_font.h"          // made by CMake: kFont, Roboto Medium

extern "C" void port_menu_sound(u32 command);

namespace menu {
namespace {
enum Page { PICTURE, SPEED, GAME, CONTROLS, ONLINE, PAGES };
const char* const kNames[PAGES] = {"PICTURE", "SPEED", "GAME", "CONTROLS", "ONLINE"};
const std::vector<settings::Id> kSettings[PAGES] = {
    {settings::FULLSCREEN, settings::SHAPE, settings::SCALE, settings::EDGES, settings::ANISOTROPY, settings::FILTER, settings::TEXTURES},
    {settings::RATE, settings::VSYNC, settings::SHOW_FPS},
    {settings::VOLUME, settings::UNLOCK, settings::MODS},
};

bool s_open;
bool s_wait_release;            // what opened or closed the menu is still held
int s_page, s_rows[PAGES];      // the chosen row of each page
Uint64 s_hint_until;

// The game's own menu sounds. Online every PC has to do the same, and only this one has the menu open.
void play(u32 sound) { if (!online::on()) port_menu_sound(sound); }

int count() {
  if (s_page == CONTROLS) return controls::count();
  return s_page == ONLINE ? 1 : int(kSettings[s_page].size());
}
controls::Row row(int i) {
  if (s_page == CONTROLS) return controls::row(i);
  if (s_page == ONLINE)
    return online::on() ? controls::Row{"Leave the online game", "", "The game starts again, offline."}
                        : controls::Row{"Play online", "", "VS Battle with one to three friends. The game starts again: save first."};
  return settings::row(kSettings[s_page][i]);
}
bool change(int i, int by) {
  if (s_page == CONTROLS) return controls::change(i, by);
  return s_page != ONLINE && settings::step(kSettings[s_page][i], by);
}

void open(bool on) {
  s_open = on;
  s_wait_release = true;
  s_hint_until = 0;
  controls::leave();
  play(on ? SE_WINDOW_OPEN : SE_MENU_CANCEL);
  if (!on) settings::save();
}
void turn_page(int page) {
  s_page = (page + PAGES) % PAGES;
  play(SE_MENU_MOVE);
}
void move(int by) {
  s_rows[s_page] = (s_rows[s_page] + by + count()) % count();
  play(SE_MENU_MOVE);
}
void turn(int by) { if (change(s_rows[s_page], by)) play(SE_MENU_MOVE); }
void press() {
  const int i = s_rows[s_page];
  if (s_page == ONLINE) settings::save(), online::restart(!online::on());
  if (row(i).choice) return turn(1);
  play(SE_MENU_DECIDE);
  controls::press(i);
}

// ---- drawing: in units of 1/720 of the window's height, from the panel's corner ----
constexpr float kWidth = 880, kHeight = 580, kTop = 124, kRow = 38, kList = 9 * kRow, kEdge = 28;
constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255), kDim = IM_COL32(150, 170, 200, 255), kCyan = IM_COL32(90, 225, 255, 255),
                kYellow = IM_COL32(255, 214, 70, 255), kNone = IM_COL32(0, 120, 190, 0);
struct Canvas {
  ImDrawList* list;
  ImVec2 corner;
  float unit;
  ImVec2 at(float x, float y) const { return {corner.x + x * unit, corner.y + y * unit}; }
  float width(const std::string& text, float size) const { return ImGui::GetFont()->CalcTextSizeA(size * unit, 1e6f, 0, text.c_str()).x / unit; }
  // side: 0 starts at x, 0.5 is centered on it, 1 ends there; y is the middle
  void text(float x, float y, float size, ImU32 color, const std::string& text, float side = 0) const {
    list->AddText(ImGui::GetFont(), size * unit, at(x - width(text, size) * side, y - size / 2), color, text.c_str());
  }
  void slanted(float x, float y, float w, float h, ImU32 color) const {
    const float lean = h * 0.35f;
    list->AddQuadFilled(at(x + lean, y), at(x + w, y), at(x + w - lean, y + h), at(x, y + h), color);
  }
  void arrow(float x, float y, float way, ImU32 color) const {
    const ImVec2 tip = at(x + 5 * way, y), up = at(x - 4 * way, y - 7), down = at(x - 4 * way, y + 7);
    way > 0 ? list->AddTriangleFilled(up, tip, down, color) : list->AddTriangleFilled(tip, up, down, color);
  }
  bool clicked(const char* name, float x, float y, float w, float h) const {
    ImGui::SetCursorScreenPos(at(x, y));
    return ImGui::InvisibleButton(name, {w * unit, h * unit}) && !controls::busy();
  }
};

// A button as it looks on the console's controller, or the key that stands for it. Returns the width.
float button(const Canvas& c, float x, float y, u16 which) {
  const std::string key = controls::key_for(which);
  const char* const letter = which == PAD_BUTTON_A ? "A" : which == PAD_BUTTON_B ? "B" : which == PAD_TRIGGER_L ? "L" : "R";
  if (key.empty() && (which == PAD_BUTTON_A || which == PAD_BUTTON_B)) {
    c.list->AddCircleFilled(c.at(x + 12, y), 12 * c.unit, which == PAD_BUTTON_A ? IM_COL32(0, 160, 130, 255) : IM_COL32(205, 40, 50, 255), 32);
    c.text(x + 12, y, 18, kWhite, letter, 0.5f);
    return 24;
  }
  const std::string text = key.empty() ? letter : key;
  const float w = std::max(26.f, c.width(text, 17) + 14);
  c.list->AddRectFilled(c.at(x, y - 12), c.at(x + w, y + 12), IM_COL32(95, 108, 135, 255), 6 * c.unit);
  c.text(x + w / 2, y, 17, kWhite, text, 0.5f);
  return w;
}

void draw_tabs(const Canvas& c) {
  const float from = 78, each = (kWidth - 2 * from) / PAGES, y = 66, h = 36;
  button(c, kEdge, y + h / 2, PAD_TRIGGER_L);
  const std::string right = controls::key_for(PAD_TRIGGER_R);
  button(c, kWidth - kEdge - std::max(26.f, right.empty() ? 0 : c.width(right, 17) + 14), y + h / 2, PAD_TRIGGER_R);
  for (int i = 0; i < PAGES; ++i) {
    const float x = from + each * i;
    c.slanted(x, y, each - 2, h, i == s_page ? IM_COL32(0, 150, 200, 255) : IM_COL32(34, 52, 92, 255));
    c.text(x + each / 2, y + h / 2, 19, i == s_page ? kWhite : kDim, kNames[i], 0.5f);
    if (c.clicked(kNames[i], x, y, each, h) && i != s_page) turn_page(i);
  }
}

void draw_value(const Canvas& c, const controls::Row& r, float y, bool chosen) {
  const float right = kWidth - kEdge - 16, middle = right - 150;
  const ImU32 color = r.locked ? kDim : chosen ? kYellow : kWhite;
  if (!r.choice) return c.text(middle, y, 21, color, r.text, 0.5f);
  if (chosen && !r.locked) c.arrow(right - 292, y, -1, kYellow), c.arrow(right - 8, y, 1, kYellow);
  if (r.level < 0) return c.text(middle, y, 21, color, r.text, 0.5f);
  const float from = middle - 118, to = middle + 62;
  c.list->AddRectFilled(c.at(from, y - 5), c.at(to, y + 5), IM_COL32(10, 16, 34, 255), 5 * c.unit);
  if (r.level > 0) c.list->AddRectFilled(c.at(from, y - 5), c.at(from + (to - from) * std::min(r.level, 1.f), y + 5), chosen ? kYellow : kCyan, 5 * c.unit);
  c.text(middle + 124, y, 21, color, r.text, 1);
}

void draw_rows(const Canvas& c) {
  static float scroll, bar;     // where the list and the highlight are: they glide to where they should be
  static int last_page = -1;
  int& chosen = s_rows[s_page];
  chosen = std::clamp(chosen, 0, count() - 1);
  std::vector<controls::Row> rows;
  std::vector<float> places;    // a heading takes a place too
  float end = 0;
  for (int i = 0; i < count(); ++i) {
    rows.push_back(row(i));
    if (rows[i].heading) end += kRow;
    places.push_back(end), end += kRow;
  }
  const float above = rows[chosen].heading ? kRow : 0;
  static float wanted;
  if (last_page != s_page) wanted = 0;
  wanted = std::clamp(wanted, places[chosen] + kRow - kList, places[chosen] - above);
  wanted = std::clamp(wanted, 0.f, std::max(0.f, end - kList));
  const float part = last_page != s_page ? 1 : std::min(1.f, ImGui::GetIO().DeltaTime * 22);
  scroll += (wanted - scroll) * part, bar += (places[chosen] - bar) * part;
  last_page = s_page;

  c.list->PushClipRect(c.at(0, kTop), c.at(kWidth, kTop + kList), true);
  const float y = kTop - scroll;
  c.list->AddRectFilledMultiColor(c.at(kEdge, y + bar + 1), c.at(kWidth - kEdge, y + bar + kRow - 1), IM_COL32(0, 130, 200, 235),
      IM_COL32(0, 130, 200, 70), IM_COL32(0, 130, 200, 70), IM_COL32(0, 130, 200, 235));
  c.list->AddRectFilled(c.at(kEdge, y + bar + 1), c.at(kEdge + 5, y + bar + kRow - 1), kYellow);
  int click = -1, by = 0;
  for (int i = 0; i < int(rows.size()); ++i) {
    const float top = y + places[i], middle = top + kRow / 2;
    if (rows[i].heading) {
      c.text(kEdge + 4, middle - kRow + 3, 16, kCyan, rows[i].heading);
      c.list->AddLine(c.at(kEdge + 4, middle - kRow + 15), c.at(kWidth - kEdge, middle - kRow + 15), IM_COL32(90, 225, 255, 70), c.unit);
    }
    if (top + kRow <= kTop || top >= kTop + kList) continue;
    c.text(kEdge + 18, middle, 21, rows[i].locked ? kDim : kWhite, rows[i].title);
    draw_value(c, rows[i], middle, i == chosen);
    const float seen = std::max(top, kTop), left = std::min(top + kRow, kTop + kList) - seen;
    if (c.clicked(("row" + std::to_string(i)).c_str(), kEdge, seen, kWidth - 2 * kEdge, left)) {
      click = i;
      by = ImGui::GetIO().MousePos.x < c.at(kWidth - kEdge - 166, 0).x && ImGui::GetIO().MousePos.x > c.at(kWidth - kEdge - 330, 0).x ? -1 : 1;
    }
  }
  c.list->PopClipRect();
  if (end > kList) {            // how far down the list this is
    const float size = kList * kList / end, from = kTop + (kList - size) * scroll / (end - kList);
    c.list->AddRectFilled(c.at(kWidth - 16, kTop), c.at(kWidth - 11, kTop + kList), IM_COL32(34, 52, 92, 255), 3 * c.unit);
    c.list->AddRectFilled(c.at(kWidth - 16, from), c.at(kWidth - 11, from + size), kCyan, 3 * c.unit);
  }
  const std::string help = rows[chosen].help;
  if (click >= 0) chosen = click, rows[click].choice ? turn(by) : press();

  const float line = kTop + kList + 12;
  c.list->AddRectFilledMultiColor(c.at(kEdge, line), c.at(kWidth - kEdge, line + 2), kCyan, kNone, kNone, kCyan);
  c.list->AddText(ImGui::GetFont(), 18 * c.unit, c.at(kEdge + 4, line + 12), IM_COL32(205, 220, 240, 255), help.c_str(), nullptr, (kWidth - 2 * kEdge - 8) * c.unit);
}

void draw_footer(const Canvas& c) {
  const float y = kHeight - 26;
  float x = kEdge + 4;
  const auto hint = [&](const char* text) { c.text(x + 8, y, 17, kDim, text), x += c.width(text, 17) + 34; };
  if (controls::waiting()) {
    c.text(x, y, 17, kYellow, "Press the new button now. Esc, or waiting, keeps the old one.");
    return;
  }
  const controls::Row r = row(s_rows[s_page]);
  if (r.choice && !r.locked) {
    c.arrow(x + 5, y, -1, kWhite), c.arrow(x + 21, y, 1, kWhite), x += 28;
    hint("Change");
  } else if (!r.choice) {
    x += button(c, x, y, PAD_BUTTON_A);
    hint("Choose");
  }
  x += button(c, x, y, PAD_BUTTON_B);
  hint("Close");
}

void draw_note(const char* name, ImVec2 place, ImVec2 side, const char* text) {
  ImGui::SetNextWindowPos(place, 0, side);
  ImGui::SetNextWindowBgAlpha(0.6f);
  ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings |
                                  ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::TextUnformatted(text);
  ImGui::End();
}
} // namespace

void load_font(const AuroraWindowSize* size) {
  ImFontConfig font;
  font.FontDataOwnedByAtlas = false;
  const float lines = size && size->native_fb_height ? float(size->native_fb_height) : 720.f;
  // Drawn smaller or larger when the window changes.
  ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kFont), int(sizeof kFont), std::clamp(lines / 720.f, 1.f, 3.f) * 22.f, &font);
}
void text_size(float pixels) { ImGui::GetIO().FontGlobalScale = pixels / ImGui::GetFont()->FontSize; }
void show_hint() { s_hint_until = 1; }
bool is_open() { return s_open; }

void event(const SDL_Event& e) {
  if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || controls::busy()) return;
  if (e.key.scancode == SDL_SCANCODE_F1 || (s_open && e.key.scancode == SDL_SCANCODE_ESCAPE)) open(!s_open);
}

void pads(PADStatus* four) {
  constexpr u16 kMoves = PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT, kBoth = PAD_TRIGGER_Z | PAD_BUTTON_START;
  static u16 last;
  static Uint64 again;          // when a held direction counts once more
  u16 held = 0;                 // the keyboard comes this way too: it is controller 1
  for (int i = 0; i < 4; ++i) {
    const PADStatus& p = four[i];
    if (p.err != PAD_ERR_NONE) continue;
    held |= p.button;
    if (p.stickY > 40) held |= PAD_BUTTON_UP;
    if (p.stickY < -40) held |= PAD_BUTTON_DOWN;
    if (p.stickX < -40) held |= PAD_BUTTON_LEFT;
    if (p.stickX > 40) held |= PAD_BUTTON_RIGHT;
    if (p.triggerLeft > 100) held |= PAD_TRIGGER_L;
    if (p.triggerRight > 100) held |= PAD_TRIGGER_R;
  }
  u16 now = held & ~last;
  if (now) again = SDL_GetTicks() + 400;
  else if ((held & kMoves) && SDL_GetTicks() >= again) now = held & kMoves, again = SDL_GetTicks() + 110;
  const bool both = (held & kBoth) == kBoth && (last & kBoth) != kBoth;
  last = held;
  if (controls::busy()) {
    again = SDL_GetTicks() + 400;
  } else if (both) {
    open(!s_open);
  } else if (s_open && !s_wait_release) {
    if (now & PAD_BUTTON_B) open(false);
    else if (now & PAD_TRIGGER_L) turn_page(s_page - 1);
    else if (now & PAD_TRIGGER_R) turn_page(s_page + 1);
    else if (now & PAD_BUTTON_UP) move(-1);
    else if (now & PAD_BUTTON_DOWN) move(1);
    else if (now & PAD_BUTTON_LEFT) turn(-1);
    else if (now & PAD_BUTTON_RIGHT) turn(1);
    else if (now & (PAD_BUTTON_A | PAD_BUTTON_START) && !(held & PAD_TRIGGER_Z)) press();
  }
  if (!s_open && !s_wait_release) return;
  if (!held) s_wait_release = false;
  for (int i = 0; i < 4; ++i) {
    const s8 err = four[i].err;
    four[i] = {};
    four[i].err = err;
  }
}

void draw() {
  if (!ImGui::GetCurrentContext() || !ImGui::GetFrameCount()) return;
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  const float unit = std::min(size.y / 720.f, size.x / 920.f);
  text_size(19.5f * unit);
  if (s_hint_until == 1) s_hint_until = SDL_GetTicks() + 8000;
  if (settings::show_fps()) draw_note("fps", {size.x - 8 * unit, 8 * unit}, {1, 0}, std::to_string(std::lround(aurora_get_fps())).c_str());
  if (SDL_GetTicks() < s_hint_until && !s_open) draw_note("hint", {size.x / 2, size.y - 8 * unit}, {0.5f, 1}, "Settings: F1, or Z and Start");
  controls::update();
  online::draw();
  if (!s_open) return;

  const ImVec2 corner{(size.x - kWidth * unit) / 2, (size.y - kHeight * unit) / 2};
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize(size);
  ImGui::SetNextWindowFocus();
  ImGui::Begin("menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
  const Canvas c{ImGui::GetWindowDrawList(), corner, unit};
  c.list->AddRectFilled({0, 0}, size, IM_COL32(0, 0, 0, 110));
  c.list->AddRectFilledMultiColor(c.at(0, 0), c.at(kWidth, kHeight), IM_COL32(24, 40, 84, 245), IM_COL32(24, 40, 84, 245), IM_COL32(8, 13, 32, 245), IM_COL32(8, 13, 32, 245));
  c.list->AddRect(c.at(0, 0), c.at(kWidth, kHeight), IM_COL32(125, 145, 175, 255), 0, 0, 3 * unit);
  c.text(kEdge, 34, 30, kWhite, "SETTINGS");
  draw_tabs(c);
  draw_rows(c);
  draw_footer(c);
  ImGui::End();
}
} // namespace menu
