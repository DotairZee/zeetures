/*
 *  CoatEffects.cpp
 *  openc2e
 *
 *  What coats do for creatures, and against them: see CoatEffects.h.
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

#include "creatures/CoatEffects.h"

#include "Agent.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "Weather.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Disease.h"
#include "creatures/Experiments.h"
#include "creatures/Heredity.h"
#include "creatures/Nature.h"
#include "creatures/Quirks.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <map>

namespace CoatEffects {

namespace {

const unsigned int STEP = 10; // ticks: a second
// C2's chemicals: drives, and what raises or lowers them
const int PAIN = 1, LONELY = 8, FEAR = 10;
const int MORE_PAIN = 18, MORE_HEAT = 22, LESS_COLD = 38, LESS_HEAT = 39, LESS_TIRED = 40, LESS_SLEEPY = 41;
const float BURN_SECONDS = 240, HEAL_SECONDS = 180; // of midday sun until as sore as can be; of shade until well
const int PAIN_MOST = 80; // (of 255) the sun adds no pain over this
const int HOT_FROM = 150, COLD_UNDER = 90; // rooms' temperatures
const float COMFORT_REACH = 200, DRAW_REACH = 300;
const unsigned int LATELY = 1200; // ticks a trouble is told for

struct Event {
	std::string what;
	unsigned int tick = 0;
};
struct Life {
	float sore = 0, learnt = 0;
	bool burning = false; // (sore since it was last well: one lesson each time)
	bool sought = false; // was on its way to shade
	float x = 0, y = 0; // the shade it is after
	bool shade = false;
	unsigned int looked = 0;
	float lastX = 0;
	int stillFor = 0; // seconds
	std::map<std::string, Event> events; // by coat (not saved: lately only)
};
std::map<std::string, Life> s_lives; // by moniker
int s_on = -1; // (-1: not read yet)

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_COATS") != nullptr;
	return w;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

void add(oldCreature* c, int chem, float amount) {
	if (const int n = (int)amount + (rand_float(0, 1) < amount - (int)amount ? 1 : 0); n > 0)
		c->addChemical((unsigned char)chem, (unsigned char)std::min(n, 255));
}
void sub(oldCreature* c, int chem, int amount) {
	c->subChemical((unsigned char)chem, (unsigned char)std::min(amount, (int)c->getChemical((unsigned char)chem)));
}

void note(Life& l, const char* coat, const std::string& what) {
	l.events[coat] = {what, world.worldtickcount};
}

bool plant(const Agent* a) { return a->category == 4 || a->category == 24; }
// the small things a starfreckled creature's lights draw: insects in the
// air, fish in the water
bool drawn(const Agent* a) { return a->family == 2 && (a->category == 17 || a->category == 19); }

} // namespace

Coat inGenes(const std::string& m) {
	Coat c;
	if (m.empty() || Heredity::strength(m, "plaincoat") > 0)
		return c;
	auto k = [&](const char* key) { return Heredity::strength(m, key); };
	c.freckle = k("starfreckle"); // (shows through every other)
	if ((c.albino = k("albino")) > 0)
		return c;
	c.dark = k("melanistic");
	c.pale = k("leucistic");
	c.slate = k("axanthic");
	if (c.slate <= 0) // (it takes away the red and the gold)
		c.red = k("erythristic"), c.gold = k("xanthic");
	c.speckled = k("speckled");
	c.piebald = k("piebald");
	// (its white face patch's own gene says whether the ear went with it:
	// about half of them, and it runs in families)
	if (c.piebald > 0 && Heredity::Morphs::piebaldParts(m).find('a') != std::string::npos)
		c.hardOfHearing = std::fmod(Nature::patch(m, 2) * 40.0f, 1.0f) < 0.5f;
	return c;
}

Coat coatOf(const std::string& m) {
	return on() ? inGenes(m) : Coat();
}

const char* says(const std::string& key) { // (player-visible: British)
	if (key == "albino")
		return "They see less far in bright daylight, and strong sun makes them sore until they learn to find shade. At dusk, at night, and in caves they are lively.";
	if (key == "melanistic")
		return "They feel the heat sooner. They keep warm in the cold, catch fewer illnesses, and get over them faster. A dusky one has half of all this.";
	if (key == "piebald")
		return "They are calmer, and quicker to grow fond of the hand. One with a white face may be hard of hearing, and miss some of what is said.";
	if (key == "erythristic")
		return "They catch the sun a little. Blows and falls hurt them less.";
	if (key == "xanthic")
		return "Mates find them attractive while they are well. When they are ill or very hungry, their gold dulls.";
	if (key == "leucistic")
		return "They keep cooler in the heat. Grendels notice them from further away.";
	if (key == "axanthic")
		return "Grendels hardly see them by water and rock. Mates notice them a little less too.";
	if (key == "speckled")
		return "Grendels hardly see them among plants while they keep still.";
	if (key == "starfreckle")
		return "Their light comforts others in the dark, and draws fish and insects. They cannot hide at night: grendels notice them from further away.";
	return "";
}

bool on() {
	static const bool off = devenv("OPENC2E_NO_COAT_EFFECTS") != nullptr; // (to compare)
	if (s_on < 0)
		s_on = readPlayerSetting("coat-effects") != "0"; // (on unless unticked)
	return !off && engine.version == 2 && s_on;
}

void setOn(bool o) {
	writePlayerSetting("coat-effects", o ? "1" : "0");
	s_on = o;
}

// ---- the sums ----

float sunlight(int tod, int spell, float mix, int season) {
	static const float by[5] = {0.35f, 0.8f, 1.0f, 0.35f, 0.0f};
	float s = by[std::clamp(tod, 0, 4)];
	if (spell == Weather::HEATWAVE)
		s *= 1 + 0.25f * mix;
	else if (spell != Weather::CLEAR && spell != Weather::WINDSTORM)
		s *= 1 - 0.75f * mix;
	return season == 3 ? 0.7f * s : s;
}

float soreAfter(float sore, float light, float burns) {
	// (weak light, as at dawn, only stops it healing)
	const float sun = std::max(0.0f, light - 0.35f) / 0.65f * burns;
	if (sun > 0)
		return std::min(1.0f, sore + sun / BURN_SECONDS);
	return light > 0.3f && burns > 0 ? sore : std::max(0.0f, sore - 1 / HEAL_SECONDS);
}

float noticed(const Coat& c, const Place& p) {
	float f = 1 + 0.35f * c.pale;
	if (p.dark)
		f *= 1 + 0.5f * c.freckle;
	if (p.nearWater || p.rock)
		f *= 1 - 0.45f * c.slate;
	if (p.plants && p.still)
		f *= 1 - 0.5f * (c.speckled > 0 ? 1 : 0);
	return std::clamp(f, 0.4f, 1.6f);
}

float appeal(const Coat& c, bool poorly) {
	return (1 + (poorly ? -0.15f : 0.3f) * c.gold) * (1 - 0.15f * c.slate);
}

float painFactor(const Coat& c) { return 1 - 0.25f * c.red; }
float catching(const Coat& c) { return 1 - 0.3f * c.dark; }
float antibodyNeeded(const Coat& c) { return 1 - 0.3f * c.dark; }

// ---- in the world ----

void tick() {
	if (engine.version != 2 || !world.map || !world.history || world.tickcount % STEP != 7)
		return;
	const bool active = on();
	const int spell = Weather::on() ? (int)Weather::spell() : (int)Weather::CLEAR;
	const float mix = Weather::on() ? Weather::mixNow() : 0.0f;
	const float sun = sunlight((int)world.timeofday, spell, mix, (int)world.season);
	const bool night = world.timeofday == 4;
	struct One {
		Agent* a;
		oldCreature* c;
		std::string mon;
		float x, y;
		bool dark;
	};
	std::vector<One> all;
	for (Agent* a : world.creaturesNow()) {
		oldCreature* c = a && !a->isDying() && !Experiments::frozen(a) ? creatureOf(a) : nullptr;
		if (!c || !c->isAlive())
			continue;
		const std::string mon = world.history->findMoniker(c->getGenome());
		if (mon.empty())
			continue;
		Body b;
		b.coat = active ? inGenes(mon) : Coat();
		const bool was = c->coat.poorly;
		all.push_back({a, c, mon, a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f, false});
		One& me = all.back();
		auto room = world.map->roomAt(me.x, me.y);
		const bool open = Weather::openSky(me.x, a->y + 6), water = room && room->type == 2;
		me.dark = open ? night : room && room->lite < 80;
		const Coat& k = b.coat;
		if (!k.any()) {
			c->coat = b;
			s_lives.erase(mon);
			if (was)
				if (auto* sk = dynamic_cast<SkeletalCreature*>(a))
					sk->recolour();
			continue;
		}
		Life& l = s_lives[mon];
		const float light = open ? sun * (water ? 0.5f : 1.0f) : 0.0f;

		// ---- the sun ----
		if (k.burns() > 0) {
			l.sore = soreAfter(l.sore, light, k.burns());
			const bool sore = l.sore > SORE_FROM;
			if (sore && !l.burning) { // (each time it learns, and by three knows)
				l.burning = true, l.learnt = std::min(1.0f, l.learnt + 0.34f);
				if (watching())
					fmt::print("* COATS {} is sore from the sun (shade learnt {:.2f})\n", mon, l.learnt);
			} else if (l.sore < 0.15f)
				l.burning = false;
			if (sore && c->getChemical(PAIN) < PAIN_MOST)
				add(c, MORE_PAIN, (light > 0 ? 3.0f : 1.0f) * (l.sore - SORE_FROM) / (1 - SORE_FROM));
		} else
			l.sore = 0;
		if (k.albino > 0) {
			if (light > 0.3f)
				b.sight = 1 - 0.4f * std::min(1.0f, light);
			else if (me.dark || world.timeofday == 3) {
				b.pace = 1.1f;
				if (!c->isAsleep())
					add(c, LESS_TIRED, 1), add(c, LESS_SLEEPY, 0.5f);
			}
			if (light > 0.75f)
				note(l, "albino", "the daylight dazzles them, so they see less far.");
		}

		// ---- heat and cold ----
		const int temp = room ? room->temp : 105;
		if (k.dark > 0 && !water) {
			if (temp > HOT_FROM) {
				add(c, MORE_HEAT, (light > 0.3f ? 3.0f : 1.5f) * k.dark);
				note(l, "melanistic", "their dark coat makes them hotter here.");
			} else if (temp < COLD_UNDER)
				add(c, LESS_COLD, 3 * k.dark);
		}
		if (k.pale > 0 && temp > HOT_FROM)
			add(c, LESS_HEAT, 3 * k.pale);

		// ---- calm ----
		if (k.piebald > 0 && c->getChemical(FEAR) > 16)
			sub(c, FEAR, 1);

		// ---- a gold one's shine: it goes when it is ill or very hungry, and
		// is back only once it is well and fed ----
		if (k.gold > 0) {
			const int hunger = c->getDrive(2);
			b.poorly = Disease::isIll(mon) || hunger > (was ? 170 : 215);
			if (b.poorly)
				note(l, "xanthic", "their gold has dulled: they are ill or very hungry, and mates can tell.");
		}

		// ---- how easily they are seen ----
		l.stillFor = std::fabs(a->x - l.lastX) < 3 ? l.stillFor + 1 : 0;
		l.lastX = a->x;
		Place at;
		at.dark = me.dark;
		at.still = l.stillFor >= 3;
		if (k.slate > 0 && room) {
			at.rock = !open && Weather::roomOpenness(room.get()) < 0.25f;
			at.nearWater = water;
			if (!water)
				for (auto& [n, door] : room->getDoors())
					at.nearWater |= n && n->type == 2 && std::min(std::fabs(n->x_left - me.x), std::fabs(n->x_right - me.x)) < 250;
		}
		if (k.speckled > 0 && at.still)
			for (Agent* p : world.agentsNow())
				if (p && plant(p) && std::fabs(p->x + p->getWidth() / 2.0f - me.x) < 90 && std::fabs(p->y + p->getHeight() - (a->y + a->getHeight())) < 90) {
					at.plants = true;
					break;
				}
		b.seen = noticed(k, at);
		c->coat = b;
		if (b.poorly != was)
			if (auto* sk = dynamic_cast<SkeletalCreature*>(a)) {
				sk->recolour();
				if (!b.poorly)
					Achievements::note("all_that_glitters", mon);
			}
	}
	if (watching() && world.tickcount % 100 == 7)
		for (One& me : all) {
			// (with the effects off too, to compare)
			auto it = s_lives.find(me.mon);
			const Life l = it == s_lives.end() ? Life() : it->second;
			fmt::print("* COATS t{} {} ({}) genus {} at {:.0f},{:.0f} part {} sun {:.2f} {} sore {:.2f} learnt {:.2f} pain {} fear {} hot {} cold {} sees {:.2f} seen {:.2f} pace {:.2f}{}{}\n", world.tickcount, me.mon, Heredity::describe(me.mon), (int)me.a->genus, me.x, me.y, world.timeofday, sun,
				Weather::openSky(me.x, me.a->y + 6) ? "open" : "shade", l.sore, l.learnt, (int)me.c->getChemical(PAIN), (int)me.c->getChemical(FEAR), (int)me.c->getChemical(5), (int)me.c->getChemical(4), me.c->coat.sight, me.c->coat.seen, me.c->coat.pace,
				me.c->coat.poorly ? " dull" : "", me.c->isAsleep() ? " asleep" : "");
		}
	if (!active)
		return;

	for (One& me : all) {
		const Coat& k = me.c->coat.coat;
		// ---- grendels, for whom its coat made a difference just now ----
		if (const float f = me.c->coat.seen; f != 1 && me.a->genus != 2)
			for (One& g : all) {
				if (g.a->genus != 2 || g.c->isAsleep() || g.c->isUnconscious())
					continue;
				const float d = std::hypot(g.x - me.x, g.y - me.y), range = (float)g.a->range;
				if (f > 1 && d > range && d < range * f)
					note(s_lives[me.mon], k.pale > 0 ? "leucistic" : "starfreckle", k.pale > 0 ? "a grendel far off noticed their pale coat." : "a grendel far off noticed their lights.");
				else if (f < 1 && d < range && d > range * f && std::fabs(g.y - me.y) < 100)
					Achievements::note("hidden_in_plain_sight", me.mon);
			}
		// ---- a light in the dark ----
		if (k.freckle > 0 && me.dark && !me.c->isAsleep()) {
			for (One& o : all) {
				if (&o == &me || !o.dark || std::hypot(o.x - me.x, o.y - me.y) > COMFORT_REACH)
					continue;
				if (o.c->getChemical(FEAR) > 32) {
					sub(o.c, FEAR, k.freckle >= 1 ? 2 : 1);
					Achievements::note("light_in_the_dark", me.mon);
				}
				if (o.c->getChemical(LONELY) > 32)
					sub(o.c, LONELY, 1);
			}
			// (what is flying or swimming away slows and turns back by itself;
			// what hovers comes nearer: never pushed along backwards)
			for (Agent* b : world.agentsNow()) {
				if (!b || !drawn(b) || b->isDying() || b->carriedby || b->invehicle)
					continue;
				const float dx = me.x - (b->x + b->getWidth() / 2.0f), dy = me.y - (b->y + b->getHeight() / 2.0f), d = std::hypot(dx, dy), v = b->velx;
				if (d < 40 || d > DRAW_REACH)
					continue;
				if (v * dx < 0)
					b->velx = 0.6f * v;
				else if (std::fabs(v) > 0.1f)
					b->velx = std::clamp(v * 1.1f, -5.0f, 5.0f);
			}
		}
	}
}

// A sore one makes for shade; one that has learned goes before it is sore,
// and stays there while the sun is strong. As a quirk's wish is, it is
// weighed against its needs (HomeostatMind::addQuirks).
void look(oldCreature* c, MindPerception& p) {
	if (!c || !c->getAgent() || c->coat.coat.burns() <= 0 || c->isAsleep() || c->isUnconscious() || p.carried || p.riding || p.falling || p.flying)
		return;
	auto it = s_lives.find(p.self);
	if (it == s_lives.end())
		return;
	Life& l = it->second;
	const float burns = c->coat.coat.burns();
	const float sun = sunlight((int)world.timeofday, Weather::on() ? (int)Weather::spell() : (int)Weather::CLEAR, Weather::on() ? Weather::mixNow() : 0.0f, (int)world.season);
	const float feels = std::max(l.sore > SORE_FROM ? 1.0f : 0.0f, l.learnt * (burns >= 1 ? 1.0f : 0.4f));
	if (sun <= 0.35f || feels < 0.1f)
		return;
	QuirkWish w;
	w.quirk = "shade";
	if (!Weather::openSky(p.x, c->getAgent()->y + 6)) {
		if (l.sought && l.shade) {
			l.sought = false;
			if (l.learnt > 0)
				Achievements::note("made_in_the_shade", p.self);
			if (watching())
				fmt::print("* COATS {} reached the shade at {:.0f},{:.0f}\n", p.self, p.x, p.y);
		}
		w.kind = QuirkWish::STAY;
		w.want = 0.13f * feels;
		w.x = p.x, w.y = p.y;
		p.quirkWishes.push_back(w);
		return;
	}
	if (!l.looked || world.tickcount - l.looked > 200) {
		l.looked = std::max(1u, world.tickcount);
		l.shade = Quirks::nearestShade(c, p, l.x, l.y);
	}
	if (!l.shade)
		return;
	l.sought = true;
	w.kind = QuirkWish::GO;
	w.want = 0.16f + 0.18f * feels;
	w.fear = l.sore > SORE_FROM; // (it hurts: only hunger and pain come first)
	w.x = l.x, w.y = l.y;
	p.quirkWishes.push_back(w);
}

// (a whole line heard or missed: all its words within three seconds)
bool missed(oldCreature* c) {
	if (!c || !c->coat.coat.hardOfHearing || !c->getAgent())
		return false;
	uint32_t h = (uint32_t)c->getAgent()->getUNID() * 2654435761u ^ (world.worldtickcount / 30) * 40503u;
	h ^= h >> 15, h *= 0x85ebca6bu, h ^= h >> 13;
	if (h % 100 >= 35)
		return false;
	if (world.history)
		if (const std::string mon = world.history->findMoniker(c->getGenome()); !mon.empty())
			note(s_lives[mon], "piebald", "they are hard of hearing, and missed something that was said.");
	return true;
}

bool dulled(Agent* a) {
	oldCreature* c = creatureOf(a);
	return c && c->coat.poorly;
}

std::vector<Trouble> troubles(const std::string& m) {
	std::vector<Trouble> out;
	auto it = s_lives.find(m);
	if (!on() || it == s_lives.end())
		return out;
	auto name = [](const std::string& key) {
		const Heredity::Locus* l = Heredity::findLocus(key);
		return std::string(l ? l->name : "");
	};
	const Life& l = it->second;
	if (l.sore > SORE_FROM)
		out.push_back({name(Heredity::strength(m, "albino") > 0 ? "albino" : "erythristic"), l.learnt < 0.6f ? "the sun has made them sore. They are still learning to find shade: carry them to some if you like." : "the sun has made them sore. They know to look for shade."});
	for (auto& [key, e] : l.events)
		if (world.worldtickcount <= e.tick + LATELY)
			out.push_back({name(key), e.what});
	return out;
}

float soreness(const std::string& m) {
	auto it = s_lives.find(m);
	return it == s_lives.end() ? 0.0f : it->second.sore;
}
float shadeLearnt(const std::string& m) {
	auto it = s_lives.find(m);
	return it == s_lives.end() ? 0.0f : it->second.learnt;
}

void reset() {
	s_lives.clear();
	s_on = -1;
}

// coat-sun MONIKER SORENESS SHADE-LEARNT
void save(std::ostream& out) {
	for (auto& [m, l] : s_lives)
		if (l.sore > 0 || l.learnt > 0)
			out << "coat-sun " << m << " " << l.sore << " " << l.learnt << "\n";
}

bool readLine(const std::string& key, std::istringstream& in) {
	if (key != "coat-sun")
		return false;
	std::string who;
	float sore = 0, learnt = 0;
	if (in >> who >> sore >> learnt) {
		Life& l = s_lives[who];
		l.sore = std::clamp(sore, 0.0f, 1.0f), l.learnt = std::clamp(learnt, 0.0f, 1.0f);
		l.burning = l.sore > SORE_FROM;
	}
	return true;
}

} // namespace CoatEffects
