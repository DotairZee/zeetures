/*
 *  Nursing.cpp
 *  openc2e (Zeetures)
 *
 *  Mothers (and fathers, as wet nurses) nursing babies: see Nursing.h.
 */

#include "Nursing.h"

#include "Agent.h"
#include "Engine.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Experiments.h"
#include "creatures/Heredity.h"
#include "creatures/KindSounds.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"
#include "openc2e/GenomeDigests.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <set>

namespace Nursing {

bool off() {
	static const bool o = devenv("OPENC2E_NO_NURSING") != nullptr;
	return o;
}

namespace {
const char* const KIND_KEYS[3] = {"nursing-norn", "nursing-grendel", "nursing-ettin"};
}

int kindOfGenus(int genus) {
	return genus == 2 ? 1 : genus == 3 ? 2 : 0;
}

bool kindNurses(int kind) {
	return kind >= 0 && kind <= 2 && readPlayerSetting(KIND_KEYS[kind]) == "1"; // (off by default)
}

void setKindNurses(int kind, bool on) {
	if (kind >= 0 && kind <= 2)
		writePlayerSetting(KIND_KEYS[kind], on ? "1" : "0");
}

// (the owner, 2026-12-19, asked for a sucking sound while babies nurse, and
// chose from looped samples: norns, and geats with them, a soft lip smack;
// grendels "gslp". Ettins have only a few sounds of their own (ecof, edie,
// elaf, eshv) and none for this: the owner chose "lap1", a lapping sound.)
Sound suckleSound(int genus) {
	// (since 2026-12-19 each kind's own, made from scratch: nsuk, gsuk, esuk;
	// the sounds above when ours are missing. KindSounds.h)
	return {KindSounds::suckle(genus), 1.0f};
}

// ---- the genome's part ---------------------------------------------------------

namespace {

bool forSex(const gene& x, bool female) {
	return !x.header.flags.notexpressed && !(female && x.header.flags.maleonly) && !(!female && x.header.flags.femaleonly);
}

bool makes(const bioReactionGene& r, int chemical) {
	return r.reactant[2] == chemical || r.reactant[3] == chemical;
}

bool takes(const bioReactionGene& r, int chemical) {
	return r.reactant[0] == chemical || r.reactant[1] == chemical;
}

} // namespace

bool kaiType(const genomeFile& g, bool female) {
	return genomeDigests(g, MILK, female);
}

bool usesOxytocin(const genomeFile& g, bool female) {
	// the chemicals receptors feed into the drive lobe (lobe 1: organ 0,
	// tissue 1, past its threshold, leakage, gain, dendrite and chemical
	// loci, 19 on)
	std::set<int> drives;
	for (auto& gp : g.genes)
		if (auto* r = dynamic_cast<const bioReceptorGene*>(gp.get()); r && forSex(*r, female) && r->organ % 3 == 0 && r->tissue == 1 && r->locus >= 19)
			drives.insert(r->chemical);
	for (auto& gp : g.genes) {
		auto* r = dynamic_cast<const bioReactionGene*>(gp.get());
		if (!r || !forSex(*r, female) || !takes(*r, OXYTOCIN))
			continue;
		for (int k = 2; k < 4; k++)
			if (r->reactant[k] != 0 && r->reactant[k] != OXYTOCIN && drives.count(r->reactant[k]))
				return true;
	}
	return false;
}

int layingOxytocin(const genomeFile& g, bool female) {
	// (as applyStimulusChemistry chooses: the latest stage's gene wins)
	const creatureStimulusGene* best = nullptr;
	for (auto& gp : g.genes)
		if (auto* s = dynamic_cast<const creatureStimulusGene*>(gp.get()); s && forSex(*s, female) && s->stim % 46 == LAYING_STIMULUS &&
																	   (!best || s->header.switchontime >= best->header.switchontime))
			best = s;
	if (!best)
		return 0;
	for (int i = 0; i < 4; i++)
		if (best->drives[i] == OXYTOCIN && best->amounts[i] > 0)
			return best->amounts[i];
	return 0;
}

bool milkFromParentCell(const genomeFile& g, bool female) {
	std::set<int> emitted;
	for (auto& gp : g.genes)
		if (auto* e = dynamic_cast<const bioEmitterGene*>(gp.get()); e && forSex(*e, female) && e->organ % 3 == 0 && e->tissue == 5 && e->locus == 3 + PARENT_CELL &&
																 e->gain > 0 && e->chemical != 0)
			emitted.insert(e->chemical);
	if (emitted.empty())
		return false;
	for (auto& gp : g.genes)
		if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get()); r && forSex(*r, female) && makes(*r, MILK))
			for (int k = 0; k < 2; k++)
				if (emitted.count(r->reactant[k]))
					return true;
	return false;
}

