// The Hive-Mind Ettins (creatures/HiveQueen.h): whose genes make them one of
// a hive, and that their rules read. Genomes made here, in the shape theirs is.
#include "common/io/SpanReader.h"
#include "creatures/Collective.h"
#include "creatures/HiveQueen.h"
#include "creatures/RuleText.h"
#include "fileformats/genomeFile.h"

#include <gtest/gtest.h>
#include <memory>

namespace {
void start(genomeFile& g) {
	const uint8_t file[] = {'d', 'n', 'a', '2', 'g', 'e', 'n', 'd'};
	SpanReader r(std::span<const uint8_t>(file, sizeof file));
	r >> g;
}
void reaction(genomeFile& g, int a, int b, int c, int d) {
	auto r = std::make_unique<bioReactionGene>(2);
	const int chem[4] = {a, b, c, d};
	for (int k = 0; k < 4; k++)
		r->reactant[k] = (uint8_t)chem[k], r->quantity[k] = 1;
	r->rate = 32;
	g.genes.push_back(std::move(r));
}
void sign(genomeFile& g) {
	auto e = std::make_unique<bioEmitterGene>(2);
	e->organ = 2, e->tissue = 0, e->locus = 0, e->chemical = HiveQueen::QUEEN;
	e->threshold = 0, e->rate = 1, e->gain = 255;
	g.genes.push_back(std::move(e));
}
} // namespace

TEST(HiveQueen, KnownByTheirGenes) {
	genomeFile g;
	start(g);
	EXPECT_FALSE(HiveQueen::genesOf(g));
	sign(g);
	reaction(g, 3, 64, 65, 3);
	reaction(g, 13, 64, 66, 13);
	reaction(g, 64, 12, 67, 12);
	EXPECT_FALSE(HiveQueen::genesOf(g)); // (nothing in it feels the scents)
	reaction(g, 63, 0, 12, 63);
	EXPECT_TRUE(HiveQueen::genesOf(g));
	EXPECT_FALSE(Collective::genesOf(g, true)); // (not Borg Norns)
	EXPECT_FALSE(Collective::someGenesOf(g));
	g.genes.pop_back();
	g.genes.pop_back();
	reaction(g, 63, 0, 12, 63);
	EXPECT_FALSE(HiveQueen::genesOf(g)); // (a child without all of it)
}

TEST(HiveQueen, TheirRulesRead) {
	RuleText::Options o;
	o.ownerWords = true;
	const auto t = RuleText::parse(HiveQueen::rules(), o);
	EXPECT_TRUE(t.errors.empty()) << (t.errors.empty() ? "" : t.errors[0].why);
	EXPECT_EQ(t.rules.size(), 9u);
}
