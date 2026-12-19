// Family in the genome bridge (creatures/KinSenses.h): who is what to whom
// by the parents on record, what counts as close by, cell 19 for the young,
// and genome drives beyond C2's 17 read from a breed's instincts (the Kai
// Norns' broodiness: a drive-lobe cell a receptor feeds, with "approach a
// creature" while it is up).

#include "openc2e/creatures/KinSenses.h"

#include "fileformats/genomeFile.h"
#include "openc2e/creatures/CreatureMind.h"

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace KinSenses;

TEST(KinSenses, RelationByParents) {
	// a baby (BABY) of MUMM and DADD; a sister by her mother only (HALF);
	// an unrelated creature (NONE)
	EXPECT_EQ(relation("BABY", "MUMM", "DADD", "MUMM", "", ""), PARENT);
	EXPECT_EQ(relation("BABY", "MUMM", "DADD", "DADD", "", ""), PARENT);
	EXPECT_EQ(relation("MUMM", "", "", "BABY", "MUMM", "DADD"), CHILD);
	EXPECT_EQ(relation("DADD", "", "", "BABY", "MUMM", "DADD"), CHILD);
	EXPECT_EQ(relation("BABY", "MUMM", "DADD", "HALF", "MUMM", "OTHR"), SIBLING);
	EXPECT_EQ(relation("BABY", "MUMM", "DADD", "HALF", "OTHR", "MUMM"), SIBLING);
	EXPECT_EQ(relation("BABY", "MUMM", "DADD", "NONE", "OTHR", "ANOT"), -1);
	// no parents on record: nobody's sibling (two empty parents are no
	// parent in common), and nothing to itself
	EXPECT_EQ(relation("ONE1", "", "", "TWO2", "", ""), -1);
	EXPECT_EQ(relation("BABY", "MUMM", "DADD", "BABY", "MUMM", "DADD"), -1);
	EXPECT_EQ(relation("", "", "", "MUMM", "", ""), -1);
}

TEST(KinSenses, CloseByIsTheCrowdednessReach) {
	EXPECT_TRUE(closeBy(0, 0));
	EXPECT_TRUE(closeBy(-199, 119));
	EXPECT_FALSE(closeBy(200, 0));
	EXPECT_FALSE(closeBy(0, -120));
	EXPECT_FALSE(closeBy(450, 10));
}

TEST(KinSenses, OppositeSexCellForTheYoungOnly) {
	// babies and children perceive; adolescents and up keep the mate cell
	EXPECT_TRUE(youngForOppositeSex(0));
	EXPECT_TRUE(youngForOppositeSex(1));
	for (int stage = 2; stage <= 6; stage++)
		EXPECT_FALSE(youngForOppositeSex(stage)) << stage;
}

namespace {

std::unique_ptr<bioReceptorGene> receptor(int organ, int tissue, int locus, int chemical) {
	auto r = std::make_unique<bioReceptorGene>(2);
	r->organ = organ, r->tissue = tissue, r->locus = locus, r->chemical = chemical;
	return r;
}

creatureInstinctGene instinct(int l0, int n0, int l1, int n1, int action, int level) {
	creatureInstinctGene g(2);
	g.lobes[0] = l0, g.neurons[0] = n0;
	g.lobes[1] = l1, g.neurons[1] = n1;
	g.lobes[2] = 0, g.neurons[2] = 0;
	g.action = action, g.drive = 52, g.level = level;
	return g;
}

} // namespace

TEST(KinSenses, KinCloseByForTheYoungAndTheirParents) {
	// a baby or child: parents and siblings close by; anyone: its own young
	for (int rel : {SIBLING, PARENT, CHILD}) {
		EXPECT_TRUE(kinCloseBy(0, rel));
		EXPECT_TRUE(kinCloseBy(1, rel));
	}
	// adolescents and up: parents and siblings only as IT
	EXPECT_FALSE(kinCloseBy(2, PARENT));
	EXPECT_FALSE(kinCloseBy(4, SIBLING));
	EXPECT_TRUE(kinCloseBy(4, CHILD));
	EXPECT_TRUE(kinCloseBy(6, CHILD));
	EXPECT_FALSE(kinCloseBy(0, -1));
}

TEST(KinSenses, FedDriveCells) {
	genomeFile g;
	// the Kai Norns' broodiness receptor: chemical 199 into the drive lobe's
	// cell 17 (locus 36); a stock drive receptor (cell 2); one on another
	// lobe and one in the body, which do not count
	g.genes.push_back(receptor(0, 1, 36, 199));
	g.genes.push_back(receptor(0, 1, 21, 3));
	g.genes.push_back(receptor(0, 9, 36, 152));
	g.genes.push_back(receptor(1, 1, 36, 9));
	std::set<int> fed = fedDriveCells(g, 21);
	EXPECT_EQ(fed, (std::set<int>{2, 17}));
	// a lobe too small for cell 17 has none there
	EXPECT_EQ(fedDriveCells(g, 17), (std::set<int>{2}));
}