bool milkOnly(const genomeFile& g, bool female, int stage) {
	const int STARCH = 73;
	if (!kaiType(g, female))
		return false;
	auto on = [&](const gene& x) { return forSex(x, female) && (int)x.header.switchontime <= stage; };
	// what its body can make by itself at this stage
	std::set<int> made;
	for (auto& gp : g.genes) {
		if (auto* e = dynamic_cast<const bioEmitterGene*>(gp.get()); e && on(*e) && e->gain > 0 && e->chemical != 0)
			made.insert(e->chemical);
		else if (auto* i = dynamic_cast<const bioInitialConcentrationGene*>(gp.get()); i && on(*i) && i->quantity > 0 && i->chemical != 0)
			made.insert(i->chemical);
	}
	auto have = [&](int chemical) { return chemical == 0 || made.count(chemical) > 0; };
	for (bool more = true; more;) {
		more = false;
		for (auto& gp : g.genes)
			if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get()); r && on(*r) && have(r->reactant[0]) && have(r->reactant[1]))
				for (int k = 2; k < 4; k++)
					if (r->reactant[k] != 0 && made.insert(r->reactant[k]).second)
						more = true;
	}
	bool any = false;
	for (auto& gp : g.genes)
		if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get()); r && forSex(*r, female) && takes(*r, STARCH)) {
			any = true;
			if (on(*r) && have(r->reactant[0] == STARCH ? r->reactant[1] : r->reactant[0]))
				return false;
		}
	return any;
}

Supply supplyFor(int copies) {
	switch (std::clamp(copies, 0, 2)) {
		case 0: return {1.0f, 0.3f};
		case 1: return {2.0f, 0.6f};
		default: return {3.0f, 1.2f};
	}
}

Role roleFor(const std::string& nurser, bool nurserFemale, bool nurserFathered, const std::string& babyMother, bool motherAround) {
	if (nurser.empty())
		return NONE;
	if (motherAround)
		return nurser == babyMother ? MOTHER : NONE;
	if (!nurserFemale && nurserFathered)
		return WET_NURSE;
	return NONE;
}

bool feeds(bool babyKai, bool nurserKai) {
	return !babyKai || nurserKai;
}

bool dropFromStimulus(unsigned int stimulus, int chemical) {
	return !off() && stimulus == (unsigned int)LAYING_STIMULUS && chemical == OXYTOCIN;
}

// ---- the world's ---------------------------------------------------------------

