#include "openc2e/Agent.h"
#include "openc2e/AgentHelpers.h"
#include "openc2e/World.h"
#include "openc2e/caosScript.h"

#include <gtest/gtest.h>
#include <memory>

// What an object smells of is read from its eat script (event 12). A
// stimulus inside a test of one of its variables feeds only while the test
// holds, and STIM WRIT feeds its eater only as FROM.
static void install(const std::string& text) {
	caosScript s("c2", "");
	s.parse(text);
	s.installScripts();
}

namespace {
struct TestAgent : public Agent {
	TestAgent(unsigned char f, unsigned char g, unsigned short s)
		: Agent(f, g, s, 0) {}
	CompoundPart* part(unsigned int) override { return nullptr; }
};
} // namespace

TEST(FoodSmell, PotFeedsOnlyWhileItHoldsPortions) {
	// a pot like the game's honey pot: portions in OV00
	install("scrp 2 6 250 12 doif ov00 gt 0 subv ov00 1 stim writ from 0 255 0 0 73 100 37 100 0 0 0 0 endi endm");
	TestAgent pot(2, 6, 250);
	pot.var[0].setInt(3);
	EXPECT_GT(edibleNow(&pot), 0.5f);
	pot.var[0].setInt(0);
	EXPECT_EQ(edibleNow(&pot), 0.0f);
	// what it smells of in general is unchanged (the Analyse page, the
	// mind's sense of what a kind of thing gives)
	EXPECT_GT(edibleScent(&pot), 0.5f);
}

TEST(FoodSmell, ElseNegatesTheTest) {
	install("scrp 2 6 251 12 doif ov01 eq 0 snde drnk else stim writ from 0 255 0 0 73 100 0 0 0 0 0 0 endi endm");
	TestAgent a(2, 6, 251);
	a.var[1].setInt(0);
	EXPECT_EQ(edibleNow(&a), 0.0f);
	a.var[1].setInt(2);
	EXPECT_GT(edibleNow(&a), 0.0f);
}

TEST(FoodSmell, UntestedStimulusAlwaysFeeds) {
	// one stimulus inside the test, another outside it: always food
	install("scrp 2 6 252 12 doif ov00 gt 0 stim writ from 0 255 0 0 37 50 0 0 0 0 0 0 endi stim writ from 0 255 0 0 73 80 0 0 0 0 0 0 endm");
	TestAgent a(2, 6, 252);
	a.var[0].setInt(0);
	EXPECT_GT(edibleNow(&a), 0.0f);
}

TEST(FoodSmell, StimulusToTargIsNotFood) {
	// TARG in an eat script is the food itself
	install("scrp 2 25 250 12 doif pose eq 0 stim writ targ 0 255 0 0 73 100 70 30 37 80 0 0 endi endm");
	TestAgent a(2, 25, 250);
	EXPECT_EQ(edibleScent(&a), 0.0f);
	install("scrp 2 25 251 12 stim writ from 0 255 0 0 73 100 70 30 37 80 0 0 endm");
	TestAgent b(2, 25, 251);
	EXPECT_GT(edibleScent(&b), 0.5f);
}
