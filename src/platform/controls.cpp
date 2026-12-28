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

enum Kind { PLAYER, DEVICE, PRESET, BUTTON, TRIGGER, STICK, DEAD_ZONE, RUMBLE, RESET };
struct Preset {
  const char* name;
  const char* help;
  bool is_default = false;   // true = Aurora's built-in defaults (no overrides)
  SDL_GamepadButton a = SDL_GAMEPAD_BUTTON_INVALID;
  SDL_GamepadButton b = SDL_GAMEPAD_BUTTON_INVALID;
  SDL_GamepadButton x = SDL_GAMEPAD_BUTTON_INVALID;
  SDL_GamepadButton y = SDL_GAMEPAD_BUTTON_INVALID;
  SDL_GamepadButton start = SDL_GAMEPAD_BUTTON_INVALID;
  SDL_GamepadButton z_button = SDL_GAMEPAD_BUTTON_INVALID;   // invalid = z_axis
  SDL_GamepadAxis z_axis = SDL_GAMEPAD_AXIS_INVALID;
  SDL_GamepadButton l_button = SDL_GAMEPAD_BUTTON_INVALID;   // invalid = left analog trigger (L2)
  SDL_GamepadButton r_button = SDL_GAMEPAD_BUTTON_INVALID;   // invalid = right analog trigger (R2)
};
// Controller and handheld presets (add new entries after Default; PRs welcome).
const Preset kPresets[] = {
    {"Default", "Aurora's built-in default bindings for this controller.", true},
    {"Retroid Pocket Duo+", "Nintendo face layout (A/East = go, B/South = brake, X/North = boost, Y/West = side attack, L1/R1 = slide L/R, R2 = Z).",
     false, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
     SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
     SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
    {"Retroid Pocket Duo+ (Alt)", "Xbox face layout (South = go, East = brake, West = boost, North = side attack, L2/R2 = slide L/R, R1 = Z).",
     false, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
     SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_AXIS_INVALID,
     SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_INVALID},
    {"Xbox / Steam Deck (Boost X)", "A/South = go, B/East = brake, X/West = boost, Y/North = side attack, LT/RT = slide L/R, RB = Z.",
     false, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
     SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_AXIS_INVALID,
     SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_INVALID},
    {"Nintendo Switch Pro", "A/East = go, B/South = brake, X/North = boost, Y/West = side attack, ZL/ZR = slide L/R, R = Z.",
     false, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
     SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_AXIS_INVALID,
     SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_INVALID},
    {"PlayStation / DualSense", "Cross = go, Circle = brake, Square = boost, Triangle = side attack, L2/R2 = slide L/R, R1 = Z.",
     false, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
     SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_AXIS_INVALID,
     SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_INVALID},
};
constexpr int kPresetCount = int(sizeof(kPresets) / sizeof(kPresets[0]));

struct Line {
  Kind kind;
  const char* title;
  const char* heading;                            // above it, or null
  ControlId pad::Controls::*control = nullptr;
  ControlId pad::Controls::*analog = nullptr;     // a trigger also says how far it is pressed
  float scale = 1.f;                              // a stick: which way
};
using C = pad::Controls;
const Line kLines[] = {
    {PLAYER, "Player", nullptr}, {DEVICE, "Plays with", nullptr}, {PRESET, "Control scheme", nullptr},
    {BUTTON, "A - accelerate", "Buttons", &C::a}, {BUTTON, "B - air brake", nullptr, &C::b}, {BUTTON, "X - side attack", nullptr, &C::x},
    {BUTTON, "Y - boost", nullptr, &C::y}, {BUTTON, "Z - spin attack", nullptr, &C::z}, {BUTTON, "Start - pause", nullptr, &C::start},
    {TRIGGER, "L - slide left", nullptr, &C::l, &C::triggerL}, {TRIGGER, "R - slide right", nullptr, &C::r, &C::triggerR},
    {BUTTON, "Up", "D-pad", &C::up}, {BUTTON, "Down", nullptr, &C::down}, {BUTTON, "Left", nullptr, &C::left}, {BUTTON, "Right", nullptr, &C::right},
    {STICK, "Up", "Stick", &C::leftY, nullptr, 1}, {STICK, "Down", nullptr, &C::leftY, nullptr, -1},
    {STICK, "Left", nullptr, &C::leftX, nullptr, -1}, {STICK, "Right", nullptr, &C::leftX, nullptr, 1},
    {STICK, "Up", "C stick", &C::rightY, nullptr, 1}, {STICK, "Down", nullptr, &C::rightY, nullptr, -1},
    {STICK, "Left", nullptr, &C::rightX, nullptr, -1}, {STICK, "Right", nullptr, &C::rightX, nullptr, 1},
    {DEAD_ZONE, "Dead zone of the sticks", "Feel"}, {RUMBLE, "Rumble", nullptr}, {RESET, "Back to the first settings", "Reset"},
};
int s_player;
bool s_keyboard;
int s_waiting = -1;             // an index into kLines
Uint64 s_since, s_quiet_until;

aurora::input::SourceId source() { return pad::port_controller(s_player); }
aurora::input::SourceId source_of_player_1() { return pad::port_controller(0); }
// Only player 1 has a keyboard.
bool keyboard() { return s_player == 0 && (s_keyboard || !source()); }
bool nobody() { return !keyboard() && !source(); }
pad::ProfileTarget target() { return keyboard() ? pad::ProfileTarget::keyboard(s_player) : pad::ProfileTarget::controller(source()); }

// The sticks of a controller stay as they are; a keyboard has no presets, dead zone or rumble.
std::vector<const Line*> lines() {
  std::vector<const Line*> out;
  for (const Line& line : kLines) {
    if (nobody() && line.kind > DEVICE) continue;
    if (line.kind == STICK ? !keyboard() : (line.kind == PRESET || line.kind == DEAD_ZONE || line.kind == RUMBLE) && keyboard()) continue;
    out.push_back(&line);
  }
  return out;
}

PhysicalInput gamepad_button(SDL_GamepadButton button) {
  return PhysicalInput{.source = source(), .control = PhysicalInput::GamepadButton{button}};
}
PhysicalInput gamepad_trigger(SDL_GamepadAxis axis) {
  return PhysicalInput{.source = source(), .control = PhysicalInput::GamepadAxis{axis, PhysicalInput::GamepadAxis::Direction::Positive}};
}

bool has_single_input(ControlId C::*member, const PhysicalInput& expected) {
  const auto list = pad::bindings_for_control(target(), pad::controls().*member);
  return list.size() == 1 && aurora::binding::same_input(list.front().input, expected);
}

int matching_preset() {
  const pad::Profile* const prof = pad::profile(target());
  if (!prof || prof->bindings.empty()) return 0;
  for (int i = 1; i < kPresetCount; ++i) {
    const Preset& p = kPresets[i];
    const PhysicalInput z_in = p.z_button != SDL_GAMEPAD_BUTTON_INVALID ? gamepad_button(p.z_button) : gamepad_trigger(p.z_axis);
    const PhysicalInput l_in = p.l_button != SDL_GAMEPAD_BUTTON_INVALID ? gamepad_button(p.l_button) : gamepad_trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    const PhysicalInput r_in = p.r_button != SDL_GAMEPAD_BUTTON_INVALID ? gamepad_button(p.r_button) : gamepad_trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    if (has_single_input(&C::a, gamepad_button(p.a)) && has_single_input(&C::b, gamepad_button(p.b)) &&
        has_single_input(&C::x, gamepad_button(p.x)) && has_single_input(&C::y, gamepad_button(p.y)) &&
        has_single_input(&C::z, z_in) && has_single_input(&C::start, gamepad_button(p.start)) &&
        has_single_input(&C::triggerL, l_in) && has_single_input(&C::triggerR, r_in)) {
      return i;
    }
  }
  return -1;
}

void apply_preset(const Preset& p) {
  const pad::ProfileSettings saved = pad::profile(target())->settings;
  pad::reset_to_defaults(target());
  pad::set_settings(target(), saved);
  if (p.is_default) {
    pad::save_profiles();
    return;
  }
  const auto set_input = [&](ControlId C::*member, const PhysicalInput& in, float threshold = 0.5f) {
    const ControlId control = pad::controls().*member;
    pad::set_binding(target(), control, {Binding{.input = in, .target = control, .scale = 1.f, .threshold = threshold}});
  };
  const auto set_trig = [&](ControlId C::*digital, ControlId C::*analog, SDL_GamepadButton btn, SDL_GamepadAxis axis) {
    const bool is_axis = btn == SDL_GAMEPAD_BUTTON_INVALID;
    const PhysicalInput in = is_axis ? gamepad_trigger(axis) : gamepad_button(btn);
    set_input(digital, in, is_axis ? 0.9f : 0.5f);
    set_input(analog, in, 0.5f);
  };
  set_input(&C::a, gamepad_button(p.a));
  set_input(&C::b, gamepad_button(p.b));
  set_input(&C::x, gamepad_button(p.x));
  set_input(&C::y, gamepad_button(p.y));
  set_input(&C::z, p.z_button != SDL_GAMEPAD_BUTTON_INVALID ? gamepad_button(p.z_button) : gamepad_trigger(p.z_axis));
  set_input(&C::start, gamepad_button(p.start));
  set_trig(&C::l, &C::triggerL, p.l_button, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
  set_trig(&C::r, &C::triggerR, p.r_button, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
  pad::save_profiles();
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
  Row out;
  out.title = line.title;
  out.heading = line.heading;
  out.choice = line.kind == PLAYER || line.kind == DEVICE || line.kind == PRESET || line.kind == DEAD_ZONE || line.kind == RUMBLE;
  const auto percent = [&](float part) { out.text = std::to_string(std::lround(part * 100)) + "%"; };
  switch (line.kind) {
  case PLAYER: out.text = std::to_string(s_player + 1), out.help = "Whose buttons these are."; break;
  case DEVICE: {
    const char* const name = keyboard() ? "Keyboard" : nobody() ? "No controller" : PADGetName(s_player);
    out.text = name ? name : "Controller";
    if (out.text.size() > 26) out.text = out.text.substr(0, 25) + "...";
    out.locked = s_player != 0 || !source();
    out.help = nobody() ? "Connect a controller, and it is this player's." : s_player == 0 ? "Player 1 can use the keyboard as well." : "";
    break;
  }
  case PRESET: {
    const int idx = matching_preset();
    out.text = idx >= 0 ? kPresets[idx].name : "Custom";
    out.help = idx >= 0 ? kPresets[idx].help : "Custom bindings. Choose left or right to apply a preset.";
    break;
  }
  case DEAD_ZONE: percent(pad::profile(target())->settings.leftStickDeadZone), out.help = "Larger, if a machine steers by itself."; break;
  case RUMBLE: percent(pad::profile(target())->settings.rumbleIntensityLow), out.help = "0% turns it off."; break;
  case RESET: out.help = "All buttons, dead zone and rumble of this controller or keyboard."; break;
  default:
    out.text = s_waiting >= 0 && &kLines[s_waiting] == &line ? "press the new one..." : label(line);
    out.help = "Choose it, then press the new button or key.";
  }
  return out;
}

// What stands for a button of the console's controller on player 1's keyboard; empty: a controller is used.
std::string key_for(u16 button) {
  if (source_of_player_1()) return {};
  const ControlId C::*const member = button == PAD_BUTTON_A ? &C::a : button == PAD_BUTTON_B ? &C::b : button == PAD_TRIGGER_L ? &C::l : &C::r;
  const auto list = pad::bindings_for_control(pad::ProfileTarget::keyboard(0), pad::controls().*member);
  return list.empty() ? "" : aurora::binding::input_label(list.front().input);
}

bool change(int i, int by) {
  const auto all = lines();
  if (i < 0 || i >= int(all.size())) return false;
  const Kind kind = all[i]->kind;
  if (kind == PLAYER) return s_player = (s_player + by + 4) % 4, true;
  if (kind == DEVICE && s_player == 0 && source()) return s_keyboard = !s_keyboard, true;
  if (kind == PRESET) {
    const int cur = matching_preset();
    const int next = cur < 0 ? (by > 0 ? 0 : kPresetCount - 1) : (cur + by + kPresetCount) % kPresetCount;
    apply_preset(kPresets[next]);
    return true;
  }
  if (kind != DEAD_ZONE && kind != RUMBLE) return false;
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
  return true;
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
