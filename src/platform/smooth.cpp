// The game moves in steps of 1/60 s. For more pictures than that, a frame's commands are recorded and drawn again with other
// position matrices: each is mixed from the object's matrix now and one frame ago. So pictures are one frame late. Vertices that the
// game computes itself (sparks, lines, the 2D parts) are mixed one by one (smooth_prefix.h).
//
// The console's commands do not say which object a matrix belongs to. It is known here by the code that loads the matrix and the
// display list drawn with it; among equal ones, the one that was closest in the world is taken.
#include "smooth.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

#include <aurora/gfx.h>

#include "gx/fifo.hpp"
#include "host.h"
#include "settings.hpp"

namespace fifo = aurora::gx::fifo;
extern "C" {
const float* port_view_matrix();
const float* port_matrix_a();
u64 port_retrace_ns();
}

namespace smooth {
namespace {
constexpr double kPeriod = 1e9 / 59.94;
constexpr double kDelay = 0.4;          // of a period: the time the game gets for a frame before its first picture is due
constexpr float kFarthest = 40;         // meters in 1/60 s: more is a jump, not a movement
struct Matrix { float m[12]; };
struct Loaded {
  Matrix now, before;
  float at[3];                          // in the world
  uint64_t position, key;
  uint32_t order;                       // among those of the same key
  uint32_t view;                        // in s_views
  bool moves, spins;                    // spins: too fast to mix the directions, only the place is
};
struct Group { std::vector<uint32_t> before, now; };

std::vector<Loaded> s_now, s_before;
std::unordered_map<uint64_t, Group> s_groups;
size_t s_waiting;                       // from here on: loaded, nothing drawn yet
bool s_on, s_had_frame, s_fixed_clock;
std::vector<double> s_parts;            // of the pictures of this frame: how far from the last frame (0) to this one (1)
double s_start;                         // of this frame's period, ns
struct View { Matrix from; uint32_t before; bool cut; };      // cut: against that view of the last frame, asked last
std::vector<View> s_views, s_views_before;
Matrix s_view;
long s_seen, s_matched, s_seen_items, s_matched_items;

double now_ns() {
  return double(host_ns());
}

Matrix inverse(const Matrix& a) {       // of a rotation and a move
  Matrix r;
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) r.m[i * 4 + j] = a.m[j * 4 + i];
    r.m[i * 4 + 3] = -(a.m[i] * a.m[3] + a.m[4 + i] * a.m[7] + a.m[8 + i] * a.m[11]);
  }
  return r;
}

void follow_view() {
  const float* view = port_view_matrix();
  if (!s_views.empty() && !std::memcmp(view, s_view.m, sizeof s_view)) return;
  std::memcpy(s_view.m, view, sizeof s_view);
  s_views.push_back({inverse(s_view), ~0u, false});
}

float distance(const float* a, const float* b) {
  return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
}

// Did the camera jump between these two views? Then nothing is on its way.
bool is_cut(uint32_t now, uint32_t before) {
  View& v = s_views[now];
  if (v.before != before) {
    const float *p = v.from.m, *q = s_views_before[before].from.m;
    const float to[3] = {p[3], p[7], p[11]}, from[3] = {q[3], q[7], q[11]};
    const float turned = p[2] * q[2] + p[6] * q[6] + p[10] * q[10];
    v.before = before;
    v.cut = distance(from, to) > kFarthest * kFarthest || turned < 0.8f;
  }
  return v.cut;
}

