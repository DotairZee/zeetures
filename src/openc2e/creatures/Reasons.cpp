/*
 *  Reasons.cpp
 *  openc2e (Zeetures)
 *
 *  What made a creature feel as it does: see Reasons.h.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "creatures/Reasons.h"

#include "Agent.h"
#include "AgentHelpers.h"
#include "Engine.h"
#include "PointerAgent.h"
#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Language.h"
#include "creatures/NewVerbs.h"
#include "creatures/Relationships.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "common/devenv.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>

namespace Reasons {

namespace {

// the needs, and the word list's numbers (as in CreatureSpeech.cpp)
enum { PAIN, SAD, HUNGRY, COLD, HOT, TIRED, SLEEPY, LONELY, CROWDED, SCARED, BORED, ANGRY, FRIENDLY, HURT, CHOKING, THIRSTY, STRESSED };
const int W_HIT = 13, W_ME = 16, W_NORN = 52, W_DRIVE0 = 56, W_NO = 74;
const int CAT_HAND = 1, CAT_FOOD = 6, CAT_DRINK = 7, CAT_TOY = 13;
const int UP0 = 18; // the chemical that raises need 0 (pain); the rest follow
const float SEEN_X = 450, SEEN_Y = 150; // px: about it

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_REASONS") != nullptr;
	return w;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(oldCreature* c) {
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

Agent* bodyOf(const std::string& moniker) {
	if (moniker.empty() || !world.history || !world.history->hasMoniker(moniker))
		return nullptr;
	Agent* a = world.history->getMoniker(moniker).owner.get();
	return a && !a->isDying() ? a : nullptr;
}

// in sight, and no farther than it would notice
bool about(Agent* body, oldCreature* c, Agent* a) {
	float dx = a->x + a->getWidth() / 2.0f - body->x - body->getWidth() / 2.0f;
	const float dy = a->y + a->getHeight() / 2.0f - body->y - body->getHeight() / 2.0f;
	return std::fabs(dx) < SEEN_X && std::fabs(dy) < SEEN_Y && c->canSee(AgentRef(a));
}

int nounOf(int kind) {
	const int w = kind >= 0 && kind < 40 ? Language::wordOfKind(kind) : -1;
	return w >= 0 && (size_t)w < engine.wordlist.size() && !engine.wordlist[w].empty() ? w : -1;
}

} // namespace

float left(const Cause& c, unsigned int now) {
	if (!c.tick || now < c.tick || now - c.tick > FORGOTTEN)
		return 0;
	return c.weight * std::exp2(-(float)(now - c.tick) / 600.0f);
}

Cause keep(const Cause& kept, const Cause& fresh) {
	const float old = left(kept, fresh.tick);
	if (old > 0 && kept.who == fresh.who && kept.kind == fresh.kind && kept.noise == fresh.noise) {
		Cause c = fresh; // (the same again)
		c.weight = std::min(1.0f, old + fresh.weight);
		if (c.verb < 0)
			c.verb = kept.verb;
		return c;
	}
	return old > fresh.weight ? kept : fresh;
}

void note(oldCreature* c, int need, const Cause& cause) {
	if (!c || need < 0 || need >= NEEDS || cause.weight <= 0)
		return;
	c->causes[need] = keep(c->causes[need], cause);
	if (watching())
		fmt::print("* REASON {} need {}: {} kind {}{} ({:.2f})\n", monikerOf(c), need, cause.who.empty() ? "-" : cause.who, cause.kind, cause.noise ? " noise" : "", cause.weight);
}

void felt(Agent* body, oldCreature* c, const StimulusEvent& s) {
	if (!body || !c || engine.version != 2)
		return;
	// (a slap or a pat of the hand is a stimulus the creature's own script
	// gives it, numbered 3 and 1)
	const bool slap = s.numbered && s.id == 3;
	Agent* src = s.source.get();
	if (slap)
		src = (Agent*)world.hand();
	if (!src || src == body || src->isDying())
		return; // (its own doing, or nobody's)
	Cause cause;
	cause.kind = src->category;
	if (src == (Agent*)world.hand()) {
		cause.who = "hand";
		cause.kind = CAT_HAND;
	} else if (oldCreature* other = creatureOf(src)) {
		cause.who = monikerOf(other);
		cause.kind = Language::kindOfWord(W_NORN + std::clamp((int)src->genus, 1, 3) - 1);
	}
	cause.tick = std::max(1u, world.tickcount);
	// a blow: pain or injury from a creature or the hand
	for (size_t k = 0; k < 4; k++)
		if (!cause.who.empty() && s.feltAmount[k] > 0 && (s.feltChem[k] == UP0 + PAIN || s.feltChem[k] == UP0 + HURT))
			cause.verb = W_HIT;
	for (size_t k = 0; k < 4; k++) {
		const int need = s.feltChem[k] - UP0;
		if (s.feltAmount[k] <= 0 || need < 0 || need >= NEEDS)
			continue;
		cause.weight = std::min(1.0f, s.feltAmount[k] / 255.0f);
		note(c, need, cause);
	}
}

Answer why(Agent* body, oldCreature* c, int need) {
	Answer r;
	if (!body || !c || need < 0 || need >= NEEDS)
		return r;
	if (feelingAnswer((int)c->getDrive((unsigned int)need)) < 0) {
		r.feels = false;
		return r;
	}
	const unsigned int now = world.tickcount;
	auto says = [&](int key, std::vector<int> words, std::vector<std::string> thought) {
		r.known = true;
		r.key = key;
		r.words = std::move(words);
		r.thought = std::move(thought);
	};

	// what was done to it: who or what
	if (const Cause& k = c->causes[need]; left(k, now) > 0.02f) {
		const int noun = nounOf(k.kind);
		std::vector<std::string> t;
		if (k.who == "hand")
			t.push_back("hand");
		else if (!k.who.empty())
			t.push_back("who:" + k.who);
		if (k.noise || k.who.empty())
			t.push_back(fmt::format("cat:{}", k.kind));
		t.push_back(k.noise ? "bang" : k.verb == W_HIT ? "pain" : need == SCARED ? "fear" : "bang");
		if (noun >= 0) {
			if (k.verb == W_HIT)
				says(noun, {noun, W_HIT, W_ME}, t);
			else if (k.verb == NewVerbs::DANCE && (size_t)NewVerbs::DANCE < engine.wordlist.size())
				says(noun, {noun, NewVerbs::DANCE}, t); // ("grendel dance")
			else
				says(noun, {noun}, t);
			return r;
		}
	}

	// what is so about it now
	int others = 0, kin = 0;
	bool food = false, toy = false, drink = false;
	Agent* feared = nullptr;
	Agent* liked = nullptr;
	float mostFear = 0.35f, mostLiked = 0.3f;
	for (auto& a : world.agents) {
		if (!a || a.get() == body || a->isDying() || a->invisible() || !about(body, c, a.get()))
			continue;
		if (oldCreature* o = creatureOf(a.get())) {
			if (!o->isAlive())
				continue;
			others++;
			kin += a->genus == body->genus;
			if (auto it = c->bonds.find(monikerOf(o)); it != c->bonds.end()) {
				if (it->second.fear > mostFear)
					mostFear = it->second.fear, feared = a.get();
				if (it->second.affinity > mostLiked)
					mostLiked = it->second.affinity, liked = a.get();
			}
		} else {
			// (as its mind sees food: ripe, and for its age)
			const bool eats = edibleNow(a.get()) > 0.0f && (int)c->getStage() <= foodMaxStage(a.get());
			food = food || eats;
			if (watching() && need == HUNGRY && edibleScent(a.get()) > 0.0f)
				fmt::print("* REASON food about: {} at {:.0f},{:.0f}{}\n", a->identify(), a->x, a->y, eats ? "" : " (not to be eaten now)");
			toy = toy || a->category == CAT_TOY;
			drink = drink || a->category == CAT_DRINK;
		}
	}
	auto kindWord = [](Agent* a) { return W_NORN + std::clamp((int)a->genus, 1, 3) - 1; };
	auto none = [&](int kind, std::vector<std::string> t) {
		if (const int w = nounOf(kind); w >= 0)
			says(w, {W_NO, w}, std::move(t));
	};
	// the strongest other need, for the two that gather the rest
	auto other = [&]() {
		int most = -1, level = 90;
		for (int i = 0; i < NEEDS; i++)
			if (i != SAD && i != STRESSED && i != FRIENDLY && (int)c->getDrive((unsigned int)i) > level)
				most = i, level = (int)c->getDrive((unsigned int)i);
		return most;
	};
	switch (need) {
		case HUNGRY:
			if (!food)
				none(CAT_FOOD, {"hunger", "cross"});
			break;
		case THIRSTY:
			if (!drink)
				none(CAT_DRINK, {fmt::format("cat:{}", CAT_DRINK), "cross"});
			break;
		case BORED:
			if (!toy)
				none(CAT_TOY, {fmt::format("cat:{}", CAT_TOY), "cross"});
			break;
		case LONELY: {
			// (the one it misses, if there is one: a mate, else the
			// friend it likes best)
			std::string missed;
			float most = 0;
			for (auto& [mon, b] : c->bonds)
				if ((b.mate || b.friend_) && bodyOf(mon) && b.affinity + (b.mate ? 1 : 0) > most)
					most = b.affinity + (b.mate ? 1 : 0), missed = mon;
			const int w = W_NORN + std::clamp((int)body->genus, 1, 3) - 1;
			if (kin == 0)
				says(w, {W_NO, w}, {missed.empty() ? "people" : "who:" + missed, "cross"});
			else if (!missed.empty() && !about(body, c, bodyOf(missed))) // (others about, but not that one)
				says(W_DRIVE0 + need, {W_ME, W_DRIVE0 + need}, {"who:" + missed, "cross"});
			break;
		}
		case CROWDED:
			if (others >= 3)
				says(kindWord(body), {kindWord(body), kindWord(body), kindWord(body)}, {"people", "people", "bang"});
			break;
		case SCARED:
			if (feared)
				says(kindWord(feared), {kindWord(feared)}, {"who:" + monikerOf(creatureOf(feared)), "fear"});
			break;
		case FRIENDLY:
			if (liked)
				says(kindWord(liked), {kindWord(liked)}, {"who:" + monikerOf(creatureOf(liked)), "heart"});
			break;
		case COLD:
		case HOT:
			if (auto room = world.map ? world.map->roomAt(body->x + body->getWidth() / 2.0f, body->y + body->getHeight() / 2.0f) : nullptr) {
				// (the air where it is: no word for it)
				const float t = room->tempf >= 0 ? room->tempf : (float)room->temp;
				if (need == COLD ? t < 90 : t > 165)
					says(W_DRIVE0 + need, {W_ME, W_DRIVE0 + need}, {need == COLD ? "snow" : "sun"});
			}
			break;
		case CHOKING:
			if (auto* sk = dynamic_cast<SkeletalCreature*>(body); sk && sk->waterLine >= 0)
				says(W_DRIVE0 + need, {W_ME, W_DRIVE0 + need}, {"breath", "arrow_up"});
			break;
		case SAD:
		case STRESSED:
			if (const int o = other(); o >= 0)
				says(W_DRIVE0 + o, {W_ME, W_DRIVE0 + o}, {});
			break;
		default: break;
	}
	return r;
}

} // namespace Reasons
