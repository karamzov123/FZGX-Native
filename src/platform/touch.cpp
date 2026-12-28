// Touching the screen shows the buttons, unless the settings say otherwise; the first button of a real controller hides them again.
// The small menu button opens the settings and always comes with a touch, so that the buttons can be had without any controller.
#include "touch.hpp"
#include "menu.hpp"
#include "settings.hpp"

#include <algorithm>
#include <aurora/imgui.h>
#include <cfloat>
#include <cmath>
#include <map>

namespace touch {
namespace {
enum { MENU = 0x8000 };        // no button of the console has this bit
// Places count from the nearer side of the screen and from the top, all in heights of the screen.
struct Button { const char* text; u16 bit; bool right; float x, y, radius; ImU32 color; };
constexpr ImU32 kGrey = IM_COL32(200, 200, 210, 255);
const Button kButtons[] = {
    {"A", PAD_BUTTON_A, true, 0.22f, 0.70f, 0.115f, IM_COL32(40, 200, 160, 255)},
    {"B", PAD_BUTTON_B, true, 0.43f, 0.86f, 0.075f, IM_COL32(230, 60, 60, 255)},
    {"Y", PAD_BUTTON_Y, true, 0.42f, 0.63f, 0.075f, kGrey},
    {"X", PAD_BUTTON_X, true, 0.23f, 0.46f, 0.075f, kGrey},
    {"Z", PAD_TRIGGER_Z, true, 0.45f, 0.41f, 0.065f, IM_COL32(130, 90, 230, 255)},
    {"R", PAD_TRIGGER_R, true, 0.12f, 0.27f, 0.085f, kGrey},
    {"L", PAD_TRIGGER_L, false, 0.12f, 0.27f, 0.085f, kGrey},
    {"Start", PAD_BUTTON_START, true, 0.66f, 0.92f, 0.055f, kGrey},
    {"^", PAD_BUTTON_UP, false, 0.62f, 0.80f, 0.042f, kGrey},
    {"v", PAD_BUTTON_DOWN, false, 0.62f, 0.94f, 0.042f, kGrey},
    {"<", PAD_BUTTON_LEFT, false, 0.55f, 0.87f, 0.042f, kGrey},
    {">", PAD_BUTTON_RIGHT, false, 0.69f, 0.87f, 0.042f, kGrey},
    {"", MENU, false, 0.34f, 0.07f, 0.045f, kGrey},
};
constexpr float kStickX = 0.27f, kStickY = 0.68f, kStickRadius = 0.15f, kStickReach = 0.27f;

struct Finger { float x, y; u16 first; bool stick; };          // x, y: in heights of the screen
std::map<SDL_FingerID, Finger> s_fingers;
bool s_shown;
Uint64 s_menu_until;            // the menu button is there without the others

float width() {
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  return size.y > 0 ? size.x / size.y : 16.f / 9.f;
}
float across(const Button& b) { return b.right ? width() - b.x : b.x; }

// The button under a finger, a little larger than it looks.
u16 under(const Finger& f) {
  const Button* best = nullptr;
  float nearest = 1.3f;
  for (const Button& b : kButtons) {
    const float far = std::hypot(f.x - across(b), f.y - b.y) / b.radius;
    if (far < nearest) nearest = far, best = &b;
  }
  return best ? best->bit : 0;
}
} // namespace

bool shown() { return !menu::is_open() && (settings::touch_buttons() == settings::TOUCH_ON || (s_shown && settings::touch_buttons() != settings::TOUCH_OFF)); }
void hide() {
  if (s_fingers.empty()) s_shown = false;
}

void click(const SDL_Event& e) {        // Aurora tells ImGui nothing of fingers
  static SDL_FingerID first;
  static bool down;
  if (!ImGui::GetCurrentContext()) return;
  ImGuiIO& io = ImGui::GetIO();
  const bool starts = e.type == SDL_EVENT_FINGER_DOWN && !down, ends = e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED;
  if (!starts && !(down && (ends || e.type == SDL_EVENT_FINGER_MOTION) && e.tfinger.fingerID == first)) return;
  io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  io.AddMousePosEvent(e.tfinger.x * io.DisplaySize.x, e.tfinger.y * io.DisplaySize.y);
  if (starts) first = e.tfinger.fingerID;
  if (starts || ends) io.AddMouseButtonEvent(0, down = starts);
  if (ends) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);            // it points at nothing any more
}

