#include "menu.hpp"
#include "controls.hpp"
#include "machines.hpp"
#include "mods.hpp"
#include "online.hpp"
#include "settings.hpp"
#include "touch.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <aurora/gfx.h>
#include <aurora/imgui.h>
#include <cmath>
#include <string>
#include <vector>

#include "../../extern/fzgx/include/game/sound_id.h"

extern "C" void port_menu_sound(u32 command);
extern "C" void port_quit();
extern "C" int mode_ax_ready();
extern "C" void mode_ax_request(int on);

namespace menu {
namespace {
enum Page { PICTURE, SPEED, GAME, MACHINES, MODS, CONTROLS, ONLINE, PAGES };
const char* const kNames[PAGES] = {"Picture", "Speed", "Game", "Machines", "Mods", "Controls", "Online"};
const std::vector<settings::Id> kSettings[PAGES] = {
#ifdef __ANDROID__
    {settings::SHAPE,
#else
    {settings::FULLSCREEN, settings::SHAPE,
#endif
     settings::SCALE, settings::EDGES, settings::ANISOTROPY, settings::FILTER, settings::TEXTURES},
    {settings::RATE, settings::VSYNC, settings::SHOW_FPS},
    {settings::VOLUME, settings::MUSIC_VOLUME, settings::SFX_VOLUME,
#ifdef __ANDROID__
     settings::LOW_LATENCY,
#endif
     settings::UNLOCK, settings::CPU_PILOT,
#ifdef __ANDROID__
     settings::REGION,
#endif
     settings::TOUCH},
};

#ifdef __ANDROID__
constexpr const char* kHint = "Settings: Z and Start. Touch the screen for buttons.";
constexpr const char* kMachineHint = "Hidden stats: X. More about each machine: Z and Start";
#else
constexpr const char* kHint = "Settings: F1, or Z and Start";
constexpr const char* kMachineHint = "Hidden stats: X on the controller. More about each machine: F1";
#endif

bool s_open;
bool s_wait_release;            // what opened or closed the menu is still held
int s_page, s_rows[PAGES];      // the chosen row of each page
Uint64 s_hint_until;

// The game's own menu sounds. Online every PC has to do the same, and only this one has the menu open.
void play(u32 sound) { if (!online::on()) port_menu_sound(sound); }

int count() {
  if (s_page == CONTROLS) return controls::count();
  if (s_page == MODS) return mods::count();
  if (s_page == MACHINES) return machines::count();
  if (s_page == GAME) return int(kSettings[GAME].size()) + 2;
  return s_page == ONLINE ? 1 : int(kSettings[s_page].size());
}
controls::Row row(int i) {
  if (s_page == CONTROLS) return controls::row(i);
  if (s_page == MODS) return mods::row(i);
  if (s_page == MACHINES) return machines::row(i);
  if (s_page == GAME && i == int(kSettings[GAME].size())) {
    const bool ready = !online::on() && mode_ax_ready() != 0;
    return controls::Row{"Play F-Zero AX", "",
                         ready ? "Start the arcade F-Zero AX mode. Unlocked courses, machines and parts carry over to your GX save."
                               : "Start F-Zero AX from the title screen or main menu (offline only).",
                         false, !ready};
  }
  if (s_page == GAME && i == int(kSettings[GAME].size()) + 1) {
    return controls::Row{"Quit game", "", "Save settings and exit F-Zero GX.", false, false};
  }
  if (s_page == ONLINE)
    return online::on() ? controls::Row{"Leave the online game", "", "The game starts again, offline."}
                        : controls::Row{"Play online", "", "VS Battle with one to three friends. The game starts again: save first."};
  return settings::row(kSettings[s_page][i]);
}
bool change(int i, int by) {
  if (s_page == CONTROLS) return controls::change(i, by);
  if (s_page == MODS) return mods::change(i, by);
  if (s_page == MACHINES) return machines::change(i, by);
  if (s_page == GAME && i >= int(kSettings[GAME].size())) return false;
  return s_page != ONLINE && settings::step(kSettings[s_page][i], by);
}

void open(bool on) {
  s_open = on;
  s_wait_release = true;
  s_hint_until = 0;
  if (on) {
    mods::look(), machines::look();
    if (machines::choosing()) s_page = MACHINES, s_rows[MACHINES] = 0;          // about the one under the cursor
  }
  controls::leave();
  play(on ? SE_WINDOW_OPEN : SE_MENU_CANCEL);
  if (!on) settings::save();
}
void turn_page(int page) {
  s_page = (page + PAGES) % PAGES;
  if (s_page == MODS) mods::look();             // the player may have put one there just now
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
  if (s_page == GAME && i == int(kSettings[GAME].size())) {
    if (!online::on() && mode_ax_ready() != 0) {
      mode_ax_request(1);
      open(false);
    }
    return;
  }
  if (s_page == GAME && i == int(kSettings[GAME].size()) + 1) {
    settings::save();
    port_quit();
    return;
  }
  if (row(i).choice) return turn(1);
  if (s_page == MACHINES) return;               // only to read
  play(SE_MENU_DECIDE);
  if (s_page == MODS) return mods::press(i);
  controls::press(i);
}

// ---- drawing ----
// What to press: the button of the console's controller, or the key that stands for it.
std::string name_of(u16 button, const char* letter) {
  const std::string key = controls::key_for(button);
  return key.empty() ? letter : key;
}

// The pages, between the two buttons that turn them.
void draw_tabs() {
  const std::string left = name_of(PAD_TRIGGER_L, "L"), right = name_of(PAD_TRIGGER_R, "R");
  const float start = ImGui::GetCursorPosX(), gap = ImGui::GetStyle().ItemSpacing.x, end = start + ImGui::GetContentRegionAvail().x;
  const float side = std::max(ImGui::CalcTextSize(left.c_str()).x, ImGui::CalcTextSize(right.c_str()).x) + 2 * gap;
  float names = 0;
  for (const char* name : kNames) names += ImGui::CalcTextSize(name).x;
  const float more = (end - start - 2 * (side + gap) - names) / float(PAGES);            // for each, beside its name
  float at = start + side + gap;
  int page = s_page;
  ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0.5f, 0.5f});
  if (ImGui::Selectable((left + "##left").c_str(), false, 0, {side, 0})) page = s_page - 1;
  for (int i = 0; i < PAGES; ++i) {
    const float each = ImGui::CalcTextSize(kNames[i]).x + more;
    ImGui::SameLine(at);
    if (ImGui::Selectable(kNames[i], i == s_page, 0, {each - gap, 0})) page = i;
    at += each;
  }
  ImGui::SameLine(end - side);
  if (ImGui::Selectable((right + "##right").c_str(), false, 0, {side, 0})) page = s_page + 1;
  ImGui::PopStyleVar();
  if (page != s_page && !controls::busy()) turn_page(page);
}

// In the line that is being written, from one place in the window to another.
void draw_bar(float part, float from, float to) {
  const ImVec2 low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
  const float left = ImGui::GetWindowPos().x, edge = (high.y - low.y) * 0.25f;
  const ImVec2 a{left + from, low.y + edge}, b{left + to, high.y - edge};
  ImDrawList* list = ImGui::GetWindowDrawList();
  list->AddRectFilled(a, b, ImGui::GetColorU32(ImGuiCol_FrameBg));
  list->AddRectFilled(a, {a.x + std::max((b.x - a.x) * part, 2.f), b.y}, ImGui::GetColorU32(ImGuiCol_SliderGrab));
}

void draw_rows(float unit) {
  static int last_page = -1, last_row = -1;
  int& chosen = s_rows[s_page];
  chosen = std::clamp(chosen, 0, count() - 1);
  const bool moved = last_page != s_page || last_row != chosen;
  last_page = s_page, last_row = chosen;
  ImGui::BeginChild(kNames[s_page], {0, 13 * ImGui::GetTextLineHeightWithSpacing()});
  static bool dragged;          // a finger moves the page, and chooses nothing then
  if (ImGui::IsMouseClicked(0)) dragged = false;
  if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseDragging(0, 12 * unit)) dragged = true;
  if (dragged && ImGui::IsMouseDown(0)) ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
  const float right = ImGui::GetContentRegionMax().x - 8 * unit;
  for (int i = 0; i < count(); ++i) {
    const controls::Row r = row(i);
    if (r.heading) *r.heading ? ImGui::SeparatorText(r.heading) : ImGui::Separator();
    const bool clicked = ImGui::Selectable(("##" + std::to_string(i)).c_str(), i == chosen, ImGuiSelectableFlags_AllowOverlap);
    if (moved && i == chosen) ImGui::SetScrollHereY(i ? 0.5f : 1);
    const std::string text = r.choice && !r.locked ? "< " + r.text + " >" : r.text;
    const float from = right - ImGui::CalcTextSize(text.c_str()).x;
    const bool back = ImGui::GetIO().MousePos.x > ImGui::GetWindowPos().x + from - 8 * unit &&
                      ImGui::GetIO().MousePos.x < ImGui::GetWindowPos().x + from + ImGui::CalcTextSize("< ").x;
    if (r.locked) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::SameLine(8 * unit);
    ImGui::TextUnformatted(r.title.c_str());
    if (r.bar >= 0) draw_bar(r.bar, 290 * unit, 500 * unit);
    ImGui::SameLine(from);
    ImGui::TextUnformatted(text.c_str());
    if (r.locked) ImGui::PopStyleColor();
    if (clicked && !dragged && !controls::busy()) {
      chosen = i;
      r.choice ? turn(back ? -1 : 1) : press();
      break;                    // the rows may be others now
    }
  }
  ImGui::EndChild();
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

void load_font(const AuroraWindowSize*) {
  ImFontConfig font;
  font.SizePixels = 26;         // drawn smaller or larger with the window
  ImGui::GetIO().Fonts->AddFontDefault(&font);
}
void text_size(float pixels) { ImGui::GetIO().FontGlobalScale = pixels / ImGui::GetFont()->FontSize; }
void show_hint() { s_hint_until = 1; }
bool is_open() { return s_open; }
void toggle() { open(!s_open); }

void event(const SDL_Event& e) {
  if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || controls::busy()) return;
  if (e.key.scancode == SDL_SCANCODE_F1 || (s_open && e.key.scancode == SDL_SCANCODE_ESCAPE)) open(!s_open);
}

