// The sign over a hivemind's members (HiveSign.h): a color for each hive,
// kept with the world; grown in by stages; a lesson's light comes and goes.
#include "creatures/HiveSign.h"

#include "creatures/HiveQueen.h"

#include <gtest/gtest.h>
#include <set>
#include <sstream>

TEST(HiveSign, EachHiveHasAColorOfItsOwnUntilThereAreNoneLeft) {
	HiveSign::reset();
	std::set<int> seen;
	for (int i = 0; i < HiveSign::COLORS; i++)
		seen.insert(HiveSign::colorOf("hive-" + std::to_string(i)));
	EXPECT_EQ((int)seen.size(), HiveSign::COLORS);
	EXPECT_EQ(HiveSign::colorOf("hive-0"), 0); // (kept)
	const int again = HiveSign::colorOf("one more");
	EXPECT_GE(again, 0);
	EXPECT_LT(again, HiveSign::COLORS);
	HiveSign::reset();
}

TEST(HiveSign, ColorsAreSavedAndComeBack) {
	HiveSign::reset();
	HiveSign::colorOf("hive-1ABC");
	HiveSign::colorOf("the busy bees"); // (a name may have spaces)
	std::ostringstream out;
	HiveSign::save(out);
	HiveSign::reset();
	std::istringstream in(out.str());
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(HiveSign::readLine(key, l));
	}
	EXPECT_EQ(HiveSign::colorOf("the busy bees"), 1);
	EXPECT_EQ(HiveSign::colorOf("hive-1ABC"), 0);
	HiveSign::reset();
}

TEST(HiveSign, TheHivemindEttinsGreenIsTheirsAlone) {
	HiveSign::reset();
	EXPECT_EQ(HiveSign::colorOf(HiveQueen::HIVE), HiveSign::QUEENS);
	for (int i = 0; i < 3 * HiveSign::COLORS; i++)
		EXPECT_NE(HiveSign::colorOf("hive-" + std::to_string(i)), HiveSign::QUEENS);
	std::ostringstream out;
	HiveSign::save(out);
	EXPECT_EQ(out.str().find(HiveQueen::HIVE), std::string::npos); // (nothing to keep)
	HiveSign::reset();
}

TEST(HiveSign, ItGrowsInAndGlowsAndRests) {
	EXPECT_EQ(HiveSign::growth(0), 0);
	EXPECT_EQ(HiveSign::growth(2), 1);
	EXPECT_EQ(HiveSign::growth(4), 2);
	EXPECT_EQ(HiveSign::growth(100), HiveSign::SIZES);
	EXPECT_FLOAT_EQ(HiveSign::glow(-3), 0); // (its lesson is still on the way)
	EXPECT_FLOAT_EQ(HiveSign::glow(4), 1);
	EXPECT_FLOAT_EQ(HiveSign::glow(50), 0);
}
