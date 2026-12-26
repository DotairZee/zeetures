#pragma once

// The names of the flight poses (their angles are in Flying.cpp), and which
// of them a flier is in: shared with the Breed Builder's previews
// (PoseModel.cpp), so that they fly as the game does.

#include "FlightPhysics.h"

#include <algorithm>
#include <cmath>

namespace FlyPoses {

enum PoseName {
	CROUCH,
	HANG, HANG_FWD, HANG_BACK, FLARE, // wings on the body
	HOVER, HOVER2, LEAN, SUPER, BRAKE, // wingless
	BEAT_UP, BEAT_MID, BEAT_DOWN, // wings for arms: upright
	ROW_FWD, ROW_MID, ROW_BACK, ROW_UNDER, // and level
	DRIFT1, DRIFT2, DRIFT3, DRIFT4, // wingless, slowly along
	STROKE_UP, STROKE_MID, STROKE_DOWN, // wings for arms, slowly along
	POSES
};

inline bool wingBeat(int which) {
	return (which >= BEAT_UP && which <= ROW_UNDER) || (which >= STROKE_UP && which <= STROKE_DOWN);
}

// what it is doing in the air
struct Aloft {
	bool glides = false, beats = false; // wings on the body; wings for arms (neither: wingless)
	unsigned int t = 0, beat = 0; // ticks since it set off, and since its stroke changed
	bool upright = true; // not along
	bool drifting = false; // slowly along, and so upright
	bool climbing = false, sinking = false, hovering = false;
	bool onWing = false; // gliding, or circling on warm air
	bool descending = false; // to land
	float left = 0; // px, to where it is going
};
// its pose then; surge: how fast it goes against its average (by its stroke)
inline int poseFor(const Aloft& a, float& surge) {
	surge = 1;
	if (a.beats) {
		const int b = FlightPhysics::beatAt(a.drifting ? FlightPhysics::SLOW : a.upright ? FlightPhysics::RISING : FlightPhysics::LEVEL, a.beat, surge);
		if (a.hovering)
			surge = 1;
		else if (a.upright && a.sinking) // (sinking, each downstroke checks it)
			surge = b == 0 ? 1.5f : 0.6f;
		return a.drifting ? STROKE_UP + b : a.upright ? BEAT_UP + b : ROW_FWD + b;
	}
	if (a.glides) {
		constexpr int sway[] = {HANG_FWD, HANG, HANG_BACK, HANG};
		return a.descending ? FLARE : a.onWing ? ((a.t / 20) % 2 ? HANG_BACK : HANG) : sway[(a.t * 10 / 65) % 4];
	}
	return a.descending ? (a.left < 30 ? BRAKE : HOVER) : a.upright ? ((a.t / 9) % 2 ? HOVER2 : HOVER) : a.drifting ? DRIFT1 + (int)((a.t / 5) % 4) : a.climbing ? LEAN : SUPER;
}
// how many ticks it takes to ease into it
inline int easeTicks(int pose, bool glides) {
	return wingBeat(pose) ? 2 : glides ? 6 : 4;
}

// which of so many positions wings on the body are in at that time (ticks):
// there and back through them, one beat in so many ticks (by
// BreedTraits::wingBeats: as a butterfly's, a bird's, or a bee's)
inline int wingPosition(double ticks, int positions, int beat) {
	if (positions < 2)
		return 0;
	constexpr double TICKS[3] = {10, 4, 2};
	const double beats = ticks / TICKS[beat < 0 ? 0 : beat > 2 ? 2 : beat];
	const int steps = 2 * positions - 2;
	const int at = std::min((int)((beats - std::floor(beats)) * steps + 1e-6), steps - 1);
	return at < positions ? at : steps - at;
}

} // namespace FlyPoses
