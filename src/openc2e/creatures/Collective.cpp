// The collective: Borg Norns' way of life, from their genes. See
// Collective.h.

#include "Collective.h"

#include "Agent.h"
#include "AgentRef.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "common/io/SpanReader.h"
#include "common/io/VectorWriter.h"
#include "creatures/Achievements.h"
#include "creatures/Assimilation.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Drying.h"
#include "creatures/Experiments.h"
#include "creatures/Pheromones.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <set>

namespace Collective {

const char* const GERM = "collective";

namespace {

// ---- tuning (our own) ----
const unsigned int STEP = 50; // its work is done every five seconds
const unsigned int DAY = 18000; // a game day
const float LEARNED = 0.5f; // each blow after the first hurts this much of the last
const int KNOWN_BLOWS = 5; // from this many on, an attacker does no harm
const float SHIELD_TAKES = 0.2f; // an attacker assimilated for it
const float LINK_FAILS = 1.0f / 7200; // a step: about once in twenty game days
const int CUT_PAIN = 90, CUT_LONELY = 200; // Pain and Loneliness rise to these while cut off
const float RELINK_REACH = 160, RELINK_CHANCE = 0.05f; // a step beside another
const float BEAM_CHANCE = 1.0f / 40; // a step, once rested from the last
const unsigned int BEAM_REST = 3000;
const float BEAM_FROM = 500; // (nearer than this, they walk)
const float HUNT_CHANCE = 1.0f / 24, HUNT_REACH = 420; // a step with someone near to take
const unsigned int HUNT_TICKS = 300;
const float SPEAK_CHANCE = 1.0f / 90; // a step
const unsigned int BEAM_TICKS = 10, SHIELD_TICKS = 14; // the light going up, and down
const int BEAM_RGB[3] = {130, 255, 190}, SHIELD_RGB[3] = {120, 255, 120};

// the chemicals that are the collective's own (the game's norns use none)
const std::set<int> OWN = {60, LINK_BREAKER, ID, 82, NANOPROBES, 84, 85, 86, 87, 88, 89, DRONE, 200};

const char* const KIND_KEYS[3] = {"collective-takes-norns", "collective-takes-grendels", "collective-takes-ettins"};

// (plain pointers, good only until the next object goes: looked over again
// (look) before each use of the list, and never kept)
struct Body {
	Agent* a = nullptr;
	oldCreature* c = nullptr;
	std::string mon;
	Link link = Link::NONE;
};
// as last looked, every STEP
std::vector<Body> s_bodies;
std::map<int, Link> s_link; // by UNID
std::set<int> s_eased; // by UNID: those whose link-breaker comes to nothing (eases)
bool s_anyLinked = false;
unsigned int s_lookedAt = 0;
bool s_looked = false;

struct Lost {
	unsigned int at = 0; // world tick
	bool free = false;
};
std::map<std::string, Lost> s_lost; // moniker: those without the link
struct Known {
	int blows = 0;
	unsigned int at = 0;
};
std::map<std::string, Known> s_attackers; // moniker: what they have learned of it
std::map<std::string, unsigned int> s_beamed; // moniker: when it last did
bool s_met = false; // this world has had one

struct Light {
	AgentRef who;
	bool beam = false;
	unsigned int from = 0;
	AgentRef to; // (a beam: beside whom, once the light is up)
	bool moved = false;
	int drawn = -1;
};
std::map<int, Light> s_lights; // by UNID

// whose genes were found to be the collective's, or not
struct Genes {
	const genomeFile* g = nullptr;
	size_t count = 0;
	bool yes = false;
	bool some = false; // some of them, if not enough
	bool broody = false; // 199 is its own Broodiness (the Kai Norns' genes)
};
std::map<std::string, Genes> s_genes;

bool usesChem(const genomeFile& g, int chem);

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_COLLECTIVE") != nullptr;
	return w;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = a ? dynamic_cast<CreatureAgent*>(a) : nullptr;
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(oldCreature* c) {
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

std::shared_ptr<Agent> agentOf(const std::string& mon) {
	return !mon.empty() && world.history && world.history->hasMoniker(mon) ? world.history->getMoniker(mon).owner.lock() : nullptr;
}

// a line in its life story and the world's history (player-visible: British)
void tellStory(const std::string& mon, const std::string& sentence) {
	if (!mon.empty() && world.history && world.history->hasMoniker(mon)) {
		world.history->tell(mon, storyEntry::cryolab, "", sentence);
		world.history->chronicle(lifeLogEntry::cryolab, mon, sentence);
	}
}

int kindOf(Agent* a) {
	return a->genus == 2 ? 1 : a->genus == 3 ? 2 : 0; // (geats with the norns)
}

float midX(Agent* a) { return a->x + a->getWidth() / 2.0f; }
float feetY(Agent* a) { return a->y + a->getHeight(); }

bool hasGenes(oldCreature* c, const std::string& mon) {
	auto g = c->getGenome();
	if (!g)
		return false;
	Genes& k = s_genes[mon];
	if (k.g != g.get() || k.count != g->genes.size())
		k = Genes{g.get(), g->genes.size(), genesOf(*g, c->isFemale()), someGenesOf(*g), usesChem(*g, DRONE) && usesChem(*g, 194)};
	return k.yes;
}

void look() {
	s_bodies.clear();
	s_link.clear();
	s_eased.clear();
	s_anyLinked = false;
	s_looked = true;
	s_lookedAt = world.tickcount;
	if (engine.version != 2 || !world.history)
		return;
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a->family != 4)
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive())
			continue;
		Body b;
		b.a = a.get();
		b.c = c;
		b.mon = monikerOf(c);
		if (b.mon.empty())
			continue;
		if (hasGenes(c, b.mon)) {
			auto it = s_lost.find(b.mon);
			b.link = it == s_lost.end() ? Link::LINKED : it->second.free ? Link::FREE : Link::CUT;
			s_link[a->getUNID()] = b.link;
			s_anyLinked |= b.link == Link::LINKED;
		}
		if (s_genes[b.mon].some) {
			s_eased.insert(a->getUNID());
			c->setChemicalLevel(LINK_BREAKER, 0);
		}
		s_bodies.push_back(b);
	}
}

