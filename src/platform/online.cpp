// How it works. The game with FZGX_FIXED_CLOCK's kind of time does the same on every PC as long as it reads the same controllers. So
// each reading of them has a number, and what a player presses at reading n counts at reading n + delay on every PC. The guests send
// theirs to the host, which passes everybody's on; a PC that lacks somebody's next reading waits. Packets are UDP and may get lost: each
// one repeats everything that the other side has not confirmed yet.
// The delay is as short as the line allows, all the time: everybody measures how early the others' readings come (spare time), and each
// player shortens or lengthens their own delay by that. PCs that run ahead slow down a little, so that nobody needs more delay than others.
#include "online.hpp"
#ifdef __ANDROID__
#include "../android/android.hpp"
#endif
#include "menu.hpp"
#include "host.h"
#include "lobby_page.hpp"
#include "router.hpp"
#include "settings.hpp"
#include "touch.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/imgui.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <dolphin/pad.h>
#include <filesystem>
#include <random>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <process.h>
using Socket = SOCKET;
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket = int;
#define closesocket close
#define INVALID_SOCKET (-1)
#endif

namespace fs = std::filesystem;
extern "C" {
void port_quit();
void port_let_go();                      // what port_quit does before it ends the program
extern unsigned port_online_seed;       // os.c: the time at which the game starts
void port_waited(uint64_t ns);           // os.c: this PC was ahead of the others by so much
void port_show_only(void (*draw)());             // gx_bridge.cpp: a picture with nothing but this
void port_lobby_pads(PADStatus* four);           // gx_bridge.cpp: the controllers, before the game reads them
unsigned port_state_sum(unsigned* number);      // game.c: a checksum of the race, and how many there were
}

