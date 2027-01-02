// Temperament, mind, and the ways of a kind as genes (Nature.h): children
// take after their parents and lines bred for a trait keep it, a child of two
// kinds has some of both's ways, and it is all kept with the world.

#include "World.h"
#include "creatures/BreedTraits.h"
#include "creatures/Inbreeding.h"
#include "creatures/BreedTraits.h"
#include "creatures/Inbreeding.h"
#include "creatures/Nature.h"
#include "creatures/RuleText.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {
struct Families {
	std::unique_ptr<historyManager> was = std::move(world.history);
	Families() {
		world.history = std::make_unique<historyManager>();
		Nature::reset();
	}
	~Families() {
		Nature::reset();
		world.history = std::move(was);
	}
};
void readBack(const std::string& text) {
	std::istringstream lines(text);
	for (std::string line; std::getline(lines, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(Nature::readLine(key, l)) << line.substr(0, 40);
	}
}
// a "nature" line of a creature whose copies are these: traits' all `t`, ways'
// as given, patches' all `p`
std::string lineOf(const std::string& who, float t, const std::vector<std::pair<int, float>>& ways, float p) {
	static const char* const L = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	auto two = [&](float v) {
		const int n = (int)std::lround((v + 8) * 256);
		return std::string{L[n >> 6], L[n & 63], L[n >> 6], L[n & 63]};
	};
	std::string s = "nature " + who + " ";
	for (int i = 0; i < Nature::TRAITS * Nature::GENES_EACH; i++)
		s += two(t);
	s += " ";
	for (int w = 0; w < Nature::WAYS; w++) {
		float v = 0;
		for (auto& [k, x] : ways)
			if (k == w)
				v = x;
		s += two(v);
	}
	s += " ";
	for (int i = 0; i < Nature::PATCHES; i++)
		s += two(p);
	return s;
}
} // namespace

TEST(Nature, FoundersAreSpreadAsBefore) {
	Families w;
	const int N = 3000;
	for (int t : {(int)BOLDNESS, (int)TEMPER, Nature::FIRST_MIND + (int)MG_PATIENCE, (int)Nature::AGEING}) {
		double sum = 0, squares = 0, linked = 0;
		for (int i = 0; i < N; i++) {
			const std::string m = "F" + std::to_string(i);
			const float z = Nature::geneScore(m, t);
			sum += z, squares += z * z, linked += z * Nature::geneScore(m, CURIOSITY);
		}
		EXPECT_NEAR(sum / N, 0, 0.08) << t;
		EXPECT_NEAR(squares / N, 1, 0.12) << t;
		if (t == BOLDNESS) // (the bold tend to be curious)
			EXPECT_NEAR(linked / N, 0.3, 0.08);
	}
	for (int k = 0; k < Nature::WAYS; k++)
		if (k == Nature::COMPANY_SENSE || k == Nature::SIGN_SENSE || k == Nature::OPEN_KINDS || k == Nature::DANCE_LOVE) // (every kind's)
			EXPECT_NEAR(Nature::wayOf("F1", k), 1, 0.51);
		else
			EXPECT_EQ(Nature::wayOf("F1", k), 0) << k; // (norns have none)
}

// a line's gains stay with it: the parents' average passes whole in the genes
TEST(Nature, ChildrenTakeAfterTheirParents) {
	Families w;
	double child = 0, parents = 0, both = 0, mid = 0;
	const int N = 6000;
	for (int i = 0; i < N; i++) {
		const std::string n = std::to_string(i), m = "M" + n, f = "F" + n;
		Nature::inherit("zz" + n, m, f, false);
		Nature::hatched("zz" + n, "C" + n);
		const double p = (Nature::geneScore(m, ENERGY) + Nature::geneScore(f, ENERGY)) / 2, c = Nature::geneScore("C" + n, ENERGY);
		child += c, parents += p, both += c * p, mid += p * p;
	}
	EXPECT_NEAR(both / mid, 1, 0.08); // (child on the parents' average: slope 1)
	EXPECT_NEAR(child / N, parents / N, 0.06);
	// nor does a pair of high ones' line slide back, over ten generations
	readBack(lineOf("H1", 0.8f, {}, 0.5f) + "\n" + lineOf("H2", 0.8f, {}, 0.5f) + "\n");
	const float was = Nature::geneScore("H1", ENERGY);
	EXPECT_GT(was, 1.5f);
	// (many lines, on average: any one of them wanders by chance)
	const int LINES = 40;
	double after = 0;
	for (int l = 0; l < LINES; l++) {
		std::string a = "H1", b = "H2";
		for (int g = 0; g < 10; g++) {
			const std::string n = std::to_string(l) + "_" + std::to_string(g);
			for (auto* k : {"x", "y"}) {
				Nature::inherit(k + n, a, b, false);
				Nature::hatched(k + n, std::string(k) + "H" + n);
			}
			a = "xH" + n, b = "yH" + n;
		}
		after += Nature::geneScore(a, ENERGY);
	}
	EXPECT_NEAR(after / LINES, was, 0.4);
}

