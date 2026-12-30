// Nursing and the Rich milk gene (owner, 2026-12-19; creatures/Nursing.h,
// Heredity.h): the gene, the Kai founder rule, who may nurse whom, and what
// a genome says about milk and Oxytocin. The genomes are built here, so no
// game data is needed.
#include "World.h"
#include "creatures/Heredity.h"
#include "creatures/Nursing.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"

#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>

namespace {

using Heredity::Pair;

struct History {
	std::unique_ptr<historyManager> was;
	History(std::initializer_list<const char*> monikers) {
		was = std::move(world.history);
		world.history = std::make_unique<historyManager>();
		for (const char* m : monikers)
			world.history->addRecord(m, 1, 1);
	}
	~History() { world.history = std::move(was); }
};

// founders whose moniker starts "KAI" are Kai-type
bool kaiByName(const std::string& m) {
	return m.rfind("KAI", 0) == 0;
}

struct KaiCheck {
	KaiCheck() { Heredity::setKaiCheck(kaiByName); }
	~KaiCheck() { Heredity::setKaiCheck(nullptr); }
};

void readAll(const std::string& text) {
	std::istringstream in(text);
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		Heredity::readLine(key, l);
	}
}

bioReactionGene* reaction(genomeFile& g, int r1, int r2, int p1, int p2) {
	auto r = std::make_unique<bioReactionGene>(2);
	int chems[4] = {r1, r2, p1, p2};
	for (int k = 0; k < 4; k++) {
		r->reactant[k] = (uint8_t)chems[k];
		r->quantity[k] = 1;
	}
	r->rate = 16;
	bioReactionGene* out = r.get();
	g.genes.push_back(std::move(r));
	return out;
}

void emitter(genomeFile& g, int organ, int tissue, int locus, int chem, int gain) {
	auto e = std::make_unique<bioEmitterGene>(2);
	e->organ = (uint8_t)organ, e->tissue = (uint8_t)tissue, e->locus = (uint8_t)locus, e->chemical = (uint8_t)chem;
	e->threshold = 24, e->rate = 4, e->gain = (uint8_t)gain;
	e->clear = e->digital = e->invert = false;
	g.genes.push_back(std::move(e));
}

void receptor(genomeFile& g, int organ, int tissue, int locus, int chem) {
	auto r = std::make_unique<bioReceptorGene>(2);
	r->organ = (uint8_t)organ, r->tissue = (uint8_t)tissue, r->locus = (uint8_t)locus, r->chemical = (uint8_t)chem;
	r->threshold = 0, r->nominal = 0, r->gain = 207;
	r->inverted = r->digital = false;
	g.genes.push_back(std::move(r));
}

creatureStimulusGene* stimulus(genomeFile& g, int stim, std::initializer_list<std::pair<int, int>> chems) {
	auto s = std::make_unique<creatureStimulusGene>(2);
	s->stim = (uint8_t)stim, s->significance = 0, s->sensoryneuron = 0, s->intensity = 0;
	s->modulate = s->addoffset = s->whenasleep = false;
	for (int i = 0; i < 4; i++)
		s->silent[i] = false, s->drives[i] = 255, s->amounts[i] = 0;
	int i = 0;
	for (auto& [c, a] : chems) {
		s->drives[i] = (uint8_t)c;
		s->amounts[i++] = (uint8_t)a;
	}
	creatureStimulusGene* out = s.get();
	g.genes.push_back(std::move(s));
	return out;
}

// the Kai Norns' milk and broodiness genes, as Lis Morris wrote them
// (kai-genome-report.md): #323, #326, #540, #598, #161, #164
void kaiGenes(genomeFile& g) {
	emitter(g, 0, 5, 3 + 17, 196, 96); // parent nearby -> Maternal Pheromone
	reaction(g, 196, 0, 194, 0); // -> Milk
	reaction(g, 194, 0, 70, 195); // Milk digested
	stimulus(g, 29, {{1, 190}, {198, 255}, {7, 112}, {173, 32}}); // laying: Oxytocin
	reaction(g, 118, 198, 199, 198); // Child Pheromone + Oxytocin -> Broodiness
	receptor(g, 0, 1, 19 + 17, 199); // Broodiness into drive cell 17
}

