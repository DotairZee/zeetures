// The dances' steps, and who wants to dance (DanceSteps.h): the parts of
// dancing that need no world.

#include "openc2e/creatures/DanceSteps.h"

#include <cstring>
#include <gtest/gtest.h>
#include <set>

using namespace DanceSteps;

TEST(Dancing, EveryDanceIsWhole) {
	std::set<std::string> keys;
	for (int d = 0; d < ALL; d++) {
		const Steps& s = steps(d);
		EXPECT_TRUE(keys.insert(s.key).second);
		EXPECT_EQ(fromKey(s.key), d);
		ASSERT_FALSE(s.keys.empty());
		EXPECT_EQ(s.keys[0].at, 0);
		for (size_t k = 0; k < s.keys.size(); k++) {
			const int next = k + 1 < s.keys.size() ? s.keys[k + 1].at : s.length;
			// (in order, each there before the next, or as it begins)
			EXPECT_LE(s.keys[k].at + s.keys[k].over, next) << s.key << " " << k;
			ASSERT_EQ(std::strlen(s.keys[k].pose), 12u) << s.key << " " << k;
			for (const char* p = s.keys[k].pose; *p; p++)
				EXPECT_TRUE(*p >= '0' && *p <= '3');
		}
	}
	EXPECT_EQ(fromKey("the splits"), -1);
}

TEST(Dancing, TheKeyForEachTick) {
	const Steps& s = steps(BOP);
	for (size_t k = 0; k < s.keys.size(); k++) {
		EXPECT_EQ(keyAt(BOP, (unsigned int)s.keys[k].at), (int)k);
		EXPECT_EQ(keyAt(BOP, (unsigned int)(s.keys[k].at + 5 * s.length)), (int)k);
	}
	EXPECT_EQ(keyAt(BOP, (unsigned int)s.length - 1), (int)s.keys.size() - 1);
}

TEST(Dancing, APoseAsTheEngineReadsIt) {
	// body 3, head 2; legs 100 and 223; arms 01 and 32
	const Key k{0, 1, "321002230132"};
	// the head first, then the body, the left leg, the right leg, the left
	// arm, and the right arm; the tail as it is
	EXPECT_EQ(poseFor(k, true), "22310022301"
								"32XX");
	// facing the other way, its far side is its right
	EXPECT_EQ(poseFor(k, false), "32322310032"
								 "01XX");
	const Key back{0, 1, "321002230132", TURNED}, front{0, 1, "321002230132", TO_US};
	EXPECT_EQ(poseFor(back, true), poseFor(k, false));
	EXPECT_EQ(poseFor(back, false), poseFor(k, true));
	EXPECT_EQ(poseFor(front, true)[0], '1');
	EXPECT_EQ(poseFor(front, true), poseFor(front, false));
}

TEST(Dancing, WhoWantsToAndWhoDoesNot) {
	Mood calm;
	Scene quiet, music, friends, news;
	music.music = 1;
	friends.others = 2;
	news.news = 1;
	EXPECT_EQ(chance(wish(calm, quiet)), 0); // (nothing to dance about)
	EXPECT_GT(wish(calm, music), 0.4f);
	EXPECT_GT(wish(calm, friends), 0.4f);
	EXPECT_GT(wish(calm, news), 0.8f);
	Scene yours = music;
	yours.handPlays = true, yours.handBond = 1;
	EXPECT_GT(wish(calm, yours), wish(calm, music));
	yours.handBond = -1;
	EXPECT_LT(wish(calm, yours), wish(calm, music));
	Mood baby = calm;
	baby.stage = 0;
	EXPECT_GT(wish(baby, friends), wish(calm, friends)); // (they copy)
	Mood bored = calm;
	bored.boredom = 0.9f;
	EXPECT_GT(chance(wish(bored, quiet)), 0);
	EXPECT_LT(chance(wish(bored, quiet)), 0.02f); // (seldom, for that alone)
	for (float Mood::*stop : {&Mood::pain, &Mood::fear, &Mood::hunger, &Mood::tired, &Mood::sleepy, &Mood::anger}) {
		Mood m = calm;
		m.*stop = 1;
		EXPECT_EQ(wish(m, music), 0);
		EXPECT_LT(fit(m), STOPS);
	}
	Mood sad = calm;
	sad.grieving = true;
	EXPECT_EQ(wish(sad, news), 0);
}

