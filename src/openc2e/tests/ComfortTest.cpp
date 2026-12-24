// Comfort objects (creatures/Comfort.h): familiarity with a kind grows with
// good use and falls to nothing once using it is expected to hurt; a toy
// eases fear only in a frightened creature, more for a familiar toy, for the
// shy and reactive, and for the young; and the homeostat mind reads its
// familiarity from its own records of a kind, apart from other kinds.

#include "openc2e/creatures/Comfort.h"
#include "openc2e/creatures/CreatureMind.h"

#include <array>
#include <fmt/core.h>
#include <gtest/gtest.h>
#include <string>

using namespace Comfort;

TEST(Comfort, FamiliarityGrowsWithGoodUse) {
	EXPECT_FLOAT_EQ(familiarity(0, 0.1f, 0.0f), 0.0f);
	float last = 0.0f;
	for (int tries : {1, 3, 5, 10, 20, 50}) {
		float f = familiarity(tries, 0.1f, 0.0f);
		EXPECT_GT(f, last) << tries << " tries";
		EXPECT_LT(f, 1.0f);
		last = f;
	}
	// about half at five good plays
	EXPECT_NEAR(familiarity(5, 0.1f, 0.0f), 0.5f, 0.01f);
	// the same tries, less good: less familiar; bad: not at all
	EXPECT_LT(familiarity(10, 0.0f, 0.0f), familiarity(10, 0.1f, 0.0f));
	EXPECT_FLOAT_EQ(familiarity(10, -0.1f, 0.0f), 0.0f);
}

TEST(Comfort, HurtFadesIt) {
	float safe = familiarity(20, 0.1f, 0.0f);
	EXPECT_LT(familiarity(20, 0.1f, 0.02f), safe);
	// (at the cut-off itself, none to within a millionth: 32-bit x86 may
	// keep the constant 0.06 wider than the float passed in, which leaves
	// about 2e-8)
	EXPECT_NEAR(familiarity(20, 0.1f, 0.06f), 0.0f, 1e-6f);
	EXPECT_FLOAT_EQ(familiarity(20, 0.1f, 0.3f), 0.0f);
}

TEST(Comfort, ReliefOnlyWhenFrightened) {
	EXPECT_FLOAT_EQ(relief(0.8f, 0, 1.0f, 1.0f), 0.0f);
	EXPECT_FLOAT_EQ(relief(0.8f, 32, 1.0f, 1.0f), 0.0f);
	EXPECT_GT(relief(0.8f, 64, 1.0f, 1.0f), 0.0f);
	// the more frightened, the more (up to a full fright)
	EXPECT_LT(relief(0.8f, 64, 1.0f, 1.0f), relief(0.8f, 128, 1.0f, 1.0f));
	EXPECT_FLOAT_EQ(relief(0.8f, 160, 1.0f, 1.0f), relief(0.8f, 255, 1.0f, 1.0f));
	// a new toy (no familiarity) does nothing; a familiar one more than a little known one
	EXPECT_FLOAT_EQ(relief(0.0f, 200, 1.0f, 1.0f), 0.0f);
	EXPECT_LT(relief(0.2f, 200, 1.0f, 1.0f), relief(0.8f, 200, 1.0f, 1.0f));
}

TEST(Comfort, ShyReactiveAndYoungGainMost) {
	std::array<float, 7> average{}, shy{}, bold{};
	shy[0] = -1.5f, shy[5] = 1.5f; // shy and reactive
	bold[0] = 1.5f, bold[5] = -1.5f; // bold and steady-nerved
	EXPECT_FLOAT_EQ(temperamentFactor(average), 1.0f);
	EXPECT_GT(temperamentFactor(shy), 1.5f);
	EXPECT_LT(temperamentFactor(bold), 0.7f);
	// within 0.5-2 however extreme
	std::array<float, 7> extreme{};
	extreme[0] = -2.0f, extreme[5] = 2.0f;
	EXPECT_LE(temperamentFactor(extreme), 2.0f);
	extreme[0] = 2.0f, extreme[5] = -2.0f;
	EXPECT_GE(temperamentFactor(extreme), 0.5f);
	// babies most, then children, adolescents, and the grown
	for (int stage = 1; stage < 7; stage++)
		EXPECT_LE(stageWeight(stage), stageWeight(stage - 1)) << "stage " << stage;
	EXPECT_GT(stageWeight(0), stageWeight(4));
	// five friend-nearby steps (1 fear each) for an average grown creature
	// with a well-known toy, but only as it plays; never more than 12
	EXPECT_NEAR(relief(0.8f, 255, 1.0f, stageWeight(4)), 5.1f, 0.05f);
	EXPECT_FLOAT_EQ(relief(1.0f, 255, 2.0f, stageWeight(0)), 12.0f);
}

namespace {
// a mind's saved state with records of acting on toys (category 13) and
// on food (category 6); deltas are the expected change in each of the 17
// needs (Boredom is the 11th, Pain the 1st)
std::string stateWith(int toyTries, float boredom, float pain) {
	std::string deltas;
	for (int i = 0; i < 17; i++)
		deltas += fmt::format(" {}", i == 10 ? boredom : i == 0 ? pain : 0.0f);
	std::string s = "statever 9\n";
	s += fmt::format("expect 13 1 {}{}\n", toyTries, deltas);
	s += fmt::format("expect 13 2 {}{}\n", toyTries / 2, deltas);
	s += "expect 6 12 40 0 0 -0.2 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
	return s;
}
} // namespace

TEST(Comfort, MindReadsFamiliarityFromItsRecords) {
	auto mind = createCreatureMind("homeostat");
	ASSERT_TRUE(mind);
	int tries = -1;
	EXPECT_FLOAT_EQ(mind->familiarity(13, &tries), 0.0f);
	EXPECT_EQ(tries, 0);

	mind->loadState(stateWith(20, -0.1f, 0.0f));
	float known = mind->familiarity(13, &tries);
	EXPECT_EQ(tries, 30); // pushes and pulls together
	EXPECT_GT(known, 0.7f);
	// food is a kind of its own, never played with
	EXPECT_FLOAT_EQ(mind->familiarity(13 + 1, &tries), 0.0f);

	// hurt while playing: the record expects pain, and the comfort fades
	auto hurt = createCreatureMind("homeostat");
	hurt->loadState(stateWith(20, -0.1f, 0.08f));
	EXPECT_FLOAT_EQ(hurt->familiarity(13), 0.0f);

	// played with a little: a little familiar
	auto little = createCreatureMind("homeostat");
	little->loadState(stateWith(2, -0.1f, 0.0f));
	EXPECT_GT(little->familiarity(13), 0.0f);
	EXPECT_LT(little->familiarity(13), known);
}
