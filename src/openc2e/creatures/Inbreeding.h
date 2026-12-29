/*
 *  Inbreeding.h
 *  openc2e (Zeetures)
 *
 *  What close breeding does to a line (late, playtesting, 2026-12-29: "are
 *  there any deleterious effects?"; owner: "there should be", "after a few
 *  generations of it--it should compound", design C, and "in the later
 *  generations, they should essentially be born unconscious on the way to
 *  dead"). C2 only. It is all in the genes (owner: "make sure the inbreeding
 *  effects are in the genes, and not just an overlay"): nothing here looks at
 *  a family tree. A Creatures 2 genome has one copy of each gene, so nothing
 *  in it can be hidden, or come from both parents; these are Zeetures' own
 *  genes, two copies each, one from either parent at random (as Heredity.h's).
 *
 *  Hidden weaknesses (Heredity.h, group "health"): eight recessive genes.
 *  A founder never shows one, but carries each unseen about one time in six.
 *  Young with a copy from both parents are weak in that way. Two unrelated
 *  parents seldom carry the same one; relatives often do.
 *
 *  Vigour genes: sixty-four, each with thousands of variants, all as good as
 *  one another. What matters is that a creature's two copies differ, as with
 *  the immune genes of real animals and the sex gene of honeybees. A
 *  founder's all do. Relatives share variants, so some of their young's pairs
 *  match: about 25% of them for a brother and sister's young, and 38, 50, 59,
 *  67, 73% as a line of brothers and sisters goes on (Wright's coefficient,
 *  which comes out of the genes by itself), one child more and another less.
 *  Matching pairs make a weakness worse, and past the first generation wear
 *  on all of the line: less fertile, shorter-lived, slower, sooner ill. With
 *  three pairs in five matching (LETHAL) a child is born dying: it never
 *  wakes, and is dead within a couple of minutes.
 *
 *  One unrelated mate mends it: their young's copies differ again.
 *
 *  Creatures from before these genes (0.106.0 and earlier) are given them
 *  down their recorded family tree, each copy from the parent it would have
 *  come from, so kin have kin's genes; but those who hatched before close
 *  breeding did harm are left as well as they were ("before").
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

#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class Agent;

namespace Inbreeding {

// ---- the rules (pure: unit tests) ------------------------------------------
// (inbred: the share of the vigour genes whose two copies match, 0-1)
constexpr int VIGOUR = 64; // vigour genes
constexpr float LETHAL = 0.6f; // matching: born dying
// how far the line has faded, 0-1: none for a brother and sister's young
float fade(float inbred);
// how bad a hidden weakness is for one who shows it, 0-1
float severity(float inbred);
inline bool lethal(float inbred) { return inbred >= LETHAL; }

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
int matching(const std::string& moniker);
// a breed's founder (BreedTraits.h): its copies drawn from those of so few
// ancestors, so that any two of the breed are kin (4: as brother and sister)
void founding(const std::string& moniker, const std::string& breed, int ancestors); // vigour genes whose copies match, of VIGOUR
float of(const std::string& moniker); // ... as a share, for what it does to them (0 for one from "before")
bool before(const std::string& moniker); // hatched before close breeding did harm
// a child of these two, from the genes both have: the share likely to match,
// and the chance that it is born dying
struct Young {
	float inbred = 0, dying = 0;
};
Young ofYoung(const std::string& mum, const std::string& dad);
// in the player's words what their child may expect ("" for little)
std::string prospects(const Young& young);

// ---- what is troubling them (the Health Kit) ---------------------------------
// something a weakness did (keys: loci()'s of the group "health"), noted as
// it happens; how much worse it was made, the words for it if any
void noteTrouble(const std::string& moniker, const char* key, const std::string& what = "");
struct Trouble {
	std::string name; // the weakness, or "Low vigour" (matching genes alone)
	std::string what; // what it is doing (player-visible: British)
	bool now = false; // going on all the time; else it happened, and
	unsigned int tick = 0; // when last (worldtickcount),
	int times = 0; // and how often
};
// those going on, then what happened in the last day of the world, latest first
std::vector<Trouble> troubles(const std::string& moniker);

// ticks until a doomed one dies, -1 for one who is not
int doomedFor(const std::string& moniker);
int doomedTick(const std::string& moniker); // one tick nearer (what is left)
constexpr int DOOM_TICKS = 1200; // (two minutes)

void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade);
void hatched(const std::string& genome, const std::string& moniker);
void risen(const std::string& moniker, const std::string& was); // (raised from the dead: no longer doomed)
void set(const std::string& moniker, int matching, bool doomed); // unit tests: that many made to match

void reset();
void save(std::ostream& out, bool founders = false); // (founders: theirs too, for one leaving the world)
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Inbreeding
