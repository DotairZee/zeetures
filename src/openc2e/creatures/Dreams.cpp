/*
 *  Dreams.cpp
 *  openc2e
 *
 *  A creature's day, replayed in its sleep: see Dreams.h.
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

#include "Dreams.h"

#include "Agent.h"
#include "Engine.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/BrainOrgan.h"
#include "creatures/Breeding.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/Language.h"
#include "creatures/Relationships.h"
#include "creatures/Thoughts.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fmt/core.h>
#include <ostream>

namespace Dreams {

namespace {

const size_t REEL = 12; // moments kept
const unsigned int FIRST = 600; // deep sleep before the first window (60 s)
const unsigned int FRAME = 40; // a picture every 4 s within a window
const unsigned int GAP = 400; // deep sleep between windows (40 s)
const int WINDOW = 4; // pictures a window
const unsigned int OLD = 18000; // a moment not yet dreamed is forgotten after 30 minutes
const float CARRY = 0.2f; // a bad moment not soothed comes back if still this strong
const int NIGHTS = 3; // for at most this many nights
const float TROUBLED_STRESS = 0.5f; // stress at falling asleep for a nightmare night (chronic)
const float TROUBLED_MOMENT = 0.3f; // and a bad moment at least this strong
const float WAKE_CHANCE = 0.2f; // a nightmare's picture wakes it
const float NIGHTMARE_EASE = 0.7f, CALM_EASE = 0.4f; // a bad moment's weight after a nightmare of it, a calm dream
const float REHEARSAL = 0.1f; // a good outcome dreamed of (CreatureMind::rehearse)
const unsigned char FEAR_UP = 27; // C2's Fear increase (drive 9)
const float FRIEND_NEAR = 200.0f; // a friend or mate this near soothes a nightmare

unsigned int now() {
	return world.worldtickcount;
}

std::string monikerOf(oldCreature* c) {
	return c && c->getGenome() && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

std::string nameOf(const std::string& moniker) {
	if (moniker.empty() || !world.history || !world.history->hasMoniker(moniker))
		return moniker;
	const std::string& n = world.history->getMoniker(moniker).name;
	return n.empty() ? moniker : n;
}

unsigned int firstWindow() {
	static const unsigned int soon = [] {
		const char* e = devenv("OPENC2E_TEST_DREAM_SOON");
		return e ? (unsigned int)std::max(1, atoi(e)) : FIRST;
	}();
	return soon;
}

bool played(const State& s, const std::string& key) {
	return std::find(s.played.begin(), s.played.end(), key) != s.played.end();
}

std::string itemsText(const std::vector<std::string>& items) {
	std::string t;
	for (auto& i : items)
		t += (t.empty() ? "" : " + ") + itemWord(i);
	return t;
}

// a friend or mate (or close kin) asleep or awake within reach
bool friendNear(oldCreature* c) {
	Agent* self = c->getAgent();
	if (!self)
		return false;
	const std::string me = monikerOf(c);
	const float x = self->x + self->getWidth() / 2.0f, y = self->y + self->getHeight();
	for (auto& a : world.agents) {
		if (!a || a.get() == self || a->family != 4 || a->isDying())
			continue;
		auto* ca = dynamic_cast<CreatureAgent*>(a.get());
		auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!oc || !oc->isAlive())
			continue;
		if (std::hypot(a->x + a->getWidth() / 2.0f - x, a->y + a->getHeight() - y) > FRIEND_NEAR)
			continue;
		const std::string them = monikerOf(oc);
		const Bond* b = Relationships::bondOf(c, them);
		if ((b && (b->friend_ || b->mate)) || (!me.empty() && closeKin(me, them)))
			return true;
	}
	return false;
}

// the moment to dream next: a nightmare night's bad ones first, then the
// strongest; null when all are dreamed
Moment* next(State& s) {
	Moment* best = nullptr;
	for (auto& m : s.reel) {
		if (played(s, m.key))
			continue;
		if (!best)
			best = &m;
		else if (s.troubled && m.bad != best->bad)
			best = m.bad ? &m : best;
		else if (m.weight > best->weight)
			best = &m;
	}
	return best;
}

void fellAsleep(Agent* creature, oldCreature* c, State& s) {
	s.asleepAt = now();
	s.nextFrame = s.asleepAt + firstWindow();
	s.windowLeft = 0;
	s.frames = 0;
	s.played.clear();
	s.soothed = false;
	s.night = 'n';
	bool badMoment = false;
	for (auto& m : s.reel)
		if (m.bad && m.weight >= TROUBLED_MOMENT)
			badMoment = true;
	static const bool testNightmare = devenv("OPENC2E_TEST_NIGHTMARE") != nullptr;
	s.troubled = badMoment && (testNightmare || BrainOrgan::stressOf(c) > TROUBLED_STRESS);
	(void)creature;
	if (watching())
		fmt::print("* DREAMS {} falls asleep: {} moments{}\n", monikerOf(c), s.reel.size(), s.troubled ? ", troubled (a nightmare night)" : "");
}

void woke(Agent* creature, oldCreature* c, State& s) {
	Thoughts::woke(creature); // (no dream over a creature awake)
	if (s.frames > 0) {
		s.lastDreams.clear();
		for (auto& k : s.played)
			for (auto& m : s.reel)
				if (m.key == k)
					s.lastDreams.push_back(itemsText(m.items) + (m.bad ? (s.night == 'n' || s.night == 's' ? " (calm)" : "") : ""));
		s.lastNightmare = s.night;
		s.lastSleepTick = now();
		// the day dreamed is let go, but for a bad moment not yet at peace
		std::vector<Moment> kept;
		for (auto& m : s.reel) {
			if (!played(s, m.key)) {
				if (now() - m.tick < OLD || m.bad)
					kept.push_back(m);
				continue;
			}
			if (m.bad && m.weight >= CARRY && m.nights + 1 < NIGHTS) {
				m.nights++;
				kept.push_back(m);
			}
		}
		s.reel = kept;
	}
	if (watching())
		fmt::print("* DREAMS {} wakes after {:.0f} s: {} pictures{}\n", monikerOf(c), (now() - s.asleepAt) / 10.0f, s.frames,
			s.night == 'w' ? ", woken by a nightmare" : s.night == 's' ? ", a nightmare soothed" : s.night == 'y' ? ", nightmares" : "");
	s.troubled = false;
	s.soothed = false;
	s.windowLeft = 0;
	s.nextFrame = 0;
}

// one picture of a dream (or a picture-less moment of replay)
void frame(Agent* creature, oldCreature* c, State& s) {
	Moment* m = next(s);
	// the day's words settle as it dreams: the one shown, and half of the rest
	const int settled = Language::settleInSleep(c, m ? m->word : -1);
	if (!m) {
		if (watching() && settled)
			fmt::print("* DREAMS {}: {} words settle\n", monikerOf(c), settled);
		return;
	}
	s.played.push_back(m->key);
	s.frames++;
	bool nightmare = s.troubled && m->bad;
	if (nightmare && friendNear(c)) {
		soothe(c);
		nightmare = false;
	}
	std::vector<std::string> items = m->items;
	if (m->bad && !nightmare && s.soothed && items.size() < 4)
		items.push_back("heart"); // (comforted)
	Thoughts::dream(creature, items, nightmare, fmt::format("dream:{}:{}", m->key, now()));
	if (nightmare) {
		if (s.night == 'n')
			s.night = 'y';
		BrainOrgan::nightmare(c);
		c->addChemical(FEAR_UP, 30);
		m->weight *= NIGHTMARE_EASE;
		const bool wakes = rand_float(0, 1) < WAKE_CHANCE;
		if (watching())
			fmt::print("* DREAMS {}: nightmare of {} ({:.2f}){}; {} words settle\n", monikerOf(c), itemsText(m->items), m->weight, wakes ? ", and it wakes" : "", settled);
		if (wakes) {
			s.night = 'w';
			c->setAsleep(false);
		}
		return;
	}
	if (m->bad)
		m->weight *= CALM_EASE;
	if (m->kind == GOOD && m->category >= 0)
		if (CreatureMind* mind = c->getMind())
			mind->rehearse(m->category, m->decision, m->change, REHEARSAL);
	if (watching())
		fmt::print("* DREAMS {}: {} ({:.2f}); {} words settle\n", monikerOf(c), itemsText(items), m->weight, settled);
}

} // namespace

bool off() {
	static const bool no = devenv("OPENC2E_NO_DREAMS") != nullptr;
	return no || engine.version != 2;
}

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_DREAMS") != nullptr;
	return w;
}

void note(oldCreature* c, Moment m) {
	if (off() || !c || !c->isAlive() || m.key.empty() || m.items.empty())
		return;
	State& s = c->dreams;
	m.tick = now();
	m.weight = std::clamp(m.weight, 0.0f, 1.0f);
	for (auto& o : s.reel)
		if (o.key == m.key) {
			// again: the stronger, and a little more for happening twice
			float hi = std::max(o.weight, m.weight), lo = std::min(o.weight, m.weight);
			int nights = o.nights;
			o = m;
			o.weight = std::min(1.0f, hi + 0.15f * lo);
			o.nights = nights;
			return;
		}
	if (s.reel.size() >= REEL) {
		auto weakest = std::min_element(s.reel.begin(), s.reel.end(), [](const Moment& a, const Moment& b) { return a.weight < b.weight; });
		if (weakest->weight >= m.weight)
			return;
		s.reel.erase(weakest);
	}
	if (watching())
		fmt::print("* DREAMS {} remembers {} ({:.2f}{})\n", monikerOf(c), itemsText(m.items), m.weight, m.bad ? ", bad" : "");
	s.reel.push_back(std::move(m));
}

void noteWord(oldCreature* c, int word, bool learned) {
	if (off() || !c || word < 16 || word > 55)
		return;
	const int kind = Language::meaningOf(c, word);
	if (kind <= 0) // (0: "me", itself)
		return;
	Moment m;
	m.kind = WORD;
	m.items = {fmt::format("cat:{}", kind)};
	m.weight = learned ? 0.55f : 0.2f;
	m.key = fmt::format("word:{}", word);
	m.word = word;
	note(c, m);
}

void noteHand(oldCreature* c, bool pat) {
	Moment m;
	m.kind = pat ? CARE : HARM;
	m.bad = !pat;
	m.items = {"hand", pat ? "heart" : "pain"};
	m.weight = pat ? 0.35f : 0.6f;
	m.key = pat ? "hand:pat" : "hand:slap";
	note(c, m);
}

void noteCreature(oldCreature* c, const std::string& who, bool kind, float amount) {
	if (who.empty())
		return;
	Moment m;
	m.kind = kind ? CARE : HARM;
	m.bad = !kind;
	m.items = {"who:" + who, kind ? "heart" : "pain"};
	m.weight = kind ? 0.3f + 0.3f * std::min(amount, 1.0f) : 0.45f + 0.4f * std::min(amount, 1.0f);
	m.key = (kind ? "care:" : "harm:") + who;
	note(c, m);
}

void noteBond(oldCreature* c, const std::string& who, bool isFriend) {
	if (who.empty())
		return;
	Moment m;
	m.kind = isFriend ? FRIEND : ENEMY;
	m.bad = !isFriend;
	m.items = {"who:" + who, isFriend ? "heart" : "fear"};
	m.weight = 0.7f;
	m.key = (isFriend ? "friend:" : "enemy:") + who;
	note(c, m);
}

void noteFall(oldCreature* c, float hurt) {
	if (hurt < 0.15f)
		return;
	Moment m;
	m.kind = FALL;
	m.bad = true;
	m.items = {"arrow_down", "pain"};
	m.weight = 0.35f + 0.6f * std::min(hurt, 1.0f);
	m.key = "fall";
	note(c, m);
}

void notePlace(oldCreature* c) {
	Moment m;
	m.kind = PLACE;
	m.items = {"feet", "home"};
	m.weight = 0.3f;
	m.key = "place";
	note(c, m);
}

void noteOutcome(oldCreature* c, const MindMoment& mm) {
	if (mm.category < 0 && mm.who.empty())
		return;
	const std::string thing = !mm.who.empty() ? "who:" + mm.who : fmt::format("cat:{}", mm.category);
	Moment m;
	m.category = mm.who.empty() ? mm.category : -1;
	m.decision = mm.decision;
	m.change = mm.change;
	m.key = fmt::format("do:{}:{}:{}", mm.category, mm.decision, mm.who);
	if (mm.hurt) {
		m.kind = BAD;
		m.bad = true;
		m.items = {thing, "pain"};
		m.weight = 0.45f + std::max(0.0f, mm.change[0] + mm.change[13]);
	} else if (mm.reward < 0) {
		m.kind = BAD;
		m.bad = true;
		m.items = {thing, "cross"};
		m.weight = 0.3f - 2.0f * mm.reward;
	} else {
		m.kind = GOOD;
		m.items = {thing, mm.surprise ? "bang" : "heart"};
		m.weight = 0.3f + 2.0f * mm.reward + (mm.surprise ? 0.2f : 0.0f);
	}
	note(c, m);
}

void soothe(oldCreature* c) {
	if (off() || !c)
		return;
	State& s = c->dreams;
	if (!c->isAsleep() || !s.troubled)
		return;
	s.troubled = false;
	s.soothed = true;
	if (s.night == 'y' || s.night == 'n')
		s.night = 's';
	if (watching())
		fmt::print("* DREAMS {}: soothed\n", monikerOf(c));
}

bool troubled(oldCreature* c) {
	return !off() && c && c->isAsleep() && c->dreams.troubled;
}

void tick(Agent* creature, oldCreature* c) {
	if (off() || !creature || !c)
		return;
	State& s = c->dreams;
	const bool asleep = c->isAlive() && c->isAsleep() && !c->isUnconscious();
	if (asleep && !s.wasAsleep)
		fellAsleep(creature, c, s);
	else if (!asleep && s.wasAsleep)
		woke(creature, c, s);
	s.wasAsleep = asleep;
	if (!asleep || !s.nextFrame || now() < s.nextFrame)
		return;
	if (s.windowLeft <= 0) {
		// a new window, while there is anything left to dream or settle
		if (!next(s) && Language::unsettled(c) == 0) {
			s.nextFrame = 0;
			return;
		}
		s.windowLeft = WINDOW;
	}
	frame(creature, c, s);
	if (!c->isAsleep()) // (woken by a nightmare)
		return;
	s.windowLeft--;
	s.nextFrame = now() + (s.windowLeft > 0 ? FRAME : GAP);
}

std::string itemWord(const std::string& item) {
	if (item.rfind("cat:", 0) == 0) {
		int k = atoi(item.c_str() + 4);
		if (k == MIND_HEALING_FRUIT)
			return "healing fruit";
		if (k == MIND_ROTTEN_FRUIT)
			return "rotten fruit";
		if (k >= 0 && (size_t)(16 + k) < engine.wordlist.size()) {
			std::string w = engine.wordlist[Language::wordOfKind(k)];
			while (!w.empty() && w.back() == ' ')
				w.pop_back();
			return w;
		}
		return "a thing";
	}
	if (item.rfind("who:", 0) == 0)
		return nameOf(item.substr(4));
	static const std::pair<const char*, const char*> words[] = {{"hand", "your hand"}, {"heart", "love"}, {"bang", "surprise"}, {"pain", "pain"},
		{"cross", "trouble"}, {"fear", "fear"}, {"arrow_down", "a fall"}, {"feet", "a walk"}, {"home", "a new place"}};
	for (auto& [k, w] : words)
		if (item == k)
			return w;
	return item;
}

std::vector<std::string> reelWords(oldCreature* c) {
	std::vector<std::string> out;
	if (!c)
		return out;
	std::vector<const Moment*> ms;
	for (auto& m : c->dreams.reel)
		ms.push_back(&m);
	std::sort(ms.begin(), ms.end(), [](const Moment* a, const Moment* b) { return a->weight > b->weight; });
	for (auto* m : ms)
		out.push_back(itemsText(m->items) + (m->bad ? (m->nights ? fmt::format(" (bad; night {})", m->nights + 1) : std::string(" (bad)")) : std::string()));
	return out;
}

std::vector<std::string> lastWords(oldCreature* c) {
	return c ? c->dreams.lastDreams : std::vector<std::string>();
}

void save(oldCreature* c, std::ostream& out) {
	if (!c)
		return;
	const State& s = c->dreams;
	for (auto& m : s.reel) {
		std::string items;
		for (auto& i : m.items)
			items += (items.empty() ? "" : ",") + i;
		std::string change;
		for (float v : m.change)
			change += fmt::format("{}{:.3f}", change.empty() ? "" : ",", v);
		out << fmt::format("dream moment {} {:.3f} {} {} {} {} {} {} {} {} {}\n", m.kind, m.weight, m.bad ? 1 : 0, m.tick, m.word, m.category, m.decision, m.nights,
			m.key, items, change);
	}
	if (!s.lastDreams.empty()) {
		out << "dream last " << s.lastNightmare << " " << s.lastSleepTick;
		for (auto& d : s.lastDreams) {
			std::string e = d;
			std::replace(e.begin(), e.end(), ' ', '_');
			out << " " << e;
		}
		out << "\n";
	}
}

void readLine(oldCreature* c, const std::string& line) {
	if (!c)
		return;
	std::istringstream in(line);
	std::string what;
	in >> what;
	State& s = c->dreams;
	if (what == "moment") {
		Moment m;
		int bad = 0;
		std::string items, change;
		if (!(in >> m.kind >> m.weight >> bad >> m.tick >> m.word >> m.category >> m.decision >> m.nights >> m.key >> items))
			return;
		m.bad = bad != 0;
		in >> change;
		std::istringstream is(items);
		for (std::string i; std::getline(is, i, ',');)
			if (!i.empty())
				m.items.push_back(i);
		std::istringstream cs(change);
		size_t k = 0;
		for (std::string v; k < m.change.size() && std::getline(cs, v, ','); k++)
			m.change[k] = (float)atof(v.c_str());
		if (!m.items.empty() && s.reel.size() < REEL)
			s.reel.push_back(m);
	} else if (what == "last") {
		std::string night;
		in >> night >> s.lastSleepTick;
		s.lastNightmare = night.empty() ? 'n' : night[0];
		s.lastDreams.clear();
		for (std::string d; in >> d;) {
			std::replace(d.begin(), d.end(), '_', ' ');
			s.lastDreams.push_back(d);
		}
	}
}

} // namespace Dreams