namespace {

const int TICKS_PER_SECOND = 10; // (C2: a tick is a tenth of a second)
const int SCAN_TICKS = 4; // (the minds' cadence)
const float CONTACT_GAP = 12.0f; // px between their pictures, at most
const float SAME_FLOOR = 24.0f; // px between their feet, at most
const float START_HUNGER = 0.15f, STOP_HUNGER = 0.03f; // Hunger drive, 0-1
const float LONELY_START = 0.3f; // a Kai baby at a nurser with no milk for it: comfort from this
const int MAX_TICKS = 90 * TICKS_PER_SECOND, COMFORT_TICKS = 20 * TICKS_PER_SECOND;
const int REST_TICKS = 10 * TICKS_PER_SECOND, COMFORT_REST_TICKS = 30 * TICKS_PER_SECOND;
const int OXYTOCIN_LEFT = 8; // a mother who uses Oxytocin nurses while she has more
const float ORPHAN_REACH = 500.0f; // a wet nurse's pull, at most this far
const float FATHER_REACH = 800.0f; // a motherless baby's nurser, at most this far

struct Facts {
	bool kai = false, oxytocin = false, milkRoute = false;
	int layingOxy = 0;
};

// milkOnly's answer, by genome and life stage (weak: a genome gone and
// another at its address is worked out anew)
std::map<const genomeFile*, std::pair<std::weak_ptr<genomeFile>, std::map<int, bool>>> s_milkOnly;

struct Store {
	float sips = -1; // (-1: not yet seen: full)
	unsigned int at = 0;
};

struct Session {
	std::string nurser;
	AgentRef nurserAgent, babyAgent;
	bool feeding = false; // nourishment, else comfort only
	bool kaiMilk = false; // real Milk (a Kai-type baby at a Kai-type nurser)
	bool wet = false; // a father's, for a baby with no mother around
	unsigned int start = 0, lastDose = 0;
	float milkSeen = 0; // the baby's Milk and Maternal Pheromone after the last dose
	float given = 0; // sips
	bool east = false; // the baby faces east (they are west of the nurser)
	float offset = 0; // the baby's middle from the nurser's, px
};

struct Live {
	Agent* a = nullptr;
	oldCreature* c = nullptr;
	std::string mon;
	const monikerData* d = nullptr;
};

std::map<std::string, Facts> s_facts; // by moniker
std::map<std::string, Store> s_stores; // by nurser
std::map<std::string, Session> s_sessions; // by baby
std::map<std::string, unsigned int> s_restUntil; // by baby
std::map<std::string, ForBaby> s_forBaby; // by baby, from the last look round
struct Orphan {
	std::string baby;
	AgentRef agent;
	float hunger = 0, distance = 0;
};
std::map<std::string, Orphan> s_orphans; // by father
std::map<std::string, float> s_pull; // by mother (motherPull)
std::set<std::string> s_noMilk; // milk babies with no milk to be had
std::set<std::string> s_seekers; // babies with the Milk-seeking gene
std::set<std::string> s_fathers; // every male on record as a father
unsigned int s_fathersAt = 0;
std::set<std::string> s_oxytocinGiven; // babies whose hatching gave their mother Oxytocin
std::map<std::string, int> s_feeds; // by baby: feeding sessions (Weaned)
std::set<std::string> s_weaned;
std::map<std::pair<std::string, int>, float> s_frac; // (fractions of a chemical unit, by creature and chemical)

oldCreature* creatureOf(Agent* a) {
	auto* ca = a ? dynamic_cast<CreatureAgent*>(a) : nullptr;
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

const Facts& factsOf(const std::string& mon, oldCreature* c) {
	auto it = s_facts.find(mon);
	if (it != s_facts.end())
		return it->second;
	Facts f;
	if (c && c->getGenome()) {
		const genomeFile& g = *c->getGenome();
		const bool female = c->isFemale();
		f.kai = kaiType(g, female);
		f.oxytocin = usesOxytocin(g, female);
		f.layingOxy = layingOxytocin(g, female);
		f.milkRoute = milkFromParentCell(g, female);
	}
	return s_facts[mon] = f;
}

float hungerOf(oldCreature* c) {
	return c->getDrive(2) / 255.0f;
}

float storeOf(const std::string& mon, oldCreature* c) {
	Store& s = s_stores[mon];
	const Supply sup = supplyFor(Heredity::copies(mon, "richmilk"));
	if (s.sips < 0) {
		s.sips = sup.store;
		s.at = world.tickcount;
	}
	if (world.tickcount > s.at) {
		// (it fills only from a body with something to give)
		if (c && c->getChemical(70) + c->getChemical(72) >= 10)
			s.sips = std::min(sup.store, s.sips + (world.tickcount - s.at) * sup.perMinute / (60.0f * TICKS_PER_SECOND));
		s.at = world.tickcount;
	}
	return s.sips;
}

// a chemical raised by a share of a unit, the fractions kept
void give(oldCreature* c, const std::string& mon, int chem, float amount) {
	float& f = s_frac[{mon, chem}];
	f += amount;
	const int n = std::min(255, (int)std::floor(f));
	if (n > 0) {
		c->addChemical((unsigned char)chem, (unsigned char)n);
		f -= n;
	}
}

// taken from the first chemicals in the list, then the next
void take(oldCreature* c, const std::string& mon, std::initializer_list<int> chems, float amount) {
	float& f = s_frac[{mon, -*chems.begin()}];
	f += amount;
	int n = (int)std::floor(f);
	if (n <= 0)
		return;
	f -= n;
	for (int ch : chems) {
		const int t = std::min(n, (int)c->getChemical((unsigned char)ch));
		if (t > 0)
			c->subChemical((unsigned char)ch, (unsigned char)t);
		n -= t;
		if (n <= 0)
			break;
	}
}

void suckling(Agent* baby, bool on, bool east, bool bob = true) {
	if (auto* sk = dynamic_cast<SkeletalCreature*>(baby))
		sk->setSuckling(on, east, bob);
}

// a creature's picture (not its 50 px box) is what must look snug
float widthOf(Agent* a) {
	if (auto* sk = dynamic_cast<SkeletalCreature*>(a))
		return (float)sk->pictureWidth();
	return (float)a->getWidth();
}

float middleX(Agent* a) {
	return a->x + widthOf(a) / 2.0f;
}

float feetY(Agent* a) {
	return a->y + a->getHeight();
}

bool inContact(Agent* baby, Agent* nurser, float slack = 0) {
	const float gap = std::fabs(middleX(baby) - middleX(nurser)) - (widthOf(baby) + widthOf(nurser)) / 2.0f;
	return gap <= CONTACT_GAP + slack && std::fabs(feetY(baby) - feetY(nurser)) <= SAME_FLOOR + slack;
}

bool held(Agent* a) {
	return a->carriedby || a->invehicle;
}

// While they nurse, both stand still: the nurser lets the baby feed and
// the baby keeps to their side (the minds' "nursing" and "nursed" urges say
// why; this keeps a walk already begun from carrying them apart). A fall,
// the hand or a lift ends it (the session ends when they are apart).
void holdTogether(Session& s, Agent* baby, Agent* nurser) {
	if (held(baby) || held(nurser) || baby->falling || nurser->falling)
		return;
	for (Agent* a : {baby, nurser})
		if (auto* ca = dynamic_cast<CreatureAgent*>(a))
			if (ca->isWalking()) {
				ca->stopWalking();
				a->velx = 0;
			}
	// (each facing the other: the baby suckling, the nurser turned to them)
	const bool east = middleX(nurser) >= middleX(baby);
	suckling(baby, true, east);
	suckling(nurser, true, !east, false);
	const float want = middleX(nurser) + s.offset;
	if (std::fabs(want - middleX(baby)) > 3.0f && std::fabs(want - middleX(baby)) <= 40.0f && std::fabs(feetY(baby) - feetY(nurser)) <= SAME_FLOOR)
		baby->moveTo(want - widthOf(baby) / 2.0f, baby->y);
}

// sips a feed could give now: none until at least half a sip (or a full
// store) is ready, so a feed is not a trickle every few seconds, and none
// from a nurser with no glucose left to make it from
float readyToGive(const std::string& mon, oldCreature* c) {
	const float store = storeOf(mon, c);
	const float full = supplyFor(Heredity::copies(mon, "richmilk")).store;
	if (store < std::min(0.5f, full * 0.99f) || c->getChemical(70) + c->getChemical(72) < 5)
		return 0;
	return store;
}

// pain or fear strong enough to break off nursing (drives 0 and 9)
bool startled(oldCreature* c) {
	return c->getDrive(0) / 255.0f >= 0.6f || c->getDrive(9) / 255.0f >= 0.6f;
}

bool usable(Agent* a, oldCreature* c) {
	return a && c && !a->isDying() && c->isAlive() && !Experiments::frozen(a);
}

void endSession(const std::string& baby, const char* why) {
	auto it = s_sessions.find(baby);
	if (it == s_sessions.end())
		return;
	Session& s = it->second;
	if (Agent* b = s.babyAgent.get())
		suckling(b, false, false);
	if (Agent* n = s.nurserAgent.get())
		suckling(n, false, false);
	s_restUntil[baby] = world.tickcount + (s.feeding ? REST_TICKS : COMFORT_REST_TICKS);
	fmt::print("* NURSING t{}: {} stops nursing at {} ({}; {:.2f} sips{})\n", world.tickcount, baby, s.nurser, why, s.given,
		s.feeding ? (s.kaiMilk ? ", milk" : "") : ", comfort only");
	s_sessions.erase(it);
}

void refreshFathers() {
	if (!world.history || (s_fathersAt != 0 && world.tickcount < s_fathersAt + 20 && world.tickcount >= s_fathersAt))
		return;
	s_fathersAt = std::max(1u, world.tickcount);
	s_fathers.clear();
	for (auto& [m, d] : world.history->all())
		if (!d.father.empty())
			s_fathers.insert(d.father);
}

// the mother is around: alive, in the world and not frozen
bool motherAround(const std::string& mother, const std::map<std::string, Live>& live) {
	auto it = mother.empty() ? live.end() : live.find(mother);
	return it != live.end() && !Experiments::frozen(it->second.a);
}

// one second of nursing
void dose(Session& s, Live& b, Live& n) {
	// comfort, either way (the vendor's per sip, spread over its ten seconds)
	give(b.c, b.mon, 42, 2.0f); // Loneliness Decrease
	give(b.c, b.mon, 44, 1.5f); // Fear Decrease
	give(b.c, b.mon, 52, 2.0f); // Reward
	give(n.c, n.mon, 42, 1.0f);
	if (!s.feeding)
		return;
	const float sip = std::min(1.0f / SIP_SECONDS, storeOf(n.mon, n.c));
	s_stores[n.mon].sips -= sip;
	s.given += sip;
	give(b.c, b.mon, 37, 75.0f * sip); // Hunger Decrease
	if (s.kaiMilk) {
		// the genome's own route (the parent cell lit while it nurses) makes
		// some: the engine adds what it did not make of the sip
		const float now = b.c->getChemical(MILK) + b.c->getChemical(MATERNAL_PHEROMONE);
		const float made = std::max(0.0f, now - s.milkSeen);
		const float add = std::max(0.0f, 100.0f * sip - made);
		give(b.c, b.mon, MILK, add);
		s.milkSeen = b.c->getChemical(MILK) + b.c->getChemical(MATERNAL_PHEROMONE);
	} else {
		give(b.c, b.mon, 70, 50.0f * sip); // Glucose
		give(b.c, b.mon, 71, 20.0f * sip); // Fatty Acid
		give(b.c, b.mon, 80, 15.0f * sip); // Amino Acid
	}
	// out of the nurser's own body
	take(n.c, n.mon, {70, 72}, 50.0f * sip); // Glucose, then Glycogen
	take(n.c, n.mon, {71, 75, 74}, 20.0f * sip); // Fatty Acid, Adipose tissue, Fat
	take(n.c, n.mon, {80, 79}, 15.0f * sip); // Amino Acid, Protein
	static const bool watch = devenv("OPENC2E_WATCH_NURSING") != nullptr;
	if (watch)
		fmt::print("* NURSING t{} dose {} -> {}: {:.3f} sip, store {:.2f}; baby hunger {:.2f} glucose {} milk {}; nurser glucose {} fat {}/{}/{} protein {}/{}\n",
			world.tickcount, n.mon, b.mon, sip, s_stores[n.mon].sips, hungerOf(b.c), (int)b.c->getChemical(70), (int)b.c->getChemical(MILK),
			(int)n.c->getChemical(70), (int)n.c->getChemical(71), (int)n.c->getChemical(75), (int)n.c->getChemical(74), (int)n.c->getChemical(80),
			(int)n.c->getChemical(79));
}

// a bottle of milk, or a vendor of it, within reach
bool milkNear(Agent* baby) {
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a->family != 2 || a->species != 480 || (a->genus != 6 && a->genus != 8))
			continue;
		if (std::hypot(a->x - baby->x, a->y - baby->y) < MILK_REACH)
			return true;
	}
	return false;
}

