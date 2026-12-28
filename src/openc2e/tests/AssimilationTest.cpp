// Assimilation (creatures/Assimilation.h, phase 7 of the Cryolab): the
// "carry-germ" rule word, the recipe, the genes rewritten at the end of the
// turning and put back by a cure, the turned one's serving rules, and the
// saved lines.

#include "openc2e/Additions.h"
#include "openc2e/creatures/Assimilation.h"
#include "openc2e/creatures/BreedSlots.h"
#include "openc2e/creatures/Pheromones.h"
#include "openc2e/creatures/Recipes.h"
#include "openc2e/creatures/RuleText.h"

#include "fileformats/genomeFile.h"

#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string builtin(const char* name) {
	auto d = EmbeddedAddition(name);
	return std::string(reinterpret_cast<const char*>(d.data()), d.size());
}

std::string errorsOf(const RuleText::Parsed& p) {
	std::string out;
	for (auto& e : p.errors)
		out += "line " + std::to_string(e.line) + ": " + e.why + " (" + e.text + ")\n";
	return out;
}

RuleText::Options owner() {
	RuleText::Options o;
	o.ownerWords = true;
	return o;
}

// a norn of breed slot `slot` (C2's Hebe is 0 0 at every part), with an
// extra head gene for a later life stage, as some breeds have
genomeFile breedGenome(int species, int slot) {
	genomeFile g;
	for (int part : {0, 1, 2, 3, 4, 0}) {
		auto a = std::make_unique<creatureAppearanceGene>(2);
		a->part = (uint8_t)part;
		setGeneBreed(a->species, a->variant, species, slot);
		g.genes.push_back(std::move(a));
	}
	g.genes.push_back(std::make_unique<organGene>(2, false)); // (other genes are left alone)
	return g;
}

void readAll(const std::string& text) {
	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(Assimilation::readLine(key, l)) << line;
	}
}

std::string saved() {
	std::ostringstream out;
	Assimilation::save(out);
	return out.str();
}

} // namespace

TEST(Assimilation, TheRuleWord) {
	RuleText::Parsed p = RuleText::parse("self carry-germ g-AB12\n"
										 "self carry-germ g pace minutes spread touch passes self antibodies on mind free\n"
										 "self carry-germ g pace 600 parts head,tail spread sneeze,touch when awake\n"
										 "self carry-germ g pace season\n",
		owner());
	EXPECT_EQ(errorsOf(p), "");
	ASSERT_EQ(p.rules.size(), 4u);
	const auto& d = p.rules[0];
	EXPECT_EQ(d.kind, RuleText::Rule::Germ);
	EXPECT_EQ(d.germ, "g-AB12");
	// the defaults: a part a game day, by touch and sneezes, tail to head,
	// antibodies no use, passed on by all it turns, their minds serving
	EXPECT_EQ(d.germPace, 18000u);
	EXPECT_TRUE(d.germTouch);
	EXPECT_TRUE(d.germSneeze);
	EXPECT_EQ(d.germParts, (std::vector<int>{4, 3, 2, 1, 0}));
	EXPECT_FALSE(d.germAntibodies);
	EXPECT_TRUE(d.germPassesAll);
	EXPECT_TRUE(d.germMind);
	EXPECT_TRUE(d.scent.empty()); // (no scent channel made for it)
	const auto& o = p.rules[1];
	EXPECT_EQ(o.germPace, 3000u);
	EXPECT_TRUE(o.germTouch);
	EXPECT_FALSE(o.germSneeze);
	EXPECT_FALSE(o.germPassesAll);
	EXPECT_TRUE(o.germAntibodies);
	EXPECT_FALSE(o.germMind);
	EXPECT_EQ(p.rules[2].germPace, 600u);
	EXPECT_EQ(p.rules[2].germParts, (std::vector<int>{0, 4}));
	EXPECT_EQ(p.rules[2].when.size(), 1u);
	EXPECT_EQ(p.rules[3].germPace, 72000u);
}

TEST(Assimilation, RuleMistakes) {
	RuleText::Parsed p = RuleText::parse("self carry-germ\n" // no name
										 "self carry-germ pace day\n" // a word is not a name
										 "self carry-germ g pace soon\n" // no such pace
										 "self carry-germ g pace 10\n" // too quick
										 "self carry-germ g spread smell\n" // no such way
										 "self carry-germ g parts tail,wings\n" // no such part
										 "self carry-germ g parts tail,tail\n" // twice
										 "self carry-germ g antibodies maybe\n"
										 "self carry-germ g mind\n" // no value
										 "object 2 3 4 carry-germ g\n", // objects carry none
		owner());
	EXPECT_EQ(p.errors.size(), 10u) << errorsOf(p);
	EXPECT_TRUE(p.rules.empty());
}

