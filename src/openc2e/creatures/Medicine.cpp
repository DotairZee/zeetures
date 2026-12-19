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
#include "caosValue.h"
#include "SpritePart.h"
#include "PointerAgent.h"
#include "common/creaturesImage.h"
#include "Engine.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Disease.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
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
const int alreadyTaking = 30; // the cabinet gives no second dose of a medicine already working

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
		// (doses taken close together top it up, never past mostInBlood)
		if (level > mostInBlood)
			chemicals[r.medicine] = (unsigned char)(level = mostInBlood);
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

// a bottle of medicine `species` made at x, y; with a taker, eaten by it at
// once through the bottle's own eat script (event 12, from the creature), as
// when it eats one; else left to fall where it is
void makeBottle(int species, float x, float y, const std::shared_ptr<Agent>& taker, const std::string& who) {
	auto bottles = [species] {
		std::set<Agent*> out;
		for (auto& a : world.agents)
			if (a && !a->isDying() && a->family == 2 && a->genus == 12 && a->species == species)
				out.insert(a.get());
		return out;
	};
	auto before = bottles();
	world.executeInitScriptText("medicine", makeScript(species - FIRST_SPECIES, x, y));
	if (!taker)
		return;
	for (Agent* bottle : bottles())
		if (!before.count(bottle)) {
			bottle->queueScript(12, AgentRef(taker));
			return;
		}
	fmt::print("* MEDICINE t{} {}: no bottle of 2 12 {} was made\n", world.tickcount, who, species);
}

// the test aid: a bottle beside the creature, eaten by it
void dose(const Body& b, int species) {
	makeBottle(species, b.agent->x + b.agent->getWidth() / 2.0f, b.agent->y, b.agent, b.moniker);
}

// ---- the medicine cabinet (2 8 200, additions/medicine-cabinet.cos) ----
// Its push script (a creature's push or the hand's click, when it is ready:
// OV00, the cooldown, is 0) leaves the one who pressed it in OV04 and a
// request in OV01; here the request is answered (the same tick: a hand
// click is placed by where the hand is), and the lamp and the cooldown are
// kept: after a dose, a giving picture for OV03 steps of 10 ticks, then 2
// (resting) until OV00 counts down to 0, then 0 (ready). (The engine keeps
// the time, not a timer script: a timer script firing on the same tick as a
// click took the cabinet's VM from the click's script, and the click was
// lost.)
const int givingSteps = 3;
// (no rest after a dose: ready again once the dose is out, 3 seconds; it was
// a minute, which the owner found unnecessary, 2026-12-03)
const int cooldownSteps = givingSteps; // 10-tick steps
// its pictures (art/medicine_cabinet.py, C): 0 ready, 1 giving, 2 resting,
// 3 + i giving medicine i with its button pressed and lit
const int givingPicture = 1, restingPicture = 2, readyPicture = 0, firstButtonPicture = 3;

// The three buttons on its control strip, each a small picture of its
// medicine (owner, 2026-12-02: "have each button be a small representation
// of each medicine, and clickable to get each one"): where they are in the
// picture (x0, y0, x1, y1, inclusive), as `art/medicine_cabinet.py
// --from-masters` prints them; keep the two the same.
const int buttonRect[COUNT][4] = {CABINET_BUTTONS};

// the button (0-2) under a point of the world, or -1
int buttonAt(Agent* cab, float wx, float wy) {
	float px = wx - cab->x, py = wy - cab->y;
	for (int i = 0; i < COUNT; i++)
		if (px >= buttonRect[i][0] && px < buttonRect[i][2] + 1 && py >= buttonRect[i][1] && py < buttonRect[i][3] + 1)
			return i;
	return -1;
}

void setPicture(Agent* cab, int pose) {
	if (auto* sp = dynamic_cast<SpritePart*>(cab->part(0))) {
		// (a picture the sprite does not have: the plain giving one)
		if (sp->getSprite() && (unsigned int)(sp->getFirstImg() + pose) >= sp->getSprite()->numframes())
			pose = givingPicture;
		sp->setPose((unsigned int)pose);
	}
}

void gave(const std::shared_ptr<Agent>& cab, int medicine) {
	cab->var[0].setInt(cooldownSteps);
	cab->var[3].setInt(givingSteps);
	setPicture(cab.get(), medicine >= 0 ? firstButtonPicture + medicine : givingPicture);
	world.executeInitScriptText("medicine cabinet", "enum 2 8 200 snde pop2 next");
}

