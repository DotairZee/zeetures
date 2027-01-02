/*
 *  Disease.cpp
 *  openc2e
 *
 *  Bacteria and disease for Creatures 2 worlds. See Disease.h.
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

#include "Disease.h"
#include "creatures/Achievements.h"
#include "creatures/Kinds.h"
#include "common/devenv.h"

#include "Agent.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "Spray.h"
#include "World.h"
#include "creatures/CreatureSpeech.h"
#include "common/Random.h"
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "fileformats/genomeFile.h"
#include "creatures/Experiments.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fmt/core.h>
#include <map>
#include <ostream>

namespace Disease {

namespace {

// ---- tuning (a nuisance, not a killer: owner, 2026-11-21) ----
const unsigned int stepTicks = 50; // the work is done every 50 world ticks (5 s)
const float caveLevel = 25.0f; // germs a pitch-dark room keeps of each cave strain
const float darkLight = 80.0f; // rooms darker than this keep cave germs, the darker the more
const float growth = 0.02f; // share of the gap to a room's level made up each step
const float decay = 0.004f; // share lost each step in the dark, more in light
const float seep = 0.002f; // share of the difference passed through an open doorway each step
const float rotShare = 0.5f; // rotting food (organic nutrient above the room's own) feeds rot strains
const float rotLevel = 40.0f;
const float shedIll = 0.8f, shedCarrier = 1.5f; // germs a step from an ill creature, a carrying grendel
const float catchRate = 0.015f; // chance a step at full germs, without antibodies
const int immuneAntibody = 60; // this much of a strain's antibody and it cannot be caught
const int recoveredAntibody = 90; // and this much ends an illness
const unsigned int longestIllness = 36000; // ticks (an hour): over by then whatever the antibodies
// the immune system remembers (Caitlin, 2026-12-04: "the more times a norn
// gets a specific illness the longer lasting the immunity"): from the second
// time a creature gets over a strain, its antibody is kept at the immune
// level for this long after, times the times before, up to rememberMost
const unsigned int rememberTicks = 18000; // 30 minutes
const int rememberMost = 6; // (3 hours)
// Only the body's own fight is remembered (owner, 2026-12-13, Caitlin's
// question, "do norns build better immunity if they reach 99% antibodies by
// themselves?", in the research-informed form he chose). In life, antibody
// given from outside (a mother's, an infusion's: passive immunity)
// protects at once but fades within weeks and leaves no memory; memory
// cells come only from the body's own answer to the germ (active
// immunity), and antibody given early can even blunt that answer. So
// antibody put into a creature from outside (an injection, a kit, a
// script, an object: oldCreature::antibodyGiven) is kept apart as
// "given": it protects as any antibody does, and can end an illness, but
// on top of its chemical's own half-life it fades by half every
// givenHalfLife ticks. When an illness is over, the share of the strain's
// antibody the body made itself is what it learns: each time counts as
// that share of a time (all its own, one whole time; all given, none),
// and the immunity it keeps afterwards grows with those shares, as the
// times did before. Rescued early with an injection, it is well sooner
// but has made little of its own, and learns little.
const unsigned int givenHalfLife = 9000; // ticks (15 minutes)
const int antigenDose = 3, toxinDose = 16; // a step, while ill (histamine A must pass 58 to set off a sneeze: 12 never did)
const int mostAtOnce = 2; // illnesses one creature can have at once
const float sneezeReach = 160.0f, sneezeHeight = 90.0f, sneezeCatch = 0.015f;
const float rottenCatch = 0.3f; // chance of catching a rot strain from eating one rotten fruit, without antibodies
const unsigned int newStrainEvery = 30000; // ticks between chances of a new strain
const float newStrainChance = 0.3f;
const size_t mostStrains = 8, fewestStrains = 4;

bool off() {
	static const bool o = devenv("OPENC2E_NO_DISEASE") != nullptr;
	return o;
}
bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_DISEASE") != nullptr;
	return w;
}

int s_organHarm = -1; // -1: not read yet

std::vector<Strain> s_strains;
int s_nextId = 1;
unsigned int s_lastNew = 0;
std::map<int, std::map<int, float>> s_germs; // room -> strain -> germs (0-255)
std::map<std::string, std::vector<Illness>> s_ill; // moniker -> illnesses
struct Remembered {
	int times = 0; // times got over
	unsigned int until = 0; // world tick its antibody is kept up till
	float learnt = 0; // the times, each counted by the share of the antibody its own body made
};
// given antibody, by moniker: how much of each antibody (240-247) came from
// outside, and its level when last looked at
struct Given {
	float amount[8] = {}, level[8] = {}, carry[8] = {};
};
std::map<std::string, Given> s_given;
std::map<std::string, std::map<int, Remembered>> s_remembered; // moniker -> strain -> what its immune system remembers
std::map<std::string, int> s_carrier; // grendel moniker -> strain

int antibodyChem(const Strain& s) {
	return 240 + s.antigen;
}
int antigenChem(const Strain& s) {
	return 248 + s.antigen;
}

Strain* findStrain(int id) {
	for (auto& s : s_strains)
		if (s.id == id)
			return &s;
	return nullptr;
}

void seed() {
	// the first strains, on antigens no creature is born immune to (the
	// standard genomes start with antibodies 0, 1, 3 and 4)
	s_strains = {
		{1, 2, 232, 0}, // a sneezing cold, from the caves
		{2, 5, 233, 1}, // a cough, from rotting food
		{3, 6, 235, 2}, // a fever, carried by grendels
		{4, 7, 234, 0}, // sleeping sickness, from the caves
	};
	s_nextId = 5;
	s_lastNew = world.worldtickcount; // (the first new strain an hour or so on, not at once)
}

struct Body {
	Agent* agent = nullptr;
	oldCreature* c = nullptr;
	std::string moniker;
	std::shared_ptr<Room> room;
	float cx = 0, cy = 0;
};

// It catches it by this chance, a weak immune system's many times more
// (Inbreeding.h), and is noted when only that did it.
bool catches(const Body& b, const Strain& s, float chance);

std::vector<Body> livingCreatures() {
	std::vector<Body> out;
	if (!world.history || !world.map)
		return out;
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		if (!ca || a->isDying() || Experiments::frozen(a.get())) // (frozen in the cryo cabinet: its illness waits, and it spreads none)
			continue;
		auto* c = dynamic_cast<oldCreature*>(ca->getCreature());
		if (!c || !c->isAlive())
			continue;
		Body b;
		b.agent = a.get();
		b.c = c;
		b.moniker = world.history->findMoniker(c->getGenome());
		if (b.moniker.empty())
			continue;
		b.cx = a->x + a->getWidth() / 2.0f;
		b.cy = a->y + a->getHeight() / 2.0f;
		b.room = world.map->roomAt(b.cx, b.cy);
		out.push_back(b);
	}
	return out;
}

void announce(int kind, const std::string& mon, oldCreature* c, const Strain& s) {
	if (!world.history || !world.history->hasMoniker(mon))
		return;
	size_t before = world.history->notices.size();
	world.history->logLife(kind, mon, (int)c->getStage());
	if (world.history->notices.size() > before) {
		world.history->notices.back().cause = s.name();
		world.history->lifelog.back().cause = s.name();
	}
}

bool canCatch(oldCreature* c, Agent* a, const std::string& mon, const Strain& s) {
	if (Kinds::carriesGerms(a)) // grendels carry, they do not fall ill (C1 grendels can: Kinds.h)
		return false;
	auto& ill = s_ill[mon];
	if ((int)ill.size() >= mostAtOnce)
		return false;
	for (auto& i : ill)
		if (i.strain == s.id)
			return false;
	return c->getChemical((unsigned char)antibodyChem(s)) < immuneAntibody;
}

void catchIt(const Body& b, const Strain& s, const char* how) {
	s_ill[b.moniker].push_back({s.id, world.worldtickcount});
	if (watching())
		fmt::print("* DISEASE {} caught {} ({}) at {:.0f},{:.0f}\n", b.moniker, s.name(), how, b.cx, b.cy);
	announce(lifeLogEntry::fellIll, b.moniker, b.c, s);
	world.history->tell(b.moniker, storyEntry::fellIll, "", s.name());
	Kinds::noteCaught(b.c); // (near a grendel lately: it learns to be wary)
}

bool catches(const Body& b, const Strain& s, float chance) {
	const float r = rand_float(0, 1);
	if (r >= chance * b.c->inborn.catching * CoatEffects::catching(b.c->coat.coat))
		return false;
	if (r >= chance)
		Inbreeding::noteTrouble(b.moniker, "weakimmunity", fmt::format("they caught {}, which they might have fought off.", s.name()));
	return true;
}

void addGerms(int room, int strain, float amount) {
	float& g = s_germs[room][strain];
	g = std::clamp(g + amount, 0.0f, 255.0f);
}

void roomsStep() {
	const auto& rooms = world.map->getRooms();
	std::map<int, std::map<int, float>> next = s_germs;
	for (auto& rp : rooms) {
		Room& r = *rp;
		int id = (int)r.id;
		float dark = std::clamp(1.0f - (float)r.lite / darkLight, 0.0f, 1.0f);
		float rot = std::min(rotLevel, std::max(0.0f, (float)(r.ontr - std::max(0, r.ontrBase))) * rotShare);
		bool water = r.type == 2;
		for (auto& s : s_strains) {
			float g = 0;
			auto it = s_germs.find(id);
			if (it != s_germs.end()) {
				auto jt = it->second.find(s.id);
				if (jt != it->second.end())
					g = jt->second;
			}
			float level = 0;
			if (!water) {
				if (s.home == 0)
					level = caveLevel * dark;
				else if (s.home == 1)
					level = rot * (0.5f + 0.5f * dark);
			}
			float d = 0;
			if (g < level)
				d += growth * (level - g);
			d -= g * decay * (1.0f + (float)r.lite / 64.0f) * (water ? 4.0f : 1.0f);
			// seeping through open doorways (half the difference, each way)
			for (auto& [n, door] : r.getDoors()) {
				if (!n || door.perm <= 0 || n.get() == &r)
					continue;
				float gn = 0;
				auto nt = s_germs.find((int)n->id);
				if (nt != s_germs.end()) {
					auto kt = nt->second.find(s.id);
					if (kt != nt->second.end())
						gn = kt->second;
				}
				float open = std::min(door.perm, 255) / 255.0f;
				d += seep * open * 0.5f * (gn - g);
			}
			if (g + d > 0.05f || next[id].count(s.id))
				next[id][s.id] = std::clamp(g + d, 0.0f, 255.0f);
		}
	}
	// drop what has gone
	for (auto it = next.begin(); it != next.end();) {
		for (auto jt = it->second.begin(); jt != it->second.end();)
			jt = jt->second < 0.05f ? it->second.erase(jt) : std::next(jt);
		it = it->second.empty() ? next.erase(it) : std::next(it);
	}
	s_germs.swap(next);
}

void newStrains() {
	if (world.worldtickcount < s_lastNew + newStrainEvery)
		return;
	s_lastNew = world.worldtickcount;
	if (rand_float(0, 1) >= newStrainChance || s_strains.empty())
		return;
	// one strain changes its antigen: a new strain, the old one goes on
	const Strain& from = s_strains[rand_uint32(0, (uint32_t)s_strains.size() - 1)];
	Strain s = from;
	s.id = s_nextId++;
	do
		s.antigen = rand_int32(0, 7);
	while (s.antigen == from.antigen);
	s_strains.push_back(s);
	if (watching())
		fmt::print("* DISEASE new strain {} from {}\n", s.name(), from.name());
	// too many: the ones that have died out go, oldest first
	while (s_strains.size() > mostStrains) {
		auto gone = s_strains.end();
		for (auto it = s_strains.begin(); it != s_strains.end() && s_strains.size() > fewestStrains; ++it) {
			int sid = it->id;
			bool alive = false;
			for (auto& [room, m] : s_germs)
				if (m.count(sid) && m.at(sid) >= 1.0f)
					alive = true;
			for (auto& [mon, v] : s_ill)
				for (auto& i : v)
					if (i.strain == sid)
						alive = true;
			for (auto& [mon, c] : s_carrier)
				if (c == sid)
					alive = true;
			if (!alive) {
				gone = it;
				break;
			}
		}
		if (gone == s_strains.end())
			break;
		s_strains.erase(gone);
	}
}

} // namespace

std::string Strain::name() const {
	const char* what = toxin == 232 ? "a sneezing cold" : toxin == 233 ? "a cough" : toxin == 234 ? "sleeping sickness" : "a fever";
	std::string letters;
	int n = id;
	while (n > 0) {
		letters.insert(letters.begin(), (char)('A' + (n - 1) % 26));
		n = (n - 1) / 26;
	}
	return fmt::format("{} (strain {})", what, letters);
}

void reset() {
	s_strains.clear();
	s_nextId = 1;
	s_lastNew = 0;
	s_germs.clear();
	s_ill.clear();
	s_carrier.clear();
	s_remembered.clear();
	s_given.clear();
}

// the share of a creature's antibody to this antigen that its own body made
// (1 if it has none, or none came from outside)
float ownShare(const std::string& mon, oldCreature* c, int antigen) {
	const float level = c->getChemical((unsigned char)(240 + antigen));
	auto it = s_given.find(mon);
	if (level <= 0 || it == s_given.end())
		return 1.0f;
	return std::clamp((level - it->second.amount[antigen]) / level, 0.0f, 1.0f);
}

// the given antibody: what came from outside since the last step joins it;
// it shrinks with the antibody's own decay, and fades faster besides
void keepGiven(const Body& b) {
	bool any = false;
	for (int a = 0; a < 8; a++)
		any = any || b.c->antibodyGiven[a];
	auto it = s_given.find(b.moniker);
	if (!any && it == s_given.end())
		return;
	Given& g = s_given[b.moniker];
	static const float fade = 1.0f - std::pow(0.5f, 50.0f / givenHalfLife); // a step (50 ticks)
	bool left = false;
	for (int a = 0; a < 8; a++) {
		const unsigned char chem = (unsigned char)(240 + a);
		float level = b.c->getChemical(chem);
		if (g.amount[a] > 0 && g.level[a] > 0 && level < g.level[a])
			g.amount[a] *= level / g.level[a];
		g.amount[a] = std::min(level, g.amount[a] + b.c->antibodyGiven[a]);
		b.c->antibodyGiven[a] = 0;
		if (g.amount[a] > 0) {
			const float lose = g.amount[a] * fade;
			g.amount[a] -= lose;
			g.carry[a] += lose;
			if (const int n = (int)g.carry[a]; n > 0) {
				b.c->subChemical(chem, (unsigned char)std::min(n, 255));
				g.carry[a] -= n;
			}
			if (g.amount[a] < 0.5f)
				g.amount[a] = 0, g.carry[a] = 0;
		}
		g.level[a] = b.c->getChemical(chem);
		left = left || g.amount[a] > 0;
	}
	if (!left)
		s_given.erase(b.moniker);
}

void printAntibodies() {
	for (auto& b : livingCreatures()) {
		auto gi = s_given.find(b.moniker);
		auto il = s_ill.find(b.moniker);
		if (gi == s_given.end() && (il == s_ill.end() || il->second.empty()))
			continue;
		std::string line;
		for (int a = 0; a < 8; a++)
			if (int lv = b.c->getChemical((unsigned char)(240 + a)); lv > 0 || (gi != s_given.end() && gi->second.amount[a] > 0))
				line += fmt::format(" ab{}={} given {:.0f}", a, lv, gi != s_given.end() ? gi->second.amount[a] : 0.0f);
		std::string ills;
		if (il != s_ill.end())
			for (auto& i : il->second)
				if (const Strain* s = findStrain(i.strain))
					ills += fmt::format(" ill:{}(antigen {})", s->id, s->antigen);
		fmt::print("* ANTIBODIES {}{}{}\n", b.moniker, line, ills);
	}
}

void tick() {
	// developer aid: OPENC2E_TEST_INFECT=N gives N creatures an illness they
	// can catch (one each, at random) at world tick 100, to watch its course;
	// "N:BD" gives each of them those strains (by letter: B a cough, D
	// sleeping sickness, in a new world), at most two. The selected creature
	// (OPENC2E_OPEN_KITS selects one) comes first, so the kits show it.
	static int testInfect = devenv("OPENC2E_TEST_INFECT") ? atoi(devenv("OPENC2E_TEST_INFECT")) : 0;
	if (testInfect > 0 && world.tickcount >= 100) {
		std::string letters;
		if (const char* colon = strchr(devenv("OPENC2E_TEST_INFECT"), ':'))
			letters = colon + 1;
		std::vector<Agent*> order;
		if (world.selectedcreature)
			order.push_back(world.selectedcreature.get());
		for (auto& a : world.agents)
			if (a && a.get() != world.selectedcreature.get())
				order.push_back(a.get());
		for (Agent* a : order) {
			if (testInfect <= 0 || a->isDying() || !dynamic_cast<CreatureAgent*>(a))
				continue;
			bool caught = false;
			if (letters.empty())
				caught = catchSome(a);
			for (char l : letters)
				if (l >= 'A' && l <= 'Z')
					caught = catchSome(a, l - 'A' + 1) || caught;
			if (caught) {
				fmt::print("* TEST INFECT {}\n", a->identify());
				testInfect--;
			}
		}
		testInfect = 0;
	}
	if (off() || engine.version != 2 || !world.map || !world.history)
		return;
	if (world.tickcount % stepTicks != 0)
		return;
	if (s_strains.empty())
		seed();
	roomsStep();
	newStrains();

	auto bodies = livingCreatures();
	std::map<std::string, bool> alive;
	for (auto& b : bodies) {
		alive[b.moniker] = true;
		int room = b.room ? (int)b.room->id : -1;
		if (Kinds::carriesGerms(b.agent)) {
			// a grendel carries a strain for life (the grendel strains,
			// else any), and sheds it
			auto it = s_carrier.find(b.moniker);
			if (it == s_carrier.end() || !findStrain(it->second)) {
				std::vector<int> pick;
				for (auto& s : s_strains)
					if (s.home == 2)
						pick.push_back(s.id);
				if (pick.empty())
					for (auto& s : s_strains)
						pick.push_back(s.id);
				s_carrier[b.moniker] = pick[rand_uint32(0, (uint32_t)pick.size() - 1)];
				it = s_carrier.find(b.moniker);
			}
			if (room >= 0)
				addGerms(room, it->second, shedCarrier);
			continue;
		}
		keepGiven(b);
		// ill: the germs feed antigen and toxin into the blood; over once the
		// antibody has built up
		auto& ill = s_ill[b.moniker];
		for (auto it = ill.begin(); it != ill.end();) {
			const Strain* s = findStrain(it->strain);
			if (!s) {
				it = ill.erase(it);
				continue;
			}
			bool over = b.c->getChemical((unsigned char)antibodyChem(*s)) >= recoveredAntibody * CoatEffects::antibodyNeeded(b.c->coat.coat) || world.worldtickcount >= it->since + longestIllness;
			if (over) {
				if (watching())
					fmt::print("* DISEASE {} got over {} after {} ticks\n", b.moniker, s->name(), world.worldtickcount - it->since);
				if (b.c->coat.coat.dark > 0)
					Achievements::note("dark_horse", b.moniker);
				announce(lifeLogEntry::recovered, b.moniker, b.c, *s);
				world.history->tell(b.moniker, storyEntry::gotWell, "", s->name());
				Remembered& r = s_remembered[b.moniker][s->id];
				const float own = ownShare(b.moniker, b.c, s->antigen);
				r.times++;
				r.learnt += own;
				if (r.learnt > 1.0f)
					r.until = std::max(r.until, world.worldtickcount + (unsigned int)(rememberTicks * std::min(r.learnt - 1.0f, (float)rememberMost)));
				if (watching())
					fmt::print("* DISEASE {} has had {} {} times ({:.0f}% of the antibody its own this time; learnt {:.2f}); immune till tick {}\n",
						b.moniker, s->name(), r.times, own * 100, r.learnt, r.until);
				it = ill.erase(it);
				continue;
			}
			b.c->addChemical((unsigned char)antigenChem(*s), antigenDose);
			b.c->addChemical((unsigned char)s->toxin, toxinDose);
			if (room >= 0)
				addGerms(room, s->id, shedIll);
			++it;
		}
		// what its immune system remembers: antibody kept at the immune level
		if (auto rm = s_remembered.find(b.moniker); rm != s_remembered.end())
			for (auto& [sid, r] : rm->second)
				if (r.until > world.worldtickcount)
					if (const Strain* s = findStrain(sid)) {
						const unsigned char chem = (unsigned char)antibodyChem(*s);
						if (b.c->getChemical(chem) < immuneAntibody)
							b.c->setChemicalLevel(chem, (unsigned char)immuneAntibody);
					}
		// catching one from the room
		if (room < 0)
			continue;
		auto gt = s_germs.find(room);
		if (gt == s_germs.end())
			continue;
		for (auto& [sid, g] : gt->second) {
			const Strain* s = findStrain(sid);
			if (!s || g < 1.0f || !canCatch(b.c, b.agent, b.moniker, *s))
				continue;
			float ab = (float)b.c->getChemical((unsigned char)antibodyChem(*s));
			if (catches(b, *s, (g / 255.0f) * catchRate * (1.0f - ab / (float)immuneAntibody)))
				catchIt(b, *s, "from the room");
		}
	}
	// the dead and the gone are ill no more (and carry nothing)
	for (auto it = s_ill.begin(); it != s_ill.end();)
		it = (!alive.count(it->first) || it->second.empty()) ? s_ill.erase(it) : std::next(it);
	for (auto it = s_carrier.begin(); it != s_carrier.end();)
		it = !alive.count(it->first) ? s_carrier.erase(it) : std::next(it);
	for (auto it = s_remembered.begin(); it != s_remembered.end();)
		it = !alive.count(it->first) ? s_remembered.erase(it) : std::next(it);
	for (auto it = s_given.begin(); it != s_given.end();)
		it = !alive.count(it->first) ? s_given.erase(it) : std::next(it);
}

void ateRotten(Agent* eater) {
	if (off() || engine.version != 2 || !eater || !world.history || !world.map)
		return;
	for (auto& b : livingCreatures()) {
		if (b.agent != eater)
			continue;
		for (auto& s : s_strains) {
			if (s.home != 1 || !canCatch(b.c, b.agent, b.moniker, s))
				continue;
			float ab = (float)b.c->getChemical((unsigned char)antibodyChem(s));
			if (catches(b, s, rottenCatch * (1.0f - ab / (float)immuneAntibody)))
				catchIt(b, s, "from rotten fruit");
		}
		return;
	}
}

void sneeze(Agent* sneezer) {
	Spray::sneezed(sneezer); // (seen, whatever it carries)
	if (off() || engine.version != 2 || !sneezer || !world.history || !world.map)
		return;
	auto* ca = dynamic_cast<CreatureAgent*>(sneezer);
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c)
		return;
	std::string mon = world.history->findMoniker(c->getGenome());
	std::vector<int> what;
	for (auto& i : s_ill[mon])
		what.push_back(i.strain);
	if (Kinds::carriesGerms(sneezer) && s_carrier.count(mon))
		what.push_back(s_carrier[mon]);
	if (what.empty())
		return;
	float sx = sneezer->x + sneezer->getWidth() / 2.0f, sy = sneezer->y + sneezer->getHeight() / 2.0f;
	if (auto r = world.map->roomAt(sx, sy))
		for (int sid : what)
			addGerms((int)r->id, sid, 5.0f);
	for (auto& b : livingCreatures()) {
		if (b.agent == sneezer || std::fabs(b.cx - sx) > sneezeReach || std::fabs(b.cy - sy) > sneezeHeight)
			continue;
		for (int sid : what)
			if (const Strain* s = findStrain(sid))
				if (canCatch(b.c, b.agent, b.moniker, *s) && catches(b, *s, sneezeCatch))
					catchIt(b, *s, "a sneeze");
	}
	if (watching())
		fmt::print("* DISEASE {} sneezed at {:.0f},{:.0f}\n", mon, sx, sy);
}

bool organHarm() {
	if (s_organHarm < 0) {
		if (const char* e = devenv("OPENC2E_ILLNESS_DAMAGE"))
			s_organHarm = atoi(e) ? 1 : 0;
		else
			s_organHarm = readPlayerSetting("illness-organ-damage") == "1" ? 1 : 0;
	}
	return s_organHarm == 1;
}

void setOrganHarm(bool on) {
	s_organHarm = on ? 1 : 0;
	writePlayerSetting("illness-organ-damage", on ? "1" : "0");
}

bool isIll(const std::string& moniker) {
	auto it = s_ill.find(moniker);
	return it != s_ill.end() && !it->second.empty();
}

std::vector<Illness> illnessesOf(const std::string& moniker) {
	auto it = s_ill.find(moniker);
	return it == s_ill.end() ? std::vector<Illness>() : it->second;
}

void cure(const std::string& moniker) {
	s_ill.erase(moniker);
}

bool catchSome(Agent* creature, int strainId) {
	auto* ca = creature ? dynamic_cast<CreatureAgent*>(creature) : nullptr;
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c || !world.history || s_strains.empty())
		return false;
	std::string mon = world.history->findMoniker(c->getGenome());
	std::vector<const Strain*> can;
	for (auto& s : s_strains)
		if ((strainId == 0 || s.id == strainId) && canCatch(c, creature, mon, s))
			can.push_back(&s);
	if (can.empty())
		return false;
	const Strain& s = *can[rand_size_t(0, can.size() - 1)];
	Body b;
	b.moniker = mon;
	b.c = c;
	b.cx = creature->x + creature->getWidth() / 2.0f;
	b.cy = creature->y + creature->getHeight() / 2.0f;
	catchIt(b, s, "lightning");
	return true;
}

const Strain* strain(int id) {
	return findStrain(id);
}

const std::vector<Strain>& strains() {
	return s_strains;
}

int carriedBy(const std::string& moniker) {
	auto it = s_carrier.find(moniker);
	return it == s_carrier.end() ? 0 : it->second;
}

float germsIn(int room, int strain) {
	auto it = s_germs.find(room);
	if (it == s_germs.end())
		return 0;
	auto jt = it->second.find(strain);
	return jt == it->second.end() ? 0 : jt->second;
}

std::string illnessWords(const std::string& moniker) {
	std::vector<std::string> names;
	for (auto& i : illnessesOf(moniker))
		if (const Strain* s = findStrain(i.strain))
			names.push_back(s->name());
	std::string out;
	for (size_t k = 0; k < names.size(); k++)
		out += (k == 0 ? "" : k + 1 < names.size() ? ", " : names.size() == 2 ? " and " : ", and ") + names[k];
	return out;
}

int antibodyToRecover() {
	return recoveredAntibody;
}

unsigned int longestIllnessTicks() {
	return longestIllness;
}

std::string symptomOf(const Strain& s) {
	// (the toxins as Creatures 2's genomes use them: histamine A over 58 sets
	// off a sneeze and histamine B over 42 a cough, sleep toxin turns Sleepiness
	// Decrease into Sleepiness, and fever toxin makes Hotness)
	return s.toxin == 232 ? "sneezing" : s.toxin == 233 ? "coughing" : s.toxin == 234 ? "sleepiness" : "fever";
}

Defence defenceAgainst(const genomeFile& genome, int antigen) {
	Defence d;
	const int ag = 248 + antigen, ab = 240 + antigen;
	auto add = [](std::vector<int>& v, int chem) {
		if (chem > 0 && std::find(v.begin(), v.end(), chem) == v.end())
			v.push_back(chem);
	};
	// (the genes after an organ gene are that organ's, until the next one)
	std::vector<std::vector<gene*>> organs(1);
	for (auto& gp : genome.genes) {
		gene* g = gp.get();
		if (dynamic_cast<organGene*>(g))
			organs.emplace_back();
		else if (!g->header.flags.notexpressed)
			organs.back().push_back(g);
	}
	for (auto& organ : organs) {
		bool here = false;
		for (gene* g : organ)
			if (auto* r = dynamic_cast<bioReactionGene*>(g)) {
				bool in = r->reactant[0] == ag || r->reactant[1] == ag;
				bool out = r->reactant[2] == ab || r->reactant[3] == ab;
				if (!in || !out)
					continue;
				here = true;
				for (int k = 2; k < 4; k++)
					if (r->reactant[k] != ab && r->reactant[k] != r->reactant[0] && r->reactant[k] != r->reactant[1])
						add(d.alsoMakes, r->reactant[k]);
			}
		if (!here)
			continue;
		d.antibody = true;
		// its clock rate: a receptor's chemical speeds it, or slows it if
		// the receptor is inverted (c2Organ::processReceptor)
		for (gene* g : organ)
			if (auto* r = dynamic_cast<bioReceptorGene*>(g); r && r->organ == 2 && r->tissue == 0 && r->locus == 0 && r->gain > 0)
				add(r->inverted ? d.slows : d.quickens, r->chemical);
	}
	return d;
}

void save(std::ostream& out) {
	if (s_strains.empty())
		return;
	out << "disease-next " << s_nextId << " " << s_lastNew << "\n";
	for (auto& s : s_strains)
		out << "disease-strain " << s.id << " " << s.antigen << " " << s.toxin << " " << s.home << "\n";
	for (auto& [room, m] : s_germs)
		for (auto& [sid, g] : m)
			if (g >= 0.05f)
				out << fmt::format("disease-germs {} {} {:.2f}\n", room, sid, g);
	for (auto& [mon, v] : s_ill)
		for (auto& i : v)
			out << "disease-ill " << mon << " " << i.strain << " " << i.since << "\n";
	for (auto& [mon, sid] : s_carrier)
		out << "disease-carrier " << mon << " " << sid << "\n";
	for (auto& [mon, m] : s_remembered)
		for (auto& [sid, r] : m)
			out << "disease-remembered " << mon << " " << sid << " " << r.times << " " << r.until << " " << fmt::format("{:.3f}", r.learnt) << "\n";
	for (auto& [mon, g] : s_given)
		for (int a = 0; a < 8; a++)
			if (g.amount[a] > 0)
				out << fmt::format("disease-given {} {} {:.2f} {:.0f}\n", mon, a, g.amount[a], g.level[a]);
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key == "disease-next") {
		l >> s_nextId >> s_lastNew;
	} else if (key == "disease-strain") {
		Strain s;
		if (l >> s.id >> s.antigen >> s.toxin >> s.home)
			s_strains.push_back(s);
	} else if (key == "disease-germs") {
		int room, sid;
		float g;
		if (l >> room >> sid >> g)
			s_germs[room][sid] = g;
	} else if (key == "disease-ill") {
		std::string mon;
		Illness i;
		if (l >> mon >> i.strain >> i.since)
			s_ill[mon].push_back(i);
	} else if (key == "disease-remembered") {
		std::string mon;
		int sid;
		Remembered r;
		if (l >> mon >> sid >> r.times >> r.until) {
			// (saved before 2026-12-13: every time was all its own)
			if (!(l >> r.learnt))
				r.learnt = (float)r.times;
			s_remembered[mon][sid] = r;
		}
	} else if (key == "disease-given") {
		std::string mon;
		int a;
		float amount, level;
		if (l >> mon >> a >> amount >> level && a >= 0 && a < 8) {
			s_given[mon].amount[a] = amount;
			s_given[mon].level[a] = level;
		}
	} else if (key == "disease-carrier") {
		std::string mon;
		int sid;
		if (l >> mon >> sid)
			s_carrier[mon] = sid;
	} else
		return false;
	return true;
}

} // namespace Disease