TEST(Assimilation, TheRecipe) {
	std::vector<std::string> errors;
	auto all = Recipes::parse(builtin("recipes.txt"), &errors);
	EXPECT_TRUE(errors.empty());
	const Recipes::Recipe* r = nullptr;
	for (auto& x : all)
		if (x.key == "assimilation")
			r = &x;
	ASSERT_NE(r, nullptr);
	EXPECT_FALSE(r->later);
	// as given by default: its scent and its germ, named for it
	std::string text = RuleText::bind(Recipes::expand(*r, {}), "MAST", "grendel");
	RuleText::Parsed p = RuleText::parse(text, owner());
	EXPECT_EQ(errorsOf(p), "") << text;
	ASSERT_EQ(p.scents.size(), 1u);
	EXPECT_EQ(p.scents[0].name, "master-MAST");
	const RuleText::Rule* germ = nullptr;
	for (auto& x : p.rules)
		if (x.kind == RuleText::Rule::Germ)
			germ = &x;
	ASSERT_NE(germ, nullptr);
	EXPECT_EQ(germ->germ, "assimilation-MAST");
	EXPECT_EQ(germ->who.relation, RuleText::Who::SELF);
	EXPECT_EQ(germ->germPace, 18000u);
	EXPECT_FALSE(germ->germAntibodies);
	// options
	text = RuleText::bind(Recipes::expand(*r, {{"pace", "quick"}, {"antibodies", "yes"}, {"mind", "free"}, {"passes", "self"}, {"spread", "touch"}}), "MAST", "norn");
	p = RuleText::parse(text, owner());
	EXPECT_EQ(errorsOf(p), "") << text;
	EXPECT_TRUE(p.scents.empty()); // (minds their own: no master's scent)
	ASSERT_EQ(p.rules.size(), 1u);
	EXPECT_EQ(p.rules[0].germPace, 3000u);
	EXPECT_TRUE(p.rules[0].germAntibodies);
	EXPECT_FALSE(p.rules[0].germMind);
	EXPECT_FALSE(p.rules[0].germPassesAll);
	EXPECT_FALSE(p.rules[0].germSneeze);
}

// the turned one's own rules (Assimilation.cpp's setMind), beside its
// master's recipe, in either order: the master's scent shared, not doubled
TEST(Assimilation, ServingRulesShareTheMastersScent) {
	Pheromones::loadText("");
	const int before = Pheromones::channelCount();
	const std::string mind = "scent master-MAST fade 0.03\nself smell master-MAST serve emitter follow bring-food guard 0.8 when here>0.05\n";
	std::string errors;
	EXPECT_TRUE(Pheromones::addRuleSet("SLAV", "assimilated", mind, &errors)) << errors;
	auto all = Recipes::parse(builtin("recipes.txt"));
	for (auto& r : all)
		if (r.key == "assimilation")
			EXPECT_TRUE(Pheromones::addRuleSet("MAST", "recipe:assimilation", Recipes::expand(r, {}), &errors)) << errors;
	EXPECT_EQ(Pheromones::channelCount(), before + 1);
	EXPECT_TRUE(Pheromones::anyGerm());
	// the turned one set free: the master's scent stays while its recipe runs
	EXPECT_TRUE(Pheromones::removeRuleSet("SLAV", "assimilated"));
	EXPECT_EQ(Pheromones::channelName(before), "master-MAST");
	EXPECT_TRUE(Pheromones::removeRuleSet("MAST", "recipe:assimilation"));
	EXPECT_FALSE(Pheromones::anyGerm());
	Pheromones::loadText("");
}