TEST(Dancing, TheGeneSetsHowMuch) {
	Scene music;
	music.music = 1;
	Mood never, usual, keen;
	never.love = 0, keen.love = 2;
	EXPECT_EQ(wish(never, music), 0);
	EXPECT_GT(wish(usual, music), 0);
	EXPECT_GT(wish(keen, music), wish(usual, music));
}

TEST(Dancing, TheShyOnlyTap) {
	Mood shyOne, bold;
	shyOne.boldness = -2, bold.boldness = 2;
	Scene alone, among;
	among.others = 2;
	EXPECT_GT(shy(shyOne, alone), 0.8f);
	EXPECT_LT(shy(shyOne, among), shy(shyOne, alone));
	EXPECT_EQ(shy(bold, alone), 0);
	shyOne.stage = 0;
	EXPECT_EQ(shy(shyOne, alone), 0); // (no baby is)
}

TEST(Dancing, WhichDance) {
	Choice c;
	c.favourite = HIGH_KICKS;
	EXPECT_EQ(choose(c), HIGH_KICKS);
	c.seen = STOMP;
	EXPECT_EQ(choose(c), STOMP); // (with the others)
	c.seen = SLOW_DANCE;
	EXPECT_EQ(choose(c), HIGH_KICKS); // (not that one)
	c.rain = true;
	EXPECT_EQ(choose(c), RAIN_DANCE);
	c.romance = true;
	EXPECT_EQ(choose(c), SLOW_DANCE);
	c.news = true;
	EXPECT_EQ(choose(c), JUMP_FOR_JOY);
}

TEST(Dancing, EachKindHasItsOwnAndTheYoungLearnOthers) {
	EXPECT_EQ(inborn(2, 0.1f), STOMP);
	EXPECT_EQ(inborn(3, 0.9f), CLOCKWORK);
	EXPECT_EQ(inborn(1, 0), BOP);
	EXPECT_EQ(inborn(1, 0.99f), TWIRL);
	// a norn child among grendels: some minutes of watching, and it is its own
	Known child{}, adult{};
	EXPECT_EQ(favouriteOf(child, BOP), BOP);
	for (int s = 0; s < 180; s++)
		watch(child, STOMP, 1, 0), watch(adult, STOMP, 1, 4);
	EXPECT_EQ(favouriteOf(child, BOP), STOMP);
	EXPECT_EQ(favouriteOf(adult, BOP), BOP);
	EXPECT_LE(child[STOMP], 0.5f); // (the rest by doing it)
	// ... nor does it take to one that has its own time, however well known
	Known romantic{};
	practise(romantic, SLOW_DANCE, 10000);
	EXPECT_EQ(favouriteOf(romantic, TWIRL), TWIRL);
}

TEST(Dancing, PracticeMakesPerfect) {
	Known k{};
	EXPECT_EQ(late(4, k[BOP]), 1);
	practise(k, BOP, 60);
	const float one = k[BOP];
	EXPECT_GT(one, 0.2f);
	EXPECT_EQ(late(4, one), 0);
	practise(k, BOP, 600);
	EXPECT_GT(k[BOP], 0.9f);
	EXPECT_LE(k[BOP], 1.0f);
	watch(k, BOP, 600, 0); // (watching takes nothing away)
	EXPECT_GT(k[BOP], 0.9f);
	EXPECT_EQ(late(0, 1), 3); // (babies half a beat behind)
}
