/*
 *  HandHolding.cpp
 *  openc2e (Zeetures)
 *
 *  Holding hands: see HandHolding.h.
 */

#include "creatures/Quirks.h"
#include "caosScript.h"
#include "caosVM.h"
#include "HandHolding.h"

#include "Achievements.h"
#include "Agent.h"
#include "AgentHelpers.h"
#include "CreatureMind.h"
#include "CreatureSpeech.h" // readPlayerSetting
#include "Dancing.h"
#include "Engine.h"
#include "Experiments.h"
#include "HandSwing.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Relationships.h"
#include "SkeletalCreature.h"
#include "TestCreatures.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "historyManager.h"
#include "oldCreature.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <deque>
#include <map>
#include <vector>

namespace HandHolding {

// ---- the rules ----------------------------------------------------------------

float willing(const Mood& m) {
	float w = 0.72f;
	w += 0.30f * std::clamp(m.bond, -1.0f, 1.0f);
	w += 0.05f * m.sociability + 0.03f * m.boldness - 0.05f * m.temper;
	if (m.stage <= 1) // (the young are used to being led about)
		w += 0.10f;
	if (m.stage == 2) // (adolescents less so)
		w -= 0.08f;
	// how it feels: only strong feelings count, the stronger the more
	auto strong = [](float v) { return std::clamp((v - 0.35f) / 0.65f, 0.0f, 1.0f); };
	w -= 0.55f * strong(m.fear) * (m.bond > 0.3f ? 0.4f : 1.0f); // (a frightened one holds on to a friend)
	w -= 0.55f * strong(m.anger) + 0.40f * strong(m.pain) + 0.35f * strong(m.tired) + 0.45f * strong(m.sleepy) + 0.20f * strong(m.crowded);
	w -= (m.toFood ? -0.15f : 0.30f) * strong(m.hunger);
	w += 0.15f * strong(m.lonely) + 0.12f * strong(m.boredom);
	return std::clamp(w, 0.0f, 1.0f);
}

float balkChance(float will) {
	const float un = 1.0f - std::clamp(will, 0.0f, 1.0f);
	return 0.1f * un * un;
}

Why whyFor(const Errand& e, bool parent) {
	if (e.afraid)
		return Why::AFRAID;
	if (e.toThing && e.novelty > 0.5f)
		return Why::CURIOUS;
	if (e.toThing && e.liked > 0.05f && parent)
		return Why::SHOWING;
	return e.trip ? Why::TRIP : Why::COMPANY;
}

float reachChance(Why why, bool parent, float sociability) {
	const float most = why == Why::AFRAID ? 0.6f : why == Why::SHOWING ? 0.5f : why == Why::CURIOUS ? 0.3f : why == Why::TRIP ? 0.25f : 0.1f;
	// (a parent minds its young whatever its nature)
	return parent ? std::max(most, 0.25f) : std::clamp(most * std::exp(0.3f * sociability), 0.0f, 1.0f);
}

const char* nameOf(Why why) {
	switch (why) {
		case Why::SHOWING: return "to show them something it likes";
		case Why::TRIP: return "to bring them along";
		case Why::CURIOUS: return "to look at something new";
		case Why::AFRAID: return "to get them away";
		default: return "for company";
	}
}

// ---- the holds ------------------------------------------------------------------

namespace {

constexpr float HURTS = 100.0f; // a fall from higher hurts (SkeletalCreature::landed)
constexpr float IN_PLACE = 9.0f; // this near its place beside the other, it is in it
constexpr float MEETS = 8.0f; // hands no further apart than this hold
constexpr unsigned int THINKS = 5; // ticks between its decisions (half a second)
constexpr unsigned int SCANS = 10; // ... and between looks for a hand to take

// The two walks put together, for the way they go now
struct Together {
	unsigned int gaitF = 0, gaitL = 0;
	bool east = true;
	unsigned int walk = 0; // the walk the one led takes: gaitF, or the usual one if their hands meet better so
	HandSwing::Plan plan;
};

struct Hold {
	AgentRef follower, leader;
	bool parent = false;
	Why why = Why::COMPANY;
	AgentRef thing; // what the one in front was going to when they set off
	unsigned int start = 0, thinkAt = 0, idleSince = 0, farSince = 0;
	float will = 1;
	std::deque<Together> plans; // (a few at a time: stairs and turns bring the last ones back)
	bool inStep = false; // hand in hand, and walking
	int beat = 0; // ... where in the plan
	int beatsLeft = 0; // ... and how many of the led one's own steps are still to come before the leader's next
	unsigned int leaderSteps = 0, steppedAt = 0, every = 2; // the leader's walk: its steps, the last, and how often
	float neckFrom = 0, neckTo = 0; // ... and where that step brought it
	float stepTicks = 2; // ... and how long it is drawn taking
	float gap = 17; // how far back the one led is
	bool east = true; // the way the leader last went
	int armF = -1, armL = -1; // the arms held now (-1: none)
	unsigned int planeWas = 0, planeNow = 0; // the led one's place in the drawing order
	int inHand = 0; // steps taken hand in hand
};

std::vector<Hold> s_holds; // (few at a time)

// Two who mate, face to face
struct Pair {
	AgentRef a, b; // a: the one kissing
	unsigned int start = 0, kissedAt = 0; // kissedAt: when the kiss was over (0: not yet)
	unsigned int stays = 0; // ticks after that
	float painA = 0, painB = 0; // at the start
	int armA = -1, armB = -1;
	int stepsLeft = 0, tries = 0; // (b steps nearer, or back, till their hands meet)
	float stepBy = 0;
	bool back = false; // (the kiss over, it has stepped back to arm's length)
	unsigned int stepAt = 0;
};
std::vector<Pair> s_pairs;
std::vector<std::pair<AgentRef, AgentRef>> s_mated; // this tick
std::vector<AgentRef> s_tucked; // kissing, a hand kept out of the way
std::map<std::pair<int, int>, unsigned int> s_close; // by UNIDs (the lower first): just mated, and fond: likelier to walk off together until then
std::map<int, unsigned int> s_restUntil; // by UNID: not taking or giving a hand before

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_HOLDING") != nullptr;
	return w;
}

SkeletalCreature* bodyOf(Agent* a) {
	return dynamic_cast<SkeletalCreature*>(a);
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(Agent* a) {
	oldCreature* c = creatureOf(a);
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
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
			if (dx > w / 2)
				dx -= w;
			else if (dx < -w / 2)
				dx += w;
		}
	return dx;
}

// able to hold a hand at all: awake and about, on its feet
bool able(Agent* a) {
	auto* sk = bodyOf(a);
	oldCreature* c = creatureOf(a);
	return sk && c && !a->isDying() && c->isAlive() && !c->isAsleep() && !c->isUnconscious() && !c->isZombie() && !a->carriedby && !a->invehicle && !a->paused &&
		   !sk->flying() && !sk->swimming() && !sk->isSuckling() && !sk->heldByScript() && !Experiments::frozen(a);
}

Hold* holdOf(const Agent* a, bool asFollower, bool asLeader) {
	if (a)
		for (auto& h : s_holds)
			if ((asFollower && h.follower.get() == a) || (asLeader && h.leader.get() == a))
				return &h;
	return nullptr;
}

Pair* pairOf(const Agent* a) {
	if (a)
		for (auto& p : s_pairs)
			if (p.a.get() == a || p.b.get() == a)
				return &p;
	return nullptr;
}

// its kiss is going on: the script to push or pull another creature
bool kissing(Agent* a) {
	return a && a->vm && !a->vm->stopped() && (a->vm->currentscript->scrp == 17 || a->vm->currentscript->scrp == 18);
}

Mood moodOf(Agent* a, Agent* leader, bool toFood) {
	oldCreature* c = creatureOf(a);
	Mood m;
	if (!c)
		return m;
	m.stage = (int)c->getStage();
	if (const Bond* b = leader ? Relationships::bondOf(c, monikerOf(leader)) : nullptr)
		m.bond = std::clamp(b->affinity + 0.5f * b->recent - b->fear, -1.0f, 1.0f);
	const Temperament& t = c->temperament;
	m.boldness = t.z[BOLDNESS], m.sociability = t.z[SOCIABILITY], m.temper = t.z[TEMPER], m.energy = t.z[ENERGY];
	auto d = [&](unsigned int i) { return c->getDrive(i) / 255.0f; };
	m.pain = d(0), m.hunger = d(2), m.tired = d(5), m.sleepy = d(6), m.lonely = d(7), m.crowded = d(8), m.fear = d(9), m.boredom = d(10), m.anger = d(11);
	m.toFood = toFood;
	return m;
}

void unhand(Agent* a) {
	if (auto* sk = bodyOf(a)) {
		sk->setArm(false);
		sk->tuckFarArm(false);
		if (!sk->directed())
			sk->setLed(false);
		sk->setLeading(false);
	}
}

void end(size_t i, const char* why) {
	Hold h = s_holds[i];
	s_holds.erase(s_holds.begin() + (std::ptrdiff_t)i);
	Agent *f = h.follower.get(), *l = h.leader.get();
	if (f) {
		unhand(f);
		if (f->zorder == h.planeNow)
			f->setZOrder(h.planeWas);
	}
	if (l)
		unhand(l);
	for (Agent* a : {f, l})
		if (a)
			s_restUntil[a->getUNID()] = world.tickcount + 600 + (unsigned int)rand_int32(0, 600); // (a minute or two)
	if (watching())
		fmt::print("* HOLDING t{} ends: {} and {} ({}), after {} ticks and {} steps hand in hand, will {:.2f}\n", world.tickcount, f ? monikerOf(f) : "gone", l ? monikerOf(l) : "gone", why,
			world.tickcount - h.start, h.inHand, h.will);
}

// on its way somewhere, by its own mind
bool goingSomewhere(Agent* a) {
	auto* sk = bodyOf(a);
	return sk && sk->goingNow();
}

bool towardFood(Agent* a) {
	auto* sk = bodyOf(a);
	Agent* t = sk ? sk->goingTo() : nullptr;
	return t && edibleNow(t) > 0;
}

// half a second of being led: how it takes it. False: it lets go.
bool think(Hold& h, Agent* f, Agent* l, bool going) {
	oldCreature* c = creatureOf(f);
	h.will = willing(moodOf(f, l, towardFood(l)));
	if (going && (h.will < 0.25f || rand_float(0.0f, 1.0f) < balkChance(h.will)))
		return false;
	for (oldCreature* who : {c, creatureOf(l)})
		if (who && h.will > 0.5f)
			who->subChemical(8, 1); // (company: less Loneliness)
	return true;
}

// How they walk together, the way they go now. (Worked out once a way and
// a walk, and kept: a walk changes with a creature's mood.)
const Together& planFor(Hold& h, SkeletalCreature* fs, SkeletalCreature* ls) {
	const unsigned int gf = fs->walkGait(), gl = ls->walkGait();
	for (auto& t : h.plans)
		if (t.gaitF == gf && t.gaitL == gl && t.east == h.east)
			return t;
	Together t;
	t.gaitF = t.walk = gf, t.gaitL = gl, t.east = h.east;
	oldCreature *fc = creatureOf(fs), *lc = creatureOf(ls);
	const bool young = (fc && (int)fc->getStage() <= 1) || (lc && (int)lc->getStage() <= 1);
	HandSwing::Walk wl, wf;
	if (ls->handsInWalk(gl, h.east, false, wl)) {
		if (fs->handsInWalk(gf, h.east, true, wf))
			t.plan = HandSwing::find(wf, wl, young);
		if (HandSwing::Walk usual; gf != 0 && (!t.plan.ok() || t.plan.worst > MEETS) && fs->handsInWalk(0, h.east, true, usual))
			if (auto p = HandSwing::find(usual, wl, young); p.ok() && (!t.plan.ok() || p.worst < t.plan.worst))
				t.plan = std::move(p), t.walk = 0, wf = usual;
	}
	if (watching())
		fmt::print("* HOLDING t{} walks {} and {} {}: {} beats, {} a step, {:.0f} px behind, hands at most {:.1f} px apart (cost {:.1f}; strides {:.1f} and {:.1f}, necks {:.0f} and {:.0f} up)\n", world.tickcount, t.walk, gl,
			h.east ? "east" : "west", t.plan.beats.size(), t.plan.perStep, t.plan.gap, t.plan.worst, t.plan.cost, wf.stride(), wl.stride(), wf.height, wl.height);
	if (h.plans.size() >= 6)
		h.plans.pop_front();
	h.plans.push_back(std::move(t));
	return h.plans.back();
}

void letArmsGo(Hold& h, SkeletalCreature* fs, SkeletalCreature* ls) {
	if (h.armF < 0)
		return;
	h.armF = h.armL = -1;
	fs->setArm(false);
	ls->setArm(false);
}

// Their hands together where they stand, if they reach.
void meetHands(Hold& h, SkeletalCreature* fs, SkeletalCreature* ls) {
	HandSwing::Hand f[HandSwing::ARMS], l[HandSwing::ARMS];
	if (!fs->armHands(true, f) || !ls->armHands(false, l) || fs->facesEast() != ls->facesEast()) {
		letArmsGo(h, fs, ls);
		return;
	}
	for (int k = 0; k < HandSwing::ARMS; k++) // (each from the led one's side of the seam)
		f[k].forward = across(fs, middleX(fs), f[k].forward), l[k].forward = across(fs, middleX(fs), l[k].forward);
	int a = h.armF, b = h.armL;
	if (HandSwing::meet(f, l, a, b) > MEETS) {
		letArmsGo(h, fs, ls);
		return;
	}
	if (a == h.armF && b == h.armL)
		return;
	h.armF = a, h.armL = b;
	fs->setArm(true, true, a);
	ls->setArm(true, false, b);
}

// One beat of their walk: the arms, and the led one's own step in it.
void walkBeat(Hold& h, const Together& way, SkeletalCreature* fs, SkeletalCreature* ls, bool first) {
	const HandSwing::Plan& p = way.plan;
	const auto& b = p.beats[(size_t)h.beat];
	h.armF = b.ledArm, h.armL = b.leaderArm;
	const float s = h.east ? 1.0f : -1.0f;
	fs->ledInHand(h.east);
	ls->setArm(true, false, b.leaderArm);
	// (where the leader is by then, as drawn: its step takes a while)
	const float done = 1.0f - (float)h.beatsLeft / (float)p.perStep;
	const float leader = h.neckFrom + across(ls, h.neckFrom, h.neckTo) * (SkeletalCreature::smoothMovement() ? done : 1.0f);
	const float to = leader - s * (p.gap + b.give);
	const size_t before = (size_t)(h.beat + (int)p.beats.size() - 1) % p.beats.size();
	const bool steps = first || p.beats[before].led != b.led || p.perStep > 1;
	fs->setArm(true, true, b.ledArm, steps);
	if (steps) {
		const float at = fs->neckX();
		fs->stepWith(way.walk, b.led, std::max(1.0f, h.stepTicks / (float)p.perStep), at + across(fs, at, to));
		h.inHand++;
	}
	if (watching())
		fmt::print("* HOLDING t{} beat {} of {}: {:.0f} px behind, to be {:.0f}\n", world.tickcount, h.beat, p.beats.size(), across(fs, fs->neckX(), h.neckTo) * s, p.gap + b.give);
}

void tickHold(size_t i) {
	Hold& h = s_holds[i];
	Agent *f = h.follower.get(), *l = h.leader.get();
	if (!f || !l || !able(f) || !able(l)) {
		end(i, !f || !l ? "gone" : "one not able to now");
		return;
	}
	auto *fs = bodyOf(f), *ls = bodyOf(l);
	if (f->falling || l->falling) {
		if (!h.farSince)
			h.farSince = world.tickcount;
		if (world.tickcount - h.farSince > 5) {
			end(i, "a fall");
			return;
		}
	} else
		h.farSince = 0;
	if (std::fabs(across(f, middleX(f), middleX(l))) > 130.0f || std::fabs(feetY(f) - feetY(l)) > 60.0f) {
		end(i, "came apart");
		return;
	}
	const bool going = goingSomewhere(l);
	if (going)
		h.idleSince = 0;
	else if (!h.idleSince)
		h.idleSince = world.tickcount;
	if (h.idleSince && world.tickcount - h.idleSince > 40) {
		// (there: the one brought along looks at what it was brought to)
		Agent* thing = h.thing.get();
		oldCreature* fc = creatureOf(f);
		if (thing && fc && !thing->isDying() && !thing->carriedby && (h.why == Why::SHOWING || h.why == Why::CURIOUS) && std::fabs(across(l, middleX(l), middleX(thing))) < 100.0f) {
			fc->callTo(thing->category);
			fc->lookAt = AgentRef(thing);
			if (watching())
				fmt::print("* HOLDING t{} {} is shown {} {} {}\n", world.tickcount, monikerOf(f), (int)thing->family, (int)thing->genus, thing->species);
		}
		end(i, "there");
		return;
	}
	if (world.tickcount - h.start > (h.parent ? 900u : 500u)) {
		end(i, "long enough");
		return;
	}
	if (world.tickcount >= h.thinkAt) {
		h.thinkAt = world.tickcount + THINKS;
		if (!think(h, f, l, going)) {
			end(i, "would not come");
			return;
		}
		if (going && fs->hazardAhead(h.east, HURTS)) {
			end(i, "danger ahead");
			return;
		}
	}

	// the leader's walk
	const unsigned int steps = ls->walkStepsTaken() - h.leaderSteps;
	h.leaderSteps = ls->walkStepsTaken();
	if (ls->facesSide() && ls->facesEast() != h.east) {
		h.east = ls->facesEast();
		h.inStep = false;
	}
	if (steps) {
		if (const unsigned int since = world.tickcount - h.steppedAt; since < 9)
			h.every = std::max(1u, (h.every + since + 1) / 2);
		h.steppedAt = world.tickcount;
		h.neckFrom = h.neckTo, h.neckTo = ls->neckX();
		h.stepTicks = ls->stepDrawnTicks() > 0 ? ls->stepDrawnTicks() : (float)h.every;
	}
	const bool walking = world.tickcount - h.steppedAt <= std::max(4u, 2 * h.every);
	const float s = h.east ? 1.0f : -1.0f;
	if (watching() && !steps) // (half way through a step of the leader's: it was drawn before, the other not yet)
		fmt::print("* HOLDING t{} drawn {:.1f} px apart, to be {:.0f} ({}{})\n", world.tickcount, across(f, fs->neckDrawnX(), ls->neckDrawnX()) * s, h.gap, h.inStep ? "in step" : "not in step", h.armF >= 0 ? ", hands held" : "");

	if (walking) {
		const Together& way = planFor(h, fs, ls);
		const HandSwing::Plan& p = way.plan;
		if (p.ok())
			h.gap = p.gap;
		const float behind = across(f, fs->neckX(), ls->neckX()) * s - h.gap; // (over 0: it has fallen back from its place)
		const float before = steps ? across(f, fs->neckX(), h.neckFrom) * s - h.gap : behind; // (... before the leader's step)
		if (h.inStep && (!p.ok() || h.beat >= (int)p.beats.size() || std::fabs(before) > 22.0f || f->falling))
			h.inStep = false;
		if (steps && p.ok() && !f->falling && (h.inStep || std::min(std::fabs(before), std::fabs(behind)) <= IN_PLACE)) {
			// (the leader's own pose says where in the plan they are: its walk
			// may have changed, or begun afresh)
			const int n = (int)p.beats.size(), pose = ls->walkPose();
			const bool first = !h.inStep;
			int at = first ? 0 : (h.beat / p.perStep + (int)steps) * p.perStep % n;
			for (int k = 0; k < n && p.beats[(size_t)at].leader != pose; k += p.perStep)
				at = (at + p.perStep) % n;
			if (p.beats[(size_t)at].leader == pose) {
				h.beat = at;
				h.beatsLeft = p.perStep - 1;
				h.inStep = true;
				walkBeat(h, way, fs, ls, first);
				// (short legs take their steps while the other takes one: it
				// takes its time)
				ls->setLeading(true, p.perStep > 1 ? 1.2f / p.perStep : 1.0f);
				return;
			}
			h.inStep = false;
		}
		if (h.inStep) {
			if (h.beatsLeft > 0 && (float)((world.tickcount - h.steppedAt) * p.perStep) + 0.01f >= (float)(p.perStep - h.beatsLeft) * h.stepTicks) {
				h.beatsLeft--;
				h.beat = (h.beat + 1) % (int)p.beats.size();
				walkBeat(h, way, fs, ls, false);
			}
			return;
		}
		// not beside it yet: it hurries there, and the other waits; or it
		// stands and lets the other come by
		letArmsGo(h, fs, ls);
		const bool back = behind > IN_PLACE * 0.5f;
		fs->setLed(true, back ? (int)s : 0, h.east, std::clamp(1.0f + behind / 40.0f, 1.0f, 2.0f));
		ls->setLeading(true, std::clamp(1.0f - (behind - 4.0f) / 20.0f, 0.1f, 1.0f));
		return;
	}
	// the leader stands: the other comes up beside it, and stands too
	const float behind = across(f, fs->neckX(), ls->neckX()) * s - h.gap;
	h.inStep = false;
	ls->setLeading(true, 1.0f);
	if (behind > IN_PLACE) {
		letArmsGo(h, fs, ls);
		fs->setLed(true, (int)s, h.east, 1.2f);
		return;
	}
	fs->setLed(true, 0, h.east);
	meetHands(h, fs, ls);
}

bool begin(Agent* l, Agent* f, bool parent, Why why = Why::COMPANY) {
	Hold h;
	h.follower = AgentRef(f), h.leader = AgentRef(l);
	h.parent = parent;
	h.why = why;
	auto *ls = bodyOf(l), *fs = bodyOf(f);
	if (ls->goingTo())
		h.thing = AgentRef(ls->goingTo());
	h.start = world.tickcount, h.thinkAt = world.tickcount + 4 * THINKS; // (it goes along a moment before it thinks again)
	h.leaderSteps = ls->walkStepsTaken();
	h.steppedAt = world.tickcount;
	h.neckFrom = h.neckTo = ls->neckX();
	h.east = ls->facesEast();
	h.will = willing(moodOf(f, l, towardFood(l)));
	// (drawn just in front of the other: its far hand in their near one)
	h.planeWas = f->zorder, h.planeNow = l->zorder + 1;
	f->stopScript(); // (what it was doing: it starts nothing till it is let go)
	f->setZOrder(h.planeNow);
	ls->setLeading(true);
	fs->setLed(true, 0, h.east);
	s_holds.push_back(h);
	// (remembered between them)
	oldCreature *lc = creatureOf(l), *fc = creatureOf(f);
	const std::string lm = monikerOf(l), fm = monikerOf(f);
	if (lc && fc && !lm.empty() && !fm.empty()) {
		lc->bonds[fm].events["held my hand"]++;
		fc->bonds[lm].events["held my hand"]++;
	}
	Achievements::note("follow_my_leader", lm);
	if (watching())
		fmt::print("* HOLDING t{} {} takes {}'s hand ({}, {}; will {:.2f}, {:.0f} px off)\n", world.tickcount, lm, fm, parent ? "parent" : "friends", nameOf(why), h.will,
			std::fabs(across(f, middleX(f), middleX(l))));
	return true;
}

// What it is about, as its mind chose it.
Errand errandOf(oldCreature* c) {
	Errand e;
	auto* sk = bodyOf(c->getAgent());
	e.toThing = sk && sk->goingTo();
	e.trip = !e.toThing;
	e.afraid = c->getDrive(9) > 150;
	MindView v;
	CreatureMind* mind = c->getMind();
	if (!mind || !mind->view(v))
		return e;
	for (auto& o : v.options)
		if (o.chosen) {
			e.afraid = e.afraid || o.escape;
			e.trip = e.trip || o.travel || !o.place.empty();
			if (o.score > 0.0001f)
				e.novelty = std::clamp(o.novelty / o.score, 0.0f, 1.0f);
			for (auto& lesson : v.lessons)
				if (lesson.category == o.category && lesson.who.empty() && lesson.count > 0)
					e.liked = std::max(e.liked, lesson.value);
			break;
		}
	return e;
}

// Creatures on their way somewhere, and those beside them who might come.
void scan() {
	if (!creaturesDo() || !world.history)
		return;
	const std::vector<Agent*> all(world.creaturesNow());
	auto rested = [](Agent* a) {
		auto it = s_restUntil.find(a->getUNID());
		return it == s_restUntil.end() || world.tickcount >= it->second;
	};
	auto free = [&](Agent* a) { return able(a) && !a->falling && !a->carrying && !holdOf(a, true, true) && !pairOf(a) && rested(a) && !TestCreatures::is(a) && !Dancing::isDancing(a); };
	for (Agent* l : all) {
		if (!l || !goingSomewhere(l) || !free(l))
			continue;
		oldCreature* lc = creatureOf(l);
		if ((int)lc->getStage() < 1) // (a baby leads nobody)
			continue;
		const std::string lm = monikerOf(l);
		if (lm.empty())
			continue;
		for (Agent* f : all) {
			if (!f || f == l || std::fabs(feetY(f) - feetY(l)) > 24.0f || std::fabs(f->x - l->x) > 90.0f)
				continue;
			if (std::fabs(middleX(f) - middleX(l)) > 70.0f || !free(f))
				continue;
			// (not one with something of its own to go to, or in the middle of
			// something: eating, or whatever else its script is at)
			auto* fs = bodyOf(f);
			oldCreature* fc = creatureOf(f);
			if (fs->goingTo() || fc->getDecisionId() == 12)
				continue;
			const std::string fm = monikerOf(f);
			if (fm.empty() || !world.history->hasMoniker(fm))
				continue;
			const monikerData& d = world.history->getMoniker(fm);
			const bool parent = (int)fc->getStage() <= 1 && (d.mother == lm || d.father == lm);
			const Bond* b = Relationships::bondOf(lc, fm);
			const bool friends = b && (b->mate || b->friend_) && !b->enemy && b->affinity > 0;
			if (!parent && !friends)
				continue;
			const Why why = whyFor(errandOf(lc), parent);
			float chance = reachChance(why, parent, lc->temperament.z[SOCIABILITY]) * (1 + 3 * Quirks::strength(lc, Quirks::HAND_HOLDER));
			if (auto it = s_close.find(std::minmax(l->getUNID(), f->getUNID())); it != s_close.end() && world.tickcount < it->second)
				chance = std::max(chance, 0.5f); // (they have just mated)
			if (rand_float(0.0f, 1.0f) >= chance)
				continue;
			const float w = willing(moodOf(f, l, towardFood(l)));
			if (w < GIVES)
				continue;
			begin(l, f, parent, why);
			break;
		}
	}
}

// ---- mates, face to face ----

void endPair(size_t i, const char* why) {
	const Pair p = s_pairs[i];
	s_pairs.erase(s_pairs.begin() + (std::ptrdiff_t)i);
	Agent *a = p.a.get(), *b = p.b.get();
	for (Agent* who : {a, b})
		if (who)
			unhand(who);
	if (watching())
		fmt::print("* HOLDING t{} mates end: {} and {} ({}), {} ticks after the kiss\n", world.tickcount, a ? monikerOf(a) : "gone", b ? monikerOf(b) : "gone", why, p.kissedAt ? world.tickcount - p.kissedAt : 0);
}

void beginPair(Agent* a, Agent* b) {
	if (!creaturesDo() || !a || !b || a == b || !able(a) || !able(b) || a->falling || b->falling || holdOf(a, true, true) || holdOf(b, true, true) || pairOf(a) || pairOf(b) || TestCreatures::is(a) || TestCreatures::is(b))
		return;
	if (std::fabs(across(a, middleX(a), middleX(b))) > 90.0f || std::fabs(feetY(a) - feetY(b)) > 24.0f)
		return;
	// (the one whose kiss it is: its script goes on for some seconds)
	if (!kissing(a) && kissing(b))
		std::swap(a, b);
	Pair p;
	p.a = AgentRef(a), p.b = AgentRef(b);
	p.start = world.tickcount;
	const Mood ma = moodOf(a, b, false), mb = moodOf(b, a, false);
	p.painA = ma.pain, p.painB = mb.pain;
	p.stays = lingers(std::min(ma.bond, mb.bond));
	b->stopScript();
	bodyOf(b)->setLed(true, 0, across(b, middleX(b), middleX(a)) > 0);
	s_pairs.push_back(p);
	for (auto [x, y] : {std::pair(a, b), std::pair(b, a)})
		if (const std::string m = monikerOf(y); !m.empty())
			creatureOf(x)->bonds[m].events["held my hand"]++;
	if (watching())
		fmt::print("* HOLDING t{} mates {} and {} join hands ({:.0f} px between them, {} ticks after the kiss to come)\n", world.tickcount, monikerOf(a), monikerOf(b), std::fabs(across(a, middleX(a), middleX(b))), p.stays);
}

// Whoever kisses keeps its far hand to itself: drawn in front, it would lie
// over the other (the owner, 2027-01-01: "get that one out of the way when
// they kiss").
void tuckKissers() {
	for (size_t i = s_tucked.size(); i-- > 0;)
		if (Agent* a = s_tucked[i].get(); !a || !kissing(a) || pairOf(a)) {
			if (a && !pairOf(a) && bodyOf(a))
				bodyOf(a)->tuckFarArm(false);
			s_tucked.erase(s_tucked.begin() + (std::ptrdiff_t)i);
		}
	if (!creaturesDo())
		return;
	for (Agent* a : world.creaturesNow()) {
		if (!a || !a->vm || a->vm->stopped() || a->vm->currentscript->scrp != 17 || pairOf(a) || holdOf(a, true, true) || !bodyOf(a))
			continue;
		Agent* b = a->vm->_it_.get();
		if (!b || b == a || !creatureOf(b) || std::fabs(across(a, middleX(a), middleX(b))) > 60.0f || std::fabs(feetY(a) - feetY(b)) > 24.0f)
			continue;
		bodyOf(a)->tuckFarArm(true);
		if (std::none_of(s_tucked.begin(), s_tucked.end(), [&](const AgentRef& r) { return r.get() == a; }))
			s_tucked.emplace_back(a);
	}
}

void tickPair(size_t i) {
	Pair& p = s_pairs[i];
	Agent *a = p.a.get(), *b = p.b.get();
	if (!a || !b || !able(a) || !able(b) || a->falling || b->falling) {
		endPair(i, !a || !b ? "gone" : "one not able to now");
		return;
	}
	if (std::fabs(across(a, middleX(a), middleX(b))) > 100.0f || std::fabs(feetY(a) - feetY(b)) > 40.0f) {
		endPair(i, "came apart");
		return;
	}
	auto *as = bodyOf(a), *bs = bodyOf(b);
	oldCreature *ac = creatureOf(a), *bc = creatureOf(b);
	if (ac->getDrive(0) / 255.0f > p.painA + 0.15f || bc->getDrive(0) / 255.0f > p.painB + 0.15f || ac->getDrive(9) > 180 || bc->getDrive(9) > 180) {
		endPair(i, "hurt or afraid");
		return;
	}
	const bool east = across(a, middleX(a), middleX(b)) > 0; // (the way a looks)
	if (!p.kissedAt && (!kissing(a) || world.tickcount - p.start > 100)) {
		p.kissedAt = world.tickcount;
		a->stopScript();
	}
	if (p.kissedAt) {
		as->setLed(true, 0, east);
		if (world.tickcount - p.kissedAt > p.stays) {
			Achievements::note("stay_a_while", monikerOf(a));
			if (p.stays > 90) // (fond: likelier to walk off together)
				s_close[std::minmax(a->getUNID(), b->getUNID())] = world.tickcount + 300;
			endPair(i, "long enough");
			return;
		}
		if (world.tickcount % 10 == 0)
			for (oldCreature* c : {ac, bc})
				c->subChemical(8, 1); // (company: less Loneliness)
	}
	constexpr float STEP_TICKS = 3;
	if (p.stepsLeft > 0) {
		if (world.tickcount >= p.stepAt) {
			bs->ledInHand(!east);
			bs->stepWith(bs->walkGait(), p.stepsLeft == 2 ? 2 : 6, STEP_TICKS, bs->neckX() + p.stepBy);
			p.stepsLeft--;
			p.stepAt = world.tickcount + (unsigned int)STEP_TICKS;
		}
		return;
	}
	if (world.tickcount < p.stepAt)
		return; // (the last one still being drawn)
	bs->setLed(true, 0, !east);
	as->tuckFarArm(true), bs->tuckFarArm(true);
	HandSwing::Hand ha[HandSwing::ARMS], hb[HandSwing::ARMS];
	int x = p.armA, y = p.armB;
	bool meet = as->facesSide() && bs->facesSide() && as->facesEast() == east && bs->facesEast() != east && as->armHands(false, ha) && bs->armHands(false, hb);
	if (meet) {
		for (int k = 0; k < HandSwing::ARMS; k++)
			ha[k].forward = across(a, middleX(a), ha[k].forward), hb[k].forward = across(a, middleX(a), hb[k].forward);
		// (about the middle of the shorter one's body)
		const float height = std::max(feetY(a) - a->getHeight() * 0.45f, feetY(b) - b->getHeight() * 0.45f);
		const float apart = HandSwing::meetFacing(ha, hb, height, x, y);
		meet = apart <= 4.0f;
		if (!meet && p.tries < 4 && world.tickcount > p.stepAt + 2) {
			if (const float by = HandSwing::stepToMeet(ha, hb, height); std::fabs(by) >= 2.0f) {
				p.tries++;
				p.stepsLeft = 2, p.stepBy = by / 2;
				if (watching())
					fmt::print("* HOLDING t{} a step of {:.0f} px to meet ({:.1f} apart)\n", world.tickcount, by, apart);
			}
		}
		// (the kiss over: back to arm's length, so that they see each other)
		if (meet && p.kissedAt && !p.back && world.tickcount - p.kissedAt > 3) {
			p.back = true;
			if (const float by = HandSwing::stepBack(ha, hb, height, east ? 1 : -1); std::fabs(by) >= 3.0f)
				p.stepsLeft = 2, p.stepBy = by / 2;
		}
		meet = meet || apart <= MEETS;
		if (watching() && (x != p.armA || y != p.armB))
			fmt::print("* HOLDING t{} mates' hands {:.1f} px apart at best (arms {} and {})\n", world.tickcount, apart, x, y);
	}
	if (!meet) {
		if (p.armA >= 0)
			as->setArm(false), bs->setArm(false);
		p.armA = p.armB = -1;
	} else if (x != p.armA || y != p.armB) {
		p.armA = x, p.armB = y;
		as->setArm(true, false, x);
		bs->setArm(true, false, y);
	}
}

} // namespace

