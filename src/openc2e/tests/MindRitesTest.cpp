// Superstitions (HomeostatMind, "Superstitions"): a creature that felt better
// after something changed (the sky, or what is about it) takes what it was
// doing just then for the cause, and does it again
// when it would feel better for the same; those who see it try it. Which
// change is good is its own body's to say: one dreads storms, another dries
// out and longs for rain. Nothing is believed without the gene, and nothing
// out of sight of the sky.

#include "openc2e/creatures/CreatureMind.h"

#include <algorithm>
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
			if (b.category == TOY && b.decision == PUSH && b.happening == sky && b.comes == comes)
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
		for (auto& b : c->mind->beliefs())
			EXPECT_GE(b.happening, 4); // (that its fright passed it knows anywhere)
	}
	EXPECT_TRUE(none.mind->beliefs().empty());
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

// ---- B. F. Skinner's pigeons ----
// Food by a clock, whatever it does. (Nothing it does brings it.)
namespace {
const int FOOD = 6, HUNGER = 2, FRUIT = 7;
struct Boxed : Stormy {
	float x = 1000;
	bool walks = false; // it comes upon the food as it goes about
	bool rule = true; // the food does it good
	explicit Boxed(const std::string& who) : Stormy(who) {
		body = MINDS_NOT;
		sky = false;
	}
	void clock(int rounds, bool feed = true) {
		for (int r = 0; r < rounds; r++)
			for (int i = 0; i < 400; i++) {
				tick++;
				const bool there = feed && i >= 200 && i < 260;
				if (walks && i == 199)
					x += 600;
				MindPerception p = at(0);
				p.x = x;
				for (auto& s : p.visible)
					s.x = x + 20;
				p.drives[HUNGER] = feed && rule && i >= 215 && i < 380 ? 20 : 130;
				if (there) {
					SeenAgent s;
					s.category = FRUIT;
					s.edible = 0.8f;
					s.activatable = false;
					s.distance = 40, s.x = x + 40;
					p.visible.push_back(s);
				}
				p.actionFinished = tick % 5 == 0;
				const MindOutput o = mind->tick(p);
				did += o.decision == PUSH && o.attentionCategory == TOY;
			}
	}
	float any(int happening) const {
		float most = 0;
		for (auto& b : mind->beliefs())
			if (b.happening == happening)
				most = std::max(most, b.strength);
		return most;
	}
};
} // namespace

TEST(mindRites, fedByAClockItThinksWhatItDidBringsTheFood) {
	Boxed pigeon("SKI1");
	pigeon.clock(4);
	ASSERT_GT(pigeon.did, 0);
	EXPECT_GT(pigeon.belief(FOOD, true), 0.1f);
	EXPECT_EQ(pigeon.belief(FOOD, false), 0); // (and never that it takes it away)
}

TEST(mindRites, unfedItGivesItUp) {
	Boxed pigeon("SKI2");
	pigeon.clock(4);
	const float before = pigeon.belief(FOOD, true);
	ASSERT_GT(before, 0.1f);
	pigeon.clock(10, false);
	EXPECT_LT(pigeon.belief(FOOD, true), before);
}

TEST(mindRites, whatItWalkedUpToDidNotTurnUp) {
	Boxed pigeon("SKI3");
	pigeon.walks = true;
	pigeon.clock(4);
	EXPECT_EQ(pigeon.any(FOOD), 0);
}

TEST(mindRites, whatDoesItNoGoodIsNoSign) {
	Boxed pigeon("SKI4");
	pigeon.rule = false;
	pigeon.clock(4);
	EXPECT_EQ(pigeon.any(FOOD), 0);
}

TEST(mindRites, savedAndBackWithWhatItDoesByItself) {
	Boxed c("SKI5");
	c.mind->loadState("rite 13 -1 24 0.6 1 1 0\nrite 13 -1 12 0.6 1 1 0\nsky 3 2 0 0 0 -0.3 0\n"); // (food comes: says something; eating is no such act; a sky of an older save)
	const auto b = c.mind->beliefs();
	ASSERT_EQ(b.size(), 1u);
	EXPECT_EQ(b[0].happening, FOOD);
	EXPECT_EQ(b[0].category, -1);
	EXPECT_EQ(b[0].decision, 24);
	Boxed back("SKI5");
	back.mind->loadState(c.mind->saveState());
	EXPECT_EQ(back.mind->beliefs().size(), 1u);
}

// (B. F. Skinner's other way round: to it, the player is what comes by a clock)
TEST(mindRites, whatItSaidAsTheHandCameIsWhatBroughtIt) {
	const int HAND = 5, LONELINESS = 7, SAY = 24, FIDGET = 16;
	std::vector<MindAction> alone = {{SAY, false}, {FIDGET, false}, {0, false}};
	Stormy c("SKI6");
	c.sky = false, c.toy = false, c.body = Stormy::MINDS_NOT;
	for (int i = 0; i < 1600; i++) {
		c.tick++;
		const bool here = i % 400 >= 250 && i % 400 < 320;
		MindPerception p = c.at(0);
		p.actions = &alone;
		p.handHere = here;
		p.drives[LONELINESS] = here || i % 400 >= 320 ? 20 : 140;
		p.actionFinished = c.tick % 5 == 0;
		c.mind->tick(p);
	}
	float most = 0;
	for (auto& b : c.mind->beliefs())
		if (b.happening == HAND && b.comes) {
			EXPECT_EQ(b.category, -1);
			EXPECT_TRUE(b.decision == SAY || b.decision == FIDGET) << b.decision;
			most = std::max(most, b.strength);
		}
	EXPECT_GT(most, 0.1f);
}
