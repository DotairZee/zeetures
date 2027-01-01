// The heart over two that have just mated (HeartSign.h): it grows in, stays,
// bursts, and is gone after three seconds.
#include "creatures/HeartSign.h"

#include <gtest/gtest.h>

TEST(HeartSign, GrowsInStaysAndBursts) {
	using namespace HeartSign;
	EXPECT_EQ(frameAt(-1), -1);
	EXPECT_EQ(frameAt(0), 0);
	EXPECT_EQ(frameAt(1.3f), 1);
	EXPECT_EQ(frameAt(12), WHOLE);
	EXPECT_EQ(frameAt(BURSTS), BURST);
	EXPECT_EQ(frameAt(LASTS - 0.01f), FRAMES - 1);
	EXPECT_EQ(frameAt(LASTS), -1);
	int last = -1;
	for (float t = BURSTS; t < LASTS; t += 0.1f) { // (never back)
		EXPECT_GE(frameAt(t), last);
		last = frameAt(t);
	}
}

// two heads in one place: the hearts stand side by side, the one on the right
// on the right; well apart, nothing moves
TEST(HeartSign, SideBySide) {
	using namespace HeartSign;
	for (float dx : {-12.0f, -3.0f, 0.0f, 5.0f, 12.0f})
		EXPECT_NEAR(dx + apart(dx, 0, 1) - apart(-dx, 0, -1), 18, 0.01) << dx;
	EXPECT_EQ(apart(30, 0, 1), 0);
	EXPECT_EQ(apart(-30, 0, -1), 0);
	EXPECT_EQ(apart(0, 40, 1), 0); // (one above the other)
}
