// C2 flight (Flight.h, FlightPhysics.h): who can fly is inherited with the
// look that goes with it, one copy flies weakly and two fully, it is saved,
// and the sums of flying hold together.
#include "creatures/Flight.h"
#include "creatures/FlightPhysics.h"
#include "creatures/FlyPoses.h"
#include "fileformats/genomeFile.h"

#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <sstream>

using namespace Flight;

namespace {

Look look(int n) {
	return Look{n, n + 1, n + 2, n + 3};
}
Gene two(Style s, const Look& l, Source from = BY_HAND) {
	Gene g;
	g.copy = {Copy{s, l}, Copy{s, l}};
	g.source = from;
	return g;
}
std::function<bool()> coins(unsigned int seed) {
	auto rng = std::make_shared<std::mt19937>(seed);
	return [rng] { return ((*rng)() & 1) != 0; };
}

std::unique_ptr<creatureAppearanceGene> part(int p, int species, int slot) {
	auto g = std::make_unique<creatureAppearanceGene>((uint8_t)2);
	g->part = (uint8_t)p;
	g->species = (uint8_t)species;
	g->variant = (uint8_t)slot;
	return g;
}

} // namespace

TEST(Flight, AWingedAndAWinglessFliersYoungFlyAsTheyLook) {
	const Gene mum = two(BODY_WINGS, look(10)), dad = two(WINGLESS, look(20));
	int winged = 0;
	for (unsigned int i = 0; i < 400; i++) {
		const Gene kid = cross(mum, dad, coins(i));
		EXPECT_FLOAT_EQ(kid.power(), 1.0f); // (two copies: a full flier)
		const bool w = kid.style() == BODY_WINGS;
		winged += w;
		EXPECT_EQ(kid.copy[kid.shown].look, w ? look(10) : look(20));
		EXPECT_EQ(kid.carried(), w ? WINGLESS : BODY_WINGS);
	}
	EXPECT_GT(winged, 140);
	EXPECT_LT(winged, 260);
}

TEST(Flight, OneCopyShowsAndFliesWeakly) {
	const Gene mum = two(NONE, look(1)), dad = two(ARM_WINGS, look(30));
	for (unsigned int i = 0; i < 50; i++) {
		const Gene kid = cross(mum, dad, coins(i));
		EXPECT_EQ(kid.style(), ARM_WINGS);
		EXPECT_FLOAT_EQ(kid.power(), 0.5f);
		EXPECT_EQ(kid.copy[kid.shown].look, look(30));
	}
}

TEST(Flight, TwoOrdinaryCopiesGiveNoFlightAndNoWings) {
	Gene weak = two(NONE, look(1)); // one ordinary copy, one with wings
	weak.copy[1] = Copy{BODY_WINGS, look(10)};
	weak.shown = 1;
	int ordinary = 0, full = 0;
	for (unsigned int i = 0; i < 800; i++) {
		const Gene kid = cross(weak, weak, coins(i));
		if (kid.power() == 0) {
			ordinary++;
			EXPECT_EQ(kid.style(), NONE);
			EXPECT_EQ(kid.copy[kid.shown].look, look(1));
		}
		full += kid.power() == 1;
	}
	EXPECT_NEAR(ordinary / 800.0, 0.25, 0.06);
	EXPECT_NEAR(full / 800.0, 0.25, 0.06);
}

TEST(Flight, AGenomeIsDressedInTheLookOfTheCopyThatShows) {
	genomeFile g;
	g.genes.push_back(part(0, 1, 5));
	g.genes.push_back(part(1, 1, 5));
	g.genes.push_back(part(3, 1, 5));
	g.genes.push_back(part(1, 1, 7)); // (a second body gene, as crossing over can leave)
	Look l{2, 4, 2, 9};
	EXPECT_EQ(dress(g, l), 3);
	EXPECT_EQ(lookOf(g), l);
	auto* head = dynamic_cast<creatureAppearanceGene*>(g.genes[0].get());
	EXPECT_EQ(head->variant, 5); // (the head, legs and tail are left as inherited)
	EXPECT_EQ(dress(g, l), 0);
	EXPECT_EQ(dress(g, Look()), 0); // (a look not known changes nothing)
}