void scan() {
	s_forBaby.clear();
	s_orphans.clear();
	s_pull.clear();
	s_seekers.clear();
	if (!world.history)
		return;
	refreshFathers();
	std::map<std::string, Live> live;
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		oldCreature* c = creatureOf(a);
		if (!a || !c || a->isDying() || !c->isAlive())
			continue;
		Live l{a, c, world.history->findMoniker(c->getGenome()), nullptr};
		if (l.mon.empty() || !world.history->hasMoniker(l.mon))
			continue;
		l.d = &world.history->getMoniker(l.mon);
		live[l.mon] = l;
	}
	for (auto& [bmon, b] : live) {
		if ((int)b.c->getStage() != 0)
			continue;
		if (Experiments::frozen(b.a))
			continue;
		const std::string& mother = b.d->mother;
		const bool around = motherAround(mother, live);
		const Facts& bf = factsOf(bmon, b.c);
		const bool seeks = Heredity::copies(bmon, "milkseeking") > 0;
		if (seeks)
			s_seekers.insert(bmon);
		// (their kind's nursing switched off in Preferences: only babies
		// whose genes need milk nurse)
		if (!bf.kai && !kindNurses(kindOfGenus(b.a->genus)))
			continue;
		// whether this milk baby has any milk to hope for (looked at every
		// five seconds: nursers who could feed it, near or far, then bottles)
		if (bf.kai && (world.tickcount / SCAN_TICKS) % 12 == 0) {
			bool hope = false;
			for (auto& [nmon, n] : live) {
				if (nmon == bmon || n.a->genus != b.a->genus || !factsOf(nmon, n.c).kai || Experiments::frozen(n.a))
					continue;
				const Role r = roleFor(nmon, n.c->isFemale(), s_fathers.count(nmon) > 0, mother, around);
				if (r == WET_NURSE || (r == MOTHER && (!factsOf(nmon, n.c).oxytocin || n.c->getChemical(OXYTOCIN) > OXYTOCIN_LEFT)))
					hope = true;
			}
			if (hope || milkNear(b.a))
				s_noMilk.erase(bmon);
			else
				s_noMilk.insert(bmon);
		}
		Live* nurser = nullptr;
		Role role = NONE;
		if (around) {
			Live& m = live[mother];
			const Facts& mf = factsOf(mother, m.c);
			// (a mother whose genome uses Oxytocin nurses while it lasts)
			if (!mf.oxytocin || m.c->getChemical(OXYTOCIN) > OXYTOCIN_LEFT)
				nurser = &m, role = MOTHER;
			if (mf.oxytocin && m.c->getChemical(OXYTOCIN) > OXYTOCIN_LEFT)
				s_pull[mother] = std::max(s_pull[mother], std::min(1.0f, 0.5f + 0.5f * hungerOf(b.c)));
		} else {
			float best = seeks ? MILK_REACH : FATHER_REACH;
			for (auto& [nmon, n] : live) {
				// (their own kind only: a norn father does not nurse a grendel
				// from the mother machine, nor a grendel a norn)
				if (nmon == bmon || Experiments::frozen(n.a) || n.a->genus != b.a->genus)
					continue;
				if (roleFor(nmon, n.c->isFemale(), s_fathers.count(nmon) > 0, mother, false) != WET_NURSE)
					continue;
				const float d = std::hypot(middleX(n.a) - middleX(b.a), feetY(n.a) - feetY(b.a));
				if (d < best)
					best = d, nurser = &n, role = WET_NURSE;
			}
		}
		if (!nurser)
			continue;
		const Facts& nf = factsOf(nurser->mon, nurser->c);
		ForBaby fb;
		fb.who = nurser->mon;
		fb.agent = AgentRef(nurser->a);
		fb.feeds = feeds(bf.kai, nf.kai);
		fb.mother = role == MOTHER;
		fb.contact = inContact(b.a, nurser->a);
		fb.milk = fb.feeds ? readyToGive(nurser->mon, nurser->c) : 0.0f;
		const float hunger = hungerOf(b.c);
		// a father's pull toward a hungry baby with no mother about
		if (role == WET_NURSE && hunger >= START_HUNGER) {
			const float d = std::hypot(middleX(nurser->a) - middleX(b.a), feetY(nurser->a) - feetY(b.a));
			auto o = s_orphans.find(nurser->mon);
			if (d <= ORPHAN_REACH && (o == s_orphans.end() || d < o->second.distance))
				s_orphans[nurser->mon] = Orphan{bmon, AgentRef(b.a), hunger, d};
		}
		// the session, if one is going on
		auto si = s_sessions.find(bmon);
		if (si != s_sessions.end() && si->second.nurser != nurser->mon)
			endSession(bmon, "another nurser now"), si = s_sessions.end();
		const bool awake = !b.c->isAsleep() && !b.c->isUnconscious() && !held(b.a) && !held(nurser->a) && !nurser->c->isUnconscious();
		if (si != s_sessions.end()) {
			Session& s = si->second;
			const char* why = nullptr;
			if (!awake)
				why = "asleep or carried";
			else if (!inContact(b.a, nurser->a, 12.0f))
				why = "apart";
			else if (startled(b.c) || startled(nurser->c))
				why = "startled";
			else if (s.feeding && hunger < STOP_HUNGER)
				why = "full";
			else if (s.feeding && storeOf(nurser->mon, nurser->c) < 0.01f)
				why = "no milk left";
			else if (s.feeding && nurser->c->getChemical(70) + nurser->c->getChemical(72) < 5)
				why = "nothing left to give";
			else if (world.tickcount >= s.start + (s.feeding ? MAX_TICKS : COMFORT_TICKS))
				why = "long enough";
			if (why)
				endSession(bmon, why);
			else
				fb.nursing = true;
		} else if (awake && fb.contact && !startled(b.c) && !startled(nurser->c) && world.tickcount >= s_restUntil[bmon]) {
			const bool wantsMilk = fb.feeds && hunger >= START_HUNGER && fb.milk > 0;
			const bool wantsComfort = !fb.feeds && (hunger >= START_HUNGER || b.c->getDrive(7) / 255.0f >= LONELY_START);
			if (wantsMilk || wantsComfort) {
				Session s;
				s.nurser = nurser->mon;
				s.nurserAgent = AgentRef(nurser->a);
				s.babyAgent = AgentRef(b.a);
				s.feeding = wantsMilk;
				s.kaiMilk = wantsMilk && bf.kai;
				s.wet = role == WET_NURSE;
				s.start = s.lastDose = world.tickcount;
				s.milkSeen = b.c->getChemical(MILK) + b.c->getChemical(MATERNAL_PHEROMONE);
				// snug beside them, on its side of them, facing them
				const bool east = middleX(nurser->a) >= middleX(b.a);
				s.east = east;
				s.offset = (east ? -1.0f : 1.0f) * (0.3f * widthOf(nurser->a) + 0.3f * widthOf(b.a));
				holdTogether(s, b.a, nurser->a);
				suckling(b.a, true, east);
				const Sound snd = suckleSound(b.a->genus);
				b.a->playAudio(snd.name, true, false, snd.pitch);
				fmt::print("* NURSING t{}: {} nurses at {} ({}{}; hunger {:.2f}, store {:.2f} of {:.0f} sips, rich milk {})\n", world.tickcount, bmon, nurser->mon,
					role == MOTHER ? "mother" : "wet nurse", wantsMilk ? (s.kaiMilk ? ", milk" : ", nourishment") : ", comfort only", hunger,
					storeOf(nurser->mon, nurser->c), supplyFor(Heredity::copies(nurser->mon, "richmilk")).store, Heredity::copies(nurser->mon, "richmilk"));
				s_sessions[bmon] = s;
				fb.nursing = true;
				if (wantsMilk && ++s_feeds[bmon] == 1)
					Achievements::note("first_feed", bmon);
				if (role == WET_NURSE)
					Achievements::note("wet_nurse", nurser->mon);
			}
		}
		s_forBaby[bmon] = fb;
	}
	// sessions whose baby is gone, grown or no longer has a nurser
	for (auto it = s_sessions.begin(); it != s_sessions.end();) {
		const std::string baby = it->first;
		++it;
		if (!s_forBaby.count(baby))
			endSession(baby, "no nurser now");
	}
	// a baby who nursed well grows into a child (Weaned)
	for (auto& [mon, n] : s_feeds)
		if (n >= 3 && !s_weaned.count(mon)) {
			auto it = live.find(mon);
			if (it != live.end() && (int)it->second.c->getStage() >= 1) {
				s_weaned.insert(mon);
				Achievements::note("weaned", mon);
			}
		}
}

} // namespace

