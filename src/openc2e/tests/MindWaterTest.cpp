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
	bool dozing = false, asleep = false, breathesWater = false;
	float x = 0;
	std::vector<SeenSwim> seenSwims;
	std::vector<WaterRoomNear> waterRooms;
	int room = -1;
	float y = 0;
	unsigned char hungry = 200, bored = 0;

	MindPerception perceive() {
		MindPerception p;
		p.creatureId = 1;
		p.self = "TEST";
		p.tick = tick;
		p.stage = stage;
		p.genus = 1;
		p.drives[2] = hungry;
		p.drives[10] = bored;
		p.waterRooms = waterRooms;
		p.room = room;
		p.y = y;
		p.drives[5] = tired; // (Tired)
		p.chemicals = chems.data();
		p.actions = &actions;
		p.swimSkill = skill;
		p.diveSkill = dive;
		p.swimming = swimming;
		p.inWater = swimming;
		p.asleep = asleep;
		p.dozing = dozing;
		p.actionFinished = !asleep; // (its sleep script runs on)
		p.breathesWater = breathesWater;
		p.breath = breath;
		p.x = x;
		p.seenSwims = seenSwims;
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
		MindOutput out = mind->tick(perceive());
		seenSwims.clear();
		return out;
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

// one that breathes water swims to water rooms it has never been in (deep
// ones too), and says so to the engine until it is there
TEST(MindWater, WaterBreathersExploreWaterRooms) {
	Pond p;
	p.breathesWater = p.swimming = true;
	p.skill = p.dive = 1;
	p.hungry = 0;
	p.bored = 200;
	p.room = 1;
	p.waterRooms = {{2, 60, 700, 700}};
	int dives = 0;
	for (int i = 0; i < 400 && !dives; i++) {
		MindOutput out = p.step();
		if (out.dive) {
			dives++;
			EXPECT_EQ(out.diveX, 60);
			EXPECT_EQ(out.diveY, 700);
			EXPECT_FALSE(out.surface);
		}
	}
	ASSERT_GT(dives, 0);
	EXPECT_TRUE(p.step().dive); // (still on its way)
	p.x = 60, p.y = 690, p.room = 2;
	p.waterRooms.clear();
	p.step();
	EXPECT_FALSE(p.step().dive); // (there)
}

// ... but not a hungry one with no food in sight: food grows on land, so it
// comes up, from where it climbs out or a boat takes it
TEST(MindWater, HungryWaterBreathersComeUpForFood) {
	Pond p;
	p.breathesWater = p.swimming = true;
	p.skill = p.dive = 1;
	p.hungry = 200;
	p.bored = 200;
	p.room = 1;
	p.waterRooms = {{2, 60, 700, 700}};
	for (int i = 0; i < 400; i++) {
		MindOutput out = p.step();
		EXPECT_FALSE(out.dive);
		EXPECT_TRUE(out.surface);
	}
}

// and nothing of the kind for one that must breathe air
TEST(MindWater, OthersAreNotSentUnder) {
	Pond p;
	p.swimming = true;
	p.skill = p.dive = 1;
	p.hungry = 0;
	p.bored = 200;
	p.room = 1;
	for (int i = 0; i < 400; i++) {
		MindOutput out = p.step();
		EXPECT_FALSE(out.dive);
		EXPECT_FALSE(out.surface);
	}
}

} // namespace

// A swim from dry land to land far enough along is a way across, learned
// by swimming it and by watching another swim it (owner, 2026-12-15), and
// saved; a short dip is not one.
TEST(MindWater, CrossingsAreLearnedAndSaved) {
	Pond pond;
	for (int t = 0; t < 3; t++)
		pond.step();
	pond.swimming = true;
	for (int t = 0; t < 30; t++) {
		pond.x += 15;
		pond.step();
	}
	pond.swimming = false;
	pond.step(); // out at x 450
	pond.x = 1000;
	pond.seenSwims.push_back({1000, 0, 1600, 0});
	pond.step();
	pond.seenSwims.push_back({1600, 0, 1650, 0}); // (too short to count)
	pond.step();
	EXPECT_EQ(pond.view().crossings, 2);
	const std::string saved = pond.mind->saveState();
	EXPECT_NE(saved.find("swimlink 0 0 450 0 1 0"), std::string::npos) << saved.substr(0, 400);
	EXPECT_NE(saved.find("swimlink 1000 0 1600 0 0 0"), std::string::npos);
	Pond other;
	other.step();
	other.mind->loadState(saved);
	EXPECT_EQ(other.view().crossings, 2);
}

// Being carried in is no way across of its own.
TEST(MindWater, NoCrossingFromBeingDroppedIn) {
	Pond pond;
	pond.step();
	pond.x = 0;
	pond.swimming = true;
	pond.tick += 50; // (long off its feet: lifted and dropped in)
	for (int t = 0; t < 30; t++) {
		pond.x += 15;
		pond.step();
	}
	pond.swimming = false;
	pond.step();
	EXPECT_EQ(pond.view().crossings, 0);
}

// Food remembered past a crossing it knows: a good swimmer sets off across
// (and means to go in), a novice does not (owner, 2026-12-15: routes
// across water).
TEST(MindWater, SwimmersCrossForFoodTheyRemember) {
	for (int k = 0; k < 3; k++) { // a good swimmer; a novice; a good swimmer that knows no crossing
		Pond pond;
		pond.skill = k == 1 ? 0.1f : 0.9f;
		pond.step();
		pond.mind->loadState(std::string(k == 2 ? "" : "swimlink 0 0 600 0 3 0\n") + "food 650 0 0 1 3 -1\n");
		int intoWater = 0;
		for (int t = 0; t < 80; t++)
			intoWater += pond.step().intoWater ? 1 : 0;
		if (k == 0)
			EXPECT_GT(intoWater, 0) << "a good swimmer goes in to cross for the food";
		else
			EXPECT_EQ(intoWater, 0) << (k == 1 ? "a novice stays out" : "no crossing known: it stays out");
	}
}

// One asleep in the water is woken at once, before it drowns; one that
// breathes water sleeps on (Caitlin, 2026-12-21: MerNorns and frog norns
// woke within a second of dropping off there)
TEST(MindWater, OnlyWaterBreathersSleepInWater) {
	for (bool breathes : {false, true}) {
		Pond p;
		p.swimming = true;
		p.breathesWater = breathes;
		p.step();
		p.dozing = true; // (drops off)
		p.step();
		p.asleep = true;
		int woken = 0;
		for (int t = 0; t < 10; t++)
			woken += p.step().sleep == 0;
		EXPECT_EQ(woken > 0, !breathes);
	}
}
