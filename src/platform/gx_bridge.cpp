// Connects the game's graphics code to Aurora.
//
// The game writes the same command bytes as on the GameCube, through GXPortWrite. Aurora's command processor reads them.
// What cannot pass as bytes is handled here: 64-bit addresses, texture objects, and the shadow of the general mode register.
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <cstring>

#include "dolphin/gx/__gx.h"
#include "host.h"
#include "online.hpp"
#include "menu.hpp"
#include "touch.hpp"
#include "settings.hpp"
#include "smooth.hpp"
#include "gfx/texture.hpp"

namespace fifo = aurora::gx::fifo;

namespace {
// What the game stores in the 32 bytes of its GXTexObj.
struct PackedTexObj {
  const void* data;
  u32 id, version, mode0, mode1, image0;
  u8 format, tlut, flags, unused;
};
static_assert(sizeof(PackedTexObj) == 32);
static_assert(sizeof(GXTexObj_) <= sizeof(GXTexObj));

GXTexObj_ unpack(const PackedTexObj* p) {
  GXTexObj_ t;
  t.data = p->data;
  t.texObjId = p->id;
  t.texDataVersion = p->version;
  t.mode0 = p->mode0;
  t.mode1 = p->mode1;
  t.image0 = p->image0;
  t.mFormat = p->format;
  t.tlut = static_cast<GXTlut>(p->tlut);
  t.flags = p->flags;
  return t; // the size is read from image0
}

void pack(PackedTexObj* p, const GXTexObj_& t) {
  *p = {t.data, t.texObjId, t.texDataVersion, t.mode0, t.mode1, t.image0, static_cast<u8>(t.mFormat), static_cast<u8>(t.tlut), t.flags, 0};
}

GXTexObj* api(GXTexObj_& t) { return reinterpret_cast<GXTexObj*>(&t); }

// Aurora uploads a texture again when its version changes. The game writes texels and only flushes the data cache, so the
// flushes are counted, and each 4 KB page (the game's memory is below 4 GB) keeps the number of its last one.
constexpr u32 kPageBits = 12;
u32 s_flushes, s_page_flush[1u << (32 - kPageBits)];

u32 last_flush(const void* data, u32 size) {
  const auto first = reinterpret_cast<uintptr_t>(data);
  u32 last = 0;
  if (size == 0 || (first + size - 1) >> 32) return 0;
  for (uintptr_t page = first >> kPageBits; page <= (first + size - 1) >> kPageBits; ++page) last = std::max(last, s_page_flush[page]);
  return last;
}
} // namespace

