// C2 swimming, phase 1 (SwimPhysics.h): a swimmer floats at the surface,
// comes up from below, is not pushed through the bed, and climbs out only
// onto a ledge within reach.
#include "creatures/SwimPhysics.h"

#include <gtest/gtest.h>

using namespace SwimPhysics;

TEST(SwimPhysics, AFallIntoTheWaterSettlesAtTheSurface) {
	Body b{700, 15, 0}; // in at the surface (700), falling 15 px a tick
	float deepest = b.y;
	for (int t = 0; t < 100; t++) {
		stepUpDown(b, 700, 900, true);
		deepest = std::max(deepest, b.y);
	}
	EXPECT_LT(deepest, 760); // the water breaks the fall
	EXPECT_NEAR(b.y, 700, 1.0f);
	EXPECT_NEAR(b.vy, 0, 0.1f);
}

TEST(SwimPhysics, FromDeepItComesUp) {
	Body b{850, 0, 0};
	int t = 0;
	while (b.y > 702 && t < 200) {
		stepUpDown(b, 700, 900, true);
		t++;
	}
	EXPECT_LT(t, 60); // up in under six seconds
}

TEST(SwimPhysics, AsleepItStillFloats) {
	Body b{760, 0, 0};
	for (int t = 0; t < 150; t++)
		stepUpDown(b, 700, 900, false);
	EXPECT_NEAR(b.y, 700, 1.0f);
}

TEST(SwimPhysics, NotThroughTheBed) {
	Body b{780, 40, 0};
	stepUpDown(b, 700, 800, true);
	EXPECT_LE(b.y, 792);
}

TEST(SwimPhysics, PaddlingEasesToItsPace) {
	Body b;
	for (int t = 0; t < 40; t++)
		stepAcross(b, 1, 1.0f);
	EXPECT_NEAR(b.vx, PADDLE_SPEED, 0.01f);
	for (int t = 0; t < 40; t++)
		stepAcross(b, -1, 0.6f);
	EXPECT_NEAR(b.vx, -PADDLE_SPEED * 0.6f, 0.01f);
}

TEST(SwimPhysics, DeepAndShallow) {
	EXPECT_TRUE(deepEnough(693, 826));
	EXPECT_FALSE(deepEnough(888, 941)); // the pond by the incubator: waded
}

TEST(SwimPhysics, LedgesWithinReach) {
	EXPECT_TRUE(climbable(693, 654)); // the east dock, 39 px up
	EXPECT_TRUE(climbable(720, 720)); // the west shore, level with the sea
	EXPECT_TRUE(climbable(720, 630)); // the rocks at the west sea's edge
	EXPECT_FALSE(climbable(693, 590)); // too high
	EXPECT_FALSE(climbable(693, 705)); // under the water
}

TEST(SwimPhysics, FromDeepItFloatsUpWithoutLeapingOut) {
	Body b{936, 0, 0}; // 216 px down
	float highest = b.y, fastest = 0;
	for (int t = 0; t < 200; t++) {
		stepUpDown(b, 720, 1340, true);
		highest = std::min(highest, b.y);
		fastest = std::max(fastest, -b.vy);
	}
	EXPECT_GT(highest, 720 - 12); // not out of the water
	EXPECT_LT(fastest, 6.0f); // up no faster than 60 px a second
	EXPECT_NEAR(b.y, 720, 1.0f);
}
