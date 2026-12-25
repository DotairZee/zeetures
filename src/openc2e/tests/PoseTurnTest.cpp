// A body part a pose leaves as it is ('X') turns round with its creature
// (PoseTurn.h).
#include "creatures/PoseTurn.h"

#include <gtest/gtest.h>

namespace {
enum { EAST, WEST, OUT, IN };
}

TEST(PoseTurn, KeepsItsAngleTurningRound) {
	for (bool old : {true, false})
		for (unsigned int angle = 0; angle < 4; angle++) {
			EXPECT_EQ(PoseTurn::left(angle, EAST, WEST, old), angle + 4);
			EXPECT_EQ(PoseTurn::left(angle + 4, WEST, EAST, old), angle);
		}
}

TEST(PoseTurn, UnchangedFacingTheSameWay) {
	for (unsigned int p = 0; p < 10; p++) {
		const unsigned int way = PoseTurn::facing(p, true);
		EXPECT_EQ(PoseTurn::left(p, way, way, true), p);
	}
	for (unsigned int p = 0; p < 16; p++)
		EXPECT_EQ(PoseTurn::left(p, p / 4, p / 4, false), p);
}

TEST(PoseTurn, FrontAndBack) {
	// C1 and C2: one picture each, with no angle to come back to
	EXPECT_EQ(PoseTurn::left(3, EAST, OUT, true), 8u);
	EXPECT_EQ(PoseTurn::left(6, WEST, IN, true), 9u);
	EXPECT_EQ(PoseTurn::left(8, OUT, IN, true), 9u);
	EXPECT_EQ(PoseTurn::left(8, OUT, EAST, true), 1u);
	EXPECT_EQ(PoseTurn::left(9, IN, WEST, true), 5u);
	// (but for the angle it last had from the side, if known)
	EXPECT_EQ(PoseTurn::left(8, OUT, EAST, true, 3), 3u);
	EXPECT_EQ(PoseTurn::left(9, IN, WEST, true, 0), 4u);
	// C3 and DS: four angles each way
	EXPECT_EQ(PoseTurn::left(3, EAST, OUT, false), 11u);
	EXPECT_EQ(PoseTurn::left(11, OUT, WEST, false), 7u);
	EXPECT_EQ(PoseTurn::left(14, IN, EAST, false), 2u);
}

TEST(PoseTurn, LookingAtTheViewerStays) {
	// (a pose's '4': 8 in C1 and C2, 10 in C3 and DS)
	EXPECT_EQ(PoseTurn::left(8, EAST, EAST, true), 8u);
	EXPECT_EQ(PoseTurn::left(8, EAST, WEST, true), 8u);
	EXPECT_EQ(PoseTurn::left(10, WEST, EAST, false), 10u);
}

TEST(PoseTurn, LeftBehindBefore) {
	// a part already facing the wrong way is put right, though the creature
	// did not turn this time
	EXPECT_EQ(PoseTurn::left(2, WEST, WEST, true), 6u);
}

TEST(PoseTurn, SwimPictures) {
	// 16 + 8 * turn + picture: kept facing the same way, otherwise the
	// upright picture they were turned from, turned round
	EXPECT_EQ(PoseTurn::left(16 + 8 + 2, EAST, EAST, true), 26u);
	EXPECT_EQ(PoseTurn::left(16 + 8 + 2, EAST, WEST, true), 6u);
	EXPECT_EQ(PoseTurn::left(16 + 6 * 8 + 7, WEST, EAST, true), 3u);
	EXPECT_EQ(PoseTurn::left(16 + 5, WEST, OUT, true), 8u);
}
