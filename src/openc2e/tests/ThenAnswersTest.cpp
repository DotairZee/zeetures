// Answering a creature with "then" (CreatureSpeech readHandLine,
// HomeostatMind's advice): "then" opens an answer and is never taken for a
// name being taught; an answer to a need the creature spoke of becomes an
// expectation that the action eases that need, which a plain command does
// not give.

#include "openc2e/creatures/CreatureMind.h"
#include "openc2e/creatures/CreatureSpeech.h"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <algorithm>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {
bool listed(const std::string& w) {
	static const std::set<std::string> words = {"eat", "hit", "food", "come", "toy"};
	return words.count(w) > 0;
}

TEST(ThenAnswers, ThenIsNotTaughtAsAName) {
	HandLine line = readHandLine(" then eat food ", listed, {});
	EXPECT_TRUE(line.answer);
	EXPECT_EQ(line.naming, "");
	EXPECT_EQ(line.tokens.size(), 3u);
	// "so" is filler too
	EXPECT_EQ(readHandLine(" so eat food ", listed, {}).naming, "");
	// a strange word with them is still a name being taught
	EXPECT_EQ(readHandLine(" then eat the zorp ", listed, {}).naming, "zorp");
}

TEST(ThenAnswers, OnlyAnOpeningThenAnswers) {
	EXPECT_TRUE(readHandLine(" alice then eat food ", listed, {"alice"}).answer); // after a name
	EXPECT_FALSE(readHandLine(" eat food then ", listed, {}).answer);
	EXPECT_FALSE(readHandLine(" eat food ", listed, {}).answer);
	EXPECT_FALSE(readHandLine(" so eat food ", listed, {}).answer);
}

// A hungry child with food in sight hears a line: what does it then expect
// eating (or hitting) food to do to its hunger, before and after?
struct Heard {
	float before, after;
};
Heard hear(int verb, int answeredNeed) {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {12, true}, {13, true}, {10, false}, {11, false}};
	auto mind = createCreatureMind("homeostat");
	auto perceive = [&](unsigned int tick) {
		MindPerception p;
		p.creatureId = 1;
		p.self = "TEST";
		p.tick = tick;
		p.stage = child;
		p.genus = 1;
		p.drives[2] = 220; // hungry
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = false; // (busy: nothing it does ends and is learned from here)
		SeenAgent food;
		food.category = 6;
		food.distance = 40;
		food.x = 40;
		food.edible = 0.6f;
		p.visible.push_back(food);
		return p;
	};
	mind->born(perceive(0));
	for (unsigned int t = 1; t <= 4; t++)
		mind->tick(perceive(t));
	Heard h;
	h.before = mind->expectedChange(6, verb, 2);
	MindPerception p = perceive(5);
	p.heardVerb = verb;
	p.heardNoun = 6;
	p.heardAge = 0;
	p.answeredNeed = answeredNeed;
	mind->tick(p);
	h.after = mind->expectedChange(6, verb, 2);
	if (std::isnan(h.before))
		h.before = 0.0f;
	if (std::isnan(h.after))
		h.after = 0.0f;
	return h;
}
} // namespace

TEST(ThenAnswers, AnAnswerIsAdviceAboutTheNeed) {
	// "hungry" ... "then eat food": it now expects eating food to ease hunger more
	Heard told = hear(12, 2);
	EXPECT_LT(told.after, told.before - 0.005f);
	EXPECT_GT(told.after, -0.3f); // (a provisional lesson, never past what advice promises)
	// "eat food" said plainly: a suggestion, but nothing learned
	Heard plain = hear(12, -1);
	EXPECT_FLOAT_EQ(plain.after, plain.before);
	// bad advice ("then hit food") is taken the same way, until tried
	Heard bad = hear(13, 2);
	EXPECT_LT(bad.after, bad.before - 0.005f);
}

TEST(ThenAnswers, BadAdviceFadesWhenTried) {
	// "hungry" ... "then hit food", where hitting food is all it can do: it
	// comes to expect hitting food to ease hunger, tries it, finds it does
	// nothing, and what the advice added is taken back at the first try
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{13, true}};
	auto mind = createCreatureMind("homeostat");
	auto perceive = [&](unsigned int tick, bool busy) {
		MindPerception p;
		p.creatureId = 2;
		p.self = "TEST2";
		p.tick = tick;
		p.stage = child;
		p.genus = 1;
		p.drives[2] = 220;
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
	mind->born(perceive(0, true));
	for (unsigned int t = 1; t <= 4; t++)
		mind->tick(perceive(t, true));
	MindPerception p = perceive(5, true);
	p.heardVerb = 13;
	p.heardNoun = 6;
	p.heardAge = 0;
	p.answeredNeed = 2;
	mind->tick(p);
	const float told = mind->expectedChange(6, 13, 2);
	ASSERT_LT(told, -0.01f);
	// it tries it (each tick a hit, finished, and nothing changes)
	for (unsigned int t = 6; t <= 12; t++) {
		MindPerception q = perceive(t, false);
		q.heardVerb = 13;
		q.heardNoun = 6;
		q.heardAge = (int)(t - 5);
		q.answeredNeed = 2;
		q.currentDecision = 13;
		q.currentAttention = 6;
		mind->tick(q);
	}
	const float after = mind->expectedChange(6, 13, 2);
	EXPECT_GT(after, told * 0.2f); // (taken back at the first try)
}