TEST(Flight, GenesAreSavedAndComeBack) {
	reset();
	Gene g = two(BODY_WINGS, look(10), INHERITED);
	g.copy[1] = Copy{ARM_WINGS, look(40)};
	g.shown = 1;
	setGene("1ABC", g);
	conceived("2DEF", g);
	std::ostringstream out;
	save(out);
	reset();
	EXPECT_EQ(geneOf("1ABC").source, NO_RECORD);
	std::istringstream in(out.str());
	int read = 0;
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		read += readLine(key, l);
	}
	EXPECT_EQ(read, 2);
	const Gene back = geneOf("1ABC");
	EXPECT_EQ(back.copy, g.copy);
	EXPECT_EQ(back.shown, 1);
	EXPECT_EQ(back.source, INHERITED);
	EXPECT_EQ(back.style(), ARM_WINGS);
	std::istringstream broken("3XYZ 1 1 wingless 4");
	EXPECT_TRUE(readLine("flight-gene", broken)); // (a broken line is left out)
	EXPECT_EQ(geneOf("3XYZ").source, NO_RECORD);
	reset();
}

TEST(Flight, StylesHaveNamesAndKeys) {
	for (int s = NONE; s < STYLE_COUNT; s++)
		EXPECT_EQ(styleFromKey(styleKey(s)), s);
	EXPECT_EQ(styleFromKey("unset"), -1);
	EXPECT_EQ(styleFromKey(""), -1);
}

TEST(FlightPhysics, CarryingSlowsWingsAndNotTheWingless) {
	const auto wingless = FlightPhysics::load(WINGLESS, true), body = FlightPhysics::load(BODY_WINGS, true), arms = FlightPhysics::load(ARM_WINGS, true);
	EXPECT_FLOAT_EQ(wingless.level, 1);
	EXPECT_LT(body.level, 1);
	EXPECT_LT(arms.level, body.level); // (on one wing: the slowest)
	EXPECT_GT(arms.cost, body.cost);
	for (int s = NONE; s < STYLE_COUNT; s++)
		EXPECT_FLOAT_EQ(FlightPhysics::load(s, false).level, 1);
}

TEST(FlightPhysics, AStrokeKeepsItsAveragePace) {
	for (auto stroke : {FlightPhysics::RISING, FlightPhysics::LEVEL, FlightPhysics::SLOW}) {
		int n, whole = 0;
		const auto* b = FlightPhysics::beats(stroke, n);
		for (int i = 0; i < n; i++)
			whole += b[i].ticks;
		float sum = 0;
		for (int t = 0; t < whole; t++) {
			float surge;
			FlightPhysics::beatAt(stroke, t, surge);
			sum += surge;
		}
		EXPECT_NEAR(sum / whole, 1.0f, 0.01f);
	}
}

// upright when slow, level at speed, and no flickering between
TEST(FlightPhysics, SlowlyMeansUpright) {
	EXPECT_TRUE(FlightPhysics::slowly(0.0f, true));
	EXPECT_TRUE(FlightPhysics::slowly(3.0f, true)); // (getting up to speed)
	EXPECT_FALSE(FlightPhysics::slowly(3.0f, false)); // (still going well enough)
	EXPECT_FALSE(FlightPhysics::slowly(FlightPhysics::LEVEL_SPEED, true));
	EXPECT_TRUE(FlightPhysics::slowly(2.0f, false));
}

TEST(FlightPhysics, AWeakFlierTiresSoonerAndPaysMore) {
	const auto weak = FlightPhysics::flier(0.5f, 0.5f, 4, 1), strong = FlightPhysics::flier(1, 0.5f, 4, 1);
	EXPECT_LT(FlightPhysics::ticksAloft(weak), 0.5f * FlightPhysics::ticksAloft(strong));
	EXPECT_LT(FlightPhysics::mostRise(weak), FlightPhysics::mostRise(strong));
	const auto l = FlightPhysics::load(WINGLESS, false);
	EXPECT_GT(FlightPhysics::effort(100, 400, 0, false, weak, l), 2 * FlightPhysics::effort(100, 400, 0, false, strong, l));
	EXPECT_LT(FlightPhysics::effort(0, 0, 400, true, strong, l), FlightPhysics::effort(400, 0, 0, true, strong, l));
}

