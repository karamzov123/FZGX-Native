// fzgx: opens the window and runs the game.
//   FZGX_DISC=folder       what tools/import_disc.py wrote (default: disc)
//   FZGX_HEADLESS=1        no window
//   FZGX_FIXED_CLOCK=1     time follows the frames, as fast as they come: two runs are the same
//   FZGX_FRAMES=N, FZGX_PICTURES=N, FZGX_TRACE_DISC=1    for tests
#include <aurora/aurora.h>
#include <cstdio>
#include <cstdlib>

extern "C" void port_start_frames();
extern "C" void port_run_game();

static void log_line(AuroraLogLevel level, const char* module, const char* text, unsigned) {
  if (level >= LOG_WARNING) std::fprintf(stderr, "%s: %s\n", module, text);
  if (level == LOG_FATAL) std::abort();
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  AuroraConfig config{};
  config.appName = "fzgx";
  config.desiredBackend = BACKEND_AUTO;
  config.logCallback = log_line;
  config.gxProcessingMode = GX_PROCESSING_INLINE;
  config.windowWidth = 1280;
  config.windowHeight = 960;
  if (std::getenv("FZGX_HEADLESS")) {
    config.surface.type = AURORA_SURFACE_HEADLESS;
    config.surface.width = 640;
    config.surface.height = 480;
    config.surface.scale = 1;
  }
  aurora_initialize(argc, argv, &config);
  port_start_frames();
  port_run_game();
  aurora_shutdown();
}
