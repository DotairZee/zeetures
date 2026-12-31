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
#include "Map.h"
#include "ObjectLocks.h"
#include "PointerAgent.h" // (SettleWhereLetGo)
#include "Room.h"
#include "World.h"
#include "caosValue.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h" // (readPlayerSetting)

#include <algorithm>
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
// wind socks (2 9 6), the stone head (2 9 31) and the fishing rod (2 9 13,
// its line 2 9 14); the ant nest, the
// beehives, the doghouse and the add-ons' own fixed objects move.
//
// A tester's review (2026-12-06, the owner agreeing): what moves is what is
// of use and what a creature knows as a thing to deal with, not what is
// drawn as part of the scenery. So the game's water pumps (2 7 2: a spout
// drawn into the wall over its pool) stay where they are, while the
// drinking fountain (2 7 1), which stands on its own, moves. And our own
// potted fruit bushes (2 4 141 with OV05 = 1, food.cos), standing in pots
// rather than rooted in the ground, move; the bushes growing in the earth
// stay.
//
// A playtester (2026-12-10): Old Albia's stove (2 12 429) is only the
// fire door of the furnace drawn in its kitchen wall, and its shower (2 12
// 430) only the pull cord and spray of the cubicle drawn in the rock;
// moved, each left its furnace or cubicle behind. They are scenery now.
struct Kind {
	int family, genus, from, to; // species from..to
};
static const Kind kinds[] = {
	// Creatures 2's own
	{3, 3, 1, 2}, // the two computers (they teach words)
	{3, 7, 1, 1}, // the incubator
	{3, 4, 1, 4}, // the clock, the calendar, the chimes, the horn
	{2, 7, 1, 1}, // the drinking fountain (not the water pumps, 2 7 2: see above)
	{2, 8, 1, 1}, // the cheese machine
	{2, 9, 1, 1}, // the launchers (carrots, tomatoes, ...)
	{2, 9, 3, 3},
	{2, 9, 5, 5},
	{2, 9, 23, 23},
	{2, 13, 8, 8}, // the punch ball
	{2, 13, 15, 16}, // the triangle, the drums
	{2, 16, 1, 1}, // the ant nest (its ants find it by kind, wherever it is)
	{2, 9, 11, 11}, // the doghouse (two pieces: the house, and its front post)
	{3, 10, 12, 12}, // the medicine maker (its tap and button with it)
	// Zeetures's own (additions)
	{2, 8, 200, 200}, // the medicine cabinet (medicine-cabinet.cos)
	{2, 8, 480, 480}, // the Baby's Milk vendor, once put somewhere (milk-vendor.cos)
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
	{2, 12, 431, 431}, // the cuckoo clocks (not the stove's fire door or the shower: see above)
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
	{2, 9, 442, 2, 21, 209}, // Old Albia's jukebox: its record (the hand's grip) and the jukebox
	{2, 9, 11, 2, 9, 11}, // the doghouse: its other piece (the house, or its front post)
	// the cheese machine: the hopper on its top that turns as it makes cheese
	// (its scripts find it by touch, ETCH 2 1 23: left behind, it hung in
	// the air where the machine had been; a playtester, 2026-12-10)
	{2, 8, 1, 2, 1, 23},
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
	if (ObjectLocks::isDoor(a)) // (it joins its own two rooms, and no others)
		return false;
	const int g = a->genus;
	if (a->family == 3)
		return g != 8;
	return g != 1 && g != 2 && g != 4 && g != 5 && g != 15 && !(g >= 17 && g <= 21) && g != 24 && g != 25;
}

// one of our fruit bushes standing in a pot (food.cos: 2 4 141, OV05 = 1)
static bool pottedBush(const Agent* a) {
	return a->family == 2 && a->genus == 4 && a->species == 141 && a->var[5].hasInt() && a->var[5].getInt() == 1;
}
bool stationary(const Agent* a) {
	if (!a || engine.version != 2 || a->family == 4)
		return false;
	if (pottedBush(a))
		return true;
	for (auto& k : kinds)
		if (a->family == k.family && a->genus == k.genus && (int)a->species >= k.from && (int)a->species <= k.to)
			return true;
	return addOnFixed(a);
}