// higher and longer from baby to adult, and less again when old
TEST(FlightPhysics, TheyGrowIntoItAndOutOfIt) {
	auto at = [](int stage, float skill) { return FlightPhysics::flier(1, skill, stage, 1); };
	for (int s = 1; s <= 4; s++) {
		EXPECT_GT(FlightPhysics::mostRise(at(s, 0.5f)), FlightPhysics::mostRise(at(s - 1, 0.5f))) << s;
		EXPECT_GT(FlightPhysics::ticksAloft(at(s, 0.5f)), FlightPhysics::ticksAloft(at(s - 1, 0.5f))) << s;
	}
	for (int s = 5; s <= 6; s++) {
		EXPECT_LT(FlightPhysics::mostRise(at(s, 0.5f)), FlightPhysics::mostRise(at(s - 1, 0.5f))) << s;
		EXPECT_LT(FlightPhysics::ticksAloft(at(s, 0.5f)), FlightPhysics::ticksAloft(at(s - 1, 0.5f))) << s;
	}
	// practice counts at every age
	for (int s = 0; s < 7; s++)
		EXPECT_GT(FlightPhysics::mostRise(at(s, 1)), 2 * FlightPhysics::mostRise(at(s, 0))) << s;
	EXPECT_LT(FlightPhysics::mostRise(at(0, 1)), 100); // (a baby never gets far off the ground)
	// a baby's flutter is within its strength, even its first
	EXPECT_LT(FlightPhysics::effort(40 * FlightPhysics::hop(at(0, 0)), 70, 24, false, FlightPhysics::flier(1, 0, 0, 0.6f), FlightPhysics::load(WINGLESS, false)), 0.85f);
}

TEST(FlightPhysics, WhatTheyAreSaidToDo) {
	EXPECT_STREQ(FlightPhysics::stageName(0, 0, 4), "have never been up");
	EXPECT_STREQ(FlightPhysics::stageName(0.1f, 1, 4), "flutter");
	EXPECT_STREQ(FlightPhysics::stageName(0.9f, 9, 0), "flutter"); // (a baby, however practised)
	EXPECT_STREQ(FlightPhysics::stageName(0.3f, 3, 4), "flap about");
	EXPECT_STREQ(FlightPhysics::stageName(0.5f, 5, 4), "fly");
	EXPECT_STREQ(FlightPhysics::stageName(0.8f, 9, 4), "fly strongly");
}

/* vim: set noet: */

// Which pose for what they are doing (the game and the Breed Builder's previews)
TEST(Flight, PoseForWhatTheyDo) {
	using namespace FlyPoses;
	float surge = 0;
	Aloft a;
	a.upright = false;
	EXPECT_EQ(poseFor(a, surge), SUPER);
	a.climbing = true;
	EXPECT_EQ(poseFor(a, surge), LEAN);
	a.climbing = false, a.drifting = true;
	for (unsigned int t = 0; t < 40; t++) {
		a.t = t;
		EXPECT_EQ(poseFor(a, surge), DRIFT1 + (int)(t / 5 % 4));
	}
	a = Aloft();
	a.descending = true, a.left = 60;
	EXPECT_EQ(poseFor(a, surge), HOVER);
	a.left = 10;
	EXPECT_EQ(poseFor(a, surge), BRAKE);
	a.glides = true;
	EXPECT_EQ(poseFor(a, surge), FLARE);
	a.descending = false, a.onWing = true;
	EXPECT_EQ(poseFor(a, surge), HANG);
	a = Aloft();
	a.beats = true, a.hovering = true;
	EXPECT_EQ(poseFor(a, surge), BEAT_UP);
	EXPECT_FLOAT_EQ(surge, 1);
	EXPECT_EQ(easeTicks(BEAT_UP, false), 2);
	EXPECT_EQ(easeTicks(HANG, true), 6);
	EXPECT_EQ(easeTicks(SUPER, false), 4);
}
