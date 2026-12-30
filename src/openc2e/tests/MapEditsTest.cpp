// Room changes made by the player's objects, kept with the world's save
// (MapEdits.h): what is noted and what is forgotten, the save's lines, and
// the replay at load.
#include "common/creaturesImage.h"
#include "openc2e/Agent.h"
#include "openc2e/Map.h"
#include "openc2e/MapEdits.h"
#include "openc2e/MetaRoom.h"
#include "openc2e/Room.h"
#include "openc2e/Scriptorium.h"
#include "openc2e/World.h"
#include "openc2e/caosScript.h"
#include "openc2e/caosVM.h"
#include "openc2e/imageManager.h"
#include "openc2e/tests/Openc2eTestHelper.h"

#include <gtest/gtest.h>
#include <sstream>

using namespace MapEdits;

namespace {

// a small map: one metaroom, rooms 1 (left), 2 (right of it) and 3 (below 1)
void buildMap() {
	world.map->Reset();
	world.map->room_base = 0;
	world.map->metaroom_base = 0;
	MetaRoom* m = world.map->addMetaRoom(0, 0, 1000, 1000, "");
	auto add = [&](unsigned int id, int l, int t, int r, int b) {
		auto room = std::make_shared<Room>(l, r, t, t, b, b);
		m->addRoom(room);
		room->id = id;
		if (world.map->room_base <= id)
			world.map->room_base = id + 1;
		return room;
	};
	auto r1 = add(1, 0, 0, 100, 100);
	auto r2 = add(2, 100, 0, 200, 100);
	auto r3 = add(3, 0, 100, 100, 200);
	r1->temp = r2->temp = r3->temp = 100;
	world.map->setDoorPerm(r1, r2, 255);
	world.map->setDoorPerm(r1, r3, 100);
}

void runC2(const std::string& text) {
	caosScript script("c2", "");
	script.parse(text);
	caosVM vm(nullptr);
	try {
		vm.runEntirely(script.installer);
	} catch (caosException& e) {
		ADD_FAILURE() << e.prettyPrint();
	}
}

// every room's state, for comparing two maps
std::map<unsigned int, RoomState> snapshot() {
	std::map<unsigned int, RoomState> out;
	for (auto& r : world.map->getRooms())
		out[r->id] = capture(r);
	return out;
}

class MapEditsTest : public ::testing::Test {
  protected:
	void SetUp() override {
		current().clear();
		setRecording(true);
		buildMap();
	}
	void TearDown() override {
		setRecording(false);
		current().clear();
		world.map->Reset();
		world.map->room_base = 0;
		world.map->metaroom_base = 0;
	}
};

RoomState state(int type, int top = 0) {
	RoomState s;
	s.exists = true;
	s.value[Type] = type;
	s.value[Top] = top;
	return s;
}

} // namespace

TEST(MapEditsLog, ThePlayersChangeIsKeptTheLastValueWins) {
	Log log;
	log.noteChanges(5, state(0), state(2), true);
	log.noteChanges(5, state(2), state(1), true);
	ASSERT_EQ(log.rooms.count(5), 1u);
	EXPECT_EQ(log.rooms[5].value[Type], 1);
	EXPECT_EQ(log.rooms[5].mask, 1u << Type);
}

TEST(MapEditsLog, AnotherScriptsChangeDropsWhatWasKept) {
	Log log;
	log.noteChanges(5, state(0, 10), state(2, 20), true); // type and top
	log.noteChanges(5, state(2, 20), state(2, 30), false); // a watcher moves the top
	ASSERT_EQ(log.rooms.count(5), 1u);
	EXPECT_EQ(log.rooms[5].mask, 1u << Type); // (the top is the watcher's again)
	log.noteChanges(5, state(2, 30), state(0, 30), false);
	EXPECT_EQ(log.rooms.count(5), 0u);
}

TEST(MapEditsLog, AValuePassedBackUnchangedIsNoChange) {
	Log log;
	log.noteChanges(5, state(0), state(2), true);
	log.noteChanges(5, state(2), state(2), false); // (ROOM giving the room's own type back)
	EXPECT_EQ(log.rooms.count(5), 1u);
}

