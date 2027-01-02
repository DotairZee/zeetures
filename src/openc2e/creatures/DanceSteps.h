/*
 *  DanceSteps.h
 *  openc2e (Zeetures)
 *
 *  The dances creatures do (Dancing.h): which of its painted poses a body
 *  takes at each beat, and which dance suits whom and when. The owner chose
 *  them from a moving mock-up (2027-01-01: "Build it all").
 *
 *  A pose is a figure 0-3 for each of twelve parts, in this order: body,
 *  head, then thigh, shin, and foot of one leg and of the other, then upper
 *  arm and forearm of one arm and of the other. The first leg and arm are
 *  those on its far side. Nothing is bent or stretched: a limb turns at its
 *  joint from one of the breed's pictures to the next, as in a walk
 *  (SmoothMovement.cpp).
 *
 *  All who dance keep the same time, the world's own clock, so those who
 *  dance together are in step: six ticks to a beat, a hundred beats a minute.
 *
 *  Pure: no world, no creature (unit tests).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <array>
#include <string>
#include <vector>

namespace DanceSteps {

// (saved in this order: a new one goes at the end, before TAP)
enum Dance { BOP, HIGH_KICKS, TWIRL, JUMP_FOR_JOY, SLOW_DANCE, CONGA, STOMP, CLOCKWORK, RAIN_DANCE, DANCES, TAP = DANCES, ALL }; // (TAP: not a dance, a shy one's foot)
constexpr int BEAT = 6; // ticks

enum Way { AHEAD, TURNED, TO_US, FROM_US }; // the way it faces in a pose, by the way it faced to begin with
struct Key {
	int at = 0; // the tick of the dance at which it begins to move ...
	int over = 1; // ... and how many it takes
	const char* pose = "";
	Way way = AHEAD;
	int leap = 0, air = 0; // it leaves the floor now: px at the top, and for how many ticks
	float forward = 0; // a step of this many px (the conga)
	bool thump = false; // its foot comes down hard
};
struct Steps {
	const char* key; // "bop"
	const char* name; // "the bop" (British)
	int length; // ticks, over and over
	bool eyesShut;
	int face; // its expression (1 happy, 3 angry, 0 none)
	std::vector<Key> keys;
};
const Steps& steps(int dance);
int fromKey(const std::string& key); // -1: none so called
// the key a dance is at at that tick of it
int keyAt(int dance, unsigned int tick);
// a key's pose as the engine reads one (SkeletalCreature::setPose), for one
// who set off facing east or west; the tail as it is
std::string poseFor(const Key& k, bool east);

// ---- who dances, and when ----
struct Mood {
	int stage = 4; // 0 baby ... 6 senile
	float love = 1; // its gene for dancing: 0 never, 1 usual, 2 strongly (Nature.h)
	float boldness = 0, sociability = 0, energy = 0, temper = 0; // z-scores
	float pain = 0, hunger = 0, tired = 0, sleepy = 0, fear = 0, boredom = 0, anger = 0; // 0-1
	bool grieving = false; // one it loved died not long ago
	bool dancer = false; // it has the Dancer quirk
};
struct Scene {
	float music = 0; // how well it hears some (0-1)
	bool handPlays = false;
	float handBond = 0; // -1..1: how it feels about the hand
	float others = 0; // those dancing near it, each by how it feels about them: about 1 for a friend, 0.4 for a stranger
	float news = 0; // something good has just happened (0-1)
	bool rain = false; // on it
	bool rainLover = false;
	bool courting = false; // one it is drawn to is beside it
	bool evening = false;
};
// how fit it is to dance, 0-1: pain, fear, hunger, weariness, anger, and grief stop it
float fit(const Mood& m);
constexpr float STOPS = 0.3f; // less fit than this, one dancing stops
// how much it wants to, 0-1
float wish(const Mood& m, const Scene& s);
// the chance that it begins, each second
float chance(float wish);
// the chance that one who wants to dance only taps a foot
float shy(const Mood& m, const Scene& s);

struct Choice {
	int genus = 1; // 1 norn, 2 grendel, 3 ettin
	bool news = false, rain = false, romance = false, shows = false; // (shows: it would be seen: courting alone, or a show-off)
	int seen = -1; // what those near it dance, or -1
	int favourite = BOP;
};
int choose(const Choice& c);

// ---- dances known ----
// how well a creature does each, 0-1: by doing, and while it is young by watching
using Known = std::array<float, DANCES>;
// those anyone may do at any time (the others have their occasions)
bool everyday(int dance);
// what one of that kind would dance if it had never seen any; `luck` 0-1 is its own
int inborn(int genus, float luck);
int favouriteOf(const Known& known, int own);
void practise(Known& known, int dance, float seconds);
void watch(Known& known, int dance, float seconds, int stage);
// how far behind the beat it is, in ticks
int late(int stage, float skill);

} // namespace DanceSteps
