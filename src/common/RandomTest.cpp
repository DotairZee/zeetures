#include "common/Random.h"

#include <gtest/gtest.h>

// a range given the wrong way round is the same range (a mutated gene can
// have its least above its most)
TEST(Random, AReversedRangeIsTheSameRange) {
	for (int i = 0; i < 2000; i++) {
		const uint8_t a = rand_uint8(9, 3);
		EXPECT_TRUE(a >= 3 && a <= 9);
		const int32_t b = rand_int32(0, -5);
		EXPECT_TRUE(b >= -5 && b <= 0);
		const uint32_t c = rand_uint32(7, 2);
		EXPECT_TRUE(c >= 2 && c <= 7);
		const size_t d = rand_size_t(4, 1);
		EXPECT_TRUE(d >= 1 && d <= 4);
	}
}