// Which matrix of the last frame is this object's?
void match(Loaded& l) {
  const Group& group = s_groups[l.key];
  float best = kFarthest * kFarthest;
  const Loaded* found = nullptr;
  const float at[3] = {l.now.m[3], l.now.m[7], l.now.m[11]};
  const auto consider = [&](uint32_t i) {
    const Loaded& b = s_before[i];
    const float old[3] = {b.now.m[3], b.now.m[7], b.now.m[11]};
    // two views of one object (split screen) are at one place in the world: then the closer one on the screen
    const float d = distance(l.at, b.at) + distance(at, old) * 1e-3f;
    if (d < best) best = d, found = &b;
  };
  if (l.order < group.before.size()) consider(group.before[l.order]);
  if (!found || best > 1) {
    const size_t from = l.order > 64 ? l.order - 64 : 0, to = std::min<size_t>(group.before.size(), l.order + 64);
    for (size_t i = from; i < to; ++i) consider(group.before[i]);
  }
  l.moves = found && !is_cut(l.view, found->view);
  if (!l.moves) return;
  l.before = found->now;
  l.spins = false;
  for (int c = 0; c < 3; ++c) {
    const float a[3] = {l.now.m[c], l.now.m[4 + c], l.now.m[8 + c]}, b[3] = {l.before.m[c], l.before.m[4 + c], l.before.m[8 + c]}, none[3] = {};
    const float along = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    l.spins |= along < 0.8f * std::sqrt(distance(a, none) * distance(b, none));
  }
}

void mix(const Loaded& l, double part, float* out) {
  const float p = float(part);
  for (int i = 0; i < 12; ++i) out[i] = l.spins && i % 4 != 3 ? l.now.m[i] : l.before.m[i] + (l.now.m[i] - l.before.m[i]) * p;
}

// ---- things made of vertices that the game computes: one quad, one line or one strip each ----
constexpr float kFarthestLoose = 6;     // meters in 1/60 s, of a thing nobody knows more about
constexpr float kFarthestPixels = 48;
constexpr float kSmallStep = 4;         // pixels
struct Item {
  uint32_t first, count;                // in s_points
  float at[3];                          // its middle: in the world, or on the screen
  uint32_t order, view, before;         // before: its first vertex in s_points_before
  bool moves, taken;                    // taken: something of the next frame is this one
  float step[2];                        // on the screen, since the last frame
};
struct Point { float v[3]; uint64_t position; };
std::vector<Item> s_items, s_items_before;
std::vector<Point> s_points, s_points_before;
std::unordered_map<uint64_t, Group> s_item_groups;
struct { uint32_t size, left, kind; uint64_t key; bool strict, take; } s_batch;
uint64_t s_thing;                       // whose vertices come next, when it is known

void finish_item() {
  Item item{uint32_t(s_points.size() - s_batch.size), s_batch.size, {}, 0, 0, 0, false, false, {}};
  Point* points = &s_points[item.first];
  const bool screen = s_batch.kind == 1;
  float middle[3] = {};
  for (uint32_t i = 0; i < item.count; ++i)
    for (int k = 0; k < 3; ++k) middle[k] += points[i].v[k] / item.count;
  if (!screen) {
    // Its matrix is the camera's, then this is in the world already, or none.
    follow_view();
    item.view = uint32_t(s_views.size() - 1);
    const float* v = s_views.back().from.m;
    const bool done = !s_now.empty() && !std::memcmp(s_now.back().now.m, s_view.m, sizeof s_view);
    for (int k = 0; k < 3; ++k) item.at[k] = done ? middle[k] : v[k * 4] * middle[0] + v[k * 4 + 1] * middle[1] + v[k * 4 + 2] * middle[2] + v[k * 4 + 3];
  } else {
    std::memcpy(item.at, middle, sizeof middle);
  }
  Group& group = s_item_groups[s_batch.key];
  item.order = uint32_t(group.now.size());
  group.now.push_back(uint32_t(s_items.size()));
  const float farthest = screen ? kFarthestPixels : s_thing ? kFarthest : kFarthestLoose;
  float best = farthest * farthest;
  Item* found = nullptr;
  const auto consider = [&](uint32_t i) {
    Item& b = s_items_before[i];
    const float d = distance(item.at, b.at);
    if (!b.taken && b.count == item.count && d < best) best = d, found = &b;
  };
  if (item.order < group.before.size()) consider(group.before[item.order]);
  if (!s_batch.strict && (!found || best > 1e-4f)) {
    const size_t from = item.order > 32 ? item.order - 32 : 0, to = std::min<size_t>(group.before.size(), item.order + 32);
    for (size_t i = from; i < to; ++i) consider(group.before[i]);
  }
  if (found && screen) {
    // A figure that appears beside an equal one did not come from there: things start slowly, or go on as they went.
    const float x = item.at[0] - found->at[0], y = item.at[1] - found->at[1], size = std::hypot(x, y);
    item.step[0] = x, item.step[1] = y;
    if (size > kSmallStep && std::hypot(x - found->step[0], y - found->step[1]) > kSmallStep + size * 0.3f) found = nullptr;
  }
  if (found) found->taken = true;
  item.moves = found && (screen || !is_cut(item.view, found->view));
  if (item.moves) {
    item.before = found->first;
    for (uint32_t i = 0; i < item.count; ++i) {
      float mixed[3];
      for (int k = 0; k < 3; ++k) mixed[k] = std::lerp(s_points_before[item.before + i].v[k], points[i].v[k], float(s_parts[0]));
      fifo::patch_f32(points[i].position, mixed, 3);
    }
  }
  s_items.push_back(item);
}

