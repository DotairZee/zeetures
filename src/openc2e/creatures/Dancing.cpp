/*
 * Dancing.cpp
 * openc2e (Zeetures)
 *
 * Creatures dancing: see Dancing.h. The steps are DanceSteps.cpp's.
 */

#include "Dancing.h"

#include "Achievements.h"
#include "Agent.h"
#include "AgentRef.h"
#include "Breeding.h"
#include "Catalogue.h"
#include "CreatureAgent.h"
#include "CreatureSpeech.h"
#include "DanceSteps.h"
#include "Engine.h"
#include "Experiments.h"
#include "HandHolding.h"
#include "HandSwing.h"
#include "Interbreeding.h"
#include "Kinds.h"
#include "Language.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Nature.h"
#include "NewVerbs.h"
#include "Noise.h"
#include "PointerAgent.h"
#include "Quirks.h"
#include "Reasons.h"
#include "Relationships.h"
#include "SkeletalCreature.h"
#include "TestCreatures.h"
#include "Weather.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "historyManager.h"
#include "oldCreature.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <vector>

using namespace DanceSteps;

namespace Dancing {

namespace {

// C2's chemicals (a need is the chemical one above it)
enum : unsigned char { HUNGER = 3, COLD = 4, TIRED = 6, SLEEPY = 7, LONELY = 8, FEAR = 10, BORED = 11, ANGER = 12, SEX = 13, STRESS = 17 };

constexpr float NEAR_X = 260, NEAR_Y = 110; // px: dancing together, or watching
constexpr float HEARS_X = 450, HEARS_Y = 180; // px: music
constexpr unsigned int MUSIC_LASTS = 100; // ticks after a note
constexpr unsigned int NEWS_LASTS = 80;
constexpr unsigned int GRIEF = 6000; // ten minutes
constexpr unsigned int SLEEPS_WELL = 9000; // ticks after a good dance
constexpr float ARMS_LENGTH = 50; // px between two in a slow dance
constexpr float IN_LINE = 44; // px between two in a conga

struct Dancer {
	AgentRef who;
	int dance = BOP;
	const char* why = "";
	unsigned int start = 0, until = 0;
	float at = 0; // where the middle of its feet stays, or goes
	bool east = true;
	int key = -1;
	bool forced = false; // (made to: nothing it feels stops it)
	AgentRef with; // its partner in the slow dance (each has the other)
	bool leads = false; // (of those two: ticked for both)
	int armA = -1, armB = -1, tries = 0;
	int line = 0; // a conga's number, and its place in it
	size_t place = 0;
	bool toMusic = false, jealousSeen = false;
	float seconds = 0;
};
struct Note { // an instrument heard
	float x = 0, y = 0;
	unsigned int tick = 0;
	AgentRef by;
	bool hand = false;
	bool machine = false; // (music to an ettin)
};
struct News {
	float amount = 0;
	unsigned int tick = 0;
	const char* what = "";
};

std::vector<Dancer> s_dancers; // (few at a time)
std::deque<Note> s_notes;
std::map<int, News> s_news; // by UNID
std::map<int, unsigned int> s_rest, s_grief, s_slept; // by UNID: no dance before; grieving until; sleeping well until
std::vector<std::pair<std::string, unsigned int>> s_hatched; // (and when: told a little later, once it is where it hatched)
std::map<std::string, Known> s_known; // by moniker
int s_line = 0; // (congas numbered)
int s_on = -1;

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_DANCING") != nullptr;
	return w;
}
SkeletalCreature* bodyOf(Agent* a) {
	return dynamic_cast<SkeletalCreature*>(a);
}
oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}
std::string monikerOf(const oldCreature* c) {
	return c && world.history ? world.history->findMoniker(const_cast<oldCreature*>(c)->getGenome()) : std::string();
}
float middleX(Agent* a) {
	float mx, my;
	if (auto* sk = bodyOf(a); sk && sk->middleOfBody(mx, my))
		return mx;
	return a->x + a->getWidth() / 2.0f;
}
float feetY(Agent* a) {
	return a->y + a->getHeight();
}
// from x0 to x1, the short way round a world whose ends join
float across(Agent* by, float x0, float x1) {
	float dx = x1 - x0;
	if (world.map)
		if (MetaRoom* m = world.map->metaRoomAt((int)by->x, (int)by->y); m && m->wraparound()) {
			const float w = (float)m->width();
			dx -= std::round(dx / w) * w;
		}
	return dx;
}
bool near(Agent* a, Agent* b, float x = NEAR_X, float y = NEAR_Y) {
	return std::fabs(feetY(a) - feetY(b)) < y && std::fabs(across(a, middleX(a), middleX(b))) < x;
}

Known& knownBy(const std::string& moniker) {
	return s_known.try_emplace(moniker, Known{}).first->second;
}
// what it would dance had it never seen any: always the same for the same one
int ownDance(const std::string& moniker, int genus) {
	unsigned int h = 2166136261u;
	for (unsigned char ch : moniker)
		h = (h ^ ch) * 16777619u;
	h ^= h >> 15, h *= 0x846ca68bu, h ^= h >> 13;
	return inborn(genus, (float)(h % 1000) / 1000.0f);
}
int favouriteFor(const std::string& moniker, int genus) {
	auto it = s_known.find(moniker);
	const int own = ownDance(moniker, genus);
	return it == s_known.end() ? own : favouriteOf(it->second, own);
}