TEST(Nature, AChildOfTwoKindsHasSomeOfBoths) {
	Families w;
	readBack(lineOf("BONEY", 0, {{Nature::PACK, 1}, {Nature::FOOD_THIEF, 1}, {Nature::GERM_CARRIER, 1}}, 0.2f) + "\n" +
			 lineOf("ETTIN", 0, {{Nature::HOARDER, 1.5f}}, 0.8f) + "\n");
	// (now and then a copy changes on its way: one of a clutch without a change)
	for (int i = 0; i < 40; i++) {
		Nature::inherit("egg", "ETTIN", "BONEY", false);
		Nature::hatched("egg", "KID");
		if (std::fabs(Nature::wayOf("KID", Nature::PACK) - 0.5f) < 0.02f && std::fabs(Nature::wayOf("KID", Nature::HOARDER) - 0.75f) < 0.02f && Nature::wayOf("KID", Nature::MACHINE_MINDER) == 0 &&
			std::fabs(Nature::patch("KID", 0) - 0.5f) < 0.02f)
			break;
	}
	EXPECT_NEAR(Nature::wayOf("KID", Nature::PACK), 0.5f, 0.02f);
	EXPECT_NEAR(Nature::wayOf("KID", Nature::HOARDER), 0.75f, 0.02f);
	EXPECT_EQ(Nature::wayOf("KID", Nature::MACHINE_MINDER), 0);
	EXPECT_NEAR(Nature::patch("KID", 0), 0.5f, 0.02f);
	// two such: a quarter of the young have none of a way, a quarter all
	int none = 0, half = 0, all = 0;
	for (int i = 0; i < 1200; i++) {
		const std::string n = std::to_string(i);
		Nature::inherit("g" + n, "KID", "KID", false);
		Nature::hatched("g" + n, "G" + n);
		const float v = Nature::wayOf("G" + n, Nature::PACK);
		(v < 0.25f ? none : v < 0.75f ? half : all)++;
	}
	EXPECT_NEAR(none, 300, 60);
	EXPECT_NEAR(half, 600, 70);
	EXPECT_NEAR(all, 300, 60);
}

TEST(Nature, KeptWithTheWorld) {
	Families w;
	std::vector<float> was;
	for (int t = 0; t < Nature::TRAITS; t++)
		was.push_back(Nature::geneScore("A", t));
	const float patch = Nature::patch("A", 3);
	Nature::inherit("egg", "A", "B", false);
	std::ostringstream out;
	Nature::save(out);
	Nature::reset();
	readBack(out.str());
	for (int t = 0; t < Nature::TRAITS; t++)
		EXPECT_NEAR(Nature::geneScore("A", t), was[t], 0.02f) << t;
	EXPECT_NEAR(Nature::patch("A", 3), patch, 0.02f);
	std::ostringstream again;
	Nature::save(again);
	EXPECT_EQ(out.str(), again.str());
	// a broken line is passed over
	Nature::reset();
	readBack("nature X abc def\nnature Y\nnature-unborn Z ab cd ef\n");
	std::ostringstream none;
	Nature::save(none);
	EXPECT_EQ(none.str(), "");
}

TEST(Nature, PatchesAreEvenlySpread) {
	Families w;
	int under = 0;
	for (int i = 0; i < 4000; i++)
		under += Nature::patch("P" + std::to_string(i), 2) < 0.45f;
	EXPECT_NEAR(under / 4000.0, 0.45, 0.03); // (a white face, 45 in 100, as before)
}

TEST(Nature, RulesMayNameAWay) {
	RuleText::Options o;
	auto p = RuleText::parse("scent lair\nany.egg-thief smell lair bring 5 1.5 drop 0.5\nany.egg-guard:female@youth-old smell lair follow 1 when awake\nany.no-such-way smell lair follow 1\n", o);
	ASSERT_EQ(p.rules.size(), 2u);
	EXPECT_EQ(p.rules[0].who.way, (int)Nature::EGG_THIEF);
	EXPECT_EQ(p.rules[1].who.way, (int)Nature::EGG_GUARD);
	EXPECT_EQ(p.rules[1].who.sex, 1);
	EXPECT_EQ(p.errors.size(), 1u);
	for (int k = 0; k < Nature::WAYS; k++) {
		EXPECT_EQ(Nature::wayFromKey(Nature::wayKey(k)), k);
		EXPECT_GT(std::string(Nature::waySays(k)).size(), 10u);
	}
}

// a breed's settings are written and read back
TEST(Nature, ABreedsOwn) {
	BreedTraits::Traits t;
	EXPECT_EQ(BreedTraits::write(t), "");
	t.ways["egg-keeper"] = 1.5f, t.ways["pack"] = 0;
	t.patches[2] = 1, t.patches[7] = 0;
	t.stock = 8;
	t.ageing.middle = 1, t.brainGrowth.middle = -1.5f, t.brainResilience.spread = 0.5f;
	t.founders["weaklegs"] = 0.5f;
	const auto r = BreedTraits::read(BreedTraits::write(t) + "habit=no-such,1\npatch=9,1\n");
	EXPECT_EQ(r.ways, t.ways);
	EXPECT_EQ(r.patches, t.patches);
	EXPECT_EQ(r.stock, 8);
	EXPECT_EQ(r.ageing.middle, 1);
	EXPECT_EQ(r.brainGrowth.middle, -1.5f);
	EXPECT_EQ(r.brainResilience.spread, 0.5f);
	EXPECT_EQ(r.founders, t.founders);
	EXPECT_FALSE(BreedTraits::morphsSet(r)); // (a health gene is no colour)
	// a stock's founders are kin
	Families w;
	Inbreeding::reset();
	int herd = 0, family = 0;
	for (int i = 0; i < 100; i++) {
		const std::string n = std::to_string(i);
		Inbreeding::founding("H" + n, "breed", 8);
		Inbreeding::founding("F" + n, "breed", 4);
		herd += Inbreeding::matching("H" + n), family += Inbreeding::matching("F" + n);
	}
	EXPECT_NEAR(herd / 100.0, 64 / 8.0, 1.5);
	EXPECT_NEAR(family / 100.0, 64 / 4.0, 2);
	Inbreeding::reset();
}
