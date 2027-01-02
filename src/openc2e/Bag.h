/*
 *  Bag.h
 *  openc2e (Zeetures)
 *
 *  The Bag of Holding (late's idea, 2027-01-01: "a 'bag of holding' type
 *  pocket dimension. would make it a lot more convenient to transport
 *  items/eggs around"; owner: it can duplicate items too, and is the first
 *  icon of the Special toolbar). C2 only.
 *
 *  Each world has one. What the hand holds goes in, an object or an egg, and
 *  comes out anywhere. Time stands still inside: an item is kept as the text
 *  the world's save would keep of it (WorldSave.h, objectRecord), so food
 *  does not rot and eggs do not grow. Creatures, lifts, doors, vehicles,
 *  fixed machines, and scenery do not go in.
 *
 *  A copy of an object is the same again. A copy of an egg hatches an
 *  identical twin: the same genes, and the same of Zeetures' own genes still
 *  waiting for it to hatch, under a genome name of its own, so the two are
 *  two creatures with a moniker and a life each. An egg whose parents' genes
 *  are at hand can have a sibling too, made from both as theirs was.
 *
 *  Sets are packed items kept to be taken out again and again. Things can be
 *  poured out all at once, and sent to another of the player's worlds: that
 *  is a file in the other world's folder (bag-incoming.txt), taken into its
 *  bag when it next opens. And all the things in the world like one that is in
 *  the bag can be hoovered up into it.
 *
 *  It can be put in order: things stand in the order the player gives them
 *  (at first, the order they went in), and in pockets with names of their own
 *  (a nursery, a picnic), or loose in the bag (owner, 2027-01-01). A thing
 *  sent to another world goes to a pocket of the same name there.
 *
 *  Saved with the world ("bag-" lines).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <filesystem>
#include <iosfwd>
#include <sstream>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class Agent;

namespace Bag {

// one picture of an item: a frame of a sprite file, at a place
struct Pic {
	std::string sprite;
	unsigned int frame = 0;
	int x = 0, y = 0;
};
struct Item {
	std::string name; // as shown
	std::string record; // WorldSave::objectRecord
	std::string pocket; // the pocket it is in; "" loose
	unsigned int came = 0; // the newer, the higher
	// Where the player left it in the bag's space (the window's Space view):
	// its middle, in pixels of its picture. Not placed: nowhere yet, or near
	// x, y if they are not 0 (a copy, beside what it is a copy of).
	bool placed = false;
	float x = 0, y = 0;
	// read from the record (read())
	int family = 0, genus = 0, species = 0;
	bool egg = false;
	std::string genome; // an egg's
	std::string from; // the add-on it came from
	std::vector<Pic> pics;
};
struct Set {
	std::string name;
	std::vector<Item> items;
};

// an item of this name from a record: what is shown of it read out
Item read(const std::string& name, const std::string& record);
// the record with its egg's genome named `to` instead of `from`
std::string renamed(const std::string& record, const std::string& from, const std::string& to);
// whether two look the same in the bag, so are shown as one with a count
// (eggs never: each holds somebody else)
bool alike(const Item& a, const Item& b);

const std::vector<Item>& items();
std::vector<Set>& sets();

// The pockets, by name, in the player's order.
const std::vector<std::string>& pockets();
// A new one; the name as it was given it ("" and why: no name, or one there
// is already).
std::string addPocket(const std::string& name, std::string& why);
bool renamePocket(const std::string& from, const std::string& to, std::string& why);
// one place up (-1) or down (1)
void movePocket(const std::string& name, int by);
// the pocket only: what is in it is loose in the bag
void removePocket(const std::string& name);
// these into a pocket ("": loose)
void toPocket(const std::vector<size_t>& which, const std::string& pocket);
// left here in the bag's space
void leave(size_t i, float x, float y);
// The free place nearest to x, y for something this size (its middle), clear
// of the boxes there are: middles and sizes.
struct Box {
	float x = 0, y = 0, w = 0, h = 0;
};
Box freeSpot(const std::vector<Box>& taken, Box wanted);
// A name with its capitals as the bag's own are, one at the front: an add-on's
// is as its author typed it ("Baby's Milk", "FLOOD VOLCANO"). Initials, names
// with numbers or capitals inside, and holidays keep theirs.
std::string evenCapitals(const std::string& name);
// The things put in this order (all the numbers; one left out goes last). The
// numbers in `keep` and `one` are changed to where those things are now.
void arrange(const std::vector<size_t>& order, std::vector<size_t>& keep, size_t& one);
// these moved, in the player's order, to just before or after another, and
// into its pocket if asked
void place(const std::vector<size_t>& which, size_t beside, bool after, bool itsPocket);

// why it cannot go in; "" if it can
std::string refusal(Agent* a);
// into the bag, out of the world
bool put(Agent* a, const std::string& name, std::string& why, const std::string& pocket = "");
// The others like it out in the world (late, 2027-01-02: "is there an option
// to hoover up all things of that kind, once you put something in?"): the
// same kind of object, or any egg for an egg. Not one that somebody holds or
// that rides in something, nor one locked in its place.
std::vector<Agent*> others(const Item& like);
// all of those into the bag too, each under the name `named` gives it; how
// many went in
int hoover(const Item& like, const std::function<std::string(Agent*)>& named, std::string& why, const std::string& pocket = "");
// out of the bag to the world: into the hand, or at a place (the middle of
// its foot), set down there. nullptr (and why) if it could not be made.
Agent* take(size_t i, std::string& why);
Agent* takeTo(size_t i, float x, float y, std::string& why);
// another just like it, in the bag beside it (an egg's: a twin)
bool duplicate(size_t i, std::string& why);
// an egg's sibling: another child of the same parents
bool sibling(size_t i, std::string& why);
void throwAway(size_t i);
// these (all, if empty) out at a place, side by side; how many came out
int pour(std::vector<size_t> which, float x, float y, std::string& why);

// these packed as a set: copies, the bag's own left as they are
bool pack(const std::string& name, const std::vector<size_t>& which, std::string& why);
// a set's things, copied into the bag
bool unpack(size_t set, std::string& why);

// these sent to another world, out of this bag
bool send(std::vector<size_t> which, const std::filesystem::path& worlddir, std::string& why);

void reset();
void save(std::ostream& out);
void readLine(const std::string& key, std::istringstream& l);
// once a load: what other worlds have sent
void takeDeliveries();
// how many came at this load, for a message (once)
int delivered();

} // namespace Bag