void says(Agent* a, oldCreature* c, const std::string& line) {
	if (Experiments::frozen(a) || c->isAsleep() || c->isUnconscious())
		return;
	Utterance u;
	u.shown = u.spoken = line;
	creatureSays(a, (int)c->getStage(), u);
}

void light(Agent* a, bool beam, Agent* to = nullptr) {
	Light& l = s_lights[a->getUNID()];
	if (l.beam && l.who.get() == a)
		return; // (on its way)
	l = Light();
	l.who = AgentRef(a);
	l.beam = beam;
	l.from = world.tickcount;
	if (to)
		l.to = AgentRef(to);
}

// may this one be assimilated by a blow? (Assimilation asks the rest)
bool mayTake(const Body& b) {
	return b.link == Link::NONE && takesKind(kindOf(b.a)) && !Assimilation::curedOf(b.mon, GERM) && !b.a->invehicle && !Experiments::frozen(b.a);
}

const Body* bodyOf(Agent* a) { // (after a look)
	for (auto& b : s_bodies)
		if (b.a == a)
			return &b;
	return nullptr;
}

bool take(Agent* victim, Agent* by) {
	look();
	const Body* v = bodyOf(victim);
	if (!v || !mayTake(*v))
		return false;
	const std::string mon = v->mon;
	std::string why;
	const bool taken = Assimilation::collectiveBlow(victim, by, &why);
	if (watching())
		fmt::print("* COLLECTIVE t{} {} hit by {}: {}\n", world.tickcount, mon, monikerOf(creatureOf(by)), taken ? "assimilation begins" : why);
	return taken;
}

void cut(const std::string& mon, Agent* a, const char* why) {
	if (s_lost.count(mon))
		return;
	s_lost[mon] = Lost{world.tickcount, false};
	if (a)
		s_link[a->getUNID()] = Link::CUT;
	if (oldCreature* c = creatureOf(a)) {
		c->setChemicalLevel(DRONE, 0);
		says(a, c, "where are you all?");
	}
	fmt::print("* COLLECTIVE t{} {} lost the link ({})\n", world.tickcount, mon, why);
	tellStory(mon, "Lost the link to the collective, and was alone");
}

void relink(const std::string& mon, Agent* a, const std::string& by) {
	if (!s_lost.erase(mon))
		return;
	if (a)
		s_link[a->getUNID()] = Link::LINKED;
	if (oldCreature* c = creatureOf(a))
		says(a, c, "we are one again");
	fmt::print("* COLLECTIVE t{} {} linked again by {}\n", world.tickcount, mon, by);
	tellStory(mon, "Was linked to the collective again");
}

