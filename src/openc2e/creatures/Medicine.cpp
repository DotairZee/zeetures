/*
 *  Medicine.cpp
 *  openc2e
 *
 *  Zeetures's own medicines for Creatures 2 worlds. See Medicine.h.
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

#include "Medicine.h"

#include "Agent.h"
#include "Engine.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Disease.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cstdlib>
#include <fmt/core.h>
#include <set>
#include <sstream>
#include <vector>

namespace Medicine {

namespace {

// each medicine chemical and the symptom chemical it takes away
// (a step takes 1 + level/perExtra of the symptom: an illness makes at most
// about 0.7 of histamine or fever toxin a step, so 1 is enough; pain can come
// faster, from heavy metals up to about 5 a step, so the painkiller works
// harder)
struct Relief {
	int medicine, symptom, perExtra;
};
const Relief reliefs[] = {
	{COUGH_SUPPRESSANT, 233, 64}, // histamine B: coughing
	{FEVER_REDUCER, 235, 64}, // fever toxin: fever
	{PAIN_RELIEVER, 1, 24}, // pain
};
const unsigned int fadeEvery = 6; // steps for the medicine to fade by 1

} // namespace

bool isMedicineChemical(int chem) {
	return chem == COUGH_SUPPRESSANT || chem == FEVER_REDUCER || chem == PAIN_RELIEVER;
}

bool fadesItself(int chem, const unsigned char* halflives) {
	return isMedicineChemical(chem) && (!halflives || halflives[chem] == 0);
}

void step(unsigned char* chemicals, const unsigned char* halflives, unsigned int stepCount) {
	for (auto& r : reliefs) {
		int level = chemicals[r.medicine];
		if (level == 0)
			continue;
		int take = 1 + level / r.perExtra;
		chemicals[r.symptom] = (unsigned char)std::max(0, (int)chemicals[r.symptom] - take);
		if (fadesItself(r.medicine, halflives) && stepCount % fadeEvery == 0)
			chemicals[r.medicine] = (unsigned char)(level - 1);
	}
}

std::string makeScript(int index, float x, float y) {
	index = std::clamp(index, 0, COUNT - 1);
	// (one picture per medicine in zmdb; falls to the floor, can be carried,
	// and a creature can eat it: BHVR's touch value 64)
	return fmt::format("inst new: simp zmdb 1 {} 1600 0 setv cls2 2 12 {} setv attr 195 bhvr 0 64 "
					   "setv accg 3 setv rest 20 setv grav 1 mvto {:.0f} {:.0f} slow",
		index, FIRST_SPECIES + index, x, y);
}

namespace {

struct Body {
	std::shared_ptr<Agent> agent;
	oldCreature* c;
	std::string moniker;
};

std::vector<Body> livingCreatures() {
	std::vector<Body> out;
	if (!world.history)
		return out;
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!c || !c->isAlive() || a->isDying())
			continue;
		out.push_back({a, c, world.history->findMoniker(c->getGenome())});
	}
	return out;
}

std::set<std::string> s_dosed; // creatures the test aid doses
std::set<std::string> s_control; // and those it leaves alone
unsigned int s_nextDose = 0;

std::vector<int> testSpecies() {
	std::vector<int> out;
	if (const char* e = devenv("OPENC2E_TEST_DOSE")) {
		std::stringstream ss(e);
		std::string n;
		while (std::getline(ss, n, ','))
			if (int sp = atoi(n.c_str()); sp >= FIRST_SPECIES && sp < FIRST_SPECIES + COUNT)
				out.push_back(sp);
	}
	return out;
}

// a bottle of medicine `species` beside the creature, eaten by it through the
// bottle's own eat script (event 12, from the creature), as when it eats one
void dose(const Body& b, int species) {
	auto bottles = [species] {
		std::set<Agent*> out;
		for (auto& a : world.agents)
			if (a && !a->isDying() && a->family == 2 && a->genus == 12 && a->species == species)
				out.insert(a.get());
		return out;
	};
	auto before = bottles();
	float x = b.agent->x + b.agent->getWidth() / 2.0f, y = b.agent->y;
	world.executeInitScriptText("test dose", makeScript(species - FIRST_SPECIES, x, y));
	for (Agent* bottle : bottles())
		if (!before.count(bottle)) {
			bottle->queueScript(12, AgentRef(b.agent));
			return;
		}
	fmt::print("* MEDICINE t{} {}: no bottle of 2 12 {} was made\n", world.tickcount, b.moniker, species);
}

} // namespace

void tick() {
	if (engine.version != 2)
		return;
	static const std::vector<int> species = testSpecies();
	static const unsigned int doseAt = devenv("OPENC2E_TEST_DOSE_AT") ? (unsigned int)atoi(devenv("OPENC2E_TEST_DOSE_AT")) : 600;
	static const unsigned int doseEvery = devenv("OPENC2E_TEST_DOSE_EVERY") ? (unsigned int)atoi(devenv("OPENC2E_TEST_DOSE_EVERY")) : 1500;
	static const int watchEvery = devenv("OPENC2E_WATCH_MEDICINE") ? atoi(devenv("OPENC2E_WATCH_MEDICINE")) : 0;
	if (species.empty() && watchEvery <= 0)
		return;
	if (!species.empty() && world.tickcount >= doseAt && world.tickcount >= s_nextDose) {
		s_nextDose = world.tickcount + doseEvery;
		auto bodies = livingCreatures();
		std::sort(bodies.begin(), bodies.end(), [](const Body& x, const Body& y) { return x.moniker < y.moniker; });
		int n = 0;
		for (auto& b : bodies) {
			if (!Disease::isIll(b.moniker) || s_control.count(b.moniker))
				continue;
			// (each ill creature is put in a group once: every other one dosed)
			if (!s_dosed.count(b.moniker)) {
				if (n++ % 2 == 1) {
					s_control.insert(b.moniker);
					fmt::print("* MEDICINE t{} {} is a comparison (no medicine)\n", world.tickcount, b.moniker);
					continue;
				}
				s_dosed.insert(b.moniker);
			}
			for (int sp : species)
				dose(b, sp);
			fmt::print("* MEDICINE t{} {} took medicine\n", world.tickcount, b.moniker);
		}
	}
	if (watchEvery > 0 && world.tickcount % (unsigned int)watchEvery == 0)
		for (auto& b : livingCreatures()) {
			bool ill = Disease::isIll(b.moniker), dosed = s_dosed.count(b.moniker) > 0;
			if (!ill && !dosed && !s_control.count(b.moniker))
				continue;
			std::string what, antibodies;
			for (auto& i : Disease::illnessesOf(b.moniker))
				if (const Disease::Strain* s = Disease::strain(i.strain)) {
					what += fmt::format("{}{}", what.empty() ? "" : "+", (char)('A' + s->id - 1));
					antibodies += fmt::format(" ab{}:{}", 240 + s->antigen, (int)b.c->getChemical((unsigned char)(240 + s->antigen)));
				}
			auto ch = [&](int i) { return (int)b.c->getChemical((unsigned char)i); };
			fmt::print("* MEDICINE t{} {} {} ill:{} cough-med {} fever-med {} pain-med {} | histB {} histA {} fevertox {} hot {} pain {} sleepy {}{}\n",
				world.tickcount, b.moniker, dosed ? "dosed" : s_control.count(b.moniker) ? "control" : "-", what.empty() ? "no" : what,
				ch(COUGH_SUPPRESSANT), ch(FEVER_REDUCER), ch(PAIN_RELIEVER), ch(233), ch(232), ch(235), ch(5), ch(1), ch(7), antibodies);
		}
}

} // namespace Medicine
