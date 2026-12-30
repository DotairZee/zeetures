/*
 *  AgentHelpers.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sun Jul 23 2006.
 *  Copyright (c) 2006 Alyssa Milburn. All rights reserved.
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

#ifndef AGENTHELPERS_H
#define AGENTHELPERS_H

#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

class Agent;
class AgentRef;
class MetaRoom;
class Room;

bool agentIsVisible(Agent* seeing, Agent* a, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom);
bool agentIsVisible(Agent* seeing, Agent* dest);
bool agentPartlyVisible(Agent* seeing, Agent* dest); // any part of it, not only its centre
// the same, seen from a given point (a creature's eyes)
bool agentPartlyVisible(Agent* seeing, Agent* dest, float ownerx, float ownery);
// (the same, with the seer's metaroom and room already looked up, for one
// looking at many objects: Creature::chooseAgents)
bool agentPartlyVisible(Agent* seeing, Agent* dest, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom);
// (the same with the object's width and height given, as getWidth/getHeight
// would give them now)
bool agentPartlyVisibleSized(Agent* seeing, Agent* dest, float w, float h, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom);
bool agentIsVisibleSized(Agent* seeing, Agent* a, float w, float h, float ownerx, float ownery, MetaRoom* ownermeta, const std::shared_ptr<Room>& ownerroom);
std::vector<std::shared_ptr<Agent> > getVisibleList(Agent* seeing, unsigned char family, unsigned char genus, unsigned short species);

bool agentsTouching(Agent* first, Agent* second);
// C2: a creature can bend for what lies just below its feet. The world's small
// things rest on a line drawn a little in front of the floor (24 px for the
// toys in the start world); a tennis ball there, 24 px high, was one pixel out of
// everybody's reach (2026-12-30)
constexpr float REACH_BELOW = 8;
bool withinReach(Agent* creature, Agent* it);
std::shared_ptr<Room> roomContainingAgent(AgentRef agent);

// how nourishing an object's eat script makes it smell, 0-1
float edibleScent(Agent* a);
float edibleNow(Agent* a);
// Food for the young only: the oldest life stage (CAGE, 0 a baby) the food
// feeds, read from its eat script as the scent is. Its feeding stimuli sit
// inside a test of the eater's age ("doif cage eq 0", "lt N", "le N":
// TARG is the eater, FROM, in an eat script), as the Baby's Milk bottles'
// do (additions/milk-vendor.cos). 255 if it feeds any age. An older
// creature's mind does not take it for food (CreatureAI.cpp).
int foodMaxStage(Agent* a);
// whether a bite of it gives Milk or Glucose, which need no digesting (food
// even to a baby that lives on milk: Nursing::milkOnly)
bool foodNeedsNoDigesting(Agent* a);

// What one of an object's scripts gives creatures through its stimuli, read
// from the script's own text (the Ecology Kit's Analyse page): each STIM with
// its chemicals and amounts, who receives it, and whether it is given only
// in some pose or under another condition.
struct ScriptStimulus {
	char how = 'w'; // 'w' STIM WRIT (one creature), 's' SHOU (all who hear), 'g' SIGN (all who see), 't' TACT (all touching)
	int pose = -1; // given only in this pose (inside "doif pose eq N"), else -1
	bool conditional = false; // inside some other condition
	bool varies = false; // a chemical or amount that is not a plain number
	int n = 0; // chemicals given (up to 4)
	int chem[4] = {};
	int amount[4] = {};
};
std::vector<ScriptStimulus> scriptStimuli(Agent* a, unsigned short event);
// the same for a kind of object, whether or not one is in the world
std::vector<ScriptStimulus> classStimuli(int family, int genus, int species, unsigned short event);
std::vector<ScriptStimulus> stimuliOf(const class script& sc);
// The kinds of object a kind's own scripts make ("new: ... setv cls2 F G
// S"): a plant's fruit and seeds, a toadstool's caps, a fruit's rotten
// remains. Only those named by number (not a variable), not itself.
struct ObjectKind {
	int family, genus, species;
	bool operator<(const ObjectKind& o) const { return std::tie(family, genus, species) < std::tie(o.family, o.genus, o.species); }
	bool operator==(const ObjectKind& o) const { return family == o.family && genus == o.genus && species == o.species; }
};
std::vector<ObjectKind> scriptProducts(int family, int genus, int species);
// a COB's script text, by event (-1: the injection script)
std::vector<std::pair<int, ScriptStimulus>> stimuliInText(const std::string& text);

#endif

/* vim: set noet: */