bool milkOnly(oldCreature* c) {
	if (off() || engine.version != 2 || !c)
		return false;
	auto g = c->getGenome();
	const int stage = (int)c->getStage();
	if (!g || stage > 1) // (every known genome has its digestion by Child)
		return false;
	auto& kept = s_milkOnly[g.get()];
	if (kept.first.lock() != g)
		kept = {g, {}};
	auto it = kept.second.find(stage);
	if (it == kept.second.end())
		it = kept.second.emplace(stage, milkOnly(*g, c->isFemale(), stage)).first;
	return it->second && !s_noMilk.count(world.history ? world.history->findMoniker(g) : std::string());
}

bool seeksMilk(oldCreature* c) {
	if (off() || engine.version != 2 || !c || (int)c->getStage() != 0 || !world.history)
		return false;
	return s_seekers.count(world.history->findMoniker(c->getGenome())) > 0;
}

float motherPull(const std::string& mother) {
	auto it = s_pull.find(mother);
	return it == s_pull.end() ? 0.0f : it->second;
}

void reset() {
	s_milkOnly.clear();
	s_noMilk.clear();
	s_seekers.clear();
	s_pull.clear();
	for (auto& [baby, s] : s_sessions) {
		if (Agent* b = s.babyAgent.get())
			suckling(b, false, false);
		if (Agent* n = s.nurserAgent.get())
			suckling(n, false, false);
	}
	s_facts.clear();
	s_stores.clear();
	s_sessions.clear();
	s_restUntil.clear();
	s_forBaby.clear();
	s_orphans.clear();
	s_fathers.clear();
	s_fathersAt = 0;
	s_oxytocinGiven.clear();
	s_feeds.clear();
	s_weaned.clear();
	s_frac.clear();
}

