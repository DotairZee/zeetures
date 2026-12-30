/*
 *  Vehicle.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Tue May 25 2004.
 *  Copyright (c) 2004 Alyssa Milburn. All rights reserved.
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

#include "Vehicle.h"
#include "creatures/Achievements.h"
#include "common/devenv.h"
#include "Lift.h"
#include "creatures/SkeletalCreature.h"
#include <fmt/core.h>
#include <cstdlib>

#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "Scriptorium.h"
#include "caosScript.h"
#include "SpritePart.h"
#include "World.h"
#include "historyManager.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <regex>

Vehicle::Vehicle(unsigned int family, unsigned int genus, unsigned int species, unsigned int plane,
	std::string spritefile, unsigned int firstimage, unsigned int imagecount)
	: CompoundAgent(family, genus, species, plane, spritefile, firstimage, imagecount) {
	capacity = 0;
	bump = 0;

	cabinleft = 0;
	cabintop = 0;
	cabinright = getWidth();
	cabinbottom = getHeight();
	cabinplane = 1; // TODO: is this sane? seems to be the default in c2e
}

Vehicle::Vehicle(std::string spritefile, unsigned int firstimage, unsigned int imagecount)
	: CompoundAgent(spritefile, firstimage, imagecount) {
	capacity = 0;
	bump = 0;

	// TODO: set cabin bounds? we don't know width/height at this point..
	cabinplane = 1;
}

void Vehicle::tick() {
	CompoundAgent::tick();
	if (paused)
		return;

	if (engine.version < 3)
		letOffStrays();
	if (engine.version == 2)
		witherFruitAboard();
	if (isIncubator())
		letOutOfIncubator();

	// move by xvec/yvec!
	moveTo(x + xvec / 256.0, y + yvec / 256.0);

	if (engine.version == 2)
		fitCreaturePassengers();
}

// C2's incubator (3 7 1) and Old Albia's (3 7 160)
bool Vehicle::isIncubator() const {
	return engine.version == 2 && family == 3 && genus == 7;
}

// The incubator holds one egg, and then the newborn from it. The egg's script
// marks it full as it goes in (it takes the "container" flag, 8, off ATTR
// until the newborn is out), which nothing here read, so a second egg went in
// with the first (late, a playtester, 2026-12-30: "you can place an egg in
// the incubator when an egg is already in the incubator"). Who is in it is
// asked instead of the flag, so one whose egg was lost is not full for ever.
// An empty shell counts while its script runs, the newborn still to come; one
// left by a hatching that failed does not.
bool Vehicle::incubatorFull() const {
	for (auto& p : passengers) {
		if (!p || p->isDying() || p->invehicle.get() != this)
			continue;
		if (p->family == 4)
			return true;
		auto* egg = p->family == 2 && p->genus == 5 ? dynamic_cast<SpritePart*>(p->part(0)) : nullptr;
		if (egg && (egg->getPose() < 7 || !p->vmStopped()))
			return true;
	}
	return false;
}

// An incubator is a vehicle whose one passenger is an egg, and then its
// newborn, let out as soon as it has hatched, by the script that opens the
// doors. That is the only time it lets anyone out, so a creature let go in
// front of it, taken aboard, stayed in it until it passed out from hunger
// ("i just found an adult norn trapped unconscious in the incubator"; a
// playtester, 2026-12-29), as would a newborn whose hatching was cut short.
// Creatures are not taken in now (Agent::beDropped), and one that is in it
// for 20 seconds, saved so in an older world, is let out.
void Vehicle::letOutOfIncubator() {
	std::vector<AgentRef> in;
	for (auto& p : passengers)
		if (p && !p->isDying() && p->family == 4)
			in.push_back(p);
	creatureAboardFor = in.empty() ? 0 : creatureAboardFor + 1;
	if (creatureAboardFor < 200)
		return;
	creatureAboardFor = 0;
	for (auto& p : in) {
		fmt::print("* {} let out of the incubator {} at ({:.0f}, {:.0f})\n", p->identify(), identify(), x, y);
		dropCarried(p);
	}
}

// C1/C2: whatever is on the list but no longer in the cabin is struck off it
// (owner, 2026-12-29: "moving this lift in any direction also moves this
// honey", a honey pot lying well to the side of and below the lift; it had
// been picked up out of the lift without being taken off the list, see
// Agent::addCarried). Objects ride until something picks them up, so one
// listed so went up and down with the lift for good, and was saved with it.
// Creatures are kept in their cabins (below), and get off by the vehicle's
// own script.
void Vehicle::letOffStrays() {
	std::vector<AgentRef> strays;
	for (auto& p : passengers) {
		if (!p || p->isDying())
			continue;
		if (p->invehicle != AgentRef(this)) {
			strays.push_back(p);
			continue;
		}
		if (p->family == 4)
			continue;
		float dx = p->x - x;
		if (world.map)
			if (MetaRoom* m = world.map->metaRoomAt((unsigned int)x, (unsigned int)y); m && m->wraparound())
				dx -= std::round(dx / (float)m->width()) * (float)m->width();
		const float dy = p->y - y, reach = 4;
		if (dx > cabinright + reach || dx + p->getWidth() < cabinleft - reach || dy > cabinbottom + reach || dy + p->getHeight() < cabintop - reach)
			strays.push_back(p);
	}
	for (auto& p : strays) {
		fmt::print("* {} at ({:.0f}, {:.0f}) is no longer aboard {} at ({:.0f}, {:.0f})\n", p->identify(), p->x, p->y, identify(), x, y);
		dropCarried(p);
	}
}

// Fruit and seeds ripen, rot, and sprout by a timer of their own that waits
// while something carries them, and a vehicle counts as carrying what is
// aboard. So one dropped in a lift, a boat, or an incubator stayed there for
// ever, and those already eaten or gone over can be neither eaten nor, by a
// creature, picked up (a playtester, 2026-12-30: "sprouted tomatoes get
// stuck forever, in the incubator and in lifts"). Now they go over in there as
// they do on the ground, in about the time a tomato takes, and are gone; they
// do not sprout, for a plant would hang in the shaft when the lift left.
static bool agesOnlyUncarried(const Agent* a) {
	if (a->family != 2 || (a->genus != 11 && a->genus != 15 && a->genus != 23 && a->genus != 25))
		return false;
	auto sc = world.scriptorium->getScript(a->family, a->genus, a->species, 9);
	static const std::regex waits("\\bcarr\\s+(eq|ne)\\s+0\\b", std::regex::icase);
	return sc && std::regex_search(sc->code, waits);
}

void Vehicle::witherFruitAboard() {
	const int WITHERS = 1500; // ticks (two and a half minutes)
	std::vector<AgentRef> gone;
	for (auto& p : passengers) {
		if (!p || p->isDying() || p->family != 2 || p->invehicle != AgentRef(this))
			continue;
		if (p->aboardWith.get() != this || world.tickcount < p->aboardSince) { // (just got in)
			p->aboardWith = AgentRef(this);
			p->aboardSince = world.tickcount;
		} else if (world.tickcount - p->aboardSince >= (unsigned int)WITHERS) {
			p->aboardSince = world.tickcount; // (asked again in as long)
			if (agesOnlyUncarried(p.get()))
				gone.push_back(p);
		}
	}
	for (auto& p : gone) {
		fmt::print("* {} withered away aboard {}\n", p->identify(), identify());
		dropCarried(p);
		p->kill();
	}
}

// C2: creatures riding stay inside the cabin as drawn (owner, 2026-11-13:
// "a lot of cases where I see creatures halfway hanging out of lifts"). A
// creature's box is a fixed 50 px wide from its x, but its picture can be
// far wider (a grendel in a cage lift stuck out past the cage's side), and
// it was only ever pushed in by the box, once, when it boarded. Its pose
// changes as it rides, and a ride does not move it to keep its feet down,
// so its feet also sank below the cabin's floor. Each tick: its picture is
// kept within the cabin's sides (centred when it is wider), and feet below
// the cabin's floor are raised to it.
void Vehicle::fitCreaturePassengers() {
	for (auto& p : passengers) {
		auto* sc = dynamic_cast<SkeletalCreature*>(p.get());
		if (!sc || sc->isDying())
			continue;
		float left = x + cabinleft, right = x + cabinright;
		float w = (float)sc->drawnWidth();
		float nx = sc->x;
		if (w >= right - left)
			nx = left + (right - left - w) / 2.0f;
		else if (nx + w > right)
			nx = right - w;
		else if (nx < left)
			nx = left;
		float ny = sc->y;
		float floor = y + cabinbottom;
		if (ny + sc->getHeight() > floor)
			ny = floor - sc->getHeight();
		if (nx != sc->x || ny != sc->y)
			sc->moveTo(nx, ny);
		// (one that drew its legs up, or came to rest against the side, falls
		// the rest of the way: a grendel sat 18 px up in the gene splicer's
		// glass tube, 2026-12-29)
		else if (!sc->falling && sc->sufferphysics() && sc->vely == 0.0f && sc->y + sc->getHeight() < floor - 8)
			sc->falling = true;
	}
}

void Vehicle::carry(AgentRef passenger) {
	// TODO: 'return' is not a good idea here, because the callung function already does stuff

	if (passenger->carriedby)
		return; // TODO: change to assert?
	if (passenger->invehicle)
		return; // TODO: change to assert?

	int cabinwidth = cabinright - cabinleft;
	int cabinheight = cabinbottom - cabintop;

	if (engine.version > 2) {
		// reject if passenger is too big
		if ((int)passenger->getWidth() > cabinwidth)
			return;
		if ((int)passenger->getHeight() > cabinheight)
			return;
	}

	static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	float beforex = passenger->x;
	// push into our cabin
	// TODO: should we use moveTo here?
	if (passenger->x + passenger->getWidth() > (x + cabinright))
		passenger->x = x + cabinright - passenger->getWidth();
	if (passenger->x < (x + cabinleft))
		passenger->x = x + cabinleft;
	if (engine.version > 1) {
		// TODO: not sure if this is good for too-high agents, if it's possible for them to exist (see comment above)
		if (passenger->y + passenger->getHeight() > (y + cabinbottom))
			passenger->y = y + cabinbottom - passenger->getHeight();
		if (passenger->y < (y + cabintop))
			passenger->y = y + cabintop;
	} else {
		passenger->y = y + cabinbottom - passenger->getHeight();
	}

	if (watch)
		fmt::print("* WATCH VEHICLE {} {} {} at ({:.0f}, {:.0f}) cabin {}..{} x {}..{} y: passenger {} {} {} x {:.0f} -> {:.0f}\n", (int)family, (int)genus, species, x, y,
			cabinleft, cabinright, cabintop, cabinbottom, (int)passenger->family, (int)passenger->genus, passenger->species, beforex, passenger->x);
	passengers.push_back(passenger);
	passenger->invehicle = this;
	// a creature aboard the submarine, the flying fox's basket, or the
	// sauna's seat (Achievements.h)
	if (engine.version == 2 && passenger->family == 4 && world.history) {
		const char* what = family == 3 && genus == 1 && species == 2 ? "down_below"
						   : family == 3 && genus == 2 && species == 150 ? "hanging_basket"
						   : family == 2 && genus == 3 && species == 296 ? "sweat_it_out"
																		  : nullptr;
		if (what)
			Achievements::note(what, world.history->findMoniker(passenger));
	}
	// drawn at the cabin's plane now: put back in its place in the drawing order
	passenger->setZOrder(passenger->zorder);

	if (engine.version >= 3)
		passenger->queueScript(121, this); // Vehicle Pickup, TODO: is this valid call?
}

void Vehicle::drop(AgentRef passenger) {
	passenger->aboardWith.clear();
	std::vector<AgentRef>::iterator i = std::find(passengers.begin(), passengers.end(), passenger);
	assert(i != passengers.end());
	// (one on the list that is not aboard is only struck off it: letOffStrays)
	if (passenger->invehicle != AgentRef(this)) {
		passengers.erase(i);
		return;
	}
	passengers.erase(i);

	passenger->beDropped();
	assert(passenger->invehicle != AgentRef(this));
	passenger->lastLetOutBy = AgentRef(this);
	passenger->lastLetOutTick = world.tickcount;

	// C2: a creature let out stands over the shaft's own room. Some cabins
	// are wider than their shafts: the cave lift by the waterwheel (cabin x
	// 2220-2324, shaft room 94 to x 2308) let riders in its east side out
	// over room 96, whose floor is the water channel's surface, so they
	// dropped into the channel and the stream carried them off; creatures
	// learned the lift as a way east and crowded its shaft (owner,
	// 2026-11-13). The foot is slid toward the cabin's middle until it is in
	// the room under the middle.
	// (lifts only: a boat's or the submarine's middle is over water, where no
	// creature should be slid. First the cage lifts, 3 2 3; since 2026-11-15
	// every lift: the library's lift, 3 2 4, has a cabin 5-9 px wider than
	// its shaft at each stop, its east side over the rock beside the
	// tree-trunk lift's shaft, room 102)
	if (engine.version == 2 && passenger->family == 4 && world.map && dynamic_cast<Lift*>(this)) {
		float floorY = y + cabinbottom - 2;
		float mid = x + (cabinleft + cabinright) / 2.0f;
		std::shared_ptr<Room> shaft = world.map->roomAt(mid, floorY);
		float fx = passenger->x + passenger->getWidth() / 2.0f;
		if (shaft && world.map->roomAt(fx, floorY) != shaft) {
			float step = fx < mid ? 1.0f : -1.0f;
			for (float nx = fx; (step > 0 ? nx <= mid : nx >= mid); nx += step)
				if (world.map->roomAt(nx, floorY) == shaft) {
					passenger->moveTo(passenger->x + (nx + step * 4.0f - fx), passenger->y);
					break;
				}
		}
	}

	// A creature let out with its feet in water, where dry floor lies just
	// above, stands on that floor. C2's submarine lets its passengers out at
	// the east dock with their feet below its berth (room 146, floor 906), in
	// the sea under it, then throws them upward; the berth's doorway down to
	// the sea is too small for a creature to pass back up, so they sank to
	// the seabed instead of stepping onto the dock (owner, 2026-11-10).
	if (engine.version == 2 && passenger->family == 4 && world.map) {
		float fx = passenger->x + passenger->getWidth() / 2.0f;
		float fy = passenger->y + passenger->getHeight();
		std::shared_ptr<Room> here = world.map->roomAt(fx, fy);
		// (and from a boat, wherever its feet are: the east boat moored at the
		// dock's end let riders out at its floor, in room 31, the dry pocket
		// under the dock's end, and the sealed-pocket rescue then lifted them
		// onto the dock, a few times each crossing; 2026-11-14)
		bool boat = family == 3 && genus == 6;
		if (here && (here->type == 2 || boat)) {
			for (float y = fy - 1; y >= fy - 80; y--) {
				std::shared_ptr<Room> above = world.map->roomAt(fx, y);
				if (above && above != here && above->type != 2) {
					float floor = above->floorYatX(fx);
					if (floor > fy - 80 && floor <= fy)
						passenger->moveTo(passenger->x, floor - passenger->getHeight() - 1);
					break;
				}
			}
		}
	}

	// A creature let out with its feet a few px below a floor it cannot pass
	// stands on that floor. Lifts move several px a tick and can stop a
	// little past a stop: the bamboo-cage lift by the waterfall stopped at
	// its middle stop with the cabin's floor up to 7 px below the shaft
	// room's floor (y 840), so its riders were let out in the room below
	// and fell 330 px to the bottom (owner, 2026-11-13; ten such falls in
	// home.log).
	if (engine.version == 2 && passenger->family == 4 && world.map) {
		float fx = passenger->x + passenger->getWidth() / 2.0f;
		float fy = passenger->y + passenger->getHeight();
		std::shared_ptr<Room> here = world.map->roomAt(fx, fy);
		if (here) {
			for (float yy = fy - 1; yy >= fy - 12; yy--) {
				std::shared_ptr<Room> above = world.map->roomAt(fx, yy);
				if (!above || above == here)
					continue;
				float floor = above->floorYatX(fx);
				if (world.map->hasDoor(above, here) && passenger->size > world.map->getDoorPerm(above, here) && floor <= fy && floor >= fy - 12)
					passenger->moveTo(passenger->x, floor - passenger->getHeight() - 1);
				break;
			}
		}
	}

	// developer aid: OPENC2E_WATCH_VEHICLE_DROPS logs where vehicles let creatures out
	static const bool watchDrops = devenv("OPENC2E_WATCH_VEHICLE_DROPS") != nullptr;
	if (watchDrops && passenger->family == 4 && world.map) {
		float fx = passenger->x + passenger->getWidth() / 2.0f;
		float fy = passenger->y + passenger->getHeight();
		std::shared_ptr<Room> r = world.map->roomAt(fx, fy - 2);
		fmt::print("[drop] {} {} {} at {:.0f},{:.0f} let out unid {} feet {:.0f},{:.0f} room {}\n", family, genus, species, x, y,
			passenger->getUNID(), fx, fy, r ? (int)r->id : -1);
	}

	if (engine.version >= 3)
		passenger->queueScript(122, this); // Vehicle Drop, TODO: is this valid call?
}

void Vehicle::adjustCarried(float xoffset, float yoffset) {
	Agent::adjustCarried(xoffset, yoffset);

	for (auto& passenger : passengers) {
		if (!passenger)
			continue; // TODO: muh
		passenger->moveTo(passenger->x + xoffset, passenger->y + yoffset);
		if (auto* sc = dynamic_cast<SkeletalCreature*>(passenger.get()))
			sc->glideCarried(xoffset, yoffset);
	}
}

void Vehicle::kill() {
	// TODO: sane?
	while (passengers.size() > 0) {
		if (passengers[0])
			dropCarried(passengers[0]);
		else
			passengers.erase(passengers.begin());
	}

	Agent::kill();
}

/* vim: set noet: */