namespace online {
namespace {
constexpr int kPlayers = 4, kPort = 7475;
constexpr uint32_t kMagic = 0x335A4746;         // "FGZ3"; another number for each change of the protocol
constexpr uint64_t kSecond = 1000000000ull, kGone = 10 * kSecond;
constexpr int kMostFrames = 60;                 // readings in one packet
enum Kind : uint8_t { HELLO = 1, REFUSED, LOBBY, HERE, START, INPUT, BYE };
enum Why : uint8_t { OTHER_VERSION = 1, OTHER_FILES, FULL, ALREADY_PLAYING, LEFT, GAMES_DIFFER, WRONG_CODE };

struct Pad { uint8_t bytes[11]; };              // buttons, sticks, triggers, whether it is there
struct Stream {                 // what one player did, as far as it is known here
  std::deque<Pad> pads;
  std::deque<uint64_t> came;    // when each one did
  uint32_t first = 0;           // the number of the oldest that is kept
  uint32_t end() const { return first + uint32_t(pads.size()); }
  void add(const Pad& pad) { pads.push_back(pad), came.push_back(host_ns()); }
};

// How much earlier than needed one player's readings came, in milliseconds; below 0 the game had to wait.
constexpr float kFrame = 1000.0f / 59.94f, kUnknown = -1000;
struct Spare {
  float last[120];
  uint32_t count = 0;
  void add(float ms) { last[count++ % 120] = ms; }
  float low() const {           // all but two of the last two seconds had more
    if (count < 120) return kUnknown;
    float sorted[120];
    std::copy_n(last, 120, sorted);
    std::nth_element(sorted, sorted + 2, sorted + 120);
    return sorted[2];
  }
};

struct Address { sockaddr_storage at{}; socklen_t size = 0; };
bool same(const Address& a, const Address& b) {
  if (a.at.ss_family != b.at.ss_family) return false;
  if (a.at.ss_family == AF_INET) {
    const auto &x = reinterpret_cast<const sockaddr_in&>(a.at), &y = reinterpret_cast<const sockaddr_in&>(b.at);
    return x.sin_port == y.sin_port && x.sin_addr.s_addr == y.sin_addr.s_addr;
  }
  const auto &x = reinterpret_cast<const sockaddr_in6&>(a.at), &y = reinterpret_cast<const sockaddr_in6&>(b.at);
  return x.sin6_port == y.sin6_port && !std::memcmp(&x.sin6_addr, &y.sin6_addr, sizeof x.sin6_addr);
}

struct Peer {
  bool used = false, playing = false, gone = false;
  Address address;
  uint32_t token = 0;           // the guest's own number: packets with another one are not from it
  uint64_t heard = 0;
  uint64_t moved = 0;           // when the game last had what it needs from this player
  std::deque<float> trips;      // the last ones there and back, in milliseconds
  float trip = 0;               // of ten, eight are faster
  uint32_t has[kPlayers] = {};  // it has each player's readings before these
  uint32_t late[kPlayers] = {}; // how often it had to wait for each player
  float spare[kPlayers] = {kUnknown, kUnknown, kUnknown, kUnknown};     // of each player's readings, there
  float least = kUnknown;       // from the host: of this PC's readings, wherever they are needed first
  int delay = 0;                // its player's
  uint32_t sum_number = 0, sum = 0;
};

bool s_wanted, s_hosting, s_chosen, s_on;
std::string s_program, s_image;         // to start the program again
SDL_Environment* s_environment;
std::string s_address, s_code, s_error, s_note;         // s_code: only who knows it can join
uint64_t s_note_until;
Socket s_socket = INVALID_SOCKET;
int s_family;
Peer s_peers[kPlayers];         // the host: [1] to [3] are guests. A guest: [0] is the host
int s_me, s_count = 1, s_delay = 3;
constexpr uint32_t kMostKept = 600;     // readings of one player
constexpr uint32_t kMostAhead = 120;    // of the game here; the longest delays of two players together are 70
uint32_t s_token;
uint64_t s_files;               // what the game's files are, mods included
uint32_t s_seed;

Stream s_players[kPlayers];
uint32_t s_read;                // the game's next reading
uint32_t s_late_for[kPlayers];  // how often the game here waited for each player
Spare s_spare[kPlayers];
int s_device;                   // the controller here that is used

const char* version() { return FZGX_RULES " " FZGX_REGION; }

// ---- packets ----
struct Writer {
  std::vector<uint8_t> data;
  explicit Writer(Kind kind, uint32_t token) { number(kMagic, 4), number(kind, 1), number(token, 4); }
  void number(uint64_t v, int size) { for (int i = 0; i < size; ++i) data.push_back(uint8_t(v >> 8 * i)); }
  void bytes(const void* p, size_t n) { data.insert(data.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
  void text(const std::string& s) { const size_t n = std::min<size_t>(s.size(), 80); number(n, 1), bytes(s.data(), n); }
};
struct Reader {
  const uint8_t* at;
  size_t left;
  bool good = true;
  uint64_t number(int size) {
    uint8_t part[8] = {};
    uint64_t v = 0;
    bytes(part, size_t(size));
    for (int i = 0; i < size; ++i) v |= uint64_t(part[i]) << 8 * i;
    return v;
  }
  void bytes(void* p, size_t n) {
    if (n > left) { good = false, left = 0, std::memset(p, 0, n); return; }
    std::memcpy(p, at, n), at += n, left -= n;
  }
  std::string text() { std::string s(number(1), 0); bytes(s.data(), s.size()); return s; }
};

// FZGX_BAD_LINE="60:20:5": for tests, packets arrive this many ms late, and up to so many more; so many in a hundred are lost
struct Late { uint64_t due; std::vector<uint8_t> data; Address to; };
std::vector<Late> s_late;
SDL_Mutex* s_late_lock;
void send_now(const std::vector<uint8_t>& data, const Address& to) {
  sendto(s_socket, reinterpret_cast<const char*>(data.data()), int(data.size()), 0, reinterpret_cast<const sockaddr*>(&to.at), to.size);
}
int send_late(void*) {
  for (;; host_sleep(500000)) {
    SDL_LockMutex(s_late_lock);
    for (size_t i = 0; i < s_late.size();)
      if (s_late[i].due <= host_ns()) send_now(s_late[i].data, s_late[i].to), s_late.erase(s_late.begin() + i);
      else ++i;
    SDL_UnlockMutex(s_late_lock);
  }
  return 0;
}
void send(const Writer& w, const Address& to) {
  static int late = -1, more, lost;
  if (late < 0) {
    late = 0;
    if (const char* text = std::getenv("FZGX_BAD_LINE")) std::sscanf(text, "%d:%d:%d", &late, &more, &lost);
    if (late || more || lost) {
      s_late_lock = SDL_CreateMutex();
      SDL_Thread* const thread = SDL_CreateThread(send_late, "bad line", nullptr);
      SDL_DetachThread(thread);
    }
  }
  if (!s_late_lock) return send_now(w.data, to);
  if (SDL_rand(100) < lost) return;
  SDL_LockMutex(s_late_lock);
  s_late.push_back({host_ns() + (uint64_t(late) + SDL_rand(more + 1)) * 1000000, w.data, to});
  SDL_UnlockMutex(s_late_lock);
}

uint32_t random_bits() { static std::random_device device; return uint32_t(device()); }
std::string new_code() {
  std::string code;
  while (code.size() < 8) code += "abcdefghjkmnpqrstuvwxyz23456789a"[random_bits() % 32];
  return code;
}
std::string plain_code(const std::string& typed) {
  std::string code;
  for (const char c : typed) if (SDL_isalnum(uint8_t(c))) code += char(SDL_tolower(uint8_t(c)));
  return code;
}

void set_note(const std::string& text) { std::fprintf(stderr, "online: %s\n", text.c_str()), s_note = text, s_note_until = host_ns() + 6 * kSecond; }

std::string reason(int why) {
  switch (why) {
  case OTHER_VERSION: return "The host's game is another region, or an older or newer version that races differently. Everybody needs the same region and the newest version.";
  case OTHER_FILES:
    if (std::getenv("FZGX_CHANGED_FILES")) return "You have mods on and the host does not have the same ones. The settings, page Mods, turn them off.";
    return "The host's game files or mods are not the same as yours.";
  case FULL: return "There is no place left: four players are the most.";
  case ALREADY_PLAYING: return "The host's game has started already.";
  case GAMES_DIFFER: return "The game no longer runs the same on every PC, so it had to stop. Please report this.";
  case WRONG_CODE: return "The join code is not right. The host's lobby shows it.";
  default: return "The host has left.";
  }
}

// ---- controllers ----
Pad pack(const PADStatus& s) {
  return {{uint8_t(s.button), uint8_t(s.button >> 8), uint8_t(s.stickX), uint8_t(s.stickY), uint8_t(s.substickX), uint8_t(s.substickY),
      s.triggerLeft, s.triggerRight, s.analogA, s.analogB, 1}};
}
PADStatus unpack(const Pad& p) {
  PADStatus s{};
  s.button = uint16_t(p.bytes[0] | p.bytes[1] << 8);
  s.stickX = int8_t(p.bytes[2]), s.stickY = int8_t(p.bytes[3]), s.substickX = int8_t(p.bytes[4]), s.substickY = int8_t(p.bytes[5]);
  s.triggerLeft = p.bytes[6], s.triggerRight = p.bytes[7], s.analogA = p.bytes[8], s.analogB = p.bytes[9];
  s.err = p.bytes[10] ? PAD_ERR_NONE : PAD_ERR_NO_CONTROLLER;
  return s;
}
const Pad kNothing{{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}};

// ---- the session ----
[[noreturn]] void stop(const std::string& text) {
  std::fprintf(stderr, "online: %s\n", text.c_str());
  if (!std::getenv("FZGX_HEADLESS")) {           // back to the lobby, which says why
    SDL_SetEnvironmentVariable(s_environment, "FZGX_ONLINE_NOTE", text.c_str(), true);
    restart(true);
  }
  port_quit();
  std::_Exit(0);
}
void tell(const Peer& p, Why why) {
  if (!p.used || p.gone) return;
  Writer w(BYE, s_hosting ? p.token : s_token);
  w.number(why, 1);
  for (int k = 0; k < 3; ++k) send_now(w.data, p.address);
}
void tell_all(Why why) { for (const Peer& p : s_peers) tell(p, why); }

uint32_t have() {               // everybody's readings before this one are here
  uint32_t n = UINT32_MAX;
  for (int i = 0; i < s_count; ++i) n = std::min(n, s_players[i].end());
  return n;
}
void stand_in() {               // the host: whoever left lets go of everything, and the others race on
  for (int i = 1; i < s_count; ++i)
    while (s_peers[i].gone && s_players[i].end() < s_players[0].end()) s_players[i].add(kNothing);
}
void forget_old() {             // what the game has read and nobody asks for any more
  for (int j = 0; j < s_count; ++j) {
    uint32_t oldest = s_read;
    if (s_hosting) {
      for (int i = 1; i < s_count; ++i) if (i != j && !s_peers[i].gone) oldest = std::min(oldest, s_peers[i].has[j]);
    } else if (j == s_me) oldest = std::min(oldest, s_peers[0].has[j]);
    Stream& s = s_players[j];
    while (s.first < oldest && !s.pads.empty()) s.pads.pop_front(), s.came.pop_front(), ++s.first;
  }
}

// How often the others waited for a player: the host adds up what everybody counted.
uint32_t waits_for(int j) {
  uint32_t n = s_late_for[j];
  for (int i = 1; i < s_count; ++i) if (i != j) n += s_peers[i].late[j];
  return n;
}

// The least time to spare that a player's readings have anywhere: the host knows everybody's.
float least_spare(int j) {
  float least = j == s_me ? 1000.0f : s_spare[j].low();
  for (int i = 1; i < s_count; ++i) if (i != j && !s_peers[i].gone) least = std::min(least, s_peers[i].spare[j]);
  return least;
}

// What arrived of each player, and what the other side lacks: from the host all others' readings, from a guest its own.
void send_input_to(const Peer& p, int index) {
  Writer w(INPUT, s_hosting ? p.token : s_token);
  for (int j = 0; j < s_count; ++j) w.number(s_players[j].end(), 4), w.number(s_hosting ? waits_for(j) : s_late_for[j], 4), w.number(uint16_t(int16_t(s_spare[j].low() * 10)), 2);
  w.number(uint16_t(int16_t((s_hosting ? least_spare(index) : 0) * 10)), 2), w.number(s_delay, 1);
  for (int j = 0; j < s_count; ++j) {
    if (s_hosting ? j == index : j != s_me) continue;
    const Stream& s = s_players[j];
    const uint32_t from = std::clamp(p.has[j], s.first, s.end()), n = std::min<uint32_t>(s.end() - from, kMostFrames);
    w.number(from, 4), w.number(n, 1);
    for (uint32_t k = 0; k < n; ++k) w.bytes(&s.pads[from - s.first + k], sizeof(Pad));
  }
  unsigned number = 0;
  const unsigned sum = port_state_sum(&number);
  w.number(number, 4), w.number(sum, 4);
  send(w, p.address);
}
void send_input() {
  if (!s_hosting) return send_input_to(s_peers[0], 0);
  stand_in();
  for (int i = 1; i < s_count; ++i) if (!s_peers[i].gone) send_input_to(s_peers[i], i);
}

std::deque<std::pair<unsigned, unsigned>> s_sums;       // the host's own, to compare
void leave(int i) {
  if (s_peers[i].gone) return;
  if (!s_on) { s_peers[i] = {}; return; }
  s_peers[i].gone = true;
  set_note("Player " + std::to_string(i + 1) + " has left");
  stand_in();
}

// A guest whose game went another way has to go; the others race on.
void compare(int i) {
  const Peer& p = s_peers[i];
  if (p.gone) return;
  for (const auto& [number, sum] : s_sums)
    if (number == p.sum_number && sum != p.sum) {
      tell(p, GAMES_DIFFER), leave(i);
      set_note("The game of player " + std::to_string(i + 1) + " no longer ran the same, so they had to go");
      if (std::all_of(s_peers + 1, s_peers + s_count, [](const Peer& other) { return other.gone; })) stop(reason(GAMES_DIFFER));
      return;
    }
}

void send_start(const Peer& p, int index) {
  Writer w(START, p.token);
  w.number(index, 1), w.number(s_count, 1), w.number(s_delay, 1), w.number(s_seed, 4);
  send(w, p.address);
}

void begin(int me, int count, int delay, uint32_t seed) {
  s_on = true, s_me = me, s_count = count, s_delay = delay, s_seed = seed;
  port_online_seed = seed;
  // The first readings come before anybody could have pressed anything.
  s_read = 0;
  for (Stream& s : s_players) s.first = 0, s.pads.assign(size_t(delay), kNothing), s.came.assign(size_t(delay), host_ns());
  for (Peer& p : s_peers) std::fill_n(p.has, kPlayers, uint32_t(delay)), p.delay = delay, p.heard = p.moved = host_ns();
  std::printf("online: player %d of %d, delay %d\n", me + 1, count, delay);
}

bool s_news;                    // the host has something to pass on
void receive_input(Reader& r, Peer& p, int index) {
  uint32_t has[kPlayers], late[kPlayers];
  float spare[kPlayers];
  for (int j = 0; j < s_count; ++j) has[j] = uint32_t(r.number(4)), late[j] = uint32_t(r.number(4)), spare[j] = float(int16_t(r.number(2))) / 10;
  const float least = float(int16_t(r.number(2))) / 10;
  const int delay = int(r.number(1));
  if (!r.good) return;
  std::copy_n(spare, s_count, p.spare), p.least = least, p.delay = delay;
  for (int j = 0; j < s_count; ++j) if (has[j] <= s_players[j].end()) p.has[j] = std::max(p.has[j], has[j]);
  p.heard = host_ns();
  for (int j = 0; j < s_count; ++j) p.late[j] = std::max(p.late[j], late[j]);
  p.playing = true;
  for (int j = 0; j < s_count; ++j) {
    if (s_hosting ? j != index : j == s_me) continue;
    const uint32_t from = uint32_t(r.number(4)), n = uint32_t(r.number(1));
    for (uint32_t k = 0; k < n; ++k) {
      Pad pad;
      r.bytes(&pad, sizeof pad);
      if (r.good && from + k == s_players[j].end() && s_players[j].pads.size() < kMostKept && from + k < s_read + kMostAhead) s_players[j].add(pad), s_news = true;
    }
  }
  const uint32_t number = uint32_t(r.number(4)), sum = uint32_t(r.number(4));
  if (s_hosting && r.good && number) p.sum_number = number, p.sum = sum, compare(index);
}

void receive_as_host(Kind kind, uint32_t token, Reader& r, const Address& from) {
  int i = 1;
  while (i < kPlayers && !(s_peers[i].used && s_peers[i].token == token && same(s_peers[i].address, from))) ++i;
  if (kind == HELLO) {
    const std::string theirs = r.text();
    const std::string code = r.text();
    const uint64_t files = r.number(8);
    if (i == kPlayers && !s_on) for (i = 1; i < kPlayers && s_peers[i].used;) ++i;
    const int why = theirs != version() ? OTHER_VERSION : !r.good || code != s_code ? WRONG_CODE : files != s_files ? OTHER_FILES : i < kPlayers ? 0 : s_on ? ALREADY_PLAYING : FULL;
    if (why) {
      Writer w(REFUSED, token);
      w.number(why, 1);
      return send(w, from);
    }
    if (!s_peers[i].used) s_peers[i].used = true, s_peers[i].address = from, s_peers[i].token = token, std::printf("online: a guest is player %d\n", i + 1);
    s_peers[i].heard = host_ns();
    return;
  }
  if (i == kPlayers) return;
  Peer& p = s_peers[i];
  if (p.gone) return;
  if (kind == HERE) {
    const float trip = float(double(host_ns() - r.number(8)) / 1e6);
    if (!r.good || trip < 0 || trip > 5000) return;
    p.heard = host_ns();
    p.trips.push_back(trip);
    if (p.trips.size() > 20) p.trips.pop_front();
    std::vector<float> sorted(p.trips.begin(), p.trips.end());
    std::sort(sorted.begin(), sorted.end());
    p.trip = sorted[sorted.size() * 8 / 10];
  } else if (kind == INPUT && s_on) receive_input(r, p, i);
  else if (kind == BYE) leave(i);
}

int s_guest_count;              // what the host said in the lobby
void receive_as_guest(Kind kind, uint32_t token, Reader& r, const Address& from) {
  Peer& p = s_peers[0];
  if (token != s_token || !same(p.address, from)) return;
  p.heard = host_ns();
  if (kind == REFUSED && !s_on) s_error = reason(int(r.number(1)));
  else if (kind == LOBBY) {
    s_me = std::clamp(int(r.number(1)), 1, kPlayers - 1), s_guest_count = std::clamp(int(r.number(1)), 2, kPlayers);
    Writer w(HERE, s_token);
    w.number(r.number(8), 8);
    p.used = true;
    send(w, p.address);
  } else if (kind == START && !s_on) {
    const int me = int(r.number(1)), count = int(r.number(1)), delay = int(r.number(1));
    const uint32_t seed = uint32_t(r.number(4));
    if (r.good && me > 0 && me < count && count <= kPlayers && delay > 0 && delay <= 60) p.used = true, begin(me, count, delay, seed);
  } else if (kind == INPUT && s_on) receive_input(r, p, 0);
  else if (kind == BYE) {
    const std::string text = reason(int(r.number(1)));
    if (s_on) stop(text);
    s_error = text;
  }
}

void receive() {
  uint8_t data[4096];
  Address from;
  for (;;) {
    from = {};
    from.size = sizeof from.at;
    const auto n = recvfrom(s_socket, reinterpret_cast<char*>(data), sizeof data, 0, reinterpret_cast<sockaddr*>(&from.at), &from.size);
    if (n < 0) {
#ifdef _WIN32
      if (WSAGetLastError() == WSAECONNRESET) continue;         // an earlier packet found nobody
#else
      if (errno == ECONNREFUSED || errno == EINTR) continue;
#endif
      break;
    }
    Reader r{data, size_t(n)};
    if (r.number(4) != kMagic) continue;
    const Kind kind = Kind(r.number(1));
    const uint32_t token = uint32_t(r.number(4));
    if (!r.good) continue;
    s_hosting ? receive_as_host(kind, token, r, from) : receive_as_guest(kind, token, r, from);
  }
}

void look() {                   // several times a second, also while nothing else happens
  static uint64_t last, looked;
  s_news = false;
  receive();
  // Whoever sends packets but not what the game waits for, or never confirms any, is as good as gone.
  if (s_on) {
    const uint64_t at = host_ns();
    const bool away = at - std::exchange(looked, at) > kSecond;         // this PC itself was busy
    // First those who confirm nothing: what they lack of others is kept, and full streams would make the others look silent.
    for (int i = 1; s_hosting && i < s_count; ++i)
      for (int j = 0; j < s_count; ++j)
        if (j != i && !s_peers[i].gone && s_players[j].end() - s_peers[i].has[j] > kMostKept * 2 / 3) leave(i);
    for (int i = 0; i < s_count; ++i) {
      Peer& p = s_peers[i];
      if (i == s_me || p.gone) continue;
      if (away || s_players[i].end() > s_read) p.moved = at;
      if (s_hosting && at - p.moved > kGone) leave(i);
      else if (!s_hosting && at - p.moved > 2 * kGone) stop("The connection to the other players is lost.");
    }
  }
  if (s_on && s_hosting && s_news && s_count > 2) send_input();
  const uint64_t now = host_ns();
  if (now - last < kSecond / 60) return;
  last = now;
  if (s_on) {
    unsigned number = 0;
    const unsigned sum = port_state_sum(&number);
    if (s_hosting && number && (s_sums.empty() || s_sums.back().first != number)) {
      s_sums.emplace_back(number, sum);
      if (s_sums.size() > 60) s_sums.pop_front();
      for (int i = 1; i < s_count; ++i) compare(i);
    }
    if (s_hosting) for (int i = 1; i < s_count; ++i) if (!s_peers[i].gone && !s_peers[i].playing) send_start(s_peers[i], i);
    send_input();
  }
  for (int i = 0; i < kPlayers; ++i)
    if (s_peers[i].used && !s_peers[i].gone && i != (s_hosting ? 0 : -1) && now - s_peers[i].heard > kGone) {
      if (s_hosting) leave(i);
      else if (s_on) stop("The connection to the host is lost.");
      else s_error = "The host does not answer any more.";
    }
}

bool open_socket() {
#ifdef _WIN32
  WSADATA data;
  WSAStartup(MAKEWORD(2, 2), &data);
#endif
  int port = kPort;
  if (const char* text = std::getenv("FZGX_PORT")) port = std::atoi(text);
  if (s_hosting) {
    s_family = AF_INET6, s_socket = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    int off = 0;
    if (s_socket != INVALID_SOCKET) setsockopt(s_socket, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&off), sizeof off);
    sockaddr_in6 six{};
    six.sin6_family = AF_INET6, six.sin6_port = htons(uint16_t(port));
    if (s_socket == INVALID_SOCKET || bind(s_socket, reinterpret_cast<sockaddr*>(&six), sizeof six)) {
      if (s_socket != INVALID_SOCKET) closesocket(s_socket);
      sockaddr_in four{};
      four.sin_family = AF_INET, four.sin_port = htons(uint16_t(port));
      s_family = AF_INET, s_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
      if (s_socket == INVALID_SOCKET || bind(s_socket, reinterpret_cast<sockaddr*>(&four), sizeof four)) {
        if (s_socket != INVALID_SOCKET) closesocket(s_socket), s_socket = INVALID_SOCKET;
        s_error = "Port " + std::to_string(port) + " is in use. Does the game run twice?";
        return false;
      }
    }
  } else {
    // "name", "1.2.3.4:7475", "2001:db8::1" or "[2001:db8::1]:7475"
    std::string name = s_address, service = std::to_string(port);
    const size_t close_at = name.find(']'), colon = name.rfind(':');
    if (!name.empty() && name[0] == '[' && close_at != std::string::npos) {
      if (close_at + 1 < name.size() && name[close_at + 1] == ':') service = name.substr(close_at + 2);
      name = name.substr(1, close_at - 1);
    } else if (colon != std::string::npos && name.find(':') == colon) service = name.substr(colon + 1), name.resize(colon);
    addrinfo hints{}, *found = nullptr;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(name.c_str(), service.c_str(), &hints, &found) || !found) {
      s_error = "\"" + s_address + "\" cannot be found. Is the address right?";
      return false;
    }
    // A name can have an IPv6 and an IPv4 address: the first one that this PC has a way to. connect() sends nothing here.
    const addrinfo* way = found;
    for (const addrinfo* a = found; a; a = a->ai_next) {
      const auto probe = socket(a->ai_family, SOCK_DGRAM, IPPROTO_UDP);
      if (probe == INVALID_SOCKET) continue;
      const bool reached = connect(probe, a->ai_addr, socklen_t(a->ai_addrlen)) == 0;
      closesocket(probe);
      if (reached) { way = a; break; }
    }
    std::memcpy(&s_peers[0].address.at, way->ai_addr, way->ai_addrlen);
    s_peers[0].address.size = socklen_t(way->ai_addrlen);
    s_family = way->ai_family, s_socket = socket(way->ai_family, SOCK_DGRAM, IPPROTO_UDP);
    freeaddrinfo(found);
    if (s_socket == INVALID_SOCKET) { s_error = "This PC cannot reach that kind of address."; return false; }
  }
#ifdef _WIN32
  u_long yes = 1;
  ioctlsocket(s_socket, FIONBIO, &yes);
#else
  fcntl(s_socket, F_SETFL, O_NONBLOCK);
#endif
  return true;
}

void mix(uint64_t& sum, const void* data, size_t n) {
  for (size_t i = 0; i < n; ++i) sum = (sum ^ static_cast<const uint8_t*>(data)[i]) * 1099511628211ull;
}
// The names and sizes of the disc's files, and all of what mods change.
uint64_t sum_files() {
  uint64_t sum = 14695981039346656037ull;
  const auto add = [&](const char* folder, bool contents) {
    if (!folder) return;
    std::error_code none;
    std::vector<fs::path> files;
    for (const auto& file : fs::recursive_directory_iterator(folder, none)) if (file.is_regular_file(none)) files.push_back(file.path());
    std::vector<std::pair<std::string, fs::path>> names;
    for (const fs::path& f : files) names.emplace_back(f.lexically_relative(folder).generic_string(), f);
    std::sort(names.begin(), names.end());
    for (const auto& [name, path] : names) {
      if (name == "state.json" || name == "problems.txt" || name == "mods.txt") continue;
      const uint64_t size = fs::file_size(path, none);
      mix(sum, name.data(), name.size()), mix(sum, &size, sizeof size);
      if (!contents) continue;
      if (FILE* f = std::fopen(path.string().c_str(), "rb")) {
        std::vector<uint8_t> part(1 << 16);
        while (const size_t n = std::fread(part.data(), 1, part.size(), f)) mix(sum, part.data(), n);
        std::fclose(f);
      }
    }
  };
  add(std::getenv("FZGX_DISC"), false);
  add(std::getenv("FZGX_CHANGED_FILES"), true);
  return sum;
}

int guests() { int n = 0; for (int i = 1; i < kPlayers; ++i) n += s_peers[i].used; return n; }
// Enough for a reading to go from one guest over the host to another, the two that are farthest away, and some ms to spare.
int needed_delay() {
  float one = 0, two = 0;
  for (int i = 1; i < kPlayers; ++i) {
    if (!s_peers[i].used) continue;
    const float way = s_peers[i].trip;
    if (way > one) two = one, one = way;
    else two = std::max(two, way);
  }
  return std::clamp(int(((one + two) / 2 + 6) / kFrame + 1), 1, 30);
}

void start_as_host() {
  for (int i = 1; i < kPlayers; ++i) if (s_peers[i].trips.empty()) s_peers[i] = {};        // it never answered
  if (!guests()) return;
  for (int i = 1, to = 1; i < kPlayers; ++i)    // no gaps
    if (s_peers[i].used) { if (i != to) s_peers[to] = s_peers[i], s_peers[i] = {}; ++to; }
  const int count = guests() + 1;
  begin(0, count, std::getenv("FZGX_DELAY") ? std::clamp(std::atoi(std::getenv("FZGX_DELAY")), 1, 30) : needed_delay(), SDL_rand_bits());
  for (int i = 1; i < count; ++i) send_start(s_peers[i], i);
}

uint64_t s_waited;              // since the last reading
int s_wanting;                  // whose readings were missing, a bit each
void note_missing() { for (int j = 0; j < s_count; ++j) if (s_players[j].end() <= s_read) s_wanting |= 1 << j; }

// FZGX_TRACE_ONLINE=1: every 300 readings, how fast the game ran, how long it waited, and how many readings of each player were ready
void waited(uint64_t ns) {
  if (ns > 1500000) for (int j = 0; j < s_count; ++j) s_late_for[j] += s_wanting >> j & 1;
  s_wanting = 0;
  static const bool trace = std::getenv("FZGX_TRACE_ONLINE");
  static uint64_t all, since = host_ns();
  static uint32_t last;
  port_waited(ns);
  s_waited += ns;
  all += ns;
  if (!trace || s_read < last + 300) return;
  std::fprintf(stderr, "online: %.1f frames a second, waited %.1f ms a frame, ready", (s_read - last) * 1e9 / double(host_ns() - since), double(all) / 1e6 / (s_read - last));
  for (int i = 0; i < s_count; ++i) std::fprintf(stderr, " %d", int(s_players[i].end() - s_read));
  std::fprintf(stderr, "; delay %d; ms to spare: mine %.1f, theirs", s_delay, s_hosting ? least_spare(s_me) : s_peers[0].least);
  for (int i = 0; i < s_count; ++i) if (i != s_me) std::fprintf(stderr, " %.1f", s_spare[i].low());
  std::fprintf(stderr, "\n");
  last = s_read, all = 0, since = host_ns();
}

// By how much this PC runs ahead of another, in milliseconds. The way there takes as long as the way back, so without the delays
// the readings of both have the same time to spare when both games run at the same time.
float ahead_of(int i) {
  const float here = s_spare[i].low(), there = s_peers[i].spare[s_me];
  if (here < -5 || there < -5) return 0;        // whoever is ahead by so much has to wait anyway
  return ((there - float(s_delay) * kFrame) - (here - float(s_peers[i].delay) * kFrame)) / 2;
}
void keep_step() {              // a third of a millisecond a frame, which nobody sees
  static uint32_t checked;
  static float ahead;
  if (s_read >= checked + 180) {
    checked = s_read, ahead = 0;
    if (!s_hosting) ahead = ahead_of(0);
    else for (int i = 1; i < s_count; ++i) if (!s_peers[i].gone) ahead = std::max(ahead, ahead_of(i));
    if (ahead < 1.5f) ahead = 0;
  }
  if (ahead <= 0) return;
  const float part = std::min(ahead, 0.33f);
  ahead -= part, port_waited(uint64_t(part * 1e6f));
}

// This player's new reading. The delay changes by leaving one out or giving one twice.
void add_mine(const Pad& mine, bool slow_frame) {
  static const bool fixed = std::getenv("FZGX_DELAY");
  static const int most = s_delay + 5;
  static uint32_t checked, changed, shortened, waits, slow, hold = 240, rest = hold;
  static int good, bad;         // so many times two seconds with a frame to spare, or with others waiting
  Stream& s = s_players[s_me];
  slow += slow_frame;
  if (!fixed && s_read >= checked + 120) {
    checked = s_read;
    const uint32_t all = s_hosting ? waits_for(s_me) : s_peers[0].late[s_me], now = all - waits;
    const float spare = s_hosting ? least_spare(s_me) : s_peers[0].least;
    waits = all;
    good = spare > 2 * kFrame ? 2 : spare > kFrame + 2 ? good + 1 : 0;
    rest = spare > 2 * kFrame ? 150 : hold;
    // One pause, for loading perhaps, is not the line's fault. And when this PC is too slow itself, more delay does not help.
    bad = slow >= 4 || now < 3 ? 0 : now >= 12 ? 2 : bad + 1;
    slow = 0;
    if (bad >= 2 && s_delay < most && s_read > changed + 150) {
      hold = shortened && s_read < shortened + 900 ? std::min(hold * 2, 3600u) : 240;    // it was too short: try again later
      s.add(mine), ++s_delay, changed = s_read, bad = 0;
      std::fprintf(stderr, "online: delay %d\n", s_delay);
    }
  }
  if (good >= 2 && s_delay > 1 && s_read > changed + rest && !std::memcmp(s.pads.back().bytes, mine.bytes, 2)) {
    --s_delay, changed = shortened = s_read, good = 0;          // no button changes just now, so nothing is lost
    std::fprintf(stderr, "online: delay %d\n", s_delay);
    return;
  }
  s.add(mine);
}

ImGuiWindowFlags plain() { return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove; }
} // namespace

void beat() { look(); }

bool wanted(int argc, char** argv) {
  s_program = argv[0], s_environment = SDL_CreateEnvironment(true);
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--online")) s_wanted = true;
    else if (!std::strcmp(argv[i], "--host")) s_wanted = s_chosen = s_hosting = true;
    else if (!std::strcmp(argv[i], "--join") && i + 1 < argc) {
      s_wanted = s_chosen = true, s_hosting = false;
      s_address = argv[++i];
      if (i + 1 < argc && argv[i + 1][0] != '-') s_code = plain_code(argv[++i]);
    }
    else s_image = argv[i];
  }
  return s_wanted;
}
bool on() { return s_on; }

