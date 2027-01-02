/*
 *  World.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Tue May 25 2004.
 *  Copyright (c) 2004-2008 Alyssa Milburn. All rights reserved.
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

#include "creatures/BreedTraits.h"
#include "Profile.h"
#include "common/hangphase.h"
#include "common/devenv.h"
#include "ButtonPart.h"
#include "CompoundPart.h"
#include "DullPart.h"
#include "Agent.h"
#include "World.h"
#include "creatures/CoatEffects.h"
#include "creatures/LookAhead.h"
#include "Lift.h"
#include "Blackboard.h"
#include "CallButton.h"
#include "Spray.h"
#include "creatures/Collective.h"
#include "creatures/HiveQueen.h"
#include "creatures/NewVerbs.h"
#include "creatures/BrainOrgan.h"
#include "creatures/Achievements.h"
#include "creatures/Drying.h"
#include "creatures/Experiments.h"
#include "creatures/Flight.h"
#include "creatures/HandHolding.h"
#include "creatures/Dancing.h"
#include "creatures/Hopping.h"
#include "creatures/Nursing.h"
#include "creatures/Hive.h"
#include "creatures/Lightning.h"
#include "creatures/Kinds.h"
#include "creatures/Starfreckle.h"
#include "SkyTint.h"
#include "PictureEffects.h"
#include "Weather.h"
#include "ObjectLocks.h"
#include "openc2eimgui/Cues.h"
#include "Yoyo.h"

#include "Bubble.h"
#include "creatures/Thoughts.h"
#include "creatures/Pheromones.h"
#include "creatures/Disease.h"
#include "creatures/Exposure.h"
#include "creatures/Medicine.h"
#include "creatures/Comfort.h"
#include "creatures/Relationships.h"
#include "creatures/SkeletalCreature.h"
#include "WorldSave.h"

#include <optional>
#include <algorithm>
#include "Vehicle.h"

#include <cmath>
#include "AgentHelpers.h"

#include "Camera.h"
#include "Catalogue.h"
#include "CompoundAgent.h" // for setFocus
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PathResolver.h"
#include "PointerAgent.h"
#include "BirthPortrait.h"
#include "Climate.h"
#include "Room.h"
#include "SFCFile.h"
#include "Scriptorium.h"
#include "SpritePart.h"
#include "caosScript.h"
#include "caosVM.h"
#include "common/Random.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "common/io/FileReader.h"
#include "common/throw_ifnot.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Generations.h"
#include "creatures/Warmth.h"
#include "creatures/oldCreature.h"
#include "creatures/oldBrain.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"
#include "imageManager.h"
#include "prayManager.h"

#include <cassert>
#include <filesystem>
#include <fmt/core.h>
#include <array>
#include <sstream>
#include <limits.h> // for MAXINT
#include <memory>
#include <stdint.h>
#include <typeinfo>
namespace fs = std::filesystem;

struct scriptevent {
	unsigned short scriptno;
	AgentRef agent, from;
	caosValue p[2];
	unsigned short held = 0; // ticks waited for the sender's own script (C2)
};

struct DelayedMessage {
	unsigned int due; // the world tick it is sent
	AgentRef agent, from;
	unsigned short scriptno;
	caosValue p0, p1;
};

World world;

World::World() {
	ticktime = 50;
	tickcount = 0;
	worldtickcount = 0;
	race = 50; // sensible default?
	pace = 0.0f; // sensible default?
	quitting = saving = false;
	theHand = 0;
	showrooms = false;
	autokill = false;
	autostop = false;

	gallery.reset(new imageManager());
	history.reset(new historyManager());
	map.reset(new Map());
	praymanager.reset(new prayManager());
	scriptorium.reset(new Scriptorium());
}

World::~World() {
	agents.clear();
	agentsStamp++;
	for (auto& i : vmpool)
		delete i;
}

// annoyingly, if we put this in the constructor, the catalogue isn't available yet
void World::init() {
	// First, try initialising the mouse cursor from the catalogue tag.
	if (engine.version > 2 && catalogue.hasTag("Pointer Information")) {
		const std::vector<std::string>& pointerinfo = catalogue.getTag("Pointer Information");
		if (pointerinfo.size() >= 3) {
			std::shared_ptr<creaturesImage> img = gallery->getImage(pointerinfo[2]);
			if (img) {
				theHand = new PointerAgent(pointerinfo[2]);
				int family, genus, species;
				if (sscanf(pointerinfo[0].c_str(), "%d %d %d", &family, &genus, &species) == 3)
					theHand->setClassifier(family, genus, species);
				int hotspotx, hotspoty;
				if (sscanf(pointerinfo[1].c_str(), "%d %d", &hotspotx, &hotspoty) == 2)
					theHand->setHotspot(hotspotx, hotspoty);
				if (engine.gametype == "sm" && pointerinfo.size() >= 5) {
					// TODO: seamonkeys has 'numImages baseImage' too
					int blockwidth, blockheight;
					if (sscanf(pointerinfo[4].c_str(), "%d %d", &blockwidth, &blockheight) == 2) {
						img->setBlockSize(blockwidth, blockheight);
					}
				}
				theHand->finishInit();
			} else {
				fmt::print("There was a seemingly-useful \"Pointer Information\" catalogue tag provided, but sprite file '{}' doesn't exist!\n", pointerinfo[2]);
			}
		}
	}

	// If for some reason we failed to do that (missing/bad catalogue tag? missing file?), try falling back to a sane default.
	if (!theHand) {
		std::shared_ptr<creaturesImage> img;
		if (engine.gametype == "c3")
			img = gallery->getImage("hand"); // as used in C3 and DS
		else
			img = gallery->getImage("syst"); // as used in C1, C2 and CV
		if (img) {
			theHand = new PointerAgent(img->getName());
			if (engine.version > 2) {
				theHand->finishInit(); // SFCFile handles this for c1/c2
				fmt::print("Warning: No valid \"Pointer Information\" catalogue tag, defaulting to '{}'.\n", img->getName());
			}
		} else {
			if (engine.version > 2)
				fmt::print("Couldn't find a valid \"Pointer Information\" catalogue tag, and couldn't find a pointer sprite, so not creating the pointer agent.\n");
			else
				fmt::print("Couldn't find a pointer sprite, so not creating the pointer agent.\n");
		}
	}

	// *** set defaults for non-zero GAME engine variables
	// TODO: this should be doing during world init, rather than global init
	// TODO: not complete
	caosValue v;
	variables.clear();

	// core engine bits
	v.setInt(1);
	variables["engine_debug_keys"] = v;
	v.setInt(1);
	variables["engine_full_screen_toggle"] = v;
	v.setInt(9998);
	variables["engine_plane_for_lines"] = v;
	v.setInt(6);
	variables["engine_zlib_compression"] = v;

	// creature pregnancy
	v.setInt(1);
	variables["engine_multiple_birth_maximum"] = v;
	v.setFloat(0.5f);
	variables["engine_multiple_birth_identical_chance"] = v;

	// port lines
	v.setFloat(600.0f);
	variables["engine_distance_before_port_line_warns"] = v;
	v.setFloat(800.0f);
	variables["engine_distance_before_port_line_snaps"] = v;

	// adjust to default tick rate for C1/C2 if necessary
	if (engine.version < 3)
		ticktime = 100;

	timeofday = dayofseason = season = year = 0;
}

void World::shutdown() {
	agents.clear();
	agentsStamp++;
	map->Reset();
}

caosVM* World::getVM(Agent* a) {
	if (vmpool.empty()) {
		return new caosVM(a);
	} else {
		caosVM* x = vmpool.back();
		vmpool.pop_back();
		x->setOwner(a);
		x->resetScriptState();
		return x;
	}
}

void World::freeVM(caosVM* v) {
	// we don't reset the script state here because caosVM might be in our call stack and we don't want to reset the VM from under itself
	v->setOwner(0);
	vmpool.push_back(v);
}

void World::queueDelayedMessage(unsigned int ticks, AgentRef agent, AgentRef from, unsigned short scriptno, caosValue p0, caosValue p1) {
	delayedmessages.push_back({tickcount + ticks, agent, from, scriptno, p0, p1});
}

void World::queueScript(unsigned short event, AgentRef agent, AgentRef from, caosValue p0, caosValue p1) {
	scriptevent e;

	assert(agent);

	e.scriptno = event;
	e.agent = agent;
	e.from = from;
	e.p[0] = p0;
	e.p[1] = p1;

	scriptqueue.push_back(e);
}

// TODO: eventually, the part should be referenced via a weak_ptr, maaaaybe?
void World::setFocus(CompoundPart* p) {
	assert(!p || p->canGainFocus());

	// Unfocus the current agent. Not sure if c2e always does this (what if the agent/part is bad?).
	if (focusagent) {
		CompoundAgent* c = dynamic_cast<CompoundAgent*>(focusagent.get());
		assert(c);
		CompoundPart* old = c->part(focuspart);
		if (old && old->canGainFocus()) {
			if (dynamic_cast<Bubble*>(c))
				Bubble::typingEnds = p ? fmt::format("focus taken by {} {} {} part {}", (int)p->getParent()->family, (int)p->getParent()->genus, (int)p->getParent()->species, p->id) : "focus cleared";
			old->loseFocus();
		}
	}

	if (!p)
		focusagent.clear();
	else {
		p->gainFocus();
		focusagent = p->getParent();
		focuspart = p->id;
	}
}

// C2's halo (2 1 3, the toolbar's halo button) puts itself over the middle of
// the selected creature's bounding box, which is off its head when it faces
// sideways or crouches (owner, 2026-11-09): it is set over the middle of the
// head picture instead, after the scripts of each tick, and on every frame
// while the creature is in the hand, which moves every frame (late, a
// playtester, 2026-12-30: "if you hold a norn then move quite fast, the halo
// lags behind").
void World::haloOverHead() {
	if (engine.version != 2)
		return;
	auto* sc = dynamic_cast<SkeletalCreature*>(selectedcreature.get());
	float hx, hy;
	if (sc && sc->headTop(hx, hy))
		for (auto& a : agents)
			if (a && a->family == 2 && a->genus == 1 && a->species == 3 && !a->isDying())
				a->moveTo(hx - a->getWidth() / 2.0f, hy - a->getHeight() - 2);
}

void World::tick() {
	if (saving) {
	} // TODO: save
	if (quitting) {
		// the world stays whole: it is saved after this, and shutdown()
		// clears the agents. (They used to be cleared here, before the save:
		// File > Exit saved an empty world.)
		engine.done = true;
		return;
	}

	// the looks about that creatures due to think this tick have not had yet
	{
		PROFILE_SCOPE("world: looks ahead finished");
		LookAhead::finish();
	}

	// remember where vehicles, and creatures, start this tick, for smooth drawing
	for (auto& a : agents) {
		if (auto* v = dynamic_cast<Vehicle*>(a.get())) {
			v->tickstartx = v->x;
			v->tickstarty = v->y;
		} else if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get())) {
			sc->tickstartx = sc->x;
			sc->tickstarty = sc->y;
		}
	}

	// Tick all agents, deleting as necessary.
	std::list<std::shared_ptr<Agent> >::iterator i = agents.begin();
	while (i != agents.end()) {
		std::shared_ptr<Agent> a = *i;
		if (!a) {
			std::list<std::shared_ptr<Agent> >::iterator i2 = i;
			i2++;
			agents.erase(i);
			agentsStamp++;
			i = i2;
			continue;
		}
		i++;
		hangphase::setAgent(a->family, a->genus, a->species, a->knownUNID());
		if (Profile::enabled()) {
			PROFILE_SCOPE(a->family == 4 ? "agents: creatures (all)" : a->family == 3 ? "agents: vehicles" : "agents: objects");
			a->tick();
		} else
			a->tick();
	}
	hangphase::clearAgent();

	// MESG WRT+ messages that are due join the queue now (to an object that
	// is gone: nowhere, as MESG WRIT)
	for (auto it = delayedmessages.begin(); it != delayedmessages.end();) {
		if ((int)(tickcount - it->due) < 0) {
			++it;
			continue;
		}
		if (Agent* a = it->agent.get(); a && !a->isDying())
			a->queueScript(it->scriptno, it->from.get(), it->p0, it->p1);
		it = delayedmessages.erase(it);
	}

	// Process the script queue.
	PROFILE_SCOPE("world: script queue and the rest");
	std::list<scriptevent> newqueue;
	for (auto& i : scriptqueue) {
		std::shared_ptr<Agent> agent = i.agent.lock();
		if (agent) {
			if (engine.version < 3) {
				// only try running a collision script if the agent doesn't have a running script
				// TODO: we don't really understand how script interruption in c1/c2 works
				if (agent->vm && !agent->vm->stopped() && i.scriptno == 6) {
					continue;
				}
			}
			// C2: a message an object sends itself waits for the script that
			// sent it, if that script is still running and has only used up
			// its commands for the tick (not at a WAIT or the like). The
			// Halloween pack's helpers (pumpkin pie, jack-o'-lantern,
			// skeleton, devilish critter) send themselves five to twenty
			// "make one here" messages from a timer that ends with TICK 0;
			// the first message cut that timer off before its TICK 0, so it
			// ran again every tick and the objects multiplied without end,
			// the view going to each new one (Caitlin, playtesting,
			// 2026-12-11: 52 pumpkin pies and a view that could not move).
			// A message still held after 100 ticks goes in as before.
			// And a timer event queued before its object's script switched
			// the timer off (TICK 0, in the same tick) does not run: those
			// helpers' timers ran a second time that way, making two of each.
			if (engine.version == 2 && i.scriptno == 9 && agent->timerrate == 0)
				continue;
			if (engine.version == 2 && i.from.get() == agent.get() && agent->vm && !agent->vm->stopped() && !agent->vm->isBlocking() && i.held < 100) {
				i.held++;
				newqueue.push_back(i);
				continue;
			}
			hangphase::setAgent(agent->family, agent->genus, agent->species, agent->knownUNID(), (int)i.scriptno);
			agent->fireScript(i.scriptno, i.from, i.p[0], i.p[1]);
		}
	}
	hangphase::clearAgent();
	scriptqueue.clear();
	scriptqueue = newqueue;

	// what the scripts pushed this tick feels gravity and drag before it moves
	for (auto& p : scriptPushed)
		if (p)
			p->scriptPushPassC2();
	scriptPushed.clear();

	// developer aid: OPENC2E_TEST_BIG_MOVE=1 has the engine itself move the
	// selected creature 400 px up at tick 100 (checks BIG MOVE's stack line)
	static bool testBigMove = devenv("OPENC2E_TEST_BIG_MOVE") != nullptr;
	if (testBigMove && tickcount == 100) {
		if (std::shared_ptr<Agent> c = selectedcreature.lock())
			c->moveTo(c->x, c->y - 400);
	}

	// developer aid: OPENC2E_TEST_PUSH=1 shoves the selected creature east
	// once, at tick 100 (the push hand)
	static bool testPush = devenv("OPENC2E_TEST_PUSH") != nullptr;
	// (=-1: west; =w: west every 20 ticks from tick 100, against a wall)
	if (testPush && selectedcreature && (tickcount == 100 || (std::string(devenv("OPENC2E_TEST_PUSH")) == "w" && tickcount > 100 && tickcount % 20 == 0))) {
		std::string tp = devenv("OPENC2E_TEST_PUSH");
		shoveCreature(selectedcreature.get(), tp == "-1" || tp == "w" ? -1 : 1);
		fmt::print("* TEST PUSH at {:.0f},{:.0f}\n", selectedcreature->x, selectedcreature->y);
	}

	// developer aid: OPENC2E_TEST_HAND_PUSH="x y" turns the toolbar's push
	// hand on and keeps the hand at that place (for snapshots of its pose
	// and arrows)
	if (const char* hp = devenv("OPENC2E_TEST_HAND_PUSH")) {
		float hx, hy;
		if (sscanf(hp, "%f %f", &hx, &hy) == 2 && hand()) {
			handPush = true;
			hand()->moveTo(hx, hy);
			// (and plays the shove west at tick 100, east at 120, printing
			// the hand's pose each tick)
			if (tickcount == 100 || tickcount == 120)
				hand()->playShove(tickcount == 100 ? -1 : 1);
			if (tickcount >= 100 && tickcount < 130)
				if (auto* sp = dynamic_cast<SpritePart*>(hand()->part(0)))
					fmt::print("* TEST SHOVE tick {} pose {}{}\n", tickcount, sp->getPose(), hand()->draw_mirrored ? " mirrored" : "");
		}
	}
	// developer aid: OPENC2E_TEST_HAND_PICKUP="family genus [species]" has the hand
	// pick up the first such object 100 ticks in, hold it beside the egg
	// pile's spot, and print where it holds it (the hand's carry point, the
	// object's place and picture size)
	if (const char* hp = devenv("OPENC2E_TEST_HAND_PICKUP")) {
		static unsigned int s_from = tickcount;
		static AgentRef s_held;
		int f, g, sp = -1;
		// ("carried": the first object a creature is holding, to check that
		// the creature lets go of it)
		bool fromCreature = std::string(hp) == "carried";
		static AgentRef s_holder;
		if ((fromCreature || sscanf(hp, "%d %d %d", &f, &g, &sp) >= 2) && hand()) {
			if (!s_held && tickcount >= s_from + 100 && (fromCreature || tickcount == s_from + 100))
				for (auto& a : agents)
					if (a && (fromCreature ? (a->carriedby && dynamic_cast<CreatureAgent*>(a->carriedby.get())) : (a->family == f && a->genus == g && (sp < 0 || a->species == sp) && !a->carriedby))) {
						if (fromCreature) {
							s_holder = a->carriedby;
							s_from = tickcount - 100;
						}
						hand()->moveTo(a->x, a->y - 40);
						a->fireScript(4, hand(), {}, {});
						s_held = a;
						break;
					}
			if (s_held && tickcount > s_from + 100 && tickcount < s_from + 400) {
				hand()->moveTo(5100, 620);
				if ((tickcount - s_from) % 50 == 0)
					fmt::print("* TEST HAND PICKUP hand at {:.0f},{:.0f} (pointer {},{}) holds {} {} {} at {:.0f},{:.0f} size {}x{}\n", hand()->x, hand()->y,
						hand()->pointerX(), hand()->pointerY(), (int)s_held->family, (int)s_held->genus, s_held->species, s_held->x, s_held->y,
						s_held->getWidth(), s_held->getHeight());
				if (s_holder && (tickcount - s_from) % 50 == 0)
					fmt::print("* TEST HAND PICKUP the creature that held it still holds it: {}; carried by the hand: {}\n",
						s_holder->carrying == s_held ? "yes" : "no", s_held->carriedby.get() == (Agent*)hand() ? "yes" : "no");
			}
		}
	}
	// developer aid: OPENC2E_TEST_HAND_INVISIBLE="x y" turns the toolbar's
	// invisible hand on and keeps the hand at that place (for snapshots)
	if (const char* hi = devenv("OPENC2E_TEST_HAND_INVISIBLE")) {
		float hx, hy;
		if (sscanf(hi, "%f %f", &hx, &hy) == 2 && hand()) {
			handInvisible = true;
			hand()->moveTo(hx, hy);
		}
	}

	haloOverHead();

	HandHolding::tick(); // (creatures hand in hand: in the same tick as the steps they took, so both are drawn moving together)
	Dancing::tick();

	tickcount++;
	worldtickcount++;

	BirthPortrait::tick(); // portraits of creatures that have just hatched

	if (engine.version == 2) {
		if (worldtickcount % 3600 == 0) {
			timeofday++;
			if (timeofday == 5) { // 5 parts of the day
				timeofday = 0;
				dayofseason++;
			}
			if (dayofseason == 4) { // 4 days per season
				dayofseason = 0;
				season++;
			}
			if (season == 4) { // 4 seasons per year
				season = 0;
				year++;
			}
			// developer aid: OPENC2E_WATCH_CALENDAR prints each step of the clock
			static const bool watchCalendar = devenv("OPENC2E_WATCH_CALENDAR") != nullptr;
			if (watchCalendar)
				fmt::print("* CALENDAR t{} part {} day {} season {} year {}\n", worldtickcount, timeofday, dayofseason + 1, season, year);
		}
	}

	{
		PROFILE_SCOPE("world: map");
		world.map->tick();
	}
	if (engine.version == 2) {
		{
			PROFILE_SCOPE("world: food scent");
			tickFoodScent();
		}
		{
			PROFILE_SCOPE("world: pheromones");
			Pheromones::tick();
		}
		{
			PROFILE_SCOPE("world: disease");
			Disease::tick();
		}
		Exposure::tick();
		CoatEffects::tick(); // (what creatures' coats do: CoatEffects.h)
		Climate::tick(); // (Albia's warm and cold ages: Climate.h)
		Warmth::tick(); // (the air each creature lives in: Warmth.h)
		Generations::tick(); // (how the inherited traits change: Generations.h)
		Medicine::tick(); // (developer aids only: Medicine.h)
		Lightning::tick();
		NewVerbs::tick();
		HiveQueen::tick(); // (Hivemind Ettins: HiveQueen.h)
		Collective::tick(); // (Borg Norns, before what they turn: Collective.h)
		Experiments::tick(); // (the Cryolab's unlock)
		Nursing::tick(); // (mothers and wet nurses nursing babies)
		BreedTraits::tick(); // (what breeds made in Zeetures have of their own)
		Flight::tick(); // (creatures new to the world, of a breed set to fly)
		Hopping::tick(); // (or to hop)
		Achievements::tick();
		Hive::tick(); // (the hivemind's report: Hive.h)
		Weather::tick(); // (Zeetures' own weather: Weather.h)
		ObjectLocks::tick(); // (doors locked, lifts disabled: ObjectLocks.h)
		Drying::tickWorld(); // (the water's scent, for amphibians drying out)
		BrainOrgan::tick();
		Kinds::tick(); // (grendels' and ettins' roles)
		tickBreathBubbles();
		{
			PROFILE_SCOPE("world: relationships");
			Relationships::tick();
		}
		Comfort::tick(); // (the developer aid OPENC2E_TEST_COMFORT only)
		{
			PROFILE_SCOPE("world: climate");
			tickClimate();
			tickPressure();
			tickRadiation();
		}
		{
			PROFILE_SCOPE("world: nutrients");
			tickNutrients();
		}
		{
			PROFILE_SCOPE("world: daylight");
			tickDaylight();
		}
	}
	if (engine.version < 3)
		WorldSave::TickLifeStageChanges();

	// developer aid: OPENC2E_DUMP_AGENTS="x0 y0 x1 y1" prints, once after
	// load, every agent overlapping that box: class, plane, size and the
	// sprite file of each part
	static const char* agentBox = devenv("OPENC2E_DUMP_AGENTS");
	static bool agentsDumped = false;
	if (agentBox && !agentsDumped && tickcount > 5) {
		agentsDumped = true;
		int bx0, by0, bx1, by1;
		if (sscanf(agentBox, "%d %d %d %d", &bx0, &by0, &bx1, &by1) == 4) {
			for (auto& a : agents) {
				if (!a || a->x > bx1 || a->x + a->getWidth() < bx0 || a->y > by1 || a->y + a->getHeight() < by0)
					continue;
				std::string sprites;
				{
					auto* c = dynamic_cast<CompoundAgent*>(a.get());
					unsigned int n = c ? c->partCount() : 1;
					for (unsigned int i = 0; i < n; i++) {
						auto* sp = dynamic_cast<SpritePart*>(c ? c->part(i) : a->part(0));
						if (sp && sp->getSprite())
							sprites += fmt::format(" part {} {} img {} z {} at +{},+{} first {} base {} pose {}", i, sp->getSprite()->getName(), sp->getFirstImg() + sp->getPose(), sp->zorder, sp->x, sp->y,
								sp->getFirstImg(), sp->getBase(), sp->getPose());
					}
				}
				// and its size, and the floor line under it (if its room has one)
				std::string line;
				if (map)
					if (auto r = map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() - 1.0f); r && r->floorpoints.size())
						line = fmt::format(" room {} line {:.0f} floorvalue {}", r->id, r->floorYatX(a->x + a->getWidth() / 2.0f), (int)r->floorvalue);
				// a lift's stops (its cabin's foot at each) and a call button's lift
				if (auto* l = dynamic_cast<Lift*>(a.get())) {
					line += fmt::format(" lift cabin {} {} {} {} align {} stops", l->cabinleft, l->cabintop, l->cabinright, l->cabinbottom, (int)l->alignwithcabin);
					for (int y : l->callbuttony)
						line += fmt::format(" {}", y);
				}
				else if (auto* bb = dynamic_cast<Blackboard*>(a.get())) {
					line += fmt::format(" blackboard text at {} {} words", bb->textAtX(), bb->textAtY());
					for (size_t i = 0; i < bb->wordCount(); i++)
						line += fmt::format(" [{} {}]", bb->wordIdAt(i), bb->wordTextAt(i));
				} else if (auto* v = dynamic_cast<Vehicle*>(a.get()))
					line += fmt::format(" vehicle cabin {} {} {} {}", v->cabinleft, v->cabintop, v->cabinright, v->cabinbottom);
				if (auto* cb = dynamic_cast<CallButton*>(a.get()); cb && cb->lift)
					line += fmt::format(" button {} of lift at ({:.0f},{:.0f})", (int)cb->buttonid, cb->lift->x, cb->lift->y);
				// its hotspots (SPOT) and what each function uses (KNOB: the
				// spot, KMSG: message and flags), where set
				if (auto* c = dynamic_cast<CompoundAgent*>(a.get())) {
					for (int i = 0; i < 6; i++)
						if (c->hotspots[i].left != -1)
							line += fmt::format(" spot {} {} {} {} {}", i, c->hotspots[i].left, c->hotspots[i].top, c->hotspots[i].right, c->hotspots[i].bottom);
					for (int i = 0; i < 6; i++)
						if (c->hotspotfunctions[i].hotspot >= 0)
							line += fmt::format(" knob {} spot {} msg {} mask {}", i, c->hotspotfunctions[i].hotspot, (int)c->hotspotfunctions[i].message, (int)c->hotspotfunctions[i].mask);
				}
				fmt::print("* AGENT {} {} {} plane {} at ({:.0f},{:.0f}) {}x{} size {} attr {}{}{}\n", (int)a->family, (int)a->genus, a->species, a->zorder, a->x, a->y, a->getWidth(), a->getHeight(), (int)a->size, a->getAttributes(), line, sprites);
			}
		}
	}

	// developer aid: OPENC2E_TRACK="F G S[;F G S...]" prints, every
	// OPENC2E_TRACK_EVERY ticks (default 10), each object of those kinds (0:
	// any): where it is, its speed, attributes, whether it falls, what
	// carries it or it rides, the rooms at its middle and its bottom with
	// that room's floor there, and the last script it ran
	if (static const char* track = devenv("OPENC2E_TRACK"); track && map) {
		static const int every = devenv("OPENC2E_TRACK_EVERY") ? std::max(1, atoi(devenv("OPENC2E_TRACK_EVERY"))) : 10;
		static std::vector<std::array<int, 3>> kinds = [] {
			std::vector<std::array<int, 3>> v;
			std::stringstream ss(devenv("OPENC2E_TRACK"));
			std::string item;
			while (std::getline(ss, item, ';')) {
				std::array<int, 3> k{};
				if (sscanf(item.c_str(), "%d %d %d", &k[0], &k[1], &k[2]) == 3)
					v.push_back(k);
			}
			return v;
		}();
		if (tickcount % every == 0)
			for (auto& a : agents) {
				if (!a || a->isDying())
					continue;
				bool match = false;
				for (auto& k : kinds)
					if ((!k[0] || k[0] == a->family) && (!k[1] || k[1] == a->genus) && (!k[2] || k[2] == (int)a->species))
						match = true;
				// (OPENC2E_TRACK_MARKED: only those a script marked with OV97)
				static const bool markedOnly = devenv("OPENC2E_TRACK_MARKED") != nullptr;
				if (!match || (markedOnly && !(a->var[97].hasInt() && a->var[97].getInt() != 0)))
					continue;
				float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
				auto mid = map->roomAt(cx, a->y + a->getHeight() / 2.0f);
				auto at = map->roomAt(cx, bottom - 1);
				fmt::print("* TRACK t{} {} {} {} unid {} at ({:.0f},{:.0f}) {}x{} vel {:.1f},{:.1f} attr {} falling {} {}{} mid room {} bottom room {} floor {:.0f} script {} out {}\n",
					tickcount, (int)a->family, (int)a->genus, a->species, a->getUNID(), a->x, a->y, a->getWidth(), a->getHeight(), (float)a->velx, (float)a->vely, a->getAttributes(),
					(int)a->falling, a->carriedby ? fmt::format("carried by {} {} {} ", (int)a->carriedby->family, (int)a->carriedby->genus, a->carriedby->species) : std::string(),
					a->invehicle ? fmt::format("riding {} {} {} ", (int)a->invehicle->family, (int)a->invehicle->genus, a->invehicle->species) : std::string(),
					mid ? (int)mid->id : -1, at ? (int)at->id : -1, at ? at->floorYatX(cx) : -1.0f, a->getLastScript(), (int)a->outofroomsystem);
			}
	}

	// developer aid: OPENC2E_WATCH_STUCK=N lists, every N ticks, what hangs
	// where nothing holds it: creatures (not carried or riding) whose feet
	// are in no room or more than 20 px over the floor under them, and
	// objects that fall (physics) resting with nothing under them (as
	// physics sees it: Agent::c2FreeBelow; most are fruit hanging on its
	// plant, put there by the plant) or with their middle in no room, with
	// how long each has been so
	if (static const int stuckEvery = devenv("OPENC2E_WATCH_STUCK") ? atoi(devenv("OPENC2E_WATCH_STUCK")) : 0; stuckEvery > 0 && map && tickcount % stuckEvery == 0) {
		static std::map<int, std::pair<unsigned int, std::pair<float, float>>> since; // unid: first seen, where
		std::set<int> seen;
		for (auto& a : agents) {
			if (!a || a->isDying() || a->carriedby || a->invehicle)
				continue;
			const bool creature = a->family == 4;
			if (!creature && !(a->family == 2 && a->sufferphysics()))
				continue;
			float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
			if (MetaRoom* m = map->metaRoomAt(a->x, a->y); m && m->wraparound() && cx >= m->x() + (int)m->width())
				cx -= m->width();
			auto at = map->roomAt(cx, bottom - 1);
			auto mid = map->roomAt(cx, a->y + a->getHeight() / 2.0f);
			std::string why;
			if (!at && !mid)
				why = "in no room";
			else if (at) {
				float line = at->floorpoints.size() ? at->floorYatX(cx) : 1e9f;
				float edge = at->bottom.pointAtX(cx).y;
				float under = std::min(line >= bottom - 1 ? line : 1e9f, edge);
				if (creature) {
					if (!a->falling && under - bottom > 20 && under < 1e8f)
						why = fmt::format("{:.0f} px over room {}'s floor", under - bottom, at->id);
				} else if (!a->falling && a->accg > 0 && a->c2FreeBelow(2))
					why = fmt::format("resting on nothing in room {}", at->id);
			}
			if (why.empty())
				continue;
			int id = a->getUNID();
			seen.insert(id);
			auto it = since.find(id);
			if (it == since.end() || std::hypot(it->second.second.first - a->x, it->second.second.second - a->y) > 4)
				it = since.insert_or_assign(id, std::make_pair(tickcount, std::make_pair(a->x, a->y))).first;
			fmt::print("* STUCK t{} {} {} {} unid {} at ({:.0f},{:.0f}) {}x{} vel {:.1f},{:.1f} attr {} falling {} {} for {} ticks script {}\n", tickcount, (int)a->family, (int)a->genus,
				a->species, id, a->x, a->y, a->getWidth(), a->getHeight(), (float)a->velx, (float)a->vely, a->getAttributes(), (int)a->falling, why, tickcount - it->second.first, a->getLastScript());
		}
		for (auto it = since.begin(); it != since.end();)
			it = seen.count(it->first) ? std::next(it) : since.erase(it);
	}

	// C2: free objects that have left the room system (fallen out of the
	// world: a beach ball and two critters lay below the map's bottom edge at
	// the east-west seam, owner 2026-11-10) are put back on the floor of the
	// nearest room above them, within 600 px. Only objects that collide with
	// the rooms (attr 64; the critters fly by their own scripts, without
	// physics), not carried ones, nor ones in vehicles; every 100 ticks.
	//
	// The same for objects and creatures in a sealed pocket: a room of solid
	// rock in the room map, every doorway shut, when the world started and
	// still. Nothing gets out of one (owner, 2026-11-10: a ball, a bat and a
	// critter's leaving lay under the bamboo-cage lift's floor in the east
	// caves, room 48, below the map's own ground; a bat flies home at dawn
	// through the rock with its collisions off and may wake in such a
	// pocket). The world has about 30 of them; a room whose doorways a script
	// opens and shuts (an airlock) is not one unless both were shut at the
	// start and still are.
	// C2: a metabolism stalled with fuel in store (ATP below what the
	// cheapest working organ needs, so no organ can run, the one that makes
	// ATP included) stays stalled: the creature faints and dies, as in the
	// real game, where a newborn read over DDE froze at ATP 0 with glucose
	// and pyruvate in store (2026-11-18). This used to be restarted with the
	// genome's starting ATP every 100 ticks (642318a3, c09c8452), which kept
	// healthy creatures alive while brain relay cells passed on too little
	// (fixed, b74ca45c) and since then mostly kept newborns with lethal
	// mutations on life support (e.g. the organ that makes PGK switched off
	// by a mutated receptor). Owner, 2026-11-19: drop it.
	// developer aid: OPENC2E_DUMP_ORGANS=MONIKER prints that creature's
	// organs once (energy cost, clock rate, life force, and the reactions
	// that make or use ATP and ADP)
	// (OPENC2E_DUMP_ORGANS=OV97: the creature a script marks with OV97 = 1,
	// once it exists, e.g. one just made from a genome file)
	// developer aid: OPENC2E_WATCH_CARRY=N prints, every N ticks, each object
	// a creature carries: its picture (base + pose), the pickup point found
	// for it (or none: the picture's top-left corner), its picture's size and
	// where its painted pixels begin and end, and where it hangs: its top and
	// painted bottom against the carrier's hand and feet
	if (static const int wcEvery = devenv("OPENC2E_WATCH_CARRY") ? atoi(devenv("OPENC2E_WATCH_CARRY")) : 0; wcEvery > 0 && tickcount % wcEvery == 0)
		for (auto& a : agents) {
			if (!a || a->isDying() || !a->carriedby || !dynamic_cast<CreatureAgent*>(a->carriedby.get()))
				continue;
			Agent* c = a->carriedby.get();
			SpritePart* sp = dynamic_cast<SpritePart*>(a->part(0));
			unsigned int key = sp ? sp->getBase() + sp->getPose() : 0;
			bool has = a->carried_points.count(key) > 0;
			std::pair<int, int> cp = a->getCarriedPoint();
			int w = sp ? (int)sp->getWidth() : 0, h = sp ? (int)sp->getHeight() : 0, top = -1, bottom = -1;
			for (int yy = 0; sp && yy < h; yy++)
				for (int xx = 0; xx < w; xx++)
					if (!sp->transparentAt(xx, yy)) {
						if (top < 0)
							top = yy;
						bottom = yy;
						break;
					}
			std::pair<int, int> hand = c->getCarryPoint();
			std::string keys;
			for (auto& [k, v] : a->carried_points)
				if (keys.size() < 80)
					keys += fmt::format(" {}:{},{}", k, v.first, v.second);
			if (keys.empty())
				keys = " (none at all)";
			fmt::print("* CARRY points{} | ", keys);
			fmt::print("* CARRY t{} {} pose {} (first {}) point {}{},{} size {}x{} painted rows {}-{} | carrier {} {} {} hand y {:.0f} feet {:.0f} | object top {:.0f} painted bottom {:.0f} ({:+.0f} vs feet)\n", tickcount, a->identify(), key,
				sp ? sp->getFirstImg() : 0, has ? "" : "none (corner) ", cp.first, cp.second, w, h, top, bottom, (int)c->family, (int)c->genus, c->species, c->y + hand.second,
				c->y + c->getHeight(), a->y, a->y + bottom, a->y + bottom - (c->y + c->getHeight()));
		}

	// developer aid: OPENC2E_WATCH_ORGANS=N prints, every N ticks, each organ
	// of the creature a script marks with OV97 (1 or 2): short- and
	// long-term life force (% of full), injury, activations, and chemical
	// 250 (to compare an illness with real C2's)
	if (static const int woEvery = devenv("OPENC2E_WATCH_ORGANS") ? atoi(devenv("OPENC2E_WATCH_ORGANS")) : 0; woEvery > 0 && tickcount % woEvery == 0)
		for (auto& a : agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			auto* c2 = ca ? dynamic_cast<c2Creature*>(ca->getCreature()) : nullptr;
			if (!c2 || !a->var[97].hasInt() || a->var[97].getInt() < 1)
				continue;
			std::string line = fmt::format("* ORGANS t{} mark {} chem250 {} |", tickcount, a->var[97].getInt(), (int)c2->getChemical(250));
			// (OPENC2E_WATCH_CHEMS="60,61,...": those chemicals too)
			if (const char* wc = devenv("OPENC2E_WATCH_CHEMS")) {
				std::stringstream cs(wc);
				std::string n;
				line = line.substr(0, line.size() - 1) + "chems";
				while (std::getline(cs, n, ','))
					if (!n.empty())
						line += fmt::format(" {}:{}", n, (int)c2->getChemical((unsigned char)atoi(n.c_str())));
				line += " |";
			}
			for (auto& o : c2->getOrgans())
				line += fmt::format(" {:.1f}/{:.1f}/{}/{}", 100.0f * o->getShortTermLifeforce() / std::max(1.0f, o->getInitialLifeforce()),
					100.0f * o->getLongTermLifeforce() / std::max(1.0f, o->getInitialLifeforce()), (int)o->getInjuryToApply(), o->getActivations());
			fmt::print("{}\n", line);
		}
	static bool organsDumped = false;
	if (static const char* dmEnv = devenv("OPENC2E_DUMP_ORGANS"); dmEnv && !organsDumped && tickcount % 100 == 70) {
		bool byMark = std::string(dmEnv) == "OV97";
		for (auto& a : agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			auto* c2 = ca ? dynamic_cast<c2Creature*>(ca->getCreature()) : nullptr;
			if (!c2)
				continue;
			if (byMark ? !(a->var[97].hasInt() && a->var[97].getInt() == 1) : history->findMoniker(c2->getGenome()) != dmEnv)
				continue;
			organsDumped = true;
			std::string dm = byMark ? history->findMoniker(c2->getGenome()) : std::string(dmEnv);
			int k = 0;
			for (auto& o : c2->getOrgans()) {
				std::string rx;
				for (auto& r : o->getReactions()) {
					auto* g = r->data;
					bool atp = devenv("OPENC2E_DUMP_ORGANS_ALL") != nullptr; // (every reaction, not only those on ATP/ADP)
					for (int i = 0; i < 4; i++)
						if (g->reactant[i] == 99 || g->reactant[i] == 100)
							atp = true;
					if (atp)
						rx += fmt::format(" [{}x{} + {}x{} -> {}x{} + {}x{} rate {}]", (int)g->quantity[0], (int)g->reactant[0], (int)g->quantity[1], (int)g->reactant[1],
							(int)g->quantity[2], (int)g->reactant[2], (int)g->quantity[3], (int)g->reactant[3], (int)g->rate);
				}
				for (gene* og : o->genes)
					if (auto* rc = dynamic_cast<bioReceptorGene*>(og); rc && rc->organ == 0 && rc->tissue == 9)
						rx += fmt::format(" <receptor {} -> 0,9,{}>", (int)rc->chemical, (int)rc->locus);
					else if (rc && rc->organ == 2)
						rx += fmt::format(" <organ receptor: chemical {} -> {} threshold {} nominal {} gain {}{}{} on at stage {}{}>", (int)rc->chemical,
							rc->locus == 0 ? "clock rate" : rc->locus == 1 ? "repair rate" : "injury", (int)rc->threshold, (int)rc->nominal, (int)rc->gain,
							rc->inverted ? " inverted" : "", rc->digital ? " digital" : "", (int)rc->header.switchontime, rc->header.flags.notexpressed ? " not expressed" : "");
					else if (auto* e = dynamic_cast<bioEmitterGene*>(og))
						rx += fmt::format(" {{emits {} from {},{},{} rate {} gain {}}}", (int)e->chemical, (int)e->organ, (int)e->tissue, (int)e->locus, (int)e->rate, (int)e->gain);
				fmt::print("* ORGAN {} #{} cost {} clock {} life {:.0f}/{:.0f} reactions {}{}\n", dm, k++, (int)o->getEnergyCost(), (int)o->getClockRate(),
					o->getLongTermLifeforce(), o->getInitialLifeforce(), o->getReactionCount(), rx);
			}
			if (oldBrain* b = c2->getBrain())
				if (oldLobe* l9 = b->getLobeByTissue(9))
					fmt::print("* LOBE {} tissue 9: neurons {} threshold {} leakage {} gain {} rest {}\n", dm, l9->getNoNeurons(), (int)*l9->getThresholdPointer(),
						(int)*l9->getLeakageRatePointer(), (int)*l9->getInputGainPointer(), (int)l9->getGene()->reststate);
			// and the genes that make or set the energy chain's chemicals
			// (glucose 70, pyruvate 69, energy 98, ATP 99, ADP 100, the
			// glycolysis enzyme phosphoglycerokinase 179)
			auto chainChem = [](int c) { return c == 70 || c == 69 || c == 98 || c == 99 || c == 100 || c == 179; };
			for (auto& gn : c2->getGenome()->genes) {
				if (auto* e = dynamic_cast<bioEmitterGene*>(gn.get()); e && chainChem(e->chemical))
					fmt::print("* GENE {} emitter: chemical {} from organ {} tissue {} locus {} threshold {} rate {} gain {}{}{}{}\n", dm, (int)e->chemical,
						(int)e->organ, (int)e->tissue, (int)e->locus, (int)e->threshold, (int)e->rate, (int)e->gain, e->clear ? " clear" : "", e->digital ? " digital" : "", e->invert ? " invert" : "");
				if (auto* ic = dynamic_cast<bioInitialConcentrationGene*>(gn.get()); ic && chainChem(ic->chemical))
					fmt::print("* GENE {} initial: chemical {} quantity {}\n", dm, (int)ic->chemical, (int)ic->quantity);
				// what feeds the brain's relay lobe 9 (whose cell 13 the
				// phosphoglycerokinase emitter reads)
				if (auto* rc = dynamic_cast<bioReceptorGene*>(gn.get()); rc && rc->organ == 1 && rc->tissue == 0)
					fmt::print("* GENE {} life-stage receptor: chemical {} into locus {} threshold {} nominal {} gain {}{}{}\n", dm, (int)rc->chemical,
						(int)rc->locus, (int)rc->threshold, (int)rc->nominal, (int)rc->gain, rc->inverted ? " inverted" : "", rc->digital ? " digital" : "");
				if (auto* rc = dynamic_cast<bioReceptorGene*>(gn.get()); rc && rc->organ == 0 && rc->tissue == 9)
					fmt::print("* GENE {} receptor: chemical {} into organ 0 tissue 9 locus {} threshold {} nominal {} gain {}{}{}\n", dm, (int)rc->chemical,
						(int)rc->locus, (int)rc->threshold, (int)rc->nominal, (int)rc->gain, rc->inverted ? " inverted" : "", rc->digital ? " digital" : "");
				if (auto* hl = dynamic_cast<bioHalfLivesGene*>(gn.get()))
					fmt::print("* GENE {} half-lives: glucose {} pyruvate {} energy {} ATP {} ADP {} PGK {}\n", dm, (int)hl->halflives[70], (int)hl->halflives[69],
						(int)hl->halflives[98], (int)hl->halflives[99], (int)hl->halflives[100], (int)hl->halflives[179]);
			}
		}
	}
	if (engine.version == 2 && map && tickcount % 100 == 37) {
		static const bool watchRescue = devenv("OPENC2E_WATCH_SUNK") != nullptr;
		if (!sealedRoomsKnown) {
			sealedRoomsKnown = true;
			// (a shut room with a floor line or one creatures can be dropped
			// in is a real, closed place: the terrarium of critters and
			// plants in the west caves, room 85, is one)
			for (auto& r : map->getRooms())
				if (r->allDoorsShut() && r->noFloorOfItsOwn() && r->dropstatus == 0)
					sealedAtStart.insert(r->id);
		}
		auto sealed = [&](const std::shared_ptr<Room>& r) {
			return r && sealedAtStart.count(r->id) && r->allDoorsShut();
		};
		for (auto& a : agents) {
			if (!a || a->isDying() || a->carriedby || a->invehicle)
				continue;
			bool creature = a->family == 4;
			if (!creature && (a->family != 2 || !(a->attr & 64)))
				continue;
			// (a dead creature's body rising out of the world passes through
			// rock on purpose: see oldCreature::tickBody)
			if (creature && !(a->attr & 64))
				continue;
			float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
			// across the seam of a wrapping world, the middle is on the other
			// side: a creature against the library's west wall (x ~0) has its
			// top-left wrapped to ~8320, so its middle fell past the east edge,
			// inside the sealed pillar there (room 213), and this lifted it
			// 490 px into room 175 (2026-11-13, three times in a night)
			if (MetaRoom* m = map->metaRoomAt(a->x, a->y); m && m->wraparound()) {
				if (cx >= m->x() + (int)m->width())
					cx -= m->width();
				else if (cx < m->x())
					cx += m->width();
			}
			std::shared_ptr<Room> at = map->roomAt(cx, bottom - 1);
			std::shared_ptr<Room> mid = map->roomAt(cx, a->y + a->getHeight() / 2.0f);
			bool outside = !at && !mid;
			bool pocket = at && sealed(at) && (!mid || sealed(mid));
			// (an object in rock with its foot over the rock's lower edge, in
			// the room below, hung there for good: under the glass tube's
			// mouth, a playtester, 2026-12-29)
			if (!creature && at && mid && !sealed(at) && sealed(mid))
				pocket = true;
			if (!(creature ? pocket : (outside || pocket)))
				continue;
			// and a creature whose feet stand in an open room is where it should be
			if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get()))
				if (std::shared_ptr<Room> fr = sc->footRoom(); fr && !sealed(fr))
					continue;
			for (float yy = bottom - 2; yy > bottom - 600 && yy > 0; yy -= 4) {
				std::shared_ptr<Room> r = map->roomAt(cx, yy);
				if (!r || r == at || sealed(r))
					continue;
				float floory = r->floorYatX(cx);
				a->velx = 0;
				a->vely = 0;
				a->moveTo(a->x, floory - a->getHeight());
				if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get()))
					sc->scriptMoved();
				if (watchRescue)
					fmt::print("* RESCUED {} {} {} from {} at ({:.0f}, {:.0f}) onto room {} floor {:.0f}\n", (int)a->family,
						(int)a->genus, a->species, outside ? std::string("outside the rooms") : fmt::format("sealed room {}", at->id),
						cx, bottom, r->id, floory);
				break;
			}
		}
	}

	// C2: objects lying wholly under a floor line too solid for them (its
	// floor value above 0 but below their size) are set back on it (owner's
	// screenshot, 2026-11-26: a guitar, a vase, a launcher and a critter's
	// leaving at the bottom of the garden rooms under the dome, 145 px down
	// in the painted earth; their floor lines, value 10, let only seeds
	// through). The lift onto a floor line as an object moves (Agent's
	// physics) is for value 0 only, since a lift's shaft is used beneath its
	// line; here, nothing in a lift's column is moved. Every 100 ticks,
	// objects at rest only.
	if (engine.version == 2 && map && tickcount % 100 == 61 && !devenv("OPENC2E_NO_UNDERLINE_RESCUE")) {
		static const bool watchRescue = devenv("OPENC2E_WATCH_SUNK") != nullptr;
		std::vector<std::pair<float, float>> liftColumns;
		for (auto& a : agents)
			if (a && dynamic_cast<Lift*>(a.get()))
				liftColumns.emplace_back(a->x, a->x + a->getWidth());
		for (auto& a : agents) {
			if (!a || a->isDying() || a->carriedby || a->invehicle || a->family != 2 || !(a->attr & 64) || !a->sufferphysics() || a->velx != 0.0f || a->vely != 0.0f)
				continue;
			float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
			std::shared_ptr<Room> r = map->roomAt(cx, bottom - 1);
			if (!r || r->type == 2 || r->floorpoints.empty() || r->floorvalue == 0 || a->size <= r->floorvalue)
				continue;
			float line = r->floorYatX(cx);
			if (a->y < line + 1.0f || line <= r->y_left_ceiling)
				continue;
			bool inShaft = false;
			for (auto& [l, rgt] : liftColumns)
				if (cx >= l && cx <= rgt)
					inShaft = true;
			if (inShaft)
				continue;
			if (watchRescue)
				fmt::print("* RESCUED {} {} {} from under room {}'s floor line at ({:.0f}, {:.0f}) onto it at {:.0f}\n", (int)a->family, (int)a->genus, a->species, r->id, cx, bottom, line);
			a->moveTo(a->x, line - a->getHeight());
		}
	}

	// developer aid: OPENC2E_WATCH_BURY prints each object (family 2, with
	// collisions) at the moment it becomes buried: under a floor line it is
	// too big to pass (floor value above 0), or in a room with every doorway
	// shut; with where it was 5 ticks before
	static const bool watchBury = devenv("OPENC2E_WATCH_BURY") != nullptr;
	if (watchBury && map && tickcount % 5 == 0) {
		struct Was {
			bool buried = false;
			float x = 0, y = 0;
			int room = -2; // (-2: not seen yet; what is buried at load is not news)
			bool carried = false;
		};
		static std::map<Agent*, Was> was;
		for (auto& a : agents) {
			if (!a || a->isDying() || a->family != 2 || !(a->attr & 64))
				continue;
			float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
			auto r = map->roomAt(cx, bottom - 1);
			bool buried = false;
			std::string why;
			if (r && r->floorpoints.size() && r->floorvalue > 0 && a->size > r->floorvalue && bottom > r->floorYatX(cx) + 20.0f && !a->carriedby && !a->invehicle) {
				buried = true;
				why = fmt::format("under room {}'s floor line ({:.0f}, value {})", r->id, r->floorYatX(cx), (int)r->floorvalue);
			} else if (r && r->allDoorsShut() && !a->carriedby && !a->invehicle) {
				buried = true;
				why = fmt::format("in room {}, every doorway shut", r->id);
			}
			Was& w = was[a.get()];
			if (buried && !w.buried && w.room != -2)
				fmt::print("* BURIED {} {} {} unid {} at {:.0f},{:.0f} {}; 5 ticks before at {:.0f},{:.0f} room {}{}; vel {:.1f},{:.1f} script {} outofroomsystem {}\n", (int)a->family, (int)a->genus,
					a->species, a->getUNID(), cx, bottom, why, w.x, w.y, w.room, w.carried ? " (carried)" : "", (float)a->velx, (float)a->vely, a->getLastScript(), (int)a->outofroomsystem);
			w.buried = buried;
			w.x = cx;
			w.y = bottom;
			w.room = r ? (int)r->id : -1;
			w.carried = a->carriedby || a->invehicle;
		}
	}

	// developer aid: OPENC2E_WATCH_SUNK=N lists, every N ticks, creatures
	// and objects sunk into a solid floor (bottom more than 20 px below the
	// floor of their room, where that floor is solid) or outside the rooms
	static const int sunkEvery = devenv("OPENC2E_WATCH_SUNK") ? atoi(devenv("OPENC2E_WATCH_SUNK")) : 0;
	if (sunkEvery > 0 && map && tickcount % sunkEvery == 0) {
		for (auto& a : agents) {
			if (!a || a->isDying() || a->carriedby || a->invehicle || a->family == 1)
				continue;
			float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
			std::shared_ptr<Room> r = map->roomAt(cx, a->y + a->getHeight() / 2.0f);
			if (!r) {
				fmt::print("* SUNK? {} {} {} at ({:.0f}, {:.0f}): outside every room\n", (int)a->family, (int)a->genus, a->species, cx, bottom);
				continue;
			}
			float floor = r->floorYatX(cx);
			bool solid = r->floorpoints.size() ? r->floorvalue == 0 : true;
			if (solid && bottom > floor + 20.0f)
				fmt::print("* SUNK? {} {} {} attr {} unid {} at ({:.0f}, {:.0f}) size {:.0f}x{:.0f}: room {} floor {:.0f}, {:.0f} px below it\n", (int)a->family, (int)a->genus, a->species, (int)a->attr, a->getUNID(), cx, bottom, (float)a->getWidth(), (float)a->getHeight(), r->id, floor, bottom - floor);
		}
	}

	// TODO: correct behaviour? hrm :/
	world.hand()->velx = world.hand()->velx / 2.0f;
	world.hand()->vely = world.hand()->vely / 2.0f;
}

Agent* World::agentAt(unsigned int x, unsigned int y, bool obey_all_transparency, bool needs_mouseable) {
	CompoundPart* p = partAt(x, y, obey_all_transparency, needs_mouseable);
	if (p)
		return p->getParent();
	else
		return 0;
}

// The topmost creature whose picture's box contains the point (C1/C2
// selection by clicking: see PointerAgent), whatever is drawn over it.
Agent* World::creatureAt(int x, int y) {
	for (auto p : zorder) {
		Agent* parent = p->getParent();
		if (!parent || parent == theHand || parent->family != 4 || !dynamic_cast<CreatureAgent*>(parent))
			continue;
		int ax = x - (int)parent->x, ay = y - (int)parent->y;
		if (ax >= p->x && ax <= p->x + (int)p->getWidth() && ay >= p->y && ay <= p->y + (int)p->getHeight())
			return parent;
	}
	return nullptr;
}

CompoundPart* World::partAt(unsigned int x, unsigned int y, bool obey_all_transparency, bool needs_mouseable, bool needs_clickable) {
	Agent* transagent = 0;
	if (!obey_all_transparency)
		transagent = agentAt(x, y, true, needs_mouseable);

	MetaRoom* m = world.map->metaRoomAt(x, y); // for wraparound checking

	// C1/C2 objects are hit by their box, as in the game; but first by what
	// is drawn there, so an object's clear corners do not hide a creature or
	// another object behind it (a playtester, 2026-12-04: "the transparent
	// pixels of this item when not in use cover up the norn and I can't
	// touch them. This has happened with the water fountains before too").
	// The box still counts where nothing is drawn under the pointer.
	// (developer aid: OPENC2E_CLICK_BOXES=1 hits by the box alone, as before,
	// for comparison: clickByBoxes)
	static const bool boxesOnly = devenv("OPENC2E_CLICK_BOXES") != nullptr;
	for (int pass = engine.version < 3 && !boxesOnly && !clickByBoxes ? 0 : 1; pass < 2; pass++)
	for (auto p : zorder) {
		if (p->getParent() == theHand)
			continue;

		int ax = (int)(x - p->getParent()->x);
		int ay = (int)(y - p->getParent()->y);

		// C1/C2 creatures by their drawn pictures, not their box (owner,
		// 2026-11-15: the hand's pet sign came and went): the box is the
		// creature's 50 px physics width, and a head facing out past it was
		// missed, the hand finding whatever was behind; its see-through
		// corners caught the hand where no creature is drawn
		if (engine.version <= 2)
			if (auto* sk = dynamic_cast<SkeletalCreature*>(p->getParent())) {
				float wx = (float)x;
				if (m && m->wraparound() && std::fabs(wx - sk->x) > m->width() / 2.0f)
					wx += wx < sk->x ? (float)m->width() : -(float)m->width();
				if (sk->partUnder(wx, (float)y) < 0)
					continue;
				if (needs_mouseable && !(p->getParent()->mouseable()))
					continue;
				if (needs_clickable && !(p->canClick()))
					continue;
				if (!obey_all_transparency && p->getParent() != transagent)
					continue;
				return p;
			}

		// we check the wrap too..
		if (!m || !m->wraparound() || p->x > ax + (int)m->width() || p->x + (int)p->getWidth() < ax + (int)m->width()) {
			if (p->x > ax)
				continue;
			if (p->x + (int)p->getWidth() < ax)
				continue;
		} else {
			// wrapped!
			ax += m->width();
		}

		if (p->y > ay)
			continue;
		if (p->y + (int)p->getHeight() < ay)
			continue;

		SpritePart* s = dynamic_cast<SpritePart*>(p);
		if (pass == 0 && (!s || s->transparentAt(ax - s->x, ay - s->y)))
			continue;
		if (s && s->isTransparent() && obey_all_transparency) {
			// transparent parts in C1/C2 are scenery
			// TODO: always true? you can't sekritly set parts to be transparent in C2?
			if (engine.version < 3 || s->transparentAt(ax - s->x, ay - s->y))
				continue;
		}

		if (needs_mouseable && !(p->getParent()->mouseable()))
			continue;

		if (needs_clickable && !(p->canClick()))
			continue;

		if (!obey_all_transparency)
			if (p->getParent() != transagent)
				continue;

		return p;
	}

	return 0;
}

void World::setUNID(Agent* whofor, int unid) {
	assert(whofor->shared_from_this() == unidmap[unid].lock() || unidmap[unid].expired());
	whofor->unid = unid;
	unidmap[unid] = whofor->shared_from_this();
}

int World::newUNID(Agent* whofor) {
	do {
		int unid = rand_int32(0, std::numeric_limits<int32_t>::max());
		if (unid && unidmap[unid].expired()) {
			setUNID(whofor, unid);
			return unid;
		}
	} while (1);
}

void World::freeUNID(int unid) {
	unidmap.erase(unid);
}

std::shared_ptr<Agent> World::lookupUNID(int unid) {
	if (unid == 0)
		return std::shared_ptr<Agent>();
	return unidmap[unid].lock();
}

// The drawing order (renders, bottom to top) and the clicking order (zorder,
// top to bottom) are sorted sets keyed on each part's plane as it is now. A
// plane can change without the part being put back in its place (a creature
// boarding a lift or cable car, or anything carried when its carrier's plane
// changes), and then the set is out of order: later insertions land in the
// wrong places, so a creature put back after being carried could be drawn
// behind the medicine cabinet (owner, 2026-12-03). Checked before drawing
// (one pass) and rebuilt when out of order.
// (2026-12-12, performance: the same answers as std::is_sorted with the
// sets' own comparisons, which asked each piece for its plane up to four
// times and cast both pieces of every pair; here each piece's plane is asked
// once and it is cast only when it shares its neighbour's plane. The check
// ran every frame and was about a tenth of the game's time.)
static bool planeBefore(unsigned int a, unsigned int b) {
	if (engine.bmprenderer)
		return (int)a < (int)b;
	if (engine.version < 3)
		return c2PlaneKey(a) < c2PlaneKey(b);
	return a < b;
}

static bool rendersInOrder(const std::multiset<renderable*, renderablezorder>& set) {
	auto it = set.begin();
	if (it == set.end())
		return true;
	const renderable* prev = *it;
	unsigned int prevZ = prev->getZOrder();
	const CompoundPart* prevPart = nullptr;
	bool prevCast = false;
	for (++it; it != set.end(); ++it) {
		const renderable* cur = *it;
		const unsigned int curZ = cur->getZOrder();
		// out of order where renderablezorder()(cur, prev)
		if (curZ == prevZ) {
			if (!prevCast)
				prevPart = dynamic_cast<const CompoundPart*>(prev);
			const CompoundPart* curPart = dynamic_cast<const CompoundPart*>(cur);
			if (prevPart && curPart && partzorder()(prevPart, curPart))
				return false;
			prevPart = curPart;
			prevCast = true;
		} else {
			if (planeBefore(curZ, prevZ))
				return false;
			prevCast = false;
		}
		prev = cur;
		prevZ = curZ;
	}
	return true;
}

static bool partsInOrder(const std::multiset<CompoundPart*, partzorder>& set) {
	auto it = set.begin();
	if (it == set.end())
		return true;
	const CompoundPart* prev = *it;
	if (engine.version < 3 && !engine.bmprenderer) { // (by each part's own plane)
		unsigned int prevZ = prev->getZOrder();
		for (++it; it != set.end(); ++it) {
			const CompoundPart* cur = *it;
			const unsigned int curZ = cur->getZOrder();
			if (curZ == prevZ ? partzorder()(cur, prev) : planeBefore(prevZ, curZ))
				return false;
			prev = cur;
			prevZ = curZ;
		}
		return true;
	}
	const Agent* prevParent = prev->getParent();
	unsigned int prevParentZ = prevParent->getZOrder();
	for (++it; it != set.end(); ++it) {
		const CompoundPart* cur = *it;
		const Agent* curParent = cur->getParent();
		const unsigned int curParentZ = curParent->getZOrder();
		// out of order where partzorder()(cur, prev)
		bool before;
		if (curParent == prevParent)
			before = cur->part_sequence_number > prev->part_sequence_number;
		else if (curParentZ == prevParentZ)
			before = cur->getZOrder() > prev->getZOrder();
		else
			before = planeBefore(prevParentZ, curParentZ);
		if (before)
			return false;
		prev = cur;
		prevParent = curParent;
		prevParentZ = curParentZ;
	}
	return true;
}

namespace {
struct AgentShortlist {
	unsigned long stamp = ~0ul;
	std::vector<Agent*> list;
};
} // namespace

static const std::vector<Agent*>& shortlist(AgentShortlist& s, bool (*keep)(const Agent&)) {
	if (s.stamp != world.agentsStamp) {
		s.stamp = world.agentsStamp;
		s.list.clear();
		for (auto& a : world.agents)
			if (a && keep(*a))
				s.list.push_back(a.get());
	} else if (static const bool check = devenv("OPENC2E_CHECK_SHORTLISTS") != nullptr; check) {
		// (developer aid: the list kept against a fresh one, each time)
		static unsigned long asked = 0, differ = 0;
		std::vector<Agent*> fresh;
		for (auto& a : world.agents)
			if (a && keep(*a))
				fresh.push_back(a.get());
		asked++;
		if (fresh != s.list)
			differ++;
		if (asked % 20000 == 0)
			fmt::print("* CHECK_SHORTLISTS {} kept lists used, {} differ\n", asked, differ);
	}
	return s.list;
}

const std::vector<Agent*>& World::creaturesNow() {
	static AgentShortlist s;
	return shortlist(s, [](const Agent& a) { return a.family == 4; });
}

const std::vector<Agent*>& World::genus25Now() {
	static AgentShortlist s;
	return shortlist(s, [](const Agent& a) { return a.genus == 25; });
}

// (Creature::chooseAgents walks this, not the list of shared pointers: a
// plain array is much quicker to walk, 2026-12-12)
const std::vector<Agent*>& World::agentsNow() {
	static AgentShortlist s;
	return shortlist(s, [](const Agent&) { return true; });
}

void World::keepRendersSorted() {
	const bool rendersOk = rendersInOrder(renders);
	const bool partsOk = partsInOrder(zorder);
	if (static const bool check = devenv("OPENC2E_CHECK_RENDER_ORDER") != nullptr; check) {
		// (developer aid: the old check beside the new, every frame)
		static unsigned long frames = 0, differ = 0;
		frames++;
		if (rendersOk != std::is_sorted(renders.begin(), renders.end(), renders.key_comp()) || partsOk != std::is_sorted(zorder.begin(), zorder.end(), zorder.key_comp()))
			differ++;
		if (frames % 1000 == 0)
			fmt::print("* CHECK_RENDER_ORDER {} frames, {} differ\n", frames, differ);
	}
	if (rendersOk && partsOk)
		return;
	static int told = 0;
	if (told < 5) {
		// which piece was out of its place, for tracking down what moved it
		auto name = [](renderable* r) {
			auto* p = dynamic_cast<CompoundPart*>(r);
			Agent* a = p ? p->getParent() : nullptr;
			return a ? fmt::format("{} {} {} plane {} (own {}{}{})", (int)a->family, (int)a->genus, a->species, r->getZOrder(), a->zorder,
						   a->carriedby ? ", carried" : "", a->invehicle ? ", in a vehicle" : "")
					 : fmt::format("plane {}", r->getZOrder());
		};
		std::string what = "parts list";
		if (!rendersOk)
			for (auto it = renders.begin(), nx = std::next(it); nx != renders.end(); ++it, ++nx)
				if (renders.key_comp()(*nx, *it)) {
					what = name(*it) + " before " + name(*nx);
					break;
				}
		fmt::print("* Drawing order was out of order (a plane changed without a re-sort): {}; sorted again\n", what);
		told++;
	}
	std::vector<renderable*> all(renders.begin(), renders.end());
	for (auto* r : all)
		r->zapZOrder();
	for (auto* r : all)
		r->addZOrder();
}

// The pieces of the world in their drawing order, kept between frames as a
// plain array with what drawing asks of each worked out once: a crowded world
// has thousands, few of them in view, and walking the set, asking each what it
// is, and checking the order took a third of the drawing time (performance,
// 2026-12-24). Made again when a piece is put in or taken out (rendersStamp).
// The order is checked as each tick is first drawn, and when a piece was put
// in or taken out: planes change in ticks. (Every tenth frame besides, for
// what a menu or a kit changes while the game is paused.)
namespace {
struct Piece {
	renderable* r;
	CompoundPart* part;
	Agent* owner;
	SpritePart* plain; // draws its picture and nothing else
	bool bubble;
};
struct Pieces {
	std::vector<Piece> list;
	size_t floodAt = 0; // the first at or over the floods' plane
	unsigned long stamp = ~0ul;
	unsigned int tick = ~0u, frames = 0;
	int drawing = 0; // (a picture within the picture: a camera's part draws the world too)
};
} // namespace

static Pieces& piecesNow() {
	static Pieces P;
	if (P.drawing > 0)
		return P;
	if (P.stamp == world.rendersStamp && P.tick == world.tickcount && ++P.frames < 10) {
		// (developer aid: frames whose order was not checked, and was wrong)
		if (static const bool check = devenv("OPENC2E_CHECK_RENDER_ORDER") != nullptr; check) {
			static unsigned long frames = 0, wrong = 0;
			frames++;
			wrong += !rendersInOrder(world.renders) || !partsInOrder(world.zorder);
			if (frames % 1000 == 0)
				fmt::print("* CHECK_RENDER_ORDER {} frames not checked, {} out of order\n", frames, wrong);
		}
		return P;
	}
	world.keepRendersSorted();
	P.frames = 0;
	P.tick = world.tickcount;
	if (P.stamp != world.rendersStamp) {
		P.stamp = world.rendersStamp;
		P.list.clear();
		P.list.reserve(world.renders.size());
		for (renderable* r : world.renders) {
			auto* p = dynamic_cast<CompoundPart*>(r);
			Agent* a = p ? p->getParent() : nullptr;
			const bool plain = a && (typeid(*p) == typeid(DullPart) || typeid(*p) == typeid(ButtonPart));
			P.list.push_back({r, p, a, plain ? static_cast<SpritePart*>(p) : nullptr, a && typeid(*a) == typeid(Bubble)});
		}
	}
	P.floodAt = 0;
	while (P.floodAt < P.list.size() && P.list[P.floodAt].r->getZOrder() < Weather::FLOOD_PLANE)
		P.floodAt++;
	return P;
}

void World::drawWorld(Camera* cam, RenderTarget* surface, bool skip_hand, Agent* only_creature, bool bare, Agent* skip_agent, Agent* skip_bubbles_of, unsigned int photo_extras) {
	Starfreckle::beginDraw(); // (starfreckle's lights are noted afresh as the creatures are drawn)
	assert(surface);
	surface->renderClear();

	MetaRoom* m = cam->getMetaRoom();
	if (!m) {
		// Whoops - the room we're in vanished, or maybe we were never in one?
		// Try to get a new one ...
		m = map->getFallbackMetaroom();
		if (!m)
			throw Exception("drawWorld() couldn't find any metarooms");
		cam->goToMetaRoom(m->id);
	}
	if (selectedcreature && selectedcreature->carriedby && selectedcreature->carriedby.get() == (Agent*)hand())
		haloOverHead();
	int adjustx = cam->getX();
	int adjusty = cam->getY();
	// TODO: current backgrounds is per camera (supposedly?)
	std::shared_ptr<creaturesImage> bkgd = m->getCurrentBackground();

	// TODO: work out what c2e does when it doesn't have a background..
	if (!bkgd)
		return;

	assert(bkgd->numframes() > 0);

	// draw the background
	// TODO: clear the rendertarget background to black
	const int destx = m->x() - adjustx;
	const int desty = m->y() - adjusty;
	g_effects.drawing = only_creature ? 0 : 1; // (its leaves may be turning: PictureEffects.h)
	surface->renderCreaturesImage(bkgd, 0, destx, desty);
	if (m->wraparound()) {
		// if we're on the second pass, render to the *right* of the normal area
		surface->renderCreaturesImage(bkgd, 0, destx + m->width(), desty);
	}
	g_effects.drawing = 0;
	// and the picture under the map, when it has one (C1Layer.h)
	if (auto below = m->belowBackground()) {
		surface->renderCreaturesImage(below, 0, destx, desty + (int)m->height());
		if (m->wraparound())
			surface->renderCreaturesImage(below, 0, destx + m->width(), desty + (int)m->height());
		if (auto seam = m->seam()) {
			surface->renderCreaturesImage(seam, 0, destx, desty + m->seamY());
			if (m->wraparound())
				surface->renderCreaturesImage(seam, 0, destx + m->width(), desty + m->seamY());
		}
	}
	// the light through the day (C2): a filter over everything in the world
	// but the hand and speech bubbles, drawn just before the first of those
	// (not in a creature's photo)
	bool lit = only_creature != nullptr;

	// vehicles and their riders glide between ticks: draw them back along
	// this tick's move, by the part of the tick not yet elapsed (not for
	// jumps)
	const float glide = 1.0f - engine.tickFraction();
	const bool smooth = SkeletalCreature::smoothMovement();
	// how far back an agent is drawn as a whole: a creature a script carries
	// along, a vehicle and what rides in it
	auto ownGlide = [&](Agent* a, int& gx, int& gy) {
		gx = gy = 0;
		if (!a || glide <= 0)
			return;
		// a creature carried along by a script (the stream under the cave
		// lift's dock moves it a few px every tick) glides too, rather than
		// jumping ten times a second (owner, 2026-11-14: "really jerky")
		if (auto* sc = dynamic_cast<SkeletalCreature*>(a); sc && !a->invehicle && !a->carriedby && sc->scriptMoveTick() > 0 &&
															 world.tickcount - sc->scriptMoveTick() <= 1) {
			float dx = sc->x - sc->tickstartx, dy = sc->y - sc->tickstarty;
			if (std::fabs(dx) > 64 || std::fabs(dy) > 64)
				return;
			const float g = std::clamp(1.0f - SkeletalCreature::drawnTickFraction(), 0.0f, 1.0f);
			gx = -(int)std::lround(dx * g);
			gy = -(int)std::lround(dy * g);
			return;
		}
		Vehicle* v = dynamic_cast<Vehicle*>(a->invehicle ? a->invehicle.get() : a);
		if (!v)
			return;
		float dx = v->x - v->tickstartx, dy = v->y - v->tickstarty;
		if (std::fabs(dx) > 64 || std::fabs(dy) > 64)
			return;
		gx = -(int)std::lround(dx * glide);
		gy = -(int)std::lround(dy * glide);
	};
	auto glideOffset = [&](Agent* a, int& gx, int& gy) {
		gx = gy = 0;
		if (!a)
			return;
		if (Yoyo::dangling(a)) {
			Yoyo::glide(a, glide, gx, gy);
			return;
		}
		// what a creature drawn between poses (SmoothMovement.cpp) carries,
		// its speech, and the selected one's halo (2 1 3), go with it
		Agent* with = a->carriedby ? a->carriedby.get() : a->floatingagent ? a->floatingagent.get() :
					  a->family == 2 && a->genus == 1 && a->species == 3 ? selectedcreature.get() : nullptr;
		// (up with it in a hop, Hops.cpp; not its speech, to be read)
		int hopUp = 0;
		if (with && (a->carriedby || !a->floatingagent))
			if (auto* sc = dynamic_cast<SkeletalCreature*>(with))
				hopUp = (int)std::lround(sc->hopLift());
		gy = -hopUp;
		if (smooth && with) {
			float dx, dy;
			auto* sc = dynamic_cast<SkeletalCreature*>(with);
			// (a swimmer is drawn gliding as a whole: Swimming.cpp)
			if (int sx, sy; sc && sc->swimGlide(sx, sy)) {
				gx = sx, gy = sy;
				return;
			}
			const int what = a->carriedby ? 0 : a->floatingagent ? 1 : 2;
			if (sc && (what == 0 ? sc->drawnCarryShift(dx, dy) : what == 1 ? sc->drawnShift(dx, dy) : sc->drawnHeadShift(dx, dy))) {
				gx = (int)std::lround(dx);
				gy = (int)std::lround(dy) - hopUp;
			}
		}
		// and with the glide of what carries it, or what it floats on, as a
		// whole: a creature riding a lift or a boat, or carried along by a
		// script, was drawn back along the move while what it held stayed
		// ahead of it, up to a whole tick's move (the sea pads' throw moves
		// one up to 40 px a tick; a playtester: "toys ... can be seen moving
		// a fair distance away from the creature that is carrying it")
		int ox, oy;
		ownGlide(with ? with : a, ox, oy);
		// developer aid: OPENC2E_WATCH_HELD_DRAWN=N prints a carried object
		// drawn more than N px from where its carrier's hand is drawn (the
		// carrier's glide as a whole left out, as before 2026-12-18)
		if (static const int heldDrawn = devenv("OPENC2E_WATCH_HELD_DRAWN") ? atoi(devenv("OPENC2E_WATCH_HELD_DRAWN")) : 0; heldDrawn > 0 && a->carriedby && std::hypot(ox, oy) > heldDrawn) {
			static unsigned int lastTick = 0, said = 0;
			if (world.tickcount != lastTick || said < 1) {
				said = world.tickcount != lastTick ? 0 : said + 1;
				lastTick = world.tickcount;
				fmt::print("* HELD DRAWN t{} {} {} {} by {} {} {}: carrier glides {},{} as a whole\n", world.tickcount, (int)a->family, (int)a->genus, a->species,
					(int)a->carriedby->family, (int)a->carriedby->genus, a->carriedby->species, ox, oy);
			}
		}
		static const bool oldHeldGlide = devenv("OPENC2E_OLD_HELD_GLIDE") != nullptr; // (to compare)
		if (with && oldHeldGlide)
			return;
		gx += ox;
		gy += oy;
	};

	// the passes over a world whose ends join: where the objects are, and a
	// world's width to the right and to the left, when the view comes near
	// enough to that end to show any of them (objects may reach past the ends;
	// each pass used to be made for every object, every frame: 2026-11-21)
	const int seamReach = 2000;
	const bool passRight = m->wraparound() && (int)m->width() - (adjustx - (int)m->x()) < surface->getWidth() + seamReach;
	const bool passLeft = m->wraparound() && adjustx - (int)m->x() < seamReach;

	// the weather: in the window's view, and in a photo that asks for it
	// (Caitlin, 2026-12-21: "taking a photo does not include weather"), as it
	// is at that moment, the window's own rain and clouds left as they were
	const bool photoWeather = only_creature && !bare && (photo_extras & PHOTO_WEATHER);
	const bool weather = photoWeather || (!only_creature && cam == engine.camera.get());
	bool weatherDue = photoWeather; // (a photo's, still to be drawn)
	std::optional<Weather::InPhoto> inPhoto;
	if (photoWeather)
		inPhoto.emplace();
	if (weather)
		Weather::drawRainbowBehind(surface, m, adjustx, adjusty);

	// render all the agents
	Pieces& pieces = piecesNow();
	struct Drawing {
		int& n;
		explicit Drawing(int& c)
			: n(c) { n++; }
		~Drawing() { n--; }
	};
	std::optional<Drawing> drawingPieces(std::in_place, pieces.drawing);
	// Whether none of a plain piece shows, wherever the glide puts it (64 px
	// at most: ownGlide): the backend's own test, before the rest is worked
	// out. What moves with a creature, or is drawn stretched, is not judged.
	const int viewW = (int)surface->getWidth(), viewH = (int)surface->getHeight(), worldW = (int)m->width();
	auto outOfView = [&](const Piece& q) {
		const Agent* a = q.owner;
		if (a->displaycore || a->strc || a->scle != 1.0f || a->carriedby || a->floatingagent || (a->family == 2 && a->genus == 1 && a->species == 3))
			return false;
		constexpr int REACH = 72;
		const int x0 = (int)a->x + q.part->x - adjustx - REACH, y0 = (int)a->y + q.part->y - adjusty - REACH;
		if (y0 >= viewH)
			return true;
		const unsigned int f = q.plain->getCurrentSprite();
		const creaturesImage* picture = q.plain->getSprite().get();
		if (!picture || f >= picture->numframes())
			return false;
		if (y0 + (int)picture->height(f) + 2 * REACH <= 0)
			return true;
		const int x1 = x0 + (int)picture->width(f) + 2 * REACH;
		auto across = [&](int shift) { return x0 + shift < viewW && x1 + shift > 0; };
		return !across(0) && !(passRight && across(worldW)) && !(passLeft && across(-worldW));
	};
	bool floods = !weather; // (drawn, or not to be)
	// Nothing in the world is drawn below the foot of its picture, seen when
	// zoomed out far enough: the earth in front of the stream under the
	// waterwheel, made longer than the map (water-pocket.cos), hung there on
	// its own, cut off at both ends (a playtester, 2026-12-29). (The hand and
	// speech bubbles, over the light, are; with Old Albia open the map goes
	// on.)
	const int foot = desty + (int)m->height();
	bool footed = engine.version == 2 && !m->belowBackground() && foot > 0 && foot < surface->getHeight();
	// The world first, then what is over its light and weather: speech
	// bubbles and the hand. In one pass, by plane, the night was laid on at
	// the first bubble (plane 9995), and what the hand held (100 under the
	// hand's own plane) after it: whenever anyone anywhere spoke, a fruit in
	// the hand flashed as bright as by day (a playtester, 2026-12-29: "for
	// half a second when you pick these fruit they change colour").
	const size_t count = pieces.list.size();
	for (size_t step = 0; step < count * 2; step++) {
		const size_t at = step % count;
		const Piece& piece = pieces.list[at];
		renderable* render = piece.r;
		Agent* const owner = piece.owner;
		const bool front = owner && (piece.bubble || owner == (Agent*)theHand); // (over the light and the weather)
		if (!floods && at == pieces.floodAt) {
			Weather::drawFloodLayer(surface, m, adjustx, adjusty);
			floods = true;
		}
		if (front != (step >= count))
			continue;
		if (front && footed) {
			surface->setClip(Rect2f{});
			footed = false;
		}
		if (weatherDue) { // (in front of everything but speech bubbles, as in the window)
			if (front) {
				Weather::draw(surface, m, adjustx, adjusty);
				weatherDue = false;
			}
		}
		if (!lit) {
			if (front) {
				if (!only_creature)
					Spray::draw(surface, adjustx, adjusty, m->wraparound() ? (int)m->width() : 0, engine.tickFraction());
				if (!only_creature && cam == engine.camera.get())
					Weather::draw(surface, m, adjustx, adjusty);
				SkyTint::draw(surface, m, destx, desty);
				if (weather)
					Weather::drawStrikeLight(surface, m, adjustx, adjusty);
				Thoughts::draw(surface, adjustx, adjusty, m->wraparound() ? (int)m->width() : 0, skip_bubbles_of);
				lit = true;
			}
		}
		// (nothing of an object not visible is drawn: CompoundPart::render)
		if (owner && (!owner->visible || (piece.plain && outOfView(piece))))
			continue;
		if (skip_hand || only_creature || skip_agent || skip_bubbles_of) {
			if (skip_hand && owner && owner == (Agent*)world.hand())
				continue;
			// (the Creature's View: the creature does not see itself, nor its
			// own speech bubbles, which float on it; owner, 2026-11-17; each
			// can be shown, in Preferences, 2026-11-25)
			if (skip_agent && owner == skip_agent)
				continue;
			if (skip_bubbles_of && owner && dynamic_cast<Bubble*>(owner) && owner->floatingagent.get() == skip_bubbles_of)
				continue;
			if (bare && only_creature && owner != only_creature)
				continue;
			// a photo (only_creature): no speech bubbles either (owner,
			// 2026-11-11), unless the photo asks for them: its creature's,
			// and the others' too when they are in it (2026-12-01)
			if (only_creature && owner && dynamic_cast<Bubble*>(owner) &&
				!((photo_extras & PHOTO_SPEECH) && (owner->floatingagent.get() == only_creature || ((photo_extras & PHOTO_OTHERS) && dynamic_cast<CreatureAgent*>(owner->floatingagent.get())))))
				continue;
			if (only_creature && owner && owner != only_creature && !(photo_extras & PHOTO_OTHERS)) {
				auto isOther = [&](Agent* x) { return x && x != only_creature && dynamic_cast<CreatureAgent*>(x); };
				if (isOther(owner) || isOther(owner->carriedby.get()))
					continue;
			}
			// and no objects, unless asked for: the creature on the room's
			// background, with what it holds (and what the others hold,
			// when they are in it; owner, 2026-12-01)
			if (only_creature && !bare && owner && owner != only_creature && !(photo_extras & PHOTO_OBJECTS) && !dynamic_cast<Bubble*>(owner) &&
				!dynamic_cast<CreatureAgent*>(owner)) {
				Agent* holder = owner->carriedby.get();
				if (!(holder == only_creature || ((photo_extras & PHOTO_OTHERS) && dynamic_cast<CreatureAgent*>(holder))))
					continue;
			}
		}
		if (render->showOnRemoteCameras() || cam == engine.camera.get()) {
			// three-pass for wraparound rooms, the third since agents often straddle the boundary
			// TODO: same as above with background rendering
			int gx, gy;
			glideOffset(owner, gx, gy);
			const int newx = -adjustx + gx, newy = -adjusty + gy;
			if (footed) // (each time: a creature in water sets and clears its own)
				surface->setClip(Rect2f(0, 0, (float)surface->getWidth(), (float)foot));
			PictureEffects::drawing(only_creature || front ? nullptr : owner);
			render->render(surface, newx, newy);
			if (passRight)
				render->render(surface, newx + (int)m->width(), newy);
			if (passLeft)
				render->render(surface, newx - (int)m->width(), newy);
			PictureEffects::drawing(nullptr);
		}
	}
	drawingPieces.reset();
	if (footed)
		surface->setClip(Rect2f{});
	if (!lit) {
		if (!only_creature)
			Spray::draw(surface, adjustx, adjusty, m->wraparound() ? (int)m->width() : 0, engine.tickFraction());
		if (!only_creature && cam == engine.camera.get())
			Weather::draw(surface, m, adjustx, adjusty);
		SkyTint::draw(surface, m, destx, desty);
		if (weather)
			Weather::drawStrikeLight(surface, m, adjustx, adjusty);
		if (!only_creature) // (not in a photo)
			Thoughts::draw(surface, adjustx, adjusty, m->wraparound() ? (int)m->width() : 0, skip_bubbles_of);
	}
	if (weatherDue)
		Weather::draw(surface, m, adjustx, adjusty);
	inPhoto.reset();
	if (only_creature && !bare && (photo_extras & PHOTO_THOUGHTS))
		Thoughts::drawInPhoto(surface, adjustx, adjusty, m->wraparound() ? (int)m->width() : 0, (photo_extras & PHOTO_OTHERS) ? nullptr : only_creature);

	if (!skip_hand && !only_creature)
		Yoyo::drawString(surface, adjustx, adjusty, m->wraparound() ? (int)m->width() : 0, glide);

	// render port connection lines. TODO: these should be rendered as some kind
	// of renderable, not directly like this.
	for (const auto& a : world.agents) {
		if (!a || a->outports.empty())
			continue;
		for (std::map<unsigned int, std::shared_ptr<OutputPort> >::iterator p = a->outports.begin();
			 p != a->outports.end(); p++) {
			for (PortConnectionList::iterator c = p->second->dests.begin(); c != p->second->dests.end(); c++) {
				if (!c->first)
					continue;
				InputPort* target = c->first->inports[c->second].get();
				surface->renderLine(a->x + p->second->x - adjustx, a->y + p->second->y - adjusty,
					c->first->x + target->x - adjustx, c->first->y + target->y - adjusty, Color{0, 0xff, 0, 0xff});
			}
		}
	}

	// the rooms layer (Preferences > Display): in the window's view alone, not
	// in photos or what a creature sees
	if (showrooms && !only_creature && cam == engine.camera.get()) {
		std::shared_ptr<Room> room_under_hand = map->roomAt(hand()->x, hand()->y);
		// (in color-blind mode, Cues.h's; `k` as Cues::room has it)
		auto shade = [](int k, Color c) {
			const ImU32 u = Openc2eImgui::Cues::room(k, IM_COL32(c.r, c.g, c.b, c.a));
			return Color{(uint8_t)(u >> IM_COL32_R_SHIFT), (uint8_t)(u >> IM_COL32_G_SHIFT), (uint8_t)(u >> IM_COL32_B_SHIFT), (uint8_t)(u >> IM_COL32_A_SHIFT)};
		};
		auto draw_room = [&](const auto& r, Color color) {
			// rooms don't wrap over the boundary, so just draw twice
			r->renderBorders(surface, adjustx, adjusty, color);
			if (m->wraparound()) {
				r->renderBorders(surface, adjustx - m->width(), adjusty, color);
			}
		};
		for (const auto& r : cam->getMetaRoom()->rooms) {
			if (!room_under_hand || (r != room_under_hand && !map->hasDoor(room_under_hand, r))) {
				draw_room(r, shade(2, Color{0xff, 0xff, 0, 0xcc}));
			}
		}
		if (room_under_hand) {
			for (const auto& door : room_under_hand->getDoors()) {
				draw_room(door.first, shade(1, Color{0, 0xff, 0xff, 0xcc}));
			}
			draw_room(room_under_hand, shade(0, Color{0xff, 0, 0xff, 0xcc}));
		}
	}

	// View > Scents (openc2e addition, owner's idea in pheromones-design.md,
	// 2026-11-15): each room in view tinted by how much of the chosen scent
	// it holds, faint to strong, so trails can be watched forming. Filled
	// with vertical lines (the renderer draws lines only); a scent runs 0-1.
	// (one past the last channel is food smell, World::tickFoodScent)
	if (showScent >= 0 && showScent <= Pheromones::channelCount()) {
		static const Color palette[6] = {{255, 80, 200, 0}, {80, 200, 255, 0}, {255, 180, 40, 0}, {120, 255, 120, 0}, {200, 120, 255, 0}, {255, 90, 90, 0}};
		const bool food = showScent == Pheromones::channelCount();
		Color base = food ? Color{150, 230, 60, 0} : palette[showScent % 6];
		auto levelOf = [&](const Room& r) { return food ? r.foodscent : (size_t)showScent < r.scent.size() ? r.scent[showScent] : 0.0f; };
		float vx0 = cam->getX(), vx1 = vx0 + cam->getWidth(), vy0 = cam->getY(), vy1 = vy0 + cam->getHeight();
		// scaled to the strongest room in view, so the way toward a source
		// shows wherever the scent has spread (a scent everywhere tinted
		// everything alike); rooms under a tenth of that are left clear
		MetaRoom* mr = cam->getMetaRoom();
		float peak = 0.0f;
		for (const auto& r : mr->rooms)
			if (r->x_right >= vx0 - mr->width() && r->x_left <= vx1 + mr->width() &&
				std::max(r->y_left_floor, r->y_right_floor) >= vy0 && std::min(r->y_left_ceiling, r->y_right_ceiling) <= vy1)
				peak = std::max(peak, levelOf(*r));
		auto fill = [&](const std::shared_ptr<Room>& r, float shift) {
			float level = levelOf(*r);
			if (peak < 0.005f || level < 0.1f * peak)
				return;
			float l = std::clamp(level / peak, 0.0f, 1.0f);
			Color c = base;
			c.a = (uint8_t)(30 + 140 * std::sqrt(l));
			float x0 = std::max((float)r->x_left + shift, vx0), x1 = std::min((float)r->x_right + shift, vx1);
			if (x1 <= x0 || std::min(r->y_left_ceiling, r->y_right_ceiling) > vy1 || std::max(r->y_left_floor, r->y_right_floor) < vy0)
				return;
			float w = std::max(1.0f, (float)r->x_right - (float)r->x_left);
			for (float x = std::floor(x0); x <= x1; x += 1) {
				float t = (x - shift - r->x_left) / w;
				float top = r->y_left_ceiling + (r->y_right_ceiling - (float)r->y_left_ceiling) * t;
				float bottom = r->y_left_floor + (r->y_right_floor - (float)r->y_left_floor) * t;
				surface->renderLine(x - adjustx, top - adjusty, x - adjustx, bottom - adjusty, c);
			}
		};
		MetaRoom* m = cam->getMetaRoom();
		for (const auto& r : m->rooms) {
			fill(r, 0);
			if (m->wraparound()) {
				fill(r, -(float)m->width());
				fill(r, (float)m->width());
			}
		}
	}

	if (hand()->holdingWire) {
		if (!hand()->wireOriginAgent) {
			hand()->holdingWire = 0;
		} else {
			int x, y;
			if (hand()->holdingWire == 1) {
				// holding from outport
				OutputPort* out = hand()->wireOriginAgent->outports[hand()->wireOriginID].get();
				x = out->x;
				y = out->y;
			} else {
				// holding from inport
				InputPort* in = hand()->wireOriginAgent->inports[hand()->wireOriginID].get();
				x = in->x;
				y = in->y;
			}
			surface->renderLine(x + hand()->wireOriginAgent->x - adjustx,
				y + hand()->wireOriginAgent->y - adjusty, hand()->x - adjustx, hand()->y - adjusty, Color{0, 0xff, 0, 0xff});
		}
	}
}

void World::executeInitScript(fs::path x) {
	assert(fs::exists(x));
	assert(!fs::is_directory(x));

	FileReader s(x);
	//fmt::print("executing script {}\n", x);
	//fflush(stdout); fflush(stderr);
	try {
		caosScript script(engine.gametype, x);
		script.parse(s);
		caosVM vm(0);
		script.installScripts();
		vm.runEntirely(script.installer);
	} catch (Exception& e) {
		fmt::print(stderr, "exec of \"{}\" failed due to exception {}\n", fs::path(x).filename().string(), e.prettyPrint());
	}
	fflush(stdout);
	fflush(stderr);
}

// a script held in memory (a built-in world addition; Additions.h)
void World::executeInitScriptText(const std::string& name, const std::string& text) {
	try {
		caosScript script(engine.gametype, name);
		script.parse(text);
		caosVM vm(0);
		script.installScripts();
		vm.runEntirely(script.installer);
	} catch (Exception& e) {
		fmt::print(stderr, "exec of \"{}\" failed due to exception {}\n", name, e.prettyPrint());
	}
	fflush(stdout);
	fflush(stderr);
}

void World::executeBootstrap(fs::path p) {
	if (!fs::is_directory(p)) {
		executeInitScript(p);
		return;
	}

	std::vector<fs::path> scripts;

	fs::directory_iterator fsend;
	for (fs::directory_iterator d(p); d != fsend; ++d) {
		if ((!fs::is_directory(*d)) && (d->path().extension().string() == ".cos"))
			scripts.push_back(*d);
	}

	std::sort(scripts.begin(), scripts.end());
	for (auto s : scripts) {
		executeInitScript(s);
	}
}

void World::executeBootstrap(bool switcher) {
	if (engine.version < 3) {
		// read from Eden.sfc

		if (data_directories.size() == 0)
			throw Exception("C1/2 can't run without data directories!");

		auto edenpath = findMainDirectoryFile("Eden.sfc");
		if (fs::exists(edenpath) && !fs::is_directory(edenpath)) {
			SFCFile sfc;
			FileReader f(edenpath);
			sfc.read(&f);
			sfc.copyToWorld();
			return;
		} else
			throw Exception("couldn't find file Eden.sfc, required for C1/2");
	}

	// TODO: this code is possibly wrong with multiple bootstrap directories
	std::multimap<std::string, fs::path> bootstraps;

	if (switcher) {
		executeBootstrap(getWorldSwitcherBootstrapDirectory());
	} else {
		if (engine.version == 3) {
			if (!catalogue.hasTag("patch_level")) {
				// TODO: This is a hack for DS, basically. Not sure if it works properly. - fuzzie
				engine.eame_variables["engine_no_auxiliary_bootstrap_1"] = caosValue(1);
			}
		}

		for (auto d : getBootstrapDirectories()) {
			fmt::print("* Executing scripts from: {}\n", d.string());
			executeBootstrap(d);
		}
	}
}

void World::initCatalogue() {
	auto dirs = getCatalogueDirectories();
	for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
		if (fs::exists(*it) && fs::is_directory(*it))
			catalogue.initFrom(*it, engine.language);
	}
}

void World::selectCreature(std::shared_ptr<Agent> a) {
	if (a) {
		CreatureAgent* c = dynamic_cast<CreatureAgent*>(a.get());
		THROW_IFNOT(c);
	}

	if (selectedcreature != a) {
		for (auto& agent : world.agents) {
			if (!agent)
				continue;
			agent->queueScript(120, 0, caosValue(a), caosValue(selectedcreature)); // selected creature changed
		}

		selectedcreature = a;
	}
}

std::shared_ptr<genomeFile> World::loadGenome(const std::string& moniker) {
	std::vector<fs::path> possibles = findGeneticsFiles(moniker + ".gen");
	if (possibles.empty())
		return std::shared_ptr<genomeFile>();
	auto filename = rand_choice(possibles);
	// a genome the player installed (in the user data folder) takes the place
	// of the game's own of the same name: the imported Frog Norn pack's
	// frog.gen replaces C2's (owner, 2026-11-10); before, either was chosen
	// at random each time
	const std::string user = getUserDataDir().lexically_normal().string();
	for (auto& f : possibles)
		if (f.lexically_normal().string().rfind(user, 0) == 0) {
			filename = f;
			break;
		}

	std::shared_ptr<genomeFile> p(new genomeFile());
	FileReader gfile(filename);
	gfile >> *(p.get());

	return p;
}

void World::newMoniker(std::shared_ptr<genomeFile> g, std::string genefile, AgentRef agent) {
	std::string d = history->newMoniker(g);
	world.history->getMoniker(d).addEvent(2, "", genefile);
	world.history->getMoniker(d).moveToAgent(agent);
}

std::string World::generateMoniker(std::string basename) {
	if (engine.version < 3) {
		/* old-style monikers are four characters in a format like 9GVC */
		unsigned int n = rand_uint32(1, 9);
		std::string moniker = std::to_string(n);
		for (unsigned int i = 0; i < 3; i++) {
			unsigned int n = rand_uint32(0, 25);
			moniker += fmt::format("{:c}", (char)('A' + n));
		}
		return moniker;
	}

	// TODO: is there a better way to handle this? incoming basename is from catalogue files..
	if (basename.size() != 4) {
		fmt::print("World::generateMoniker got passed '{}' as a basename which isn't 4 characters, so ignoring it\n", basename);
		basename = "xxxx";
	}

	std::string x = basename;
	for (unsigned int i = 0; i < 4; i++) {
		unsigned int n = rand_uint32(0, 0xfffff);
		x = x + "-" + fmt::format("{:05x}", n);
	}

	return x;
}