// a stock norn's: the parent cell gives Parent Pheromone, which only
// comforts (no milk); laying tires her
void stockGenes(genomeFile& g) {
	emitter(g, 0, 5, 3 + 17, 117, 48);
	reaction(g, 117, 0, 36, 0);
	reaction(g, 73, 152, 70, 152); // starch digested with bile
	stimulus(g, 29, {{1, 190}, {6, 160}, {7, 112}, {173, 32}});
}

} // namespace

TEST(Nursing, RichMilkIsAnUncommonPartialCareGene) {
	const Heredity::Locus* l = Heredity::findLocus("richmilk");
	ASSERT_NE(l, nullptr);
	EXPECT_EQ(l->dominance, Heredity::PARTIAL);
	EXPECT_STREQ(l->group, "care");
	EXPECT_GE(l->founder, 0.1f);
	EXPECT_LE(l->founder, 0.2f);
	EXPECT_FLOAT_EQ(l->mutation, 0.00025f);
	Heredity::reset();
	Heredity::setPair("TEST-MILK", "richmilk", Pair{1, 0});
	EXPECT_EQ(Heredity::copies("TEST-MILK", "richmilk"), 1);
	EXPECT_FLOAT_EQ(Heredity::strength("TEST-MILK", "richmilk"), 0.5f);
	auto named = Heredity::shownNames("TEST-MILK", "care");
	ASSERT_EQ(named.size(), 1u);
	EXPECT_EQ(named[0], "Rich milk (one copy)");
	EXPECT_TRUE(Heredity::shownNames("TEST-MILK", "colour").empty());
}

TEST(Nursing, KaiFoundersHaveTwoCopiesOthersAreRolled) {
	KaiCheck kai;
	Heredity::reset();
	for (int i = 0; i < 50; i++)
		EXPECT_EQ(Heredity::copies("KAI" + std::to_string(i), "richmilk"), 2);
	int copies = 0, n = 4000;
	for (int i = 0; i < n; i++)
		copies += Heredity::copies("FOUNDER" + std::to_string(i), "richmilk");
	const float share = copies / (2.0f * n);
	EXPECT_NEAR(share, Heredity::findLocus("richmilk")->founder, 0.02f);
	// the same moniker always rolls the same
	Heredity::reset();
	int again = 0;
	for (int i = 0; i < n; i++)
		again += Heredity::copies("FOUNDER" + std::to_string(i), "richmilk");
	EXPECT_EQ(again, copies);
}

TEST(Nursing, OlderSavesRollItKaiFoundersGetTwo) {
	KaiCheck kai;
	Heredity::reset();
	// a world saved before Rich milk: its heredity-loci line lacks it
	readAll("heredity-loci albino,leucistic,melanistic,erythristic,xanthic,piebald,speckled\n"
			"heredity KAIOLD albino=01\n"
			"heredity NORNOLD -\n");
	EXPECT_EQ(Heredity::copies("KAIOLD", "richmilk"), 2);
	EXPECT_EQ(Heredity::copies("KAIOLD", "albino"), 1);
	const int stock = Heredity::copies("NORNOLD", "richmilk");
	EXPECT_GE(stock, 0);
	EXPECT_LE(stock, 2);
	// a newer save knows the gene: a creature with none keeps none
	Heredity::reset();
	readAll("heredity-loci albino,richmilk\nheredity KAINEW -\n");
	EXPECT_EQ(Heredity::copies("KAINEW", "richmilk"), 0);
	// and saved copies come back as they were
	Heredity::reset();
	Heredity::setPair("NORNSAVED", "richmilk", Pair{1, 1});
	std::ostringstream out;
	Heredity::save(out);
	Heredity::reset();
	readAll(out.str());
	EXPECT_EQ(Heredity::copies("NORNSAVED", "richmilk"), 2);
}

