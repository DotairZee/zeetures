// Choosing the water (swimming, phase 4; HomeostatMind): a creature goes
// into deep water on purpose only when it swims well enough and its swims
// have gone well; how it feels about deep water is learned from how its
// swims went; what lies past the water's edge is wanted only by a creature
// that will swim for it.

#include "openc2e/creatures/CreatureMind.h"

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Pond {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {12, true}, {10, false}, {11, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	unsigned int tick = 0;
	float skill = 0.1f, dive = 0.1f;
	lifestage stage = adult;
	bool swimming = false;
	float breath = 1.0f;
	unsigned char tired = 0;
	bool foodPastWater = false;

	MindPerception perceive() {
		MindPerception p;
		p.creatureId = 1;
		p.self = "TEST";
		p.tick = tick;
		p.stage = stage;
		p.genus = 1;
		p.drives[2] = 200; // hungry
		p.drives[5] = tired; // (Tired)
		p.chemicals = chems.data();
		p.actions = &actions;
		p.swimSkill = skill;
		p.diveSkill = dive;
		p.swimming = swimming;
		p.inWater = swimming;
		p.breath = breath;
		p.waterEast = !swimming;
		if (foodPastWater) {
			SeenAgent food;
			food.category = 6;
			food.distance = 200;
			food.x = 200;
			food.edible = 0.8f;
			food.reachable = false;
			food.wet = true;
			food.swimReach = true;
			p.visible.push_back(food);
		}
		return p;
	}
	MindOutput step() {
		if (tick == 0)
			mind->born(perceive());
		tick++;
		return mind->tick(perceive());
	}
	// a swim of `ticks` mind ticks whose breath falls to `low`
	void swim(unsigned int ticks, float low) {
		swimming = true;
		for (unsigned int t = 0; t < ticks; t++) {
			breath = 1.0f - (1.0f - low) * (float)t / std::max(1u, ticks - 1);
			step();
		}
		swimming = false;
		breath = 1.0f;
		step();
	}
	MindView view() {
		MindView v;
		mind->view(v);
		return v;
	}
	bool weighs(int category) {
		MindView v = view();
		return std::any_of(v.options.begin(), v.options.end(), [&](const MindView::Option& o) { return o.category == category; });
	}
};

bool willing(Pond& p) {
	p.step();
	return p.view().swimsByChoice;
}

TEST(MindWater, NovicesStayOutGoodSwimmersGoIn) {
	Pond novice;
	EXPECT_FALSE(willing(novice));
	Pond strong;
	strong.skill = 0.9f;
	EXPECT_TRUE(willing(strong));
	// not tired out, nor a baby
	Pond tired;
	tired.skill = 0.9f;
	tired.tired = 220;
	EXPECT_FALSE(willing(tired));
	Pond baby;
	baby.skill = 0.9f;
	baby.stage = ::baby;
	EXPECT_FALSE(willing(baby));
}

TEST(MindWater, GoesInOnlyForSomething) {
	Pond idle;
	idle.skill = 0.9f;
	bool in = false;
	for (int i = 0; i < 20; i++)
		in = in || idle.step().intoWater;
	EXPECT_FALSE(in); // (nothing in the water: it stays on the shore)
	Pond hungry;
	hungry.skill = 0.9f;
	hungry.foodPastWater = true;
	in = false;
	for (int i = 0; i < 20; i++)
		in = in || hungry.step().intoWater;
	EXPECT_TRUE(in);
}

TEST(MindWater, GoodSwimsEaseItBadOnesSetItAgainst) {
	Pond good;
	good.skill = 0.6f;
	good.step();
	const float before = good.view().waterFeel;
	for (int i = 0; i < 4; i++)
		good.swim(60, 0.9f);
	MindView g = good.view();
	EXPECT_GT(g.waterFeel, before + 0.3f);
	EXPECT_EQ(g.swims, 4);
	EXPECT_TRUE(willing(good));

	Pond bad;
	bad.skill = 0.6f;
	for (int i = 0; i < 2; i++)
		bad.swim(60, 0.05f);
	EXPECT_LT(bad.view().waterFeel, -0.4f);
	// the same swimmer, set against the water, stays out
	EXPECT_FALSE(willing(bad));
}

TEST(MindWater, FeelIsSaved) {
	Pond a;
	a.skill = 0.6f;
	a.swim(60, 0.05f);
	const std::string saved = a.mind->saveState();
	Pond b;
	b.step();
	b.mind->loadState(saved);
	EXPECT_FLOAT_EQ(b.view().waterFeel, a.view().waterFeel);
	EXPECT_EQ(b.view().swims, 1);
}

TEST(MindWater, FoodPastTheWaterIsWantedOnlyBySwimmers) {
	Pond novice;
	novice.foodPastWater = true;
	for (int i = 0; i < 3; i++)
		novice.step();
	EXPECT_FALSE(novice.weighs(6));
	Pond strong;
	strong.foodPastWater = true;
	strong.skill = 0.9f;
	for (int i = 0; i < 3; i++)
		strong.step();
	EXPECT_TRUE(strong.weighs(6));
}

} // namespace