TEST(MapEditsLog, OtherScriptsChangesAreNeverKept) {
	Log log;
	log.noteChanges(5, state(0), state(2), false);
	RoomState before = state(0), after = state(0);
	before.doors[6] = DoorState{true, 0, false};
	after.doors[6] = DoorState{true, 255, true};
	after.floor = {{0, 0}, {10, 5}};
	log.noteChanges(5, before, after, false);
	EXPECT_TRUE(log.empty());
}

TEST(MapEditsLog, LinksAreKeptOneWayEachTheLastState) {
	Log log;
	RoomState a = state(0), b = state(0), c = state(0);
	a.doors[6] = DoorState{true, 255, true};
	a.doors[7] = DoorState{true, 0, false};
	b.doors[7] = DoorState{true, 0, false}; // the link to 6 taken away (DELN)
	log.noteChanges(5, a, b, true);
	ASSERT_EQ(log.doors.size(), 1u);
	EXPECT_FALSE((log.doors[{5, 6}]).present);
	c.doors[6] = DoorState{true, 40, true}; // made again, and 7's gone
	log.noteChanges(5, b, c, true);
	EXPECT_TRUE((log.doors[{5, 6}]).present);
	EXPECT_EQ((log.doors[{5, 6}]).perm, 40);
	EXPECT_FALSE((log.doors[{5, 7}]).present);
	// a door the world's own object then shuts is the world's again
	RoomState d = c;
	d.doors[6].perm = 0;
	log.noteChanges(5, c, d, false);
	EXPECT_EQ(log.doors.count(std::make_pair(5u, 6u)), 0u);
	EXPECT_EQ(log.doors.count(std::make_pair(5u, 7u)), 1u);
}

TEST(MapEditsLog, ARoomAScriptMadeKeepsEveryValue) {
	Log log;
	RoomState none, made = state(2, 50);
	made.value[Left] = 10;
	log.noteChanges(9, none, made, true);
	ASSERT_EQ(log.rooms.count(9), 1u);
	EXPECT_TRUE(log.rooms[9].created);
	RoomState later = made;
	later.value[Top] = 60;
	log.noteChanges(9, made, later, false); // (changed by another script: still made again, as it is)
	EXPECT_EQ(log.rooms[9].value[Top], 60);
	EXPECT_EQ(log.rooms[9].mask, (1u << FieldCount) - 1);
}

TEST(MapEditsLog, SavedLinesReadBackTheSame) {
	Log log;
	RoomEdit e;
	e.value[Left] = 6930;
	e.value[Type] = 2;
	e.value[RadiationSource] = 7;
	e.mask = (1u << Left) | (1u << Type) | (1u << RadiationSource);
	log.rooms[164] = e;
	RoomEdit made;
	made.created = true;
	made.mask = (1u << FieldCount) - 1;
	made.value[Bottom] = 400;
	log.rooms[300] = made;
	log.floors[168] = {{0, 0}, {80, 20}, {359, 30}};
	log.floors[12] = {}; // (SSFC with no points)
	log.doors[{164, 168}] = DoorState{};
	log.doors[{166, 167}] = DoorState{true, 0, true};

	std::stringstream out;
	log.write(out);
	Log back;
	std::string line;
	while (std::getline(out, line)) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(back.readLine(key, l)) << line;
	}
	EXPECT_EQ(back.rooms.size(), 2u);
	EXPECT_EQ(back.rooms[164].mask, e.mask);
	EXPECT_EQ(back.rooms[164].value[RadiationSource], 7);
	EXPECT_FALSE(back.rooms[164].created);
	EXPECT_TRUE(back.rooms[300].created);
	EXPECT_EQ(back.rooms[300].value[Bottom], 400);
	EXPECT_EQ(back.floors, log.floors);
	EXPECT_EQ(back.doors.size(), 2u);
	EXPECT_FALSE((back.doors[{164, 168}]).present);
	EXPECT_TRUE((back.doors[{166, 167}]) == (DoorState{true, 0, true}));

	std::istringstream other("1 2 3");
	EXPECT_FALSE(back.readLine("room-temp", other));
}

TEST(MapEditsLog, AnOldSaveHasNoLines) {
	Log log;
	std::stringstream out;
	log.write(out);
	EXPECT_EQ(out.str(), "");
}

