#pragma once

// The heart over the heads of two creatures that have just mated (the owner,
// 2027-01-01: "put a little heart over their heads for about three seconds
// that animates in and then animates away", where a hivemind's sign sits; of
// four drawn, the one that pops in and bursts into little hearts). Our own
// drawing, made here pixel by pixel. Thoughts.cpp draws it, in place of the
// hive's sign while it lasts.

#include <memory>

class Agent;
class creaturesImage;

namespace HeartSign {

bool on(); // Preferences: "Mating hearts" (on by default)
void setOn(bool on);

void mated(Agent* one, Agent* other); // (Breeding.cpp)
void reset(); // at each world load

// the heart to draw over this creature now: its picture and frame (both
// square, its middle in their middle); false for none
bool shown(Agent* creature, std::shared_ptr<creaturesImage>& picture, unsigned int& frame);
Agent* mateOf(Agent* creature); // whom it mated with, while its heart is up

// ---- the parts below need no world (the unit tests) ----
constexpr float LASTS = 30, BURSTS = 21; // ticks: gone, and bursting from
constexpr int GROWING = 3, WHOLE = 3, BIG = 4, BURST = 5, BURST_FRAMES = 24, FRAMES = BURST + BURST_FRAMES;
// which of its pictures `age` ticks after they mated: GROWING small ones,
// whole, bigger for a beat, then the burst; -1 for none
int frameAt(float age);
// how far to move this one's heart along, for the two not to hide each other:
// dx, dy from the other's head to its own; side: 1 it stands on the right of
// the other, -1 on the left
float apart(float dx, float dy, int side);

} // namespace HeartSign

/* vim: set noet: */
