// Amphibians dry out: see Drying.h.

#include "Drying.h"

#include "Agent.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "Weather.h"
#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Pheromones.h"
#include "creatures/oldCreature.h"
#include "creatures/SkeletalCreature.h"
#include "common/devenv.h"

#include <fmt/core.h>

#include <algorithm>
#include <set>
#include <vector>
#include <cmath>

std::shared_ptr<Room> walkOffWaterRoom(const Room& r, bool east, int fit, bool shallowToo); // CreatureAI.cpp

namespace Drying {

bool countedWater(Room* r) {
	if (!r || r->type != 2)
		return false;
	// the pool under the bridge west of the incubator (Eden's room 76, x
	// 2068-2247): out of every creature's reach (owner, 2026-12-15)
	if (r->id == 76 && r->x_left >= 2000 && r->x_right <= 2300)
		return false;
	return true;
}

namespace {
std::set<Room*> s_reachable;
unsigned int s_reachableAt = 0;
bool s_reachableDone = false;
// where a walk goes into reachable water: a step past the end of the dry
// floor that leads into it (the trip back aims here: nearestWater)
struct Entry {
	float x, y;
	MetaRoom* metaroom;
	int from, into; // (the rooms, for the watch)
	Room* fromRoom;
	bool hop = false; // (a place on raised planks to hop down from: waterToHopInto)
};
std::vector<Entry> s_entries;
// the rooms creatures have stood in this session (noteWalked): a way in
// from a room no creature walks (rock beside the incubator's pool, under
// its boardwalk) leads nowhere they can go
std::set<Room*> s_walked;
unsigned int s_lastTick = 0;

// (another world loaded: the tick count starts again lower; the room lists
// were the old map's)
void checkWorld() {
	if (world.tickcount < s_lastTick) {
		s_walked.clear();
		s_reachable.clear();
		s_entries.clear();
		s_reachableDone = false;
	}
	s_lastTick = world.tickcount;
}

// the bottom edge of a room at x (its floor points may stand above it)
float bottomAt(const Room& r, float x) {
	const float t = r.x_right > r.x_left ? std::clamp((x - r.x_left) / (float)(r.x_right - r.x_left), 0.0f, 1.0f) : 0.0f;
	return r.y_left_floor + ((float)r.y_right_floor - (float)r.y_left_floor) * t;
}

// (waterToHopInto, once the reachable water is known)
bool hopWater(float x, float feet, float& surface) {
	std::shared_ptr<Room> on = world.map->roomAt(x, feet - 2);
	if (!on || on->type == 2 || bottomAt(*on, x) - feet < 8)
		return false; // (not on raised planks)
	for (float y = feet + 2; y <= feet + HOP_DROP; y += 2) {
		std::shared_ptr<Room> r = world.map->roomAt(x, y);
		if (!r)
			return false; // rock
		if (r->type != 2)
			continue; // open air
		if (!countedWater(r.get()) || !s_reachable.count(r.get()))
			return false;
		// deep enough to land in
		std::shared_ptr<Room> deep = world.map->roomAt(x, y + 24);
		if (!deep || deep->type != 2)
			return false;
		surface = y;
		return true;
	}
	return false;
}

void findReachable() {
	// a body of water can be got into where walking off the end of a dry
	// floor ends in it (walkOffWaterRoom; a door alone is not enough: the
	// pool under the incubator's boardwalk has an open door to the room
	// above, whose floor is the boardwalk, 2026-12-15)
	s_reachable.clear();
	int fit = 101; // (a creature's size: a dock's floor, 100, holds them)
	for (auto& a : world.agents)
		if (a && a->family == 4 && a->size > 0) {
			fit = a->size;
			break;
		}
	std::set<Room*> entered;
	s_entries.clear();
	for (auto& r : world.map->getRooms())
		if (r && r->type != 2)
			for (bool east : {false, true})
				if (auto w = walkOffWaterRoom(*r, east, fit, true); w && countedWater(w.get())) {
					entered.insert(w.get());
					const float edge = east ? (float)r->x_right : (float)r->x_left;
					const float floor = east ? (float)r->y_right_floor : (float)r->y_left_floor;
					s_entries.push_back({edge + (east ? 50.0f : -50.0f), floor, world.map->metaRoomAt((unsigned int)std::max(0.0f, edge + (east ? -5.0f : 5.0f)), (unsigned int)std::max(0.0f, floor - 5.0f)), (int)r->id, (int)w->id, r.get()});
				}
	// and the rest of each body of water those are part of
	std::vector<Room*> todo(entered.begin(), entered.end());
	s_reachable = entered;
	while (!todo.empty()) {
		Room* w = todo.back();
		todo.pop_back();
		w->forEachDoor([&](const std::shared_ptr<Room>& o, const RoomDoor& d) {
			if (d.perm > 100 && o->type == 2 && countedWater(o.get()) && s_reachable.insert(o.get()).second)
				todo.push_back(o.get());
		});
	}
	// and places on raised planks over that water, to hop down from (an
	// amphibian: the incubator's pool lies wholly under its boardwalk, with
	// no edge to walk in at, and frogs paced the boardwalk over it until they
	// fainted, 20 of 42 in a day's test; 2026-12-15)
	for (auto& r : world.map->getRooms())
		if (r && r->type != 2 && !r->floorpoints.empty())
			for (float x = r->x_left + 15.0f; x <= r->x_right - 15.0f; x += 30.0f) {
				const float feet = r->floorYatX(x);
				float surface;
				if (hopWater(x, feet, surface))
					s_entries.push_back({x, feet, world.map->metaRoomAt((unsigned int)std::max(0.0f, x), (unsigned int)std::max(0.0f, feet - 5.0f)), (int)r->id,
						(int)world.map->roomAt(x, surface + 2)->id, r.get(), true});
			}
	s_reachableAt = world.tickcount;
	s_reachableDone = true;
}
} // namespace

bool reachableWater(Room* r) {
	if (!world.map)
		return false;
	checkWorld();
	if (!s_reachableDone || world.tickcount < s_reachableAt || world.tickcount >= s_reachableAt + 500)
		findReachable();
	return r && countedWater(r) && s_reachable.count(r) > 0;
}

bool waterToHopInto(float x, float feet, float& surface) {
	if (!world.map)
		return false;
	reachableWater(nullptr); // (worked out again when due)
	return hopWater(x, feet, surface);
}

bool inWater(Agent* a) {
	if (!a || !world.map)
		return false;
	// swimming at the surface, its body drawn in the swimming pose is short
	// and may lie wholly in the air room over the water: it is in the water
	// all the same (an adult MerNorn afloat there was not, and suffocated;
	// 2026-12-16)
	if (auto* sk = dynamic_cast<SkeletalCreature*>(a); sk && sk->swimming())
		return true;
	const float cx = a->x + a->getWidth() / 2.0f;
	const float mid = a->y + a->getHeight() / 2.0f, feet = a->y + a->getHeight();
	if (countedWater(world.map->roomAt(cx, mid).get()) || countedWater(world.map->roomAt(cx, feet - 2).get()))
		return true;
	return Weather::floodDepthAt(cx, feet - 1) > 6.0f;
}

int wetting(Agent* a) {
	if (inWater(a) || Weather::rainingOn(a))
		return 2;
	if (Weather::inPuddle(a))
		return 1;
	return 0;
}

bool nearestWater(Agent* a, float& wx, float& wy) {
	if (!a || !world.map)
		return false;
	reachableWater(nullptr); // (the entries, worked out again when due)
	const float cx = a->x + a->getWidth() / 2.0f, feet = a->y + a->getHeight();
	MetaRoom* m = world.map->metaRoomAt((unsigned int)std::max(0.0f, cx), (unsigned int)std::max(0.0f, feet - 2));
	if (!m)
		return false;
	// (ways in from rooms creatures walk; until any is known here, all)
	bool anyWalked = false;
	for (auto& e : s_entries)
		anyWalked = anyWalked || (e.metaroom == m && s_walked.count(e.fromRoom));
	float best = -1;
	for (auto& e : s_entries) {
		if (e.metaroom != m || (anyWalked && !s_walked.count(e.fromRoom)))
			continue;
		// (across the seam of a world that wraps, as the mind walks it: a frog
		// at the seam, x 8352 = 0, chose water west of it from the east side
		// and water east of it from the west side, and paced across the
		// seam until it fainted; 2026-12-16)
		float dx = std::fabs(e.x - cx);
		if (m->wraparound())
			dx = std::min(dx, (float)m->width() - dx);
		const float d = dx + 3.0f * std::fabs(e.y - feet);
		if (best < 0 || d < best) {
			best = d;
			wx = e.x;
			wy = e.y;
		}
	}
	return best >= 0;
}

void noteWalked(Agent* a) {
	if (!a || !world.map || a->carriedby || a->falling || world.tickcount % 25 != 0)
		return;
	checkWorld();
	const float cx = a->x + a->getWidth() / 2.0f, feet = a->y + a->getHeight();
	if (auto r = world.map->roomAt(cx, feet - 2); r && r->type != 2)
		s_walked.insert(r.get());
}

void drank(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c || !c->isAlive() || !c->breathesWater())
		return;
	c->dryness = std::max(0.0f, c->dryness - DRINK_SHARE);
}