const float symptomScale[COUNT] = {42.0f, 32.0f, 64.0f};
const float worthADose = 0.5f; // (half of where it shows: a mild one is not worth a dose)

// how much medicine i's symptom troubles a creature (1 = where it begins to
// show: histamine B over 42 coughs; fever toxin keeps it hot; pain), or 0
// while that medicine is already working in its blood (no second dose on
// top of the first)
float needOf(oldCreature* c, int i) {
	if (c->getChemical((unsigned char)reliefs[i].medicine) > alreadyTaking)
		return 0.0f;
	return c->getChemical((unsigned char)reliefs[i].symptom) / symptomScale[i];
}

// its worst symptom worth a dose, or -1 if nothing troubles it
int worstSymptom(oldCreature* c, float* howBad = nullptr) {
	int best = -1;
	float worst = worthADose;
	for (int i = 0; i < COUNT; i++)
		if (float bad = needOf(c, i); bad >= worst)
			worst = bad, best = i;
	if (howBad)
		*howBad = best >= 0 ? worst : 0.0f;
	return best;
}

const char* medicineName(int i) {
	static const char* n[COUNT] = {"cough syrup", "fever drops", "painkiller"};
	return i >= 0 && i < COUNT ? n[i] : "nothing";
}

struct CabinetLog {
	int pushes = 0, clicks = 0, buttons = 0, doses = 0, nothing = 0, dropped = 0;
};
CabinetLog s_cabinet;

void answerCabinet(const std::shared_ptr<Agent>& cab) {
	static const bool watch = devenv("OPENC2E_WATCH_MEDICINE") != nullptr;
	std::shared_ptr<Agent> who = cab->var[4].hasAgent() ? cab->var[4].getAgent() : nullptr;
	cab->var[1].setInt(0);
	cab->var[4].setInt(0);
	// the dose comes out of the tray at the cabinet's foot
	float tx = cab->x + cab->getWidth() / 2.0f - 6.0f, ty = cab->y + cab->getHeight() - 30.0f;
	float cx = cab->x + cab->getWidth() / 2.0f;
	auto* ca = who ? dynamic_cast<CreatureAgent*>(who.get()) : nullptr;
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	std::string mon = c && world.history ? world.history->findMoniker(c->getGenome()) : "";
	if (c) {
		// a creature pressed it: the medicine most helpful to it (its worst
		// symptom), given to it there
		s_cabinet.pushes++;
		int i = c->isAlive() ? worstSymptom(c) : -1;
		if (i >= 0) {
			makeBottle(FIRST_SPECIES + i, tx, ty, who, mon);
			s_cabinet.doses++;
			gave(cab, i);
		} else
			s_cabinet.nothing++;
		if (watch)
			fmt::print("* CABINET t{} pushed by {}: {}\n", world.tickcount, mon, i >= 0 ? medicineName(i) : "nothing (no symptom to ease, or its medicine is already working)");
		return;
	}
	// the hand clicked it. On a button: that medicine, to the creature at
	// the cabinet (within reach) that needs it most, or else as a bottle in
	// the tray for the player to give (the player chose the medicine: it goes
	// only to one it eases, never to a creature that does not need it).
	// Elsewhere: the worst-off creature there gets its own medicine, or with
	// nobody ill there a bottle of the next medicine in turn drops into the
	// tray. Bottles drop while fewer than two lie about.
	s_cabinet.clicks++;
	int button = -1;
	if (auto* hand = dynamic_cast<PointerAgent*>(world.hand()))
		button = buttonAt(cab.get(), (float)hand->pointerX(), (float)hand->pointerY());
	if (button >= 0)
		s_cabinet.buttons++;
	std::shared_ptr<Agent> best;
	int bestI = -1;
	float bestBad = 0;
	for (auto& b : livingCreatures()) {
		float bx = b.agent->x + b.agent->getWidth() / 2.0f;
		if (std::abs(bx - cx) > 110.0f || std::abs((b.agent->y + b.agent->getHeight()) - (cab->y + cab->getHeight())) > 60.0f)
			continue;
		float bad = 0;
		int i = button;
		if (button >= 0) {
			bad = needOf(b.c, button);
			if (bad < worthADose)
				continue;
		} else
			i = worstSymptom(b.c, &bad);
		if (i >= 0 && bad > bestBad)
			best = b.agent, bestI = i, bestBad = bad, mon = b.moniker;
	}
	const char* how = button >= 0 ? "its button" : "clicked";
	if (best) {
		makeBottle(FIRST_SPECIES + bestI, tx, ty, best, mon);
		s_cabinet.doses++;
		gave(cab, bestI);
		if (watch)
			fmt::print("* CABINET t{} {}: {} for {}\n", world.tickcount, button >= 0 ? fmt::format("{} {}", medicineName(button), how) : std::string(how), medicineName(bestI), mon);
		return;
	}
	int lying = 0;
	for (auto& a : world.agents)
		if (a && !a->isDying() && a->family == 2 && a->genus == 12 && a->species >= FIRST_SPECIES && a->species < FIRST_SPECIES + COUNT &&
			std::abs(a->x - cx) < 200.0f && std::abs(a->y - cab->y) < 200.0f)
			lying++;
	if (lying >= 2) {
		s_cabinet.nothing++;
		if (watch)
			fmt::print("* CABINET t{} {}: nothing (two bottles already lie about)\n", world.tickcount, button >= 0 ? fmt::format("{} {}", medicineName(button), how) : std::string(how));
		return;
	}
	int i = button;
	if (i < 0) {
		int turn = cab->var[5].hasInt() ? cab->var[5].getInt() : 0;
		i = ((turn % COUNT) + COUNT) % COUNT;
		cab->var[5].setInt(i + 1);
	}
	makeBottle(FIRST_SPECIES + i, tx, ty, nullptr, "");
	s_cabinet.dropped++;
	gave(cab, i);
	if (watch)
		fmt::print("* CABINET t{} {}: a bottle of {} drops into the tray\n", world.tickcount, button >= 0 ? fmt::format("{} {}", medicineName(button), how) : std::string(how), medicineName(i));
}

