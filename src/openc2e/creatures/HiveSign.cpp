/*
 *  HiveSign.cpp
 *  openc2e (Zeetures)
 *
 *  The honeycomb cell over a hivemind's members (see HiveSign.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "HiveSign.h"

#include "Agent.h"
#include "Engine.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "creatures/Achievements.h"
#include "creatures/BreedSlots.h"
#include "creatures/BreedTraits.h"
#include "creatures/Collective.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/Experiments.h"
#include "creatures/HiveQueen.h"
#include "creatures/Pheromones.h"
#include "creatures/RuleText.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "imageManager.h"
#include "openc2eimgui/Breeds.h"
#include "PathResolver.h"
#include "common/io/SpanReader.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <span>
#include <vector>

namespace HiveSign {

namespace {

constexpr int LOOK_EVERY = 5; // ticks: who is in which hive is looked up this often
constexpr float GLOW = 4; // ticks: brightening, and as long again fading
constexpr unsigned int GLOW_AGAIN = 30; // ticks before a sign brightens again: a busy hive's would never rest
constexpr float SPREAD = 60; // px a tick: how fast a lesson is seen to pass to the others
constexpr int SIDE = 33; // px: every picture's
constexpr int CROWD = 10; // (Hive of Activity)

struct Sign {
	std::string hive;
	int color = 0;
	unsigned int since = 0; // joined at this tick
	bool old = false; // (a member when the world loaded: nothing grows in)
	unsigned int lit = 0; // the tick its latest lesson reaches it
	bool everLit = false;
	unsigned int seen = 0;
};
std::map<int, Sign> s_signs; // by UNID
std::map<std::string, int> s_colors; // by hive
bool s_looked = false;
int s_on = -1;

// Pink, gold, blue, lime, orange, pearl. (Not violet, lightning's; nor icy
// blue, frost's.) Then the ettin queens' green, theirs alone.
const std::array<std::array<int, 3>, COLORS + 1> RGB = {{{255, 70, 185}, {255, 205, 50}, {80, 140, 255}, {165, 230, 60}, {255, 140, 50}, {225, 225, 238}, {50, 215, 125}}};

// # the wall of the cell, o the honey in it, + the light on it
const std::vector<const char*> WHOLE = {"......###......", "....###o###....", "..###ooooo###..", "###ooooooooo###", "##ooo++oooooo##", "##oo++ooooooo##", "##oo+oooooooo##", "##oo+oooooooo##", "##ooooooooooo##", "##ooooooooooo##", "##ooooooooooo##", "###ooooooooo###", "..###ooooo###..",
	"....###o###....", "......###......"};
const std::vector<const char*> HALF = {"....#....", "..##o##..", ".#ooooo#.", "#oo+oooo#", "#o++oooo#", "#o+ooooo#", "#ooooooo#", ".#ooooo#.", "..##o##..", "....#...."};
const std::vector<const char*> BUD = {"..#..", ".#o#.", "#o+o#", ".#o#.", "..#.."};
const std::vector<const char*> SPECK = {"#"};

using Px = std::array<float, 3>;
Px mix(const Px& a, const Px& b, float k) {
	return {a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k};
}

Image drawn(const std::vector<const char*>& rows, Px c, float bright) {
	const Px pure = c;
	c = mix(c, {255, 255, 255}, 0.5f * bright);
	const Px wall = mix(c, {255, 255, 255}, 0.28f), honey = mix(c, {60, 0, 20}, 0.38f), shine = mix(c, {255, 255, 255}, 0.75f), edge = {45, 12, 34};
	Image im;
	im.width = im.height = SIDE;
	im.format = if_rgba32;
	im.data = shared_array<uint8_t>((size_t)SIDE * SIDE * 4);
	std::fill(im.data.data(), im.data.data() + (size_t)SIDE * SIDE * 4, (uint8_t)0);
	const int h = (int)rows.size(), w = (int)std::string(rows[0]).size(), x0 = (SIDE - w) / 2, y0 = (SIDE - h) / 2;
	auto at = [&](int x, int y) -> char {
		x -= x0, y -= y0;
		return x < 0 || y < 0 || x >= w || y >= h ? '.' : rows[y][x];
	};
	auto put = [&](int x, int y, const Px& p, float a) {
		uint8_t* q = &im.data[((size_t)y * SIDE + x) * 4];
		for (int k = 0; k < 3; k++)
			q[k] = (uint8_t)std::clamp(p[k], 0.0f, 255.0f);
		q[3] = (uint8_t)std::clamp(a, 0.0f, 255.0f);
	};
	for (int y = 0; y < SIDE; y++)
		for (int x = 0; x < SIDE; x++) {
			const char ch = at(x, y);
			if (ch != '.')
				put(x, y, ch == '#' ? wall : ch == 'o' ? honey : shine, 255);
			else if (at(x - 1, y) != '.' || at(x + 1, y) != '.' || at(x, y - 1) != '.' || at(x, y + 1) != '.')
				put(x, y, edge, 255); // (a dark line round it, to stand out on any background)
			else if (bright > 0) { // and its light on the air about it
				const float d = std::hypot(x - (SIDE - 1) / 2.0f, y - (SIDE - 1) / 2.0f);
				const float k = std::clamp(1 - (d - 7.5f) / 8.5f, 0.0f, 1.0f);
				put(x, y, mix(pure, {255, 255, 255}, 0.35f), 170 * bright * k * k);
			}
		}
	return im;
}

// one color's pictures: the three sizes it grows through, then the whole
// cell from its own colors to its brightest
std::shared_ptr<creaturesImage> pictures(int color) {
	static std::array<std::shared_ptr<creaturesImage>, COLORS + 1> made;
	auto& m = made[color];
	if (!m) {
		const Px c = {(float)RGB[color][0], (float)RGB[color][1], (float)RGB[color][2]};
		std::vector<Image> frames;
		for (auto* rows : {&SPECK, &BUD, &HALF})
			frames.push_back(drawn(*rows, c, 0));
		for (int b = 0; b < BRIGHTS; b++)
			frames.push_back(drawn(WHOLE, c, (float)b / (BRIGHTS - 1)));
		m = imageManager::fromFrames("hive sign", std::move(frames));
	}
	return m;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

} // namespace

bool on() {
	if (s_on < 0)
		s_on = readPlayerSetting("hive-signs") == "0" ? 0 : 1;
	return s_on == 1;
}

void setOn(bool o) {
	s_on = o ? 1 : 0;
	writePlayerSetting("hive-signs", o ? "1" : "0");
}

static bool breedHasIt(const Openc2eImgui::BreedInfo& b) {
	if (const BreedTraits::Traits* t = BreedTraits::of(b.species, b.slot)) {
		if (std::any_of(t->gifts.begin(), t->gifts.end(), [](const auto& g) { return g.key == "recipe:hive"; }))
			return true;
		if (t->rules.find("hive") != std::string::npos) {
			// (with the Breed Builder's own word for its breed)
			RuleText::Options o;
			o.scentKnown = [](const std::string&) { return true; };
			o.extraWho = RuleText::breedWords("breed");
			const auto p = RuleText::parse(t->rules, o);
			if (std::any_of(p.rules.begin(), p.rules.end(), [](const auto& r) { return r.kind == RuleText::Rule::Hive; }))
				return true;
		}
	}
	if (b.genome.empty())
		return false;
	try {
		std::ifstream in(Openc2eImgui::BreedDataSubdir(getUserDataDir(), "Genetics") / b.genome, std::ios::binary);
		if (!in)
			return false;
		const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		SpanReader r(std::span<const uint8_t>(data.data(), data.size()));
		genomeFile g;
		r >> g;
		return HiveQueen::genesOf(g);
	} catch (...) { // (not a genome after all)
		return false;
	}
}

bool offered() {
	if (!s_signs.empty())
		return true;
	static unsigned seen = 0;
	static int breeds = -1;
	if (breedFilesChangedSince(seen) || breeds < 0) {
		const auto& all = Openc2eImgui::KnownBreeds();
		breeds = std::any_of(all.begin(), all.end(), breedHasIt) ? 1 : 0;
	}
	return breeds == 1;
}

int growth(float age) {
	return age < 1.5f ? 0 : age < 3 ? 1 : age < 4.5f ? 2 : SIZES;
}

float glow(float since) {
	return std::clamp(1 - std::fabs(since - GLOW) / GLOW, 0.0f, 1.0f);
}

int colorOf(const std::string& hive) {
	if (hive == HiveQueen::HIVE)
		return QUEENS;
	if (auto it = s_colors.find(hive); it != s_colors.end())
		return it->second;
	// (the color fewest hives have, the first of them)
	std::array<int, COLORS> used{};
	for (auto& [h, c] : s_colors)
		used[c]++;
	return s_colors[hive] = (int)(std::min_element(used.begin(), used.end()) - used.begin());
}

void tick() {
	if (engine.version != 2 || world.tickcount % LOOK_EVERY != 0)
		return;
	if (!Pheromones::anyHive()) {
		s_signs.clear();
		s_looked = true;
		return;
	}
	std::map<std::string, std::pair<int, std::string>> crowds; // each hive's members, and one of them
	for (Agent* a : world.creaturesNow()) {
		oldCreature* c = a && !a->isDying() ? creatureOf(a) : nullptr;
		Pheromones::HiveRule h;
		if (!c || !c->isAlive() || Collective::linked(a) || !Pheromones::hiveFor(a, c, &h))
			continue;
		auto [it, isNew] = s_signs.try_emplace(a->getUNID());
		Sign& s = it->second;
		if (isNew || s.hive != h.name) {
			s = Sign();
			s.hive = h.name;
			s.color = colorOf(h.name);
			s.since = world.tickcount;
			s.old = !s_looked;
		}
		s.seen = world.tickcount;
		auto& crowd = crowds[h.name];
		if (++crowd.first == 1 && world.history)
			crowd.second = world.history->findMoniker(c->getGenome());
	}
	for (auto it = s_signs.begin(); it != s_signs.end();)
		it = it->second.seen != world.tickcount ? s_signs.erase(it) : std::next(it);
	s_looked = true;
	for (auto& [name, crowd] : crowds)
		if (crowd.first >= CROWD)
			Achievements::note("hive_of_activity", crowd.second);
	if (crowds.size() >= 2)
		Achievements::note("rival_hives", crowds.begin()->second.second);
}

void reset() {
	s_signs.clear();
	s_colors.clear();
	s_looked = false;
	s_on = -1;
}

void lesson(Agent* from, Agent* to) {
	if (!from || !to)
		return;
	const float d = std::hypot(from->x - to->x, from->y - to->y);
	auto light = [](Agent* a, unsigned int when) {
		auto it = s_signs.find(a->getUNID());
		if (it == s_signs.end())
			return;
		Sign& s = it->second;
		if (s.everLit && when < s.lit + GLOW_AGAIN)
			return;
		s.lit = when;
		s.everLit = true;
	};
	light(from, world.tickcount);
	light(to, world.tickcount + 2 + (unsigned int)std::min(20.0f, d / SPREAD));
}

bool shown(Agent* a, std::shared_ptr<creaturesImage>& picture, unsigned int& frame, float& up) {
	if (s_signs.empty() || !on())
		return false;
	auto it = s_signs.find(a->getUNID());
	if (it == s_signs.end() || Experiments::frozen(a))
		return false;
	const Sign& s = it->second;
	const float now = (float)world.tickcount + SkeletalCreature::drawnTickFraction();
	const float age = s.old ? 1e6f : now - (float)s.since;
	const int g = growth(age);
	picture = pictures(s.color);
	frame = (unsigned int)g;
	if (g == SIZES)
		frame += (unsigned int)std::lround((s.everLit ? glow(now - (float)s.lit) : 0.0f) * (BRIGHTS - 1));
	// (it pops up a little as it comes whole, and settles)
	up = g == SIZES && age < 7.5f ? std::round(3 * std::sin((age - 4.5f) / 3 * 3.14159f)) : 0.0f;
	return true;
}

// hive-color COLOR HIVE (a hive's name may have spaces: last)
void save(std::ostream& out) {
	for (auto& [hive, c] : s_colors)
		out << "hive-color " << c << " " << hive << "\n";
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "hive-color")
		return false;
	int c = 0;
	std::string hive;
	if (l >> c && std::getline(l >> std::ws, hive) && !hive.empty())
		s_colors[hive] = std::clamp(c, 0, COLORS - 1);
	return true;
}

} // namespace HiveSign

/* vim: set noet: */
