// carview MODEL.gma TEXTURES.tpl|- COMMON.tpl|- OUT.ppm [MODEL-INDEX|-1] [ANGLE]
// Draws one converted model through the game's code and Aurora without a window, and saves the picture.
#include <aurora/aurora.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

extern "C" int carview_load(void* model, void* textures, void* common);
extern "C" void carview_draw(float angle, int only);

static int s_errors;
static void log_line(AuroraLogLevel level, const char* module, const char* text, unsigned) {
  if (level >= LOG_WARNING) std::fprintf(stderr, "%s: %s\n", module, text), s_errors++;
  if (level == LOG_FATAL) std::abort();
}

static void* file(const char* path) {
  if (!std::strcmp(path, "-")) return nullptr;
  FILE* f = std::fopen(path, "rb");
  if (!f) { std::perror(path); std::exit(2); }
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::rewind(f);
  void* p = std::aligned_alloc(32, (size + 63) & ~31L);
  if (std::fread(p, 1, size, f) != static_cast<size_t>(size)) std::exit(2);
  std::fclose(f);
  return p;
}

int main(int argc, char** argv) {
  if (argc < 5) return std::fprintf(stderr, "carview MODEL TEXTURES COMMON OUT.ppm [INDEX] [ANGLE]\n"), 2;
  AuroraConfig config{};
  config.appName = "carview";
  config.desiredBackend = BACKEND_VULKAN;
  config.logCallback = log_line;
  config.gxProcessingMode = GX_PROCESSING_INLINE;
  config.windowWidth = 640;
  config.windowHeight = 480;
  config.surface.type = AURORA_SURFACE_HEADLESS;
  config.surface.width = 640;
  config.surface.height = 480;
  config.surface.scale = 1;
  if (const char* cache = std::getenv("CARVIEW_CACHE")) config.cachePath = config.userPath = cache;
  aurora_initialize(1, argv, &config);

  const int only = argc > 5 ? std::atoi(argv[5]) : -1;
  const float angle = argc > 6 ? std::atof(argv[6]) : 0.7f;
  const auto stream = AuroraReadbackCreateStream();
  std::vector<unsigned char> pixels;
  u32 w = 0, h = 0;
  bool loaded = false, found = false;
  for (int frame = 0; frame < 120 && !found; ++frame) {
    aurora_update();
    if (!aurora_begin_frame()) continue;
    AuroraSetDrawsBlocking(true);
    if (!loaded) {
      static u8 fifo[0x10000];
      GXInit(fifo, sizeof(fifo));
      carview_load(file(argv[1]), file(argv[2]), file(argv[3]));
      loaded = true;
    }
    GXSetViewport(0, 0, 640, 480, 0, 1);
    GXSetScissor(0, 0, 640, 480);
    GXClear(GX_TRUE, GX_TRUE, GX_TRUE, GXColor{40, 60, 90, 255}, GX_MAX_Z24);
    carview_draw(angle, only);
    if (w) {
      pixels.resize(size_t(w) * h * 4);
      AuroraReadbackDest dest{1, pixels.data(), static_cast<u32>(pixels.size()), GX_FALSE};
      found = AuroraReadbackGet(stream, &dest, 1) && dest.found;
    }
    if (!found && !AuroraReadbackCaptureColor(stream, 1, &w, &h)) std::fprintf(stderr, "capture refused\n");
    aurora_end_frame();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  if (!found) return std::fprintf(stderr, "no picture came back\n"), 1;
  FILE* out = std::fopen(argv[4], "wb");
  std::fprintf(out, "P6\n%u %u\n255\n", w, h);
  for (size_t i = 0; i < pixels.size(); i += 4) std::fwrite(&pixels[i], 1, 3, out);
  std::fclose(out);
  std::printf("%ux%u, %d warnings\n", w, h, s_errors);
  std::fflush(stdout);
  aurora_shutdown();
}