TEST(Nursing, RichMilkIsInherited) {
	KaiCheck kai;
	History h({"MUMR", "DADR", "KAIMUM"});
	Heredity::reset();
	Heredity::setPair("MUMR", "richmilk", Pair{1, 1});
	Heredity::setPair("DADR", "richmilk", Pair{0, 0});
	for (int i = 0; i < 200; i++) {
		const std::string child = "CHLD" + std::to_string(i);
		Heredity::conceived(child, "MUMR", "DADR", false);
		Heredity::hatched(nullptr, child);
		const int c = Heredity::copies(child, "richmilk");
		EXPECT_TRUE(c == 1 || c == 2) << child; // (2 only by a rare mutation)
	}
	// a Kai-type egg with no parents known (the Hatchery's) is a founder
	Heredity::conceived("KAIEGG", "", "", false);
	Heredity::hatched(nullptr, "KAIEGG");
	EXPECT_EQ(Heredity::copies("KAIEGG", "richmilk"), 2);
}

// Milk-seeking (owner, 2026-12-30): every Kai founder has two copies, no other
// founder any; one copy is enough, and it goes down a cross as other genes do
TEST(Nursing, MilkSeekingIsEveryKaiNornsGene) {
	KaiCheck kai;
	const Heredity::Locus* l = Heredity::findLocus("milkseeking");
	ASSERT_NE(l, nullptr);
	EXPECT_EQ(l->dominance, Heredity::DOMINANT);
	EXPECT_STREQ(l->group, "care");
	Heredity::reset();
	for (int i = 0; i < 200; i++) {
		EXPECT_EQ(Heredity::copies("KAI" + std::to_string(i), "milkseeking"), 2);
		EXPECT_EQ(Heredity::copies("FOUNDER" + std::to_string(i), "milkseeking"), 0);
	}
	// a world saved before it: the Kai norns in it are given it
	Heredity::reset();
	readAll("heredity-loci albino,richmilk\n"
			"heredity KAIOLD richmilk=11\n"
			"heredity NORNOLD -\n");
	EXPECT_EQ(Heredity::copies("KAIOLD", "milkseeking"), 2);
	EXPECT_EQ(Heredity::copies("NORNOLD", "milkseeking"), 0);
	// a Kai norn's young by another norn, and an egg of no known parents
	History h({"KAIMUM", "DADR"});
	for (int i = 0; i < 200; i++) {
		const std::string child = "CHLD" + std::to_string(i);
		Heredity::conceived(child, "KAIMUM", "DADR", false);
		Heredity::hatched(nullptr, child);
		EXPECT_GE(Heredity::copies(child, "milkseeking"), 1) << child;
		EXPECT_FLOAT_EQ(Heredity::strength(child, "milkseeking"), 1.0f);
	}
	Heredity::conceived("KAIEGG", "", "", false);
	Heredity::hatched(nullptr, "KAIEGG");
	EXPECT_EQ(Heredity::copies("KAIEGG", "milkseeking"), 2);
}

TEST(Nursing, SupplyGrowsWithCopies) {
	const Nursing::Supply a = Nursing::supplyFor(0), b = Nursing::supplyFor(1), c = Nursing::supplyFor(2);
	EXPECT_LT(a.store, b.store);
	EXPECT_LT(b.store, c.store);
	EXPECT_LT(a.perMinute, b.perMinute);
	EXPECT_LT(b.perMinute, c.perMinute);
	// two copies: about a sip a minute, what a baby lives on (a bottle a
	// minute in the milk vendor's tests)
	EXPECT_GE(c.perMinute, 1.0f);
	EXPECT_LE(a.perMinute, 0.5f);
}

