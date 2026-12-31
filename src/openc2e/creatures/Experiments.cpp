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
#include "TestCreatures.h"

#include "Agent.h"
#include "Camera.h"
#include "Engine.h"
#include "PointerAgent.h"
#include "SpritePart.h"
#include "Vehicle.h"
#include "World.h"
#include "caosValue.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Collective.h"
#include "creatures/Assimilation.h"
#include "creatures/Breeding.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Disease.h"
#include "creatures/Lightning.h"
#include "creatures/Pheromones.h"
#include "creatures/Recipes.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "creatures/Achievements.h"
#include "creatures/Flight.h"
#include "creatures/Hopping.h"
#include "creatures/Heredity.h"
#include "creatures/Inbreeding.h"
#include "creatures/Nature.h"
#include "creatures/Quirks.h"

#include <algorithm>
#include <array>
#include <set>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <ostream>

namespace Experiments {

Agent* g_still = nullptr;

namespace {

int s_splices = 0;
bool s_haveRecord = false; // this world's save had our lines (else the count is seeded from its records)
bool s_unlocked = false;
std::string s_reason; // frankenstein, splices, test, or PREFERENCE
const char* const PREFERENCE = "preference"; // (woken by Preferences, not in this world's own right)
int s_everEarned = -1, s_everywhere = -1; // the player's settings (-1: not read yet)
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
const int READER[3] = {2, 3, 302};
const int SAUNA_SEAT[3] = {2, 3, 296};

// ---- the cryo cabinet's state (phase 2) ----
Pod s_pod = Pod::EMPTY;
AgentRef s_who; // the creature in it
std::string s_mon; // its moniker
bool s_dead = false; // a body
// its life stage and where its feet and middle were, last tick frozen (it
// may grow, or die, while frozen: the slow clock ages it all the way); -1
// until it is first seen frozen
int s_seenStage = -1;
float s_seenMidX = 0, s_seenBottom = 0;
unsigned int s_frozenTicks = 0; // world ticks frozen this time
unsigned int s_stay = 0; // (stayNumber)
unsigned int s_stateTicks = 0; // in this state
bool s_quick = false; // (thawing) quickly
std::vector<Change> s_changes;
AgentRef s_cab, s_reader; // (found again when gone)
// the cabinet's doorway (art/cryo_cabinet.py: DOORWAY_1X x 24.6-76.4, y
// 40.2-160.1 of its picture): the creature in it stands in its middle, and
// is drawn only within it, as the cabinet's front and door would hide the rest
const float DOOR_X0 = 25, DOOR_X1 = 76, DOOR_Y0 = 40, DOOR_Y1 = 160;
Agent* s_cabined = nullptr; // the creature in the cabinet (cabinetClip), or null
float s_door[4] = {0, 0, 0, 0}; // its doorway in the world: x0, y0, x1, y1
std::string s_status; // a line for the status bar
uint32_t s_statusUntil = 0; // (real time, ms)
void (*s_kitOpener)() = nullptr; // the Cryolab's window (a click on the frozen cabinet)
// a frozen creature in a save, put back once the additions have run
struct Loaded {
	std::string state, mon;
	unsigned int ticks = 0;
	bool dead = false;
};
Loaded s_loaded;
// after it is let out: the cyan fading, a shiver, the quick thaw's ache,
// knocked out (world ticks left of each), by moniker
struct After {
	unsigned int fadeLeft = 0, fadeTotal = 0, shiverLeft = 0, shockLeft = 0, koLeft = 0;
	bool eased = false; // the sauna has eased its ache
	bool active() const { return fadeLeft || shiverLeft || shockLeft || koLeft; }
};
std::map<std::string, After> s_after;
// how cyan each creature is drawn now (the pod's and those fading)
std::map<Agent*, std::pair<AgentRef, float>> s_drawn;
// (What a creature passes down was kept here until 2026-12-17: what the
// unborn were owed, what each creature carried unseen, and fixed odds for
// passing it on. It is genes now, in Heredity.h; a world saved before has
// its old lines made into genes as it loads, readLine below.)
// recipes in force, by moniker (phase 4): their clocks count down as
// Lightning's do (a tenth while frozen); `on` while its rules run
struct RecipeOn {
	std::string key, options;
	float left = 0;
	long span = 0; // 0: `left`; LIFETIME or FOREVER
	bool inherit = false; // (unused since 2026-12-17: its gene, Heredity.h)
	bool on = false; // (its rules added to Pheromones)
	long ticksLeft() const { return span ? span : (long)std::ceil(left); }
};
std::map<std::string, std::vector<RecipeOn>> s_recipes;
const unsigned int RECIPE_STEP = 50; // recipes' clocks are looked at every 5 seconds
const char* const KIND_WORDS[] = {"lightning", "zap", "raise", "repair", "undo", "recipe", "unrecipe", "cure"};
const int NUM_KIND_WORDS = (int)(sizeof(KIND_WORDS) / sizeof(KIND_WORDS[0]));
// whom each creature has imprinted on (moniker, or "hand"), by moniker
std::map<std::string, std::string> s_imprints;

const unsigned int SLOW_THAW_TICKS = 300; // the slow thaw's extra half minute
const unsigned int FADE_TICKS = 600; // the cyan fades over a minute ...
const unsigned int LONG_STAY = 18000; // ... and longer after a stay of more than a game day
const unsigned int SHOCK_TICKS = 3000; // a quick thaw's ache: five minutes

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

bool cabMiddleNow(float& x, float& y); // (below)

void doUnlock(const std::string& reason) {
	if (s_unlocked && !(s_reason == PREFERENCE && reason != PREFERENCE)) // (woken by Preferences, and now earned here as well)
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
	if (reason == PREFERENCE) { // (nothing has happened here to swing the view to, or to tell of)
		fmt::print("* EXPERIMENTS: the Cryolab is active here by the player's preference{}\n", powered ? "; the lab's power turned on" : "");
		return;
	}
	// the view swings to the cabinet, wherever it stands now (owner,
	// 2026-12-15: a moved cabinet is followed, not its usual place)
	float cx, cy;
	cabMiddleNow(cx, cy);
	if (engine.camera) {
		engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
		engine.camera->moveTo((int)(cx - engine.camera->getWidth() / 2.0f), (int)(cy - engine.camera->getHeight() / 2.0f), smoothscroll);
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
	e.x = (int)cx;
	e.y = (int)cy;
	world.history->lifelog.push_back(e);
	world.history->notices.push_back(e);
	s_highlight = true;
	if (watching())
		s_checkAt = world.tickcount + 300;
	fmt::print("* EXPERIMENTS: the Cryolab unlocked ({}, {} splices){}\n", reason, s_splices, powered ? "; the lab's power turned on" : "");
}

// Preferences > World > "Cryolab active in every world" (owner, 2026-12-31),
// offered once any world has earned the Cryolab: ticked, a world that has
// not earned it has it all the same; unticked, such a world's cabinet goes
// back to sleep, once nobody is in it. A world that earned it keeps it.
void followPreference() {
	if (s_unlocked && s_reason != PREFERENCE && s_reason != "test" && !everEarned()) {
		s_everEarned = 1;
		writePlayerSetting("cryolab-earned", "1");
	}
	bool want = everEarned() && activeEverywhere();
	if (!s_unlocked && want && s_pending.empty()) {
		s_pending = PREFERENCE;
	} else if (s_unlocked && s_reason == PREFERENCE && !want && s_pod == Pod::EMPTY) {
		auto cab = find(CABINET);
		if (cab && cab->var[0].hasInt() && cab->var[0].getInt() != 0 && cab->var[0].getInt() != 2)
			return; // (its door is moving: once it stands open)
		s_unlocked = false;
		s_reason.clear();
		s_highlight = false;
		// (open, its door shuts, and it is dormant again)
		world.executeInitScriptText("experiments", "enum 2 8 210 doif ov00 eq 2 mesg writ targ 2 endi next");
		showCount();
		fmt::print("* EXPERIMENTS: the Cryolab sleeps here again, by the player's preference\n");
	}
}

std::shared_ptr<Agent> cached(AgentRef& ref, const int c[3]) {
	if (!ref || ref->isDying())
		ref = AgentRef(find(c));
	return ref.lock();
}

std::shared_ptr<Agent> cabinet() {
	return cached(s_cab, CABINET);
}

bool cabMiddleNow(float& x, float& y) {
	if (auto cab = cabinet()) {
		x = cab->x + cab->getWidth() / 2.0f;
		y = cab->y + cab->getHeight() / 2.0f;
		return true;
	}
	x = CABINET_X;
	y = CABINET_Y;
	return false;
}

int ov(const std::shared_ptr<Agent>& a, int i) {
	return a && a->var[i].hasInt() ? a->var[i].getInt() : -1;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(Agent* a) {
	oldCreature* c = creatureOf(a);
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

std::string nameOf(Agent* a, const std::string& mon) {
	if (!mon.empty() && world.history->hasMoniker(mon) && !world.history->getMoniker(mon).name.empty())
		return world.history->getMoniker(mon).name;
	oldCreature* c = creatureOf(a);
	int g = c ? (int)c->getGenus() : 1;
	return g == 2 ? "The grendel" : g == 3 ? "The ettin" : "The norn";
}

// a line on the status bar for a few seconds (player-visible: British)
void say(const std::string& text) {
	s_status = text;
	s_statusUntil = engine.get_ticks_msec() + 6000;
	if (watching())
		fmt::print("* EXPERIMENTS says: {}\n", text);
}

// the cabinet's body (x 13-88 of its 100, art/cryo_cabinet.py BODY_1X), from
// its top to its plinth
bool overCabinet(const std::shared_ptr<Agent>& cab, float x, float y) {
	return x >= cab->x + 13 && x <= cab->x + 88 && y >= cab->y + 20 && y <= cab->y + 176;
}

// set down beside the cabinet, on the lab floor, right of it (left of it is
// the glass lift)
void setDownOutside(Agent* a, const std::shared_ptr<Agent>& cab) {
	float nx = cab->x + 104, ny = cab->y + 176 - a->getHeight() - 2;
	a->moveTo(nx, ny);
	a->tryMoveToPlaceAround(nx, ny);
	a->velx = a->vely = 0;
	a->falling = true;
}

void execCabinet(const std::string& caos) {
	world.executeInitScriptText("experiments", "enum 2 8 210 " + caos + " next");
}

// the reader's kind for a creature: 1 norn, 2 ettin, 3 grendel
int readerKind(Agent* a) {
	oldCreature* c = creatureOf(a);
	int g = c ? (int)c->getGenus() : 1;
	return g == 2 ? 3 : g == 3 ? 2 : 1;
}

// the reader's heart races for a while (a change being made)
void raceReader(int ticks) {
	if (auto r = cached(s_reader, READER)) {
		r->var[1].setInt(ticks);
		r->var[3].setInt(0);
	}
}

void setFrost(Agent* a, float k) {
	if (!a)
		return;
	k = std::round(std::clamp(k, 0.0f, 1.0f) * 10.0f) / 10.0f;
	auto it = s_drawn.find(a);
	float was = it == s_drawn.end() ? 0.0f : it->second.second;
	if (k == was)
		return;
	if (k == 0)
		s_drawn.erase(a);
	else
		s_drawn[a] = {AgentRef(a), k};
	if (auto* sc = dynamic_cast<SkeletalCreature*>(a))
		sc->recolour();
}

// stood still facing the viewer, its face still, its eyes shut
void holdStill(Agent* a) {
	auto* sc = dynamic_cast<SkeletalCreature*>(a);
	if (!sc)
		return;
	if (!a->paused) {
		a->stopScript();
		sc->stopWalking();
		a->velx = a->vely = 0;
		a->paused = true;
	}
	g_still = a;
	sc->setFacialExpression(0);
	sc->setEyesClosed(true);
	sc->setPose("1" + std::string(14, '1'));
}

// stood in the middle of the doorway, its feet on the cabin's floor. A
// creature boards by its box (50 px wide from its x), not by its picture,
// which can be far wider: a giant norn's ear stood out past the cabinet's
// left side (owner, 2026-12-11). Each tick it is held, so it stays there
// as it grows, or as its pose changes.
void centreInCabinet(Agent* who, const std::shared_ptr<Agent>& cab) {
	auto* sc = dynamic_cast<SkeletalCreature*>(who);
	auto* v = dynamic_cast<Vehicle*>(cab.get());
	if (!sc || !v)
		return;
	const float nx = cab->x + (DOOR_X0 + DOOR_X1) / 2.0f - sc->drawnWidth() / 2.0f;
	const float ny = cab->y + v->cabinbottom - who->getHeight();
	if (std::fabs(nx - who->x) >= 0.5f || std::fabs(ny - who->y) >= 0.5f)
		who->moveTo(nx, ny);
	who->velx = who->vely = 0;
}

// out of the cabinet while held (keepsIn should not let that be: the lab
// lift took a frozen norn with it): back in, as it was
void putBack(const std::shared_ptr<Agent>& who, const std::shared_ptr<Agent>& cab) {
	std::string where = who->invehicle ? fmt::format("in {} {} {}", (int)who->invehicle->family, (int)who->invehicle->genus, who->invehicle->species)
					  : who->carriedby ? fmt::format("held by {} {} {}", (int)who->carriedby->family, (int)who->carriedby->genus, who->carriedby->species)
									   : std::string("loose");
	if (who->carriedby)
		who->carriedby->dropCarried(AgentRef(who.get()));
	if (who->invehicle)
		who->invehicle->dropCarried(AgentRef(who.get()));
	cab->addCarried(AgentRef(who.get()));
	who->paused = false; // (so holdStill stops it again)
	holdStill(who.get());
	fmt::print("* EXPERIMENTS: {} was out of the cryo cabinet while held ({}, at {:.0f}, {:.0f}): put back\n", s_mon, where, who->x, who->y);
}

// which creature is drawn within the doorway, and where the doorway is
void noteCabined() {
	s_cabined = nullptr;
	if (s_pod == Pod::EMPTY)
		return;
	auto who = s_who.lock();
	auto cab = cabinet();
	if (!who || !cab || who->invehicle.get() != cab.get())
		return;
	s_cabined = who.get();
	s_door[0] = cab->x + DOOR_X0;
	s_door[1] = cab->y + DOOR_Y0;
	s_door[2] = cab->x + DOOR_X1;
	s_door[3] = cab->y + DOOR_Y1;
}

void tellStory(const std::string& mon, const std::string& sentence) {
	if (!mon.empty() && world.history->hasMoniker(mon))
		world.history->tell(mon, storyEntry::cryolab, "", sentence);
}

// a line in its life story and in the world's history (the Chronicles
// Kit's History page; not a notice). Player-visible: British spelling.
void chronicle(const std::string& mon, const std::string& sentence) {
	tellStory(mon, sentence);
	if (!mon.empty() && world.history->hasMoniker(mon))
		world.history->chronicle(lifeLogEntry::cryolab, mon, sentence);
}

std::string durationWords(unsigned int ticks) {
	unsigned int minutes = (ticks + 300) / 600;
	if (minutes < 1)
		return "less than a minute";
	if (minutes < 60)
		return fmt::format("{} minute{}", minutes, minutes == 1 ? "" : "s");
	unsigned int hours = (minutes + 30) / 60;
	return fmt::format("{} hour{}", hours, hours == 1 ? "" : "s");
}

void closeAndFreeze() {
	auto who = s_who.lock();
	auto cab = cabinet();
	if (!who || !cab)
		return;
	holdStill(who.get());
	if (auto r = cached(s_reader, READER))
		r->var[2].setInt(readerKind(who.get())); // (shown once it is frozen)
	execCabinet("mesg writ targ 1"); // (its activate 2: the door shuts, frost, fog)
	s_pod = Pod::CLOSING;
	s_stateTicks = 0;
	s_frozenTicks = 0;
	s_seenStage = -1;
	s_changes.clear();
	Lightning::setTimeScale(s_mon, 0.1f);
	world.selectCreature(who);
	fmt::print("* EXPERIMENTS: {} ({}) shut in the cryo cabinet{}\n", s_mon, nameOf(who.get(), s_mon), s_dead ? " (a body)" : "");
}

// the cabinet's look and the reader as they are while frozen (a world loaded)
void showFrozen(Agent* who) {
	execCabinet("setv ov00 4 setv ov01 0 setv ov02 0 setv actv 2 part 0 pose 3 part 1 pose 16 tick 1");
	int k = readerKind(who);
	world.executeInitScriptText("experiments", fmt::format("enum 2 3 302 setv ov00 {} setv ov02 {} setv ov01 0 setv ov03 0 next", k, k));
}

void clearPod() {
	if (auto who = s_who.lock(); who && who.get() == g_still)
		who->paused = false;
	g_still = nullptr;
	s_cabined = nullptr;
	s_pod = Pod::EMPTY;
	s_who = AgentRef();
	s_mon.clear();
	s_dead = false;
	s_seenStage = -1;
	s_frozenTicks = 0;
	s_stateTicks = 0;
	s_changes.clear();
}

void startCabinetThaw() {
	execCabinet("mesg writ targ 2"); // (its deactivate: the frost clears)
	s_pod = Pod::THAWING;
	s_stateTicks = 0;
}

bool isIn(const std::shared_ptr<Agent>& a, const int c[3]) {
	return a && a->invehicle && is(a->invehicle.get(), c);
}

// why: "strain" (its changes) or "thaw" (a quick thaw's faint), for its
// life story and the world's history, which would otherwise say it fell
// unconscious for want of energy
void knockOut(oldCreature* c, After& af, unsigned int ticks, const char* why) {
	auto* c2 = dynamic_cast<c2Creature*>(c);
	if (!c2 || !c2->isAlive())
		return;
	const bool was = c2->isUnconscious();
	c2->setUnconscious(true);
	af.koLeft = std::max(af.koLeft, ticks);
	std::string mon = world.history->findMoniker(c2->getGenome());
	if (was || mon.empty() || !world.history->hasMoniker(mon))
		return;
	const std::string detail = std::string("cryolab-") + why;
	// (player-visible: British)
	const char* cause = std::string(why) == "strain" ? "knocked out by the strain of their changes in the cryo cabinet" : "fainted from a quick thaw";
	if (auto& story = world.history->getMoniker(mon).story; !story.empty() && story.back().kind == storyEntry::unconscious)
		story.back().detail = detail;
	for (auto* list : {&world.history->lifelog, &world.history->notices})
		if (!list->empty() && list->back().kind == lifeLogEntry::unconscious && list->back().moniker == mon)
			list->back().cause = cause;
}

// let out: the changes made, in order (a body raised first), the strain and
// the thaw's shock felt
// a recipe that gives a germ (Assimilation: "carry-germ", phase 7)
bool carriesGerm(const Recipes::Recipe& rec) {
	return std::any_of(rec.rules.begin(), rec.rules.end(), [](const std::string& l) { return l.find("carry-germ") != std::string::npos; });
}

void release() {
	auto who = s_who.lock();
	auto cab = cabinet();
	std::string mon = s_mon;
	const bool quick = s_quick;
	const unsigned int stay = s_frozenTicks;
	std::vector<Change> todo = s_changes;
	const int strained = strain() + (quick ? QUICK_THAW_STRAIN : 0);
	if (who && who->invehicle && cab && who->invehicle.get() == cab.get())
		if (auto* v = dynamic_cast<Vehicle*>(cab.get()))
			v->dropCarried(AgentRef(who.get()));
	// stood on the lab floor in front of the cabinet (where it was let go, a
	// wide creature's box reached over the glass lift's shaft beside it, and
	// it fell through)
	if (who && cab && !who->isDying()) {
		float nx = cab->x + 50 - who->getWidth() / 2.0f, ny = cab->y + 175 - who->getHeight();
		who->moveTo(nx, ny);
		who->tryMoveToPlaceAround(nx, ny);
		who->velx = who->vely = 0;
	}
	if (who)
		who->paused = false;
	g_still = nullptr;
	s_cabined = nullptr;
	Lightning::setTimeScale(mon, 1.0f);
	s_pod = Pod::EMPTY;
	s_who = AgentRef();
	s_changes.clear();
	s_dead = false;
	if (!who || who->isDying()) {
		s_mon.clear();
		return;
	}
	if (auto* sc = dynamic_cast<SkeletalCreature*>(who.get()))
		sc->setPose("2" + std::string(14, '1')); // (facing the room again; its mind poses it next)
	std::vector<std::string> made, refused;
	// a body raised first: a new creature with a new moniker
	for (auto& ch : todo)
		if (ch.kind == ChangeKind::RAISE) {
			std::string what;
			if (Lightning::raise(who, &what)) {
				std::string now = monikerOf(who.get());
				std::string as = nameOf(who.get(), now);
				if (as.rfind("The ", 0) == 0)
					as[0] = 't'; // (mid-sentence: "as the norn")
				chronicle(mon, "Was raised from the dead in the cryo cabinet, as " + as);
				mon = now;
				made.push_back("raised as Frankenstein's creature");
			} else
				refused.push_back("Frankenstein's creature (" + what + ")");
		}
	oldCreature* c = creatureOf(who.get());
	const bool alive = c && c->isAlive();
	for (auto& ch : todo) {
		if (ch.kind == ChangeKind::RAISE)
			continue;
		std::string what;
		bool ok = false;
		if (!alive) {
			refused.push_back(changeName(ch) + " (a body)");
			continue;
		}
		switch (ch.kind) {
			case ChangeKind::LIGHTNING: ok = Lightning::apply(who, ch.key, ch.ticks, false, &what); break; // (passed down: a gene, below)
			case ChangeKind::ZAP:
				c->addChemical(1, 200); // (the jolt itself)
				ok = ch.key.empty() || Lightning::apply(who, ch.key, Lightning::NATURE, false, &what);
				break;
			case ChangeKind::UNDO:
				ok = Lightning::undo(who.get(), ch.key, &what);
				// (the gene that passed it down goes too: undone, it is gone
				// from their line)
				if (ok)
					Heredity::takeTrait(mon, ch.key);
				break;
			case ChangeKind::RECIPE: ok = giveRecipe(mon, ch.key, ch.options, ch.ticks, false, &what); break;
			case ChangeKind::UNDO_RECIPE:
				ok = takeRecipe(mon, ch.key);
				if (ok)
					Heredity::takeTrait(mon, "recipe:" + ch.key);
				if (!ok)
					what = "they did not have it";
				// Assimilation undone: every creature it turned is cured
				// (owner, 2026-12-11: "the Cryolab's undo cures it")
				if (ok)
					if (const Recipes::Recipe* rec = Recipes::find(ch.key); rec && carriesGerm(*rec))
						if (int n = Assimilation::cureAllOf(mon))
							what = fmt::format("{} it had turned cured", n);
				break;
			case ChangeKind::CURE: ok = Assimilation::cure(mon, &what); break;
			case ChangeKind::QUIRK: // (into its genes, for good; passed down or not as chosen)
				if (const int q = Quirks::fromKey(ch.key); q >= 0) {
					Quirks::give(mon, q, ch.inherit, ch.recessive);
					if (ch.inherit && who->babymoniker != 0 && (ch.recessive || rand_bool()))
						Quirks::giveUnborn(genomeNameFromInt(who->babymoniker), q, ch.recessive);
					Achievements::note("custom_character", mon, Quirks::name(q));
					ok = true;
				}
				break;
			case ChangeKind::UNDO_QUIRK:
				if (const int q = Quirks::fromKey(ch.key); q >= 0)
					Quirks::takeAway(mon, q), ok = true;
				break;
			case ChangeKind::REPAIR: {
				int n = 0;
				if (auto* c2 = dynamic_cast<c2Creature*>(c))
					for (auto& o : c2->getOrgans())
						if (o->getInitialLifeforce() > 0 && o->getLongTermLifeforce() < o->getInitialLifeforce() * 0.9f) {
							o->restoreLifeforce(o->getInitialLifeforce(), o->getInitialLifeforce());
							n++;
						}
				ok = true;
				what = fmt::format("{} organ{} mended", n, n == 1 ? "" : "s");
				break;
			}
			default: break;
		}
		(ok ? made : refused).push_back(ok ? changeName(ch) : changeName(ch) + " (" + what + ")");
		// with "Pass down to their young" ticked, it is written into their
		// genes (Heredity.h: dominant, one copy, or recessive, two, as the
		// player chose; owner, 2026-12-17), and a baby she carries may have
		// the copy she passes it
		if (ok && ch.inherit && (ch.kind == ChangeKind::LIGHTNING || ch.kind == ChangeKind::RECIPE)) {
			// (a recipe's options as given: a hive's name put in, so the young join her hive)
			std::string options = ch.options;
			if (ch.kind == ChangeKind::RECIPE)
				for (auto& r : recipesOf(mon))
					if (r.key == ch.key)
						options = r.options;
			std::string key = ch.kind == ChangeKind::RECIPE ? "recipe:" + ch.key : ch.key;
			if (ch.kind == ChangeKind::LIGHTNING) // (the effect's own key: "size" made as giant or tiny)
				for (auto& f : Lightning::inForce(who.get()))
					if (f.key == ch.key || (ch.key == "size" && (f.key == "giant" || f.key == "tiny")))
						key = f.key;
			const Heredity::Dominance d = ch.recessive ? Heredity::RECESSIVE : Heredity::DOMINANT;
			Heredity::giveTrait(mon, key, d, ch.ticks, options);
			if (who->babymoniker != 0 && (ch.recessive || rand_bool()))
				Heredity::giveTraitUnborn(genomeNameFromInt(who->babymoniker), Heredity::Trait{key, d, ch.ticks, options, 1});
		}
		if (watching())
			fmt::print("* EXPERIMENTS: {} {}: {}\n", changeName(ch), ok ? "made" : "refused", what);
	}
	After& af = s_after[mon];
	// the cyan fades over a minute, longer after a long stay (freezer
	// burn), and it shivers half as long
	af.fadeTotal = FADE_TICKS + std::min(5400u, stay > LONG_STAY ? (stay - LONG_STAY) / 6 : 0u);
	af.fadeLeft = af.fadeTotal;
	af.shiverLeft = af.fadeTotal / 2;
	std::string sentence = fmt::format("Came out of the cryo cabinet after {} frozen, thawed {}", durationWords(stay), quick ? "quickly" : "slowly");
	if (!made.empty()) {
		sentence += "; woke changed: ";
		for (size_t i = 0; i < made.size(); i++)
			sentence += (i ? ", " : "") + made[i];
	}
	chronicle(mon, sentence);
	// (after its line, so its story tells a faint after it came out)
	if (alive) {
		if (strained >= STRAIN_KNOCKOUT)
			knockOut(c, af, std::min(1200u, 300 + (unsigned int)(strained - STRAIN_KNOCKOUT) * 30), "strain"); // (two minutes at most)
		if (quick) {
			c->addChemical(1, 150); // (its heart strained: a pain)
			af.shockLeft = SHOCK_TICKS;
			if (!af.koLeft && rand_float(0, 1) < 0.5f)
				knockOut(c, af, 80, "thaw"); // (a brief faint)
		}
	}
	fmt::print("* EXPERIMENTS: {} let out of the cryo cabinet after {} ticks frozen ({} thaw, strain {}): {} made{}{}; cyan for {} ticks{}{}\n", mon, stay, quick ? "quick" : "slow",
		strained, made.size(), refused.empty() ? "" : ", refused: ", [&] { std::string r; for (auto& x : refused) r += x + "; "; return r; }(), af.fadeTotal,
		af.koLeft ? fmt::format(", out cold for {} ticks", af.koLeft) : std::string(), af.shockLeft ? ", aching (thaw shock)" : "");
	s_mon.clear();
}

// ---- recipes in force -------------------------------------------------------------

std::string origin(const std::string& key) {
	return "recipe:" + key;
}

// a recipe whose rules name {hive} (the Hive mind, phase 6) keeps its
// hive's name with its options ("hive=hive-K3BX"), so the members a kiss
// brings in and the young it is passed down to share it
bool namesHive(const Recipes::Recipe& rec) {
	return std::any_of(rec.rules.begin(), rec.rules.end(), [](const std::string& l) { return l.find("{hive}") != std::string::npos; });
}

std::string hiveIn(const std::string& options) {
	Recipes::Chosen c = Recipes::readChosen(options);
	auto it = c.find("hive");
	return it == c.end() ? std::string() : it->second;
}

// the recipe's rules for this creature, its options and hive put in
std::string rulesOf(const Recipes::Recipe& rec, const std::string& options, const std::string& mon) {
	std::string text = Recipes::expand(rec, Recipes::readChosen(options));
	if (namesHive(rec)) {
		std::string hive = hiveIn(options);
		if (hive.empty())
			hive = "hive-" + mon;
		for (size_t at; (at = text.find("{hive}")) != std::string::npos;)
			text.replace(at, 6, hive);
	}
	return text;
}

// its rules running (or not)
void activate(const std::string& mon, RecipeOn& r) {
	const Recipes::Recipe* rec = Recipes::find(r.key);
	if (!rec || rec->later) {
		r.on = false;
		return;
	}
	std::string errors;
	Pheromones::addRuleSet(mon, origin(r.key), rulesOf(*rec, r.options, mon), &errors);
	r.on = true;
	if (watching())
		fmt::print("* EXPERIMENTS: {}'s {} running{}\n", mon, r.key, errors.empty() ? "" : " (with mistakes: " + errors + ")");
}

void deactivate(const std::string& mon, RecipeOn& r) {
	if (r.on)
		Pheromones::removeRuleSet(mon, origin(r.key));
	r.on = false;
}

// every few seconds: each recipe's clock run down at its creature's rate,
// those run out taken away; at death a lifetime's end and forever's wait
// (they go with it if it rises), and go when the body has gone
void recipeTick() {
	for (auto it = s_recipes.begin(); it != s_recipes.end();) {
		const std::string& mon = it->first;
		auto& list = it->second;
		const bool known = world.history->hasMoniker(mon);
		monikerData* m = known ? &world.history->getMoniker(mon) : nullptr;
		std::shared_ptr<Agent> a = m ? m->owner.lock() : nullptr;
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		const bool alive = c && c->isAlive();
		const bool died = m && m->died;
		const bool bodyGone = !a || a->isDying();
		const float rate = Lightning::timeScale(mon);
		for (auto r = list.begin(); r != list.end();) {
			bool end = false;
			const char* why = "";
			if (alive) {
				if (r->span == 0) {
					r->left -= RECIPE_STEP * rate;
					if (r->left <= 0)
						end = true, why = "ran out";
				}
				if (!end && !r->on)
					activate(mon, *r);
			} else if (died || !c) {
				// dead (or its body gone): its rules stop; a lifetime's end,
				// forever's wait for a rising while the body lies
				deactivate(mon, *r);
				if (r->span != Lightning::FOREVER && (died || bodyGone))
					end = true, why = "ended with its life";
				else if (r->span == Lightning::FOREVER && (died || !m) && bodyGone)
					end = true, why = "its body is gone";
			}
			if (end) {
				deactivate(mon, *r);
				fmt::print("* EXPERIMENTS: {}'s {} {}\n", mon, recipeTitle(r->key, r->options), why);
				// its time up, while it lives (player-visible: British)
				if (alive)
					chronicle(mon, "The Cryolab's " + recipeTitle(r->key, r->options) + " wore off");
				r = list.erase(r);
			} else
				++r;
		}
		it = list.empty() ? s_recipes.erase(it) : std::next(it);
	}
}

// the Healer recipe's cost (owner, 2026-12-13): tending the ill, a healer
// now and then catches what they tend (one chance in thirty, each five
// seconds near one who is ill)
void healerCatches() {
	if (s_recipes.empty() || !world.history)
		return;
	for (auto& [mon, list] : s_recipes) {
		if (std::none_of(list.begin(), list.end(), [](const RecipeOn& r) { return r.key == "healer" && r.on; }))
			continue;
		std::shared_ptr<Agent> a = world.history->hasMoniker(mon) ? world.history->getMoniker(mon).owner.lock() : nullptr;
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		if (!c || !c->isAlive() || frozen(a.get()))
			continue;
		for (auto& b : world.agents) {
			oldCreature* o = b && b != a && !b->isDying() && b->family == 4 ? creatureOf(b.get()) : nullptr;
			if (!o || !o->isAlive())
				continue;
			if (std::fabs(b->x - a->x) > 80 || std::fabs(b->y - a->y) > 60)
				continue;
			auto ill = Disease::illnessesOf(monikerOf(b.get()));
			if (!ill.empty() && rand_float(0, 1) < 1.0f / 30.0f) {
				Disease::catchSome(a.get(), ill.front().strain);
				break;
			}
		}
	}
}

// developer aid: OPENC2E_WATCH_RECIPES=MON,MON,... (monikers or names):
// every 100 ticks, each one's place, feelings and those of the creatures
// near it, to compare a creature with a recipe against one without
void watchRecipes() {
	static const char* w = devenv("OPENC2E_WATCH_RECIPES");
	if (!w || world.tickcount % 100 != 0)
		return;
	std::vector<std::string> who;
	{
		std::stringstream ss(w);
		std::string t;
		while (std::getline(ss, t, ','))
			if (!t.empty())
				who.push_back(t);
	}
	for (auto& name : who) {
		std::shared_ptr<Agent> a;
		std::string mon = name;
		if (world.history->hasMoniker(name))
			a = world.history->getMoniker(name).owner.lock();
		else
			for (auto& [mm, md] : world.history->all())
				if (md.name == name)
					if (auto o = md.owner.lock()) {
						a = o;
						mon = mm;
					}
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		if (!c)
			continue;
		const float ax = a->x + a->getWidth() / 2.0f, ay = a->y + a->getHeight() / 2.0f;
		int near = 0;
		float sum[5] = {0, 0, 0, 0, 0}; // fear, pain, anger, stress, loneliness of those near
		float nearest[4] = {1e9f, 1e9f, 1e9f, 1e9f}; // by genus
		int within[4] = {0, 0, 0, 0};
		for (auto& b : world.agents) {
			oldCreature* bc = b && b.get() != a.get() && b->family == 4 && !b->isDying() ? creatureOf(b.get()) : nullptr;
			if (!bc || !bc->isAlive() || Experiments::frozen(b.get()))
				continue;
			float d = std::hypot(b->x + b->getWidth() / 2.0f - ax, b->y + b->getHeight() / 2.0f - ay);
			int g = std::clamp((int)b->genus, 0, 3);
			nearest[g] = std::min(nearest[g], d);
			if (d < 300) {
				within[g]++;
				near++;
				sum[0] += bc->getChemical(10);
				sum[1] += bc->getChemical(1);
				sum[2] += bc->getChemical(12);
				sum[3] += bc->getChemical(17);
				sum[4] += bc->getChemical(8);
			}
		}
		auto mean = [&](int i) { return near ? sum[i] / near : -1.0f; };
		std::string recipes;
		for (auto& r : recipesOf(mon))
			recipes += (recipes.empty() ? "" : "+") + r.key;
		fmt::print("* RECIPES WATCH t {} {} unid {} at {:.0f} {:.0f} genus {} fear {} pain {} anger {} stress {} lonely {} sleepy {} bored {} cold {} {} | near {} fear {:.1f} pain {:.1f} anger {:.1f} stress {:.1f} lonely {:.1f} | nearest norn {:.0f} grendel {:.0f} ettin {:.0f} | within300 norn {} grendel {} ettin {} | recipes {}\n",
			world.tickcount, mon, a->getUNID(), ax, ay, (int)a->genus, (int)c->getChemical(10), (int)c->getChemical(1), (int)c->getChemical(12), (int)c->getChemical(17), (int)c->getChemical(8),
			(int)c->getChemical(7), (int)c->getChemical(11), (int)c->getChemical(4), c->isAsleep() ? "asleep" : "awake", near, mean(0), mean(1), mean(2), mean(3), mean(4), nearest[1], nearest[2],
			nearest[3], within[1], within[2], within[3], recipes.empty() ? "-" : recipes);
	}
}

// its ageing goes on at the slow clock's pace (owner, 2026-12-11:
// c2Creature::tickSlowly): grown into its next life stage, it is stood again
// in the cabinet as it was (its feet where they were, the frozen pose); dead
// of old age, it is a body still frozen there, for the Cryolab to raise
void frozenLife(const std::shared_ptr<Agent>& who) {
	oldCreature* c = creatureOf(who.get());
	if (!c)
		return;
	const int stage = (int)c->getStage();
	if (s_seenStage >= 0 && stage != s_seenStage) {
		who->moveTo(s_seenMidX - who->getWidth() / 2.0f, s_seenBottom - who->getHeight());
		holdStill(who.get());
		setFrost(who.get(), 1);
		static const char* const stages[] = {"a baby", "a child", "an adolescent", "a youth", "an adult", "old", "senile"};
		say(fmt::format("{} grew older in the cryo cabinet, and is {} now.", nameOf(who.get(), s_mon), stages[std::clamp(stage, 0, 6)]));
		fmt::print("* EXPERIMENTS: {} grew in the cryo cabinet, life stage {} to {}, after {} ticks frozen\n", s_mon, s_seenStage, stage, s_frozenTicks);
	}
	if (!s_dead && !c->isAlive()) {
		s_dead = true;
		holdStill(who.get());
		const bool oldAge = c->diedOfOldAge();
		tellStory(s_mon, oldAge ? "Died of old age in the cryo cabinet" : "Died in the cryo cabinet");
		say(fmt::format("{} died{} in the cryo cabinet. The Cryolab can raise the body.", nameOf(who.get(), s_mon), oldAge ? " of old age" : ""));
		fmt::print("* EXPERIMENTS: {} died{} in the cryo cabinet after {} ticks frozen (life stage {}); a body, still frozen\n", s_mon, oldAge ? " of old age" : "",
			s_frozenTicks, stage);
	}
	s_seenStage = stage;
	s_seenMidX = who->x + who->getWidth() / 2.0f;
	s_seenBottom = who->y + who->getHeight();
}

void podTick() {
	auto cab = cabinet();
	auto who = s_who.lock();
	if (s_pod != Pod::EMPTY && (!who || who->isDying() || !cab)) {
		if (watching() || s_pod != Pod::LOADED)
			fmt::print("* EXPERIMENTS: the cryo cabinet's creature is gone ({})\n", s_mon);
		Lightning::setTimeScale(s_mon, 1.0f);
		clearPod();
		return;
	}
	s_stateTicks++;
	const int state = ov(cab, 0);
	switch (s_pod) {
		case Pod::EMPTY: break;
		case Pod::LOADED:
			// (the hand took it out again)
			if (!who->invehicle || who->invehicle.get() != cab.get())
				clearPod();
			break;
		case Pod::CLOSING:
			setFrost(who.get(), s_stateTicks / 22.0f);
			if (state == 4 || s_stateTicks > 200) {
				s_pod = Pod::FROZEN;
				s_stateTicks = 0;
				setFrost(who.get(), 1);
				chronicle(s_mon, "Was frozen in the cryo cabinet");
				fmt::print("* EXPERIMENTS: {} frozen (the cabinet {})\n", s_mon, state == 4 ? "frozen" : "late: taken as frozen");
			}
			break;
		case Pod::FROZEN:
			s_frozenTicks++;
			frozenLife(who);
			setFrost(who.get(), 1);
			break;
		case Pod::THAWING_SLOWLY:
			setFrost(who.get(), 1.0f - 0.4f * s_stateTicks / SLOW_THAW_TICKS);
			if (s_stateTicks >= SLOW_THAW_TICKS)
				startCabinetThaw();
			break;
		case Pod::THAWING:
			if (s_quick)
				setFrost(who.get(), 1.0f - 0.4f * std::min(1.0f, s_stateTicks / 20.0f));
			// (the frost gone and the door shut: it opens)
			if (state == 0 || s_stateTicks > 200) {
				execCabinet("mesg writ targ 0");
				s_pod = Pod::OPENING;
				s_stateTicks = 0;
			}
			break;
		case Pod::OPENING:
			if (state == 2 || s_stateTicks > 200)
				release();
			break;
	}
	if (s_pod != Pod::EMPTY && frozen(who.get())) {
		if (who->invehicle.get() != cab.get())
			putBack(who, cab);
		centreInCabinet(who.get(), cab);
	}
	noteCabined();
}

// the cyan fading, the shiver, the ache and the knock-out, after it is out
void afterTick() {
	for (auto it = s_after.begin(); it != s_after.end();) {
		After& af = it->second;
		Agent* a = world.history->hasMoniker(it->first) ? world.history->getMoniker(it->first).owner.get() : nullptr;
		if (!a || a->isDying() || !af.active()) {
			if (a)
				setFrost(a, 0);
			it = s_after.erase(it);
			continue;
		}
		oldCreature* c = creatureOf(a);
		const bool alive = c && c->isAlive();
		if (af.fadeLeft) {
			af.fadeLeft--;
			setFrost(a, 0.6f * af.fadeLeft / std::max(1u, af.fadeTotal));
		}
		if (af.shiverLeft) {
			af.shiverLeft--;
			auto* sc = dynamic_cast<SkeletalCreature*>(a);
			// (a shiver: a pixel to and fro while it stands, and cold)
			if (alive && sc && !sc->isWalking() && !sc->isApproaching() && !a->carriedby && !a->invehicle && world.tickcount % 2 == 0)
				a->moveTo(a->x + ((world.tickcount / 2) % 2 ? 1.0f : -1.0f), a->y);
			if (alive && world.tickcount % 50 == 0)
				c->addChemical(4, 6); // (coldness)
		}
		if (af.koLeft) {
			af.koLeft--;
			if (auto* c2 = dynamic_cast<c2Creature*>(c); c2 && alive && af.koLeft)
				c2->keepOut();
		}
		if (af.shockLeft) {
			af.shockLeft--;
			// the sauna's warmth eases a quick thaw's ache (owner, 2026-12-11)
			if (!af.eased && alive && a->invehicle && is(a->invehicle.get(), SAUNA_SEAT)) {
				af.eased = true;
				af.shockLeft /= 3;
				c->subChemical(1, 80);
				tellStory(it->first, "The sauna eased the ache of a quick thaw");
				fmt::print("* EXPERIMENTS: {}: the sauna eased its thaw shock ({} ticks left)\n", it->first, af.shockLeft);
			}
			if (alive && af.shockLeft % 100 == 0 && !af.eased) {
				c->addChemical(1, 12); // (an ache)
				c->addChemical(6, 6); // (tiredness)
			} else if (alive && af.shockLeft % 200 == 0) {
				c->addChemical(1, 4); // (eased: a little)
			}
		}
		++it;
	}
	// (pictures for creatures no longer with us)
	for (auto it = s_drawn.begin(); it != s_drawn.end();)
		it = !it->second.first || it->second.first->isDying() ? s_drawn.erase(it) : std::next(it);
}

} // namespace

bool cabinetMiddle(float& x, float& y) {
	return cabMiddleNow(x, y);
}

void reset() {
	s_splices = 0;
	s_haveRecord = false;
	s_everEarned = s_everywhere = -1;
	s_unlocked = false;
	s_reason.clear();
	s_unlockedAt = 0;
	s_pending.clear();
	s_counterDirty = false;
	s_highlight = false;
	s_checkAt = 0;
	g_still = nullptr;
	s_cabined = nullptr;
	s_pod = Pod::EMPTY;
	s_who = AgentRef();
	s_mon.clear();
	s_dead = false;
	s_frozenTicks = s_stateTicks = 0;
	s_stay++;
	s_quick = false;
	s_changes.clear();
	s_cab = s_reader = AgentRef();
	s_status.clear();
	s_loaded = Loaded();
	s_after.clear();
	s_drawn.clear();
	s_recipes.clear();
	s_imprints.clear();
	Assimilation::reset();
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
	if (!earned()) {
		if (riseEvidence())
			s_pending = "frankenstein";
		else if (s_splices >= SPLICES_TO_UNLOCK)
			s_pending = "splices";
	}
	// a creature in the cabinet when the world was saved: back in it (the
	// cabinet is made anew at each load, and its riders let go)
	bool frozenAgain = false;
	if (!s_loaded.mon.empty()) {
		Loaded l = s_loaded;
		s_loaded = Loaded();
		auto cab = cabinet();
		std::shared_ptr<Agent> who;
		if (world.history->hasMoniker(l.mon))
			who = world.history->getMoniker(l.mon).owner.lock();
		if (!cab || !who || who->isDying() || !s_unlocked) {
			if (who)
				who->paused = false;
			Lightning::setTimeScale(l.mon, 1.0f);
			s_changes.clear();
			fmt::print("* EXPERIMENTS: {} was in the cryo cabinet; {}: let out\n", l.mon, !cab ? "no cabinet in this world" : !who ? "not found" : "the Cryolab is locked");
		} else {
			if (who->carriedby)
				who->carriedby->dropCarried(AgentRef(who.get()));
			if (who->invehicle && who->invehicle.get() != cab.get())
				who->invehicle->dropCarried(AgentRef(who.get()));
			if (!who->invehicle)
				cab->addCarried(AgentRef(who.get()));
			s_who = AgentRef(who.get());
			s_mon = l.mon;
			s_dead = l.dead;
			s_frozenTicks = l.ticks;
			s_stateTicks = 0;
			if (l.state == "loaded") {
				who->paused = false;
				s_pod = Pod::LOADED;
				s_changes.clear();
			} else {
				holdStill(who.get());
				showFrozen(who.get());
				s_pod = Pod::FROZEN;
				Lightning::setTimeScale(l.mon, 0.1f);
				setFrost(who.get(), 1);
				frozenAgain = true;
			}
			if (frozen(who.get()))
				centreInCabinet(who.get(), cab);
			noteCabined();
			fmt::print("* EXPERIMENTS: {} back in the cryo cabinet, {} ({} ticks frozen, {} changes waiting)\n", l.mon, l.state, l.ticks, s_changes.size());
		}
	}
	if (s_unlocked && !frozenAgain)
		wakeCabinet(); // (made anew, dormant, at each load)
	// still fading after a thaw: cyan again at once
	for (auto& [mon, af] : s_after)
		if (world.history->hasMoniker(mon))
			if (Agent* a = world.history->getMoniker(mon).owner.get(); a && af.fadeLeft)
				setFrost(a, 0.6f * af.fadeLeft / std::max(1u, af.fadeTotal));
	// recipes in force: their rules run again (Pheromones' were cleared at
	// this load, before the additions)
	int running = 0;
	for (auto& [mon, list] : s_recipes) {
		std::shared_ptr<Agent> a = world.history->hasMoniker(mon) ? world.history->getMoniker(mon).owner.lock() : nullptr;
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		for (auto& r : list) {
			r.on = false;
			if (c && c->isAlive()) {
				activate(mon, r);
				running++;
			}
		}
	}
	if (!s_recipes.empty())
		fmt::print("* EXPERIMENTS: {} recipes running for {} creatures\n", running, s_recipes.size());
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
	if (world.tickcount % 10 == 0)
		followPreference();
	podTick();
	afterTick();
	if (world.tickcount % RECIPE_STEP == 0) {
		recipeTick();
		healerCatches();
	}
	Assimilation::tick(); // (after the recipes: a germ is carried by one)
	watchRecipes();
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
	if (!earned() && s_splices >= SPLICES_TO_UNLOCK && (s_pending.empty() || s_pending == PREFERENCE))
		s_pending = "splices";
}

void risen(const std::string& moniker, const std::string& was) {
	if (engine.version != 2)
		return;
	Heredity::risen(moniker, was);
	Inbreeding::risen(moniker, was);
	Nature::risen(moniker, was);
	Quirks::risen(moniker, was);
	Collective::risen(moniker, was);
	Flight::risen(moniker, was);
	Hopping::risen(moniker, was);
	// its recipes kept forever rise with it (owner, 2026-12-11); a
	// lifetime's ended with that life
	if (auto it = s_recipes.find(was); it != s_recipes.end() && !was.empty() && was != moniker) {
		std::vector<RecipeOn> kept;
		for (auto& r : it->second) {
			deactivate(was, r);
			if (r.span == Lightning::FOREVER)
				kept.push_back(r);
		}
		s_recipes.erase(it);
		for (auto& r : kept) {
			auto& list = s_recipes[moniker];
			list.push_back(r);
			activate(moniker, list.back());
			fmt::print("* EXPERIMENTS: {}'s {} rose with it as {}\n", was, r.key, moniker);
		}
	}
	Assimilation::risen(moniker, was); // (its turning, or those it turned)
	if (earned() || TestCreatures::is(moniker)) // (a test creature unlocks nothing)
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
	if (!earned() && s_splices >= SPLICES_TO_UNLOCK && (s_pending.empty() || s_pending == PREFERENCE))
		s_pending = "splices";
}

void unlock(const std::string& reason) {
	if (!earned())
		s_pending = reason;
}

bool earned() {
	return s_unlocked && s_reason != PREFERENCE;
}

bool everEarned() {
	if (s_everEarned < 0)
		s_everEarned = readPlayerSetting("cryolab-earned") == "1";
	return s_everEarned == 1;
}

bool activeEverywhere() {
	if (s_everywhere < 0)
		s_everywhere = readPlayerSetting("cryolab-everywhere") != "0"; // (on unless unticked)
	return s_everywhere == 1;
}

void setActiveEverywhere(bool on) {
	s_everywhere = on ? 1 : 0;
	writePlayerSetting("cryolab-everywhere", on ? "1" : "0");
}

bool takeHighlightRequest() {
	bool h = s_highlight;
	s_highlight = false;
	return h;
}

// ---- the cryo cabinet -----------------------------------------------------------

Pod pod() {
	return s_pod;
}

const char* podWords() {
	switch (s_pod) {
		case Pod::EMPTY: return "empty";
		case Pod::LOADED: return "loaded, its door open";
		case Pod::CLOSING: return "shutting and freezing";
		case Pod::FROZEN: return "frozen";
		case Pod::THAWING_SLOWLY: return "thawing slowly";
		case Pod::THAWING: return "thawing";
		case Pod::OPENING: return "opening";
	}
	return "";
}

std::shared_ptr<Agent> podCreature() {
	return s_pod == Pod::EMPTY ? nullptr : s_who.lock();
}

unsigned int frozenFor() {
	return s_frozenTicks;
}

unsigned int stayNumber() {
	return s_stay;
}

float frost(Agent* creature) {
	if (s_drawn.empty() || !creature)
		return 0;
	auto it = s_drawn.find(creature);
	return it == s_drawn.end() ? 0.0f : it->second.second;
}

bool isCabinet(const Agent* a) {
	return is(a, CABINET);
}

bool cabinetClip(const Agent* a, float& x0, float& y0, float& x1, float& y1) {
	if (!a || a != s_cabined)
		return false;
	x0 = s_door[0];
	y0 = s_door[1];
	x1 = s_door[2];
	y1 = s_door[3];
	return true;
}

void setKitOpener(void (*open)()) {
	s_kitOpener = open;
}

bool handDropped(Agent* a, Agent* by) {
	if (engine.version != 2 || !s_unlocked || !a || !by || by != (Agent*)world.hand() || a->isDying() || frozen(a))
		return false;
	auto* sc = dynamic_cast<SkeletalCreature*>(a);
	oldCreature* c = creatureOf(a);
	auto cab = cabinet();
	if (!sc || !c || !cab || !overCabinet(cab, a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f))
		return false;
	std::string mon = monikerOf(a);
	std::string name = nameOf(a, mon);
	// (from here the cabinet answers: taken in, or set down beside it)
	if (TestCreatures::is(mon)) {
		say(fmt::format("{} is a test creature from the Breed Builder: the cryo cabinet does not take them.", name));
		setDownOutside(a, cab);
		return true;
	}
	if (powerOff()) {
		say("The cryo cabinet has no power. Turn on the domed lab's power first.");
		setDownOutside(a, cab);
		return true;
	}
	if (s_pod != Pod::EMPTY || ov(cab, 0) != 2) {
		say(s_pod != Pod::EMPTY ? "The cryo cabinet already holds a creature." : "The cryo cabinet's door is not open yet.");
		setDownOutside(a, cab);
		return true;
	}
	// only the grown alive (owner, 2026-12-11: adults, the old and the
	// senile); a body of any age (owner, later 2026-12-11), to be raised
	if ((int)c->getStage() < 4 && c->isAlive()) {
		static const char* const stages[] = {"a baby", "a child", "an adolescent", "a youth"};
		say(fmt::format("{} is {}: the cryo cabinet takes only grown creatures.", name, stages[std::clamp((int)c->getStage(), 0, 3)]));
		setDownOutside(a, cab);
		fmt::print("* EXPERIMENTS: {} refused by the cryo cabinet (life stage {})\n", mon, (int)c->getStage());
		return true;
	}
	cab->addCarried(AgentRef(a));
	if (!a->invehicle) {
		setDownOutside(a, cab);
		return true;
	}
	s_who = AgentRef(a);
	s_mon = mon;
	s_dead = !c->isAlive();
	// (a body's death script waits while it is in the cabinet: it would lift
	// it away, out of the room system, from inside; should the hand take it
	// out again, oldCreature::tickBody starts it again)
	if (s_dead)
		a->stopScript();
	s_pod = Pod::LOADED;
	s_stateTicks = 0;
	s_frozenTicks = 0;
	s_changes.clear();
	s_stay++;
	noteCabined();
	say(fmt::format("{} is in the cryo cabinet. Click the cabinet to shut its door and freeze {}.", name, s_dead ? "the body" : "them"));
	fmt::print("* EXPERIMENTS: {} put in the cryo cabinet{}\n", mon, s_dead ? " (a body)" : "");
	return true;
}

bool handClick(float x, float y) {
	if (engine.version != 2 || !s_unlocked)
		return false;
	auto cab = cabinet();
	if (!cab || !overCabinet(cab, x, y))
		return false;
	switch (s_pod) {
		case Pod::EMPTY:
			if (ov(cab, 0) != 2)
				return false;
			say(powerOff() ? "The cryo cabinet has no power. Turn on the domed lab's power first."
						   : "Put a grown creature into the cryo cabinet with the hand, then click the cabinet to freeze them.");
			return true;
		case Pod::LOADED:
			if (ov(cab, 0) == 2)
				closeAndFreeze();
			return true;
		case Pod::FROZEN:
			if (auto who = s_who.lock())
				world.selectCreature(who);
			if (s_kitOpener)
				s_kitOpener();
			else
				thaw(false);
			return true;
		default: return true; // (busy)
	}
}

bool refusesPickup(Agent* a) {
	if (!frozen(a) && !(a && s_pod != Pod::EMPTY && s_pod != Pod::LOADED && a == s_who.get()))
		return false;
	say("The hand cannot take a creature out of the cryo cabinet while they are frozen. Thaw them first.");
	return true;
}

bool keepsIn(const Agent* a, const Agent* taker) {
	if (!a || s_pod == Pod::EMPTY || a != s_who.get() || isCabinet(taker))
		return false;
	// (put in but not yet frozen: the hand may take it out again)
	if (s_pod == Pod::LOADED && taker == (const Agent*)world.hand())
		return false;
	if (watching())
		fmt::print("* EXPERIMENTS: {} {} {} tried to take {} out of the cryo cabinet: refused\n", taker ? (int)taker->family : 0, taker ? (int)taker->genus : 0,
			taker ? taker->species : 0, s_mon);
	return true;
}

bool scriptMayMove(const Agent* a) {
	if (!frozen(a))
		return true;
	if (watching())
		fmt::print("* EXPERIMENTS: a script tried to move {} in the cryo cabinet: refused\n", s_mon);
	return false;
}

void stillTick(Agent* creature) {
	if (!frozen(creature) || world.tickcount % 10 != 0)
		return;
	if (auto* c2 = dynamic_cast<c2Creature*>(creatureOf(creature)))
		c2->tickSlowly();
	if (auto* sc = dynamic_cast<SkeletalCreature*>(creature))
		sc->setEyesClosed(true);
}

std::string statusLine() {
	if (s_status.empty() || engine.get_ticks_msec() > s_statusUntil)
		return std::string();
	return s_status;
}

std::string changeName(const Change& c) {
	if (c.kind == ChangeKind::RECIPE)
		return recipeTitle(c.key, c.options);
	if (c.kind == ChangeKind::UNDO_RECIPE) {
		const Recipes::Recipe* r = Recipes::find(c.key);
		return "Undo: " + (r ? r->name : c.key);
	}
	if (c.kind == ChangeKind::QUIRK || c.kind == ChangeKind::UNDO_QUIRK)
		return (c.kind == ChangeKind::QUIRK ? "Quirk: " : "Remove the quirk: ") + std::string(Quirks::name(Quirks::fromKey(c.key)));
	const Lightning::EffectInfo* e = c.key.empty() ? nullptr : Lightning::findEffect(c.key);
	std::string name = e ? e->name : c.key;
	switch (c.kind) {
		case ChangeKind::ZAP: return c.key.empty() ? "Random zap: only the jolt" : "Random zap: " + name;
		case ChangeKind::RAISE: return "Raised from the dead";
		case ChangeKind::REPAIR: return "Organs mended";
		case ChangeKind::UNDO: return "Undo: " + name;
		case ChangeKind::CURE: return "Cure their assimilation";
		default: return name;
	}
}

int changeStrain(const Change& c) {
	switch (c.kind) {
		case ChangeKind::RAISE: return 35;
		case ChangeKind::REPAIR: return 25;
		case ChangeKind::UNDO: return 5;
		case ChangeKind::UNDO_RECIPE: return 5;
		case ChangeKind::QUIRK: return 10;
		case ChangeKind::UNDO_QUIRK: return 5;
		case ChangeKind::CURE: return 15;
		case ChangeKind::ZAP: return 15;
		case ChangeKind::RECIPE: {
			const Recipes::Recipe* r = Recipes::find(c.key);
			return r ? r->strain : 15;
		}
		default: {
			const Lightning::EffectInfo* e = Lightning::findEffect(c.key);
			return e && e->kind == Lightning::Kind::POWER ? 20 : 15;
		}
	}
}

const std::vector<Change>& changes() {
	return s_changes;
}

bool addChange(const Change& c, std::string* why) {
	auto fail = [&](const char* w) {
		if (why)
			*why = w;
		return false;
	};
	auto who = s_who.lock();
	if (s_pod != Pod::FROZEN || !who)
		return fail("nothing is frozen in the cryo cabinet");
	oldCreature* oc = creatureOf(who.get());
	const bool dead = !oc || !oc->isAlive();
	bool raising = false;
	for (auto& ch : s_changes)
		raising |= ch.kind == ChangeKind::RAISE;
	if (c.kind == ChangeKind::RAISE) {
		if (!dead)
			return fail("they are alive");
		if (raising)
			return fail("already waiting");
	} else if (dead && !raising)
		return fail("a body can only be raised first");
	if (c.kind == ChangeKind::LIGHTNING || c.kind == ChangeKind::UNDO) {
		const Lightning::EffectInfo* e = Lightning::findEffect(c.key);
		if (!e || e->kind == Lightning::Kind::RAISE)
			return fail("no such change");
	}
	if (c.kind == ChangeKind::RECIPE || c.kind == ChangeKind::UNDO_RECIPE) {
		const Recipes::Recipe* r = Recipes::find(c.key);
		if (!r)
			return fail("no such recipe");
		if (r->later)
			return fail("not ready yet");
		if (c.kind == ChangeKind::UNDO_RECIPE) {
			auto in = recipesOf(s_mon);
			if (std::none_of(in.begin(), in.end(), [&](const RecipeInForce& f) { return f.key == c.key; }))
				return fail("they do not have it");
		}
	}
	if (c.kind == ChangeKind::QUIRK || c.kind == ChangeKind::UNDO_QUIRK) {
		const int q = Quirks::fromKey(c.key);
		if (q < 0)
			return fail("no such quirk");
		if (c.kind == ChangeKind::QUIRK && !Quirks::fits(q, who->genus))
			return fail("their kind never shows it");
		if (c.kind == ChangeKind::UNDO_QUIRK && !Quirks::written(s_mon, q))
			return fail("they do not have it");
	}
	if (c.kind == ChangeKind::CURE && !Assimilation::infoOf(s_mon))
		return fail("they are not being turned");
	for (auto& ch : s_changes)
		if (ch.kind == c.kind && ch.key == c.key && c.kind != ChangeKind::ZAP)
			return fail("already waiting");
	Change n = c;
	if (n.kind == ChangeKind::LIGHTNING) {
		const Lightning::EffectInfo* e = Lightning::findEffect(n.key);
		if (e->kind == Lightning::Kind::INSTANT)
			n.ticks = 0, n.inherit = false; // (once: no time, not passed down)
	} else if (n.kind == ChangeKind::RECIPE) {
		const Recipes::Recipe* r = Recipes::find(n.key);
		n.options = Recipes::writeChosen(Recipes::complete(*r, Recipes::readChosen(n.options)));
		if (n.ticks == 0)
			n.ticks = Lightning::AN_HOUR; // (recipes have no nature's time)
	} else if (n.kind == ChangeKind::QUIRK)
		n.ticks = 0; // (a gene: for good)
	else
		n.inherit = false;
	// (a raising comes first)
	if (n.kind == ChangeKind::RAISE)
		s_changes.insert(s_changes.begin(), n);
	else
		s_changes.push_back(n);
	raceReader(40); // (its heart races while the change is written in)
	fmt::print("* EXPERIMENTS: {} waiting for {} (strain now {}){}\n", changeName(n), s_mon, strain(), n.inherit ? ", passed down" : "");
	return true;
}

void removeChange(size_t i) {
	if (i < s_changes.size())
		s_changes.erase(s_changes.begin() + (long)i);
}

void setChangeTicks(size_t i, long ticks) {
	if (i < s_changes.size())
		s_changes[i].ticks = ticks;
}

void setChangeInherit(size_t i, bool inherit, bool recessive) {
	if (i < s_changes.size() && (s_changes[i].kind == ChangeKind::LIGHTNING || s_changes[i].kind == ChangeKind::RECIPE || s_changes[i].kind == ChangeKind::QUIRK))
		s_changes[i].inherit = inherit, s_changes[i].recessive = inherit && recessive;
}

int strain() {
	int n = 0;
	for (auto& c : s_changes)
		n += changeStrain(c);
	return n;
}

bool thaw(bool quick) {
	if (s_pod != Pod::FROZEN)
		return false;
	s_quick = quick;
	s_stateTicks = 0;
	if (quick)
		startCabinetThaw();
	else
		s_pod = Pod::THAWING_SLOWLY;
	fmt::print("* EXPERIMENTS: {} thawing {} ({} changes waiting, strain {})\n", s_mon, quick ? "quickly" : "slowly", s_changes.size(), strain() + (quick ? QUICK_THAW_STRAIN : 0));
	return true;
}

int damagedOrgans(Agent* creature) {
	int n = 0;
	if (auto* c2 = dynamic_cast<c2Creature*>(creatureOf(creature)))
		for (auto& o : c2->getOrgans())
			if (o->getInitialLifeforce() > 0 && o->getLongTermLifeforce() < o->getInitialLifeforce() * 0.9f)
				n++;
	return n;
}

// ---- inheritance -----------------------------------------------------------------

void conceived(const std::string& child, const std::string& mum, const std::string& dad, const genomeFile* donor) {
	if (engine.version != 2 || child.empty())
		return;
	// one remade by the Metamorph Device is the same creature: it keeps what
	// it shows and what it carries, with no roll
	const bool remade = !mum.empty() && mum == dad && world.history && world.history->metamorphGenomes.count(child);
	// what passes down is in their genes now (Heredity.h: the colour
	// morphs, and the Cryolab's changes; owner, 2026-12-17)
	Heredity::conceived(child, mum, dad, remade);
	Inbreeding::conceived(child, mum, dad, remade);
	Nature::conceived(child, mum, dad, remade, donor);
	Quirks::inherit(child, mum, dad, remade);
}

void hatched(std::shared_ptr<Agent> baby, const std::string& genome) {
	// (its own name in the world, not its genome's: Heredity.h)
	std::string mon = baby ? monikerOf(baby.get()) : std::string(), names, unseen;
	Nature::hatched(genome, mon.empty() ? genome : mon);
	Quirks::hatched(genome, mon.empty() ? genome : mon);
	Heredity::hatched(baby, genome, mon);
	Inbreeding::hatched(genome, mon.empty() ? genome : mon);
	Flight::hatched(genome, mon.empty() ? genome : mon);
	Hopping::hatched(genome, mon.empty() ? genome : mon);
	if (!baby)
		return;
	std::vector<std::string> shownKeys;
	for (auto& t : Heredity::traitsOf(mon)) {
		std::string what;
		if (!t.shows()) {
			// carried unseen: nothing done to them, kept to pass on
			unseen += (unseen.empty() ? "" : ", ") + carriedName(t.key, t.options);
			fmt::print("* EXPERIMENTS: {} hatched carrying {} unseen (recessive, one copy)\n", mon, t.key);
			continue;
		}
		bool ok;
		if (t.key.rfind("recipe:", 0) == 0) {
			std::string key = t.key.substr(7);
			ok = giveRecipe(mon, key, t.options, t.ticks, false, &what);
			if (ok)
				names += (names.empty() ? "" : ", ") + recipeTitle(key, t.options);
		} else {
			ok = Lightning::apply(baby, t.key, t.ticks, false, &what);
			if (ok) {
				const Lightning::EffectInfo* e = Lightning::findEffect(t.key);
				names += (names.empty() ? "" : ", ") + std::string(e ? e->name : t.key.c_str());
			}
		}
		if (ok)
			shownKeys.push_back(t.key);
		fmt::print("* EXPERIMENTS: {} hatched showing {} ({}, {} cop{}; {}): {}\n", mon, t.key, t.dominance == Heredity::RECESSIVE ? "recessive" : "dominant", t.copies, t.copies == 1 ? "y" : "ies",
			Lightning::durationName(t.ticks), ok ? "given" : "refused, " + what);
	}
	// shown by the baby but by neither parent: it came from a parent's
	// recessive trait (owner, 2026-12-17: the Skipped a Generation
	// achievement)
	if (!shownKeys.empty() && world.history && world.history->hasMoniker(mon)) {
		const monikerData& m = world.history->getMoniker(mon);
		auto parentShows = [&](const std::string& key) {
			for (const std::string& p : {m.mother, m.father}) {
				if (p.empty())
					continue;
				if (const Heredity::Trait* t = Heredity::traitOf(p, key); t && t->shows())
					return true;
				if (key.rfind("recipe:", 0) == 0) {
					for (auto& r : recipesOf(p))
						if (r.key == key.substr(7))
							return true;
				} else
					for (auto& f : Lightning::inForceOf(p))
						if (f.key == key)
							return true;
			}
			return false;
		};
		for (auto& k : shownKeys)
			if (!parentShows(k)) {
				fmt::print("* EXPERIMENTS: {} shows {}, which neither parent shows (from a recessive trait)\n", mon, k);
				Achievements::note("skipped_generation", mon);
				break;
			}
	}
	if (!names.empty())
		chronicle(mon, "Hatched with what their line passes down: " + names);
	if (!unseen.empty())
		chronicle(mon, "Hatched carrying recessive traits from their line: " + unseen + ". They do nothing to them, but their young may have them");
}

std::string carriedName(const std::string& key, const std::string& options) {
	if (key.rfind("recipe:", 0) == 0)
		return recipeTitle(key.substr(7), options);
	const Lightning::EffectInfo* e = Lightning::findEffect(key);
	return e ? e->name : key;
}

std::vector<CarriedInfo> carriedBy(const std::string& moniker) {
	std::vector<CarriedInfo> out;
	for (auto& t : Heredity::traitsOf(moniker))
		if (!t.shows())
			out.push_back({t.key, carriedName(t.key, t.options), t.ticks});
	return out;
}

std::vector<CarriedInfo> carriedBy(Agent* creature) {
	return carriedBy(monikerOf(creature));
}

bool giveCarried(const std::string& moniker, const std::string& key, long ticks) {
	if (moniker.empty() || (key.rfind("recipe:", 0) == 0 ? !Recipes::find(key.substr(7)) : !Lightning::findEffect(key)))
		return false;
	Heredity::giveTrait(moniker, key, Heredity::RECESSIVE, ticks, "", 1);
	return true;
}

// a parent's odds tried N times (the director's "experiment odds"):
// shown / carried / free for each change, the unborn left as they were
std::string tryOdds(const std::string& mum, const std::string& dad, int n) {
	std::map<std::string, std::array<int, 3>> tally;
	for (int i = 0; i < n; i++) {
		const std::string child = fmt::format("odds-trial-{}", i);
		Heredity::conceivedTraits(child, mum, dad);
		for (auto& t : Heredity::unbornTraitsOf(child))
			tally[t.key][t.shows() ? 0 : 1]++;
		Heredity::forgetUnborn(child);
	}
	std::string out;
	for (auto& [k, t] : tally)
		out += fmt::format("{}{}: shown {}, carried {}, free {}", out.empty() ? "" : "; ", k, t[0], t[1], n - t[0] - t[1]);
	return out.empty() ? "nothing passed down" : out;
}

// ---- recipes -------------------------------------------------------------------

std::vector<RecipeInForce> recipesOf(const std::string& moniker) {
	std::vector<RecipeInForce> out;
	auto it = s_recipes.find(moniker);
	if (it == s_recipes.end())
		return out;
	for (auto& r : it->second) {
		const Recipes::Recipe* rec = Recipes::find(r.key);
		out.push_back({r.key, rec ? rec->name : r.key, r.options, r.ticksLeft(), Heredity::traitOf(moniker, "recipe:" + r.key) != nullptr}); // (passed down: its gene)
	}
	return out;
}

std::vector<RecipeInForce> recipesOf(Agent* creature) {
	return creature ? recipesOf(monikerOf(creature)) : std::vector<RecipeInForce>();
}

bool giveRecipe(const std::string& mon, const std::string& key, const std::string& options, long ticks, bool inherit, std::string* why) {
	auto fail = [&](const char* w) {
		if (why)
			*why = w;
		return false;
	};
	const Recipes::Recipe* rec = Recipes::find(key);
	if (!rec)
		return fail("no such recipe");
	if (rec->later)
		return fail("not ready yet");
	if (mon.empty() || !world.history->hasMoniker(mon))
		return fail("no such creature");
	std::shared_ptr<Agent> a = world.history->getMoniker(mon).owner.lock();
	oldCreature* c = a ? creatureOf(a.get()) : nullptr;
	if (!c || !c->isAlive())
		return fail("not alive");
	if (ticks == 0)
		ticks = Lightning::AN_HOUR;
	// its hive (the Hive mind): the one named (a kiss, its parent's), else
	// the one it is in already, else a new one of its own
	std::string hive;
	if (namesHive(*rec)) {
		hive = hiveIn(options);
		if (hive.empty())
			hive = hiveOf(mon);
		if (hive.empty())
			hive = "hive-" + mon;
	}
	takeRecipe(mon, key); // (given again: the new options and time)
	RecipeOn r;
	r.key = key;
	Recipes::Chosen chosen = Recipes::complete(*rec, Recipes::readChosen(options));
	if (!hive.empty())
		chosen["hive"] = hive;
	r.options = Recipes::writeChosen(chosen);
	if (r.options == "-")
		r.options.clear();
	r.span = ticks < 0 ? ticks : 0;
	r.left = ticks > 0 ? (float)ticks : 0;
	if (inherit) // (passed down: a dominant gene, Heredity.h)
		Heredity::giveTrait(mon, "recipe:" + key, Heredity::DOMINANT, ticks, r.options, 1);
	auto& list = s_recipes[mon];
	list.push_back(r);
	activate(mon, list.back());
	if (why)
		*why = recipeTitle(key, r.options);
	fmt::print("* EXPERIMENTS: {} given {} ({}){}\n", mon, recipeTitle(key, r.options), Lightning::durationName(ticks), inherit ? ", passed down" : "");
	return true;
}

bool takeRecipe(const std::string& mon, const std::string& key) {
	auto it = s_recipes.find(mon);
	if (it == s_recipes.end())
		return false;
	bool took = false;
	for (auto r = it->second.begin(); r != it->second.end();)
		if (r->key == key) {
			deactivate(mon, *r);
			r = it->second.erase(r);
			took = true;
		} else
			++r;
	if (it->second.empty())
		s_recipes.erase(it);
	if (took)
		fmt::print("* EXPERIMENTS: {}'s {} taken away\n", mon, key);
	return took;
}

namespace {

// "Pip's hive", named for the creature that began it (mid-sentence)
std::string hiveWords(const std::string& hive) {
	if (hive.rfind("hive-", 0) != 0)
		return "a hive";
	std::string founder = hive.substr(5);
	std::shared_ptr<Agent> a = world.history && world.history->hasMoniker(founder) ? world.history->getMoniker(founder).owner.lock() : nullptr;
	std::string name = world.history && world.history->hasMoniker(founder) ? nameOf(a.get(), founder) : founder;
	if (name.rfind("The ", 0) == 0)
		name[0] = 't';
	return name + "'s hive";
}

} // namespace

std::string recipeTitle(const std::string& key, const std::string& options) {
	const Recipes::Recipe* r = Recipes::find(key);
	if (!r)
		return key;
	std::string o = Recipes::describe(*r, Recipes::readChosen(options));
	// whose hive
	if (std::string hive = hiveIn(options); namesHive(*r) && hive.rfind("hive-", 0) == 0)
		o = hiveWords(hive) + (o.empty() ? "" : ", " + o);
	return o.empty() ? r->name : r->name + " (" + o + ")";
}

std::string recipeRules(const std::string& key, const std::string& options, const std::string& moniker) {
	const Recipes::Recipe* rec = Recipes::find(key);
	if (!rec)
		return "";
	if (!namesHive(*rec) || !hiveIn(options).empty())
		return rulesOf(*rec, options, moniker);
	Recipes::Chosen chosen = Recipes::readChosen(options);
	chosen["hive"] = hiveOf(moniker).empty() ? "hive-" + moniker : hiveOf(moniker);
	return rulesOf(*rec, Recipes::writeChosen(chosen), moniker);
}

std::string hiveOf(const std::string& moniker) {
	auto it = s_recipes.find(moniker);
	if (it == s_recipes.end())
		return "";
	for (auto& r : it->second)
		if (const Recipes::Recipe* rec = Recipes::find(r.key); rec && namesHive(*rec))
			return hiveIn(r.options).empty() ? "hive-" + moniker : hiveIn(r.options);
	return "";
}

bool joinHive(const std::string& joiner, const std::string& member, const std::string& hive, std::string* why) {
	auto fail = [&](const char* w) {
		if (why)
			*why = w;
		return false;
	};
	auto it = s_recipes.find(member);
	if (joiner.empty() || joiner == member)
		return fail("no one to join");
	if (TestCreatures::is(joiner))
		return fail("a test creature from the Breed Builder");
	if (it == s_recipes.end())
		return fail("its hive is not a recipe");
	for (auto& r : it->second) {
		const Recipes::Recipe* rec = Recipes::find(r.key);
		if (!rec || !namesHive(*rec) || hiveOf(member) != hive)
			continue;
		// the recipe as the member has it: its options, its time left, and
		// whether it is passed down
		Recipes::Chosen chosen = Recipes::readChosen(r.options);
		chosen["hive"] = hive;
		const std::string key = r.key, options = Recipes::writeChosen(chosen);
		const long ticks = r.ticksLeft();
		std::string w;
		if (!giveRecipe(joiner, key, options, ticks, false, &w))
			return fail("refused");
		// (passed down in the member: the joiner has the gene too, as the member has it)
		if (const Heredity::Trait* t = Heredity::traitOf(member, "recipe:" + key))
			Heredity::giveTrait(joiner, t->key, t->dominance, t->ticks, options, t->copies);
		if (why)
			*why = w;
		std::shared_ptr<Agent> m = world.history->hasMoniker(member) ? world.history->getMoniker(member).owner.lock() : nullptr;
		std::string by = nameOf(m.get(), member);
		if (by.rfind("The ", 0) == 0)
			by[0] = 't';
		// (life story; player-visible: British)
		chronicle(joiner, "Joined " + hiveWords(hive) + " mind with a kiss from " + by);
		return true;
	}
	return fail("its hive is not a recipe");
}

// Saved always (a world with these lines has its own count, not one seeded
// from its records)
void save(std::ostream& out) {
	out << "experiment-splices " << s_splices << "\n";
	Assimilation::save(out); // (experiment-assim lines)
	if (s_unlocked)
		out << "experiment-unlocked " << s_reason << " " << s_unlockedAt << "\n";
	// the creature in the cabinet (frozen if the door had begun to shut),
	// and the changes waiting for it
	if (s_pod != Pod::EMPTY && !s_mon.empty()) {
		out << "experiment-pod " << (s_pod == Pod::LOADED ? "loaded" : "frozen") << " " << s_mon << " " << s_frozenTicks << " " << (s_dead ? 1 : 0) << "\n";
		for (auto& c : s_changes) {
			out << "experiment-change " << KIND_WORDS[(int)c.kind] << " " << (c.key.empty() ? "-" : c.key) << " " << c.ticks << " " << (c.inherit ? (c.recessive ? 2 : 1) : 0); // (2: passed down, recessive)
			if (!c.options.empty())
				out << " " << c.options;
			out << "\n";
		}
	}
	for (auto& [mon, af] : s_after)
		if (af.active())
			out << "experiment-after " << mon << " " << af.fadeLeft << " " << af.fadeTotal << " " << af.shiverLeft << " " << af.shockLeft << " " << af.koLeft << " " << (af.eased ? 1 : 0) << "\n";
	// recipes in force: MONIKER KEY TICKS_LEFT (-1 a lifetime, -2 forever) INHERIT OPTIONS
	for (auto& [mon, list] : s_recipes)
		for (auto& r : list)
			out << "experiment-recipe " << mon << " " << r.key << " " << r.ticksLeft() << " " << (r.inherit ? 1 : 0) << " " << (r.options.empty() ? "-" : r.options) << "\n";
	// imprints: MONIKER ON (a moniker, or "hand")
	for (auto& [mon, on] : s_imprints)
		out << "experiment-imprint " << mon << " " << on << "\n";
}

bool readLine(const std::string& key, std::istringstream& line) {
	if (key.rfind("experiment-assim", 0) == 0)
		return Assimilation::readLine(key, line);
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
	if (key == "experiment-pod") {
		Loaded l;
		int dead = 0;
		if (line >> l.state >> l.mon >> l.ticks >> dead) {
			l.dead = dead != 0;
			s_loaded = l;
		}
		return true;
	}
	if (key == "experiment-change") {
		std::string kind, k;
		Change c;
		int inherit = 0;
		if (line >> kind >> k >> c.ticks >> inherit) {
			for (int i = 0; i < NUM_KIND_WORDS; i++)
				if (kind == KIND_WORDS[i])
					c.kind = (ChangeKind)i;
			c.key = k == "-" ? "" : k;
			c.inherit = inherit != 0;
			c.recessive = inherit == 2;
			line >> c.options;
			s_changes.push_back(c);
		}
		return true;
	}
	if (key == "experiment-after") {
		std::string mon;
		After af;
		int eased = 0;
		if (line >> mon >> af.fadeLeft >> af.fadeTotal >> af.shiverLeft >> af.shockLeft >> af.koLeft >> eased) {
			af.eased = eased != 0;
			s_after[mon] = af;
		}
		return true;
	}
	// (saves from before genes, 2026-12-17: what an egg was owed, shown or
	// carried, becomes one copy, dominant or recessive; what a creature
	// carried unseen, one recessive copy. A save's heredity-trait lines,
	// read after these, come first.)
	if (key == "experiment-unborn" || key == "experiment-unborn-carried") {
		std::string genome, options;
		Heredity::Trait t;
		if (line >> genome >> t.key >> t.ticks) {
			line >> options;
			t.options = options == "-" ? "" : options;
			t.dominance = key == "experiment-unborn-carried" ? Heredity::RECESSIVE : Heredity::DOMINANT;
			t.copies = 1;
			Heredity::giveTraitUnborn(genome, t);
		}
		return true;
	}
	if (key == "experiment-carrier") {
		std::string mon, k, options;
		long ticks = 0;
		if (line >> mon >> k >> ticks) {
			line >> options;
			Heredity::giveTrait(mon, k, Heredity::RECESSIVE, ticks, options == "-" ? "" : options, 1);
		}
		return true;
	}
	if (key == "experiment-recipe") {
		std::string mon, options;
		RecipeOn r;
		long ticks = 0;
		int inherit = 0;
		if (line >> mon >> r.key >> ticks >> inherit) {
			line >> options;
			r.options = options == "-" ? "" : options;
			r.span = ticks < 0 ? ticks : 0;
			r.left = ticks > 0 ? (float)ticks : 0;
			if (inherit != 0) // (passed down, from before genes: a dominant gene)
				Heredity::giveTrait(mon, "recipe:" + r.key, Heredity::DOMINANT, ticks, r.options, 1);
			if (r.span || r.left > 0)
				s_recipes[mon].push_back(r);
		}
		return true;
	}
	if (key == "experiment-imprint") {
		std::string mon, on;
		if (line >> mon >> on)
			s_imprints[mon] = on;
		return true;
	}
	return false;
}

std::string imprintOf(const std::string& moniker) {
	auto it = s_imprints.find(moniker);
	return it == s_imprints.end() ? std::string() : it->second;
}

void setImprint(const std::string& moniker, const std::string& on) {
	if (moniker.empty() || on.empty())
		return;
	s_imprints[moniker] = on;
	if (!world.history)
		return;
	// (life story; player-visible: British)
	std::string whom = "the hand";
	if (on != "hand") {
		std::shared_ptr<Agent> b = world.history->hasMoniker(on) ? world.history->getMoniker(on).owner.lock() : nullptr;
		whom = nameOf(b.get(), on);
		if (whom.rfind("The ", 0) == 0)
			whom[0] = 't';
	}
	tellStory(moniker, "Imprinted on " + whom + ", the first they saw");
	fmt::print("* IMPRINTED t{} {} on {}\n", world.tickcount, moniker, on);
}

void clearImprint(const std::string& moniker) {
	s_imprints.erase(moniker);
}

} // namespace Experiments
