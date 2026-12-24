/*
 *  MindGenes.cpp
 *  openc2e
 *
 *  The mind's own heritable settings. See MindGenes.h.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#include "MindGenes.h"

#include "PathResolver.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fmt/core.h>
#include <fstream>
#include <functional>
#include <random>
#include <sstream>

namespace MindGeneSet {

namespace {

// the internal keys (genes.csv's columns); the player sees labels[]
const char* names[NUM_MIND_GENES] = {"learning", "decisiveness", "patience", "wanderlust", "danger", "food", "water", "company", "swimming"};
// what the Mind Kit's bars say (owner, 2026-12-02: design option C, plain
// questions, so that "water" is not read as swimming nor "company" as
// liking crowds); the four readinesses sit under the heading "Quick to
// learn..."
const char* labels[NUM_MIND_GENES] = {"Learning", "Decisiveness", "Patience", "Wanderlust", "What hurts", "What feeds them", "Under water", "Others", "Swimming"};
const char* lows[NUM_MIND_GENES] = {"slow to learn", "hesitant", "impatient", "homebody", "slow to learn what hurts", "slow to learn what feeds them",
	"slow to learn what leaves them gasping", "slow to learn what others' company does to them", "slow to learn to swim"};
const char* highs[NUM_MIND_GENES] = {"quick to learn", "decisive", "patient", "wanderer", "quick to learn what hurts", "quick to learn what feeds them",
	"quick to learn what leaves them gasping", "quick to learn what others' company does to them", "quick to learn to swim"};
// the needs behind each readiness (HomeostatMind::applyTemperament)
const char* abouts[NUM_MIND_GENES] = {nullptr, nullptr, nullptr, nullptr,
	"Pain, injury, and fear: how fast they learn what causes them and what eases them.",
	"Hunger and thirst: how fast they learn what to eat and drink.",
	"Running short of air: how fast they learn what leaves them gasping, such as staying under water.",
	"Loneliness, crowding, and anger: how fast they learn what other creatures' company does to them.",
	"Deep water: how fast they learn to stay up, paddle, and find their way out, by swimming or by watching others swim, and how good a swimmer they can become."};

std::mt19937& rng() {
	static std::mt19937 g{std::random_device{}()};
	return g;
}

} // namespace

const char* name(int g) {
	return g >= 0 && g < NUM_MIND_GENES ? names[g] : "?";
}
const char* label(int g) {
	return g >= 0 && g < NUM_MIND_GENES ? labels[g] : "?";
}
const char* about(int g) {
	return g >= 0 && g < NUM_MIND_GENES ? abouts[g] : nullptr;
}
const char* lowWord(int g) {
	return g >= 0 && g < NUM_MIND_GENES ? lows[g] : "?";
}
const char* highWord(int g) {
	return g >= 0 && g < NUM_MIND_GENES ? highs[g] : "?";
}

MindGenes roll() {
	std::normal_distribution<float> n(0.0f, 1.0f);
	MindGenes m;
	for (auto& v : m.z)
		v = std::clamp(n(rng()), -2.0f, 2.0f);
	return m;
}

MindGenes child(const MindGenes& mum, const MindGenes& dad) {
	// as temperament (Temperaments::child): 0.4 of the parents' average,
	// chance making up the rest of the variance
	const float h2 = 0.4f;
	const float chance = std::sqrt(1.0f - h2 * h2 / 2.0f);
	std::normal_distribution<float> n(0.0f, 1.0f);
	MindGenes m;
	for (int i = 0; i < NUM_MIND_GENES; i++)
		m.z[i] = std::clamp(h2 * (mum.z[i] + dad.z[i]) / 2.0f + chance * n(rng()), -2.0f, 2.0f);
	return m;
}

static std::filesystem::path fileFor(const std::string& genomeName) {
	return getUserDataDir() / "Genetics" / (genomeName + ".mind");
}

bool load(const std::string& genomeName, MindGenes& m) {
	if (genomeName.empty())
		return false;
	std::ifstream in(fileFor(genomeName));
	std::string line;
	return std::getline(in, line) && fromLine(line, m);
}

void store(const std::string& genomeName, const MindGenes& m) {
	if (genomeName.empty())
		return;
	std::ofstream out(fileFor(genomeName), std::ios::binary);
	out << toLine(m) << "\n";
}

std::string toLine(const MindGenes& m) {
	std::string s;
	for (int i = 0; i < NUM_MIND_GENES; i++)
		s += fmt::format("{}{:.3f}", i ? " " : "", m.z[i]);
	return s;
}

bool fromLine(const std::string& line, MindGenes& m) {
	std::istringstream in(line);
	MindGenes r;
	int read = 0;
	for (; read < NUM_MIND_GENES; read++)
		if (!(in >> r.z[read]))
			break;
	if (read < OLD_MIND_GENES)
		return false;
	// a line from before a gene was added: that one drawn at random, but
	// the same each time the line is read (seeded by the line), so it does
	// not change between loads until the creature is saved again
	if (read < NUM_MIND_GENES) {
		std::mt19937 g((unsigned int)std::hash<std::string>{}(line));
		std::normal_distribution<float> n(0.0f, 1.0f);
		for (int i = read; i < NUM_MIND_GENES; i++)
			r.z[i] = n(g);
	}
	for (auto& v : r.z)
		v = std::clamp(v, -2.0f, 2.0f);
	m = r;
	return true;
}

} // namespace MindGeneSet