bool lobby() {
  s_token = random_bits() | 1;
  if (const char* code = std::getenv("FZGX_CODE")) s_code = plain_code(code);           // for tests
  s_files = sum_files();
  if (const char* why = std::getenv("FZGX_ONLINE_NOTE")) s_error = why;         // from the game before: see stop()
  SDL_UnsetEnvironmentVariable(s_environment, "FZGX_ONLINE_NOTE");
  lobby_page::address = s_address, lobby_page::code = s_code;
  lobby_page::open();
  PADInit();
  if (aurora_get_window()) SDL_StartTextInput(aurora_get_window());
  bool open = false, start = false, out = false, closed = false;
  const char* wait_for = std::getenv("FZGX_PLAYERS");           // for tests: the host starts with so many
  uint64_t hello = 0, all_here = 0;
  while (!s_on) {
    while (!aurora_begin_frame()) {     // the window is hidden
      for (const AuroraEvent* e = aurora_update(); e && e->type != AURORA_NONE; ++e)
        if (e->type == AURORA_EXIT) port_quit();
      if (open) look();
      host_sleep(2000000);
    }
    const uint64_t now = host_ns();
    if (s_chosen && !open && s_error.empty()) {
      if (s_hosting && s_code.empty()) s_code = new_code();
      s_peers[0].used = s_hosting, open = open_socket();
      if (s_hosting && open) router::open(std::getenv("FZGX_PORT") ? std::atoi(std::getenv("FZGX_PORT")) : kPort);
      if (s_hosting && open) std::printf("online: the join code is %s\n", s_code.c_str());
    }
    if (open) {
      look();
      if (now - hello > kSecond / 10) {
        hello = now;
        if (s_hosting) {
          for (int i = 1; i < kPlayers; ++i) {
            if (!s_peers[i].used) continue;
            Writer w(LOBBY, s_peers[i].token);
            w.number(i, 1), w.number(guests() + 1, 1), w.number(host_ns(), 8);
            send(w, s_peers[i].address);
          }
        } else if (s_error.empty()) {
          Writer w(HELLO, s_token);
          w.text(version()), w.text(s_code), w.number(s_files, 8);
          send(w, s_peers[0].address);
        }
      }
      if (wait_for && s_hosting && guests() + 1 >= std::atoi(wait_for)) all_here = all_here ? all_here : now;
      if (all_here && now - all_here > 2 * kSecond) start = true;
    }
    lobby_page::View view{!s_chosen && s_error.empty(), s_hosting && s_error.empty() && guests() > 0, s_hosting && s_error.empty(), {}, {}};
    const auto say = [&](const std::string& line) { view.lines.push_back(line); };
    if (!s_error.empty()) say(s_error);
    else if (!s_chosen) say("VS Battle for two to four friends. One is the host; the others join with the host's address and code.");
    else if (s_hosting) {
      const std::string port = std::getenv("FZGX_PORT") ? std::getenv("FZGX_PORT") : std::to_string(kPort);
      view.invitation = router::state() == router::OPEN ? router::address() + " " + s_code : s_code;
      switch (router::state()) {
      case router::OPEN: say("Your address: " + router::address()); break;
      case router::ASKING: say("Asking your router to let your friends in ..."); break;
      case router::SHARED:
        say("Your internet provider shares your address with other homes, so friends cannot reach this PC. Let another one of you be the host. At home it works.");
        break;
      default:
        say("Your router did not open the port by itself. For friends elsewhere, open UDP port " + port + " to this PC in the router, and give them your address. At home it works as it is. A firewall on this PC has to let that port in too.");
      }
      say("Join code: " + s_code), say("Player 1: you");
      for (int i = 1; i < kPlayers; ++i)
        say("Player " + std::to_string(i + 1) + ": " + (s_peers[i].used ? std::to_string(std::lround(s_peers[i].trip)) + " ms" : "nobody yet"));
      if (guests()) say("Input delay: " + std::to_string(needed_delay()) + " frames");
    } else if (!s_guest_count) say("Looking for " + s_address + " ...");
    else say("You are player " + std::to_string(s_me + 1) + " of " + std::to_string(s_guest_count) + ". The host starts the game.");
    bool back = false;
    switch (lobby_page::draw(view)) {
    case lobby_page::HOST: s_chosen = s_hosting = true; break;
    case lobby_page::JOIN:
      s_chosen = true, s_hosting = false, s_address = lobby_page::address, s_code = plain_code(lobby_page::code);
      lobby_page::remember_address();
      break;
    case lobby_page::START: start = true; break;
    case lobby_page::BACK: view.first ? out = true : back = true; break;
    default: break;
    }
    aurora_end_frame();
    for (const AuroraEvent* e = aurora_update(); e && e->type != AURORA_NONE; ++e) {
      closed |= e->type == AURORA_EXIT;
      if (e->type == AURORA_SDL_EVENT) lobby_page::event(e->sdl), touch::click(e->sdl);
    }
    PADStatus four[4] = {};
    port_lobby_pads(four);
    lobby_page::pads(four);
    out |= closed;
    if (std::getenv("FZGX_HEADLESS") && !s_error.empty()) std::fprintf(stderr, "online: %s\n", s_error.c_str()), out = closed = true;
    if ((out || back) && open) tell_all(LEFT);
    if (out) router::close();
    if (closed) port_quit();
    if (out) break;
    if (back) {                 // to the first page, as if nothing had been chosen
      if (s_socket != INVALID_SOCKET) closesocket(s_socket), s_socket = INVALID_SOCKET;
      for (Peer& p : s_peers) p = {};
      router::close();
      s_chosen = s_hosting = open = start = false, s_guest_count = 0, all_here = 0;
      s_error.clear(), s_code.clear(), s_token = random_bits() | 1;
      continue;
    }
    if (start && guests()) start_as_host();
    // Few pictures, but a close look at the line: the measured time decides the delay.
    for (const uint64_t until = host_ns() + kSecond / 60; !s_on && host_ns() < until; host_sleep(500000)) if (open) receive();
  }
  if (aurora_get_window()) SDL_StopTextInput(aurora_get_window());
  return s_on;
}

