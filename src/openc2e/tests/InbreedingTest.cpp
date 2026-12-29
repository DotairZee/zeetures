// Inbreeding (creatures/Inbreeding.h): the vigour genes, what follows from
// their matching, and the hidden weaknesses close breeding brings out
#include "creatures/Heredity.h"
#include "creatures/Inbreeding.h"
#include "historyManager.h"
#include "World.h"

#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {
struct Families { // an empty one, for the family records
	std::unique_ptr<historyManager> was = std::move(world.history);
	Families() {
		world.history = std::make_unique<historyManager>();
		Heredity::reset();
		Inbreeding::reset();
	}
	~Families() {
		Heredity::reset();
		Inbreeding::reset();
		world.history = std::move(was);
	}
	void add(const std::string& m, const std::string& mum = "", const std::string& dad = "") {
		world.history->addRecord(m, 1, 1);
		world.history->getMoniker(m).mother = mum;
		world.history->getMoniker(m).father = dad;
	}
	void child(const std::string& m, const std::string& mum, const std::string& dad) {
		add(m, mum, dad);
		Inbreeding::conceived("e" + m, mum, dad, false);
		Inbreeding::hatched("e" + m, m);
	}
};
void readBack(const std::string& text) {
	std::istringstream lines(text);
	for (std::string line; std::getline(lines, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(Inbreeding::readLine(key, l)) << line;
	}
}
const float WRIGHT[] = {0, 0.25f, 0.375f, 0.5f, 0.59375f, 0.671875f, 0.734375f};
} // namespace

// Nothing works out Wright's coefficient: it comes of passing copies down.
TEST(Inbreeding, GenesMatchAsWrightHasIt) {
	Families w;
	const int LINES = 150;
	double share[7] = {}, expected[7] = {};
	for (int n = 0; n < LINES; n++) {
		std::string b = "B" + std::to_string(n) + "_", s = "S" + std::to_string(n) + "_";
		w.add(b + "0"), w.add(s + "0");
		EXPECT_EQ(Inbreeding::matching(b + "0"), 0); // (a founder's copies all differ)
		for (int g = 1; g <= 7; g++) {
			const std::string mum = s + std::to_string(g - 1), dad = b + std::to_string(g - 1);
			expected[g - 1] += Inbreeding::ofYoung(mum, dad).inbred / LINES;
			w.child(b + std::to_string(g), mum, dad);
			w.child(s + std::to_string(g), mum, dad);
			share[g - 1] += Inbreeding::matching(s + std::to_string(g)) / (double)Inbreeding::VIGOUR / LINES;
		}
	}
	for (int g = 0; g < 7; g++) {
		EXPECT_NEAR(share[g], WRIGHT[g], 0.035) << g;
		EXPECT_NEAR(expected[g], WRIGHT[g], 0.035) << g;
	}
	// one unrelated mate: all differ again
	w.add("STRANGER");
	EXPECT_LT(Inbreeding::ofYoung("S0_7", "STRANGER").inbred, 0.01f);
	EXPECT_EQ(Inbreeding::ofYoung("S0_7", "STRANGER").dying, 0);
	w.child("FRESH", "S0_7", "STRANGER");
	EXPECT_LE(Inbreeding::matching("FRESH"), 1);
}