Dancer* dancerOf(const Agent* a) {
	if (a)
		for (auto& d : s_dancers)
			if (d.who.get() == a)
				return &d;
	return nullptr;
}

// why it cannot dance at all, or null: it must be awake and on its feet
const char* unable(Agent* a) {
	auto* sk = bodyOf(a);
	oldCreature* c = creatureOf(a);
	if (!sk || !c || a->isDying() || !c->isAlive())
		return "no living creature";
	if (c->isAsleep() || c->isUnconscious())
		return "asleep";
	if (a->carriedby || a->invehicle)
		return "carried";
	if (sk->flying() || sk->swimming() || sk->hopping())
		return "flying, swimming, or hopping";
	if (sk->isSuckling())
		return "suckling";
	if (HandHolding::isHolding(a))
		return "hand in hand";
	if (a->paused || sk->heldByScript() || c->isZombie() || Experiments::frozen(a))
		return "held still";
	return nullptr;
}
bool able(Agent* a) {
	return !unable(a);
}
// ... and it could begin where it is: its hands empty, with room about it
bool ready(Agent* a) {
	if (!able(a) || a->falling || a->carrying || TestCreatures::is(a) || dancerOf(a))
		return false;
	auto* sk = bodyOf(a);
	return !sk->directed() && sk->footRoom() && !sk->hazardAhead(true, 60) && !sk->hazardAhead(false, 60);
}
// on its way to something, or eating: only good reason to dance stops it
bool busy(Agent* a) {
	return bodyOf(a)->goingTo() || creatureOf(a)->getDecisionId() == 12;
}

Mood moodOf(Agent* a, oldCreature* c) {
	Mood m;
	m.stage = (int)c->getStage();
	m.love = Kinds::off() ? 1.0f : Nature::way(c, Nature::DANCE_LOVE);
	const Temperament& t = c->temperament;
	m.boldness = t.z[BOLDNESS], m.sociability = t.z[SOCIABILITY], m.energy = t.z[ENERGY], m.temper = t.z[TEMPER];
	auto d = [&](unsigned int i) { return c->getDrive(i) / 255.0f; };
	m.pain = d(0), m.hunger = d(2), m.tired = d(5), m.sleepy = d(6), m.fear = d(9), m.boredom = d(10), m.anger = d(11);
	if (auto it = s_grief.find(a->getUNID()); it != s_grief.end())
		m.grieving = world.tickcount < it->second;
	m.dancer = Quirks::has(c, Quirks::DANCER);
	return m;
}

// the music it hears: how well, and whether it is the hand's
float musicFor(Agent* a, bool& hand) {
	float most = 0;
	hand = false;
	for (auto& n : s_notes) {
		if (world.tickcount - n.tick > MUSIC_LASTS || (n.by.get() == a && !n.machine) || (n.machine && a->genus != 3))
			continue;
		const float dx = std::fabs(across(a, middleX(a), n.x)) / HEARS_X, dy = std::fabs(a->y + a->getHeight() / 2.0f - n.y) / HEARS_Y;
		if (dx >= 1 || dy >= 1)
			continue;
		const float loud = (n.machine ? 0.4f : 1.0f) * (1.0f - 0.6f * std::max(dx, dy));
		if (loud >= most)
			most = loud, hand = n.hand;
	}
	return most;
}

// one it might have a slow dance with, close by: its mate, or one it is drawn to
bool drawn(oldCreature* c, Agent* a, oldCreature* o, Agent* b) {
	if (!c || !o || (int)c->getStage() < 3 || (int)o->getStage() < 3 || c->isFemale() == o->isFemale() || !Interbreeding::mayPair(a, b))
		return false;
	const std::string them = monikerOf(o);
	const Bond* bond = Relationships::bondOf(c, them);
	return bond && !bond->enemy && bond->fear < 0.3f && (bond->mate ? bond->affinity > 0 : bond->affinity > 0.4f) && !closeKin(monikerOf(c), them);
}

struct Sight { // what it makes of those about it
	Scene scene;
	Agent* partner = nullptr;
	int seen = -1;
	News news;
};
Sight look(Agent* a, oldCreature* c) {
	Sight s;
	s.scene.music = musicFor(a, s.scene.handPlays);
	s.scene.handBond = c->handBond.affinity + 0.5f * c->handBond.recent;
	s.scene.evening = world.timeofday >= 3;
	float most = 0;
	for (auto& d : s_dancers) {
		Agent* b = d.who.get();
		if (!b || b == a || d.dance == TAP || !near(a, b))
			continue;
		oldCreature* o = creatureOf(b);
		const Bond* bond = o ? Relationships::bondOf(c, monikerOf(o)) : nullptr;
		const float liked = bond ? std::clamp(0.4f + bond->affinity - bond->fear, 0.0f, 1.2f) : 0.4f;
		s.scene.others += liked;
		if (everyday(d.dance) && liked > most)
			most = liked, s.seen = d.dance;
	}
	if (auto it = s_news.find(a->getUNID()); it != s_news.end() && world.tickcount - it->second.tick < NEWS_LASTS)
		s.news = it->second, s.scene.news = it->second.amount;
	s.scene.rain = Weather::on() && Weather::rainingNow() > 0.3f && Weather::openSky(middleX(a), a->y);
	s.scene.rainLover = Quirks::has(c, Quirks::RAIN_LOVER);
	float least = 90;
	for (Agent* b : world.creaturesNow())
		if (b && b != a && !b->isDying() && near(a, b, least, 24) && drawn(c, a, creatureOf(b), b))
			least = std::fabs(across(a, middleX(a), middleX(b))), s.partner = b;
	s.scene.courting = s.partner != nullptr;
	return s;
}