int World::findCategory(unsigned char family, unsigned char genus, unsigned short species) {
	if (engine.version < 3) {
		// Zeetures's steam sauna (additions/sauna.cos: the sphere's parts,
		// 2 3 280-299, and its valve, 2 8 201) is a machine, not "nature"
		// and a "dispensor" (Caitlin, playtesting, 2026-12-13; owner: "sounds
		// good"). The mind takes a machine as it does a dispenser (pressed).
		if (family == 2 && ((genus == 3 && species >= 280 && species <= 299) || (genus == 8 && species == 201)))
			return 35; // (3 9 0: "machine")
		// The Shee statue on its throne (owner and Caitlin, 2026-12-14): its
		// body, 2 19 8 (additions/throne-statue.cos), is a thing creatures
		// see and go to, of the kind C2 leaves unused and its word "Shee"
		// (Language::SHEE_KIND); its eyes and lit hands, 2 19 6 and 2 19 7,
		// were "badcritters" in C2 and are now only parts of it
		if (family == 2 && genus == 19 && species == 8)
			return 34; // (Language::SHEE_KIND)
		if (family == 2 && genus == 19 && (species == 6 || species == 7))
			return -1;
		if (family == 2 && genus == 1 && species == 1)
			return genus; // 2 1 1 (hand) -> 1
		if (family == 2 && genus > 1 && genus < 26)
			return genus; // 2 2 0 to 2 25 0 -> 2 to 25
		if (family == 3 && genus < 10)
			return genus + 25; // 3 1 0 to 3 9 0 -> 26 to 35
		if (family == 4 && genus < 5)
			return genus + 35; // 4 1 0 to 4 4 0 -> 36 to 39

		return -1;
	}

	if (!catalogue.hasTag("Agent Classifiers"))
		return -1;

	const std::vector<std::string>& t = catalogue.getTag("Agent Classifiers");

	for (unsigned int i = 0; i < t.size(); i++) {
		std::string buffer = fmt::format("{} {} {}", (int)family, (int)genus, (int)species);
		if (t[i] == buffer)
			return i;
		buffer = fmt::format("{} {} 0", (int)family, (int)genus);
		if (t[i] == buffer)
			return i;
		buffer = fmt::format("{} 0 0", (int)family);
		if (t[i] == buffer)
			return i;
		// leave it here: 0 0 0 would be silly to have in Agent Classifiers.
	}

	return -1;
}

