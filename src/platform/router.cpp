#include "router.hpp"

#include <SDL3/SDL.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <miniupnpc.h>
#include <upnpcommands.h>

namespace router {
namespace {
constexpr int kUsual = 7475, kTries = 5;
constexpr const char* kLease = "28800";         // seconds, in case that close() never comes

struct Job {
  int port;
  std::string address, outside;                 // written before the state
  UPNPUrls urls{};
  IGDdatas data{};
  bool found = false;
  std::atomic<State> state{ASKING};
  std::atomic<bool> leave{false};
};
std::shared_ptr<Job> s_job;                     // the thread keeps its own: it may outlive close()

void take_back(Job& job) {
  if (!job.outside.empty()) UPNP_DeletePortMapping(job.urls.controlURL, job.data.first.servicetype, job.outside.c_str(), "UDP", nullptr);
  job.outside.clear();
}

State ask(Job& job) {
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
  const State result = ask(job);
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
