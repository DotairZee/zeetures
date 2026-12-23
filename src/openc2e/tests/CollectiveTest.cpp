// The collective (creatures/Collective.h): whose genes make them one of it,
// the genes given to the assimilated and taken out again, and their saved
// form. Genomes made here, in the shape the Borg Norns' is.
#include "common/io/SpanReader.h"
#include "common/io/VectorWriter.h"
#include "creatures/Collective.h"
#include "creatures/RuleText.h"
#include "fileformats/genomeFile.h"

#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {
// (an empty Creatures 2 genome, as a file has one)
void half(genomeFile& g, int id, int probes) {
	const uint8_t file[] = {'d', 'n', 'a', '2', 'g', 'e', 'n', 'd'};
	SpanReader r(std::span<const uint8_t>(file, sizeof file));
	r >> g;
	auto h = std::make_unique<bioHalfLivesGene>(2);
	for (auto& x : h->halflives)
		x = 0;
	h->halflives[1] = 40;
	h->halflives[Collective::ID] = (uint8_t)id, h->halflives[Collective::NANOPROBES] = (uint8_t)probes;
	g.genes.push_back(std::move(h));
}
void organ(genomeFile& g, int clock) {
	auto o = std::make_unique<organGene>(2, false);
	o->clockrate = (uint8_t)clock;
	o->damagerate = 0, o->lifeforce = 200, o->biotickstart = 0, o->atpdamagecoefficient = 0;
	g.genes.push_back(std::move(o));
}
void reaction(genomeFile& g, int a, int b, int makes) {
	auto r = std::make_unique<bioReactionGene>(2);
	for (int k = 0; k < 4; k++)
		r->reactant[k] = 0, r->quantity[k] = 1;
	r->reactant[0] = (uint8_t)a, r->reactant[1] = (uint8_t)b, r->reactant[2] = (uint8_t)makes;
	r->rate = 10;
	g.genes.push_back(std::move(r));
}
void emitter(genomeFile& g, int chem, bool maleOnly = false) {
	auto e = std::make_unique<bioEmitterGene>(2);
	e->organ = 1, e->tissue = 0, e->locus = 0;
	e->chemical = (uint8_t)chem;
	e->threshold = 0, e->rate = 1, e->gain = 1;
	e->header.flags.maleonly = maleOnly;
	g.genes.push_back(std::move(e));
}
void pigment(genomeFile& g, int colour, int amount) {
	auto p = std::make_unique<creaturePigmentGene>(2);
	p->color = (uint8_t)colour, p->amount = (uint8_t)amount;
	g.genes.push_back(std::move(p));
}
void plain(genomeFile& g) {
	half(g, 0, 0);
	pigment(g, 0, 134);
	organ(g, 100);
	reaction(g, 70, 95, 98);
	emitter(g, 95);
}
void borg(genomeFile& g) {
	half(g, 8, 255);
	pigment(g, 0, 90);
	pigment(g, 1, 150);
	organ(g, 100);
	reaction(g, 70, 95, 98);
	organ(g, 222);
	emitter(g, Collective::ID);
	reaction(g, Collective::ID, 60, Collective::NANOPROBES);
}
const bioHalfLivesGene& halves(const genomeFile& g) {
	return dynamic_cast<const bioHalfLivesGene&>(*g.genes[0]);
}
std::vector<uint8_t> bytes(const genomeFile& g) {
	VectorWriter w;
	w << g;
	return w.vector();
}
} // namespace

