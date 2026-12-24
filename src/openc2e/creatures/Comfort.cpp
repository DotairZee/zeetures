/*
 *  Comfort.cpp
 *  openc2e
 *
 *  Comfort objects. See Comfort.h.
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

#include "Comfort.h"

#include "Agent.h"
#include "Engine.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/oldCreature.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fmt/core.h>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace Comfort {

namespace {

// C2 chemicals: drive d is body chemical d + 1; stimuli ease drive d with
// chemical 35 + d (pain 18 and injury 31 raise those, 53 is punishment)
const int CHEM_FEAR = 10, CHEM_STRESS = 17;
const int EASE_FEAR = 35 + 9, EASE_STRESS = 35 + 16;
const int PAIN_UP = 18, INJURY_UP = 31, PUNISH = 53;

// the fear (chemical units) eased by a well-known toy, for a badly
// frightened creature of average temperament at weight 1; and the most any
// one play eases (owner, 2026-12-02: five times the first size, which was
// one friend-nearby step and too small to show against fear's own fading;
// the cap is about what one of the game's own calming toys gives)
const float BASE_RELIEF = 7.5f;
const float MOST_RELIEF = 12.0f;
// frightened from this much fear (of 255), fully at FEAR_FULL (a fright
// fades fast: in the test worlds a norn frightened to 160 was mostly down
// to 40-100 by the time it reached a toy)
const int FEAR_FROM = 32, FEAR_FULL = 96;
// one play's comfort at most this often (world ticks: 5 seconds, a friend's step)
const unsigned int STEP_TICKS = 50;

std::map<int, unsigned int> lastComfort; // creature UNID -> world tick (not saved: it is only a few seconds)

std::mt19937& rng() {
	static std::mt19937 r(20261202u);
	return r;
}

// a fractional amount as whole units, rounding up as often as the fraction
int units(float x) {
	if (x <= 0.0f)
		return 0;
	int whole = (int)x;
	float frac = x - whole;
	return whole + (std::uniform_real_distribution<float>(0.0f, 1.0f)(rng()) < frac ? 1 : 0);
}

oldCreature* creatureOf(Agent* a) {
	CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// ---- the developer aid (OPENC2E_TEST_COMFORT) ----
//
// OPENC2E_TEST_COMFORT="period,level": every `period` world ticks, a fright
// raises every living norn's fear to at least `level` (of 255). It prints:
//   * COMFORT PLAY: each play with a toy while frightened (familiarity,
//     the record's tries, fear and the relief given);
//   * COMFORT AFTER play|none: a frightened norn's fear at the play (or, for
//     "none", at a moment it was not playing, and did not play over the
//     next 5 seconds) and 5 seconds later;
//   * COMFORT CHOICE: after each fright, for each norn, whether it played
//     with a toy in the first `window` ticks (afraid) and in the last
//     `window` ticks before the next fright (calm), whether a toy was in
//     sight then, its familiarity, and how many frightened plays so far
//     were due comfort (counted with comfort on or off) and were eased;
//   * COMFORT LESSON: every 6000 ticks, each norn's familiarity with toys
//     and what it has learned playing with them does to its fear.
// With it: OPENC2E_NO_COMFORT_OBJECTS=1 (the comparison: no comfort),
// OPENC2E_COMFORT_SCALE=x (comfort x times the built-in strength, past the
// cap), and
// OPENC2E_TEST_COMFORT_HURT=1 (half the norns hurt by every toy they play
// with: their familiarity should fall away).
struct Aid {
	bool on = false;
	unsigned int period = 1500, level = 160, window = 300;
	unsigned int nextScare = 0, lastScare = 0;
	int scares = 0;
	struct Pending {
		int unid;
		bool play;
		float fam;
		int fear0;
		unsigned int at;
		int stage;
		int native = 0;
	};
	std::vector<Pending> pending;
	struct Track {
		bool afraidPlay = false, calmPlay = false, afraidSeen = false, calmSeen = false;
		int afraidFear = 0;
		float fam = 0;
		int stage = 0;
	};
	std::map<int, Track> tracks;
	std::map<int, unsigned int> lastToyPlay; // UNID -> world tick of its last toy stimulus
	// frightened plays with a toy it knew (relief due, comfort on or off),
	// and plays that eased its fear, so far, by UNID
	std::map<int, int> due, eased;
	std::map<int, unsigned int> lastDue;
};

Aid& aid() {
	static Aid a = [] {
		Aid x;
		if (const char* k = devenv("OPENC2E_TEST_COMFORT")) {
			x.on = true;
			unsigned int p = 0, l = 0, w = 0;
			int n = sscanf(k, "%u,%u,%u", &p, &l, &w);
			if (n >= 1 && p > 0)
				x.period = p;
			if (n >= 2)
				x.level = std::min(l, 255u);
			x.window = n >= 3 && w > 0 ? w : std::min(300u, x.period / 3);
			x.nextScare = x.period;
		}
		return x;
	}();
	return a;
}

bool playingToy(oldCreature* c) {
	return c->getAttentionId() == TOY && (c->getDecisionId() == 1 || c->getDecisionId() == 2);
}

bool toyInSight(oldCreature* c) {
	return TOY < (int)c->getNoCategories() && (bool)c->getChosenAgentForCategory(TOY);
}

} // namespace

float familiarity(int tries, float good, float harm) {
	if (tries <= 0)
		return 0.0f;
	// how well it went: 0.5 for nothing either way, 1 for a toy that eases
	// boredom well, 0 for one that makes things worse
	float quality = std::clamp(0.5f + good / 0.2f, 0.0f, 1.0f);
	float experience = tries * quality;
	float known = experience / (experience + 5.0f);
	// expected to hurt: no comfort (a pain or injury of 0.06 expected is
	// enough; good play since makes it safe again as the record relearns)
	// (0.06 itself gives exactly none: 32-bit x86's wider arithmetic left a
	// trace of comfort there)
	float safety = harm >= 0.06f ? 0.0f : std::clamp(1.0f - std::max(0.0f, harm) / 0.06f, 0.0f, 1.0f);
	return known * safety;
}

float temperamentFactor(const std::array<float, 7>& z) {
	return std::clamp(std::exp(-0.3f * z[0] + 0.25f * z[5]), 0.5f, 2.0f);
}

float stageWeight(int stage) {
	// baby, child, adolescent, youth, adult, old, senile
	static const float w[7] = {1.6f, 1.4f, 1.15f, 1.0f, 0.85f, 0.85f, 0.85f};
	return w[std::clamp(stage, 0, 6)];
}

float relief(float fam, int fear, float temperament, float stage) {
	if (fam <= 0.0f || fear <= FEAR_FROM)
		return 0.0f;
	float fright = std::clamp((fear - FEAR_FROM) / (float)(FEAR_FULL - FEAR_FROM), 0.0f, 1.0f);
	return std::min(MOST_RELIEF, BASE_RELIEF * std::clamp(fam, 0.0f, 1.0f) * fright * temperament * stage);
}

bool on() {
	static const bool off = devenv("OPENC2E_NO_COMFORT_OBJECTS") != nullptr;
	return !off;
}

void felt(Agent* creature, oldCreature* c, StimulusEvent& s) {
	if (engine.version != 2 || !creature || !c || !c->isAlive() || c->isAsleep())
		return;
	Agent* from = s.source.get();
	if (!from || from == creature || from->category != TOY)
		return;
	const int unid = creature->getUNID();
	Aid& a = aid();
	// developer aid: OPENC2E_TEST_COMFORT_HURT=1 hurts the creatures with odd
	// UNIDs (half of them) each time a toy stimulates them, as a toy that
	// hurts would (pain felt with the play)
	static const bool hurtAid = devenv("OPENC2E_TEST_COMFORT_HURT") != nullptr;
	if (hurtAid && (unid & 1)) {
		size_t k = 3; // (in a free slot, or in place of the last)
		for (size_t i = 0; i < 4; i++)
			if (s.feltAmount[i] <= 0 || s.feltChem[i] <= 0) {
				k = i;
				break;
			}
		int tries = 0;
		float before = c->getMind() ? c->getMind()->familiarity(TOY, &tries) : 0.0f;
		fmt::print("* COMFORT HURT t{} unid {} familiarity {:.2f} tries {}\n", (unsigned int)world.worldtickcount, unid, before, tries);
		c->addChemical(PAIN_UP, 60);
		s.feltChem[k] = PAIN_UP;
		s.feltAmount[k] = 60;
	}
	// hurt by it this very moment: no comfort from it
	for (size_t k = 0; k < 4; k++)
		if (s.feltAmount[k] > 0 && (s.feltChem[k] == PAIN_UP || s.feltChem[k] == INJURY_UP || s.feltChem[k] == PUNISH))
			return;
	const unsigned int now = world.worldtickcount;
	if (a.on)
		a.lastToyPlay[unid] = now;
	int fear = c->getChemical(CHEM_FEAR);
	if (fear <= FEAR_FROM)
		return;
	CreatureMind* mind = c->getMind();
	int tries = 0;
	float fam = mind ? mind->familiarity(TOY, &tries) : 0.0f;
	if (a.on) {
		int native = 0; // the toy's own fear decrease (some of C2's toys have one)
		for (size_t k = 0; k < 4; k++)
			if (s.feltChem[k] == EASE_FEAR)
				native += s.feltAmount[k];
		a.pending.push_back({unid, true, fam, fear, now, (int)c->getStage(), native});
		fmt::print("* COMFORT PLAY t{} unid {} stage {} toy {} {} {} familiarity {:.2f} tries {} fear {} felt {}:{} {}:{} {}:{} {}:{} ", now, unid, (int)c->getStage(),
			(int)from->family, (int)from->genus, from->species, fam, tries, fear,
			s.feltChem[0], s.feltAmount[0], s.feltChem[1], s.feltAmount[1], s.feltChem[2], s.feltAmount[2], s.feltChem[3], s.feltAmount[3]);
	}
	auto it = lastComfort.find(unid);
	bool rested = it == lastComfort.end() || now - it->second >= STEP_TICKS;
	// (developer aid: OPENC2E_COMFORT_SCALE=x multiplies it, for comparison runs)
	static const float scale = [] {
		const char* k = devenv("OPENC2E_COMFORT_SCALE");
		return k ? std::max(0.0f, (float)atof(k)) : 1.0f;
	}();
	float r = on() && rested ? scale * relief(fam, fear, temperamentFactor(c->temperament.z), stageWeight((int)c->getStage())) : 0.0f;
	if (a.on) { // (counted alike with comfort on or off, a step apart)
		auto ld = a.lastDue.find(unid);
		if ((ld == a.lastDue.end() || now - ld->second >= STEP_TICKS) &&
			scale * relief(fam, fear, temperamentFactor(c->temperament.z), stageWeight((int)c->getStage())) >= 0.5f) {
			a.due[unid]++;
			a.lastDue[unid] = now;
		}
	}
	int easeFear = units(r), easeStress = units(r * stressShare);
	easeStress = std::min(easeStress, (int)c->getChemical(CHEM_STRESS));
	easeFear = std::min(easeFear, fear);
	if (a.on)
		fmt::print("relief {:.2f} -> fear -{} stress -{}{}\n", r, easeFear, easeStress, rested ? "" : " (within a step)");
	if (easeFear <= 0 && easeStress <= 0)
		return;
	lastComfort[unid] = now;
	if (easeFear > 0)
		c->toyComforts++;
	if (a.on && easeFear > 0)
		a.eased[unid]++;
	c->subChemical(CHEM_FEAR, (unsigned char)easeFear);
	c->subChemical(CHEM_STRESS, (unsigned char)easeStress);
	// felt, as the toy's own effects are: the mind learns it
	auto add = [&](int chem, int amount) {
		if (amount <= 0)
			return;
		for (size_t k = 0; k < 4; k++)
			if (s.feltChem[k] == chem && s.feltAmount[k] > 0) {
				s.feltAmount[k] = std::min(255, s.feltAmount[k] + amount);
				return;
			}
		for (size_t k = 0; k < 4; k++)
			if (s.feltAmount[k] <= 0 || s.feltChem[k] <= 0) {
				s.feltChem[k] = chem;
				s.feltAmount[k] = amount;
				return;
			}
	};
	add(EASE_FEAR, easeFear);
	add(EASE_STRESS, easeStress);
}

void tick() {
	Aid& a = aid();
	if (!a.on || engine.version != 2)
		return;
	const unsigned int now = world.worldtickcount;
	struct Norn {
		Agent* body;
		oldCreature* c;
	};
	std::vector<Norn> norns;
	for (auto& ag : world.agents) {
		if (!ag || ag->isDying() || ag->genus != 1)
			continue;
		oldCreature* c = creatureOf(ag.get());
		if (c && c->isAlive())
			norns.push_back({ag.get(), c});
	}
	auto findNorn = [&](int unid) -> oldCreature* {
		for (auto& n : norns)
			if (n.body->getUNID() == unid)
				return n.c;
		return nullptr;
	};
	// a play's (or a quiet moment's) fear 5 seconds on
	for (size_t i = 0; i < a.pending.size();) {
		auto& p = a.pending[i];
		if (now < p.at + STEP_TICKS) {
			i++;
			continue;
		}
		if (oldCreature* c = findNorn(p.unid)) {
			auto lp = a.lastToyPlay.find(p.unid);
			bool playedSince = lp != a.lastToyPlay.end() && lp->second > p.at;
			if (p.play || !playedSince)
				fmt::print("* COMFORT AFTER {} t{} unid {} stage {} familiarity {:.2f} fear {} -> {} comfort {} native {}\n", p.play ? "play" : "none", now, p.unid,
					p.stage, p.fam, p.fear0, (int)c->getChemical(CHEM_FEAR), on() ? 1 : 0, p.native);
		}
		a.pending.erase(a.pending.begin() + (long)i);
	}
	// every step, the frightened that are not playing: their fear's course
	if (now % STEP_TICKS == 0)
		for (auto& n : norns) {
			int fear = n.c->getChemical(CHEM_FEAR);
			auto lp = a.lastToyPlay.find(n.body->getUNID());
			bool recent = lp != a.lastToyPlay.end() && now - lp->second < STEP_TICKS;
			if (fear > FEAR_FROM && !n.c->isAsleep() && !playingToy(n.c) && !recent) {
				int tries = 0;
				float fam = n.c->getMind() ? n.c->getMind()->familiarity(TOY, &tries) : 0.0f;
				a.pending.push_back({n.body->getUNID(), false, fam, fear, now, (int)n.c->getStage()});
			}
		}
	// what each did after the last fright, and before this one
	if (a.scares > 0)
		for (auto& n : norns) {
			auto found = a.tracks.find(n.body->getUNID());
			if (found == a.tracks.end())
				continue; // asleep at the fright
			auto& t = found->second;
			unsigned int since = now - a.lastScare;
			bool afraid = since < a.window, calm = since >= a.period - a.window;
			if (n.c->isAsleep())
				continue;
			if (afraid) {
				t.afraidPlay = t.afraidPlay || playingToy(n.c);
				t.afraidSeen = t.afraidSeen || toyInSight(n.c);
			} else if (calm) {
				t.calmPlay = t.calmPlay || playingToy(n.c);
				t.calmSeen = t.calmSeen || toyInSight(n.c);
			}
		}
	if (now >= a.nextScare) {
		if (a.scares > 0)
			for (auto& n : norns) {
				auto it = a.tracks.find(n.body->getUNID());
				if (it == a.tracks.end())
					continue;
				auto& t = it->second;
				fmt::print("* COMFORT CHOICE scare {} unid {} stage {} familiarity {:.2f} fear {} afraid: toy seen {} played {} calm: toy seen {} played {} comfort {} due {} eased {}\n",
					a.scares, n.body->getUNID(), t.stage, t.fam, t.afraidFear, t.afraidSeen ? 1 : 0, t.afraidPlay ? 1 : 0, t.calmSeen ? 1 : 0, t.calmPlay ? 1 : 0, on() ? 1 : 0,
					a.due[n.body->getUNID()], a.eased[n.body->getUNID()]);
			}
		a.tracks.clear();
		a.scares++;
		a.lastScare = now;
		a.nextScare = now + a.period;
		int scared = 0;
		for (auto& n : norns) {
			if (n.c->isAsleep())
				continue;
			if (n.c->getChemical(CHEM_FEAR) < a.level)
				n.c->setChemicalLevel(CHEM_FEAR, (unsigned char)a.level);
			scared++;
			auto& t = a.tracks[n.body->getUNID()];
			int tries = 0;
			t.fam = n.c->getMind() ? n.c->getMind()->familiarity(TOY, &tries) : 0.0f;
			t.stage = (int)n.c->getStage();
			t.afraidFear = n.c->getChemical(CHEM_FEAR);
		}
		fmt::print("* COMFORT SCARE {} t{} norns {} frightened {} to fear {}\n", a.scares, now, norns.size(), scared, a.level);
	}
	// with OPENC2E_TEST_SELECT=comforted, the norn toys have calmed most is
	// selected (for pictures of the Owner's Kit's comfort section)
	static const bool selectComforted = devenv("OPENC2E_TEST_SELECT") && std::string(devenv("OPENC2E_TEST_SELECT")) == "comforted";
	if (selectComforted && now % 200 == 0) {
		Agent* best = nullptr;
		unsigned int most = 0;
		for (auto& n : norns)
			if (n.c->toyComforts > most)
				most = n.c->toyComforts, best = n.body;
		if (best && best != world.selectedcreature.get())
			for (auto& ag : world.agents)
				if (ag.get() == best) {
					world.selectCreature(ag);
					break;
				}
	}
	if (now % 6000 == 0)
		for (auto& n : norns) {
			CreatureMind* m = n.c->getMind();
			if (!m)
				continue;
			int tries = 0;
			float fam = m->familiarity(TOY, &tries);
			MindView v;
			float fear1 = 0, fear2 = 0;
			int n1 = 0, n2 = 0;
			if (m->view(v))
				for (auto& l : v.lessons)
					if (l.category == TOY && l.who.empty()) {
						if (l.decision == 1)
							fear1 = l.delta[9], n1 = l.count;
						else if (l.decision == 2)
							fear2 = l.delta[9], n2 = l.count;
					}
			fmt::print("* COMFORT LESSON t{} unid {} stage {} familiarity {:.2f} tries {} push: {} tries fear {:+.4f} pull: {} tries fear {:+.4f} comfort {}\n", now,
				n.body->getUNID(), (int)n.c->getStage(), fam, tries, n1, fear1, n2, fear2, on() ? 1 : 0);
		}
}

} // namespace Comfort
