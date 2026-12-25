// The made art's least and greatest filters, done row by row and column by
// column, against the plain rank filter they stand for (npcore.cpp;
// performance, 2026-12-24).
#include "madeart/npcore.h"

#include <gtest/gtest.h>
#include <array>
#include <random>
#include <stdexcept>
#include <vector>

using namespace MadeArt::np;

TEST(RankFilter, LeastAndGreatestMatchTheRanks) {
	std::mt19937 rng(7);
	for (auto [h, w, c] : std::vector<std::array<int, 3>>{{1, 1, 1}, {1, 9, 1}, {9, 1, 1}, {4, 3, 1}, {23, 31, 1}, {17, 12, 3}})
		for (bool mask : {false, true}) {
			Img8 im(h, w, c);
			for (auto& v : im.v)
				v = mask ? (rng() % 5 ? 255 : 0) : (uint8_t)rng();
			for (int size : {1, 3, 5, 9}) {
				EXPECT_EQ(minFilter(im, size).v, rankFilter(im, size, 0).v) << h << "x" << w << "x" << c << " size " << size;
				EXPECT_EQ(maxFilter(im, size).v, rankFilter(im, size, size * size - 1).v) << h << "x" << w << "x" << c << " size " << size;
			}
		}
	EXPECT_THROW(minFilter(Img8(3, 3), 4), std::invalid_argument);
}