void tickCabinets() {
	std::vector<std::shared_ptr<Agent>> cabinets;
	for (auto& a : world.agents)
		if (a && !a->isDying() && a->family == 2 && a->genus == CABINET_GENUS && a->species == CABINET_SPECIES)
			cabinets.push_back(a);
	auto ov = [](const std::shared_ptr<Agent>& a, int i) { return a->var[i].hasInt() ? a->var[i].getInt() : 0; };
	for (auto& a : cabinets) {
		if (ov(a, 1) != 0)
			answerCabinet(a);
		if (world.tickcount % 10 != 0)
			continue;
		if (int g = ov(a, 3); g > 0) {
			a->var[3].setInt(g - 1);
			if (g == 1)
				setPicture(a.get(), restingPicture);
		}
		if (int c = ov(a, 0); c > 0) {
			a->var[0].setInt(c - 1);
			if (c == 1)
				setPicture(a.get(), readyPicture);
		}
	}
	static const int watchEvery = devenv("OPENC2E_WATCH_MEDICINE") ? atoi(devenv("OPENC2E_WATCH_MEDICINE")) : 0;
	// (watching: how many creatures pass within 150 px of it, and how many
	// of those have a symptom worth a dose, sampled every 100 ticks)
	static long nearSamples = 0, nearIll = 0;
	if (watchEvery > 0 && world.tickcount % 100 == 0)
		for (auto& cab : cabinets) {
			float cx = cab->x + cab->getWidth() / 2.0f, by = cab->y + cab->getHeight();
			for (auto& b : livingCreatures())
				if (std::abs(b.agent->x + b.agent->getWidth() / 2.0f - cx) < 150.0f && std::abs(b.agent->y + b.agent->getHeight() - by) < 60.0f) {
					nearSamples++;
					if (worstSymptom(b.c) >= 0)
						nearIll++;
				}
		}
	if (watchEvery > 0 && world.tickcount % 1000 == 0)
		fmt::print("* CABINET t{} so far: creature pushes {}, hand clicks {} ({} on a button), doses {}, nothing to give {}, bottles dropped {}; creatures near it {} samples ({} with a symptom)\n", world.tickcount,
			s_cabinet.pushes, s_cabinet.clicks, s_cabinet.buttons, s_cabinet.doses, s_cabinet.nothing, s_cabinet.dropped, nearSamples, nearIll);
}

} // namespace

void tick() {
	if (engine.version != 2)
		return;
	tickCabinets();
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