TEST(ThenAnswers, ItShowsItUnderstoodAndListeningIsPraised) {
	// a child with the instinct to eat when it hears "eat": "hungry" ...
	// "then eat food"; it eats, saying the plan to itself, its hunger falls,
	// it says "yum", and listening counts as a little praise (a "yes")
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{12, true}};
	auto mind = createCreatureMind("homeostat");
	auto perceive = [&](unsigned int tick, bool busy, unsigned char hunger) {
		MindPerception p;
		p.creatureId = 3;
		p.self = "TEST3";
		p.tick = tick;
		p.stage = child;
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
	MindPerception first = perceive(0, true, 220);
	InnateInstinct obey;
	obey.conditions = {{InnateCondition::HeardVerb, 12}};
	obey.decision = 12;
	obey.strength = 0.5f;
	obey.signature = "listen-test";
	first.newInstincts = {obey};
	mind->born(first);
	mind->tick(first);
	for (unsigned int t = 1; t <= 4; t++)
		mind->tick(perceive(t, true, 220));
	std::vector<std::string> said;
	for (unsigned int t = 5; t <= 10; t++) {
		// told at 5; done eating at 8 (hunger falls)
		MindPerception p = perceive(t, t != 6 && t != 8, t >= 8 ? 100 : 220);
		p.heardVerb = 12;
		p.heardNoun = 6;
		p.heardAge = (int)(t - 5);
		p.answeredNeed = 2;
		p.currentDecision = t >= 6 ? 12 : -1;
		p.currentAttention = t >= 6 ? 6 : -1;
		MindOutput out = mind->tick(p);
		if (!out.say.empty())
			said.push_back(out.say);
	}
	EXPECT_NE(std::find(said.begin(), said.end(), "self"), said.end());
	EXPECT_NE(std::find(said.begin(), said.end(), "yum"), said.end());
	// the obedience instinct's approval, as saved: a "yes" for listening
	std::istringstream state(mind->saveState());
	float approval = -9.0f;
	for (std::string line; std::getline(state, line);)
		if (line.rfind("nudge listen-test ", 0) == 0) {
			std::istringstream l(line.substr(18));
			int tries = 0;
			l >> tries >> approval;
		}
	EXPECT_GE(approval, 0.45f);
}

// Told to do something in the middle of something else, a creature weighs it
// at once (a playtester, 2026-12-30: "I haven't gotten any to follow my
// directions"), "food" is anything it can eat, and the Mind Kit's view says
// what came of it. `kind`: what lies there; `told`: the noun said.
MindView::Told toldTo(int kind, int told, bool instinct, float edible, int& did) {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {4, true}, {12, true}, {10, false}, {11, false}};
	auto mind = createCreatureMind("homeostat");
	auto perceive = [&](unsigned int tick) {
		MindPerception p;
		p.creatureId = 1;
		p.self = "TEST";
		p.tick = tick;
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = 60;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = false; // (in the middle of something all along)
		SeenAgent thing;
		thing.category = kind;
		thing.distance = 20;
		thing.x = 20;
		thing.edible = edible;
		p.visible.push_back(thing);
		return p;
	};
	MindPerception first = perceive(0);
	if (instinct) {
		InnateInstinct obey;
		obey.conditions = {{InnateCondition::HeardVerb, 12}};
		obey.decision = 12;
		obey.strength = 1.0f;
		obey.signature = "told-test";
		first.newInstincts = {obey};
	}
	mind->born(first);
	mind->tick(first);
	for (unsigned int t = 1; t <= 3; t++)
		mind->tick(perceive(t));
	MindView v;
	did = -1;
	for (unsigned int t = 4; t <= 6; t++) {
		MindPerception p = perceive(t);
		p.heardVerb = 12;
		p.heardNoun = told;
		p.heardAge = (int)(t - 4);
		mind->tick(p);
		mind->view(v);
		if (did < 0 && v.choseAt >= 4 && !v.options.empty())
			did = v.options[0].decision;
	}
	EXPECT_EQ(v.toldVerb, 12);
	EXPECT_EQ(v.toldNoun, told);
	return v.toldHow;
}

