// Aurora keeps the buttons, dead zones and rumble strengths for each controller (input.json in the folder of the saves); this is the
// page that changes them.
#include "controls.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <aurora/pad.hpp>
#include <cmath>
#include <dolphin/pad.h>
#include <vector>

namespace controls {
namespace {
namespace pad = aurora::pad;
using aurora::binding::Binding;
using aurora::binding::ControlId;
using aurora::binding::PhysicalInput;

enum Kind { PLAYER, DEVICE, BUTTON, TRIGGER, STICK, DEAD_ZONE, RUMBLE, RESET };
struct Line {
  Kind kind;
  const char* title;
  ControlId pad::Controls::*control = nullptr;
  ControlId pad::Controls::*analog = nullptr;     // a trigger also says how far it is pressed
  float scale = 1.f;                              // a stick: which way
};
using C = pad::Controls;
const Line kLines[] = {
    {PLAYER, "Player"}, {DEVICE, "Controls of"},
    {BUTTON, "A (accelerate)", &C::a}, {BUTTON, "B (side attack)", &C::b}, {BUTTON, "X (spin attack)", &C::x}, {BUTTON, "Y (boost)", &C::y},
    {BUTTON, "Z", &C::z}, {BUTTON, "Start", &C::start},
    {TRIGGER, "L (slide left)", &C::l, &C::triggerL}, {TRIGGER, "R (slide right)", &C::r, &C::triggerR},
    {BUTTON, "D-pad up", &C::up}, {BUTTON, "D-pad down", &C::down}, {BUTTON, "D-pad left", &C::left}, {BUTTON, "D-pad right", &C::right},
    {STICK, "Stick up", &C::leftY, nullptr, 1}, {STICK, "Stick down", &C::leftY, nullptr, -1},
    {STICK, "Stick left", &C::leftX, nullptr, -1}, {STICK, "Stick right", &C::leftX, nullptr, 1},
    {STICK, "C stick up", &C::rightY, nullptr, 1}, {STICK, "C stick down", &C::rightY, nullptr, -1},
    {STICK, "C stick left", &C::rightX, nullptr, -1}, {STICK, "C stick right", &C::rightX, nullptr, 1},
    {DEAD_ZONE, "Stick dead zone"}, {RUMBLE, "Rumble strength"}, {RESET, "Back to the first settings"},
};
int s_player;
bool s_keyboard;
int s_waiting = -1;             // an index into kLines
Uint64 s_since, s_quiet_until;

aurora::input::SourceId source() { return pad::port_controller(s_player); }
// Only player 1 has a keyboard.
bool keyboard() { return s_player == 0 && (s_keyboard || !source()); }
bool nobody() { return !keyboard() && !source(); }
pad::ProfileTarget target() { return keyboard() ? pad::ProfileTarget::keyboard(s_player) : pad::ProfileTarget::controller(source()); }

// The sticks of a controller stay as they are; a keyboard has no dead zone and no rumble.
std::vector<const Line*> lines() {
  std::vector<const Line*> out;
  for (const Line& line : kLines) {
    if (nobody() && line.kind > DEVICE) continue;
    if (line.kind == STICK ? !keyboard() : (line.kind == DEAD_ZONE || line.kind == RUMBLE) && keyboard()) continue;
    out.push_back(&line);
  }
  return out;
}

std::string label(const Line& line) {
  SDL_Gamepad* const gamepad = keyboard() ? nullptr : PADGetSDLGamepadForIndex(PADGetIndexForPort(s_player));
  std::string out;
  for (const Binding& b : pad::bindings_for_control(target(), pad::controls().*(line.analog ? line.analog : line.control))) {
    if (line.kind == STICK && (b.scale < 0) != (line.scale < 0)) continue;
    out += (out.empty() ? "" : ", ") + aurora::binding::input_label(b.input, gamepad);
  }
  return out.empty() ? "nothing" : out;
}

void assign(const Line& line, const PhysicalInput& input) {
  const auto same = [&](const Binding& b) { return aurora::binding::same_input(b.input, input); };
  for (const auto member : {line.control, line.analog}) {
    if (!member) continue;
    const ControlId control = pad::controls().*member;
    for (const ControlId other : pad::find_conflicts(target(), control, input)) {
      auto list = pad::bindings_for_control(target(), other);
      std::erase_if(list, same);
      pad::set_binding(target(), other, std::move(list));
    }
    std::vector<Binding> list;
    if (line.kind == STICK) {   // the other direction stays
      list = pad::bindings_for_control(target(), control);
      std::erase_if(list, [&](const Binding& b) { return same(b) || (b.scale < 0) == (line.scale < 0); });
    }
    const bool click = line.analog && member == line.control && input.control.is<PhysicalInput::GamepadAxis>();
    list.push_back(Binding{.input = input, .target = control, .scale = line.scale, .threshold = click ? 0.9f : 0.5f});
    pad::set_binding(target(), control, std::move(list));
  }
  pad::save_profiles();
}

void stop() {
  aurora::binding::cancel_capture();
  s_waiting = -1;
  s_quiet_until = SDL_GetTicks() + 300;
}

void wait_for_input() {
  aurora::binding::capture_next([](const PhysicalInput& input) {
    const auto* const key = input.control.get_if<PhysicalInput::Key>();
    if (key && (key->scancode == SDL_SCANCODE_ESCAPE || key->scancode == SDL_SCANCODE_F1 || key->scancode == SDL_SCANCODE_F11)) return stop();
    const bool from_keyboard = key || input.control.is<PhysicalInput::MouseButton>();
    if (nobody()) return stop();
    if (from_keyboard != keyboard() || (!from_keyboard && input.source != source())) return wait_for_input();     // of someone else
    assign(kLines[s_waiting], input);
    stop();
  });
}
} // namespace

int count() { return int(lines().size()); }

Row row(int i) {
  const auto all = lines();
  if (i < 0 || i >= int(all.size())) return {};
  const Line& line = *all[i];
  const auto choice = [](const std::string& text) { return "< " + text + " >"; };
  switch (line.kind) {
  case PLAYER: return {line.title, choice(std::to_string(s_player + 1))};
  case DEVICE: {
    if (keyboard()) return {line.title, source() ? choice("Keyboard") : "Keyboard"};
    const char* const name = nobody() ? "No controller" : PADGetName(s_player);
    std::string text = name ? name : "Controller";
    if (text.size() > 28) text.resize(28);
    return {line.title, s_player == 0 ? choice(text) : text};
  }
  case DEAD_ZONE: return {line.title, choice(std::to_string(std::lround(pad::profile(target())->settings.leftStickDeadZone * 100)) + "%")};
  case RUMBLE: return {line.title, choice(std::to_string(std::lround(pad::profile(target())->settings.rumbleIntensityLow * 100)) + "%")};
  case RESET: return {line.title, ""};
  default: return {line.title, s_waiting >= 0 && &kLines[s_waiting] == &line ? "press the new one..." : label(line)};
  }
}

void change(int i, int by) {
  const auto all = lines();
  if (i < 0 || i >= int(all.size())) return;
  const Kind kind = all[i]->kind;
  if (kind == PLAYER) s_player = (s_player + by + 4) % 4;
  if (kind == DEVICE && s_player == 0 && source()) s_keyboard = !s_keyboard;
  if (kind != DEAD_ZONE && kind != RUMBLE) return;
  pad::ProfileSettings s = pad::profile(target())->settings;
  if (kind == DEAD_ZONE) {
    const int percent = std::clamp(int(std::lround(s.leftStickDeadZone * 20)) + by, 0, 12) * 5;
    s.leftStickDeadZone = s.rightStickDeadZone = percent / 100.f;
    s.useDeadzones = percent > 0;
  } else {
    s.rumbleIntensityLow = s.rumbleIntensityHigh = std::clamp(int(std::lround(s.rumbleIntensityLow * 10)) + by, 0, 10) / 10.f;
  }
  pad::set_settings(target(), s);
  pad::save_profiles();
}

void press(int i) {
  const auto all = lines();
  if (i < 0 || i >= int(all.size())) return;
  const Line& line = *all[i];
  if (line.kind == BUTTON || line.kind == TRIGGER || line.kind == STICK) {
    s_waiting = int(&line - kLines);
    s_since = SDL_GetTicks();
    wait_for_input();
  } else if (line.kind == RESET) {
    pad::reset_to_defaults(target());
    pad::ProfileSettings s = pad::profile(target())->settings;
    const pad::ProfileSettings first;
    s.useDeadzones = first.useDeadzones, s.leftStickDeadZone = first.leftStickDeadZone, s.rightStickDeadZone = first.rightStickDeadZone;
    s.rumbleIntensityLow = first.rumbleIntensityLow, s.rumbleIntensityHigh = first.rumbleIntensityHigh;
    pad::set_settings(target(), s);
    pad::save_profiles();
  } else {
    change(i, 1);
  }
}

bool waiting() { return s_waiting >= 0; }
bool busy() { return waiting() || SDL_GetTicks() < s_quiet_until; }
void update() {
  if (waiting() && (nobody() || SDL_GetTicks() - s_since > 6000)) stop();
}
void leave() {
  if (waiting()) stop();
}
} // namespace controls
