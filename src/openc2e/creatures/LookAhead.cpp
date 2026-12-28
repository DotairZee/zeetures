/*
 *  LookAhead.cpp
 *  openc2e
 */

#include "creatures/LookAhead.h"

#include "Agent.h"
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
#include <fmt/core.h>
#include <vector>

namespace LookAhead {

namespace {

std::vector<AgentRef> s_due; // who thinks on the next tick
size_t s_at = 0; // how many of them have looked
bool s_planned = false;
unsigned int s_plannedAt = 0;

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