TEST(Told, AnOrderIsWeighedAtOnce) {
	int obeyed = 0;
	for (int i = 0; i < 20; i++) {
		int did;
		if (toldTo(6, 6, true, 0.6f, did) == MindView::TOLD_OBEYED && did == 12)
			obeyed++;
	}
	EXPECT_GE(obeyed, 14);
}

TEST(Told, FoodIsWhateverCanBeEaten) {
	int obeyed = 0, did;
	for (int i = 0; i < 20; i++)
		obeyed += toldTo(21, 6, true, 0.6f, did) == MindView::TOLD_OBEYED; // a fruit
	EXPECT_GE(obeyed, 14);
	EXPECT_EQ(toldTo(21, 6, true, 0.0f, did), MindView::TOLD_CANNOT); // nothing to eat there
	EXPECT_EQ(toldTo(21, 13, true, 0.6f, did), MindView::TOLD_CANNOT); // told of a toy, there is only fruit
}

TEST(Told, NoInstinctNoObeying) {
	int did;
	EXPECT_EQ(toldTo(6, 6, false, 0.6f, did), MindView::TOLD_NO_INSTINCT);
}

// The Mind Kit names the scent followed or avoided (a playtester, 2026-12-30:
// "it would be nice if it said which one"); food smell is no urge.
TEST(ScentShown, TheViewSaysWhichScent) {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {12, true}, {10, false}, {11, false}};
	auto shown = [&](const char* scent, bool avoid, float food) {
		auto mind = createCreatureMind("homeostat");
		MindPerception p;
		p.creatureId = 1;
		p.self = "TEST";
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = food > 0 ? 200 : 0;
		p.drives[7] = 200; // (Lonely)
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = true;
		p.scentEast = food;
		if (scent) {
			MindPerception::ScentUrge u;
			u.scent = scent;
			u.avoid = avoid;
			u.drive = 7;
			u.weight = 3;
			u.here = avoid ? 0.5f : 0.1f;
			u.east = 0.9f;
			p.scentUrges.push_back(u);
		}
		mind->born(p);
		for (p.tick = 1; p.tick <= 3; p.tick++)
			mind->tick(p);
		MindView v;
		mind->view(v);
		std::string found;
		for (auto& o : v.options)
			if (o.scent || !o.urge.empty())
				found += (o.scent ? "food" : o.urge.substr(0, o.urge.find(":on"))) + (o.decision == 11 ? " east;" : " west;");
		return found;
	};
	EXPECT_EQ(shown("norn-female", false, 0), "follow:norn-female east;");
	EXPECT_EQ(shown("grendel-kind", true, 0), "avoid:grendel-kind west;");
	EXPECT_EQ(shown(nullptr, false, 0.8f), "food east;");
}

// A creature's instincts after its world is saved and loaded: the engine
// gives the mind the genome's instincts again (stage by stage) after its
// saved state. Inborn nudges (here, obeying "hit") are built again; an
// instinct with a drive (eating food eases hunger) is not applied twice.
namespace {
struct LoadedMind {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{12, true}, {13, true}};
	std::vector<InnateInstinct> instincts;
	MindPerception perceive(unsigned int tick, bool busy) {
		MindPerception p;
		p.creatureId = 4;
		p.self = "TEST4";
		p.tick = tick;
		p.stage = child;
		p.genus = 1;
		p.drives[2] = 120;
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
	}
	LoadedMind() {
		InnateInstinct obey;
		obey.conditions = {{InnateCondition::HeardVerb, 13}};
		obey.decision = 13;
		obey.strength = 0.8f;
		obey.signature = "load-test-obey";
		InnateInstinct eat;
		eat.conditions = {{InnateCondition::Drive, 2}, {InnateCondition::Attention, 6}};
		eat.decision = 12;
		eat.strength = 0.5f;
		eat.signature = "load-test-eat";
		instincts = {obey, eat};
	}
	// a mind given its instincts and a few ticks, or one loaded from a state
	// and given them again
	std::unique_ptr<CreatureMind> make(const std::string& state = "") {
		auto m = createCreatureMind("homeostat");
		MindPerception first = perceive(0, true);
		m->born(first);
		if (!state.empty())
			m->loadState(state);
		first.newInstincts = instincts;
		m->tick(first);
		for (unsigned int t = 1; t <= 3; t++)
			m->tick(perceive(t, true));
		return m;
	}
	// its score for hitting food, choosing with "hit food" just heard or not
	float hitScore(CreatureMind& m, bool told) {
		MindPerception p = perceive(4, false);
		if (told) {
			p.heardVerb = 13;
			p.heardNoun = 6;
			p.heardAge = 0;
		}
		m.tick(p);
		MindView v;
		m.view(v);
		for (auto& o : v.options)
			if (o.category == 6 && o.decision == 13)
				return o.score;
		return -99.0f;
	}
};
std::string line(const std::string& state, const std::string& start) {
	std::istringstream in(state);
	for (std::string l; std::getline(in, l);)
		if (l.rfind(start, 0) == 0)
			return l;
	return "";
}
} // namespace