/* vim: set noet: */

// Food scent (an addition to C2, owner's idea): a room with edible objects
// smells at least as strong as the most edible of them (AgentHelpers'
// edibleScent, read from eat scripts; 0-1). Every 5 ticks the smell spreads to
// neighbouring rooms through doors, in proportion to how open each door is
// (permeability / 255; walls pass nothing), and slowly fades. Creatures can
// follow it toward food out of sight.
// C2 room temperatures, about once a second (every 10 ticks).
// Heat spreading is decoded from the real game (2026-11-08: a room raised to
// 255 lost 1/8 of its gap to each fully open neighbour per step, about once a
// second, total heat conserved): each door passes perm/255 * 1/8 of the
// temperature difference. Heat sources are our own design (C2's barely act:
// a cooled volcano room did not recover in minutes, and its +10 "desert" rooms
// were cooler than the incubator): a room with a heat source is pulled toward
// a climate target, 105 (the incubator area, comfortable) shifted by 30 *
// sqrt(|source|) in the source's direction, so the volcano (+120) is very hot,
// the desert (+10) hot (~200), the sea (-10, -120) cold; every room relaxes
// slowly toward 105, or the heat sources would slowly heat the whole world.
// Changes made by scripts (rain cools, lightning warms) are taken up and then
// spread and settle. Temperatures stay within 0-255.
void World::tickClimate() {
	static unsigned int counter = 0;
	if (++counter % 10 != 0 || !map)
		return;
	const float spread = 1.0f / 8.0f, sourcePull = 0.5f, usual = 105.0f, ambientPull = 0.03f;
	const float ambient = usual + Climate::degrees(); // (a warm or a cold age: Climate.h)
	const auto& rooms = map->getRooms();
	for (auto& r : rooms)
		if (r->tempf < 0.0f || (int)std::lround(r->tempf) != r->temp)
			r->tempf = (float)std::clamp(r->temp, 0, 255); // first step, or a script changed it
	// (a room's doorways together pass at most this share of its difference
	// in a step, less where a heat source also pulls: Room::spreadLimit)
	auto cap = [&](const Room& x) { return 0.9f - 0.5f * (ambientPull + (x.hsrc != 0 ? sourcePull : 0.0f)); };
	std::vector<float> next(rooms.size());
	for (size_t i = 0; i < rooms.size(); i++) {
		Room& r = *rooms[i];
		float t = r.tempf;
		for (auto& [n, door] : r.getDoors()) {
			if (!n || door.perm <= 0 || n.get() == &r)
				continue;
			t += spread * Room::spreadLimit(r, cap(r), *n, cap(*n), spread) * (std::min(door.perm, 255) / 255.0f) * (n->tempf - r.tempf);
		}
		if (r.hsrc != 0) {
			float target = ambient + (r.hsrc > 0 ? 30.0f : -30.0f) * std::sqrt((float)std::abs(r.hsrc));
			t += sourcePull * (std::clamp(target, 0.0f, 255.0f) - r.tempf);
		}
		t += ambientPull * (ambient - r.tempf);
		// the weather (WeatherCreatures.cpp): snow chills the rooms under the
		// open sky, a heatwave heats them, rain and fog cool them a little
		if (float target, pull; Weather::climatePull(&r, target, pull))
			t += std::min(1.0f, pull) * (target - r.tempf);
		next[i] = Weather::keepsItsClimate(&r) ? usual : std::clamp(t, 0.0f, 255.0f);
	}
	for (size_t i = 0; i < rooms.size(); i++) {
		rooms[i]->tempf = next[i];
		rooms[i]->temp = (int)std::lround(next[i]);
	}
}