// What mends it, every STEP. Their genes also give nearly every chemical a
// half-life that never ends (BG07 and BG08 alike), so a pain, a fright or a
// lonely spell would last for good; their COB dosed the pain away. Here it
// passes as another creature's does, and quicker for the linked: they are
// never alone.
void mend(oldCreature* c, Link link) {
	const bool asleep = c->isAsleep();
	auto lower = [&](int chem, int by) {
		const int v = c->getChemical((unsigned char)chem);
		if (v > 0)
			c->setChemicalLevel((unsigned char)chem, (unsigned char)std::max(0, v - by));
	};
	for (int k = 0; k < 8; k++)
		if (c->getChemical((unsigned char)(248 + k)) > 0) {
			c->addChemical((unsigned char)(240 + k), asleep ? 6 : 2); // (the antibody to it)
			lower(248 + k, asleep ? 8 : 2);
		}
	for (int toxin : {234, 235, 236}) // (sleep, fever, and the unnamed toxin)
		lower(toxin, asleep ? 8 : 2);
	lower(14, asleep ? 6 : 1); // (Injury)
	if (link == Link::CUT) {
		if (c->getChemical(1) > CUT_PAIN)
			lower(1, 20);
		return;
	}
	if (asleep) // (Tiredness, Sleepiness: rested in two or three minutes)
		lower(6, 8), lower(7, 8);
	lower(1, asleep ? 40 : 20); // (Pain)
	lower(10, 10); // (Fear)
	lower(17, 6); // (Stress)
	lower(8, link == Link::LINKED ? 12 : 4); // (Loneliness)
	lower(9, 6); // (Crowded)
	lower(12, 4); // (Anger)
}

// beside `to`, on the same floor; false if there is no room for it
bool moveBeside(Agent* a, Agent* to) {
	if (to->isDying() || to->carriedby || to->invehicle || !world.map || Drying::inWater(to))
		return false;
	const float feet = feetY(to);
	for (float dx : {-46.0f, 46.0f, -80.0f, 80.0f, -24.0f, 24.0f}) {
		const float x = midX(to) + dx;
		auto room = world.map->roomAt(x, feet - 6);
		if (!room || std::fabs(room->floorYatX(x) - feet) > 24)
			continue;
		a->moveTo(x - a->getWidth() / 2.0f, room->floorYatX(x) - a->getHeight() - 1);
		a->velx = a->vely = 0;
		return true;
	}
	return false;
}

// go after someone to take (the mind weighs it, as it does standing up for a
// friend: HomeostatMind::addDefend)
void hunt(const Body& b, const Body& o) {
	b.c->defendFrom = AgentRef(o.a);
	b.c->defendUntil = world.worldtickcount + HUNT_TICKS;
	b.c->defendFor = GERM;
	b.c->defendWeight = 1.5f;
	if (watching())
		fmt::print("* COLLECTIVE t{} {} goes after {}\n", world.tickcount, b.mon, o.mon);
}

void maybeHunt(const Body& b) {
	if ((int)b.c->getStage() < 2 || b.c->isAsleep() || b.c->isUnconscious() || b.a->invehicle || b.a->carriedby || rand_float(0, 1) > HUNT_CHANCE)
		return;
	const Body* best = nullptr;
	float at = HUNT_REACH;
	for (auto& o : s_bodies) {
		if (!mayTake(o) || (int)o.c->getStage() == 0 || Assimilation::infoOf(o.mon) || std::fabs(feetY(o.a) - feetY(b.a)) > 90)
			continue;
		const float d = std::fabs(midX(o.a) - midX(b.a));
		if (d < at)
			at = d, best = &o;
	}
	if (best)
		hunt(b, *best);
}

bool aloft(Agent* a) { // (Flying.cpp: nobody beams out of, or into, the air)
	auto* sc = dynamic_cast<SkeletalCreature*>(a);
	return sc && sc->flying();
}

bool canBeam(const Body& b) {
	return b.link == Link::LINKED && (int)b.c->getStage() >= 2 && !b.c->isAsleep() && !b.c->isUnconscious() && !b.a->carriedby && !b.a->invehicle && b.c->getPregnant() == 0 &&
		   !Drying::inWater(b.a) && !Experiments::frozen(b.a) && !aloft(b.a);
}

