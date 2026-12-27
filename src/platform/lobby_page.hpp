// The page of online play before the game starts: chosen with a controller, the keyboard or the mouse. online.cpp does what it says.
#pragma once
#include <SDL3/SDL_events.h>
#include <dolphin/pad.h>
#include <string>
#include <vector>

namespace lobby_page {
enum Action { NOTHING, HOST, JOIN, START, BACK };       // BACK: to the first page, or from there to the game
struct View {
  bool first;                           // nothing chosen yet: host or join
  bool can_start;                       // the host, when somebody is there
  bool hosting;
  std::vector<std::string> lines;       // what there is to say
  std::string invitation;               // the host: address and code, for the friends
};
extern std::string address, code;       // what the player typed

void open();                            // reads the address of the last time
void remember_address();
void event(const SDL_Event& event);
void pads(const PADStatus* four);
Action draw(const View& view);          // and what was chosen since the last time
} // namespace lobby_page
