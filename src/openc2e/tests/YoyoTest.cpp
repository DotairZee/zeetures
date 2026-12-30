// The yo-yo's string (Yoyo.h): never longer than it is let out, straight
// down at rest, and slack when something holds the yo-yo up.
#include "Yoyo.h"

#include <cmath>
#include <gtest/gtest.h>

using namespace Yoyo;

TEST(yoyo, the_string_holds) {
	const Vec far = swing({0, 60}, {30, 40}, SHORT_STRING);
	EXPECT_NEAR(std::hypot(far.x, far.y), SHORT_STRING, 0.01f);
	EXPECT_GT(far.x, 0);
	// (within its reach, it goes where it was going)
	const Vec near = swing({0, 10}, {3, 4}, SHORT_STRING);
	EXPECT_FLOAT_EQ(near.x, 3);
	EXPECT_FLOAT_EQ(near.y, 14);
	// (the hand has gone off to the west: it is pulled after it)
	EXPECT_LT(swing({200, 0}, {0, 4}, SHORT_STRING).x, SHORT_STRING + 0.01f);
}

TEST(yoyo, it_comes_to_hang_straight_down) {
	Vec at{60, 10}, v;
	for (int t = 0; t < 400; t++) {
		v = {v.x * 0.94f, v.y * 0.94f + 4};
		const Vec to = swing(at, v, SHORT_STRING);
		v = {to.x - at.x, to.y - at.y};
		at = to;
	}
	EXPECT_NEAR(at.x, 0, 2);
	EXPECT_NEAR(at.y, SHORT_STRING, 1);
}

TEST(yoyo, slack_shows) {
	EXPECT_EQ(sag(70, 70), 0);
	EXPECT_EQ(sag(70, 90), 0);
	EXPECT_GT(sag(70, 40), 8);
	EXPECT_LE(sag(260, 10), 36);
}