extern "C" {
void GXPortWrite(u32 bits, u32 size) {
  switch (size) {
  case 1: fifo::write_u8(static_cast<u8>(bits)); break;
  case 2: fifo::write_u16(static_cast<u16>(bits)); break;
  default: fifo::write_u32(bits); break;
  }
}

void port_GXInitTexObj(PackedTexObj* p, void* image, u16 w, u16 h, u32 fmt, u32 s, u32 t, u8 mip) {
  GXTexObj_ obj;
  GXInitTexObj(api(obj), image, w, h, static_cast<GXTexFmt>(fmt), static_cast<GXTexWrapMode>(s), static_cast<GXTexWrapMode>(t), mip);
  pack(p, obj);
}
void port_GXInitTexObjLOD(PackedTexObj* p, u32 minf, u32 magf, f32 minLod, f32 maxLod, f32 bias, u8 clamp, u8 edge, u32 aniso) {
  GXTexObj_ obj = unpack(p);
  GXInitTexObjLOD(api(obj), static_cast<GXTexFilter>(minf), static_cast<GXTexFilter>(magf), minLod, maxLod, bias, clamp, edge,
                  static_cast<GXAnisotropy>(aniso));
  pack(p, obj);
}
void port_GXInitTexObjData(PackedTexObj* p, void* image) {
  GXTexObj_ obj = unpack(p);
  GXInitTexObjData(api(obj), image);
  pack(p, obj);
}
void port_flushed(const void* data, u32 size) {
  const auto first = reinterpret_cast<uintptr_t>(data);
  if (size == 0 || (first + size - 1) >> 32) return;
  ++s_flushes;
  for (uintptr_t page = first >> kPageBits; page <= (first + size - 1) >> kPageBits; ++page) s_page_flush[page] = s_flushes;
}
void port_GXLoadTexObj(PackedTexObj* p, u32 map) {
  GXTexObj_ obj = unpack(p);
  const u32 levels = obj.mip_count();
  obj.texDataVersion += last_flush(obj.data, GXGetTexBufferSize(static_cast<u16>(obj.width()), static_cast<u16>(obj.height()), obj.format(),
                                                               levels > 1, static_cast<u8>(levels)));
  GXLoadTexObj(api(obj), static_cast<GXTexMapID>(map));
}
u16 port_GXGetTexObjWidth(const PackedTexObj* p) { return static_cast<u16>(unpack(p).width()); }
u16 port_GXGetTexObjHeight(const PackedTexObj* p) { return static_cast<u16>(unpack(p).height()); }
u32 port_GXGetTexObjFmt(const PackedTexObj* p) { return p->format; }
void* port_GXGetTexObjData(const PackedTexObj* p) { return const_cast<void*>(p->data); }
// The address comes back as the console's physical one; the caller adds 0x80000000 again, in 32 bits.
void port_GXGetTexObjAll(const PackedTexObj* p, u32* image, u16* w, u16* h, u32* fmt, u32* s, u32* t, u8* mip) {
  const GXTexObj_ obj = unpack(p);
  *image = static_cast<u32>(reinterpret_cast<uintptr_t>(p->data)) - 0x80000000u;
  *w = static_cast<u16>(obj.width());
  *h = static_cast<u16>(obj.height());
  *fmt = p->format;
  *s = p->mode0 & 3;
  *t = p->mode0 >> 2 & 3;
  *mip = p->flags & 1;
}
u8 port_GXGetTexObjMipMap(const PackedTexObj* p) { return p->flags & 1; }

// These two replace the game's (tools/weaken): the command would cut the list's address to 32 bits, and the cull mode lives in a
// register that Aurora shadows too.
void av_disp_call_display_list(void* list, u32 size) {
  smooth::drawing(list);
  GXCallDisplayList(list, size);
}

extern s32 av_disp_hw_cull_mode;
void av_disp_set_hw_cull_mode(s32 mode) {
  if (av_disp_hw_cull_mode == mode) return;
  av_disp_hw_cull_mode = mode;
  __gx->genMode = (__gx->genMode & 0xFFFF3FFF) | (static_cast<u32>(mode) << 14);
  GX_WRITE_RAS_REG(__gx->genMode);
}
}

// ---- frames ----
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/gfx.h>
#include <imgui.h>
#include <dolphin/gx/GXAurora.h>
#include <dolphin/pad.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

extern "C" { static void handle_events(); }
namespace {
bool s_show;            // the game named the picture to show at the next retrace
unsigned s_frames;
int s_picture_every;    // FZGX_PICTURES=N: every Nth frame goes to build/frames
int s_last_frame;       // FZGX_FRAMES=N: stop after N frames
AuroraReadbackStream s_stream;
struct Picture { unsigned frame; u32 w, h; };
std::vector<Picture> s_waiting;

// There is no frame to draw while the window is hidden. The event that brings it back has to be read meanwhile.
void begin_frame() {
  while (!aurora_begin_frame()) {
    handle_events();
    if (online::on()) online::beat();
    host_sleep(2000000);
  }
}

void save_pictures() {
  static std::vector<u8> pixels;
  for (size_t i = 0; i < s_waiting.size();) {
    const Picture p = s_waiting[i];
    pixels.resize(size_t(p.w) * p.h * 4);
    AuroraReadbackDest dest{p.frame, pixels.data(), static_cast<u32>(pixels.size()), GX_FALSE};
    if (!AuroraReadbackGet(s_stream, &dest, 1) || !dest.found) { ++i; continue; }
    char name[64];
    std::snprintf(name, sizeof name, "build/frames/%05u.ppm", p.frame);
    if (FILE* f = std::fopen(name, "wb")) {
      std::fprintf(f, "P6\n%u %u\n255\n", p.w, p.h);
      for (size_t k = 0; k < pixels.size(); k += 4) std::fwrite(&pixels[k], 1, 3, f);
      std::fclose(f);
    }
    s_waiting.erase(s_waiting.begin() + i);
  }
}
} // namespace

