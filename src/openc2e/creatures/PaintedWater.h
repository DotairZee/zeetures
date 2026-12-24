/*
 *  PaintedWater.h
 *  openc2e
 *
 *  Where the water's surface is painted, in the pools whose water room
 *  reaches higher than the paint (owner, 2026-12-24: creatures in the two
 *  pools of the sea by the incubator swam, and were tinted, above the wave
 *  drawn there). The rooms are measured up to the planks over the water:
 *  the pool under the glass dome at the sea's east end 26 px over its wave,
 *  the one under the incubator's walkway up to 7. The game's other waters
 *  are painted within a few px of their rooms' tops. Measured on the
 *  picture of the map; a map of other rooms is left as it is.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <algorithm>

namespace PaintedWater {

struct Point {
	float x, y;
};
struct Pool {
	float left, right, top; // the water room, to know it by
	Point wave[7]; // the middle of the wave painted on it, west to east (the last one repeated)
};
constexpr Pool POOLS[] = {
	{6060, 6391, 914, {{6060, 921}, {6180, 920}, {6220, 918}, {6290, 918}, {6320, 913}, {6391, 912}, {6391, 912}}},
	{7087, 7350, 906, {{7087, 932}, {7350, 932}, {7350, 932}, {7350, 932}, {7350, 932}, {7350, 932}, {7350, 932}}},
};

// The surface at x of a water room from `left` to `right` whose top there is
// `top`: the wave painted on it, or else the room's top
inline float surface(float left, float right, float top, float x) {
	for (const Pool& p : POOLS) {
		if (p.left != left || p.right != right || p.top != top)
			continue;
		for (int i = 0; i < 6; i++) {
			const Point &a = p.wave[i], &b = p.wave[i + 1];
			if (x <= b.x || i == 5)
				return b.x > a.x ? a.y + (b.y - a.y) * std::clamp((x - a.x) / (b.x - a.x), 0.0f, 1.0f) : b.y;
		}
	}
	return top;
}

} // namespace PaintedWater
