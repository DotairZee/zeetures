// The hand's tickles and slaps as lessons (HomeostatMind: touchIsLate,
// learnLateTouch): one that comes just after an act is for that act, one
// long after is not, and the Mind Kit's count of them is saved.

#include "openc2e/creatures/CreatureMind.h"

#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr int FOOD = 6, EAT = 12, PAIN = 0;

struct Eater {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{EAT, true}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");

	// it eats until tick 8, and there is nothing to do or see after it
	MindPerception perceive(unsigned int tick) {
		MindPerception p;
		p.creatureId = 9;
		p.self = "EATS";
		p.tick = tick;
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = tick < 8 ? 220 : 100;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = tick >= 8;
		if (tick >= 5 && tick <= 8)
			p.currentDecision = EAT, p.currentAttention = FOOD;
		if (tick <= 8) {
			SeenAgent food;
			food.category = FOOD;
			food.distance = food.x = 20;
			food.edible = 0.6f;
			p.visible.push_back(food);
		}
		return p;
	}
	// a slap (or a tickle) from the hand, as the game gives it
	static void touch(MindPerception& p, bool slap) {
		(slap ? p.handSlap : p.handPat) = true;
		StimulusEvent s;
		s.numbered = true;
		s.id = slap ? 3 : 1;
		s.feltChem = {(slap ? 18 : 35) + PAIN, 0, 0, 0};
		s.feltAmount = {80, 0, 0, 0};
		p.stimuli.push_back(s);
	}
	void live(unsigned int touchedAt, bool slap, unsigned int until) {
		mind->born(perceive(0));
		for (unsigned int t = 1; t <= until; t++) {
			MindPerception p = perceive(t);
			if (t == touchedAt)
				touch(p, slap);
			mind->tick(p);
		}
	}
	MindView::Lesson lesson(CreatureMind& m) {
		MindView v;
		if (m.view(v))
			for (auto& l : v.lessons)
				if (l.category == FOOD && l.decision == EAT && l.who.empty())
					return l;
		return {};
	}
};

} // namespace

TEST(TouchLearning, ASlapJustAfterIsForWhatItDid) {
	Eater slapped, alone, tickled;
	slapped.live(10, true, 14);
	alone.live(0, true, 14);
	tickled.live(10, false, 14);
	const auto s = slapped.lesson(*slapped.mind), a = alone.lesson(*alone.mind), t = tickled.lesson(*tickled.mind);
	ASSERT_GE(a.count, 1);
	EXPECT_EQ(s.count, a.count);
	EXPECT_EQ(s.slaps, 1);
	EXPECT_EQ(s.pats, 0);
	EXPECT_GT(s.delta[PAIN], a.delta[PAIN] + 0.02f);
	EXPECT_EQ(t.pats, 1);
	EXPECT_EQ(t.slaps, 0);
	EXPECT_LT(t.delta[PAIN], a.delta[PAIN]);
	EXPECT_EQ(a.slaps + a.pats, 0);
}

TEST(TouchLearning, OneLongAfterIsNot) {
	Eater slapped;
	slapped.live(30, true, 34);
	const auto s = slapped.lesson(*slapped.mind);
	EXPECT_GE(s.count, 1);
	EXPECT_EQ(s.slaps, 0);
}

TEST(TouchLearning, TheCountIsSaved) {
	Eater slapped, loaded;
	slapped.live(10, true, 14);
	loaded.mind->born(loaded.perceive(0));
	loaded.mind->loadState(slapped.mind->saveState());
	const auto s = slapped.lesson(*slapped.mind), l = loaded.lesson(*loaded.mind);
	EXPECT_EQ(l.slaps, 1);
	EXPECT_EQ(l.count, s.count);
	EXPECT_NEAR(l.delta[PAIN], s.delta[PAIN], 0.001f);
}
