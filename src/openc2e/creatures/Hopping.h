/*
 *  Hopping.h
 *  openc2e (Zeetures)
 *
 *  C2 hopping (Plague Bunni's idea; owner, 2026-12-24): creatures with the
 *  hopping gene hop instead of walking. Our own design, set and inherited as
 *  flight is (Flight.h), and off until "Creatures can hop" is ticked.
 *
 *  Four ways, all chosen by the owner from animations ("love all of them"),
 *  one leg always a step ahead of the other ("I like one step apart"):
 *  - Little hops: quick and low.
 *  - Frog leaps: a deep crouch, then far and high.
 *  - Kangaroo bounds: springing on from one bound to the next.
 *  - Little hops and bounds: little hops at a walk, bounds in a hurry.
 *
 *  A hop is made of the pictures every breed has: each part's four a side,
 *  with no turned ones. Where the creature is stays on the floor all the way
 *  (so walls, doorways, ledges, slopes and what it is making for work as in a
 *  walk), and only its drawing goes up through the air (Hops.cpp).
 *
 *  The gene: two copies, one from each parent, each a way of hopping or
 *  none. One hopping copy: lower and shorter hops; two: full ones. With two
 *  ways, either shows and the other is carried. No look goes with it.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

class Agent;
class genomeFile;

namespace Hopping {

enum Style { NONE, LITTLE, FROG, KANGAROO, MIXED, STYLE_COUNT };
const char* styleName(int style); // player-visible; -1 "Not set"
const char* styleKey(int style); // for settings, saves, the director and the badges
int styleFromKey(const std::string& key); // -1 if none

enum Source { NO_RECORD, INHERITED, BY_HAND, BY_BREED };
struct Gene {
	std::array<Style, 2> copy{NONE, NONE};
	int shown = 0; // which of the two shows
	Source source = NO_RECORD;
	Style style() const { return copy[shown]; }
	float power() const { return ((copy[0] != NONE) + (copy[1] != NONE)) * 0.5f; } // 0, 0.5 one hopping copy, 1 two
	Style carried() const { return copy[1 - shown] != style() ? copy[1 - shown] : NONE; }
	bool operator==(const Gene&) const = default;
};
// a child of two such parents, `coin` giving each fair toss
Gene cross(const Gene& mum, const Gene& dad, const std::function<bool()>& coin);

// ---- the player's settings ----
bool on(); // Preferences: "Creatures can hop" (off by default)
void setOn(bool on);
// a breed's setting, by picture set and slot (Breeds.h): -1 not set, or a
// Style. A breed made with hopping has it in every world until the player
// chooses otherwise in one (the setting itself is each world's own).
// Frog Norns are born to it (Caitlin, 2026-12-27): frog leaps, until the
// player chooses otherwise; those already in a world have it too.
int breedStyle(int species, int slot);
bool bornTo(int species, int slot); // C2's own frog norns, or an installed breed of frogs
bool frogLine(const std::string& line); // whether a line of breeds.txt is a frog's, by its name or genome (the unit tests)
void setBreedStyle(int species, int slot, int style);
void forgetBreed(int species, int slot); // what was chosen for it, in every world
void breedMoved(int fromSpecies, int fromSlot, int toSpecies, int toSlot);
// the creatures in the world that breed's setting may change: with that
// breed's legs, and no gene on record or one from the breed's setting
std::vector<Agent*> livingOfBreed(int species, int slot);
int giveToLiving(int species, int slot, int style); // how many were changed

// ---- creatures' genes ----
Gene geneOf(const std::string& moniker);
Gene geneOf(Agent* creature);
void give(const std::string& moniker, Style style, Source source); // both copies
Gene conceive(const std::string& mum, const std::string& dad, bool remade); // (remade: the Metamorph Device)
void conceived(const std::string& child, const Gene& gene); // (by the name its genome is stored under)
void hatched(const std::string& genome, const std::string& moniker);
void risen(const std::string& moniker, const std::string& was);
std::string describe(const Gene& gene); // the Health Kit's line

void tick(); // each world tick: creatures newly come to the world
void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);
void setGene(const std::string& moniker, const Gene& gene); // (the unit tests, the director)

// ---- the hops (no world needed: the unit tests) ----
enum Pose { CROUCH, DEEP, PUSH, AIR, TUCK, REACH, TOUCH, LAND, POSES };
enum Kind { SMALL, LEAP, BOUND, KINDS };
struct Shape {
	std::vector<std::pair<Pose, int>> ground, air; // each pose and its ticks
	float length, high; // px, for an adult norn with two copies
	float swap; // the chance that the other leg leads the next one
};
const Shape& shape(int kind);
int kindFor(int style, bool hurry);
// each part's picture (0-3; the head's is left at 2), as cee_bodyparts has the parts
std::array<uint8_t, 14> pictures(int pose, bool leftLeads);
// How large a creature's hops are beside the shapes' own: by its leg (thigh,
// shin and foot, end to end), and by its copies of the gene and its stage of
// life (0-6). Shared with the Breed Builder's previews (PoseModel.cpp).
float sizeOf(float leg);
float vigor(float power, int stage);
// how far across and up a body is at `u` (0-1) of a hop, over the straight
// line between where it left the ground and where it lands
float arc(float high, float u);

} // namespace Hopping

/* vim: set noet: */
