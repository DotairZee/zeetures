#pragma once

// C2 swimming, phase 1 (Swimming.cpp): the sums, apart from the world so
// they can be tested. A swimmer is moved by the middle of its body, not by
// a foot. Up and down, each world tick (C2: 10 a second):
//
//   - buoyancy and gravity together pull the body's middle toward its float
//     line (the water's surface: there its head is above the water, as the
//     surface swim poses draw it), harder the further it is from it, up to
//     MOST_LIFT (all of it under water, it floats up no faster);
//   - water drag takes a share of its speed;
//   - below the float line by more than SWIM_UP_DEPTH it also swims up.
//
// Across, it eases toward the paddling speed the way it is going.

#include <algorithm>
#include <cmath>
#include <vector>

namespace SwimPhysics {

constexpr float FLOAT_PULL = 0.15f; // px/tick^2 for each px from the float line
constexpr float MOST_LIFT = 0.5f; // px/tick^2: the most it pulls, either way
constexpr float DRAG_UP = 0.80f; // share of up-and-down speed kept each tick
constexpr float SWIM_UP = 0.6f; // px/tick^2: swimming up, when deep
constexpr float SWIM_UP_DEPTH = 18.0f; // px below the float line: swims up from here
constexpr float PADDLE_SPEED = 1.4f; // px/tick (14 px a second), an adult's
constexpr float PADDLE_EASE = 0.2f; // share of the way to that speed each tick
constexpr float MOST_REACH = 95.0f; // px: a floor this far above the surface can be climbed onto (about a creature's height: Home's west sea is walled by rocks 90 px high)
constexpr float LEAST_REACH = -4.0f; // px: and one level with it (to 4 px below), as Home's west shore (room 128)
constexpr float WADE_DEPTH = 55.0f; // px: water no deeper than this is waded (Room::WADE_DEPTH)

struct Body {
	float y = 0, vy = 0; // the middle of the body, and its speed (down +)
	float vx = 0;
};

// one tick up and down: floatLine is the surface's y; bed the bottom's
// push: how hard it swims up when deep (0: it cannot, asleep or unconscious; 1: skilled)
inline void stepUpDown(Body& b, float floatLine, float bed, float push) {
	const float depth = b.y - floatLine;
	float a = -std::clamp(FLOAT_PULL * depth, -MOST_LIFT, MOST_LIFT);
	if (depth > SWIM_UP_DEPTH)
		a -= SWIM_UP * push;
	b.vy = (b.vy + a) * DRAG_UP;
	b.y += b.vy;
	if (b.y > bed - 8) { // (on the bottom)
		b.y = bed - 8;
		b.vy = std::min(b.vy, 0.0f);
	}
}

// one tick across: way -1 west, 0 still, 1 east; pace the life stage's
inline void stepAcross(Body& b, int way, float pace) {
	b.vx += (way * PADDLE_SPEED * pace - b.vx) * PADDLE_EASE;
}

// whether the water here is deep enough to swim in (not waded)
inline bool deepEnough(float surface, float bed) {
	return bed - surface > WADE_DEPTH;
}

// whether a floor at floorY, beside water whose surface is at `surface`,
// is a ledge a swimmer can climb out onto
inline bool climbable(float surface, float floorY, float most = MOST_REACH) {
	return floorY <= surface - LEAST_REACH && floorY >= surface - most;
}

// ---- learning to swim (owner, 2026-12-14: progressive stages over
// experience, with genetic aptitude, learning by watching, and age) ----
//
// Three skills, each from 0 (never swum) toward its ceiling, each learned
// from its own practice:
//   stayUp  staying up: from time afloat. A novice floats low, bobbing,
//           its mouth now and then under, and tires: after a while
//           treading water it sinks lower, under, and must find a way out
//           or run out of breath. A practised swimmer floats high and
//           keeps going for many minutes.
//   stroke  paddling: from distance paddled (or tried: against a wall too).
//           Speed, the push up from deep,
//           and how high a ledge it can climb onto.
//   wayOut  finding the way out: from hauling out. How far along the water
//           it notices a way out; and the ways out it has used (or seen
//           another use) it remembers, and heads for from anywhere in range.
// Pace: the Swimming gene (a z-score) doubles or halves it at +-2 and sets
// the ceiling (0.5 to 1: some never become strong swimmers); the young
// learn faster, the old slower. Watching a better swimmer nearby teaches a
// little of its staying up and stroke, and watching it haul out teaches
// that way out. An average adult paddles competently (0.6) after about five
// half-minute dunks.

struct Exit {
	float x = 0, y = 0; // where it stood after climbing out (its floor), or the shallows' surface
};

struct Skill {
	float stayUp = 0, stroke = 0, wayOut = 0;
	float under = 0; // diving (phase 2): see below
	std::vector<Exit> exits; // the most recent last
};

constexpr int MOST_EXITS = 8;
constexpr float STAYUP_PER_TICK = 0.0012f; // share of the way to the ceiling, each tick afloat
constexpr float STROKE_PER_PX = 0.0017f; // the same, each px paddled
constexpr float WAYOUT_PER_EXIT = 0.25f; // the same, each haul-out (watched: a third of it)
constexpr float WATCH_PER_TICK = 0.0002f; // the same, each tick watching a better swimmer

// the best it can become, by its Swimming gene
inline float ceiling(float z) {
	return std::clamp(0.75f + 0.125f * z, 0.5f, 1.0f);
}

// how fast it learns, by its Swimming gene and life stage (0 baby to 6 senile)
inline float learnRate(float z, int stage) {
	static const float byStage[] = {1.6f, 1.4f, 1.15f, 1.0f, 0.85f, 0.65f, 0.5f};
	return std::pow(2.0f, 0.5f * std::clamp(z, -2.0f, 2.0f)) * byStage[std::clamp(stage, 0, 6)];
}

inline void toward(float& v, float to, float share) {
	if (to > v)
		v += (to - v) * std::min(share, 1.0f);
}

inline void learnAfloat(Skill& k, float rate, float ceil, float ticks = 1) {
	toward(k.stayUp, ceil, STAYUP_PER_TICK * rate * ticks);
}
inline void learnStroke(Skill& k, float rate, float ceil, float px) {
	toward(k.stroke, ceil, STROKE_PER_PX * rate * std::fabs(px));
}

// a way out remembered (and, its own or watched, learned from)
inline void learnExit(Skill& k, float rate, float ceil, Exit e, bool own) {
	toward(k.wayOut, ceil, WAYOUT_PER_EXIT * rate * (own ? 1.0f : 1.0f / 3));
	k.exits.erase(std::remove_if(k.exits.begin(), k.exits.end(), [&](const Exit& o) { return std::fabs(o.x - e.x) < 60 && std::fabs(o.y - e.y) < 60; }), k.exits.end());
	k.exits.push_back(e);
	if ((int)k.exits.size() > MOST_EXITS)
		k.exits.erase(k.exits.begin());
}

// watching one better than it (ticks: how long since it last learned so)
inline void learnByWatching(Skill& k, const Skill& them, float rate, float ceil, float ticks) {
	toward(k.stayUp, std::min(them.stayUp, ceil), WATCH_PER_TICK * rate * ticks);
	toward(k.stroke, std::min(them.stroke, ceil), WATCH_PER_TICK * rate * ticks);
	toward(k.under, std::min(them.under, ceil), WATCH_PER_TICK * rate * ticks);
}

inline bool remembers(const Skill& k, float x, float y) {
	for (const Exit& e : k.exits)
		if (std::fabs(e.x - x) < 60 && std::fabs(e.y - y) < 100)
			return true;
	return false;
}

// what the player is told (the Mind Kit: "In deep water they paddle."),
// by staying up and stroke together
inline const char* stageName(const Skill& k) {
	const float s = (k.stayUp + k.stroke) / 2;
	if (s <= 0 && k.wayOut <= 0)
		return "have never been in";
	return s < 0.2f ? "flounder" : s < 0.45f ? "paddle" : s < 0.75f ? "swim" : "swim strongly";
}

// what the skills do
inline float paddlePace(const Skill& k) { return 0.35f + 0.65f * k.stroke; } // of PADDLE_SPEED
// Carrying something, its hands are full and only its legs swim (owner,
// 2026-12-15: "it slows down their swimming, since they can't use their
// arms"): along and under water at this share of its pace, and it pushes up
// to the surface a little more weakly.
constexpr float CARRY_PACE = 0.55f;
constexpr float CARRY_UP = 0.8f;
inline float carryPace(bool carrying) { return carrying ? CARRY_PACE : 1.0f; }
inline float swimUpPush(const Skill& k) { return 0.4f + 0.6f * k.stroke; } // of SWIM_UP
inline float reach(const Skill& k) { return 45 + (MOST_REACH - 45) * k.stroke; } // px above the surface it can climb to
inline float sightAlong(const Skill& k) { return 120 + 480 * k.wayOut; } // px along the surface it notices a way out
inline unsigned int endurance(const Skill& k) { return (unsigned int)(600 + 6000 * k.stayUp); } // ticks afloat before it tires
// how far below the float line it rides: low, bobbing, and when tired lower
// still (tired: ticks afloat; t: the world's tick, for the bob)
inline float ridesLow(const Skill& k, unsigned int tired, unsigned int t) {
	const float novice = 1 - k.stayUp;
	float low = 12 * novice + 8 * novice * std::sin(t * 0.55f);
	const unsigned int e = endurance(k);
	if (tired > e)
		low += std::min(45.0f, (tired - e) * 0.05f);
	return low;
}

// ---- diving (phase 2) ----
//
// Under water a swimmer strokes along its heading (east or west, pitched
// nose down + or up -), turning toward where it is going no faster than
// TURN_RATE a tick, easing to its speed under water; stroking it floats up
// a little, and limp (asleep, unconscious) it drifts up and slows. It goes
// under for what its mind is going for when that is under water, and swims
// to air when its breath says so; in water under a ceiling it is under
// throughout, and finds its way to air through the water.
//
// The fourth skill, diving (`under`), comes from time under water: how fast
// it swims there, and how well it judges its breath. A novice comes up with
// half its breath left, reckoning the way back as the straight line to the
// air; a practised diver stays down until it needs what is left to get
// back, with a margin, and reckons the way back as it really is (round
// rocks and under ceilings).

constexpr float UNDER_SPEED = 4.2f; // px/tick (42 px a second), a strong adult's
constexpr float DIVE_EASE = 0.25f; // share of the way to that speed each tick
constexpr float TURN_RATE = 8.0f; // degrees a tick at most
constexpr float MOST_PITCH = 80.0f; // degrees: steeper than this it turns over instead
constexpr float DIVE_LIFT = 0.04f; // px/tick^2: stroking, it floats up this much
constexpr float LIMP_LIFT = 0.15f; // px/tick^2: limp, it drifts up
constexpr float LIMP_MOST = 2.0f; // px/tick: no faster than this
constexpr float DIVE_PER_TICK = 0.003f; // share of the way to the ceiling, each tick under water

inline void learnUnder(Skill& k, float rate, float ceil, float ticks = 1) {
	toward(k.under, ceil, DIVE_PER_TICK * rate * ticks);
}

inline float divePace(const Skill& k) { return 0.35f + 0.65f * k.under; } // of UNDER_SPEED

// its pitch turned toward `want`, no more than TURN_RATE
inline float turnToward(float pitch, float want) {
	want = std::clamp(want, -MOST_PITCH, MOST_PITCH);
	return pitch + std::clamp(want - pitch, -TURN_RATE, TURN_RATE);
}

// one tick stroking along (dx, dy) (a unit heading, down +) at `speed`
inline void stepDive(Body& b, float dx, float dy, float speed) {
	b.vx += (dx * speed - b.vx) * DIVE_EASE;
	b.vy += (dy * speed - b.vy) * DIVE_EASE - DIVE_LIFT;
}

// one tick limp under water
inline void stepLimp(Body& b) {
	b.vx *= 0.9f;
	b.vy = std::max(b.vy * 0.9f - LIMP_LIFT, -LIMP_MOST);
}

// how far it reckons it is to air: the straight line, or (practised) the
// way through the water
inline float reckonToAir(const Skill& k, float straight, float way) {
	return straight + std::max(0.0f, way - straight) * k.under;
}

// whether it heads for air now: its breath left (1 full, 0 none), the
// ticks it reckons the way to air takes, and how many ticks a full breath lasts
inline bool headsForAir(const Skill& k, float breathLeft, float ticksToAir, float breathTicks) {
	const float reserve = 0.1f + 0.4f * (1 - k.under);
	return breathLeft < reserve + 1.25f * ticksToAir / std::max(1.0f, breathTicks);
}

} // namespace SwimPhysics
