#pragma once

// A creature's voice as heard through water (idea from late, 2026-12-31:
// "when creatures speak underwater, give it some kind of audio filter"): the
// high notes gone, a hum left where the vowels are, and a slow wobble, as of
// water moving between it and the ear. Kept about as loud as it was.

#include <vector>

// One channel, -1 to 1, at `rate` samples a second; a little longer than it
// was, so that it does not end short.
std::vector<float> UnderwaterSound(const std::vector<float>& in, float rate);
