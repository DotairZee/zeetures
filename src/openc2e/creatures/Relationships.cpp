/*
 *  Relationships.cpp
 *  openc2e
 *
 *  Bonds between creatures. See Relationships.h.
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

#include "Relationships.h"
#include "creatures/Dancing.h"
#include "creatures/Achievements.h"
#include "creatures/Experiments.h"
#include "creatures/Lightning.h"
#include "creatures/Kinds.h"
#include "BrainOrgan.h"
#include "common/devenv.h"

#include "Agent.h"
#include "Engine.h"
#include "PointerAgent.h"
#include "World.h"
#include "creatures/Nature.h"
#include "creatures/Quirks.h"
#include "creatures/Breeding.h"
#include "creatures/Dreams.h"
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "creatures/Experiments.h"
#include "Interbreeding.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <sstream>
#include <vector>

namespace Relationships {

namespace {

const unsigned int STEP_TICKS = 50; // a step every 5 seconds
const float HELP_GAIN = 0.5f; // a full-strength reward moves recent feeling this much
const float HARM_WEIGHT = 3.0f; // harm counts this many times as much as help
const float AFFINITY_SHARE = 0.4f; // of each event's move, how much reaches the slow meter
const unsigned int APART = 3000; // ticks without contact before the meter fades (5 minutes)

// C2 chemicals (stimuli): 18-34 raise drives 0-16, 35-51 ease them; 52
// reward, 53 punishment. Body chemicals: drive d is chemical d + 1.
const int PAIN_UP = 18, INJURY_UP = 31, EASE0 = 35, REWARD = 52, PUNISH = 53;
const int CROWDED_UP = 26, COLD_EASE = 38;
const int CHEM_PAIN = 1, CHEM_COLD = 4, CHEM_LONELY = 8, CHEM_FEAR = 10, CHEM_SEX = 13, CHEM_STRESS = 17;

// Shared warmth (Relationships.h). Each second shared at full need moves
// recent feeling this much (a cold creature's ten seconds in the sauna come
// to about a kiss's worth); halved with each WARMTH_REPEAT "freezing seconds"
// shared with the same one lately (WARMTH_FADE per step: half in about 20
// minutes); the crowding felt with it takes away its amount over
// WARMTH_CROWD (the sauna's: 4 a second for two, about a fifth less; 9 for
// three, about two fifths). Warmed within WARMTH_SAME ticks of each other is
// the same moment (one second of the sauna's).
const float WARMTH_GAIN = 0.025f;
const float WARMTH_REPEAT = 3.0f;
const float WARMTH_FADE = 0.99712f;
const float WARMTH_CROWD = 22.0f;
const unsigned int WARMTH_SAME = 15;

const char* driveName(int d) {
	static const char* names[17] = {"pain", "pleasure", "hunger", "cold", "heat", "tiredness", "sleepiness", "loneliness",
		"crowdedness", "fear", "boredom", "anger", "sex drive", "injury", "breathlessness", "thirst", "stress"};
	return d >= 0 && d < 17 ? names[d] : "a need";
}

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_BONDS") != nullptr;
	return w;
}

CreatureAgent* creatureAgentOf(Agent* a) {
	return dynamic_cast<CreatureAgent*>(a);
}

oldCreature* creatureOf(Agent* a) {
	CreatureAgent* ca = creatureAgentOf(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(oldCreature* c) {
	return c ? world.history->findMoniker(c->getGenome()) : std::string();
}

// close enough to be together: about a room's width on the same floor
bool together(Agent* a, Agent* b) {
	float ax = a->x + a->getWidth() / 2.0f, bx = b->x + b->getWidth() / 2.0f;
	float ay = a->y + a->getHeight(), by = b->y + b->getHeight();
	return std::fabs(ax - bx) < 350.0f && std::fabs(ay - by) < 150.0f;
}

void move(Bond& b, float x) {
	b.recent = std::clamp(b.recent + x, -1.0f, 1.0f);
	// the meter moves less as it nears the end it is moving toward
	float room = x > 0 ? 1.0f - b.affinity : 1.0f + b.affinity;
	b.affinity = std::clamp(b.affinity + x * AFFINITY_SHARE * std::max(0.1f, room), -1.0f, 1.0f);
}

// Childhood friends (Relationships.h). What each good moment shared while
// both are babies or children adds (ten plays with the same toy make them
// childhood friends, or about 35 minutes of nothing but each other's
// company, or some of each); the same two count one moment in SHARED_AGAIN
// ticks; and two who enjoyed it within SHARED_SAME ticks of each other, close
// by, did so together.
const int TOY = 13, FOOD = 6; // categories
const float SAME_TOY = 0.1f, OTHER_TOY = 0.06f, MEAL = 0.05f, KINDNESS = 0.08f, DANCE = 0.1f, RITE = 0.1f;
const float SIDE_BY_SIDE = 0.0024f; // each 5 seconds
const float SHARED_LIKING = 0.06f; // recent feeling, each moment (the meter gets its share)
const unsigned int SHARED_SAME = 300, SHARED_AGAIN = 200;
const float CHILDHOOD_LASTS = 0.4f, FAMILY_LASTS = 0.35f; // of the meter, however long apart
const float CHILDHOOD_MOST = 0.6f, FAMILY_MOST = 0.45f; // how far time together alone takes it

bool childhoodsOn() {
	static const bool off = devenv("OPENC2E_NO_CHILDHOOD_FRIENDS") != nullptr; // (to compare)
	return !off;
}

// (harder: one slow to make friends, a Wanderer or a Food-finder, owner
// 2026-12-13: they need to like the other more, and know them better)
void relabel(Bond& b, bool harder = false) {
	const bool young = b.childhood >= 1; // (childhood friends, more readily)
	if (!b.friend_ && b.affinity > (young ? 0.38f : harder ? 0.7f : 0.5f) && b.familiarity > (young ? 0.1f : harder ? 0.5f : 0.3f))
		b.friend_ = true;
	else if (b.friend_ && b.affinity < 0.35f)
		b.friend_ = false;
	if (!b.enemy && b.affinity < -0.5f)
		b.enemy = true;
	else if (b.enemy && b.affinity > -0.35f)
		b.enemy = false;
}

// relabels, and tells the creature's story of a new friend, enemy or fear
// (and remembers it for its dreams: Dreams.h)
void relabelAndTell(oldCreature* c, const std::string& self, const std::string& other, Bond& b, bool wasFeared) {
	bool wasFriend = b.friend_, wasEnemy = b.enemy;
	bool harder = Lightning::foodFinder(c->getAgent());
	for (auto& r : Experiments::recipesOf(self))
		harder |= r.key == "wanderer";
	relabel(b, harder);
	if (!wasFriend && b.friend_) {
		world.history->tell(self, storyEntry::befriended, other);
		Dreams::noteBond(c, other, true);
	}
	if (!wasEnemy && b.enemy) {
		world.history->tell(self, storyEntry::enemy, other);
		Dreams::noteBond(c, other, false);
	}
	if (!wasFeared && b.fear > 0.5f)
		world.history->tell(self, storyEntry::fears, other);
}

struct Living {
	Agent* body;
	CreatureAgent* ca;
	oldCreature* c;
	std::string moniker;
};

std::vector<Living> living() {
	std::vector<Living> out;
	for (auto& a : world.agents) {
		if (!a || a->isDying() || Experiments::frozen(a.get())) // (frozen in the cryo cabinet: its bonds wait)
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive())
			continue;
		std::string m = monikerOf(c);
		if (!m.empty())
			out.push_back({a.get(), creatureAgentOf(a.get()), c, m});
	}
	return out;
}

} // namespace

bool childhoodFriend(const Bond& b) {
	return b.childhood >= 1 && !b.enemy && b.affinity > 0.2f && b.fear <= 0.5f;
}

float closeness(float relatedness) {
	return std::clamp(2 * relatedness, 0.0f, 1.0f);
}

float lasting(const Bond& b, float closeness) {
	return std::max(b.childhood >= 1 ? CHILDHOOD_LASTS : 0.0f, FAMILY_LASTS * closeness);
}

bool childhoodMoment(Bond& b, float amount, float closeness, float open) {
	if (amount <= 0 || b.childhood >= 1 || b.enemy || b.affinity < -0.2f || b.fear > 0.3f)
		return false;
	b.childhood = std::min(1.0f, b.childhood + amount * open * (1 + 0.5f * closeness));
	return b.childhood >= 1;
}

namespace {
float closenessOf(const std::string& a, const std::string& b) {
	return childhoodsOn() ? closeness(relatedness(a, b)) : 0.0f;
}

bool isYoung(oldCreature* c) {
	return c && (int)c->getStage() <= 1;
}

// A good moment `me` and `them` had together, both babies or children, to
// my side of it. `what`: what it was, null for only being together, which is
// not counted one at a time; `tell`: it is not on the map yet ("played with
// me"), nor liked for it.
void sharedYoung(oldCreature* me, oldCreature* them, float amount, const char* what, bool tell = false) {
	if (!childhoodsOn() || me == them || !isYoung(me) || !isYoung(them) || !me->isAlive() || !them->isAlive())
		return;
	const std::string self = monikerOf(me), other = monikerOf(them);
	if (self.empty() || other.empty() || self == other)
		return;
	Bond& b = me->bonds[other];
	const unsigned int now = world.worldtickcount;
	if (what) {
		if (b.lastShared && now - b.lastShared < SHARED_AGAIN)
			return;
		if (b.enemy || b.affinity < -0.2f || b.fear > 0.3f)
			return;
		b.lastShared = std::max(1u, now);
		b.lastContact = now;
		if (tell) {
			b.events[what]++;
			move(b, SHARED_LIKING * me->temperament.factor(SOCIABILITY, 0.3f));
		}
	}
	// (between kinds it takes longer, as all liking does: inPeace)
	const bool otherKind = me->getAgent() && them->getAgent() && me->getAgent()->genus != them->getAgent()->genus;
	const bool now1 = childhoodMoment(b, amount, closenessOf(self, other), otherKind ? std::min(1.0f, 0.6f * Nature::way(me, Nature::OPEN_KINDS)) : 1.0f);
	if (now1) {
		b.coReared = true;
		move(b, 0.5f);
		world.history->tell(self, storyEntry::childhoodFriends, other);
		Dreams::noteBond(me, other, true);
		Dancing::goodNews(me, 0.5f, "childhood");
		relabelAndTell(me, self, other, b, true);
	}
	if (watching() && (what || now1))
		fmt::print("* YOUNG {} -> {}: {} childhood {:.2f} affinity {:+.2f}{}\n", self, other, what ? what : "side by side", b.childhood, b.affinity,
			now1 ? " childhood friends" : "");
}

void sharedYoung(oldCreature* me, const std::string& other, float amount, const char* what) {
	if (!isYoung(me))
		return;
	for (Agent* a : world.creaturesNow())
		if (oldCreature* o = a && !a->isDying() ? creatureOf(a) : nullptr; o && o != me && isYoung(o) && monikerOf(o) == other)
			return sharedYoung(me, o, amount, what);
}

// who lately enjoyed a toy or some food, among the young
struct Enjoyed {
	AgentRef body, thing;
	int category = 0;
	unsigned int tick = 0;
};
std::vector<Enjoyed> enjoyed;

// A young creature enjoyed a toy or food: any other who did so close by, a
// moment ago, did it with it.
void enjoyedTogether(Agent* creature, oldCreature* c, Agent* thing) {
	if (!childhoodsOn() || !isYoung(c) || c->isAsleep())
		return;
	const unsigned int now = world.worldtickcount;
	enjoyed.erase(std::remove_if(enjoyed.begin(), enjoyed.end(),
					  [&](const Enjoyed& e) { return !e.body || now - e.tick > SHARED_SAME || (e.body.get() == creature && e.category == thing->category); }),
		enjoyed.end());
	for (auto& e : enjoyed) {
		Agent* body = e.body.get();
		oldCreature* them = creatureOf(body);
		if (body == creature || e.category != thing->category || !them || body->isDying() || !together(creature, body))
			continue;
		const float amount = thing->category == FOOD ? MEAL : e.thing.get() == thing ? SAME_TOY : OTHER_TOY;
		const char* what = thing->category == FOOD ? "ate with me" : "played with me";
		sharedYoung(c, them, amount, what, true);
		sharedYoung(them, c, amount, what, true);
	}
	enjoyed.push_back({AgentRef(creature), AgentRef(thing), thing->category, now});
}
} // namespace

// how long after a creature puts something down it is still its gift
// witnesses this near (px, half as far up or down) may defend a friend, for
// this long (world ticks)
static const float DEFEND_SEE = 400.0f;
static const unsigned int DEFEND_TICKS = 200;
static const unsigned int GIFT_WINDOW = 1200;

// Shared warmth: who was lately warmed by each thing (by its UNID), how
// much each needed it then and how much the same warmth crowded it.
namespace {
struct Warmed {
	AgentRef body;
	unsigned int tick = 0;
	float need = 0, crowd = 1;
};
std::map<int, std::vector<Warmed>> warmedBy;

// one creature's side of a warmth shared with another
void shareWarmth(oldCreature* me, const Warmed& mine, oldCreature* them, unsigned int now) {
	std::string self = monikerOf(me), other = monikerOf(them);
	if (self.empty() || other.empty())
		return;
	Bond& b = me->bonds[other];
	bool wasFeared = b.fear > 0.5f;
	bool newTime = now - b.lastWarm > 100;
	b.lastWarm = b.lastContact = now;
	const char* what = "warmed up with me";
	float x = 0;
	if (b.enemy || b.affinity < -0.2f || b.fear > 0.5f) {
		// shut in with one it dislikes or fears
		what = "was shut in with me";
		b.fear = std::clamp(b.fear + 0.02f * mine.need * me->temperament.factor(BOLDNESS, -0.3f), 0.0f, 1.0f);
		me->addChemical(CHEM_STRESS, 2);
	} else {
		x = WARMTH_GAIN * mine.need * mine.crowd * me->temperament.factor(SOCIABILITY, 0.3f) / (1.0f + b.warmth / WARMTH_REPEAT);
		x *= 1.0f + 0.5f * Nature::way(me, Nature::WARM_HEART);
		move(b, x);
		b.warmth += mine.need;
	}
	if (newTime)
		b.events[what]++;
	relabelAndTell(me, self, other, b, wasFeared);
	if (watching())
		fmt::print("* BOND {} -> {}: {} ({:+.3f}; need {:.2f} crowd {:.2f}) recent {:+.2f} affinity {:+.2f} fear {:.2f} warmth {:.2f}\n", self, other,
			what, x, mine.need, mine.crowd, b.recent, b.affinity, b.fear, b.warmth);
}

// A creature warmed by a thing (not a creature) while riding something: any
// others warmed by the same thing a moment ago, riding too and close by,
// share it, both ways.
void warmedTogether(Agent* creature, oldCreature* c, Agent* source, const std::array<int, 4>& chems, const std::array<int, 4>& amounts) {
	static const bool off = devenv("OPENC2E_NO_SHARED_WARMTH") != nullptr; // (to compare)
	if (off)
		return;
	int warm = 0, crowd = 0;
	for (size_t k = 0; k < 4; k++) {
		if (chems[k] == COLD_EASE)
			warm += amounts[k];
		else if (chems[k] == CROWDED_UP)
			crowd += amounts[k];
	}
	// (only shut in together, riding something: the sauna's seats. The
	// world's heaters, 2 3 15 and 16, warm whoever stands near them every few
	// seconds, and bonded every creature lingering there)
	if (warm <= 0 || !creature->invehicle)
		return;
	unsigned int now = world.worldtickcount;
	Warmed mine;
	mine.body = AgentRef(creature);
	mine.tick = now;
	// as much as it needs warming (or soothing): a warm creature hardly
	mine.need = std::clamp(c->getChemical(CHEM_COLD) / 255.0f + 0.5f * c->getChemical(CHEM_PAIN) / 255.0f, 0.0f, 1.0f);
	mine.crowd = std::clamp(1.0f - crowd / WARMTH_CROWD, 0.0f, 1.0f);
	std::vector<Warmed>& list = warmedBy[source->getUNID()];
	list.erase(std::remove_if(list.begin(), list.end(), [&](const Warmed& w) { return !w.body || w.body.get() == creature || now - w.tick > WARMTH_SAME; }), list.end());
	for (auto& w : list) {
		Agent* themBody = w.body.get();
		oldCreature* them = creatureOf(themBody);
		if (!them || !them->isAlive() || themBody->isDying() || !themBody->invehicle || !together(creature, themBody))
			continue;
		shareWarmth(c, mine, them, now);
		shareWarmth(them, w, c, now);
	}
	if (watching())
		fmt::print("* WARMED {} by {} {} {} (need {:.2f} crowd {:.2f}, {} others this moment)\n", monikerOf(c), (int)source->family, (int)source->genus,
			(int)source->species, mine.need, mine.crowd, list.size());
	list.push_back(mine);
	// (things no longer warming anyone are let go)
	for (auto it = warmedBy.begin(); it != warmedBy.end();) {
		bool stale = true;
		for (auto& w : it->second)
			if (now - w.tick <= WARMTH_SAME)
				stale = false;
		it = stale ? warmedBy.erase(it) : std::next(it);
	}
}
} // namespace

namespace {
// what a stimulus did, as help and harm
struct Felt {
	float help = 0, harm = 0, fear = 0;
	int eased = -1, easedAmount = 0, rewarded = 0, hurt = 0, punished = 0;
};
Felt feltOf(const std::array<int, 4>& chems, const std::array<int, 4>& amounts) {
	Felt r;
	for (size_t k = 0; k < 4; k++) {
		int ch = chems[k], am = amounts[k];
		if (am <= 0)
			continue;
		float f = am / 255.0f;
		if (ch == REWARD) {
			r.help += f;
			r.rewarded += am;
		} else if (ch >= EASE0 && ch < EASE0 + 17) {
			r.help += 0.7f * f;
			if (am > r.easedAmount) {
				r.easedAmount = am;
				r.eased = ch - EASE0;
			}
		} else if (ch == PAIN_UP || ch == INJURY_UP) {
			r.harm += f;
			r.fear += 0.6f * f;
			r.hurt += am;
		} else if (ch == PUNISH) {
			r.harm += 0.7f * f;
			r.punished += am;
		}
	}
	return r;
}

// how far help and harm move a bond, and the fright of it, for this creature
float moved(oldCreature* c, const Bond& b, float help, float harm, float& fear, unsigned int now) {
	// temperament: sociable creatures warm faster, hot-tempered ones sour
	// harder (a grudge: Temperament.h, LEARN_GRUDGES), shy ones take more
	// fright
	const Temperament& t = c->temperament;
	float x = help * HELP_GAIN * t.factor(SOCIABILITY, 0.3f) - harm * HELP_GAIN * HARM_WEIGHT * Temperaments::learningFactor(t, Temperaments::LEARN_GRUDGES);
	fear *= t.factor(BOLDNESS, -0.3f);
	// making up after a fight counts double for a while (more for the
	// easygoing, who forgive sooner: LEARN_FORGIVING)
	if (x > 0 && b.lastHarm && now - b.lastHarm < 600)
		x *= 2.0f * Temperaments::learningFactor(t, Temperaments::LEARN_FORGIVING);
	// the warm-hearted (Boney grendels) are won over more easily (Nature.h)
	if (x > 0)
		x *= 1.0f + 0.5f * Nature::way(c, Nature::WARM_HEART);
	return x;
}

std::string whatWasFelt(const Felt& f, const char* easing) {
	if (f.hurt)
		return "hurt me";
	if (f.punished)
		return "punished me";
	if (f.rewarded)
		return "pleased me";
	return std::string(easing) + driveName(f.eased);
}

// a pat or slap counts at least this much (a breed whose genes give nothing
// for one still knows it for what it is)
const float TOUCH_LEAST = 0.25f;

void handMoved(oldCreature* c, float help, float harm, float fear, const std::string& what) {
	Bond& b = c->handBond;
	const unsigned int now = world.worldtickcount;
	float x = moved(c, b, help, harm, fear, now);
	if (x > 0 && c->coat.coat.piebald > 0)
		x *= 1.4f; // (quicker to grow fond of the hand: CoatEffects.h)
	move(b, x);
	b.fear = std::clamp(b.fear + fear, 0.0f, 1.0f);
	b.lastContact = now;
	if (harm > 0)
		b.lastHarm = now;
	b.events[what]++;
	relabel(b);
	if (watching())
		fmt::print("* BOND {} -> hand: {} ({:+.3f}) recent {:+.2f} affinity {:+.2f} fear {:.2f}\n", monikerOf(c), what, x, b.recent, b.affinity, b.fear);
}
} // namespace

void handTouched(oldCreature* c, bool pat, const std::array<int, 4>& chems, const std::array<int, 4>& amounts) {
	if (!c)
		return;
	const Felt f = feltOf(chems, amounts);
	if (pat)
		handMoved(c, std::max(f.help, TOUCH_LEAST), 0, 0, "patted me");
	else
		handMoved(c, 0, std::max(f.harm, TOUCH_LEAST), std::max(f.fear, 0.5f * TOUCH_LEAST), "slapped me");
}

bool metHand(const oldCreature* c) {
	return c && (c->handBond.familiarity > 0 || !c->handBond.events.empty());
}

void annoyed(oldCreature* c, Agent* who, float harm, float fear) {
	if (!c || !who || harm <= 0 || engine.version != 2)
		return;
	const std::string what = "woke me with a noise";
	if (who == (Agent*)world.hand()) {
		handMoved(c, 0, harm, fear, what);
		return;
	}
	oldCreature* other = creatureOf(who);
	const std::string them = other ? monikerOf(other) : std::string();
	if (them.empty() || other == c)
		return;
	Bond& b = c->bonds[them];
	const unsigned int now = world.worldtickcount;
	const float x = moved(c, b, 0, harm, fear, now);
	const bool wasFeared = b.fear > 0.5f;
	move(b, x);
	b.fear = std::clamp(b.fear + fear, 0.0f, 1.0f);
	b.lastContact = b.lastHarm = now;
	b.events[what]++;
	relabelAndTell(c, monikerOf(c), them, b, wasFeared);
}

void felt(Agent* creature, oldCreature* c, Agent* source, const std::array<int, 4>& chems, const std::array<int, 4>& amounts) {
	if (creature && c && source && source != creature && engine.version == 2 && !creatureOf(source))
		warmedTogether(creature, c, source, chems, amounts);
	if (creature && c && source && source != creature && engine.version == 2 && (source->category == TOY || source->category == FOOD))
		if (const Felt f = feltOf(chems, amounts); f.help > 0 && f.harm <= 0)
			enjoyedTogether(creature, c, source);
	oldCreature* other = creatureOf(source);
	// a gift: food (or anything) another creature carried over and put down
	// not long ago, felt from the thing itself, counts as from that creature
	// (the bring of tending and sharing is credited to the bringer)
	bool gift = false;
	static const bool noGifts = devenv("OPENC2E_NO_GIFT_CREDIT") != nullptr; // (to compare)
	if (!other && source && !noGifts && source->lastDroppedBy && world.worldtickcount - source->lastDroppedTick < GIFT_WINDOW) {
		Agent* giver = source->lastDroppedBy.get();
		if (giver && giver != creature && creatureOf(giver)) {
			other = creatureOf(giver);
			source = giver;
			gift = true;
		}
	}
	// the hand: "yes" and "no" (hearPraise), and what it put down not long
	// ago (only the good of that: a creature does not blame the hand for
	// what it gave)
	if (creature && c && source && !other && engine.version == 2 && world.hand()) {
		Agent* hand = (Agent*)world.hand();
		const bool said = source == hand;
		const bool given = !said && source->lastDroppedBy.get() == hand && world.worldtickcount - source->lastDroppedTick < GIFT_WINDOW;
		if (const Felt f = feltOf(chems, amounts); said && (f.help > 0 || f.harm > 0))
			handMoved(c, f.help, f.harm, f.fear, f.harm > f.help ? "said no" : "said yes");
		else if (given && f.help > 0 && f.harm <= 0)
			handMoved(c, f.help, 0, 0, whatWasFelt(f, "gave me something that eased my "));
	}
	if (!creature || !c || !other || source == creature || engine.version != 2)
		return;
	std::string them = monikerOf(other);
	if (them.empty())
		return;
	const Felt f = feltOf(chems, amounts);
	const float help = f.help, harm = f.harm;
	float fear = f.fear;
	if (help <= 0 && harm <= 0)
		return;
	// for its dreams (Dreams.h): the stronger of the two; and kindness in its
	// sleep eases a nightmare
	Dreams::noteCreature(c, them, help >= harm, std::max(help, harm));
	if (help > 0)
		Dreams::soothe(c);
	// for its brain (BrainOrgan.h): a kindness (a tickle, a kiss) is care,
	// and food or a toy brought half as much; being hurt or punished, a
	// stress
	if (help > 0)
		BrainOrgan::touched(c, gift ? 0.5f : 1.0f);
	if (harm > 0)
		BrainOrgan::harmed(c, harm);
	Bond& b = c->bonds[them];
	unsigned int now = world.worldtickcount;
	const float x = moved(c, b, help, harm, fear, now);
	bool wasFeared = b.fear > 0.5f;
	move(b, x);
	b.fear = std::clamp(b.fear + fear, 0.0f, 1.0f);
	b.lastContact = now;
	const std::string what = whatWasFelt(f, gift ? "brought me something that eased my " : "eased my ");
	if (harm > 0)
		b.lastHarm = now;
	b.events[what]++;
	relabelAndTell(c, monikerOf(c), them, b, wasFeared);
	if (help > 0 && harm <= 0)
		sharedYoung(c, other, KINDNESS, "kindness");
	// witnesses: creatures near the one hurt who count it a friend may stand
	// up for it against the one who hurt it (owner's idea, 2026-11-11: defend
	// friends; the mind decides whether, HomeostatMind::addDefend)
	static const bool noDefend = devenv("OPENC2E_NO_DEFEND") != nullptr; // (to compare)
	if (harm > 0 && !gift && !noDefend) {
		std::string victim = monikerOf(c);
		float vx = creature->x + creature->getWidth() / 2.0f, vy = creature->y + creature->getHeight() / 2.0f;
		for (auto& ag : world.agents) {
			if (!ag || ag.get() == creature || ag.get() == source || ag->isDying())
				continue;
			oldCreature* w = creatureOf(ag.get());
			if (!w)
				continue;
			float wx = ag->x + ag->getWidth() / 2.0f, wy = ag->y + ag->getHeight() / 2.0f;
			if (std::fabs(wx - vx) > DEFEND_SEE || std::fabs(wy - vy) > DEFEND_SEE / 2)
				continue;
			auto it = w->bonds.find(victim);
			if (it == w->bonds.end() || !(it->second.friend_ || it->second.mate) || it->second.affinity < 0.3f)
				continue;
			w->defendFrom = AgentRef(source);
			w->defendUntil = now + DEFEND_TICKS;
			// a Bulbous grendel, won over, stands up for a norn (Change of Heart)
			if (Kinds::personalities() && ag->genus == 2 && Kinds::isBulbous(w) && world.history->hasMoniker(victim) && world.history->getMoniker(victim).genus == 1)
				Achievements::note("change_of_heart", monikerOf(w));
			w->defendFor = victim;
			w->defendWeight = 0;
		}
	}
	// and the friends of the one who did it may join in, if the one hurt is no
	// friend of theirs (the owner: "mechanics that lead to, like, gang fights,
	// should be permissible"; HomeostatMind::addJoin)
	if (harm > 0 && !gift && groupsOn() && (int)c->getStage() >= 1) {
		const std::string victim = monikerOf(c);
		for (Agent* ag : world.creaturesNow()) {
			oldCreature* w = ag && ag != creature && ag != source && !ag->isDying() ? creatureOf(ag) : nullptr;
			if (!w || (int)w->getStage() < 1 || std::fabs(ag->x - creature->x) > DEFEND_SEE || std::fabs(ag->y - creature->y) > DEFEND_SEE / 2)
				continue;
			const Bond *to = bondOf(w, them), *of = bondOf(w, victim);
			if (!to || !(to->friend_ || to->mate) || to->affinity < 0.3f || (of && of->affinity >= 0.2f))
				continue;
			w->joinAgainst = AgentRef(creature);
			w->joinUntil = now + DEFEND_TICKS / 2;
			w->joinWith = them;
		}
	}
	if (watching())
		fmt::print("* BOND {} -> {}: {} ({:+.3f}) recent {:+.2f} affinity {:+.2f} fear {:.2f}\n", monikerOf(c), them, what, x, b.recent,
			b.affinity, b.fear);
}

bool groupsOn() {
	static const bool off = devenv("OPENC2E_NO_GROUPS") != nullptr; // (to compare)
	return !off;
}

To whatIs(float affinity, float fear) {
	return affinity < -0.2f || fear > 0.3f ? FOE : affinity >= 0.25f ? FOND : NEUTRAL;
}

To whatIs(oldCreature* c, Agent* other) {
	oldCreature* o = creatureOf(other);
	const Bond* b = c && o ? bondOf(c, monikerOf(o)) : nullptr;
	return b ? whatIs(b->affinity, b->fear) : NEUTRAL;
}

// Time together in peace (every 5 seconds of it): a dislike wears off, so
// that an old quarrel is not for ever; and one of another kind, which hardly
// ever does anything for it, is slowly liked for being there, up to a point:
// to be friends, they have to be good to each other. So are relatives, up to
// a point that is lower the more distant they are, and childhood friends. (The owner, 2027-01-01:
// "grendels and ettins and norns should be able to develop the same bonds
// (even if there are more hurdles to get there)".) Between kinds it takes
// longer, by how readily it takes to other kinds (Nature.h, OPEN_KINDS).
const unsigned int PEACE = 1200; // world ticks since it was last hurt by it (2 minutes)
const float PEACE_MENDS = 0.004f, PEACE_LIKES = 0.003f, PEACE_MOST = 0.45f;
const float PEACE_KNOWN = 0.15f; // met for some minutes in all (fond after an hour or so in one place)
static void inPeace(oldCreature* c, Bond& b, bool otherKind, float close, unsigned int now) {
	if (b.lastHarm && now - b.lastHarm < PEACE)
		return;
	const float open = otherKind ? 0.6f * Nature::way(c, Nature::OPEN_KINDS) : 1.0f;
	if (b.affinity < 0) {
		if (!Quirks::has(c, Quirks::GRUDGE))
			b.affinity *= 1 - PEACE_MENDS * open * Temperaments::learningFactor(c->temperament, Temperaments::LEARN_FORGIVING);
	} else {
		const float most = std::max({otherKind ? PEACE_MOST : 0.0f, FAMILY_MOST * close, b.childhood >= 1 ? CHILDHOOD_MOST : 0.0f});
		if (b.familiarity > PEACE_KNOWN && b.affinity < most && b.fear < 0.2f)
			b.affinity += PEACE_LIKES * open * c->temperament.factor(SOCIABILITY, 0.3f) * (1 - b.affinity / most);
	}
}

void tick() {
	static unsigned int counter = 0;
	if (engine.version != 2 || ++counter % STEP_TICKS != 0)
		return;
	unsigned int now = world.worldtickcount;
	std::vector<Living> all = living();
	for (auto& me : all) {
		bool lonely = me.c->getChemical(CHEM_LONELY) > 64;
		bool friendNear = false, mateAway = false, attracted = false;
		for (auto& them : all) {
			if (them.body == me.body)
				continue;
			bool near = together(me.body, them.body);
			auto it = me.c->bonds.find(them.moniker);
			if (!near && it == me.c->bonds.end())
				continue; // not met
			Bond& b = me.c->bonds[them.moniker];
			if (near) {
				b.familiarity += 0.004f * (1.0f - b.familiarity);
				if ((b.friend_ || b.mate) && b.affinity > 0.3f && b.lastContact && now - b.lastContact > 4500)
					Dancing::goodNews(me.c, 0.6f, b.mate ? "its mate is back" : "a friend is back");
				b.lastContact = now;
				if (lonely) // company eased a need
					move(b, 0.01f * me.c->temperament.factor(SOCIABILITY, 0.3f));
				if (groupsOn())
					inPeace(me.c, b, me.body->genus != them.body->genus, closenessOf(me.moniker, them.moniker), now);
				if ((int)me.c->getStage() <= 1 && (int)them.c->getStage() <= 1 && b.familiarity > 0.3f)
					b.coReared = true;
				if (!b.lastHarm || now - b.lastHarm >= PEACE)
					sharedYoung(me.c, them.c, SIDE_BY_SIDE, nullptr);
				if (childhoodFriend(b) && (int)me.c->getStage() >= 5 && (int)them.c->getStage() >= 5)
					Achievements::note("old_friends", me.moniker);
				if (b.friend_ || b.mate)
					friendNear = true;
				// a liked partner of the other sex, both grown, not barred kin
				if (b.affinity > 0.6f && Interbreeding::mayPair(them.body, me.body) && them.c->isFemale() != me.c->isFemale() &&
					(int)me.c->getStage() >= 2 && (int)me.c->getStage() <= 5 && (int)them.c->getStage() >= 2 &&
					(int)them.c->getStage() <= 5 && !kinBarred(me.ca, them.ca))
					attracted = true;
			} else if (b.mate)
				mateAway = true;
			// recent feeling and fear fade in minutes; the meter only after long apart
			b.recent *= 0.97f;
			b.warmth *= WARMTH_FADE;
			// (a fear of another fades faster for the bold, slower for the
			// reactive: Temperament.h, LEARN_FEAR_FADES)
			b.fear *= 1.0f - 0.015f * Temperaments::learningFactor(me.c->temperament, Temperaments::LEARN_FEAR_FADES);
			if (now - b.lastContact > APART) {
				// (a loyal one's hardly fades, a fickle one's soon does, and
				// a grudge is kept: Quirks.h)
				const float apart = 1 - 0.9f * Quirks::strength(me.c, Quirks::LOYAL) + 5 * Quirks::strength(me.c, Quirks::FICKLE);
				// (and something of it stays for childhood friends and for
				// relatives; less for a fickle one)
				const float stays = b.affinity > 0 ? lasting(b, closenessOf(me.moniker, them.moniker)) * (1 - 0.5f * Quirks::strength(me.c, Quirks::FICKLE)) : 0;
				if (!(b.affinity < 0 && Quirks::has(me.c, Quirks::GRUDGE)))
					b.affinity = std::max(b.affinity * (1 - (b.mate ? 0.0001f : 0.0005f) * apart), std::min(b.affinity, stays));
				if (b.childhood < 1 || b.familiarity > 0.3f) // (nor does one forget a childhood friend)
					b.familiarity *= 1 - 0.0002f * apart;
			}
			relabelAndTell(me.c, me.moniker, them.moniker, b, true);
		}
		// the hand near it: known by being about (not when it is invisible);
		// it fades as others do, but never for one that imprinted on it
		if (Bond& h = me.c->handBond; world.hand()) {
			const float hx = (float)world.hand()->pointerX(), hy = (float)world.hand()->pointerY();
			if (!world.handInvisible && std::fabs(me.body->x + me.body->getWidth() / 2.0f - hx) < 350.0f &&
				std::fabs(me.body->y + me.body->getHeight() / 2.0f - hy) < 150.0f) {
				h.familiarity += 0.004f * (1.0f - h.familiarity);
				h.lastContact = now;
			}
			h.recent *= 0.97f;
			h.fear *= 1.0f - 0.015f * Temperaments::learningFactor(me.c->temperament, Temperaments::LEARN_FEAR_FADES);
			if (now - h.lastContact > APART && !me.c->imprintedOnHand) {
				h.affinity *= 0.9995f;
				h.familiarity *= 0.9998f;
			}
			relabel(h);
		}
		// a friend nearby eases fear and stress; a mate away is missed; a
		// liked partner stirs desire
		if (friendNear) {
			me.c->subChemical(CHEM_FEAR, 1);
			me.c->subChemical(CHEM_STRESS, 1);
		}
		if (mateAway)
			me.c->addChemical(CHEM_LONELY, 1);
		if (attracted)
			me.c->addChemical(CHEM_SEX, 2);
	}
	// the dead are forgotten slowly like the absent; bonds to creatures no
	// longer in the world stay (the map shows only the living)
	if (watching() && counter % (STEP_TICKS * 12) == 0)
		for (auto& me : all)
			for (auto& [m, b] : me.c->bonds)
				fmt::print("* BONDS {} -> {}: familiarity {:.2f} recent {:+.2f} affinity {:+.2f} fear {:.2f} {}\n", me.moniker, m,
					b.familiarity, b.recent, b.affinity, b.fear, label(b));
}

void sharedRite(oldCreature* c, const std::string& other) {
	if (!c || other.empty())
		return;
	Bond& b = c->bonds[other];
	if (b.fear > 0.3f)
		return;
	move(b, 0.06f);
	b.familiarity = std::min(1.0f, b.familiarity + 0.02f);
	b.lastContact = world.worldtickcount;
	b.events["sat out a storm my way"]++;
	sharedYoung(c, other, RITE, "storm");
}

bool dancedTogether(oldCreature* c, const std::string& other, float warmth, bool watched) {
	if (!c || other.empty() || warmth <= 0)
		return false;
	Bond& b = c->bonds[other];
	if (b.fear > 0.5f)
		return false;
	const bool cross = b.affinity < -0.1f;
	move(b, warmth * (cross ? 2.0f : 1.0f) * c->temperament.factor(SOCIABILITY, 0.3f)); // (making up counts double)
	b.fear = std::max(0.0f, b.fear - 0.3f * warmth);
	b.familiarity = std::min(1.0f, b.familiarity + 0.3f * warmth);
	// (one dance, one event, however many seconds of it)
	if (!watched && (b.lastDanced == 0 || world.worldtickcount - b.lastDanced > 300))
		b.events["danced with me"]++;
	if (!watched)
		b.lastDanced = std::max(1u, world.worldtickcount);
	b.lastContact = world.worldtickcount;
	if (!watched)
		sharedYoung(c, other, DANCE, "dance");
	if (cross && b.affinity >= -0.1f) {
		b.enemy = false;
		return true;
	}
	return false;
}

void minded(oldCreature* c, const std::string& other, float harm, const std::string& what) {
	if (!c || other.empty() || harm <= 0)
		return;
	Bond& b = c->bonds[other];
	move(b, -harm);
	b.lastContact = world.worldtickcount;
	b.events[what]++;
}

void conceived(CreatureAgent* mum, CreatureAgent* dad) {
	oldCreature* cm = mum ? dynamic_cast<oldCreature*>(mum->getCreature()) : nullptr;
	oldCreature* cd = dad ? dynamic_cast<oldCreature*>(dad->getCreature()) : nullptr;
	if (!cm || !cd)
		return;
	Bond& a = cm->bonds[monikerOf(cd)];
	Bond& b = cd->bonds[monikerOf(cm)];
	a.mate = b.mate = true;
	a.events["had a baby with me"]++;
	b.events["had a baby with me"]++;
	move(a, 0.2f);
	move(b, 0.2f);
	if (childhoodFriend(a) && childhoodFriend(b) && !closeKin(monikerOf(cm), monikerOf(cd)))
		Achievements::note("childhood_sweethearts", monikerOf(cm));
	a.lastContact = b.lastContact = world.worldtickcount;
}

float bondFactor(const Bond& b, bool family) {
	if (b.enemy || b.affinity < -0.3f || b.fear > 0.5f)
		return 0.0f;
	// (raised together: only family are less drawn to each other for it, not
	// friends from childhood, nor distant relations; owner, 2027-01-01)
	// Family grow fond of each other for being family, which is no reason to
	// mate: their liking does not count for it.
	if (family)
		return b.coReared ? 0.5f : 1.0f;
	return 1.0f + 0.5f * std::max(0.0f, b.affinity);
}

float mateFactor(CreatureAgent* a, CreatureAgent* b) {
	oldCreature* ca = a ? dynamic_cast<oldCreature*>(a->getCreature()) : nullptr;
	oldCreature* cb = b ? dynamic_cast<oldCreature*>(b->getCreature()) : nullptr;
	if (!ca || !cb)
		return 1.0f;
	const Bond* ab = bondOf(ca, monikerOf(cb));
	const Bond* ba = bondOf(cb, monikerOf(ca));
	const bool family = closeKin(monikerOf(ca), monikerOf(cb));
	float f = 1.0f;
	for (const Bond* x : {ab, ba})
		if (x)
			f *= bondFactor(*x, family);
	if (f <= 0)
		return 0.0f;
	// (a gold coat is admired, a slate one a little less: CoatEffects.h)
	for (oldCreature* c : {ca, cb})
		f *= CoatEffects::appeal(c->coat.coat, c->coat.poorly);
	return f;
}

std::string label(const Bond& b) {
	if (b.mate)
		return "mate";
	if (b.enemy)
		return "enemy";
	if (b.fear > 0.5f)
		return "feared";
	if (childhoodFriend(b))
		return "childhood friend";
	if (b.friend_)
		return "friend";
	if (b.affinity > 0.2f)
		return "fond";
	if (b.affinity < -0.2f)
		return "wary";
	if (b.familiarity > 0.1f)
		return "known";
	return "";
}

const Bond* bondOf(oldCreature* c, const std::string& other) {
	if (!c)
		return nullptr;
	auto it = c->bonds.find(other);
	return it == c->bonds.end() ? nullptr : &it->second;
}

// MONIKER familiarity recent affinity fear lastContact lastHarm flags events
// (flags: f friend, e enemy, m mate, c co-reared, - none; events as
// what=count with spaces as underscores)
std::string toLine(const std::string& other, const Bond& b) {
	std::string flags;
	if (b.friend_)
		flags += 'f';
	if (b.enemy)
		flags += 'e';
	if (b.mate)
		flags += 'm';
	if (b.coReared)
		flags += 'c';
	if (flags.empty())
		flags = "-";
	std::string line = fmt::format("{} {:.4f} {:.4f} {:.4f} {:.4f} {} {} {}", other, b.familiarity, b.recent, b.affinity, b.fear,
		b.lastContact, b.lastHarm, flags);
	if (b.warmth > 0.001f)
		line += fmt::format(" warmth:{:.3f}", b.warmth);
	if (b.childhood > 0.0001f || b.coReared)
		line += fmt::format(" childhood:{:.4f}", b.childhood);
	for (auto& [what, n] : b.events) {
		std::string w = what;
		std::replace(w.begin(), w.end(), ' ', '_');
		line += fmt::format(" {}={}", w, n);
	}
	return line;
}

bool fromLine(const std::string& fields, std::string& other, Bond& b) {
	std::istringstream l(fields);
	std::string flags;
	if (!(l >> other >> b.familiarity >> b.recent >> b.affinity >> b.fear >> b.lastContact >> b.lastHarm >> flags))
		return false;
	b.friend_ = flags.find('f') != std::string::npos;
	b.enemy = flags.find('e') != std::string::npos;
	b.mate = flags.find('m') != std::string::npos;
	b.coReared = flags.find('c') != std::string::npos;
	// (friends from childhood before 0.113.0, which did not count it yet)
	if (b.coReared && b.friend_)
		b.childhood = 1;
	std::string ev;
	while (l >> ev) {
		if (ev.rfind("childhood:", 0) == 0) {
			b.childhood = std::clamp((float)atof(ev.c_str() + 10), 0.0f, 1.0f);
			continue;
		}
		// (shared warmth lately: saved from 0.69.0, skipped by earlier
		// versions, which take only what=count)
		if (ev.rfind("warmth:", 0) == 0) {
			b.warmth = (float)atof(ev.c_str() + 7);
			continue;
		}
		size_t eq = ev.rfind('=');
		if (eq == std::string::npos)
			continue;
		std::string what = ev.substr(0, eq);
		std::replace(what.begin(), what.end(), '_', ' ');
		b.events[what] = atoi(ev.substr(eq + 1).c_str());
	}
	return true;
}

} // namespace Relationships
