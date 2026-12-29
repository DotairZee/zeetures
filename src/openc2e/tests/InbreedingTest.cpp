// Inbreeding (creatures/Inbreeding.h): Wright's coefficient from a family
// tree, what follows from it, and the hidden weaknesses it brings out
#include "creatures/Heredity.h"
#include "creatures/Inbreeding.h"
#include "historyManager.h"
#include "World.h"

#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <sstream>
#include <string>

namespace {
using Tree = std::map<std::string, std::pair<std::string, std::string>>;
Inbreeding::Parents in(const Tree& t) {
	return [&t](const std::string& m) {
		auto it = t.find(m);
		return it == t.end() ? std::pair<std::string, std::string>() : it->second;
	};
}
// a line of brothers and sisters: Bn and Sn, the young of Bn-1 and Sn-1
Tree siblings(int generations) {
	Tree t;
	for (int g = 1; g <= generations; g++) {
		const std::string n = std::to_string(g), was = std::to_string(g - 1);
		t["B" + n] = {"S" + was, "B" + was};
		t["S" + n] = {"S" + was, "B" + was};
	}
	return t;
}
} // namespace

TEST(Inbreeding, CoefficientsAreWrights) {
	Tree t = siblings(8);
	const float known[] = {0, 0.25f, 0.375f, 0.5f, 0.59375f, 0.671875f, 0.734375f};
	for (int g = 0; g <= 6; g++)
		EXPECT_NEAR(Inbreeding::ofPair("B" + std::to_string(g), "S" + std::to_string(g), in(t)), known[g], 1e-4f) << g;
	// (it goes on rising no further than the generations looked back over)
	EXPECT_GE(Inbreeding::ofPair("B8", "S8", in(t)), 0.72f);
	// one unrelated mate: none
	EXPECT_EQ(Inbreeding::ofPair("B6", "STRANGER", in(t)), 0);
	EXPECT_EQ(Inbreeding::ofPair("B6", "", in(t)), 0);
	// parent and child 1/4, half-siblings 1/8, first cousins 1/16, an aunt 1/8
	Tree k = {{"A", {"M", "F"}}, {"B", {"M", "F"}}, {"H", {"M", "G"}}, {"CA", {"A", "X"}}, {"CB", {"Y", "B"}}};
	EXPECT_NEAR(Inbreeding::ofPair("A", "M", in(k)), 0.25f, 1e-5f);
	EXPECT_NEAR(Inbreeding::ofPair("A", "H", in(k)), 0.125f, 1e-5f);
	EXPECT_NEAR(Inbreeding::ofPair("CA", "CB", in(k)), 0.0625f, 1e-5f);
	EXPECT_NEAR(Inbreeding::ofPair("CA", "B", in(k)), 0.125f, 1e-5f);
	EXPECT_NEAR(Inbreeding::ofPair("CA", "CB", in(k)), Inbreeding::ofPair("CB", "CA", in(k)), 1e-6f);
	// a tree that bites its own tail does not hang
	Tree loop = {{"P", {"Q", "Q"}}, {"Q", {"P", "P"}}};
	EXPECT_LE(Inbreeding::ofPair("P", "Q", in(loop)), 1.0f);
}

TEST(Inbreeding, ItCompounds) {
	using namespace Inbreeding;
	EXPECT_EQ(fade(0.25f), 0); // (the first generation is spared)
	EXPECT_EQ(doomChance(0.5f), 0); // (none born dying before the fourth)
	EXPECT_GT(doomChance(0.594f), 0.1f);
	EXPECT_GT(doomChance(0.672f), 0.5f);
	EXPECT_EQ(doomChance(0.734f), 1);
	const float line[] = {0, 0.25f, 0.375f, 0.5f, 0.594f, 0.672f, 0.734f};
	for (int g = 1; g < 7; g++) {
		const Effects was = effectsFor(255, line[g - 1]), now = effectsFor(255, line[g]);
		EXPECT_LT(now.fertility, was.fertility) << g;
		EXPECT_LT(now.lifespan, was.lifespan) << g;
		EXPECT_LT(now.pace, was.pace) << g;
		EXPECT_GT(now.catching, was.catching) << g;
	}
	const Effects none = effectsFor(0, 0.25f), worst = effectsFor(255, 1);
	EXPECT_EQ(none.fertility, 1);
	EXPECT_EQ(none.pace, 1);
	EXPECT_EQ(none.tiring, 0);
	EXPECT_GT(worst.pace, 0.3f);
	EXPECT_GT(worst.lifespan, 0.3f);
}

TEST(Inbreeding, SiblingsYoungShowFarMoreWeaknesses) {
	auto was = std::move(world.history);
	world.history = std::make_unique<historyManager>();
	Heredity::reset();
	int founders = 0, plain = 0, sibs = 0;
	const int N = 1500;
	for (int i = 0; i < N; i++) {
		const std::string n = std::to_string(i), m = "M" + n, f = "F" + n;
		for (auto& p : {m, f}) {
			world.history->addRecord(p, 1, 1);
			founders += !Heredity::shownNames(p, "health").empty();
		}
		for (auto& c : {"A" + n, "B" + n}) {
			world.history->addRecord(c, 1, 1);
			Heredity::conceived("e" + c, m, f, false);
			Heredity::hatched(nullptr, "e" + c, c);
		}
		plain += !Heredity::shownNames("A" + n, "health").empty();
		Heredity::conceived("ec" + n, "A" + n, "B" + n, false);
		Heredity::hatched(nullptr, "ec" + n, "C" + n);
		sibs += !Heredity::shownNames("C" + n, "health").empty();
	}
	EXPECT_EQ(founders, 0);
	EXPECT_NEAR(plain / (float)N, 0.05f, 0.025f);
	EXPECT_NEAR(sibs / (float)N, 0.17f, 0.04f);
	Heredity::reset();
	world.history = std::move(was);
}

TEST(Inbreeding, KeptWithTheWorld) {
	Inbreeding::reset();
	Inbreeding::set("KIN1", 0.5f, false);
	Inbreeding::set("KIN2", 0.7344f, true);
	for (int i = 0; i < 100; i++)
		Inbreeding::doomedTick("KIN2");
	std::ostringstream out;
	Inbreeding::save(out);
	Inbreeding::reset();
	EXPECT_EQ(Inbreeding::of("KIN1"), 0);
	std::istringstream lines(out.str());
	for (std::string line; std::getline(lines, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(Inbreeding::readLine(key, l));
	}
	EXPECT_NEAR(Inbreeding::of("KIN1"), 0.5f, 1e-3f);
	EXPECT_EQ(Inbreeding::doomedFor("KIN1"), -1);
	EXPECT_EQ(Inbreeding::doomedFor("KIN2"), Inbreeding::DOOM_TICKS - 100);
	// raised from the dead, it is no longer dying
	Inbreeding::risen("KIN3", "KIN2");
	EXPECT_EQ(Inbreeding::doomedFor("KIN3"), -1);
	EXPECT_NEAR(Inbreeding::of("KIN3"), 0.7344f, 1e-3f);
	Inbreeding::reset();
}