unsigned int lingers(float bond) {
	return 40 + (unsigned int)(110.0f * std::clamp(bond, 0.0f, 1.0f)); // (4 to 15 seconds)
}

void mated(Agent* one, Agent* other) {
	if (engine.version == 2 && one && other)
		s_mated.emplace_back(AgentRef(one), AgentRef(other));
}

bool creaturesDo() {
	static const bool off = devenv("OPENC2E_NO_HAND_HOLDING") != nullptr;
	return !off && engine.version == 2 && readPlayerSetting("hold-hands") != "0"; // (on unless unticked)
}

void setCreaturesDo(bool on) {
	writePlayerSetting("hold-hands", on ? "1" : "0");
	if (!on) {
		for (size_t i = s_holds.size(); i-- > 0;)
			end(i, "switched off");
		for (size_t i = s_pairs.size(); i-- > 0;)
			endPair(i, "switched off");
	}
}

bool takeHand(Agent* l, Agent* f) {
	if (engine.version != 2 || !l || !f || l == f || !able(l) || !able(f) || holdOf(l, true, true) || holdOf(f, true, true) || pairOf(l) || pairOf(f))
		return false;
	return begin(l, f, false);
}

bool isLed(const Agent* a) {
	if (!s_pairs.empty())
		if (const Pair* p = pairOf(a)) // (the one kissing: once its kiss is over)
			return p->b.get() == a || p->kissedAt || !kissing(p->a.get());
	return !s_holds.empty() && holdOf(a, true, false);
}

