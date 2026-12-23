/*
 *  Pheromones.h
 *  openc2e
 *
 *  C2 under a mind: scents creatures and objects give off, carried by the
 *  room system (spreading through doorways, fading), smelled by creatures.
 *  What gives off which scent, and what smelling one does, is data: the user
 *  data folder's pheromones.txt (see the project's additions copy for
 *  the format and the rules for the game's breeds). Our own design.
 *
 *  A smelled scent can act on the body (primer: it adds a chemical, so it
 *  can feed the genome's own chemistry, such as the mating pheromones) or
 *  on behaviour (releaser: the mind is urged to follow the scent up its
 *  gradient, or to move away from it). A creature does not smell a scent it
 *  is giving off itself (adapted to its own odor), so a forager laying a
 *  trail is not drawn by it, while others are.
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

#pragma once

#include <array>
#include <string>
#include <vector>

class Agent;
class oldCreature;
class Room;

namespace Pheromones {

// One urge a scent gives a creature now (a releaser rule whose conditions
// hold): follow the scent up its gradient, or move away from it. drive >= 0:
// the urge is worth what relieving that drive (C2 drive number) by `weight`
// would be worth; -1: a fixed want of `weight` (the mind's units).
struct Urge {
	int channel = 0;
	bool avoid = false;
	int drive = -1;
	float weight = 1.0f;
	bool tend = false; // the source is tended (tickled, brought food or a toy)
	// "bring CATEGORY[,CATEGORY]": things of these kinds are picked up and
	// carried up the scent, and put down where it is at least dropAt
	std::vector<int> bring;
	float dropAt = 0.5f;
	// its own signature scent (where it has been lately: "own-trail"; channel -1)
	bool ownTrail = false;
	// "tend any-kind" (phase 5): the needy of every kind are tended, and the
	// hurt too ("heal": its touch soothes them; felt() does that)
	bool anyKind = false, heal = false;
	// "serve emitter" (phase 5): the creature giving the scent off is its
	// master, the nearest one that gave it off in the last step (null when
	// none did); kept near, brought food, and stood up for when hurt
	bool serve = false, serveFollow = false, serveBring = false, serveGuard = false;
	Agent* master = nullptr;
	// "defend" (phase 5): those marked with the scent now (mark rules)
	bool defend = false;
	std::vector<Agent*> marked;
};

// scent laid at a place each step (Kinds.h: an ettin's hoard spot)
struct PlaceEmission {
	std::string scent;
	float x = 0, y = 0, strength = 1;
};
void setPlaceEmissions(const std::vector<PlaceEmission>& e);
// scent laid by the weather (WeatherCreatures.cpp: the rain's, in rooms under
// the open sky), kept apart from the places' so neither replaces the other
void setWeatherEmissions(const std::vector<PlaceEmission>& e);
// the scent of the water (Drying.h: ponds, seas and standing floods), kept
// apart from the others' as well
void setWaterEmissions(const std::vector<PlaceEmission>& e);

// an agent gives off a named scent from now, fading over `ticks` (as a
// "mark" rule's mark does): the temple bell, rung, calls creatures to it
// (Weather.cpp). Nothing happens if pheromones.txt has no such scent.
void markFor(Agent* a, const std::string& scent, float strength, unsigned int ticks);

// a named scent where the creature or object is (0-1; 0 if no such scent)
float levelAt(const std::string& scent, Agent* a);

// Reads pheromones.txt (at each world load). Without the file there are no
// scents and nothing here does anything.
void load();
// the same from this text instead of the file (tests)
void loadText(const std::string& text);
int channelCount();
std::string channelName(int channel);

// A world tick (every few ticks it fades, spreads and lays scents, and the
// creatures in each room smell them: the chemical rules).
void tick();

// A creature felt a stimulus another agent sent (the chemicals its body
// received): its marking rules may mark that agent with a scent, which the
// agent then gives off wherever it goes for a while (harm: pain, injury or
// punishment; help: reward or a drive eased; or listed chemicals).
void felt(Agent* creature, oldCreature* c, Agent* source, const std::array<int, 4>& chems, const std::array<int, 4>& amounts);

// The behaviour rules that apply to this creature now, for the mind.
std::vector<Urge> urgesFor(Agent* creature, oldCreature* c);

// whoever last harmed this creature (pain, injury or punishment from
// another: a creature, or the hand) within `within` ticks, or null
Agent* hurtBy(Agent* creature, unsigned int within);

// Imprinting (phase 5, "WHO imprint ..."): the strength of the imprint rule
// that holds for this creature now (0: none) and what it may imprint on
// (RuleText::Rule::ImprintOn: 0 either, 1 a creature, 2 the hand). Whom it
// has imprinted on is kept by Experiments (imprintOf); CreatureAI.cpp picks
// the first seen; tick() keeps the bond up and makes it lonely apart.
float imprintFor(Agent* creature, oldCreature* c, int* on = nullptr);

// Hive mind (phase 6, "WHO hive NAME ..."; Hive.h): the hive rule that
// holds for this creature now, if any: its hive's name, whether it reaches
// the whole world, whom a kiss brings in (RuleText::Rule::HiveJoin: 0 its
// own kind, 1 any kind, 2 none) and the share its lessons are learned at.
struct HiveRule {
	std::string name;
	bool world = false;
	int join = 0;
	float weight = 1.0f;
};
bool hiveFor(Agent* creature, oldCreature* c, HiveRule* out = nullptr);
bool anyHive(); // (any hive rule at all: cheap to ask every tick)

// Assimilation (phase 7, "WHO carry-germ NAME ..."; Assimilation.h): the
// germ rule that holds for this creature now, if any (RuleText::Rule's
// germ fields: its name, world ticks a part, how it spreads, the parts in
// order, whether antibodies can stop it, whether the turned pass it on,
// whether their minds serve its carrier).
struct GermRule {
	std::string name;
	unsigned int pace = 18000;
	bool touch = true, sneeze = true, blow = false, antibodies = false, passesAll = true, mind = true;
	std::vector<int> parts;
};
bool germFor(Agent* creature, oldCreature* c, GermRule* out = nullptr);
bool anyGerm(); // (any germ rule at all)
// Shield ("WHO shield SHARE"): each blow from one attacker hurts this share
// of the one before (1: no shield; Collective.h keeps the count)
float shieldFor(Agent* creature, oldCreature* c);

// Rule sets that belong to one creature (the Cryolab's recipes, Recipes.h;
// plan, section 5): rules in the language of pheromones.txt (RuleText.h),
// run beside the file's, where self, others, kin and strangers are said of
// `owner` (a moniker) and {self} and {kin} in the text become its moniker and
// its kind, so each owner has scents of its own (dread-K3BX). Scents a set
// names are made as it is added, and freed when no rule uses them. The
// caller keeps what it gave (Experiments.h saves recipes, not rules) and
// adds them again after each world load (load() clears every set). With an
// empty owner the rules are for every creature they name (the Breed
// Builder's rules for a breed). Adding a set again replaces it. False, and
// the wrong lines in *errors, if any line is wrong (the others still run).
bool addRuleSet(const std::string& owner, const std::string& origin, const std::string& text, std::string* errors = nullptr);
bool removeRuleSet(const std::string& owner, const std::string& origin);
std::vector<std::string> ruleSetsOf(const std::string& owner); // their origins
// its seasonal rhythm (Temperament.h's z) as its rules have it now ("WHO
// seasonal Z"), or `own`
float seasonalZ(Agent* creature, float own);

// Signature scents (owner, 2026-11-14: "every creature needs to have its
// own scent", so one longing for a particular creature can follow it): every
// living creature lays its own scent, by moniker, which spreads and fades
// like the others. Its level in a room (0 where there is none).
float signatureIn(const ::Room& room, const std::string& moniker);

} // namespace Pheromones
