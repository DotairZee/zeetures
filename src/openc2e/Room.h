/*
 *  Room.h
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

#pragma once

#include <algorithm>

#include "common/Color.h"
#include "physics.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

constexpr int CA_COUNT = 20;

class Map;
class Room;
class RenderTarget;

struct RoomDoor {
	int perm;
	// open at any time this session: a door scripts open and shut (the
	// airlock's) still joins its rooms when shut, for telling sealed pockets
	// from rooms closed for the moment
	bool everOpen = false;
};

class Room {
  private:
	friend Map;
	std::map<std::weak_ptr<Room>, RoomDoor, std::owner_less<std::weak_ptr<Room>>> doors;

  public:
	// every doorway shut (a sealed pocket of rock in the room map, or an
	// airlock with both doors closed)
	bool allDoorsShut() const {
		if (doors.empty())
			return false;
		for (auto& d : doors)
			if (d.second.perm > 0)
				return false;
		return true;
	}

	// Every doorway shut, and none a script ever opens (everOpen): no way in or
	// out. Water shut in so is no water to swim in: the rock under the dock
	// west of the volcano (room 31) is a water room in the world's own map.
	bool shutForGood() const {
		for (auto& d : doors)
			if (d.second.perm > 0 || d.second.everOpen)
				return false;
		return !doors.empty();
	}

	// C2: rock the world's own map marks as no place to put things down (drop
	// status 0), with no way in and no floor of its own. (A lift's shaft is
	// marked so too, but it is open to the rooms at its stops.)
	bool solidRock() const {
		return dropstatus == 0 && type != 2 && noFloorOfItsOwn() && allDoorsShut();
	}
	// No floor line, or one that is only the room's own bottom edge. (The
	// masonry under the west beach, room 191, has such a line, and so was not
	// taken for rock: a playtester, 2026-12-29, "norns can get in the right
	// bit i think, or fall in there, and you can place (lose) items in there".)
	bool noFloorOfItsOwn() const {
		for (auto& p : floorpoints)
			if (p.second > 0)
				return false;
		return true;
	}

	unsigned int x_left, x_right, y_left_ceiling, y_right_ceiling;
	unsigned int y_left_floor, y_right_floor;
	// raised whenever any room's bounds are set: MetaRoom's lookup grid is
	// rebuilt when it changes
	static unsigned int boundsGeneration;

	std::vector<std::pair<unsigned int, unsigned int>> floorpoints;

	Line left, right, top, bottom;
	int type = 0;

	// Creatures 2
	int temp = 0, lite = 0, radn = 0, ontr = 0, intr = 0, pres = 0, hsrc = 0, lsrc = 0, rsrc = 0, psrc = 0;
	float tempf = -1.0f; // C2 climate (World::tickClimate): temperature with fractions; -1 until first step
	// C2 air (World::tickPressure): pressure with fractions (-1 until first
	// step) and the world file's pressure it settles back toward
	float presf = -1.0f;
	int presBase = -1;
	// C2 radiation (World::tickRadiation): with fractions (-1 until first step)
	float radnf = -1.0f;
	// C2 nutrient cycle (World::tickNutrients): organic and inorganic
	// nutrients with fractions (-1 until first step), and the levels the
	// world file gave the room, which each settles back toward (-1: not yet
	// known)
	float ontrf = -1.0f, intrf = -1.0f;
	int ontrBase = -1, intrBase = -1;
	// day and night (World::tickDaylight): the room's own light (the world
	// file's, or what a script last set), how far outdoors it is (0-1, -1
	// not yet known) and the light last given it
	int liteBase = -1, liteShown = -1;
	float outdoors = -1.0f;
	int floorvalue = 0, dropstatus = 0;
	int windx = 0, windy = 0; // (rooms Zeetures adds start still, not with garbage)

	std::string music;

	unsigned int id;

	float ca[CA_COUNT], catemp[CA_COUNT];

	// C2: smell of food spreading through the room system (World::tickFoodScent)
	float foodscent = 0, foodscentnext = 0;
	// C2: the scents of pheromones.txt, by channel (creatures/Pheromones.h)
	std::vector<float> scent, scentnext;
	// C2: each creature's own scent (its signature, by moniker), where any
	// of it is (creatures/Pheromones.h)
	std::vector<float> sig, signext; // by slot (one a creature; Pheromones.cpp)

	// C2: water too deep to wade (owner, 2026-11-10: the path to the cave
	// behind the pond's waterfall runs along the pond's bed). Creatures do
	// not walk from dry ground into water, nor does the mind count a way
	// through it; water no deeper than WADE_DEPTH px (only the pond by the
	// incubator, room 19, 53 px; an adult's head stays above it) is walked
	// through like ground. Breathing is judged as always, by the head.
	static constexpr unsigned int WADE_DEPTH = 55;
	bool deepWater() const {
		return type == 2 && std::max(y_left_floor, y_right_floor) - std::min(y_left_ceiling, y_right_ceiling) > WADE_DEPTH;
	}
	bool shallowWater() const { return type == 2 && !deepWater(); }

	bool containsPoint(float x, float y);
	bool containsPoint(Point p);

	float floorYatX(float x);
	// How far to move something whose middle, cx, is exactly on this room's
	// side line, for its floor there to hold it: 2 px inside where the floor
	// ends over a drop or at rock (beyond: the room 2 px past the line at
	// the floor's level, if any); 0 where it goes on, or away from the line.
	float insideFloorEnd(float cx, Room* beyond);
	std::vector<std::pair<std::shared_ptr<Room>, RoomDoor>> getDoors();
	// the same rooms and doors in the same order, without building a list
	// (walkOnFrom asks this for each step of a walk, 2026-12-12)
	template <class F>
	void forEachDoor(F f) const {
		for (auto& kv : doors)
			if (std::shared_ptr<Room> otherroom = kv.first.lock())
				f(otherroom, kv.second);
	}

	// Spreading through doorways (heat, radiation, air pressure, smells)
	// passes, each step, rate x perm/255 of each difference. A room with many
	// open doors would pass more than its whole difference in one step and
	// swing between extremes: Old Albia's garden walkway, the floor of 13 air
	// columns, has 15, and its temperature flipped between 0 and 226 every
	// few seconds (owner, 2026-12-05). So a doorway passes no more than keeps
	// each of its two rooms' total within its cap (the same share both ways,
	// so nothing is made or lost); rooms whose doors pass less are unchanged.
	// openDoorTotal: the open doorways' perm/255, summed (a room's own door
	// to itself not counted)
	float openDoorTotal() const;
	// the share of rate x perm/255 that the doorway from a to b passes
	static float spreadLimit(const Room& a, float capA, const Room& b, float capB, float rate) {
		auto limit = [rate](const Room& r, float cap) {
			float total = rate * r.openDoorTotal();
			return total > cap ? cap / total : 1.0f;
		};
		return std::min(limit(a, capA), limit(b, capB));
	}

	Room();
	Room(unsigned int x_l, unsigned int x_r, unsigned int y_l_t, unsigned int y_r_t, unsigned int y_l_b, unsigned int y_r_b);
	// move or resize the room, keeping its wall lines (used for containment
	// and collisions) in step with the corner numbers
	void setBounds(unsigned int x_l, unsigned int x_r, unsigned int y_l_t, unsigned int y_r_t,
		unsigned int y_l_b, unsigned int y_r_b);
	void tick();
	void postTick();
	void resetTick();

	void renderBorders(RenderTarget* surf, int xoffset, int yoffset, Color col);
};

/* vim: set noet: */
