// Holding hands (HandHolding.h): how willing a creature is to be led, and why
// one takes another's hand.
#include "creatures/HandHolding.h"

#include <gtest/gtest.h>

using namespace HandHolding;

TEST(HandHolding, ContentCreaturesComeAlong) {
	Mood calm;
	EXPECT_GT(willing(calm), 0.6f);
	// (one balk in half a minute or more, looked at twice a second)
	EXPECT_LT(balkChance(willing(calm)), 1.0f / 30.0f);
	Mood baby = calm;
	baby.stage = 0;
	EXPECT_GT(willing(baby), willing(calm));
}

TEST(HandHolding, StrongFeelingsMakeThemUnwilling) {
	const float calm = willing(Mood());
	for (float Mood::*feeling : {&Mood::pain, &Mood::hunger, &Mood::tired, &Mood::sleepy, &Mood::fear, &Mood::anger, &Mood::crowded}) {
		Mood m;
		m.*feeling = 0.3f; // (a mild one does not count)
		EXPECT_FLOAT_EQ(willing(m), calm);
		m.*feeling = 0.9f;
		EXPECT_LT(willing(m), calm - 0.1f);
	}
	Mood furious;
	furious.anger = furious.fear = 1.0f;
	EXPECT_LT(willing(furious), GIVES / 2);
}

TEST(HandHolding, WhoLeadsAndWhereMatter) {
	Mood liked, disliked, hungry, fed;
	liked.bond = 0.8f, disliked.bond = -0.8f;
	EXPECT_GT(willing(liked), willing(disliked) + 0.3f);
	hungry.hunger = fed.hunger = 0.9f;
	fed.toFood = true;
	EXPECT_GT(willing(fed), willing(hungry) + 0.2f);
	// a frightened one holds on to a friend
	Mood alone = Mood(), together = Mood();
	alone.fear = together.fear = 0.8f;
	together.bond = 0.5f;
	EXPECT_GT(willing(together), willing(alone) + 0.2f);
}

TEST(HandHolding, WillingnessStaysInBounds) {
	Mood best, worst;
	best.bond = 1, best.sociability = best.boldness = 2, best.temper = -2, best.stage = 0, best.lonely = best.boredom = 1;
	worst.bond = -1, worst.temper = 2, worst.sociability = worst.boldness = -2, worst.pain = worst.fear = worst.anger = worst.tired = worst.sleepy = worst.hunger = 1;
	EXPECT_LE(willing(best), 1.0f);
	EXPECT_GE(willing(worst), 0.0f);
}

TEST(HandHolding, ReasonsToTakeAHand) {
	Errand walk, trip, toFood, toNew, fleeing;
	trip.trip = true;
	toFood.toThing = toNew.toThing = true;
	toFood.liked = 0.4f;
	toNew.novelty = 0.8f;
	fleeing = toNew;
	fleeing.afraid = true;
	EXPECT_EQ(whyFor(walk, false), Why::COMPANY);
	EXPECT_EQ(whyFor(trip, false), Why::TRIP);
	EXPECT_EQ(whyFor(toFood, true), Why::SHOWING); // (a parent, its young)
	EXPECT_EQ(whyFor(toFood, false), Why::COMPANY);
	EXPECT_EQ(whyFor(toNew, false), Why::CURIOUS);
	EXPECT_EQ(whyFor(fleeing, true), Why::AFRAID); // over all else
	// the more pressing the reason, the readier; the sociable readier still
	EXPECT_GT(reachChance(Why::AFRAID, false, 0), reachChance(Why::TRIP, false, 0));
	EXPECT_GT(reachChance(Why::TRIP, false, 0), reachChance(Why::COMPANY, false, 0));
	EXPECT_GT(reachChance(Why::COMPANY, false, 1), reachChance(Why::COMPANY, false, -1));
	EXPECT_EQ(reachChance(Why::SHOWING, true, -2), reachChance(Why::SHOWING, true, 2));
	EXPECT_LE(reachChance(Why::AFRAID, false, 3), 1.0f);
}
