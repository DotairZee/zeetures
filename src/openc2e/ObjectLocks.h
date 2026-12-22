#pragma once

#include <iosfwd>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

class Agent;

// Locking doors, and disabling lifts, vehicles and teleporters (Caitlin,
// 2026-12-21: "Ability to lock the submarine doors with a right click
// option": MerNorns' only good sea is next door to where grendels hatch;
// the owner: "seems like something we could add to any door, elevator, or
// vehicle"). A right-click on one shows Lock/Unlock or Disable/Enable
// (openc2eimgui/LockMenu.h). Nothing marks one that is locked (owner, the
// same day: signs "will almost certainly not always be in the right
// location ... if something doesn't move, a player can right-click it").
//
// A locked thing takes no press (events 1 and 2) from the hand, a creature,
// or another object: an airlock's watcher, the submarine working its dock's
// doors. A disabled lift's callers do nothing. What has begun is finished: a
// lift on its way arrives. A door open when it is locked is shut first, and
// the doors of one airlock are locked together, so nothing passes.
//
// Kept with the world ("objectlock" lines) by kind and place, as the
// Additions' objects are made anew at each load, and the volcano's hatches
// whenever the Flood Volcano comes or goes.
namespace ObjectLocks {

enum class Kind { NONE, DOOR, VEHICLE };
Kind kindOf(Agent* a); // whether it can be locked, or disabled
bool isDoor(const Agent* a);
bool locked(Agent* a);
void setLocked(Agent* a, bool lock);
std::string nameFor(Agent* a); // "submarine doors", for "Lock the ..."
// the lockable thing a right-click at this place in the world is for, if any
Agent* at(int x, int y);

// whether a press is let go (Agent, Lift and CallButton fireScript)
bool refuses(Agent* a, unsigned short event, Agent* from);

void tick(); // shuts locked doors found open; finds things made anew
void reset(); // a new world
void afterAdditions();
void save(std::ostream& out);
void readLine(std::istringstream& l);

// (for the tests) a script's own part of the source it was compiled with,
// the two rooms a door's script joins (-1: it works no door), and the
// vehicles a caller's script speaks to (genus, species)
std::string ownPart(const std::string& code, int family, int genus, int species, int event);
std::pair<int, int> roomsOfDoor(const std::string& text);
std::vector<std::pair<int, int>> vehiclesOfCaller(const std::string& text);

} // namespace ObjectLocks
