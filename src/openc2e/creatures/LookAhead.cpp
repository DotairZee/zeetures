/*
 *  LookAhead.cpp
 *  openc2e
 */

#include "creatures/LookAhead.h"

#include "Agent.h"
#include "AgentHelpers.h"
#include "Engine.h"
#include "Weather.h"
#include "Workers.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Interbreeding.h"
#include "creatures/Nursing.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fmt/core.h>
#include <unordered_set>
#include <vector>

namespace LookAhead {

namespace {

std::vector<AgentRef> s_due; // who thinks on the next tick
size_t s_at = 0; // how many of them have looked
bool s_planned = false;
unsigned int s_plannedAt = 0;

// the food as it lay when the looks were begun, and what has been made since
struct Food {
	AgentRef what;
	float x, y, edible;
	Agent* carrier;
};
std::vector<Food> s_food;
std::unordered_set<const Agent*> s_foodThen;
std::vector<AgentRef> s_foodSince;
unsigned long s_foodStamp = 0;

bool isFood(Agent* a) {
	return a->family != 4 && a->category >= 0 && !a->isDying() && edibleScent(a) > 0.0f;
}

void noteFood() {
	s_food.clear();
	s_foodThen.clear();
	s_foodSince.clear();
	s_foodStamp = world.agentsStamp;
	for (Agent* a : world.agentsNow())
		if (isFood(a)) {
			s_food.push_back({AgentRef(a), a->x, a->y, edibleNow(a), a->carriedby.get()});
			s_foodThen.insert(a);
		}
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a) : nullptr;
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

void plan() {
	if (s_planned && s_plannedAt == world.tickcount)
		return;
	s_planned = true;
	s_plannedAt = world.tickcount;
	s_due.clear();
	s_at = 0;
	for (Agent* a : world.creaturesNow())
		if (oldCreature* c = creatureOf(a); c && c->looksNextTick())
			s_due.push_back(AgentRef(a));
	if (!s_due.empty())
		noteFood();
}

bool same(const oldCreature::Look& a, const oldCreature::Look& b) {
	if (a.chosen.size() != b.chosen.size() || a.visible.size() != b.visible.size())
		return false;
	for (size_t i = 0; i < a.chosen.size(); i++)
		if (a.chosen[i].get() != b.chosen[i].get())
			return false;
	for (size_t i = 0; i < a.visible.size(); i++) {
		const SeenAgent &x = a.visible[i], &y = b.visible[i];
		if (x.category != y.category || x.agent.get() != y.agent.get() || x.distance != y.distance || x.x != y.x || x.y != y.y || x.edible != y.edible || x.reachable != y.reachable ||
			x.wet != y.wet || x.swimReach != y.swimReach || x.under != y.under || x.activatable != y.activatable || x.carryable != y.carryable || x.eatable != y.eatable ||
			x.who != y.who || x.affinity != y.affinity || x.fear != y.fear || x.familiarity != y.familiarity || x.genus != y.genus || x.female != y.female || x.stage != y.stage ||
			x.hunger != y.hunger || x.kin != y.kin || x.ill != y.ill || x.poisoned != y.poisoned || x.pain != y.pain || x.newWords != y.newWords)
			return false;
	}
	return a.nearby.mate == b.nearby.mate && a.nearby.otherSex == b.nearby.otherSex && std::equal(a.nearby.kin, a.nearby.kin + 3, b.nearby.kin);
}

// the next n of them, side by side
void batch(size_t n) {
	std::vector<oldCreature*> who;
	for (; s_at < s_due.size() && who.size() < n; s_at++)
		if (oldCreature* c = creatureOf(s_due[s_at].get()); c && c->looksNextTick())
			who.push_back(c);
	if (who.empty())
		return;
	// What the looks ask of lists and tables that are filled in as they are
	// asked is asked once here, on this thread: from then on they only read
	// them. (Those without such a moment have locks of their own: foodInfo,
	// closeKin.)
	Interbreeding::partners(0); // (reads the setting)
	world.agentsNow();
	world.genus25Now();
	for (Agent* a : world.creaturesNow())
		if (oldCreature* c = creatureOf(a))
			world.history->findMoniker(c->getGenome());
	for (oldCreature* c : who) {
		Nursing::milkOnly(c);
		c->look = oldCreature::Look();
		c->look.sight = Weather::sightFactor(c->getAgent());
	}
	Workers::each(who.size(), [&](size_t i) { who[i]->lookInto(who[i]->look); });
	for (oldCreature* c : who) {
		c->look.tick = world.tickcount;
		c->look.ready = true;
	}
	if (static const bool check = devenv("OPENC2E_CHECK_LOOK_AHEAD") != nullptr; check) {
		static unsigned long looks = 0, differ = 0, seen = 0;
		for (oldCreature* c : who) {
			oldCreature::Look again;
			again.sight = c->look.sight;
			c->lookInto(again);
			looks++;
			seen += again.visible.size();
			if (!same(again, c->look))
				differ++;
			if (looks % 2000 == 0)
				fmt::print("* THINK AHEAD CHECK: {} looks, {} things seen, {} looks differ\n", looks, seen, differ);
		}
	}
}

bool off() {
	static const bool no = devenv("OPENC2E_NO_LOOK_AHEAD") != nullptr;
	return no || engine.version != 2 || !world.map || !world.history;
}

} // namespace

// Food is what a creature loses most by seeing late: a piece that has just
// dropped, or that another has just taken.
bool foodChangedNear(Agent* who) {
	const float reach = who->range + 100.0f; // (and the width of it)
	auto close = [&](float x, float y) { return std::fabs(x - who->x) < reach && std::fabs(y - who->y) < reach; };
	for (const Food& f : s_food) {
		Agent* a = f.what.get();
		if (!a || a->isDying()) {
			if (close(f.x, f.y))
				return true;
			continue;
		}
		if (!close(f.x, f.y) && !close(a->x, a->y))
			continue;
		// (carried along by the same one, it is where it was to all purposes)
		Agent* carrier = a->carriedby.get();
		if (carrier != f.carrier || edibleNow(a) != f.edible || (!carrier && (std::fabs(a->x - f.x) > 4.0f || std::fabs(a->y - f.y) > 4.0f)))
			return true;
	}
	if (world.agentsStamp != s_foodStamp) {
		s_foodStamp = world.agentsStamp;
		s_foodSince.clear();
		for (Agent* a : world.agentsNow())
			if (isFood(a) && !s_foodThen.count(a))
				s_foodSince.push_back(AgentRef(a));
	}
	return std::any_of(s_foodSince.begin(), s_foodSince.end(), [&](const AgentRef& a) { return a && close(a->x, a->y); });
}

void some(float ms) {
	if (off())
		return;
	plan();
	const auto start = std::chrono::steady_clock::now();
	while (s_at < s_due.size() && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() < ms)
		batch(Workers::count() * 2);
}

void finish() {
	if (off())
		return;
	plan();
	batch(s_due.size());
}

void forget() {
	s_planned = false;
	for (size_t i = 0; i < s_at && i < s_due.size(); i++)
		if (oldCreature* c = creatureOf(s_due[i].get()))
			c->look.ready = false;
	s_due.clear();
	s_at = 0;
}

} // namespace LookAhead