bool movable(const Agent* a) {
	return on() && stationary(a) && !locked(a); // (a locked one shows the layer tools instead)
}

// ---- holding one

struct Held {
	AgentRef agent;
	float x = 0, y = 0; // where it was when taken
	float ox = 0, oy = 0; // from its object (a piece), or from the hand (the object)
};
static Held s_held;
static std::vector<Held> s_pieces;

// the pieces that go with a (the nearest of each kind)
static std::vector<Agent*> piecesOf(Agent* a) {
	std::vector<Agent*> out;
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
			out.push_back(best);
	}
	return out;
}

static AgentRef s_tools; // the object the layer tools are shown for

void grip(Agent* hand, Agent* a) {
	if (!hand || !a)
		return;
	s_held = Held{AgentRef(a), a->x, a->y, a->x - hand->x, a->y - hand->y};
	s_pieces.clear();
	for (Agent* best : piecesOf(a))
		s_pieces.push_back(Held{AgentRef(best), best->x, best->y, best->x - a->x, best->y - a->y});
	s_tools = AgentRef(a); // (picked up: the layer tools show)
}

bool gripped(const Agent* a) {
	return a && s_held.agent && s_held.agent.get() == a;
}

static bool homeOf(Agent* a, float& x, float& y); // (below)

float restDepth(Agent* a) {
	float hx, hy;
	if (!a || !world.map || !homeOf(a, hx, hy))
		return 0;
	const float cx = hx + a->getWidth() / 2.0f, bottom = hy + a->getHeight();
	std::shared_ptr<Room> r = world.map->roomAt(cx, bottom - 1);
	if (!r || r->floorpoints.empty())
		return 0;
	const float d = bottom - r->floorYatX(cx);
	return d > 0 && d <= 20 ? d : 0;
}

bool nearHome(Agent* a, float& x, float& y) {
	if (!a || !homeOf(a, x, y))
		return false;
	return std::fabs(a->x - x) <= 24.0f && std::fabs(a->y - y) <= 24.0f;
}

static void placePieces(Agent* a) {
	for (auto& p : s_pieces)
		if (p.agent && !p.agent->isDying()) {
			p.agent->moveTo(a->x + p.ox, a->y + p.oy, true);
			// (at rest there, with its object: the doghouse's post, which has
			// physics, is not to fall on its own)
			p.agent->velx = p.agent->vely = 0;
			p.agent->falling = false;
		}
}

void follow(Agent* hand, Agent* a) {
	if (!gripped(a))
		return;
	a->moveTo(hand->x + s_held.ox, hand->y + s_held.oy, true);
	placePieces(a);
}

// ---- the objects the hand has changed, and the changes (undo and redo)
//
// s_moves is every object the hand has ever changed in this world, in a
// fixed order (an object keeps its place in the list, even when it is back
// home), so the history can name objects by their place in it, in the save
// too. s_history is every change in order (a move, with the pieces that went
// with it; a click of the layer tools; Put All Back), as long as the world
// lasts; s_now of them are done, and those after it can be redone until a
// new change is made (then they are dropped, as in a word processor).

// how an object stands: its place, its plane, and the layer tools' switches
struct Look {
	float x = 0, y = 0;
	int plane = -1; // (-1: not known; left as it is)
	bool locked = false; // the hand cannot pick it up ("Lock position")
	bool stays = false; // let go, it stays where it is ("Gravity toggle" off)
};

static bool same(float a, float b) {
	return std::fabs(a - b) < 0.5f;
}

static bool samePlace(const Look& a, const Look& b) {
	return same(a.x, b.x) && same(a.y, b.y) && (a.plane < 0 || b.plane < 0 || a.plane == b.plane);
}

struct Move {
	int f = 0, g = 0, s = 0;
	Look home; // its place and plane before the hand first changed it
	Look now; // as it is (or was, when last in the world)
	AgentRef who; // the object, once known in this session
	bool pending = false; // to be as target when next in the world
	Look target;
	bool hasAccg = false; // while it stays where it is let go, its own
	float accg = 0; // gravity is kept here (and its gravity is 0)
};
static std::vector<Move> s_moves;

struct Change {
	int obj; // its place in s_moves
	Look before, after;
};
struct Action {
	std::vector<Change> changes;
};
static std::vector<Action> s_history;
static size_t s_now = 0;

