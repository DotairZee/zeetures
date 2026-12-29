// C2 swimming, phase 1 (SwimPhysics.h): a swimmer floats at the surface,
// comes up from below, is not pushed through the bed, and climbs out only
// onto a ledge within reach.
#include "creatures/PaintedWater.h"
#include "creatures/SwimPhysics.h"

#include <cmath>
#include <gtest/gtest.h>

using namespace SwimPhysics;

TEST(SwimPhysics, AFallIntoTheWaterSettlesAtTheSurface) {
	Body b{700, 15, 0}; // in at the surface (700), falling 15 px a tick
	float deepest = b.y;
	for (int t = 0; t < 100; t++) {
		stepUpDown(b, 700, 900, true);
		deepest = std::max(deepest, b.y);
	}
	EXPECT_LT(deepest, 760); // the water breaks the fall
	EXPECT_NEAR(b.y, 700, 1.0f);
	EXPECT_NEAR(b.vy, 0, 0.1f);
}

TEST(SwimPhysics, FromDeepItComesUp) {
	Body b{850, 0, 0};
	int t = 0;
	while (b.y > 702 && t < 200) {
		stepUpDown(b, 700, 900, true);
		t++;
	}
	EXPECT_LT(t, 60); // up in under six seconds
}

TEST(SwimPhysics, AsleepItStillFloats) {
	Body b{760, 0, 0};
	for (int t = 0; t < 150; t++)
		stepUpDown(b, 700, 900, false);
	EXPECT_NEAR(b.y, 700, 1.0f);
}

TEST(SwimPhysics, NotThroughTheBed) {
	Body b{780, 40, 0};
	stepUpDown(b, 700, 800, true);
	EXPECT_LE(b.y, 792);
}

TEST(SwimPhysics, PaddlingEasesToItsPace) {
	Body b;
	for (int t = 0; t < 40; t++)
		stepAcross(b, 1, 1.0f);
	EXPECT_NEAR(b.vx, PADDLE_SPEED, 0.01f);
	for (int t = 0; t < 40; t++)
		stepAcross(b, -1, 0.6f);
	EXPECT_NEAR(b.vx, -PADDLE_SPEED * 0.6f, 0.01f);
}

TEST(SwimPhysics, DeepAndShallow) {
	EXPECT_TRUE(deepEnough(693, 826));
	EXPECT_FALSE(deepEnough(888, 941)); // the pond by the incubator: waded
}

TEST(SwimPhysics, LedgesWithinReach) {
	EXPECT_TRUE(climbable(693, 654)); // the east dock, 39 px up
	EXPECT_TRUE(climbable(720, 720)); // the west shore, level with the sea
	EXPECT_TRUE(climbable(720, 630)); // the rocks at the west sea's edge
	EXPECT_FALSE(climbable(693, 590)); // too high
	EXPECT_FALSE(climbable(693, 705)); // under the water
}

TEST(SwimPhysics, FromDeepItFloatsUpWithoutLeapingOut) {
	Body b{936, 0, 0}; // 216 px down
	float highest = b.y, fastest = 0;
	for (int t = 0; t < 200; t++) {
		stepUpDown(b, 720, 1340, true);
		highest = std::min(highest, b.y);
		fastest = std::max(fastest, -b.vy);
	}
	EXPECT_GT(highest, 720 - 12); // not out of the water
	EXPECT_LT(fastest, 6.0f); // up no faster than 60 px a second
	EXPECT_NEAR(b.y, 720, 1.0f);
}

// ---- learning to swim ----

TEST(SwimSkill, AnAverageAdultPaddlesAfterFiveDunks) {
	Skill k;
	const float rate = learnRate(0, 4), ceil = ceiling(0);
	for (int dunk = 0; dunk < 5; dunk++) {
		learnAfloat(k, rate, ceil, 300); // half a minute afloat
		learnStroke(k, rate, ceil, 250); // paddling about 250 px
		learnExit(k, rate, ceil, {6500.0f + dunk, 654}, true);
	}
	EXPECT_NEAR(k.stayUp, 0.6f, 0.08f);
	EXPECT_NEAR(k.stroke, 0.6f, 0.15f);
	EXPECT_GT(k.wayOut, 0.4f);
	EXPECT_EQ(k.exits.size(), 1u); // (the same dock each time)
}