void maybeBeam(const Body& b) {
	auto it = s_beamed.find(b.mon);
	if ((it != s_beamed.end() && world.tickcount - it->second < BEAM_REST) || !canBeam(b) || rand_float(0, 1) > BEAM_CHANCE)
		return;
	std::vector<const Body*> to;
	for (auto& o : s_bodies) {
		if (!mayTake(o) || Assimilation::infoOf(o.mon) || o.a->carriedby || Drying::inWater(o.a) || aloft(o.a))
			continue;
		const float d = std::hypot(midX(o.a) - midX(b.a), o.a->y - b.a->y);
		if (d < BEAM_FROM)
			return; // (someone is near enough to walk to)
		to.push_back(&o);
	}
	if (to.empty())
		return;
	const Body* o = to[rand_size_t(0, to.size() - 1)];
	s_beamed[b.mon] = world.tickcount;
	light(b.a, true, o->a);
	b.a->playAudio("zcbm", false, false);
	if (watching())
		fmt::print("* COLLECTIVE t{} {} beams to {}\n", world.tickcount, b.mon, o->mon);
}

// the lights: up to full, and down again (a beam moves at the top)
void tickLights() {
	for (auto it = s_lights.begin(); it != s_lights.end();) {
		Light& l = it->second;
		auto a = l.who.lock();
		auto* sc = dynamic_cast<SkeletalCreature*>(a.get());
		const unsigned int t = world.tickcount - l.from;
		if (!a || a->isDying() || !sc) {
			it = s_lights.erase(it);
			continue;
		}
		if (l.beam && !l.moved && t >= BEAM_TICKS) {
			l.moved = true;
			auto to = l.to.lock();
			if (to && !a->carriedby && !a->invehicle && !aloft(a.get()) && !aloft(to.get()) && moveBeside(a.get(), to.get())) {
				look();
				const Body *b = bodyOf(a.get()), *o = bodyOf(to.get());
				if (b && o && mayTake(*o) && (int)o->c->getStage() > 0)
					hunt(*b, *o);
			}
		}
		int rgb[3];
		const int now = (int)std::lround(glow(a.get(), rgb) * 5); // (in fifths: each its own pictures)
		if (now != l.drawn) {
			l.drawn = now;
			sc->skeletonInit();
			sc->recalculateSkeleton();
		}
		it = t > (l.beam ? 2 * BEAM_TICKS : SHIELD_TICKS) ? s_lights.erase(it) : std::next(it);
	}
}

void report() {
	static const char* r = devenv("OPENC2E_COLLECTIVE_REPORT");
	if (!r)
		return;
	std::stringstream ss(r);
	std::string t;
	bool now = false;
	while (std::getline(ss, t, ','))
		now |= !t.empty() && (unsigned int)atol(t.c_str()) == world.tickcount;
	if (!now)
		return;
	look();
	static const char* const words[] = {"-", "linked", "cut off", "free"};
	int of[4] = {0, 0, 0, 0};
	for (auto& b : s_bodies) {
		of[(int)b.link]++;
		if (b.link != Link::NONE)
			fmt::print("* COLLECTIVE REPORT t{} {} {} genus {} stage {} id {} probes {} nanites {} link-breaker {} drone {} pain {} lonely {} at {:.0f},{:.0f}\n", world.tickcount, b.mon, words[(int)b.link], (int)b.a->genus,
				(int)b.c->getStage(), (int)b.c->getChemical(ID), (int)b.c->getChemical(NANOPROBES), (int)b.c->getChemical(60), (int)b.c->getChemical(LINK_BREAKER), (int)b.c->getChemical(DRONE), (int)b.c->getDrive(0), (int)b.c->getDrive(6), b.a->x, b.a->y);
	}
	fmt::print("* COLLECTIVE REPORT t{}: {} linked, {} cut off, {} free, {} others\n", world.tickcount, of[1], of[2], of[3], of[0]);
}

} // namespace

// ---- genes --------------------------------------------------------------------