TEST(Collective, whoseGenes) {
	genomeFile p, b;
	plain(p), borg(b);
	EXPECT_FALSE(Collective::genesOf(p, false));
	EXPECT_FALSE(Collective::someGenesOf(p));
	EXPECT_TRUE(Collective::genesOf(b, false));
	EXPECT_TRUE(Collective::genesOf(b, true));
	// without half-lives that let them last, they are gone at once
	genomeFile gone;
	half(gone, 0, 0), organ(gone, 1), emitter(gone, Collective::ID), reaction(gone, 81, 60, 83);
	EXPECT_FALSE(Collective::genesOf(gone, false));
	EXPECT_TRUE(Collective::someGenesOf(gone));
	// the ID alone (a mutation that some norns have) is not enough
	genomeFile mutated;
	half(mutated, 8, 255), organ(mutated, 1), emitter(mutated, Collective::ID);
	EXPECT_FALSE(Collective::genesOf(mutated, false));
	// a gene for males only
	genomeFile male;
	half(male, 8, 255), organ(male, 1), emitter(male, Collective::ID, true), reaction(male, 81, 60, 83);
	EXPECT_TRUE(Collective::genesOf(male, false));
	EXPECT_FALSE(Collective::genesOf(male, true));
}

TEST(Collective, graftAndBack) {
	genomeFile p, b;
	plain(p), borg(b);
	auto readable = [](genomeFile& g) { // (as a genome file)
		auto v = bytes(g);
		genomeFile again;
		SpanReader r(std::span<const uint8_t>(v.data(), v.size()));
		r >> again;
		return again.genes.size() == g.genes.size();
	};
	const auto before = bytes(p);
	const size_t n = p.genes.size();
	auto g = Collective::graft(p, b);
	ASSERT_TRUE(g.any());
	EXPECT_EQ(g.genes, 5); // the organ, its emitter and reaction, and two pigment genes
	EXPECT_EQ(p.genes.size(), n + 5);
	EXPECT_TRUE(Collective::genesOf(p, true));
	EXPECT_EQ(halves(p).halflives[Collective::ID], 8);
	EXPECT_EQ(halves(p).halflives[1], 40); // (the rest its own)
	auto* o = dynamic_cast<organGene*>(p.genes[n].get());
	ASSERT_TRUE(o);
	EXPECT_EQ(o->clockrate, 222); // (the collective's, not their first)
	EXPECT_TRUE(p.genes[1]->header.flags.notexpressed);
	EXPECT_TRUE(readable(p));
	// one given its genes can give them in turn, once each
	genomeFile q;
	plain(q);
	EXPECT_EQ(Collective::graft(q, p).genes, 5);

	auto saved = Collective::read(Collective::write(g));
	EXPECT_EQ(saved.genes, g.genes);
	EXPECT_EQ(saved.halfLives, g.halfLives);
	EXPECT_EQ(saved.pigments, g.pigments);
	auto gone = Collective::ungraft(p, saved);
	EXPECT_EQ(gone.size(), 5u);
	EXPECT_EQ(bytes(p), before);
	EXPECT_FALSE(Collective::genesOf(p, true));
	// nothing to take from a plain norn, and nothing changed
	genomeFile r;
	plain(r);
	EXPECT_FALSE(Collective::graft(p, r).any());
	EXPECT_EQ(bytes(p), before);
	EXPECT_FALSE(Collective::read(Collective::write(Collective::GeneGraft())).any());
}

TEST(Collective, chemicalsOfTheirOwnKept) {
	// (199 is the Kai Norns' Broodiness)
	genomeFile kai, b;
	plain(kai), borg(b);
	emitter(kai, 199);
	dynamic_cast<bioHalfLivesGene&>(*kai.genes[0]).halflives[199] = 77;
	auto g = Collective::graft(kai, b);
	EXPECT_TRUE(g.any());
	EXPECT_EQ(halves(kai).halflives[199], 77);
}

TEST(Collective, ruleWords) {
	RuleText::Options own;
	own.ownerWords = true;
	auto p = RuleText::parse("self shield 0.5\nself carry-germ g spread blow\nself carry-germ g spread touch,blow\nself shield\n", own);
	ASSERT_EQ(p.rules.size(), 3u);
	EXPECT_EQ(p.rules[0].kind, RuleText::Rule::Shield);
	EXPECT_FLOAT_EQ(p.rules[0].strength, 0.5f);
	EXPECT_TRUE(p.rules[1].germBlow);
	EXPECT_FALSE(p.rules[1].germTouch);
	EXPECT_TRUE(p.rules[2].germTouch && p.rules[2].germBlow);
	EXPECT_EQ(p.errors.size(), 1u);
}