// C2 air pressure and wind (owner, 2026-11-21, from the creatures.wiki survey:
// rooms kept the world file's pressure and wind for good, so the storms'
// "addv pres 100", the evaporators' and clouds' pressure sources (PSRC, set
// like thermostats: "doif pres gt 80 setv psrc -60") did nothing, and the
// clouds, which steer by WNDX/WNDY, always met the same wind). Every 10 ticks,
// each doorway passes perm/255 * 1/32 of the pressure difference; a pressure
// source adds PSRC/20 a step (the scripts' -60 is 3 a step); every room
// settles toward the world file's pressure (2% of the gap a step). The wind is
// then made from the differences, as the real game's is: the world file's
// wind (a snapshot of the real game's) blows from high toward low pressure in
// 209 of 216 rooms, and fits best (62%) as the sum over doorways of (this
// room's pressure - the neighbour's) * perm/255 along the line from this
// room's middle to the neighbour's. Scaled by 1.6 so the wind is as strong as
// the snapshot's (rooms' median 17, 90th percentile 49; at 1/8 spread and no
// scaling it was 5 and 17). (Five rooms' wind in the world file was junk,
// 1819178284.) Switch OPENC2E_NO_WIND keeps the old fixed values (and the
// storms' pressure, which went on rising past 500 there).
void World::tickPressure() {
	static unsigned int counter = 0;
	static const bool off = devenv("OPENC2E_NO_WIND") != nullptr;
	if (off || ++counter % 10 != 0 || !map || engine.version != 2)
		return;
	const float spread = 1.0f / 32.0f, sourceRate = 1.0f / 20.0f, basePull = 0.02f, windScale = 1.6f;
	const auto& rooms = map->getRooms();
	static float wrapWidth = -1.0f;
	if (wrapWidth < 0.0f) {
		wrapWidth = 0.0f;
		for (unsigned int i = 0; i < map->getMetaRoomCount(); i++)
			if (MetaRoom* m = map->getMetaRoom(i); m && m->wraparound())
				wrapWidth = std::max(wrapWidth, (float)m->fullwidth());
	}
	for (auto& r : rooms) {
		if (r->presBase < 0)
			r->presBase = std::clamp(r->pres, 0, 255);
		if (r->presf < 0.0f || (int)std::lround(r->presf) != r->pres)
			r->presf = (float)std::clamp(r->pres, 0, 255); // first step, or a script changed it
	}
	auto middle = [](const Room& r) {
		return std::make_pair((r.x_left + r.x_right) / 2.0f,
			(std::min(r.y_left_ceiling, r.y_right_ceiling) + std::max(r.y_left_floor, r.y_right_floor)) / 2.0f);
	};
	std::vector<float> next(rooms.size());
	for (size_t i = 0; i < rooms.size(); i++) {
		Room& r = *rooms[i];
		float p = r.presf;
		float wx = 0, wy = 0;
		auto [rx, ry] = middle(r);
		for (auto& [n, door] : r.getDoors()) {
			if (!n || door.perm <= 0 || n.get() == &r)
				continue;
			float open = std::min(door.perm, 255) / 255.0f;
			p += spread * Room::spreadLimit(r, 0.85f, *n, 0.85f, spread) * open * (n->presf - r.presf);
			auto [nx, ny] = middle(*n);
			float dx = nx - rx, dy = ny - ry;
			if (wrapWidth > 0 && std::fabs(dx) > wrapWidth / 2) // across the world's seam
				dx -= dx > 0 ? wrapWidth : -wrapWidth;
			float d = std::hypot(dx, dy);
			if (d > 0) {
				wx += (r.presf - n->presf) * open * dx / d;
				wy += (r.presf - n->presf) * open * dy / d;
			}
		}
		p += sourceRate * (float)r.psrc;
		p += basePull * ((float)r.presBase - r.presf);
		next[i] = std::clamp(p, 0.0f, 255.0f);
		r.windx = (int)std::lround(std::clamp(windScale * wx, -127.0f, 127.0f));
		r.windy = (int)std::lround(std::clamp(windScale * wy, -127.0f, 127.0f));
	}
	for (size_t i = 0; i < rooms.size(); i++) {
		rooms[i]->presf = next[i];
		rooms[i]->pres = (int)std::lround(next[i]);
	}
}

