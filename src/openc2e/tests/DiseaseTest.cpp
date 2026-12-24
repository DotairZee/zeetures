// The Health Kit's illness card reads how a creature fights a germ from its
// genes (Disease::defenceAgainst): the organ whose reaction turns the antigen
// into its antibody, what else that reaction makes, and the chemicals on that
// organ's clock-rate receptors. These genomes are built here, shaped as Creatures
// 2's own norns have it (organ 16, the spleen: two of an antigen into one
// antibody and Fever toxin; its clock quickened by Amino Acid and Fatty Acid),
// so no game data is needed.

#include "openc2e/creatures/Disease.h"

#include "fileformats/genomeFile.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>

namespace {

void organ(genomeFile& g) {
	g.genes.push_back(std::make_unique<organGene>(2, false));
}

bioReactionGene* reaction(genomeFile& g, int r1, int r2, int p1, int p2) {
	auto r = std::make_unique<bioReactionGene>(2);
	int chems[4] = {r1, r2, p1, p2};
	for (int k = 0; k < 4; k++) {
		r->reactant[k] = (uint8_t)chems[k];
		r->quantity[k] = 1;
	}
	r->rate = 64;
	bioReactionGene* out = r.get();
	g.genes.push_back(std::move(r));
	return out;
}

// a receptor on its organ's locus (organ 2, tissue 0, locus: 0 clock rate,
// 1 repair rate, 2 injury)
void receptor(genomeFile& g, int locus, int chem, bool inverted = false) {
	auto r = std::make_unique<bioReceptorGene>(2);
	r->organ = 2;
	r->tissue = 0;
	r->locus = (uint8_t)locus;
	r->chemical = (uint8_t)chem;
	r->threshold = 16;
	r->nominal = 128;
	r->gain = 48;
	r->inverted = inverted;
	r->digital = true;
	g.genes.push_back(std::move(r));
}

bool has(const std::vector<int>& v, int c) {
	return std::find(v.begin(), v.end(), c) != v.end();
}

// a genome like a C2 norn's, in short: a liver-like organ first, then the spleen
genomeFile nornLike() {
	genomeFile g;
	organ(g);
	receptor(g, 0, 14); // (another organ's clock: not the spleen's)
	reaction(g, 140, 157, 0, 0);
	organ(g);
	receptor(g, 2, 249); // injury from an antigen: not about speed
	receptor(g, 0, 80); // Amino Acid
	receptor(g, 0, 71); // Fatty Acid
	receptor(g, 1, 151); // Vitamin C: repair only
	for (int a = 0; a < 8; a++)
		reaction(g, 248 + a, 0, 240 + a, 235);
	return g;
}

} // namespace

TEST(Disease, DefenceFoundInTheSpleen) {
	genomeFile g = nornLike();
	Disease::Defence d = Disease::defenceAgainst(g, 5);
	EXPECT_TRUE(d.antibody);
	EXPECT_EQ(d.alsoMakes, std::vector<int>({235}));
	EXPECT_TRUE(has(d.quickens, 80));
	EXPECT_TRUE(has(d.quickens, 71));
	// neither another organ's clock nor the spleen's repair rate
	EXPECT_FALSE(has(d.quickens, 14));
	EXPECT_FALSE(has(d.quickens, 151));
	EXPECT_TRUE(d.slows.empty());
}

TEST(Disease, NoReactionNoAntibody) {
	genomeFile g;
	organ(g);
	receptor(g, 0, 80);
	reaction(g, 248, 0, 240, 235); // antigen 0 only
	Disease::Defence d = Disease::defenceAgainst(g, 5);
	EXPECT_FALSE(d.antibody);
	EXPECT_TRUE(d.quickens.empty());
	EXPECT_TRUE(Disease::defenceAgainst(g, 0).antibody);
}

TEST(Disease, InvertedReceptorSlows) {
	genomeFile g;
	organ(g);
	receptor(g, 0, 172, true); // Adrenaline, inverted
	reaction(g, 0, 253, 245, 0); // antigen as the second reactant
	Disease::Defence d = Disease::defenceAgainst(g, 5);
	EXPECT_TRUE(d.antibody);
	EXPECT_TRUE(d.alsoMakes.empty());
	EXPECT_EQ(d.slows, std::vector<int>({172}));
}

TEST(Disease, DormantGenesLeftOut) {
	genomeFile g;
	organ(g);
	bioReactionGene* r = reaction(g, 253, 0, 245, 235);
	r->header.flags.notexpressed = true;
	EXPECT_FALSE(Disease::defenceAgainst(g, 5).antibody);
}

TEST(Disease, SymptomsFollowTheToxin) {
	Disease::Strain s;
	s.toxin = 232;
	EXPECT_EQ(Disease::symptomOf(s), "sneezing");
	s.toxin = 233;
	EXPECT_EQ(Disease::symptomOf(s), "coughing");
	s.toxin = 234;
	EXPECT_EQ(Disease::symptomOf(s), "sleepiness");
	s.toxin = 235;
	EXPECT_EQ(Disease::symptomOf(s), "fever");
}
