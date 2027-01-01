// Walking hand in hand (HandSwing.h): the hands meet in every step, the arms
// swing, and short legs keep up.
#include "creatures/HandHolding.h"
#include "creatures/HandSwing.h"

#include <cmath>
#include <gtest/gtest.h>
#include <set>

using namespace HandSwing;

namespace {
// a creature of plain sticks: an arm of two bones, four angles each, whose
// shoulder moves a little with its walk
Walk stick(float stride, float shoulder, float bone, int poses = 4) {
	Walk w;
	const float upper[4] = {-0.5f, 0.1f, 0.7f, 1.5f}, fore[4] = {-0.3f, 0.4f, 1.1f, 1.9f}; // forward of hanging straight down
	for (int i = 0; i < poses; i++) {
		Step s;
		s.forward = stride * i;
		for (int k = 0; k < ARMS; k++) {
			Hand& h = s.hand[k];
			h.swing = bone * (std::sin(upper[k / 4]) + std::sin(fore[k % 4]));
			h.forward = -6.0f + 2.0f * (i % 2) + h.swing;
			h.y = -shoulder + bone * (std::cos(upper[k / 4]) + std::cos(fore[k % 4]));
		}
		w.steps.push_back(s);
	}
	w.length = stride * poses;
	return w;
}
} // namespace

TEST(HandSwing, TwoAlikeWalkHandInHand) {
	const Walk a = stick(13, 45, 12), b = stick(13, 45, 12);
	const Plan p = find(a, b, false);
	ASSERT_TRUE(p.ok());
	EXPECT_EQ(p.beats.size(), 4u);
	EXPECT_EQ(p.perStep, 1);
	EXPECT_GE(p.gap, 12);
	EXPECT_LE(p.gap, 24);
	std::set<int> arms;
	for (size_t t = 0; t < p.beats.size(); t++) {
		const Beat& q = p.beats[t];
		EXPECT_EQ(q.leader, (int)t);
		EXPECT_LE(std::fabs(q.give), 5.0f);
		// (the hands are where it says)
		const Hand &f = a.steps[q.led].hand[q.ledArm], &l = b.steps[q.leader].hand[q.leaderArm];
		EXPECT_NEAR(std::hypot(f.forward - p.gap - q.give - l.forward, f.y - l.y), q.apart, 0.01f);
		EXPECT_LE(q.apart, 8.0f);
		arms.insert(q.leaderArm);
	}
	EXPECT_GE(arms.size(), 2u); // it swings
}

TEST(HandSwing, ShortLegsTakeMoreSteps) {
	int led, leader;
	stepsEach(13, 13, led, leader);
	EXPECT_EQ(led, 1);
	EXPECT_EQ(leader, 1);
	stepsEach(6, 13, led, leader);
	EXPECT_EQ(led, 2);
	EXPECT_EQ(leader, 1);
	stepsEach(4, 13, led, leader);
	EXPECT_EQ(led, 3);
	EXPECT_EQ(leader, 1);
	stepsEach(20, 9, led, leader);
	EXPECT_EQ(led, 1);
	EXPECT_EQ(leader, 2);
	stepsEach(0, 9, led, leader);
	EXPECT_EQ(led, 1);
	EXPECT_EQ(leader, 1);

	const Plan p = find(stick(6, 26, 8), stick(13, 45, 14), true);
	ASSERT_TRUE(p.ok());
	EXPECT_EQ(p.perStep, 2);
	EXPECT_EQ(p.beats.size(), 8u);
	for (size_t t = 0; t < p.beats.size(); t++) {
		EXPECT_EQ(p.beats[t].leader, (int)t / 2);
		EXPECT_EQ((p.beats[(t + 1) % 8].led - p.beats[t].led + 4) % 4, 1); // a step a beat
	}
}

TEST(HandSwing, WalksOfOtherLengthsComeRound) {
	const Plan p = find(stick(12, 45, 12, 6), stick(13, 45, 12, 4), false);
	ASSERT_TRUE(p.ok());
	EXPECT_EQ(p.beats.size(), 12u);
	EXPECT_FALSE(find(Walk(), stick(13, 45, 12), false).ok());
	// (hands that cannot meet: no plan)
	EXPECT_FALSE(find(stick(13, 200, 12), stick(13, 45, 12), false).ok());
}

TEST(HandSwing, StandingHandsMeetWhereTheyCan) {
	const Walk a = stick(13, 45, 12), b = stick(13, 45, 12);
	Hand f[ARMS], l[ARMS];
	for (int k = 0; k < ARMS; k++) {
		f[k] = a.steps[0].hand[k], l[k] = b.steps[0].hand[k];
		l[k].forward += 14;
	}
	int fa = -1, la = -1;
	EXPECT_LE(meet(f, l, fa, la), 8.0f);
	const int fa0 = fa, la0 = la;
	EXPECT_LE(meet(f, l, fa, la), 8.0f); // and stay
	EXPECT_EQ(fa, fa0);
	EXPECT_EQ(la, la0);
	for (auto& h : l)
		h.forward += 200;
	EXPECT_GT(meet(f, l, fa, la), 100.0f);
}

// two who stand face to face (mates) join hands between them
TEST(HandSwing, faceToFaceTheHandsMeetBetweenThem) {
	HandSwing::Hand a[HandSwing::ARMS], b[HandSwing::ARMS];
	for (int k = 0; k < HandSwing::ARMS; k++) {
		const float reach = (float)(k / 4 + k % 4) * 3 - 4, up = (float)(k % 4) * 4;
		a[k] = {100 + reach, 200 - up, reach, false};
		b[k] = {126 - reach, 202 - up, reach, false};
	}
	int x = -1, y = -1;
	EXPECT_LT(HandSwing::meetFacing(a, b, 195, x, y), 8.0f);
	EXPECT_GT(a[x].swing, 0);
	EXPECT_GT(b[y].swing, 0);
	// (a little too far apart: how far to step)
	HandSwing::Hand c[HandSwing::ARMS];
	for (int k = 0; k < HandSwing::ARMS; k++)
		c[k] = b[k], c[k].forward += 24;
	EXPECT_LT(HandSwing::stepToMeet(a, c, 195), -4.0f);
	// (too far off: it says so)
	for (auto& h : b)
		h.forward += 60;
	EXPECT_GT(HandSwing::meetFacing(a, b, 195, x, y), 8.0f);
}

TEST(HandSwing, theFonderTheLongerTheyLinger) {
	EXPECT_EQ(HandHolding::lingers(-0.5f), 40u);
	EXPECT_GT(HandHolding::lingers(0.5f), HandHolding::lingers(0.1f));
	EXPECT_EQ(HandHolding::lingers(1.0f), 150u);
}

TEST(HandSwing, TheFreeHandHangsAtItsOwnSide) {
	HandSwing::Hand h[HandSwing::ARMS];
	for (int k = 0; k < HandSwing::ARMS; k++)
		h[k].swing = -12.0f + 8.0f * (float)(k / 4) + 6.0f * (float)(k % 4), h[k].y = 200;
	const int k = HandSwing::tucked(h);
	EXPECT_LE(h[k].swing, 0.0f);
	EXPECT_LT(k % 4, 2); // (not folded)
}