TEST(Inbreeding, ItCompounds) {
	using namespace Inbreeding;
	EXPECT_EQ(fade(0.25f), 0); // (the first generation is spared)
	EXPECT_FALSE(lethal(0.5f));
	EXPECT_TRUE(lethal(0.672f));
	for (int g = 1; g < 7; g++) {
		const Effects was = effectsFor(255, WRIGHT[g - 1]), now = effectsFor(255, WRIGHT[g]);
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

// born dying by its genes alone, not by a throw of the dice at hatching
TEST(Inbreeding, BornDyingIsInTheGenes) {
	Families w;
	int by[7] = {}, dying[7] = {};
	double said[7] = {};
	for (int n = 0; n < 120; n++) {
		const std::string line = std::to_string(n) + "_";
		w.add("M" + line + "0"), w.add("F" + line + "0");
		std::string mum = "F" + line + "0", dad = "M" + line + "0";
		for (int g = 0; g < 7; g++) {
			std::vector<std::string> well;
			const float chance = Inbreeding::ofYoung(mum, dad).dying;
			for (int k = 0; k < 8; k++) {
				const std::string c = "C" + line + std::to_string(g) + "_" + std::to_string(k);
				w.child(c, mum, dad);
				const bool doomed = Inbreeding::doomedFor(c) >= 0;
				EXPECT_EQ(doomed, Inbreeding::lethal(Inbreeding::of(c)));
				by[g]++, dying[g] += doomed, said[g] += chance;
				if (!doomed)
					well.push_back(c);
			}
			if (well.size() < 2)
				break;
			mum = well[0], dad = well[1];
		}
	}
	EXPECT_EQ(dying[0] + dying[1], 0);
	EXPECT_LT(dying[2], by[2] * 0.02);
	EXPECT_LT(dying[3], by[3] * 0.12);
	EXPECT_NEAR(dying[4] / (double)by[4], 0.44, 0.14);
	EXPECT_GT(dying[5], by[5] * 0.7);
	EXPECT_GT(dying[6], by[6] * 0.8);
	// (and what the Breeder's Kit says beforehand is right)
	for (int g = 0; g < 7; g++)
		EXPECT_NEAR(said[g] / by[g], dying[g] / (double)by[g], 0.05) << g;
}

// a world from before the genes: they come down its family records
TEST(Inbreeding, OldFamiliesAreGivenTheirs) {
	Families w;
	w.add("GM"), w.add("GF");
	w.add("A", "GM", "GF"), w.add("B", "GM", "GF");
	w.add("KID", "A", "B");
	EXPECT_NEAR(Inbreeding::ofYoung("A", "B").inbred, 0.25f, 0.12f);
	EXPECT_GT(Inbreeding::matching("KID"), 4);
	EXPECT_TRUE(Inbreeding::before("KID"));
	EXPECT_EQ(Inbreeding::of("KID"), 0); // (hatched before it did harm)
	EXPECT_FALSE(Inbreeding::before("GM"));
	// an egg of theirs laid before, hatching now, is not spared
	w.add("LATE", "A", "B");
	Inbreeding::hatched("noegg", "LATE");
	EXPECT_FALSE(Inbreeding::before("LATE"));
	EXPECT_GT(Inbreeding::of("LATE"), 0);
	// a broken record, one its own ancestor, does not hang; nor does a long line
	w.add("P", "Q", "Q"), w.add("Q", "P", "P");
	EXPECT_LE(Inbreeding::matching("P"), Inbreeding::VIGOUR);
	std::string was = "GM";
	for (int i = 0; i < 20000; i++) {
		const std::string m = "L" + std::to_string(i);
		w.add(m, was, "GF");
		was = m;
	}
	EXPECT_GT(Inbreeding::matching(was), 0);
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
	Families w;
	w.add("KIN1"), w.add("KIN2"), w.add("MUM"), w.add("DAD"), w.add("OLD", "MUM", "MUM");
	Inbreeding::set("KIN1", 32, false);
	Inbreeding::set("KIN2", 47, true);
	EXPECT_EQ(Inbreeding::of("OLD"), 0);
	const int old = Inbreeding::matching("OLD");
	EXPECT_GT(old, 0);
	Inbreeding::conceived("egg", "MUM", "MUM", false);
	Inbreeding::noteTrouble("KIN1", "brittlebones", "a fall hurt them 2.0 times as much.");
	for (int i = 0; i < 100; i++)
		Inbreeding::doomedTick("KIN2");
	std::ostringstream out;
	Inbreeding::save(out);
	EXPECT_EQ(out.str().find("vigour MUM"), std::string::npos); // (a founder's: not written)
	Inbreeding::reset();
	EXPECT_EQ(Inbreeding::matching("KIN1"), 0);
	readBack(out.str());
	EXPECT_EQ(Inbreeding::matching("KIN1"), 32);
	EXPECT_EQ(Inbreeding::matching("OLD"), old);
	EXPECT_TRUE(Inbreeding::before("OLD"));
	EXPECT_EQ(Inbreeding::doomedFor("KIN1"), -1);
	EXPECT_EQ(Inbreeding::doomedFor("KIN2"), Inbreeding::DOOM_TICKS - 100);
	bool fall = false;
	for (auto& t : Inbreeding::troubles("KIN1"))
		fall |= t.what == "a fall hurt them 2.0 times as much." && t.times == 1 && !t.now;
	EXPECT_TRUE(fall);
	Inbreeding::hatched("egg", "HATCHED");
	EXPECT_GT(Inbreeding::matching("HATCHED"), 10);
	// raised from the dead, it is no longer dying, with the same genes
	Inbreeding::risen("KIN3", "KIN2");
	EXPECT_EQ(Inbreeding::doomedFor("KIN3"), -1);
	EXPECT_EQ(Inbreeding::matching("KIN3"), 47);
	// 0.106.0's lines
	Inbreeding::reset();
	readBack("inbred KIN4 0.5938 700\ninbred-unborn eg12 0.2500\n");
	EXPECT_EQ(Inbreeding::doomedFor("KIN4"), 700);
}

// what the Health Kit says is troubling them, and only what is
TEST(Inbreeding, TroublesAreSaid) {
	Families w;
	w.add("WELL"), w.add("WEAK"), w.add("DYING");
	Inbreeding::set("WELL", 0, false);
	Inbreeding::set("WEAK", 32, false);
	Inbreeding::set("DYING", 45, true);
	for (auto& l : Heredity::loci())
		if (std::string(l.group) == "health")
			for (auto* m : {"WELL", "WEAK", "DYING"})
				Heredity::setPair(m, l.key, {0, 0});
	Heredity::setPair("WEAK", "weaklegs", {1, 1});
	EXPECT_TRUE(Inbreeding::troubles("WELL").empty());
	auto t = Inbreeding::troubles("WEAK");
	ASSERT_EQ(t.size(), 2u);
	EXPECT_EQ(t[0].name, "Weak legs");
	EXPECT_EQ(t[1].name, "Low vigour");
	EXPECT_TRUE(t[0].now);
	EXPECT_EQ(Inbreeding::troubles("DYING")[0].name, "Too inbred to live");
}
