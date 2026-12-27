// Online play: every PC runs the whole game, and only what the controllers say travels. The host collects it and sends it to all.
#pragma once
#include <cstdint>
struct PADStatus;

namespace online {
bool wanted(int argc, char** argv);     // --online, --host or --join ADDRESS CODE; call it first
bool lobby();                           // the page before the game starts; false: the player goes back
bool on();                              // a session runs
void ready_for_frame();                 // waits for the others, with a message when it takes long
void pads(PADStatus* four);             // this PC's controllers in, everybody's out
int motor(int port);                    // which of this PC's controllers belongs to a port of the game, or -1
void beat();                            // looks for packets; often
void draw();                            // messages, into the frame that is about to be shown
void quit();                            // tells the others
[[noreturn]] void restart(bool online);   // the program again, with or without the lobby
} // namespace online
