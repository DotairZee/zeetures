// Locking doors and disabling vehicles (ObjectLocks.h).

#include "ObjectLocks.h"

#include "Agent.h"
#include "CallButton.h"
#include "Engine.h"
#include "Map.h"
#include "PointerAgent.h"
#include "Room.h"
#include "Scriptorium.h"
#include "World.h"
#include "caosScript.h"
#include "caosValue.h"
#include "creatures/Achievements.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <memory>
#include <ostream>
#include <tuple>

namespace ObjectLocks {

namespace {

struct Lock {
	int family = 0, genus = 0, species = 0;
	float x = 0, y = 0;
	AgentRef who; // (none: not made yet, or gone)
	int tries = 0; // presses made to shut it
};
std::vector<Lock> s_locks;
bool s_shutting = false; // our own press, which a lock lets through

// doors that make up one airlock (family 2: their genus, and the two)
const int s_pairs[][3] = {
	{9, 7, 8}, // the submarine's dock: the sea's side and the land's
	{9, 10, 220}, // the volcano's west hatch and its airlock's outer door
	{9, 211, 221}, // the east ones
	{3, 247, 248}, // the west sea's airlock: its sea door and land door
};

// The west sea's airlock (westlock.cos) joins no rooms: a press of either
// door sends its hidden car through the rock with the creature, and the doors
// open and shut in the course of that. So a trip begun is finished, and a
// lock only refuses the next press.
bool westDoor(const Agent* a) {
	return a->family == 2 && a->genus == 3 && (a->species == 247 || a->species == 248);
}

bool sameClass(const Lock& l, const Agent* a) {
	return a->family == l.family && a->genus == l.genus && (int)a->species == l.species;
}

int partnerOf(const Agent* a) {
	if (a->family == 2)
		for (auto& p : s_pairs)
			for (int i : {1, 2})
				if (a->genus == p[0] && (int)a->species == p[i])
					return p[3 - i];
	return -1;
}

// it, and the other door of its airlock
std::vector<Agent*> groupOf(Agent* a) {
	std::vector<Agent*> out = {a};
	if (const int other = partnerOf(a); other >= 0)
		for (auto& o : world.agents)
			if (o && !o->isDying() && o->family == 2 && o->genus == a->genus && (int)o->species == other)
				out.push_back(o.get());
	return out;
}

std::string scriptText(const Agent* a, unsigned short event) {
	auto s = world.scriptorium->getScript(a->family, a->genus, a->species, event);
	return s ? ownPart(s->code, s->fmly, s->gnus, s->spcs, s->scrp) : std::string();
}

// the rooms a kind of object's press joins, kept until its script changes
std::pair<int, int> doorRooms(const Agent* a) {
	struct Known {
		std::weak_ptr<script> from[2];
		std::pair<int, int> rooms;
	};
	static std::map<std::tuple<int, int, int>, Known> known;
	std::shared_ptr<script> now[2];
	for (int i : {0, 1})
		now[i] = world.scriptorium->getScript(a->family, a->genus, a->species, (unsigned short)(i + 1));
	auto [it, isNew] = known.try_emplace({a->family, a->genus, (int)a->species});
	Known& k = it->second;
	if (isNew || k.from[0].lock() != now[0] || k.from[1].lock() != now[1]) {
		k.rooms = {-1, -1};
		for (int i : {0, 1}) {
			k.from[i] = now[i];
			if (k.rooms.first < 0 && now[i])
				k.rooms = roomsOfDoor(scriptText(a, (unsigned short)(i + 1)));
		}
	}
	return k.rooms;
}

bool standsOpen(const Agent* a) {
	const auto [r1, r2] = doorRooms(a);
	if (r1 < 0)
		return false;
	auto one = world.map->getRoom((unsigned int)r1), two = world.map->getRoom((unsigned int)r2);
	if (!one || !two)
		return false;
	for (auto& [room, door] : one->getDoors())
		if (room == two)
			return door.perm > 0;
	return false;
}

// presses an open door as the hand does, which shuts it (one that opens with
// one press and shuts with the other: by turns)
void shut(Lock& l) {
	if (!l.who || !standsOpen(l.who.get())) {
		l.tries = 0;
		return;
	}
	if (l.tries >= 12 || !l.who->vmStopped()) // (busy: when it has done)
		return;
	s_shutting = true;
	l.who->fireScript(l.tries++ % 2 ? 2 : 1, (Agent*)world.hand(), {}, {});
	s_shutting = false;
}

// the locks whose object is not there find it again: made anew, or loaded
void adopt(float reach) {
	for (auto& l : s_locks) {
		if (l.who && !l.who->isDying())
			continue;
		l.who.clear();
		Agent* best = nullptr;
		float least = reach;
		for (auto& a : world.agents) {
			if (!a || a->isDying() || !sameClass(l, a.get()) || std::any_of(s_locks.begin(), s_locks.end(), [&](const Lock& o) { return o.who.get() == a.get(); }))
				continue;
			if (float d = std::hypot(a->x - l.x, a->y - l.y); d <= least)
				least = d, best = a.get();
		}
		if (best) {
			l.who = AgentRef(best);
			l.tries = 0;
		}
	}
}

} // namespace

std::string ownPart(const std::string& code, int family, int genus, int species, int event) {
	const std::string head = fmt::format("scrp {} {} {} {} ", family, genus, species, event);
	size_t from = code.find(head);
	from = from == std::string::npos ? 0 : from + head.size();
	return code.substr(from, code.find("scrp ", from) - from);
}

std::pair<int, int> roomsOfDoor(const std::string& text) {
	const std::string head = "setv door ";
	const size_t at = text.find(head);
	int side = 0, one = -1, two = -1;
	if (at == std::string::npos || !(std::istringstream(text.substr(at + head.size(), 40)) >> side >> one >> two))
		return {-1, -1}; // (none, or its rooms not written out)
	return {one, two};
}

std::vector<std::pair<int, int>> vehiclesOfCaller(const std::string& text) {
	std::vector<std::pair<int, int>> out;
	std::istringstream in(text);
	for (std::string w; in >> w;)
		if (w == "enum" || w == "rtar") {
			const auto back = in.tellg();
			int f = 0, g = 0, s = 0;
			if (in >> f >> g >> s && f == 3 && (g == 1 || g == 2 || g == 6)) {
				if (std::find(out.begin(), out.end(), std::make_pair(g, s)) == out.end())
					out.push_back({g, s});
			} else {
				in.clear();
				in.seekg(back);
			}
		}
	return out;
}

bool isDoor(const Agent* a) {
	return a && engine.version == 2 && a->family == 2 && (westDoor(a) || doorRooms(a).first >= 0);
}

Kind kindOf(Agent* a) {
	if (!a || engine.version != 2 || a->isDying())
		return Kind::NONE;
	if (isDoor(a))
		return Kind::DOOR;
	if (a->family == 3 && a->genus == 2 && a->species == 151)
		return Kind::NONE; // (the west airlock's hidden car: its doors are what is locked)
	// (lifts, boats, the submarine, teleporters, and any add-on's: whatever
	// goes at a press)
	if (a->family == 3 && (a->genus == 1 || a->genus == 2 || a->genus == 6 || a->genus == 8 || (!a->injectedFrom.empty() && dynamic_cast<Vehicle*>(a))) &&
		(world.scriptorium->hasOwnScript(a->family, a->genus, a->species, 1) || world.scriptorium->hasOwnScript(a->family, a->genus, a->species, 2)))
		return Kind::VEHICLE;
	return Kind::NONE;
}

static bool recorded(Agent* a) {
	return std::any_of(s_locks.begin(), s_locks.end(), [&](const Lock& l) { return l.who.get() == a; });
}

bool locked(Agent* a) {
	if (s_locks.empty() || !a)
		return false;
	if (recorded(a))
		return true;
	if (partnerOf(a) >= 0)
		for (Agent* o : groupOf(a))
			if (recorded(o))
				return true;
	return false;
}

void setLocked(Agent* a, bool lock) {
	const Kind kind = kindOf(a);
	if (kind == Kind::NONE)
		return;
	const std::string name = nameFor(a);
	for (Agent* o : groupOf(a)) {
		s_locks.erase(std::remove_if(s_locks.begin(), s_locks.end(), [&](const Lock& l) {
			return l.who.get() == o || (!l.who && sameClass(l, o) && kind == Kind::DOOR);
		}),
			s_locks.end());
		if (!lock)
			continue;
		Lock l;
		l.family = o->family, l.genus = o->genus, l.species = (int)o->species;
		l.x = o->x, l.y = o->y;
		l.who = AgentRef(o);
		s_locks.push_back(l);
		shut(s_locks.back());
	}
	if (lock && kind == Kind::DOOR)
		Achievements::note("under_lock_and_key");
	fmt::print("* {} the {}\n", kind == Kind::DOOR ? (lock ? "Locked" : "Unlocked") : (lock ? "Disabled" : "Enabled"), name);
}

std::string nameFor(Agent* a) {
	const int g = a->genus, s = (int)a->species;
	if (kindOf(a) == Kind::DOOR) {
		if (g == 9 && (s == 7 || s == 8))
			return "submarine doors";
		if (westDoor(a))
			return "airlock";
		if (partnerOf(a) >= 0)
			return groupOf(a).size() > 1 ? "airlock" : "hatch";
		return "door";
	}
	if (!a->injectedFrom.empty())
		return g == 2 ? "lift" : g == 8 ? "teleporter" : "vehicle";
	if (g == 8)
		return "teleporter";
	if (g == 2)
		return s == 150 ? "flying fox" : "lift";
	if ((g == 1 && s == 2) || (g == 6 && s == 406))
		return "submarine";
	if (g == 6) // (405 to 409: Old Albia's, c1-machines.txt)
		return s == 160 ? "cable car" : s == 407 ? "cart" : s == 408 || s == 409 ? "raft" : "boat";
	return "vehicle";
}

Agent* at(int x, int y) {
	if (engine.version != 2)
		return nullptr;
	Agent* top = world.agentAt((unsigned int)x, (unsigned int)y, true);
	if (kindOf(top) != Kind::NONE)
		return top;
	// (behind scenery or an effect drawn over it: a lift's shaft, the water)
	if (top && !(top->family == 1 || (top->family == 2 && (top->genus == 1 || top->genus == 3 || top->genus == 21))))
		return nullptr;
	Agent* best = nullptr;
	for (auto& a : world.agents)
		if (a && x >= a->x && y >= a->y && x < a->x + a->getWidth() && y < a->y + a->getHeight() && kindOf(a.get()) != Kind::NONE &&
			(!best || a->getZOrder() > best->getZOrder()))
			best = a.get();
	return best;
}

bool refuses(Agent* a, unsigned short event, Agent* from) {
	if (s_locks.empty() || s_shutting || (event != 1 && event != 2) || !a || engine.version != 2)
		return false;
	// (its own go-ahead is not a press: a lift answering a call it had)
	if (from != a && locked(a))
		return true;
	// a caller, when all it calls is disabled
	if (a->family != 2 || a->genus != 2)
		return false;
	if (auto* button = dynamic_cast<CallButton*>(a))
		return locked(button->lift.get());
	bool any = false;
	for (auto [g, s] : vehiclesOfCaller(scriptText(a, event)))
		for (auto& v : world.agents) {
			if (!v || v->isDying() || v->family != 3 || v->genus != g || (int)v->species != s)
				continue;
			// (Old Albia's nine lifts are one kind: a button's OV01 is its
			// lift's OV08, c1-lifts.txt)
			if (g == 2 && s == 161 && !(v->var[8] == a->var[1]))
				continue;
			any = true;
			if (!locked(v.get()))
				return false;
		}
	return any;
}

void tick() {
	if (s_locks.empty() || world.tickcount % 10 != 0)
		return;
	for (auto& l : s_locks)
		if (l.who && !l.who->isDying())
			l.x = l.who->x, l.y = l.who->y;
	adopt(200);
	for (auto& l : s_locks)
		if (l.family == 2)
			shut(l);
}

void reset() {
	s_locks.clear();
}

void afterAdditions() {
	adopt(1e9f);
}

void save(std::ostream& out) {
	for (auto& l : s_locks) {
		const bool here = l.who && !l.who->isDying();
		out << fmt::format("objectlock {} {} {} {} {}\n", l.family, l.genus, l.species, here ? l.who->x : l.x, here ? l.who->y : l.y);
	}
}

void readLine(std::istringstream& in) {
	Lock l;
	if (in >> l.family >> l.genus >> l.species >> l.x >> l.y)
		s_locks.push_back(l);
}

} // namespace ObjectLocks
