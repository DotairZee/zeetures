#pragma once

// C2 flight (Flying.cpp): the sums, apart from the world so they can be
// tested. A flier is moved by the middle of its body, as a swimmer is
// (SwimPhysics.h), 10 ticks a second. Its pace is close to its other
// movement (owner, 2026-12-22: "consistent with their other movement ... a
// sense of pacing ... similar to the swimming you created"): level flight
// averages about 50 px a second, a strong swimmer's 42.

#include <algorithm>
#include <cmath>

namespace FlightPhysics {

constexpr float LEVEL_SPEED = 5.2f; // px/tick, a strong adult's
constexpr float CLIMB_SPEED = 2.6f; // px/tick, straight up
constexpr float SINK_SPEED = 2.8f; // px/tick, coming down to land
constexpr float GLIDE_SPEED = 5.6f; // px/tick, down a slope on spread wings
constexpr float EASE = 0.18f; // share of the way to its speed each tick
constexpr int CROUCH_TICKS = 4, LAND_TICKS = 4, HOVER_TICKS = 6; // before it rises; landed; at the top
constexpr float LEAST_ENERGY = 0.35f; // share of its strength it must have to set off
constexpr float FULL_TICKS = 700.0f; // ticks a practised full flier flies level on all its strength
constexpr float REST_TICKS = 700.0f; // ticks on the ground to get all of it back

// what flying costs, as shares of flying level
constexpr float CLIMB_COST = 1.7f, HOVER_COST = 0.9f, GLIDE_COST = 0.25f;

// ---- growing into it (owner, 2026-12-22: "make flight similarly progress
// per life stage as we progress swimming") ----
//
// As with swimming (SwimPhysics.h): it is learned by doing it and by
// watching, faster when young (SwimPhysics::learnRate); its pace is its life
// stage's (SkeletalCreature::stagePace); and what it can do grows with
// practice. Besides, wings and muscles grow and age: a baby can only
// flutter, a little way up and along; a child makes short, low flights; it
// flies higher and longer until it is grown; and the old come down lower
// and sooner, though they keep their skill.
struct Flier {
	float power = 1, skill = 0; // its genes (Flight::Gene::power), its practice (0-1)
	float pace = 1; // its life stage's
	float rise = 1, stay = 1; // shares of an adult's height and time aloft
};
inline Flier flier(float power, float skill, int stage, float stagePace) {
	static const float rise[7] = {0.06f, 0.25f, 0.55f, 0.85f, 1.0f, 0.75f, 0.45f};
	static const float stay[7] = {0.4f, 0.6f, 0.8f, 0.95f, 1.0f, 0.8f, 0.6f};
	const int s = std::clamp(stage, 0, 6);
	return {power, std::clamp(skill, 0.0f, 1.0f), stagePace, rise[s], stay[s]};
}

// how far up one trip can take it: a weak flier (one copy of the gene) no
// more than about three times its height; a beginner less than half as far
// as with practice
inline float mostRise(const Flier& f) {
	return (f.power >= 1.0f ? 1200.0f : 220.0f) * f.rise * (0.4f + 0.6f * f.skill);
}
// the first hop off the ground, as a share of an adult's
inline float hop(const Flier& f) { return 0.5f + 0.5f * f.rise; }

// how long it flies on all its strength
inline float ticksAloft(const Flier& f) {
	return FULL_TICKS * (f.power >= 1.0f ? 1.0f : 0.4f) * f.stay * (0.6f + 0.4f * f.skill);
}

// how fast: life stage, practice and tiredness (energy 0-1: slower in its last third)
inline float pace(const Flier& f, float energy) {
	return f.pace * (0.65f + 0.35f * f.skill) * (f.power >= 1.0f ? 1.0f : 0.85f) * (0.7f + 0.3f * std::clamp(energy * 3.0f, 0.0f, 1.0f));
}

// going along slowly, and so upright: below about half a strong adult's
// speed, until some way over it, so none flickers between the two
constexpr float SLOW_BELOW = 2.6f, SLOW_UNTIL = 3.2f; // px/tick
inline bool slowly(float speed, bool now) { return speed < (now ? SLOW_UNTIL : SLOW_BELOW); }

// what the player is told ("In the air they flap about."), as
// SwimPhysics::stageName
inline const char* stageName(float skill, int flights, int stage) {
	if (flights <= 0 && skill <= 0)
		return "have never been up";
	return stage <= 0 || skill < 0.2f ? "flutter" : skill < 0.45f ? "flap about" : skill < 0.75f ? "fly" : "fly strongly";
}

// Carrying something (owner, 2026-12-22): wings for arms fly on one wing,
// the other holding it; wings on the body are weighed down; with no wings,
// the arms are free to hold it. style: Flight::Style (1 wingless, 2 body
// wings, 3 arm wings)
struct Load {
	float level = 1, climb = 1, cost = 1;
};
inline Load load(int style, bool carrying) {
	if (!carrying)
		return {};
	return style == 3 ? Load{0.55f, 0.5f, 1.5f} : style == 2 ? Load{0.7f, 0.65f, 1.3f} : Load{1.0f, 1.0f, 1.0f};
}

// the share of all its strength a trip takes: px climbed, along and down
inline float effort(float up, float across, float down, bool glides, const Flier& f, const Load& l) {
	const float p = std::max(0.2f, pace(f, 1.0f));
	const float ticks = std::max(0.0f, up) / (CLIMB_SPEED * p * l.climb) * CLIMB_COST + across / (LEVEL_SPEED * p * l.level) +
						std::max(0.0f, down) / SINK_SPEED * (glides ? GLIDE_COST : HOVER_COST) + 12;
	return ticks * l.cost / ticksAloft(f);
}

// practice: a share of the way to all it can learn, each tick aloft, and
// (a sixth of it) each tick watching a better flier
constexpr float LEARN_PER_TICK = 0.0011f;
inline float learned(float skill, float to, float rate, float ticks) {
	return to > skill ? skill + (to - skill) * std::min(1.0f, LEARN_PER_TICK * rate * ticks) : skill;
}

// ---- the wing stroke of wings for arms (owner, 2026-12-22: "fewer frames
// of animation between flaps--indicating that the flapping is happening
// with some strength/speed"; one pose between the ends, "I like 2": low) ----
// Its poses in order, how many ticks each is held and how much of the
// stroke's travel comes in it. Rising: up, between, down. Level: fully
// forward, between, fully back, and forward again underneath.
struct Beat {
	int pose, ticks;
	float share;
};
// Slowly along (owner, 2026-12-23, "I like #3"): the same up and down as
// rising, but wide and unhurried.
enum Stroke { RISING, LEVEL, SLOW };
inline const Beat* beats(Stroke stroke, int& n) {
	static const Beat rising[] = {{0, 2, -0.10f}, {1, 1, 0.50f}, {2, 2, 0.60f}};
	static const Beat along[] = {{0, 2, 0.12f}, {1, 1, 0.22f}, {2, 4, 0.60f}, {3, 1, 0.06f}};
	static const Beat slow[] = {{0, 3, 0.21f}, {1, 1, 0.18f}, {2, 3, 0.61f}};
	n = stroke == LEVEL ? 4 : 3;
	return stroke == LEVEL ? along : stroke == SLOW ? slow : rising;
}
// which pose it is in at tick t, and how fast it goes in it against its average
inline int beatAt(Stroke stroke, unsigned int t, float& surge) {
	int n, whole = 0;
	const Beat* b = beats(stroke, n);
	for (int i = 0; i < n; i++)
		whole += b[i].ticks;
	int k = (int)(t % (unsigned int)whole);
	for (int i = 0; i < n; i++) {
		if (k < b[i].ticks) {
			surge = b[i].share / b[i].ticks * whole;
			return b[i].pose;
		}
		k -= b[i].ticks;
	}
	surge = 1;
	return 0;
}

} // namespace FlightPhysics
