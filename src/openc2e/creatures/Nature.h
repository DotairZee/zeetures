/*
 *  Nature.h
 *  openc2e
 *
 *  A creature's nature, in its genes (owner, 2026-12-29: "do an audit of
 *  anything that should be in genes (e.g., grendel and ettin personalities)
 *  but isn't--and then put it in genes"). Zeetures' own genes, as Heredity.h's:
 *  two copies each, one from either parent at random, kept beside the C2
 *  genome (which has one copy of each gene), by moniker.
 *
 *  Traits of many genes: temperament's seven, the mind's nine settings, the
 *  seasonal rhythm, the pace of ageing, the brain a baby starts with, and how
 *  warm it likes it.
 *  Each comes of three genes whose copies add up, and temperament of a
 *  shared three besides (the bold tend to be curious and active). Until now
 *  a child's was its parents' average and chance, so a line bred for a trait
 *  slid back to the middle; the pace of ageing and the brain were chance
 *  alone. As before, only a part is the genes' (heritability): the rest is
 *  how the creature happened to grow, which its young do not get. Nor do
 *  they get what life has taught it (its temperament's drift).
 *
 *  Ways: what grendels and ettins do as their kind does (Kinds.h), a gene
 *  each: 0 is none, 1 the kind's usual, and in between or beyond is weaker or
 *  stronger. A creature from the game's own eggs has its kind's, each its own
 *  strength; a child of two kinds has some of both; norns have none, unless
 *  from such a parent or, rarely, by mutation. (But for four that every kind
 *  has, norns too: telling when it has friends by it and when it has not,
 *  seeing signs, taking to other kinds, and liking to dance.)
 *
 *  Patches: which parts of a piebald creature are white (Heredity.h).
 *
 *  Creatures of older worlds, and founders, are given genes that make them
 *  what they already are.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#pragma once

#include "creatures/MindGenes.h"
#include "creatures/Temperament.h"

#include <array>
#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class genomeFile;
class oldCreature;

namespace Nature {

// (saved in this order: a new one goes at the end of its list)
enum Trait {
	PROACTIVE = NUM_TRAITS, // (after temperament's own: what the traits share)
	FIRST_MIND,
	SEASON = FIRST_MIND + (int)NUM_MIND_GENES,
	AGEING,
	BRAIN_GROWTH,
	BRAIN_RESILIENCE,
	WARMTH, // (how warm it likes it: Warmth.h)
	TRAITS
};
constexpr int GENES_EACH = 3; // genes to a trait
constexpr int PATCHES = 8;
constexpr float AGEING_SD = 0.041f; // of the pace of ageing, by its z-score

enum Way {
	LAIR_BY_DAY,
	NIGHT_PROWLER,
	ETTIN_BULLY,
	EGG_THIEF,
	NIGHT_WAKER,
	LAIR_BY_NIGHT,
	PACK,
	HUNTER,
	CROWD_WARY,
	EGG_GUARD,
	WORD_GIFT,
	WARM_HEART,
	SCAVENGER,
	FOOD_THIEF,
	LONER,
	ETTIN_COMPANY,
	HAND_DEAF,
	LONE_EGGS,
	GERM_CARRIER,
	OWN_KIND_KISS,
	HOARDER,
	EGG_KEEPER,
	FEEDER,
	NORN_COMPANY,
	CROWD_LEAVER,
	GRENDEL_SHY,
	MACHINE_MINDER,
	COMPANY_SENSE, // (every kind's: HomeostatMind, sideOf)
	SIGN_SENSE, // (every kind's: HomeostatMind, "Rites")
	OPEN_KINDS, // (every kind's: Relationships, inPeace)
	DANCE_LOVE, // (every kind's: Dancing.h)
	WAYS
};
const char* wayKey(int w); // "night-prowler", as pheromones.txt has it ("any.night-prowler")
int wayFromKey(const std::string& key); // -1: none so called
const char* wayName(int w); // "Prowls at night"
const char* waySays(int w); // for the Health Kit (British)

// whose ways a founder has, by its genome
enum Kind { NORN, BULBOUS, BONEY, GROUCHY, ETTIN };
Kind kindOf(const genomeFile* g);
float usual(Kind k, int w); // how strong a way is in a kind

// how strong a way is in it, 0-2 (0 with the personalities off, and for a
// trace too faint to show)
float way(oldCreature* c, int w);
// whether a grendel's ways are a Boney's (over 0) or a bulbous one's (under)
float boneyLean(oldCreature* c);
// the same of a creature by its moniker, whatever the setting
float wayOf(const std::string& moniker, int w);
// where a patch falls among all creatures', 0-1 (Heredity.cpp: white if under its odds)
float patch(const std::string& moniker, int i);
// the patches of a look being tried on ("~...", Heredity::Morphs::lookForCopies): the Breed Builder's
void tryingPatches(const std::array<int, PATCHES>& p);
// a trait's genes alone, as a z-score, and the share of the trait that is theirs
float geneScore(const std::string& moniker, int trait);
float heritability(int trait);

// ---- a life ----
// a child's genes, and the temperament, mind, and seasonal rhythm they give
// it, written beside its genome (Temperaments::store ...) for its hatching.
// (remade: the Metamorph Device's, its mother over again; donor: the genome
// of a father who has no moniker)
void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade, const genomeFile* donor = nullptr);
void inherit(const std::string& child, const std::string& mum, const std::string& dad, bool remade, const genomeFile* donor = nullptr); // (the genes alone, no files)
void hatched(const std::string& genome, const std::string& moniker);
// once it is all there: the pace of ageing its genes give it; or a founder's
// genes, from what it is and what its breed gives (BreedTraits.h: all of that
// is genes, so a breed breeds true)
void settle(oldCreature* c, const std::string& moniker);
// the growth and resilience a brain starts with (BrainOrgan.cpp), z-scores
std::array<float, 2> startingBrain(oldCreature* c, const std::string& moniker);
void risen(const std::string& moniker, const std::string& was);

void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Nature