bool startsNothing(const Agent* a) {
	return isLed(a) || (!s_pairs.empty() && pairOf(a));
}

bool isHolding(const Agent* a) {
	return (!s_holds.empty() && holdOf(a, true, true)) || (!s_pairs.empty() && pairOf(a));
}

void reset() {
	for (size_t i = s_holds.size(); i-- > 0;) {
		unhand(s_holds[i].follower.get());
		unhand(s_holds[i].leader.get());
	}
	for (auto& p : s_pairs) {
		unhand(p.a.get());
		unhand(p.b.get());
	}
	s_holds.clear();
	s_pairs.clear();
	s_mated.clear();
	s_tucked.clear();
	s_close.clear();
	s_restUntil.clear();
}

void tick() {
	if (engine.version != 2)
		return;
	for (size_t i = s_holds.size(); i-- > 0;)
		tickHold(i);
	for (auto& [a, b] : s_mated) // (not at once: a script of theirs was running)
		beginPair(a.get(), b.get());
	s_mated.clear();
	tuckKissers();
	for (size_t i = s_pairs.size(); i-- > 0;)
		tickPair(i);
	if (world.tickcount % SCANS == 0)
		scan();
	if (world.tickcount % 6000 == 0) {
		for (auto it = s_close.begin(); it != s_close.end();)
			it = world.tickcount >= it->second ? s_close.erase(it) : std::next(it);
		for (auto it = s_restUntil.begin(); it != s_restUntil.end();)
			it = world.tickcount >= it->second ? s_restUntil.erase(it) : std::next(it);
	}
}

std::string describe(const Agent* a) {
	if (const Pair* p = pairOf(a))
		return fmt::format("hands joined with its mate ({}){}", p->kissedAt ? "after the kiss" : "kissing", p->armA < 0 ? ", out of reach" : "");
	const Hold* h = holdOf(a, true, true);
	if (!h)
		return "holds nobody's hand";
	return fmt::format("{} {}, will {:.2f}{}, {} steps hand in hand", h->follower.get() == a ? "led by" : "leads", monikerOf(h->follower.get() == a ? h->leader.get() : h->follower.get()), h->will,
		h->inStep ? ", in step" : h->armF >= 0 ? ", standing hand in hand" : ", coming", h->inHand);
}

} // namespace HandHolding
