#include "machines.hpp"
#include "machines.h"

#include <algorithm>
#include <cstdio>
#include <iterator>

namespace machines {
namespace {
constexpr int kMachines = 41, kOwn = kMachines;         // the game's, and one that the player built
int s_machine = 6;                                      // Blue Falcon

struct Value { const char *heading, *title, *format, *help; };
// What each one does is read from the physics of the game (coli_b.c); the names in quotes are those of the players who found them.
constexpr Value kValues[] = {
    {"Body", "Weight", "%.0f kg", "Heavy machines push others away, but turn more slowly."},
    {nullptr, "Damage taken", "x %.2f", "Lower is better. What the energy loses in each hit is multiplied by this."},
    {"Speed", "Acceleration", "%.2f", "How fast it gains speed."},
    {nullptr, "Top speed", "%.3f", "How much speed it holds without a boost."},
    {nullptr, "Boost strength", "%.1f", "The push of each boost and boost plate."},
    {nullptr, "Boost length", "%.2f s", "How long a boost lasts. A boost plate gives half of it."},
    {"Cornering", "Steering force", "%.0f", "How hard the stick turns it. Heavy machines need more. \"Turn movement\""},
    {nullptr, "Grip", "%.3f", "How fast it goes where its nose points. Low: it drifts outwards. \"Turn tension\""},
    {nullptr, "Turn-in", "%.0f deg", "How far it pushes to the inside while you steer. \"Turn reaction\""},
    {nullptr, "Speed lost in turns", "%.3f", "Lower is better. What moving sideways costs. \"Turning deceleration\""},
    {nullptr, "Strafe angle", "%.0f deg", "How far L or R alone move it to the side. \"Strafe\""},
    {nullptr, "Strafe steering", "%.0f", "How much more it turns with L or R held to the inside. \"Slide turn\""},
    {"Drifting", "Holds until", "%.2f", "How much sideways motion it takes to start a slide. \"Grip 1\""},
    {nullptr, "Recovery", "%.2f", "High: a slide ends sooner. Low: it goes on for longer. \"Grip 3\""},
    {nullptr, "Turning resistance", "%.2f", "High: the nose turns less during a slide. \"Grip 2\""},
    {nullptr, "Speed kept in a drift", "%.2f", "High: drifting costs less speed. \"Drift acceleration\""},
    {nullptr, "Grip after a tap", "%.0f", "Frames of full grip after you let go of the accelerator and press it again."},
};
static_assert(std::size(kValues) == PORT_MACHINE_VALUES);
} // namespace

bool choosing() { return port_machine_choosing() != 0; }
void look() {
  if (const int now = port_machine_now(); now >= 0) s_machine = now;
}
int count() {
  PortMachine m;
  return port_machine(0, &m) ? 1 + PORT_MACHINE_VALUES : 1;
}

controls::Row row(int i) {
  PortMachine m;
  if (!port_machine(s_machine, &m)) s_machine = 6;      // the race with the player's own one is over
  if (!port_machine(s_machine, &m)) return {"No machines yet", "", "The game has not loaded them. Open this page again in a moment."};
  if (i == 0) {
    controls::Row r{"Machine", m.name, "", true};
    if (m.ratings[0])
      r.help = std::string("The game shows: Body ") + m.ratings[0] + ", Boost " + m.ratings[1] + ", Grip " + m.ratings[2] + ". Below is what it does not show.";
    else
      r.help = "Your own machine: the values of its three parts together.";
    r.help += " The bars compare all machines.";
    return r;
  }
  const Value& v = kValues[i - 1];
  const float mine = m.values[i - 1];
  int higher = 0, same = 0;
  for (int k = 0; k < kMachines; ++k) {
    PortMachine other;
    if (k == s_machine || !port_machine(k, &other)) continue;
    higher += other.values[i - 1] > mine;
    same += other.values[i - 1] == mine;
  }
  char text[32];
  std::snprintf(text, sizeof text, v.format, mine);
  const int others = s_machine == kOwn ? kMachines : kMachines - 1;
  controls::Row r{v.title, text, std::string(m.name) + ", place " + std::to_string(higher + 1) + " of " + std::to_string(others + 1) + ". " + v.help};
  r.heading = v.heading;
  r.bar = 1 - (float(higher) + 0.5f * float(same)) / float(others);
  return r;
}

bool change(int, int by) {
  PortMachine m;
  const int all = port_machine(kOwn, &m) ? kMachines + 1 : kMachines;
  if (!port_machine(0, &m)) return false;
  s_machine = (s_machine + by + all) % all;
  return true;
}
} // namespace machines