static Move* moveOf(const Agent* a) {
	if (!a)
		return nullptr;
	for (auto& m : s_moves)
		if (m.who && m.who.get() == a)
			return &m;
	return nullptr;
}

// where a stood before the hand first moved it (where it was taken from,
// while the hand holds it for the first time; where it is, if never moved)
static bool homeOf(Agent* a, float& x, float& y) {
	if (const Move* m = moveOf(a)) {
		x = m->home.x;
		y = m->home.y;
	} else if (gripped(a)) {
		x = s_held.x;
		y = s_held.y;
	} else {
		// none: the hand carried it without its grip (an add-on's object
		// its own script let the hand pick up, as the injector's "Into the
		// hand" does). Taking where it is now for its home, every place it
		// was let go was "back where it stood", so it stayed there in the
		// air (Caitlin, 2026-12-11: the electric gate, the milk vendor).
		x = a->x;
		y = a->y;
		return false;
	}
	return true;
}

// its place in s_moves (made, with home where it stands, if new)
static int entryFor(Agent* a, float homex, float homey) {
	for (size_t i = 0; i < s_moves.size(); i++)
		if (s_moves[i].who && s_moves[i].who.get() == a)
			return (int)i;
	Move m;
	m.f = a->family;
	m.g = a->genus;
	m.s = a->species;
	m.home.x = homex;
	m.home.y = homey;
	m.home.plane = (int)a->zorder;
	m.now = m.home;
	m.who = AgentRef(a);
	s_moves.push_back(m);
	return (int)s_moves.size() - 1;
}

// how it stands now
static Look lookOf(const Move& m) {
	Look l = m.pending ? m.target : m.now;
	if (!m.pending && m.who && !m.who->isDying()) {
		l.x = m.who->x;
		l.y = m.who->y;
		l.plane = (int)m.who->zorder;
	}
	return l;
}

static void push(Action act) {
	if (act.changes.empty())
		return;
	s_history.resize(s_now); // (what could be redone is gone)
	s_history.push_back(std::move(act));
	s_now = s_history.size();
}

// staying where it is let go: no gravity (its own kept, for when it falls
// again), and no speed
static void setStays(Agent* a, Move& m, bool stays) {
	if (stays) {
		if (!m.hasAccg) {
			m.accg = a->accg;
			m.hasAccg = true;
		}
		a->accg = 0;
		a->velx = a->vely = 0;
	} else if (m.hasAccg) {
		a->accg = m.accg;
		m.hasAccg = false;
	}
}

static void applyTo(Agent* a, Move& m, const Look& l) {
	a->moveTo(l.x, l.y, true);
	if (l.plane >= 0 && (int)a->zorder != l.plane)
		a->setZOrder((unsigned int)l.plane);
	setStays(a, m, l.stays);
	m.now = l;
	m.now.plane = (int)a->zorder;
	m.pending = false;
}

// an object to how it stood, now if it is in the world, or when it next is
static void apply(Move& m, const Look& l) {
	if (m.who && !m.who->isDying())
		applyTo(m.who.get(), m, l);
	else if (!m.who) {
		m.pending = true;
		m.target = l;
	}
}

void letGo(Agent* a) {
	if (!gripped(a))
		return;
	placePieces(a);
	Action act;
	auto change = [&](Agent* o, float fromx, float fromy) {
		int i = entryFor(o, fromx, fromy);
		Move& m = s_moves[i];
		Look before = m.now;
		before.x = fromx;
		before.y = fromy;
		before.plane = (int)o->zorder;
		Look after = before;
		after.x = o->x;
		after.y = o->y;
		m.now = after;
		m.pending = false;
		if (after.stays)
			o->velx = o->vely = 0;
		if (!same(fromx, o->x) || !same(fromy, o->y))
			act.changes.push_back(Change{i, before, after});
	};
	change(a, s_held.x, s_held.y);
	for (auto& p : s_pieces)
		if (p.agent && !p.agent->isDying())
			change(p.agent.get(), p.x, p.y);
	push(std::move(act));
	fmt::print("* The hand moved {} from {:.0f},{:.0f} to {:.0f},{:.0f}{}\n", a->identify(), s_held.x, s_held.y, a->x, a->y,
		s_pieces.empty() ? "" : fmt::format(" with {} piece(s)", s_pieces.size()));
	s_held = Held();
	s_pieces.clear();
}

