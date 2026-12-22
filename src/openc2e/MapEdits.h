#pragma once

#include <array>
#include <initializer_list>
#include <iosfwd>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

class Map;
class Room;
class Scriptorium;
class caosVM;

// Room changes made by the scripts of objects the player added, kept with
// the world's save (owner, 2026-12-19).
//
// A load builds the room map again from the world file and then runs the
// Additions, so a room an old COB reshaped during play (Volcano Garden's
// lake: ROOM, SSFC, DELN and SETV DOOR in its install script) came back as
// the world file has it after a reload, while the COB's objects and pictures
// were kept. Now every change the room-map commands make during play is
// noted, compacted to what each part of the map ends up as:
//  - a room's values (its edges, type, floor value, pressure, light,
//    radiation, sources and drop status; temperature and nutrients too, though
//    the save keeps those of every room anyway, room-temp and nutrients
//    lines), each the last one set;
//  - a room's floor line (SSFC), the last one set;
//  - each one-way link from a room to another: there or not, and how open
//    (DELN, SETV DOOR, DOOR, RMND, RMNR), the last state.
// Who made the change decides what is kept. A change made by any object
// saved with the world (owner, 2026-12-19: "apply that change across the
// board"): one the player added from the Agent Injector, or the world's own
// (an airlock's doors, a machine that opens a way), or by a COB's install or
// removal script run from the injector, is kept. A change made by an object
// the Additions make at each load (their watchers, such as the Flood
// Volcano's), or by a script with no object, drops what was kept for that
// part, since the load makes those again itself; a "change" that leaves a value as it was (a watcher passing a
// room's other values back with ROOM) changes nothing. Nothing is noted while
// a world loads (the Additions, the built-in objects, the replay itself).
//
// At load (Engine::initialSetup) the kept changes are put back once the
// Additions and the watchers run at load have run, so the map is as it was
// when saved, whichever was added first.
//
// The same COB's timer also took scripts away with SCRX (the volcano's
// flame, its hatch, the lava bubbles), which a load installed again from the
// world file. Scripts the player's objects take away are noted too, and
// taken away again at load once every script is installed (forgotten when a
// script of that kind is installed again during play).
namespace MapEdits {

// a room's values, as ROOM (C2) sets them
enum Field {
	Left,
	Top,
	Right,
	Bottom,
	Type,
	FloorValue,
	Organic,
	Inorganic,
	Temperature,
	Pressure,
	Light,
	Radiation,
	HeatSource,
	PressureSource,
	LightSource,
	RadiationSource,
	DropStatus,
	FieldCount
};
// the names used in the save (map-room lines)
const char* fieldName(int f);

using FloorPoints = std::vector<std::pair<unsigned int, unsigned int>>;

// one link from a room to another
struct DoorState {
	bool present = false;
	int perm = 0;
	bool everOpen = false;
	bool operator==(const DoorState& o) const { return present == o.present && (!present || (perm == o.perm && everOpen == o.everOpen)); }
};

// what of a room the record follows, at one moment
struct RoomState {
	bool exists = false;
	std::array<int, FieldCount> value{};
	FloorPoints floor;
	std::map<unsigned int, DoorState> doors; // by the other room's number
};
RoomState capture(const std::shared_ptr<Room>& r);

struct RoomEdit {
	std::array<int, FieldCount> value{};
	unsigned int mask = 0; // the fields kept (1 << Field)
	bool created = false; // made by a script (ROOM with a new number)
};

class Log {
  public:
	std::map<unsigned int, RoomEdit> rooms;
	std::map<unsigned int, FloorPoints> floors;
	std::map<std::pair<unsigned int, unsigned int>, DoorState> doors; // (from, to)
	std::set<std::array<int, 4>> removedScripts; // family, genus, species, event

	bool empty() const { return rooms.empty() && floors.empty() && doors.empty() && removedScripts.empty(); }
	void clear();

	// what changed in one room between two moments: kept when the player's
	// object made it, otherwise forgotten
	void noteChanges(unsigned int room, const RoomState& before, const RoomState& after, bool keep);

	// a script taken away (SCRX) or installed during play
	void noteScriptRemoved(int family, int genus, int species, int event, bool keep);
	void noteScriptInstalled(int family, int genus, int species, int event);

	// state.txt lines (map-room, map-floor, map-door, map-scrx)
	void write(std::ostream& out) const;
	// one line, its keyword already read; false if the keyword is not ours
	bool readLine(const std::string& key, std::istream& rest);

	// The kept changes put on the map. A room the record has but the map has
	// not is made (when a script made it) or skipped; a room's temperature
	// and nutrients are only set on a room made here (the save puts back
	// every other room's own). Returns how many changes were made.
	int replay(Map& map) const;
	// the scripts taken away again; returns how many were there
	int replayScripts(Scriptorium& scripts) const;
};

// this world's record
Log& current();

// The rooms as the world file and the Additions have them, noted at each load
// before the watchers and what the save puts back (Engine::initialSetup), so
// a COB's own can be undone (RMOG; Volcano Garden's remover left its lake;
// owner, 2026-12-21).
void noteOriginals(const Map& map);
// Puts one room back so: its edges, values, floor line and links both ways,
// and forgets what was kept for it. Its temperature stays, and its nutrients
// go back to the level they settle toward. The doorways of the volcano's
// hatches and airlocks are left to their doors. False if it was not noted.
bool restoreOriginal(Map& map, unsigned int room);

// whether changes are noted (off until a world has finished loading)
bool recording();
void setRecording(bool on);

// while a COB's install or removal script runs from the Agent Injector
struct PlayerCobScope {
	PlayerCobScope();
	~PlayerCobScope();
	PlayerCobScope(const PlayerCobScope&) = delete;
	PlayerCobScope& operator=(const PlayerCobScope&) = delete;
};

// Around a room-map command: the rooms it may change, compared before and
// after (the destructor notes the difference). Does nothing unless recording.
class Watch {
  public:
	Watch(caosVM* vm, std::initializer_list<std::shared_ptr<Room>> rooms);
	// by number, for ROOM, which may make the room
	Watch(caosVM* vm, int roomno);
	~Watch();
	Watch(const Watch&) = delete;
	Watch& operator=(const Watch&) = delete;

  private:
	bool active = false;
	bool keep = false;
	std::vector<std::pair<unsigned int, RoomState>> before;
	void start(caosVM* vm);
};

// whether a change made now, by this script, is kept: its object is saved
// with the world (not one the Additions make), or a COB from the injector
bool playersChange(caosVM* vm);

} // namespace MapEdits
