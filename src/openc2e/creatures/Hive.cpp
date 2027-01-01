/*
 *  Hive.cpp
 *  openc2e
 *
 *  The hivemind: members of a hive learn from each other's experience
 *  (see Hive.h). Our own design.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "Hive.h"

#include "Agent.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/Experiments.h"
#include "creatures/HeadSigns.h"
#include "creatures/HeartSign.h"
#include "creatures/HiveSign.h"
#include "creatures/Pheromones.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <memory>
#include <sstream>

namespace Hive {

namespace {

// not flooded: a member takes in at most BURST lessons at once, and one
// more every REFILL world ticks after
const float BURST = 3.0f;
const unsigned int REFILL = 20;
// "near": no lesson heard below this share of the scent where it was made
const float FAINTEST = 0.05f;

struct Bucket {
	float tokens = BURST;
	unsigned int at = 0;
};
std::map<int, Bucket> s_buckets; // by UNID
// (counted for the report)
long s_shared = 0, s_letGo = 0, s_joined = 0, s_known = 0;

// a lesson the member would learn next to nothing from (it already expects
// what was felt, to within NEWS on every drive felt) takes up none of what it
// can take in: the cap is spent on news (a member's 400th meal of the same
// food crowded out another's first taste of a new one: 92% of lessons were
// let go in a world-wide hive of 85, 2026-12-11)
constexpr float NEWS = 0.05f;
bool isNews(oldCreature* o, const MindLesson& l) {
	for (int i = 0; i < 17; i++) {
		if (!l.felt[i])
			continue;
		const float e = o->getMind()->expectedChange(l.category, l.decision, i);
		if (std::isnan(e) || std::fabs(l.change[i] - e) >= NEWS)
			return true;
	}
	return false;
}

// every hive's members this tick (looked up once a tick, not once a lesson)
struct Member {
	std::weak_ptr<Agent> agent;
	std::string hive;
};
std::vector<Member> s_members;
unsigned int s_membersAt = 0;
bool s_membersKnown = false;


bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_HIVE") != nullptr;
	return w;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(oldCreature* c) {
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

// a creature that can learn or teach now: alive, a mind, not in the cabinet
oldCreature* livingMember(Agent* a) {
	if (!a || a->family != 4 || a->isDying() || Experiments::frozen(a))
		return nullptr;
	oldCreature* c = creatureOf(a);
	return c && c->isAlive() && c->getMind() ? c : nullptr;
}

// one more lesson taken in by this member now, if it has room for it
bool takeIn(Agent* a) {
	Bucket& b = s_buckets[a->getUNID()];
	const unsigned int now = world.tickcount;
	if (now > b.at)
		b.tokens = std::min(BURST, b.tokens + (float)(now - b.at) / (float)REFILL);
	b.at = now;
	if (b.tokens < 1.0f)
		return false;
	b.tokens -= 1.0f;
	return true;
}

std::shared_ptr<Room> roomOf(Agent* a) {
	if (!world.map || !a)
		return nullptr;
	return world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
}

void report() {
	static const char* r = devenv("OPENC2E_HIVE_REPORT");
	if (!r)
		return;
	bool now = false;
	{
		std::stringstream ss(r);
		std::string t;
		while (std::getline(ss, t, ','))
			now |= !t.empty() && (unsigned int)atol(t.c_str()) == world.tickcount;
	}
	if (!now)
		return;
	fmt::print("* HIVE SUMMARY t{}: {} lessons shared, {} let go, {} already known, {} joined by a kiss\n", world.tickcount, s_shared, s_letGo, s_known, s_joined);
	for (auto& a : world.agents) {
		oldCreature* c = a ? livingMember(a.get()) : nullptr;
		if (!c)
			continue;
		Pheromones::HiveRule h;
		const bool in = Pheromones::hiveFor(a.get(), c, &h);
		// what it expects eating each kind of thing to do to its hunger
		// (CATEGORY/TRIES/CHANGE), tried or not
		MindView v;
		std::map<int, int> tries;
		if (c->getMind()->view(v))
			for (auto& l : v.lessons)
				if (l.who.empty() && l.decision == 12)
					tries[l.category] = l.count;
		std::string eat;
		for (int cat = 0; cat <= 40; cat++) {
			const float e = c->getMind()->expectedChange(cat, 12, 2);
			if (!std::isnan(e))
				eat += fmt::format(" {}/{}/{:.4f}", cat, tries.count(cat) ? tries[cat] : 0, e);
		}
		fmt::print("* HIVE REPORT t{} {} unid {} genus {} {} stage {} at {:.0f} {:.0f} hunger {} hive {} |{}\n", world.tickcount, monikerOf(c), a->getUNID(), (int)a->genus, c->isFemale() ? "female" : "male",
			(int)c->getStage(), a->x, a->y, (int)c->getDrive(2), in ? h.name : "-", eat);
	}
}

} // namespace

void reset() {
	s_buckets.clear();
	s_shared = s_letGo = s_joined = s_known = 0;
	s_members.clear();
	s_membersKnown = false;
	HiveSign::reset();
	HeartSign::reset();
	HeadSigns::reset();
}

void tick() {
	if (engine.version != 2)
		return;
	report();
	HiveSign::tick();
	// (members gone: their buckets too, now and then)
	if (world.tickcount % 6000 == 0)
		for (auto it = s_buckets.begin(); it != s_buckets.end();)
			it = world.tickcount - it->second.at > 6000 ? s_buckets.erase(it) : std::next(it);
}

float reach(Agent* from, const std::string& fromMoniker, Agent* to, bool world_) {
	if (world_)
		return 1.0f;
	std::shared_ptr<Room> there = roomOf(from), here = roomOf(to);
	if (!there || !here)
		return 0.0f;
	if (there == here)
		return 1.0f;
	// as far as its own scent carries: the level where the other is against
	// the level where it is
	const float source = Pheromones::signatureIn(*there, fromMoniker);
	if (source <= 0.0f)
		return 0.0f;
	const float k = std::min(1.0f, Pheromones::signatureIn(*here, fromMoniker) / source);
	return k < FAINTEST ? 0.0f : k;
}

namespace {
const std::vector<Member>& members() {
	if (s_membersKnown && s_membersAt == world.tickcount)
		return s_members;
	s_members.clear();
	s_membersKnown = true;
	s_membersAt = world.tickcount;
	for (auto& a : world.agents) {
		oldCreature* o = a ? livingMember(a.get()) : nullptr;
		Pheromones::HiveRule h;
		if (o && Pheromones::hiveFor(a.get(), o, &h))
			s_members.push_back({a, h.name});
	}
	return s_members;
}
} // namespace

void lessons(Agent* creature, oldCreature* c, const std::vector<MindLesson>& ls) {
	if (ls.empty() || engine.version != 2 || !Pheromones::anyHive() || !livingMember(creature))
		return;
	Pheromones::HiveRule h;
	if (!Pheromones::hiveFor(creature, c, &h) || h.weight <= 0.0f)
		return;
	const std::string mon = monikerOf(c);
	for (auto& m : members()) {
		std::shared_ptr<Agent> a = m.agent.lock();
		if (!a || a.get() == creature || m.hive != h.name)
			continue;
		oldCreature* o = livingMember(a.get());
		if (!o)
			continue;
		const float k = reach(creature, mon, a.get(), h.world) * h.weight;
		if (k <= 0.0f)
			continue;
		for (auto& l : ls) {
			if (!isNews(o, l)) {
				s_known++;
				continue;
			}
			if (!takeIn(a.get())) {
				s_letGo++;
				if (watching())
					fmt::print("* HIVE t{} {} -> {}: {} on category {} let go (taking in too much)\n", world.tickcount, mon, monikerOf(o), l.decision, l.category);
				break;
			}
			if (watching())
				fmt::print("* HIVE t{} {} -> {} ({}, share {:.2f}): action {} on category {}\n", world.tickcount, mon, monikerOf(o), h.name, k, l.decision, l.category);
			o->getMind()->hiveLearn(l, k);
			s_shared++;
			HiveSign::lesson(creature, a.get()); // (seen: their signs brighten)
		}
	}
}

bool kissed(Agent* a, Agent* b) {
	if (engine.version != 2 || !a || !b || a == b || !Pheromones::anyHive())
		return false;
	oldCreature* ca = livingMember(a);
	oldCreature* cb = livingMember(b);
	if (!ca || !cb)
		return false;
	Pheromones::HiveRule ha, hb;
	const bool ina = Pheromones::hiveFor(a, ca, &ha), inb = Pheromones::hiveFor(b, cb, &hb);
	if (ina == inb) {
		if (watching() && ina)
			fmt::print("* HIVE t{} kiss: {} ({}) and {} ({}): {}\n", world.tickcount, monikerOf(ca), ha.name, monikerOf(cb), hb.name,
				ha.name == hb.name ? "one hive already" : "two hives do not merge");
		return false;
	}
	Agent* member = ina ? a : b;
	Agent* other = ina ? b : a;
	const Pheromones::HiveRule& h = ina ? ha : hb;
	const std::string memberMon = monikerOf(ina ? ca : cb), otherMon = monikerOf(ina ? cb : ca);
	if (h.join == 2 || (h.join == 0 && member->genus != other->genus)) {
		if (watching())
			fmt::print("* HIVE t{} kiss: {} not let into {} ({})\n", world.tickcount, otherMon, h.name, h.join == 2 ? "joins none" : "not its kind");
		return false;
	}
	std::string why;
	const bool joined = Experiments::joinHive(otherMon, memberMon, h.name, &why);
	s_membersKnown = false; // (one more member, from now)
	s_joined += joined ? 1 : 0;
	fmt::print("* HIVE JOINED t{} {} {} {} by a kiss with {}: {}\n", world.tickcount, otherMon, joined ? "joins" : "does not join", h.name, memberMon, why);
	return joined;
}

} // namespace Hive