// C2 radiation (owner, 2026-11-21, the last item of the creatures.wiki survey:
// rooms kept the world file's radiation, whatever opened or closed). Every 10
// ticks: each doorway passes perm/255 * 1/8 of the difference (as heat), a
// radiation source adds 0.35 * RSRC a step, and every room loses a tenth a
// step. Fitted to the world file (a snapshot of the real game's: sources in
// the volcano's chamber, 20-100, and a small one in every sky room, 5-30;
// 66 rooms above 5): the rule's steady state explains 85% of it (3/16 spread
// 86%, 1/4 75-81%; less loss fits worse), the volcano's rooms 48-185 against
// 45-179, the sky rooms about half theirs. Creatures sense their room's
// radiation (Creature.cpp, sense 6) and every genome turns that into heavy
// metals. Switch OPENC2E_NO_RADIATION_SPREAD keeps the old fixed values.
void World::tickRadiation() {
	static unsigned int counter = 0;
	static const bool off = devenv("OPENC2E_NO_RADIATION_SPREAD") != nullptr;
	if (off || ++counter % 10 != 0 || !map || engine.version != 2)
		return;
	const float spread = 1.0f / 8.0f, sourceRate = 0.354f, loss = 0.1f;
	const auto& rooms = map->getRooms();
	for (auto& r : rooms)
		if (r->radnf < 0.0f || (int)std::lround(r->radnf) != r->radn)
			r->radnf = (float)std::clamp(r->radn, 0, 255); // first step, or a script changed it
	std::vector<float> next(rooms.size());
	for (size_t i = 0; i < rooms.size(); i++) {
		Room& r = *rooms[i];
		float v = r.radnf;
		for (auto& [n, door] : r.getDoors()) {
			if (!n || door.perm <= 0 || n.get() == &r)
				continue;
			v += spread * Room::spreadLimit(r, 0.85f, *n, 0.85f, spread) * (std::min(door.perm, 255) / 255.0f) * (n->radnf - r.radnf);
		}
		v += sourceRate * (float)r.rsrc - loss * r.radnf;
		next[i] = std::clamp(v, 0.0f, 255.0f);
	}
	for (size_t i = 0; i < rooms.size(); i++) {
		rooms[i]->radnf = next[i];
		rooms[i]->radn = (int)std::lround(next[i]);
	}
}

