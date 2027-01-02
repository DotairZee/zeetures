/*
 *  QuirkWishes.cpp
 *  openc2e
 *
 *  What a creature does about its quirks (Quirks.h), and what life teaches
 *  it. Each quirk has an itch, which builds over a few minutes and is eased
 *  by giving in to it, so that a ball-mad norn plays ball often and not
 *  always. Giving in is a wish: a thing to use, a place to go, someone to be
 *  with, or something to keep away from, which the mind weighs with
 *  everything else (HomeostatMind::addQuirks); hunger, pain, and sleep come
 *  first. Tastes and dislikes are pulls on what it would do anyway.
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

#include "AgentHelpers.h"
#include "Engine.h"
#include "Lift.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PointerAgent.h"
#include "Room.h"
#include "Vehicle.h"
#include "Weather.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/DanceSteps.h"
#include "creatures/Dancing.h"
#include "creatures/Disease.h"
#include "creatures/HandHolding.h"
#include "creatures/Lightning.h"
#include "creatures/Quirks.h"
#include "creatures/Relationships.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <fmt/core.h>
#include <map>
#include <set>

namespace Quirks {

namespace {

// C2's drives, as MindPerception has them
enum Drive { PAIN, PLEASURE, HUNGER, COLD, HOT, TIRED, SLEEPY, LONELY, CROWDED, FEAR, BORED, ANGRY };
// (chemicals: what eases or raises one)
constexpr int CHEM_SLEEPY = 7, CHEM_FEAR = 10, CHEM_ANGER = 12, CHEM_LESS_PLEASURE_NEED = 36, CHEM_LESS_BORED = 45;
constexpr int CHEM_MORE_PAIN = 18, CHEM_MORE_FEAR = 27, CHEM_MORE_INJURY = 31;
enum Decision { WATCH = 0, PUSH = 1, PULL = 2, COME = 4, GET = 6, DROP = 7, EAT = 12, HIT = 13 };

constexpr float WANT_PLAY = 0.20f, WANT_PLACE = 0.17f, WANT_COMPANY = 0.18f, WANT_CARRY = 0.22f, WANT_FEAR = 0.35f;
constexpr float SEES = 1500; // px within which it knows of a thing it is after
constexpr unsigned int GIVE_UP = 2400; // ticks without getting there

// ---- the things of the world, by what a quirk would want with them ----
enum Tag : uint32_t {
	BALL = 1, TOY = 2, TOP = 4, DOG = 8, CAR = 16, BAG = 32, INSTRUMENT = 64, HONEY = 128, CHEESE = 256, ROOT = 512, NUT = 1024,
	FOOD = 2048, PLANT = 4096, FLOWER = 8192, BUG = 16384, CRITTER = 32768, FISH = 65536, STINGS = 1 << 17, MACHINE = 1 << 18,
	COMPUTER = 1 << 19, BUTTON = 1 << 20, LIFT = 1 << 21, SEED = 1 << 22, CARRIED = 1 << 23, TOOL = 1 << 24
};
struct Thing {
	AgentRef it;
	uint32_t tags;
	float x, y;
};
std::vector<Thing> s_things;
unsigned int s_thingsRead = 0;
std::map<int, std::pair<float, float>> s_kept; // where a toy was first seen, by UNID (Tidy)

std::set<int> s_trodden; // the rooms creatures have been seen standing in

struct Event { // a fight, or an instrument played, lately
	float x, y;
	unsigned int tick;
	AgentRef who, other;
};
std::deque<Event> s_fights, s_music;

float midX(const Agent* a) { return a->x + const_cast<Agent*>(a)->getWidth() / 2.0f; }
float midY(const Agent* a) { return a->y + const_cast<Agent*>(a)->getHeight() / 2.0f; }

bool is(const Agent* a, int f, int g, std::initializer_list<int> s) {
	return (int)a->family == f && (int)a->genus == g && std::find(s.begin(), s.end(), (int)a->species) != s.end();
}

uint32_t tagsOf(Agent* a) {
	if (a->family != 2 && a->family != 3)
		return 0;
	uint32_t t = 0;
	const int cat = a->category;
	// (the game's own things, and Zeetures' and Old Albia's; anything else by its kind)
	if (is(a, 2, 13, {1, 4, 5, 12}))
		t |= BALL;
	if (is(a, 2, 13, {13, 460}))
		t |= TOP;
	if (is(a, 2, 13, {7}))
		t |= DOG;
	if (is(a, 2, 13, {6}))
		t |= CAR;
	if (is(a, 2, 13, {8}))
		t |= BAG;
	if (is(a, 2, 13, {15, 16, 17, 18}))
		t |= INSTRUMENT;
	if (is(a, 2, 6, {2, 402}))
		t |= HONEY;
	if (is(a, 2, 6, {1, 401, 476}))
		t |= CHEESE;
	if (cat == 23)
		t |= ROOT;
	if (is(a, 2, 25, {6, 13, 7, 144}))
		t |= NUT;
	if (cat == 6 || cat == 25 || cat == 23)
		t |= FOOD;
	if (cat == 13)
		t |= TOY;
	if (cat == 4)
		t |= PLANT;
	if (cat == 24)
		t |= FLOWER;
	if (cat == 17)
		t |= BUG;
	if (cat == 18)
		t |= STINGS;
	if (cat == 19) {
		t |= CRITTER;
		if (world.map)
			if (auto r = world.map->roomAt(midX(a), midY(a)); r && r->type == 2)
				t |= FISH;
	}
	if (cat == 28)
		t |= COMPUTER;
	if (cat == 2)
		t |= BUTTON;
	if (dynamic_cast<Lift*>(a))
		t |= LIFT;
	else if (cat == 2 || cat == 8 || cat == 28 || cat == 29 || cat == 32 || cat == 33 || cat == 35)
		t |= MACHINE;
	if (cat == 21)
		t |= SEED;
	if (cat == 9 || cat == 13)
		t |= TOOL;
	if (a->carriedby || a->invehicle)
		t |= CARRIED;
	return t;
}

// (looked over every five seconds, once for all creatures)
const std::vector<Thing>& things() {
	const unsigned int now = world.tickcount;
	if (s_thingsRead == 0 || now - (s_thingsRead - 1) >= 50) {
		s_thingsRead = now + 1;
		s_things.clear();
		for (Agent* a : world.agentsNow())
			if (a && !a->isDying() && !a->invisible() && a->category >= 0)
				if (const uint32_t t = tagsOf(a)) {
					s_things.push_back({AgentRef(a), t, midX(a), midY(a)});
					if ((t & TOY) && !(t & CARRIED))
						s_kept.try_emplace(a->getUNID(), a->x, a->y);
				}
		static bool told = devenv("OPENC2E_WATCH_QUIRKS") == nullptr;
		if (!told) { // (developer aid: the kinds of thing it found, once)
			told = true;
			std::map<std::string, int> kinds;
			for (auto& t : s_things)
				if (Agent* a = t.it.get())
					kinds[fmt::format("{}/{}/{}/{} tags {:x} attr {:x} at {:.0f},{:.0f}", a->category, (int)a->family, (int)a->genus, a->species, t.tags, (int)a->attr, a->x, a->y)]++;
			for (auto& [k, n] : kinds)
				fmt::print("* QUIRKS THING {} x{}\n", k, n);
		}
	}
	return s_things;
}

float across(float from, float to) { // the short way round the world
	float d = to - from;
	if (world.map)
		if (MetaRoom* m = world.map->wrappingMetaRoomNear(from, 0)) {
			const float w = (float)m->width();
			if (w > 0 && std::fabs(d) > w / 2)
				d -= d > 0 ? w : -w;
		}
	return d;
}

std::string monikerOf(oldCreature* c) {
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}
oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}
Agent* bodyOf(const std::string& moniker) {
	if (moniker.empty() || !world.history || !world.history->hasMoniker(moniker))
		return nullptr;
	Agent* a = world.history->getMoniker(moniker).owner.lock().get();
	return a && !a->isDying() ? a : nullptr;
}
std::string classOf(const Agent* a) {
	return fmt::format("{}-{}-{}", (int)a->family, (int)a->genus, (int)a->species);
}

// ---- one creature's ----
struct Held { // how it is getting on with one quirk
	float itch = 0;
	bool on = false;
	int stage = 0, acts = 0;
	AgentRef target, item;
	float x = 0, y = 0;
	unsigned int since = 0, arrived = 0, again = 0;
	std::map<int, unsigned int> noGood; // things (by UNID) and rooms (-1 - its number) it could not get to, until when
	float left = 0; // px to go, when last nearer
	unsigned int nearerAt = 0;
};
struct Life {
	std::string moniker;
	std::map<int, Held> held;
	unsigned int looked = 0, sampled = 0, wokeAt = 0, spoke = 0;
	AgentRef lastToy;
	unsigned int lastToyAt = 0;
	std::map<std::string, int> eaten;
	AgentRef vehicle;
	unsigned int boarded = 0;
	bool hurtAboard = false, ducked = false;
	unsigned int lonely = 0; // ticks of loneliness, lately
	int friends = -1;
	AgentRef greeted, cared; // (the one it looked after last, or gave something to)
	unsigned int caredAt = 0;
	bool danced = false;
};
Life& lifeOf(oldCreature* c) {
	if (!c->quirkLife)
		c->quirkLife = std::make_shared<Life>();
	return *std::static_pointer_cast<Life>(c->quirkLife);
}

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_QUIRKS") != nullptr;
	return w;
}

void say(oldCreature* c, const std::string& meaning) {
	Agent* a = c->getAgent();
	if (a && !c->isAsleep())
		creatureSays(a, (int)c->getStage(), phraseFor(meaning, a, c));
}

int seasonNight() { return (int)world.timeofday; } // 0 dawn, 1 morning, 2 midday, 3 dusk, 4 night
bool dark() { return seasonNight() == 4; }
Weather::Spell sky() { return Weather::on() ? Weather::spell() : Weather::CLEAR; }

struct Here {
	oldCreature* c;
	Agent* a;
	MindPerception& p;
	Life& l;
	unsigned int now;
	const Held* held = nullptr; // (the one being begun)
	float d(int i) const { return p.drives[i] / 255.0f; }
};

// how far off it is, near enough: another floor is a ride away
float trip(const Here& h, float x, float y) {
	const float dy = std::fabs(y - h.p.y);
	return std::fabs(across(h.p.x, x)) + (dy > 110 ? 800 + 1.5f * dy : dy);
}
bool passedOver(const Here& h, Agent* a) {
	if (!h.held)
		return false;
	auto it = h.held->noGood.find(a->getUNID());
	return it != h.held->noGood.end() && h.now < it->second;
}
// close by, but on a ledge above or below: too near for a lift to be the
// way, too far up or down to step
// ... or on another floor where no creature has been seen to stand
bool beyond(const Here& h, float x, float y) {
	const float dy = std::fabs(y - h.p.y);
	if (dy <= 110)
		return false;
	if (dy < 220 && std::fabs(across(h.p.x, x)) < 700)
		return true;
	if (!world.map)
		return false;
	auto r = world.map->roomAt(x, y);
	return !r || !s_trodden.count((int)r->id);
}

template <typename F>
Agent* nearest(const Here& h, uint32_t tags, float reach, F&& ok) {
	Agent* best = nullptr;
	float least = reach;
	for (auto& t : things()) {
		if (!(t.tags & tags) || (t.tags & CARRIED))
			continue;
		const float dist = trip(h, t.x, t.y);
		if (dist >= least)
			continue;
		Agent* a = t.it.get();
		if (!a || a->isDying() || a->carriedby || a->invisible() || passedOver(h, a) || beyond(h, t.x, t.y) || !ok(a))
			continue;
		least = dist, best = a;
	}
	return best;
}
Agent* nearest(const Here& h, uint32_t tags, float reach = SEES) {
	return nearest(h, tags, reach, [](Agent*) { return true; });
}
template <typename F>
Agent* nearestCreature(const Here& h, float reach, F&& ok) {
	Agent* best = nullptr;
	float least = reach;
	for (Agent* a : world.creaturesNow()) {
		if (!a || a == h.a || a->isDying() || a->carriedby)
			continue;
		const float dist = trip(h, midX(a), midY(a));
		if (dist >= least)
			continue;
		oldCreature* o = creatureOf(a);
		if (!o || !o->isAlive() || passedOver(h, a) || beyond(h, midX(a), midY(a)) || !ok(o))
			continue;
		least = dist, best = a;
	}
	return best;
}
bool frail(oldCreature* o) { return (int)o->getStage() <= 1 || (int)o->getStage() >= 5; }
// how much a creature wants looking after (0: not at all)
float needsCare(oldCreature* o) {
	float n = 0;
	if (frail(o))
		n += 0.4f;
	if (o->getPregnant())
		n += 0.4f;
	if (o->getDrive(PAIN) > 90 || o->getChemical(CHEM_MORE_INJURY) > 40)
		n += 0.6f;
	if (Disease::isIll(monikerOf(o)))
		n += 0.6f;
	return n > 0 ? n + o->getDrive(HUNGER) / 255.0f : 0.0f;
}
// it can be picked up, and is where someone standing by it could reach it
// (not on a ledge just below their feet, or over their head)
bool liftable(const Here& h, Agent* a) {
	if (!(a->attr & 1) || !world.map)
		return false;
	const float x = midX(a), feet = h.a->y + h.a->getHeight();
	auto r = world.map->roomAt(h.p.x, feet - 10);
	if (!r || x < r->x_left || x > r->x_right || std::fabs(midY(a) - h.p.y) > 110)
		r = world.map->roomAt(x, midY(a));
	if (!r)
		return false;
	const float floor = r->floorYatX(x);
	return a->y < floor + REACH_BELOW && a->y + a->getHeight() > floor - h.a->getHeight();
}
// how well it likes a thing: the good it has learned such things do it, and
// its own quirks and habits
float likes(const Here& h, const Thing& t, const Agent* a) {
	const bool food = t.tags & FOOD;
	float v = 0.05f;
	if (auto* m = h.c->getMind())
		for (int i = 0; i < 17; i++)
			if (const float e = i == PLEASURE ? 0.0f : m->expectedChange(a->category, food ? EAT : PUSH, i); !std::isnan(e))
				v -= e;
	auto mad = [&](int q, uint32_t tags) { return (t.tags & tags) && has(h.c, q) ? 0.6f : 0.0f; };
	v += mad(BALL_MAD, BALL) + mad(SPINNER, TOP) + mad(RACER, CAR) + mad(MUSICAL, INSTRUMENT) + mad(SWEET_TOOTH, HONEY) + mad(CHEESE_FIEND, CHEESE) + mad(ROOT_LOVER, ROOT) + mad(NUT_CRACKER, NUT);
	const std::string kind = classOf(a);
	if (h.l.lastToy && classOf(h.l.lastToy.get()) == kind)
		v += 0.2f;
	if (auto it = h.l.eaten.find(kind); it != h.l.eaten.end())
		v += std::min(it->second, 10) * 0.03f;
	return v;
}
const Bond* bond(const Here& h, oldCreature* o) { return Relationships::bondOf(h.c, monikerOf(o)); }
bool fond(const Here& h, oldCreature* o) {
	const Bond* b = bond(h, o);
	return b && !b->enemy && (b->friend_ || b->mate || b->affinity > 0.25f);
}
bool wary(const Here& h, oldCreature* o) {
	const Bond* b = bond(h, o);
	return b && (b->enemy || b->fear > 0.4f);
}

// the best place within reach, by a score for each room (0 or under: no good)
template <typename F>
bool place(const Here& h, float& x, float& y, F&& score, float reach = 1800, bool edge = false) {
	if (!world.map)
		return false;
	float best = 0.02f;
	for (auto& r : world.map->getRooms()) {
		if (!r || r->type == 2 || r->solidRock() || r->x_right - r->x_left < 60)
			continue;
		float mx = (r->x_left + r->x_right) / 2.0f;
		// (a long floor: the near part of it is as good)
		if (!edge && r->x_right - r->x_left > 500)
			mx = std::clamp(h.p.x, r->x_left + 120.0f, r->x_right - 120.0f);
		const float dx = std::fabs(across(h.p.x, mx));
		if (dx > reach)
			continue;
		const float floor = r->floorYatX(mx), dy = std::fabs(floor - 30 - h.p.y);
		if (dy > 900 || (dy > 110 && ((dy < 220 && dx < 700) || !s_trodden.count((int)r->id))))
			continue;
		float ex = mx;
		const float s = score(*r, ex, floor);
		if (s <= 0)
			continue;
		if (h.held && h.held->noGood.count(-1 - (int)r->id) && h.now < h.held->noGood.at(-1 - (int)r->id))
			continue;
		const float worth = s - (dx + (dy > 110 ? 500 + 1.5f * dy : 0)) / 4000.0f;
		if (worth > best)
			best = worth, x = ex, y = r->floorYatX(ex) - 30;
	}
	return best > 0.02f;
}
bool openAir(float x, float floor) { return Weather::openSky(x, floor - 40); }

// the shore of a room: beside a door into deep water; its x, or -1
float shoreOf(Room& r, bool* fish = nullptr) {
	for (auto& [n, door] : r.getDoors()) {
		if (!n->deepWater())
			continue;
		if (fish) {
			*fish = false;
			for (auto& t : things())
				if ((t.tags & FISH) && t.x >= n->x_left && t.x <= n->x_right)
					*fish = true;
		}
		const float edge = std::clamp((n->x_left + n->x_right) / 2.0f, (float)r.x_left, (float)r.x_right);
		return edge < (r.x_left + r.x_right) / 2.0f ? std::min(edge + 70.0f, (float)r.x_right) : std::max(edge - 70.0f, (float)r.x_left);
	}
	return -1;
}

void wish(Here& h, int q, QuirkWish::Kind kind, float want, Agent* on, int decision, float x, float y) {
	QuirkWish w;
	w.quirk = key(q);
	w.kind = kind;
	w.want = want * strength(h.c, q);
	if (auto it = h.l.held.find(q); it != h.l.held.end() && it->second.on) // (the longer it has been set on it, the more)
		w.want *= 1.2f + std::min(1.0f, (h.now - it->second.since) / 600.0f);
	w.fear = isFear(q);
	w.x = x, w.y = y;
	if (on)
		w.target = AgentRef(on), w.category = on->category, w.decision = decision;
	h.p.quirkWishes.push_back(w);
}
void pull(Here& h, int category, int decision, float by) {
	h.p.quirkPulls.push_back({category, decision, by});
}

// has it in view, as the mind sees things: in place of what it had noticed
// of that kind, but never of food it needs
bool see(Here& h, Agent* a, bool& reachable) {
	for (auto& s : h.p.visible)
		if (s.agent.get() == a) {
			reachable = s.reachable || s.swimReach;
			return true;
		}
	SeenAgent one;
	if (!h.c->seeOne(a, one))
		return false;
	reachable = one.reachable;
	if (!one.who.empty() || !reachable)
		return false;
	for (auto& s : h.p.visible)
		if (s.category == one.category && s.who.empty()) {
			if (s.edible > one.edible && h.d(HUNGER) > 0.4f)
				return false;
			s = one;
			return true;
		}
	h.p.visible.push_back(one);
	return true;
}

void done(Here& h, int q, Held& e, bool well);

// toward a thing or creature, to do something with it
void goDo(Here& h, int q, Agent* on, int decision, float want) {
	bool reachable = false;
	if (see(h, on, reachable) && reachable)
		wish(h, q, QuirkWish::DO, want, on, decision, midX(on), midY(on));
	else if (Held& e = h.l.held[q]; e.on && h.now - e.since > 40 && std::fabs(across(h.p.x, midX(on))) < 45) {
		if (watching())
			fmt::print("* QUIRKS {} cannot reach {}: it is {:.0f}-{:.0f} wide {}, they are {:.0f}-{:.0f}, at {:.0f} and {:.0f}\n", h.l.moniker, classOf(on), on->y, on->y + on->getHeight(), on->getWidth(), h.a->y, h.a->y + h.a->getHeight(), midX(on), h.p.x);
		done(h, q, e, false); // (there, and it cannot be got at)
	} else
		wish(h, q, QuirkWish::GO, want, nullptr, 0, midX(on), midY(on));
}

// (told of once a world: the achievements that count the quirks seen)
std::set<int> s_seen;
void counted(int q, const std::string& moniker) {
	if (!moniker.empty() && s_seen.insert(q).second)
		for (const char* k : {"takes_all_sorts", "one_of_everything", "the_full_hundred"})
			Achievements::noteItem(k, key(q), moniker);
}

void done(Here& h, int q, Held& e, bool well) { // (over, one way or the other)
	if (watching())
		fmt::print("* QUIRKS {} t{} {} {} after {} ticks\n", h.l.moniker, h.now, key(q), well ? "DONE" : "gave up", h.now - e.since);
	e.on = false;
	e.itch = well ? 0.0f : 0.4f;
	e.stage = e.acts = 0;
	e.arrived = 0;
	e.again = h.now + (well ? 300 : 400);
	if (!well) {
		if (e.noGood.size() > 12)
			e.noGood.clear();
		for (Agent* a : {e.target.get(), e.item.get()})
			if (a)
				e.noGood[a->getUNID()] = h.now + 12000;
		if (!e.target && world.map)
			if (auto r = world.map->roomAt(e.x, e.y))
				e.noGood[-1 - (int)r->id] = h.now + 12000;
	}
	if (q == GENEROUS || q == CARETAKER)
		h.l.cared = e.target, h.l.caredAt = h.now;
	e.target.clear(), e.item.clear();
	if (well) {
		h.c->addChemical(CHEM_LESS_BORED, 40);
		h.c->addChemical(CHEM_LESS_PLEASURE_NEED, 30);
		if (!h.l.moniker.empty()) {
			Achievements::note("a_bit_different", h.l.moniker, name(q));
			counted(q, h.l.moniker);
			if (q == SHOW_OFF)
				Achievements::note("show_and_tell", h.l.moniker);
		}
	}
}

// ---- beginning ----

// what it plays with, and how often in one go
struct Play {
	uint32_t tags;
	int first, second; // the actions, by turns
	int times;
};
bool playOf(int q, Play& t) {
	switch (q) {
		case BALL_MAD: t = {BALL, PUSH, PUSH, 4}; return true;
		case MUSICAL: t = {INSTRUMENT, PUSH, PULL, 4}; return true;
		case RACER: t = {CAR, PUSH, PULL, 4}; return true;
		case SPINNER: t = {TOP, PUSH, WATCH, 2}; return true;
		case DOG_WALKER: t = {DOG, COME, PUSH, 4}; return true;
		case BOXER: t = {BAG, HIT, PUSH, 3}; return true;
		case TINKERER: t = {MACHINE, PUSH, PULL, 2}; return true;
		case BUTTON_PUSHER: t = {BUTTON, PUSH, PUSH, 1}; return true;
		case BOOKWORM: t = {COMPUTER, PUSH, PUSH, 4}; return true;
		case LIFT_RIDER: t = {LIFT, PUSH, PULL, 1}; return true;
		default: return false;
	}
}
// what it stands and watches
uint32_t watchedBy(int q) {
	return q == MACHINE_GAZER ? MACHINE : q == BUG_WATCHER ? BUG : q == FLOWER_SNIFFER ? (FLOWER | PLANT) : 0;
}

bool begin(Here& h, int q, Held& e) {
	const int hour = seasonNight();
	const auto spell = sky();
	const bool day = hour == 1 || hour == 2;
	auto at = [&](Agent* a) {
		if (a)
			e.target = AgentRef(a);
		return a != nullptr;
	};
	if (Play t; playOf(q, t)) {
		if (q == BOXER && h.d(ANGRY) < 0.18f && h.d(BORED) < 0.6f)
			return false;
		return at(nearest(h, t.tags, SEES, [&](Agent* a) { return (a->attr & 4) || a->category == 27; }));
	}
	if (const uint32_t t = watchedBy(q))
		return at(nearest(h, t, q == BUG_WATCHER ? 900 : SEES));
	auto toPlace = [&](auto score, float reach = 1800, bool edge = false) { return place(h, e.x, e.y, score, reach, edge); };
	auto near = [&](float reach, auto ok) { return at(nearestCreature(h, reach, ok)); };
	switch (q) {
		case TRUE_TOY: {
			const std::string toy = about(h.l.moniker, q);
			return at(nearest(h, TOY, 2200, [&](Agent* a) { return toy.empty() || classOf(a) == toy; }));
		}
		case PET_KEEPER: {
			const std::string pet = about(h.l.moniker, q);
			return at(nearest(h, CRITTER | BUG, SEES, [&](Agent* a) { return pet.empty() || classOf(a) == pet; }));
		}
		case SUPERSTITIOUS: {
			// (what it did then: "DECISION-CATEGORY")
			int decision = PUSH, cat = 13;
			std::sscanf(about(h.l.moniker, q).c_str(), "%d-%d", &decision, &cat);
			if (decision != PUSH && decision != PULL)
				decision = PUSH;
			e.stage = decision;
			return at(nearest(h, 0xffffffffu, SEES, [&](Agent* a) { return a->category == cat && (a->attr & 4); }));
		}
		// places
		case SUN_SEEKER: return day && (spell == Weather::CLEAR || spell == Weather::HEATWAVE) && toPlace([](Room&, float x, float f) { return openAir(x, f) ? 1.0f : 0.0f; });
		case RAIN_LOVER: return (spell == Weather::LIGHT_SHOWERS || spell == Weather::SHOWERS || spell == Weather::TORRENTIAL) && Weather::mixNow() > 0.2f && toPlace([](Room&, float x, float f) { return openAir(x, f) ? 1.0f : 0.0f; });
		case SNOW_LOVER: return spell == Weather::SNOW && toPlace([](Room&, float x, float f) { return openAir(x, f) ? 1.0f : 0.0f; });
		case WIND_CHASER: return spell == Weather::WINDSTORM && toPlace([](Room&, float x, float f) { return openAir(x, f) ? 1.0f : 0.0f; });
		case STORM_WATCHER: return (spell == Weather::THUNDERSTORM || spell == Weather::WINDSTORM) && toPlace([&](Room&, float x, float f) { return openAir(x, f) ? 0.7f + std::clamp((h.p.y - f) / 800.0f, -0.4f, 0.8f) : 0.0f; });
		case STARGAZER: return hour == 4 && spell == Weather::CLEAR && toPlace([](Room&, float x, float f) { return openAir(x, f) ? 1.0f : 0.0f; });
		case HEIGHTS: e.stage = (int)h.p.y; return toPlace([&](Room&, float, float f) { return (h.p.y + 30 - f) / 500.0f; });
		case BURROWER: return toPlace([](Room& r, float x, float f) { return openAir(x, f) ? 0.0f : 1.0f - r.lite / 255.0f; });
		case COSY: return toPlace([](Room& r, float, float) { return r.temp > 190 ? 0.0f : r.temp / 190.0f; }, 1500);
		case COOL_SEEKER: return toPlace([](Room& r, float, float) { return r.temp < 60 ? 0.0f : 1.0f - r.temp / 255.0f; }, 1500);
		case NIGHT_LIGHT: return hour >= 3 && toPlace([](Room& r, float, float) { return r.lite / 255.0f; }, 1500);
		case WANDERER: return toPlace([&](Room& r, float x, float) { return std::fabs(across(h.p.x, x)) > 500 ? 0.8f + 0.4f * (float)((r.id * 2654435761u + h.now / 3000) % 1000) / 1000.0f : 0.0f; }, 3000);
		case BEACHCOMBER: return toPlace([&](Room& r, float& x, float) { return (x = shoreOf(r)) >= 0 ? 0.7f + 0.6f * (float)((r.id * 2654435761u + h.now / 3000) % 1000) / 1000.0f : 0.0f; }, 3000, true);
		case WATER_BABY:
			return toPlace([&](Room& r, float& x, float) {
				for (auto& [n, door] : r.getDoors())
					if (n->shallowWater())
						return 1.0f; // (to paddle)
				return (x = shoreOf(r)) >= 0 ? 0.8f : 0.0f;
			}, 1800, true);
		case FISH_WATCHER: {
			return toPlace([&](Room& r, float& x, float) {
				bool fish = false;
				return (x = shoreOf(r, &fish)) >= 0 ? (fish ? 1.0f : 0.0f) : 0.0f;
			}, 2200, true);
		}
		case GARDEN_LOVER: {
			std::map<int, int> plants;
			for (auto& t : things())
				if (t.tags & (PLANT | FLOWER))
					plants[(int)(t.x / 250)]++;
			return toPlace([&](Room&, float x, float) {
				int n = 0;
				for (int k = -1; k <= 1; k++)
					if (auto it = plants.find((int)(x / 250) + k); it != plants.end())
						n += it->second;
				return std::min(1.0f, n / 6.0f);
			});
		}
		case GATEKEEPER:
			if (Agent* lift = nearest(h, LIFT)) {
				e.x = midX(lift) + (h.p.x < midX(lift) ? -60.0f : 60.0f), e.y = h.p.y;
				return std::fabs(midY(lift) - h.p.y) < 160;
			}
			return false;
		case SAILOR: {
			for (Agent* a : world.agentsNow())
				if (auto* v = dynamic_cast<Vehicle*>(a); v && !dynamic_cast<Lift*>(a) && !a->invisible() && std::fabs(across(h.p.x, midX(a))) < 1800 && std::fabs(midY(a) - h.p.y) < 250)
					return at(a);
			return false;
		}
		case HOMEBODY:
		case MOURNER: {
			if (q == HOMEBODY && hour < 3)
				return false;
			return std::sscanf(about(h.l.moniker, q).c_str(), "%f,%f", &e.x, &e.y) == 2;
		}
		case AUDIENCE:
			for (auto& m : s_music)
				if (h.now - m.tick < 200 && m.who.get() && m.who.get() != h.a && std::fabs(across(h.p.x, m.x)) < 1200 && std::fabs(m.y - h.p.y) < 250)
					return at(m.who.get());
			return false;
		// company
		case GENEROUS: {
			if (!near(900, [&](oldCreature* o) { return !wary(h, o) && !o->isAsleep() && !(o->getAgent() == h.l.cared.get() && h.now - h.l.caredAt < 3000); }))
				return false;
			// (what it likes best itself, whatever the other would want)
			const Thing* gift = nullptr;
			float best = 0;
			for (auto& t : things()) {
				Agent* a = (t.tags & (TOOL | FOOD)) && !(t.tags & CARRIED) ? t.it.get() : nullptr;
				if (!a || a->isDying() || a->carriedby || !liftable(h, a) || passedOver(h, a) || beyond(h, t.x, t.y))
					continue;
				const float dist = trip(h, t.x, t.y);
				if (dist > 900 || std::fabs(across(midX(e.target.get()), t.x)) < 100)
					continue; // (too far, or theirs already)
				if (const float v = likes(h, t, a) * (1.0f - dist / 2000.0f); v > best)
					best = v, gift = &t;
			}
			if (!gift || ((gift->tags & FOOD) && h.d(HUNGER) > 0.5f))
				return false; // (nothing it likes, or it needs that itself)
			e.item = gift->it;
			return true;
		}
		case CARETAKER: {
			Agent* who = nullptr;
			float most = 0;
			nearestCreature(h, 1500, [&](oldCreature* o) {
				Agent* a = o->getAgent();
				if (wary(h, o) || (a == h.l.cared.get() && h.now - h.l.caredAt < 1800))
					return false;
				if (const float v = needsCare(o) * (1.0f - trip(h, midX(a), midY(a)) / 3000.0f); v > most)
					most = v, who = a;
				return false; // (all of them looked at)
			});
			if (!who)
				return false;
			e.target = AgentRef(who);
			// what they need, if there is any about; if not, just the company
			oldCreature* o = creatureOf(who);
			const bool hungry = o->getDrive(HUNGER) > 75, dull = o->getDrive(BORED) > 90 || o->getDrive(LONELY) > 90;
			if ((hungry && h.d(HUNGER) < 0.6f) || dull)
				if (Agent* a = nearest(h, hungry ? FOOD : TOY, 900, [&](Agent* a) { return liftable(h, a) && std::fabs(across(midX(who), midX(a))) > 100; }))
					e.item = AgentRef(a);
			return true;
		}
		case SHADOW:
		case BODYGUARD: return at(bodyOf(about(h.l.moniker, q))) || near(1200, [&](oldCreature* o) { return fond(h, o); });
		case CLINGY: return near(1500, [&](oldCreature* o) { return !wary(h, o); });
		case GREETER: return near(1500, [&](oldCreature* o) { return o->getStage() == 0 && o->getAgent() != h.l.greeted.get() && (!bond(h, o) || bond(h, o)->familiarity < 0.2f); });
		case BABY_LOVER: return near(1500, [&](oldCreature* o) { return (int)o->getStage() <= 1 && !o->isAsleep(); });
		case ELDERS_FRIEND: return near(1500, [&](oldCreature* o) { return (int)o->getStage() >= 5; });
		case CUDDLER: return near(900, [&](oldCreature* o) { return fond(h, o) && !o->isAsleep(); });
		case TEACHER: return near(900, [&](oldCreature* o) { return (int)o->getStage() <= 1 && !o->isAsleep(); });
		case GOSSIP: return near(900, [&](oldCreature* o) { return !wary(h, o) && !o->isAsleep(); });
		case GOODNIGHT: return hour >= 3 && h.d(SLEEPY) > 0.3f && near(1200, [&](oldCreature* o) { return !wary(h, o); });
		case ROMANTIC: return (int)h.c->getStage() >= 2 && near(2500, [&](oldCreature* o) { const Bond* b = bond(h, o); return b && b->mate && !b->enemy; });
		case PRANKSTER: return near(900, [&](oldCreature* o) { return o->isAsleep(); });
		case GENTLE: return near(1200, [&](oldCreature* o) { return o->getAgent()->genus == 1 && fond(h, o); });
		case HAND_HOLDER: return HandHolding::creaturesDo() && (int)h.c->getStage() >= 1 && near(500, [&](oldCreature* o) { return fond(h, o) && !o->isAsleep() && !HandHolding::isHolding(o->getAgent()); });
		case MATCHMAKER: return HandHolding::creaturesDo() && (int)h.c->getStage() >= 2 && near(900, [&](oldCreature* o) { return !wary(h, o) && !o->isAsleep() && o->getDrive(LONELY) > 90 && !HandHolding::isHolding(o->getAgent()); });
		case COPYCAT:
			if (!near(300, [&](oldCreature* o) { return !o->isAsleep(); }))
				return false;
			{
				oldCreature* o = creatureOf(e.target.get());
				Agent* on = o->getAttentionFocus().get();
				const int dec = o->getDecisionId();
				if (!on || on == h.a || on->family == 4 || on->isDying() || (dec != PUSH && dec != PULL && dec != EAT) || (dec == EAT && h.d(HUNGER) < 0.25f))
					return false;
				e.target = AgentRef(on), e.stage = dec;
				return true;
			}
		// carrying
		case FETCHES: // (while the hand is somewhere it could be brought to)
			return !world.handInvisible && std::fabs(across(h.p.x, (float)world.hand()->pointerX())) < 1200 && std::fabs(world.hand()->pointerY() - h.p.y) < 300 && at(nearest(h, BALL, 700, [&](Agent* a) { return liftable(h, a); }));
		case PICNICKER: {
			if (h.d(HUNGER) < 0.3f || h.d(HUNGER) > 0.75f || openAir(h.p.x, h.p.y + 30) || !toPlace([](Room&, float x, float f) { return openAir(x, f) ? 1.0f : 0.0f; }, 900))
				return false;
			return at(nearest(h, FOOD, 500, [&](Agent* a) { return liftable(h, a); }));
		}
		case TIDY:
			return at(nearest(h, TOY, 1200, [&](Agent* a) {
				auto k = s_kept.find(a->getUNID());
				if (!liftable(h, a) || k == s_kept.end() || std::fabs(across(a->x, k->second.first)) < 300 || std::fabs(across(a->x, k->second.first)) > 1800 || std::fabs(a->y - k->second.second) > 200)
					return false;
				e.x = k->second.first, e.y = k->second.second;
				return true;
			}));
		case COLLECTOR:
		case DECORATOR: {
			// (one kind of thing, or anything; to where it began)
			std::string spot = about(h.l.moniker, q), kind;
			float hx = 0, hy = 0;
			auto gathered = [&] {
				int n = 0;
				for (auto& t : things())
					n += (t.tags & (TOOL | NUT | SEED)) && std::fabs(across(hx, t.x)) < (q == DECORATOR ? 220 : 90) && std::fabs(t.y - hy) < 80;
				return n;
			};
			if (char k[32] = ""; std::sscanf(spot.c_str(), "%f,%f,%31s", &hx, &hy, k) >= 2)
				kind = k;
			else {
				Agent* first = nearest(h, TOOL | NUT | SEED, 900, [&](Agent* a) { return liftable(h, a); });
				if (!first)
					return false;
				hx = std::round(h.p.x), hy = std::round(h.p.y);
				if (gathered() > 3)
					return false; // (a clearer spot than this, to begin with)
				kind = q == COLLECTOR ? classOf(first) : "any";
				setAbout(h.l.moniker, q, fmt::format("{:.0f},{:.0f},{}", hx, hy, kind));
			}
			const int there = gathered();
			if (there >= 8)
				return false; // (enough)
			e.x = q == DECORATOR ? hx - 160 + 45 * (float)there : hx, e.y = hy; // (in a row)
			return at(nearest(h, TOOL | NUT | SEED, 1500, [&](Agent* a) { return liftable(h, a) && (kind == "any" || classOf(a) == kind) && (std::fabs(across(hx, midX(a))) > (q == DECORATOR ? 240 : 110) || std::fabs(midY(a) - hy) > 100); }));
		}
		case GARDENER:
		{
			// (a seed, or a nut, from where it is crowded, or under a roof, to clear ground: outdoors for choice)
			auto crowd = [](float x, float y, const Agent* but) {
				int n = 0;
				for (auto& t : things())
					n += (t.tags & (PLANT | SEED | NUT)) && t.it.get() != but && std::fabs(across(x, t.x)) < 120 && std::fabs(t.y - y) < 120;
				return n;
			};
			if (!toPlace([&](Room& r, float x, float f) { return crowd(x, f - 20, nullptr) ? 0.0f : (openAir(x, f) ? 0.6f : 0.25f) + 0.4f * std::min(1.0f, (r.ontr + r.intr) / 300.0f); }))
				return false;
			return at(nearest(h, SEED | NUT, 900, [&](Agent* a) { return liftable(h, a) && (!openAir(midX(a), midY(a)) || crowd(midX(a), midY(a), a)) && std::fabs(across(e.x, midX(a))) > 150; }));
		}
		case SHOW_OFF: {
			if (!near(1200, [&](oldCreature* o) { return !o->isAsleep(); }))
				return false;
			Agent* prize = nearest(h, TOOL, 900, [&](Agent* a) { return liftable(h, a); });
			if (prize)
				e.item = AgentRef(prize);
			return prize != nullptr;
		}
		// itself
		case FIDGET:
			e.x = h.p.x + (rand_bool() ? 90.0f : -90.0f), e.y = h.p.y;
			return true;
		case DAYDREAMER:
			e.x = h.p.x, e.y = h.p.y;
			return h.d(FEAR) < 0.3f;
		case DANCER: {
			bool music = false;
			for (auto& m : s_music)
				music |= h.now - m.tick < 200 && std::fabs(across(h.p.x, m.x)) < 400 && std::fabs(m.y - h.p.y) < 150;
			e.x = h.p.x, e.y = h.p.y;
			return music || (h.d(PAIN) < 0.1f && h.d(FEAR) < 0.1f && h.d(LONELY) < 0.4f && h.d(ANGRY) < 0.2f);
		}
		case SLEEPWALKER:
			if (!h.c->isAsleep() || h.l.wokeAt == 0 || h.now - h.l.wokeAt < 400)
				return false;
			return toPlace([&](Room&, float x, float) { const float d = std::fabs(across(h.p.x, x)); return d > 120 && d < 700 ? 1.0f : 0.0f; }, 700);
		default: return false;
	}
}

// how long the itch takes to build, in ticks
float period(int q) {
	switch (q) {
		case FIDGET: return 250;
		case SHADOW: case BODYGUARD: case CLINGY: return 500;
		case COPYCAT: case BUTTON_PUSHER: return 1200;
		case SUN_SEEKER: case RAIN_LOVER: case SNOW_LOVER: case WIND_CHASER: case STORM_WATCHER: case AUDIENCE: case BOXER: return 900;
		case SLEEPWALKER: case MOURNER: case WANDERER: case BEACHCOMBER: case MATCHMAKER: return 5000;
		case GOODNIGHT: case PRANKSTER: case DANCER: case DAYDREAMER: case COLLECTOR: case DECORATOR: case TIDY: case GARDENER: case SHOW_OFF: return 2800;
		default: return 1800;
	}
}
unsigned int stays(int q) { // ticks at a place once there
	switch (q) {
		case FIDGET: return 1;
		case WANDERER: return 150;
		case SLEEPWALKER: return 10;
		case DAYDREAMER: return 160;
		case DANCER: return 80;
		case HOMEBODY: case NIGHT_LIGHT: return 1000;
		default: return 450;
	}
}

bool carries(int q) {
	return q == FETCHES || q == GENEROUS || q == PICNICKER || q == TIDY || q == COLLECTOR || q == DECORATOR || q == GARDENER || q == SHOW_OFF;
}
bool befriends(int q) { // is with someone, and what it does to them
	switch (q) {
		case GREETER: case BABY_LOVER: case ELDERS_FRIEND: case CARETAKER: case CUDDLER: case TEACHER: case GOSSIP: case GOODNIGHT: case ROMANTIC:
		case SHADOW: case BODYGUARD: case CLINGY: case GENTLE: case AUDIENCE: case HAND_HOLDER: case MATCHMAKER: return true;
		default: return false;
	}
}

// ---- going on with it ----
void goOn(Here& h, int q, Held& e) {
	const unsigned int for_ = h.now - e.since;
	if (e.arrived == 0 && for_ > GIVE_UP)
		return done(h, q, e, false);
	Agent* t = e.target.get();
	if (e.arrived == 0) { // (no nearer for some time: it is not getting there)
		Agent* to = e.item && h.a->carrying.get() != e.item.get() ? e.item.get() : t && h.a->carrying.get() != t ? t : nullptr;
		const float left = trip(h, to ? midX(to) : e.x, to ? midY(to) : e.y);
		if (e.nearerAt < e.since || left < e.left - 40)
			e.left = left, e.nearerAt = h.now;
		else if (left > 90 && h.now - e.nearerAt > (left > 600 ? 800u : 500u)) // (longer where there is a lift to find)
			return done(h, q, e, false);
	}
	// (it came to a ledge above or below what it was after)
	if (e.arrived == 0 && for_ > 100)
		if (const float tx = t ? midX(t) : e.x, ty = t ? midY(t) : e.y; std::fabs(across(h.p.x, tx)) < 60 && std::fabs(ty - h.p.y) > 130 && std::fabs(ty - h.p.y) < 220 && !h.p.flying && !h.a->carrying)
			return done(h, q, e, false);
	auto closeTo = [&](float x, float y, float near) { return std::fabs(across(h.p.x, x)) < near && std::fabs(y - h.p.y) < 110; };
	if (Play how; playOf(q, how) || q == TRUE_TOY || q == SUPERSTITIOUS || q == COPYCAT || q == SAILOR || q == TOY_JEALOUS) {
		if (q == TRUE_TOY || q == TOY_JEALOUS)
			how = {TOY, PUSH, PULL, q == TRUE_TOY ? 4 : 1};
		else if (q == SUPERSTITIOUS || q == COPYCAT)
			how = {0, e.stage, e.stage, 1};
		else if (q == SAILOR)
			how = {0, PUSH, PULL, 2};
		if (!t || t->isDying() || t->carriedby)
			return done(h, q, e, e.acts > 0);
		if (e.acts >= how.times || (e.acts > 0 && for_ > GIVE_UP))
			return done(h, q, e, true);
		if (q == SPINNER && e.acts > 0) { // (watches it spin)
			if (!e.arrived)
				e.arrived = h.now;
			if (h.now - e.arrived > 120)
				return done(h, q, e, true);
		}
		return goDo(h, q, t, e.acts % 2 ? how.second : how.first, WANT_PLAY);
	}
	if (watchedBy(q) || q == PET_KEEPER) { // (a pet it keeps near and watches over, and calls to it now and then)
		if (!t || t->isDying())
			return done(h, q, e, e.arrived != 0);
		bool reachable = false;
		const bool seen = see(h, t, reachable);
		if (closeTo(midX(t), h.p.y, q == FLOWER_SNIFFER ? 60.0f : 150.0f) && seen) {
			if (!e.arrived)
				e.arrived = h.now;
			if (h.now - e.arrived > (q == FLOWER_SNIFFER ? 120u : 350u))
				return done(h, q, e, true);
			return wish(h, q, QuirkWish::DO, WANT_PLAY, t, q == PET_KEEPER && reachable && e.acts < 2 ? COME : WATCH, midX(t), midY(t));
		}
		return wish(h, q, QuirkWish::GO, WANT_PLACE, nullptr, 0, midX(t), h.p.y + std::clamp(midY(t) - h.p.y, -150.0f, 150.0f));
	}
	if (q == PRANKSTER) {
		if (e.acts > 0) { // (and off)
			if (!e.arrived)
				e.arrived = h.now;
			if (!t || h.now - e.arrived > 100)
				return done(h, q, e, true);
			return wish(h, q, QuirkWish::AWAY, WANT_FEAR, nullptr, 0, midX(t), midY(t));
		}
		oldCreature* o = t ? creatureOf(t) : nullptr;
		if (!o || !o->isAsleep())
			return done(h, q, e, false);
		return goDo(h, q, t, PUSH, WANT_COMPANY);
	}
	const bool bringing = carries(q) || (q == CARETAKER && (e.item || e.stage == 1));
	if (befriends(q) && !bringing) {
		oldCreature* o = t ? creatureOf(t) : nullptr;
		if (!o || !o->isAlive())
			return done(h, q, e, e.arrived != 0);
		if (!closeTo(midX(t), midY(t), 90))
			return wish(h, q, QuirkWish::GO, WANT_COMPANY, nullptr, 0, midX(t), midY(t));
		if (!e.arrived) {
			e.arrived = h.now;
			if (q == GREETER || q == GOODNIGHT) {
				say(h.c, fmt::format("greet:{}", (int)t->genus));
				h.l.greeted = e.target;
			} else if (q == HAND_HOLDER)
				HandHolding::takeHand(h.a, t);
			else if (q == MATCHMAKER) {
				if (e.stage == 0 && HandHolding::takeHand(h.a, t)) {
					// (and now to someone else who would like the company)
					Agent* other = nearestCreature(h, 1500, [&](oldCreature* x) { return x->getAgent() != t && x->getDrive(LONELY) > 80 && !x->isAsleep(); });
					if (other)
						e.target = AgentRef(other), e.stage = 1, e.arrived = 0;
				}
			}
		}
		if (q == TEACHER || q == GOSSIP)
			if (h.now - h.l.spoke > (q == TEACHER ? 60u : 90u)) {
				h.l.spoke = h.now;
				Agent* on = nullptr;
				for (auto& s : h.p.visible)
					if (s.who.empty() && s.category > 1 && s.category < 36 && (!on || rand_bool()))
						on = s.agent.get();
				say(h.c, on ? fmt::format("doing:0:{}", on->category) : std::string("babble"));
			}
		if (h.now - e.arrived > (q == GREETER || q == GOODNIGHT ? 60u : q == SHADOW || q == BODYGUARD || q == CLINGY ? 300u : 220u))
			return done(h, q, e, true);
		const bool tickles = q == CUDDLER || q == BABY_LOVER || q == CARETAKER || q == ELDERS_FRIEND || q == ROMANTIC;
		bool reachable = false;
		if (see(h, t, reachable))
			wish(h, q, QuirkWish::DO, WANT_COMPANY, t, tickles && e.acts == 0 && reachable && !(q == CARETAKER && o->isAsleep()) ? PUSH : WATCH, midX(t), midY(t));
		return;
	}
	if (bringing) {
		const bool toSomeone = q == GENEROUS || q == CARETAKER || q == SHOW_OFF;
		Agent* item = toSomeone || e.item ? e.item.get() : t;
		if (!item || item->isDying() || (item->carriedby && item->carriedby.get() != h.a))
			return done(h, q, e, e.stage == 1 && !toSomeone); // (eaten on the way, or taken)
		if (h.a->carrying.get() != item) {
			if (e.stage == 1) { // (put down)
				if (q == FETCHES && !world.handInvisible && std::fabs(across(midX(item), (float)world.hand()->pointerX())) < 200)
					Achievements::note("good_as_gold", h.l.moniker);
				if (toSomeone) { // (theirs now, if it was put down beside them)
					const bool there = t && std::fabs(across(midX(item), midX(t))) < 200 && std::fabs(midY(item) - midY(t)) < 150;
					if (there && q != SHOW_OFF) {
						Achievements::note(q == GENEROUS ? "whats_mine_is_yours" : "in_good_hands", h.l.moniker);
						if (watching())
							fmt::print("* QUIRKS {} t{} {} gave {} to {} (needs care {:.2f})\n", h.l.moniker, h.now, key(q), classOf(item), monikerOf(creatureOf(t)), needsCare(creatureOf(t)));
					}
					return done(h, q, e, there);
				}
				return done(h, q, e, true);
			}
			if (h.a->carrying)
				return; // (its hands are full)
			return goDo(h, q, item, GET, WANT_CARRY);
		}
		e.stage = 1;
		float x = e.x, y = e.y;
		if (q == FETCHES) {
			x = (float)world.hand()->pointerX(), y = (float)world.hand()->pointerY();
			if (world.handInvisible || std::fabs(across(h.p.x, x)) > 1500)
				return done(h, q, e, false);
			y = h.p.y + std::clamp(y - h.p.y, -190.0f, 190.0f);
		} else if (toSomeone) {
			if (!t || t->isDying())
				return done(h, q, e, false);
			x = midX(t), y = midY(t);
		}
		if (std::fabs(across(h.p.x, x)) < 60 && std::fabs(y - h.p.y) < (toSomeone ? 110 : 200))
			return wish(h, q, QuirkWish::PUT, WANT_CARRY, nullptr, DROP, x, y);
		return wish(h, q, QuirkWish::GO, WANT_CARRY, nullptr, 0, x, y);
	}
	// a place (or where it is)
	if (q == SLEEPWALKER) {
		if (h.c->isAsleep() && !e.stage)
			h.c->setAsleep(false), e.stage = 1;
		if (auto* sk = dynamic_cast<SkeletalCreature*>(h.a))
			sk->setEyesClosed(true);
		if (!e.arrived && closeTo(e.x, e.y, 60)) {
			Achievements::note("walkies", h.l.moniker);
			done(h, q, e, true);
			h.c->addChemical(CHEM_SLEEPY, 120);
			if (auto* sk = dynamic_cast<SkeletalCreature*>(h.a))
				sk->setEyesClosed(false);
			return;
		}
		if (for_ > 500) {
			if (auto* sk = dynamic_cast<SkeletalCreature*>(h.a))
				sk->setEyesClosed(false);
			return done(h, q, e, false);
		}
		return wish(h, q, QuirkWish::GO, 3 * WANT_PLACE, nullptr, 0, e.x, e.y);
	}
	// (at the water's edge it stops where it sees it, not at a spot)
	const bool shore = (q == FISH_WATCHER || q == BEACHCOMBER || q == WATER_BABY) && (h.p.waterWest || h.p.waterEast) && closeTo(e.x, e.y, 260);
	const bool climbed = q == HEIGHTS && (float)e.stage - h.p.y > 150 && !h.p.riding; // (a good way up from where it set out)
	const bool there = shore || climbed || closeTo(e.x, e.y, q == DAYDREAMER || q == DANCER ? 200.0f : 60.0f);
	if (!there && !e.arrived)
		return wish(h, q, QuirkWish::GO, WANT_PLACE, nullptr, 0, e.x, e.y);
	if (!e.arrived)
		e.arrived = h.now;
	if (h.now - e.arrived > stays(q))
		return done(h, q, e, true);
	if (q == DANCER && Dancing::on() && !Dancing::isDancing(h.a) && h.now == e.arrived)
		Dancing::make(h.a, rand_bool() ? DanceSteps::TWIRL : DanceSteps::HIGH_KICKS, nullptr, stays(q));
	wish(h, q, QuirkWish::STAY, q == DANCER || q == DAYDREAMER ? WANT_FEAR : WANT_PLACE, nullptr, WATCH, e.x, e.y);
}

// ---- tastes, fears, and sleep: every time it looks ----
void always(Here& h, int q) {
	const float s = strength(h.c, q);
	auto& p = h.p;
	const int hour = seasonNight();
	auto food = [&](uint32_t tags) {
		// (a taste shows when it could eat; the liked thing is noticed first)
		if (h.d(HUNGER) < 0.2f)
			return;
		if (Agent* a = nearest(h, tags, 700)) {
			bool reachable = false;
			if (see(h, a, reachable) && reachable)
				pull(h, a->category, EAT, 0.18f * s);
			else if (h.d(HUNGER) > 0.35f)
				wish(h, q, QuirkWish::GO, WANT_PLACE, nullptr, 0, midX(a), midY(a));
		}
	};
	auto shy = [&](Agent* a, float near, float want) {
		if (a && std::fabs(across(p.x, midX(a))) < near && std::fabs(midY(a) - p.y) < near / 2)
			wish(h, q, QuirkWish::AWAY, want, nullptr, 0, midX(a), midY(a));
	};
	auto seenFood = [&](auto&& f) {
		for (auto& v : p.visible)
			if (v.edible > 0 && v.agent.get())
				f(v);
	};
	const unsigned int beat = h.now / 4;
	switch (q) {
		case SWEET_TOOTH: food(HONEY); break;
		case CHEESE_FIEND: food(CHEESE); break;
		case ROOT_LOVER: food(ROOT); break;
		case NUT_CRACKER: food(NUT); break;
		case PICKY: {
			static const int dislikes[] = {6, 23, 25};
			const int no = dislikes[std::hash<std::string>{}(h.l.moniker) % 3];
			if (h.d(HUNGER) < 0.75f)
				pull(h, no, EAT, -0.3f * s);
			break;
		}
		case ADVENTUROUS:
			seenFood([&](const SeenAgent& v) {
				auto it = h.l.eaten.find(classOf(v.agent.get()));
				if (const int n = it == h.l.eaten.end() ? 0 : it->second; n < 5 && h.d(HUNGER) > 0.15f)
					pull(h, v.category, EAT, 0.15f * s / (1.0f + n));
			});
			break;
		case BIG_APPETITE: p.drives[HUNGER] = (unsigned char)std::min(255.0f, p.drives[HUNGER] * (1 + 0.3f * s) + 12 * s); break;
		case LIGHT_EATER:
			if (p.drives[HUNGER] < 150)
				p.drives[HUNGER] = (unsigned char)(p.drives[HUNGER] * (1 - 0.35f * s));
			break;
		case COMFORT_EATER:
			if (std::max({h.d(LONELY), h.d(BORED), h.d(FEAR)}) > 0.45f)
				seenFood([&](const SeenAgent& v) { pull(h, v.category, EAT, 0.15f * s); });
			break;
		case MIDNIGHT_SNACKER:
			if (hour == 4) {
				if (h.c->isAsleep() && h.d(HUNGER) > 0.2f && h.now - h.l.wokeAt > 3000 && h.l.wokeAt)
					h.l.wokeAt = h.now, h.c->setAsleep(false), h.c->subChemical(CHEM_SLEEPY, 60);
				if (!h.c->isAsleep() && h.d(HUNGER) > 0.15f)
					seenFood([&](const SeenAgent& v) { pull(h, v.category, EAT, 0.15f * s); });
			}
			break;
		case EASILY_BORED: p.drives[BORED] = (unsigned char)std::min(255.0f, p.drives[BORED] + 45 * s); break;
		case CHEERFUL:
			if (h.d(ANGRY) > 0.1f && beat % 10 == 0)
				h.c->subChemical(CHEM_ANGER, 4);
			break;
		// sleep
		case EARLY_RISER:
			if (hour == 0 && beat % 5 == 0)
				h.c->subChemical(CHEM_SLEEPY, 3);
			else if (hour == 3 && beat % 12 == 0 && h.c->getChemical(CHEM_SLEEPY) < 150 * s)
				h.c->addChemical(CHEM_SLEEPY, 1);
			break;
		case SLEEPYHEAD:
			if (hour == 2 && beat % 6 == 0 && h.c->getChemical(CHEM_SLEEPY) < 190 * s)
				h.c->addChemical(CHEM_SLEEPY, 1);
			break;
		case NIGHT_OWL:
			if (hour == 4 && h.c->getChemical(CHEM_SLEEPY) > 255 - 165 * s)
				h.c->subChemical(CHEM_SLEEPY, 3);
			else if (hour <= 1 && beat % 12 == 0 && h.c->getChemical(CHEM_SLEEPY) < 150 * s)
				h.c->addChemical(CHEM_SLEEPY, 1);
			break;
		case HEAVY_SLEEPER:
			if (h.c->isAsleep() && beat % 6 == 0 && h.d(HUNGER) < 0.6f)
				h.c->addChemical(CHEM_SLEEPY, 1);
			break;
		case LIGHT_SLEEPER:
			if (h.c->isAsleep() && h.l.wokeAt && h.now - h.l.wokeAt > 1200 && h.d(SLEEPY) < 0.7f)
				if (nearestCreature(h, 110, [](oldCreature* o) { return !o->isAsleep(); }))
					h.l.wokeAt = h.now, h.c->setAsleep(false), h.c->subChemical(CHEM_SLEEPY, 40);
			break;
		// voices
		case CHATTERBOX:
		case GRUMBLER:
			if (!h.c->isAsleep() && h.now - h.l.spoke > (unsigned int)(q == CHATTERBOX ? 130 : 500) && rand_float(0, 1) < 0.04f) {
				h.l.spoke = h.now;
				if (q == GRUMBLER)
					say(h.c, "grr");
				else if (h.c->getDecisionId() >= 0 && h.c->getAttentionFocus() && rand_bool())
					say(h.c, fmt::format("self:{}:{}", h.c->getDecisionId(), h.c->getAttentionFocus()->category));
				else
					say(h.c, "babble");
			}
			break;
		// keeping away
		case GRUDGE: shy(bodyOf(about(h.l.moniker, q)), 260, 0.2f); break;
		case BASHFUL:
			for (auto& v : p.visible)
				if (!v.who.empty() && v.familiarity < 0.15f && v.distance < 170) {
					shy(v.agent.get(), 170, 0.1f);
					break;
				}
			break;
		case BEE_SHY: {
			const std::string kind = about(h.l.moniker, q);
			shy(nearest(h, STINGS | BUG, 260, [&](Agent* a) { return kind.empty() ? a->category == 18 : classOf(a) == kind; }), 240, WANT_FEAR);
			break;
		}
		case HAND_SHY:
			if (!world.handInvisible && std::fabs(across(p.x, (float)world.hand()->pointerX())) < 220 && std::fabs(world.hand()->pointerY() - p.y) < 130)
				wish(h, q, QuirkWish::AWAY, WANT_FEAR * 0.6f, nullptr, 0, (float)world.hand()->pointerX(), p.y);
			break;
		case HANDS_PET:
			if (!world.handInvisible && !h.c->isAsleep() && world.hand()) {
				const float hx = (float)world.hand()->pointerX(), hy = (float)world.hand()->pointerY();
				const float dx = std::fabs(across(p.x, hx));
				if (dx > 70 && dx < 900 && std::fabs(hy - p.y) < 200)
					wish(h, q, QuirkWish::GO, WANT_COMPANY * 0.7f, nullptr, 0, hx, p.y);
			}
			break;
		case HATES_WET:
			if (p.waterWest || p.waterEast)
				wish(h, q, QuirkWish::AWAY, WANT_FEAR * 0.5f, nullptr, 0, p.x + (p.waterWest ? -100.0f : 100.0f), p.y);
			break;
		case FEARS_HEIGHTS:
			if (p.dropWest > 90 || p.dropEast > 90)
				wish(h, q, QuirkWish::AWAY, WANT_FEAR * 0.6f, nullptr, 0, p.x + (p.dropWest > p.dropEast ? -100.0f : 100.0f), p.y);
			break;
		case FEARS_LIFTS:
			for (int d : {1, 2, 3})
				pull(h, 27, d, -0.15f * s);
			break;
		case FEARS_THUNDER:
			if (sky() == Weather::THUNDERSTORM && Weather::mixNow() > 0.15f && !p.riding) {
				Held& e = h.l.held[q];
				if (openAir(p.x, p.y + 30)) {
					if (beat % 8 == 0)
						h.c->addChemical(CHEM_MORE_FEAR, (unsigned char)(6 * s));
					if (h.now > e.again) { // (where to hide, looked for now and then)
						e.again = h.now + 300;
						e.on = place(h, e.x, e.y, [](Room&, float x, float f) { return openAir(x, f) ? 0.0f : 1.0f; });
					}
					if (e.on)
						wish(h, q, QuirkWish::GO, WANT_FEAR, nullptr, 0, e.x, e.y);
				} else
					wish(h, q, QuirkWish::STAY, WANT_PLACE, nullptr, WATCH, p.x, p.y);
			}
			break;
		case FEARS_DARK:
			if (hour == 4 && !h.c->isAsleep()) {
				Agent* near = nearestCreature(h, 1200, [&](oldCreature* o) { return !wary(h, o); });
				if (near && std::fabs(across(p.x, midX(near))) > 120)
					wish(h, q, QuirkWish::GO, WANT_FEAR * 0.7f, nullptr, 0, midX(near), midY(near));
				else if (!near && beat % 20 == 0)
					h.c->addChemical(CHEM_MORE_FEAR, (unsigned char)(6 * s));
			}
			break;
		case GENTLE: pull(h, 36, HIT, -1.0f); break;
		case BODYGUARD:
			if (p.defendFrom)
				p.defendWeight = std::max(p.defendWeight, 0.8f * s);
			break;
		case PEACEMAKER:
			for (auto& f : s_fights)
				if (h.now - f.tick < 120 && f.who.get() != h.a && f.other.get() != h.a && std::fabs(across(p.x, f.x)) < 700 && std::fabs(f.y - p.y) < 150) {
					if (std::fabs(across(p.x, f.x)) > 40)
						wish(h, q, QuirkWish::GO, WANT_FEAR, nullptr, 0, f.x, f.y);
					else {
						// (between them: the anger goes out of it)
						for (Agent* a : {f.who.get(), f.other.get()})
							if (oldCreature* o = a ? creatureOf(a) : nullptr)
								o->subChemical(CHEM_ANGER, 25);
						Achievements::note("break_it_up", h.l.moniker);
						f.tick = 0;
					}
					break;
				}
			break;
		default: break;
	}
}

// ---- the achievements that count them (every ten seconds a creature) ----
// a quirk that is a way of being, with nothing to set out and do: it is seen
// in who lives with it, in about ten minutes
bool wayOfBeing(int q) {
	switch (q) {
		case SWEET_TOOTH: case CHEESE_FIEND: case PICKY: case ADVENTUROUS: case MIDNIGHT_SNACKER: case ROOT_LOVER: case NUT_CRACKER: case BIG_APPETITE: case LIGHT_EATER:
		case COMFORT_EATER: case EASILY_BORED: case CHEERFUL: case GRUMBLER: case CHATTERBOX: case QUIET_ONE: case EARLY_RISER: case SLEEPYHEAD: case NIGHT_OWL: case HEAVY_SLEEPER:
		case LIGHT_SLEEPER: case GRUDGE: case LOYAL: case FICKLE: case BASHFUL: case HANDS_PET: case HAND_SHY: case PEACEMAKER: case TOY_JEALOUS: return true;
		default: return isFear(q);
	}
}
void seen(Here& h) {
	const auto& mine = h.c->quirksShown;
	for (int q : mine)
		if (wayOfBeing(q) && rand_float(0, 60) < 1)
			counted(q, h.l.moniker);
	if ((int)mine.size() >= MOST_SHOWN)
		Achievements::note("quite_the_character", h.l.moniker);
	if (mine.empty() || Achievements::earned("made_for_each_other"))
		return;
	for (auto& [m, b] : h.c->bonds)
		if (b.mate)
			if (Agent* a = bodyOf(m))
				if (oldCreature* o = creatureOf(a); o && o->isAlive())
					for (int q : o->quirksShown)
						if (std::find(mine.begin(), mine.end(), q) != mine.end())
							return Achievements::note("made_for_each_other", h.l.moniker, name(q));
}

// ---- what life teaches ----
void learn(Here& h) {
	auto& p = h.p;
	Life& l = h.l;
	const bool young = (int)h.c->getStage() <= 1;
	if (p.handPat) {
		if (young)
			lived(h.c, HANDS_PET, 0.09f);
		ease(l.moniker, HAND_SHY, 0.05f);
	}
	if (p.handSlap)
		lived(h.c, HAND_SHY, 0.16f);
	const bool aboard = h.a->invehicle && !dynamic_cast<Lift*>(h.a->invehicle.get()), inLift = h.a->invehicle && !aboard;
	for (auto& s : p.stimuli) {
		Agent* from = s.source.get();
		float harm = 0;
		bool help = false;
		for (int i = 0; i < 4; i++) {
			const int ch = s.feltChem[i];
			if (ch == CHEM_MORE_PAIN || ch == CHEM_MORE_INJURY || ch == CHEM_MORE_FEAR)
				harm += s.feltAmount[i] / 255.0f;
			help |= ch >= 35 && ch <= 51 && s.feltAmount[i] > 0;
		}
		if (harm > 0.08f) {
			if (young && dark())
				lived(h.c, FEARS_DARK, 0.35f);
			if (inLift)
				lived(h.c, FEARS_LIFTS, 0.5f);
			l.hurtAboard |= aboard;
		}
		if (!from || from == h.a)
			continue;
		if (harm > 0.03f && from->family == 2 && (from->category == 17 || from->category == 18))
			lived(h.c, BEE_SHY, 0.35f, classOf(from));
		oldCreature* o = from->family == 4 ? creatureOf(from) : nullptr;
		if (!o)
			continue;
		const std::string them = monikerOf(o);
		if (harm > 0.03f) {
			lived(h.c, GRUDGE, std::min(0.14f, harm / 2), them);
			s_fights.push_back({p.x, p.y, h.now, AgentRef(from), AgentRef(h.a)});
			while (s_fights.size() > 12)
				s_fights.pop_front();
			// (those who see it)
			for (Agent* a : world.creaturesNow()) {
				if (!a || a == h.a || a == from || a->isDying() || std::fabs(across(p.x, midX(a))) > 350 || std::fabs(midY(a) - p.y) > 150)
					continue;
				oldCreature* w = creatureOf(a);
				if (!w || !w->isAlive() || w->isAsleep())
					continue;
				if ((int)w->getStage() <= 1)
					lived(w, PEACEMAKER, 0.12f);
				if (const Bond* b = Relationships::bondOf(w, l.moniker); b && (b->friend_ || b->mate))
					lived(w, BODYGUARD, 0.3f, l.moniker);
			}
		} else if (help && harm == 0) {
			if (std::max({h.d(FEAR), h.d(LONELY), h.d(PAIN)}) > 0.35f)
				lived(h.c, SHADOW, 0.12f, them);
			if (young && h.a->genus == 2 && from->genus == 1)
				lived(h.c, GENTLE, 0.2f);
		}
	}
	if (p.fellHurt > 0.05f)
		lived(h.c, FEARS_HEIGHTS, p.fellHurt > 0.45f ? 1.0f : 0.35f);
	// under water, its breath going
	if (p.inWater && !p.breathesWater && p.breath < 0.35f) {
		if (!l.ducked)
			lived(h.c, HATES_WET, 0.4f);
		if (p.breath < 0.08f && l.ducked)
			lived(h.c, HATES_WET, 0.02f);
		l.ducked = true;
	} else if (p.breath > 0.9f)
		l.ducked = false;
	// a trip
	if (aboard && !l.vehicle)
		l.vehicle = AgentRef(h.a->invehicle.get()), l.boarded = h.now, l.hurtAboard = false;
	else if (!h.a->invehicle && l.boarded) {
		if (h.now - l.boarded > 60 && !l.hurtAboard)
			lived(h.c, SAILOR, 0.34f);
		l.vehicle.clear(), l.boarded = 0;
	}
	if (h.now - l.sampled < 100)
		return;
	// ---- every ten seconds: how it is living
	l.sampled = h.now;
	seen(h);
	const bool calm = h.d(FEAR) < 0.2f && h.d(PAIN) < 0.2f;
	if (young && calm && h.d(HUNGER) < 0.45f && !p.riding && !p.carried) {
		// (within the same stretch of floor)
		float hx = 0, hy = 0;
		std::string spot = learning(l.moniker, HOMEBODY);
		if (std::sscanf(spot.c_str(), "%f,%f", &hx, &hy) != 2 || std::fabs(across(hx, p.x)) > 300 || std::fabs(hy - p.y) > 120)
			spot = fmt::format("{:.0f},{:.0f}", p.x, p.y);
		lived(h.c, HOMEBODY, 0.011f, spot);
	}
	if (young && h.d(LONELY) > 0.5f)
		lived(h.c, CLINGY, 0.012f);
	if (!young) {
		if (h.d(LONELY) > 0.5f)
			l.lonely += 100;
		else if (l.lonely > 20)
			l.lonely -= 20;
		int friends = 0;
		for (auto& [m, b] : h.c->bonds)
			friends += b.friend_ || b.mate;
		if (l.friends >= 0 && friends > l.friends && l.lonely >= 6000) {
			lived(h.c, MATCHMAKER, 1);
			l.lonely = 0;
		}
		l.friends = friends;
	}
	// fears wear off, slowly, and faster where nothing came of what it dreaded
	if (calm)
		for (int q = 0; q < QUIRKS; q++)
			if (isFear(q) && has(h.c, q)) {
				bool faced = false;
				switch (q) {
					case FEARS_DARK: faced = dark(); break;
					case FEARS_THUNDER: faced = sky() == Weather::THUNDERSTORM; break;
					case HATES_WET: faced = p.waterWest || p.waterEast || p.inWater; break;
					case FEARS_LIFTS: faced = inLift; break;
					case FEARS_HEIGHTS: faced = p.dropWest > 90 || p.dropEast > 90; break;
					default: break;
				}
				ease(l.moniker, q, faced ? 0.006f : 0.0008f);
			}
}

} // namespace

void lookedFor() {
	s_things.clear();
	s_thingsRead = 0;
	s_kept.clear();
	s_trodden.clear();
	s_fights.clear();
	s_music.clear();
	s_seen.clear();
}

void urge(oldCreature* c, int q) {
	Held& e = lifeOf(c).held[q];
	e.on = false, e.itch = 1, e.again = 0;
	e.noGood.clear();
	if (q == BOXER)
		c->addChemical(CHEM_ANGER, 150);
	if (q == SLEEPWALKER) {
		c->addChemical(CHEM_SLEEPY, 220);
		c->setAsleep(true);
		lifeOf(c).wokeAt = world.tickcount > 500 ? world.tickcount - 500 : 1;
	}
}

bool nearestShade(oldCreature* c, MindPerception& p, float& x, float& y) {
	if (!c || !c->getAgent())
		return false;
	Here h{c, c->getAgent(), p, lifeOf(c), world.tickcount};
	return place(h, x, y, [](Room&, float at, float f) { return openAir(at, f) ? 0.0f : 1.0f; }, 2500);
}

void look(oldCreature* c, MindPerception& p) {
	if (!c || !c->isAlive() || !c->getAgent() || p.self.empty())
		return;
	// (kept with the quirks off too: nearestShade asks)
	if (!p.carried && !p.riding && !p.falling && !p.flying && !p.inWater && world.map)
		if (auto r = world.map->roomAt(p.x, p.y))
			s_trodden.insert((int)r->id);
	if (!on())
		return;
	Life& l = lifeOf(c);
	l.moniker = p.self;
	const unsigned int now = world.tickcount;
	Here h{c, c->getAgent(), p, l, now};
	if (c->isAsleep()) {
		if (!l.wokeAt)
			l.wokeAt = now; // (when it dropped off, or last stirred)
	} else
		l.wokeAt = 0;
	learn(h);
	(void)strength(c, 0); // (which show now)
	const float passed = l.looked && now > l.looked ? std::min(100.0f, (float)(now - l.looked)) : 4.0f;
	l.looked = now;
	const bool free = !p.carried && !p.riding && !p.falling && !c->unconscious;
	for (uint8_t n : std::vector<uint8_t>(c->quirksShown)) {
		const int q = n;
		if (!free && q != SAILOR)
			continue;
		always(h, q);
		if (c->isAsleep() && q != SLEEPWALKER)
			continue;
		if (q == FEARS_THUNDER)
			continue; // (all of it in always())
		auto [it, fresh] = l.held.try_emplace(q);
		Held& e = it->second;
		if (fresh)
			e.itch = rand_float(0.2f, 0.9f);
		if (!e.on) {
			e.itch = std::min(1.0f, e.itch + passed / period(q));
			if (e.itch < 1 || now < e.again || (p.inWater && !p.breathesWater))
				continue;
			e.stage = e.acts = 0, e.arrived = 0;
			h.held = &e;
			const bool begun = begin(h, q, e);
			h.held = nullptr;
			if (!begun) {
				if (watching())
					fmt::print("* QUIRKS {} t{} {} finds nothing at {:.0f},{:.0f} (hour {}, sky {}, hand {}, hunger {:.2f} anger {:.2f})\n", l.moniker, now, key(q), p.x, p.y, seasonNight(), (int)sky(), !world.handInvisible, h.d(HUNGER), h.d(ANGRY));
				e.again = now + 200 + (unsigned int)rand_int32(0, 100);
				continue;
			}
			e.on = true, e.since = now;
			if (watching())
				fmt::print("* QUIRKS {} t{} {} begins{}\n", l.moniker, now, key(q), e.target ? fmt::format(" ({} at {:.0f},{:.0f})", classOf(e.target.get()), midX(e.target.get()), midY(e.target.get())) : fmt::format(" (place {:.0f},{:.0f})", e.x, e.y));
		}
		goOn(h, q, e);
	}
}

void acted(oldCreature* c, int decision, Agent* it) {
	if (!c || !it || !on() || !c->getAgent() || !c->quirkLife)
		return;
	Life& l = lifeOf(c);
	Agent* me = c->getAgent();
	const unsigned int now = world.tickcount;
	for (auto& [q, e] : l.held)
		if (e.on && e.target.get() == it && decision != WATCH) {
			e.acts++;
			if (q == BALL_MAD && is(it, 2, 13, {5}))
				Achievements::note("new_balls_please", l.moniker);
		} else if (e.on && q == SPINNER && e.target.get() == it)
			e.acts += e.acts > 0;
	const uint32_t tags = tagsOf(it);
	const bool uses = decision == PUSH || decision == PULL || decision == HIT;
	auto drive = [&](int d) { return c->getDrive(d) / 255.0f; };
	if (uses && (tags & TOY)) {
		if ((int)c->getStage() <= 1)
			lived(c, TRUE_TOY, 0.1f, classOf(it));
		if ((tags & BAG) && drive(ANGRY) > 0.3f)
			lived(c, BOXER, 0.27f);
		// one that was using it may mind
		for (Agent* a : world.creaturesNow()) {
			oldCreature* o = a && a != me && !a->isDying() ? creatureOf(a) : nullptr;
			if (!o || !o->quirkLife || !has(o, TOY_JEALOUS) || o->isAsleep())
				continue;
			Life& ol = lifeOf(o);
			if (ol.lastToy.get() != it || now - ol.lastToyAt > 900 || std::fabs(across(midX(a), midX(it))) > 500)
				continue;
			Held& e = ol.held[TOY_JEALOUS];
			if (!e.on && now > e.again) {
				o->addChemical(CHEM_ANGER, 70);
				say(o, "grr");
				e.on = true, e.since = now, e.acts = 0, e.arrived = 0, e.target = AgentRef(it);
			}
		}
		l.lastToy = AgentRef(it), l.lastToyAt = now;
	}
	if (uses && (tags & INSTRUMENT)) {
		s_music.push_back({midX(it), midY(it), now, AgentRef(me), AgentRef(it)});
		while (s_music.size() > 12)
			s_music.pop_front();
	}
	if (decision == EAT) {
		l.eaten[classOf(it)]++;
		// (a good meal when it was very hungry: something to dance about)
		if (drive(HUNGER) > 0.75f)
			Dancing::goodNews(c, 0.5f, "food at last");
		if (drive(HUNGER) < 0.35f && std::max({drive(LONELY), drive(BORED), drive(FEAR)}) > 0.5f)
			lived(c, COMFORT_EATER, 0.2f);
		if (it->category == 25 || it->category == 23)
			lived(c, GARDENER, 0.03f);
	}
	if ((tags & (CRITTER | BUG)) && (uses || decision == COME) && std::max(drive(LONELY), drive(BORED)) > 0.3f)
		lived(c, PET_KEEPER, 0.16f, classOf(it));
}

bool isInstrument(Agent* a) {
	return a && (tagsOf(a) & INSTRUMENT);
}
bool isMachine(Agent* a) {
	return a && (tagsOf(a) & MACHINE);
}

void luck(oldCreature* c, int decision, int category, float reward, bool surprise) {
	if (surprise && reward > 0 && category > 1 && category < 36 && (decision == PUSH || decision == PULL))
		lived(c, SUPERSTITIOUS, 0.3f, fmt::format("{}-{}", decision, category));
}

void died(oldCreature* c) {
	if (!c || !on() || !c->getAgent())
		return;
	const std::string who = monikerOf(c);
	if (who.empty())
		return;
	const std::string spot = fmt::format("{:.0f},{:.0f}", midX(c->getAgent()), midY(c->getAgent()));
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		oldCreature* o = a && a != c->getAgent() && !a->isDying() ? creatureOf(a) : nullptr;
		if (!o || !o->isAlive())
			continue;
		const Bond* b = Relationships::bondOf(o, who);
		const std::string mine = monikerOf(o);
		const bool child = world.history->hasMoniker(who) && (world.history->getMoniker(who).mother == mine || world.history->getMoniker(who).father == mine);
		if (b && !b->enemy && (b->mate || b->affinity > 0.5f || (b->friend_ && b->affinity > 0.35f) || (child && b->affinity > 0.2f)))
			lived(o, MOURNER, b->mate || child ? 1.0f : 0.6f, spot);
	}
}

void struck(float x, float y) {
	if (!on())
		return;
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		oldCreature* o = a && !a->isDying() ? creatureOf(a) : nullptr;
		if (!o || !o->isAlive())
			continue;
		const float d = std::hypot(across(x, midX(a)), midY(a) - y);
		if (d < 350)
			lived(o, FEARS_THUNDER, d < 70 ? 1.0f : 0.5f);
	}
}

} // namespace Quirks