// Nothing came for a while: the picture stays black behind the message.
static void draw_waiting() {
  if (!ImGui::GetCurrentContext() || !ImGui::GetFrameCount()) return;
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({size.x / 2, size.y / 2}, 0, {0.5f, 0.5f});
  ImGui::Begin("waiting", nullptr, plain() | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::TextUnformatted("Waiting for the other players ...");
  ImGui::End();
}

void pads(PADStatus* four) {
  if (!s_on) return;
  // Whichever controller was used last is this player's.
  for (int i = 0; i < 4; ++i)
    if (four[i].err == PAD_ERR_NONE && (four[i].button || std::abs(four[i].stickX) > 40 || std::abs(four[i].stickY) > 40)) { s_device = i; break; }
  const Pad mine = four[s_device].err == PAD_ERR_NONE ? pack(four[s_device]) : kNothing;
  static uint64_t last;
  add_mine(mine, host_ns() - last - s_waited > kSecond / 50);
  send_input();
  const uint64_t since = host_ns();
  note_missing();
  while (have() <= s_read) {
    host_sleep(200000);
    look();
    if (host_ns() - since > kSecond / 2) port_show_only(draw_waiting);
  }
  waited(host_ns() - since);
  for (int i = 0; i < s_count; ++i)
    if (i != s_me) s_spare[i].add(float(double(int64_t(since - s_players[i].came[s_read - s_players[i].first])) / 1e6));
  keep_step();
  for (int i = 0; i < 4; ++i) {
    four[i] = {};
    four[i].err = PAD_ERR_NO_CONTROLLER;
    if (i < s_count) four[i] = unpack(s_players[i].pads[s_read - s_players[i].first]);
  }
  ++s_read;
  forget_old();
  last = host_ns(), s_waited = 0;
}

int motor(int port) { return !s_on ? port : port == s_me ? s_device : -1; }

void draw() {
  if (!s_on || host_ns() > s_note_until || !ImGui::GetCurrentContext() || !ImGui::GetFrameCount()) return;
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({size.x / 2, size.y * 0.12f}, 0, {0.5f, 0});
  ImGui::SetNextWindowBgAlpha(0.6f);
  ImGui::Begin("note", nullptr, plain() | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::TextUnformatted(s_note.c_str());
  ImGui::End();
}

void restart(bool online) {
  std::vector<const char*> command{s_program.c_str()};
  if (!s_image.empty()) command.push_back(s_image.c_str());
  if (online) command.push_back("--online");
  command.push_back(nullptr);
  port_let_go();
  if (s_socket != INVALID_SOCKET) closesocket(s_socket), s_socket = INVALID_SOCKET;
#ifdef __ANDROID__
  android::restart(online, SDL_GetEnvironmentVariable(s_environment, "FZGX_ONLINE_NOTE"));
#endif
  host_become(command.data(), SDL_GetEnvironmentVariables(s_environment));
  const SDL_PropertiesID how = SDL_CreateProperties();
  SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, command.data());
  SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, s_environment);      // as it was before this one changed it
  SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_INHERITED);
  if (!SDL_CreateProcessWithProperties(how)) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "F-Zero GX", SDL_GetError(), nullptr);
  std::_Exit(0);
}

void quit() {
  if (s_on) tell_all(LEFT), s_on = false, router::close();
  if (s_socket != INVALID_SOCKET) closesocket(s_socket), s_socket = INVALID_SOCKET;
}
} // namespace online

extern "C" {
// The time until the next frame, with an eye on the line.
void port_online_sleep(unsigned long long ns) {
  const unsigned long long until = host_ns() + ns;
  for (unsigned long long now; (now = host_ns()) < until; host_sleep(std::min(until - now, 1000000ull))) online::beat();
}
int port_online(void) { return online::s_on; }
int port_online_view(void) { return online::s_on ? online::s_me : -1; }
}
