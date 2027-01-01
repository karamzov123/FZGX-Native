// fzgx [DISC IMAGE]: opens the window and runs the game.
// fzgx --online, fzgx --host, fzgx --join ADDRESS CODE: online play (online.cpp)
// A file "portable.txt" beside the program keeps saves, settings, mods and textures in "user" there.
//   FZGX_DISC=folder       the prepared files (default: ./disc, then ~/.local/share/fzgx/disc)
//   FZGX_SAVES=folder      memory cards, card_a and card_b in it (default: ~/.local/share/fzgx)
//   FZGX_MODS=folder       the mods (default: ~/.local/share/fzgx/mods)
//   FZGX_HEADLESS=1        no window
//   FZGX_FIXED_CLOCK=1     time follows the frames, as fast as they come: two runs are the same
//   FZGX_SET="shape=2 scale=3"    settings for this run (settings.cpp has the names); they are not saved
//   FZGX_INLINE=1          draw commands are read on the game's thread, not one of their own
//   FZGX_D3D12=1           Direct3D 12 on Windows, not Vulkan
//   FZGX_FRAMES=N, FZGX_PICTURES=N, FZGX_TRACE_DISC=1, FZGX_TRACE_TIME=1    for tests
#include <SDL3/SDL_hints.h>
#include <aurora/aurora.h>
#include <aurora/pad.hpp>
#include "first_start.hpp"
#include "mods.hpp"
#include "online.hpp"
#include "settings.hpp"
#ifdef __ANDROID__
#include "../android/android.hpp"
#include <SDL3/SDL_main.h>
#endif
#include <cstdio>
#include <cstdlib>

extern "C" void port_take_memory();
extern "C" void port_prepare_shaders();
extern "C" void port_start_frames();
extern "C" void port_run_game();
extern "C" void port_quit();
extern "C" void mode_ax_request(int on);

static void log_line(AuroraLogLevel level, const char* module, const char* text, unsigned) {
  if (level >= LOG_WARNING) std::fprintf(stderr, "%s: %s\n", module, text);
  if (level == LOG_FATAL) std::abort();
}

// The keyboard is controller 1 besides whatever is plugged in.
static void bind_keyboard() {
  using aurora::binding::Binding;
  using aurora::binding::PhysicalInput;
  const auto& c = aurora::pad::controls();
  std::vector<Binding> keys;
  const auto key = [&](SDL_Scancode code, aurora::binding::ControlId target, float scale = 1.f) {
    keys.push_back(Binding{.input = PhysicalInput{.control = PhysicalInput::Key{code}}, .target = target, .scale = scale});
  };
  key(SDL_SCANCODE_Z, c.a), key(SDL_SCANCODE_X, c.b), key(SDL_SCANCODE_C, c.y), key(SDL_SCANCODE_V, c.x), key(SDL_SCANCODE_S, c.z);
  key(SDL_SCANCODE_A, c.l), key(SDL_SCANCODE_A, c.triggerL), key(SDL_SCANCODE_D, c.r), key(SDL_SCANCODE_D, c.triggerR);
  key(SDL_SCANCODE_RETURN, c.start);
  key(SDL_SCANCODE_LEFT, c.leftX, -1), key(SDL_SCANCODE_RIGHT, c.leftX), key(SDL_SCANCODE_DOWN, c.leftY, -1), key(SDL_SCANCODE_UP, c.leftY);
  key(SDL_SCANCODE_J, c.rightX, -1), key(SDL_SCANCODE_L, c.rightX), key(SDL_SCANCODE_K, c.rightY, -1), key(SDL_SCANCODE_I, c.rightY);
  key(SDL_SCANCODE_F, c.left), key(SDL_SCANCODE_H, c.right), key(SDL_SCANCODE_G, c.down), key(SDL_SCANCODE_T, c.up);
  aurora::pad::set_default_keyboard_bindings(0, std::move(keys));
}

int main(int argc, char** argv) {
#ifdef __ANDROID__
  android::write_log();
  SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");            // it would cover the online page, which has letters of its own
#elif defined(_WIN32)
  std::setvbuf(stdout, nullptr, _IONBF, 0);     // it has no buffer by lines
#else
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
  settings::read();
  const bool together = online::wanted(argc, argv);
  find_game_files(argc, argv);
  AuroraConfig config{};
  config.appName = "fzgx";
  config.desiredBackend = std::getenv("FZGX_D3D12") ? BACKEND_D3D12 : BACKEND_VULKAN;     // the others are tried when it does not start
  config.logCallback = log_line;
  config.gxProcessingMode = std::getenv("FZGX_INLINE") ? GX_PROCESSING_INLINE : GX_PROCESSING_THREAD;
  config.windowWidth = 1280;
  config.windowHeight = 720;
  settings::load(config);
#ifndef __ANDROID__          // there, the app's own folder is another than the one that the player can open
  const std::string home = data_folder();
  config.userPath = config.cachePath = home.c_str();
#endif
#ifdef __ANDROID__
  const std::string shaders = android::resources();
  config.resourcesPath = shaders.c_str();
#endif
  if (settings::mods()) find_mods();
  mods::started();
  if (std::getenv("FZGX_HEADLESS")) {
    // A test must not take the player's controller: one that crashes would leave its motor running.
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x0000/0x0000");
    config.surface.type = AURORA_SURFACE_HEADLESS;
    config.surface.width = 640;
    config.surface.height = 480;
    config.surface.scale = 1;
  }
  port_take_memory();
  aurora_initialize(argc, argv, &config);
  // exit() would wait forever for threads that still run. Xlib calls it, on whichever thread, when the display goes away.
  std::atexit([] { std::_Exit(1); });
  if (!std::getenv("FZGX_HEADLESS")) bind_keyboard();
  settings::apply();
  port_prepare_shaders();
  if (together) {
    if (!online::lobby()) online::restart(false);
    settings::apply();
  }
  if (std::getenv("FZGX_AX")) mode_ax_request(1);
  port_start_frames();
  port_run_game();
  aurora_shutdown();
  return 0;     // on Android this function is not called main, so it needs one
}