void end(size_t i, const char* why) {
	const Dancer d = s_dancers[i];
	s_dancers.erase(s_dancers.begin() + (std::ptrdiff_t)i);
	Agent* a = d.who.get();
	if (Dancer* other = dancerOf(d.with.get()); other && other->with.get() == a)
		other->until = std::min(other->until, world.tickcount), other->with.clear();
	if (d.line)
		for (auto& o : s_dancers)
			if (o.line == d.line && o.place > d.place)
				o.place--;
	if (!a)
		return;
	if (auto* sk = bodyOf(a))
		sk->setDancing(false);
	// (to music it is soon up again; else not for some minutes)
	s_rest[a->getUNID()] = world.tickcount + (d.toMusic ? 60u + rand_uint32(0, 120) : d.dance == TAP ? 100u + rand_uint32(0, 200) : 900u + rand_uint32(0, 1500));
	if (d.seconds >= 8 && d.dance != TAP)
		s_slept[a->getUNID()] = world.tickcount + SLEEPS_WELL;
	if (watching())
		fmt::print("* DANCING t{} {} ends {} ({}), after {} ticks\n", world.tickcount, monikerOf(creatureOf(a)), steps(d.dance).key, why, world.tickcount - d.start);
}

unsigned int lasts(int dance) {
	const unsigned int once = (unsigned int)steps(dance).length;
	switch (dance) {
		case JUMP_FOR_JOY: return 2 * once;
		case TAP: return (4 + rand_uint32(0, 6)) * once;
		case SLOW_DANCE: return (4 + rand_uint32(0, 4)) * once;
		case CONGA: return 12 * once;
		case BOP: return (6 + rand_uint32(0, 8)) * once;
		default: return (4 + rand_uint32(0, 4)) * once;
	}
}

Dancer& begin(Agent* a, int dance, const char* why, unsigned int ticks = 0) {
	auto* sk = bodyOf(a);
	Dancer d;
	d.who = AgentRef(a);
	d.dance = dance;
	d.why = why;
	d.start = world.tickcount;
	d.until = world.tickcount + (ticks ? ticks : lasts(dance));
	d.east = sk->facesSide() ? sk->facesEast() : rand_bool();
	d.at = sk->feetMiddle();
	a->stopScript();
	sk->setDancing(true);
	if (watching())
		fmt::print("* DANCING t{} {} begins {} ({}) at {:.0f},{:.0f}\n", world.tickcount, monikerOf(creatureOf(a)), steps(dance).key, why, middleX(a), feetY(a));
	if (dance != TAP)
		Achievements::note("shall_we_dance", monikerOf(creatureOf(a)));
	s_dancers.push_back(d);
	return s_dancers.back();
}

void beginPair(Agent* a, Agent* b, const char* why, unsigned int ticks = 0) {
	const unsigned int t = ticks ? ticks : lasts(SLOW_DANCE);
	const float apart = across(a, bodyOf(a)->feetMiddle(), bodyOf(b)->feetMiddle());
	const bool east = apart > 0;
	const float in = (std::fabs(apart) - ARMS_LENGTH) / 2; // (each comes half of the way, or gives half)
	for (auto [x, y, e] : {std::tuple(a, b, east), std::tuple(b, a, !east)}) {
		if (dancerOf(x))
			stop(x, "a slow dance");
		Dancer& d = begin(x, SLOW_DANCE, why, t);
		d.with = AgentRef(y);
		d.east = e;
		d.leads = x == a;
		d.at += (e ? 1.0f : -1.0f) * std::clamp(in, -20.0f, 30.0f);
	}
	Achievements::note("may_i_have_this_dance", monikerOf(creatureOf(a)));
}

// Two already dancing beside each other, drawn to each other, of an evening.
void maybeSlow() {
	if (world.timeofday < 3)
		return;
	for (auto& d : s_dancers) {
		Agent* a = d.who.get();
		if (!a || d.forced || d.line || !everyday(d.dance) || d.seconds < 4 || rand_float(0, 1) > 0.06f)
			continue;
		for (auto& o : s_dancers)
			if (Agent* b = o.who.get(); b && b != a && !o.forced && !o.line && everyday(o.dance) && near(a, b, 90, 24) && drawn(creatureOf(a), a, creatureOf(b), b) && drawn(creatureOf(b), b, creatureOf(a), a)) {
				beginPair(a, b, "drawn to each other");
				return;
			}
	}
}

// ---- the conga ----

