#include "MapEdits.h"

#include "Agent.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "Scriptorium.h"
#include "World.h"
#include "caosVM.h"

#include <algorithm>
#include <cstdlib>
#include <fmt/core.h>
#include <istream>
#include <ostream>
#include <set>

namespace MapEdits {

static const char* const s_fieldNames[FieldCount] = {
	"left", "top", "right", "bottom", "type", "floorvalue", "organic", "inorganic", "temperature",
	"pressure", "light", "radiation", "heatsource", "pressuresource", "lightsource", "radiationsource",
	"dropstatus"};

static constexpr unsigned int GEOMETRY = (1u << Left) | (1u << Top) | (1u << Right) | (1u << Bottom);

const char* fieldName(int f) {
	return f >= 0 && f < FieldCount ? s_fieldNames[f] : "";
}

static int getField(const Room& r, int f) {
	switch (f) {
		case Left: return (int)r.x_left;
		case Top: return (int)r.y_left_ceiling;
		case Right: return (int)r.x_right;
		case Bottom: return (int)r.y_left_floor;
		case Type: return r.type;
		case FloorValue: return r.floorvalue;
		case Organic: return r.ontr;
		case Inorganic: return r.intr;
		case Temperature: return r.temp;
		case Pressure: return r.pres;
		case Light: return r.lite;
		case Radiation: return r.radn;
		case HeatSource: return r.hsrc;
		case PressureSource: return r.psrc;
		case LightSource: return r.lsrc;
		case RadiationSource: return r.rsrc;
		case DropStatus: return r.dropstatus;
	}
	return 0;
}

// (the edges are set together, with setBounds)
static void setField(Room& r, int f, int v) {
	switch (f) {
		case Type: r.type = v; break;
		case FloorValue: r.floorvalue = v; break;
		case Organic: r.ontr = v; break;
		case Inorganic: r.intr = v; break;
		case Temperature: r.temp = v; break;
		case Pressure: r.pres = v; break;
		case Light: r.lite = v; break;
		case Radiation: r.radn = v; break;
		case HeatSource: r.hsrc = v; break;
		case PressureSource: r.psrc = v; break;
		case LightSource: r.lsrc = v; break;
		case RadiationSource: r.rsrc = v; break;
		case DropStatus: r.dropstatus = v; break;
		default: break;
	}
}

RoomState capture(const std::shared_ptr<Room>& r) {
	RoomState s;
	if (!r)
		return s;
	s.exists = true;
	for (int f = 0; f < FieldCount; f++)
		s.value[f] = getField(*r, f);
	s.floor = r->floorpoints;
	r->forEachDoor([&](const std::shared_ptr<Room>& other, const RoomDoor& d) {
		s.doors[other->id] = DoorState{true, d.perm, d.everOpen};
	});
	return s;
}

void Log::clear() {
	rooms.clear();
	floors.clear();
	doors.clear();
	removedScripts.clear();
}

void Log::noteScriptRemoved(int family, int genus, int species, int event, bool keep) {
	if (keep)
		removedScripts.insert({family, genus, species, event});
}

void Log::noteScriptInstalled(int family, int genus, int species, int event) {
	removedScripts.erase({family, genus, species, event});
}

int Log::replayScripts(Scriptorium& scripts) const {
	int n = 0;
	for (auto& k : removedScripts)
		if (scripts.delScript(k[0], k[1], k[2], k[3]))
			n++;
	return n;
}

void Log::noteChanges(unsigned int room, const RoomState& before, const RoomState& after, bool keep) {
	if (!after.exists)
		return;
	const bool made = !before.exists;
	if (made && !keep)
		return; // (a room only the world's own scripts made: nothing to keep)

	// the room's values
	auto it = rooms.find(room);
	if (made) {
		RoomEdit& e = rooms[room];
		e.created = true;
		e.value = after.value;
		e.mask = (1u << FieldCount) - 1;
	} else {
		for (int f = 0; f < FieldCount; f++) {
			if (before.value[f] == after.value[f])
				continue;
			if (keep) {
				RoomEdit& e = rooms[room];
				e.value[f] = after.value[f];
				e.mask |= 1u << f;
				it = rooms.find(room);
			} else if (it != rooms.end()) {
				if (it->second.created) {
					// (a room a script made is made again at load: it keeps
					// every value, whoever set it last)
					it->second.value[f] = after.value[f];
				} else {
					it->second.mask &= ~(1u << f);
					if (!it->second.mask) {
						rooms.erase(it);
						it = rooms.end();
					}
				}
			}
		}
	}

	// its floor line
	if (made || before.floor != after.floor) {
		if (keep || (rooms.count(room) && rooms[room].created))
			floors[room] = after.floor;
		else
			floors.erase(room);
	}

	// its own links
	std::set<unsigned int> others;
	for (auto& kv : before.doors)
		others.insert(kv.first);
	for (auto& kv : after.doors)
		others.insert(kv.first);
	for (unsigned int o : others) {
		auto b = before.doors.find(o), a = after.doors.find(o);
		DoorState bs = b == before.doors.end() ? DoorState() : b->second;
		DoorState as = a == after.doors.end() ? DoorState() : a->second;
		if (bs.present == as.present && (!as.present || bs.perm == as.perm))
			continue;
		if (keep)
			doors[{room, o}] = as;
		else
			doors.erase({room, o});
	}
}

void Log::write(std::ostream& out) const {
	for (auto& [id, e] : rooms) {
		out << "map-room " << id << " " << (e.created ? 1 : 0);
		for (int f = 0; f < FieldCount; f++)
			if (e.mask & (1u << f))
				out << " " << s_fieldNames[f] << " " << e.value[f];
		out << "\n";
	}
	for (auto& [id, pts] : floors) {
		out << "map-floor " << id << " " << pts.size();
		for (auto& p : pts)
			out << " " << p.first << " " << p.second;
		out << "\n";
	}
	for (auto& k : removedScripts)
		out << "map-scrx " << k[0] << " " << k[1] << " " << k[2] << " " << k[3] << "\n";
	for (auto& [k, d] : doors) {
		if (d.present)
			out << "map-door " << k.first << " " << k.second << " " << d.perm << " " << (d.everOpen ? 1 : 0) << "\n";
		else
			out << "map-door " << k.first << " " << k.second << " -\n";
	}
}

// The doorways of the volcano's two hatches and of the outer doors its
// airlocks have while it is flooded. The Additions make those doors again at
// every load, always the same way (volcano-passage.cos: open;
// volcano-waterlocks.cos: hatches shut, outer doors open), so a doorway kept
// from play did not fit its door: a world saved with an airlock changed over
// came back with the hatches shut and their doorways open (2026-12-21). What
// a save has for them is passed over.
static bool doorwayMadeAtLoad(unsigned int from, unsigned int to) {
	static const unsigned int pairs[][2] = {{162, 212}, {212, 163}, {167, 213}, {213, 105}};
	for (auto& p : pairs)
		if ((from == p[0] && to == p[1]) || (from == p[1] && to == p[0]))
			return true;
	return false;
}

bool Log::readLine(const std::string& key, std::istream& l) {
	if (key == "map-room") {
		unsigned int id;
		int created;
		if (!(l >> id >> created))
			return true;
		RoomEdit e;
		e.created = created != 0;
		std::string name;
		int v;
		while (l >> name >> v)
			for (int f = 0; f < FieldCount; f++)
				if (name == s_fieldNames[f]) {
					e.value[f] = v;
					e.mask |= 1u << f;
				}
		if (e.mask || e.created)
			rooms[id] = e;
		return true;
	}
	if (key == "map-floor") {
		unsigned int id;
		size_t n;
		if (!(l >> id >> n) || n > 10000)
			return true;
		FloorPoints pts;
		for (size_t i = 0; i < n; i++) {
			unsigned int x, y;
			if (!(l >> x >> y))
				return true; // (a cut line: left out)
			pts.push_back({x, y});
		}
		floors[id] = pts;
		return true;
	}
	if (key == "map-scrx") {
		std::array<int, 4> k;
		if (l >> k[0] >> k[1] >> k[2] >> k[3])
		{
			// (Volcano Garden took away the push script of the volcano's
			// southwest hatch and the timers of its flame, lava and steam.
			// They stay now, script-patches.txt, so a world saved before
			// that gets them back; owner, 2026-12-21)
			static const std::set<std::array<int, 4>> garden = {{2, 9, 10, 1}, {2, 3, 14, 9}, {2, 3, 15, 9}, {2, 3, 16, 9}, {2, 3, 17, 9}};
			if (!garden.count(k))
				removedScripts.insert(k);
		}
		return true;
	}
	if (key == "map-door") {
		unsigned int from, to;
		std::string perm;
		if (!(l >> from >> to >> perm))
			return true;
		DoorState d;
		if (perm != "-") {
			int everOpen = 0;
			l >> everOpen;
			d.present = true;
			d.perm = std::atoi(perm.c_str());
			d.everOpen = everOpen != 0;
		}
		if (!doorwayMadeAtLoad(from, to))
			doors[{from, to}] = d;
		return true;
	}
	return false;
}

int Log::replay(Map& map) const {
	int n = 0;
	std::set<unsigned int> made;
	for (auto& [id, e] : rooms) {
		std::shared_ptr<Room> r = map.getRoom(id);
		if (!r) {
			// a room a script made: made again, as ROOM makes one
			if (!e.created || (e.mask & GEOMETRY) != GEOMETRY)
				continue;
			int l = e.value[Left], t = e.value[Top], rt = e.value[Right], b = e.value[Bottom];
			MetaRoom* m = map.metaRoomAt((unsigned int)((l + rt) / 2), (unsigned int)((t + b) / 2));
			if (!m) {
				fmt::print("* Script room change: room {} is in no metaroom, not made again\n", id);
				continue;
			}
			r = std::make_shared<Room>(l, rt, t, t, b, b);
			m->addRoom(r);
			r->id = id;
			if (map.room_base <= id)
				map.room_base = id + 1;
			made.insert(id);
		}
		if (e.mask & GEOMETRY) {
			auto pick = [&](int f) { return (unsigned int)((e.mask & (1u << f)) ? e.value[f] : getField(*r, f)); };
			unsigned int l = pick(Left), t = pick(Top), rt = pick(Right), b = pick(Bottom);
			r->setBounds(l, rt, t, t, b, b);
		}
		for (int f = Type; f < FieldCount; f++) {
			if (!(e.mask & (1u << f)))
				continue;
			// (the save puts back every room's own temperature and nutrients,
			// as they were, not as a script last set them)
			if ((f == Temperature || f == Organic || f == Inorganic) && !made.count(id))
				continue;
			setField(*r, f, e.value[f]);
		}
		n++;
	}
	for (auto& [id, pts] : floors)
		if (std::shared_ptr<Room> r = map.getRoom(id)) {
			r->floorpoints = pts;
			n++;
		}
	for (auto& [k, d] : doors) {
		std::shared_ptr<Room> from = map.getRoom(k.first), to = map.getRoom(k.second);
		if (!from || !to)
			continue;
		if (d.present)
			map.setOwnDoor(from, to, d.perm, d.everOpen);
		else
			map.removeOwnDoor(from, to);
		n++;
	}
	return n;
}

Log& current() {
	static Log log;
	return log;
}

static std::map<unsigned int, RoomState> s_originals;

void noteOriginals(const Map& map) {
	s_originals.clear();
	for (auto& r : const_cast<Map&>(map).getRooms())
		if (r)
			s_originals[r->id] = capture(r);
}

bool restoreOriginal(Map& map, unsigned int room) {
	auto it = s_originals.find(room);
	std::shared_ptr<Room> r = map.getRoom(room);
	if (!r || it == s_originals.end())
		return false;
	const RoomState& o = it->second;
	r->setBounds(o.value[Left], o.value[Right], o.value[Top], o.value[Top], o.value[Bottom], o.value[Bottom]);
	for (int f = Type; f < FieldCount; f++)
		if (f != Temperature && f != Organic && f != Inorganic)
			setField(*r, f, o.value[f]);
	r->ontr = r->ontrBase >= 0 ? r->ontrBase : o.value[Organic];
	r->intr = r->intrBase >= 0 ? r->intrBase : o.value[Inorganic];
	r->floorpoints = o.floor;

	Log& log = current();
	log.rooms.erase(room);
	log.floors.erase(room);
	// one link, from one room to another, as it was
	auto link = [&](unsigned int from, unsigned int to) {
		if (doorwayMadeAtLoad(from, to))
			return;
		auto a = map.getRoom(from), b = map.getRoom(to);
		auto s = s_originals.find(from);
		if (!a || !b || s == s_originals.end())
			return;
		auto d = s->second.doors.find(to);
		if (d != s->second.doors.end() && d->second.present)
			map.setOwnDoor(a, b, d->second.perm, d->second.everOpen);
		else
			map.removeOwnDoor(a, b);
		log.doors.erase({from, to});
	};
	std::set<unsigned int> others;
	for (auto& kv : o.doors)
		others.insert(kv.first);
	for (auto& kv : capture(r).doors)
		others.insert(kv.first);
	for (auto& [id, s] : s_originals)
		if (s.doors.count(room))
			others.insert(id);
	for (unsigned int other : others) {
		link(room, other);
		link(other, room);
	}
	return true;
}

static bool s_recording = false;
static int s_playerCob = 0;

bool recording() {
	return s_recording;
}

void setRecording(bool on) {
	s_recording = on;
}

PlayerCobScope::PlayerCobScope() {
	s_playerCob++;
}

PlayerCobScope::~PlayerCobScope() {
	s_playerCob--;
}

bool playersChange(caosVM* vm) {
	if (s_playerCob > 0)
		return true;
	// (owner, 2026-12-19: room changes are kept "across the board", as the
	// Flood Volcano's are made to load properly: every object saved with the
	// world keeps the rooms it changed, the world's own as well as the
	// injected; only the objects the Additions make at each load, whose
	// changes that load makes again, and scripts with no object, are not)
	Agent* owner = vm ? (Agent*)vm->owner : nullptr;
	return owner && !owner->fromAddition;
}

void Watch::start(caosVM* vm) {
	active = s_recording && world.map;
	if (active)
		keep = playersChange(vm);
}

Watch::Watch(caosVM* vm, std::initializer_list<std::shared_ptr<Room>> rs) {
	start(vm);
	if (!active)
		return;
	for (auto& r : rs)
		if (r && std::none_of(before.begin(), before.end(), [&](auto& b) { return b.first == r->id; }))
			before.emplace_back(r->id, capture(r));
}

Watch::Watch(caosVM* vm, int roomno) {
	start(vm);
	if (!active || roomno < 0)
		return;
	before.emplace_back((unsigned int)roomno, capture(world.map->getRoom((unsigned int)roomno)));
}

Watch::~Watch() {
	if (!active || !world.map)
		return;
	try {
		for (auto& [id, b] : before)
			current().noteChanges(id, b, capture(world.map->getRoom(id)), keep);
	} catch (...) {
		// (never from a destructor)
	}
}

} // namespace MapEdits
