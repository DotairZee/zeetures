// The sense of sides (HomeostatMind, sideOf): what an act on another creature
// came to is remembered apart for when it was outnumbered, even, and backed,
// by creatures whose genes have the sense (Nature.h, COMPANY_SENSE).

#include "openc2e/creatures/CreatureMind.h"

#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Meeting {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{13, true}, {10, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	std::vector<SeenAgent> others;
	float sense = 1;

	void add(const std::string& who, int genus, float x, float affinity, int stage = 4) {
		SeenAgent s;
		s.category = 36 + genus;
		s.who = who;
		s.genus = genus;
		s.x = x;
		s.distance = x;
		s.stage = stage;
		s.affinity = affinity;
		others.push_back(s);
	}
	MindPerception seen(const std::string& self) {
		MindPerception p;
		p.creatureId = 1;
		p.self = self;
		p.stage = adult;
		p.genus = 1;
		p.companySense = sense;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.visible = others;
		p.drives[11] = 200; // (Anger)
		return p;
	}
	// some minutes of hitting whoever is there; then the lines it has of sides
	std::string lived() {
		MindPerception p = seen("TEST");
		mind->born(p);
		for (p.tick = 1; p.tick < 400; p.tick++)
			mind->tick(p);
		return sides(*mind);
	}
	static std::string sides(const CreatureMind& m) {
		std::string all = m.saveState(), found;
		for (size_t at = 0, end; at < all.size(); at = end + 1) {
			end = std::min(all.find('\n', at), all.size());
			if (all.compare(at, 7, "byside ") == 0)
				found += all.substr(at, end - at) + "\n";
		}
		return found;
	}
};

bool has(const std::string& lines, const std::string& start) {
	return ("\n" + lines).find("\n" + start) != std::string::npos;
}

} // namespace

TEST(MindSides, KeptApartByNumbers) {
	Meeting alone; // one against three
	alone.add("N1", 0, 50, 0), alone.add("N2", 0, 90, 0), alone.add("N3", 0, 120, 0);
	const std::string a = alone.lived();
	EXPECT_TRUE(has(a, "byside 36 13 0 ")) << a;
	EXPECT_FALSE(has(a, "byside 36 13 1 ") || has(a, "byside 36 13 2 ")) << a;

	Meeting even;
	even.add("N1", 0, 50, 0);
	const std::string e = even.lived();
	EXPECT_TRUE(has(e, "byside 36 13 1 ")) << e;
	EXPECT_FALSE(has(e, "byside 36 13 0 ") || has(e, "byside 36 13 2 ")) << e;

	Meeting backed; // two friends, one norn
	backed.add("N1", 0, 50, 0), backed.add("G2", 1, 30, 0.6f), backed.add("G3", 1, 70, 0.6f);
	EXPECT_TRUE(has(backed.lived(), "byside 36 13 2 "));
}

TEST(MindSides, BabiesAndFarOnesDoNotCount) {
	Meeting m;
	m.add("N1", 0, 50, 0), m.add("N2", 0, 90, 0, baby), m.add("N3", 0, 900, 0);
	const std::string s = m.lived();
	EXPECT_TRUE(has(s, "byside 36 13 1 ")) << s;
}

// one that only watches learns how hitting went for another, by the numbers
// the other had
TEST(MindSides, LearnedByWatching) {
	for (bool outnumbered : {true, false}) {
		Meeting fighter;
		fighter.add("N1", 0, 50, 0);
		if (outnumbered)
			fighter.add("N2", 0, 90, 0);
		MindPerception f = fighter.seen("FIGHTER");
		Meeting watcher;
		watcher.actions = {{10, false}};
		watcher.add("FIGHTER", 1, 60, 0), watcher.add("N1", 0, 110, 0);
		watcher.others[0].kin = true;
		MindPerception w = watcher.seen("WATCHER");
		w.stage = child;
		fighter.mind->born(f), watcher.mind->born(w);
		for (f.tick = w.tick = 1; f.tick < 400; f.tick++, w.tick++) {
			f.stimuli.clear();
			if (f.tick % 3 == 0) { // (it hurts: chemical 18 raises Pain)
				StimulusEvent hurt;
				hurt.feltChem[0] = 18, hurt.feltAmount[0] = 60;
				f.stimuli.push_back(hurt);
			}
			fighter.mind->tick(f), watcher.mind->tick(w);
		}
		const std::string s = Meeting::sides(*watcher.mind), start = outnumbered ? "byside 36 13 0 0 " : "byside 36 13 1 0 ";
		ASSERT_TRUE(has(s, start)) << s;
		EXPECT_FALSE(has(s, outnumbered ? "byside 36 13 1 " : "byside 36 13 0 ")) << s;
		EXPECT_GT(std::stof(s.substr(s.find(start) + start.size())), 0.05f) << s; // (Pain)
	}
}

TEST(MindSides, NoneWithoutTheGene) {
	Meeting m;
	m.sense = 0;
	m.add("N1", 0, 50, 0), m.add("N2", 0, 90, 0);
	EXPECT_EQ(m.lived(), "");
}

TEST(MindSides, Saved) {
	Meeting m;
	m.add("N1", 0, 50, 0), m.add("N2", 0, 90, 0);
	const std::string s = m.lived();
	ASSERT_NE(s, "");
	auto again = createCreatureMind("homeostat");
	again->loadState(m.mind->saveState());
	EXPECT_EQ(Meeting::sides(*again), s);
}