TEST(SwimSkill, GenesSetPaceAndCeiling) {
	EXPECT_GT(learnRate(2, 4), 1.9f * learnRate(0, 4));
	EXPECT_LT(learnRate(-2, 4), 0.6f * learnRate(0, 4));
	EXPECT_FLOAT_EQ(ceiling(2), 1.0f);
	EXPECT_FLOAT_EQ(ceiling(-2), 0.5f);
	Skill k;
	learnAfloat(k, learnRate(-2, 4), ceiling(-2), 100000);
	EXPECT_LE(k.stayUp, 0.5f); // a poor swimmer's line never gets past it
}

TEST(SwimSkill, TheYoungLearnFasterTheOldSlower) {
	EXPECT_GT(learnRate(0, 0), learnRate(0, 4));
	EXPECT_LT(learnRate(0, 6), learnRate(0, 4));
}

TEST(SwimSkill, WatchingTeachesOnlyUpToTheSwimmerWatched) {
	Skill me, them;
	them.stayUp = them.stroke = 0.4f;
	learnByWatching(me, them, 1, 1, 100000);
	EXPECT_NEAR(me.stayUp, 0.4f, 0.01f);
	EXPECT_NEAR(me.stroke, 0.4f, 0.01f);
	Skill worse;
	learnByWatching(me, worse, 1, 1, 1000);
	EXPECT_NEAR(me.stayUp, 0.4f, 0.01f); // (nothing unlearned)
}

TEST(SwimSkill, WaysOutRememberedTheNewestKept) {
	Skill k;
	for (int i = 0; i < MOST_EXITS + 2; i++)
		learnExit(k, 1, 1, {i * 500.0f, 600}, i % 2 == 0);
	EXPECT_EQ((int)k.exits.size(), MOST_EXITS);
	EXPECT_FALSE(remembers(k, 0, 600));
	EXPECT_TRUE(remembers(k, (MOST_EXITS + 1) * 500.0f + 30, 640));
}

TEST(SwimSkill, NovicesRideLowTireAndClimbLess) {
	Skill novice, strong{1, 1, 1, 1, {}};
	EXPECT_FLOAT_EQ(ridesLow(strong, 1000, 7), 0);
	EXPECT_GT(ridesLow(strong, 100000, 7), 40); // (in time even a strong swimmer tires)
	float lowest = 0;
	for (unsigned int t = 0; t < 40; t++)
		lowest = std::max(lowest, ridesLow(novice, 10, t));
	EXPECT_GT(lowest, 15);
	EXPECT_GT(ridesLow(novice, endurance(novice) + 1000, 0), ridesLow(novice, 10, 0) + 40);
	EXPECT_LT(endurance(novice), 1000u); // about a minute
	EXPECT_GT(endurance(strong), 6000u); // ten minutes and more
	EXPECT_GE(reach(novice), 56); // the west sea's docks (52 and 54 px) yes ...
	EXPECT_LT(reach(novice), 70); // ... its rocks (90) no
	EXPECT_GE(reach(strong), 90);
	EXPECT_LT(paddlePace(novice), 0.5f * paddlePace(strong));
	EXPECT_LT(sightAlong(novice), 200);
}

// ---- diving (phase 2) ----

TEST(SwimDive, StrokingEasesToItsSpeedAlongItsHeading) {
	Body b{1000, 0, 0};
	const float r = 40 * 3.14159265f / 180;
	for (int i = 0; i < 30; i++)
		stepDive(b, std::cos(r), std::sin(r), UNDER_SPEED);
	EXPECT_NEAR(b.vx, UNDER_SPEED * std::cos(r), 0.05f);
	EXPECT_NEAR(b.vy, UNDER_SPEED * std::sin(r) - DIVE_LIFT / DIVE_EASE, 0.05f); // (a little buoyant)
	EXPECT_GT(b.vy, 2.0f); // (but still going down)
}

