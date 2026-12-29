/*
 *  Inbreeding.h
 *  openc2e (Zeetures)
 *
 *  What close breeding does to a line (late, playtesting, 2026-12-29: "are
 *  there any deleterious effects?"; owner: "there should be", "after a few
 *  generations of it--it should compound", design C, and "in the later
 *  generations, they should essentially be born unconscious on the way to
 *  dead"). C2 only. Two things work together, as in animals:
 *
 *  Hidden weaknesses (Heredity.h, group "health"): eight recessive genes.
 *  A founder never shows one, but carries each unseen about one time in six.
 *  Young with a copy from both parents are weak in that way. Two unrelated
 *  parents seldom carry the same one; relatives often do.
 *
 *  How inbred a creature is (Wright's coefficient, from the family records):
 *  the chance that its two copies of a gene are one and the same copy, come
 *  down to it twice: 0 for unrelated parents, 0.25 for a brother and sister's
 *  young, and 0.38, 0.50, 0.59, 0.67, 0.73 as a line of brothers and sisters
 *  goes on. Only the last few generations count (DEPTH), so a small village
 *  that has lived long is not counted as a line of siblings. It makes a
 *  weakness worse, and past the first generation it wears on all of them:
 *  less fertile, shorter-lived, slower, sooner ill. From the fourth
 *  generation some are doomed: born unconscious, they never wake, and die
 *  within a couple of minutes; from the sixth, all are.
 *
 *  One unrelated mate mends it: their young are not inbred at all.
 *
 *  Reckoned as a child is conceived and kept with it (inbred-... lines), so
 *  creatures from before this was made are left as they were; their
 *  families still count for their young.
 *
 *  Developer aids: OPENC2E_WATCH_INBREEDING prints each conception's and
 *  hatching's; OPENC2E_NO_INBREEDING: nothing comes of it.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <functional>
#include <iosfwd>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

class Agent;

namespace Inbreeding {

// ---- the rules (pure: unit tests) ------------------------------------------
// a creature's mother and father ("" unknown: taken as unrelated to all)
using Parents = std::function<std::pair<std::string, std::string>(const std::string&)>;
constexpr int DEPTH = 7; // generations looked back over
// how inbred a child of these two would be, 0-1
float ofPair(const std::string& a, const std::string& b, const Parents& parents);
// how far the line has faded, 0-1: none for a brother and sister's young
float fade(float inbred);
// how bad a hidden weakness is for one who shows it, 0-1
float severity(float inbred);
// the chance that one is born dying
float doomChance(float inbred);

// what it all does to a creature: 1 is nothing
struct Effects {
	float catching = 1; // chances of catching an illness
	float fertility = 1;
	float lifespan = 1;
	float pace = 1; // walking
	float falls = 1; // how much a fall hurts
	float breath = 1; // how fast held breath runs out under water
	float words = 1; // how readily it learns them
	float tiring = 0; // chance that a step tires it
};
Effects effectsOf(const std::string& moniker);
Effects effectsFor(unsigned int weaknesses, float inbred); // (weaknesses: a bit for each health gene shown, in loci() order)

// ---- the world's -----------------------------------------------------------
float ofYoung(const std::string& mum, const std::string& dad); // by the family records
float of(const std::string& moniker); // as reckoned at its conception (0: before this was made)
// in the player's words what a child this inbred may expect ("" for little)
std::string prospects(float inbred);

// ticks until a doomed one dies, -1 for one who is not
int doomedFor(const std::string& moniker);
int doomedTick(const std::string& moniker); // one tick nearer (what is left)
constexpr int DOOM_TICKS = 1200; // (two minutes)

void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade);
void hatched(const std::string& genome, const std::string& moniker);
void risen(const std::string& moniker, const std::string& was); // (raised from the dead: no longer doomed)
void set(const std::string& moniker, float inbred, bool doomed); // developer aid, unit tests

void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Inbreeding
