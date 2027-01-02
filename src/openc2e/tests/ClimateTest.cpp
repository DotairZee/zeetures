// Albia's slow climate (Climate.h), how warm creatures like it (Warmth.h), and
// the record of how a population changes (Generations.h): the sums, and the
// whole of it run over many generations with the game's own inheritance.

#include "Climate.h"
#include "Weather.h"
#include "World.h"
#include "creatures/Generations.h"
#include "creatures/Nature.h"
#include "creatures/Warmth.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Alone { // a world's records to itself
	std::unique_ptr<historyManager> was = std::move(world.history);
	unsigned int tick = world.worldtickcount;
	Alone() {
		world.history = std::make_unique<historyManager>();
		Nature::reset();
		Generations::reset();
	}
	~Alone() {
		Nature::reset();
		Generations::reset();
		world.history = std::move(was);
		world.worldtickcount = tick;
	}
};

float warmthOf(const std::string& m) {
	return Nature::geneScore(m, Nature::WARMTH);
}

// a population's life: as many young each generation, their parents drawn by
// how well the air suits them; the record kept as the game keeps it
std::vector<std::string> generations(const std::string& tag, int creatures, int many, float air, std::mt19937& rng) {
	std::vector<std::string> now;
	for (int i = 0; i < creatures; i++) {
		now.push_back(fmt::format("{}0x{}", tag, i));
		world.history->addRecord(now.back(), 1, i % 2 + 1);
	}
	world.worldtickcount = 1;
	Generations::sample(now);
	for (int g = 1; g <= many; g++) {
		std::vector<std::string> young;
		auto parent = [&](int sex) { // (a mating that fails is tried again by whoever is next)
			while (true) {
				const int i = std::uniform_int_distribution<int>(0, creatures / 2 - 1)(rng) * 2 + sex;
				if (std::uniform_real_distribution<float>(0, 1)(rng) < Warmth::suits(std::clamp(warmthOf(now[i]), -2.0f, 2.0f), air))
					return now[i];
			}
		};
		for (int i = 0; i < creatures; i++) {
			const std::string child = fmt::format("{}{}x{}", tag, g, i), mum = parent(1), dad = parent(0);
			monikerData& d = world.history->addRecord(child, 1, i % 2 + 1);
			d.mother = mum, d.father = dad;
			Nature::inherit(child, mum, dad, false);
			Nature::hatched(child, child);
			young.push_back(child);
		}
		now = young;
		world.worldtickcount += 3600;
		Generations::sample(now);
	}
	return now;
}

} // namespace

TEST(Climate, AnAgeTakesAYearToComeOn) {
	float c = 0;
	for (unsigned int i = 0; i < Climate::YEAR; i++)
		c = Climate::nearer(c, 1);
	EXPECT_NEAR(c, 1, 0.01f);
	EXPECT_EQ(Climate::nearer(0.5f, 0.5f), 0.5f);
	EXPECT_LT(Climate::nearer(0.5f, -1), 0.5f);
}

TEST(Climate, LeansTheWeatherAndNeverForbidsIt) {
	const int winter[9] = {27, 10, 10, 5, 5, 13, 25, 0, 5}, spring[9] = {28, 17, 18, 15, 10, 7, 0, 0, 5}, summer[9] = {40, 8, 7, 20, 5, 0, 0, 15, 5};
	const auto asIs = Climate::lean(winter, 3, 0);
	for (int i = 0; i < 9; i++)
		EXPECT_FLOAT_EQ(asIs[i], (float)winter[i]);
	EXPECT_GT(Climate::lean(winter, 3, -1)[Weather::SNOW], 40);
	EXPECT_LT(Climate::lean(winter, 3, 1)[Weather::SNOW], 10);
	EXPECT_GT(Climate::lean(winter, 3, 1)[Weather::SNOW], 0);
	EXPECT_GT(Climate::lean(summer, 1, 1)[Weather::HEATWAVE], 25);
	EXPECT_GT(Climate::lean(summer, 1, -1)[Weather::HEATWAVE], 0);
	EXPECT_EQ(Climate::lean(summer, 1, -1)[Weather::SNOW], 0); // (never in summer)
	EXPECT_GT(Climate::lean(spring, 0, -1)[Weather::SNOW], 0);
	EXPECT_GT(Climate::lean(spring, 0, 1)[Weather::HEATWAVE], 0);
}

TEST(Climate, IsKeptWithTheWorldAndReadsNonsenseSafely) {
	const unsigned int was = world.worldtickcount;
	world.worldtickcount = 1000;
	Climate::reset();
	std::istringstream line("1 0.5 0.9 5000 2");
	EXPECT_TRUE(Climate::readLine("climate-age", line));
	EXPECT_EQ(Climate::age(), Climate::WARM);
	std::ostringstream out;
	Climate::save(out);
	EXPECT_EQ(out.str(), "climate-age 1 0.500000 0.900 5000 2\n");
	std::istringstream bad("99 1e30 -1e30 4294967295 77");
	EXPECT_TRUE(Climate::readLine("climate-age", bad));
	EXPECT_LT((int)Climate::age(), (int)Climate::AGES);
	std::istringstream other("x");
	EXPECT_FALSE(Climate::readLine("weather-spell", other));
	Climate::reset();
	world.worldtickcount = was;
}

