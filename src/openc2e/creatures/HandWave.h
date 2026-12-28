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
// has its attention held on the hand, over everything else
// (oldCreature::updateWave; its head turns to it,
// SkeletalCreature::lookAtHand) until told to "look" at something else, or
// the hand or it goes out of earshot, or it falls asleep. What it does with
// no thing (walking, resting) goes on (Caitlin, 2026-12-09: "keep their
// attention undividedly on the hand until a fail state is reached"), and the
// hand's words are about the hand (Language::heard). A group waved at
// together takes the hand's next words as meant for them (answerHand).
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
constexpr float ON_FACE = 18.0f; // on it, whatever is behind
// the clock the samples are timed by (ms)
uint64_t nowMs();

// a head this close to the waving (px) is being waved at (OPENC2E_WAVE_RANGE;
// Caitlin: "within 0 to ~50 pixels"; doubled to 100 on her word, 2026-12-09:
// "let's try doubling it")
float range();
// for this long (ms) it turns to the hand (OPENC2E_WAVE_MS; "a minimum of
// 2.5 or 3 full seconds"; 2 since 2026-12-16, on her word: "just
// sliiiightly sooner")
uint64_t holdMs();

} // namespace HandWave
