#pragma once

#include <iosfwd>
#include <sstream>
#include <string>

class Agent;

// Preferences > "Make all stationary objects movable" (C2; owner,
// 2026-12-05: "it'd be a way for people to customize where machines and
// other things can go"). Ticked, the hand can pick up and put down the
// world's fixed objects: machines, dispensers, the computers, the
// incubators, the projector and the like. Creatures still cannot carry them
// (they are made mouseable, C2's attribute 2, never carryable, 1). Vehicles,
// lifts, lift callers, teleporters and scenery stay where they are. Unticked,
// what was moved stays where it was put but cannot be picked up again.
// See HandMovable.cpp for the list of objects and how moves are kept.
namespace HandMovable {

// the setting (saved with the player's preferences, off by default)
bool on();
void setOn(bool on);

// one of the fixed objects the setting frees, whether or not it is on
bool stationary(const Agent* a);
// the hand may pick it up because of the setting (it is on, and a is one)
bool movable(const Agent* a);

// The hand (PointerAgent) took hold of a, which it holds by the spot where
// it was grabbed rather than by a corner, so a large machine does not jump;
// the pieces that go with it (a projector's picture, the medicine maker's
// tap and button) are gathered too.
void grip(Agent* hand, Agent* a);
// whether the hand holds a by its grip (then follow places it)
bool gripped(const Agent* a);
// a (and the pieces that go with it) to the hand's place
void follow(Agent* hand, Agent* a);
// the hand let go of a, now settled where it was put: its pieces join it
// there, and the move is recorded for the world's save
void letGo(Agent* a);

// The world's save. World-file objects keep their places in it anyway, and
// Old Albia's keep theirs in the layer's own lines; this records every move
// the hand made, so the Additions' objects (made again at each load) and any
// object an addition puts back in place at load go where the hand left them.
void reset();
void save(std::ostream& out);
void readLine(const std::string& key, std::istringstream& l);
// once a load, after the Additions and the layer under the map have run
void afterAdditions();

} // namespace HandMovable
