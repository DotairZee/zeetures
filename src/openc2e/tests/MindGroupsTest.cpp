// Groups (HomeostatMind, byGroup, addLeave; Relationships, whatIs): what
// another is to it decides how it crowds it, and its temperament whether it
// hits one it dislikes, leaves, or tries to make it up.

#include "openc2e/creatures/CreatureMind.h"
#include "openc2e/creatures/Relationships.h"
#include "openc2e/creatures/Temperament.h"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Beside {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{1, true}, {13, true}, {10, false}, {11, false}, {0, false}};
	float affinity = -0.6f, familiarity = 0.5f;
	std::array<float, 7> temperament{};
	bool groups = true;
	int hits = 0, left = 0, kisses = 0, offered = 0;

	void live(const std::string& self) {
		auto mind = createCreatureMind("homeostat");
		MindPerception p;
		p.creatureId = 1;
		p.self = self;
		p.stage = adult;
		p.genus = 0;
		p.companySense = 1;
		p.groups = groups;
		p.temperament = temperament;
		p.chemicals = chems.data();
		p.actions = &actions;
		SeenAgent s;
		s.category = 37;
		s.who = "OTHER";
		s.genus = 0;
		s.x = s.distance = 60;
		s.stage = 4;
		s.affinity = affinity, s.familiarity = familiarity;
		p.visible = {s};
		p.drives[11] = 60; // (Anger)
		mind->born(p);
		for (p.tick = 1; p.tick < 1500; p.tick++) {
			p.actionFinished = p.tick % 5 == 0;
			const MindOutput o = mind->tick(p);
			// (it walks; well away, it is brought back beside the other)
			p.x += o.decision == 10 ? -4.0f : o.decision == 11 ? 4.0f : 0.0f;
			if (std::fabs(60 - p.x) > 300)
				p.x = 0;
			p.visible[0].distance = std::fabs(60 - p.x);
			hits += o.decision == 13, kisses += o.decision == 1, left += o.decision == 10;
			MindView v;
			if (mind->view(v))
				for (auto& c : v.options)
					offered += c.who.rfind("leaving ", 0) == 0;
		}
	}
	// several lives, as each goes its own way
	Beside& lives() {
		for (int i = 0; i < 12; i++)
			live("GRP" + std::to_string(i));
		return *this;
	}
};

} // namespace

TEST(MindGroups, FriendStrangerAndEnemy) {
	using namespace Relationships;
	EXPECT_EQ(whatIs(0.3f, 0), FOND);
	EXPECT_EQ(whatIs(0.0f, 0.0f), NEUTRAL);
	EXPECT_EQ(whatIs(-0.3f, 0), FOE);
	EXPECT_EQ(whatIs(0.5f, 0.6f), FOE); // (feared, whatever else)
}

TEST(MindGroups, TheHotTemperedHitAndTheSteadyLeave) {
	Beside hot, cool;
	hot.temperament[TEMPER] = 1.8f, hot.temperament[REACTIVITY] = 1.5f;
	cool.temperament[TEMPER] = -1.5f, cool.temperament[STEADINESS] = 1.5f, cool.temperament[SOCIABILITY] = -1;
	hot.lives(), cool.lives();
	EXPECT_GT(hot.hits, cool.hits);
	EXPECT_GT(cool.left, hot.left);
}

TEST(MindGroups, TheSociableMakeFriends) {
	Beside warm, distant;
	warm.affinity = distant.affinity = 0, warm.familiarity = distant.familiarity = 0;
	warm.temperament[SOCIABILITY] = 1.8f, warm.temperament[CURIOSITY] = 1;
	distant.temperament[SOCIABILITY] = -1.8f, distant.temperament[CURIOSITY] = -1;
	warm.lives(), distant.lives();
	EXPECT_GT(warm.kisses, distant.kisses);
}

TEST(MindGroups, NobodyLeavesAFriendNorWithoutIt) {
	Beside friends, before;
	friends.affinity = 0.5f;
	before.groups = false;
	EXPECT_EQ(friends.lives().offered, 0);
	EXPECT_EQ(before.lives().offered, 0);
}
