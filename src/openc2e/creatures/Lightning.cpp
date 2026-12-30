/*
 *  Lightning.cpp
 *  openc2e
 *
 *  What a lightning bolt does to what it strikes (see Lightning.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "Lightning.h"
#include "TestCreatures.h"

#include "Agent.h"
#include "Camera.h"
#include "Engine.h"
#include "SpritePart.h"
#include "World.h"
#include "WorldSave.h"
#include "caosValue.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Collective.h"
#include "creatures/Breeding.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Disease.h"
#include "creatures/Exposure.h"
#include "creatures/Achievements.h"
#include "creatures/Experiments.h"
#include "creatures/Heredity.h"
#include "creatures/Relationships.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Temperament.h"
#include "creatures/oldCreature.h"
#include "creatures/Pheromones.h"
#include "creatures/Quirks.h"
#include "Map.h"
#include "Room.h"
#include "Weather.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <set>
#include <ostream>
#include <vector>

namespace Lightning {

namespace {

int s_strange = -1; // -1: not read yet

// C2 chemicals (drive d is chemical d + 1)
enum Chem { PAIN = 1, HUNGER = 3, COLD = 4, HOT = 5, TIRED = 6, SLEEPY = 7, LONELY = 8, CROWDED = 9, FEAR = 10, BORED = 11, ANGER = 12, SEX = 13, INJURY = 14, THIRST = 16, STRESS = 17, LIFE = 76, DANCING = 171 };

// The odds (copies of Home, 2026-11-26: storms keep forming over the
// desert's top, and a creature there was struck about nine times in 100
// game minutes, 200-325 strikes a run). Something strange on one strike in
// eight, at most once in ten minutes for a creature; a power far more
// rarely; Frankenstein's creature rarer still (a creature struck within
// half a minute of dying, one time in four; three in four while one of the
// other sex lives).
const float SURPRISE = 0.12f;
const unsigned int SURPRISE_AGAIN = 6000;
const float POWER = 0.03f;
const unsigned int POWER_TICKS = 36000; // about an hour
const float FRANKENSTEIN = 0.25f;
// ... three times in four while one of the other sex lives (owner,
// 2026-11-27: "the odds of an opposite sex Frankenstein creature to
// increase if there is one already in-game")
const float FRANKENSTEIN_MATE = 0.75f;
const unsigned int STRUCK_AGAIN = 60; // one strike per bolt, however many segments touch it
const float STATIC_REACH = 50.0f;
const float GREEN_REACH = 200.0f; // (a plant's middle this near its middle)
const unsigned int SHOCK_AGAIN = 300;

// effects that last a while, and how long
enum Timed { SCORCH, GLOW, CHARGE, ELECTRO, FAST, SLOW, WIRED, SIZE, AGELESS, CONTRARY, FEARLESS, SKYFEAR, BACKWARDS, PITCH, PARROT, ROD, MAGNETIC, DANCE, NUM_TIMED };
const unsigned int DURATION[NUM_TIMED] = {3000, 6000, 600, 6000, 600, 1200, 3000, 6000, 36000, 3000, 3000, 36000, 1800, 6000, 1800, 3000, 600, 100};
// (saved keys; Ageless was "frozen" until 2026-12-11, still read: the
// Cryolab's freezing is another thing)
const char* const TIMED_KEY[NUM_TIMED] = {"scorched", "glowing", "charged", "machines", "fast", "slow", "wired", "size", "ageless", "contrary", "fearless", "stormshy",
	"backwards", "pitch", "parrot", "rod", "magnetic", "dancing"};

enum Power { HEALER, GREEN, POLYGLOT, WATER, STORMSENSE, FEATHER, BEAST, SPARK, LEADER, FOODFINDER, WEATHERPROOF, LUCKY, NUM_POWERS };
const char* const POWER_NAME[NUM_POWERS] = {"Healing touch", "Green thumb", "Polyglot", "Water-breather", "Weatherwise", "Featherweight", "Beast-friend", "Spark-hands",
	"Leader", "Food-finder", "Weatherproof", "Lucky"};

// how long an effect or gift has left: world ticks counted down at the
// creature's time scale, or for its life, or forever
struct Timer {
	float left = 0;
	long span = 0; // 0: `left`; LIFETIME or FOREVER
	bool inherit = false; // passed down to its young (owner, 2026-12-11; inheritance itself comes later)
	bool on() const { return span != 0 || left > 0; }
	void set(long ticks, bool inh) {
		span = ticks < 0 ? ticks : 0;
		left = ticks > 0 ? (float)ticks : 0;
		inherit = inh;
	}
	long ticksLeft() const { return span ? span : (long)std::ceil(left); }
};

struct Struck {
	unsigned int lastStruck = 0, lastSurprise = 0;
	std::array<Timer, NUM_TIMED> timed{};
	std::array<Timer, NUM_POWERS> powers{}; // (several at once: the Cryolab)
	bool frankenstein = false;
	int lifeHold = -1; // the Life chemical held (frozen in time, or Frankenstein's creature)
	float size = 1.0f, pitch = 1.0f;
	std::map<std::string, float> contraryWas; // affinities before they flipped
	float accgWas = -1; // its gravity before it turned featherweight
	bool featherOn = false; // (the lighter gravity on its body now; not saved)
	int lastHunger = -1; // (lucky)
	unsigned int parrotAt = 0, warnedAt = 0;
	bool photoWanted = false; // (risen: a photo once it is grown and has come round)
	unsigned int posingUntil = 0; // holding its photo pose until then
	std::string match; // the other Frankenstein's creature it found (both mortal now): they die together
	Look shownLook = NONE;
	float shownSize = 1.0f;
	// Consequences (owner, 2026-12-13; see "the costs" in tick): the drives
	// as they were at the last step (-1: not yet), and the fractions carried
	// from one step's scaling to the next (not saved)
	std::array<int, 18> lastDrive = [] {
		std::array<int, 18> a;
		a.fill(-1);
		return a;
	}();
	std::array<float, 18> driveCarry{};
	float hiddenHunger = 0, hiddenSleep = 0; // machine-mad: needs not felt near machines (not saved)
	std::map<std::string, float> contraryBack; // others' feeling for it when it turned contrary
	unsigned int acheUntil = 0; // a headache after a knockout (saved)
	std::string beloved; // lovestruck: the one it fell for (saved) ...
	unsigned int belovedAt = 0; // ... and when
	float ageDebt = 0; // ageless: world ticks of ageing to catch up afterwards (saved)
	int lastLife = -1;
	bool wiredWas = false, danceWas = false; // (to know when they end)
	bool glowRules = false; // its glow's scent rules added (Pheromones; not saved: added again)
	unsigned int parrotHeard = 0; // the last parrot echo others were annoyed by
};
// words a creature picked up backwards from a backwards talker: it says
// them backwards too until then (world tick; saved)
std::map<std::string, std::map<int, unsigned int>> s_backHabit;
const unsigned int BACK_HABIT_TICKS = 36000; // about an hour
const unsigned int LOVE_WAIT = 3000, LOVE_LONELY = 36000; // unrequited after five minutes; lonely for an hour
const unsigned int ACHE_TICKS = 3000; // a headache for five minutes after a knockout
std::map<std::string, Struck> s_struck; // by moniker
std::map<std::string, int> s_germline; // moniker -> extra mutations owed to its next child
std::vector<AgentRef> s_seenBolts;
std::map<Agent*, unsigned int> s_thingStruck; // eggs and plants
std::map<std::string, unsigned int> s_shocked; // moniker -> last static shock felt
std::vector<AgentRef> s_photoWanted;
struct Couple {
	std::string names;
	unsigned int tick = 0;
};
std::vector<Couple> s_couples; // on the memorial stone (saved)
std::map<std::string, float> s_timeScale; // moniker -> its clocks' rate, if not 1 (not saved)
int s_lastRisenSex = -1; // the last to rise as Frankenstein's creature: 1 male, 2 female (saved); the next must be the other

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_LIGHTNING") != nullptr;
	return w;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = a ? dynamic_cast<CreatureAgent*>(a) : nullptr;
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// (by its genome, checked against its body: a creature made younger is a
// new body with a copy of its genome, its moniker moved to it, so then by
// its body)
std::string monikerOf(oldCreature* c) {
	if (!c || !world.history)
		return std::string();
	std::string mon = world.history->findMoniker(c->getGenome());
	Agent* body = c->getAgent();
	if (!mon.empty() && (!body || world.history->getMoniker(mon).owner.get() == body))
		return mon;
	return body ? world.history->findMoniker(AgentRef(body)) : mon;
}

Struck* find(Agent* a) {
	if (s_struck.empty())
		return nullptr;
	auto it = s_struck.find(monikerOf(creatureOf(a)));
	return it == s_struck.end() ? nullptr : &it->second;
}

bool on(const Struck* s, int t) {
	return s && s->timed[t].on();
}

bool hasPower(const Struck* s, int p) {
	return s && s->powers[p].on();
}

bool anyPower(const Struck* s) {
	if (s)
		for (auto& p : s->powers)
			if (p.on())
				return true;
	return false;
}

std::string wordAt(int w) {
	if (w < 0 || (size_t)w >= engine.wordlist.size())
		return "";
	std::string s = engine.wordlist[w];
	while (!s.empty() && s.back() == ' ')
		s.pop_back();
	return s;
}

bool overlaps(Agent* a, float x0, float y0, float x1, float y1) {
	return a->x < x1 && a->x + a->getWidth() > x0 && a->y < y1 && a->y + a->getHeight() > y0;
}

float cx(Agent* a) { return a->x + a->getWidth() / 2.0f; }
float cy(Agent* a) { return a->y + a->getHeight() / 2.0f; }

void setChem(oldCreature* c, int chem, int v) {
	int now = c->getChemical((unsigned char)chem);
	v = std::clamp(v, 0, 255);
	if (v > now)
		c->addChemical((unsigned char)chem, (unsigned char)(v - now));
	else if (v < now)
		c->subChemical((unsigned char)chem, (unsigned char)(now - v));
}

void addChem(oldCreature* c, int chem, int amount) {
	setChem(c, chem, c->getChemical((unsigned char)chem) + amount);
}

bool electric(int category) {
	return category == 2 || category == 8 || category == 27 || category == 28 || category == 29 || category == 32 || category == 33 || category == 35;
}

Look lookNow(const Struck& s) {
	if (s.frankenstein)
		return PALLID;
	if (on(&s, GLOW))
		return GLOWING;
	if (on(&s, SCORCH))
		return SCORCHED;
	return NONE;
}

// its pictures rebuilt when its look or size changes
void refreshLook(Agent* a, Struck& s) {
	Look l = lookNow(s);
	float k = on(&s, SIZE) ? s.size : 1.0f;
	if (l == s.shownLook && k == s.shownSize)
		return;
	s.shownLook = l;
	s.shownSize = k;
	if (auto* sc = dynamic_cast<SkeletalCreature*>(a))
		sc->skeletonInit();
}

void tell(const std::string& mon, const std::string& detail) {
	world.history->tell(mon, storyEntry::struck, "", detail);
}

void say(Agent* a, oldCreature* c, const std::string& meaning) {
	creatureSays(a, (int)c->getStage(), phraseFor(meaning, a, c));
}

// the effects that run while they last, or end
// how `other` (a moniker) feels about `mon` now, or nothing if unknown
bool feelingOf(const std::string& other, const std::string& mon, float& out) {
	if (!world.history || !world.history->hasMoniker(other))
		return false;
	std::shared_ptr<Agent> a = world.history->getMoniker(other).owner.lock();
	oldCreature* o = a ? creatureOf(a.get()) : nullptr;
	const Bond* b = o ? Relationships::bondOf(o, mon) : nullptr;
	if (!b)
		return false;
	out = b->affinity;
	return true;
}

// Contrary over: its feelings turned back; a friendship it soured while
// contrary stays as soured as the friend's feeling for it fell (owner,
// 2026-12-13)
void endContrary(oldCreature* c, Struck& s) {
	const std::string mon = monikerOf(c);
	for (auto& [other, was] : s.contraryWas)
		if (auto it = c->bonds.find(other); it != c->bonds.end()) {
			float back = 0, then = 0;
			const bool known = s.contraryBack.count(other) && feelingOf(other, mon, back);
			then = known ? s.contraryBack[other] : 0.0f;
			const float fell = known ? std::max(0.0f, then - back) : 0.0f;
			it->second.affinity = std::clamp(was - fell, -1.0f, 1.0f);
		}
	s.contraryWas.clear();
	s.contraryBack.clear();
}

// Frankenstein's creature: its records and nature (risen, or made so by a test)
// (keepStage: a young body raised in the Cryolab rises at its own age;
// owner, 2026-12-11; an older one grown to an adult as ever)
void markFrankenstein(std::shared_ptr<Agent> a, oldCreature* c, const std::string& mon, const std::string& from, bool keepStage = false) {
	Struck& s = s_struck[mon];
	s.frankenstein = true;
	s.lifeHold = -1; // (held once it is grown: tick)
	s.photoWanted = true;
	static const char* const hers[] = {"Safie", "Agatha", "Justine", "Elizabeth", "Caroline", "Margaret"};
	static const char* const his[] = {"Adam", "Felix", "Henry", "Ernest", "William", "Robert", "Victor"};
	std::string name = c->isFemale() ? hers[rand_size_t(0, 5)] : his[rand_size_t(0, 6)];
	monikerData& m = world.history->getMoniker(mon);
	m.name = name;
	m.borntick = world.worldtickcount;
	m.bornknown = true;
	m.registered = false;
	world.history->tell(mon, storyEntry::struck, from, from.empty() ? "rose again as Frankenstein's creature" : "rose as Frankenstein's creature from the body of");
	size_t before = world.history->notices.size();
	world.history->logLife(lifeLogEntry::cameRound, mon, (int)c->getStage());
	if (world.history->notices.size() > before)
		world.history->notices.back().cause = "rose as Frankenstein's creature";
	if (!world.history->lifelog.empty() && world.history->lifelog.back().moniker == mon)
		world.history->lifelog.back().cause = "rose as Frankenstein's creature";
	// grown, whatever age it died at (owner, 2026-11-26), unless a young
	// body raised in the Cryolab
	if ((int)c->getStage() != 4 && !(keepStage && (int)c->getStage() < 4))
		WorldSave::RequestLifeStage(a, 4);
	s_lastRisenSex = c->isFemale() ? 2 : 1;
	refreshLook(a.get(), s);
	fmt::print("* {} rose as Frankenstein's creature, {}{}\n", mon, name, from.empty() ? "" : fmt::format(" (from the body of {})", from));
}

// Risen from a body just dead (owner, 2026-11-26: "like a new birth"): the
// dead creature's death stays in the records, and the body that rises is
// a new creature with a new moniker, the dead one its parent in the family
// tree; it starts with no words and no bonds (Shelley's creature learned
// its language anew, by listening), grown to an adult, and is named and
// photographed afresh.
void riseAsFrankenstein(std::shared_ptr<Agent> a, c2Creature* c, const std::string& was, bool keepStage = false) {
	c->riseAgain();
	if (!c->isAlive())
		return;
	monikerData& old = world.history->getMoniker(was);
	old.genome.reset();
	old.owner = AgentRef();
	world.newMoniker(c->getGenome(), "risen", AgentRef(a));
	std::string mon = world.history->findMoniker(c->getGenome());
	if (mon.empty() || mon == was)
		return;
	if (TestCreatures::is(was)) // (still only for now)
		TestCreatures::add(mon);
	monikerData& m = world.history->getMoniker(mon);
	m.moveToCreature(AgentRef(a));
	m.wasBorn();
	(c->isFemale() ? m.mother : m.father) = was; // (the same body: the same sex)
	historyManager::lineageGeneration++;
	// a mind and a tongue to learn afresh
	std::fill(c->vocab.begin(), c->vocab.end(), 0);
	c->ownNames.clear();
	c->itemNames.clear();
	c->lang = LanguageMemory{};
	c->bonds.clear();
	c->handBond = Bond{};
	markFrankenstein(a, c, mon, was, keepStage);
	// what it had forever comes with it (owner, 2026-12-11); a lifetime's
	// ended with that life
	if (auto it = s_struck.find(was); it != s_struck.end()) {
		Struck& from = it->second;
		Struck& to = s_struck[mon];
		for (int t = 0; t < NUM_TIMED; t++)
			if (from.timed[t].span == FOREVER) {
				to.timed[t] = from.timed[t];
				if (t == SIZE)
					to.size = from.size;
				else if (t == PITCH)
					to.pitch = from.pitch;
			}
		for (int p = 0; p < NUM_POWERS; p++)
			if (from.powers[p].span == FOREVER)
				to.powers[p] = from.powers[p];
		refreshLook(a.get(), to);
	}
	Experiments::risen(mon, was);
}

// the strange effects that happen once, in the order nature picks among
// them (then the timed ones); and the keys the Cryolab and the developer
// aids know them and the gifts by
enum Instant { KNOCKOUT, FORGET, KNOW, TEMPERAMENT, TIMESLIP, MUTAGEN, RAVENOUS, THROWN, HEAL, FEVER, OVERDUE, LOVESTRUCK, INSIGHT, NUM_INSTANT };
const char* const INSTANT_KEY[NUM_INSTANT] = {"knockout", "forget", "know", "temperament", "timeslip", "mutagen", "ravenous", "thrown", "heal", "fever", "overdue", "lovestruck", "insight"};
const char* const POWER_KEY[NUM_POWERS] = {"healer", "greenthumb", "polyglot", "waterbreather", "weatherwise", "featherweight", "beastfriend", "sparkhands", "leader", "foodfinder",
	"weatherproof", "lucky"};

// what an effect did (for its life story), or why it could not
struct Done {
	std::string detail;
	std::string other; // lovestruck: the one it fell for
	bool told = false; // its story line written already (knocked out)
};

void tellDone(const std::string& mon, const Done& d) {
	if (d.told || d.detail.empty())
		return;
	if (!d.other.empty())
		world.history->tell(mon, storyEntry::struck, d.other, d.detail);
	else
		tell(mon, d.detail);
}

// one of the effects that happen once; false (and why in d.detail) if it
// cannot happen now
bool doInstant(std::shared_ptr<Agent> agent, oldCreature* c, const std::string& mon, int what, Done& d) {
	std::vector<int> known, unknown, half;
	for (size_t w = 0; w < engine.wordlist.size(); w++) {
		if (wordAt((int)w).empty())
			continue;
		int v = w < c->vocab.size() ? c->vocab[w] : 0;
		(v >= WORD_KNOWN ? known : unknown).push_back((int)w);
		if (v >= 40 && v < WORD_KNOWN)
			half.push_back((int)w);
	}
	switch (what) {
		case KNOCKOUT:
			c->setUnconscious(true);
			// (its life story's line for that says lightning, not energy)
			if (auto& story = world.history->getMoniker(mon).story; !story.empty() && story.back().kind == storyEntry::unconscious)
				story.back().detail = "lightning";
			// (and the world's history, and its notice; player-visible: British)
			for (auto* list : {&world.history->lifelog, &world.history->notices})
				if (!list->empty() && list->back().kind == lifeLogEntry::unconscious && list->back().moniker == mon)
					list->back().cause = "knocked out by lightning";
			d.detail = "was knocked out";
			d.told = true;
			// and a headache once they come round (owner, 2026-12-13)
			s_struck[mon].acheUntil = world.tickcount + ACHE_TICKS + 600;
			return true;
		case FORGET: {
			if (known.empty()) {
				d.detail = "knows no words yet";
				return false;
			}
			std::sort(known.begin(), known.end(), [&](int a, int b) { return c->vocab[a] < c->vocab[b]; });
			int n = (int)rand_size_t(1, 3);
			std::string lost;
			for (int i = 0; i < n && i < (int)known.size(); i++) {
				c->vocab[known[i]] = (unsigned char)(WORD_KNOWN - 40);
				lost += (lost.empty() ? "\"" : ", \"") + wordAt(known[i]) + "\"";
			}
			d.detail = "forgot " + lost;
			return true;
		}
		case KNOW: {
			if (unknown.empty()) {
				d.detail = "knows every word already";
				return false;
			}
			int w = unknown[rand_size_t(0, unknown.size() - 1)];
			if (c->vocab.size() <= (size_t)w)
				c->vocab.resize(engine.wordlist.size(), 0);
			c->vocab[w] = (unsigned char)std::min(255, WORD_KNOWN + 30);
			d.detail = "suddenly knew the word \"" + wordAt(w) + "\"";
			return true;
		}
		case TEMPERAMENT: {
			int t = (int)rand_size_t(0, NUM_TRAITS - 1);
			float k = rand_float(0.6f, 1.0f) * (rand_float(0, 1) < 0.5f ? -1.0f : 1.0f);
			c->temperamentDrift.shift[EXPERIENCE_HURT][t] += k;
			c->refreshTemperament();
			d.detail = fmt::format("came out of it {}", k > 0 ? Temperaments::highWord(t) : Temperaments::lowWord(t));
			return true;
		}
		case TIMESLIP: {
			int stage = (int)c->getStage();
			int to = stage >= 6 ? 5 : stage == 0 ? 1 : (rand_float(0, 1) < 0.8f ? stage + 1 : stage - 1);
			WorldSave::RequestLifeStage(agent, to);
			d.detail = to > stage ? "was jolted older" : "was jolted younger";
			// jolted younger, they lose a few of their words (owner, 2026-12-13)
			if (to < stage && !known.empty()) {
				Done lost;
				if (doInstant(agent, c, mon, FORGET, lost))
					d.detail += ", and " + lost.detail;
			}
			return true;
		}
		case MUTAGEN: {
			int n = (int)rand_size_t(2, 4);
			s_germline[mon] += n;
			if (agent->babymoniker != 0)
				Exposure::addUnbornMutations(genomeNameFromInt(agent->babymoniker), n);
			d.detail = "will pass strange changes on to their children";
			return true;
		}
		case RAVENOUS:
			addChem(c, HUNGER, 150);
			d.detail = "was suddenly ravenous";
			return true;
		case THROWN:
			agent->vely = -18.0f;
			agent->velx = rand_float(0, 1) < 0.5f ? -6.0f : 6.0f;
			addChem(c, PAIN, 30);
			d.detail = "was thrown into the air";
			return true;
		case HEAL:
			if (!Disease::isIll(mon)) {
				d.detail = "is not ill";
				return false;
			}
			Disease::cure(mon);
			d.detail = "was shocked well again";
			return true;
		case FEVER:
			if (!Disease::catchSome(agent.get())) {
				d.detail = "could not catch anything";
				return false;
			}
			d.detail = "came down with a fever";
			return true;
		case OVERDUE:
			if (agent->babymoniker == 0 || c->getPregnant() == 0) {
				d.detail = "is not carrying an egg";
				return false;
			}
			c->setPregnant(1);
			d.detail = "was ready to lay their egg at once";
			return true;
		case LOVESTRUCK: {
			addChem(c, SEX, 200);
			// smitten with the nearest grown one of its kind and the other sex
			oldCreature* bestc = nullptr;
			float bestd = 400.0f;
			for (auto& b : world.agents) {
				oldCreature* o = b && b.get() != agent.get() && !b->isDying() && b->family == 4 && b->genus == agent->genus ? creatureOf(b.get()) : nullptr;
				if (!o || !o->isAlive() || o->isFemale() == c->isFemale() || (int)o->getStage() < 2)
					continue;
				float dist = std::hypot(cx(b.get()) - cx(agent.get()), cy(b.get()) - cy(agent.get()));
				if (dist < bestd)
					bestd = dist, bestc = o;
			}
			if (bestc) {
				std::string other = monikerOf(bestc);
				Bond& bond = c->bonds[other];
				bond.affinity = std::min(1.0f, bond.affinity + 0.6f);
				bond.lastContact = world.worldtickcount;
				// if their love is not returned, they grow lonely (owner, 2026-12-13)
				s_struck[mon].beloved = other;
				s_struck[mon].belovedAt = world.tickcount;
				d.detail = "fell for";
				d.other = other;
				return true;
			}
			d.detail = "was lovestruck";
			return true;
		}
		case INSIGHT: {
			if (half.empty()) {
				d.detail = "has no half-learned words";
				return false;
			}
			for (int w : half)
				c->vocab[w] = (unsigned char)(WORD_KNOWN + 10);
			addChem(c, SLEEPY, 120); // (all that learning at once tires the mind: owner, 2026-12-13)
			d.detail = fmt::format("suddenly understood {} words they had half learned", half.size());
			return true;
		}
	}
	return false;
}

// one that lasts a while, for `ticks` (NATURE: its own time); for size and
// pitch, variant 1 bigger or higher, -1 smaller or lower, 0 at random
bool doTimed(oldCreature* c, Struck& s, int t, long ticks, bool inherit, int variant, Done& d) {
	if (t < 0 || t >= NUM_TIMED)
		return false;
	if (t == AGELESS && s.frankenstein) {
		d.detail = "does not age already";
		return false;
	}
	if (variant == 0)
		variant = rand_float(0, 1) < 0.5f ? -1 : 1;
	s.timed[t].set(ticks == NATURE ? (long)DURATION[t] : ticks, inherit);
	switch (t) {
		case SCORCH: d.detail = "was frizzled and scorched"; break;
		case GLOW: d.detail = "glowed in the dark"; break;
		case CHARGE: d.detail = "was left charged with static"; break;
		case ELECTRO: d.detail = "took a liking to machines"; break;
		case FAST: d.detail = "ran like the wind"; break;
		case SLOW: d.detail = "was left dazed and slow"; break;
		case WIRED: d.detail = "was wide awake"; break;
		case SIZE:
			s.size = variant > 0 ? 1.3f : 0.75f;
			d.detail = s.size > 1.0f ? "grew" : "shrank";
			break;
		case AGELESS:
			s.lifeHold = c->getChemical(LIFE);
			d.detail = "stopped growing older";
			break;
		case CONTRARY:
			endContrary(c, s);
			for (auto& [other, b] : c->bonds) {
				s.contraryWas[other] = b.affinity;
				b.affinity = -b.affinity;
				if (float back = 0; feelingOf(other, monikerOf(c), back))
					s.contraryBack[other] = back;
			}
			d.detail = "turned contrary";
			break;
		case FEARLESS: d.detail = "lost all fear"; break;
		case SKYFEAR: d.detail = "came to dread storms"; break;
		case BACKWARDS: d.detail = "began to talk backwards"; break;
		case PITCH:
			s.pitch = variant > 0 ? 1.35f : 0.75f;
			d.detail = s.pitch > 1.0f ? "squeaked" : "croaked";
			break;
		case PARROT: d.detail = "repeated everything they heard"; break;
		case ROD: d.detail = "drew the storms to them"; break;
		case MAGNETIC: d.detail = "drew things to them"; break;
		case DANCE:
			addChem(c, DANCING, 150);
			d.detail = "danced";
			break;
	}
	return true;
}

std::string timedKey(const Struck& s, int t) {
	if (t == SIZE)
		return s.size > 1.0f ? "giant" : "tiny";
	if (t == PITCH)
		return s.pitch > 1.0f ? "squeaky" : "croaky";
	return TIMED_KEY[t];
}

// something strange, besides the jolt (nature's pick); its key, or "" if
// nothing came of it
std::string surprise(std::shared_ptr<Agent> agent, oldCreature* c, const std::string& mon, Struck& s, Done* out = nullptr) {
	const int COUNT = (int)NUM_INSTANT + (int)NUM_TIMED;
	for (int tries = 0; tries < 20; tries++) {
		int what = (int)rand_size_t(0, COUNT - 1);
		Done d;
		bool ok = what < NUM_INSTANT ? doInstant(agent, c, mon, what, d) : doTimed(c, s, what - NUM_INSTANT, NATURE, false, 0, d);
		if (!ok)
			continue;
		tellDone(mon, d);
		refreshLook(agent.get(), s);
		if (watching())
			fmt::print("* LIGHTNING {}: {}{}\n", mon, d.detail, d.other.empty() ? "" : " " + d.other);
		if (out)
			*out = d;
		return what < NUM_INSTANT ? INSTANT_KEY[what] : timedKey(s, what - NUM_INSTANT);
	}
	return "";
}

// nature's gift: one at a time
int givePower(const std::string& mon, Struck& s) {
	if (anyPower(&s))
		return -1;
	int p = (int)rand_size_t(0, NUM_POWERS - 1);
	s.powers[p].set(POWER_TICKS, false);
	tell(mon, "came away with a gift");
	Achievements::noteItem("collector_of_gifts", POWER_NAME[p], mon);
	if (watching())
		fmt::print("* LIGHTNING {}: power {}\n", mon, POWER_NAME[p]);
	return p;
}

void strikeCreature(std::shared_ptr<Agent> agent, oldCreature* c) {
	std::string mon = monikerOf(c);
	if (mon.empty())
		return;
	Struck& s = s_struck[mon];
	unsigned int now = world.tickcount;
	if (s.lastStruck && now - s.lastStruck < STRUCK_AGAIN)
		return;
	s.lastStruck = now;
	if (watching())
		fmt::print("* LIGHTNING struck {} ({}) at {:.0f},{:.0f}\n", mon, c->isAlive() ? "alive" : "dead", agent->x, agent->y);
	if (!c->isAlive()) {
		// just died, and not of old age: it may rise again, changed
		// (and the other sex from the last that rose: owner, 2026-11-26)
		auto* c2 = dynamic_cast<c2Creature*>(c);
		int sex = c->isFemale() ? 2 : 1;
		// (one of the other sex alive: likelier)
		bool otherLives = false;
		for (auto& a : world.agents) {
			auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (!oc || !oc->isAlive() || oc->isFemale() == c->isFemale())
				continue;
			auto it = s_struck.find(world.history->findMoniker(oc->getGenome()));
			if (it != s_struck.end() && it->second.frankenstein)
				otherLives = true;
		}
		const float odds = otherLives ? FRANKENSTEIN_MATE : FRANKENSTEIN;
		if (watching())
			fmt::print("* LIGHTNING struck the dead {}: rises with odds {:.2f} ({})\n", mon, odds, otherLives ? "Frankenstein's creature of the other sex lives" : "none of the other sex lives");
		if (strange() && c2 && (c2->kickstartState() == c2Creature::stillDead || c2->kickstartState() == c2Creature::primed) && sex != s_lastRisenSex &&
			rand_float(0, 1) < odds)
			riseAsFrankenstein(agent, c2, mon);
		return;
	}
	Collective::struck(agent.get()); // (its link, if it is one of them)
	// Frankenstein's creature struck again: the end of it
	if (s.frankenstein) {
		tell(mon, "");
		s.frankenstein = false;
		s.lifeHold = -1;
		c->dieOf("lightning");
		fmt::print("* {} (Frankenstein's creature) was struck again, and died\n", mon);
		return;
	}
	if (!strange()) {
		tell(mon, "");
		return;
	}
	if (rand_float(0, 1) < POWER && !anyPower(&s)) {
		givePower(mon, s);
		return;
	}
	if ((s.lastSurprise && now - s.lastSurprise < SURPRISE_AGAIN) || rand_float(0, 1) >= SURPRISE) {
		tell(mon, "");
		return;
	}
	s.lastSurprise = now;
	surprise(agent, c, mon, s);
}

void strikeThing(Agent* a) {
	unsigned int now = world.tickcount;
	auto it = s_thingStruck.find(a);
	if (it != s_thingStruck.end() && now - it->second < STRUCK_AGAIN)
		return;
	s_thingStruck[a] = now;
	if (a->genus == 5) { // an egg: its unborn changed
		std::string baby = genomeNameFromInt(a->var[0].getInt());
		if (watching())
			fmt::print("* LIGHTNING struck an egg ({}) at {:.0f},{:.0f}\n", baby, a->x, a->y);
		if (strange() && !baby.empty()) {
			Exposure::addUnbornMutations(baby, (int)rand_size_t(2, 4));
			Achievements::noteStruckEgg(baby); // (Born Different, when it hatches)
		}
		return;
	}
	// a plant: it grows on, and fruits (its own timer, run on); at most once
	// in five minutes (one by the desert's top was struck again and again)
	static std::map<Agent*, unsigned int> fruited;
	if (auto f = fruited.find(a); f != fruited.end() && now - f->second < 3000)
		return;
	fruited[a] = now;
	if (watching())
		fmt::print("* LIGHTNING struck a plant ({} {} {}) at {:.0f},{:.0f}\n", (int)a->family, (int)a->genus, a->species, a->x, a->y);
	if (strange()) {
		for (int i = 0; i < 6; i++)
			a->queueScript(9);
		Achievements::note("struck_lucky");
	}
}

void strikeRect(Agent* bolt, float x0, float y0, float x1, float y1) {
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a.get() == bolt || !overlaps(a.get(), x0, y0, x1, y1) || Experiments::frozen(a.get())) // (sealed in the cryo cabinet)
			continue;
		if (a->family == 4) {
			if (oldCreature* c = creatureOf(a.get()))
				strikeCreature(a, c);
		} else if (a->family == 2 && a->genus == 5 && a->var[0].hasInt() && a->var[0].getInt() != 0) {
			auto* sp = dynamic_cast<SpritePart*>(a->part(0));
			if (!sp || sp->getPose() != 7) // (7: an empty shell)
				strikeThing(a.get());
		} else if (a->family == 2 && (a->category == 4 || a->category == 24)) {
			strikeThing(a.get());
		}
	}
}

void strikeAround(Agent* bolt) {
	Quirks::struck(bolt->x + bolt->getWidth() / 2.0f, bolt->y + (float)bolt->getHeight());
	const float pad = 4.0f;
	strikeRect(bolt, bolt->x - pad, bolt->y - pad, bolt->x + bolt->getWidth() + pad, bolt->y + bolt->getHeight() + pad);
}

} // namespace

// a short jig: arms up and a kick each way, turning about
void danceStep(Agent* a, unsigned int step) {
	auto* sc = dynamic_cast<SkeletalCreature*>(a);
	if (!sc)
		return;
	static const char* frames[4] = {"211111211" "3300XX", "211211111" "0033XX", "311111211" "3300XX", "311211111" "0033XX"};
	sc->setPose(frames[step % 4]);
}

DriveCosts::DriveCosts() {
	up.fill(1.0f);
	down.fill(1.0f);
}

void DriveCosts::add(const std::string& key) {
	if (key == "giant")
		up[HUNGER] *= 1.4f;
	else if (key == "tiny")
		up[HUNGER] *= 0.6f, up[COLD] *= 1.5f;
	else if (key == "fast")
		up[HUNGER] *= 1.5f;
	else if (key == "glowing")
		up[HUNGER] *= 1.15f;
	else if (key == "polyglot")
		up[SLEEPY] *= 1.3f, up[TIRED] *= 1.3f;
	else if (key == "waterbreather") // (out of the water)
		up[THIRST] *= 1.5f;
	else if (key == "lucky")
		down[HUNGER] *= 1.5f; // (what it eats goes further)
}

void strikeArea(float x0, float y0, float x1, float y1) {
	strikeRect(nullptr, x0, y0, x1, y1);
}

bool strange() {
	if (s_strange < 0) {
		if (const char* e = devenv("OPENC2E_STRANGE_LIGHTNING"))
			s_strange = atoi(e) ? 1 : 0;
		else
			s_strange = readPlayerSetting("strange-lightning") == "0" ? 0 : 1;
	}
	return s_strange == 1;
}

void setStrange(bool on) {
	s_strange = on ? 1 : 0;
	writePlayerSetting("strange-lightning", on ? "1" : "0");
}

// ---- the costs (owner, 2026-12-13) ------------------------------------------
// What lightning's changes cost a creature, each step (ten ticks) while it
// has them. Drives rise and fall at their own pace in the body: a change
// scales a drive's rise (giant, quick-footed and glowing: hungrier; tiny:
// eats less but feels the cold more; polyglot: sleepier; water-breather:
// thirstier out of the water) or its fall (lucky: meals go further; a
// storm-shy one in a storm, or a glowing one asleep at night: meals and
// sleep do less). Machine-mad, near machines, does not feel hunger or
// sleepiness rise; it all comes back once they are away.
void costs(Agent* a, oldCreature* c, Struck& s, bool stormNear, bool nearMachine) {
	const unsigned int now = world.tickcount;
	const bool night = world.timeofday >= 4;
	DriveCosts sum;
	auto& up = sum.up;
	auto& down = sum.down;
	if (on(&s, SIZE))
		sum.add(s.size > 1.0f ? "giant" : "tiny");
	if (on(&s, FAST))
		sum.add("fast");
	if (on(&s, GLOW))
		sum.add("glowing");
	if (hasPower(&s, POLYGLOT))
		sum.add("polyglot");
	if (hasPower(&s, WATER)) {
		std::shared_ptr<Room> r = world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
		if (!r || r->type != 2)
			sum.add("waterbreather");
	}
	if (hasPower(&s, LUCKY))
		sum.add("lucky");
	if (on(&s, SKYFEAR) && stormNear)
		down[HUNGER] *= 0.5f, down[TIRED] *= 0.5f, down[SLEEPY] *= 0.5f;
	if (on(&s, GLOW) && night && c->isAsleep())
		down[TIRED] *= 0.6f, down[SLEEPY] *= 0.6f;
	const bool hiding = on(&s, ELECTRO) && nearMachine;
	for (int ch : {HUNGER, COLD, TIRED, SLEEPY, THIRST}) {
		const int v = c->getChemical((unsigned char)ch), last = s.lastDrive[ch];
		if (last >= 0 && v != last) {
			const int dv = v - last;
			float want = (float)v;
			if (dv > 0 && hiding && (ch == HUNGER || ch == SLEEPY)) {
				(ch == HUNGER ? s.hiddenHunger : s.hiddenSleep) += (float)dv;
				want = (float)last;
			} else if (dv > 0 && up[ch] != 1.0f)
				want = last + dv * up[ch] + s.driveCarry[ch];
			else if (dv < 0 && down[ch] != 1.0f)
				want = last + dv * down[ch] + s.driveCarry[ch];
			const int got = std::clamp((int)std::lround(want), 0, 255);
			s.driveCarry[ch] = std::clamp(want - got, -1.0f, 1.0f);
			if (got != v)
				setChem(c, ch, got);
		}
		s.lastDrive[ch] = c->getChemical((unsigned char)ch);
	}
	// what machine-mad did not feel comes back once they are away
	if (!hiding && (s.hiddenHunger > 0 || s.hiddenSleep > 0)) {
		const float h = std::min(s.hiddenHunger, 6.0f), z = std::min(s.hiddenSleep, 6.0f);
		addChem(c, HUNGER, (int)std::lround(h));
		addChem(c, SLEEPY, (int)std::lround(z));
		s.hiddenHunger -= h, s.hiddenSleep -= z;
		s.lastDrive[HUNGER] = c->getChemical(HUNGER), s.lastDrive[SLEEPY] = c->getChemical(SLEEPY);
	}
	// scorched: their skin smarts
	if (on(&s, SCORCH) && c->getChemical(PAIN) < 30)
		addChem(c, PAIN, 3);
	// a headache after being knocked out, once they come round
	if (s.acheUntil && now < s.acheUntil && !c->isUnconscious() && c->getChemical(PAIN) < 50)
		addChem(c, PAIN, 4);
	else if (s.acheUntil && now >= s.acheUntil)
		s.acheUntil = 0;
	// wide awake over: they sleep long and deep
	if (s.wiredWas && !on(&s, WIRED)) {
		addChem(c, SLEEPY, 200);
		addChem(c, TIRED, 150);
	}
	s.wiredWas = on(&s, WIRED);
	// a dance over: tired and hungry
	if (s.danceWas && !on(&s, DANCE)) {
		addChem(c, TIRED, 60);
		addChem(c, HUNGER, 40);
	}
	s.danceWas = on(&s, DANCE);
	// ageless: the ageing put off is caught up afterwards, at twice its pace,
	// for as long as it was put off; an old one may age to death
	if (on(&s, AGELESS))
		s.ageDebt += 10.0f, s.lastLife = -1;
	else if (s.ageDebt > 0 && !s.frankenstein) {
		const int life = c->getChemical(LIFE);
		if (s.lastLife >= 0 && life < s.lastLife)
			setChem(c, LIFE, life - (s.lastLife - life));
		s.lastLife = c->getChemical(LIFE);
		// a grown one's Life has run down already (most genomes have no
		// switch from adult to old on it): the debt is a chance instead, about
		// one life stage for an hour put off, and senile, that stage is death
		if (life <= 5 && c->getStage() >= adult && rand_float(0, 1) < 10.0f / 36000.0f) {
			c->ageCreature();
			if (!c->isAlive())
				return;
		}
		s.ageDebt = std::max(0.0f, s.ageDebt - 10.0f);
	}
	// weatherproof: they feel neither cold nor heat (the mind is not told:
	// CreatureAI), but bitter cold and fierce heat still harm the body
	if (hasPower(&s, WEATHERPROOF) && std::max(c->getChemical(COLD), c->getChemical(HOT)) > 150)
		addChem(c, INJURY, 2);
	// lovestruck and not loved back: lonely for a while
	if (!s.beloved.empty() && now - s.belovedAt > LOVE_WAIT) {
		float back = 0;
		const bool known = feelingOf(s.beloved, monikerOf(c), back);
		if (!known || back >= 0.3f || now - s.belovedAt > LOVE_WAIT + LOVE_LONELY)
			s.beloved.clear(); // (loved back, gone, or over it)
		else if (now % 100 == 0)
			addChem(c, LONELY, 6);
	}
	// glowing: at night grendels see the light and come to it (its own
	// scent rules while it glows)
	const bool glowWanted = on(&s, GLOW);
	if (glowWanted != s.glowRules) {
		const std::string mon = monikerOf(c);
		if (glowWanted)
			Pheromones::addRuleSet(mon, "lightning:glowing",
				"scent glow-{self} spread 0.1 fade 0.1\n"
				"self emit glow-{self} 2 when night\n"
				"grendel smell glow-{self} follow 1.5 when night and awake\n");
		else
			Pheromones::removeRuleSet(mon, "lightning:glowing");
		s.glowRules = glowWanted;
	}
	// glowing at night: the light keeps those asleep near them from resting well
	if (on(&s, GLOW) && night && now % 50 == 0)
		for (auto& b : world.agents) {
			oldCreature* o = b && b.get() != a && !b->isDying() && b->family == 4 ? creatureOf(b.get()) : nullptr;
			if (!o || !o->isAlive() || !o->isAsleep())
				continue;
			if (std::fabs(cx(b.get()) - cx(a)) < 150 && std::fabs(cy(b.get()) - cy(a)) < 100) {
				addChem(o, SLEEPY, 3);
				addChem(o, TIRED, 3);
			}
		}
	// featherweight: blown about by the wind (its room's air, and a wind
	// storm out under the sky)
	if (hasPower(&s, FEATHER) && now % 20 == 0) {
		std::shared_ptr<Room> r = world.map->roomAt(cx(a), cy(a));
		float push = r ? r->windx * 0.05f : 0.0f;
		if (Weather::on() && Weather::spell() == Weather::WINDSTORM && Weather::openSky(cx(a), a->y + 6.0f))
			push += 2.5f * Weather::mixNow();
		if (std::fabs(push) > 0.3f)
			a->velx = std::clamp(a->velx + push, -8.0f, 8.0f);
	}
}

void reset() {
	s_struck.clear();
	s_germline.clear();
	s_seenBolts.clear();
	s_thingStruck.clear();
	s_shocked.clear();
	s_photoWanted.clear();
	s_lastRisenSex = -1;
	s_couples.clear();
	s_timeScale.clear();
}

void tick() {
	if (engine.version != 2 || !world.map || !world.history)
		return;
	// developer aid: OPENC2E_TEST_LIGHTNING=WHAT at tick 30, for the selected
	// creature (or the first norn): "scorch", "glow" or "plain" (looks, the
	// view following it), "surprise" (a strange effect), "power", or
	// "frankenstein"; or any key or name in the catalogue, "KEY:DURATION"
	// for a time (durationNamed: "giant:forever", "polyglot:day"), "undo:KEY",
	// or "bolt" (one strike at nature's odds). "every" (below) tries each in
	// the catalogue in turn. OPENC2E_TEST_LIGHTNING_LOOK is the old name.
	// (The director's "lightning" cue does the same at any time: Engine.cpp.)
	const char* test = devenv("OPENC2E_TEST_LIGHTNING");
	if (!test)
		test = devenv("OPENC2E_TEST_LIGHTNING_LOOK");
	if (test && world.tickcount == 30 && std::string(test) != "every") {
		std::shared_ptr<Agent> pick = world.selectedcreature.lock();
		if (!pick)
			for (auto& a : world.agents)
				if (a && a->family == 4 && a->genus == 1 && creatureOf(a.get()) && creatureOf(a.get())->isAlive()) {
					pick = a;
					break;
				}
		if (oldCreature* c = pick ? creatureOf(pick.get()) : nullptr) {
			std::string mon = monikerOf(c), t = test;
			Struck& s = s_struck[mon];
			if (t == "glow")
				s.timed[GLOW].set(100000, false);
			else if (t == "scorch")
				s.timed[SCORCH].set(100000, false);
			else if (t == "surprise")
				surprise(pick, c, mon, s);
			else if (t == "power")
				givePower(mon, s);
			else if (t == "frankenstein") {
				// (made one in its own body: a test of the rest; or, dead, risen)
				if (auto* c2 = dynamic_cast<c2Creature*>(c); c2 && !c->isAlive())
					riseAsFrankenstein(pick, c2, mon);
				else
					markFrankenstein(pick, c, mon, "");
			} else if (t == "bolt") {
				std::string what, key = bolt(pick, &what);
				fmt::print("* TEST LIGHTNING bolt on {}: {} ({})\n", mon, key.empty() ? "the jolt only" : key, what);
			} else if (t.rfind("undo:", 0) == 0) {
				std::string what;
				bool ok = undo(pick.get(), t.substr(5), &what);
				fmt::print("* TEST LIGHTNING undo {} on {}: {} ({})\n", t.substr(5), mon, ok ? "done" : "refused", what);
			} else if (t != "plain" && t != "every" && t != "mateodds" && t != "rise" && t != "posephoto" && t != "couple") {
				std::string key = t.substr(0, t.find(':')), what;
				long ticks = NATURE;
				if (t.find(':') != std::string::npos && !durationNamed(t.substr(t.find(':') + 1), ticks))
					fmt::print("* TEST LIGHTNING: no such duration in {}\n", t);
				bool ok = apply(pick, key, ticks, false, &what);
				fmt::print("* TEST LIGHTNING apply {} ({}) on {}: {} ({})\n", key, durationName(ticks), mon, ok ? "applied" : "refused", what);
			}
			refreshLook(pick.get(), s);
			world.selectCreature(pick);
			engine.camera->trackAgent(pick, 0, 0, flexible, none);
			fmt::print("* TEST LIGHTNING {} on {} at {:.0f},{:.0f}\n", t, mon, pick->x, pick->y);
		}
	}
	// (OPENC2E_TEST_LIGHTNING=every: from tick 40, every 10 ticks, the next
	// in the catalogue given to that creature (found again by moniker each
	// time: a time slip gives it a new body), for OPENC2E_TEST_LIGHTNING_FOR
	// (a duration word; nature's if unset); Frankenstein's creature to
	// another grown norn, killed for it, ten ticks later. Then each in force
	// is listed and undone, and the list printed again.)
	static std::string everyMon;
	static AgentRef everyBody;
	if (test && std::string(test) == "every" && world.tickcount >= 30 && world.tickcount % 10 == 0) {
		const auto& cat = catalogue();
		size_t step = (world.tickcount - 40) / 10;
		if (world.tickcount == 30) {
			// (a child to a youth: a time slip makes it older, and an old one
			// older may not live)
			std::shared_ptr<Agent> pick;
			for (auto& a : world.agents)
				if (oldCreature* c = !pick && a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() >= 1 && (int)c->getStage() <= 3)
					pick = a;
			everyMon = pick ? monikerOf(creatureOf(pick.get())) : "";
			if (pick)
				world.selectCreature(pick);
			fmt::print("* TEST LIGHTNING every: {} entries, on {} (stage {})\n", cat.size(), everyMon, pick ? (int)creatureOf(pick.get())->getStage() : -1);
		} else if (!everyMon.empty() && world.history->hasMoniker(everyMon)) {
			std::shared_ptr<Agent> who = world.history->getMoniker(everyMon).owner.lock();
			long ticks = NATURE;
			if (const char* f = devenv("OPENC2E_TEST_LIGHTNING_FOR"))
				durationNamed(f, ticks);
			if (step < cat.size() && cat[step].kind != Kind::RAISE) {
				std::string what;
				bool ok = apply(who, cat[step].key, ticks, false, &what);
				fmt::print("* TEST LIGHTNING every {} \"{}\" ({}): {} ({})\n", cat[step].key, cat[step].name, durationName(ticks), ok ? "applied" : "refused", what);
			} else if (step < cat.size()) { // (a body for Frankenstein's creature)
				for (auto& a : world.agents)
					if (oldCreature* c = a && a.get() != who.get() && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() >= 3) {
						everyBody = AgentRef(a);
						c->dieOf("a test");
						break;
					}
			} else if (step == cat.size()) {
				std::string what;
				bool ok = raise(everyBody.lock(), &what);
				fmt::print("* TEST LIGHTNING every frankenstein \"Frankenstein's creature\": {} ({})\n", ok ? "applied" : "refused", what);
			} else if (step == cat.size() + 1) {
				auto list = inForce(who.get());
				fmt::print("* TEST LIGHTNING every: {} in force on {}\n", list.size(), everyMon);
				for (auto& f : list) {
					std::string what;
					bool ok = undo(who.get(), f.key, &what);
					fmt::print("* TEST LIGHTNING every in force {} ({}, {} ticks{}): undo {} ({})\n", f.key, f.name, f.ticksLeft, f.inherit ? ", passed down" : "", ok ? "done" : "refused", what);
				}
				fmt::print("* TEST LIGHTNING every: {} in force after undoing\n", inForce(who.get()).size());
			}
		}
	}
	// (OPENC2E_TEST_LIGHTNING=mateodds: the first grown norn is made
	// Frankenstein's creature at tick 30; at 40 a grown norn of the other sex
	// dies and is struck at 45, with the odds for one of the other sex alive)
	static AgentRef oddsDead;
	if (test && std::string(test) == "mateodds") {
		static bool firstFemale = false;
		if (world.tickcount == 30)
			for (auto& a : world.agents)
				if (oldCreature* c = a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() >= 3) {
					markFrankenstein(a, c, monikerOf(c), "");
					firstFemale = c->isFemale();
					fmt::print("* TEST LIGHTNING mateodds: {} made Frankenstein's creature ({})\n", monikerOf(c), firstFemale ? "female" : "male");
					break;
				}
		if (world.tickcount == 40)
			for (auto& a : world.agents)
				if (oldCreature* c = a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() >= 3 && c->isFemale() != firstFemale) {
					oddsDead = AgentRef(a);
					c->dieOf("a test");
					break;
				}
		if (world.tickcount == 45 && oddsDead)
			if (oldCreature* c = creatureOf(oddsDead.get()))
				strikeCreature(oddsDead.lock(), c);
	}
	// (OPENC2E_TEST_LIGHTNING=rise: the first adult norn dies at tick 30 and
	// rises as Frankenstein's creature at tick 40)
	static AgentRef testRise;
	if (test && std::string(test) == "rise") {
		if (world.tickcount == 30)
			for (auto& a : world.agents)
				if (oldCreature* c = a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() >= 3) {
					testRise = AgentRef(a);
					fmt::print("* TEST LIGHTNING rise: {} ({}) dies\n", monikerOf(c), world.history->getMoniker(monikerOf(c)).name);
					c->dieOf("a test");
					break;
				}
		if (world.tickcount == 40 && testRise)
			if (auto* c2 = dynamic_cast<c2Creature*>(creatureOf(testRise.get())); c2 && !c2->isAlive())
				riseAsFrankenstein(testRise.lock(), c2, monikerOf(c2));
	}
	// (OPENC2E_TEST_LIGHTNING=posephoto with OPENC2E_TEST_POSE="15 pose
	// letters": the first grown norn made Frankenstein's creature at tick 30,
	// held in that pose, and photographed at tick 150)
	static AgentRef posed;
	if (test && std::string(test) == "posephoto") {
		if (world.tickcount == 30)
			for (auto& a : world.agents)
				if (oldCreature* c = a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() == 4 && !c->isAsleep()) {
					posed = AgentRef(a);
					markFrankenstein(a, c, monikerOf(c), "");
					s_struck[monikerOf(c)].photoWanted = false;
					break;
				}
		if (posed && world.tickcount > 30) {
			posed->velx = 0;
			posed->vely = 0;
			if (const char* pose = devenv("OPENC2E_TEST_POSE"))
				if (auto* sc = dynamic_cast<SkeletalCreature*>(posed.get()))
					sc->setPose(pose);
			if (world.tickcount == 150)
				s_photoWanted.push_back(posed);
		}
	}
	// (OPENC2E_TEST_LIGHTNING=couple: a grown male and female norn made
	// Frankenstein's creatures at tick 30 and matched; the male dies at tick 60)
	static AgentRef coupleHim;
	if (test && std::string(test) == "couple") {
		if (world.tickcount == 30) {
			std::shared_ptr<Agent> him, her;
			for (auto& a : world.agents)
				if (oldCreature* c = a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr; c && c->isAlive() && (int)c->getStage() == 4) {
					if (!c->isFemale() && !him)
						him = a;
					else if (c->isFemale() && !her)
						her = a;
				}
			if (him && her) {
				markFrankenstein(him, creatureOf(him.get()), monikerOf(creatureOf(him.get())), "");
				markFrankenstein(her, creatureOf(her.get()), monikerOf(creatureOf(her.get())), "");
				bool matched = brideFound(monikerOf(creatureOf(him.get())), monikerOf(creatureOf(her.get())));
				coupleHim = AgentRef(him);
				fmt::print("* TEST LIGHTNING couple: {} and {} matched {}\n", monikerOf(creatureOf(him.get())), monikerOf(creatureOf(her.get())), matched);
			}
		}
		if (world.tickcount == 60 && coupleHim)
			if (oldCreature* c = creatureOf(coupleHim.get()); c && c->isAlive())
				c->dieOf("a test");
	}
	// each new bolt segment, once: what it touches is struck
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a->family != 2 || a->genus != 14 || a->species != 4)
			continue;
		bool seen = false;
		for (auto& b : s_seenBolts)
			if (b.get() == a.get()) {
				seen = true;
				break;
			}
		if (seen)
			continue;
		s_seenBolts.push_back(AgentRef(a));
		strikeAround(a.get());
	}
	unsigned int now = world.tickcount;
	if (now % 200 == 0) {
		s_seenBolts.erase(std::remove_if(s_seenBolts.begin(), s_seenBolts.end(), [](const AgentRef& r) { return !r || r->isDying(); }), s_seenBolts.end());
		for (auto it = s_thingStruck.begin(); it != s_thingStruck.end();)
			it = now - it->second > 1000 ? s_thingStruck.erase(it) : std::next(it);
	}
	if (s_struck.empty())
		return;
	// the clocks of what each has run down, at its own rate (the Cryolab
	// slows a frozen creature's); a lifetime's end at its death, and what is
	// forever once its body is gone too (it can no longer rise)
	for (auto& [mon, s] : s_struck) {
		auto sc = s_timeScale.find(mon);
		float rate = sc == s_timeScale.end() ? 1.0f : sc->second;
		auto runDown = [rate](Timer& t) {
			if (t.span == 0 && t.left > 0)
				t.left = std::max(0.0f, t.left - rate);
		};
		for (Timer& t : s.timed)
			runDown(t);
		for (Timer& t : s.powers)
			runDown(t);
		if (now % 50 == 0 && world.history->hasMoniker(mon)) {
			monikerData& m = world.history->getMoniker(mon);
			if (!m.died)
				continue;
			if (s.glowRules) { // (a glow's scent rules go with its life)
				Pheromones::removeRuleSet(mon, "lightning:glowing");
				s.glowRules = false;
			}
			bool bodyGone = !m.owner || m.owner->isDying();
			auto ends = [&](Timer& t) {
				if (t.span == LIFETIME || (t.span == FOREVER && bodyGone))
					t = Timer();
			};
			for (Timer& t : s.timed)
				ends(t);
			for (Timer& t : s.powers)
				ends(t);
		}
	}
	// the living with something going on
	struct Live {
		std::shared_ptr<Agent> a;
		oldCreature* c;
		Struck* s;
	};
	std::vector<Live> active;
	std::vector<std::pair<Agent*, oldCreature*>> all;
	bool every10 = now % 10 == 0;
	for (auto& a : world.agents) {
		oldCreature* c = a && !a->isDying() && a->family == 4 ? creatureOf(a.get()) : nullptr;
		if (!c || !c->isAlive() || Experiments::frozen(a.get())) // (frozen in the cryo cabinet: its effects wait)
			continue;
		if (every10)
			all.push_back({a.get(), c});
		auto it = s_struck.find(monikerOf(c));
		if (it != s_struck.end())
			active.push_back({a, c, &it->second});
	}
	std::set<Agent*> greened; // plants near a green thumb (each once, however many)
	for (auto& [a, c, s] : active) {
		if (s->posingUntil) {
			if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get())) {
				sc->setPose(std::string(sc->facing() == 3 ? "3" : "2") + "31111111222211");
				sc->setFacialExpression(4);
				sc->setEyesClosed(false);
			}
			a->velx = 0;
			if (now >= s->posingUntil) {
				s->posingUntil = 0;
				s_photoWanted.push_back(AgentRef(a));
			}
		}
		// the jig, every few ticks
		if (on(s, DANCE) && now % 5 == 0)
			danceStep(a.get(), now / 5);
		if (!every10)
			continue;
		if (now % 50 == 0)
			refreshLook(a.get(), *s);
		if (on(s, WIRED)) {
			setChem(c, TIRED, 0);
			setChem(c, SLEEPY, 0);
		}
		if (on(s, FEARLESS))
			setChem(c, FEAR, 0);
		if ((on(s, AGELESS) || s->frankenstein) && s->lifeHold >= 0)
			setChem(c, LIFE, s->lifeHold);
		if (!on(s, CONTRARY) && !s->contraryWas.empty())
			endContrary(c, *s);
		// featherweight: a third of its gravity while it lasts, then back
		if (hasPower(s, FEATHER) && !s->featherOn) {
			s->accgWas = a->accg;
			a->accg = a->accg * 0.3f;
			s->featherOn = true;
		} else if (!hasPower(s, FEATHER) && s->featherOn) {
			a->accg = s->accgWas >= 0 ? s->accgWas : a->accg / 0.3f;
			s->accgWas = -1;
			s->featherOn = false;
		}
		// Frankenstein's creature: grown, its life held from then on, and its
		// photo taken once it has come round
		if (s->frankenstein && (int)c->getStage() == 4) {
			if (s->lifeHold < 0)
				s->lifeHold = std::max<int>(c->getChemical(LIFE), 128);
			// for its photo it holds the pose two seconds (its own animation
			// would take a once-set pose back before the shutter): reaching up
			// for the storm that made it, head back, arms out (pose B), wide-eyed
			// with surprise (face 4); then the photo
			if (s->photoWanted && !c->isUnconscious()) {
				s->photoWanted = false;
				s->posingUntil = now + 20;
			}
		}
		// Frankenstein's creature: lonely, hardy, tough, afraid of fire
		if (s->frankenstein) {
			addChem(c, LONELY, 2);
			setChem(c, COLD, 0);
			setChem(c, PAIN, c->getChemical(PAIN) / 2);
			if (c->getChemical(HOT) > 64)
				addChem(c, FEAR, 15);
		}
		// storms: dreaded, drawn, or felt coming
		bool stormNear = false;
		if (on(s, SKYFEAR) || on(s, ROD) || hasPower(s, STORMSENSE))
			for (auto& b : world.agents) {
				if (!b || b->isDying() || b->family != 2 || b->genus != 14 || b->species != 2)
					continue;
				float dx = cx(b.get()) - cx(a.get()), dy = cy(b.get()) - cy(a.get());
				if (std::fabs(dx) < 700 && std::fabs(dy) < 800)
					stormNear = true;
				if (on(s, SKYFEAR) && std::fabs(dx) < 600 && std::fabs(dy) < 700)
					addChem(c, FEAR, 25);
				if (on(s, ROD) && std::fabs(dx) < 1500 && std::fabs(dx) > 20)
					b->moveTo(b->x + (dx < 0 ? 3.0f : -3.0f), b->y);
				if (hasPower(s, STORMSENSE) && std::fabs(dx) < 700 && std::fabs(dy) < 800 && now - s->warnedAt > 900) {
					s->warnedAt = now;
					say(a.get(), c, "name:15"); // "weather!"
				}
				// weatherwise: anxious as one comes (owner, 2026-12-13)
				if (hasPower(s, STORMSENSE) && std::fabs(dx) < 700 && std::fabs(dy) < 800) {
					addChem(c, FEAR, 4);
					addChem(c, STRESS, 2);
				}
			}
		// things near it, every so often
		bool magnetic = on(s, MAGNETIC);
		bool spark = hasPower(s, SPARK) && now % 150 == 0, green = hasPower(s, GREEN), beast = hasPower(s, BEAST);
		const bool machineMad = on(s, ELECTRO);
		bool nearMachine = false;
		if (magnetic || spark || green || beast || machineMad)
			for (auto& b : world.agents) {
				if (!b || b->isDying() || b->family != 2 || b->carriedby || b->invehicle)
					continue;
				float dx = cx(a.get()) - cx(b.get()), dy = cy(a.get()) - cy(b.get());
				float d = std::hypot(dx, dy);
				// (and bugs and critters drift too: owner, 2026-12-13)
				const bool critter = b->category >= 17 && b->category <= 20;
				if (magnetic && d < 250 && d > 20 && (((b->attr & 64) && (b->attr & 128) && b->getWidth() < 60) || critter))
					b->velx = std::clamp(b->velx + (dx < 0 ? -1.5f : 1.5f), -6.0f, 6.0f);
				if (spark && d < 80 && electric(b->category)) {
					b->queueScript(1, a.get());
					spark = false;
					// a machine starting up beside them may catch them (owner, 2026-12-13)
					if (rand_float(0, 1) < 0.25f) {
						addChem(c, PAIN, 40);
						addChem(c, INJURY, 15);
					}
				}
				if (machineMad && d < 150 && electric(b->category))
					nearMachine = true;
				// green thumb: the bees gather round them, and now and then sting
				// (owner, 2026-12-13; not a beast-friend)
				if (green && b->genus == 17 && d < 300 && d > 15) {
					b->velx = std::clamp(b->velx + (dx < 0 ? -0.8f : 0.8f), -4.0f, 4.0f);
					if (d < 45 && !hasPower(s, BEAST) && rand_float(0, 1) < 0.03f)
						addChem(c, PAIN, 35);
				}
				if (green && d < GREEN_REACH && (b->category == 4 || b->category == 24) && b->timerrate)
					greened.insert(b.get());
				if (beast && d < 150 && b->category >= 17 && b->category <= 20)
					b->velx = 0, b->vely = 0;
			}
		// others near it: static shocks, healing, following, fearing
		bool charged = on(s, CHARGE), healer = hasPower(s, HEALER) && now % 100 == 0, leader = hasPower(s, LEADER) && now % 100 == 0,
			 feared = s->frankenstein && now % 200 == 0;
		// (consequences, owner 2026-12-13: a storm keeps others from a
		// lightning rod; a dance cheers those near; a squeaky voice draws
		// babies and a croaky one draws mates; a parrot's echo annoys; a
		// leader's followers crowd them)
		const bool rodFeared = on(s, ROD) && stormNear && now % 50 == 0, dancing = on(s, DANCE), voice = on(s, PITCH) && now % 100 == 0,
				   echoed = on(s, PARROT) && s->parrotAt && s->parrotAt != s->parrotHeard;
		if (echoed)
			s->parrotHeard = s->parrotAt;
		int crowd = 0;
		if (charged || healer || leader || feared || rodFeared || dancing || voice || echoed) {
			std::string mon = monikerOf(c);
			for (auto& [b, d] : all) {
				if (b == a.get())
					continue;
				float dx = cx(b) - cx(a.get()), dy = cy(b) - cy(a.get());
				std::string other = monikerOf(d);
				if (charged && std::fabs(dx) < STATIC_REACH && std::fabs(dy) < STATIC_REACH) {
					unsigned int& last = s_shocked[other];
					if (!last || now - last >= SHOCK_AGAIN) {
						last = now;
						addChem(d, PAIN, 60);
						// and they like it the less for it (owner, 2026-12-13)
						Bond& sore = d->bonds[mon];
						sore.affinity = std::max(-1.0f, sore.affinity - 0.04f);
						if (watching())
							fmt::print("* LIGHTNING static: {} shocked {}\n", mon, other);
					}
				}
				if (healer && std::fabs(dx) < 60 && std::fabs(dy) < 60 && Disease::isIll(other)) {
					// the healer may catch what they cure (owner, 2026-12-13)
					auto ill = Disease::illnessesOf(other);
					if (!ill.empty() && rand_float(0, 1) < 0.2f)
						Disease::catchSome(a.get(), ill.front().strain);
					Disease::cure(other);
				}
				if (leader && std::fabs(dx) < 150 && std::fabs(dy) < 100)
					crowd++;
				if (rodFeared && std::fabs(dx) < 250 && std::fabs(dy) < 150) {
					Bond& wary = d->bonds[mon];
					wary.fear = std::min(0.4f, wary.fear + 0.02f);
				}
				if (dancing && every10 && std::fabs(dx) < 200 && std::fabs(dy) < 120) {
					addChem(d, BORED, -3);
					addChem(d, LONELY, -1);
				}
				if (voice && std::fabs(dx) < 300 && std::fabs(dy) < 150 && b->genus == a->genus) {
					Bond& heard = d->bonds[mon];
					if (s->pitch > 1.0f && (int)d->getStage() <= 1)
						heard.affinity = std::min(0.8f, heard.affinity + 0.01f); // (babies like a high voice)
					else if (s->pitch < 1.0f && (int)d->getStage() >= 3 && (int)c->getStage() >= 3 && d->isFemale() != c->isFemale())
						heard.affinity = std::min(0.8f, heard.affinity + 0.01f); // (a deep voice draws mates)
				}
				if (echoed && std::fabs(dx) < 300 && std::fabs(dy) < 150) {
					Bond& tired = d->bonds[mon];
					tired.affinity = std::max(-1.0f, tired.affinity - 0.01f);
				}
				if (leader && std::fabs(dx) < 300 && std::fabs(dy) < 200) {
					Bond& bond = d->bonds[mon];
					bond.affinity = std::min(1.0f, bond.affinity + 0.01f);
				}
				// others start out a little afraid of it; one of its own kind
				// is drawn to it instead (owner, 2026-11-26)
				if (feared && std::fabs(dx) < 200 && std::fabs(dy) < 150) {
					Bond& bond = d->bonds[mon];
					if (infertile(other)) {
						bond.fear = 0;
						bond.affinity = std::min(0.8f, bond.affinity + 0.04f);
					} else if (bond.affinity < 0.3f)
						bond.fear = std::min(0.3f, bond.fear + 0.03f);
				}
			}
		}
		if (crowd >= 3)
			addChem(c, CROWDED, 3); // (a leader's followers crowd them)
		costs(a.get(), c, *s, stormNear, nearMachine);
	}
	// Green thumb (owner, 2026-12-11: "100% faster"): a plant near one runs
	// its own timer twice as fast (C2's plants grow, flower and fruit in
	// their timer scripts), ten ticks more each ten; its timer fires at most
	// once more a step
	for (Agent* p : greened) {
		unsigned int rate = p->timerrate, phase = p->getTimerPhase() + 10;
		if (phase >= rate) {
			p->queueScript(9);
			phase = rate > 10 ? phase % rate : 0;
		}
		p->setTimerPhase(phase);
	}
	// the two that found each other die together, and go on the memorial
	// stone beneath the incubator (owner, 2026-11-26)
	if (every10)
		for (auto& [mon, s] : s_struck) {
			if (s.match.empty())
				continue;
			auto it = s_struck.find(s.match);
			monikerData& m = world.history->getMoniker(mon);
			if (!m.died)
				continue;
			std::string other = s.match;
			s.match.clear();
			if (it != s_struck.end())
				it->second.match.clear();
			monikerData& o = world.history->getMoniker(other);
			if (!o.died)
				if (oldCreature* c = creatureOf(o.owner.get()); c && c->isAlive())
					c->dieOf("a broken heart");
			auto nameOf = [](monikerData& r, const std::string& mon) { return r.name.empty() ? mon : r.name; };
			s_couples.push_back({nameOf(m, mon) + " and " + nameOf(o, other), world.worldtickcount});
			fmt::print("* {} and {} (Frankenstein's creatures, matched) died together; on the memorial stone\n", mon, other);
			break; // (s_struck is not changed, but one pair a step is plenty)
		}
	// forgotten once nothing is left
	if (now % 500 == 0)
		for (auto it = s_struck.begin(); it != s_struck.end();) {
			const Struck& s = it->second;
			bool any = s.frankenstein || !s.match.empty() || anyPower(&s) || s.featherOn || s.shownLook != NONE || s.shownSize != 1.0f || !s.contraryWas.empty() ||
					   s.acheUntil || !s.beloved.empty() || s.ageDebt > 0 || s.glowRules || s.wiredWas || s.danceWas || s.hiddenHunger > 0 || s.hiddenSleep > 0 ||
					   (s.lastSurprise && now - s.lastSurprise < SURPRISE_AGAIN) || now - s.lastStruck < 1000;
			for (int t = 0; t < NUM_TIMED; t++)
				any = any || s.timed[t].on();
			it = any ? std::next(it) : s_struck.erase(it);
		}
}

Look lookOf(Agent* creature) {
	const Struck* s = find(creature);
	return s ? lookNow(*s) : NONE;
}

std::vector<std::pair<Agent*, float>> glowing() {
	std::vector<std::pair<Agent*, float>> out;
	if (s_struck.empty() || !world.history)
		return out;
	for (auto& [mon, s] : s_struck) {
		if (lookNow(s) != GLOWING || !world.history->hasMoniker(mon))
			continue;
		Agent* body = world.history->getMoniker(mon).owner.get();
		if (!body || body->isDying())
			continue;
		const Timer& t = s.timed[GLOW];
		out.push_back({body, t.span ? 1.0f : std::clamp(t.left / 300.0f, 0.0f, 1.0f)});
	}
	return out;
}

float sizeFactor(Agent* creature) {
	const Struck* s = find(creature);
	return on(s, SIZE) ? s->size : 1.0f;
}

float paceFactor(Agent* creature) {
	const Struck* s = find(creature);
	// (a giant is a little slower on their feet: owner, 2026-12-13)
	return (on(s, FAST) ? 2.0f : on(s, SLOW) ? 0.5f : 1.0f) * (on(s, SIZE) && s->size > 1.0f ? 0.85f : 1.0f);
}

float fallFactor(Agent* creature) {
	const Struck* s = find(creature);
	return on(s, SIZE) && s->size > 1.0f ? 1.3f : 1.0f;
}

bool dazed(Agent* creature) {
	return on(find(creature), SLOW);
}

bool fearless(Agent* creature) {
	return on(find(creature), FEARLESS);
}

bool weatherproof(Agent* creature) {
	return hasPower(find(creature), WEATHERPROOF);
}

bool beastFriend(Agent* creature) {
	return hasPower(find(creature), BEAST);
}

bool featherweight(Agent* creature) {
	return hasPower(find(creature), FEATHER);
}

bool agelessNow(const std::string& moniker) {
	auto it = s_struck.find(moniker);
	return it != s_struck.end() && on(&it->second, AGELESS);
}

void heardBackwards(oldCreature* listener, int word) {
	if (listener && word >= 0) {
		s_backHabit[monikerOf(listener)][word] = world.tickcount + BACK_HABIT_TICKS;
		Achievements::note("sdrawkcab", monikerOf(listener));
	}
}

std::vector<int> backwardsWords(Agent* speaker) {
	std::vector<int> out;
	oldCreature* c = speaker ? creatureOf(speaker) : nullptr;
	auto it = c ? s_backHabit.find(monikerOf(c)) : s_backHabit.end();
	if (it == s_backHabit.end())
		return out;
	for (auto w = it->second.begin(); w != it->second.end();)
		if (world.tickcount >= w->second)
			w = it->second.erase(w);
		else
			out.push_back(w->first), ++w;
	if (it->second.empty())
		s_backHabit.erase(it);
	return out;
}

float pitchFactor(Agent* creature) {
	const Struck* s = find(creature);
	return on(s, PITCH) ? s->pitch : 1.0f;
}

bool backwards(Agent* creature) {
	return on(find(creature), BACKWARDS);
}

bool parrotNow(Agent* creature) {
	Struck* s = find(creature);
	if (!on(s, PARROT) || world.tickcount - s->parrotAt < 40)
		return false;
	s->parrotAt = world.tickcount;
	return true;
}

float learnFactor(oldCreature* listener) {
	if (s_struck.empty() || !listener)
		return 1.0f;
	auto it = s_struck.find(monikerOf(listener));
	if (it == s_struck.end())
		return 1.0f;
	// (a parrot learns by echoing; a dazed one slowly: owner, 2026-12-13)
	return ((hasPower(&it->second, POLYGLOT) || it->second.frankenstein) ? 3.0f : 1.0f) * (on(&it->second, PARROT) ? 1.5f : 1.0f) * (on(&it->second, SLOW) ? 0.5f : 1.0f);
}

float teachFactor(Agent* speaker) {
	return hasPower(find(speaker), POLYGLOT) ? 2.0f : 1.0f;
}

bool electrophile(Agent* creature) {
	return on(find(creature), ELECTRO);
}

bool waterBreather(Agent* creature) {
	return hasPower(find(creature), WATER);
}

bool foodFinder(Agent* creature) {
	return hasPower(find(creature), FOODFINDER);
}

bool plantEater(Agent* creature) {
	const Struck* s = find(creature);
	return s && s->frankenstein;
}

bool immortal(Agent* creature) {
	const Struck* s = find(creature);
	return s && s->frankenstein;
}

bool kindredDirection(Agent* creature, float& dx, float& dy) {
	const Struck* s = find(creature);
	if (!s || !s->frankenstein)
		return false;
	float best = 1e9f;
	for (auto& a : world.agents) {
		if (!a || a.get() == creature || a->isDying() || a->family != 4)
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive() || !infertile(monikerOf(c)))
			continue;
		float x = cx(a.get()) - cx(creature), y = cy(a.get()) - cy(creature);
		float d = std::hypot(x, y);
		if (d < best)
			best = d, dx = x, dy = y;
	}
	return best < 1e9f && best > 150.0f;
}

bool infertile(const std::string& moniker) {
	auto it = s_struck.find(moniker);
	return it != s_struck.end() && it->second.frankenstein;
}

bool brideFound(const std::string& a, const std::string& b) {
	if (!infertile(a) || !infertile(b))
		return false;
	for (auto& [mon, other] : {std::pair<std::string, std::string>{a, b}, {b, a}}) {
		Struck& s = s_struck[mon];
		s.frankenstein = false;
		s.lifeHold = -1;
		s.match = other;
		world.history->tell(mon, storyEntry::mortalAgain, other);
	}
	fmt::print("* {} and {} (Frankenstein's creatures) found each other, and became mortal again\n", a, b);
	return true;
}

void slapped(Agent* creature) {
	const Struck* s = find(creature);
	if (s && s->frankenstein)
		if (oldCreature* c = creatureOf(creature))
			addChem(c, ANGER, 80); // gentle, until spurned
}

std::vector<std::string> statusOf(Agent* creature) {
	std::vector<std::string> out;
	const Struck* s = find(creature);
	if (s) {
		if (s->frankenstein)
			out.push_back("Frankenstein's creature");
		for (int p = 0; p < NUM_POWERS; p++)
			if (s->powers[p].on())
				out.push_back(POWER_NAME[p]);
		static const char* const NAME[NUM_TIMED] = {"Scorched", "Glowing", "Charged", "Machine-mad", "Quick-footed", "Dazed", "Wide awake", "", "Ageless",
			"Contrary", "Fearless", "Storm-shy", "Backwards", "", "Parrot", "Lightning rod", "Magnetic", "Dancing"};
		for (int t = 0; t < NUM_TIMED; t++) {
			if (!on(s, t))
				continue;
			if (t == SIZE)
				out.push_back(s->size > 1.0f ? "Giant" : "Tiny");
			else if (t == PITCH)
				out.push_back(s->pitch > 1.0f ? "Squeaky" : "Croaky");
			else
				out.push_back(NAME[t]);
		}
	}
	if (oldCreature* c = creatureOf(creature))
		if (auto it = s_germline.find(monikerOf(c)); it != s_germline.end() && it->second > 0)
			out.push_back("Strange blood");
	return out;
}

// (player-visible text: British spelling. Nature's times follow DURATION and
// POWER_TICKS, at ten ticks a second.)
const std::vector<EffectInfo>& catalogue() {
	using K = Kind;
	static const std::vector<EffectInfo> list = {
		// happen once
		{"knockout", "Knocked out", "Knocked out cold for a while, with a headache when they come round.", K::INSTANT, 0},
		{"forget", "Forgetful", "Forgets one to three of the words they know best.", K::INSTANT, 0},
		{"know", "Sudden word", "Suddenly knows a word they had never learned.", K::INSTANT, 0},
		{"temperament", "Changed temperament", "One side of their temperament shifts a long way, one way or the other.", K::INSTANT, 0},
		{"timeslip", "Time slip", "Jolted a life stage older, or now and then younger; made younger, they lose a few words.", K::INSTANT, 0},
		{"mutagen", "Strange blood", "Their next baby will be born with a few new mutations.", K::INSTANT, 0},
		{"ravenous", "Ravenous", "Suddenly very hungry.", K::INSTANT, 0},
		{"thrown", "Thrown", "Thrown into the air, and a little hurt.", K::INSTANT, 0},
		{"heal", "Shocked well", "An illness is cured.", K::INSTANT, 0},
		{"fever", "Fever", "Comes down with an illness.", K::INSTANT, 0},
		{"overdue", "Overdue", "A mother carrying an egg is ready to lay it at once.", K::INSTANT, 0},
		{"lovestruck", "Lovestruck", "Falls for the nearest grown one of their kind and the other sex; if their love is not returned, they grow lonely.", K::INSTANT, 0},
		{"insight", "Insight", "Every word they had half learned is suddenly understood, and they are left very sleepy.", K::INSTANT, 0},
		// last a while
		{"scorched", "Scorched", "Frizzled and sooty from the strike, and their skin smarts a little.", K::TIMED, DURATION[SCORCH]},
		{"glowing", "Glowing", "Marked with violet lightning patterns on the body, never the face, and lights the dark round them at night. The light costs them a little more food, keeps those asleep near them from resting well, and draws grendels to them after dark.", K::TIMED, DURATION[GLOW]},
		{"charged", "Charged", "Full of static: creatures that come close get small shocks, and like them the less for it.", K::TIMED, DURATION[CHARGE]},
		{"machines", "Machine-mad", "Drawn to machines and anything electric. Near machines they forget to eat and sleep, and it all catches up with them once they are away.", K::TIMED, DURATION[ELECTRO]},
		{"fast", "Quick-footed", "Walks twice as fast, and gets hungry half as fast again.", K::TIMED, DURATION[FAST]},
		{"slow", "Dazed", "Walks at half their pace, learns slowly, and loses their way more easily.", K::TIMED, DURATION[SLOW]},
		{"wired", "Wide awake", "Feels no tiredness or sleepiness; without sleep their mind does not keep what it has grown, and when it wears off they sleep long and deep.", K::TIMED, DURATION[WIRED]},
		{"giant", "Giant", "A third bigger than they were: hungrier, a little slower on their feet, and falls hurt them more.", K::TIMED, DURATION[SIZE]},
		{"tiny", "Tiny", "Shrunk to three quarters of their size: they eat less, but feel the cold more.", K::TIMED, DURATION[SIZE]},
		{"ageless", "Ageless", "Stops ageing for a while, and has no young while it lasts. Afterwards they age twice as fast until they have caught up, and an old one may age to death.", K::TIMED, DURATION[AGELESS]},
		{"contrary", "Contrary", "Their feelings for others are turned round: friends seem foes, and foes friends. A friendship they sour while contrary stays soured.", K::TIMED, DURATION[CONTRARY]},
		{"fearless", "Fearless", "Feels no fear, and is slow to learn what is dangerous: they walk into water, fights, and grendels.", K::TIMED, DURATION[FEARLESS]},
		{"stormshy", "Storm-shy", "Afraid of storm clouds; while a storm is near, they eat and sleep badly.", K::TIMED, DURATION[SKYFEAR]},
		{"backwards", "Backwards", "Their words come out backwards, and those who learn words from them pick them up backwards too.", K::TIMED, DURATION[BACKWARDS]},
		{"squeaky", "Squeaky", "Their voice is higher, and babies are drawn to them.", K::TIMED, DURATION[PITCH]},
		{"croaky", "Croaky", "Their voice is deeper, and draws the other sex to them.", K::TIMED, DURATION[PITCH]},
		{"parrot", "Parrot", "Says back what they hear, which helps them learn words, but annoys those near them.", K::TIMED, DURATION[PARROT]},
		{"rod", "Lightning rod", "Storm clouds drift towards this creature, and others keep away from them in a storm.", K::TIMED, DURATION[ROD]},
		{"magnetic", "Magnetic", "Small things nearby drift towards this creature, bugs and critters too.", K::TIMED, DURATION[MAGNETIC]},
		{"dancing", "Dancing", "Breaks into a jig, cheering those near them; afterwards they are tired and hungry.", K::TIMED, DURATION[DANCE]},
		// gifts
		{"healer", "Healing touch", "Ill creatures close by are cured, and now and then the healer catches what they cure.", K::POWER, POWER_TICKS},
		{"greenthumb", "Green thumb", "Plants close by grow and bear their fruit, seeds and flowers twice as fast; the bees gather round them, and now and then sting.", K::POWER, POWER_TICKS},
		{"polyglot", "Polyglot", "Learns words three times as fast, and others learn words from them twice as fast; all that learning makes them sleepier.", K::POWER, POWER_TICKS},
		{"waterbreather", "Water-breather", "Can breathe under water, but gets thirsty faster out of it.", K::POWER, POWER_TICKS},
		{"weatherwise", "Weatherwise", "Senses a storm coming and says so, and is anxious until it has passed.", K::POWER, POWER_TICKS},
		{"featherweight", "Featherweight", "Falls slowly, as light as a feather. The wind blows them about, and a blow from another creature knocks them back and hurts them more.", K::POWER, POWER_TICKS},
		{"beastfriend", "Beast-friend", "Small animals nearby, such as bees and butterflies, stop and stay, and bees and other critters never sting or bite them.", K::POWER, POWER_TICKS},
		{"sparkhands", "Spark-hands", "Machines nearby now and then switch on by themselves, sometimes catching them as they start.", K::POWER, POWER_TICKS},
		{"leader", "Leader", "Others nearby grow fond of this creature, and their followers crowd round them.", K::POWER, POWER_TICKS},
		{"foodfinder", "Food-finder", "Can smell the nearest food, wherever it is; so busy finding food, they take longer to make friends.", K::POWER, POWER_TICKS},
		{"weatherproof", "Weatherproof", "Feels neither cold nor heat; but bitter cold and fierce heat still harm them, without their knowing why.", K::POWER, POWER_TICKS},
		{"lucky", "Lucky", "Their meals go half as far again.", K::POWER, POWER_TICKS},
		// raised from the dead
		{"frankenstein", "Frankenstein's creature",
			"Brought back to life by lightning. They cannot die of age or failing organs and cannot have young; they eat only plants, are lonely, and seek others of their kind. A mate of their own kind breaks the spell for both; another strike ends it for good.",
			K::RAISE, 0},
	};
	return list;
}

namespace {

std::string lower(std::string s) {
	for (auto& ch : s)
		ch = (char)std::tolower((unsigned char)ch);
	return s;
}

int indexOf(const char* const* keys, int n, const std::string& key) {
	for (int i = 0; i < n; i++)
		if (key == keys[i])
			return i;
	return -1;
}

// a timed effect's slot and variant for a catalogue key (-1 if not timed)
int timedSlot(const std::string& key, int& variant) {
	variant = 0;
	if (key == "giant" || key == "tiny") {
		variant = key == "giant" ? 1 : -1;
		return SIZE;
	}
	if (key == "squeaky" || key == "croaky") {
		variant = key == "squeaky" ? 1 : -1;
		return PITCH;
	}
	return indexOf(TIMED_KEY, NUM_TIMED, key);
}

// "about an hour" (nature's times, for the Health Kit's descriptions)
std::string roughly(unsigned int ticks) {
	if (ticks < 300)
		return "A few seconds";
	unsigned int minutes = (ticks + 300) / 600;
	if (minutes >= 55)
		return "About an hour";
	static const char* const N[] = {"", "a minute", "two minutes", "three minutes", "four minutes", "five minutes", "six minutes", "seven minutes", "eight minutes", "nine minutes",
		"ten minutes"};
	return minutes <= 10 ? fmt::format("About {}", N[minutes]) : fmt::format("About {} minutes", minutes);
}

} // namespace

std::vector<std::string> unknownKeys() {
	std::vector<std::string> out;
	auto check = [&](const char* const* keys, int n) {
		for (int i = 0; i < n; i++)
			if (std::string(keys[i]) != "size" && std::string(keys[i]) != "pitch" && !findEffect(keys[i])) // ("size" is giant and tiny, "pitch" squeaky and croaky)
				out.push_back(keys[i]);
	};
	check(TIMED_KEY, NUM_TIMED);
	check(INSTANT_KEY, NUM_INSTANT);
	check(POWER_KEY, NUM_POWERS);
	return out;
}

const EffectInfo* findEffect(const std::string& keyOrName) {
	std::string k = lower(keyOrName);
	for (auto& e : catalogue())
		if (k == e.key || k == lower(e.name))
			return &e;
	return nullptr;
}

bool durationNamed(const std::string& word, long& ticks) {
	static const std::map<std::string, long> WORDS = {{"nature", NATURE}, {"minutes", A_FEW_MINUTES}, {"hour", AN_HOUR}, {"day", A_GAME_DAY}, {"season", A_SEASON},
		{"lifetime", LIFETIME}, {"forever", FOREVER}};
	if (auto it = WORDS.find(lower(word)); it != WORDS.end()) {
		ticks = it->second;
		return true;
	}
	char* end = nullptr;
	long n = std::strtol(word.c_str(), &end, 10);
	if (word.empty() || *end || n < 0)
		return false;
	ticks = n;
	return true;
}

std::string durationName(long ticks) {
	switch (ticks) {
		case NATURE: return "as nature does it";
		case LIFETIME: return "for life";
		case FOREVER: return "forever";
		case A_FEW_MINUTES: return "a few minutes";
		case AN_HOUR: return "an hour";
		case A_GAME_DAY: return "a day";
		case A_SEASON: return "a season";
	}
	return fmt::format("{} ticks", ticks);
}

// the Health Kit: a sentence or two on one of statusOf's names
std::string describe(const std::string& name) {
	if (name == "Strange blood")
		return "Their next baby will be born with a few new mutations.";
	const EffectInfo* e = findEffect(name);
	if (!e || e->kind == Kind::INSTANT)
		return std::string();
	if (e->kind == Kind::RAISE)
		return e->description;
	return fmt::format("{} ({}.)", e->description, roughly(e->naturalTicks));
}

bool someoneRose() {
	if (s_lastRisenSex > 0)
		return true;
	for (auto& [mon, s] : s_struck)
		if (s.frankenstein)
			return true;
	return false;
}

bool apply(std::shared_ptr<Agent> agent, const std::string& key, long ticks, bool inherit, std::string* what) {
	auto fail = [&](const std::string& why) {
		if (what)
			*what = why;
		return false;
	};
	const EffectInfo* e = findEffect(key);
	if (!e)
		return fail("no such effect");
	if (e->kind == Kind::RAISE)
		return raise(agent, what);
	oldCreature* c = agent && !agent->isDying() ? creatureOf(agent.get()) : nullptr;
	if (!c)
		return fail("not a creature");
	if (!c->isAlive())
		return fail("is dead");
	std::string mon = monikerOf(c);
	if (mon.empty())
		return fail("has no record");
	Struck& s = s_struck[mon];
	Done d;
	bool ok = false;
	int variant = 0;
	if (e->kind == Kind::INSTANT)
		ok = doInstant(agent, c, mon, indexOf(INSTANT_KEY, NUM_INSTANT, e->key), d);
	else if (e->kind == Kind::TIMED) {
		// (the slot first: it sets the variant, and the order a call's
		// arguments are worked out in is not fixed, so "giant" could shrink)
		int slot = timedSlot(e->key, variant);
		ok = doTimed(c, s, slot, ticks, false, variant, d);
	}
	else if (int p = indexOf(POWER_KEY, NUM_POWERS, e->key); p >= 0) {
		s.powers[p].set(ticks == NATURE ? (long)POWER_TICKS : ticks, false);
		d.detail = fmt::format("was given the gift: {}", e->name);
		ok = true;
	}
	if (!ok)
		return fail(d.detail.empty() ? "cannot happen now" : d.detail);
	// passed down: a dominant gene (Heredity.h; owner, 2026-12-17: what
	// passes down is in the genes, not a mark on the effect). The Cryolab
	// gives its own genes, dominant or recessive, and passes false here.
	if (inherit && e->kind != Kind::INSTANT)
		Heredity::giveTrait(mon, e->key, Heredity::DOMINANT, ticks, "", 1);
	refreshLook(agent.get(), s);
	std::string other = d.other.empty() ? "" : world.history->hasMoniker(d.other) && !world.history->getMoniker(d.other).name.empty() ? world.history->getMoniker(d.other).name : d.other;
	if (what)
		*what = other.empty() ? d.detail : d.detail + " " + other;
	if (watching())
		fmt::print("* LIGHTNING {}: given {} ({}): {}{}\n", mon, e->key, durationName(ticks), d.detail, other.empty() ? "" : " " + other);
	return true;
}

bool undo(Agent* creature, const std::string& key, std::string* what) {
	auto fail = [&](const std::string& why) {
		if (what)
			*what = why;
		return false;
	};
	const EffectInfo* e = findEffect(key);
	if (!e)
		return fail("no such effect");
	oldCreature* c = creatureOf(creature);
	std::string mon = monikerOf(c);
	auto it = s_struck.find(mon);
	Struck* s = it == s_struck.end() ? nullptr : &it->second;
	std::string done;
	if (e->kind == Kind::TIMED) {
		int variant = 0, t = timedSlot(e->key, variant);
		if (!on(s, t) || (variant && timedKey(*s, t) != e->key))
			return fail("does not have it");
		s->timed[t] = Timer();
		if (t == CONTRARY)
			endContrary(c, *s);
		else if (t == AGELESS && !s->frankenstein)
			s->lifeHold = -1;
		done = fmt::format("is no longer {}", lower(e->name));
	} else if (e->kind == Kind::POWER) {
		int p = indexOf(POWER_KEY, NUM_POWERS, e->key);
		if (!hasPower(s, p))
			return fail("does not have it");
		s->powers[p] = Timer(); // (featherweight's lighter fall ends at its next check: tick)
		done = fmt::format("lost the gift: {}", e->name);
	} else if (e->kind == Kind::RAISE) {
		if (!s || !s->frankenstein)
			return fail("is not Frankenstein's creature");
		s->frankenstein = false; // (mortal and fertile again, as when a bride is found)
		s->lifeHold = -1;
		done = "is mortal again, and can have young";
	} else if (std::string(e->key) == "mutagen") {
		if (!s_germline.erase(mon))
			return fail("does not have it");
		done = "no longer has strange blood";
	} else
		return fail("happens once; nothing to undo");
	if (s)
		refreshLook(creature, *s);
	if (what)
		*what = done;
	if (watching())
		fmt::print("* LIGHTNING {}: undone {}: {}\n", mon, e->key, done);
	return true;
}

std::string bolt(std::shared_ptr<Agent> agent, std::string* what) {
	oldCreature* c = agent && !agent->isDying() ? creatureOf(agent.get()) : nullptr;
	std::string mon = c && c->isAlive() ? monikerOf(c) : std::string();
	if (mon.empty()) {
		if (what)
			*what = "no living creature";
		return "";
	}
	Struck& s = s_struck[mon];
	addChem(c, PAIN, 200); // (the jolt itself, as the storm's bolts give)
	std::string key, detail = "felt only the jolt";
	if (rand_float(0, 1) < POWER) {
		std::vector<int> free;
		for (int p = 0; p < NUM_POWERS; p++)
			if (!s.powers[p].on())
				free.push_back(p);
		if (!free.empty()) {
			int p = free[rand_size_t(0, free.size() - 1)];
			s.powers[p].set(POWER_TICKS, false);
			key = POWER_KEY[p];
			detail = fmt::format("was given the gift: {}", POWER_NAME[p]);
		}
	} else if (rand_float(0, 1) < SURPRISE) {
		Done d;
		key = surprise(agent, c, mon, s, &d);
		if (!key.empty())
			detail = d.other.empty() ? d.detail : d.detail + " " + d.other;
	}
	if (what)
		*what = detail;
	if (watching())
		fmt::print("* LIGHTNING {}: a bolt: {}\n", mon, detail);
	return key;
}

bool raise(std::shared_ptr<Agent> body, std::string* what) {
	auto* c2 = body && !body->isDying() ? dynamic_cast<c2Creature*>(creatureOf(body.get())) : nullptr;
	if (!c2 || c2->isAlive()) {
		if (what)
			*what = c2 ? "is alive" : "no body";
		return false;
	}
	std::string was = monikerOf(c2);
	riseAsFrankenstein(body, c2, was, true); // (a young body at its own age)
	if (!c2->isAlive()) {
		if (what)
			*what = "did not rise";
		return false;
	}
	if (what)
		*what = fmt::format("rose as Frankenstein's creature ({})", monikerOf(c2));
	return true;
}

std::vector<InForce> inForce(Agent* creature) {
	return inForceOf(monikerOf(creatureOf(creature)));
}

std::string rollBolt(Agent* creature) {
	oldCreature* c = creatureOf(creature);
	auto it = c ? s_struck.find(monikerOf(c)) : s_struck.end();
	const Struck* s = it == s_struck.end() ? nullptr : &it->second;
	if (rand_float(0, 1) < POWER) {
		std::vector<int> free;
		for (int p = 0; p < NUM_POWERS; p++)
			if (!hasPower(s, p))
				free.push_back(p);
		if (!free.empty())
			return POWER_KEY[free[rand_size_t(0, free.size() - 1)]];
	} else if (rand_float(0, 1) < SURPRISE) {
		std::vector<const char*> keys;
		for (auto& e : catalogue())
			if (e.kind == Kind::INSTANT || e.kind == Kind::TIMED)
				keys.push_back(e.key);
		return keys[rand_size_t(0, keys.size() - 1)];
	}
	return "";
}

std::vector<InForce> inForceOf(const std::string& mon) {
	std::vector<InForce> out;
	auto it = s_struck.find(mon);
	if (it != s_struck.end()) {
		const Struck& s = it->second;
		if (s.frankenstein)
			out.push_back({"frankenstein", "Frankenstein's creature", FOREVER, false});
		for (int t = 0; t < NUM_TIMED; t++)
			if (s.timed[t].on()) {
				std::string key = timedKey(s, t);
				out.push_back({key, findEffect(key)->name, s.timed[t].ticksLeft(), Heredity::traitOf(mon, key) != nullptr}); // (passed down: its gene)
			}
		for (int p = 0; p < NUM_POWERS; p++)
			if (s.powers[p].on())
				out.push_back({POWER_KEY[p], POWER_NAME[p], s.powers[p].ticksLeft(), Heredity::traitOf(mon, POWER_KEY[p]) != nullptr});
	}
	if (auto g = s_germline.find(mon); g != s_germline.end() && g->second > 0)
		out.push_back({"mutagen", "Strange blood", LIFETIME, false});
	return out;
}

void setTimeScale(const std::string& moniker, float factor) {
	if (factor == 1.0f)
		s_timeScale.erase(moniker);
	else
		s_timeScale[moniker] = std::max(0.0f, factor);
}

float timeScale(const std::string& moniker) {
	auto it = s_timeScale.find(moniker);
	return it == s_timeScale.end() ? 1.0f : it->second;
}

std::vector<std::pair<std::string, unsigned int>> couplesOnStone() {
	std::vector<std::pair<std::string, unsigned int>> out;
	for (auto& c : s_couples)
		out.push_back({c.names, c.tick});
	return out;
}

std::shared_ptr<Agent> takePhotoRequest() {
	while (!s_photoWanted.empty()) {
		AgentRef r = s_photoWanted.back();
		s_photoWanted.pop_back();
		if (r && !r->isDying())
			return r.lock();
	}
	return nullptr;
}

int takeGermline(const std::string& moniker) {
	auto it = s_germline.find(moniker);
	if (it == s_germline.end())
		return 0;
	int n = it->second;
	s_germline.erase(it);
	return n;
}

// Saved: owed mutations, Frankenstein's creatures, powers and effects still
// running (as ticks left). Not: who was struck when (a load starts afresh).
void save(std::ostream& out) {
	if (s_lastRisenSex > 0)
		out << "lightning-last-risen " << s_lastRisenSex << "\n";
	for (auto& c : s_couples)
		out << "lightning-couple " << c.tick << " " << c.names << "\n";
	for (auto& [mon, n] : s_germline)
		if (n > 0)
			out << "lightning-germline " << mon << " " << n << "\n";
	for (auto& [mon, words] : s_backHabit)
		for (auto& [w, until] : words)
			if (until > world.tickcount)
				out << "lightning-backwards-word " << mon << " " << w << " " << (until - world.tickcount) << "\n";
	for (auto& [mon, s] : s_struck) {
		// the costs that outlast the change: a headache, a love not returned,
		// ageing to catch up
		if (s.acheUntil > world.tickcount)
			out << "lightning-ache " << mon << " " << (s.acheUntil - world.tickcount) << "\n";
		if (!s.beloved.empty())
			out << "lightning-beloved " << mon << " " << s.beloved << " " << (world.tickcount - s.belovedAt) << "\n";
		if (s.ageDebt > 0)
			out << "lightning-age-debt " << mon << " " << s.ageDebt << "\n";
		if (s.frankenstein)
			out << "lightning-frankenstein " << mon << " " << s.lifeHold << "\n";
		if (!s.match.empty())
			out << "lightning-match " << mon << " " << s.match << "\n";
		// (ticks left, or -1 for life, -2 forever; then "inherit" if passed down)
		for (int p = 0; p < NUM_POWERS; p++)
			if (s.powers[p].on())
				out << "lightning-power " << mon << " " << p << " " << s.powers[p].ticksLeft() << (s.powers[p].inherit ? " inherit" : "") << "\n";
		for (int t = 0; t < NUM_TIMED; t++)
			if (s.timed[t].on())
				out << "lightning-effect " << mon << " " << TIMED_KEY[t] << " " << s.timed[t].ticksLeft() << " "
					<< (t == SIZE ? s.size : t == PITCH ? s.pitch : t == AGELESS ? (float)s.lifeHold : 0.0f) << (s.timed[t].inherit ? " inherit" : "") << "\n";
	}
}

bool readLine(const std::string& key, std::istringstream& line) {
	std::string mon;
	if (key == "lightning-backwards-word") {
		int w = -1;
		unsigned int left = 0;
		if (line >> mon >> w >> left && w >= 0)
			s_backHabit[mon][w] = world.tickcount + left;
		return true;
	}
	if (key == "lightning-ache") {
		unsigned int left = 0;
		if (line >> mon >> left)
			s_struck[mon].acheUntil = world.tickcount + left;
		return true;
	}
	if (key == "lightning-beloved") {
		std::string who;
		unsigned int ago = 0;
		if (line >> mon >> who >> ago) {
			s_struck[mon].beloved = who;
			s_struck[mon].belovedAt = world.tickcount > ago ? world.tickcount - ago : 0;
		}
		return true;
	}
	if (key == "lightning-age-debt") {
		float d = 0;
		if (line >> mon >> d)
			s_struck[mon].ageDebt = d;
		return true;
	}
	if (key == "lightning-last-risen") {
		line >> s_lastRisenSex;
		return true;
	}
	if (key == "lightning-couple") {
		Couple c;
		if (line >> c.tick) {
			std::getline(line >> std::ws, c.names);
			s_couples.push_back(c);
		}
		return true;
	}
	if (key == "lightning-match") {
		std::string other;
		if (line >> mon >> other)
			s_struck[mon].match = other;
		return true;
	}
	if (key == "lightning-germline") {
		int n = 0;
		if (line >> mon >> n && n > 0)
			s_germline[mon] = n;
		return true;
	}
	if (key == "lightning-frankenstein") {
		int hold = -1;
		if (line >> mon) {
			line >> hold;
			Struck& s = s_struck[mon];
			s.frankenstein = true;
			s.lifeHold = hold; // (-1: not grown yet when saved)
		}
		return true;
	}
	if (key == "lightning-power") {
		int p = -1;
		long left = 0;
		std::string inherit;
		if (line >> mon >> p >> left && p >= 0 && p < NUM_POWERS && left != 0) {
			line >> inherit;
			s_struck[mon].powers[p].set(left, false);
			if (inherit == "inherit") // (passed down, from before genes: a dominant gene)
				Heredity::giveTrait(mon, POWER_KEY[p], Heredity::DOMINANT, left, "", 1);
		}
		return true;
	}
	if (key == "lightning-effect") {
		std::string what, inherit;
		long left = 0;
		float v = 0;
		if (line >> mon >> what >> left && left != 0) {
			line >> v >> inherit;
			if (what == "frozen") // (Ageless's key until 2026-12-11)
				what = "ageless";
			for (int t = 0; t < NUM_TIMED; t++)
				if (what == TIMED_KEY[t]) {
					Struck& s = s_struck[mon];
					s.timed[t].set(left, false);
					if (t == SIZE)
						s.size = v > 0 ? v : 1.0f;
					else if (t == PITCH)
						s.pitch = v > 0 ? v : 1.0f;
					else if (t == AGELESS)
						s.lifeHold = (int)v;
					if (inherit == "inherit") // (passed down, from before genes: a dominant gene)
						Heredity::giveTrait(mon, timedKey(s, t), Heredity::DOMINANT, left, "", 1);
				}
		}
		return true;
	}
	return false;
}

} // namespace Lightning