// Three or more dancing near each other may make a line: the one at an end,
// with clear floor before it, leads the rest.
void maybeConga() {
	for (auto& first : s_dancers) {
		if (first.line || first.forced || !everyday(first.dance) || first.seconds < 4)
			continue;
		Agent* a = first.who.get();
		oldCreature* c = a ? creatureOf(a) : nullptr;
		if (!c || rand_float(0, 1) > 0.06f * std::exp(0.4f * c->temperament.z[SOCIABILITY]))
			continue;
		std::vector<Dancer*> all;
		for (auto& d : s_dancers)
			if (Agent* b = d.who.get(); b && !d.line && !d.forced && everyday(d.dance) && near(a, b, NEAR_X, 24))
				all.push_back(&d);
		if (all.size() < 3)
			continue;
		std::sort(all.begin(), all.end(), [&](Dancer* p, Dancer* q) { return across(a, p->at, q->at) > 0; });
		for (bool east : {rand_bool(), true, false}) {
			Agent* head = (east ? all.back() : all.front())->who.get();
			if (bodyOf(head)->hazardAhead(east, 60))
				continue;
			const int line = ++s_line;
			const unsigned int until = world.tickcount + lasts(CONGA);
			if (east)
				std::reverse(all.begin(), all.end());
			for (size_t k = 0; k < all.size(); k++) {
				Dancer& d = *all[k];
				d.dance = CONGA, d.line = line, d.place = k, d.east = east, d.key = -1;
				d.until = until;
			}
			if (watching())
				fmt::print("* DANCING t{} a conga of {} led by {} {}\n", world.tickcount, all.size(), monikerOf(creatureOf(head)), east ? "east" : "west");
			return;
		}
	}
}

size_t lineLength(int line) {
	return (size_t)std::count_if(s_dancers.begin(), s_dancers.end(), [&](const Dancer& d) { return d.line == line; });
}
Dancer* inLine(int line, size_t place) {
	for (auto& d : s_dancers)
		if (d.line == line && d.place == place)
			return &d;
	return nullptr;
}
void joinLine(Agent* a, Dancer& someone) {
	const int line = someone.line;
	const size_t place = lineLength(line);
	const unsigned int until = someone.until;
	const bool east = someone.east, music = someone.toMusic;
	Dancer& d = begin(a, CONGA, "joins the line");
	d.line = line, d.place = place, d.east = east, d.until = until, d.toMusic = music;
	if (place + 1 >= 5)
		Achievements::note("conga_line", monikerOf(creatureOf(a)));
}
// where one in a line steps to
float congaStep(Dancer& d, float step) {
	Agent* a = d.who.get();
	auto* sk = bodyOf(a);
	const float s = d.east ? 1.0f : -1.0f;
	if (d.place == 0) {
		// (at the end of its floor, or a wall: all turn, and the last leads)
		if (sk->hazardAhead(d.east, 60) || std::fabs(across(a, sk->feetMiddle(), d.at)) > 12) {
			const size_t n = lineLength(d.line);
			for (auto& o : s_dancers)
				if (o.line == d.line)
					o.place = n - 1 - o.place, o.east = !o.east, o.at = bodyOf(o.who.get()) ? bodyOf(o.who.get())->feetMiddle() : o.at;
			return d.at;
		}
		Dancer* next = inLine(d.line, 1);
		const float gap = next ? across(a, next->at, d.at) * s : 0;
		return gap > IN_LINE + 30 ? d.at : d.at + s * step; // (it waits for the others)
	}
	Dancer* ahead = inLine(d.line, d.place - 1);
	if (!ahead)
		return d.at;
	const float to = across(a, d.at, ahead->at - s * IN_LINE);
	if (sk->hazardAhead(to > 0, 60) && std::fabs(to) > 4)
		return d.at;
	return d.at + std::clamp(to, -1.4f * step, 1.4f * step);
}

// ---- what it does ----

void because(oldCreature* c, int need, Agent* by, float weight) { // (why it feels so, when asked: Reasons.h)
	Reasons::Cause cause;
	cause.who = monikerOf(creatureOf(by));
	cause.kind = Language::kindOfWord(52 + std::clamp((int)by->genus, 1, 3) - 1); // ("norn", "grendel", "ettin")
	cause.verb = NewVerbs::DANCE;
	cause.tick = std::max(1u, world.tickcount);
	cause.weight = weight;
	Reasons::note(c, need, cause);
}

