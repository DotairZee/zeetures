// The droplets of a sneeze and the snow off a drum (Spray.h).
#include "Spray.h"

#include <algorithm>
#include <gtest/gtest.h>

TEST(Spray, ASneezeGoesTheWayTheyFace) {
	for (int way : {1, -1}) {
		auto bits = Spray::droplets(1000, 500, way, 7);
		ASSERT_FALSE(bits.empty());
		for (auto& b : bits) {
			float x, y, left;
			EXPECT_FALSE(Spray::at(b, b.waits - 0.1f, x, y, left));
			ASSERT_TRUE(Spray::at(b, b.waits + b.lasts * 0.9f, x, y, left));
			EXPECT_GT((x - 1000) * way, 3);
			EXPECT_LT((x - 1000) * way, 45); // (a small one: it does not reach across the crowd)
			EXPECT_LT(left, 0.2f);
			EXPECT_FALSE(Spray::at(b, b.waits + b.lasts + 0.01f, x, y, left));
			EXPECT_LE(b.look, 1);
		}
	}
}

TEST(Spray, SnowJumpsUpAndFallsAgain) {
	auto bits = Spray::flakes(200, 260, 300, 3);
	ASSERT_GE(bits.size(), 10u);
	for (auto& b : bits) {
		float x, y, left, top = b.y;
		EXPECT_GE(b.x, 200);
		EXPECT_LE(b.x, 260);
		EXPECT_GE(b.look, 2);
		EXPECT_LE(b.look, 4);
		ASSERT_TRUE(Spray::at(b, 2, x, y, left));
		EXPECT_LT(y, b.y);
		for (float t = 0; t < b.lasts * 0.99f; t += 0.5f)
			if (Spray::at(b, t, x, y, left))
				top = std::min(top, y);
		ASSERT_TRUE(Spray::at(b, b.lasts * 0.99f, x, y, left));
		EXPECT_GT(y, top);
	}
}

/* vim: set noet: */
