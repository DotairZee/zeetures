// Joints for a breed's picture that came without them (BodyDataMatch.h)

#include "creatures/BodyDataMatch.h"

#include <gtest/gtest.h>

using BodyDataMatch::Size;

TEST(BodyDataMatch, SameSizesAreNotApart) {
	const Size a[2] = {{20, 28}, {24, 24}}, b[2] = {{20, 28}, {24, 24}}, c[2] = {{40, 56}, {48, 48}};
	EXPECT_FLOAT_EQ(BodyDataMatch::apart(a, b, 2), 0);
	EXPECT_NEAR(BodyDataMatch::apart(a, c, 2), 0.693, 0.001); // (twice the size)
	EXPECT_FLOAT_EQ(BodyDataMatch::apart(a, c, 2), BodyDataMatch::apart(c, a, 2));
}

TEST(BodyDataMatch, NearerSizeIsLessApart) {
	const Size mine{30, 30}, near{32, 30}, far{44, 40};
	EXPECT_LT(BodyDataMatch::apart(&mine, &near, 1), BodyDataMatch::apart(&mine, &far, 1));
}

TEST(BodyDataMatch, JointMovesInProportion) {
	EXPECT_EQ(BodyDataMatch::moved(10, 20, 20), 10);
	EXPECT_EQ(BodyDataMatch::moved(10, 20, 30), 15);
	EXPECT_EQ(BodyDataMatch::moved(7, 0, 30), 7); // (an empty picture: as it is)
}

TEST(BodyDataMatch, OnlyJointsWellOffThePictureAreReplaced) {
	EXPECT_TRUE(BodyDataMatch::worthTaking(5.4f, 0.3f)); // (the Foxy Norns' tail tip)
	EXPECT_FALSE(BodyDataMatch::worthTaking(0.4f, 0.0f)); // (near enough)
	EXPECT_FALSE(BodyDataMatch::worthTaking(3.0f, 2.5f)); // (no better: a wing beside its body)
	EXPECT_FALSE(BodyDataMatch::worthTaking(5.0f, -1.0f)); // (nothing drawn)
}

TEST(BodyDataMatch, OnlyAJointFarBeyondTheRestIsStray) {
	EXPECT_GT(10.1f, BodyDataMatch::strayAt(0.7f, 15)); // (the Mice Norns' hip)
	EXPECT_LT(2.5f, BodyDataMatch::strayAt(0.0f, 15)); // (a pixel or two is nothing)
	EXPECT_LT(30.0f, BodyDataMatch::strayAt(3.0f, 27)); // (all placed by hand)
	EXPECT_LT(5.0f, BodyDataMatch::strayAt(0.0f, 60)); // (little, on so large a picture)
}

TEST(BodyDataMatch, AJointMovedAlikeOnBothSidesIsItsAuthors) {
	EXPECT_TRUE(BodyDataMatch::movedAlike(-3, -3)); // (the Devel Norns' children's feet)
	EXPECT_FALSE(BodyDataMatch::movedAlike(-3, 0)); // (one foot only)
	EXPECT_FALSE(BodyDataMatch::movedAlike(1, 1)); // (hardly moved)
}
