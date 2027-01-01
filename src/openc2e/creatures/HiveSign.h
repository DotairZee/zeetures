#pragma once

// The sign over a hivemind's members (Plague Bunni: "something should give a
// small visual indication ... so you can see it spread amongst your
// population"; owner, 2026-12-24: of twelve drawn, one big honeycomb cell over
// the head). Our own drawing, made here pixel by pixel.
//
// Each hive has a color of its own, kept with the world. The cell grows in
// as a creature joins, and brightens as a lesson is shared: first the one who
// learned it, then each who hears it, the nearer sooner.
//
// The Hivemind Ettins (HiveQueen.h) wear it too, in their queens' green, which
// no other hive gets (owner, 2027-01-01). Not the collective (Collective.h),
// which has a look of its own. Thoughts.cpp draws it, with the sleeping's Zs.

#include <memory>
#include <ostream>
#include <sstream>
#include <string>

class Agent;
class creaturesImage;

namespace HiveSign {

bool on(); // Preferences: "Hiveminds", under "Signs over creatures" (on by default)
void setOn(bool on);
// whether that box is there: an installed breed has the hivemind (in what its
// founders are born with, its rules, or its genome, as the Hivemind Ettins do),
// or someone in this world is in a hive (owner, 2027-01-01)
bool offered();

void tick(); // each world tick: who is in which hive
void reset(); // at each world load
// one member's lesson reached another: both signs brighten
void lesson(Agent* from, Agent* to);

// the sign to draw over this creature now: its picture and frame (both
// square, its middle in their middle), and how far to nudge it up; false for none
bool shown(Agent* creature, std::shared_ptr<creaturesImage>& picture, unsigned int& frame, float& up);

// ---- the parts below need no world (the unit tests) ----
constexpr int COLORS = 6, BRIGHTS = 5, SIZES = 3;
constexpr int QUEENS = COLORS; // the Hivemind Ettins' color, after those the other hives share
// how it looks `age` ticks after joining: 0-2 the small cells, 3 whole
int growth(float age);
// how bright (0-1) `since` ticks after a lesson reached it (negative: not yet)
float glow(float since);
int colorOf(const std::string& hive); // 0 to COLORS - 1, the next free one for a new hive (or QUEENS)

void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace HiveSign

/* vim: set noet: */
