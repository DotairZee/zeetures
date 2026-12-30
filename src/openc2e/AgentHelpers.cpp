/*
 *  AgentHelpers.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sun Jul 23 2006.
 *  Copyright (c) 2006 Alyssa Milburn. All rights reserved.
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

#include "Agent.h"
#include "common/devenv.h"
#include "SpritePart.h"
#include <set>
#include <shared_mutex>
#include <mutex>
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "World.h"
#include "AgentHelpers.h"
#include "caosScript.h"
#include "Scriptorium.h"
#include "GenomeDigests.h"
#include "fileformats/genomeFile.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fmt/core.h>
#include <map>
#include <optional>
#include <sstream>
#include <string>

#include <cassert>
#include <memory>

bool agentIsVisible(Agent* seeing, Agent* a, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom) {
	return agentIsVisibleSized(seeing, a, (float)a->getWidth(), (float)a->getHeight(), ownerx, ownery, ownermeta, ownerroom);
}

// (the object's size given: each getWidth/getHeight goes through its first
// part to its picture, and a creature looking about asked each object's size
// several times; performance, 2026-12-12)
bool agentIsVisibleSized(Agent* seeing, Agent* a, float aw, float ah, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom) {
	assert(ownermeta && ownerroom);

	if (seeing == a)
		return false;

	// out of range: no need to look up rooms (performance, 2026-11-13: the
	// room lookups below scan every room, and creatures ran this for every
	// object in the world each time they looked about)
	float thisx = a->x + (aw / 2.0f);
	float thisy = a->y + (ah / 2.0f);
	{
		double dx = thisx - ownerx, dy = thisy - ownery;
		if (dx * dx + dy * dy > (double)seeing->range * seeing->range)
			return false;
	}

	// verify we're in the same metaroom as owner, and in a room
	MetaRoom* m = world.map->metaRoomAt(thisx, thisy);
	if (m != ownermeta)
		return false;
	std::shared_ptr<Room> r = world.map->roomAt(thisx, thisy);
	if (!r)
		return false;

	// compare squared distance with range
	double deltax = thisx - ownerx;
	deltax *= deltax;
	double deltay = thisy - ownery;
	deltay *= deltay;
	if ((deltax + deltay) > (seeing->range * seeing->range))
		return false;

	// do the actual visibiltiy check using a line between centers
	Point src(ownerx, ownery), dest(thisx, thisy);
	Line dummywall;
	unsigned int dummydir;
	std::shared_ptr<Room> newroom = ownerroom;
	Point where = src;
	bool collision = world.map->collideLineWithRoomSystem(src, dest, newroom, where, dummywall, dummydir, seeing->perm);
	if (collision && where != dest)
		return false;

	return true;
}

// Whether any part of an object can be seen, not only its centre: tries the
// centre, then the nearest point of its bounding box. Creatures use this (a
// door object straddling a wall, such as the airlock's land door, centred on
// the far side, is still seen from inside).
bool agentPartlyVisible(Agent* seeing, Agent* dest) {
	return agentPartlyVisible(seeing, dest, seeing->x + (seeing->getWidth() / 2.0f), seeing->y + (seeing->getHeight() / 2.0f));
}

bool agentPartlyVisible(Agent* seeing, Agent* dest, float ownerx, float ownery) {
	// its nearest point out of range: neither test below can pass (checked
	// first: they look up rooms; performance, 2026-11-13)
	{
		float px = std::clamp(ownerx, dest->x, dest->x + std::max(0.0f, dest->getWidth() - 1.0f));
		float py = std::clamp(ownery, dest->y, dest->y + std::max(0.0f, dest->getHeight() - 1.0f));
		double dx = px - ownerx, dy = py - ownery;
		if (dx * dx + dy * dy > (double)seeing->range * seeing->range)
			return false;
	}
	MetaRoom* ownermeta = world.map->metaRoomAt(ownerx, ownery);
	std::shared_ptr<Room> ownerroom = world.map->roomAt(ownerx, ownery);
	return agentPartlyVisible(seeing, dest, ownerx, ownery, ownermeta, ownerroom);
}

bool agentPartlyVisible(Agent* seeing, Agent* dest, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom) {
	return agentPartlyVisibleSized(seeing, dest, (float)dest->getWidth(), (float)dest->getHeight(), ownerx, ownery, ownermeta, ownerroom);
}

bool agentPartlyVisibleSized(Agent* seeing, Agent* dest, float dw, float dh, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom) {
	{
		float px = std::clamp(ownerx, dest->x, dest->x + std::max(0.0f, dw - 1.0f));
		float py = std::clamp(ownery, dest->y, dest->y + std::max(0.0f, dh - 1.0f));
		double dx = px - ownerx, dy = py - ownery;
		if (dx * dx + dy * dy > (double)seeing->range * seeing->range)
			return false;
	}
	if (!ownermeta || !ownerroom || seeing == dest)
		return false;
	if (agentIsVisibleSized(seeing, dest, dw, dh, ownerx, ownery, ownermeta, ownerroom))
		return true;
	float nx = std::clamp(ownerx, dest->x, dest->x + dw - 1.0f);
	float ny = std::clamp(ownery, dest->y, dest->y + dh - 1.0f);
	if (world.map->metaRoomAt(nx, ny) != ownermeta || !world.map->roomAt(nx, ny))
		return false;
	double dx = nx - ownerx, dy = ny - ownery;
	if (dx * dx + dy * dy > (double)seeing->range * seeing->range)
		return false;
	Point src(ownerx, ownery), dst(nx, ny);
	Line dummywall;
	unsigned int dummydir;
	std::shared_ptr<Room> newroom = ownerroom;
	Point where = src;
	bool collision = world.map->collideLineWithRoomSystem(src, dst, newroom, where, dummywall, dummydir, seeing->perm);
	return !collision || where == dst;
}

bool agentIsVisible(Agent* seeing, Agent* dest) {
	float ownerx = (seeing->x + (seeing->getWidth() / 2.0f));
	float ownery = (seeing->y + (seeing->getHeight() / 2.0f));
	MetaRoom* ownermeta = world.map->metaRoomAt(ownerx, ownery);
	std::shared_ptr<Room> ownerroom = world.map->roomAt(ownerx, ownery);
	if (!ownermeta)
		return false;
	if (!ownerroom)
		return false;

	return agentIsVisible(seeing, dest, ownerx, ownery, ownermeta, ownerroom);
}

std::vector<std::shared_ptr<Agent> > getVisibleList(Agent* seeing, unsigned char family, unsigned char genus, unsigned short species) {
	std::vector<std::shared_ptr<Agent> > agents;

	float ownerx = (seeing->x + (seeing->getWidth() / 2.0f));
	float ownery = (seeing->y + (seeing->getHeight() / 2.0f));
	MetaRoom* ownermeta = world.map->metaRoomAt(ownerx, ownery);
	std::shared_ptr<Room> ownerroom = world.map->roomAt(ownerx, ownery);
	if (!ownermeta)
		return agents;
	if (!ownerroom)
		return agents;

	for (auto& agent : world.agents) {
		std::shared_ptr<Agent> a = agent;
		if (!a)
			continue;

		// TODO: if owner is a creature, skip stuff with invisible attribute

		// verify species/genus/family
		if (species && species != a->species)
			continue;
		if (genus && genus != a->genus)
			continue;
		if (family && family != a->family)
			continue;

		if (agentIsVisible(seeing, a.get(), ownerx, ownery, ownermeta, ownerroom))
			agents.push_back(a);
	}

	return agents;
}

bool agentsTouching(Agent* first, Agent* second) {
	assert(first && second);

	// TODO: c2e docs say it only checks if bounding lines overlap, implement it like that?

	// this check should probably be integrated into line overlap check?
	if (first == second)
		return false;

	if (first->x < second->x) {
		if ((first->x + first->getWidth()) < second->x)
			return false;
	} else {
		if ((second->x + second->getWidth()) < first->x)
			return false;
	}

	if (first->y < second->y) {
		if ((first->y + first->getHeight()) < second->y)
			return false;
	} else {
		if ((second->y + second->getHeight()) < first->y)
			return false;
	}

	return true;
}

bool withinReach(Agent* creature, Agent* it) {
	if (agentsTouching(creature, it))
		return true;
	if (engine.version != 2 || !creature || !it || creature == it)
		return false;
	const float below = it->y - (creature->y + creature->getHeight());
	return below > 0 && below <= REACH_BELOW && it->x <= creature->x + creature->getWidth() && creature->x <= it->x + it->getWidth();
}

std::shared_ptr<Room> roomContainingAgent(AgentRef agent) {
	MetaRoom* m = world.map->metaRoomAt(agent->x, agent->y);
	if (!m)
		return std::shared_ptr<Room>();
	return m->roomAt(agent->x + (agent->getWidth() / 2.0f), agent->y + (agent->getHeight() / 2.0f));
}

// Edible scent: how nourishing an object smells. Read from the object's own
// eat script (event 12): the nutrients its stimulus gives the eater (glucose,
// fatty acid, glycogen, starch, fat, protein, amino acid) plus the direct
// "Hunger Decrease" chemical, summed and scaled to 0-1; -1 if it also gives a
// poison (it smells of poison: the mind never eats it). Being read from the scripts, it also works for add-on objects.
// Cached per script.
namespace {
// a test of one of the object's own variables (OV00-OV99) that a feeding
// stimulus sits inside, as "doif ov00 gt 0"
struct VarTest {
	int ov = 0;
	std::string op; // eq ne gt ge lt le
	int value = 0;
	bool holds(Agent* a) const {
		const caosValue& v = a->var[ov];
		if (!v.hasInt())
			return true; // (not a whole number: not judged)
		int x = v.getInt();
		if (op == "eq")
			return x == value;
		if (op == "ne")
			return x != value;
		if (op == "gt")
			return x > value;
		if (op == "ge")
			return x >= value;
		if (op == "lt")
			return x < value;
		if (op == "le")
			return x <= value;
		return true;
	}
	void negate() {
		static const std::map<std::string, std::string> opposite = {{"eq", "ne"}, {"ne", "eq"}, {"gt", "le"}, {"le", "gt"}, {"ge", "lt"}, {"lt", "ge"}};
		op = opposite.at(op);
	}
};
struct FoodInfo {
	float scent = 0.0f;
	bool anyPose = true; // feeds whatever its pose
	std::set<int> poses; // else only in these (its stimulus sits inside "doif pose eq N")
	// Feeds only while one of these sets of tests holds (each feeding
	// stimulus's own); empty: whatever its variables. The game's honey pot
	// (2 6 2) feeds while it holds portions ("doif ov00 gt 0"); empty, it
	// stood as the richest food in sight and gave nothing: 108 bites in a
	// 10-minute test, by creatures at Hunger 233 on average (2026-12-02).
	std::vector<std::vector<VarTest>> varTests;
	// the oldest life stage it feeds (foodMaxStage): 255, any
	int maxStage = 255;
	// a bite gives Milk or Glucose (194, 70): food even to a baby that
	// cannot digest solid food (foodNeedsNoDigesting)
	bool ready = false;
};
} // namespace

static const FoodInfo& foodInfo(Agent* a) {
	static std::map<const script*, FoodInfo> cache;
	static const FoodInfo none;
	std::shared_ptr<script> sc = a->findScript(12);
	if (!sc)
		return none;
	// (asked from several threads when creatures look about: LookAhead.h; an
	// entry, once made, stays where it is)
	static std::shared_mutex guard;
	{
		std::shared_lock<std::shared_mutex> lock(guard);
		auto it = cache.find(sc.get());
		if (it != cache.end())
			return it->second;
	}
	std::istringstream in(sc->code);
	std::vector<std::string> tok;
	std::string t;
	while (in >> t) {
		std::transform(t.begin(), t.end(), t.begin(), [](unsigned char ch) { return std::tolower(ch); });
		tok.push_back(t);
	}
	// A script installed from a COB keeps the whole file's text, every
	// other script in it too (whose own stimuli, such as a fungus that
	// feeds when pushed as well as when eaten, are not this one's): read
	// only the eat script's part, from its last header (a script patch
	// repeats it) to the next script or the end. (A plant smelled as good
	// as its sibling's best bite, 1.00 for its own 0.47; 2026-11-26.)
	// OPENC2E_OLD_FOOD_SMELL (developer aid) reads the whole text, as before.
	static const bool oldSmell = devenv("OPENC2E_OLD_FOOD_SMELL") != nullptr;
	if (!oldSmell) {
		const std::string head[4] = {std::to_string(sc->fmly), std::to_string(sc->gnus), std::to_string(sc->spcs), std::to_string(sc->scrp)};
		size_t from = std::string::npos;
		for (size_t i = 0; i + 4 < tok.size(); i++)
			if (tok[i] == "scrp" && tok[i + 1] == head[0] && tok[i + 2] == head[1] && tok[i + 3] == head[2] && tok[i + 4] == head[3])
				from = i + 5;
		if (from != std::string::npos) {
			size_t to = from;
			while (to < tok.size() && tok[to] != "scrp" && tok[to] != "iscr" && tok[to] != "rscr" && tok[to] != "endm")
				to++;
			tok = std::vector<std::string>(tok.begin() + from, tok.begin() + to);
		}
	}
	auto number = [](const std::string& w, int& v) {
		if (w.empty() || !(std::isdigit((unsigned char)w[0]) || w[0] == '-'))
			return false;
		v = std::atoi(w.c_str());
		return true;
	};
	FoodInfo info;
	bool anyFeeding = false;
	int total = 0;
	bool poison = false;
	// the conditions the script is inside: a pose (N >= 0) or anything else
	// (-1), and beside each, a test of one of its variables if it is one
	std::vector<int> conds;
	std::vector<std::optional<VarTest>> tests;
	bool anyUntested = false; // a feeding stimulus inside no variable test
	// beside each condition, the oldest life stage it lets through if it
	// tests the eater's age ("doif cage eq 0": babies only), else 255
	std::vector<int> ages;
	int oldestFed = -1; // the oldest stage any feeding stimulus is given to
	static const std::set<std::string> ops = {"eq", "ne", "gt", "ge", "lt", "le"};
	for (size_t i = 0; i < tok.size(); i++) {
		if (tok[i] == "doif") {
			int n;
			if (i + 3 < tok.size() && tok[i + 1] == "pose" && tok[i + 2] == "eq" && number(tok[i + 3], n) && n >= 0)
				conds.push_back(n);
			else
				conds.push_back(-1);
			// (one comparison only, as below)
			int age = 255;
			if (i + 3 < tok.size() && tok[i + 1] == "cage" && number(tok[i + 3], n) && n >= 0 && !(i + 4 < tok.size() && (tok[i + 4] == "and" || tok[i + 4] == "or"))) {
				if (tok[i + 2] == "eq" || tok[i + 2] == "le")
					age = n;
				else if (tok[i + 2] == "lt")
					age = n - 1;
			}
			ages.push_back(age);
			// (one comparison only: "doif ov00 gt 0", not one joined by
			// "and" or "or")
			std::optional<VarTest> t;
			int ov, value;
			if (i + 3 < tok.size() && tok[i + 1].size() == 4 && tok[i + 1].compare(0, 2, "ov") == 0 && number(tok[i + 1].substr(2), ov) && ov >= 0 && ov < 100 &&
				ops.count(tok[i + 2]) && number(tok[i + 3], value) && !(i + 4 < tok.size() && (tok[i + 4] == "and" || tok[i + 4] == "or")))
				t = VarTest{ov, tok[i + 2], value};
			tests.push_back(t);
			continue;
		}
		if (tok[i] == "else" && !conds.empty()) {
			conds.back() = -1;
			if (tests.back())
				tests.back()->negate();
			ages.back() = 255; // (the older ones: no upper limit)
			continue;
		}
		if (tok[i] == "endi" && !conds.empty()) {
			conds.pop_back();
			tests.pop_back();
			ages.pop_back();
			continue;
		}
		if (tok[i] != "stim" || i + 1 >= tok.size())
			continue;
		size_t j = i + 1;
		// STIM WRIT reaches its eater only as FROM (the game's nut, 2 25 6,
		// sent its stimulus to TARG, which in an eat script is the food
		// itself; script-patches.txt now sends it to FROM)
		if (tok[j] == "writ" && (j + 1 >= tok.size() || tok[j + 1] != "from"))
			continue;
		if (tok[j] == "writ")
			j += 2; // the receiving object
		else if (tok[j] == "shou" || tok[j] == "sign" || tok[j] == "tact")
			j += 1;
		else
			continue;
		j += 4; // significance, input, intensity, features
		int here = 0;
		for (int k = 0; k < 4 && j + 1 < tok.size(); k++, j += 2) {
			int chem, amount;
			if (!number(tok[j], chem) || !number(tok[j + 1], amount))
				break;
			if (chem == 37 || (chem >= 70 && chem <= 74) || chem == 79 || chem == 80)
				here += amount;
			if (amount > 0 && (chem == 194 || chem == 70))
				info.ready = true;
			// C2 poisons (heavy metals, cyanide, belladonna, geddonase,
			// glycotoxin, the toxins 234-239): food that carries them does
			// not smell like food (the game's poisonous berries give cyanide
			// with their starch, and norns starved... of ATP eating them)
			if (amount > 0 && (chem == 140 || chem == 141 || chem == 143 || chem == 144 || chem == 145 || (chem >= 234 && chem <= 239)))
				poison = true;
		}
		if (here <= 0)
			continue;
		total = std::max(total, here); // the most one bite gives
		int oldest = 255;
		for (int a : ages)
			oldest = std::min(oldest, a);
		oldestFed = std::max(oldestFed, oldest);
		int pose = -1;
		for (int c : conds)
			if (c >= 0)
				pose = c;
		if (pose < 0)
			anyFeeding = true;
		else
			info.poses.insert(pose);
		std::vector<VarTest> here_tests;
		for (auto& t : tests)
			if (t)
				here_tests.push_back(*t);
		if (here_tests.empty())
			anyUntested = true;
		else
			info.varTests.push_back(here_tests);
	}
	info.anyPose = anyFeeding || info.poses.empty();
	if (anyUntested)
		info.varTests.clear();
	if (oldestFed >= 0)
		info.maxStage = oldestFed;
	info.scent = poison ? -1.0f : std::clamp(total / 255.0f, 0.0f, 1.0f);
	static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	if (watch) {
		std::string ps;
		for (int q : info.poses)
			ps += fmt::format(" {}", q);
		fmt::print("* WATCH SCENT {} {} {} category {} edible {:.2f}{}{}\n", (int)a->family, (int)a->genus, a->species, a->category, info.scent,
			info.anyPose ? std::string("") : " in poses" + ps, info.maxStage < 255 ? fmt::format(" up to stage {}", info.maxStage) : std::string());
	}
	std::unique_lock<std::shared_mutex> lock(guard);
	return cache.emplace(sc.get(), info).first->second;
}

// The words of an object's script for one event, lower case, and only that
// script's part of a COB's text (see foodInfo)
static std::vector<std::string> scriptTokens(const script& sc) {
	std::istringstream in(sc.code);
	std::vector<std::string> tok;
	std::string t;
	while (in >> t) {
		std::transform(t.begin(), t.end(), t.begin(), [](unsigned char ch) { return std::tolower(ch); });
		tok.push_back(t);
	}
	const std::string head[4] = {std::to_string(sc.fmly), std::to_string(sc.gnus), std::to_string(sc.spcs), std::to_string(sc.scrp)};
	size_t from = std::string::npos;
	for (size_t i = 0; i + 4 < tok.size(); i++)
		if (tok[i] == "scrp" && tok[i + 1] == head[0] && tok[i + 2] == head[1] && tok[i + 3] == head[2] && tok[i + 4] == head[3])
			from = i + 5;
	if (from != std::string::npos) {
		size_t to = from;
		while (to < tok.size() && tok[to] != "scrp" && tok[to] != "iscr" && tok[to] != "rscr" && tok[to] != "endm")
			to++;
		tok = std::vector<std::string>(tok.begin() + from, tok.begin() + to);
	}
	return tok;
}

std::vector<ScriptStimulus> scriptStimuli(Agent* a, unsigned short event) {
	std::shared_ptr<script> sc = a ? a->findScript(event) : nullptr;
	if (!sc)
		return {};
	return stimuliOf(*sc);
}

static std::vector<ScriptStimulus> stimuliInTokens(const std::vector<std::string>& tok);

std::vector<ScriptStimulus> stimuliOf(const script& sc) {
	return stimuliInTokens(scriptTokens(sc));
}

std::vector<ScriptStimulus> classStimuli(int family, int genus, int species, unsigned short event) {
	if (!world.scriptorium || family < 0 || family > 255 || genus < 0 || genus > 255 || species < 0 || species > 65535)
		return {};
	std::shared_ptr<script> sc = world.scriptorium->getScript((unsigned char)family, (unsigned char)genus, (unsigned short)species, event);
	if (!sc)
		return {};
	return stimuliOf(*sc);
}

// (the Ecology Kit's Analyse page: a plant's effects are mostly in what it
// grows; Caitlin, 2026-12-10: plants "do not have effects yet". Cached by
// kind, read again when the world's scripts change in number.)
std::vector<ObjectKind> scriptProducts(int family, int genus, int species) {
	static std::map<ObjectKind, std::vector<ObjectKind>> cache;
	static size_t cachedCount = 0;
	if (!world.scriptorium)
		return {};
	size_t count = world.scriptorium->scriptCount();
	if (count != cachedCount) {
		cache.clear();
		cachedCount = count;
	}
	const ObjectKind self{family, genus, species};
	if (auto it = cache.find(self); it != cache.end())
		return it->second;
	auto number = [](const std::string& w, int& v) {
		if (w.empty() || !std::isdigit((unsigned char)w[0]))
			return false;
		v = std::atoi(w.c_str());
		return true;
	};
	std::vector<ObjectKind> out;
	world.scriptorium->forEachScript([&](const script& sc) {
		if (sc.fmly != family || sc.gnus != genus || sc.spcs != species)
			return;
		std::vector<std::string> tok = scriptTokens(sc);
		for (size_t i = 0; i < tok.size(); i++) {
			if (tok[i] != "new:")
				continue;
			// its class, set straight after it is made
			for (size_t j = i + 1; j + 4 < tok.size() && j < i + 16 && tok[j] != "new:"; j++) {
				if (tok[j] != "setv" || tok[j + 1] != "cls2")
					continue;
				ObjectKind k{};
				if (number(tok[j + 2], k.family) && number(tok[j + 3], k.genus) && number(tok[j + 4], k.species) && !(k == self) &&
					std::find(out.begin(), out.end(), k) == out.end())
					out.push_back(k);
				break;
			}
		}
	});
	std::sort(out.begin(), out.end());
	return cache[self] = out;
}

// a COB's or a file's script text, by event: every "scrp F G S E" part's
// stimuli under E, and the injection script's ("iscr") under -1
std::vector<std::pair<int, ScriptStimulus>> stimuliInText(const std::string& text) {
	// (a COB's scripts separate their commands with commas)
	std::string spaced = text;
	std::replace(spaced.begin(), spaced.end(), ',', ' ');
	std::istringstream in(spaced);
	std::vector<std::string> all;
	std::string t;
	while (in >> t) {
		std::transform(t.begin(), t.end(), t.begin(), [](unsigned char ch) { return std::tolower(ch); });
		all.push_back(t);
	}
	std::vector<std::pair<int, ScriptStimulus>> out;
	int event = -1;
	std::vector<std::string> part;
	auto flush = [&] {
		for (auto& st : stimuliInTokens(part))
			out.push_back({event, st});
		part.clear();
	};
	for (size_t i = 0; i < all.size(); i++) {
		if (all[i] == "scrp" && i + 4 < all.size()) {
			flush();
			event = std::atoi(all[i + 4].c_str());
			i += 4;
			continue;
		}
		if (all[i] == "iscr" || all[i] == "rscr") {
			flush();
			event = all[i] == "iscr" ? -1 : -2;
			continue;
		}
		part.push_back(all[i]);
	}
	flush();
	return out;
}

static std::vector<ScriptStimulus> stimuliInTokens(const std::vector<std::string>& tok) {
	std::vector<ScriptStimulus> out;
	auto number = [](const std::string& w, int& v) {
		if (w.empty() || !(std::isdigit((unsigned char)w[0]) || w[0] == '-'))
			return false;
		v = std::atoi(w.c_str());
		return true;
	};
	std::vector<int> conds; // a pose (N >= 0) or anything else (-1)
	// Whether TARG is still the object itself (OWNR), as an event script
	// starts: a STIM WRIT to TARG then goes to the object, not to a
	// creature. The game's nuts (2 25 6) send their food so ("stim writ
	// targ" in the eat script), and eating one gave the eater nothing, in
	// Creatures 2 too (its CAOS guide: "the default targ is always the
	// owner of the event script"); script-patches.txt now sends it to FROM.
	bool targSelf = true;
	static const std::set<std::string> valueBefore = {"setv", "kill", "writ", "eq", "ne", "gt", "ge", "lt", "le", "and", "or", "addv", "subv", "seta", "wrt+"};
	for (size_t i = 0; i < tok.size(); i++) {
		if (tok[i] == "targ" && i + 1 < tok.size() && !(i > 0 && valueBefore.count(tok[i - 1]))) {
			const std::string& t = tok[i + 1];
			if (t == "ownr")
				targSelf = true;
			else if (t == "from" || t == "_it_" || t == "norn" || t == "pntr" || t == "carr" || t.rfind("var", 0) == 0 || t.rfind("ov", 0) == 0 || t.rfind("obv", 0) == 0)
				targSelf = false;
			continue;
		}
		if (tok[i] == "new:" || tok[i] == "enum" || tok[i] == "esee" || tok[i] == "etch" || tok[i] == "epas" || tok[i] == "star") {
			targSelf = false;
			continue;
		}
		if (tok[i] == "next") { // (TARG is OWNR again after an enumeration)
			targSelf = true;
			continue;
		}
		if (tok[i] == "doif") {
			int n;
			conds.push_back(i + 3 < tok.size() && tok[i + 1] == "pose" && tok[i + 2] == "eq" && number(tok[i + 3], n) && n >= 0 ? n : -1);
			continue;
		}
		if (tok[i] == "else" && !conds.empty()) {
			conds.back() = -1;
			continue;
		}
		if (tok[i] == "endi" && !conds.empty()) {
			conds.pop_back();
			continue;
		}
		if (tok[i] != "stim" || i + 1 >= tok.size())
			continue;
		ScriptStimulus st;
		size_t j = i + 1;
		if (tok[j] == "writ" && j + 1 < tok.size() && tok[j + 1] == "targ" && targSelf)
			continue; // (to the object itself: no creature gets it)
		if (tok[j] == "writ")
			st.how = 'w', j += 2; // (and the receiving object)
		else if (tok[j] == "shou")
			st.how = 's', j += 1;
		else if (tok[j] == "sign")
			st.how = 'g', j += 1;
		else if (tok[j] == "tact")
			st.how = 't', j += 1;
		else
			continue;
		j += 4; // significance, input, intensity, features
		for (int k = 0; k < 4 && j + 1 < tok.size(); k++, j += 2) {
			int chem, amount;
			if (!number(tok[j], chem) || !number(tok[j + 1], amount)) {
				st.varies = true;
				continue;
			}
			if (chem <= 0 || amount == 0)
				continue;
			st.chem[st.n] = chem;
			st.amount[st.n] = amount;
			st.n++;
		}
		for (int c : conds) {
			if (c >= 0)
				st.pose = c;
			else
				st.conditional = true;
		}
		out.push_back(st);
	}
	return out;
}

// Edible scent: how nourishing an object smells. Read from the object's own
// eat script (event 12): the nutrients one bite's stimulus gives the eater
// (glucose, fatty acid, glycogen, starch, fat, protein, amino acid) plus the
// direct "Hunger Decrease" chemical, summed and scaled to 0-1; -1 if it also
// gives a poison (it smells of poison: the mind never eats it). Being read
// from the scripts, it also works for add-on objects. Cached per script.
float edibleScent(Agent* a) {
	return foodInfo(a).scent;
}

bool foodNeedsNoDigesting(Agent* a) {
	return foodInfo(a).ready;
}

int foodMaxStage(Agent* a) {
	return foodInfo(a).maxStage;
}

// Edible scent as the object is now (2026-11-14: of 1,767 meals in 51
// minutes 489 fed). C2 marks what creatures may do to an object with BHVR's
// touch value, and food that cannot be eaten (a tomato core or nut shell
// left after eating, rotting fruit, our fruit still on the bush) has no eat
// bit (64); and many C2 foods' eat scripts feed only in some poses (a
// tomato or nut only fresh, poses 0-1: a ripening nut, poses 2-3, still has
// the eat bit and gives nothing). Their scripts still name nourishing
// chemicals, so creatures went on "eating" them. Such food neither smells
// of food nor looks like it.
float edibleNow(Agent* a) {
	const FoodInfo& info = foodInfo(a);
	float scent = info.scent;
	// (developer aid: OPENC2E_IGNORE_TOUCH=1 turns this off, for comparison)
	static const bool ignore = devenv("OPENC2E_IGNORE_TOUCH") != nullptr;
	if (scent <= 0.0f || ignore || engine.version > 2)
		return scent;
	if (a->c2touch >= 0 && !(a->c2touch & 64))
		return 0.0f;
	if (!info.anyPose)
		if (auto* sp = dynamic_cast<SpritePart*>(a->part(0)); sp && !info.poses.count((int)sp->getPose()))
			return 0.0f;
	// (developer aid: OPENC2E_IGNORE_FOOD_VARS=1 smells food whatever its
	// variables, as before 2026-12-02, for comparison)
	static const bool ignoreVars = devenv("OPENC2E_IGNORE_FOOD_VARS") != nullptr;
	if (!info.varTests.empty() && !ignoreVars) {
		bool feeds = false;
		for (auto& set : info.varTests)
			if (std::all_of(set.begin(), set.end(), [&](const VarTest& t) { return t.holds(a); }))
				feeds = true;
		if (!feeds)
			return 0.0f;
	}
	return scent;
}


bool genomeDigests(const genomeFile& g, int chemical, bool female) {
	if (chemical <= 0 || chemical > 255)
		return false;
	auto forThem = [female](const gene& x) {
		return !x.header.flags.notexpressed && !(female && x.header.flags.maleonly) && !(!female && x.header.flags.femaleonly);
	};
	// A chemical whose half-life is 0 is gone the moment it arrives, before
	// any reaction can use it (a Kai hybrid can carry the Tummy's reaction
	// with the other parent's half-lives, which have Milk at 0). The last
	// half-life gene is the one a creature uses (oldCreature::addGene).
	const bioHalfLivesGene* halves = nullptr;
	for (auto& gp : g.genes)
		if (auto* h = dynamic_cast<const bioHalfLivesGene*>(gp.get()); h && forThem(*h))
			halves = h;
	if (halves && halves->halflives[chemical] == 0)
		return false;
	for (auto& gp : g.genes) {
		auto* r = dynamic_cast<const bioReactionGene*>(gp.get());
		if (!r || !forThem(*r))
			continue;
		// (the first two are what it takes in, the last two what it makes;
		// an amount of 0 counts as 1, as the reactions run them)
		for (int k = 0; k < 2; k++)
			if (r->reactant[k] == chemical)
				return true;
	}
	return false;
}
