// The four ways a creature on a kit's page can face (CreatureFacing.h).

#include "openc2eimgui/CreatureFacing.h"

#include <gtest/gtest.h>
#include <set>

using namespace Openc2eImgui;

TEST(CreatureFacing, EachWayHasItsOwnPictureAndDrawsEveryPart) {
	std::set<int> pictures, directions;
	for (int facing : {FACING_RIGHT, FACING_YOU, FACING_LEFT, FACING_AWAY}) {
		const int picture = StandingPicture(facing), direction = DirectionOf(facing);
		pictures.insert(picture), directions.insert(direction);
		// (0-3 face right, 4-7 left, 8 you, and 9 away)
		EXPECT_EQ(picture < 8 ? picture / 4 : picture - 6, direction) << facing;
		std::set<int> parts(std::begin(ZORDER[direction]), std::end(ZORDER[direction]));
		EXPECT_EQ(parts.size(), 14u) << facing;
		EXPECT_EQ(*parts.begin(), 0) << facing;
		EXPECT_EQ(*parts.rbegin(), 13) << facing;
	}
	EXPECT_EQ(pictures.size(), 4u);
	EXPECT_EQ(directions.size(), 4u);
}