void reset() {
	s_on = -1; // (each world keeps its own setting: read again from the next world's)
	s_moves.clear();
	s_history.clear();
	s_now = 0;
	s_held = Held();
	s_pieces.clear();
	s_tools.clear();
}

// ---- the world's save

static int flagsOf(const Look& l) {
	return (l.locked ? 1 : 0) | (l.stays ? 2 : 0);
}

static void setFlags(Look& l, int f) {
	l.locked = f & 1;
	l.stays = f & 2;
}

void shiftBelow(float y0, float dy) {
	auto shift = [&](Look& l) {
		if (l.y >= y0)
			l.y += dy;
	};
	for (auto& m : s_moves) {
		shift(m.home);
		shift(m.now);
		shift(m.target);
	}
	for (auto& a : s_history)
		for (auto& c : a.changes) {
			shift(c.before);
			shift(c.after);
		}
}

void save(std::ostream& out) {
	// (an object gone since, eaten or taken away, is left out, and so are
	// its changes; one not found at a load, e.g. Old Albia's with the layer
	// shut, is kept for a later load that has it)
	std::vector<int> renum(s_moves.size(), -1);
	int n = 0;
	for (size_t i = 0; i < s_moves.size(); i++) {
		const Move& m = s_moves[i];
		if (m.who && m.who->isDying())
			continue;
		renum[i] = n++;
		Look now = m.now;
		if (m.who) {
			now.x = m.who->x;
			now.y = m.who->y;
			now.plane = (int)m.who->zorder;
		}
		// handmoved F G S HOMEX HOMEY X Y, then: hp HOMEPLANE, p PLANE,
		// lock, stay, accg ITSGRAVITY, to X Y P FLAGS (when next in the world)
		out << fmt::format("handmoved {} {} {} {} {} {} {} hp {} p {}", m.f, m.g, m.s, m.home.x, m.home.y, now.x, now.y, m.home.plane, now.plane);
		if (now.locked)
			out << " lock";
		if (now.stays)
			out << " stay";
		if (m.hasAccg)
			out << fmt::format(" accg {}", m.accg);
		if (m.pending)
			out << fmt::format(" to {} {} {} {}", m.target.x, m.target.y, m.target.plane, flagsOf(m.target));
		out << "\n";
	}
	// handaction COUNT, then for each object changed: its number, and how it
	// stood before and after (X Y PLANE FLAGS each)
	size_t now = 0;
	for (size_t k = 0; k < s_history.size(); k++) {
		std::string line;
		int kept = 0;
		for (auto& c : s_history[k].changes)
			if (c.obj >= 0 && c.obj < (int)renum.size() && renum[c.obj] >= 0) {
				line += fmt::format(" {} {} {} {} {} {} {} {} {}", renum[c.obj], c.before.x, c.before.y, c.before.plane, flagsOf(c.before),
					c.after.x, c.after.y, c.after.plane, flagsOf(c.after));
				kept++;
			}
		if (!kept)
			continue;
		out << "handaction " << kept << line << "\n";
		if (k < s_now)
			now++;
	}
	out << "handnow " << now << "\n";
}