TEST(SwimDive, ItTurnsGraduallyAndNeverStraightDown) {
	EXPECT_FLOAT_EQ(turnToward(0, 60), TURN_RATE);
	EXPECT_FLOAT_EQ(turnToward(0, -3), -3);
	float p = 0;
	for (int i = 0; i < 30; i++)
		p = turnToward(p, 90);
	EXPECT_FLOAT_EQ(p, MOST_PITCH);
}

TEST(SwimDive, LimpItDriftsUpSlowly) {
	Body b{1000, 3, 2};
	for (int i = 0; i < 60; i++)
		stepLimp(b);
	EXPECT_LT(b.vy, -1.4f); // (it settles at 1.5 px a tick)
	EXPECT_GE(b.vy, -LIMP_MOST);
	EXPECT_NEAR(b.vx, 0, 0.01f);
}

TEST(SwimDive, NovicesComeUpEarlyAndMisjudgeTheWayBack) {
	Skill novice, diver;
	diver.under = 1;
	// air 100 px straight up: a novice turns for it with half its breath
	// left; a practised diver stays down far longer
	const float nearTicks = 100 / (UNDER_SPEED * divePace(novice));
	EXPECT_TRUE(headsForAir(novice, 0.55f, nearTicks, 800));
	EXPECT_FALSE(headsForAir(novice, 0.9f, nearTicks, 800));
	EXPECT_FALSE(headsForAir(diver, 0.3f, 100 / UNDER_SPEED, 800));
	EXPECT_TRUE(headsForAir(diver, 0.1f, 100 / UNDER_SPEED, 800));
	// under a ceiling: air 80 px up as the crow flies, 600 px round by the
	// water; only the diver reckons with the long way
	EXPECT_FLOAT_EQ(reckonToAir(novice, 80, 600), 80);
	EXPECT_FLOAT_EQ(reckonToAir(diver, 80, 600), 600);
	EXPECT_TRUE(headsForAir(diver, 0.3f, reckonToAir(diver, 80, 600) / UNDER_SPEED, 800));
	EXPECT_FALSE(headsForAir(diver, 0.3f, 80 / UNDER_SPEED, 800)); // (where the short way is the way)
	EXPECT_LT(divePace(novice), 0.4f * divePace(diver) + 0.01f);
}

TEST(SwimDive, DivingIsLearntUnderWaterAndByWatching) {
	Skill k;
	for (int t = 0; t < 300; t++) // half a minute under, all told
		learnUnder(k, learnRate(0, 3), ceiling(0));
	EXPECT_GT(k.under, 0.4f * ceiling(0));
	EXPECT_LE(k.under, ceiling(0));
	Skill watcher, diver;
	diver.under = 1;
	learnByWatching(watcher, diver, 1, 1, 600);
	EXPECT_GT(watcher.under, 0.05f);
	EXPECT_LT(watcher.under, 0.2f);
}

// Climbing out: from where they paddled to standing on the ledge, never
// jumping about on the way (the game and the Breed Builder's previews)
TEST(SwimPhysics, HaulsOutOntoTheLedge) {
	for (float dir : {1.0f, -1.0f}) {
		const auto c = SwimPhysics::climbOnto(100, 200, 100 + dir * SwimPhysics::HALF_WIDTH, dir, 170);
		const int all = SwimPhysics::GRAB_TICKS + SwimPhysics::PULL_TICKS + SwimPhysics::KNEE_TICKS;
		// (the most it moves in a tick: a heave, a third of the way up, and the
		// pixel it bobs as it hangs there)
		const float heave = std::hypot(c.toX - 4 * dir - (100 + 4 * dir), 170 - 20 - 196.0f) / 3 + 1.01f;
		float x = 100, y = 200;
		for (int t = 1; t <= all; t++) {
			const auto s = SwimPhysics::haulOut(c, t);
			EXPECT_LT(std::hypot(s.x - x, s.y - y), heave) << t;
			EXPECT_EQ(s.pose, t <= 3 ? SwimPhysics::CLIMB_GRAB : t <= 9 ? SwimPhysics::CLIMB_PULL : SwimPhysics::CLIMB_KNEE) << t;
			EXPECT_EQ(s.done, t == all) << t;
			x = s.x, y = s.y;
		}
		EXPECT_FLOAT_EQ(x, c.toX + dir * 10);
		EXPECT_FLOAT_EQ(y, 170 - 24);
	}
}