namespace {
bool forThem(const gene& x, bool female) {
	return !x.header.flags.notexpressed && !(female && x.header.flags.maleonly) && !(!female && x.header.flags.femaleonly);
}

// which of these chemicals a gene has to do with
bool uses(const gene* g, const std::set<int>& OWN) {
	if (auto* r = dynamic_cast<const bioReactionGene*>(g))
		return OWN.count(r->reactant[0]) || OWN.count(r->reactant[1]) || OWN.count(r->reactant[2]) || OWN.count(r->reactant[3]);
	if (auto* e = dynamic_cast<const bioEmitterGene*>(g))
		return OWN.count(e->chemical) > 0;
	if (auto* e = dynamic_cast<const bioReceptorGene*>(g))
		return OWN.count(e->chemical) > 0;
	if (auto* i = dynamic_cast<const bioInitialConcentrationGene*>(g))
		return OWN.count(i->chemical) > 0;
	if (auto* s = dynamic_cast<const creatureStimulusGene*>(g)) {
		for (int k = 0; k < 4; k++)
			if (s->amounts[k] > 0 && OWN.count(s->drives[k]))
				return true;
		return false;
	}
	if (auto* n = dynamic_cast<const creatureInstinctGene*>(g))
		return OWN.count(n->drive) > 0;
	return false;
}

bool usesOwn(const gene* g) {
	return uses(g, OWN);
}

bool isPigment(const gene* g) {
	return dynamic_cast<const creaturePigmentGene*>(g) || dynamic_cast<const creaturePigmentBleedGene*>(g);
}

bioHalfLivesGene* halfLivesOf(const genomeFile& g) { // (the last is the one used)
	bioHalfLivesGene* h = nullptr;
	for (auto& gp : g.genes)
		if (auto* x = dynamic_cast<bioHalfLivesGene*>(gp.get()); x && !x->header.flags.notexpressed)
			h = x;
	return h;
}
bool usesChem(const genomeFile& g, int chem) {
	return std::any_of(g.genes.begin(), g.genes.end(), [&](const std::unique_ptr<gene>& x) { return uses(x.get(), {chem}); });
}
} // namespace

bool someGenesOf(const genomeFile& g) {
	for (auto& gp : g.genes)
		if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get()); r && (r->reactant[2] == NANOPROBES || r->reactant[3] == NANOPROBES))
			return true;
	const bioHalfLivesGene* h = halfLivesOf(g);
	return h && h->halflives[ID] > 0 && h->halflives[NANOPROBES] > 0;
}

bool genesOf(const genomeFile& g, bool female) {
	const bioHalfLivesGene* halves = nullptr;
	bool id = false, probes = false;
	for (auto& gp : g.genes) {
		if (!forThem(*gp, female))
			continue;
		if (auto* h = dynamic_cast<const bioHalfLivesGene*>(gp.get()))
			halves = h;
		else if (auto* e = dynamic_cast<const bioEmitterGene*>(gp.get()))
			id |= e->chemical == ID;
		else if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get()))
			for (int k = 2; k < 4; k++) // (what it makes)
				id |= r->reactant[k] == ID, probes |= r->reactant[k] == NANOPROBES;
	}
	return id && probes && halves && halves->halflives[ID] > 0 && halves->halflives[NANOPROBES] > 0;
}

GeneGraft graft(genomeFile& to, const genomeFile& from) {
	GeneGraft out;
	// their organ: the one whose reactions renew the nanoprobes
	const gene *organ = nullptr, *here = nullptr;
	for (auto& gp : from.genes) {
		if (auto* o = dynamic_cast<const organGene*>(gp.get()))
			here = const_cast<organGene*>(o)->isBrain() ? here : o;
		else if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get()); r && (r->reactant[2] == NANOPROBES || r->reactant[3] == NANOPROBES) && !organ)
			organ = here;
	}
	bioHalfLivesGene *th = halfLivesOf(to), *fh = halfLivesOf(from);
	if (!organ || !th || !fh)
		return out;
	// copied as they would be written, the organ first and its chemistry after
	// (read before the new genes are there: what its own genes use)
	VectorWriter w;
	const char magic[4] = {'d', 'n', 'a', (char)('0' + to.getVersion())};
	w.write(magic, 4);
	w << *organ;
	for (auto& gp : from.genes)
		if (usesOwn(gp.get()))
			w << *gp;
	for (auto& gp : from.genes)
		if (isPigment(gp.get()) && !gp->header.flags.notexpressed)
			w << *gp;
	w.write("gend", 4);
	genomeFile copy;
	SpanReader r(std::span<const uint8_t>(w.vector().data(), w.vector().size()));
	r >> copy;
	for (size_t i = 0; i < to.genes.size(); i++)
		if (isPigment(to.genes[i].get()) && !to.genes[i]->header.flags.notexpressed) {
			to.genes[i]->header.flags.notexpressed = true;
			out.pigments.push_back((int)i);
		}
	for (int chem : OWN) {
		// (one that its own genes use for something else, as the Kai Norns'
		// do 199, keeps its own)
		if (usesChem(to, chem))
			continue;
		out.halfLives.push_back({chem, th->halflives[chem]});
		th->halflives[chem] = fh->halflives[chem];
	}
	for (auto& gp : copy.genes) {
		to.genes.push_back(std::move(gp));
		out.genes++;
	}
	return out;
}

