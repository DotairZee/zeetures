#include "MealWatch.h"

#include "Agent.h"
#include "caosValue.h"
#include "SpritePart.h"
#include "creatures/CreatureAgent.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureMind.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"

#include <fmt/core.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace MealWatch {

namespace {

// what is read at each sample: Hunger (chemical and drive), Hunger Increase
// and Decrease, glucose, glycogen, starch, fat, protein, Fullness, Reward
const int CHEMS[] = {3, 20, 37, 70, 72, 73, 74, 79, 146, 52};

struct Meal {
	unsigned int unid = 0;
	int f = 0, g = 0, s = 0;
	Agent* food = nullptr; // (compared only, never followed)
	unsigned int tick = 0;
	size_t next = 0; // the next delay to print
	bool gave = false;
	std::string given;
};

std::map<const Creature*, std::vector<Meal>> meals;

struct Attempt {
	Agent* food = nullptr; // (compared only)
	unsigned int unid = 0, tick = 0;
	int f = 0, g = 0, s = 0, pose = -1;
	std::string ov00;
	bool fed = false;
};
std::map<const Creature*, std::vector<Attempt>> attempts; // (keyed as the base, so the destructor can forget)

const std::vector<unsigned int>& delays() {
	static const std::vector<unsigned int> d = [] {
		std::vector<unsigned int> v;
		const char* e = devenv("OPENC2E_WATCH_MEALS");
		if (e && *e && *e != '1') {
			for (const char* q = e; *q;) {
				v.push_back((unsigned int)atoi(q));
				const char* c = strchr(q, ',');
				if (!c)
					break;
				q = c + 1;
			}
		}
		if (v.empty())
			v = {1, 10, 30, 50, 100, 200, 400, 800};
		return v;
	}();
	return d;
}

std::string readings(oldCreature* c) {
	std::string out = fmt::format("drive {}", (int)c->getDrive(2));
	for (int ch : CHEMS)
		out += fmt::format(" c{} {}", ch, (int)c->getChemical((unsigned char)ch));
	return out;
}

// Once per genome: what in it sets the Hunger drive and handles what food
// carries.
void describeGenome(oldCreature* c) {
	static std::set<genomeFile*> told;
	auto g = c->getGenome();
	if (!g || !told.insert(g.get()).second)
		return;
	static const std::set<int> food = {3, 20, 37, 70, 71, 72, 73, 74, 75, 78, 79, 80, 146, 152};
	unsigned int unid = c->getAgent() ? c->getAgent()->getUNID() : 0;
	int organ = -1;
	for (auto& gp : g->genes) {
		gene* x = gp.get();
		const auto& h = x->header;
		std::string when = fmt::format("stage {}{}", (int)h.switchontime, h.flags.notexpressed ? " not expressed" : "");
		if (dynamic_cast<organGene*>(x)) {
			organ++;
			continue;
		}
		if (auto* r = dynamic_cast<bioReceptorGene*>(x)) {
			bool drive = r->organ == 1 && r->tissue == 5;
			if ((drive && r->locus == 2) || food.count(r->chemical))
				fmt::print("* MEAL GENOME of {}: organ#{} receptor chem {} -> locus {} {} {} thr {} nom {} gain {}{}{} ({})\n", unid, organ, (int)r->chemical,
					(int)r->organ, (int)r->tissue, (int)r->locus, (int)r->threshold, (int)r->nominal, (int)r->gain, r->inverted ? " inverted" : "",
					r->digital ? " digital" : "", when);
		} else if (auto* e = dynamic_cast<bioEmitterGene*>(x)) {
			if (food.count(e->chemical))
				fmt::print("* MEAL GENOME of {}: organ#{} emitter locus {} {} {} -> chem {} thr {} rate {} gain {}{}{}{} ({})\n", unid, organ, (int)e->organ,
					(int)e->tissue, (int)e->locus, (int)e->chemical, (int)e->threshold, (int)e->rate, (int)e->gain, e->clear ? " clear" : "",
					e->digital ? " digital" : "", e->invert ? " inverted" : "", when);
		} else if (auto* re = dynamic_cast<bioReactionGene*>(x)) {
			bool any = false;
			for (int k = 0; k < 4; k++)
				any = any || (re->quantity[k] && food.count(re->reactant[k]));
			if (any)
				fmt::print("* MEAL GENOME of {}: organ#{} reaction {}*{} + {}*{} -> {}*{} + {}*{} rate {} ({})\n", unid, organ, (int)re->quantity[0],
					(int)re->reactant[0], (int)re->quantity[1], (int)re->reactant[1], (int)re->quantity[2], (int)re->reactant[2], (int)re->quantity[3],
					(int)re->reactant[3], (int)re->rate, when);
		} else if (auto* hl = dynamic_cast<bioHalfLivesGene*>(x)) {
			std::string out;
			for (int ch : food)
				out += fmt::format(" c{} {}", ch, (int)hl->halflives[ch]);
			fmt::print("* MEAL GENOME of {}: half-lives{} ({})\n", unid, out, when);
		}
	}
}

} // namespace