// C2's nutrient cycle: buffered soil (owner's choice, 2026-12-14, option C
// of nutrient-model-proposal.md; it replaces the cycle of 2026-11-17).
//
// In C2 as shipped the engine leaves both numbers alone: scripts add organic
// nutrient (ONTR) as things rot and die (+5, +50) and fungi and snails eat
// it, while inorganic nutrient (INTR, minerals) is never written at all,
// only read: a habitat map, each plant's seed rooting only within its own
// band (pears 90-180, trumpet flowers 70-180, tomatoes 70-100, ...). The
// cycle of 2026-11-17 let minerals wander: downhill seepage carried rooms'
// whole stores into the rooms at the bottom of the map, which had no way
// out, rooms short of organic were refilled from nothing, and decay turned
// organic into minerals one for one. The forest floor under the treehouse
// reached 204-255 and every plant there died out.
//
// Now, as in real soil (first-order decay, most of a dead thing's carbon
// breathed out, organic matter staying put, mobile minerals leaching with
// water, soils buffered by their rock), every 50 ticks:
// - organic above the room's own level (the world file's; its humus, which
//   does not decay) decays, about half in a game season at 105, x1.5 for
//   each 50 warmer (field soils' Q10 of about 1.5); 30% of what decays
//   becomes minerals and the rest leaves the world. Nothing refills a room
//   short of organic; organic moves only in water (rooms mixing).
// - minerals stay within 25 of the room's own level (the soil's buffering:
//   richer for a while where things died, poorer where bushes feed) and
//   settle back toward it; only the surplus above it leaches, downhill
//   through open doorways, or, from a room with no way down, away to the
//   ground water; water rooms mix their surpluses.
// Scripts' changes are taken up as they come (and held to the band).
void World::tickNutrients() {
	static unsigned int counter = 0;
	static const bool off = devenv("OPENC2E_NO_NUTRIENT_CYCLE") != nullptr; // (A/B testing)
	if (off || ++counter % 50 != 0 || !map || engine.version != 2)
		return;
	const float decay = 0.0005f, mineralYield = 0.3f, settle = 0.002f, leach = 0.002f, mixWater = 0.003f;
	const float band = 25.0f;
	const auto& rooms = map->getRooms();
	for (auto& r : rooms) {
		if (r->ontrBase < 0)
			r->ontrBase = r->ontr;
		if (r->intrBase < 0)
			r->intrBase = r->intr;
		if (r->ontrf < 0.0f || (int)std::lround(r->ontrf) != r->ontr)
			r->ontrf = (float)std::clamp(r->ontr, 0, 255);
		if (r->intrf < 0.0f || (int)std::lround(r->intrf) != r->intr)
			r->intrf = (float)std::clamp(r->intr, 0, 255);
	}
	std::vector<float> o(rooms.size()), in(rooms.size());
	std::map<Room*, size_t> index;
	for (size_t i = 0; i < rooms.size(); i++) {
		index[rooms[i].get()] = i;
		o[i] = rooms[i]->ontrf;
		in[i] = rooms[i]->intrf;
	}
	auto floorOf = [](const Room& r) { return (float)std::max(r.y_left_floor, r.y_right_floor); };
	for (size_t i = 0; i < rooms.size(); i++) {
		Room& r = *rooms[i];
		// decay of the organic surplus, faster where warm; a part of it
		// becomes minerals
		float warm = std::clamp(std::pow(1.5f, ((float)r.temp - 105.0f) / 50.0f), 0.3f, 3.0f);
		float decayed = decay * warm * std::max(0.0f, r.ontrf - (float)r.ontrBase);
		o[i] -= decayed;
		in[i] += mineralYield * decayed;
		// minerals settle back toward the room's own level
		float surplus = r.intrf - (float)r.intrBase;
		in[i] -= settle * surplus;
		// through open doorways: water rooms mix (organic, and the minerals'
		// surpluses); the mineral surplus leaches downhill
		bool wayDown = false;
		for (auto& [n, door] : r.getDoors()) {
			if (!n || door.perm <= 0 || n.get() == &r)
				continue;
			auto it = index.find(n.get());
			if (it == index.end())
				continue;
			size_t j = it->second;
			float open = std::min(door.perm, 255) / 255.0f;
			if (r.type == 2 && n->type == 2) {
				float dO = mixWater * open * 0.5f * (r.ontrf - n->ontrf);
				float dI = mixWater * open * 0.5f * (surplus - (n->intrf - (float)n->intrBase));
				if (dO > 0) {
					o[i] -= dO;
					o[j] += dO;
				}
				if (dI > 0) {
					in[i] -= dI;
					in[j] += dI;
				}
			} else if (floorOf(*n) > floorOf(r) + 20.0f) {
				wayDown = true;
				if (surplus > 0) {
					float d = leach * open * surplus;
					in[i] -= d;
					in[j] += d;
				}
			}
		}
		if (!wayDown && r.type != 2 && surplus > 0)
			in[i] -= leach * surplus; // to the ground water
	}
	for (size_t i = 0; i < rooms.size(); i++) {
		Room& r = *rooms[i];
		float lo = std::max(0.0f, (float)r.intrBase - band), hi = std::min(255.0f, (float)r.intrBase + band);
		r.ontrf = std::clamp(o[i], 0.0f, 255.0f);
		r.intrf = std::clamp(in[i], lo, hi);
		r.ontr = (int)std::lround(r.ontrf);
		r.intr = (int)std::lround(r.intrf);
	}
}