std::vector<std::unique_ptr<gene>> ungraft(genomeFile& g, const GeneGraft& was) {
	std::vector<std::unique_ptr<gene>> gone;
	if (!was.any() || (size_t)was.genes >= g.genes.size())
		return gone;
	const size_t first = g.genes.size() - (size_t)was.genes;
	if (!dynamic_cast<organGene*>(g.genes[first].get()))
		return gone; // (not as it was left)
	for (size_t i = first; i < g.genes.size(); i++)
		gone.push_back(std::move(g.genes[i]));
	g.genes.resize(first);
	for (int i : was.pigments)
		if (i >= 0 && (size_t)i < g.genes.size() && isPigment(g.genes[(size_t)i].get()))
			g.genes[(size_t)i]->header.flags.notexpressed = false;
	if (auto* h = halfLivesOf(g))
		for (auto& [chem, v] : was.halfLives)
			if (chem >= 0 && chem < 256)
				h->halflives[chem] = (uint8_t)v;
	return gone;
}

// "GENES chem:was,... index,..." ("-" for none)
std::string write(const GeneGraft& g) {
	std::string h, p;
	for (auto& [c, v] : g.halfLives)
		h += fmt::format("{}{}:{}", h.empty() ? "" : ",", c, v);
	for (int i : g.pigments)
		p += fmt::format("{}{}", p.empty() ? "" : ",", i);
	return fmt::format("{} {} {}", g.genes, h.empty() ? "-" : h, p.empty() ? "-" : p);
}

GeneGraft read(const std::string& s) {
	GeneGraft g;
	std::istringstream l(s);
	std::string h, p, t;
	if (!(l >> g.genes >> h >> p))
		return GeneGraft();
	std::istringstream hs(h), ps(p);
	while (std::getline(hs, t, ',')) {
		int c, v;
		if (sscanf(t.c_str(), "%d:%d", &c, &v) == 2)
			g.halfLives.push_back({c, v});
	}
	while (std::getline(ps, t, ','))
		if (t != "-" && !t.empty())
			g.pigments.push_back(atoi(t.c_str()));
	return g;
}

// ---- the living ---------------------------------------------------------------

Link linkOf(Agent* creature) {
	if (!creature || s_link.empty())
		return Link::NONE;
	auto it = s_link.find(creature->getUNID());
	return it == s_link.end() ? Link::NONE : it->second;
}

bool linked(Agent* creature) {
	return linkOf(creature) == Link::LINKED;
}

bool anyLinked() {
	return s_anyLinked;
}

bool eases(Agent* creature, unsigned char chem) {
	return chem == LINK_BREAKER && creature && !s_eased.empty() && s_eased.count(creature->getUNID());
}

std::shared_ptr<genomeFile> genomeToGive() {
	look();
	for (auto& b : s_bodies)
		if (b.link == Link::LINKED && b.a && !b.a->isDying())
			return b.c->getGenome();
	return nullptr;
}

bool known() {
	return s_met;
}

bool takesKind(int kind) {
	if (kind < 0 || kind > 2)
		return false;
	const std::string v = readPlayerSetting(KIND_KEYS[kind]);
	return v.empty() ? kind == 0 : v == "1";
}

void setTakesKind(int kind, bool on) {
	if (kind >= 0 && kind <= 2)
		writePlayerSetting(KIND_KEYS[kind], on ? "1" : "0");
}

float shield(Agent* creature, Agent* by) {
	if (!creature || !by || by == creature || by->family != 4)
		return 1.0f;
	oldCreature *c = creatureOf(creature), *bc = creatureOf(by);
	if (!c || !bc)
		return 1.0f;
	const bool one = linked(creature);
	if (one && linked(by))
		return 1.0f;
	// (they do not hurt one who is already becoming one of them)
	if (Assimilation::Info info; !one && linked(by) && Assimilation::infoOf(monikerOf(c), &info) && info.germ == GERM)
		return 0;
	const float share = one ? LEARNED : Pheromones::shieldFor(creature, c);
	if (share >= 1.0f)
		return 1.0f;
	const std::string mon = monikerOf(c), who = monikerOf(bc);
	Known& kn = s_attackers[(one ? std::string(GERM) : mon) + "/" + who];
	if (kn.blows && world.tickcount - kn.at > DAY)
		kn = Known();
	float hurts = std::pow(share, (float)kn.blows);
	if ((one && kn.blows >= KNOWN_BLOWS) || hurts < 0.03f)
		hurts = 0;
	kn.blows++;
	kn.at = world.tickcount;
	if (watching())
		fmt::print("* COLLECTIVE t{} {} {} from {}: blow {} hurts {:.0f}%\n", world.tickcount, mon, one ? "shielded by the collective" : "shielded", who, kn.blows, hurts * 100);
	if (hurts < 1.0f) {
		light(creature, false);
		creature->playAudio("zcsh", false, false);
	}
	if (one && kn.blows == KNOWN_BLOWS + 1) {
		says(creature, c, "we have adapted");
		Achievements::note("we_have_adapted", mon);
	}
	if (one && rand_float(0, 1) < SHIELD_TAKES)
		take(by, creature);
	return hurts;
}