void tickWorld() {
	if (engine.version != 2 || !world.map || world.tickcount % 50 != 7)
		return;
	std::vector<Pheromones::PlaceEmission> water;
	for (auto& r : world.map->getRooms()) {
		if (!r)
			continue;
		const float x = (r->x_left + r->x_right) / 2.0f;
		if (reachableWater(r.get())) {
			// at the water's surface (a sea room's top)
			water.push_back({"water", x, std::min(r->y_left_ceiling, r->y_right_ceiling) + 4.0f, 1.0f});
			continue;
		}
		// a flash flood standing on this room's floor
		const float floor = (r->y_left_floor + r->y_right_floor) / 2.0f;
		if (Weather::floodDepthAt(x, floor - 1) > 6.0f)
			water.push_back({"water", x, floor - 4.0f, 1.0f});
	}
	Pheromones::setWaterEmissions(water);
	// (OPENC2E_WATCH_DRYING: the water rooms, once)
	static bool listed = false;
	if (!listed && devenv("OPENC2E_WATCH_DRYING")) {
		listed = true;
		for (auto& e : s_entries)
			fmt::print("* DRYING way in at {:.0f},{:.0f} from room {} into {}{}\n", e.x, e.y, e.from, e.into, e.hop ? " (hop down)" : "");
		for (auto& r : world.map->getRooms())
			if (r && r->type == 2)
			{
				std::string doors;
				r->forEachDoor([&](const std::shared_ptr<Room>& o, const RoomDoor& d) { doors += fmt::format(" {}{}:{}", o->id, o->type == 2 ? "w" : "", d.perm); });
				fmt::print("* DRYING water room {} x {}-{} top {}-{} floor {}-{}{} doors{}\n", r->id, r->x_left, r->x_right, r->y_left_ceiling, r->y_right_ceiling, r->y_left_floor,
					r->y_right_floor, !countedWater(r.get()) ? " (not counted)" : !reachableWater(r.get()) ? " (out of reach)" : "", doors);
			}
	}
}

} // namespace Drying