// a second of it, for the one dancing and those about it
void second(Dancer& d) {
	Agent* a = d.who.get();
	oldCreature* c = creatureOf(a);
	const std::string me = monikerOf(c);
	d.seconds += 1;
	if (d.dance == TAP) {
		c->subChemical(BORED, 1);
		return;
	}
	Known& known = knownBy(me);
	const float skill = known[(size_t)d.dance];
	practise(known, d.dance, 1);
	if (skill < 0.75f && known[(size_t)d.dance] >= 0.75f)
		Achievements::note("fleet_of_foot", me);
	c->subChemical(BORED, 4);
	c->subChemical(STRESS, 3);
	c->subChemical(COLD, 2);
	const bool gentle = d.dance == SLOW_DANCE;
	c->addChemical(TIRED, gentle ? 1 : 2);
	if ((int)d.seconds % (gentle ? 4 : 2) == 0)
		c->addChemical(HUNGER, 1);
	bool company = false;
	size_t together = 1;
	for (Agent* b : std::vector<Agent*>(world.creaturesNow())) {
		if (!b || b == a || b->isDying() || !near(a, b))
			continue;
		oldCreature* o = creatureOf(b);
		if (!o || !o->isAlive() || o->isAsleep() || o->isUnconscious() || Experiments::frozen(b))
			continue;
		const std::string them = monikerOf(o);
		const Dancer* other = dancerOf(b);
		if (other && other->dance != TAP) {
			// dancing together: closer, the slow dancers most
			company = true;
			together++;
			const bool pair = d.with.get() == b, line = d.line && other->line == d.line;
			if (d.with && !pair)
				continue; // (they have eyes only for each other)
			if (Relationships::dancedTogether(c, them, pair ? 0.012f : line ? 0.006f : 0.004f))
				Achievements::note("kiss_and_make_up", me);
			continue;
		}
		// watching
		const Temperament& t = o->temperament;
		const Bond* bond = Relationships::bondOf(o, me);
		Known& theirs = knownBy(them);
		watch(theirs, d.dance, 1, (int)o->getStage());
		if (d.dance == STOMP && a->genus == 2 && b->genus == 1) {
			// (one who grew up with it, or likes this one, minds it little)
			const float used = std::clamp(4 * theirs[STOMP], 0.0f, 1.0f), fond = bond ? std::clamp(bond->affinity, 0.0f, 1.0f) : 0.0f;
			const float scare = 5 * (1 - used) * (1 - fond) * t.factor(BOLDNESS, -0.3f);
			if (scare >= 1) {
				o->addChemical(FEAR, (unsigned char)std::min(12.0f, scare));
				because(o, 9, a, 0.3f);
				continue;
			}
		}
		const float anger = o->getDrive(11) / 255.0f, weary = std::max(o->getDrive(5), o->getDrive(6)) / 255.0f;
		if (t.z[TEMPER] > 0.5f && (anger > 0.35f || weary > 0.6f || Quirks::has(o, Quirks::GRUMBLER))) {
			if ((int)d.seconds % 2 == 0) {
				o->addChemical(ANGER, 4);
				because(o, 11, a, 0.25f);
				Relationships::minded(o, me, 0.004f, "danced when I was cross");
			}
			continue;
		}
		if (d.with && !d.jealousSeen && bond && bond->mate && d.with.get() != b) {
			// its mate, in somebody else's arms
			d.jealousSeen = true;
			o->addChemical(ANGER, 50);
			o->addChemical(LONELY, 40);
			because(o, 11, a, 0.6f);
			if (oldCreature* rival = creatureOf(d.with.get()))
				Relationships::minded(o, monikerOf(rival), 0.15f, "danced with my mate");
			Relationships::minded(o, me, 0.05f, "danced with somebody else");
			if (watching())
				fmt::print("* DANCING t{} {} is jealous of {}\n", world.tickcount, them, me);
			continue;
		}
		o->subChemical(BORED, 1);
		if ((int)d.seconds % 2 == 0)
			o->subChemical(LONELY, 1);
		if (skill > 0.4f && (int)d.seconds % 2 == 0 && c->isFemale() != o->isFemale() && (int)c->getStage() >= 3 && (int)o->getStage() >= 3 && Interbreeding::mayPair(a, b) && !closeKin(me, them)) {
			o->addChemical(SEX, 1);
			Relationships::dancedTogether(o, me, 0.004f * skill, true);
		}
	}
	if (company)
		c->subChemical(LONELY, d.with ? 3 : 2);
	if (together >= 5)
		Achievements::note("full_floor", me);
	if (d.dance == STOMP && a->genus == 1)
		Achievements::note("monster_mash", me);
	if (d.dance == RAIN_DANCE)
		Achievements::note("singing_in_the_rain", me);
	if (d.toMusic && d.seconds == 5)
		if (bool hand = false; musicFor(a, hand) > 0 && hand)
			Achievements::note("strike_up_the_band", me);
	// the dance its mother or father loves, learned by watching and doing
	if (everyday(d.dance) && (int)c->getStage() >= 3 && d.seconds == 3 && world.history && world.history->hasMoniker(me) && ownDance(me, a->genus) != d.dance && favouriteFor(me, a->genus) == d.dance) {
		const monikerData& m = world.history->getMoniker(me);
		for (const std::string& p : {m.mother, m.father})
			if (!p.empty() && world.history->hasMoniker(p) && favouriteFor(p, world.history->getMoniker(p).genus) == d.dance)
				Achievements::note("family_tradition", me);
	}
	// "dance!", now and then
	if (rand_float(0, 1) < 0.05f && !c->isAsleep())
		creatureSays(a, (int)c->getStage(), phraseFor("doing", a, c));
}

// ---- each tick ----

// The slow dance: hands together in each pose, a step nearer or back if
// they do not reach.
void joinHands(Dancer& d, SkeletalCreature* as, SkeletalCreature* bs, Dancer& other) {
	HandSwing::Hand ha[HandSwing::ARMS], hb[HandSwing::ARMS];
	if (!as->armHands(false, ha) || !bs->armHands(false, hb))
		return;
	const float mid = middleX(as);
	for (int k = 0; k < HandSwing::ARMS; k++)
		ha[k].forward = across(as, mid, ha[k].forward), hb[k].forward = across(as, mid, hb[k].forward);
	const float height = std::max(feetY(as) - as->getHeight() * 0.45f, feetY(bs) - bs->getHeight() * 0.45f);
	int x = d.armA, y = d.armB;
	const float apart = HandSwing::meetFacing(ha, hb, height, x, y);
	if (apart > 4 && d.tries < 8)
		if (const float by = HandSwing::stepToMeet(ha, hb, height); std::fabs(by) >= 2)
			d.tries++, d.at -= by / 2, other.at += by / 2;
	const bool meet = apart <= 9 && x >= 0 && y >= 0;
	d.armA = meet ? x : -1, d.armB = meet ? y : -1;
	as->setArm(meet, false, std::max(0, x));
	bs->setArm(meet, false, std::max(0, y));
}