u16 held_buttons(const PADStatus* four) {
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
  return held;
}
u16 Repeat::presses(u16 held) {
  constexpr u16 kMoves = PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT;
  u16 now = held & ~last;
  if (now) again = SDL_GetTicks() + 400;
  else if ((held & kMoves) && SDL_GetTicks() >= again) now = held & kMoves, again = SDL_GetTicks() + 110;
  last = held;
  return now;
}

void pads(PADStatus* four) {
  constexpr u16 kBoth = PAD_TRIGGER_Z | PAD_BUTTON_START;
  static Repeat repeat;
  const u16 held = held_buttons(four), before = repeat.last, now = repeat.presses(held);
  const bool both = (held & kBoth) == kBoth && (before & kBoth) != kBoth;
  if (controls::busy()) {
    repeat.again = SDL_GetTicks() + 400;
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
  static const char* hint = kHint;
  if (static bool told; !told && machines::choosing()) told = true, hint = kMachineHint, s_hint_until = SDL_GetTicks() + 8000;
  if (SDL_GetTicks() < s_hint_until && !s_open) draw_note("hint", {size.x / 2, size.y - 8 * unit}, {0.5f, 1}, hint);
  touch::draw();
  controls::update();
  online::draw();
  if (!s_open) return;

  ImGui::SetNextWindowPos({size.x / 2, size.y / 2}, 0, {0.5f, 0.5f});
  ImGui::SetNextWindowSize({660 * unit, 0});
  ImGui::SetNextWindowBgAlpha(0.92f);
  ImGui::SetNextWindowFocus();
  bool stays = true;
  ImGui::Begin("Settings", &stays, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
  if (!stays) open(false);
  draw_tabs();
  ImGui::Separator();
  draw_rows(unit);
  ImGui::Separator();
  const float top = ImGui::GetCursorPosY();
  ImGui::PushTextWrapPos();
  ImGui::TextUnformatted(controls::waiting() ? "Press the new one now. Esc: keep the old one." : row(s_rows[s_page]).help.c_str());
  ImGui::SetCursorPosY(top + 2 * ImGui::GetTextLineHeightWithSpacing());        // always room for two lines
  ImGui::TextDisabled("Up, down: choose. Left, right: change. %s or Esc: close.", name_of(PAD_BUTTON_B, "B").c_str());
  ImGui::PopTextWrapPos();
  ImGui::End();
}
} // namespace menu
