#include "router.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define closesocket ::close
#endif

#include <SDL3/SDL.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <miniupnpc.h>
#include <upnpcommands.h>

namespace router {
namespace {
constexpr int kUsual = 7475, kTries = 5;
constexpr int kSeconds = 28800;
constexpr const char* kLease = "28800";         // the same, in case that close() never comes

struct Job {
  int port;
  std::string address, outside;                 // written before the state
  UPNPUrls urls{};
  IGDdatas data{};
  bool found = false;
  uint32_t gateway = 0;                         // of NAT-PMP, when that opened the port
  std::atomic<State> state{ASKING};
  std::atomic<bool> leave{false};
};
std::shared_ptr<Job> s_job;                     // the thread keeps its own: it may outlive close()

// ---- NAT-PMP (RFC 6886): one small packet to the router and one back ----
uint32_t find_gateway() {       // as in a packet; 0: not known
  if (const char* test = std::getenv("FZGX_UPNP")) return inet_addr(test);
#ifdef _WIN32
  MIB_IPFORWARDROW row{};
  return GetBestRoute(0, 0, &row) == NO_ERROR ? row.dwForwardNextHop : 0;
#else
  if (FILE* f = std::fopen("/proc/net/route", "r")) {
    char line[256];
    unsigned to, over, found = 0;
    while (!found && std::fgets(line, sizeof line, f))
      if (std::sscanf(line, "%*s %x %x", &to, &over) == 2 && to == 0) found = over;
    std::fclose(f);
    if (found) return found;
  }
  // Android does not tell. Nearly every router at home has the first address of its network. connect() sends nothing here.
  uint32_t mine = 0;
  const int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in at{};
  at.sin_family = AF_INET, at.sin_port = htons(9), at.sin_addr.s_addr = inet_addr("192.0.2.1");
  socklen_t size = sizeof at;
  if (s >= 0 && !connect(s, reinterpret_cast<sockaddr*>(&at), sizeof at) && !getsockname(s, reinterpret_cast<sockaddr*>(&at), &size)) mine = ntohl(at.sin_addr.s_addr);
  if (s >= 0) ::close(s);
  return mine ? htonl((mine & 0xFFFFFF00) | 1) : 0;
#endif
}

bool pmp(uint32_t gateway, const uint8_t* question, int size, uint8_t* answer, int expected) {
  const auto s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in at{};
  at.sin_family = AF_INET, at.sin_port = htons(5351), at.sin_addr.s_addr = gateway;
#ifdef _WIN32
  const DWORD wait = 300;
#else
  const timeval wait{0, 300000};
#endif
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof wait);
  bool good = false;
  if (!connect(s, reinterpret_cast<sockaddr*>(&at), sizeof at))
    for (int i = 0; i < 3 && !good; ++i) {
      send(s, reinterpret_cast<const char*>(question), size, 0);
      good = recv(s, reinterpret_cast<char*>(answer), expected, 0) == expected && answer[0] == 0 && answer[1] == question[1] + 128 && !answer[2] && !answer[3];
    }
  closesocket(s);
  return good;
}
// Opens the port, or closes it: 0 seconds. The router may choose another one outside. 0: it does not.
int pmp_map(uint32_t gateway, int port, int seconds) {
  const uint8_t question[12] = {0, 1, 0, 0, uint8_t(port >> 8), uint8_t(port), uint8_t(seconds ? port >> 8 : 0), uint8_t(seconds ? port : 0),
      0, 0, uint8_t(seconds >> 8), uint8_t(seconds)};
  uint8_t answer[16];
  return pmp(gateway, question, sizeof question, answer, sizeof answer) ? answer[10] << 8 | answer[11] : 0;
}

State ask_pmp(Job& job) {
  const uint32_t gateway = find_gateway();
  const uint8_t question[2] = {};
  uint8_t a[12];
  if (!gateway || !pmp(gateway, question, sizeof question, a, sizeof a)) return NO_ANSWER;
  if (a[8] == 10 || (a[8] == 172 && a[9] >> 4 == 1) || (a[8] == 192 && a[9] == 168) || (a[8] == 100 && a[9] >> 6 == 1)) return SHARED;
  const int outside = pmp_map(gateway, job.port, kSeconds);
  if (!outside) return NO_ANSWER;
  char text[64];
  std::snprintf(text, sizeof text, outside == kUsual ? "%d.%d.%d.%d" : "%d.%d.%d.%d:%d", a[8], a[9], a[10], a[11], outside);
  job.address = text, job.gateway = gateway;
  return OPEN;
}

void take_back(Job& job) {
  if (job.gateway) pmp_map(job.gateway, job.port, 0);
  if (!job.outside.empty()) UPNP_DeletePortMapping(job.urls.controlURL, job.data.first.servicetype, job.outside.c_str(), "UDP", nullptr);
  job.outside.clear();
}

State ask_upnp(Job& job) {
  int wrong = 0;
  // FZGX_UPNP=127.0.0.1: tests have a router of their own there
  UPNPDev* const devices = upnpDiscover(2000, std::getenv("FZGX_UPNP"), nullptr, UPNP_LOCAL_PORT_ANY, 0, 2, &wrong);
  char here[64] = {}, outside[64] = {};
  const int kind = devices ? UPNP_GetValidIGD(devices, &job.urls, &job.data, here, sizeof here, outside, sizeof outside) : 0;
  freeUPNPDevlist(devices);
  job.found = kind != 0;
  if (kind == 2) return SHARED;
  if (kind != 1) return NO_ANSWER;
  if (!outside[0] && UPNP_GetExternalIPAddress(job.urls.controlURL, job.data.first.servicetype, outside) != UPNPCOMMAND_SUCCESS) return NO_ANSWER;
  const std::string port = std::to_string(job.port);
  for (int i = 0; i < kTries; ++i) {            // another computer at home may have the first one
    const std::string at = std::to_string(job.port + i);
    const auto map = [&](const char* lease) {
      return UPNP_AddPortMapping(job.urls.controlURL, job.data.first.servicetype, at.c_str(), port.c_str(), here, "F-Zero GX", "UDP", nullptr, lease);
    };
    int result = map(kLease);
    if (result == 725) result = map("0");       // it knows no end
    if (result == UPNPCOMMAND_SUCCESS) {
      job.outside = at;
      job.address = outside + (job.port + i == kUsual ? "" : ":" + at);
      return OPEN;
    }
    std::fprintf(stderr, "online: the router does not open port %s: %d\n", at.c_str(), result);
    if (result != 718) break;                   // not because it is taken
  }
  return NO_ANSWER;
}

int SDLCALL work(void* given) {
  const std::unique_ptr<std::shared_ptr<Job>> own(static_cast<std::shared_ptr<Job>*>(given));
  Job& job = **own;
  State result = ask_pmp(job);
  if (result == NO_ANSWER) result = ask_upnp(job);
  std::fprintf(stderr, "online: the router: %s\n", result == OPEN ? ("friends join at " + job.address).c_str() : result == SHARED ? "the address is shared with other homes" : "no answer");
  job.state = result;
  while (!job.leave) SDL_Delay(20);
  take_back(job);
  if (job.found) FreeUPNPUrls(&job.urls);
  job.state = OFF;
  return 0;
}
} // namespace

void open(int port) {
  if (s_job || (std::getenv("FZGX_HEADLESS") && !std::getenv("FZGX_UPNP"))) return;     // no test opens a real router
  s_job = std::make_shared<Job>();
  s_job->port = port;
  auto* const given = new std::shared_ptr<Job>(s_job);
  if (SDL_Thread* const thread = SDL_CreateThread(work, "router", given)) SDL_DetachThread(thread);
  else delete given, s_job.reset();
}

void close() {
  if (!s_job) return;
  s_job->leave = true;
  if (s_job->state == OPEN) for (int i = 0; i < 100 && s_job->state != OFF; ++i) SDL_Delay(10);
  s_job.reset();
}

State state() { return s_job ? s_job->state.load() : OFF; }
std::string address() { return state() == OPEN ? s_job->address : ""; }
} // namespace router