void tick() {
	if (off() || engine.version != 2 || !world.history)
		return;
	if (world.tickcount % SCAN_TICKS == 0)
		scan();
	// a second of nursing at a time
	for (auto it = s_sessions.begin(); it != s_sessions.end(); ++it) {
		Session& s = it->second;
		if (Agent* b = s.babyAgent.get())
			if (Agent* n = s.nurserAgent.get())
				holdTogether(s, b, n);
		if (world.tickcount < s.lastDose + TICKS_PER_SECOND)
			continue;
		s.lastDose = world.tickcount;
		Live b{s.babyAgent.get(), creatureOf(s.babyAgent.get()), it->first, nullptr};
		Live n{s.nurserAgent.get(), creatureOf(s.nurserAgent.get()), s.nurser, nullptr};
		if (usable(b.a, b.c) && usable(n.a, n.c)) {
			dose(s, b, n);
			const Sound snd = suckleSound(b.a->genus);
			b.a->playAudio(snd.name, true, false, snd.pitch);
		}
	}
}

void hatched(std::shared_ptr<Agent> baby, const std::string& moniker) {
	if (off() || !baby || moniker.empty() || !world.history || !world.history->hasMoniker(moniker) || s_oxytocinGiven.count(moniker))
		return;
	const std::string mother = world.history->getMoniker(moniker).mother;
	if (mother.empty() || !world.history->hasMoniker(mother))
		return;
	Agent* m = world.history->getMoniker(mother).owner.get();
	oldCreature* mc = creatureOf(m);
	if (!usable(m, mc) || !mc->isFemale())
		return;
	const Facts& f = factsOf(mother, mc);
	if (!f.oxytocin || f.layingOxy <= 0)
		return;
	s_oxytocinGiven.insert(moniker);
	mc->addChemical(OXYTOCIN, (unsigned char)std::min(255, f.layingOxy));
	fmt::print("* NURSING t{}: {} hatched; their mother {} given Oxytocin {} (now {})\n", world.tickcount, moniker, mother, f.layingOxy, (int)mc->getChemical(OXYTOCIN));
}

