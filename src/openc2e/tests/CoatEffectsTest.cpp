// What coats do for creatures, and against them (creatures/CoatEffects.h)
#include "Weather.h"
#include "World.h"
#include "creatures/CoatEffects.h"
#include "creatures/Heredity.h"
#include "historyManager.h"

#include <gtest/gtest.h>
#include <sstream>
#include <string>

using namespace CoatEffects;

namespace {
struct Genes {
	Genes() { Heredity::reset(), CoatEffects::reset(); }
	~Genes() { Heredity::reset(), CoatEffects::reset(); }
	// (no founder's coat by chance)
	void plain(const std::string& m) {
		for (auto& l : Heredity::loci())
			Heredity::setPair(m, l.key, Heredity::Pair{0, 0});
	}
	void give(const std::string& m, const char* key, int copies) {
		Heredity::setPair(m, key, Heredity::Pair{(uint8_t)(copies > 0), (uint8_t)(copies > 1)});
	}
};
} // namespace

TEST(CoatEffects, OnlyACoatThatShowsDoesAnything) {
	Genes g;
	g.plain("A");
	EXPECT_FALSE(inGenes("A").any());
	g.give("A", "xanthic", 1);
	EXPECT_FALSE(inGenes("A").any()); // (carried unseen)
	g.give("A", "xanthic", 2);
	EXPECT_GT(inGenes("A").gold, 0);
	g.give("A", "axanthic", 2); // (it takes the gold away)
	EXPECT_EQ(inGenes("A").gold, 0);
	EXPECT_GT(inGenes("A").slate, 0);
	g.give("A", "melanistic", 1);
	EXPECT_FLOAT_EQ(inGenes("A").dark, 0.5f); // dusky: half
	g.give("A", "melanistic", 2);
	EXPECT_FLOAT_EQ(inGenes("A").dark, 1.0f);
	g.give("A", "starfreckle", 1);
	g.give("A", "albino", 2); // (it hides the rest, but not the lights)
	const Coat c = inGenes("A");
	EXPECT_GT(c.albino, 0);
	EXPECT_GT(c.freckle, 0);
	EXPECT_EQ(c.dark + c.slate + c.piebald + c.speckled, 0);
	g.give("A", "plaincoat", 1);
	EXPECT_FALSE(inGenes("A").any());
	g.plain("M");
	g.give("M", "monochrome", 2);
	EXPECT_FALSE(inGenes("M").any());
}

TEST(CoatEffects, NoFounderHasAPlainCoat) {
	Genes g;
	for (int i = 0; i < 200; i++)
		EXPECT_EQ(Heredity::copies("F" + std::to_string(i), "plaincoat"), 0);
}

TEST(CoatEffects, EveryCoatButMonochromeSaysWhatItDoes) {
	for (auto& l : Heredity::loci())
		EXPECT_EQ(*says(l.key) != 0, std::string(l.group) == "colour" && std::string(l.key) != "monochrome") << l.key;
}

TEST(CoatEffects, TheSunMakesAlbinosSoreAndShadeMakesThemWell) {
	const float noon = sunlight(2, Weather::CLEAR, 0, 1);
	EXPECT_FLOAT_EQ(noon, 1);
	EXPECT_EQ(sunlight(4, Weather::CLEAR, 0, 1), 0); // night
	EXPECT_LT(sunlight(2, Weather::TORRENTIAL, 1, 1), 0.35f);
	EXPECT_GT(sunlight(2, Weather::HEATWAVE, 1, 1), noon);
	EXPECT_LT(sunlight(2, Weather::CLEAR, 0, 3), noon);
	Coat albino, red, usual;
	albino.albino = 1, red.red = 1;
	auto secondsUntilSore = [&](const Coat& c, float light) {
		float s = 0;
		for (int t = 1; t <= 3600; t++)
			if ((s = soreAfter(s, light, c.burns())) > SORE_FROM)
				return t;
		return 9999;
	};
	EXPECT_NEAR(secondsUntilSore(albino, noon), 85, 5);
	EXPECT_NEAR(secondsUntilSore(red, noon), 340, 10);
	EXPECT_EQ(secondsUntilSore(usual, noon), 9999);
	EXPECT_EQ(secondsUntilSore(albino, sunlight(0, Weather::CLEAR, 0, 1)), 9999); // dawn
	float s = 1;
	for (int t = 0; t < 185; t++)
		s = soreAfter(s, 0, 1);
	EXPECT_EQ(s, 0);
}

TEST(CoatEffects, GrendelsNoticeSomeCoatsAndMissOthers) {
	Coat pale, slate, print, lights, usual;
	pale.pale = 1, slate.slate = 1, print.speckled = 1, lights.freckle = 1;
	Place open, water, plants, night;
	water.nearWater = true, plants.plants = plants.still = true, night.dark = true;
	EXPECT_EQ(noticed(usual, water), 1);
	EXPECT_GT(noticed(pale, open), 1.2f);
	EXPECT_EQ(noticed(slate, open), 1);
	EXPECT_LT(noticed(slate, water), 0.7f);
	EXPECT_LT(noticed(print, plants), 0.7f);
	plants.still = false; // (moving gives it away)
	EXPECT_EQ(noticed(print, plants), 1);
	EXPECT_EQ(noticed(lights, open), 1);
	EXPECT_GT(noticed(lights, night), 1.2f);
}

TEST(CoatEffects, AllOfItIsMild) {
	Coat all;
	all.dark = all.red = all.gold = all.slate = 1;
	EXPECT_GE(painFactor(all), 0.7f);
	EXPECT_GE(catching(all), 0.65f);
	EXPECT_GE(antibodyNeeded(all), 0.65f);
	Coat gold;
	gold.gold = 1;
	EXPECT_GT(appeal(gold, false), 1);
	EXPECT_LT(appeal(gold, true), 1);
	EXPECT_GT(appeal(gold, true), 0.7f);
}

TEST(CoatEffects, HalfOfThoseWithWhiteFacesAreHardOfHearing) {
	Genes g;
	int white = 0, hard = 0;
	for (int i = 0; i < 2000; i++) {
		const std::string m = "P" + std::to_string(i);
		g.plain(m);
		g.give(m, "piebald", 2);
		const bool face = Heredity::Morphs::piebaldParts(m).find('a') != std::string::npos;
		white += face;
		if (inGenes(m).hardOfHearing) {
			hard++;
			EXPECT_TRUE(face);
		}
	}
	EXPECT_GT(white, 300);
	EXPECT_NEAR(hard / (double)white, 0.5, 0.1);
}

TEST(CoatEffects, WhatItLearnedIsSaved) {
	Genes g;
	std::istringstream l("ABCD 0.5 0.68");
	EXPECT_TRUE(readLine("coat-sun", l));
	EXPECT_FLOAT_EQ(shadeLearnt("ABCD"), 0.68f);
	EXPECT_FLOAT_EQ(soreness("ABCD"), 0.5f);
	std::ostringstream out;
	save(out);
	EXPECT_EQ(out.str(), "coat-sun ABCD 0.5 0.68\n");
	std::istringstream other("x");
	EXPECT_FALSE(readLine("coat", other));
}