// The whole round: an injected object's script reshapes rooms (as Volcano
// Garden's install script does), a watcher of ours then changes some of it,
// the save is written; the map is built again from scratch, the watcher's
// own change made again at load (as our additions do), and the replay
// brings back exactly the live rooms.
// Volcano Garden took away the volcano's southwest hatch's push script; the
// hatch stays now, so a world saved before that has it again
TEST(MapEditsLog, TheVolcanoHatchKeepsItsScript) {
	Log log;
	for (const char* k : {"2 9 10 1", "2 3 14 9", "2 3 17 9", "2 3 99 9"}) {
		std::istringstream l(k);
		EXPECT_TRUE(log.readLine("map-scrx", l));
	}
	EXPECT_EQ(log.removedScripts.size(), 1u);
	EXPECT_TRUE(log.removedScripts.count({2, 3, 99, 9}));
}

// the volcano's hatches and airlock doors are made again at every load, so
// their doorways are not put back from a save (either way round)
TEST(MapEditsLog, TheVolcanoAirlocksDoorwaysAreNotPutBack) {
	Log log;
	for (const char* k : {"212 163 255 1", "163 212 255 1", "162 212 0 1", "167 213 255 1", "105 213 0 1", "167 166 0 1"}) {
		std::istringstream l(k);
		EXPECT_TRUE(log.readLine("map-door", l));
	}
	ASSERT_EQ(log.doors.size(), 1u);
	EXPECT_TRUE(log.doors.count({167, 166}));
}

// the rock under the west dock (room 31) is a water room with every doorway
// shut: nothing swims in it. A door that a script opens is another matter.
TEST_F(MapEditsTest, ShutForGood) {
	auto r1 = world.map->getRoom(1), r3 = world.map->getRoom(3);
	EXPECT_FALSE(r3->shutForGood());
	auto alone = std::make_shared<Room>(0, 10, 0, 0, 10, 10);
	EXPECT_FALSE(alone->shutForGood()); // (no doorways: not known to be rock)
	world.map->setDoorPerm(r1, r3, 0);
	EXPECT_FALSE(r3->shutForGood()); // (it has been open: an airlock's)
	auto a = std::make_shared<Room>(200, 300, 0, 0, 100, 100);
	world.map->getMetaRoom(0)->addRoom(a);
	world.map->setDoorPerm(world.map->getRoom(2), a, 0);
	EXPECT_TRUE(a->shutForGood());
	world.map->markDoorOpenable(world.map->getRoom(2), a);
	EXPECT_FALSE(a->shutForGood());
}

TEST_F(MapEditsTest, ReplayBringsBackTheLiveRooms) {
	{
		PlayerCobScope players;
		runC2("room 1 0 0 100 90 2 0 0 0 173 200 71 108 0 0 0 7 1 "
			  "ssfc 1 3 0 0 50 20 100 10 "
			  "deln 1 3 "
			  "setv door 1 1 2 40 "
			  "room 7 300 300 400 400 2 0 0 0 150 200 0 0 0 0 0 0 1");
	}
	// the watcher (not the player's): the top of room 1 and its type
	runC2("room 1 0 10 100 90 2 0 0 0 173 200 71 108 0 0 0 7 1");
	runC2("room 1 room 1 0 room 1 1 room 1 2 room 1 3 0 room 1 5 room 1 6 room 1 7 room 1 8 room 1 9 room 1 12 room 1 13 room 1 14 room 1 15 room 1 16 room 1 17 room 1 19");
	auto live = snapshot();
	ASSERT_EQ(live.count(7), 1u);
	EXPECT_EQ(live[1].value[Top], 10);
	EXPECT_EQ(live[1].value[Type], 0);
	EXPECT_EQ(live[1].doors.count(3), 0u); // (DELN 1 3: room 1's link down)
	EXPECT_EQ(live[3].doors.count(1), 1u); // (room 3's link back is kept)

	std::stringstream saved;
	current().write(saved);

	// the load: the world file's map, our additions' change, then the replay
	setRecording(false);
	buildMap();
	runC2("room 1 0 10 100 100 0 0 0 0 100 0 0 0 0 0 0 0 0");
	Log back;
	std::string line;
	while (std::getline(saved, line)) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		back.readLine(key, l);
	}
	EXPECT_GT(back.replay(*world.map), 0);
	auto reloaded = snapshot();
	ASSERT_EQ(reloaded.size(), live.size());
	for (auto& [id, s] : live) {
		const RoomState& r = reloaded[id];
		for (int f = 0; f < FieldCount; f++) {
			if (f == Temperature || f == Organic || f == Inorganic)
				continue; // (the save keeps every room's own: room-temp, nutrients)
			EXPECT_EQ(r.value[f], s.value[f]) << "room " << id << " " << fieldName(f);
		}
		EXPECT_EQ(r.floor, s.floor) << "room " << id;
		EXPECT_EQ(r.doors.size(), s.doors.size()) << "room " << id;
		for (auto& [o, d] : s.doors) {
			ASSERT_EQ(r.doors.count(o), 1u) << id << " to " << o;
			EXPECT_EQ(r.doors.at(o).perm, d.perm) << id << " to " << o;
		}
	}
	EXPECT_EQ(reloaded[7].value[Temperature], 150); // (a room made again: as made)
}

