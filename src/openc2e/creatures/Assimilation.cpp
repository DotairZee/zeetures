// Assimilation (the Cryolab's phase 7). See Assimilation.h.

#include "Assimilation.h"
#include "TestCreatures.h"

#include "Agent.h"
#include "AgentRef.h"
#include "Engine.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Collective.h"
#include "creatures/BreedSlots.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Experiments.h"
#include "creatures/Pheromones.h"
#include "creatures/RuleText.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <set>

namespace Assimilation {

namespace {

// ---- tuning (our own) ----
const float TOUCH_CHANCE = 0.1f; // a step (five seconds) with bodies touching
const float SNEEZE_CHANCE = 0.25f; // a sneeze, for each in reach
const float SNEEZE_REACH = 160.0f, SNEEZE_HEIGHT = 90.0f; // (as an illness's sneeze)
const int HISTAMINE_A = 232, HISTAMINE_DOSE = 16; // a step while it turns (sneezing: as an illness)
const int ANTIGEN_DOSE = 3; // a step while it turns, with antibodies on
const float SERVE_A_PART = 0.4f; // its pull to the master, for each part turned (up to 2)
const float BLOW_CHANCE = 0.5f; // a carrier's blow, for a germ that spreads by blows
const char* const MIND_ORIGIN = "assimilated";

struct Record {
	std::string master, germ;
	std::vector<int> order;
	Breed target; // the master's breed
	int done = 0;
	float progress = 0; // world ticks toward the next part
	bool turned = false, stopped = false;
	std::vector<GeneBreed> original; // its own genes, once rewritten
	Collective::GeneGraft graft; // the collective's genes it was given (Collective.h)
	// (as last seen: not saved)
	bool germAlive = false, serving = false;
};
std::map<std::string, Record> s_records; // by moniker
std::map<std::string, std::set<std::string>> s_cured; // moniker -> germs it was cured of
// genes taken out of a living creature: kept until the next world load, in
// case anything still points at one
std::vector<std::unique_ptr<gene>> s_goneGenes;
std::map<std::string, std::string> s_mind; // moniker -> its serving rules, as added

// who passes a germ on now (found every step)
struct Carrier {
	AgentRef agent;
	std::string mon, germ, master;
	Breed breed; // what it turns others into
	Pheromones::GermRule rule;
};
std::vector<Carrier> s_carriers;
// the germs alive now (a creature carries each: alive, frozen or not)
struct Germ {
	std::string master;
	Pheromones::GermRule rule;
	Breed breed;
};
std::map<std::string, Germ> s_germs;

// the collective's (Collective.h): caught by a blow and no other way, a
// part each couple of minutes, arms first; it lives while any of them is
// linked, and they are all its masters
const Pheromones::GermRule& collectiveRule() {
	static const Pheromones::GermRule rule = [] {
		Pheromones::GermRule r;
		r.name = Collective::GERM;
		r.pace = 1200;
		r.touch = r.sneeze = r.antibodies = r.passesAll = r.mind = false;
		r.parts = {ARMS, TAIL, LEGS, BODY, HEAD};
		return r;
	}();
	return rule;
}

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_ASSIMILATION") != nullptr;
	return w;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = a ? dynamic_cast<CreatureAgent*>(a) : nullptr;
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(Agent* a) {
	oldCreature* c = creatureOf(a);
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

std::shared_ptr<Agent> agentOf(const std::string& mon) {
	if (mon.empty() || !world.history || !world.history->hasMoniker(mon))
		return nullptr;
	return world.history->getMoniker(mon).owner.lock();
}

// its name for the player, or "the norn" (mid-sentence)
std::string nameOf(const std::string& mon) {
	if (mon == Collective::GERM)
		return "the collective";
	if (world.history && world.history->hasMoniker(mon) && !world.history->getMoniker(mon).name.empty())
		return world.history->getMoniker(mon).name;
	auto a = agentOf(mon);
	return std::string("the ") + RuleText::kinWord(a ? (int)a->genus : 1);
}

// a line in its life story and in the world's history (the Chronicles
// Kit; not a notice)
void tellStory(const std::string& mon, const std::string& sentence) {
	if (!mon.empty() && world.history && world.history->hasMoniker(mon)) {
		world.history->tell(mon, storyEntry::cryolab, "", sentence);
		world.history->chronicle(lifeLogEntry::cryolab, mon, sentence);
	}
}

// set while undoing a master's recipe cures those it turned (cureAllOf):
// its name, for their stories
std::string s_curedWith;

std::string partList(const Record& r) {
	std::string out;
	for (int k = 0; k < r.done && k < (int)r.order.size(); k++)
		out += (k ? ", " : "") + std::string(partName(r.order[(size_t)k]));
	return out;
}

void refreshLook(Agent* a) {
	if (auto* sc = dynamic_cast<SkeletalCreature*>(a)) {
		sc->skeletonInit();
		sc->recalculateSkeleton();
	}
}

// its mind serving the master (a rule set of its own), or free ("")
void setMind(const std::string& mon, const std::string& master, int done) {
	auto it = s_mind.find(mon);
	if (master.empty()) {
		if (it != s_mind.end()) {
			Pheromones::removeRuleSet(mon, MIND_ORIGIN);
			s_mind.erase(it);
		}
		return;
	}
	const float w = std::min(2.0f, SERVE_A_PART * (float)std::max(1, done));
	const std::string scent = "master-" + master;
	const std::string text = fmt::format("scent {} fade 0.03\nself smell {} serve emitter follow bring-food guard {:.1f} when here>0.05\n", scent, scent, w);
	if (it != s_mind.end() && it->second == text) {
		auto sets = Pheromones::ruleSetsOf(mon);
		if (std::find(sets.begin(), sets.end(), MIND_ORIGIN) != sets.end())
			return; // (still running: a world load clears every rule set)
	}
	std::string errors;
	Pheromones::addRuleSet(mon, MIND_ORIGIN, text, &errors);
	s_mind[mon] = text;
	if (watching() || !errors.empty())
		fmt::print("* ASSIMILATION {} serves {} (pull {:.1f}){}\n", mon, master, w, errors.empty() ? "" : " (rule mistakes: " + errors + ")");
}

bool carriesGerm(Agent* a, oldCreature* c, Pheromones::GermRule* rule = nullptr) {
	return Pheromones::anyGerm() && Pheromones::germFor(a, c, rule);
}

// may `a` catch this germ now? (no chance rolled)
// its genes already the breed it would be turned into, in every part (a
// child of two that were turned through): nothing to turn
bool alreadyOf(oldCreature* c, const Breed& target) {
	if (!c || !c->getGenome())
		return false;
	int same = 0;
	for (auto& g : appearanceOf(*c->getGenome())) {
		if (g.part < 0 || g.part >= NUM_PARTS || !target.have[g.part])
			continue;
		const int sp = target.speciesByte[g.part], sl = target.slotByte[g.part];
		if (geneBreedSpecies(g.speciesByte) != geneBreedSpecies(sp) || geneBreedSlot(g.speciesByte, g.slotByte) != geneBreedSlot(sp, sl))
			return false;
		same++;
	}
	return same > 0;
}

bool canCatch(Agent* a, oldCreature* c, const std::string& mon, const std::string& germ, const Pheromones::GermRule& rule, const Breed& target, std::string* why = nullptr) {
	auto fail = [&](const char* w) {
		if (why)
			*why = w;
		return false;
	};
	if (TestCreatures::is(mon)) // (nor would its turning last: they are never saved)
		return fail("a test creature from the Breed Builder");
	if (!a || !c || mon.empty() || a->isDying() || !c->isAlive())
		return fail("not alive");
	if (Experiments::frozen(a))
		return fail("frozen");
	if (!dynamic_cast<SkeletalCreature*>(a))
		return fail("no body to turn");
	if (carriesGerm(a, c))
		return fail("they carry a germ themselves");
	if (auto it = s_records.find(mon); it != s_records.end() && !(it->second.stopped && it->second.germ == germ))
		return fail(it->second.turned ? "already turned" : "already turning");
	if (auto it = s_cured.find(mon); it != s_cured.end() && it->second.count(germ))
		return fail("cured of it");
	const bool one = germ == Collective::GERM;
	if (Collective::linkOf(a) != Collective::Link::NONE)
		return fail("one of the collective");
	if (rule.antibodies && c->getChemical((unsigned char)(240 + ANTIGEN)) >= IMMUNE_ANTIBODY)
		return fail("immune");
	if (!one && alreadyOf(c, target))
		return fail("already that breed");
	return true;
}

void catchIt(Agent* a, const std::string& mon, const Carrier& from, const char* how) {
	auto it = s_records.find(mon);
	if (it != s_records.end() && it->second.stopped && it->second.germ == from.germ) {
		it->second.stopped = false; // (its antibodies down again: it turns on from where it stopped)
		fmt::print("* ASSIMILATION t{} {} caught {} again from {} ({}), {} part{} turned already\n", world.tickcount, mon, from.germ, from.mon, how, it->second.done,
			it->second.done == 1 ? "" : "s");
	} else {
		Record r;
		r.master = from.master;
		r.germ = from.germ;
		r.order = from.rule.parts.empty() ? std::vector<int>{TAIL, ARMS, LEGS, BODY, HEAD} : from.rule.parts;
		r.target = from.breed;
		r.germAlive = true;
		s_records[mon] = r;
		fmt::print("* ASSIMILATION t{} {} caught {} from {} ({}) at {:.0f},{:.0f}\n", world.tickcount, mon, from.germ, from.mon, how, a->x + a->getWidth() / 2.0f,
			a->y + a->getHeight() / 2.0f);
	}
	// (life story; player-visible: British)
	std::string by = nameOf(from.mon);
	if (from.germ == Collective::GERM)
		tellStory(mon, "Was struck by " + by + " of the collective, and began to turn into one of them");
	else
		tellStory(mon, "Caught the germ of assimilation from " + by);
}

// one more part turns; every part: its genes rewritten
void turnPart(Agent* a, oldCreature* c, const std::string& mon, Record& r) {
	if (r.turned || r.done >= (int)r.order.size())
		return;
	const int part = r.order[(size_t)r.done];
	r.done++;
	const bool all = r.done >= (int)r.order.size();
	fmt::print("* ASSIMILATION t{} {} {} turned ({} of {}) into {}'s breed{}\n", world.tickcount, mon, partName(part), r.done, r.order.size(), r.master,
		r.target.have[part] ? fmt::format(" (species {}, slot {})", geneBreedSpecies(r.target.speciesByte[part]), breedSlotName(geneBreedSlot(r.target.speciesByte[part], r.target.slotByte[part]))) : " (no gene for it)");
	if (all && c) {
		std::shared_ptr<genomeFile> g = c->getGenome();
		if (g) {
			r.original = appearanceOf(*g);
			int n = rewrite(*g, r.target);
			r.turned = true;
			if (r.germ == Collective::GERM) {
				// (the collective's genes too, at work from now)
				auto* c2 = dynamic_cast<c2Creature*>(c);
				const size_t first = g->genes.size();
				if (auto from = Collective::genomeToGive(); c2 && from && from != g)
					r.graft = Collective::graft(*g, *from);
				if (r.graft.any())
					c2->takeGenes(first);
				fmt::print("* ASSIMILATION t{} {} is one of the collective: {} appearance genes rewritten, {} genes given\n", world.tickcount, mon, n, r.graft.genes);
				tellStory(mon, "Became one of the collective, genes and all: their young may be born to it");
				Collective::joined(mon);
				refreshLook(a);
				return;
			}
			fmt::print("* ASSIMILATION t{} {} turned through: {} appearance gene{} rewritten as {}'s breed\n", world.tickcount, mon, n, n == 1 ? "" : "s", r.master);
			tellStory(mon, "Was turned through into " + nameOf(r.master) + "'s breed, genes and all: their young will be born that breed");
		}
	}
	refreshLook(a);
}

void dropRecord(std::map<std::string, Record>::iterator& it, const char* why) {
	fmt::print("* ASSIMILATION {}'s record dropped: {}\n", it->first, why);
	setMind(it->first, "", 0);
	it = s_records.erase(it);
}

bool touching(Agent* a, Agent* b) {
	// (their boxes overlap, each narrowed by a fifth on either side)
	const float aw = a->getWidth() * 0.2f, bw = b->getWidth() * 0.2f;
	return a->x + aw < b->x + b->getWidth() - bw && b->x + bw < a->x + a->getWidth() - aw && a->y < b->y + b->getHeight() && b->y < a->y + a->getHeight();
}

struct Body {
	Agent* a = nullptr;
	oldCreature* c = nullptr;
	std::string mon;
	bool alive = false, frozen = false;
};

std::vector<Body> bodies() {
	std::vector<Body> out;
	if (!world.history)
		return out;
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		if (!ca || a->isDying())
			continue;
		auto* c = dynamic_cast<oldCreature*>(ca->getCreature());
		if (!c)
			continue;
		Body b;
		b.a = a.get();
		b.c = c;
		b.mon = world.history->findMoniker(c->getGenome());
		if (b.mon.empty())
			continue;
		b.alive = c->isAlive();
		b.frozen = Experiments::frozen(a.get());
		out.push_back(b);
	}
	return out;
}

// developer aid: OPENC2E_ASSIMILATION_REPORT=TICK[,TICK...]
void report() {
	static std::vector<unsigned int> at = [] {
		std::vector<unsigned int> v;
		if (const char* e = devenv("OPENC2E_ASSIMILATION_REPORT")) {
			std::stringstream ss(e);
			std::string t;
			while (std::getline(ss, t, ','))
				if (!t.empty())
					v.push_back((unsigned int)atoi(t.c_str()));
		}
		return v;
	}();
	if (at.empty() || std::find(at.begin(), at.end(), world.tickcount) == at.end())
		return;
	auto all = bodies();
	for (auto& b : all) {
		auto it = s_records.find(b.mon);
		Pheromones::GermRule rule;
		const bool carrier = b.alive && carriesGerm(b.a, b.c, &rule);
		std::string state = carrier ? "carrier" : it == s_records.end() ? (s_cured.count(b.mon) ? "cured" : "none") : it->second.turned ? "turned" : it->second.stopped ? "stopped" : "turning";
		// how far from its master (or, for others, from the nearest carrier)
		// (OPENC2E_ASSIMILATION_REPORT_TO=MON: from that one, for everyone: a
		// control run's would-be master)
		static const char* to = devenv("OPENC2E_ASSIMILATION_REPORT_TO");
		float dist = -1;
		std::string master = it != s_records.end() ? it->second.master : "";
		for (auto& o : all)
			if (o.a != b.a && o.alive && (to ? o.mon == to : master.empty() ? carriesGerm(o.a, o.c) : o.mon == master)) {
				float d = std::hypot(o.a->x + o.a->getWidth() / 2.0f - b.a->x - b.a->getWidth() / 2.0f, o.a->y + o.a->getHeight() / 2.0f - b.a->y - b.a->getHeight() / 2.0f);
				dist = dist < 0 ? d : std::min(dist, d);
			}
		// what it looks like, part by part (species digit and slot: "0a"
		// a norn of slot a), and what its genes say
		Breed drawn = drawnBreed(b.a);
		std::string looks, genes;
		for (int p = 0; p < NUM_PARTS; p++)
			looks += fmt::format("{}{}{}", p ? "," : "", drawn.have[p] ? std::to_string(geneBreedSpecies(drawn.speciesByte[p])) : "-",
				drawn.have[p] ? breedSlotName(geneBreedSlot(drawn.speciesByte[p], drawn.slotByte[p])) : "");
		if (b.c->getGenome())
			for (auto& g : appearanceOf(*b.c->getGenome()))
				genes += fmt::format("{}{}{}", genes.empty() ? "" : ",", geneBreedSpecies(g.speciesByte), breedSlotName(geneBreedSlot(g.speciesByte, g.slotByte)));
		fmt::print("* ASSIM REPORT t{} {} genus {} stage {} {} {} done {}/{} antibody {} histamineA {} master {} dist {:.0f} serving {} looks(head,body,legs,arms,tail) {} genes {}\n",
			world.tickcount, b.mon, (int)b.a->genus, (int)b.c->getStage(), b.alive ? "alive" : "dead", state, it != s_records.end() ? it->second.done : 0,
			it != s_records.end() ? it->second.order.size() : 0, (int)b.c->getChemical((unsigned char)(240 + ANTIGEN)), (int)b.c->getChemical(HISTAMINE_A),
			master.empty() ? "-" : master, dist, it != s_records.end() && it->second.serving ? 1 : 0, looks, genes.empty() ? "-" : genes);
	}
}

} // namespace

const char* partName(int part) {
	static const char* const NAMES[] = {"head", "body", "legs", "arms", "tail"};
	return part >= 0 && part < NUM_PARTS ? NAMES[part] : "?";
}

void reset() {
	s_records.clear();
	s_goneGenes.clear();
	s_cured.clear();
	s_mind.clear(); // (every rule set goes at a world load)
	s_carriers.clear();
	s_germs.clear();
}

Breed looksOf(Agent* creature) {
	Breed b;
	if (s_records.empty() || !creature)
		return b;
	auto it = s_records.find(monikerOf(creature));
	if (it == s_records.end() || it->second.turned)
		return b; // (turned: its genes say it)
	const Record& r = it->second;
	for (int k = 0; k < r.done && k < (int)r.order.size(); k++) {
		int p = r.order[(size_t)k];
		if (p >= 0 && p < NUM_PARTS && r.target.have[p]) {
			b.have[p] = true;
			b.speciesByte[p] = r.target.speciesByte[p];
			b.slotByte[p] = r.target.slotByte[p];
		}
	}
	return b;
}

Breed drawnBreed(Agent* creature) {
	Breed b;
	auto* sc = dynamic_cast<SkeletalCreature*>(creature);
	oldCreature* c = creatureOf(creature);
	if (sc)
		for (int p = 0; p < NUM_PARTS; p++)
			if (creatureAppearanceGene* g = sc->appearanceGene(p)) {
				b.have[p] = true;
				b.speciesByte[p] = g->species;
				b.slotByte[p] = g->variant;
			}
	if (c && c->getGenome())
		for (auto& gb : appearanceOf(*c->getGenome()))
			if (gb.part >= 0 && gb.part < NUM_PARTS && !b.have[gb.part]) {
				b.have[gb.part] = true;
				b.speciesByte[gb.part] = gb.speciesByte;
				b.slotByte[gb.part] = gb.slotByte;
			}
	Breed over = looksOf(creature);
	for (int p = 0; p < NUM_PARTS; p++)
		if (over.have[p]) {
			b.have[p] = true;
			b.speciesByte[p] = over.speciesByte[p];
			b.slotByte[p] = over.slotByte[p];
		}
	return b;
}

void tick() {
	report();
	if (engine.version != 2 || !world.history || world.tickcount % STEP != 0)
		return;
	if (s_records.empty() && s_mind.empty() && !Pheromones::anyGerm()) {
		s_carriers.clear();
		s_germs.clear();
		return;
	}
	std::vector<Body> all = bodies();
	std::map<std::string, size_t> byMon;
	for (size_t i = 0; i < all.size(); i++)
		byMon[all[i].mon] = i;

	// the germs alive: each carried by a creature now (frozen too: it
	// spreads nothing while frozen, but its germ lives on in those turning)
	s_germs.clear();
	s_carriers.clear();
	std::set<std::string> carriers; // (monikers)
	for (auto& b : all) {
		Pheromones::GermRule rule;
		if (!b.alive || !carriesGerm(b.a, b.c, &rule))
			continue;
		carriers.insert(b.mon);
		Germ g{b.mon, rule, drawnBreed(b.a)};
		if (!s_germs.count(rule.name))
			s_germs[rule.name] = g;
		if (!b.frozen)
			s_carriers.push_back({AgentRef(b.a), b.mon, rule.name, b.mon, g.breed, rule});
	}

	if (Collective::anyLinked())
		s_germs[Collective::GERM] = Germ{Collective::GERM, collectiveRule(), Breed()};

	// each creature turning or turned
	for (auto it = s_records.begin(); it != s_records.end();) {
		const std::string mon = it->first;
		Record& r = it->second;
		auto bt = byMon.find(mon);
		if (bt == byMon.end()) {
			dropRecord(it, "gone from the world");
			continue;
		}
		Body& b = all[bt->second];
		auto gt = s_germs.find(r.germ);
		r.germAlive = gt != s_germs.end();
		const Pheromones::GermRule* rule = r.germAlive ? &gt->second.rule : nullptr;
		const bool carrier = carriers.count(mon) > 0; // (given the recipe itself: it turns no further)
		if (!b.alive) {
			setMind(mon, "", 0);
			r.serving = false;
			++it;
			continue;
		}
		if (b.frozen) { // (held, as an illness is)
			++it;
			continue;
		}
		if (rule && !r.turned && !r.stopped && !carrier) {
			if (rule->sneeze)
				b.c->addChemical(HISTAMINE_A, HISTAMINE_DOSE);
			if (rule->antibodies) {
				b.c->addChemical((unsigned char)(248 + ANTIGEN), ANTIGEN_DOSE);
				if (b.c->getChemical((unsigned char)(240 + ANTIGEN)) >= FOUGHT_OFF_ANTIBODY) {
					r.stopped = true;
					fmt::print("* ASSIMILATION t{} {} fought {} off, {} of {} parts turned\n", world.tickcount, mon, r.germ, r.done, r.order.size());
					// (life story; player-visible: British)
					tellStory(mon, r.done ? "Fought off the germ of assimilation, part-way turned (" + partList(r) + ")" : std::string("Fought off the germ of assimilation before any part changed"));
				}
			}
			if (!r.stopped) {
				r.progress += (float)STEP;
				while (!r.turned && r.progress >= (float)rule->pace) {
					r.progress -= (float)rule->pace;
					turnPart(b.a, b.c, mon, r);
				}
			}
		}
		// its mind: under the master's spell from its first part, while the germ lives
		const bool serve = rule && rule->mind && r.done > 0 && !r.stopped && !carrier && gt->second.master != mon;
		setMind(mon, serve ? gt->second.master : "", r.done);
		r.serving = serve;
		// it passes the germ on (from its first part turned: caught a moment
		// ago, it has nothing yet to pass)
		if (rule && rule->passesAll && r.done > 0 && !r.stopped && !carrier)
			s_carriers.push_back({AgentRef(b.a), mon, r.germ, r.master, r.target, *rule});
		++it;
	}
	// minds set free whose records went (cured, gone)
	for (auto it = s_mind.begin(); it != s_mind.end();)
		if (!s_records.count(it->first)) {
			Pheromones::removeRuleSet(it->first, MIND_ORIGIN);
			it = s_mind.erase(it);
		} else
			++it;

	// touch: a carrier's body touching another's
	for (auto& from : s_carriers) {
		auto fa = from.agent.lock();
		if (!fa || !from.rule.touch)
			continue;
		for (auto& b : all) {
			if (b.a == fa.get() || !b.alive || b.frozen || !touching(fa.get(), b.a))
				continue;
			if (!canCatch(b.a, b.c, b.mon, from.germ, from.rule, from.breed))
				continue;
			if (watching())
				fmt::print("* ASSIMILATION t{} {} touches {}\n", world.tickcount, from.mon, b.mon);
			if (rand_float(0, 1) < TOUCH_CHANCE)
				catchIt(b.a, b.mon, from, "touch");
		}
	}
}

void sneezed(Agent* sneezer) {
	if (engine.version != 2 || !sneezer || s_carriers.empty())
		return;
	const Carrier* from = nullptr;
	for (auto& cr : s_carriers)
		if (cr.agent.get() == sneezer)
			from = &cr;
	if (!from || !from->rule.sneeze)
		return;
	const Carrier src = *from; // (catching may not touch s_carriers, but be safe)
	const float sx = sneezer->x + sneezer->getWidth() / 2.0f, sy = sneezer->y + sneezer->getHeight() / 2.0f;
	int caught = 0, near = 0;
	for (auto& b : bodies()) {
		if (b.a == sneezer || !b.alive || b.frozen)
			continue;
		const float bx = b.a->x + b.a->getWidth() / 2.0f, by = b.a->y + b.a->getHeight() / 2.0f;
		if (std::fabs(bx - sx) > SNEEZE_REACH || std::fabs(by - sy) > SNEEZE_HEIGHT)
			continue;
		if (!canCatch(b.a, b.c, b.mon, src.germ, src.rule, src.breed))
			continue;
		near++;
		if (rand_float(0, 1) < SNEEZE_CHANCE) {
			catchIt(b.a, b.mon, src, "a sneeze");
			caught++;
		}
	}
	if (watching())
		fmt::print("* ASSIMILATION t{} {} sneezed: {} in reach could catch it, {} caught\n", world.tickcount, src.mon, near, caught);
}

bool curedOf(const std::string& moniker, const std::string& germ) {
	auto it = s_cured.find(moniker);
	return it != s_cured.end() && it->second.count(germ);
}

bool infoOf(const std::string& moniker, Info* out) {
	auto it = s_records.find(moniker);
	if (it == s_records.end())
		return false;
	if (out) {
		const Record& r = it->second;
		out->master = r.master;
		out->germ = r.germ;
		out->order = r.order;
		out->done = r.done;
		out->turned = r.turned;
		out->stopped = r.stopped;
		out->germAlive = r.germAlive;
		out->serving = r.serving;
	}
	return true;
}

void countOf(const std::string& master, int* turning, int* turned) {
	int a = 0, b = 0;
	for (auto& [mon, r] : s_records)
		if (r.master == master) {
			auto ag = agentOf(mon);
			oldCreature* c = creatureOf(ag.get());
			if (!c || !c->isAlive())
				continue;
			(r.turned ? b : a)++;
		}
	if (turning)
		*turning = a;
	if (turned)
		*turned = b;
}

std::string describe(const std::string& moniker) {
	auto it = s_records.find(moniker);
	if (it == s_records.end())
		return "";
	const Record& r = it->second;
	// (player-visible: British)
	const bool one = r.germ == Collective::GERM;
	std::string whose = one ? std::string("one of the collective") : nameOf(r.master) + "'s breed";
	if (r.turned)
		return "Turned into " + whose + ", genes and all";
	if (r.stopped)
		return r.done ? "Part-way turned into " + whose + " (" + partList(r) + "): their antibodies stopped it" : "Fought off " + nameOf(r.master) + "'s germ";
	std::string s = fmt::format("Being turned into {}: {} of {} parts", whose, r.done, r.order.size());
	if (r.done)
		s += " (" + partList(r) + ")";
	if (!r.germAlive)
		s += one ? ", waiting (none of the collective is left to finish it)" : ", waiting (the germ is dormant)";
	return s;
}

bool cure(const std::string& moniker, std::string* what) {
	auto it = s_records.find(moniker);
	if (it == s_records.end()) {
		if (what)
			*what = "they were not turning";
		return false;
	}
	Record r = it->second;
	s_records.erase(it);
	setMind(moniker, "", 0);
	s_cured[moniker].insert(r.germ);
	auto a = agentOf(moniker);
	oldCreature* c = creatureOf(a.get());
	bool genes = false;
	if (r.turned && c && c->getGenome()) {
		genes = restore(*c->getGenome(), r.original);
		if (!genes)
			fmt::print("* ASSIMILATION {}: its own genes could not be put back (its genome no longer matches)\n", moniker);
		if (r.graft.any()) {
			auto gone = Collective::ungraft(*c->getGenome(), r.graft);
			if (auto* c2 = dynamic_cast<c2Creature*>(c))
				c2->dropGenes(gone);
			fmt::print("* ASSIMILATION {}: {} of the collective's genes taken out\n", moniker, gone.size());
			for (auto& g : gone)
				s_goneGenes.push_back(std::move(g));
		}
	}
	if (r.germ == Collective::GERM)
		Collective::freed(moniker, a.get());
	if (a)
		refreshLook(a.get());
	fmt::print("* ASSIMILATION t{} {} cured of {} ({} of {} parts{})\n", world.tickcount, moniker, r.germ, r.done, r.order.size(), r.turned ? (genes ? ", its genes put back" : ", genes NOT put back") : "");
	if (what)
		*what = r.turned ? "their own looks and genes back" : "their own looks back";
	// (life story; player-visible: British)
	std::string looks = std::string("their own looks") + (r.turned ? " and genes" : "") + " came back";
	if (!s_curedWith.empty())
		tellStory(moniker, "Was cured of assimilation when " + nameOf(s_curedWith) + "'s Assimilation was undone in the cryo cabinet: " + looks);
	else
		tellStory(moniker, "Was cured of assimilation in the cryo cabinet: " + looks);
	return true;
}

int cureAllOf(const std::string& master) {
	std::vector<std::string> who;
	for (auto& [mon, r] : s_records)
		if (r.master == master)
			who.push_back(mon);
	int n = 0;
	s_curedWith = master;
	for (auto& m : who)
		n += cure(m) ? 1 : 0;
	s_curedWith.clear();
	if (n)
		fmt::print("* ASSIMILATION {}'s recipe undone: {} it turned cured\n", master, n);
	return n;
}

void risen(const std::string& moniker, const std::string& was) {
	if (was.empty() || was == moniker)
		return;
	auto rename = [&](std::string& germ) {
		for (size_t at; (at = germ.find(was)) != std::string::npos;)
			germ.replace(at, was.size(), moniker);
	};
	if (auto it = s_records.find(was); it != s_records.end()) {
		Record r = it->second;
		s_records.erase(it);
		setMind(was, "", 0);
		s_records[moniker] = r;
		fmt::print("* ASSIMILATION {}'s turning rose with it as {}\n", was, moniker);
	}
	if (auto it = s_cured.find(was); it != s_cured.end()) {
		s_cured[moniker] = it->second;
		s_cured.erase(it);
	}
	// those it turned are its own still (its germ is named for it)
	for (auto& [mon, r] : s_records)
		if (r.master == was) {
			r.master = moniker;
			rename(r.germ);
		}
	for (auto& [mon, germs] : s_cured) {
		std::set<std::string> now;
		for (std::string g : germs) {
			rename(g);
			now.insert(g);
		}
		germs = now;
	}
}

bool infect(Agent* who, Agent* from, std::string* why) {
	oldCreature* c = creatureOf(who);
	oldCreature* fc = creatureOf(from);
	std::string mon = monikerOf(who), fmon = monikerOf(from);
	if (!c || !fc || mon.empty() || fmon.empty()) {
		if (why)
			*why = "no such creature";
		return false;
	}
	Carrier src;
	src.agent = AgentRef(from);
	src.mon = fmon;
	if (Pheromones::GermRule rule; carriesGerm(from, fc, &rule)) {
		src.germ = rule.name;
		src.master = fmon;
		src.breed = drawnBreed(from);
		src.rule = rule;
	} else if (auto it = s_records.find(fmon); it != s_records.end()) {
		src.germ = it->second.germ;
		src.master = it->second.master;
		src.breed = it->second.target;
		auto gt = s_germs.find(src.germ);
		if (gt != s_germs.end())
			src.rule = gt->second.rule;
		src.rule.parts = it->second.order;
	} else {
		if (why)
			*why = "it carries no germ";
		return false;
	}
	if (!canCatch(who, c, mon, src.germ, src.rule, src.breed, why))
		return false;
	catchIt(who, mon, src, "the director");
	return true;
}

bool collectiveBlow(Agent* who, Agent* by, std::string* why) {
	oldCreature* c = creatureOf(who);
	const std::string mon = monikerOf(who), bmon = monikerOf(by);
	if (engine.version != 2 || !c || mon.empty() || bmon.empty())
		return false;
	Carrier src{AgentRef(by), bmon, Collective::GERM, Collective::GERM, drawnBreed(by), collectiveRule()};
	if (!canCatch(who, c, mon, src.germ, src.rule, src.breed, why))
		return false;
	catchIt(who, mon, src, "a blow");
	return true;
}

void blow(Agent* who, Agent* by) {
	if (engine.version != 2 || s_carriers.empty() || !who || !by || who == by)
		return;
	for (auto& cr : s_carriers) {
		if (cr.agent.get() != by || !cr.rule.blow)
			continue;
		const Carrier src = cr;
		oldCreature* c = creatureOf(who);
		const std::string mon = monikerOf(who);
		if (canCatch(who, c, mon, src.germ, src.rule, src.breed) && rand_float(0, 1) < BLOW_CHANCE)
			catchIt(who, mon, src, "a blow");
		return;
	}
}

bool turnNext(const std::string& moniker) {
	auto it = s_records.find(moniker);
	if (it == s_records.end() || it->second.turned)
		return false;
	auto a = agentOf(moniker);
	oldCreature* c = creatureOf(a.get());
	if (!a || !c)
		return false;
	turnPart(a.get(), c, moniker, it->second);
	return true;
}

// ---- genes --------------------------------------------------------------------

std::vector<GeneBreed> appearanceOf(const genomeFile& g) {
	std::vector<GeneBreed> out;
	for (auto& gp : g.genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()))
			out.push_back({a->part, a->species, a->variant});
	return out;
}