bool on() {
	static const bool o = devenv("OPENC2E_WATCH_MEALS") != nullptr;
	return o;
}

void attempt(Agent* food, Agent* eater) {
	auto* ca = dynamic_cast<CreatureAgent*>(eater);
	if (!ca || !ca->getCreature())
		return;
	Attempt a;
	a.food = food;
	a.unid = eater->getUNID();
	a.tick = world.tickcount;
	a.f = food->family;
	a.g = food->genus;
	a.s = food->species;
	if (auto* sp = dynamic_cast<SpritePart*>(food->part(0)))
		a.pose = (int)sp->getPose();
	a.ov00 = food->var[0].hasInt() ? std::to_string(food->var[0].getInt()) : std::string("-");
	attempts[ca->getCreature()].push_back(a);
}

static bool isMeal(const StimulusEvent& s) {
	Agent* src = s.source.get();
	return src && src->family == 2 && src->getLastScript() == 12;
}

void before(oldCreature* c, Agent* eater, const StimulusEvent& s) {
	if (!on() || !isMeal(s))
		return;
	describeGenome(c);
	Agent* src = s.source.get();
	if (auto at = attempts.find(c); at != attempts.end())
		for (auto& a : at->second)
			if (a.food == src)
				a.fed = true;
	auto& list = meals[c];
	// one bite may be several stimuli from the same script
	for (auto& m : list)
		if (m.food == src && world.tickcount - m.tick <= 2)
			return;
	Meal m;
	m.unid = eater ? eater->getUNID() : 0;
	m.f = src->family;
	m.g = src->genus;
	m.s = src->species;
	m.food = src;
	m.tick = world.tickcount;
	list.push_back(m);
	fmt::print("* MEAL {} ate {} {} {} at {}{}: before {}\n", m.unid, m.f, m.g, m.s, m.tick, c->isAsleep() ? " asleep" : "", readings(c));
}

void after(oldCreature* c, const StimulusEvent& felt) {
	if (!on() || !isMeal(felt))
		return;
	auto it = meals.find(c);
	if (it == meals.end())
		return;
	for (auto& m : it->second)
		if (m.food == felt.source.get() && world.tickcount - m.tick <= 2) {
			std::string g = felt.numbered ? fmt::format(" stim#{}:", felt.id) : std::string(" stim:");
			for (int k = 0; k < 4; k++)
				if (felt.feltAmount[k] > 0)
					g += fmt::format(" {}+{}", felt.feltChem[k], felt.feltAmount[k]);
			m.given += g;
			fmt::print("* MEAL {} gave {} {} {}:{}\n", m.unid, m.f, m.g, m.s, g);
			return;
		}
}

void tick(oldCreature* c) {
	if (!on())
		return;
	if (auto at = attempts.find(c); at != attempts.end()) {
		for (auto& a : at->second)
			if (!a.fed && world.tickcount - a.tick > 4)
				fmt::print("* MEAL {} futile {} {} {} at {} pose {} ov00 {}{}: {}\n", a.unid, a.f, a.g, a.s, a.tick, a.pose, a.ov00, c->isAsleep() ? " asleep" : "", readings(c));
		at->second.erase(std::remove_if(at->second.begin(), at->second.end(), [&](const Attempt& a) { return a.fed || world.tickcount - a.tick > 4; }), at->second.end());
		if (at->second.empty())
			attempts.erase(at);
	}
	auto it = meals.find(c);
	if (it == meals.end())
		return;
	const auto& d = delays();
	auto& list = it->second;
	for (auto& m : list) {
		while (m.next < d.size() && world.tickcount - m.tick >= d[m.next]) {
			fmt::print("* MEAL {} after {} {} {} +{}{}: {}\n", m.unid, m.f, m.g, m.s, d[m.next], c->isAsleep() ? " asleep" : "", readings(c));
			m.next++;
		}
	}
	list.erase(std::remove_if(list.begin(), list.end(), [&](const Meal& m) { return m.next >= d.size(); }), list.end());
	if (list.empty())
		meals.erase(it);
}

void forget(const Creature* c) {
	meals.erase(c);
	attempts.erase(c);
}

} // namespace MealWatch
