/*
 *  Experiments.cpp
 *  openc2e
 *
 *  The Experimentation Chamber's unlock (see Experiments.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "Experiments.h"

#include "Agent.h"
#include "Camera.h"
#include "Engine.h"
#include "SpritePart.h"
#include "World.h"
#include "caosValue.h"
#include "common/devenv.h"
#include "creatures/Lightning.h"
#include "historyManager.h"

#include <algorithm>
#include <fmt/core.h>
#include <ostream>

namespace Experiments {

namespace {

int s_splices = 0;
bool s_haveRecord = false; // this world's save had our lines (else the count is seeded from its records)
bool s_unlocked = false;
std::string s_reason; // frankenstein, splices or test
unsigned int s_unlockedAt = 0; // world tick
std::string s_pending; // a reason: unlock at the next tick (not inside a script)
bool s_counterDirty = false;
bool s_highlight = false;
unsigned int s_checkAt = 0; // (watching: a look at the lab then)

// the domed lab's pieces (cryo-chamber.cos, transit.cos)
const int CABINET[3] = {2, 8, 210};
const int COUNTER[3] = {2, 3, 303};
const int GENERATOR[3] = {3, 10, 11};
const int CONSOLE[3] = {2, 2, 21};
const float CABINET_X = 4395, CABINET_Y = 1500; // (its middle, for the view)

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_EXPERIMENT") != nullptr;
	return w;
}

bool is(const Agent* a, const int c[3]) {
	return a && a->family == c[0] && a->genus == c[1] && a->species == c[2];
}

std::shared_ptr<Agent> find(const int c[3]) {
	for (auto& a : world.agents)
		if (a && !a->isDying() && is(a.get(), c))
			return a;
	return nullptr;
}

bool powerOff() {
	auto gen = find(GENERATOR);
	return gen && gen->var[0].hasInt() && gen->var[0].getInt() == 0;
}

// the counter on the cabinet's small screen (cryo-chamber.cos): the count
// until unlocked (at most 25), then 26 (a snowflake); 27 (dark) while the
// lab has no power
void showCount() {
	s_counterDirty = false;
	auto counter = find(COUNTER);
	auto* sp = counter ? dynamic_cast<SpritePart*>(counter->part(0)) : nullptr;
	if (!sp)
		return;
	unsigned int pose = powerOff() ? SPLICES_TO_UNLOCK + 2 : s_unlocked ? SPLICES_TO_UNLOCK + 1 : (unsigned int)std::min(s_splices, SPLICES_TO_UNLOCK);
	if (sp->getPose() != pose) {
		sp->setPose(pose);
		if (watching())
			fmt::print("* EXPERIMENTS: the counter shows pose {}\n", pose);
	}
}

// the cabinet woken from dormant (its activate 1: it lights up and opens);
// C2 skips an event equal to an object's ACTV, so only from dormant (OV00 0,
// whose scripts leave ACTV 0)
void wakeCabinet() {
	auto cab = find(CABINET);
	if (!cab || !cab->var[0].hasInt() || cab->var[0].getInt() != 0)
		return;
	world.executeInitScriptText("experiments", "enum 2 8 210 doif ov00 eq 0 mesg writ targ 0 endi next");
}

// Records of creatures the gene splicer made from two (since 0.14.1; it
// could not splice before), and its eggs not yet hatched
int spliceEvidence() {
	int n = 0;
	for (auto& [mon, m] : world.history->all())
		if (m.spliced && !m.mother.empty() && !m.father.empty() && m.mother != m.father)
			n++;
	for (auto& [genome, parents] : world.history->splicedGenomes)
		if (parents.first != parents.second && !world.history->hasMoniker(genome))
			n++;
	return n;
}

bool riseEvidence() {
	if (Lightning::someoneRose())
		return true;
	for (auto& e : world.history->lifelog)
		if (e.cause == "rose as Frankenstein's creature")
			return true;
	return false;
}

void doUnlock(const std::string& reason) {
	if (s_unlocked)
		return;
	s_unlocked = true;
	s_reason = reason;
	s_unlockedAt = world.worldtickcount;
	// the lab's power on, if off, through the generator's own script (it
	// starts the lab's machines, and the splicer's console takes its state)
	bool powered = false;
	if (powerOff()) {
		world.executeInitScriptText("experiments", "enum 3 10 11 doif ov00 eq 0 mesg writ targ 0 endi next");
		powered = true;
	}
	wakeCabinet();
	showCount();
	// the view swings to the cabinet
	if (engine.camera) {
		engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
		engine.camera->moveTo((int)(CABINET_X - engine.camera->getWidth() / 2.0f), (int)(CABINET_Y - engine.camera->getHeight() / 2.0f), smoothscroll);
	}
	// a notice on the status bar, and a line in the world's history
	// (player-visible: British spelling)
	lifeLogEntry e;
	e.kind = lifeLogEntry::milestone;
	e.tick = world.worldtickcount;
	e.name = "The Cryolab";
	e.cause = reason == "frankenstein" ? "Lightning has raised the dead, and the cryo cabinet in the domed lab has woken."
			  : reason == "splices"	? "Twenty-five splices in the gene lab have woken the cryo cabinet in the domed lab."
									: "The cryo cabinet in the domed lab has woken.";
	e.x = (int)CABINET_X;
	e.y = (int)CABINET_Y;
	world.history->lifelog.push_back(e);
	world.history->notices.push_back(e);
	s_highlight = true;
	if (watching())
		s_checkAt = world.tickcount + 300;
	fmt::print("* EXPERIMENTS: the Cryolab unlocked ({}, {} splices){}\n", reason, s_splices, powered ? "; the lab's power turned on" : "");
}

} // namespace

void reset() {
	s_splices = 0;
	s_haveRecord = false;
	s_unlocked = false;
	s_reason.clear();
	s_unlockedAt = 0;
	s_pending.clear();
	s_counterDirty = false;
	s_highlight = false;
	s_checkAt = 0;
}

void afterLoad() {
	if (engine.version != 2 || !world.history)
		return;
	if (!s_haveRecord) {
		s_splices = spliceEvidence();
		s_haveRecord = true;
		fmt::print("* EXPERIMENTS: no record in this world yet; {} two-creature splices found in its records\n", s_splices);
	}
	if (const char* t = devenv("OPENC2E_TEST_EXPERIMENT"); t && std::string(t).rfind("splices:", 0) == 0) {
		s_splices = std::max(0, atoi(t + 8));
		fmt::print("* TEST EXPERIMENT: splices set to {}\n", s_splices);
	}
	if (!s_unlocked) {
		if (riseEvidence())
			s_pending = "frankenstein";
		else if (s_splices >= SPLICES_TO_UNLOCK)
			s_pending = "splices";
	} else
		wakeCabinet(); // (made anew, dormant, at each load)
	showCount();
	if (watching() || s_unlocked)
		fmt::print("* EXPERIMENTS: {} splices; {}\n", s_splices, s_unlocked ? "unlocked (" + s_reason + ")" : s_pending.empty() ? "locked" : "unlocking (" + s_pending + ")");
}

void tick() {
	if (engine.version != 2 || !world.history)
		return;
	if (static const char* t = devenv("OPENC2E_TEST_EXPERIMENT"); t && std::string(t) == "unlock" && world.tickcount == 30)
		unlock("test");
	if (!s_pending.empty()) {
		std::string r = s_pending;
		s_pending.clear();
		doUnlock(r);
	}
	// (the counter, as the count or the power changes: the player's power
	// button, the generator's own scripts)
	if (s_counterDirty || world.tickcount % 20 == 0)
		showCount();
	// (watching: how the lab stands half a minute after it unlocked)
	if (s_checkAt && world.tickcount == s_checkAt) {
		s_checkAt = 0;
		auto gen = find(GENERATOR), cab = find(CABINET), con = find(CONSOLE), counter = find(COUNTER);
		auto ov = [](std::shared_ptr<Agent>& a, int i) { return a && a->var[i].hasInt() ? a->var[i].getInt() : -1; };
		auto* sp = counter ? dynamic_cast<SpritePart*>(counter->part(0)) : nullptr;
		fmt::print("* EXPERIMENTS check: generator OV00 {}, console OV01 {}, cabinet OV00 {}, counter pose {}, view middle {},{}\n", ov(gen, 0), ov(con, 1), ov(cab, 0),
			sp ? (int)sp->getPose() : -1, engine.camera ? (int)engine.camera->getXCentre() : -1, engine.camera ? (int)engine.camera->getYCentre() : -1);
	}
}

void spliced(Agent* by, const std::string& mum, const std::string& dad) {
	if (engine.version != 2 || !is(by, CONSOLE) || mum.empty() || mum == dad)
		return;
	s_splices++;
	s_counterDirty = true;
	fmt::print("* EXPERIMENTS: splice {} ({} and {})\n", s_splices, mum, dad);
	if (!s_unlocked && s_splices >= SPLICES_TO_UNLOCK && s_pending.empty())
		s_pending = "splices";
}

void risen(const std::string& moniker) {
	if (engine.version != 2 || s_unlocked)
		return;
	if (watching())
		fmt::print("* EXPERIMENTS: {} rose as Frankenstein's creature\n", moniker);
	s_pending = "frankenstein";
}

bool unlocked() {
	return s_unlocked;
}

int splices() {
	return s_splices;
}

void setSplices(int n) {
	s_splices = std::max(0, n);
	s_counterDirty = true;
	fmt::print("* EXPERIMENTS: splices set to {}\n", s_splices);
	if (!s_unlocked && s_splices >= SPLICES_TO_UNLOCK && s_pending.empty())
		s_pending = "splices";
}

void unlock(const std::string& reason) {
	if (!s_unlocked)
		s_pending = reason;
}

bool takeHighlightRequest() {
	bool h = s_highlight;
	s_highlight = false;
	return h;
}

// Saved always (a world with these lines has its own count, not one seeded
// from its records)
void save(std::ostream& out) {
	out << "experiment-splices " << s_splices << "\n";
	if (s_unlocked)
		out << "experiment-unlocked " << s_reason << " " << s_unlockedAt << "\n";
}

bool readLine(const std::string& key, std::istringstream& line) {
	if (key == "experiment-splices") {
		line >> s_splices;
		s_haveRecord = true;
		return true;
	}
	if (key == "experiment-unlocked") {
		if (line >> s_reason) {
			line >> s_unlockedAt;
			s_unlocked = true;
		}
		s_haveRecord = true;
		return true;
	}
	return false;
}

} // namespace Experiments