void step(Dancer& d) {
	Agent* a = d.who.get();
	auto* sk = bodyOf(a);
	oldCreature* c = creatureOf(a);
	const Steps& s = steps(d.dance);
	float skill = 1;
	if (d.dance < DANCES)
		if (auto it = s_known.find(monikerOf(c)); it != s_known.end())
			skill = it->second[(size_t)d.dance];
		else
			skill = 0;
	// (two in each other's arms, or in a line, keep each other in time; and
	// a jump begins when it does)
	const unsigned int clock = d.dance == JUMP_FOR_JOY ? world.tickcount - d.start : world.tickcount + (unsigned int)s.length * 4 - (d.with || d.line ? 0u : (unsigned int)late((int)c->getStage(), skill));
	const int key = keyAt(d.dance, clock);
	if (s.eyesShut)
		sk->shutEyes(2);
	sk->setFacialExpression((unsigned int)s.face);
	if (key == d.key)
		return;
	d.key = key;
	const Key& k = s.keys[(size_t)key];
	if (k.forward > 0 && d.line)
		d.at = congaStep(d, k.forward);
	sk->danceTo(poseFor(k, d.east), (float)k.over, d.at);
	if (k.leap)
		sk->leap((float)k.leap, k.air);
	if (k.thump)
		Noise::stir(a, a, 0.3f, "a stomp");
	else if (k.leap || (d.dance == HIGH_KICKS && key % 2 == 1))
		Noise::stir(a, a, 0.1f, "a dance");
}

void tickDancer(size_t i) {
	Dancer& d = s_dancers[i];
	Agent* a = d.who.get();
	if (!a || !able(a))
		return end(i, a ? unable(a) : "gone");
	if (a->falling)
		return end(i, "a fall");
	oldCreature* c = creatureOf(a);
	if (!d.forced && world.tickcount % 5 == 0) {
		if (const Mood m = moodOf(a, c); fit(m) < STOPS)
			return end(i, "it has had enough");
		if (bool hand = false; musicFor(a, hand) >= 0.4f) {
			d.toMusic = true;
			if (d.until - world.tickcount < 30 && world.tickcount - d.start < 900)
				d.until = world.tickcount + 30; // (as long as the music plays, or a minute and a half)
		}
	}
	// (to the end of a turn of it, not in the middle)
	if (world.tickcount >= d.until && (d.key <= 0 || d.dance == SLOW_DANCE))
		return end(i, "danced enough");
	if (std::fabs(across(a, bodyOf(a)->feetMiddle(), d.at)) > 60)
		return end(i, "moved away");
	if (d.dance == SLOW_DANCE && !d.with)
		return end(i, "no partner");
	step(d);
	if ((world.tickcount - d.start) % 10 == 9)
		second(d);
}

// Whoever may want to dance, looked at once a second each.
void scan() {
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		if (!a || (world.tickcount + (unsigned int)a->getUNID()) % 10 != 0)
			continue;
		const int id = a->getUNID();
		oldCreature* c = creatureOf(a);
		if (!c || !c->isAlive())
			continue;
		if (auto it = s_slept.find(id); it != s_slept.end()) {
			if (world.tickcount > it->second)
				s_slept.erase(it);
			else if (c->isAsleep()) // (they sleep well after it)
				c->subChemical(TIRED, 1), c->subChemical(SLEEPY, 1), c->subChemical(STRESS, 1);
		}
		const bool news = s_news.count(id) != 0;
		if (!news)
			if (auto it = s_rest.find(id); it != s_rest.end() && world.tickcount < it->second)
				continue;
		if (!ready(a))
			continue;
		const Mood m = moodOf(a, c);
		if (m.love <= 0 || fit(m) < 0.5f)
			continue;
		const Sight s = look(a, c);
		const float w = wish(m, s.scene);
		if (w < 0.4f && busy(a))
			continue;
		if (rand_float(0, 1) >= chance(w))
			continue;
		const std::string me = monikerOf(c);
		if (me.empty())
			continue;
		if (rand_float(0, 1) < shy(m, s.scene)) {
			begin(a, TAP, "too shy to dance");
			continue;
		}
		// (a line going by: in at the end of it)
		Dancer* line = nullptr;
		for (auto& d : s_dancers)
			if (d.line && d.who && near(a, d.who.get(), 150, 24) && !s.scene.news)
				line = &d;
		if (line) {
			joinLine(a, *line);
			continue;
		}
		Choice ch;
		ch.genus = a->genus;
		ch.news = s.scene.news > 0;
		ch.rain = s.scene.rain && !s.scene.music && s.seen < 0;
		ch.seen = s.seen;
		ch.favourite = favouriteFor(me, a->genus);
		oldCreature* pc = s.partner ? creatureOf(s.partner) : nullptr;
		ch.romance = pc && s.scene.evening && ready(s.partner) && drawn(pc, s.partner, c, a) && fit(moodOf(s.partner, pc)) >= 0.5f;
		ch.shows = (s.partner || Quirks::has(c, Quirks::SHOW_OFF)) && rand_bool();
		const int dance = choose(ch);
		const char* why = ch.news ? s.news.what : ch.romance || (s.partner && ch.shows) ? "courting" : s.scene.music > 0 ? (s.scene.handPlays ? "the hand's music" : "music") : s.seen >= 0 ? "others are" : ch.rain ? "the rain" : m.boredom > 0.5f ? "nothing else to do" : "it likes to";
		s_news.erase(id);
		if (dance == SLOW_DANCE)
			beginPair(a, s.partner, why);
		else
			begin(a, dance, why).toMusic = s.scene.music >= 0.4f;
	}
	if (world.tickcount % 10 == 0)
		maybeConga(), maybeSlow();
}