TEST_F(MapEditsTest, AReplayedRoomKeepsTheTemperatureTheSaveGives) {
	{
		PlayerCobScope players;
		runC2("room 2 100 0 200 100 2 0 5 6 173 200 0 0 0 0 0 0 1");
	}
	std::stringstream saved;
	current().write(saved);
	setRecording(false);
	buildMap();
	auto r2 = world.map->getRoom(2);
	r2->temp = 140; // (as the room-temp line put it)
	r2->ontr = 33;
	Log back;
	std::string key;
	saved >> key;
	back.readLine(key, saved);
	back.replay(*world.map);
	EXPECT_EQ(r2->type, 2);
	EXPECT_EQ(r2->pres, 200);
	EXPECT_EQ(r2->temp, 140);
	EXPECT_EQ(r2->ontr, 33);
}

// RMOG: a room as it was before a COB changed it, with nothing kept for it
TEST_F(MapEditsTest, ARoomIsPutBackAsItWas) {
	noteOriginals(*world.map);
	const RoomState one = capture(world.map->getRoom(1)), three = capture(world.map->getRoom(3));
	{
		PlayerCobScope players;
		runC2("room 1 0 0 100 90 2 0 0 0 173 200 71 108 0 0 0 7 1 ssfc 1 2 0 10 100 20 deln 1 3 setv door 0 1 2 0");
	}
	EXPECT_FALSE(current().empty());
	EXPECT_NE(capture(world.map->getRoom(1)).value, one.value);
	runC2("rmog 1");
	const RoomState back = capture(world.map->getRoom(1));
	for (int f = 0; f < FieldCount; f++)
		if (f != Temperature) // (it stays)
			EXPECT_EQ(back.value[f], one.value[f]) << fieldName(f);
	EXPECT_EQ(back.floor, one.floor);
	EXPECT_EQ(back.doors, one.doors);
	EXPECT_EQ(capture(world.map->getRoom(3)).doors, three.doors);
	EXPECT_TRUE(current().empty());
	runC2("rmog 999"); // (no such room: nothing)
}

TEST_F(MapEditsTest, NothingIsNotedWhileNotRecordingOrForAnotherScript) {
	setRecording(false);
	{
		PlayerCobScope players;
		runC2("room 1 0 0 100 90 2 0 0 0 173 200 71 108 0 0 0 7 1");
	}
	EXPECT_TRUE(current().empty());
	setRecording(true);
	runC2("room 1 0 0 100 80 2 0 0 0 173 200 71 108 0 0 0 7 1 setv door 0 1 2 0");
	EXPECT_TRUE(current().empty());
}

// (owner, 2026-12-19: kept "across the board") the world's own objects'
// changes are kept as the injected ones' are; the Additions' objects' and
// a script's with no object are not
TEST_F(MapEditsTest, EverySavedObjectsChangesAreKept) {
	auto sprite = Openc2eTestHelper::addBlnkSprite();
	runC2("new: simp blnk 1 0 0 0 setv cls2 2 3 4");
	std::shared_ptr<Agent> made;
	for (auto& a : world.agents)
		if (a && a->family == 2 && a->genus == 3 && a->species == 4)
			made = a;
	ASSERT_TRUE(made);
	{
		caosVM vm(made);
		EXPECT_TRUE(playersChange(&vm)); // (the world's own)
		made->fromAddition = true;
		EXPECT_FALSE(playersChange(&vm)); // (one the Additions make)
	}
	EXPECT_FALSE(playersChange(nullptr));
	made->kill();
}