void begin_items(u32 primitive, u32 count, u32 kind, u32 key, u64 caller) {
  const uint32_t size = primitive == 0x80 ? 4 : primitive == 0xA8 ? 2 : primitive == 0xB0 ? count : 0;     // quads, lines, a line strip
  s_batch.take = s_on && size && !fifo::in_display_list();
  if (!s_batch.take) return;
  // Without a name, the order tells the lines of a long list and the strips of one effect apart, not the place.
  s_batch = {size, size, kind, (caller * 64 + size) ^ (uint64_t(key) + s_thing * 0x10001) * 0x9E3779B97F4A7C15ull, s_thing != 0 || (size == 2 && count > 2), true};
}

void add_vertex(const float (&v)[3]) {
  if (s_batch.take) {
    s_points.push_back({{v[0], v[1], v[2]}, fifo::position()});
  }
  for (const float f : v) fifo::write_f32(f);
  if (s_batch.take && --s_batch.left == 0) {
    finish_item();
    s_batch.left = s_batch.size;
  }
}

void write(const float* m, u32 id, u64 caller, bool normals = true) {
  fifo::write_u8(0x10);
  fifo::write_u32(0xB0000 | (id * 12));
  Loaded l{};
  const bool take = s_on && !fifo::in_display_list();
  if (take) {
    follow_view();
    std::memcpy(l.now.m, m, sizeof l.now);
    for (int i = 0; i < 3; ++i) {
      const float* v = s_views.back().from.m + i * 4;
      l.at[i] = v[0] * m[3] + v[1] * m[7] + v[2] * m[11] + v[3];
    }
    l.view = uint32_t(s_views.size() - 1);
    l.position = fifo::position();
    l.key = caller * 16 + id;
    Group& group = s_groups[l.key];
    l.order = uint32_t(group.now.size());
    group.now.push_back(uint32_t(s_now.size()));
    match(l);
    s_now.push_back(l);
  }
  float mixed[12];
  if (l.moves) mix(l, s_parts[0], mixed), m = mixed;
  for (int i = 0; i < 12; ++i) fifo::write_f32(m[i]);
  if (!normals) return;
  if (l.moves) m = s_now.back().now.m;
  fifo::write_u8(0x10);
  fifo::write_u32(0x80400 + id * 9);
  for (int i = 0; i < 12; ++i)
    if (i % 4 != 3) fifo::write_f32(m[i]);
}

} // namespace

