#pragma once

#include <algorithm>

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