bool forBaby(const std::string& baby, ForBaby& out) {
	if (off())
		return false;
	auto it = s_forBaby.find(baby);
	if (it == s_forBaby.end())
		return false;
	out = it->second;
	return true;
}

bool nursingNow(const std::string& nurser, std::string& baby, AgentRef& agent) {
	if (off())
		return false;
	for (auto& [b, s] : s_sessions)
		if (s.nurser == nurser) {
			baby = b;
			agent = s.babyAgent;
			return true;
		}
	return false;
}

bool hungryOrphanNear(const std::string& father, std::string& baby, AgentRef& agent, float& hunger) {
	if (off())
		return false;
	auto it = s_orphans.find(father);
	if (it == s_orphans.end())
		return false;
	baby = it->second.baby;
	agent = it->second.agent;
	hunger = it->second.hunger;
	return true;
}

bool parentCellByProximity(oldCreature* c) {
	if (off() || !c || (int)c->getStage() != 0 || !world.history)
		return true;
	const std::string mon = world.history->findMoniker(c->getGenome());
	return mon.empty() || !factsOf(mon, c).milkRoute;
}

bool milkCellLit(oldCreature* c) {
	if (off() || !c || !world.history)
		return false;
	auto it = s_sessions.find(world.history->findMoniker(c->getGenome()));
	return it != s_sessions.end() && it->second.kaiMilk;
}