void readLine(const std::string& key, std::istringstream& l) {
	if (key == "handmoved") {
		Move m;
		if (l >> m.f >> m.g >> m.s >> m.home.x >> m.home.y >> m.now.x >> m.now.y) {
			std::string w;
			while (l >> w) {
				if (w == "hp")
					l >> m.home.plane;
				else if (w == "p")
					l >> m.now.plane;
				else if (w == "lock")
					m.now.locked = true;
				else if (w == "stay")
					m.now.stays = true;
				else if (w == "accg") {
					if (l >> m.accg)
						m.hasAccg = true;
				} else if (w == "to") {
					int f = 0;
					if (l >> m.target.x >> m.target.y >> m.target.plane >> f) {
						setFlags(m.target, f);
						m.pending = true;
					}
				}
			}
			// Objects the game itself has since moved to a new home (owner,
			// 2026-12-19: the medicine cabinet to the arcade beside the
			// punching bag, the bag left to the pillar; "only change those in
			// any player's current world if they have not themselves moved
			// them elsewhere"): one the hand moved keeps the place it was put,
			// and its home, where Put All Back sends it, and where it is found
			// once the Additions make it again, is the new one.
			static const struct {
				int f, g, s;
				float fromx, fromy, tox, toy;
			} rehomed[] = {
				{2, 8, 200, 4856, 743, 4404, 1052}, // the medicine cabinet (medicine-cabinet.cos)
				{2, 13, 8, 4349, 1084, 4272, 1084}, // the punching bag (arcade-swap.cos)
			};
			for (auto& r : rehomed)
				if (m.f == r.f && m.g == r.g && m.s == r.s && std::fabs(m.home.x - r.fromx) < 2.0f && std::fabs(m.home.y - r.fromy) < 2.0f) {
					auto at = [&](auto& look) { return std::fabs(look.x - r.fromx) < 2.0f && std::fabs(look.y - r.fromy) < 2.0f; };
					if (at(m.now))
						m.now.x = r.tox, m.now.y = r.toy;
					if (m.pending && at(m.target))
						m.target.x = r.tox, m.target.y = r.toy;
					m.home.x = r.tox, m.home.y = r.toy;
				}
			s_moves.push_back(m);
		}
	} else if (key == "handaction") {
		int count = 0;
		Action act;
		if (l >> count)
			for (int k = 0; k < count; k++) {
				Change c;
				int bf = 0, af = 0;
				if (!(l >> c.obj >> c.before.x >> c.before.y >> c.before.plane >> bf >> c.after.x >> c.after.y >> c.after.plane >> af))
					break;
				setFlags(c.before, bf);
				setFlags(c.after, af);
				act.changes.push_back(c);
			}
		s_history.push_back(std::move(act));
		s_now = s_history.size(); // (until handnow says otherwise)
	} else if (key == "handnow") {
		size_t now = 0;
		if (l >> now)
			s_now = std::min(now, s_history.size());
	}
}

void afterAdditions() {
	// (a history naming objects the save does not have is dropped)
	for (auto& act : s_history)
		act.changes.erase(std::remove_if(act.changes.begin(), act.changes.end(), [](const Change& c) { return c.obj < 0 || c.obj >= (int)s_moves.size(); }), act.changes.end());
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
				if (pass == 0 ? !near(a, m.now.x, m.now.y) : !near(a, m.home.x, m.home.y))
					continue;
				claimed.insert(a);
				m.who = AgentRef(a);
				if (m.pending) // (undone, redone or put back while it was not in the world)
					apply(m, m.target);
				else {
					// (its plane and switches, and, made again at its home, its place)
					if (pass == 1 && !samePlace(m.now, m.home))
						put++;
					applyTo(a, m, m.now);
				}
				break;
			}
		}
	if (put)
		fmt::print("* Objects the hand had moved put back where it left them: {}\n", put);
}

bool holding() {
	return s_held.agent && !s_held.agent->isDying();
}

static bool away(const Move& m) {
	if (m.who && m.who->isDying())
		return false;
	return !samePlace(lookOf(m), m.home);
}

int movedCount() {
	int n = 0;
	for (auto& m : s_moves)
		if (away(m))
			n++;
	return n;
}

int putAllBack() {
	if (holding())
		return 0;
	Action act;
	int now = 0;
	for (size_t i = 0; i < s_moves.size(); i++) {
		Move& m = s_moves[i];
		if (!away(m))
			continue;
		Look before = lookOf(m), after = before;
		after.x = m.home.x;
		after.y = m.home.y;
		after.plane = m.home.plane;
		act.changes.push_back(Change{(int)i, before, after});
		if (m.who)
			now++;
		apply(m, after);
	}
	if (act.changes.empty())
		return 0;
	push(std::move(act));
	fmt::print("* Put All Back: {} object(s) the hand had moved went back to their places\n", now);
	return now;
}

bool canUndo() {
	return s_now > 0 && !holding();
}

bool canRedo() {
	return s_now < s_history.size() && !holding();
}