void begin_frame() {
  static const bool fixed_clock = std::getenv("FZGX_FIXED_CLOCK");
  s_fixed_clock = fixed_clock;
  // When the graphics card cannot keep up, the game must not wait for it: no pictures in between for a while, longer each time.
  int rate = settings::frame_rate();
  static int asked, rest, pause = 60, good;
  if (rate != asked) asked = rate, rest = 0, pause = 60;
  if (!fixed_clock && s_on && now_ns() > double(port_retrace_ns()) + 2.2 * kPeriod) rest = pause, pause = std::min(pause * 2, 1800), good = 0;
  else if (s_on && ++good > 1800) pause = 60;
  if (rest > 0 && rate > 60) --rest, rate = 60;
  s_parts.clear();
  if (rate == 60) {
    s_parts.push_back(1);
  } else {
    // The pictures are due at fixed times; these are the ones within this frame's period.
    static double fixed_time;
    s_start = fixed_clock ? (fixed_time += kPeriod) : double(port_retrace_ns());
    const double step = rate > 60 && rate % 60 == 0 ? kPeriod / (rate / 60) : rate == 30 ? kPeriod * 2 : 1e9 / rate;
    for (double t = std::ceil(s_start / step - 1e-3) * step; t < s_start + kPeriod * 0.999; t += step) s_parts.push_back((t - s_start) / kPeriod);
  }
  static const bool test = std::getenv("FZGX_SMOOTH_TEST");     // =1: all pictures of a frame show the same
  if (test) std::fill(s_parts.begin(), s_parts.end(), 1.);
  const bool on = rate > 60 && !s_parts.empty();
  if (on != s_on) s_had_frame = false;
  s_on = on;
  fifo::set_recording(on);
  std::swap(s_now, s_before);
  s_now.clear();
  for (auto it = s_groups.begin(); it != s_groups.end();) {
    std::swap(it->second.before, it->second.now);
    it->second.now.clear();
    it = it->second.before.empty() ? s_groups.erase(it) : std::next(it);
  }
  if (!on || !s_had_frame) s_groups.clear(), s_before.clear();
  s_waiting = 0;
  std::swap(s_items, s_items_before);
  std::swap(s_points, s_points_before);
  s_items.clear(), s_points.clear();
  for (auto it = s_item_groups.begin(); it != s_item_groups.end();) {
    std::swap(it->second.before, it->second.now);
    it->second.now.clear();
    it = it->second.before.empty() ? s_item_groups.erase(it) : std::next(it);
  }
  if (!on || !s_had_frame) s_item_groups.clear(), s_items_before.clear();
  s_batch.take = false;
  std::swap(s_views, s_views_before);
  s_views.clear();
}

void drawing(const void* list) {
  if (!s_on || fifo::in_display_list()) return;
  // Only the last matrix of each slot is drawn with now; earlier ones were for vertices that came without a list.
  uint32_t slots = 0;
  for (size_t i = s_now.size(); i-- > s_waiting;) {
    Loaded& l = s_now[i];
    const uint32_t slot = 1u << (l.key % 16);
    if (slots & slot) continue;
    slots |= slot;
    auto& old = s_groups[l.key].now;
    old.erase(std::find(old.rbegin(), old.rend(), uint32_t(i)).base() - 1);
    l.key ^= reinterpret_cast<uintptr_t>(list) * 0x9E3779B97F4A7C10ull;       // the slot stays
    Group& group = s_groups[l.key];
    l.order = uint32_t(group.now.size());
    group.now.push_back(uint32_t(i));
    match(l);
    ++s_seen, s_matched += l.moves;
    float mixed[12];
    if (l.moves) mix(l, s_parts[0], mixed);
    fifo::patch_f32(l.position, l.moves ? mixed : l.now.m, 12);
  }
  s_waiting = s_now.size();
}