// Day and night in the rooms' light (owner's choices, 2026-11-17, from
// mockups: outdoors as the sky, night at a quarter of daylight). Every
// norn, grendel and ettin has a gene that raises Sleepiness in the dark;
// rooms kept the world file's light day and night, so a cave always made a
// creature sleepy and the open air never did. Now each room's light is its
// own (the world file's, or what a script last set) times a daylight
// factor in proportion to how far outdoors it is (SkyTint's outdoors map,
// traced from the painted sky): full by day, 0.7 at dawn, 0.6 at dusk, a
// quarter at night, fading over about 30 seconds as the sky does. Caves
// and indoor rooms keep their light, and so do rooms with a light source
// (lamps). Every 50 ticks.
void World::tickDaylight() {
	static unsigned int counter = 0;
	static const bool off = devenv("OPENC2E_NO_DAYLIGHT") != nullptr; // (A/B testing)
	if (off || ++counter % 50 != 0 || !map || engine.version != 2)
		return;
	auto factorFor = [](int tod) { return tod == 0 ? 0.7f : tod == 3 ? 0.6f : tod == 4 ? 0.25f : 1.0f; };
	static int from = -2, to = -2;
	static unsigned int changed = 0;
	int want = (int)timeofday;
	if (to == -2)
		from = to = want, changed = worldtickcount;
	else if (want != to)
		from = to, to = want, changed = worldtickcount;
	float t = std::clamp((worldtickcount - changed) / 300.0f, 0.0f, 1.0f);
	float day = factorFor(from) + (factorFor(to) - factorFor(from)) * t;
	for (auto& r : map->getRooms()) {
		if (r->liteBase < 0 || r->lite != r->liteShown)
			r->liteBase = r->lite; // first sight, or a script set it
		if (r->outdoors < 0.0f)
			if (MetaRoom* m = map->metaRoomAt((r->x_left + r->x_right) / 2, (r->y_left_ceiling + r->y_left_floor) / 2))
				r->outdoors = SkyTint::outdoors(m, r->x_left, std::min(r->y_left_ceiling, r->y_right_ceiling), r->x_right, std::max(r->y_left_floor, r->y_right_floor));
		float out = r->lsrc > 0 ? 0.0f : std::max(0.0f, r->outdoors);
		r->lite = (int)std::lround(r->liteBase * (1.0f - out * (1.0f - day)));
		r->liteShown = r->lite;
	}
}