TEST_F(MapEditsTest, RoomValuesSetThroughAnObjectAreNoted) {
	auto sprite = Openc2eTestHelper::addBlnkSprite(); // (the marker's picture, held for the test)
	{
		PlayerCobScope players;
		runC2("new: simp blnk 1 0 0 0 mvto 30 40 setv rtyp 2 setv hsrc 130 setv rsrc 0 kill targ");
	}
	ASSERT_EQ(current().rooms.count(1), 1u);
	EXPECT_EQ(current().rooms[1].value[Type], 2);
	EXPECT_EQ(current().rooms[1].value[HeatSource], 130);
	EXPECT_EQ(current().rooms[1].mask, (1u << Type) | (1u << HeatSource)); // (rsrc was 0 already)
}

// Volcano Garden's timer takes the volcano flame's timer script away (SCRX);
// the load installs it again from the world file, and then takes it away.
TEST_F(MapEditsTest, ScriptsTheyTookAwayAreTakenAwayAgainAtLoad) {
	auto install = [](const std::string& text) {
		caosScript script("c2", "");
		script.parse(text);
		script.installScripts();
	};
	install("scrp 2 3 99 9 setv va00 1 endm");
	ASSERT_TRUE(world.scriptorium->hasOwnScript(2, 3, 99, 9));
	runC2("scrx 2 3 99 9"); // (not the player's: not kept)
	EXPECT_TRUE(current().removedScripts.empty());
	install("scrp 2 3 99 9 setv va00 1 endm");
	{
		PlayerCobScope players;
		runC2("scrx 2 3 99 9");
	}
	ASSERT_EQ(current().removedScripts.size(), 1u);

	std::stringstream saved;
	current().write(saved);
	EXPECT_EQ(saved.str(), "map-scrx 2 3 99 9\n");
	Log back;
	std::string key;
	saved >> key;
	EXPECT_TRUE(back.readLine(key, saved));

	// the load: the script in again (not noted while loading), then taken away
	setRecording(false);
	install("scrp 2 3 99 9 setv va00 1 endm");
	setRecording(true);
	EXPECT_EQ(back.replayScripts(*world.scriptorium), 1);
	EXPECT_FALSE(world.scriptorium->hasOwnScript(2, 3, 99, 9));
	EXPECT_EQ(back.replayScripts(*world.scriptorium), 0);

	// installed again during play (another COB): forgotten
	install("scrp 2 3 99 9 setv va00 2 endm");
	EXPECT_TRUE(current().removedScripts.empty());
	world.scriptorium->delScript(2, 3, 99, 9);
}

// Something whose middle is exactly on the line where a floor ends over a
// drop is set just inside it, or it falls and is set back for ever (the
// ledge at x 2915, y 2150, where creatures starved; 2026-12-26)
TEST(FloorEnds, HeldJustInsideOverADropOnly) {
	Room ledge(2550, 2915, 1900, 1900, 2160, 2160);
	ledge.floorpoints = {{0, 10}, {365, 10}}; // (a floor line at y 2150)
	Room open(2915, 3060, 1900, 1900, 2180, 2180);
	Room level(2915, 3060, 1900, 1900, 2152, 2152);
	EXPECT_FLOAT_EQ(ledge.floorYatX(2915), 2150);
	EXPECT_FLOAT_EQ(ledge.insideFloorEnd(2915, &open), -2);
	EXPECT_FLOAT_EQ(ledge.insideFloorEnd(2915, nullptr), -2); // (rock beyond)
	EXPECT_FLOAT_EQ(ledge.insideFloorEnd(2915, &level), 0); // (the floor goes on)
	EXPECT_FLOAT_EQ(ledge.insideFloorEnd(2914, &open), 0);
	EXPECT_FLOAT_EQ(ledge.insideFloorEnd(2550, nullptr), 2); // (the west end)
}
