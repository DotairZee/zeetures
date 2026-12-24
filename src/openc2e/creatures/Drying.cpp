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
#include "Lift.h"
#include "common/devenv.h"

#include <fmt/core.h>

#include <algorithm>
#include <map>
#include <queue>
#include <set>
#include <vector>
#include <cmath>

std::shared_ptr<Room> walkOffWaterRoom(const Room& r, bool east, int fit, bool shallowToo); // CreatureAI.cpp
std::shared_ptr<Room> walkOnRoom(const Room& r, bool east, int fit); // CreatureAI.cpp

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
// floor that leads into it (the trip back aims at one: waterTripStep)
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

// The map for the trip back to the water (waterTripStep): the dry rooms, the
// walks between them (on along a floor, up a step, down a drop) and the
// lifts' rides between their stops, worked out with the reachable water.
// Before, the trip aimed straight at the nearest water as the crow flies,
// and a creature took whatever lift it saw going the right way up or down:
// frogs rode the hollow tree's lift (x 1546-1670) between its two stops
// until they fainted, when the way up to the incubator's pool was a walk
// east, a climb, and a walk back west (2026-12-16).
struct Edge {
	Room* to;
	float exitX; // where it leaves the room (a doorway's x, a lift's)
	float cost; // more than the walk to exitX: the height climbed or dropped, a lift's wait and ride
	bool east = false; // (a walk: which way)
	bool lift = false;
	float toY = 0; // (a lift: the floor at the stop it rides to)
};
std::map<Room*, std::vector<Edge>> s_graph;
float s_wrap = 0; // (the width of a map that wraps, or 0)
constexpr float LIFT_COST = 300.0f; // (waiting for a lift, getting in and out)
// a creature's trip back to the water: the way in it chose and when, and its
// last step (worked out again every STEP_EVERY ticks, or on entering a room)
struct Trip {
	float ex = -1, ey = -1;
	unsigned int chosenAt = 0, stepAt = 0;
	Room* stepRoom = nullptr;
	float wx = -1, wy = -1;
	float liftX = -1, liftToY = -1; // (the step's lift, if it is one)
};
std::map<unsigned int, Trip> s_trips; // (by UNID)
constexpr unsigned int TRIP_KEEP = 2000; // (the way in chosen is kept this long: the mind kept it so before)
constexpr unsigned int STEP_EVERY = 20;