TEST(Nursing, WhoMayNurseWhom) {
	using Nursing::MOTHER;
	using Nursing::NONE;
	using Nursing::WET_NURSE;
	// her mother is around: only she nurses, and no father does
	EXPECT_EQ(Nursing::roleFor("MUM1", true, false, "MUM1", true), MOTHER);
	EXPECT_EQ(Nursing::roleFor("DAD1", false, true, "MUM1", true), NONE);
	EXPECT_EQ(Nursing::roleFor("MUM2", true, false, "MUM1", true), NONE); // (mothers are not wet nurses)
	// no mother around (dead, gone, none on record): a father nurses
	EXPECT_EQ(Nursing::roleFor("DAD1", false, true, "MUM1", false), WET_NURSE);
	EXPECT_EQ(Nursing::roleFor("DAD1", false, true, "", false), WET_NURSE);
	// but not a male who has fathered none, nor any female
	EXPECT_EQ(Nursing::roleFor("LAD1", false, false, "", false), NONE);
	EXPECT_EQ(Nursing::roleFor("MUM2", true, false, "", false), NONE);
	EXPECT_EQ(Nursing::roleFor("", false, true, "", false), NONE);
	// a Kai-type baby is fed only by a Kai-type nurser; any other by anyone
	EXPECT_TRUE(Nursing::feeds(true, true));
	EXPECT_FALSE(Nursing::feeds(true, false));
	EXPECT_TRUE(Nursing::feeds(false, true));
	EXPECT_TRUE(Nursing::feeds(false, false));
}

TEST(Nursing, WhatAGenomeSaysAboutMilkAndOxytocin) {
	genomeFile kai;
	kaiGenes(kai);
	EXPECT_TRUE(Nursing::kaiType(kai, true));
	EXPECT_TRUE(Nursing::milkFromParentCell(kai, true));
	EXPECT_TRUE(Nursing::milkFromParentCell(kai, false));
	EXPECT_TRUE(Nursing::usesOxytocin(kai, true));
	EXPECT_EQ(Nursing::layingOxytocin(kai, true), 255);
	genomeFile stock;
	stockGenes(stock);
	EXPECT_FALSE(Nursing::kaiType(stock, true));
	EXPECT_FALSE(Nursing::milkFromParentCell(stock, true));
	EXPECT_FALSE(Nursing::usesOxytocin(stock, true));
	EXPECT_EQ(Nursing::layingOxytocin(stock, true), 0);
	// a reaction that keeps Oxytocin but makes nothing a drive reads is not "using" it
	genomeFile half;
	stimulus(half, 29, {{198, 200}});
	reaction(half, 198, 105, 198, 0); // (it only wipes Oestrogen)
	EXPECT_FALSE(Nursing::usesOxytocin(half, true));
	EXPECT_EQ(Nursing::layingOxytocin(half, true), 200);
	// genes for the other sex do not count
	genomeFile male;
	emitter(male, 0, 5, 3 + 17, 196, 96);
	reaction(male, 196, 0, 194, 0)->header.flags.femaleonly = true;
	EXPECT_TRUE(Nursing::milkFromParentCell(male, true));
	EXPECT_FALSE(Nursing::milkFromParentCell(male, false));
}

// A Kai baby cannot digest until its bile comes in at Child; till then it
// lives on milk alone
TEST(Nursing, AKaiBabyLivesOnMilkUntilItMakesBile) {
	genomeFile kai;
	kaiGenes(kai);
	reaction(kai, 73, 152, 70, 152); // starch digested with bile
	EXPECT_TRUE(Nursing::milkOnly(kai, true, 0)); // (no bile at any age)
	emitter(kai, 1, 0, 0, 152, 40);
	kai.genes.back()->header.switchontime = (lifestage)1;
	for (bool female : {false, true}) {
		EXPECT_TRUE(Nursing::milkOnly(kai, female, 0));
		EXPECT_FALSE(Nursing::milkOnly(kai, female, 1));
		EXPECT_FALSE(Nursing::milkOnly(kai, female, 4));
	}
	// a norn that does not digest Milk is never kept from solid food
	genomeFile stock;
	stockGenes(stock);
	EXPECT_FALSE(Nursing::milkOnly(stock, true, 0));
	// a Milk digester that needs no bile eats from the start
	genomeFile both;
	kaiGenes(both);
	reaction(both, 73, 0, 70, 0);
	EXPECT_FALSE(Nursing::milkOnly(both, true, 0));
}

TEST(Nursing, LayingGivesNoOxytocin) {
	EXPECT_TRUE(Nursing::dropFromStimulus(29, 198));
	EXPECT_FALSE(Nursing::dropFromStimulus(29, 6)); // (her other chemicals as the genome says)
	EXPECT_FALSE(Nursing::dropFromStimulus(1, 198)); // (only the laying stimulus)
}