void forget() { // (those long past)
	for (auto* m : {&s_rest, &s_grief, &s_slept})
		for (auto it = m->begin(); it != m->end();)
			it = world.tickcount > it->second ? m->erase(it) : std::next(it);
	for (auto it = s_news.begin(); it != s_news.end();)
		it = world.tickcount - it->second.tick > NEWS_LASTS ? s_news.erase(it) : std::next(it);
	while (!s_notes.empty() && world.tickcount - s_notes.front().tick > MUSIC_LASTS)
		s_notes.pop_front();
}

} // namespace

bool on() {
	static const bool off = devenv("OPENC2E_NO_DANCING") != nullptr;
	if (s_on < 0)
		s_on = readPlayerSetting("dancing") != "0"; // (on unless unticked)
	return !off && engine.version == 2 && s_on;
}

void setOn(bool to) {
	writePlayerSetting("dancing", to ? "1" : "0");
	s_on = to;
	if (!to)
		for (size_t i = s_dancers.size(); i-- > 0;)
			end(i, "switched off");
}

bool isDancing(const Agent* a) {
	return !s_dancers.empty() && dancerOf(a);
}

int danceOf(const Agent* a) {
	const Dancer* d = s_dancers.empty() ? nullptr : dancerOf(a);
	return d ? d->dance : -1;
}

bool make(Agent* a, int dance, Agent* with, unsigned int ticks) {
	if (engine.version != 2 || !a || dance < 0 || dance >= ALL || !able(a) || a->falling)
		return false;
	stop(a, "another dance");
	if (dance == SLOW_DANCE) {
		if (!with || with == a || !able(with) || with->falling)
			return false;
		beginPair(a, with, "made to", ticks);
		for (Agent* x : {a, with})
			dancerOf(x)->forced = true;
		return true;
	}
	if (dance == CONGA) { // (behind one already in a line, or the first of one)
		if (Dancer* line = dancerOf(with); line && line->line)
			joinLine(a, *line);
		else
			begin(a, CONGA, "made to", ticks).line = ++s_line;
		dancerOf(a)->forced = true;
		return true;
	}
	begin(a, dance, "made to", ticks).forced = true;
	return true;
}

void stop(Agent* a, const char* why) {
	for (size_t i = s_dancers.size(); i-- > 0;)
		if (i < s_dancers.size() && s_dancers[i].who.get() == a)
			end(i, why);
}

bool asked(Agent* a, oldCreature* c) {
	if (!on() || !a || !c)
		return false;
	if (dancerOf(a)) {
		Dancer* d = dancerOf(a);
		d->until = std::max(d->until, world.tickcount + 60);
		return true;
	}
	if (!able(a) || a->falling)
		return false;
	const Mood m = moodOf(a, c);
	const float heeds = Kinds::off() ? 1.0f : 1.0f - std::min(1.0f, Nature::way(c, Nature::HAND_DEAF));
	// (most will, for one they like or do not know)
	const float will = heeds * fit(m) * std::min(1.0f, m.love) * std::clamp(0.75f + 0.5f * c->handBond.affinity, 0.1f, 1.0f);
	if (rand_float(0, 1) >= will)
		return false;
	if (a->carrying)
		return false;
	const std::string me = monikerOf(c);
	begin(a, favouriteFor(me, a->genus), "asked to");
	Achievements::note("by_request", me);
	return true;
}

void heard(Agent* from, Agent* by, const std::string& sound) {
	if (!from || sound.empty() || !on())
		return;
	Note n;
	n.machine = !Quirks::isInstrument(from);
	if (n.machine && !Quirks::isMachine(from))
		return;
	n.x = from->x + from->getWidth() / 2.0f, n.y = from->y + from->getHeight() / 2.0f;
	n.tick = world.tickcount;
	n.by = AgentRef(by);
	if (watching() && !n.machine)
		fmt::print("* DANCING t{} music at {:.0f},{:.0f}\n", world.tickcount, n.x, n.y);
	n.hand = by && by == (Agent*)world.hand() && !n.machine;
	s_notes.push_back(n);
	while (s_notes.size() > 24)
		s_notes.pop_front();
}

void goodNews(oldCreature* c, float amount, const char* what) {
	if (!c || !on() || !c->getAgent())
		return;
	News& n = s_news[c->getAgent()->getUNID()];
	if (world.tickcount - n.tick > NEWS_LASTS || amount > n.amount)
		n = {amount, world.tickcount, what};
	if (watching())
		fmt::print("* DANCING t{} good news for {}: {} ({:.2f})\n", world.tickcount, monikerOf(c), what, amount);
}

void hatched(const std::string& moniker) {
	if (on() && engine.version == 2 && !moniker.empty())
		s_hatched.push_back({moniker, world.tickcount + 20});
}