bool undo() {
	if (!canUndo())
		return false;
	Action& act = s_history[--s_now];
	// (redo puts each back where it came to rest, not where it was let go:
	// an object that falls drops to the floor after the hand lets it go)
	for (auto& c : act.changes)
		if (Move& m = s_moves[c.obj]; m.who && !m.who->isDying()) {
			c.after.x = m.who->x;
			c.after.y = m.who->y;
		}
	for (auto c = act.changes.rbegin(); c != act.changes.rend(); ++c)
		apply(s_moves[c->obj], c->before);
	fmt::print("* Undo object change: {} object(s)\n", act.changes.size());
	return true;
}

bool redo() {
	if (!canRedo())
		return false;
	const Action& act = s_history[s_now++];
	for (auto& c : act.changes)
		apply(s_moves[c.obj], c.after);
	fmt::print("* Redo object change: {} object(s)\n", act.changes.size());
	return true;
}

// ---- the layer tools (LayerTools.h)

bool locked(const Agent* a) {
	const Move* m = moveOf(a);
	return m && m->now.locked;
}

bool staysPut(const Agent* a) {
	const Move* m = moveOf(a);
	return m && m->now.stays;
}

Agent* lockedAt(float x, float y) {
	if (!on())
		return nullptr;
	Agent* best = nullptr;
	for (auto& m : s_moves) {
		if (!m.now.locked || !m.who || m.who->isDying())
			continue;
		Agent* a = m.who.get();
		if (x < a->x || y < a->y || x >= a->x + a->getWidth() || y >= a->y + a->getHeight())
			continue;
		if (!best || a->getZOrder() > best->getZOrder())
			best = a;
	}
	return best;
}

Agent* toolsFor() {
	if (!on() || !s_tools || s_tools->isDying())
		return nullptr;
	return s_tools.get();
}

void showTools(Agent* a) {
	s_tools = AgentRef(a);
}

void hideTools() {
	s_tools.clear();
}

// one click of the tools: the object and its pieces, changed by change(look,
// the object's own look before), as one change in the history
template <typename F>
static void toolChange(const char* what, F change) {
	Agent* a = toolsFor();
	if (!a || holding())
		return;
	std::vector<Agent*> all{a};
	for (Agent* p : piecesOf(a))
		all.push_back(p);
	int first = entryFor(a, a->x, a->y);
	const Look main = lookOf(s_moves[first]);
	Action act;
	for (Agent* o : all) {
		int i = entryFor(o, o->x, o->y);
		Move& m = s_moves[i];
		Look before = lookOf(m), after = before;
		change(after, main);
		if (samePlace(before, after) && before.locked == after.locked && before.stays == after.stays)
			continue;
		applyTo(o, m, after);
		act.changes.push_back(Change{i, before, m.now});
	}
	// gravity on again: it falls where it is, and its pieces with it
	if (main.stays && !s_moves[first].now.stays) {
		const float x0 = a->x, y0 = a->y;
		SettleWhereLetGo(a);
		for (size_t k = 1; k < all.size(); k++)
			all[k]->moveTo(all[k]->x + a->x - x0, all[k]->y + a->y - y0, true);
		for (size_t k = 0; k < act.changes.size(); k++) {
			Move& m = s_moves[act.changes[k].obj];
			if (m.who) {
				m.now.x = m.who->x;
				m.now.y = m.who->y;
				act.changes[k].after = m.now;
			}
		}
	}
	if (!act.changes.empty())
		fmt::print("* Layer tools: {} {} ({} object(s)), now plane {}{}{}\n", what, a->identify(), act.changes.size(), a->zorder,
			s_moves[first].now.locked ? ", locked" : "", s_moves[first].now.stays ? ", stays where let go" : "");
	push(std::move(act));
}

void raise(int planes) {
	toolChange(planes > 0 ? "raised" : "lowered", [planes](Look& l, const Look&) {
		l.plane = std::max(0, l.plane + planes);
	});
}

void toggleLock() {
	toolChange("lock for", [](Look& l, const Look& main) { l.locked = !main.locked; });
}

void toggleGravity() {
	toolChange("gravity for", [](Look& l, const Look& main) { l.stays = !main.stays; });
}

bool toolsLocked() {
	Agent* a = toolsFor();
	return a && locked(a);
}

bool toolsStay() {
	Agent* a = toolsFor();
	return a && staysPut(a);
}

} // namespace HandMovable