void blow(Agent* creature, Agent* by) {
	if (!s_anyLinked || !creature || !by || creature == by || !linked(by))
		return;
	const Link l = linkOf(creature);
	if (l == Link::CUT || l == Link::FREE) {
		relink(monikerOf(creatureOf(creature)), creature, monikerOf(creatureOf(by)));
		return;
	}
	oldCreature* bc = creatureOf(by);
	if (l != Link::NONE || !bc)
		return;
	if (take(creature, by))
		says(by, bc, "you are one of us now");
	if (bc->defendFor == GERM && bc->defendFrom.lock().get() == creature)
		bc->defendFrom.clear(), bc->defendUntil = 0; // (done with this one)
}

void struck(Agent* creature) {
	if (linked(creature))
		cut(monikerOf(creatureOf(creature)), creature, "struck by lightning");
}

void joined(const std::string& moniker) {
	s_genes.erase(moniker);
	s_lost.erase(moniker);
	Achievements::note("one_of_us", moniker);
	look();
}

void freed(const std::string& moniker, Agent* creature) {
	s_genes.erase(moniker);
	s_lost.erase(moniker);
	if (oldCreature* c = creatureOf(creature)) {
		for (int chem : OWN)
			c->setChemicalLevel((unsigned char)chem, 0);
		c->addChemical(8, 90); // (a hard recovery: Loneliness, Tiredness, Stress)
		c->addChemical(6, 70);
		c->addChemical(17, 70);
	}
	look();
}

float glow(Agent* creature, int rgb[3]) {
	if (s_lights.empty() || !creature)
		return 0;
	auto it = s_lights.find(creature->getUNID());
	if (it == s_lights.end() || it->second.who.get() != creature)
		return 0;
	const Light& l = it->second;
	const float t = (float)(world.tickcount - l.from);
	const int* c = l.beam ? BEAM_RGB : SHIELD_RGB;
	rgb[0] = c[0], rgb[1] = c[1], rgb[2] = c[2];
	if (l.beam)
		return std::clamp(1.0f - std::fabs(t - BEAM_TICKS) / BEAM_TICKS, 0.0f, 1.0f);
	return 0.6f * std::clamp(1.0f - t / SHIELD_TICKS, 0.0f, 1.0f);
}

std::string describe(Agent* creature, std::string* name) {
	auto set = [&](const char* n) {
		if (name)
			*name = n;
	};
	// (player-visible: British)
	switch (linkOf(creature)) {
		case Link::LINKED:
			set("Linked to the collective");
			return "One of the collective, by their genes: what one learns, they all learn. A blow from them assimilates; a blow to them teaches them all to shield against whoever struck it. They mend themselves, fastest asleep.";
		case Link::CUT:
			set("Cut off from the collective");
			return "They have lost the link, and it hurts. Another of the collective beside them for a while links them again. Left alone for a day, they become their own person.";
		case Link::FREE:
			set("Free of the collective");
			return "They were cut off long enough to become their own person. They still mend themselves, but assimilate nobody. A blow from one of the collective would link them again.";
		case Link::NONE: break;
	}
	if (oldCreature* c = creatureOf(creature); s_met && c && c->getGenome() && someGenesOf(*c->getGenome())) {
		set("Carries some of the collective's genes");
		return "They inherited some of the collective's genes from a parent, but not all that it takes to be linked. Their young may have the rest.";
	}
	return "";
}

