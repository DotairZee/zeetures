// What made a creature feel as it does (Reasons.h), and how loud toys wake
// sleepers (Noise.h): the parts that need no world.

#include "openc2e/creatures/Noise.h"
#include "openc2e/creatures/Reasons.h"
#include "openc2e/creatures/Relationships.h"
#include "openc2e/creatures/Temperament.h"

#include <gtest/gtest.h>

namespace {
Reasons::Cause cause(const std::string& who, float weight, unsigned int tick) {
	Reasons::Cause c;
	c.who = who;
	c.kind = 36;
	c.weight = weight;
	c.tick = tick;
	return c;
}
} // namespace

TEST(Reasons, CausesFadeAndAreForgotten) {
	const auto c = cause("AAAA", 0.8f, 1000);
	EXPECT_NEAR(Reasons::left(c, 1000), 0.8f, 1e-4);
	EXPECT_NEAR(Reasons::left(c, 1600), 0.4f, 1e-4);
	EXPECT_EQ(Reasons::left(c, 1000 + Reasons::FORGOTTEN + 1), 0);
	EXPECT_EQ(Reasons::left(Reasons::Cause(), 1000), 0);
}

TEST(Reasons, TheStrongerCauseIsKept) {
	const auto big = cause("AAAA", 0.8f, 1000);
	EXPECT_EQ(Reasons::keep(big, cause("BBBB", 0.2f, 1010)).who, "AAAA"); // a small one soon after
	EXPECT_EQ(Reasons::keep(big, cause("BBBB", 0.2f, 2900)).who, "BBBB"); // the first has faded
	EXPECT_EQ(Reasons::keep(big, cause("BBBB", 0.9f, 1010)).who, "BBBB");
	// the same one again adds up
	const auto twice = Reasons::keep(cause("AAAA", 0.3f, 1000), cause("AAAA", 0.3f, 1000));
	EXPECT_NEAR(twice.weight, 0.6f, 1e-4);
}

TEST(Reasons, WhatWasDoneIsKeptWhenTheSameOneStaysNear) {
	auto hit = cause("AAAA", 0.3f, 1000);
	hit.verb = 13;
	EXPECT_EQ(Reasons::keep(hit, cause("AAAA", 0.1f, 1100)).verb, 13);
}

TEST(Noise, LoudAndNearIsHeardMost) {
	EXPECT_GT(Noise::loudness("dru1"), Noise::loudness("vib1"));
	EXPECT_GT(Noise::loudness("GUI3"), 0); // (any case)
	EXPECT_EQ(Noise::loudness("kis1"), 0);
	EXPECT_GT(Noise::heard(20, 0), Noise::heard(300, 0));
	EXPECT_EQ(Noise::heard(5000, 0), 0);
	EXPECT_EQ(Noise::heard(0, 400), 0); // (another floor)
}

TEST(Noise, TheWornOutSleepThroughMore) {
	Temperament t;
	EXPECT_LT(Noise::wakesAt(20, t), Noise::loudness("dru1")); // one beat beside a light sleeper
	EXPECT_GT(Noise::wakesAt(240, t), 2 * Noise::loudness("dru1"));
	EXPECT_LT(Noise::wakesAt(255, t), 6 * Noise::loudness("dru1")); // but never for ever
}

TEST(Noise, TemperamentAndTirednessDecideHowUpset) {
	Temperament calm, cross, shy;
	cross.z[TEMPER] = 2;
	shy.z[BOLDNESS] = -2;
	EXPECT_GT(Noise::upset(100, cross).anger, Noise::upset(100, calm).anger);
	EXPECT_GT(Noise::upset(100, cross).harm, Noise::upset(100, calm).harm);
	EXPECT_GT(Noise::upset(100, shy).fear, Noise::upset(100, calm).fear);
	EXPECT_GT(Noise::upset(240, calm).anger, Noise::upset(20, calm).anger);
}

// (Relationships.h) growing up together puts off only close family
TEST(Relationships, ChildhoodFriendsAreNotPutOff) {
	Bond friends;
	friends.affinity = 0.5f;
	const float strangers = Relationships::bondFactor(friends, false);
	friends.coReared = true;
	EXPECT_EQ(Relationships::bondFactor(friends, false), strangers);
	EXPECT_NEAR(Relationships::bondFactor(friends, true), 0.5f, 1e-4); // (nor does family's liking count)
	friends.childhood = 1;
	EXPECT_EQ(Relationships::bondFactor(friends, false), strangers);
	friends.enemy = true;
	EXPECT_EQ(Relationships::bondFactor(friends, false), 0.0f);
}