int rewrite(genomeFile& g, const Breed& to) {
	int n = 0;
	for (auto& gp : g.genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()))
			if (a->part < NUM_PARTS && to.have[a->part]) {
				a->species = (uint16_t)to.speciesByte[a->part];
				a->variant = (uint8_t)to.slotByte[a->part];
				n++;
			}
	return n;
}

bool restore(genomeFile& g, const std::vector<GeneBreed>& was) {
	std::vector<creatureAppearanceGene*> genes;
	for (auto& gp : g.genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()))
			genes.push_back(a);
	if (genes.size() != was.size())
		return false;
	for (size_t i = 0; i < genes.size(); i++)
		if (genes[i]->part != was[i].part)
			return false;
	for (size_t i = 0; i < genes.size(); i++) {
		genes[i]->species = (uint16_t)was[i].speciesByte;
		genes[i]->variant = (uint8_t)was[i].slotByte;
	}
	return true;
}

// ---- saving -------------------------------------------------------------------

namespace {
std::string writeBreeds(const std::vector<GeneBreed>& v) {
	std::string s;
	for (auto& b : v)
		s += fmt::format("{}{}:{}:{}", s.empty() ? "" : ",", b.part, b.speciesByte, b.slotByte);
	return s.empty() ? "-" : s;
}
std::vector<GeneBreed> readBreeds(const std::string& s) {
	std::vector<GeneBreed> out;
	std::stringstream ss(s);
	std::string t;
	while (std::getline(ss, t, ',')) {
		GeneBreed b;
		if (sscanf(t.c_str(), "%d:%d:%d", &b.part, &b.speciesByte, &b.slotByte) == 3)
			out.push_back(b);
	}
	return out;
}
} // namespace

