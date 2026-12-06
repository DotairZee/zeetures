/*
 *  HandMovable.cpp
 *  openc2e
 *
 *  Preferences > "Make all stationary objects movable" (see HandMovable.h).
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

#include "HandMovable.h"

#include "Agent.h"
#include "CompoundAgent.h"
#include "SimpleAgent.h"
#include "Engine.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h" // (readPlayerSetting)

#include <cmath>
#include <fmt/core.h>
#include <ostream>
#include <set>
#include <typeinfo>
#include <vector>

namespace HandMovable {

// The fixed objects the setting frees, sorted from every object in a C2 world
// with the Additions and Old Albia open (a dump of 2026-12-05: every class
// the hand could not pick up, seen in the game). Each keeps no place of its
// own in its scripts (they work from where the object is), so it works
// wherever it is put.
//
// Not here, and so never moved: vehicles (the boats, submarine and dinghy,
// 3 1, 3 6; the lifts, 3 2; Old Albia's cable car, lifts, boat, submarine,
// cart and rafts), every caller and lift button (2 2), teleporters (3 8, and
// the gene lab's egg teleporter 3 10 13), and scenery: family 1, the world's
// overlays and effects (2 3: waterfalls, waves, flames, lamps, signs; our
// walkways, rails and bridges), Old Albia's pictures (2 21), invisible
// helpers (2 1, 2 14), doors and hatches (2 9 7, 8, 10, 21, 22, 211), the
// spider's web (2 3 19), creatures, critters and eggs. The owner's choices
// (2026-12-05) for those that were in doubt: plants stay where they grow
// (C2's flowers, tomato and nut plants, death caps, puffballs, the Venus
// flytrap, aubergines, the mushroom pot plant; Old Albia's herbs and weeds),
// as do the gene lab's splicer (3 10 1-7, its console 2 2 21) and the
// domed lab's power switch and screens (3 10 8-11), built into the labs, the
// wind socks (2 9 6) and the stone head (2 9 31); the ant nest, the
// beehives, the doghouse and the add-ons' own fixed objects move.
struct Kind {
	int family, genus, from, to; // species from..to
};
static const Kind kinds[] = {
	// Creatures 2's own
	{3, 3, 1, 2}, // the two computers (they teach words)
	{3, 7, 1, 1}, // the incubator
	{3, 4, 1, 4}, // the clock, the calendar, the chimes, the horn
	{2, 7, 1, 2}, // the drinking fountain, the water pumps
	{2, 8, 1, 1}, // the cheese machine
	{2, 9, 1, 1}, // the launchers (carrots, tomatoes, ...)
	{2, 9, 3, 3},
	{2, 9, 5, 5},
	{2, 9, 23, 23},
	{2, 9, 13, 13}, // the fishing rod (its line with it, below)
	{2, 13, 8, 8}, // the punch ball
	{2, 13, 15, 16}, // the triangle, the drums
	{2, 16, 1, 1}, // the ant nest (its ants find it by kind, wherever it is)
	{2, 9, 11, 11}, // the doghouse (two pieces: the house, and its front post)
	{3, 10, 12, 12}, // the medicine maker (its tap and button with it)
	// Zeetures's own (additions)
	{2, 8, 200, 200}, // the medicine cabinet (medicine-cabinet.cos)
	{2, 3, 236, 236}, // the lab-treat dispenser (labtreat.cos)
	{2, 3, 254, 254}, // the memorial stone (memorial.cos)
	{2, 25, 16, 16}, // the cave fungus's mushroom patches (incubator-mushrooms.cos)
	// Old Albia's (c1-machines.txt, c1-food.txt, c1-toys.txt, c1-incubator.txt)
	{3, 3, 401, 401}, // the computer
	{3, 4, 402, 402}, // the slide projector (its picture with it, below)
	{2, 13, 403, 403}, // the party cannon
	{3, 7, 160, 160}, // the incubator
	{2, 8, 408, 409}, // the tap, the food dispenser
	{2, 9, 438, 442}, // the harp, drum, trumpet, barrel organ, the jukebox (by its record)
	{2, 12, 429, 431}, // the stove, the shower, the cuckoo clocks
	{2, 13, 434, 434}, // the radio
	{2, 16, 407, 407}, // the beehives (their bees keep to their own patches)
	{2, 20, 428, 428}, // the fishbowl
};

// Pieces that go with an object (separate objects that are parts of one
// machine): the nearest of each kind moves with it.
struct Piece {
	int f, g, s; // the object
	int pf, pg, ps; // its piece
};
static const Piece pieces[] = {
	{3, 4, 402, 2, 21, 213}, // Old Albia's projector: the owner's portrait on its screen
	{3, 10, 12, 2, 1, 49}, // the medicine maker: its tap
	{3, 10, 12, 2, 1, 50}, // and its button
	{2, 9, 13, 2, 9, 14}, // the fishing rod: its line
	{2, 9, 442, 2, 21, 209}, // Old Albia's jukebox: its record (the hand's grip) and the jukebox
	{2, 9, 11, 2, 9, 11}, // the doghouse: its other piece (the house, or its front post)
};
static const float pieceReach = 600; // how far a piece may be from its object

static int s_on = -1; // (-1: not read yet)

bool on() {
	if (s_on < 0) {
		if (const char* e = devenv("OPENC2E_MOVABLE_OBJECTS")) // developer aid: 1 on, 0 off
			s_on = std::string(e) == "1" ? 1 : 0;
		else
			s_on = readPlayerSetting("movable-objects") == "1" ? 1 : 0;
	}
	return s_on == 1;
}

void setOn(bool o) {
	s_on = o ? 1 : 0;
	writePlayerSetting("movable-objects", o ? "1" : "0");
}

// An add-on's object (put in with the Agent Injector, or made by one) that
// the hand cannot pick up is one of its fixed objects, unless it is a
// vehicle or lift, a caller or button (2 2), a teleporter (3 8), scenery
// (family 1, 2 21) or an invisible helper (2 1), a plant (2 4, 2 15, 2 24,
// 2 25), an egg (2 5) or a critter (2 17 to 2 20).
static bool addOnFixed(const Agent* a) {
	if (a->injectedFrom.empty() || (a->family != 2 && a->family != 3))
		return false;
	const std::type_info& t = typeid(*a);
	if (t != typeid(SimpleAgent) && t != typeid(CompoundAgent))
		return false;
	const int g = a->genus;
	if (a->family == 3)
		return g != 8;
	return g != 1 && g != 2 && g != 4 && g != 5 && g != 15 && !(g >= 17 && g <= 21) && g != 24 && g != 25;
}

bool stationary(const Agent* a) {
	if (!a || engine.version != 2 || a->family == 4)
		return false;
	for (auto& k : kinds)
		if (a->family == k.family && a->genus == k.genus && (int)a->species >= k.from && (int)a->species <= k.to)
			return true;
	return addOnFixed(a);
}

bool movable(const Agent* a) {
	return on() && stationary(a);
}

// ---- holding one

struct Held {
	AgentRef agent;
	float x = 0, y = 0; // where it was when taken
	float ox = 0, oy = 0; // from its object (a piece), or from the hand (the object)
};
static Held s_held;
static std::vector<Held> s_pieces;

static void record(Agent* a, float fromx, float fromy);

void grip(Agent* hand, Agent* a) {
	if (!hand || !a)
		return;
	s_held = Held{AgentRef(a), a->x, a->y, a->x - hand->x, a->y - hand->y};
	s_pieces.clear();
	float cx = a->x + a->getWidth() / 2.0f, cy = a->y + a->getHeight() / 2.0f;
	for (auto& p : pieces) {
		if (a->family != p.f || a->genus != p.g || (int)a->species != p.s)
			continue;
		Agent* best = nullptr;
		float bestd = pieceReach * pieceReach;
		for (auto& o : world.agents) {
			if (!o || o->isDying() || o.get() == a || o->family != p.pf || o->genus != p.pg || (int)o->species != p.ps || o->carriedby)
				continue;
			float dx = o->x + o->getWidth() / 2.0f - cx, dy = o->y + o->getHeight() / 2.0f - cy;
			if (dx * dx + dy * dy < bestd) {
				bestd = dx * dx + dy * dy;
				best = o.get();
			}
		}
		if (best)
			s_pieces.push_back(Held{AgentRef(best), best->x, best->y, best->x - a->x, best->y - a->y});
	}
}

bool gripped(const Agent* a) {
	return a && s_held.agent && s_held.agent.get() == a;
}

static void placePieces(Agent* a) {
	for (auto& p : s_pieces)
		if (p.agent && !p.agent->isDying())
			p.agent->moveTo(a->x + p.ox, a->y + p.oy, true);
}

void follow(Agent* hand, Agent* a) {
	if (!gripped(a))
		return;
	a->moveTo(hand->x + s_held.ox, hand->y + s_held.oy, true);
	placePieces(a);
}

void letGo(Agent* a) {
	if (!gripped(a))
		return;
	placePieces(a);
	record(a, s_held.x, s_held.y);
	for (auto& p : s_pieces)
		if (p.agent && !p.agent->isDying())
			record(p.agent.get(), p.x, p.y);
	fmt::print("* The hand moved {} from {:.0f},{:.0f} to {:.0f},{:.0f}{}\n", a->identify(), s_held.x, s_held.y, a->x, a->y,
		s_pieces.empty() ? "" : fmt::format(" with {} piece(s)", s_pieces.size()));
	s_held = Held();
	s_pieces.clear();
}

// ---- the moves, for the world's save

struct Move {
	int f = 0, g = 0, s = 0;
	float hx = 0, hy = 0; // its place before the hand first moved it
	float x = 0, y = 0; // where the hand left it
	AgentRef who; // the object, once known in this session
};
static std::vector<Move> s_moves;

static void record(Agent* a, float fromx, float fromy) {
	for (auto& m : s_moves)
		if (m.who && m.who.get() == a) {
			m.x = a->x;
			m.y = a->y;
			return;
		}
	Move m;
	m.f = a->family;
	m.g = a->genus;
	m.s = a->species;
	m.hx = fromx;
	m.hy = fromy;
	m.x = a->x;
	m.y = a->y;
	m.who = AgentRef(a);
	s_moves.push_back(m);
}

void reset() {
	s_on = -1; // (each world keeps its own setting: read again from the next world's)
	s_moves.clear();
	s_held = Held();
	s_pieces.clear();
}

void save(std::ostream& out) {
	for (auto& m : s_moves) {
		// (gone since: eaten, taken away; one never found again at a load is
		// kept, for a later load that has it, e.g. with Old Albia open)
		if (m.who && m.who->isDying())
			continue;
		Agent* a = m.who ? m.who.get() : nullptr;
		out << fmt::format("handmoved {} {} {} {} {} {} {}\n", m.f, m.g, m.s, m.hx, m.hy, a ? a->x : m.x, a ? a->y : m.y);
	}
}

void readLine(const std::string& key, std::istringstream& l) {
	if (key != "handmoved")
		return;
	Move m;
	if (l >> m.f >> m.g >> m.s >> m.hx >> m.hy >> m.x >> m.y)
		s_moves.push_back(m);
}

void afterAdditions() {
	if (s_moves.empty() || engine.version != 2)
		return;
	std::set<Agent*> claimed;
	auto near = [](Agent* a, float x, float y) { return std::fabs(a->x - x) < 2.0f && std::fabs(a->y - y) < 2.0f; };
	int put = 0;
	for (int pass = 0; pass < 2; pass++) // (first those already where the hand left them)
		for (auto& m : s_moves) {
			if (m.who)
				continue;
			for (auto& o : world.agents) {
				Agent* a = o.get();
				if (!a || a->isDying() || claimed.count(a) || a->family != m.f || a->genus != m.g || (int)a->species != m.s || a->carriedby)
					continue;
				if (pass == 0 ? !near(a, m.x, m.y) : !near(a, m.hx, m.hy))
					continue;
				claimed.insert(a);
				m.who = AgentRef(a);
				if (pass == 1) {
					a->moveTo(m.x, m.y);
					put++;
				}
				break;
			}
		}
	if (put)
		fmt::print("* Objects the hand had moved put back where it left them: {}\n", put);
}

} // namespace HandMovable
