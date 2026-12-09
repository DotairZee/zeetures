#pragma once

#include <cstdint>

class Agent;

// The hand waved in front of creatures to get their attention (Caitlin, a
// playtester, 2026-12-09: "rapid cursor movement for minimum 3 seconds
// within zero to 50 (or maybe anywhere up to 100) pixels diverts attention
// to hand"; owner, 2026-12-09: build it). The pointer's moves are sampled as
// they come (PointerAgent::handleEvent); the hand is waving while it turns
// back on itself, across or up and down, at least twice in the last
// moments. A creature whose head is near where it waves for long enough
// looks at the hand and keeps looking (oldCreature::updateWave) until told
// to look at something else, or the hand or it goes out of range; it can
// still walk off or fall asleep (HomeostatMind's callSpan). A group waved
// at together takes the hand's next words as meant for them (answerHand).
namespace HandWave {

// a move of the pointer, to (x, y) in world coordinates
void sample(float x, float y);
// the hand is waving now
bool waving();
// how far (px) the point (x, y) is from where the hand is waving (the box
// its last moments of waving cover), or a very large number when it is not
// waving
float distanceTo(float x, float y);
// where a creature's head is, in world coordinates (its head picture's
// point, else the middle of its top quarter)
void headOf(Agent* creature, float& x, float& y);
// the hand is at its face: the pointer within this many px of its head
// (answerHand: the hand at a creature's face means the hand, not a thing
// behind it)
constexpr float AT_FACE = 40.0f;
// the clock the samples are timed by (ms)
uint64_t nowMs();

// a head this close to the waving (px) is being waved at (OPENC2E_WAVE_RANGE)
float range();
// for this long (ms) it turns to the hand (OPENC2E_WAVE_MS)
uint64_t holdMs();
// and it keeps looking until the hand is this far from its head (px)
float releaseRange();

} // namespace HandWave