// experiment-assim MON MASTER GERM DONE PROGRESS turning|stopped|turned ORDER TARGET
// experiment-assim-genes MON PART:SPECIES:SLOT,...  (its own, once rewritten)
// experiment-assim-graft MON GENES CHEM:WAS,... INDEX,...  (the collective's genes, given)
// experiment-assim-cured MON GERM
void save(std::ostream& out) {
	for (auto& [mon, r] : s_records) {
		std::string order;
		for (int p : r.order)
			order += (order.empty() ? "" : ",") + std::to_string(p);
		std::vector<GeneBreed> target;
		for (int p = 0; p < NUM_PARTS; p++)
			if (r.target.have[p])
				target.push_back({p, r.target.speciesByte[p], r.target.slotByte[p]});
		out << fmt::format("experiment-assim {} {} {} {} {:.0f} {} {} {}\n", mon, r.master, r.germ, r.done, r.progress, r.turned ? "turned" : r.stopped ? "stopped" : "turning",
			order.empty() ? "-" : order, writeBreeds(target));
		if (r.turned)
			out << "experiment-assim-genes " << mon << " " << writeBreeds(r.original) << "\n";
		if (r.graft.any())
			out << "experiment-assim-graft " << mon << " " << Collective::write(r.graft) << "\n";
	}
	for (auto& [mon, germs] : s_cured)
		for (auto& g : germs)
			out << "experiment-assim-cured " << mon << " " << g << "\n";
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key == "experiment-assim") {
		std::string mon, state, order, target;
		Record r;
		if (l >> mon >> r.master >> r.germ >> r.done >> r.progress >> state >> order >> target) {
			r.turned = state == "turned";
			r.stopped = state == "stopped";
			r.germAlive = r.germ == Collective::GERM; // (until the next step looks)
			std::stringstream ss(order);
			std::string t;
			while (std::getline(ss, t, ','))
				if (!t.empty() && t != "-" && atoi(t.c_str()) >= 0 && atoi(t.c_str()) < NUM_PARTS)
					r.order.push_back(atoi(t.c_str()));
			for (auto& b : readBreeds(target))
				if (b.part >= 0 && b.part < NUM_PARTS) {
					r.target.have[b.part] = true;
					r.target.speciesByte[b.part] = b.speciesByte;
					r.target.slotByte[b.part] = b.slotByte;
				}
			r.done = std::clamp(r.done, 0, (int)r.order.size());
			// (its own genes come on the next line, if it was turned)
			if (!r.germ.empty() && !r.order.empty())
				s_records[mon] = r;
		}
		return true;
	}
	if (key == "experiment-assim-genes") {
		std::string mon, genes;
		if (l >> mon >> genes)
			if (auto it = s_records.find(mon); it != s_records.end())
				it->second.original = readBreeds(genes);
		return true;
	}
	if (key == "experiment-assim-graft") {
		std::string mon, rest;
		if (l >> mon && std::getline(l, rest))
			if (auto it = s_records.find(mon); it != s_records.end())
				it->second.graft = Collective::read(rest);
		return true;
	}
	if (key == "experiment-assim-cured") {
		std::string mon, germ;
		if (l >> mon >> germ)
			s_cured[mon].insert(germ);
		return true;
	}
	return false;
}

} // namespace Assimilation
