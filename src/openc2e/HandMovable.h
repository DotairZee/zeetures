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
// How far into the floor a stood at home: its box's bottom below the floor
// line of the room it stood in there (0 to 20 px; 0 when it stood on or above
// the line). Many of the world's machines stand so, their pictures' feet on
// the painted ground a little under the line (the incubator 10 px, the
// doghouse 5); set down on the line itself they seemed to hover. So the
// hand sets each down that much into the floor, wherever it goes.
float restDepth(Agent* a);
// Whether a, let go where it is, is close to where it stood before the hand
// first moved it (home: x, y), within 24 px each way. Let go there, it goes
// back exactly there: many of Old Albia's big machines stand where they
// would not be set down otherwise (the computer on its counter, the
// incubator and the projector in rooms that do not hold their whole box;
// a playtester, 2026-12-10, could not put them back).
bool nearHome(Agent* a, float& x, float& y);
// a (and the pieces that go with it) to the hand's place
void follow(Agent* hand, Agent* a);
// the hand let go of a, now settled where it was put: its pieces join it
// there, and the move is recorded for the world's save
void letGo(Agent* a);

// The world's save. World-file objects keep their places in it anyway, and
// Old Albia's keep theirs in the layer's own lines; this records every
// object the hand moved (handmoved lines), so the Additions' objects (made
// again at each load) and any object an addition puts back in place at load
// go where the hand left them, and the history of changes for undo and redo
// (handaction lines, and handnow: how many of them are done).
void reset();
void save(std::ostream& out);
void readLine(const std::string& key, std::istringstream& l);
// (C1Layer, a world saved before Old Albia went lower: everything it keeps
// at or below world y y0 moves down by dy, before afterAdditions)
void shiftBelow(float y0, float dy);
// once a load, after the Additions and the layer under the map have run
void afterAdditions();

// Preferences > Objects > "Put All Back" (owner, 2026-12-06): every object
// the hand has moved in this world goes back to where it was before the hand
// first moved it. One not in the world just now (Old Albia's, with the layer
// shut) goes back the next time it is. Returns how many went back now. It is
// one change: Undo brings them all back where they were.
int putAllBack();

// Undo and redo (owner, 2026-12-06: Ctrl+Z and Ctrl+Y, "infinitely, and
// between launches", "per chain of actions, as in Microsoft Word"): every
// change the hand makes to these objects (a move, with the pieces that went
// with it; Put All Back) is kept with the world, without end. Undo takes the
// last one back, Redo does it again; a new change after an undo drops what
// could have been redone. Nothing while the hand holds one of them.
bool undo();
bool redo();
bool canUndo();
bool canRedo();
// how many objects the hand has moved in this world (for the button)
int movedCount();
// the hand holds one of them now (it cannot be put back while held)
bool holding();

// The layer tools (owner, 2026-12-06; openc2eimgui/LayerTools.h draws
// them): a column of eight buttons at the top left of an object the hand
// picks up, to raise or lower it by 50, 10 or 1 planes, lock it where it is
// (the hand cannot pick it up until it is unlocked), and turn its gravity
// off (let go, it stays exactly where it is) or on. They show from when the
// hand picks the object up, and stay once it is put down, to be clicked;
// a left click outside the object, or a right click on another object,
// puts them away, and a right click on the object brings them back (on a
// locked object, without picking it up). Each click is one change, undone
// and redone as the hand's moves are; the plane, lock and gravity of each
// object are kept with the world.
Agent* toolsFor(); // the object they are shown for (nullptr: none)
void showTools(Agent* a);
void hideTools();
void raise(int planes); // (negative: lower)
void toggleLock();
void toggleGravity();
bool toolsLocked();
bool toolsStay();
// whether the hand may not pick a up (Lock position), with the setting on or
// off; its tools, to unlock it, show only with the setting on
bool locked(const Agent* a);
// whether a, let go, stays where it is (Gravity toggle off)
bool staysPut(const Agent* a);
// the frontmost locked object at a point of the world
Agent* lockedAt(float x, float y);

} // namespace HandMovable