// Breath bubbles (2 1 27 marked OV01 7777 by c2Creature::updateUnderwater)
// rise about 2 px a tick, wobbling a little, and pop when they leave the
// water or after about 10 seconds.
void World::tickBreathBubbles() {
	for (auto& a : agents) {
		if (!a || a->isDying() || a->family != 2 || a->genus != 1 || a->species != 27)
			continue;
		if (!a->var[1].hasInt() || a->var[1].getInt() != 7777)
			continue;
		int age = a->var[2].hasInt() ? a->var[2].getInt() + 1 : 1;
		a->var[2].setInt(age);
		float wobble = (age / 6) % 2 == 0 ? 0.5f : -0.5f;
		a->moveTo(a->x + wobble, a->y - 2.0f);
		if (!SkeletalCreature::underSurface(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f) || age > 100)
			a->kill();
	}
}

void World::tickFoodScent() {
	static unsigned int counter = 0;
	if (++counter % 5 != 0 || !map)
		return;
	const float spread = 0.12f; // share of the difference exchanged through a fully open door per step
	const float fade = 0.03f; // lost per step
	const auto& rooms = map->getRooms();
	for (auto& r : rooms)
		r->foodscentnext = r->foodscent * (1.0f - fade);
	for (auto& r : rooms) {
		for (auto& [n, door] : r->getDoors()) {
			if (door.perm <= 0)
				continue;
			r->foodscentnext += spread * Room::spreadLimit(*r, 0.85f, *n, 0.85f, spread) * (std::min(door.perm, 255) / 255.0f) * (n->foodscent - r->foodscent);
		}
	}
	for (auto& a : agents) {
		if (!a || a->family != 2 || a->isDying() || a->carriedby)
			continue;
		float edible = edibleNow(a.get());
		if (edible <= 0.0f)
			continue;
		// a room with food smells at least as strong as its most edible item
		// (not the sum: many fruits must not flood the whole map)
		std::shared_ptr<Room> r = map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
		if (!r)
			continue;
		// only food a creature could reach: resting near the floor (fruit
		// still high on a plant smells of nothing a creature can get)
		float gap = r->floorYatX(a->x + a->getWidth() / 2.0f) - (a->y + a->getHeight());
		if (gap > 60.0f)
			continue;
		r->foodscentnext = std::max(r->foodscentnext, edible);
	}
	for (auto& r : rooms)
		r->foodscent = std::clamp(r->foodscentnext, 0.0f, 1.0f);
	static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	if (watch && counter % 1000 == 0) {
		int some = 0, strong = 0;
		float top = 0;
		for (auto& r : rooms) {
			some += r->foodscent > 0.1f;
			strong += r->foodscent > 1.0f;
			top = std::max(top, r->foodscent);
		}
		fmt::print("* WATCH SCENTMAP rooms {} with smell {} strong {} strongest {:.2f}\n", rooms.size(), some, strong, top);
	}
}