int end_frame() {
  // =1: every 300 frames, how many the game made a second, how many pictures were shown, and how many models were found again
  static const bool trace = std::getenv("FZGX_TRACE_SMOOTH");
  static int frames;
  static double since = now_ns();
  if (trace && ++frames == 300) {
    std::fprintf(stderr, "smooth: %.1f frames and %.0f pictures a second, %ld of %ld matrices and %ld of %ld loose things matched\n", frames * 1e9 / (now_ns() - since),
                 aurora_get_fps(), s_matched, s_seen, s_matched_items, s_seen_items);
    frames = 0, since = now_ns(), s_seen = s_matched = s_seen_items = s_matched_items = 0;
  }
  if (s_on) {
    for (const Item& item : s_items) ++s_seen_items, s_matched_items += item.moves;
    fifo::drain();
    s_had_frame = true;
  }
  return int(s_parts.size()) - 1;
}

void wait(int picture) {
  if (s_fixed_clock || s_parts.empty() || (s_parts.size() == 1 && s_parts[0] == 1)) return;
  const double left = s_start + (s_parts[picture] + kDelay) * kPeriod - now_ns();
  if (left <= 0) return;
  host_sleep(uint64_t(std::min(left, 2 * kPeriod)));
}

bool draw_again(int picture) {
  if (!s_fixed_clock && now_ns() > s_start + (s_parts[picture] + kDelay + 0.5) * kPeriod) return false;
  float mixed[12];
  for (const Loaded& l : s_now)
    if (l.moves) mix(l, s_parts[picture], mixed), fifo::patch_recorded_f32(l.position, mixed, 12);
  for (const Item& item : s_items) {
    if (!item.moves) continue;
    for (uint32_t i = 0; i < item.count; ++i) {
      const Point& p = s_points[item.first + i];
      for (int k = 0; k < 3; ++k) mixed[k] = std::lerp(s_points_before[item.before + i].v[k], p.v[k], float(s_parts[picture]));
      fifo::patch_recorded_f32(p.position, mixed, 3);
    }
  }
  fifo::replay_recorded();
  return true;
}
} // namespace smooth

extern "C" {
void gxutil_load_pos_nrm_mtx(const float* matrix, s32 id) { smooth::write(matrix, u32(id), u64(__builtin_return_address(0))); }
void gxutil_load_pos_nrm_mtxA() { smooth::write(port_matrix_a(), 0, u64(__builtin_return_address(0))); }
void port_GXLoadPosMtxImm(const float* matrix, u32 id) { smooth::write(matrix, id / 3, u64(__builtin_return_address(0)), false); }

void port_smooth_begin(u32 primitive, u32 count, u32 kind, u32 key) { smooth::begin_items(primitive, count, kind, key, kind); }
void port_smooth_vertex(f32 x, f32 y, f32 z) { smooth::add_vertex({x, y, z}); }

// Which effect is drawn: its draw functions are called through this one.
struct EffectObject;
typedef void (*EffectHandler)(EffectObject*);
extern EffectHandler effect_draw_funcs[69];
extern u16 ptclput_pair_count, ptclput_entry_count;
s32 port_effect_type(const EffectObject* effect);
static EffectHandler s_draw_effect[69];
static uint64_t s_quad_owner[256], s_sprite_owner[256];
static void draw_effect(EffectObject* effect) {
  smooth::s_thing = uintptr_t(effect);
  s_draw_effect[port_effect_type(effect)](effect);
  smooth::s_thing = 0;
}
void port_smooth_effects() {
  for (int i = 0; i < 69; ++i) s_draw_effect[i] = effect_draw_funcs[i], effect_draw_funcs[i] = draw_effect;
}
s32 port_smooth_quad_added(s32 added) {
  if (added) s_quad_owner[ptclput_pair_count - 1] = smooth::s_thing;
  return added;
}
s32 port_smooth_sprite_added(s32 added) {
  if (added) s_sprite_owner[ptclput_entry_count - 1] = smooth::s_thing;
  return added;
}
void port_smooth_quad(s32 index) { smooth::s_thing = index < 0 ? 0 : s_quad_owner[index]; }
void port_smooth_sprite(s32 index) { smooth::s_thing = index < 0 ? 0 : s_sprite_owner[index]; }
}
