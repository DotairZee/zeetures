// The hive mind (creatures/Hive.h, phase 6 of the Cryolab): the "hive" rule
// word, the Hive mind recipe, and a mind learning another member's lesson.

#include "openc2e/Additions.h"
#include "openc2e/creatures/CreatureMind.h"
#include "openc2e/creatures/Recipes.h"
#include "openc2e/creatures/RuleText.h"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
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

} // namespace

TEST(Hive, TheRuleWord) {
	RuleText::Parsed p = RuleText::parse("self hive hive-AB12 world join any 0.8\n"
										 "self hive h\n"
										 "kin hive h near join none when awake\n"
										 "self hive h join kin\n",
		owner());
	EXPECT_EQ(errorsOf(p), "");
	ASSERT_EQ(p.rules.size(), 4u);
	EXPECT_EQ(p.rules[0].kind, RuleText::Rule::Hive);
	EXPECT_EQ(p.rules[0].hive, "hive-AB12");
	EXPECT_TRUE(p.rules[0].hiveWorld);
	EXPECT_EQ(p.rules[0].hiveJoin, RuleText::Rule::JOIN_ANY);
	EXPECT_FLOAT_EQ(p.rules[0].strength, 0.8f);
	// the defaults: as far as its scent carries, its own kind, a share of 1
	EXPECT_FALSE(p.rules[1].hiveWorld);
	EXPECT_EQ(p.rules[1].hiveJoin, RuleText::Rule::JOIN_KIN);
	EXPECT_FLOAT_EQ(p.rules[1].strength, 1.0f);
	EXPECT_TRUE(p.rules[1].scent.empty()); // (no scent channel made for it)
	EXPECT_EQ(p.rules[2].hiveJoin, RuleText::Rule::JOIN_NONE);
	EXPECT_EQ(p.rules[2].who.relation, RuleText::Who::KIN);
	EXPECT_EQ(p.rules[2].when.size(), 1u);
	EXPECT_EQ(p.rules[3].hiveJoin, RuleText::Rule::JOIN_KIN);
}

TEST(Hive, RuleMistakes) {
	RuleText::Parsed p = RuleText::parse("self hive\n" // no name
										 "self hive world\n" // a reach is not a name
										 "self hive h join maybe\n" // no such joining
										 "self hive h join\n" // join whom?
										 "self hive h loudly\n" // no such word
										 "object 2 3 4 hive h\n", // objects have no minds
		owner());
	EXPECT_EQ(p.errors.size(), 6u) << errorsOf(p);
	EXPECT_TRUE(p.rules.empty());
}

TEST(Hive, TheRecipe) {
	std::vector<std::string> errors;
	auto all = Recipes::parse(builtin("recipes.txt"), &errors);
	EXPECT_TRUE(errors.empty());
	const Recipes::Recipe* hive = nullptr;
	for (auto& r : all)
		if (r.key == "hive")
			hive = &r;
	ASSERT_NE(hive, nullptr);
	EXPECT_FALSE(hive->later);
	// {hive} is left for the Cryolab (Experiments: the hive's name)
	EXPECT_EQ(Recipes::expand(*hive, {}), "self hive {hive} near join kin\n");
	EXPECT_EQ(Recipes::expand(*hive, {{"reach", "world"}, {"joins", "everyone"}}), "self hive {hive} world join any\n");
	// its name kept with the options is no option of the player's
	Recipes::Chosen kept = Recipes::readChosen("hive=hive-K3BX,joins=kin,reach=world");
	EXPECT_EQ(Recipes::describe(*hive, kept), "the whole world, their own kind");
	EXPECT_EQ(Recipes::complete(*hive, kept).count("hive"), 0u);
	// with the name put in, the rules read clean
	RuleText::Parsed p = RuleText::parse("self hive hive-K3BX world join kin\n", owner());
	EXPECT_EQ(errorsOf(p), "");
}