TEST(ThenAnswers, LoadedCreatureKeepsItsInstincts) {
	LoadedMind lm;
	const std::string saved = lm.make()->saveState();
	ASSERT_NE(line(saved, "instinct load-test-obey"), "");
	ASSERT_NE(line(saved, "prior 6 12 "), "");
	// loaded: told "hit food", it still leans to doing it
	auto loaded = lm.make(saved);
	auto loadedQuiet = lm.make(saved);
	EXPECT_GT(lm.hitScore(*loaded, true), lm.hitScore(*loadedQuiet, false) + 0.05f);
	// and the drive instinct's weight is what it was, not doubled
	EXPECT_EQ(line(lm.make(saved)->saveState(), "prior 6 12 "), line(saved, "prior 6 12 "));
}

TEST(ThenAnswers, UntriedAdviceFades) {
	// "hungry" ... "then hit food", and the food is gone before it can try:
	// what the advice added halves every 750 mind ticks (about 5 minutes)
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{13, true}};
	auto mind = createCreatureMind("homeostat");
	auto perceive = [&](unsigned int tick, bool food) {
		MindPerception p;
		p.creatureId = 5;
		p.self = "TEST5";
		p.tick = tick;
		p.stage = child;
		p.genus = 1;
		p.drives[2] = 220;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = false;
		if (food) {
			SeenAgent f;
			f.category = 6;
			f.distance = 20;
			f.x = 20;
			f.edible = 0.6f;
			f.reachable = false; // (out of reach: it cannot try it)
			p.visible.push_back(f);
		}
		return p;
	};
	// (food in sight only as it is told, and out of reach: nothing to hit)
	mind->born(perceive(0, false));
	for (unsigned int t = 1; t <= 4; t++)
		mind->tick(perceive(t, false));
	MindPerception p = perceive(5, true);
	p.heardVerb = 13;
	p.heardNoun = 6;
	p.heardAge = 0;
	p.answeredNeed = 2;
	mind->tick(p);
	const float told = mind->expectedChange(6, 13, 2);
	ASSERT_LT(told, -0.01f);
	for (unsigned int t = 6; t <= 755; t++)
		mind->tick(perceive(t, false));
	EXPECT_NEAR(mind->expectedChange(6, 13, 2), told * 0.5f, std::fabs(told) * 0.05f);
	// saved and loaded, it goes on fading
	auto loaded = createCreatureMind("homeostat");
	loaded->born(perceive(0, false));
	loaded->loadState(mind->saveState());
	loaded->tick(perceive(756, false));
	for (unsigned int t = 757; t <= 1505; t++)
		loaded->tick(perceive(t, false));
	EXPECT_NEAR(loaded->expectedChange(6, 13, 2), told * 0.25f, std::fabs(told) * 0.05f);
}

// "sleepy?" (Caitlin, 2026-12-21): a feeling's word with a question mark asks
// how strongly it is felt, and the answer grades the whole of it
TEST(FeelingAnswers, AWordForAFeelingWithAQuestionMark) {
	EXPECT_EQ(feelingAsked("sleepy?", {62}), 6);
	EXPECT_EQ(feelingAsked("Alice, hungry ?", {58}), 2);
	EXPECT_EQ(feelingAsked("sleepy", {62}), -1); // (no question)
	EXPECT_EQ(feelingAsked("food?", {22}), -1); // (no feeling)
	EXPECT_EQ(feelingAsked("yes?", {73}), -1); // (just past the feelings)
	EXPECT_EQ(feelingAsked("sleepy?", {}), -1); // (a word it does not know)
}

TEST(FeelingAnswers, StrongerFeelingsGetStrongerWords) {
	EXPECT_EQ(feelingAnswer(0), -1); // no
	EXPECT_EQ(feelingAnswer(60), 0); // yes
	EXPECT_EQ(feelingAnswer(100), 1); // very
	EXPECT_EQ(feelingAnswer(255), 5); // extremely
	for (int level = 1; level <= 255; level++)
		EXPECT_GE(feelingAnswer(level), feelingAnswer(level - 1));
}