void tick() {
	if (engine.version != 2)
		return;
	if (!s_lights.empty())
		tickLights();
	report();
	if (s_looked && world.tickcount % STEP != 0)
		return;
	look();
	static const char* const LINES[] = {"we are one", "you will be one of us", "we are many, and one", "we learn", "your ways will be ours", "join us", "we are never alone"};
	const std::vector<Body> all = s_bodies; // (what follows may look again)
	for (auto& b : all) {
		if (b.link == Link::NONE)
			continue;
		if (!s_met) {
			s_met = true;
			fmt::print("* COLLECTIVE t{}: this world's first, {}\n", world.tickcount, b.mon);
			Achievements::note("first_contact", b.mon);
		}
		if (Experiments::frozen(b.a))
			continue;
		mend(b.c, b.link);
		if (b.link == Link::LINKED) {
			if (!s_genes[b.mon].broody)
				b.c->setChemicalLevel(DRONE, 255);
			if (rand_float(0, 1) < LINK_FAILS) {
				cut(b.mon, b.a, "it failed");
				continue;
			}
			if ((int)b.c->getStage() > 0 && rand_float(0, 1) < SPEAK_CHANCE)
				says(b.a, b.c, LINES[rand_size_t(0, std::size(LINES) - 1)]);
			maybeHunt(b);
			maybeBeam(b);
			continue;
		}
		b.c->setChemicalLevel(DRONE, 0);
		if (b.link != Link::CUT)
			continue;
		if (b.c->getChemical(1) < CUT_PAIN)
			b.c->addChemical(1, 12);
		if (b.c->getChemical(8) < CUT_LONELY)
			b.c->addChemical(8, 20);
		for (auto& o : all)
			if (o.link == Link::LINKED && std::fabs(midX(o.a) - midX(b.a)) < RELINK_REACH && std::fabs(feetY(o.a) - feetY(b.a)) < 60 && rand_float(0, 1) < RELINK_CHANCE) {
				relink(b.mon, b.a, o.mon);
				break;
			}
		if (auto it = s_lost.find(b.mon); it != s_lost.end() && world.tickcount - it->second.at > DAY) {
			it->second.free = true;
			s_link[b.a->getUNID()] = Link::FREE;
			says(b.a, b.c, "I am me");
			fmt::print("* COLLECTIVE t{} {} is their own person now\n", world.tickcount, b.mon);
			tellStory(b.mon, "Became their own person, a day after the collective lost them");
			Achievements::note("my_own_person", b.mon);
		}
	}
}

void reset() {
	s_bodies.clear();
	s_link.clear();
	s_eased.clear();
	s_anyLinked = s_looked = s_met = false;
	s_lost.clear();
	s_attackers.clear();
	s_beamed.clear();
	s_lights.clear();
	s_genes.clear();
}

// collective met | lost MON AGO cut|free | knows MON BLOWS AGO
// (AGO: ticks since; the world's tick count starts from 0 at each load)
void save(std::ostream& out) {
	if (s_met)
		out << "collective met\n";
	for (auto& [mon, l] : s_lost)
		out << fmt::format("collective lost {} {} {}\n", mon, std::min(world.tickcount - l.at, (unsigned int)DAY + 1), l.free ? "free" : "cut");
	for (auto& [mon, k] : s_attackers)
		if (k.blows && world.tickcount - k.at <= DAY)
			out << fmt::format("collective knows {} {} {}\n", mon, k.blows, world.tickcount - k.at);
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "collective")
		return false;
	std::string what, mon, state;
	l >> what;
	if (what == "met")
		s_met = true;
	else if (what == "lost") {
		Lost x;
		if (l >> mon >> x.at >> state)
			x.at = world.tickcount - x.at, x.free = state == "free", s_lost[mon] = x;
	} else if (what == "knows") {
		Known k;
		if (l >> mon >> k.blows >> k.at)
			k.at = world.tickcount - k.at, s_attackers[mon] = k;
	}
	return true;
}

void risen(const std::string& moniker, const std::string& was) {
	if (auto it = s_lost.find(was); it != s_lost.end() && was != moniker) {
		s_lost[moniker] = it->second;
		s_lost.erase(was);
	}
}

bool director(const std::string& what, Agent* a, Agent* b) {
	look();
	if (!a)
		return false;
	if (what == "blow" && b) {
		StimulusEvent s;
		s.significance = 255;
		s.source = AgentRef(b);
		s.chem = {18, 53, 0, 0};
		s.amount = {60, 20, 0, 0};
		if (oldCreature* c = creatureOf(a))
			c->handleStimulus(s);
		return true;
	}
	if (what == "beam" && b)
		return light(a, true, b), true;
	if (what == "cut")
		return cut(monikerOf(creatureOf(a)), a, "the director"), true;
	if (what == "free") {
		cut(monikerOf(creatureOf(a)), a, "the director");
		s_lost[monikerOf(creatureOf(a))].at = world.tickcount - DAY - 1; // (their own at the next step)
		return true;
	}
	return false;
}

} // namespace Collective