void event(const SDL_Event& e) {
  if (e.type != SDL_EVENT_FINGER_DOWN && e.type != SDL_EVENT_FINGER_MOTION && e.type != SDL_EVENT_FINGER_UP && e.type != SDL_EVENT_FINGER_CANCELED) return;
  if (!ImGui::GetCurrentContext()) return;
  const bool ends = e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED;
  if (menu::is_open() || ends) click(e);
  if (ends) { s_fingers.erase(e.tfinger.fingerID); return; }
  if (menu::is_open()) return;
  Finger now{e.tfinger.x * width(), e.tfinger.y, 0, false};
  if (e.type == SDL_EVENT_FINGER_MOTION) {
    if (const auto old = s_fingers.find(e.tfinger.fingerID); old != s_fingers.end()) old->second.x = now.x, old->second.y = now.y;
    return;
  }
  const bool all = shown(), some = SDL_GetTicks() < s_menu_until;
  s_shown = true, s_menu_until = SDL_GetTicks() + 4000;
  if (!all && !some) return;            // the touch that shows them presses none
  now.first = under(now);
  if (now.first == MENU) return menu::toggle();
  now.stick = !now.first && std::hypot(now.x - kStickX, now.y - kStickY) < kStickReach;
  if (all) s_fingers[e.tfinger.fingerID] = now;
}

void add(PADStatus& pad) {
  if (menu::is_open()) s_fingers.clear();
  if (!shown()) return;
  if (pad.err != PAD_ERR_NONE) pad = {};
  for (const auto& [id, f] : s_fingers) {
    if (f.stick) {
      const float x = (f.x - kStickX) / kStickRadius, y = (kStickY - f.y) / kStickRadius, far = std::max(std::hypot(x, y), 1.f);
      pad.stickX = s8(std::lround(x / far * 100)), pad.stickY = s8(std::lround(y / far * 100));
      continue;
    }
    // A thumb that slides from A to another button keeps accelerating.
    pad.button |= under(f) | (f.first == PAD_BUTTON_A ? PAD_BUTTON_A : 0);
  }
  pad.button &= u16(~MENU);
  if (pad.button & PAD_TRIGGER_L) pad.triggerLeft = 180;
  if (pad.button & PAD_TRIGGER_R) pad.triggerRight = 180;
}

void draw() {
  const bool all = shown();
  if (menu::is_open() || (!all && SDL_GetTicks() >= s_menu_until)) return;
  const float unit = ImGui::GetIO().DisplaySize.y;
  ImDrawList* const list = ImGui::GetBackgroundDrawList();
  const auto faint = [](ImU32 color, int alpha) { return (color & ~IM_COL32_A_MASK) | ImU32(alpha) << IM_COL32_A_SHIFT; };
  u16 held = 0;
  ImVec2 knob{kStickX * unit, kStickY * unit};
  for (const auto& [id, f] : s_fingers) {
    if (!f.stick) { held |= under(f) | (f.first == PAD_BUTTON_A ? PAD_BUTTON_A : 0); continue; }
    const float x = f.x - kStickX, y = f.y - kStickY, far = std::max(std::hypot(x, y) / kStickRadius, 1.f);
    knob = {(kStickX + x / far) * unit, (kStickY + y / far) * unit};
  }
  for (const Button& b : kButtons) {
    if (!all && b.bit != MENU) continue;
    const ImVec2 place{across(b) * unit, b.y * unit};
    const float radius = b.radius * unit;
    list->AddCircleFilled(place, radius, faint(b.color, held & b.bit ? 150 : 50));
    list->AddCircle(place, radius, faint(b.color, 170), 0, 0.004f * unit);
    if (b.bit == MENU) {       // three lines, as other apps have for a menu
      for (int i = -1; i <= 1; ++i)
        list->AddLine({place.x - radius * 0.45f, place.y + i * radius * 0.35f}, {place.x + radius * 0.45f, place.y + i * radius * 0.35f}, IM_COL32(255, 255, 255, 220), 0.006f * unit);
      continue;
    }
    const float size = radius * (b.text[1] ? 0.75f : 1.1f);
    const ImVec2 wide = ImGui::GetFont()->CalcTextSizeA(size, 1e9f, 0, b.text);
    list->AddText(ImGui::GetFont(), size, {place.x - wide.x / 2, place.y - wide.y / 2}, IM_COL32(255, 255, 255, 220), b.text);
  }
  if (!all) return;
  list->AddCircleFilled({kStickX * unit, kStickY * unit}, kStickRadius * unit, faint(kGrey, 35));
  list->AddCircle({kStickX * unit, kStickY * unit}, kStickRadius * unit, faint(kGrey, 170), 0, 0.004f * unit);
  list->AddCircleFilled(knob, 0.07f * unit, faint(kGrey, 130));
}
} // namespace touch
