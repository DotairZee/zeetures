// Locking doors and disabling lifts (ObjectLocks.h): what a door joins and
// what a caller calls are read from their own scripts.

#include "openc2e/ObjectLocks.h"

#include <gtest/gtest.h>

using namespace ObjectLocks;

TEST(ObjectLocks, AScriptsOwnPart) {
	// (a script keeps the whole source it was compiled with)
	const std::string code = "inst new: simp a 1 0 0 0 scrp 2 9 300 1 setv door 1 5 6 0 endm scrp 2 9 300 2 snde dor1 endm ";
	EXPECT_EQ(ownPart(code, 2, 9, 300, 1), "setv door 1 5 6 0 endm ");
	EXPECT_EQ(ownPart(code, 2, 9, 300, 2), "snde dor1 endm ");
	EXPECT_EQ(ownPart("snde dor1 endm ", 2, 9, 1, 1), "snde dor1 endm ");
}

TEST(ObjectLocks, TheRoomsADoorJoins) {
	EXPECT_EQ(roomsOfDoor("doif ov00 eq 0 setv door 1 123 154 0 setv ov00 1 endi "), std::make_pair(123, 154));
	EXPECT_EQ(roomsOfDoor("snde ding setv ov00 1 "), std::make_pair(-1, -1));
	EXPECT_EQ(roomsOfDoor("setv door var0 var1 var2 255 "), std::make_pair(-1, -1));
}

TEST(ObjectLocks, TheVehiclesACallerCalls) {
	using V = std::vector<std::pair<int, int>>;
	EXPECT_EQ(vehiclesOfCaller("pose 1 enum 3 2 141 doif ov02 eq 0 endi next enum 3 2 141 next "), (V{{2, 141}}));
	EXPECT_EQ(vehiclesOfCaller("enum 3 6 2 mesg writ targ 1 next "), (V{{6, 2}}));
	EXPECT_EQ(vehiclesOfCaller("enum 3 10 2 mesg writ targ 0 next enum 2 9 7 next "), V{}); // (the gene splicer's console)
}