extern "C" {
static void capture_peeks();
// Before the game: compiles the shaders that the game is known to need. On a handheld this takes a minute at the first start, and
// without it the first races stop for up to ten seconds. The driver's cache has them afterwards. Where the work is done within a few
// seconds, which half a second shows, it goes on behind the logos.
void port_prepare_shaders() {
  constexpr unsigned long long kLook = 500000000;
  const unsigned long long start = host_ns();
  unsigned most = 0;
  bool wait = false;
  for (;;) {
    begin_frame();
    const unsigned left = aurora_get_stats()->queuedPipelines;
    most = std::max(most, left);
    if (wait && ImGui::GetCurrentContext()) {          // tests without a window have none
      const ImVec2 all = ImGui::GetIO().DisplaySize;
      menu::text_size(std::max(18.f, all.y / 24));
      ImGui::SetNextWindowPos({all.x / 2, all.y / 2}, 0, {0.5f, 0.5f});
      ImGui::Begin("shaders", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
      ImGui::TextUnformatted("Preparing the graphics, only this once");
      ImGui::ProgressBar(float(most - left) / float(most), {all.x * 0.5f, 0});
      ImGui::End();
    }
    aurora_end_frame();
    handle_events();
    if (!left) break;
    if (!wait && host_ns() - start > kLook) {
      if ((most - left) * 10 > most) break;            // over within five seconds
      wait = true;
    }
    host_sleep(8000000);
  }
  if (std::getenv("FZGX_TRACE_TIME")) std::printf("%u shaders, waited %.1f s\n", most, (host_ns() - start) / 1e9);
}

void port_start_frames() {
  if (const char* n = std::getenv("FZGX_PICTURES")) s_picture_every = std::atoi(n), s_stream = AuroraReadbackCreateStream();
  if (const char* n = std::getenv("FZGX_FRAMES")) s_last_frame = std::atoi(n);
  begin_frame();
  // Without this, what is drawn before its shader is compiled stays away. The shadow of a car is drawn once for the whole race.
  AuroraSetDrawsBlocking(true);
}

void VISetNextFrameBuffer(void*) { s_show = true; }
void VISetBlack(int) {}
u32 VIGetNextField() { return s_frames & 1; }
u32 VIGetDTVStatus() { return 0; }

// Ends the program at once: exit() would take things down under the threads that still use them, and never return.
// The controllers are given back first, with their motors off, for an adapter keeps a motor on by itself.
void port_let_go() {            // of the players in an online game, and of the controllers: only one program can have a GameCube adapter
  online::quit();
  for (u32 i = 0; i < 4; ++i) PADControlMotor(i, PAD_MOTOR_STOP_HARD);
  for (const SDL_InitFlags part : {SDL_INIT_GAMEPAD, SDL_INIT_JOYSTICK, SDL_INIT_HAPTIC, SDL_INIT_SENSOR})
    while (SDL_WasInit(part)) SDL_QuitSubSystem(part);
  std::fflush(nullptr);
}
void port_quit() {
  port_let_go();
  std::_Exit(0);
}

static void handle_events() {
  for (const AuroraEvent* e = aurora_update(); e && e->type != AURORA_NONE; ++e) {
    if (e->type == AURORA_EXIT) port_quit();
    if (e->type == AURORA_SDL_EVENT) settings::event(e->sdl), menu::event(e->sdl), touch::event(e->sdl);
  }
  settings::follow_window();
}

// FZGX_TRACE_TIME=1: at the end (FZGX_FRAMES), how long the frames took and which took longest
static std::vector<std::pair<float, unsigned>> s_times;
static void trace_time() {
  static const bool trace = std::getenv("FZGX_TRACE_TIME");
  static unsigned long long last;
  if (!trace) return;
  const unsigned long long now = host_ns();
  if (last) s_times.emplace_back((now - last) / 1e6f, s_frames);
  last = now;
}
static void print_times() {
  if (s_times.empty()) return;
  std::sort(s_times.rbegin(), s_times.rend());
  int late = 0;
  for (const auto& t : s_times) late += t.first > 1000 / 60.f;
  std::printf("frame time: half under %.2f ms, 99%% under %.2f ms, %d over 16.7 ms; longest:", s_times[s_times.size() / 2].first, s_times[s_times.size() / 100].first, late);
  for (size_t i = 0; i < s_times.size() && i < 14; ++i) std::printf(" %.0f@%u", s_times[i].first, s_times[i].second);
  std::printf("\n");
}

static void take_picture(unsigned name) {
  Picture p{name, 0, 0};
  if (AuroraReadbackCaptureColor(s_stream, name, &p.w, &p.h)) s_waiting.push_back(p);
}

// The game has finished a picture and waits for the retrace.
int port_show_frame() {
  if (!s_show) return 0;
  s_show = false;
  ++s_frames;
  trace_time();
  const int more = smooth::end_frame();         // pictures to show besides this one; -1: not even this one
  capture_peeks();
  const bool picture = s_picture_every && s_frames % s_picture_every == 0;
  if (s_picture_every) save_pictures();
  if (picture) take_picture(s_frames);
  aurora_enable_present(more >= 0);
  menu::draw();
  smooth::wait(0);
  aurora_end_frame();
  handle_events();
  for (int i = 1; i <= more; ++i) {
    begin_frame();
    menu::draw();
    if (smooth::draw_again(i)) {
      aurora_enable_present(true);
      if (picture) take_picture(s_frames + i * 100000);        // named by which picture of the frame it is
      smooth::wait(i);
    } else {
      aurora_enable_present(false);             // too late for it
    }
    aurora_end_frame();
    handle_events();
  }
  if (s_last_frame && s_frames >= unsigned(s_last_frame)) {
    print_times();
    std::printf("%u frames\n", s_frames);
    port_quit();
  }
  if (online::on()) online::beat();
  begin_frame();
  smooth::begin_frame();
  return 1;
}

// Between two of the game's pictures.
void port_show_only(void (*draw)()) {
  fifo::drain();
  aurora_enable_present(true);
  draw();
  aurora_end_frame();
  handle_events();
  begin_frame();
}

// The game asks the time in a loop until the graphics card is done. Commands are read on another thread: wait for that one instead.
s32 game_wait_draw_done();
s32 av_frame_wait_draw_done() {
  fifo::drain();
  return game_wait_draw_done();
}

// ---- the game's two command buffers: commands are already on their way, so these only remember what they are told ----
static void* s_cpu_fifo;
static void* s_gp_fifo;
void port_GXInitFifoBase(void*, void*, u32) {}
void port_GXInitFifoPtrs(void*, void*, void*) {}
void port_GXSaveCPUFifo(void*) {}
void port_GXSetCPUFifo(void* fifo) { s_cpu_fifo = fifo; }
void port_GXSetGPFifo(void* fifo) { s_gp_fifo = fifo; }
void* port_GXGetCPUFifo() { return s_cpu_fifo; }
void* port_GXGetGPFifo() { return s_gp_fifo; }
void port_GXGetFifoPtrs(void*, void** read, void** write) { *read = *write = nullptr; }
void port_GXGetGPStatus(u8* over, u8* under, u8* read_idle, u8* command_idle, u8* breakpoint) {
  *over = *under = *breakpoint = 0;
  *read_idle = *command_idle = 1;
}

// ---- reading the picture: the sun and the lights ask whether something is in front of them (background_c.c) ----
// The graphics card answers a frame or two later. A request is known by where its answer goes, and gets the latest answer for
// that place. Until there is one the depth is 0, which the game takes for hidden and asks again.
static AuroraReadbackStream s_peek_stream;
static std::vector<AuroraReadbackPeekRequest> s_peeks;
static bool s_no_peeks;     // this graphics card or its settings cannot: then nothing is ever in front

static u32 peek(AuroraReadbackPeekKind kind, u16 x, u16 y, u64 key, u32 none) {
  if (s_no_peeks) return none;
  if (!s_peek_stream) s_peek_stream = AuroraReadbackCreateStream();
  s_peeks.push_back({key, kind, x, y});
  u32 value = 0;
  AuroraReadbackDest dest{key, &value, sizeof value, GX_FALSE};
  return AuroraReadbackGet(s_peek_stream, &dest, 1) && dest.found ? value : 0;
}

static const u32* s_depth_asked;    // the game asks for a point's color, into a variable of its own, right after its depth
void GXPeekZ(u16 x, u16 y, u32* z) {
  s_depth_asked = z;
  *z = peek(AURORA_READBACK_PEEK_Z, x, y, reinterpret_cast<u64>(z), 0xFFFFFF);
}
void GXPeekARGB(u16 x, u16 y, u32* color) {
  *color = peek(AURORA_READBACK_PEEK_ARGB, x, y, reinterpret_cast<u64>(s_depth_asked ? s_depth_asked : color) + 1, 0);
  s_depth_asked = nullptr;
}
static void capture_peeks() {
  if (s_peeks.empty()) return;
  if (!AuroraReadbackCapturePeeks(s_peek_stream, s_peeks.data(), u32(s_peeks.size()))) s_no_peeks = true;
  s_peeks.clear();
}

// ---- controllers: Aurora's state is 4 bytes longer ----
constexpr size_t kPadSize = 12;

// FZGX_INPUT="350:LEFT 360:A 900-1500:A+UP": port 1's buttons at a frame (held for 4) or from one frame to another; for tests.
static bool scripted(PADStatus& s, int port) {      // FZGX_INPUT2 to 4: the same for the other ports
  struct Press { unsigned from, to; u16 buttons; s8 x, y; };
  static std::vector<Press> scripts[5];
  static const char* const variables[] = {"FZGX_INPUT", "FZGX_INPUT2", "FZGX_INPUT3", "FZGX_INPUT4", "FZGX_LOBBY_INPUT"};
  std::vector<Press>& script = scripts[port];
  const char* text = std::getenv(variables[port]);
  if (!text) return false;
  if (script.empty()) {
    static const struct { const char* name; u16 bit; } names[] = {{"LEFT", 1}, {"RIGHT", 2}, {"DOWN", 4}, {"UP", 8}, {"Z", 0x10}, {"R", 0x20},
        {"L", 0x40}, {"A", 0x100}, {"B", 0x200}, {"X", 0x400}, {"Y", 0x800}, {"START", 0x1000}};
    std::string all = text;
    for (char* item = std::strtok(all.data(), " "); item; item = std::strtok(nullptr, " ")) {
      Press p{};
      char* end;
      p.from = std::strtoul(item, &end, 10);
      p.to = *end == '-' ? std::strtoul(end + 1, &end, 10) : p.from + 4;
      while (*end == ':' || *end == '+') {
        const char* start = ++end;
        while (*end && *end != '+') ++end;
        const std::string name(start, size_t(end - start));
        for (const auto& n : names) if (name == n.name) p.buttons |= n.bit;
        if (name == "SL") p.x = -70;            // the stick
        if (name == "SR") p.x = 70;
        if (name == "SU") p.y = 70;
        if (name == "SD") p.y = -70;
      }
      script.push_back(p);
    }
  }
  static unsigned lobby;        // its pictures count apart
  const unsigned now = port == 4 ? ++lobby : s_frames;
  s = {};
  for (const Press& p : script)
    if (now >= p.from && now < p.to) s.button |= p.buttons, s.stickX += p.x, s.stickY += p.y;
  if (s.button & 0x40) s.triggerLeft = 200;
  if (s.button & 0x20) s.triggerRight = 200;
  return true;
}
void port_PADControlMotor(s32 port, u32 command) {
  if (const int here = online::motor(port); here >= 0) PADControlMotor(here, command);
}
static bool s_connected[4];
// The kind of device in a port: a standard controller, or no answer. A car takes no input from a port of an unknown kind.
u32 SIProbe(s32 port) { return s_connected[port & 3] ? 0x09000000 : 8; }
// The lobby has no game that asks for the controllers.
void port_lobby_pads(PADStatus* four) {
  PADRead(four);
  scripted(four[0], 4);
}
u32 port_PADRead(u8* out) {
  PADStatus status[4] = {};
  const u32 result = PADRead(status);
  if (menu::held_buttons(status)) touch::hide();
  touch::add(status[0]);
  static const bool trace = std::getenv("FZGX_TRACE_PAD");
  static PADStatus last[4];
  for (int i = 0; trace && i < 4; ++i) {               // FZGX_TRACE_PAD=1: each button, large stick and trigger change
    const PADStatus &a = status[i], &b = last[i];
    const auto far = [](int x, int y) { return x - y > 24 || y - x > 24; };
    if (a.err == b.err && a.button == b.button && !far(a.stickX, b.stickX) && !far(a.stickY, b.stickY) && !far(a.substickX, b.substickX) &&
        !far(a.substickY, b.substickY) && !far(a.triggerLeft, b.triggerLeft) && !far(a.triggerRight, b.triggerRight)) continue;
    std::fprintf(stderr, "pad %d err %d buttons %04x stick %d,%d c %d,%d triggers %d,%d\n", i + 1, a.err, a.button, a.stickX, a.stickY,
                 a.substickX, a.substickY, a.triggerLeft, a.triggerRight);
    last[i] = a;
  }
  static const char* keys = std::getenv("FZGX_KEYS");     // for tests: "700:F1 760:Down", a key for ten frames
  static std::vector<std::pair<int, SDL_Scancode>> down;
  static int calls;
  ++calls;
  const auto send = [](SDL_Scancode code, bool on) {
    SDL_Event e{};
    e.type = on ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = SDL_GetWindowID(aurora_get_window()), e.key.scancode = code, e.key.down = on;
    e.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, true);
    SDL_PushEvent(&e);
  };
  std::erase_if(down, [&](const auto& k) { return calls >= k.first && (send(k.second, false), true); });
  while (keys && *keys && std::atoi(keys) <= calls) {
    const char* const colon = std::strchr(keys, ':');
    if (!colon) break;
    const size_t size = std::strcspn(colon + 1, " ");
    const SDL_Scancode code = SDL_GetScancodeFromName(std::string(colon + 1, size).c_str());
    send(code, true), down.emplace_back(calls + 10, code);
    keys = colon + 1 + size;
    while (*keys == ' ') ++keys;
  }
  if (scripted(status[0], 0)) for (int i = 1; i < 4; ++i) if (!scripted(status[i], i)) status[i].err = -1;
  menu::pads(status);
  online::pads(status);
  for (int i = 0; i < 4; ++i) {
    std::memcpy(out + i * kPadSize, &status[i], kPadSize);
    s_connected[i] = status[i].err != PAD_ERR_NO_CONTROLLER;
  }
  return result;
}
void port_PADClamp(u8* out) {
  PADStatus status[4] = {};
  for (int i = 0; i < 4; ++i) std::memcpy(&status[i], out + i * kPadSize, kPadSize);
  PADClamp(status);
  for (int i = 0; i < 4; ++i) std::memcpy(out + i * kPadSize, &status[i], kPadSize);
}
}
