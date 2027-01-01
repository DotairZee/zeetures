// Rites (HomeostatMind, "Rites"): a creature that felt better after the sky
// changed takes what it was doing just then for the cause, and does it again
// when it would feel better for the same; those who see it try it. Which
// change is good is its own body's to say: one dreads storms, another dries
// out and longs for rain. Nothing is believed without the gene, and nothing
// out of sight of the sky.

#include "openc2e/creatures/CreatureMind.h"

#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

const int TOY = 13, PUSH = 1, RAIN = 0, STORM = 1, FEAR = 9;

struct Stormy {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{PUSH, true}, {0, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	std::string self;
	float sense = 1;
	bool sky = true;
	bool thunder = true; // a storm, or only rain
	enum Body { DREADS, DRIES, MINDS_NOT } body = DREADS; // what a storm does to it
	unsigned char pain = 0; // of its own, whatever the sky does
	bool toy = true;
	std::string beside; // another creature in sight
	unsigned int tick = 0;
	int did = 0; // times it set about the toy

	explicit Stormy(const std::string& who) : self(who) { mind->born(at(0)); }
	MindPerception at(float storm) {
		MindPerception p;
		p.creatureId = 1;
		p.self = self;
		p.tick = tick;
		p.stage = child;
		p.signSense = sense;
		p.sky = {storm, thunder ? storm : 0, 0, 0};
		p.breathesWater = body == DRIES;
		p.dryness = body == DRIES && storm < 0.5f ? 0.6f : 0.0f;
		p.skySeen = sky;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.drives[10] = 120; // (Boredom)
		p.drives[0] = pain;
		p.drives[FEAR] = body == DREADS && storm > 0.5f ? 120 : 0;
		if (toy) {
			SeenAgent s;
			s.category = TOY;
			s.x = s.distance = 20;
			p.visible.push_back(s);
		}
		if (!beside.empty()) {
			SeenAgent s;
			s.category = 37;
			s.genus = 0;
			s.who = beside;
			s.x = s.distance = 30;
			s.stage = 4;
			s.kin = true;
			s.activatable = false;
			p.visible.push_back(s);
		}
		return p;
	}
	void live(int ticks, float storm) {
		for (int i = 0; i < ticks; i++) {
			tick++;
			MindPerception p = at(storm);
			p.actionFinished = tick % 5 == 0;
			const MindOutput o = mind->tick(p);
			did += o.decision == PUSH && o.attentionCategory == TOY;
		}
	}
	float belief(int sky, bool comes) const {
		for (auto& b : mind->beliefs())
			if (b.category == TOY && b.decision == PUSH && b.sky == sky && b.comes == comes)
				return b.strength;
		return 0;
	}
	float belief() const { return belief(STORM, false); } // (ends a storm)
};

} // namespace

TEST(mindRites, whatItDidAsTheStormEndedIsWhatEndedIt) {
	Stormy c("RIT1");
	c.live(600, 0);
	EXPECT_EQ(c.belief(), 0); // (no storm, no sign)
	c.live(300, 1);
	ASSERT_GT(c.did, 0);
	EXPECT_EQ(c.belief(), 0); // (it has not ended yet)
	c.live(200, 0);
	EXPECT_GT(c.belief(), 0.1f);
}

TEST(mindRites, aStormThatGoesOnWearsItAway) {
	Stormy c("RIT2");
	c.live(300, 1);
	c.live(200, 0);
	const float before = c.belief();
	ASSERT_GT(before, 0.1f);
	c.live(1500, 1);
	EXPECT_LT(c.belief(), before);
}

TEST(mindRites, notWithoutTheGeneNorOutOfSightOfTheSky) {
	Stormy none("RIT3"), under("RIT4");
	none.sense = 0;
	under.sky = false;
	for (Stormy* c : {&none, &under}) {
		c->live(300, 1);
		c->live(200, 0);
		EXPECT_TRUE(c->mind->beliefs().empty());
	}
}

TEST(mindRites, seenInAnotherItIsTriedButNotBelieved) {
	Stormy parent("RIT5"), young("RIT6");
	young.toy = false; // (nothing for it to do itself)
	young.beside = "RIT5";
	young.live(300, 1); // (it has been through one)
	young.live(200, 0);
	parent.live(300, 1);
	parent.live(200, 0);
	ASSERT_GT(parent.belief(), 0.1f);
	young.live(200, 1);
	parent.live(200, 1);
	for (int i = 0; i < 600; i++) {
		parent.live(1, 1);
		young.live(1, 1);
	}
	EXPECT_GT(young.belief(), 0.02f);
	EXPECT_LE(young.belief(), 0.301f);
}

TEST(mindRites, savedAndBack) {
	Stormy c("RIT7");
	c.live(300, 1);
	c.live(200, 0);
	ASSERT_GT(c.belief(), 0);
	Stormy back("RIT7");
	back.mind->loadState(c.mind->saveState());
	EXPECT_NEAR(back.belief(), c.belief(), 0.001f);
	back.mind->loadState("rite 2 99 1 0.9 1 1 0\nrite 99 13 1 0.9 1 1 0\nrite 2 13 1 nonsense\nsky 77 1 0 0 0 0 0\n");
	for (auto& b : back.mind->beliefs())
		EXPECT_EQ(b.category, TOY);
}

TEST(mindRites, theDryOneThanksWhatItDidForTheRain) {
	Stormy frog("RIT8");
	frog.body = Stormy::DRIES;
	frog.thunder = false;
	frog.live(600, 0);
	frog.live(300, 1);
	EXPECT_GT(frog.belief(RAIN, true), 0.1f); // (brings rain)
	EXPECT_EQ(frog.belief(RAIN, false), 0);
	frog.live(300, 0);
	EXPECT_EQ(frog.belief(RAIN, false), 0); // (and is not glad of its end)
	EXPECT_EQ(frog.belief(STORM, false), 0);
}

TEST(mindRites, theOneItDoesNothingForBelievesNothing) {
	Stormy c("RIT9");
	c.body = Stormy::MINDS_NOT;
	c.live(600, 0);
	c.live(300, 1);
	c.live(300, 0);
	EXPECT_TRUE(c.mind->beliefs().empty());
}

TEST(mindRites, aStormAndItsRainAreOneThing) {
	Stormy c("RI10");
	c.live(300, 1);
	c.live(200, 0);
	EXPECT_GT(c.belief(STORM, false), 0.1f);
	EXPECT_EQ(c.belief(RAIN, false), 0);
}

// A hurt that happened to pass as it rained is not the rain's doing: the next
// rain, which does nothing for it, adds nothing.
TEST(mindRites, aPainThatHappenedToPassIsNotTheSkys) {
	Stormy c("RI11");
	c.body = Stormy::MINDS_NOT;
	c.pain = 150;
	c.live(600, 0);
	c.pain = 0;
	c.live(300, 1);
	const float once = c.belief(RAIN, true) + c.belief(STORM, true);
	EXPECT_GT(once, 0);
	c.live(600, 0);
	c.live(300, 1);
	EXPECT_LE(c.belief(RAIN, true) + c.belief(STORM, true), once);
}