void setStore(const std::string& nurser, float share) {
	Agent* a = world.history && world.history->hasMoniker(nurser) ? world.history->getMoniker(nurser).owner.get() : nullptr;
	storeOf(nurser, creatureOf(a));
	s_stores[nurser].sips = std::clamp(share, 0.0f, 1.0f) * supplyFor(Heredity::copies(nurser, "richmilk")).store;
}

std::string describe(const std::string& mon) {
	Agent* a = world.history && world.history->hasMoniker(mon) ? world.history->getMoniker(mon).owner.get() : nullptr;
	oldCreature* c = creatureOf(a);
	const int copies = Heredity::copies(mon, "richmilk");
	std::string out = fmt::format("rich milk {} cop{}, store {:.2f} of {:.0f} sips", copies, copies == 1 ? "y" : "ies", storeOf(mon, c), supplyFor(copies).store);
	if (c) {
		const Facts& f = factsOf(mon, c);
		out += fmt::format(", kai-type {}, uses oxytocin {} (laying {}), milk route {}", f.kai, f.oxytocin, f.layingOxy, f.milkRoute);
	}
	if (const int seek = Heredity::copies(mon, "milkseeking"))
		out += fmt::format(", milk-seeking {}", seek);
	if (auto it = s_forBaby.find(mon); it != s_forBaby.end())
		out += fmt::format("; nurser {} ({}{}{}{})", it->second.who, it->second.mother ? "mother" : "wet nurse", it->second.feeds ? ", feeds" : ", comfort only",
			it->second.contact ? ", in contact" : "", it->second.nursing ? ", nursing" : "");
	if (world.history && world.history->hasMoniker(mon))
		if (auto* sk = dynamic_cast<SkeletalCreature*>(world.history->getMoniker(mon).owner.get()))
			out += fmt::format("; suckling {} (east {}), {}", sk->isSuckling(), sk->suckleEast, sk->headState());
	return out;
}

} // namespace Nursing