TEST(SwimPhysics, HopsOutInAnArc) {
	const auto c = SwimPhysics::climbOnto(0, 0, SwimPhysics::HALF_WIDTH, 1, -26);
	const int all = SwimPhysics::HOP_CROUCH_TICKS + SwimPhysics::HOP_ARC_TICKS;
	float top = 0;
	for (int t = 1; t <= all; t++) {
		const auto s = SwimPhysics::hopOut(c, t);
		top = std::min(top, s.y);
		EXPECT_EQ(s.done, t == all) << t;
		if (s.done) {
			EXPECT_FLOAT_EQ(s.x, c.standX);
			EXPECT_NEAR(s.y, c.toY - 8, 0.01f);
			EXPECT_EQ(s.pose, SwimPhysics::HOP_LAND);
		}
	}
	EXPECT_LT(top, c.toY - 20); // (over the ledge before it lands)
}

TEST(SwimPhysics, StrokeKeepsItsAverage) {
	float sum = 0;
	for (int f = 0; f < 5; f++)
		sum += SwimPhysics::strokeSurge(f);
	EXPECT_NEAR(sum / 5, 1, 0.02f);
	EXPECT_EQ(SwimPhysics::paddleFrame(6, true), 3);
	EXPECT_EQ(SwimPhysics::paddleFrame(6, false), 2);
}

// the two pools whose water room reaches over the wave painted there
TEST(PaintedWater, SurfaceIsTheWavePainted) {
	// under the dome at the sea's east end: 26 px lower, all along
	EXPECT_FLOAT_EQ(PaintedWater::surface(7087, 7350, 906, 7087), 932);
	EXPECT_FLOAT_EQ(PaintedWater::surface(7087, 7350, 906, 7250), 932);
	EXPECT_FLOAT_EQ(PaintedWater::surface(7087, 7350, 906, 7350), 932);
	// under the incubator's walkway: along the wave, rising to the east
	EXPECT_FLOAT_EQ(PaintedWater::surface(6060, 6391, 914, 6060), 921);
	EXPECT_FLOAT_EQ(PaintedWater::surface(6060, 6391, 914, 6200), 919);
	EXPECT_FLOAT_EQ(PaintedWater::surface(6060, 6391, 914, 6391), 912);
	// (no step in it a swimmer would jolt over)
	for (float x = 6060; x < 6391; x++)
		EXPECT_LT(std::fabs(PaintedWater::surface(6060, 6391, 914, x + 1) - PaintedWater::surface(6060, 6391, 914, x)), 0.5f);
	// any other water: its room's top
	EXPECT_FLOAT_EQ(PaintedWater::surface(6565, 7171, 693, 6900), 693);
	EXPECT_FLOAT_EQ(PaintedWater::surface(6060, 6391, 900, 6200), 900);
}

// ---- at home under water ----

TEST(SwimPhysics, DepthKeptIsInTheWater) {
	int fish = 0, frog = 0;
	for (int i = 0; i < 1000; i++) {
		const float a = depthKept(i / 1000.0f, false), b = depthKept(i / 1000.0f, true);
		EXPECT_GE(a, 0);
		EXPECT_LE(a, 1);
		fish += a == 0, frog += b == 0;
		const float y = depthY(a, 682, 1400);
		EXPECT_GE(y, 682 + KEEP_OFF);
		EXPECT_LE(y, 1400 - KEEP_OFF);
	}
	EXPECT_GT(frog, fish); // (an amphibian comes up oftener)
	EXPECT_FLOAT_EQ(depthY(0.5f, 700, 740), 720); // (too shallow to choose)
}

TEST(SwimPhysics, AsleepItSinksGently) {
	Body b{800, 0, 3};
	for (int i = 0; i < 200; i++) {
		stepSettle(b);
		b.y += b.vy;
		EXPECT_LE(b.vy, SETTLE_MOST);
	}
	EXPECT_GT(b.y, 900);
	EXPECT_LT(std::fabs(b.vx), 0.01f);
}