TEST(KinSenses, BroodinessInstinctIsABond) {
	const std::set<int> fed = {2, 17};
	DriveBond b;
	// Kai #349: drive cell 17 and attention to a norn (36), approach, 255
	ASSERT_TRUE(driveBond(instinct(1, 17, 7, 36, 4, 255), 21, 40, fed, b));
	EXPECT_EQ(b.cell, 17);
	EXPECT_FLOAT_EQ(b.strength, 1.0f);
	// through the source lobe too, a weaker one
	ASSERT_TRUE(driveBond(instinct(7, 37, 1, 17, 4, 102), 21, 40, fed, b));
	EXPECT_NEAR(b.strength, 0.4f, 0.001f);
}

TEST(KinSenses, OtherInstinctsAreNotBonds) {
	const std::set<int> fed = {2, 17};
	DriveBond b;
	// a stock drive (hunger, cell 2) is the mind's own
	EXPECT_FALSE(driveBond(instinct(1, 2, 7, 36, 4, 255), 21, 40, fed, b));
	// a cell no receptor feeds
	EXPECT_FALSE(driveBond(instinct(1, 18, 7, 36, 4, 255), 21, 40, fed, b));
	// not toward a creature (food, 6) or not approach (eat, 12)
	EXPECT_FALSE(driveBond(instinct(1, 17, 7, 6, 4, 255), 21, 40, fed, b));
	EXPECT_FALSE(driveBond(instinct(1, 17, 7, 36, 12, 255), 21, 40, fed, b));
	// a stock-sized drive lobe (18 cells): 239 % 18 is drive 5, as the
	// mind reads it (a genome naming cell 239)
	EXPECT_FALSE(driveBond(instinct(1, 239, 7, 36, 4, 255), 18, 40, {5}, b));
	// no drive condition at all
	EXPECT_FALSE(driveBond(instinct(7, 36, 0, 0, 4, 255), 21, 40, fed, b));
}

TEST(KinSenses, BondWeightFollowsTheDrive) {
	std::vector<DriveBond> bonds = {{17, 1.0f}};
	// below the drive lobe's usual threshold: nothing
	EXPECT_FLOAT_EQ(bondWeight(bonds, {0}), 0.0f);
	EXPECT_FLOAT_EQ(bondWeight(bonds, {23}), 0.0f);
	EXPECT_NEAR(bondWeight(bonds, {24}), 24.0f / 255.0f, 1e-6f);
	EXPECT_FLOAT_EQ(bondWeight(bonds, {255}), 1.0f);
	// the strongest of several, each at its strength
	bonds.push_back({18, 0.5f});
	EXPECT_FLOAT_EQ(bondWeight(bonds, {51, 255}), 0.5f);
	EXPECT_FLOAT_EQ(bondWeight({}, {}), 0.0f);
}

namespace {

// how much a mind wants to walk to its young 400 px away, kept near by a
// drive bond (need) or by an imprint of the same strength (no need)
float wantForYoung(float weight, float need) {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {12, true}, {10, false}, {11, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	float best = 0;
	for (unsigned int tick = 0; tick < 4; tick++) {
		MindPerception p;
		p.creatureId = 1;
		p.self = "MUMM";
		p.tick = tick;
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = 60; // (a little hungry)
		p.chemicals = chems.data();
		p.actions = &actions;
		p.companion.who = "BABY";
		p.companion.weight = weight;
		p.companion.need = need;
		p.companion.seen = true;
		p.companion.x = 400;
		if (tick == 0)
			mind->born(p);
		mind->tick(p);
		MindView v;
		mind->view(v);
		for (auto& o : v.options)
			if (o.place == "imprint:BABY")
				best = std::max(best, o.want);
	}
	return best;
}

} // namespace

TEST(KinSenses, ABroodyMotherWantsHerYoungAsAStrongNeed) {
	// weighed as one of its drives: far more than an imprint's floor of
	// 0.15 x its strength, and more the stronger the drive
	const float imprint = wantForYoung(0.8f, 0.0f), broody = wantForYoung(0.8f, 0.8f), mild = wantForYoung(0.3f, 0.3f);
	EXPECT_GT(broody, imprint * 2.0f);
	EXPECT_GT(broody, mild);
	EXPECT_GT(mild, 0.0f);
}
