// How many dendrites a neuron's gene gives it (oldBrain.h), whatever breeding
// has made of the gene: a player's game ran out of memory on one whose least
// was above its most (crash report, 2026-12-24).
#include "creatures/oldBrain.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <utility>

TEST(BrainSize, DendritesStayBetweenLeastAndMost) {
	for (int spread = 0; spread < 6; spread++)
		for (auto [least, most] : {std::pair{1, 3}, {3, 1}, {0, 0}, {128, 128}, {140, 128}, {255, 0}, {0, 255}}) {
			oldDendriteInfo info(2);
			info.min = (uint8_t)least, info.max = (uint8_t)most, info.spread = (uint8_t)spread;
			for (int i = 0; i < 500; i++) {
				const unsigned int n = dendriteCount(info);
				ASSERT_GE(n, (unsigned int)std::min(least, most)) << spread << " " << least << " " << most;
				ASSERT_LE(n, (unsigned int)std::max(least, most)) << spread << " " << least << " " << most;
			}
		}
}
