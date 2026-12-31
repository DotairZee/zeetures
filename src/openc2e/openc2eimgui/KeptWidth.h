#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

// A column's width that grows at once with its text and comes back only once
// nothing as wide has been shown for a while, so a kit neither jumps as its
// texts change nor stays as wide as it ever was (ObservationKit.cpp). The
// widest of the last `hold` to 2 x `hold` seconds, kept as two halves.
struct KeptWidth {
	float width = 0; // to draw at
	float recent = 0, before = 0; // the widest in this stretch, and in the last
	double since = -1; // when this stretch began
	void fit(float now, double time, double hold) {
		if (since < 0)
			since = time;
		if (time - since >= hold) {
			before = time - since >= 2 * hold ? 0 : recent; // (not drawn for long: forgotten)
			recent = 0;
			since = time;
		}
		recent = std::max(recent, now);
		width = std::max(recent, before);
	}
};

// Columns made narrower until together they fit in `room`: the widest gives
// way first, down to the next widest, and so on, and none goes below its
// least width (its heading, and its longest word). Nothing changes when they
// fit as they are.
inline void narrowTo(float room, std::vector<float>& width, const std::vector<float>& least) {
	auto at = [&](size_t i, float cap) { return std::min(width[i], std::max(cap, least[i])); };
	auto sum = [&](float cap) {
		float s = 0;
		for (size_t i = 0; i < width.size(); i++)
			s += at(i, cap);
		return s;
	};
	float low = 0, high = 0;
	for (float w : width)
		high = std::max(high, w);
	if (sum(high) <= room)
		return;
	for (int n = 0; n < 24; n++) {
		const float cap = (low + high) / 2;
		(sum(cap) <= room ? low : high) = cap;
	}
	for (size_t i = 0; i < width.size(); i++)
		width[i] = at(i, low);
}