TEST(Assimilation, GenesRewrittenAndPutBack) {
	genomeFile g = breedGenome(0, 3); // a norn of slot d
	auto own = Assimilation::appearanceOf(g);
	ASSERT_EQ(own.size(), 6u);
	// the master: a grendel of slot 30 ("ae", past the first 26), but with no
	// tail gene of its own
	Assimilation::Breed master;
	for (int p = 0; p < 4; p++) {
		master.have[p] = true;
		setGeneBreed(master.speciesByte[p], master.slotByte[p], 1, 30);
	}
	EXPECT_EQ(Assimilation::rewrite(g, master), 5); // (both head genes; not the tail)
	for (auto& a : Assimilation::appearanceOf(g)) {
		const bool tail = a.part == 4;
		EXPECT_EQ(geneBreedSpecies(a.speciesByte), tail ? 0 : 1) << a.part;
		EXPECT_EQ(geneBreedSlot(a.speciesByte, a.slotByte), tail ? 3 : 30) << a.part;
	}
	// cured: as it was
	EXPECT_TRUE(Assimilation::restore(g, own));
	auto back = Assimilation::appearanceOf(g);
	for (size_t i = 0; i < own.size(); i++) {
		EXPECT_EQ(back[i].part, own[i].part);
		EXPECT_EQ(back[i].speciesByte, own[i].speciesByte);
		EXPECT_EQ(back[i].slotByte, own[i].slotByte);
	}
	// a master of a four-letter slot
	const int far = breedSlotFromName("fern");
	for (int p = 0; p < 4; p++)
		setGeneBreed(master.speciesByte[p], master.slotByte[p], 1, far);
	Assimilation::rewrite(g, master);
	EXPECT_EQ(geneBreedSpecies(Assimilation::appearanceOf(g)[1].speciesByte), 1);
	EXPECT_EQ(geneBreedSlot(Assimilation::appearanceOf(g)[1].speciesByte, Assimilation::appearanceOf(g)[1].slotByte), far);
	EXPECT_TRUE(Assimilation::restore(g, Assimilation::appearanceOf(g)));
	EXPECT_EQ(geneBreedSlot(Assimilation::appearanceOf(g)[1].speciesByte, Assimilation::appearanceOf(g)[1].slotByte), far);
	EXPECT_TRUE(Assimilation::restore(g, own));
	// a genome that no longer matches is left alone
	genomeFile other = breedGenome(2, 5);
	other.genes.pop_back(); // (the organ)
	other.genes.pop_back(); // (the second head gene)
	EXPECT_FALSE(Assimilation::restore(other, own));
	EXPECT_EQ(geneBreedSpecies(Assimilation::appearanceOf(other)[0].speciesByte), 2);
}

TEST(Assimilation, SavedLinesReadBack) {
	Assimilation::reset();
	const std::string lines = "experiment-assim AAAA MAST assimilation-MAST 2 1250 turning 4,3,2,1,0 0:1:4,1:1:4,2:1:4,3:1:4,4:1:4\n"
							  "experiment-assim BBBB MAST assimilation-MAST 5 0 turned 4,3,2,1,0 0:1:4,1:1:4,2:1:4,3:1:4,4:1:4\n"
							  "experiment-assim-genes BBBB 0:0:3,1:0:3,2:0:3,3:0:3,4:0:3,0:0:3\n"
							  "experiment-assim CCCC MAST assimilation-MAST 1 300 stopped 4,3,2,1,0 0:1:4,1:1:4,2:1:4,3:1:4\n"
							  "experiment-assim-cured DDDD assimilation-MAST\n";
	readAll(lines);
	EXPECT_EQ(saved(), lines);
	Assimilation::Info i;
	ASSERT_TRUE(Assimilation::infoOf("AAAA", &i));
	EXPECT_EQ(i.master, "MAST");
	EXPECT_EQ(i.done, 2);
	EXPECT_FALSE(i.turned);
	ASSERT_TRUE(Assimilation::infoOf("BBBB", &i));
	EXPECT_TRUE(i.turned);
	ASSERT_TRUE(Assimilation::infoOf("CCCC", &i));
	EXPECT_TRUE(i.stopped);
	EXPECT_FALSE(Assimilation::infoOf("DDDD"));
	// (for the player: no world here, so "the norn")
	EXPECT_EQ(Assimilation::describe("AAAA"), "Being turned into the norn's breed: 2 of 5 parts (tail, arms), waiting (the germ is dormant)");
	EXPECT_EQ(Assimilation::describe("BBBB"), "Turned into the norn's breed, genes and all");
	// a rise from the dead takes its record, and its master's name, along
	Assimilation::risen("NEWM", "MAST");
	ASSERT_TRUE(Assimilation::infoOf("AAAA", &i));
	EXPECT_EQ(i.master, "NEWM");
	EXPECT_EQ(i.germ, "assimilation-NEWM");
	Assimilation::risen("AAA2", "AAAA");
	EXPECT_FALSE(Assimilation::infoOf("AAAA"));
	EXPECT_TRUE(Assimilation::infoOf("AAA2"));
	// broken lines are passed over
	Assimilation::reset();
	readAll("experiment-assim EEEE MAST g 1 0 turning - -\n"
			"experiment-assim-genes FFFF 0:0:0\n");
	EXPECT_EQ(saved(), "");
}
