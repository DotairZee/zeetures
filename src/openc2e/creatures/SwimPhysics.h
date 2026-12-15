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
inline void stepUpDown(Body& b, float floatLine, float bed, bool canSwim) {
	const float depth = b.y - floatLine;
	float a = -std::clamp(FLOAT_PULL * depth, -MOST_LIFT, MOST_LIFT);
	if (canSwim && depth > SWIM_UP_DEPTH)
		a -= SWIM_UP;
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
inline bool climbable(float surface, float floorY) {
	return floorY <= surface - LEAST_REACH && floorY >= surface - MOST_REACH;
}

} // namespace SwimPhysics
