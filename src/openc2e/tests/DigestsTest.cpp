// The Baby's Milk vendor's bottles give Milk (chemical 194) only to creatures
// whose genes digest it (genomeDigests, the C2 command DIGE): a Kai norn's
// Tummy has a reaction that takes it in and keeps Milk until it does; other
// creatures have no reaction, or clear Milk at once. These genomes are built
// here, so no game data is needed.

#include "openc2e/GenomeDigests.h"

#include "fileformats/genomeFile.h"

#include <gtest/gtest.h>
#include <memory>

namespace {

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

} // namespace

TEST(Digests, KaiTummyDigestsMilk) {
	genomeFile g;
	g.genes.push_back(std::make_unique<organGene>(2, false));
	reaction(g, 73, 152, 70, 152); // Starch with Bile Acid into Glucose
	reaction(g, 194, 0, 70, 195); // Milk into Glucose and Milk Byproducts
	EXPECT_TRUE(genomeDigests(g, 194, true));
	EXPECT_TRUE(genomeDigests(g, 194, false));
	EXPECT_TRUE(genomeDigests(g, 73, false));
}

TEST(Digests, MadeIsNotDigested) {
	genomeFile g;
	reaction(g, 196, 0, 194, 0); // Maternal Pheromone into Milk: makes it
	EXPECT_FALSE(genomeDigests(g, 194, true));
	EXPECT_TRUE(genomeDigests(g, 196, true));
}

TEST(Digests, SecondReactantCounts) {
	genomeFile g;
	reaction(g, 0, 194, 70, 0);
	EXPECT_TRUE(genomeDigests(g, 194, false));
}

TEST(Digests, DormantAndOtherSexLeftOut) {
	genomeFile g;
	bioReactionGene* dormant = reaction(g, 194, 0, 70, 0);
	dormant->header.flags.notexpressed = true;
	EXPECT_FALSE(genomeDigests(g, 194, true));
	bioReactionGene* male = reaction(g, 194, 0, 70, 0);
	male->header.flags.maleonly = true;
	EXPECT_FALSE(genomeDigests(g, 194, true));
	EXPECT_TRUE(genomeDigests(g, 194, false));
}

TEST(Digests, NoneAndOutOfRange) {
	genomeFile g;
	EXPECT_FALSE(genomeDigests(g, 194, true));
	reaction(g, 194, 0, 70, 0);
	EXPECT_FALSE(genomeDigests(g, 0, true));
	EXPECT_FALSE(genomeDigests(g, 300, true));
}

TEST(Digests, GoneAtOnceIsNotDigested) {
	// a Kai hybrid with the Tummy's reaction and the other parent's
	// half-lives: Milk at half-life 0 is gone before the reaction runs
	genomeFile g;
	reaction(g, 194, 0, 70, 195);
	auto h = std::make_unique<bioHalfLivesGene>(2);
	for (auto& v : h->halflives)
		v = 248;
	h->halflives[194] = 0;
	bioHalfLivesGene* halves = h.get();
	g.genes.push_back(std::move(h));
	EXPECT_FALSE(genomeDigests(g, 194, true));
	halves->halflives[194] = 248; // the Kai's own: kept until digested
	EXPECT_TRUE(genomeDigests(g, 194, true));
}