static void tellParents(const std::string& moniker) {
	if (!world.history->hasMoniker(moniker))
		return;
	const monikerData& m = world.history->getMoniker(moniker);
	Agent* baby = m.owner.lock().get();
	for (const std::string& p : {m.mother, m.father})
		if (!p.empty() && world.history->hasMoniker(p))
			if (Agent* a = world.history->getMoniker(p).owner.lock().get(); a && baby && near(a, baby, 500, 200))
				goodNews(creatureOf(a), 0.9f, "a child hatched");
}

void died(oldCreature* c) {
	const std::string who = monikerOf(c);
	if (!on() || who.empty() || !c->getAgent())
		return;
	for (Agent* a : world.creaturesNow()) {
		oldCreature* o = a && a != c->getAgent() && !a->isDying() ? creatureOf(a) : nullptr;
		const Bond* b = o ? Relationships::bondOf(o, who) : nullptr;
		if (b && !b->enemy && (b->mate || b->affinity > 0.5f))
			s_grief[a->getUNID()] = world.tickcount + GRIEF;
	}
}

std::string about(const std::string& moniker) {
	if (!on() || moniker.empty() || !world.history || !world.history->hasMoniker(moniker))
		return "";
	const int genus = world.history->getMoniker(moniker).genus, f = favouriteFor(moniker, genus);
	auto it = s_known.find(moniker);
	const float skill = it == s_known.end() ? 0 : it->second[(size_t)f];
	static const char* const says[DANCES] = {"Favourite dance: the bop.", "Favourite dance: the high kicks.", "Favourite dance: the twirl.", "", "", "", "Favourite dance: the stomp.", "Favourite dance: the clockwork.", ""};
	std::string s = says[f];
	if (skill >= 0.75f)
		s += " A wonderful dancer.";
	else if (skill >= 0.4f)
		s += " Dances it well.";
	return s;
}

void reset() {
	for (auto& d : s_dancers)
		if (auto* sk = bodyOf(d.who.get()))
			sk->setDancing(false);
	s_dancers.clear();
	s_notes.clear();
	s_news.clear();
	s_hatched.clear();
	s_rest.clear();
	s_grief.clear();
	s_slept.clear();
	s_known.clear();
	s_on = -1;
}

void tick() {
	if (engine.version != 2 || !world.history)
		return;
	for (size_t i = s_dancers.size(); i-- > 0;)
		if (i < s_dancers.size())
			tickDancer(i);
	// (once both have taken the pose)
	for (auto& d : s_dancers)
		if (d.leads && d.with)
			if (Dancer* o = dancerOf(d.with.get()); o && d.who && d.key == o->key && d.key >= 0 && world.tickcount % 3 == 0)
				joinHands(d, bodyOf(d.who.get()), bodyOf(o->who.get()), *o);
	if (on())
		scan();
	for (size_t i = s_hatched.size(); i-- > 0;)
		if (world.tickcount >= s_hatched[i].second) {
			tellParents(s_hatched[i].first);
			s_hatched.erase(s_hatched.begin() + (std::ptrdiff_t)i);
		}
	if (world.tickcount % 100 == 0)
		forget();
}

void save(std::ostream& out) {
	for (auto& [m, k] : s_known) {
		if (std::none_of(k.begin(), k.end(), [](float v) { return v >= 0.01f; }))
			continue;
		out << "dance " << m;
		for (float v : k)
			out << fmt::format(" {:.3f}", v);
		out << "\n";
	}
}

bool readLine(const std::string& key, std::istringstream& line) {
	if (key != "dance")
		return false;
	std::string m;
	if (!(line >> m))
		return true;
	Known k{};
	for (float& v : k)
		if (float x; line >> x)
			v = std::clamp(x, 0.0f, 1.0f);
	s_known[m] = k;
	return true;
}

std::string describe(const Agent* a) {
	oldCreature* c = creatureOf(const_cast<Agent*>(a));
	if (!c)
		return "no such creature";
	Agent* it = const_cast<Agent*>(a);
	const std::string me = monikerOf(c);
	const Mood m = moodOf(it, c);
	const Sight s = look(it, c);
	if (const char* why = unable(it))
		return fmt::format("{}: {}", me, why);
	std::string out = fmt::format("{}: love {:.2f} fit {:.2f} wish {:.2f} (music {:.2f}{}, others {:.2f}, news {:.2f}, rain {}, courting {}) favourite {} knows", me, m.love, fit(m), wish(m, s.scene), s.scene.music, s.scene.handPlays ? " by the hand" : "",
		s.scene.others, s.scene.news, s.scene.rain, s.scene.courting, steps(favouriteFor(me, a->genus)).key);
	if (auto k = s_known.find(me); k != s_known.end())
		for (int d = 0; d < DANCES; d++)
			out += fmt::format(" {} {:.2f}", steps(d).key, k->second[(size_t)d]);
	if (auto r = s_rest.find(it->getUNID()); r != s_rest.end() && world.tickcount < r->second)
		out += fmt::format("; resting {} ticks", r->second - world.tickcount);
	if (!dancerOf(a))
		out += ready(it) ? busy(it) ? "; busy" : "; free" : "; no room";
	if (const Dancer* d = dancerOf(a))
		out += fmt::format("; dancing {} ({}) for {:.0f} s{}", steps(d->dance).key, d->why, d->seconds, d->with ? fmt::format(", hands {}", d->armA >= 0 || d->armB >= 0 ? "held" : "not held") : "");
	return out;
}

} // namespace Dancing
