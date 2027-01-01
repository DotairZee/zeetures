/*
 *  HandSwing.h
 *  openc2e (Zeetures)
 *
 *  Two creatures walking hand in hand (HandHolding.h), their hands swinging:
 *  which pictures of their arms, in which step of their walks. The owner
 *  chose this of ten filmed ways (2026-12-29: "hands swinging"), after
 *  "opposite hands -- so if there is a creature in a layer above, its
 *  inner-hand should be held, and the creature in a layer below should have
 *  its outer-hand held".
 *
 *  The one led is drawn in front, a little behind the one who leads, and
 *  gives the arm on its far side; the one who leads gives its near arm. An
 *  arm has four painted angles for its upper part and four for its forearm,
 *  so sixteen places for its hand in each step of the walk. Their walks are
 *  put in step with each other, and the arms for a whole turn of both are
 *  chosen together, so that the two hands meet in every step, swing to and
 *  fro, and never change by much at once. Nothing is turned or bent: every
 *  picture is the breed's own.
 *
 *  Pure: no world, no creature (unit tests). Lengths are px; "forward" is
 *  the way they walk, up is minus.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <vector>

namespace HandSwing {

constexpr int ARMS = 16; // (upper arm's picture * 4 + forearm's)

struct Hand {
	float forward = 0, y = 0; // from its neck, and from the floor
	float swing = 0; // forward of its shoulder
	bool face = false; // over its own face
};
struct Step { // one pose of a walk
	float forward = 0; // how far its neck has come since the first
	Hand hand[ARMS];
};
struct Walk {
	std::vector<Step> steps; // (up to 8)
	float length = 0; // how far one turn of it takes the creature
	float height = 0; // its neck's, over the floor
	float stride() const { return steps.empty() ? 0 : length / steps.size(); }
};

struct Beat {
	int led = 0, leader = 0; // the pose of each one's walk
	int ledArm = 0, leaderArm = 0;
	float give = 0; // how much further back than `gap` the one led is
	float apart = 0; // how far the hands are from meeting
};
struct Plan {
	std::vector<Beat> beats; // a whole turn, over and over (empty: none found)
	int perStep = 1; // beats to each step of the leader's
	float gap = 0; // how far the led one's neck is behind the leader's
	float cost = 0, worst = 0; // worst: the furthest `apart`
	bool ok() const { return !beats.empty(); }
};

// how many steps each takes while the other takes its own: short legs take
// two or three to a long one's one
void stepsEach(float ledStride, float leaderStride, int& led, int& leader);

// young: one of them is a baby or a child (a smaller swing)
Plan find(const Walk& led, const Walk& leader, bool young);

// The arms of two who stand (or are not in step): which pictures bring the
// hands together where they are now. `at`: the hands' places, forward and y in
// the same frame for both. Returns how far apart they are at best; the arms
// are as they were (ledArm, leaderArm) if another pair is hardly nearer.
float meet(const Hand led[ARMS], const Hand leader[ARMS], int& ledArm, int& leaderArm);

// ... of two who stand face to face, each giving the arm on the viewer's
// side: joined between them if they can be, and as near as may be to
// `height` (y)
float meetFacing(const Hand a[ARMS], const Hand b[ARMS], float height, int& armA, int& armB);
// ... and how far b would best move (forward: px) for it, a small step at most
float stepToMeet(const Hand a[ARMS], const Hand b[ARMS], float height);
// ... and how far b can step back (the way `way`, 1 or -1; 24 px at most) and
// keep hold
float stepBack(const Hand a[ARMS], const Hand b[ARMS], float height, int way);

// The arm that holds nothing, out of the way: hanging at its own side, a
// little back, not over the one in front of it
int tucked(const Hand hands[ARMS]);

} // namespace HandSwing