TEST(Warmth, SuitsBestWhereItIsAtHome) {
	EXPECT_FLOAT_EQ(Warmth::suits(0, Warmth::MIDDLE), 1);
	EXPECT_FLOAT_EQ(Warmth::suits(2, Warmth::best(2)), 1);
	EXPECT_GT(Warmth::suits(1, 135), Warmth::suits(-1, 135));
	EXPECT_LT(Warmth::suits(1, 80), Warmth::suits(-1, 80));
	EXPECT_FLOAT_EQ(Warmth::suits(0, 255), Warmth::LEAST); // (never barren of it)
	// ordinary places in mild times hardly matter to an ordinary creature
	EXPECT_GT(Warmth::suits(0, 102), 0.9f);
	EXPECT_GT(Warmth::suits(0, 128), 0.9f);
}

TEST(Warmth, TheAirLivedInFollowsSlowly) {
	EXPECT_NEAR(Warmth::settling(100, 200, 9000), 150, 0.1f);
	float t = 100;
	for (int i = 0; i < 900; i++)
		t = Warmth::settling(t, 200, 10);
	EXPECT_NEAR(t, 150, 0.5f); // (the same in small steps)
}

TEST(Nature, GenesFromBeforeWarmthAreGivenIt) {
	Alone w;
	// a line with one trait fewer: 4 letters a pair
	const std::string pair = "gAgA", zero = "gAgA";
	std::string traits, ways, patches;
	for (int i = 0; i < Nature::WARMTH * Nature::GENES_EACH; i++)
		traits += pair;
	for (int i = 0; i < Nature::WAYS; i++)
		ways += zero;
	for (int i = 0; i < Nature::PATCHES; i++)
		patches += zero;
	float sum = 0, squares = 0;
	for (int i = 0; i < 300; i++) {
		const std::string who = fmt::format("old{}", i);
		std::istringstream l(who + " " + traits + " " + ways + " " + patches);
		EXPECT_TRUE(Nature::readLine("nature", l));
		EXPECT_NEAR(Nature::geneScore(who, Nature::AGEING), 0, 0.01f); // (kept as they were)
		sum += warmthOf(who), squares += warmthOf(who) * warmthOf(who);
	}
	EXPECT_NEAR(sum / 300, 0, 0.2f);
	EXPECT_NEAR(std::sqrt(squares / 300), 1, 0.15f);
}

TEST(Generations, AWarmAgeMovesAPopulationAndMildTimesDoNot) {
	std::mt19937 rng(7);
	const int WORLDS = 24;
	int right = 0, wrong = 0, strays = 0, looked = 0;
	float moved = 0;
	for (int k = 0; k < WORLDS; k++) {
		{
			Alone w; // a warm age at its height
			generations(fmt::format("w{}-", k), 42, 10, Warmth::MIDDLE + Climate::DEGREES, rng);
			const auto p = Generations::chart(Generations::warmth()).back();
			moved += (p.average - p.middle) / WORLDS;
			right += Generations::beyond(p) > 0, wrong += Generations::beyond(p) < 0;
			// (the traits it says nothing to, which only chance moves)
			for (int t = 1; t < Generations::traits(); t++)
				strays += Generations::beyond(Generations::chart(t).back()) != 0, looked++;
		}
		{
			Alone w;
			generations(fmt::format("m{}-", k), 42, 10, Warmth::MIDDLE, rng);
			for (int t = 0; t < Generations::traits(); t++)
				strays += Generations::beyond(Generations::chart(t).back()) != 0, looked++;
		}
	}
	fmt::print("warm age, 10 generations of 42: moved {:+.2f}; seen in {} of {}, the wrong way in {}; chance took other traits out of their band in {} of {} ({:.1f}%)\n", moved, right, WORLDS, wrong, strays, looked, 100.0 * strays / looked);
	EXPECT_GT(moved, 0.6f);
	EXPECT_EQ(wrong, 0);
	EXPECT_LT((double)strays / looked, 0.05); // (said to be about 1 in 100)
}

TEST(Generations, IsKeptWithTheWorldAndStaysShort) {
	Alone w;
	std::mt19937 rng(3);
	const auto now = generations("s", 8, 300, Warmth::MIDDLE, rng);
	EXPECT_LE(Generations::chart(0).size(), 241u);
	EXPECT_EQ(Generations::chart(0).front().tick, 1u); // (where it began stays)
	const auto before = Generations::chart(3).back();
	std::ostringstream out;
	Generations::save(out);
	Generations::reset();
	EXPECT_TRUE(Generations::chart(0).empty());
	std::istringstream lines(out.str());
	for (std::string line; std::getline(lines, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(Generations::readLine(key, l));
	}
	const auto after = Generations::chart(3).back();
	EXPECT_EQ(after.tick, before.tick);
	EXPECT_NEAR(after.average, before.average, 0.001f);
	EXPECT_NEAR(after.chance, before.chance, 0.01f);
	// and it goes on as it would have
	world.worldtickcount += 3600;
	Generations::sample(now);
	EXPECT_NEAR(Generations::chart(3).back().chance, before.chance, 0.01f);
}
