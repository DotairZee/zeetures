// Talking under water (idea from late): the voice muffled, and the mind
// learning to keep quiet from the breath it costs.

#include "openc2e/UnderwaterSound.h"
#include "openc2e/creatures/CreatureMind.h"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

constexpr float RATE = 22050;

std::vector<float> tone(float hz, float loud = 0.4f) {
	std::vector<float> v((size_t)RATE);
	for (size_t i = 0; i < v.size(); i++)
		v[i] = loud * std::sin(6.2831853f * hz * (float)i / RATE);
	return v;
}
float loudness(const std::vector<float>& v) {
	double s = 0;
	for (float x : v)
		s += (double)x * x;
	return (float)std::sqrt(s / (double)v.size());
}
// how much of a tone is left in a sound, by its share at that pitch
float at(const std::vector<float>& v, float hz) {
	double c = 0, s = 0;
	for (size_t i = 0; i < v.size(); i++)
		c += v[i] * std::cos(6.2831853 * hz * (double)i / RATE), s += v[i] * std::sin(6.2831853 * hz * (double)i / RATE);
	return (float)(2 * std::sqrt(c * c + s * s) / (double)v.size());
}

struct Diver {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, true}, {10, false}, {11, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	unsigned int tick = 0;
	bool breathesWater = false;
	MindPerception perceive(float spoken, float breath) {
		MindPerception p;
		p.creatureId = 11;
		p.self = "DIVE";
		p.tick = tick++;
		p.stage = adult;
		p.genus = 1;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.breathesWater = breathesWater;
		p.breath = breath;
		p.spokenAway = spoken;
		return p;
	}
	Diver() { mind->born(perceive(0, 1)); }
	float says(int lines, float breath) {
		float h = 0;
		for (int i = 0; i < lines; i++)
			h = mind->tick(perceive(0.08f, breath)).holdTongue;
		return h;
	}
};

} // namespace

TEST(UnderwaterSpeech, TheHighNotesGoAndItStaysAsLoud) {
	const auto low = tone(300);
	auto both = tone(300);
	const auto high = tone(4000);
	for (size_t i = 0; i < both.size(); i++)
		both[i] += high[i];
	const auto heard = UnderwaterSound(both, RATE);
	EXPECT_LT(at(heard, 4000), 0.02f * at(both, 4000));
	EXPECT_GT(loudness(heard), 0.6f * loudness(low));
	for (float s : heard) {
		ASSERT_TRUE(std::isfinite(s));
		ASSERT_LE(std::fabs(s), 0.91f);
	}
	EXPECT_GT(heard.size(), both.size()); // (it does not end short)
	EXPECT_TRUE(UnderwaterSound({}, RATE).empty());
	for (float s : UnderwaterSound(std::vector<float>(500, 0.0f), RATE))
		EXPECT_EQ(s, 0.0f);
}

TEST(UnderwaterSpeech, TheyLearnToKeepQuiet) {
	Diver d;
	EXPECT_EQ(d.mind->tick(d.perceive(0, 0.5f)).holdTongue, 0.0f); // (not by being there)
	const float one = d.says(1, 0.8f), ten = d.says(9, 0.8f);
	EXPECT_GT(one, 0.05f);
	EXPECT_LT(one, 0.35f);
	EXPECT_GT(ten, 0.7f);
	EXPECT_LE(d.says(100, 0.1f), 0.95f); // (never quite sure)
	Diver gasping;
	EXPECT_GT(gasping.says(1, 0.1f), one + 0.05f); // (sooner with little left)
	Diver frog;
	frog.breathesWater = true;
	EXPECT_EQ(frog.says(10, 1.0f), 0.0f);
}

TEST(UnderwaterSpeech, WhatTheyLearnedIsSaved) {
	Diver d, e;
	const float h = d.says(6, 0.5f);
	e.mind->loadState(d.mind->saveState());
	EXPECT_NEAR(e.mind->tick(e.perceive(0, 1)).holdTongue, h, 0.001f);
}