// A mind told of another member's lesson (eating food eased its hunger)
// comes to expect the same without having tried it; not counted as a try,
// and nothing at no share.
namespace {
struct Member {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {12, true}, {13, true}, {10, false}, {11, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	MindPerception perceive(unsigned int tick) {
		MindPerception p;
		p.creatureId = 7;
		p.self = "HIVE";
		p.tick = tick;
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = 120;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = false;
		return p;
	}
	Member() {
		mind->born(perceive(0));
		for (unsigned int t = 1; t <= 4; t++)
			mind->tick(perceive(t));
	}
	float expects(int category) {
		float e = mind->expectedChange(category, 12, 2);
		return std::isnan(e) ? 0.0f : e;
	}
	int tries(int category) {
		MindView v;
		if (!mind->view(v))
			return -1;
		for (auto& l : v.lessons)
			if (l.category == category && l.decision == 12 && l.who.empty())
				return l.count;
		return 0;
	}
};
MindLesson ateAndWasFed(int category) {
	MindLesson l;
	l.category = category;
	l.decision = 12;
	l.felt[2] = true;
	l.change[2] = -0.4f;
	return l;
}
} // namespace

TEST(Hive, AMemberLearnsAnothersLesson) {
	Member m;
	const float before = m.expects(9);
	m.mind->hiveLearn(ateAndWasFed(9), 1.0f);
	const float once = m.expects(9);
	EXPECT_LT(once, before - 0.02f);
	EXPECT_GT(once, -0.4f); // (a share, not the whole of it)
	for (int i = 0; i < 20; i++)
		m.mind->hiveLearn(ateAndWasFed(9), 1.0f);
	EXPECT_NEAR(m.expects(9), -0.4f, 0.05f); // (and in time, what the hive found)
	EXPECT_EQ(m.tries(9), 0); // never tried by this one
	// fainter, from further off: less
	Member far;
	far.mind->hiveLearn(ateAndWasFed(9), 0.25f);
	EXPECT_LT(far.expects(9), before);
	EXPECT_GT(far.expects(9), once);
	// nothing at no share, nor of nothing
	Member none;
	none.mind->hiveLearn(ateAndWasFed(9), 0.0f);
	MindLesson nothing = ateAndWasFed(9);
	nothing.category = -1;
	none.mind->hiveLearn(nothing, 1.0f);
	EXPECT_FLOAT_EQ(none.expects(9), before);
}

// a member's own finished action on a thing is given out as a lesson
TEST(Hive, AFinishedActionIsALesson) {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{12, true}};
	auto mind = createCreatureMind("homeostat");
	auto perceive = [&](unsigned int tick, bool busy, unsigned char hunger) {
		MindPerception p;
		p.creatureId = 8;
		p.self = "HIVE2";
		p.tick = tick;
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = hunger;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = !busy;
		SeenAgent food;
		food.category = 6;
		food.distance = 20;
		food.x = 20;
		food.edible = 0.6f;
		p.visible.push_back(food);
		return p;
	};
	mind->born(perceive(0, true, 220));
	for (unsigned int t = 1; t <= 4; t++)
		mind->tick(perceive(t, true, 220));
	std::vector<MindLesson> got;
	for (unsigned int t = 5; t <= 12; t++) {
		MindPerception p = perceive(t, t < 8, t >= 8 ? 100 : 220);
		p.currentDecision = 12;
		p.currentAttention = 6;
		if (t == 7) { // the food's taste: hunger eased
			StimulusEvent s;
			s.feltChem = {35 + 2, 0, 0, 0};
			s.feltAmount = {120, 0, 0, 0};
			p.stimuli.push_back(s);
		}
		MindOutput out = mind->tick(p);
		got.insert(got.end(), out.lessons.begin(), out.lessons.end());
	}
	ASSERT_FALSE(got.empty());
	bool fed = false;
	for (auto& l : got)
		fed |= l.category == 6 && l.decision == 12 && l.felt[2] && l.change[2] < -0.1f;
	EXPECT_TRUE(fed);
}
