// C2 hopping (Hopping.h): who hops is inherited, one copy weakly and two
// fully, and saved; and in every pose of every hop one leg is ahead.
#include "creatures/Hopping.h"

#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <sstream>

using namespace Hopping;

namespace {

Gene two(Style s, Source from = BY_HAND) {
	Gene g;
	g.copy = {s, s};
	g.source = from;
	return g;
}
std::function<bool()> coins(unsigned int seed) {
	auto rng = std::make_shared<std::mt19937>(seed);
	return [rng] { return ((*rng)() & 1) != 0; };
}

} // namespace

TEST(Hopping, OneCopyShowsAndIsWeak) {
	for (unsigned int i = 0; i < 50; i++) {
		const Gene kid = cross(two(NONE), two(FROG), coins(i));
		EXPECT_EQ(kid.style(), FROG);
		EXPECT_FLOAT_EQ(kid.power(), 0.5f);
		EXPECT_EQ(kid.source, INHERITED);
	}
}

TEST(Hopping, TwoWaysOneShowsAndTheOtherIsCarried) {
	int frogs = 0;
	for (unsigned int i = 0; i < 400; i++) {
		const Gene kid = cross(two(FROG), two(KANGAROO), coins(i));
		EXPECT_FLOAT_EQ(kid.power(), 1);
		frogs += kid.style() == FROG;
		EXPECT_EQ(kid.carried(), kid.style() == FROG ? KANGAROO : FROG);
	}
	EXPECT_GT(frogs, 140);
	EXPECT_LT(frogs, 260);
}

TEST(Hopping, WeakParentsYoungFollowMendel) {
	Gene weak = two(NONE);
	weak.copy[1] = LITTLE;
	weak.shown = 1;
	int none = 0, full = 0;
	for (unsigned int i = 0; i < 800; i++) {
		const Gene kid = cross(weak, weak, coins(i));
		none += kid.power() == 0;
		full += kid.power() == 1;
	}
	EXPECT_NEAR(none / 800.0, 0.25, 0.06);
	EXPECT_NEAR(full / 800.0, 0.25, 0.06);
}

TEST(Hopping, NoHoppingInTheFamilyIsNoGene) {
	reset();
	EXPECT_EQ(conceive("1MUM", "1DAD", false).source, NO_RECORD);
	setGene("1MUM", two(MIXED));
	EXPECT_EQ(conceive("1MUM", "1DAD", false).style(), MIXED);
	EXPECT_EQ(conceive("1MUM", "1MUM", true), two(MIXED)); // (the Metamorph's: the same creature)
	reset();
}

TEST(Hopping, GenesAreSavedAndComeBack) {
	reset();
	Gene g = two(FROG, INHERITED);
	g.copy[1] = MIXED;
	g.shown = 1;
	setGene("1ABC", g);
	conceived("2DEF", g);
	std::ostringstream out;
	save(out);
	reset();
	EXPECT_EQ(geneOf("1ABC").source, NO_RECORD);
	std::istringstream in(out.str());
	int read = 0;
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		read += readLine(key, l);
	}
	EXPECT_EQ(read, 2);
	EXPECT_EQ(geneOf("1ABC"), g);
	std::istringstream broken("3XYZ 1 1 frog");
	EXPECT_TRUE(readLine("hop-gene", broken)); // (a broken line is left out)
	EXPECT_EQ(geneOf("3XYZ").source, NO_RECORD);
	reset();
}

TEST(Hopping, StylesHaveNamesAndKeys) {
	for (int s = NONE; s < STYLE_COUNT; s++)
		EXPECT_EQ(styleFromKey(styleKey(s)), s);
	EXPECT_EQ(styleFromKey("unset"), -1);
}

TEST(Hopping, OnlyTheMixedKindChangesInAHurry) {
	EXPECT_EQ(kindFor(LITTLE, true), SMALL);
	EXPECT_EQ(kindFor(FROG, false), LEAP);
	EXPECT_EQ(kindFor(KANGAROO, false), BOUND);
	EXPECT_EQ(kindFor(MIXED, false), SMALL);
	EXPECT_EQ(kindFor(MIXED, true), BOUND);
}

TEST(Hopping, OneLegIsAlwaysAheadAndEitherCanLead) {
	for (int p = 0; p < POSES; p++) {
		const auto left = pictures(p, true), right = pictures(p, false);
		// thighs 2 and 3, shins 7 and 8 (left, right): the higher picture is
		// further forward
		EXPECT_GE(left[2], left[3]) << p;
		EXPECT_NE(left[2] * 4 + left[7], left[3] * 4 + left[8]) << p;
		for (int part : {2, 4, 7, 9, 11})
			EXPECT_EQ(left[part], right[part + 1]) << p; // (the same, the other way round)
		for (int k = 0; k < 14; k++)
			EXPECT_LT(left[k], 4);
	}
}

TEST(Hopping, HopsAreAnEvenNumberOfTicksAndRiseAndFall) {
	for (int k = 0; k < KINDS; k++) {
		int ticks = 0;
		for (auto& p : shape(k).ground)
			ticks += p.second;
		for (auto& p : shape(k).air)
			ticks += p.second;
		EXPECT_EQ(ticks % 2, 0) << k; // (a walk's steps come every other tick)
		EXPECT_FLOAT_EQ(arc(shape(k).high, 0), 0);
		EXPECT_FLOAT_EQ(arc(shape(k).high, 0.5f), shape(k).high);
		EXPECT_FLOAT_EQ(arc(shape(k).high, 1), 0);
	}
}

TEST(Hopping, SmallWeakAndOldHopShorter) {
	EXPECT_FLOAT_EQ(sizeOf(56), 1);
	EXPECT_LT(sizeOf(30), 0.6f);
	EXPECT_FLOAT_EQ(sizeOf(1), 0.35f);
	EXPECT_FLOAT_EQ(vigor(1, 4), 1);
	EXPECT_LT(vigor(0.5f, 4), vigor(1, 4));
	EXPECT_LT(vigor(1, 6), vigor(1, 5));
	EXPECT_LT(vigor(1, 5), vigor(1, 4));
}

// Frog Norns are born to frog leaps: an installed breed counts as one by its
// name or its genome (Caitlin, 2026-12-27)
TEST(Hopping, FrogsAreKnownByNameOrGenome) {
	EXPECT_TRUE(Hopping::frogLine("0|l|Frog|2538-FrogNornV3_1.zip|frog.gen|Overrides/Images/a00l.s16|"));
	EXPECT_TRUE(Hopping::frogLine("0|bc|Swampy|x.zip|Frog.gen||"));
	EXPECT_TRUE(Hopping::frogLine("0|l|Tree Frogs|x.zip||"));
	EXPECT_FALSE(Hopping::frogLine("0|m|Mer|frogs-and-mers.zip|aqua.gen|Images/a00m.s16|"));
	EXPECT_FALSE(Hopping::frogLine("0|l|Lop Ear"));
	EXPECT_FALSE(Hopping::frogLine(""));
}