// (another world loaded: the tick count starts again lower; the room lists
// were the old map's)
void checkWorld() {
	if (world.tickcount < s_lastTick) {
		s_walked.clear();
		s_reachable.clear();
		s_entries.clear();
		s_graph.clear();
		s_trips.clear();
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

// a floor's height at x: its points, or its bottom edge
float floorAt(Room& r, float x) {
	return r.floorpoints.empty() ? bottomAt(r, x) : r.floorYatX(x);
}
float wrapDx(float a, float b) {
	float d = std::fabs(a - b);
	return s_wrap > 0 ? std::min(d, s_wrap - d) : d;
}

bool s_liftsListed = false; // (OPENC2E_WATCH_ROUTE: the lifts, once)
void buildGraph(int fit) {
	s_graph.clear();
	s_wrap = 0;
	for (unsigned int i = 0; i < world.map->getMetaRoomCount(); i++)
		if (MetaRoom* m = world.map->getMetaRoom(i); m && m->wraparound())
			s_wrap = (float)m->width();
	for (auto& r : world.map->getRooms()) {
		if (!r || r->type == 2)
			continue;
		auto& edges = s_graph[r.get()];
		for (bool east : {false, true}) {
			std::shared_ptr<Room> n = walkOnRoom(*r, east, fit);
			if (!n || n->type == 2)
				continue; // (a wall; or water, which the ways in cover)
			const float exitX = east ? (float)r->x_right : (float)r->x_left;
			float into = east ? exitX + 4.0f : exitX - 4.0f;
			if (s_wrap > 0)
				into = std::fmod(into + s_wrap, s_wrap);
			const float h = std::fabs(floorAt(*n, std::clamp(into, (float)n->x_left, (float)n->x_right)) - floorAt(*r, exitX));
			edges.push_back({n.get(), exitX, h, east});
		}
	}
	// the lifts: from the room at each stop to the room at each other stop
	for (auto& a : world.agents) {
		Lift* l = a ? dynamic_cast<Lift*>(a.get()) : nullptr;
		if (!l || l->callbuttony.size() < 2)
			continue;
		const float lx = l->x + (l->cabinleft + l->cabinright) / 2.0f;
		std::vector<Room*> stops;
		for (int y : l->callbuttony) {
			std::shared_ptr<Room> r = world.map->roomAt(lx, y - 10.0f);
			stops.push_back(r && r->type != 2 ? r.get() : nullptr);
		}
		if (!s_liftsListed && devenv("OPENC2E_WATCH_ROUTE")) {
			std::string st;
			for (size_t i = 0; i < stops.size(); i++)
				st += fmt::format(" {}:{}", l->callbuttony[i], stops[i] ? std::to_string(stops[i]->id) : std::string("-"));
			fmt::print("* WATCH ROUTE lift {} {} {} at x {:.0f}, stops (floor:room){}\n", (int)l->family, (int)l->genus, l->species, lx, st);
		}
		for (size_t i = 0; i < stops.size(); i++)
			for (size_t j = 0; j < stops.size(); j++)
				if (i != j && stops[i] && stops[j] && stops[i] != stops[j])
					s_graph[stops[i]].push_back({stops[j], lx, LIFT_COST + std::fabs((float)l->callbuttony[i] - l->callbuttony[j]), false, true, (float)l->callbuttony[j]});
	}
	s_liftsListed = true;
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
	// and water walked out of: where its bed rises to a dry floor beside it
	// at that floor's level (the incubator's pool, whose bed climbs to the
	// ramp east of it, room 113, at 1352; walking in there, a creature steps
	// up onto the boardwalk's planks over the pool instead, so it is no way
	// in, but an amphibian that hops down from the planks walks out there;
	// 2026-12-16)
	auto bedAt = [](Room& r, float x) { // (the floor at x: its points, or its bottom edge)
		return r.floorpoints.empty() ? bottomAt(r, x) : r.floorYatX(x);
	};
	for (auto& w : world.map->getRooms())
		if (w && countedWater(w.get()) && !entered.count(w.get()))
			w->forEachDoor([&](const std::shared_ptr<Room>& n, const RoomDoor& d) {
				if (d.perm < fit || n->type == 2)
					return;
				float edge;
				if (std::abs((int)n->x_left - (int)w->x_right) <= 2)
					edge = (float)w->x_right;
				else if (std::abs((int)n->x_right - (int)w->x_left) <= 2)
					edge = (float)w->x_left;
				else
					return; // (not beside it)
				if (std::fabs(bedAt(*w, edge) - bedAt(*n, edge)) <= 8.0f)
					entered.insert(w.get());
			});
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
	buildGraph(fit);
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

namespace {

// The cheapest route over the map from (start, x0) to a way in (the one at
// onlyX, onlyY if onlyX >= 0): the way in, and the route's edges in order.
bool route(Room* start, float x0, float onlyX, float onlyY, const Entry*& best, std::vector<const Edge*>& path) {
	struct Node {
		float cost = 1e30f, x = 0;
		Room* prev = nullptr;
		const Edge* edge = nullptr;
	};
	std::map<Room*, Node> nodes;
	using Item = std::pair<float, Room*>;
	std::priority_queue<Item, std::vector<Item>, std::greater<Item>> todo;
	nodes[start] = {0, x0};
	todo.push({0, start});
	best = nullptr;
	float bestCost = 1e30f;
	Room* bestRoom = nullptr;
	while (!todo.empty()) {
		auto [cost, r] = todo.top();
		todo.pop();
		Node& here = nodes[r];
		if (cost > here.cost)
			continue; // (a stale entry)
		if (cost >= bestCost)
			break;
		for (auto& e : s_entries) {
			if (e.fromRoom != r)
				continue;
			// (any way in the route reaches: before the route, only those from
			// rooms creatures had walked, as a way in from rock beside the
			// incubator's pool led nowhere; the route goes only where they can)
			if (onlyX >= 0 && (std::fabs(e.x - onlyX) > 1 || std::fabs(e.y - onlyY) > 1))
				continue;
			const float c = cost + wrapDx(here.x, e.x);
			if (c < bestCost)
				bestCost = c, best = &e, bestRoom = r;
		}
		auto g = s_graph.find(r);
		if (g == s_graph.end())
			continue;
		const float x = here.x;
		for (auto& ed : g->second) {
			const float c = cost + wrapDx(x, ed.exitX) + ed.cost;
			Node& n = nodes[ed.to];
			if (c >= n.cost)
				continue;
			float into = ed.lift ? ed.exitX : ed.east ? ed.exitX + 4.0f : ed.exitX - 4.0f;
			if (s_wrap > 0)
				into = std::fmod(into + s_wrap, s_wrap);
			n = {c, into, r, &ed};
			todo.push({c, ed.to});
		}
	}
	if (!best)
		return false;
	path.clear();
	for (Room* r = bestRoom; r != start; r = nodes[r].prev)
		path.push_back(nodes[r].edge);
	std::reverse(path.begin(), path.end());
	return true;
}
} // namespace

// a room with no open door: rock the room map carves out (beside the
// hollow tree's lift, rooms 102 and 103 at x 1450-1546)
bool sealedRoom(const Room& r) {
	bool open = false;
	r.forEachDoor([&](const std::shared_ptr<Room>&, const RoomDoor& d) { open = open || d.perm > 0; });
	return !open;
}
// The room a creature stands in, for its route: the room at its middle
// above its feet, or, when that is sealed rock or on no walk of the map, the
// room its foot stands in (as keepInRoomSystem judges it), or else a room
// beside it that is (within 45 px to either side, or a little above).
// Frogs pressed against the hollow tree trunk's west side at its lift's
// stops (y 1496 and 2149) had their middle 1-26 px into the sealed rock
// beyond, so the route found no way to any water from there, and they
// stayed against the wall until they fainted (2026-12-16).
std::shared_ptr<Room> standingRoom(Agent* a, float cx, float feet) {
	auto usable = [](const std::shared_ptr<Room>& r) { return r && r->type != 2 && !sealedRoom(*r) && s_graph.count(r.get()); };
	std::shared_ptr<Room> here = world.map->roomAt(cx, feet - 2);
	if (usable(here) || (here && here->type == 2))
		return here;
	// (the room its foot stands in, as keepInRoomSystem judges it, first)
	if (auto* sc = dynamic_cast<SkeletalCreature*>(a))
		if (auto r = sc->footRoom(); usable(r))
			return r;
	for (auto [dx, dy] : {std::pair{15.0f, 0.0f}, {-15.0f, 0.0f}, {30.0f, 0.0f}, {-30.0f, 0.0f}, {0.0f, -20.0f}, {45.0f, 0.0f}, {-45.0f, 0.0f}}) {
		float x = cx + dx;
		if (s_wrap > 0)
			x = std::fmod(x + s_wrap, s_wrap);
		if (auto r = world.map->roomAt(x, feet - 2 + dy); usable(r))
			return r;
	}
	return here;
}

bool waterTripStep(Agent* a, float& wx, float& wy, float* liftX, float* liftToY) {
	float lx = -1, ly = -1;
	if (liftX)
		*liftX = -1;
	if (liftToY)
		*liftToY = -1;
	if (!a || !world.map)
		return false;
	reachableWater(nullptr); // (the ways in and the map, worked out again when due)
	const float cx = a->x + a->getWidth() / 2.0f, feet = a->y + a->getHeight();
	std::shared_ptr<Room> here = standingRoom(a, cx, feet);
	if (!here || here->type == 2)
		return false;
	Trip& t = s_trips[a->getUNID()];
	if (t.wx >= 0 && t.stepRoom == here.get() && world.tickcount >= t.stepAt && world.tickcount < t.stepAt + STEP_EVERY) {
		wx = t.wx, wy = t.wy;
		if (liftX)
			*liftX = t.liftX;
		if (liftToY)
			*liftToY = t.liftToY;
		return true;
	}
	const Entry* e = nullptr;
	std::vector<const Edge*> path;
	const bool kept = t.ex >= 0 && world.tickcount >= t.chosenAt && world.tickcount < t.chosenAt + TRIP_KEEP;
	if (!(kept && route(here.get(), cx, t.ex, t.ey, e, path))) {
		static const bool watch = devenv("OPENC2E_WATCH_ROUTE") != nullptr;
		if (!route(here.get(), cx, -1, -1, e, path)) {
			if (watch && world.tickcount >= t.chosenAt + 500)
			{
				// (and the map's ways out of here, two rooms deep: where a
				// way out stops)
				std::string ways;
				if (auto it = s_graph.find(here.get()); it != s_graph.end())
					for (auto& ed : it->second) {
						ways += fmt::format(" {}{}", ed.lift ? "lift>" : ed.east ? "E>" : "W>", ed.to->id);
						if (auto it2 = s_graph.find(ed.to); it2 != s_graph.end()) {
							ways += "(";
							for (auto& e2 : it2->second)
								ways += fmt::format("{}{} ", e2.lift ? "lift>" : e2.east ? "E>" : "W>", e2.to->id);
							ways += ")";
						} else
							ways += "(none)";
					}
				fmt::print("* WATCH ROUTE t{} unid {} at {:.0f},{:.0f} room {}: no way to any water; ways out:{}\n", world.tickcount, a->getUNID(), cx, feet, here->id,
					ways.empty() ? " none" : ways);
			}
			t = Trip();
			t.chosenAt = world.tickcount; // (for the watch: once in a while)
			return false;
		}
		t.ex = e->x, t.ey = e->y, t.chosenAt = world.tickcount;
		if (watch) {
			std::string legs;
			for (auto* ed : path)
				legs += ed->lift ? fmt::format(" > lift at {:.0f} to {:.0f} > {}", ed->exitX, ed->toY, ed->to->id) : fmt::format(" > {} {}", ed->east ? "E" : "W", ed->to->id);
			fmt::print("* WATCH ROUTE t{} unid {} at {:.0f},{:.0f} room {} to the water at {:.0f},{:.0f} (room {}): {}{}\n", world.tickcount, a->getUNID(), cx, feet, here->id, e->x, e->y, e->from,
				here->id, legs);
		}
	}
	// the step: on along this floor to where the route leaves it (a drop, a
	// lift), or into the lift and up or down, or to the way in
	wx = e->x, wy = e->y;
	for (size_t k = 0; k < path.size(); k++) {
		const Edge* ed = path[k];
		if (ed->lift) {
			wx = ed->exitX;
			lx = ed->exitX, ly = ed->toY;
			if (k == 0 && wrapDx(cx, ed->exitX) < 40.0f) {
				// (at the lift: the stop, at least a floor change away, so
				// that the mind rides rather than counts itself arrived)
				const float dir = ed->toY > feet ? 1.0f : -1.0f;
				wy = feet + dir * std::max(std::fabs(ed->toY - feet), 210.0f);
			} else
				wy = feet;
			break;
		}
		float into = ed->east ? ed->exitX + 4.0f : ed->exitX - 4.0f;
		if (s_wrap > 0)
			into = std::fmod(into + s_wrap, s_wrap);
		const float nf = floorAt(*ed->to, std::clamp(into, (float)ed->to->x_left, (float)ed->to->x_right));
		if (std::fabs(nf - feet) > 150.0f) { // off this floor: over the edge
			wx = ed->east ? ed->exitX + 30.0f : ed->exitX - 30.0f;
			if (s_wrap > 0)
				wx = std::fmod(wx + s_wrap, s_wrap);
			wy = std::clamp(nf, feet - 150.0f, feet + 150.0f);
			break;
		}
	}
	t.stepAt = world.tickcount, t.stepRoom = here.get(), t.wx = wx, t.wy = wy, t.liftX = lx, t.liftToY = ly;
	// (OPENC2E_WATCH_ROUTE=2: each step worked out, and the route to it)
	static const bool watchSteps = [] { const char* e = devenv("OPENC2E_WATCH_ROUTE"); return e && std::string(e) == "2"; }();
	if (watchSteps) {
		std::string legs;
		for (auto* ed : path)
			legs += ed->lift ? fmt::format(" > lift at {:.0f} to {:.0f} > {}", ed->exitX, ed->toY, ed->to->id) : fmt::format(" > {} {}", ed->east ? "E" : "W", ed->to->id);
		fmt::print("* WATCH STEP t{} unid {} at {:.0f},{:.0f} room {}: step {:.0f},{:.0f} lift {:.0f} to {:.0f}; route {}{}\n", world.tickcount, a->getUNID(), cx, feet, here->id, wx, wy, lx, ly, here->id, legs);
	}
	if (liftX)
		*liftX = lx;
	if (liftToY)
		*liftToY = ly;
	return true;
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
