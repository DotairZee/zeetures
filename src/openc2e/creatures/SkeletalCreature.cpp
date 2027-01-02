/*
 *  SkeletalCreature.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Thu 10 Mar 2005.
 *  Copyright (c) 2005-2006 Alyssa Milburn. All rights reserved.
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
/* 20th feb 2005, by fuzzie
   with thanks to vadim for helping out

   TODO:
	* hair tidiness/untidiness (offset by 0 to 2 multiplied by 16)
	* render hairs/ears .. at the moment we avoid them, we lack zorder sanity too
	* support clothes parts
	* interpolate between differing poses, since c2e seems to
	* sanity checks: eg check that sprites have enough frames at load time
*/

#include "Weather.h"
#include "Profile.h"
#include "common/devenv.h"
#include "SkeletalCreature.h"
#include "creatures/Collective.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/BrainOrgan.h"
#include "creatures/Drying.h"
#include "creatures/BreedTraits.h"
#include "creatures/Heredity.h"
#include "creatures/BodyDataMatch.h"
#include "creatures/DrawnOver.h"
#include "creatures/NewVerbs.h"
#include "creatures/PoseTurn.h"
#include "creatures/PartMend.h"
#include "creatures/BorgNorns.h"
#include "creatures/HiveQueen.h"
#include "creatures/Starfreckle.h"
#include "creatures/Achievements.h"
#include "SkyTint.h"
#include "creatures/Lightning.h"
#include "creatures/Assimilation.h"
#include "creatures/Experiments.h"
#include "PointerAgent.h"

bool walkOffEndsInWater(const Room& r, bool east, int fit); // CreatureAI.cpp
std::shared_ptr<Room> walkOnRoom(const Room& r, bool east, int fit); // CreatureAI.cpp
bool walkOffIsDropWall(const Room& r, bool east, int fit); // CreatureAI.cpp
float walkFloorAt(Room& r, float x, int fit); // CreatureAI.cpp

#include "BreedSlots.h"
#include "madeart/MadeArt.h"
#include "common/Random.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include "Creature.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PathResolver.h"
#include "Room.h"
#include "caosScript.h"
#include "caosVM.h"
#include "World.h"
#include "caosValue.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "fileformats/ImageUtils.h"
#include "common/io/FileReader.h"
#include "common/io/IOException.h"
#include "common/throw_ifnot.h"
#include "imageManager.h"

#include <set>
#include <tuple>
#include <array>
#include <cmath>
#include <limits>
#include <cassert>
#include <cstring>
#include <stdint.h>
#include <fmt/core.h>
#include <map>
#include <memory>
#include <typeinfo> // TODO: remove when genome system is fixed

struct bodypartinfo {
	char letter;
	int parent;
	int attorder;
};

bodypartinfo cee_bodyparts[17] = {
	{'b', -1, -1}, // body
	{'a', 0, 0}, // head - attached to body
	{'c', 0, 1}, // left thigh - attached to body
	{'f', 0, 2}, // right thigh - attached to body
	{'i', 0, 3}, // left humerus - attached to body
	{'k', 0, 4}, // right humerus - attached to body
	{'m', 0, 5}, // tail root - attached to body
	{'d', 2, 1}, // left shin - attached to left thigh
	{'g', 3, 1}, // right shin - attached to right thigh
	{'j', 4, 1}, // left radius - attached to left humerus
	{'l', 5, 1}, // right radius - attached to right humerus
	{'e', 7, 1}, // left foot - attached to left shin
	{'h', 8, 1}, // right foot - attached to right shin
	{'n', 6, 1}, // tail tip - attached to tail root
	// Creatures Village only:
	{'o', 1, 2}, // left ear - attached to head
	{'p', 1, 3}, // right ear - attached to head
	{'q', 1, 4} // hair - attached to head
};

unsigned int cee_zorder[4][17] = {
	{6, 13, 2, 7, 11, 4, 9, 0, 14, 1, 16, 15, 5, 3, 8, 10, 12},
	{6, 13, 3, 8, 12, 5, 10, 0, 15, 1, 16, 14, 2, 7, 11, 4, 9},
	{6, 13, 2, 4, 9, 5, 3, 7, 8, 10, 0, 11, 12, 16, 14, 15, 1},
	{2, 4, 9, 1, 14, 15, 16, 5, 3, 7, 8, 10, 11, 12, 0, 6, 13}};

// needed for setPose(string) at least .. maybe cee_bodyparts should be indexed by letter
unsigned int cee_lookup[17] = {1, 0, 2, 7, 11, 3, 8, 12, 4, 9, 5, 10, 6, 13, 14, 15, 16};

int SkeletalPartCount() {
	if (engine.gametype == "cv")
		return 17;
	else
		return 14;
}

SkeletalCreature::SkeletalCreature(unsigned char _family)
	: Agent(_family, 0, 0, 0) {
	facialexpression = 0;
	pregnancy = 0;
	eyesclosed = false;

	// TODO: set zorder randomly :) should be somewhere between 1000-2700, at a /guess/
	zorder = 1500;

	ticks = 0;
	gaitgene = 0;

	calculated = false;

	if (engine.version == 1) {
		setAttributes(64 + 4 + 2); // mouseable, activateable, groundbound(?!)
	} else if (engine.version == 2) {
		setAttributes(128 + 64 + 4 + 2); // mouseable, activateable, suffersphysics, sufferscollisions
		// default values from original engine
		size = 224;
		rest = 70;
		accg = 15;
		aero = 10;
	}

	for (auto& appearancegene : appearancegenes)
		appearancegene = 0;

	skeleton = new SkeletonPart(this);
}

SkeletalCreature::~SkeletalCreature() {
	delete skeleton;
}

std::string SkeletalCreature::dataString(unsigned int _stage, bool tryfemale, unsigned int dataspecies, unsigned int databreed) {
	std::string s;
	s += (char)('0' + dataspecies + (tryfemale ? 4 : 0));
	s += (char)('0' + _stage);
	if (engine.version == 1)
		s += (char)('0' + databreed);
	else
		s += breedSlotName((int)databreed); // a-z, then aa, ab ... (BreedSlots.h)
	return s;
}

void SkeletalCreature::processGenes() {
	std::shared_ptr<genomeFile> genome = creature->getGenome();

	for (auto& gene : genome->genes) {
		if (!creature->shouldProcessGene(gene.get()))
			continue;

		if (creatureAppearanceGene* x = dynamic_cast<creatureAppearanceGene*>(gene.get())) {
			if (x->part > 5)
				continue;
			appearancegenes[x->part] = x;
		} else if (creaturePoseGene* x = dynamic_cast<creaturePoseGene*>(gene.get())) {
			posegenes[x->poseno] = x;
		} else if (creatureGaitGene* x = dynamic_cast<creatureGaitGene*>(gene.get())) {
			// (C2: the gait number wraps round, 0-15)
			gaitgenes[engine.version == 2 ? x->drive % 16 : x->drive] = x;
		}
	}
}

creatureAppearanceGene* SkeletalCreature::appearanceGeneForPart(char x) {
	// TODO: tail madness?

	if (x == 'a' || x >= 'o') {
		// head
		return appearancegenes[0];
	} else if (x == 'b') {
		// body
		return appearancegenes[1];
	} else if (x >= 'c' && x <= 'h') {
		// legs
		return appearancegenes[2];
	} else if (x >= 'i' && x <= 'l') {
		// arms
		return appearancegenes[3];
	} else if (x == 'm' || x == 'n') {
		// tail
		return appearancegenes[4];
	}

	return 0;
}

// A fish's tail drawn as the legs, as the MerNorn pack (Wafuru) draws its
// youths and adults: in each side view one shin picture (d or g) holds the
// tail and the other is empty, the leg on the far side having none.
// Ordinary legs draw both shins in every view.
static bool tailInLegs(const std::shared_ptr<creaturesImage>& l, const std::shared_ptr<creaturesImage>& r) {
	if (!l || !r)
		return false;
	auto empty = [](const std::shared_ptr<creaturesImage>& im, unsigned int f) {
		if (f >= im->numframes())
			return false;
		const Image& p = im->getImageForFrame(f);
		if (p.format != if_rgb565 && p.format != if_rgb555)
			return false;
		const uint8_t* d = p.data.data();
		for (size_t k = 0, n = (size_t)p.width * p.height * 2; k < n; k++)
			if (d[k])
				return false;
		return true;
	};
	int oneSided = 0;
	for (unsigned int f = 0; f < 8; f++)
		oneSided += empty(l, f) != empty(r, f);
	return oneSided >= 6;
}

// whether a breed's leg pictures at an age draw that tail (its shins, the
// female's or else the male's, as partSetSize finds them)
static bool legSetIsTail(int species, bool female, int age, int breed) {
	static std::map<std::tuple<int, bool, int, int>, bool> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	auto key = std::make_tuple(species, female, age, breed);
	if (auto it = cache.find(key); it != cache.end())
		return it->second;
	bool tail = false;
	for (bool f : {female, !female}) {
		auto shin = [&](char part) {
			std::string name(1, part);
			name += (char)('0' + species + (f ? 4 : 0));
			name += (char)('0' + age);
			name += breedSlotName(breed);
			return world.gallery->getImage(name, true);
		};
		auto l = shin('d'), r = shin('g');
		if (l && r) {
			tail = tailInLegs(l, r);
			break;
		}
	}
	return cache[key] = tail;
}


// Life-stage scaling for breeds drawn at one age only (owner, 2026-11-10).
// The engine picks a creature's sprites by life stage, falling back to the
// nearest younger age it has, so a breed with only one set (Bony grendels,
// C2's own ettins) looks the same from hatching to old age. With
// OPENC2E_STAGE_SCALE set, such a breed's pictures (and with them every
// joint point in its body data, so the parts still meet) are scaled to the
// growth of a reference breed: the same species' breed with the most ages,
// or else the standard grendels (the owner's guideline). The age a one-set
// breed was drawn at is the reference age nearest its size; with no
// reference of its own species, it is taken as drawn adult.
// (Zeetures: on unless OPENC2E_STAGE_SCALE=0; owner, 2026-11-15: Home's
// settings are the defaults)
static bool stageScaleOn() {
	static const bool on = !getenv("OPENC2E_STAGE_SCALE") || std::string(getenv("OPENC2E_STAGE_SCALE")) != "0";
	return on;
}

// the average size (mean of width and height) of what a breed's picture of a
// part shows at an age, or 0 if there is none
static float partSetSize(char part, int species, bool female, int age, int breed) {
	static std::map<std::tuple<char, int, bool, int, int>, float> cache;
	static unsigned seen = 0; // (by slot: forgotten when breed files change, BreedSlots.h)
	if (breedFilesChangedSince(seen))
		cache.clear();
	auto key = std::make_tuple(part, species, female, age, breed);
	if (auto it = cache.find(key); it != cache.end())
		return it->second;
	float size = 0;
	for (bool f : {female, !female}) { // (a breed drawn for one sex dresses both)
		std::string name(1, part);
		name += (char)('0' + species + (f ? 4 : 0));
		name += (char)('0' + age);
		name += breedSlotName(breed);
		// (what is drawn, not its frame: DrawnOver.h. By the frames, a
		// baby's thighs were 0.68 and 0.80 of the youth's, its upper arms
		// 0.81, where all of them are drawn 0.71)
		if (const auto* o = DrawnOver::outlineOf(name)) {
			size = std::max(1.0f, o->size()); // (nothing drawn, to hide the part: as a dot)
			break;
		}
	}
	cache[key] = size;
	return size;
}

static float bodySetSize(int species, bool female, int age, int breed) {
	return partSetSize('b', species, female, age, breed);
}

// The reference growth for a species: its breed with the most ages drawn
// (at least two), else the grendels'. ages[a] is that breed's body size at
// age a, 0 where it has none.
struct StageGrowth {
	int species = -1, breed = -1;
	bool own = false; // the species' own growth, not another's as a guideline
	std::array<float, 7> ages{};
	float at(int stage) const { // the size the engine would show at a stage
		for (int a = std::min(stage, 6); a >= 0; a--)
			if (ages[a] > 0)
				return ages[a];
		return 0;
	}
};
static const StageGrowth& stageGrowth(int species) {
	static std::map<int, StageGrowth> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	if (auto it = cache.find(species); it != cache.end())
		return it->second;
	// The geat set: norns (the game has no geats). It was measured against
	// whichever breed there had the most ages, which with the SkeleNorns
	// there gave the God Norns' babies tails twenty times their size.
	if (species == 3)
		return cache[species] = stageGrowth(0);
	StageGrowth best;
	int bestcount = 1;
	// the species' standard breed, when it has several ages: C2's own norn
	// is breed h (norn.gen), its grendel breed a
	const int standard = species == 0 ? 7 : 0;
	{
		StageGrowth g;
		int count = 0;
		for (int a = 0; a <= 6; a++)
			if ((g.ages[a] = bodySetSize(species, false, a, standard)) > 0)
				count++;
		if (count >= 2) {
			g.species = species;
			g.breed = standard;
			g.own = true;
			return cache[species] = g;
		}
	}
	// Ettins have no standard breed with ages, so the grendels' growth is
	// always theirs. Any breed filed in the ettin set with several ages used
	// to be taken instead, and packs put norns there (El Dorado Norns, slot
	// p): with one installed, C2's own ettins were measured against a norn,
	// taken as drawn young, and grown part by part into big blurred bodies
	// (Bunni's report of 2026-12-23).
	for (int breed = 0; breed < 26 && species != 2; breed++) {
		StageGrowth g;
		int count = 0;
		for (int a = 0; a <= 6; a++)
			if ((g.ages[a] = bodySetSize(species, false, a, breed)) > 0)
				count++;
		if (count > bestcount || (breed == 0 && count >= 2)) {
			bestcount = count;
			best = g;
			best.species = species;
			best.breed = breed;
			best.own = true;
			if (breed == 0)
				break; // the standard breed (a) is the guideline when it has ages
		}
	}
	if (best.breed < 0 && species != 1)
		best = stageGrowth(1), best.own = false; // the standard grendels as the guideline
	return cache[species] = best;
}

static float stageScale(int species, bool female, int breed, int stage);

bool BreedGrownForEveryStage(int species, int breed) {
	for (bool female : {false, true}) {
		float f = stageScale(species, female, breed, 0);
		for (int st = 1; st <= 6; st++)
			if (stageScale(species, female, breed, st) != f)
				return true;
	}
	return false;
}

// the factor for a part from a breed with only one set of pictures, at a
// life stage (1 for breeds drawn at more than one age)
static float stageScale(int species, bool female, int breed, int stage) {
	if (!stageScaleOn() || engine.version != 2)
		return 1.0f;
	// grendels and ettins (owner); norns (C2's own frog norn, breed l) only
	// with OPENC2E_STAGE_SCALE=norns, until the owner has seen previews
	static const bool norns = getenv("OPENC2E_STAGE_SCALE") && std::string(getenv("OPENC2E_STAGE_SCALE")) == "norns";
	if (species != 1 && species != 2 && !(species == 0 && norns))
		return 1.0f;
	float own = bodySetSize(species, female, 0, breed);
	if (own <= 0)
		return 1.0f;
	for (int a = 1; a <= 6; a++)
		if (bodySetSize(species, female, a, breed) > 0)
			return 1.0f; // drawn at more than one age: its own pictures
	const StageGrowth& g = stageGrowth(species);
	if (g.breed < 0)
		return 1.0f;
	// the age it was drawn at: the reference age nearest its size, or adult
	int drawn = -1;
	if (g.own) {
		float bestd = 1e9f;
		for (int a = 0; a <= 6; a++)
			if (g.ages[a] > 0 && std::fabs(std::log(own / g.ages[a])) < bestd) {
				bestd = std::fabs(std::log(own / g.ages[a]));
				drawn = a;
			}
	} else {
		for (int a = 6; a >= 0 && drawn < 0; a--)
			if (g.ages[a] > 0)
				drawn = a;
	}
	if (drawn < 0 || g.at(drawn) <= 0)
		return 1.0f;
	static std::map<std::tuple<int, bool, int>, bool> logged;
	if (!logged[std::make_tuple(species, female, breed)]) {
		logged[std::make_tuple(species, female, breed)] = true;
		std::string f;
		for (int st = 0; st <= 6; st++)
			f += fmt::format(" {:.2f}", g.at(st) / g.at(drawn));
		fmt::print("* STAGE SCALE species {} {} breed {}: one set (body size {:.0f}), drawn as age {} of reference species {} breed {}; by stage 0-6:{}\n",
			species, female ? "female" : "male", breedSlotName(breed), own, drawn, g.species, breedSlotName(g.breed), f);
	}
	return g.at(stage) / g.at(drawn);
}

// ---- Per-part growth (prototype, owner 2026-11-13: option 3) ----------------
// With OPENC2E_STAGE_GROWTH=parts, every breed (norns too) gets a look for
// each of the seven life stages: a stage it has no pictures for is drawn
// from the set the engine falls back to, each body part scaled by how much
// that part grows between the two ages in its species' reference breed
// (heads grow less than legs). Reference ages the reference breed lacks
// (C2 draws no adolescent or adult) are interpolated between its drawn ages.
// (Zeetures: on unless OPENC2E_STAGE_GROWTH=off)
static bool partGrowthOn() {
	static const bool on = !getenv("OPENC2E_STAGE_GROWTH") || std::string(getenv("OPENC2E_STAGE_GROWTH")) == "parts";
	return on;
}

// a part's size in the reference breed at an age, interpolated (on a log
// scale) between the ages it was drawn at, held level beyond them
static float referencePartSize(char part, const StageGrowth& g, int age) {
	std::array<float, 7> s{};
	for (int a = 0; a <= 6; a++)
		s[a] = partSetSize(part, g.species, false, a, g.breed);
	if (s[age] > 0)
		return s[age];
	int lo = -1, hi = -1;
	for (int a = age - 1; a >= 0 && lo < 0; a--)
		if (s[a] > 0)
			lo = a;
	for (int a = age + 1; a <= 6 && hi < 0; a++)
		if (s[a] > 0)
			hi = a;
	if (lo >= 0 && hi >= 0)
		return s[lo] * std::pow(s[hi] / s[lo], (age - lo) / (float)(hi - lo));
	return lo >= 0 ? s[lo] : hi >= 0 ? s[hi] : 0;
}

// the age a breed's only set of pictures shows (by its body's size against
// the reference), or -1 if it has pictures at more than one age
static int oneSetDrawnAge(int species, bool female, int breed) {
	float own = bodySetSize(species, female, 0, breed);
	if (own <= 0)
		return -1;
	for (int a = 1; a <= 6; a++)
		if (bodySetSize(species, female, a, breed) > 0)
			return -1;
	const StageGrowth& g = stageGrowth(species);
	if (g.breed < 0)
		return -1;
	int drawn = -1;
	if (g.own) {
		// by every part of both sexes against the reference at each age (the
		// mean of the log size ratios), one age for the whole breed: judged
		// by the body alone, the C1-in-C2 Grendel's male (a chunky body on
		// child-sized head and limbs) was taken as drawn adult and never
		// grew, while its female was taken as a child and grew past him
		// (owner, 2026-11-27). Boney grendels come out adult either way.
		static std::map<std::pair<int, int>, int> cache;
		static unsigned seen = 0;
		if (breedFilesChangedSince(seen))
			cache.clear();
		if (auto it = cache.find({species, breed}); it != cache.end())
			return it->second;
		static const char parts[] = "abcdefghijkl";
		// (Blank pictures, to hide a part, are not counted: with its hidden
		// upper arms the Eryx Grendel was taken for a baby and grew by 45%,
		// where its legs and body are exactly a grendel child's.)
		float bestd = 1e9f, grown = 0;
		int same = 0; // (most parts of exactly an age's size)
		for (int a = 0; a <= 6; a++) {
			if (g.ages[a] <= 0)
				continue;
			float sum = 0;
			int n = 0, exact = 0;
			for (bool f : {false, true})
				for (const char* p = parts; *p; p++) {
					float mine = partSetSize(*p, species, f, 0, breed), ref = partSetSize(*p, g.species, false, a, g.breed);
					if (mine > 1.5f && ref > 0) {
						const float d = std::log(mine / ref);
						sum += d;
						exact += std::fabs(d) < 0.015f;
						n++;
					}
				}
			if (!n)
				continue;
			if (a == 3)
				grown = std::exp(sum / n);
			if (std::fabs(sum / n) < bestd && !same) {
				bestd = std::fabs(sum / n);
				drawn = a;
			}
			if (exact * 5 >= n * 2 && exact > same) {
				same = exact;
				drawn = a;
			}
		}
		// one set for every age is a grown-up's, if a little small, unless it
		// is well short of that (the C1-in-C2 Grendel, at 81%; the breeds
		// brought from Creatures 3 are 87 to 91% of a C2 norn)
		if (!same && grown >= 0.85f && drawn != 5) // (nor a senile's, as small as a child's)
			drawn = 3;
		cache[{species, breed}] = drawn;
	} else {
		for (int a = 6; a >= 0 && drawn < 0; a--)
			if (g.ages[a] > 0)
				drawn = a;
	}
	return drawn;
}

// For the Hatchery card: whether the engine fits every breed's pictures to
// the life stages it has none for (per-part growth), and the age a breed
// drawn at one age only looks (its size against its species' reference;
// a species with no reference of its own, the ettins, is taken as adult),
// or -1 for a breed with pictures at more than one age.
bool StageGrowthForEveryBreed() {
	return partGrowthOn();
}

int BreedOneSetLooksAge(int species, int breed) {
	for (bool female : {false, true}) {
		int a = oneSetDrawnAge(species, female, breed);
		if (a < 0)
			continue;
		return stageGrowth(species).own ? a : 4;
	}
	return -1;
}

// Growing old (owner, 2026-11-27: grendels and ettins should shrink a
// little in old age, "like norns"): a grendel or ettin shown at an old stage
// (old, senile) from younger pictures takes on the shrinking of C2's own norn
// (breed h: its old pictures are its youth's size, its senile ones about 87%,
// part by part). Breeds with old pictures of their own keep them; norns
// without any already follow breed h's growth, old age included.
static float agingFactor(char part, int foundstage, int stage) {
	if (stage < 5 || foundstage >= 5)
		return 1.0f;
	const StageGrowth& n = stageGrowth(0);
	if (n.species != 0 || n.breed < 0)
		return 1.0f;
	float old = referencePartSize(part, n, stage), grown = referencePartSize(part, n, 3);
	return old > 0 && grown > 0 ? std::min(1.0f, old / grown) : 1.0f;
}

// the factor for part `part` shown at `stage` from pictures found at
// `foundstage`
static float partGrowth(char part, int species, bool female, int breed, int foundstage, int stage) {
	// (only where the species' own growth has no old pictures to follow:
	// grendels and ettins; norns' growth is C2's norn's, old age and all)
	const StageGrowth& ref = stageGrowth(species);
	const bool refHasOld = ref.breed >= 0 && (ref.ages[5] > 0 || ref.ages[6] > 0);
	const float aging = refHasOld ? 1.0f : agingFactor(part, foundstage, stage);
	int drawn = oneSetDrawnAge(species, female, breed);
	if (drawn < 0)
		drawn = foundstage;
	if (drawn == stage)
		return aging;
	const StageGrowth& g = stageGrowth(species);
	if (g.breed < 0)
		return aging;
	float now = referencePartSize(part, g, stage), then = referencePartSize(part, g, drawn);
	if (now <= 0 || then <= 0)
		return aging;
	return now / then * aging;
}

// a breed made in Zeetures: its pictures and joints are as they were made
static bool madeInZeetures(int species, int breed) {
	return engine.version == 2 && BreedTraits::of(species, breed) != nullptr;
}

// Young proportions for every breed (owner, 2026-11-27: Kai babies lacked
// "the bigger head and other proportional elements of baby norns"). A breed
// with pictures at several ages may have drawn its young as its adult
// shrunk evenly (Kai: every part 0.57-0.70 of the adult), where C2's own
// norn keeps the head large and shortens the rest (head 0.90, body 0.76,
// thighs 0.68). Each part of a young set is scaled so that, against the
// breed's own adult set, it shrinks as its species' reference breed does
// (held within 0.75-1.4; within 3% of 1 left as drawn; the tail as the
// body, since tails differ by design). Kai babies come out
// with the head 1.30 and the body 1.15 times as drawn. Breeds already drawn
// like the reference (Midsummer, Goat, Scorpio, Frog) stay much as they are.
// Not the reference breed itself, nor breeds drawn at one age only
// (partGrowth above grows those). OPENC2E_PROPORTION_FIT=0 turns it off.
//
// A part that is another thing when grown is not judged by its size (packs
// from eem.foo, 2026-12-24): the Findhao Grendels' adults have wings drawn
// on their bodies, and the Draco Norns' have wings for arms, so their
// young's plain bodies and small wings were taken as drawn too small and
// blown up 1.4 times. Such a part (grown, far from the size the rest of the
// breed would make it; or grown from the young's by far more or less than
// the rest) goes with the breed's other parts. Dots, drawn to hide a part,
// are not counted.
// Ettins, who have no reference of their own, are fitted (to the grendels'
// growth) only if their young are not drawn smaller at all: the Gecko
// Ettins' baby and old pictures are the same, and those in between came
// out as giants.
// A breed made in Zeetures is left as it was made: the Breed Builder has
// fitted each age already, by the breed each part is from. Judged again, as
// one whole breed, a baby's bare head was taken as drawn too small beside
// the grown-up's with its mohawk, and blown up a second time (late,
// 2027-01-02: a baby with a Kai head, nearly half as large again).
static float proportionFit(char part, int species, bool female, int breed, int foundstage) {
	static const bool off = devenv("OPENC2E_PROPORTION_FIT") && std::string(devenv("OPENC2E_PROPORTION_FIT")) == "0";
	if (off || engine.version != 2 || foundstage < 0 || foundstage >= 4 || madeInZeetures(species, breed))
		return 1.0f;
	const StageGrowth& g = stageGrowth(species);
	if (g.breed < 0 || (g.species == species && g.breed == breed))
		return 1.0f;
	static std::map<std::tuple<int, bool, int, int>, std::map<char, float>> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	auto key = std::make_tuple(species, female, breed, foundstage);
	auto it = cache.find(key);
	if (it == cache.end()) {
		std::map<char, float> fit;
		// the breed's own grown-up set: its oldest age before old age (adult,
		// else adolescent, youth, child) above the one shown
		int adult = -1;
		for (int a = 4; a > foundstage && adult < 0; a--)
			if (bodySetSize(species, female, a, breed) > 0)
				adult = a;
		for (int a = 5; a <= 6 && adult < 0 && foundstage < 3; a++) // (or else, for the young, its old one)
			if (bodySetSize(species, female, a, breed) > 0)
				adult = a;
		// The legs against the breed's own grown-up legs: where those draw a
		// fish's tail (the MerNorns' youths and adults), against its oldest
		// young legs above the one shown, or else left as drawn. Measured
		// against the tail, a MerNorn baby's and child's legs (drawn the
		// size of C2's own norn's) came out 1.4 times as big (the owner's
		// report of 2026-12-19, a baby by the incubator).
		int legsAdult = adult;
		if (adult >= 0 && legSetIsTail(species, female, adult, breed)) {
			legsAdult = -1;
			for (int a = adult - 1; a > foundstage && legsAdult < 0; a--)
				if (partSetSize('c', species, female, a, breed) > 0 && !legSetIsTail(species, female, a, breed))
					legsAdult = a;
		}
		auto isLeg = [](char c) { return c >= 'c' && c <= 'h'; };
		if (adult >= 0) {
			static const char parts[] = "abcdefghijklmn";
			int n = 0;
			std::string shown;
			constexpr float DOT = 4.5f; // px
			std::map<char, float> raw, build; // (unclamped; and the grown part's size against the reference's)
			// A limb is scaled as one with its partner on the other side
			// (both thighs by one factor, both shins by one, and so on),
			// measured by the two pictures together: each scaled alone, the
			// C1 breeds' left and right files (the same leg, drawn to pictures
			// a few pixels apart in size) came out of different lengths. A
			// Purple Mountain baby girl had her left thigh 0.94 and her right
			// 1.11, and the longer leg, always the lower, stayed planted: she
			// walked east at 4.2 px a tick and west at 0.4, mostly stepping
			// on the spot (owner, 2026-12-05).
			auto partner = [](char c) {
				switch (c) {
					case 'c': return 'f';
					case 'f': return 'c';
					case 'd': return 'g';
					case 'g': return 'd';
					case 'e': return 'h';
					case 'h': return 'e';
					case 'i': return 'k';
					case 'k': return 'i';
					case 'j': return 'l';
					case 'l': return 'j';
					default: return '\0';
				}
			};
			for (const char* p = parts; *p; p++) {
				const int grownAge = isLeg(*p) ? legsAdult : adult; // (a partner is a leg too)
				if (grownAge < 0)
					continue;
				float young = partSetSize(*p, species, female, foundstage, breed), grown = partSetSize(*p, species, female, grownAge, breed);
				float ryoung = referencePartSize(*p, g, foundstage), rgrown = referencePartSize(*p, g, grownAge);
				if (young <= 0 || grown <= 0 || ryoung <= 0 || rgrown <= 0)
					continue;
				float dot = DOT;
				static const bool unpaired = devenv("OPENC2E_PROPORTION_UNPAIRED") != nullptr; // (each part alone, as before: to compare)
				if (char q = unpaired ? '\0' : partner(*p)) {
					float qyoung = partSetSize(q, species, female, foundstage, breed), qgrown = partSetSize(q, species, female, grownAge, breed);
					float qryoung = referencePartSize(q, g, foundstage), qrgrown = referencePartSize(q, g, grownAge);
					if (qyoung > 0 && qgrown > 0 && qryoung > 0 && qrgrown > 0) {
						young += qyoung;
						grown += qgrown;
						ryoung += qryoung;
						rgrown += qrgrown;
						dot = 2 * DOT;
					}
				}
				raw[*p] = (ryoung / rgrown) / (young / grown);
				if (young > dot && grown > dot && *p < 'm')
					build[*p] = grown / rgrown;
				n++;
			}
			auto middle = [](std::vector<float> v) {
				if (v.empty())
					return 1.0f;
				std::sort(v.begin(), v.end());
				return (v[(v.size() - 1) / 2] + v[v.size() / 2]) / 2;
			};
			std::vector<float> builds, raws;
			for (auto& [p, b] : build)
				builds.push_back(b), raws.push_back(raw[p]);
			const float usualBuild = middle(builds), usual = middle(raws);
			for (auto& [p, r] : raw) {
				const bool counted = build.count(p) > 0;
				const float odd = counted ? std::fabs(std::log(build[p] / usualBuild)) : 0;
				const bool another = !counted || odd > 0.55f || std::fabs(std::log(r / usual)) > 0.4f;
				const float f = std::clamp(another && p < 'm' ? usual : r, 0.75f, 1.4f);
				fit[p] = std::fabs(f - 1.0f) < 0.03f ? 1.0f : f;
			}
			if (raws.size() < 4 || (!g.own && usual > 0.85f))
				n = 0; // (next to nothing to judge by; an ettin whose young are drawn as young)
			// tails differ by design from breed to breed (Midsummer's long
			// tip, Goat's): they go with the body
			if (fit.count('b'))
				for (char tail : {'m', 'n'})
					if (fit.count(tail))
						fit[tail] = fit['b'];
			for (auto& [p, f] : fit)
				shown += fmt::format(" {}{:.2f}", p, f);
			if (n < 4)
				fit.clear();
			else {
				fmt::print("* PROPORTIONS species {} {} breed {} age {} (against its age {}{}):{}\n", species, female ? "female" : "male",
					breedSlotName(breed), foundstage, adult,
					legsAdult == adult ? std::string() : legsAdult < 0 ? std::string("; its legs a tail there, left as drawn") : fmt::format("; its legs a tail there, against its age {}", legsAdult), shown);
			}
		}
		it = cache.emplace(key, std::move(fit)).first;
	}
	auto p = it->second.find(part);
	return p == it->second.end() ? 1.0f : p->second;
}

// The scale of a part of a breed drawn over one of the game's (DrawnOver.h),
// growth and proportions in one; 0 if it was not, or this part has nothing
// to be judged by. Each part is made the percentage of the breed's own
// grown-up size that the source's part is of the source's, as the game shows
// it at that stage: a breed drawn small (the "from Hell" norns, at 58%) stays
// as small at every age, and one whose grown-ups have wings on their bodies
// or for arms, so that the pictures cannot be compared, goes by the parts
// that are still the source's. Old-age pictures of its own are kept as drawn
// (owner, 2026-11-27). OPENC2E_SOURCE_SCALE=0 turns it off.
static float sourceScale(char part, int species, bool female, int breed, int foundstage, int stage) {
	static const bool off = devenv("OPENC2E_SOURCE_SCALE") && std::string(devenv("OPENC2E_SOURCE_SCALE")) == "0";
	if (off || engine.version != 2 || foundstage < 0 || part < 'a' || part > 'n')
		return 0;
	if (foundstage >= 5 && stage <= foundstage)
		return 0;
	const DrawnOver::Source& src = DrawnOver::sourceOf(species, breed);
	if (src.species < 0)
		return 0;
	// (one set drawn over another species' grows as its own species does: the
	// Spotted Ettins are a norn baby's pictures, but at an ettin's full size)
	if (src.species != species && oneSetDrawnAge(species, female, breed) >= 0)
		return 0;
	using Key = std::tuple<int, bool, int, int, int>;
	static std::map<Key, std::map<char, float>> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	const Key key{species, female, breed, foundstage, stage};
	auto it = cache.find(key);
	if (it == cache.end()) {
		auto partner = [](char c) {
			const std::string left = "cdeij", right = "fghkl";
			if (size_t i = left.find(c); i != std::string::npos)
				return right[i];
			if (size_t i = right.find(c); i != std::string::npos)
				return left[i];
			return '\0';
		};
		// the source's part as the game shows it at a stage
		auto shownOne = [&](char p, int st) {
			for (int a = st; a >= 0; a--)
				if (const float d = partSetSize(p, src.species, female, a, src.slot); d > 0)
					return d * partGrowth(p, src.species, female, src.slot, a, st) * proportionFit(p, src.species, female, src.slot, a);
			return 0.0f;
		};
		auto shown = [&](char p, int st) { return shownOne(p, st) + (partner(p) ? shownOne(partner(p), st) : 0); };
		auto drawn = [&](char p, int st) { return partSetSize(p, species, female, st, breed) + (partner(p) ? partSetSize(partner(p), species, female, st, breed) : 0); };
		auto outline = [&](char c, int st) {
			auto* o = DrawnOver::outlineOf(fmt::format("{}{}{}{}", c, species + (female ? 4 : 0), st, breedSlotName(breed)));
			return o ? o : DrawnOver::outlineOf(fmt::format("{}{}{}{}", c, species + (female ? 0 : 4), st, breedSlotName(breed)));
		};
		auto known = [&](char p, int st) {
			auto one = [&](char c) { return DrawnOver::fromSource(c, species, female, st, breed) || (!DrawnOver::outlineOf(fmt::format("{}{}{}{}", c, species + (female ? 4 : 0), st, breedSlotName(breed))) && DrawnOver::fromSource(c, species, !female, st, breed)); };
			return one(p) && (!partner(p) || one(partner(p)));
		};
		// its grown-up set, as proportionFit's; or the one shown
		int grown = -1;
		if (foundstage < 5)
			for (int a = 4; a > foundstage && grown < 0; a--)
				if (bodySetSize(species, female, a, breed) > 0)
					grown = a;
		for (int a = 5; a <= 6 && grown < 0 && foundstage < 3; a++)
			if (bodySetSize(species, female, a, breed) > 0)
				grown = a;
		const bool oneSet = oneSetDrawnAge(species, female, breed) >= 0;
		if (grown < 0)
			grown = foundstage;
		// the age it looks. For a breed with one set, the one at whose sizes
		// all its parts are the same percentage of the source's: a norn baby's
		// head is 84% of a grown-up's and its body 69%, so a set drawn at 58%
		// of the baby's is not one drawn at half a grown-up's. Where the
		// source grows evenly and that cannot tell, the age it is as large
		// as, or else the age it was mostly drawn from. If the source has one
		// set itself, the age that set looks (the game's ettins' are a
		// grown-up's, though named a baby's).
		const int sourceOneSet = oneSetDrawnAge(src.species, female, src.slot);
		int grownAge = !oneSet ? grown : sourceOneSet >= 0 ? sourceOneSet : src.drawnAge;
		if (oneSet && sourceOneSet < 0) {
			std::map<int, float> uneven, larger; // (by age)
			for (int age : {0, 1, 3, src.drawnAge}) {
				std::vector<float> logs;
				for (char p = 'a'; p <= 'l'; p++)
					if (known(p, foundstage) && shown(p, age) > 0)
						logs.push_back(std::log(drawn(p, foundstage) / shown(p, age)));
				if (logs.empty())
					continue;
				float mean = 0, sum = 0;
				for (float v : logs)
					mean += v / (float)logs.size();
				for (float v : logs)
					sum += std::fabs(v - mean);
				uneven[age] = sum / (float)logs.size(), larger[age] = std::fabs(mean);
			}
			float least = 1;
			for (auto& [age, u] : uneven)
				least = std::min(least, u);
			float nearest = 0.08f;
			bool found = false;
			for (auto& [age, u] : uneven)
				if (u < least + 0.015f && larger[age] < nearest)
					nearest = larger[age], grownAge = age, found = true;
			if (!found && !(uneven.count(grownAge) && uneven[grownAge] < least + 0.015f))
				for (auto& [age, u] : uneven)
					if (u == least)
						grownAge = age;
		}
		auto middle = [](std::vector<float> v) {
			std::sort(v.begin(), v.end());
			return v.empty() ? 0.0f : (v[(v.size() - 1) / 2] + v[v.size() / 2]) / 2;
		};
		// each part's grown-up size against the source's, by those drawn
		// over it; the young's own if no grown-up part is
		std::map<char, float> size;
		std::vector<float> sizes, young;
		for (char p = 'a'; p <= 'l'; p++) {
			if (known(p, grown) && shown(p, grownAge) > 0)
				sizes.push_back(size[p] = drawn(p, grown) / shown(p, grownAge));
			if (known(p, foundstage) && shown(p, oneSet ? grownAge : foundstage) > 0)
				young.push_back(drawn(p, foundstage) / shown(p, oneSet ? grownAge : foundstage));
		}
		const float usualSize = sizes.size() >= 4 ? middle(sizes) : middle(young);
		std::map<char, float> fit;
		if (young.size() >= 4 && usualSize > 0) {
			for (char p = 'a'; p <= 'l'; p++)
				if (known(p, foundstage) && drawn(p, foundstage) > 0)
					fit[p] = shown(p, stage) * (size.count(p) ? size[p] : usualSize) / drawn(p, foundstage);
			// how much each part grows from the age drawn to the one shown
			// (heads less than bodies), and the set's scale besides
			auto grows = [&](char p) {
				const float from = shown(p, oneSet ? grownAge : foundstage);
				return from > 0 ? shown(p, stage) / from : 1.0f;
			};
			std::vector<float> scales;
			for (auto& [p, f] : fit)
				scales.push_back(f / grows(p));
			const float usual = middle(scales);
			for (char p = 'a'; p <= 'l'; p++) {
				if (fit.count(p) || drawn(p, foundstage) <= 0)
					continue;
				// a part of the breed's own: the scale the rest of the set was
				// drawn at, or, if its grown-up picture is the same thing in
				// another size, by that (a Kai baby's bare head cannot be
				// judged by the grown-up's, which has a mohawk)
				const float then = shown(p, grownAge), now = shown(p, stage);
				const float dot = partner(p) ? 9.0f : 4.5f;
				const DrawnOver::Outline *mine = outline(p, foundstage), *theirs = outline(p, grown);
				float f = usual * grows(p);
				if (grown != foundstage && mine && theirs && then > 0 && drawn(p, foundstage) > dot && DrawnOver::alike(*mine, *theirs) >= DrawnOver::SAME)
					f = now / then * drawn(p, grown) / drawn(p, foundstage);
				fit[p] = f;
			}
			if (fit.count('b'))
				fit['m'] = fit['n'] = fit['b']; // (tails differ by design: as the body)
			std::string shownFits;
			for (auto& [p, f] : fit) {
				f = std::clamp(f, 0.6f, 1.6f);
				if (std::fabs(f - 1.0f) < 0.03f)
					f = 1.0f;
				shownFits += fmt::format(" {}{:.2f}", p, f);
			}
			fmt::print("* AS SOURCE species {} {} breed {} stage {} from age {} (grown {}, {:.0f}% of the source):{}\n", species, female ? "female" : "male", breedSlotName(breed), stage, foundstage, grown, 100 * usualSize, shownFits);
		}
		it = cache.emplace(key, std::move(fit)).first;
	}
	auto p = it->second.find(part);
	return p == it->second.end() ? 0 : p->second;
}

float SkeletalCreature::growthOf(char part, int species, bool female, int breed, int foundstage, int stage) {
	if (partGrowthOn() && !madeInZeetures(species, breed))
		if (const float f = sourceScale(part, species, female, breed, foundstage, stage); f > 0)
			return f;
	return (partGrowthOn() ? partGrowth(part, species, female, breed, foundstage, stage) : stageScale(species, female, breed, stage)) * proportionFit(part, species, female, breed, foundstage);
}

// OPENC2E_SENILE_TINT=1 (prototype): a senile creature's pictures muted toward
// grey and lightened a little (owner, 2026-11-13); OPENC2E_SENILE_TINT=g,l
// sets the grey share and the lift
// (Zeetures: on unless OPENC2E_SENILE_TINT=0)
static bool senileTint(float& grey, float& lift) {
	static const char* v = getenv("OPENC2E_SENILE_TINT") ? getenv("OPENC2E_SENILE_TINT") : "1";
	if (std::string(v) == "0")
		return false;
	grey = 0.55f, lift = 0.08f;
	sscanf(v, "%f,%f", &grey, &lift);
	if (std::string(v) == "1")
		grey = 0.55f, lift = 0.08f;
	return true;
}

void SkeletalCreature::drewLook(const char* what) {
	if (std::find(drawnLooks.begin(), drawnLooks.end(), what) == drawnLooks.end())
		drawnLooks.push_back(what);
}

void SkeletalCreature::mutePart(int i, float grey, float lift) {
	images[i] = world.gallery->muted(images[i], grey, lift);
	if (i == 1)
		headSteps.push_back({false, grey, lift, 0, 0});
}

void SkeletalCreature::tingePart(int i, int r, int g, int b, float amount) {
	images[i] = world.gallery->tinged(images[i], r, g, b, amount);
	if (i == 1)
		headSteps.push_back({true, amount, (float)r, (float)g, (float)b});
}

// The last color steps of a part (letter x): what has happened to the
// creature lately, over its breed's, its genes', and its age's colors.
void SkeletalCreature::colourByEvents(int i, char x) {
	// a gold one that is ill or very hungry (CoatEffects.h)
	if (CoatEffects::dulled(this))
		mutePart(i, 0.5f, -0.1f), drewLook("Gold gone dull: ill or very hungry");
	// struck by lightning (Lightning.h): scorched (sooty, browned) for a
	// while, glowing (crackling with lightning) for a night, or
	// Frankenstein's creature's grey-green pallor. (The gallery's colour
	// tint fills C2 pictures' see-through parts with black; muting and
	// tingeing keep them.)
	// Glowing (owner, 2026-12-18: "the Lichtenberg figures--but in
	// violet"): violet Lichtenberg figures, the branching lines lightning
	// leaves on skin, over a slight lift that keeps its own colours, never
	// on the face (the head, and Creatures Village's ears). It was a pale
	// gold wash that looked too like the albino colour morph. The figures
	// are set by its moniker, so each creature has its own.
	if (Lightning::Look look = Lightning::lookOf(this); look == Lightning::SCORCHED)
		tingePart(i, 120, 80, 45, 0.55f), mutePart(i, 0.1f, -0.3f), drewLook("Scorched by lightning: sooty and browned for a while");
	else if (look == Lightning::GLOWING) {
		mutePart(i, -0.15f, 0.08f), drewLook("Glowing from lightning: violet lightning patterns on the body for a night");
		if (x != 'a' && x != 'o' && x != 'p') {
			const std::string mon = world.history ? world.history->findMoniker(creature->getGenome()) : std::string();
			uint32_t seed = 2166136261u; // (FNV-1a of the moniker and the part)
			for (char ch : mon + x)
				seed = (seed ^ (uint8_t)ch) * 16777619u;
			images[i] = world.gallery->lichtenberg(images[i], seed, Color{246, 228, 255, 255}, Color{160, 90, 255, 255});
		}
	}
	else if (look == Lightning::PALLID)
		tingePart(i, 110, 160, 105, 0.7f), mutePart(i, 0.15f, 0.0f), drewLook("The grey-green pallor of a creature brought back to life");
	// wet (WeatherCreatures.cpp: rain, or water): darker, a little
	// richer, as soaked fur and skin are, until it dries
	if (int wet = Weather::wetLook(this); wet > 0)
		tingePart(i, 24, 22, 30, 0.14f * wet), mutePart(i, -0.08f * wet, 0.0f), drewLook(wet >= 2 ? "Soaked: darker until they dry" : "Damp: a little darker until they dry");
	// frozen in the cryo cabinet (Experiments.h): icy cyan, a little
	// paler, fading after it is let out (owner, 2026-12-10)
	if (float k = Experiments::frost(this); k > 0)
		tingePart(i, 140, 228, 255, 0.62f * k), mutePart(i, 0.25f * k, 0.12f * k), drewLook("Frosted from the cryo cabinet: icy blue, fading");
	// the collective's lights (Collective.h): beaming, and a shield
	if (int rgb[3]; engine.version == 2)
		if (float k = Collective::glow(this, rgb); k > 0)
			tingePart(i, rgb[0], rgb[1], rgb[2], 0.75f * k);
}

// Its colors changed by an event alone (damp, frosted, lit): the steps in
// colourByEvents again, over the pictures skeletonInit had before them.
// skeletonInit finds, mends, scales, and tints every picture afresh, some
// tens of milliseconds a creature, and a shower did it for every creature
// it wet and again as each dried (performance, 2026-12-24). Made whole again
// where a picture could differ otherwise: the breeds' files changed, or
// legs recolored to the body as drawn (land legs).
void SkeletalCreature::recolour() {
	if (!beforeWeather[0] || landLegs == 1 || breedFilesChangedSince(breedFilesDrawn)) {
		skeletonInit();
		return;
	}
	drawnLooks = earlyLooks;
	headSteps.resize(std::min(headSteps.size(), headStepsBefore));
	for (int i = 0; i < SkeletalPartCount(); i++) {
		if (!beforeWeather[i])
			continue;
		images[i] = beforeWeather[i];
		colourByEvents(i, cee_bodyparts[i].letter);
	}
	swimFramesMade = false;
	if (swim.on)
		makeSwimFrames();
	// developer aid: OPENC2E_CHECK_RECOLOUR draws it whole again too, and
	// counts the parts whose pictures differ
	if (static const bool check = devenv("OPENC2E_CHECK_RECOLOUR") != nullptr; check) {
		static unsigned long asked = 0, differ = 0;
		std::array<std::shared_ptr<creaturesImage>, 17> quick;
		for (int i = 0; i < SkeletalPartCount(); i++)
			quick[i] = images[i];
		const auto looks = drawnLooks;
		const size_t steps = headSteps.size();
		skeletonInit();
		for (int i = 0; i < SkeletalPartCount(); i++) {
			bool same = (bool)quick[i] == (bool)images[i];
			if (same && images[i] && quick[i] != images[i]) {
				same = quick[i]->numframes() == images[i]->numframes();
				for (unsigned int f = 0; same && f < images[i]->numframes(); f++) {
					const Image &a = quick[i]->getImageForFrame(f), &b = images[i]->getImageForFrame(f);
					same = a.width == b.width && a.height == b.height && a.data.size() == b.data.size() && std::equal(a.data.begin(), a.data.end(), b.data.begin());
				}
			}
			differ += !same;
			if (!same)
				fmt::print("* CHECK_RECOLOUR t{} unid {} part {} ({}) differs, stage {}\n", world.tickcount, getUNID(), i, images[i] ? images[i]->getName() : "-", (int)creature->getStage());
		}
		differ += looks != drawnLooks || steps != headSteps.size();
		if (++asked % 20 == 0)
			fmt::print("* CHECK_RECOLOUR {} creatures, {} parts differ\n", asked, differ);
	}
}

void SkeletalCreature::skeletonInit() {
	glide = Glide(); // (its pictures and joints may change)
	walkCycle = WalkCycle();
	swimFramesMade = false; // (made again from the new pictures: makeSwimFrames)
	drawnLooks.clear();
	earlyLooks.clear();
	breedFilesChangedSince(breedFilesDrawn); // (recolour: drawn from the files as they are now)
	// starfreckle's lights (Starfreckle.h): its strength (0, 0.5 one copy,
	// 1 two), and each part's glow, made below
	for (auto& g : freckleGlow)
		g.reset();
	freckleEyes.reset();
	freckleK = 0;
	if (engine.version == 2 && !devenv("OPENC2E_NO_MORPHS"))
		freckleK = Heredity::strength(this, "starfreckle");
	// (OPENC2E_NO_PIGMENT, developer aid: drawn without)
	pigment = Pigment::Tint();
	static const bool noPigment = devenv("OPENC2E_NO_PIGMENT") != nullptr;
	if (engine.version == 2 && !noPigment && CreaturesTinted() && creature->getGenome())
		pigment = Pigment::tintOf(*creature->getGenome(), creature->isFemale());
	auto drawn = [this](const char* what) {
		drewLook(what);
		if (std::find(earlyLooks.begin(), earlyLooks.end(), what) == earlyLooks.end())
			earlyLooks.push_back(what);
	};
	// TODO: the exception throwing in here needs some more thought
	// TODO: if we throw an exception when we need to kill the creature off, else segfault :/

	// The C1 norns with the owner's faces (madeart/c1_faces.cpp), old or
	// senile: their hair turns gray, so nothing else of them does (owner,
	// 2026-12-25, in place of graying the whole creature, 2026-12-03); they
	// skip the lighter old tint below too, and the senile get only the
	// senile tint every creature gets. By the head's breed, as the faces go
	// with the head.
	// the breed whose settings it keeps (by its head)
	const BreedTraits::Traits* ownBreed = BreedTraits::of(dynamic_cast<oldCreature*>(creature));
	// parts turning into another breed (Assimilation.h: drawn as the
	// master's breed, part by part, until its genes are rewritten)
	Assimilation::Breed turned = engine.version == 2 ? Assimilation::looksOf(this) : Assimilation::Breed();
	// On land, one with a land form (an adult MerNorn) walks on legs
	// (landLegsTick): C2's own H norn legs, read from the player's game and
	// recoloured to its body in memory (owner, 2026-12-16, after seeing
	// them beside an H norn of the same age: the pack draws legs only for
	// its babies and children). Developer aid: OPENC2E_LAND_LEGS=h draws the
	// H legs as they are, and =child its own breed's child legs, recoloured
	// and sized as H's are to their body. Not while its legs are turning
	// into another breed's.
	static const std::string legsFrom = [] { const char* e = devenv("OPENC2E_LAND_LEGS"); return std::string(e ? e : ""); }();
	int legsStage = -1; // (the stage the legs' pictures are looked for from)
	bool legsMatched = false; // (recoloured to its body)
	int bodyFoundStage = -1, bodySpe = 0, bodyVar = 0; // (the body's pictures, as found)
	int headSpe = 0, headVar = 0;
	bool bodyFemale = false;
	if (landLegs == 1 && !turned.have[2]) {
		if (legsFrom == "child")
			legsStage = std::min(1, (int)creature->getStage()), legsMatched = true;
		else
			turned.have[2] = true, turned.speciesByte[2] = 0, turned.slotByte[2] = 'h' - 'a', legsMatched = legsFrom != "h";
	}
	auto regionOf = [](char x) {
		return (x == 'a' || x >= 'o') ? 0 : x == 'b' ? 1 : (x >= 'c' && x <= 'h') ? 2 : (x >= 'i' && x <= 'l') ? 3 : (x == 'm' || x == 'n') ? 4 : -1;
	};

	bool c1GrayHair = false;
	c1Faces = false;
	if (engine.version == 2) {
		creatureAppearanceGene* head = appearanceGeneForPart('a');
		int spe = head ? geneBreedSpecies(head->species) : (int)creature->getGenus();
		int var = head ? geneBreedSlot(head->species, head->variant) : (int)creature->getVariant();
		if (turned.have[0])
			spe = geneBreedSpecies(turned.speciesByte[0]), var = geneBreedSlot(turned.speciesByte[0], turned.slotByte[0]);
		if (spe == 0 && var >= 0 && var < 26 && strchr("abcefg", 'a' + var)) {
			c1Faces = MadeArt::c1FacesMade("a" + dataString(3, creature->isFemale(), 0, var));
			if (creature->getStage() >= 5)
				c1GrayHair = MadeArt::c1FacesMade("a" + dataString(5, creature->isFemale(), 0, var));
		}
		// (the Grouchy grendels', whose one age of pictures is read as a baby's)
		if (spe == 1 && creature->getStage() >= 5) {
			const std::string name = "a" + dataString(0, creature->isFemale(), 1, var);
			if (world.gallery->getImage(name, true)) // (read, if it was not yet)
				c1GrayHair = MadeArt::grendelFacesIn(name);
		}
	}

	// A fish's tail drawn as the legs (tailInLegs): read from the pictures
	// the genes give it, whatever breed it is, so a crossbreed with the
	// tail has it too; not from land legs (kept as read before).
	std::shared_ptr<creaturesImage> shinLeft, shinRight;
	std::shared_ptr<creaturesImage> bodyPicture; // (as found, before any colouring)

	std::array<int, 7> legIndex; // (body and legs of a set mended whole)
	legIndex.fill(-1);
	for (int i = 0; i < SkeletalPartCount(); i++) { // CV hackery
		if (engine.version == 1) // TODO: this is hackery to skip tails for C1
			if (i == 6 || i == 13)
				continue;

		// reset the existing image reference
		images[i].reset();

		// find the relevant gene
		char x = cee_bodyparts[i].letter;
		creatureAppearanceGene* partapp = appearanceGeneForPart(x);

		int partspecies, partvariant;
		partspecies = creature->getGenus();
		if (partapp) {
			if (engine.version > 1) {
				partspecies = geneBreedSpecies(partapp->species);
				partvariant = geneBreedSlot(partapp->species, partapp->variant);
			} else
				partvariant = partapp->variant;
		} else {
			partvariant = creature->getVariant();
		}
		if (int r = regionOf(x); r >= 0 && turned.have[r]) {
			partspecies = geneBreedSpecies(turned.speciesByte[r]);
			partvariant = geneBreedSlot(turned.speciesByte[r], turned.slotByte[r]);
		}

		int spe = partspecies;

		/*
		 * In order to find a sprite, we try our current stage first, then the stages below us,
		 * and then we try again with all lower variants, and if that fails for female sprites
		 * then we try the whole thing again but trying to find a male sprite.
		 */

		// find relevant sprite
		bool tryfemale = creature->isFemale();
		// (the file found, so its body data can be the matching one)
		int foundstage = -1, foundvar = -1;
		bool foundfemale = false, hiveHead = false;
		int fallback = 0;
		const int topStage = legsStage >= 0 && regionOf(x) == 2 ? legsStage : (int)creature->getStage();
		auto look = [&](bool fem, int stage, int var) {
			const int from = HiveQueen::pictureSlot(x, spe, fem, var); // (the Hivemind Ettins' females: the workers' head)
			if (!BorgNorns::leftOut(x, spe, fem, stage, var))
				images[i] = world.gallery->getImage(x + dataString(stage, fem, spe, from), true); // (a search: misses expected)
			if (images[i]) {
				foundstage = stage;
				foundvar = from;
				hiveHead = hiveHead || from != var;
				foundfemale = fem;
			}
			return images[i] != nullptr;
		};
		// The breed's own pictures first, of the other sex or an older age if
		// it has no others (Creatures 2; an older one is drawn smaller, by
		// partGrowth below). Slot by slot downward, as below, a breed drawn
		// for one sex only gave the other a stranger's body: a female Solar
		// Ettin was a Shee, and a male Radioaktiv Norn whatever was in the
		// slot before (packs from eem.foo, 2026-12-24).
		if (engine.version == 2) {
			for (bool fem : {tryfemale, !tryfemale})
				for (int s = topStage; s > -1 && !images[i]; s--)
					look(fem, s, partvariant);
			for (bool fem : {tryfemale, !tryfemale})
				for (int s = topStage + 1; s <= 6 && !images[i]; s++)
					look(fem, s, partvariant);
		}
		while (!images[i]) {
			int var = partvariant;
			while (var > -1 && !images[i]) {
				for (int s = topStage; s > -1 && !images[i]; s--)
					look(tryfemale, s, var);
				// past the game's own 26 slots, a missing picture falls back
				// to them, not slot by slot through thousands
				var = var > 26 ? 25 : var - 1;
			}
			if (!tryfemale) {
				// no pictures of that species at all (a mutation in the gene
				// for this part's breed can name a species only an added pack
				// has): the creature's own species' then. Without this the
				// birth failed half done, and the game crashed (2026-11-22).
				if (fallback >= 2)
					break;
				spe = fallback++ == 0 ? (int)creature->getGenus() : 0; // (then a norn's)
				tryfemale = creature->isFemale();
				continue;
			}
			tryfemale = false;
		}
		if (!images[i])
			throw Exception(fmt::format("SkeletalCreature couldn't find an image for part {:c} of species {}, variant {}, stage {}", x, (int)partspecies, (int)partvariant, (int)creature->getStage()));
		// (a pack's part short of pictures was read past its end: the Trans
		// Ettins' heads, 10 of 120, crashed the game when their expression
		// changed)
		if (engine.version == 2 && x <= 'n')
			images[i] = world.gallery->withEveryPose(images[i], x == 'a');
		if (engine.version < 3 && x == 'a')
			images[i] = world.gallery->specksFilled(images[i]);
		if (x == 'a' && c1GrayHair)
			images[i] = MadeArt::grayHaired(images[i]);
		if (x == 'd' || x == 'g') {
			(x == 'd' ? shinLeft : shinRight) = images[i];
			if (shinLeft && shinRight && landLegs != 1 && engine.version == 2) {
				const bool was = tailLegs;
				tailLegs = tailInLegs(shinLeft, shinRight);
				if (tailLegs != was && devenv("OPENC2E_WATCH_SWIM"))
					fmt::print("* WATCH SWIM t{} unid {} {} a tail (its legs' pictures {} and {}, stage {})\n", world.tickcount, getUNID(), tailLegs ? "has" : "no longer has", shinLeft->getName(), shinRight->getName(), (int)creature->getStage());
			}
		}

		// find relevant ATT data: the body data that goes with the sprite
		// found (same sex, age and breed). Looking it up as male only gave
		// female golden norns (breed k, whose male and female heads differ
		// in size and neck point) the male neck points: heads rode high.
		// (the Borg Norns': worked out from the breeds they were drawn over)
		const bool borg = engine.version == 2 && foundstage >= 0 && BorgNorns::isPack(spe, foundvar);
		const attFile* mended = borg ? BorgNorns::joints(x, spe, foundfemale, foundstage, foundvar) : nullptr;
		decltype(findBodyDataFile("")) attpath;
		if (foundstage >= 0)
			attpath = findBodyDataFile(x + dataString(foundstage, foundfemale, spe, foundvar) + ".att");
		// (none for that picture: those of the picture most like it)
		if (attpath.empty() && !mended && engine.version == 2 && foundstage >= 0)
			mended = BodyDataMatch::joints(x, spe, foundfemale, foundstage, foundvar);
		const bool ownJoints = !attpath.empty();
		int var = partvariant;
		while (var > -1 && attpath.empty()) {
			int stage_to_try = creature->getStage();
			while (stage_to_try > -1 && attpath.empty()) {
				attpath = findBodyDataFile(x + dataString(stage_to_try, false, spe, var) + ".att");
				stage_to_try--;
			}
			var = var > 26 ? 25 : var - 1;
		}
		if (attpath.empty() && !mended)
			throw Exception(fmt::format("SkeletalCreature couldn't find body data for part {:c} of species {}, variant {}, stage {}", x, (int)partspecies, (int)partvariant, creature->getStage()));

		// load ATT file
		// A file that can't be read (a breed pack's, with a stray character
		// or a short line) is passed over for another of the part's: its
		// other ages and variants, then a norn's. Its error went uncaught
		// in the creature's tick, so a creature growing into that age
		// crashed the game, at every load (GitHub issue #2, 0.82.2 on
		// Windows: ReadAttFile from skeletonInit from creatureAged).
		auto readAtt = [&](const decltype(attpath)& path, attFile& out) {
			try {
				FileReader attfile(path);
				out = ReadAttFile(attfile);
				return true;
			} catch (const std::exception& e) {
				static std::set<std::string> told;
				if (told.insert(path.string()).second)
					fmt::print(stderr, "warning: body data {} can't be read ({}); using another\n", path.string(), e.what());
				return false;
			}
		};
		if (mended)
			att[i] = *mended;
		else if (!readAtt(attpath, att[i])) {
			bool found = false;
			if (engine.version == 2 && foundstage >= 0)
				if (const attFile* like = BodyDataMatch::joints(x, spe, foundfemale, foundstage, foundvar))
					att[i] = *like, found = true;
			for (int sp : {(int)spe, 0}) {
				if (found)
					break;
				for (int v = sp == spe ? partvariant : 0; v > -1 && !found; v = v > 26 ? 25 : v - 1)
					for (int st = creature->getStage(); st > -1 && !found; st--)
						for (bool fem : {foundfemale, !foundfemale}) {
							auto other = findBodyDataFile(x + dataString(st, fem, sp, v) + ".att");
							if (!found && !other.empty() && other != attpath && readAtt(other, att[i])) {
								found = true;
								break;
							}
						}
				if (found)
					break;
			}
			if (!found)
				throw Exception(fmt::format("SkeletalCreature couldn't load body data for part {:c} of species {}, variant {}, stage {} (tried file {})", x, (int)partspecies, (int)partvariant, creature->getStage(), attpath.string()));
		}

		// (a pack's pictures and joints, mended where they were copied or
		// resized from the game's and left wrong: PartMend.h)
		static const bool noMend = devenv("OPENC2E_NO_PART_MEND") != nullptr; // (to compare)
		const PartMend::Mended* repaired = nullptr;
		const bool asMade = foundstage >= 0 && madeInZeetures(spe, foundvar);
		if (!noMend && !asMade && !mended && ownJoints && engine.version == 2 && foundstage >= 0)
			repaired = &PartMend::mend(x, spe, foundfemale, foundstage, foundvar);
		if (x >= 'b' && x <= 'h' && repaired && repaired->wholeSet)
			legIndex[x - 'b'] = i;
		if (repaired && repaired->image)
			images[i] = repaired->image;
		const PartMend::Exact* exact = repaired && repaired->joints ? &repaired->exact : nullptr;
		if (exact)
			att[i] = repaired->att;
		else if (!asMade && !mended && ownJoints && engine.version == 2 && foundstage >= 0)
			if (const attFile* better = BodyDataMatch::better(x, spe, foundfemale, foundstage, foundvar))
				att[i] = *better; // (its own lie off the picture)

		// its body with the wings open, shown while it flies: added to its
		// pictures here, so that all that is done to those is done to them
		if (i == 0) {
			const bool had = flightAt != 0;
			flightAt = wingPositions = 0;
			if (asMade)
				if (const auto* t = BreedTraits::of(spe, foundvar))
					addFlightPictures(BreedTraits::flightPictures(spe, foundvar, foundfemale, foundstage), t->wingBeat);
			if (had != (flightAt != 0)) { // (posed again with the others, if it is in the air)
				air.poseKey = -1;
				for (auto* row : {&pose[0], &air.from[0], &air.posed[0]})
					if (flightRow(0, *row))
						*row -= FLIGHT_ROW;
				partx[0] = party[0] = 0;
			}
		}

		images[i] = tintBodySprite(images[i]);
		if (i == 0)
			bodyPicture = images[0];
		if (borg && BorgNorns::childsLimb(x, foundstage, creature->getStage()))
			images[i] = BorgNorns::machineGray(images[i], bodyPicture);
		// land legs (H norn's, or its childhood's): recoloured to its body's
		// mean colour now, the shading kept (owner, 2026-12-16)
		if (legsMatched && regionOf(x) == 2 && images[0]) {
			double br = 0, bg = 0, bb = 0, bn = 0, lr = 0, lg = 0, lb = 0, ln = 0;
			for (unsigned int f = 0; f < images[0]->numframes(); f++)
				ImageUtils::AddColours(images[0]->getImageForFrame(f), br, bg, bb, bn);
			for (unsigned int f = 0; f < images[i]->numframes(); f++)
				ImageUtils::AddColours(images[i]->getImageForFrame(f), lr, lg, lb, ln);
			if (bn > 0 && ln > 0 && lr > 0 && lg > 0 && lb > 0) {
				const float kr = (float)((br / bn) / (lr / ln)), kg = (float)((bg / bn) / (lg / ln)), kb = (float)((bb / bn) / (lb / ln));
				std::vector<Image> frames;
				for (unsigned int f = 0; f < images[i]->numframes(); f++)
					frames.push_back(ImageUtils::ScaleChannels(images[i]->getImageForFrame(f), kr, kg, kb));
				images[i] = imageManager::fromFrames(images[i]->getName() + "-landlegs", std::move(frames));
			}
		}
		// the colour steps below, on its picture and, for the head, kept
		// (headDrawnColour): Creature's View reads the eye from the
		// picture as found and colours what it read by these, so a tint
		// colours the eye but never decides which pixels are the eye
		if (i == 1) {
			headSource = images[i];
			headSteps.clear();
			greenEyesFrom = -1;
		}
		auto mute = [&](float grey, float lift) { mutePart(i, grey, lift); };
		auto tinge = [&](int r, int g, int b, float amount) { tingePart(i, r, g, b, amount); };
		// its pigment genes (Pigment.h; owner, 2026-12-23), before anything
		// that happens to it. (Land legs took its body's colour above.)
		if (!pigment.none() && !(legsMatched && regionOf(x) == 2)) {
			images[i] = world.gallery->pigmented(images[i], pigment.r, pigment.g, pigment.b, pigment.turn, pigment.swap);
			if (i == 1)
				headSteps.push_back({false, 0, 0, 0, 0, pigment});
		}
		// a hive queen's eyes, over the tint (HiveQueen.h): the pack's females,
		// and any female with the breed's genes who wears a worker's head
		if (i == 1 && engine.version == 2 && spe == 2 && foundfemale && foundvar == 0 && (hiveHead || (creature->getGenome() && HiveQueen::genesOf(*creature->getGenome())))) {
			if (auto green = HiveQueen::greenEyed(images[i]); green != images[i]) {
				images[i] = green;
				greenEyesFrom = (int)headSteps.size();
			}
		}

		// a breed drawn at one age only, scaled to the life stage: the
		// pictures and every joint point together, so the parts still meet
		// (the Borg Norns' adolescent pictures are drawn the size of a child)
		const int drawnStage = borg ? BorgNorns::sizedAs(foundstage) : foundstage;
		// (as growthOf, but for the Borg Norns)
		float k = partGrowthOn() ? partGrowth(x, spe, foundfemale, foundvar, drawnStage, creature->getStage())
								 : stageScale(spe, foundfemale, foundvar, creature->getStage());
		if (!borg) // (theirs are drawn over the game's own young: BorgNorns.h)
			k *= proportionFit(x, spe, foundfemale, foundvar, foundstage); // (young drawn as a shrunk adult)
		// (drawn over one of the game's breeds: just as that one grows)
		if (!borg && !asMade && partGrowthOn())
			if (const float f = sourceScale(x, spe, foundfemale, foundvar, foundstage, creature->getStage()); f > 0)
				k = f;
		// land legs from its childhood (legsStage), sized as C2's own H
		// norn's legs are to its body, at the stage they share nearest its
		// own, against its body as drawn (owner, 2026-12-16: grown by the
		// stage growth, they were "way too big")
		if (legsStage >= 0 && regionOf(x) == 2 && bodyFoundStage >= 0) {
			const int h = 'h' - 'a';
			for (int a = std::min(4, (int)creature->getStage()); a >= 0; a--) {
				const float hLeg = partSetSize(x, 0, foundfemale, a, h), hBody = partSetSize('b', 0, foundfemale, a, h);
				const float ownLeg = partSetSize(x, spe, foundfemale, foundstage, foundvar), ownBody = partSetSize('b', bodySpe, bodyFemale, bodyFoundStage, bodyVar);
				if (hLeg > 0 && hBody > 0 && ownLeg > 0 && ownBody > 0) {
					k = hLeg / hBody * ownBody * partk[0] / ownLeg / Lightning::sizeFactor(this); // (the body's k has the lightning's in it)
					break;
				}
			}
		}
		k *= Lightning::sizeFactor(this); // (grown or shrunk by lightning)
		if (const float f = Lightning::sizeFactor(this); f != 1.0f)
			drawn(f > 1.0f ? "Grown larger by lightning" : "Shrunk by lightning");
		partk[i] = k;
		// developer aid: OPENC2E_PRINT_PARTS prints each part's picture, its
		// scale and its joints (as before scaling), for checks over breeds
		if (static const bool on = devenv("OPENC2E_PRINT_PARTS") != nullptr; on) {
			std::string points;
			for (unsigned int f = 0; f < att[i].nolines && f < 10; f++) {
				points += f ? ";" : "";
				for (unsigned int j = 0; j < att[i].noattachments[f]; j++)
					points += fmt::format("{}{}", j ? "," : "", att[i].attachments[f][j]);
			}
			fmt::print("* PART {} {} stage {} of {}{}: {} x{:.3f} {}\n", x, creature->isFemale() ? "f" : "m", (int)creature->getStage(), spe, breedSlotName(partvariant),
				(char)x + dataString(foundstage, foundfemale, spe, foundvar), k, points);
		}
		if (i == 0)
			bodyFoundStage = foundstage, bodySpe = spe, bodyFemale = foundfemale, bodyVar = foundvar;
		else if (i == 1)
			headSpe = spe, headVar = foundvar;
		if (std::fabs(k - 1.0f) > 0.01f) {
			images[i] = world.gallery->scaled(images[i], k);
			for (size_t f = 0; f < att[i].attachments.size(); f++)
				for (size_t j = 0; j < att[i].attachments[f].size(); j++) {
					auto& v = att[i].attachments[f][j];
					v = (unsigned int)std::lround(k * (exact && f < exact->size() ? (*exact)[f][j] : (float)v));
				}
		}
		// colour morphs (Heredity.h; owner, 2026-12-17): its own inherited
		// colouring, before age, lightning and the weather change it.
		// OPENC2E_NO_MORPHS (developer aid) draws every creature without.
		static const bool noMorphs = devenv("OPENC2E_NO_MORPHS") != nullptr;
		if (!noMorphs) {
			const Heredity::Morphs::PartLook look = Heredity::Morphs::lookFor(this, x);
			// (the monochrome coat first, on the picture as found: it keeps
			// the eyes, so the head's steps for Creature's View are unchanged)
			if (const auto& m = look.mono; m.on)
				images[i] = world.gallery->monochrome(images[i], m.r, m.g, m.b, m.value, m.belly, m.keepSkin, m.keepEyes);
			if (look.snow) {
				images[i] = world.gallery->snowed(images[i], x != 'a' ? ImageUtils::NO_EYES : spe == 1 ? ImageUtils::RED_EYES : ImageUtils::COOL_EYES);
				if (i == 1) {
					headSteps.push_back({false, 0, 0, 0, 0});
					headSteps.back().snow = true;
				}
			}
			for (const auto& st : look.steps) {
				if (st.tinge)
					tinge(st.r, st.g, st.bl, st.a);
				else
					mute(st.a, st.b);
			}
			if (look.rosettes > 0)
				images[i] = world.gallery->rosetted(images[i], look.rosettes, look.seed + (uint32_t)x);
			// starfreckle (owner, 2026-12-19), last, so its marks show
			// through every other color, albino's too: faint pale marks
			// drawn in (one copy fainter), and the glow to add after dark
			if (freckleK > 0 && x >= 'a' && x <= 'n' && images[i]) {
				std::vector<std::array<int, 2>> joints;
				for (size_t f = 0; f < images[i]->numframes(); f++)
					if (i == 0 && isFlightFrame(f)) {
						auto& a = att[0].attachments[FLIGHT_ROW + (f - flightAt) % 10];
						joints.push_back({(int)a[0] - wingShift[f - flightAt][0], (int)a[1] - wingShift[f - flightAt][1]});
					} else
						joints.push_back(f < att[i].nolines && f < att[i].attachments.size() ? std::array<int, 2>{(int)att[i].attachments[f][0], (int)att[i].attachments[f][1]} : std::array<int, 2>{-1, -1});
				const Starfreckle::PartPictures pics = Starfreckle::picturesFor(images[i], x, joints, freckleK >= 1 ? 0.75f : 0.5f);
				images[i] = pics.day;
				freckleGlow[i] = pics.glow;
				if (x == 'a')
					freckleEyes = pics.eyes;
			}
		}
		float grey, lift;
		if (creature->getStage() == 6 && AgeTint(6, ownBreed, grey, lift))
			mute(grey, lift), drawn("Greyed by old age");
		// An old creature of a breed with no old-age pictures (the C1 norns
		// Brown Mouse, White Haired Pixie, Horse; Kai) shows its younger
		// pictures, scaled: they get a lighter version of the senile grey,
		// so age still shows (owner, 2026-11-15: scaling and colouring for
		// the C1 norns, as long as sprites added later do not clash). Decided
		// by the body's pictures (part 0), for the whole creature: once a
		// breed has its own old-age set, the body is found at that age and
		// this is off. The C1 norns whose hair turns gray do without it.
		// OPENC2E_OLD_TINT=g,l sets the grey share and lift; 0 turns it off.
		if (i == 0)
			oldWithoutArt = creature->getStage() == 5 && foundstage >= 0 && foundstage < 5;
		static const std::array<float, 2> oldTint = [] {
			std::array<float, 2> t{0.25f, 0.04f};
			if (const char* e = devenv("OPENC2E_OLD_TINT"))
				if (sscanf(e, "%f,%f", &t[0], &t[1]) < 1)
					t = {0.0f, 0.0f};
			return t;
		}();
		if (oldWithoutArt && !c1GrayHair && oldTint[0] > 0.0f)
			mute(oldTint[0], oldTint[1]), drawn("Greyed by old age");
		// (babies are drawn more vivid: AgeTint)
		if (creature->getStage() == 0 && AgeTint(0, ownBreed, grey, lift))
			mute(grey, lift), drawn("Extra-vivid colours while a baby (Preferences > Creatures)");
		beforeWeather[i] = images[i];
		if (i == 1)
			headStepsBefore = headSteps.size();
		colourByEvents(i, x);
	}
	// a set mended whole stands with both feet on the ground, from the front
	// and the back: rounding, joint after joint, had one in the air
	if (std::count(legIndex.begin(), legIndex.end(), -1) == 0)
		for (unsigned int f = 8; f < 10; f++) {
			std::array<int, 2> soles{};
			bool drawnBoth = true;
			for (int side = 0; side < 2; side++) {
				const int first = legIndex[1 + 3 * side], second = legIndex[2 + 3 * side], foot = legIndex[3 + 3 * side];
				auto y = [&](int part, int joint) { return (int)att[part].attachments[f][2 * joint + 1]; };
				const int low = PartMend::lowestDrawn(*images[foot], f);
				drawnBoth &= low >= 0;
				soles[side] = y(legIndex[0], 1 + side) + y(first, 1) - y(first, 0) + y(second, 1) - y(second, 0) + low - y(foot, 0);
			}
			if (!drawnBoth)
				continue;
			const auto up = PartMend::levelled(soles[0], soles[1]);
			for (int side = 0; side < 2; side++) {
				auto& v = att[legIndex[3 + 3 * side]].attachments[f][1];
				v = (unsigned int)std::max(0, (int)v + up[side]);
			}
		}
	// a head of another breed than its body, on a neck off the body's picture:
	// seated on it (PartMend::neckMove; a playtester's grendel and norn child,
	// 2026-12-31, its head in the air beside it as it bent)
	static const bool noNeck = devenv("OPENC2E_NO_NECK_MEND") != nullptr; // (to compare)
	if (!noNeck && engine.version == 2 && images[0] && images[1] && (bodySpe != headSpe || bodyVar != headVar))
		for (size_t f = 0; f < PartMend::VIEWS && f < att[0].attachments.size() && f < att[1].attachments.size(); f++) {
			auto &neck = att[0].attachments[f], &joint = att[1].attachments[f];
			const auto by = PartMend::neckMove(*images[0], (int)neck[0], (int)neck[1], *images[1], (int)joint[0], (int)joint[1], (unsigned int)f);
			// (the same with its wings open, in the air)
			for (size_t row : {f, f + (size_t)FLIGHT_ROW})
				if (row < att[0].attachments.size())
					for (int c = 0; c < 2; c++) {
						auto& v = att[0].attachments[row][c];
						v = (unsigned int)std::max(0, (int)v + by[c]);
					}
		}
	// swimming: its turned pictures, from these (Swimming.cpp)
	if (swim.on)
		makeSwimFrames();
}

bool SkeletalCreature::mouthUnderWater() const {
	auto* oc = dynamic_cast<const oldCreature*>(creature);
	return oc && oc->mouthUnder();
}

// Babies are drawn more vivid (owner, 2026-11-14: babies "more vibrant";
// chose +100% of the options shown, "subtlety is not needed"): their
// pictures' colours are pushed away from grey by 1.0 (twice as saturated),
// the reverse of the old's grey. OPENC2E_BABY_VIVID=s sets another strength
// (0 turns it off). Preferences > Creatures turns it off and on
// (NewbornsVivid).
bool AgeTint(int stage, const BreedTraits::Traits* breed, float& grey, float& lift) {
	grey = lift = 0;
	if (stage == 6)
		return !(breed && breed->ancientsAsDrawn) && senileTint(grey, lift);
	static const float babyVivid = [] {
		const char* e = devenv("OPENC2E_BABY_VIVID");
		return e ? (float)atof(e) : 1.0f;
	}();
	if (stage != 0 || babyVivid <= 0.0f || (breed && breed->babiesAsDrawn) || !NewbornsVivid())
		return false;
	grey = -babyVivid;
	return true;
}

static int s_newbornsVivid = -1; // -1: not read yet

bool NewbornsVivid() {
	if (s_newbornsVivid < 0)
		s_newbornsVivid = readPlayerSetting("newborn-vivid") == "0" ? 0 : 1;
	return s_newbornsVivid == 1;
}

void SetNewbornsVivid(bool on) {
	if (NewbornsVivid() == on)
		return;
	s_newbornsVivid = on ? 1 : 0;
	writePlayerSetting("newborn-vivid", on ? "1" : "0");
	// (the babies drawn again, vivid or not)
	for (auto& a : world.agents)
		if (auto* sc = a && !a->isDying() ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr)
			if (sc->getCreature() && sc->getCreature()->getStage() == 0)
				sc->skeletonInit();
}

bool CreaturesTinted() {
	return readPlayerSetting("creature-tint") != "0"; // (kept answers: cheap)
}

void SetCreaturesTinted(bool on) {
	if (CreaturesTinted() == on)
		return;
	writePlayerSetting("creature-tint", on ? "1" : "0");
	for (auto& a : world.agents)
		if (auto* sc = a && !a->isDying() ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr)
			if (sc->getCreature())
				sc->skeletonInit();
}

Color SkeletalCreature::headDrawnColour(Color c, bool eyes) const {
	float r = c.r, g = c.g, b = c.b;
	for (size_t k = eyes && greenEyesFrom > 0 ? (size_t)greenEyesFrom : 0; k < headSteps.size(); k++) {
		const HeadStep& s = headSteps[k];
		if (s.snow) {
			if (!eyes) // (they keep their color)
				ImageUtils::SnowColour(r, g, b, 118.0f);
		} else if (!s.pigment.none())
			ImageUtils::PigmentColour(r, g, b, s.pigment.r, s.pigment.g, s.pigment.b, s.pigment.turn, s.pigment.swap);
		else if (s.tinge)
			ImageUtils::TingeColour(r, g, b, (int)s.b, (int)s.c, (int)s.d, s.a);
		else
			ImageUtils::MuteColour(r, g, b, s.a, s.b);
	}
	auto byte = [](float v) { return (uint8_t)std::clamp(v, 0.0f, 255.0f); };
	return Color{byte(r), byte(g), byte(b), c.a};
}

std::shared_ptr<creaturesImage> SkeletalCreature::tintBodySprite(std::shared_ptr<creaturesImage> s) {
	// TODO: don't bother tinting if we don't need to

	// TODO: work out tinting for other engine versions
	if (engine.version > 2) {
		std::shared_ptr<creaturesImage> newimage = world.gallery->tint(s, creature->getTint(0), creature->getTint(1), creature->getTint(2), creature->getTint(3), creature->getTint(4));
		return newimage;
	}

	return s;
}

void SkeletalCreature::drawPart(RenderTarget* renderer, const std::shared_ptr<creaturesImage>& image, unsigned int frame, int px, int py, const RenderOptions& opts, bool wet) {
	if (Starfreckle::noting() && image && frame < image->numframes()) // (covers a starfreckled glow drawn before it)
		Starfreckle::noteCover(image, frame, px, py, opts.mirror, (int)std::lround(image->width(frame) * opts.scale), (int)std::lround(image->height(frame) * opts.scale));
	if (!wet) {
		renderer->renderCreaturesImage(image, frame, px, py, opts);
		return;
	}
	constexpr float SOAKED = 0.45f; // (of the full underwater colour)
	RenderOptions soaked = opts;
	underWaterTint(0.0f, soaked, tintShown * SOAKED);
	renderer->renderCreaturesImage(image, frame, px, py, soaked);
}

// starfreckle's glow (Starfreckle.h): where each part's glow goes, noted as
// the part is drawn, for SkyTint::draw to add over the night's darkness
void SkeletalCreature::noteFreckles(int i, unsigned int frame, int px, int py) {
	if (i < 0 || i >= 17 || !freckleGlow[i])
		return;
	const bool asleep = creature && creature->isAsleep();
	Starfreckle::noteGlow(freckleGlow[i], frame, px, py, Starfreckle::glowStrength(freckleK, freckleSurge, asleep));
	if (i == 1 && freckleEyes && !eyesclosed && blinkticks <= 0) // (the eyes' glow: a separate piece)
		Starfreckle::noteGlow(freckleEyes, frame, px, py, Starfreckle::eyeStrength(freckleK, freckleSurge));
}

void SkeletalCreature::noteFreckleHalo(int xoffset, int yoffset) {
	const float k = Starfreckle::haloStrength(freckleK, freckleSurge);
	if (k > 0)
		Starfreckle::noteHalo(xoffset + getWidth() / 2.0f, yoffset + getHeight() / 2.0f, std::max(getWidth(), getHeight()) * 0.75f, k);
}

void SkeletalCreature::render(RenderTarget* renderer, int xoffset, int yoffset) {
	yoffset -= (int)std::lround(hopLift()); // (up in a hop: Hops.cpp)
	// nowhere near the picture (the world is drawn three times for its
	// wraparound): none of its parts would be drawn (performance,
	// 2026-11-16); the margin covers poses whose pictures differ in size
	// from the ones its bounds were worked out with
	if (!displaycore) {
		const int margin = 32 + flightReach();
		if (xoffset + drawnwidth + margin < 0 || xoffset - margin > renderer->getWidth() || yoffset + drawnheight + margin < 0 || yoffset - margin > renderer->getHeight())
			return;
	}
	// in the cryo cabinet: drawn only within its doorway, so no part of it
	// shows past the cabinet's sides (Experiments::cabinetClip). The clip is
	// in the target's pixels: xoffset, yoffset are where its x, y are drawn.
	float d0, d1, d2, d3;
	struct Unclip {
		RenderTarget* r;
		bool on;
		~Unclip() {
			if (on)
				r->setClip(Rect2f{});
		}
	} unclip{renderer, Experiments::cabinetClip(this, d0, d1, d2, d3)};
	if (unclip.on)
		renderer->setClip(Rect2f(xoffset + d0 - (int)x, yoffset + d1 - (int)y, d2 - d0, d3 - d1));
	// (soaked from a swim: tinted all over until dry)
	const bool wet = engine.version == 2 && tintedAllOver() && !unclip.on && !displaycore;
	// starfreckle's glow (Starfreckle.h), noted as each part is drawn: not
	// in the cryo cabinet's clip, nor in a swim pose's turned pictures
	const bool freckles = freckleDrawing = freckleK > 0 && !unclip.on && !displaycore && !swim.on;
	if (freckles)
		noteFreckleHalo(xoffset, yoffset);
	if (!displaycore && renderFlying(renderer, xoffset, yoffset, wet))
		return;
	if (!displaycore && renderGliding(renderer, xoffset, yoffset, wet))
		return;
	bool mirror_body_parts = (world.variables["engine_mirror_creature_body_parts"] == 1);

	// in water: its ripples (behind it) and drops (in front) (Swimming.cpp);
	// a swimmer is drawn gliding between ticks (swimGlide). (fxX, fxY: where
	// the world's 0, 0 is drawn.)
	const float fxX = (float)xoffset - (int)x, fxY = (float)yoffset - (int)y;
	if (int gx, gy; !displaycore && swimGlide(gx, gy))
		xoffset += gx, yoffset += gy;
	const bool fx = engine.version == 2 && !displaycore && (!swimFx.ripples.empty() || !swimFx.drops.empty());
	if (fx)
		renderSwimFx(renderer, fxX, fxY, false);

	unsigned int orderbuf[17];
	const unsigned int* order = drawOrder(orderbuf);
	for (int j = 0; j < 17; j++) {
		int i = order[j];
		if (i >= SkeletalPartCount())
			continue; // CV hackery

		if (engine.version == 1) // TODO: this is hackery to skip tails for C1
			if (i == 6 || i == 13)
				continue;

		bodypartinfo* part = &cee_bodyparts[i];

		unsigned int ourpose = pose[i];

		bool mirror = false;
		if (i != 14 && i != 15 && mirror_body_parts && ourpose >= 4 && ourpose <= 7) {
			ourpose -= 4;
			mirror = true;
		}

		// adjust for pregnancy/facial expressions/etc as necessary (hair:
		// TODO 16 * hair); a swim pose's turned picture
		(void)part;
		int beatX, beatY; // (wings that beat)
		ourpose = beatingFrame(i, ourpose, wingTicks(), beatX, beatY);

		assert(images[i]);

		RenderOptions render_opts;
		render_opts.mirror = mirror;
		const int px = partx[i] + adjustx + xoffset + beatX, py = party[i] + adjusty + yoffset + beatY;
		drawPart(renderer, images[i], ourpose, px, py, render_opts, wet);
		if (freckles && !mirror)
			noteFreckles(i, ourpose, px, py);

		if (displaycore) {
			// TODO: we draw a lot of points twice here :)
			Color color{0xff, 0x1e, 0xff, 0xcc};
			int atx = attachmentX(i, 0) + xoffset, aty = attachmentY(i, 0) + yoffset;
			renderer->renderLine(atx - 1, aty, atx + 1, aty, color);
			renderer->renderLine(atx, aty - 1, atx, aty + 1, color);
			atx = attachmentX(i, 1) + xoffset;
			aty = attachmentY(i, 1) + yoffset;
			renderer->renderLine(atx - 1, aty, atx + 1, aty, color);
			renderer->renderLine(atx, aty - 1, atx, aty + 1, color);
		}
	}
	if (fx)
		renderSwimFx(renderer, fxX, fxY, true);
}

float SkeletalCreature::footX() {
	float fx = x + attachmentX(downfoot_left ? 11 : 12, 1);
	if (world.map) {
		MetaRoom* m = world.map->metaRoomAt(x, y);
		if (!m)
			m = world.map->wrappingMetaRoomNear(fx, y);
		if (m && m->wraparound()) {
			if (fx >= (int)m->x() + (int)m->width())
				fx -= m->width();
			else if (fx < (int)m->x())
				fx += m->width();
		}
	}
	return fx;
}

int SkeletalCreature::attachmentX(unsigned int part, unsigned int id) {
	return partx[part] + att[part].attachments[pose[part]][0 + (id * 2)] + adjustx;
}

bool SkeletalCreature::headTop(float& hx, float& hy) {
	if (!images[1])
		return false;
	hx = x + partx[1] + adjustx + images[1]->width(pose[1]) / 2.0f;
	hy = y + party[1] + adjusty;
	return true;
}

namespace {
// a head picture's visible box and, on each side, the middle height of its
// outermost column (the snout tip, facing that way): worked out once per
// picture and frame
struct HeadShape {
	int l = 0, t = 0, r = 0, b = 0, tipRight = 0, tipLeft = 0;
	bool ok = false;
};
HeadShape headShape(const creaturesImage* img, unsigned int frame) {
	static std::map<std::pair<const creaturesImage*, unsigned int>, HeadShape> cache;
	static unsigned seen = 0; // (a picture read again may take an old one's address)
	if (breedFilesChangedSince(seen))
		cache.clear();
	auto key = std::make_pair(img, frame);
	if (auto it = cache.find(key); it != cache.end())
		return it->second;
	HeadShape s;
	int w = (int)img->width(frame), h = (int)img->height(frame);
	s.l = w;
	s.t = h;
	s.r = -1;
	s.b = -1;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (!img->transparentAt(frame, x, y)) {
				s.l = std::min(s.l, x);
				s.r = std::max(s.r, x);
				s.t = std::min(s.t, y);
				s.b = std::max(s.b, y);
			}
	if (s.r >= s.l && s.b >= s.t) {
		auto middle = [&](int x) {
			int sum = 0, n = 0;
			for (int y = 0; y < h; y++)
				if (!img->transparentAt(frame, x, y)) {
					sum += y;
					n++;
				}
			return n ? sum / n : s.b;
		};
		s.tipRight = middle(s.r);
		s.tipLeft = middle(s.l);
		s.r += 1;
		s.b += 1;
		s.ok = true;
	}
	cache[key] = s;
	return s;
}
} // namespace

int SkeletalCreature::headSpare() const {
	const HeadShape s = images[1] ? headShape(images[1].get(), pose[1]) : HeadShape();
	return s.ok ? s.t : 0;
}

bool SkeletalCreature::bubbleSpot(float& bx, float& by) {
	if (!images[1] || pose[1] >= images[1]->numframes())
		return false;
	unsigned int view = pose[1];
	HeadShape s = headShape(images[1].get(), view);
	if (!s.ok)
		return false;
	bool right = view <= 3 || view == 8;
	float y = right ? s.tipRight : s.tipLeft;
	// looking up: higher (slightly up: 45% of the head's height from its
	// top; fully up: 25%), and at least as high as the head's mouth point
	if (view == 2 || view == 6 || view == 3 || view == 7) {
		float share = (view == 2 || view == 6) ? 0.45f : 0.25f;
		y = std::min(y, s.t + share * (s.b - s.t));
		if (att[1].nolines > view && att[1].noattachments[view] >= 4)
			y = std::min(y, (float)att[1].attachments[view][3]);
	}
	float headx = x + partx[1] + adjustx, heady = this->y + party[1] + adjusty;
	// the bubble picture has its bubble in columns 8-21, its bottom at row 42
	bx = headx + (right ? s.r + 3 - 8 : s.l - 3 - 21);
	by = heady + y - 42 + 4;
	return true;
}

bool SkeletalCreature::mouthSpot(float& mx, float& my, int& way) {
	if (!images[1] || pose[1] >= images[1]->numframes() || pose[1] >= 9)
		return false;
	const unsigned int view = pose[1];
	const HeadShape s = headShape(images[1].get(), view);
	if (!s.ok)
		return false;
	way = view == 8 ? 0 : view <= 3 ? 1 : -1;
	// (the second point of a head's att is its mouth; where a breed has none
	// there, or it is far off the face, a little below the snout's tip)
	float x = way > 0 ? s.r - 1.0f : way < 0 ? (float)s.l : (s.l + s.r) / 2.0f, y = s.t + 0.72f * (s.b - s.t);
	if (att[1].nolines > view && att[1].noattachments[view] >= 4) {
		const float ax = (float)att[1].attachments[view][2], ay = (float)att[1].attachments[view][3];
		if (ax >= s.l - 4 && ax <= s.r + 4 && ay > s.t + 0.3f * (s.b - s.t) && ay <= s.b + 2) {
			y = ay;
			x = way == 0 ? ax : way > 0 ? std::max(ax, x - 6) : std::min(ax, x + 6);
		}
	}
	mx = this->x + partx[1] + adjustx + x;
	my = this->y + party[1] + adjusty + y;
	return true;
}

int SkeletalCreature::attachmentY(unsigned int part, unsigned int id) {
	return party[part] + att[part].attachments[pose[part]][1 + (id * 2)] + adjusty;
}

void SkeletalCreature::recalculateSkeleton() {
	// (a swim pose's turned pictures, made again after skeletonInit)
	if (!swimFramesMade)
		for (int i = 0; i < 14; i++)
			if (pose[i] >= 16) {
				makeSwimFrames();
				break;
			}
	glideBegin();
	int lowestx = 0, lowesty = 0, highestx = 0, highesty = 0;

	for (int i = 0; i < SkeletalPartCount(); i++) {
		if (engine.version == 1) // TODO: this is hackery to skip tails for C1
			if (i == 6 || i == 13)
				continue;

		bodypartinfo* part = &cee_bodyparts[i];

		if (part->parent == -1) {
			partx[i] = 0;
			party[i] = 0;
			// (with its wings open: moved so that the middle of its body is
			// where the usual picture has it, and the bounds are as without)
			if (flightRow(i, pose[i])) {
				auto middle = [&](unsigned int row, int c) {
					auto& a = att[i].attachments[row];
					return (2 * (int)a[c] + (int)a[2 + c] + (int)a[4 + c]) / 4.0f;
				};
				partx[i] = (int)std::lround(middle(pose[i] - FLIGHT_ROW, 0) - middle(pose[i], 0));
				party[i] = (int)std::lround(middle(pose[i] - FLIGHT_ROW, 1) - middle(pose[i], 1));
			}
		} else {
			attFile& bodyattinfo = att[0];
			// attFile &attinfo = att[i];

			int attachx = att[i].attachments[pose[i]][0];
			int attachy = att[i].attachments[pose[i]][1];
			int x, y;

			if (part->parent == 0) { // linking to body
				x = partx[0] + (int)bodyattinfo.attachments[pose[0]][part->attorder * 2];
				y = party[0] + (int)bodyattinfo.attachments[pose[0]][(part->attorder * 2) + 1];
			} else { // extra limb
				attFile& parentattinfo = att[part->parent];

				x = partx[part->parent] + parentattinfo.attachments[pose[part->parent]][part->attorder * 2];
				y = party[part->parent] + parentattinfo.attachments[pose[part->parent]][(part->attorder * 2) + 1];
			}

			x = x - attachx;
			y = y - attachy;

			partx[i] = x;
			party[i] = y;

			if (x < lowestx) {
				lowestx = x;
			}
			if (y < lowesty) {
				lowesty = y;
			}
			const unsigned int f = pose[i] >= 16 ? pictureFrame(i, pose[i]) : pose[i];
			if (x + (int)images[i]->width(f) > highestx) {
				highestx = x + images[i]->width(f);
			}
			if (y + (int)images[i]->height(f) > highesty) {
				highesty = y + images[i]->height(f);
			}
		}
	}

	adjustx = -lowestx;
	adjusty = -lowesty;
	drawnwidth = std::max(1, highestx - lowestx);
	drawnheight = std::max(1, highesty - lowesty);

	// TODO: muh, we should cooperate with physics system etc
	// (swimming: the middle of the body is kept instead, setSwimPose)
	if (!carriedby && !invehicle && calculated && !swim.on) {
		int orig_footpart = (downfoot_left ? 11 : 12);
		float oldbottom = y + height; // height is the lower foot's y, from the last calculation
		// adjust location to match foot
		float dx = attachmentX(orig_footpart, 1) - oldfootx;
		// C2: a creature in the air does not walk. Its walk carried on while
		// it fell (the mind's walk goes on, and each step moved it on by the
		// planted foot's stride), and nothing checks walls in the air, so a
		// norn that went off the ledge by the west lift (x 494, y 1540) came
		// down 184 px further east, through the rock face into the room
		// below (owner, 2026-11-13). Moving up or down, or well clear of the
		// floor, a pose change keeps it where it is across (the floor test
		// alone missed a fall through an open floor between two rooms).
		if (engine.version == 2 && falling && world.map) {
			float cx = x + getWidth() / 2.0f, feet = y + height;
			std::shared_ptr<Room> r = world.map->roomAt(cx, feet - 1);
			if (std::fabs(vely) > 3.0f || !r || r->floorYatX(cx) - feet > 8.0f)
				dx = 0;
			// settling on the floor after a hop (still "falling", so no foot
			// snapping checks walls): a pose change does not carry it into a
			// room it could not walk into. Knocked back by a hit at the end of
			// the floor under the lab dome, norns were stepped through the
			// wall (a doorway of 50) onto the open floor beyond, and fell.
			if (dx != 0 && r) {
				std::shared_ptr<Room> to = world.map->roomAt(cx - dx, feet - 1);
				if (to != r && (!to || !world.map->hasDoor(r, to) || world.map->getDoorPerm(r, to) < size))
					dx = 0;
			}
		}
		moveTo(x - dx, y - (attachmentY(orig_footpart, 1) - oldfooty));
		if (engine.version == 2 && falling) {
			// While physics is in charge (falling, landing, bouncing), nothing snaps the
			// feet back to a floor, and keeping the previous down foot fixed lets the
			// other foot reach lower in the new pose. That pushed the body's bottom edge
			// through floors into the room below (e.g. through the pond bottom), where
			// physics then let the creature keep falling. Never let a pose change move
			// the lowest foot down while falling.
			float newlowest = std::max(attachmentY(11, 1), attachmentY(12, 1));
			if (y + newlowest > oldbottom)
				moveTo(x, oldbottom - newlowest);
		}
	}

	// work out which foot is down
	const bool wasLeft = downfoot_left;
	int leftfoot = attachmentY(11, 1);
	int rightfoot = attachmentY(12, 1);
	downfoot_left = (rightfoot < leftfoot);
	// (C2, a step of a walk: the foot that walks on, when the lower one
	// would pull the body back; readWalkCycle. OPENC2E_NO_STANCE_FIX to
	// compare.)
	static const bool noStance = devenv("OPENC2E_NO_STANCE_FIX") != nullptr;
	if (engine.version == 2 && gaitStep >= 0 && !noStance && readWalkCycle() && gaitStep < walkCycle.size && walkCycle.stance[gaitStep])
		downfoot_left = walkCycle.stance[gaitStep] == 11;
	if (armsOnly)
		downfoot_left = wasLeft;
	// (a step of a walk moving the weight onto the other foot: how far apart
	// the feet are then is the creature's stride, for dropEdgeStop)
	if (engine.version == 2 && gaitStep >= 0 && downfoot_left != wasLeft) {
		const float apart = std::fabs(attachmentX(11, 1) - attachmentX(12, 1));
		if (apart >= 8.0f)
			walkStride = apart;
	}

	calculated = true;
	int orig_footpart = (downfoot_left ? 11 : 12);
	oldfootx = attachmentX(orig_footpart, 1);
	oldfooty = attachmentY(orig_footpart, 1);

	// recalculate width/height
	height = downfoot_left ? leftfoot : rightfoot;
	width = 50; // TODO: arbitary values bad

	glideEnd();

	// what it carries goes in front of or behind it with the hand (re-sorted
	// for drawing when that changes)
	if (bool front = carriesInFront(); front != carriedFront) {
		carriedFront = front;
		if (carrying)
			carrying->setZOrder(carrying->zorder);
	}

	// TODO: muh, we should cooperate with physics system etc
	/*if (carriedby || invehicle)
		downfootroom.reset();
	else
		snapDownFoot();*/
}

// A creature lost outside the rooms (C2). Physics leaves one whose foot is
// in no room where it is, after a warning, and one outside the map
// altogether too: it hung in the air for good. Plague Bunni, 2026-12-17:
// two norns stuck in the sky above the water; the old test world's 2SNV
// was at x 78 million, y 36,839, far past the map. After a second out of
// every room (not carried, not riding), it is put back: where its foot last
// stood, if that is still in a room, or else on the floor of the room
// nearest to where it is (its x wrapped into the world, its y kept within
// it), dry land before water.
bool SkeletalCreature::rescueLost(int footpart) {
	if (engine.version != 2 || carriedby || invehicle || !world.map)
		return false;
	if (++lostTicks < 10)
		return false;
	lostTicks = 0;
	MetaRoom* fm = world.map->getFallbackMetaroom();
	if (!fm)
		return false;
	const float fx = x + attachmentX(footpart, 1), fy = y + attachmentY(footpart, 1);
	// (where it last stood, unless never set; on that room's floor)
	float tx = (float)lastgoodfootx, ty = (float)lastgoodfooty;
	std::shared_ptr<Room> to;
	if (lastgoodfootx != 0 || lastgoodfooty != 0)
		to = world.map->roomAt(tx, ty);
	if (to) {
		tx = std::clamp(tx, (float)to->x_left + 2.0f, (float)to->x_right - 2.0f);
		ty = to->floorYatX(tx);
	} else {
		float wx = fx, wy = fy;
		const float left = (float)fm->x(), w = (float)fm->width();
		if (fm->wraparound() && w > 0) {
			wx = std::fmod(wx - left, w);
			if (wx < 0)
				wx += w;
			wx += left;
		}
		wx = std::clamp(wx, left, left + w - 1);
		wy = std::clamp(wy, (float)fm->y(), (float)(fm->y() + fm->height() - 1));
		float best = std::numeric_limits<float>::max();
		for (auto& r : world.map->getRooms()) {
			if (!r)
				continue;
			const float cx = std::clamp(wx, (float)r->x_left + 2.0f, (float)r->x_right - 2.0f);
			const float floorY = r->floorYatX(cx);
			float d = std::hypot(cx - wx, floorY - wy) + (r->type == 2 ? 1e6f : 0.0f);
			if (d < best)
				best = d, to = r, tx = cx, ty = floorY;
		}
	}
	if (!to)
		return false;
	const float fromx = fx, fromy = fy;
	moveTo(tx - attachmentX(footpart, 1), ty - attachmentY(footpart, 1));
	velx = 0;
	vely = 0;
	lastgoodfootx = (int)tx;
	lastgoodfooty = (int)ty;
	downfootroom = to;
	fmt::print(stderr, "* {} was lost outside the rooms at {:.0f},{:.0f}; put back on the floor of room {} at {:.0f},{:.0f}\n",
		world.history ? world.history->findMoniker(creature->getGenome()) : std::string("?"), fromx, fromy, to->id, tx, ty);
	return true;
}

void SkeletalCreature::snapDownFoot() {
	// TODO: this isn't very well thought-out.

	int orig_footpart = (downfoot_left ? 11 : 12);
	float footx = x + attachmentX(orig_footpart, 1);
	float footy = y + attachmentY(orig_footpart, 1);

	MetaRoom* m = world.map->metaRoomAt(x, y);
	if (!m) {
		// past the edge of a wrapping world, which has no metaroom of its own
		// out there: find the wrapping metaroom it belongs to
		m = world.map->wrappingMetaRoomNear(footx, y);
	}
	if (!m) {
		rescueLost(orig_footpart);
		return;
	}

	// In a wrapping world (C2's Albia joins its east and west edges) openc2e
	// wraps an agent by its top-left corner, so a creature near the east edge
	// can have its foot (about 50 px right of that corner) past the map. Judge
	// rooms and floors with the foot's x wrapped into the map. Without this,
	// room lookups (which wrap on their own) gave such a creature the rooms at
	// the west end while its floors were measured at the out-of-range x, and
	// one fell through a solid floor and out of the room system.
	float wrapshift = 0;
	auto wrapFoot = [&](float fx) {
		if (m->wraparound()) {
			if (fx >= (int)m->x() + (int)m->width())
				return -(float)m->width();
			if (fx < (int)m->x())
				return (float)m->width();
		}
		return 0.0f;
	};
	wrapshift = wrapFoot(footx);
	footx += wrapshift;

	std::shared_ptr<Room> newroom;

	// C2: whether the floor from where the foot last stood to where it is now
	// is one slope, however steep, rather than a step: the two rooms' floor
	// lines, sampled every 4 px, never change by more than 7 (about 60
	// degrees). A long stride on a steep slope rises over 40 px, which was
	// taken for a wall, or goes down over 20, which was taken for a fall: at
	// the hidden tunnel west of the incubator's pond (47 degrees) 9 of 27
	// creatures walking west and 9 of 26 walking east were stuck on it (a
	// player, 2026-11-22).
	auto oneSlope = [&](const std::shared_ptr<Room>& from, const std::shared_ptr<Room>& to) {
		static const bool off = devenv("OPENC2E_NO_SLOPES") != nullptr; // (to compare)
		if (engine.version != 2 || off || !from || !to || carriedby || invehicle)
			return false;
		const float x0 = (float)lastgoodfootx + wrapshift, x1 = footx;
		if (std::fabs(x1 - x0) < 1.0f || std::fabs(x1 - x0) > 80.0f)
			return false;
		auto floorAt = [&](float fx, float& fy) {
			Room* r = fx >= from->x_left && fx <= from->x_right ? from.get() : fx >= to->x_left && fx <= to->x_right ? to.get() : nullptr;
			if (r)
				fy = r->floorYatX(fx);
			return r != nullptr;
		};
		const int n = std::max(1, (int)std::ceil(std::fabs(x1 - x0) / 4.0f));
		float last = 0, fy = 0;
		for (int k = 0; k <= n; k++) {
			if (!floorAt(x0 + (x1 - x0) * k / n, fy))
				return false;
			if (k > 0 && std::fabs(fy - last) > 7.0f)
				return false;
			last = fy;
		}
		return true;
	};

	if (downfootroom) {
		if (downfootroom->containsPoint(footx, footy)) {
			newroom = downfootroom;
		} else {
			if (downfootroom->x_left <= footx && downfootroom->x_right >= footx) {
				newroom = downfootroom; // TODO, we're just forcing for now
			} else {
				float ydiff = 10000.0f; // TODO: big number
				const float unwrappedfootx = footx;
				for (auto& d : downfootroom->getDoors()) {
					std::shared_ptr<Room> thisroom = d.first;
					// A wrapping world (C2's Albia joins its east and west edges
					// through doors) has rooms just past the seam at the other end:
					// judge them with the foot's x wrapped to that end, or a creature
					// walking off the edge finds no room and is pushed back.
					footx = unwrappedfootx;
					if (m->wraparound()) {
						if (footx >= m->x() + (int)m->width() && thisroom->x_left < m->x() + (int)m->width() / 2)
							footx -= m->width();
						else if (footx < m->x() && thisroom->x_right > m->x() + (int)m->width() / 2)
							footx += m->width();
					}
					if (engine.version == 2 && size > d.second.perm)
						continue;
					// From dry ground a water room is a wall: creatures fall or are
					// dropped into water but never walk in (they walk out of it, up
					// the pond's ramp). Which way a walk action goes depends on the
					// creature's poses, so the mind's own check missed some: a norn
					// walked off the incubator bank into the pond and was trapped at
					// its far end (regression batch reg5).
					if (engine.version == 2 && thisroom->deepWater() && downfootroom->type != 2)
						continue;
					// A neighbouring floor far above the foot is a wall, not a step. Without
					// this, a creature at an edge whose level exit is closed to it (e.g. the
					// garden's left edge, where the door down to the watermill ramp is too
					// small for creatures) was moved into the open-air room above and left
					// to fall, dropping it into the pit below.
					// A room whose floor line can be walked beneath (floor value above
					// 0: a lift shaft whose bottom is the lift's lower stop) is judged
					// by its bottom edge, as walking in it is (below): its line at the
					// top of the shaft made the shaft's doorway a wall, so creatures
					// stepped in place at the desert lift's foot (owner, 2026-11-09).
					float thisfloor = thisroom->floorYatX(footx);
					if (engine.version == 2 && thisroom->floorvalue > 0 && thisfloor < footy - 40)
						thisfloor = thisroom->bottom.pointAtX(footx).y;
					if (engine.version == 2 && thisfloor < footy - 40 && !oneSlope(downfootroom, thisroom))
						continue;
					if (thisroom->x_left <= footx && thisroom->x_right >= footx) {
						float thisydiff = fabs(footy - thisfloor);
						if (thisydiff < ydiff) {
							newroom = thisroom;
							ydiff = thisydiff;
						}
					}
				}
				footx = unwrappedfootx;
				// (crossing the seam needs no move here: the foot is judged
				// wrapped above, and moveTo wraps the creature itself)
			}
		}
	} else {
		newroom = bestRoomAt(footx, footy, 3, m, std::shared_ptr<Room>());
		// C2: a foot placed afresh (after a load, a lift's let-out or a
		// script's move) beyond a wall from the creature's middle stays on
		// the middle's side. Facing west, a creature's foot is near its box's
		// left, so one let out of the tree-trunk lift at its shaft's west
		// wall (rooms 79/80, from x 1546) had its foot placed in the sealed
		// rock beyond (rooms 102/103) and was moved out again and again
		// (2026-11-15). It is moved over so the foot is inside the middle's
		// room.
		// (only from a sealed room, one no doorway into is ever open, to one
		// that is not: the other way round, a foot in the shaft with the
		// middle over the rock, it stays where it is)
		auto sealedRoom = [](const std::shared_ptr<Room>& r) {
			for (auto& d : r->getDoors())
				if (d.second.perm > 0 || d.second.everOpen)
					return false;
			return true;
		};
		static const bool noFootMiddle = devenv("OPENC2E_NO_FOOT_MIDDLE") != nullptr; // (to compare)
		if (engine.version == 2 && !noFootMiddle && newroom && sealedRoom(newroom)) {
			float midx = x + getWidth() / 2.0f;
			std::shared_ptr<Room> mid = bestRoomAt(midx, footy, 3, m, std::shared_ptr<Room>());
			// (a middle on the wall line itself belongs to the side away from
			// the foot: a norn facing the library's east wall, its middle at
			// x 1473 where the library (114) meets the sealed shaft (102), had
			// that line judged part of the shaft, so its foot stayed in the
			// shaft and it was "rescued" from it; 2026-11-18)
			if (mid == newroom) {
				std::shared_ptr<Room> side = bestRoomAt(midx + (footx > midx ? -3.0f : 3.0f), footy, 3, m, std::shared_ptr<Room>());
				if (side)
					mid = side;
			}
			if (mid && mid != newroom && !sealedRoom(mid) && (!world.map->hasDoor(mid, newroom) || world.map->getDoorPerm(mid, newroom) < size)) {
				float dx = 0;
				if (footx < (float)mid->x_left + 2)
					dx = (float)mid->x_left + 2 - footx;
				else if (footx > (float)mid->x_right - 2)
					dx = (float)mid->x_right - 2 - footx;
				if (dx != 0 && std::fabs(dx) <= getWidth()) {
					x += dx;
					footx += dx;
					newroom = mid;
					if (devenv("OPENC2E_WATCH_ROOMS"))
						fmt::print("* WATCH ROOM t{} unid {} foot kept with its middle in room {} (moved {:.0f})\n", world.tickcount, unid, mid->id, dx);
				}
			}
		}
		// a foot placed a few pixels under a floor (a world's restore can put
		// it 1-2 px low) stands on that floor, not on the floor of the room
		// below: a grendel saved on room 34's floor (y 1858) was set on room
		// 50's, 366 px down (2026-11-12, "creatures fall through floors")
		if (engine.version == 2) {
			std::shared_ptr<Room> above = bestRoomAt(footx, footy - 8, 3, m, std::shared_ptr<Room>());
			if (above && above != newroom && above->type != 2) {
				float fl = above->floorYatX(footx);
				if (fl >= footy - 8 && fl <= footy + 1)
					newroom = above;
			}
		}

		// insane emergency handling
		float newfooty = footy;
		while (!newroom && newfooty > (footy - 500.0f)) {
			newroom = m->roomAt(footx, newfooty);
			newfooty--;
		}

		// TODO: give up here

		footy = newfooty;
	}

	bool newroomchosen = (newroom != downfootroom) && downfootroom; // (set again after a push back)
	bool hadroom = downfootroom != nullptr;
	// developer aid: OPENC2E_WATCH_ROOMS prints each change of a creature's
	// foot room and which way it was found
	static const bool watchrooms = devenv("OPENC2E_WATCH_ROOMS") != nullptr;
	auto watchRoom = [&](const char* how, std::shared_ptr<Room> from, std::shared_ptr<Room> to) {
		if (watchrooms && from != to)
			fmt::print("* WATCH ROOM t{} unid {} {} foot ({:.0f}, {:.0f}) x {:.0f} room {} -> {}{}\n", world.tickcount, unid, how,
				footx, footy, x, from ? (int)from->id : -1, to ? (int)to->id : -1,
				from && to && world.map->hasDoor(from, to) ? fmt::format(" (door perm {})", world.map->getDoorPerm(from, to)) : std::string());
	};
	watchRoom(hadroom ? "walk" : "place", downfootroom, newroom);
	std::shared_ptr<Room> prevroom = downfootroom;
	downfootroom = newroom;

	if (!downfootroom /*|| !falling */) {
		// TODO: hackery to cope with scripts moving us, this needs handling correctly somewhere
		// how far the foot is from where it last stood (across the seam of a
		// wrapping world, the short way round)
		float movedx = lastgoodfootx - attachmentX(orig_footpart, 1) - x;
		if (m->wraparound())
			movedx -= std::round(movedx / (float)m->width()) * (float)m->width();
		float movedy = lastgoodfooty - attachmentY(orig_footpart, 1) - y;
		// A short jump of the foot into a room that the room it stood in has
		// no doorway to (open at the creature's size) is a wall, not a script
		// moving it: at the world's seam a grendel turning at the library's
		// west wall had its foot shift ~58 px west across the seam, and was
		// taken into the sealed pocket beyond (room 213), where it fell to the
		// map's bottom and was trapped (owner, 2026-11-10).
		// A free creature (not carried, riding or just moved by a script)
		// meets a shut door between two rooms as a wall however far its
		// foot went: a shove (the hand's push, another creature's hit)
		// threw a norn more than 50 px against the airlock's shut land door,
		// which the retry below took for a script's move, accepting the
		// chamber beyond it (owner, 2026-11-08: "walked through the
		// airlock's closed land door").
		bool walled = false;
		if (engine.version == 2 && prevroom) {
			bool near = fabs(movedx) <= 150.0f && fabs(movedy) <= 150.0f;
			bool freebody = !carriedby && !invehicle && world.tickcount > lastHeldTick + 5 && world.tickcount > lastScriptMoveTick + 5;
			std::shared_ptr<Room> here = (near || freebody) ? bestRoomAt(footx, footy, 3, m, std::shared_ptr<Room>()) : std::shared_ptr<Room>();
			if (here && here != prevroom) {
				bool door = world.map->hasDoor(prevroom, here);
				bool shut = !door || world.map->getDoorPerm(prevroom, here) < size;
				if (shut && (near || (door && freebody && !devenv("OPENC2E_NO_SHUT_DOOR_WALL")))) {
					walled = true;
					watchRoom(near ? "walled" : "walled (shut door)", here, prevroom);
				}
			}
		}
		if (walled) {
			walledCount++;
			walledDir = movedx < 0 ? 11 : 10; // (the foot went east of where it last stood: east)
		} // pushed back below
		else if (fabs(movedx) > 50.0f || fabs(movedy) > 50.0f) {
			// Retry once from the room the foot is in now. Only once: if the
			// retry also finds no room it may enter (e.g. every way on is a
			// wall), retrying again recursed until the stack overflowed and the
			// game vanished without a trace. After one retry, accept the room
			// the foot is in (a script moved us; pushing back would undo it).
			static bool retrying = false;
			std::shared_ptr<Room> here = bestRoomAt(footx, footy, 3, m, std::shared_ptr<Room>());
			if (here && !retrying) {
				watchRoom("retry", downfootroom, here);
				downfootroom = here;
				retrying = true;
				snapDownFoot();
				retrying = false;
				return;
			} else if (!here) {
				// (at most a few times: a stuck creature would say it every tick)
				static int said = 0;
				if (said < 20 && ++said)
					fmt::print(stderr, "Creature out of room system at ({}, {})!{}\n", footx, footy, said == 20 ? " (no more of these this run)" : "");
				rescueLost(orig_footpart);
				return;
			}
			watchRoom("accept", downfootroom, here);
			downfootroom = here;
		}
	}

	if (!downfootroom) {
		// We fell out of the room system! How did that happen? Push ourselves back in, run collision script.
		// fmt::print("Creature out of room system at ({}, {}), pushing it back in.\n", footx, footy);

		// TODO: sucky code
		x = lastgoodfootx - attachmentX(orig_footpart, 1);
		// (across the world's seam, as moveTo does: a foot a few px from
		// the west edge put the body at x -35, outside the map, where
		// physics found no metaroom and left the creature stuck "out of
		// room system"; seen 2026-11-26)
		if (engine.version < 3 && world.map)
			if (MetaRoom* fm = world.map->getFallbackMetaroom(); fm && fm->wraparound()) {
				if (x < fm->x())
					x += fm->width();
				else if (x >= fm->x() + fm->width())
					x -= fm->width();
			}
		wrapshift = wrapFoot(lastgoodfootx);
		footx = lastgoodfootx + wrapshift;
		footy = lastgoodfooty;
		// C2: back on the floor it stood on. A walking foot's point lies a
		// few pixels under the floor line, so looking the room up there found
		// the room below whenever that room's top is the floor: walking into
		// the wall at the east end of the floor under the lab dome (rooms
		// 210/211, the room below 38) dropped norns 300 px onto the hut
		// platform (owner, 2026-11-13; four of six norns in a test).
		if (engine.version == 2 && prevroom && prevroom->x_left <= footx && prevroom->x_right >= footx)
			downfootroom = prevroom;
		else
			downfootroom = m->roomAt(footx, footy);
		newroomchosen = downfootroom != prevroom && prevroom;
		queueScript(6);

		if (!downfootroom) {
			static int said = 0;
			if (said < 20 && ++said)
				fmt::print(stderr, "no down foot room! ({}, {}){}\n", footx, footy, said == 20 ? " (no more of these this run)" : "");
			rescueLost(orig_footpart);
			return;
		}
	}

	bool belowfloor = false;
	float newy = downfootroom->floorYatX(footx);
	// (also for a foot placed afresh: a norn let out or moved by a script
	// into the desert lift's shaft, room 12, below its floor line, was set
	// up on that line, 243-301 px above; 2026-11-18, found from BIG MOVE)
	if (engine.version == 2 && y > newy && downfootroom->floorvalue > 0) {
		// TODO: hilar hack: cope with walking below floors.
		// C2 rooms with floor points have a ground line inside the room. Where that
		// ground is passable (a floor value above 0, e.g. a lift shaft whose bottom
		// is the stop below the ground), creatures may walk along the room's real
		// bottom beneath it. Where the floor value is 0 the ground is solid, nothing
		// is meant to be beneath it, and pinning a creature to the bottom buried it
		// in the scenery; there the creature stays on (or returns to) the ground line.
		belowfloor = true;
		if (devenv("OPENC2E_WATCH_CREATURES"))
			fmt::print("* WATCH BELOWFLOOR t{} unid {} foot ({:.0f}, {:.0f}) room {} floor {:.0f} -> room bottom {:.0f}\n",
				world.tickcount, unid, footx, footy, downfootroom->id, newy, downfootroom->bottom.pointAtX(footx).y);
		newy = downfootroom->bottom.pointAtX(footx).y;
	}

	// C2: about to fall (the foot stepped onto a floor far below) with the
	// body's bottom a few px under the floor that its middle stands on and
	// that holds it (solid at its size): the body is first set back on that
	// floor, so the fall starts on it and it holds. A walking foot's point
	// lies a few px under the floor line, and creatures walking east off the
	// cage lift's middle stop (room 21, floor 840, its way down 120 wide)
	// into the tunnel beside (room 20, its floor 25 px lower) began their
	// fall below 840 and dropped 320-345 px down the empty shaft, badly hurt
	// (0-6 a 5-minute copy; 2026-11-19).
	auto onMiddleFloor = [&]() {
		if (engine.version != 2 || carriedby || invehicle || !downfootroom)
			return;
		float midx = x + getWidth() / 2.0f, bottom = y + getHeight();
		std::shared_ptr<Room> mid = m->roomAt(midx, bottom - 10);
		if (!mid || mid == downfootroom || mid->type == 2)
			return;
		float mf = mid->floorYatX(midx);
		if (mf > bottom - 0.5f || mf < bottom - 12.0f)
			return; // (on the floor or above it: the fall starts on it anyway)
		bool solid;
		if (mid->floorpoints.size())
			solid = size > mid->floorvalue;
		else {
			std::shared_ptr<Room> under = m->roomAt(midx, std::max(mid->y_left_floor, mid->y_right_floor) + 1);
			solid = !under || !world.map->hasDoor(mid, under) || world.map->getDoorPerm(mid, under) < size;
		}
		if (!solid)
			return;
		if (devenv("OPENC2E_WATCH_ROOMS"))
			fmt::print("* WATCH ROOM t{} unid {} falling from under room {}'s floor ({:.0f}, bottom {:.0f}): set on it\n", world.tickcount, unid, mid->id, mf, bottom);
		moveTo(x, mf - getHeight() - 1);
	};

	if (engine.version > 1) {
		// TODO: hilar hack: enable gravity if we're snapping by much
		// (down only: a step up into the next room, up to the 40 px the door
		// rule above allows, is taken; as a fall, a creature at the top of the
		// boardwalk pool's bank fell back each time from the 33 px step onto
		// the planks, owner 2026-11-10)
		const bool slope = (newy - (footy - y)) - y > 20 && hadroom && !belowfloor && oneSlope(prevroom, downfootroom);
		if (newroomchosen && (newy - (footy - y)) - y > 20 && !slope) {
			onMiddleFloor();
			falling = true;
			return;
		}
		// a creature just placed (put down by the hand, let out of a vehicle,
		// moved by a script) with its floor far below falls to it, rather
		// than being set on it at once: a grendel let go above the open
		// floor at the far east was moved 313 px down in one step
		// (2026-11-12). Not at a world's start (the save's places stand).
		if (engine.version == 2 && !hadroom && engine.worldready && !carriedby && !invehicle && (newy - (footy - y)) - y > 20) {
			onMiddleFloor();
			falling = true;
			return;
		}
		// and one whose foot room is the same but whose floor there is far
		// below (a tall room kept as the foot's room while the foot is
		// past its edge, the "forcing" above): norns at the east end of the
		// treehouse's upper platform (room 51 ends at x 3917; room 52
		// beside it runs down to the cave floor) were set 470 px down in
		// one step, no fall (2026-11-18, found from BIG MOVE)
		if (engine.version == 2 && hadroom && engine.worldready && !carriedby && !invehicle && (newy - (footy - y)) - y > 20 && !slope) {
			onMiddleFloor();
			falling = true;
			return;
		}
	}

	moveTo(x, newy - (footy - y));

	lastgoodfootx = footx - wrapshift; // kept in the creature's own (unwrapped) terms
	lastgoodfooty = footy;
	lostTicks = 0;

	// Falling through a floor a creature is light enough to pass (C2: its size
	// against the floor value or the permeability of the door below). A 2008
	// change meant to extend this to C3 wrote "> 2" instead of ">= 2", so C2
	// creatures never fell through any floor: they stood on sea surfaces.
	if (engine.version >= 2) {
		if (engine.version == 2 && !belowfloor && downfootroom->floorpoints.size()) {
			// TODO: hilar hack: same as above for floorvalue
			if (size <= downfootroom->floorvalue) {
				falling = true;
				return;
			}
		} else {
			// TODO: hilar hack: same as above for perm
			std::shared_ptr<Room> downroom = world.map->roomAt(footx, downfootroom->y_left_floor + 1);
			if (world.map->hasDoor(downfootroom, downroom)) {
				int permsize = (engine.version == 2 ? size : perm);
				if (permsize <= world.map->getDoorPerm(downfootroom, downroom)) {
					falling = true;
					return;
				}
			}
		}
	}
}

SkeletalCreature::PoseMemo SkeletalCreature::memoPose() const {
	PoseMemo m;
	std::copy(pose, pose + 17, m.pose);
	std::copy(sideAngle, sideAngle + 17, m.sideAngle);
	m.posedirection = posedirection;
	m.facialexpression = facialexpression;
	m.eyesclosed = eyesclosed;
	m.calculated = calculated;
	m.downfoot_left = downfoot_left;
	m.blinkticks = blinkticks;
	m.oldfootx = oldfootx;
	m.oldfooty = oldfooty;
	m.lastgoodfootx = lastgoodfootx;
	m.lastgoodfooty = lastgoodfooty;
	m.width = width;
	m.height = height;
	m.adjustx = adjustx;
	m.adjusty = adjusty;
	std::copy(partx, partx + 17, m.partx);
	std::copy(party, party + 17, m.party);
	m.x = x;
	m.y = y;
	m.glide = glide;
	return m;
}

void SkeletalCreature::restorePose(const PoseMemo& m) {
	std::copy(m.pose, m.pose + 17, pose);
	std::copy(m.sideAngle, m.sideAngle + 17, sideAngle);
	posedirection = m.posedirection;
	facialexpression = m.facialexpression;
	eyesclosed = m.eyesclosed;
	calculated = m.calculated;
	downfoot_left = m.downfoot_left;
	blinkticks = m.blinkticks;
	oldfootx = m.oldfootx;
	oldfooty = m.oldfooty;
	lastgoodfootx = m.lastgoodfootx;
	lastgoodfooty = m.lastgoodfooty;
	width = m.width;
	height = m.height;
	adjustx = m.adjustx;
	adjusty = m.adjusty;
	std::copy(m.partx, m.partx + 17, partx);
	std::copy(m.party, m.party + 17, party);
	x = m.x;
	y = m.y;
	glide = m.glide;
}

void SkeletalCreature::setPose(unsigned int p) {
	posedirection = 0;
	for (int i = 0; i < SkeletalPartCount(); i++)
		pose[i] = p;
	recalculateSkeleton();
}

void SkeletalCreature::setPose(std::string s) {
	reachRestore(); // (a part the pose leaves as it is: its own, not held out)
	// C2: each character as the game reads it: one within 32-90 as it is,
	// one outside as (value mod 59) + 32; then any but ? ! X and the digits
	// taken as X
	if (engine.version == 2)
		for (auto& c : s) {
			int v = (unsigned char)c;
			if (v < 32 || v > 90)
				v = v % 59 + 32;
			c = strchr("?!X0123456789", v) ? (char)v : 'X';
		}
	const unsigned int faced = posedirection;
	switch (s[0]) {
		case '?': // towards object of attention
			switch (direction) {
				case 0: posedirection = 3; break; // north, TODO
				case 1: posedirection = 2; break; // south, TODO
				case 2: posedirection = 0; break; // right
				case 3: posedirection = 1; break; // left
				default: assert(false);
			}
			break;
		case '!': // away from object of attention
			switch (direction) {
				case 0: posedirection = 2; break; // north, TODO
				case 1: posedirection = 3; break; // south, TODO
				case 2: posedirection = 1; break; // right
				case 3: posedirection = 0; break; // left
				default: assert(false);
			}
			break;
		case '0': posedirection = 3; break;
		case '1': posedirection = 2; break;
		case '2': posedirection = 0; break;
		case '3': posedirection = 1; break;
		case 'X': break; // do nothing
		default:
			fmt::print("internal warning: SkeletalCreature::setPose didn't understand direction {} in pose '{}'.\n", s[0], s);
			break;
	}

	// parts the pose leaves as they are turn round with the creature, their
	// angle kept (PoseTurn.h)
	auto leave = [&](int part) {
		if (const unsigned int p = PoseTurn::upright(pose[part]); p < 8)
			sideAngle[part] = p % 4;
		pose[part] = PoseTurn::left(pose[part], faced, posedirection, engine.version < 3, sideAngle[part]);
	};
	for (int i = 0; i < 14; i++)
		if (s[i + 1] == 'X') {
			leave(cee_lookup[i]);
			if (i == 0 && engine.gametype == "cv") // (its ears and hair go with the head)
				for (int part : {14, 15, 16})
					leave(part);
		}

	for (int i = 0; i < 14; i++) {
		int newpose = -1;

		switch (s[i + 1]) {
			case '0': newpose = 0; break;
			case '1': newpose = 1; break;
			case '2': newpose = 2; break;
			case '3': newpose = 3; break;
			case '4': newpose = (engine.version < 3) ? 8 : 10; break; // 'to camera'
			// toward (or away from: the same angle) the object of attention:
			// legal for any part (C2's own poses have it); each part angles
			// as the head does (our own choice)
			case '?':
			case '!':
				{ // TODO
					// make the head look in the posedirection of _IT_
					float attachmenty = attachmentY(1, 0) + y; // head attachment point, which we'll use to 'look' from atm

					// TODO: this is horrible, but i have no idea how the head angle is calculated
					AgentRef attention = creature->getAttentionFocus();
					if (attention && attention->y > (attachmenty + 30))
						newpose = 0;
					else if (attention && attention->y < (attachmenty - 70))
						newpose = 3;
					else if (attention && attention->y < (attachmenty - 30))
						newpose = 2;
					else
						newpose = 1;
				}
				break;
			case 'X': continue; // (left as it is: above)
			default:
				fmt::print("internal warning: SkeletalCreature::setPose didn't understand {} in pose '{}'.\n", s[i + 1], s);
				continue;
		}

		assert(newpose != -1);

		if (newpose < 4) {
			sideAngle[cee_lookup[i]] = newpose;
			// newpose gives the angle, now we need to add the offset for left/right/forward/back.

			if (engine.version < 3 && posedirection > 1)
				newpose = 6 + posedirection; // only one forward/back pose in c1/c2
			else
				newpose += (posedirection * 4);
		}

		pose[cee_lookup[i]] = newpose;

		// TODO: this is some hackery for CV,
		if (engine.gametype != "cv")
			continue;
		if (i == 0) { // head
			pose[14] = newpose;
			pose[15] = newpose; // ears
			pose[16] = newpose; // hair
		} else if (i == 1) {
			pose[6] = newpose; // tail root
			pose[13] = newpose; // tail tip
		}
	}

	poseHead = pose[1];
	headOnHand = false;
	recalculateSkeleton();
	lookAtHand();
	reachNow();
}

void SkeletalCreature::setPoseGene(unsigned int poseno) {
	std::map<unsigned int, creaturePoseGene*>::iterator i = posegenes.find(poseno);
	if (i == posegenes.end())
		return; // TODO: is there a better behaviour here?

	creaturePoseGene* g = i->second;
	assert(g->poseno == poseno);
	gaitgene = 0;
	walking = false; // TODO: doesn't belong here, does it? really the idea of a 'walking' bool is horrid
	// Swimming or flying, its body is posed by its stroke or its flight
	// (Swimming.cpp, Flying.cpp): a script's or an action's pose, all made
	// for standing on a floor, showed for a tick until the next stroke, so a
	// swimmer flashed upright now and then (owner's clip, 2026-12-31).
	if (swim.on) {
		static const bool watch = devenv("OPENC2E_WATCH_SWIM") != nullptr;
		if (watch)
			fmt::print("* WATCH SWIM t{} unid {} keeps its stroke: pose {} not taken\n", world.tickcount, getUNID(), poseno);
		return;
	}
	setPose(g->getPoseString());
}

void SkeletalCreature::setGaitGene(unsigned int gaitdrive) { // TODO: not sure if this is *useful*
	std::map<unsigned int, creatureGaitGene*>::iterator i = gaitgenes.find(gaitdrive);
	if (i == gaitgenes.end())
		return; // TODO: is there a better behaviour here?

	creatureGaitGene* g = i->second;
	assert(g->drive == gaitdrive || (engine.version == 2 && g->drive % 16 == gaitdrive));

	if (g == gaitgene)
		return;

	// reset our gait details to default
	gaitgene = g;
	gaiti = 0;
	skeleton->animation.clear();
	// developer aid (OPENC2E_WATCH_CREATURES): each change of walk cycle,
	// and whether it has any steps (a first pose of 0 means none)
	static const bool watchgait = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	if (watchgait) {
		std::string poses;
		for (int k = 0; k < 8; k++)
			poses += fmt::format(" {}", (int)g->pose[k]);
		fmt::print("* WATCH GAIT t{} unid {} gait {} poses{}{}\n", world.tickcount, unid, gaitdrive, poses, g->pose[0] == 0 ? " (no steps: it can't walk)" : "");
	}
}

void SkeletalCreature::tick() {
	if (swimDemoTick())
		return; // (developer aid: swum on a set route, nothing else)
	{
		PROFILE_SCOPE("creature: agent tick (physics, scripts)");
		Agent::tick();
	}

	landLegsTick();

	if (paused) {
		// (frozen in the cryo cabinet: its slow clock, Experiments.h)
		if (Experiments::frozen(this))
			Experiments::stillTick(this);
		return;
	}

	{
		PROFILE_SCOPE("creature: creature tick (mind, chemistry)");
		CreatureAgent::tick();
	}
	PROFILE_SCOPE("creature: body (blink, walk, pose)");

	// (and out cold, for as long as it is: owner, 2026-11-22)
	auto* oc = dynamic_cast<oldCreature*>(creature);
	// starfreckle's surge (Starfreckle.h): up with strong feeling, fading
	// back over a few seconds (a C2 tick is a tenth of a second)
	if (freckleK > 0) {
		const bool alive = creature->isAlive();
		freckleSurge = alive && oc ? Starfreckle::surgeStep(freckleSurge, Starfreckle::arousal(oc->getChemical(172), oc->getChemical(10)), 0.1f) : 0.0f;
		if (freckleHold >= 0)
			freckleSurge = freckleHold;
		if (freckleSurge >= 0.99f && !freckleSurgeNoted) {
			const auto c = SkyTint::currentLight();
			if ((3.0f - c[0] - c[1] - c[2]) / 3.0f / 0.55f > 0.5f) { // (after dark)
				freckleSurgeNoted = true;
				if (world.history)
					Achievements::note("starfreckle_surge", world.history->findMoniker(creature->getGenome()));
			}
		}
	}
	eyesclosed = creature->isAsleep() || !creature->isAlive() || (oc && oc->isUnconscious());

	// blink every 3-8 seconds (C2 ticks 10 times a second), eyes shut for
	// about a fifth of a second (the head picture is chosen when drawing)
	if (!eyesclosed) {
		if (blinkticks > 0)
			blinkticks--;
		else if (--blinkwait <= 0) {
			blinkticks = 2;
			blinkwait = rand_int32(30, 80);
		}
	}

	// C2: a creature walking (WALK) goes the way it faces. The world's
	// walk scripts face it first (POSE 59 east, 60 west), and the walk's
	// poses face "towards IT", which reads its direction; that was set
	// only by approaching something (or DIRN) and not saved, so after a
	// load it was north, every walk pose became the facing-out pose and
	// the creature walked in place (6KBY, starving and drowning in the
	// west sea airlock's pool, 2026-11-17), and later each walk went the
	// way of whatever it had last approached, not the way chosen. 153 of
	// Home's 155 creatures walk by gait (HomeostatMind's gaitWalk).
	ledTick(); // (its hand held: HandHolding.h)
	if (engine.version == 2 && walking && !approaching && !eyesclosed && !creature->isZombie()) {
		if (posedirection == 0)
			direction = 2; // east
		else if (posedirection == 1)
			direction = 3; // west
	}

	if (!water.on && !air.on && !dance.on)
		lookAtHand();
	if (suckling && !water.on && !air.on)
		suckleTick();
	reachNow();
	if ((!led.on || led.directed) && (walking || approaching)) {
		goingTick = (int)world.tickcount;
		goingAfter = approaching ? approachtarget : AgentRef();
	}
	const bool hopped = engine.version == 2 && hopTick(); // (the hop it is making instead of walking: Hops.cpp)

	// TODO: every 2 ticks = correct? what about the engine var?
	ticks++;
	if (ticks % 2 == 0) {
		// C2: a walk's steps may come on these ticks too, so that at a pace
		// other than a step every two ticks they come as evenly as ticks
		// allow (at 0.8 of it every 2 or 3, not 2, 2, 2 and then 4: drawn
		// moving smoothly, a walk paused at each long one; a player,
		// 2026-11-22). Same pace on average.
		// (a hopper's next hop may begin on these ticks too)
		if (hopped || (hop.go && (walking || approaching) && !eyesclosed && !dropEdgeStop() && hopStart())) {
			// (its hop has moved it)
		} else if (engine.version == 2 && walking && !approaching && !eyesclosed && !creature->isZombie() && !heldByScript() && !water.on && !air.on && !dropEdgeStop() && walkSteps(0.5f)) {
			if (!falling && !carriedby && !invehicle)
				snapDownFoot();
			else
				downfootroom.reset();
			watchWalk("snap");
		}
		glideSettle();
		return;
	}

	//if (eyesclosed) return; // TODO: hack, this is wrong :)

	// TODO: hack!
	if (!eyesclosed && !creature->isZombie()) {
		bool edgeStop = false;
		if (approaching && approachtarget) {
			// TODO: more sane approaching skillz
			// C2: by their middles. A creature reaching for something over its
			// head or under its feet turned to and fro past it at every step
			// (2026-11-22): after it has turned back twice it stands there
			// (for what moves it may have to turn, so a while later again).
			const float past = approachtarget->x + approachtarget->getWidth() / 2.0f - (x + getWidth() / 2.0f);
			const unsigned int way = (engine.version == 2 ? past < 0 : approachtarget->x < x) ? 3 : 2;
			if (engine.version == 2) {
				if (approachtarget->getUNID() != approachUnid || world.tickcount - approachTurnedAt > 50)
					approachTurns = 0;
				approachUnid = approachtarget->getUNID();
				if (approachTurns >= 2 && std::fabs(past) <= 30.0f)
					edgeStop = true;
				else if (way != direction) {
					approachTurns++;
					approachTurnedAt = world.tickcount;
				}
			}
			if (!edgeStop)
				direction = way;
			// C2: walking up to an object, a creature at its floor's edge
			// stops there when the next step would end in water it can't
			// breathe in (it walked off the east dock's end reaching for an
			// object there, and sank; 2026-11-12). It touches what it can
			// from the edge.
			// (unless its mind means to swim: swimming, phase 4)
			auto* swimmer = dynamic_cast<oldCreature*>(creature);
			if (engine.version == 2 && downfootroom && downfootroom->type != 2 && !(swimmer && (swimmer->breathesWater() || swimmer->mindIntoWater))) {
				bool east = direction == 2;
				float fx = footX();
				float edge = east ? (float)downfootroom->x_right : (float)downfootroom->x_left;
				// within a stride of the edge (the feet take turns, and the
				// front one lands a stride on: measured from the foot on the
				// floor, 14 px let it step straight past the edge)
				float toEdge = east ? edge - fx : fx - edge;
				if (toEdge < 40.0f && toEdge > -20.0f && walkOffEndsInWater(*downfootroom, east, std::max(1, size)))
					edgeStop = true;
			}
		}
		// C2: one that breathes only water (an adult MerNorn) walking the bed
		// stops where its next step would take it out of the water, or into
		// water too shallow to be in: where the bed rises onto a beach, or
		// into a dry room beside the water (owner, 2026-12-16: MerNorns
		// walked out of the sea, and up the incubator pool's east ramp, and
		// suffocated). The water ahead must stand 20 px over the bed.
		if ((walking || approaching) && !edgeStop && engine.version == 2 && !falling)
			if (auto* oc = dynamic_cast<oldCreature*>(creature); oc && oc->breathesOnlyWater() && Drying::inWater(this)) {
				const float ahead = x + getWidth() / 2.0f + (direction == 2 ? 30.0f : -30.0f);
				const float feet = y + getHeight();
				// from below the feet up: the first water there, and how deep
				int depth = 0;
				bool found = false;
				for (float yy = feet + 30.0f; yy >= feet - 60.0f && depth < 20; yy -= 2.0f) {
					auto r = world.map->roomAt(ahead, yy);
					if (r && r->type == 2)
						found = true, depth += 2;
					else if (found)
						break;
				}
				if (depth < 20)
					edgeStop = true;
			}
		// C2: nor does a walk step out over the end of a floor that is walled
		// over a drop (dropEdgeStop)
		if ((walking || approaching) && !edgeStop && engine.version == 2 && dropEdgeStop())
			edgeStop = true;
		// C2: a creature a script holds (FRZN, MOVS 4) takes no steps. The
		// Flying Saucer freezes the norn it has come for as it gets near;
		// the norn walked on, and the saucer chased it about (Caitlin,
		// playtesting, 2026-12-11: "whoa, where are you going, buddy?").
		if (heldByScript())
			edgeStop = true;

		// developer aid (OPENC2E_WATCH_CREATURES): what a walk ran into,
		// every 20 ticks while it is asked to walk
		static const bool watchwalk = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
		if (watchwalk && (walking || approaching) && world.tickcount % 20 == 0)
			fmt::print("* WATCH WALK t{} unid {} walking {} approaching {} edgeStop {} falling {} at {:.0f},{:.0f}\n", world.tickcount, unid,
				walking, approaching, edgeStop, (bool)falling, x, y);
		hop.go = (walking || approaching) && !edgeStop && !air.on && !water.on;
		// swimming: the way it would walk is the way it paddles (swimTick)
		if (air.on) {
			// (in the air: it goes where it set off for, flyTick)
		} else if (water.on) {
			water.wish = (walking || approaching) && !edgeStop ? (direction == 2 ? 1 : direction == 3 ? -1 : 0) : 0;
			water.wishApproach = approaching && approachtarget;
		} else if ((walking || approaching) && !edgeStop) {
			if (engine.version == 2) {
				if (!hopped && !hopStart())
					walkSteps(walking && !approaching ? 0.5f : 1.0f);
			} else {
				// TODO: we shouldn't bother with this unless it changed?
				setGaitGene(creature->getGait());
				gaitTick();
			}
		}

		approaching = false;
	}

	// TODO: this kinda duplicates what physicsTick is doing below
	if (shoveticks > 0) {
		if (!falling && !carriedby && !invehicle && !heldByScript()) {
			float step = 2.0f + shoveticks * 1.2f; // 14 px, easing to 3
			// not through a wall: a shove that would carry the feet into a
			// room it could not walk into ends there (norns pushing a norn
			// beside the wall of a sealed shaft west of the music room, x
			// 1546, shoved it into the shaft; 2026-11-13)
			bool walled = false;
			if (engine.version == 2 && world.map) {
				float cx = x + getWidth() / 2.0f, feet = y + getHeight();
				std::shared_ptr<Room> r = world.map->roomAt(cx, feet - 1);
				std::shared_ptr<Room> to = world.map->roomAt(cx + shovedir * step, feet - 1);
				if (r && to != r && (!to || !world.map->hasDoor(r, to) || world.map->getDoorPerm(r, to) < size))
					walled = true;
			}
			if (walled)
				shoveticks = 1;
			else
				moveTo(x + shovedir * step, y);
		}
		shoveticks--;
	}

	// (one a script holds stays where the script put it, in the air too: a
	// norn the Flying Saucer beams up hangs under it, set higher with MCRT
	// until it touches it, rather than stood back on its floor each time)
	if (!heldByScript() && !water.on && !air.on) {
		if ((engine.version == 1 || !falling) && !carriedby && !invehicle)
			snapDownFoot();
		else
			downfootroom.reset();
	}
	glideSettle();

	watchWalk("snap");
}

bool SkeletalCreature::heldByScript() const {
	return engine.version == 2 && (frozen || movsheld) && !carriedby && !invehicle;
}

// developer aid: OPENC2E_WATCH_WALK prints, while a creature walks, after
// each pose change ("pose") and each tick's foot snapping ("snap"): which
// way it faces, its life stage and sex, its body and leg frames, which
// foot is down, x, both feet's heights, and how many wall bumps it has had
void SkeletalCreature::watchWalk(const char* when) {
	static const bool on = devenv("OPENC2E_WATCH_WALK") != nullptr;
	if (!on || !walking || engine.version != 2)
		return;
	const int fp = downfoot_left ? 11 : 12;
	fmt::print("* WATCH WALK2 t{} unid {} {} dir {} stage {} {} body {} legs {},{},{} {},{},{} x {:.1f} foot {} {:.1f},{:.1f} feet {} {} walled {} bodyx {:.1f}\n", world.tickcount, unid, when,
		posedirection, (int)creature->getStage(), creature->isFemale() ? "f" : "m", pose[0], pose[2], pose[7], pose[11], pose[3], pose[8], pose[12], x,
		downfoot_left ? "L" : "R", x + attachmentX(fp, 1), y + attachmentY(fp, 1), attachmentY(11, 1), attachmentY(12, 1), walledCount, x + partx[0] + adjustx + att[0].attachments[pose[0]][0]);
}

// C2: a creature a script holds (FRZN 1 or MOVS 4: heldByScript) stays
// exactly where the script puts it, so one whose script stopped before it let
// go hung there for good: a norn frozen or held in the sky never came down
// (2026-12-18, a player's picture of a norn at the top of the sky over the
// east sea; a norn set FRZN 1 or MOVS 4 at the top of the world hung there,
// still changing poses, for as long as the test ran). It is let go, and
// falls, when the agent whose script took hold of it is gone (a Puffer Fish
// or a Flying Saucer removed or killed while holding it), or when no script
// has moved it (MVTO, MVBY, MCRT) for 1,500 ticks (about two and a half
// minutes) while there is nothing under it. (Its own poses still shift its
// box a little, so where it is says nothing.) The Flying Saucer and the Puffer Fish move what
// they hold, and let go well within that. OPENC2E_OLD_HELD=1 keeps the old
// way (to compare).
void SkeletalCreature::checkHeld() {
	static const bool old = devenv("OPENC2E_OLD_HELD") != nullptr;
	if (!heldByScript()) {
		heldStillTicks = 0;
		return;
	}
	const char* why = nullptr;
	if (heldByOther && !heldBy)
		why = "the agent holding it is gone";
	else if (lastScriptMoveTick + 1 >= world.tickcount)
		heldStillTicks = 0; // (moved by a script: MVTO, MVBY, MCRT)
	else if (++heldStillTicks >= 1500 && c2FreeBelow(2))
		why = "held in the air, unmoved by any script, for 1,500 ticks";
	if (!why || old)
		return;
	fmt::print("* {} let go at ({:.0f}, {:.0f}): {} (FRZN {}, MOVS {})\n", identify(), x, y, why, frozen ? 1 : 0, movsheld ? 4 : 0);
	frozen = false;
	movsheld = false;
	noteHolder(nullptr, false);
	heldStillTicks = 0;
	velx = 0;
	vely = 0;
	falling = true;
	scriptMoved(); // (its feet find their room afresh)
}

void SkeletalCreature::physicsTick() {
	// TODO: mmh

	if (engine.version == 2)
		checkHeld();
	if (carriedby || invehicle || heldByScript())
		lastHeldTick = world.tickcount;
	{
		const float before = waterLine;
		updateWaterLine(); // (where the surface is: Swimming.cpp)
		watchWaterLine(before);
		// the soaked tint: on from swimming or going under (not riding or
		// carried, as in the submarine), in over 4 ticks; out of the water
		// it follows Weather's wetness (wet for about 30 seconds, then dry
		// about 90 seconds later), carried or riding too
		constexpr float TINT_IN = 0.25f;
		const bool under = engine.version == 2 && !carriedby && !invehicle && waterLine >= 0 && ((swim.on && !air.on) || y >= waterLine);
		if (under)
			soakTint = true;
		if (soakTint) {
			const float w = under ? 1.0f : Weather::wetness(this);
			tintShown = std::min(w, tintShown + TINT_IN);
			if (w <= 0.0f)
				soakTint = false, tintShown = 0;
		} else
			tintShown = 0;
	}
	if (carriedby)
		lastCarriedTick = world.tickcount;
	// C2: in deep water it swims (Swimming.cpp), moved by its body, not its feet
	if (flyTick())
		return; // (or in the air: Flying.cpp)
	if (swimTick())
		return;
	// C2: one a script holds (MOVS 4: carried; FRZN 1: "no longer receives
	// updates", as the C2 CAOS guide has it) is moved by that script alone:
	// it does not fall between the script's moves. The Puffer Fish moves the
	// creature it carries once a timer run, about every fifth tick, and it
	// fell 50-100 px in between (Caitlin, playtesting, 2026-12-11).
	if (heldByScript())
		return;
	if (engine.version == 2 && falling && !fallTracking) {
		fallTracking = true;
		fallTopY = y;
		lastFall.fromX = x + getWidth() / 2.0f;
		lastFall.fromY = y + getHeight();
		fallOwn = engine.worldready && !carriedby && !invehicle && world.tickcount > lastHeldTick + 5 && world.tickcount > lastScriptMoveTick + 5;
	}
	if (engine.version > 1 && falling) {
		float fx0 = x, fy0 = y;
		// (where its foot was before this tick's move: see below)
		float footx0 = 0, footy0 = 0;
		if (engine.version == 2 && world.map) {
			footx0 = footX();
			footy0 = footY();
		}
		if (validInRoomSystem() || engine.version == 2) {
			Agent::physicsTick();
		} else if (!validInRoomSystem()) {
			falling = false;
		}
		// C2: a creature knocked sideways (another creature's hit sends it off
		// at 50 px a tick) keeps out of rooms its feet cannot walk into.
		// Physics checks only the box's corners, and a creature's box hangs
		// past its foot: in the crowd at the foot of the tree-trunk lift's
		// shaft (room 80, x 1546-1670) the boxes reached into the rock beside
		// it (room 103, sealed), so a hit slid creatures into the rock, and
		// the sealed-pocket rescue moved them back, over and over (29 times
		// in 5 minutes of a test run, 2026-11-15). If the foot crossed into a
		// room the one it stood in has no doorway to (open at its size), the
		// sideways part of the move is undone.
		if (engine.version == 2 && world.map && x != fx0 && !carriedby && !invehicle) {
			std::shared_ptr<Room> r0 = world.map->roomAt(footx0, footy0 - 2);
			std::shared_ptr<Room> r1 = world.map->roomAt(footX(), footY() - 2);
			if (r0 && r1 && r0 != r1 && (!world.map->hasDoor(r0, r1) || world.map->getDoorPerm(r0, r1) < size)) {
				// (unless it is falling straight down through an open floor,
				// with the sideways part only a pixel or two)
				std::shared_ptr<Room> below = world.map->roomAt(footx0, footY() - 2);
				if (!(below == r1 && std::fabs(x - fx0) < 3)) {
					moveTo(fx0, y);
					velx = 0;
					if (devenv("OPENC2E_WATCH_CREATURES"))
						fmt::print("* WATCH SHOVE t{} unid {}: kept out of room {} (from room {})\n", world.tickcount, unid, r1->id, r0->id);
				}
			}
		}
		// C2: physics checks an object's four corners against the rooms, so a
		// falling creature with a corner in rock that belongs to no room
		// cannot move at all, and hangs in the air (a frog norn stepped off
		// the upper-east deck's end with its left side over the rock under
		// the deck, x 7670-7745, and hung there; owner, 2026-11-12). After a
		// few ticks without moving, ease it away from the side in rock.
		if (engine.version == 2 && falling && !carriedby && !invehicle && x == fx0 && y == fy0) {
			if (++fallStuck >= 4) {
				auto inRoom = [](float px, float py) { return (bool)world.map->roomAt(px, py); };
				float w = getWidth(), h = getHeight();
				bool leftOut = !inRoom(x + 1, y + 1) || !inRoom(x + 1, y + h - 1);
				bool rightOut = !inRoom(x + w - 1, y + 1) || !inRoom(x + w - 1, y + h - 1);
				if (leftOut != rightOut) {
					moveTo(x + (leftOut ? 3 : -3), y);
					if (devenv("OPENC2E_WATCH_CREATURES"))
						fmt::print("* WATCH UNSTICK t{} unid {} at ({:.0f}, {:.0f}): eased {}\n", world.tickcount, unid, x, y, leftOut ? "right" : "left");
				}
			}
		} else
			fallStuck = 0;
	}
	// developer aid (OPENC2E_WATCH_FALLS): each tick of a creature's fall,
	// with whether it is walking, to see what moves it sideways
	static const bool watchfalls = devenv("OPENC2E_WATCH_FALLS") != nullptr;
	if (watchfalls && falling && fallTracking)
		fmt::print("* FALLTICK t{} unid {} at {:.0f},{:.0f} walking {} approaching {} velx {:.1f}\n", world.tickcount, unid, x + getWidth() / 2.0f, y + getHeight(),
			walking, approaching, velx);
	// C2: a creature sliding along a floor slows quickly. A hit from another
	// creature (the world's creature-on-creature script) knocks it back at
	// 50 px a tick, and with only air friction (a tenth a tick) it slid
	// about 450 px, off ledges: a norn on the volcano's east ledge was hit
	// twice and thrown into the volcano (2026-11-13). With its feet on the
	// floor and not moving up or down, sideways speed now halves each tick.
	if (engine.version == 2 && falling && !carriedby && !invehicle && std::fabs(velx) > 0 && std::fabs(vely) <= 3 && world.map) {
		float cx = x + getWidth() / 2.0f, feet = y + getHeight();
		std::shared_ptr<Room> r = world.map->roomAt(cx, feet - 1);
		if (r && std::fabs(r->floorYatX(cx) - feet) <= 4.0f) {
			velx = std::fabs(velx) < 2.0f ? 0.0f : velx * 0.5f;
		}
	}
	if (fallTracking && !falling) {
		fallTracking = false;
		if (fallOwn && !carriedby && !invehicle)
			landed(y - fallTopY);
	}

	if ((engine.version == 1 || !falling) && !carriedby && !invehicle)
		snapDownFoot();
	else
		downfootroom.reset();

	// developer aid: OPENC2E_WATCH_CREATURES logs any standing creature whose
	// foot is below the floor of its foot room, and its position every 200 ticks
	static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	if (watch && !carriedby && !invehicle) {
		int fp = downfoot_left ? 11 : 12;
		float footx = x + attachmentX(fp, 1), footy = y + attachmentY(fp, 1);
		if (!falling && downfootroom && downfootroom->floorvalue == 0) {
			float floory = downfootroom->floorYatX(footx);
			if (footy > floory + 3)
				fmt::print("* WATCH SINK t{} unid {} genus {} foot ({:.0f}, {:.0f}) room {} floor {:.0f} depth {:.0f}\n",
					world.tickcount, unid, (int)genus, footx, footy, downfootroom->id, floory, footy - floory);
		}
		static std::map<int, int> lastroom;
		int nowroom = downfootroom ? (int)downfootroom->id : -1;
		auto lr = lastroom.find(unid);
		if (lr != lastroom.end() && lr->second != nowroom)
			fmt::print("* WATCH ROOM t{} unid {} {} -> {} foot ({:.0f}, {:.0f}) falling {} floor {:.0f} script {} {}\n", world.tickcount, unid,
				lr->second, nowroom, footx, footy, (bool)falling, downfootroom ? downfootroom->floorYatX(footx) : -1.0f,
				vm && vm->currentscript ? fmt::format("{} {} {} {}", vm->currentscript->fmly, vm->currentscript->gnus, vm->currentscript->spcs, vm->currentscript->scrp) : std::string("none"),
				walking ? "walking" : "");
		lastroom[unid] = nowroom;
		static std::map<int, float> lastfooty;
		auto it = lastfooty.find(unid);
		if (it != lastfooty.end() && !falling && it->second - footy > 20)
			fmt::print("* WATCH JUMPUP t{} unid {} foot ({:.0f}, {:.0f}) up {:.0f} room {}\n", world.tickcount, unid, footx, footy,
				it->second - footy, downfootroom ? (int)downfootroom->id : -1);
		lastfooty[unid] = footy;
		if (world.tickcount % 200 == 0)
			fmt::print("* WATCH POS t{} unid {} genus {} foot ({:.0f}, {:.0f}) room {} falling {}\n",
				world.tickcount, unid, (int)genus, footx, footy, downfootroom ? (int)downfootroom->id : -1, (bool)falling);
	}
}

// A life stage's walking pace, as a share of the usual (0 baby ... 6 senile).
float SkeletalCreature::stagePace(int stage) {
	static const float pace[7] = {0.6f, 0.85f, 1.0f, 1.1f, 1.0f, 0.75f, 0.55f};
	return (stage >= 0 && stage < 7) ? pace[stage] : 1.0f;
}

// Old creatures tire sooner (owner, 2026-11-10: vigor with age): each step
// of a walk adds a little Tiredness (C2 chemical 6, which a creature's genes
// turn into the Tiredness drive and, past 174, the tired walk) with a chance
// that grows with age: none until old, 0.15 when old, 0.35 when senile.
void SkeletalCreature::stepTiredness() {
	static const float chance[7] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.15f, 0.35f};
	int stage = (int)creature->getStage();
	if (stage < 0 || stage > 6)
		return;
	if (auto* oc = dynamic_cast<oldCreature*>(creature))
		if (const float p = chance[stage] + oc->inborn.tiring, r = p > 0 ? rand_float(0, 1) : 1.0f; r < p) {
			oc->addChemical(6, 1);
			if (r >= chance[stage] && world.history) // (only its weakness did it)
				Inbreeding::noteTrouble(world.history->findMoniker(oc->getGenome()), "quicktiring");
		}
}

// C2: a walking pace by life stage (owner, 2026-11-10: vigor with age): the
// walk's steps come at stagePace() of the usual rate (a step every other
// tick), slow in infancy and old age, briskest as a youth, and by
// temperament: energetic creatures walk a little faster. `share` is how much
// of two ticks this call stands for. Says whether it took a step.
float SkeletalCreature::drawnSize() const {
	float size = 0;
	for (int i : {0, 1}) {
		const auto& img = images[i];
		if (!img || !img->numframes())
			continue;
		float sum = 0;
		unsigned int n = 0;
		for (unsigned int f = 0; f < img->numframes(); f++)
			if (!(i == 0 && isFlightFrame(f))) // (not its open wings)
				sum += (img->width(f) + img->height(f)) / 2.0f, n++;
		size += sum / n * partk[i];
	}
	return size;
}

SkeletalCreature::Pace SkeletalCreature::paceNow() {
	Pace p;
	p.age = stagePace((int)creature->getStage());
	p.traits = Lightning::paceFactor(this);
	if (auto* oc = dynamic_cast<oldCreature*>(creature)) {
		p.energy = oc->temperament.factor(ENERGY, 0.12f);
		p.inherited = oc->inborn.pace;
		p.coat = oc->coat.pace;
	}
	p.health = (1.0f - 0.4f * BrainOrgan::daze(creature)) * (1.0f - 0.25f * BrainOrgan::symptoms(creature)); // (dazed, or its brain's age showing: slow)
	p.weather = Weather::paceFactor(this, direction == 2); // (slow in a heatwave, and walking into the wind)
	return p;
}

bool SkeletalCreature::walkSteps(float share) {
	// TODO: we shouldn't bother with this unless it changed?
	setGaitGene(creature->getGait());
	// TODO: we should only do this if we're moving :-P
	const float pace = paceNow().total() * share * (led.on ? led.pace : 1.0f) * (led.leading ? led.held : 1.0f);
	bool stepped = false;
	paceCredit += pace;
	while (paceCredit >= 1.0f) {
		paceCredit -= 1.0f;
		// (how many ticks until the next: it is drawn taking that long)
		nextStepIn = pace > 0.01f ? std::max(1.0f, std::ceil((1.0f - paceCredit) / pace)) * 2.0f * share : 2.0f;
		gaitTick();
		watchWalk("pose");
		stepTiredness();
		BrainOrgan::stepped(creature); // (exercise: BrainOrgan.h)
		stepped = true;
	}
	nextStepIn = 0;
	return stepped;
}

// C2: whether a walk (or an approach) stops here because its next step would
// put the front foot past the end of its floor where that end is a wall over
// a drop (walkOffIsDropWall: the temple's top floor at x 4894, the slab's
// west end over the bank at x 4058). There the front foot landed a stride out
// over the air, the push-back for a wall (snapDownFoot) moved the body back a
// stride, and the creature stepped to and fro at the end, half of it hanging
// over the drop, a foot outside every room (2026-12-08). It stops while the
// foot it stands on is within a stride of the end, so the other lands short
// of it; a bump against the wall for the mind, as the push-back was.
// OPENC2E_NO_DROP_EDGE_STOP to compare.
bool SkeletalCreature::dropEdgeStop() {
	static const bool off = devenv("OPENC2E_NO_DROP_EDGE_STOP") != nullptr;
	if (engine.version != 2 || off || !downfootroom || falling || carriedby || invehicle || downfootroom->type == 2)
		return false;
	if (posedirection > 1)
		return false; // (facing out or in: a walk goes the way it faces)
	const bool east = posedirection == 0;
	const float fx = footX();
	const float edge = east ? (float)downfootroom->x_right : (float)downfootroom->x_left;
	const float toEdge = east ? edge - fx : fx - edge;
	const float stride = walkStride > 0 ? walkStride : 0.6f * getHeight(); // (none seen yet: about an adult's)
	if (toEdge > stride + 2.0f || toEdge < -20.0f)
		return false;
	if (!walkOffIsDropWall(*downfootroom, east, std::max(1, size)))
		return false;
	// (a bump every 4 ticks while it stands there, as the push-back's came:
	// one every tick ended each action toward it after a tick, and the
	// mind chose it again and again)
	if ((int)world.tickcount - dropEdgeBumpTick >= 4 || (int)world.tickcount < dropEdgeBumpTick) {
		walledCount++;
		walledDir = east ? 11 : 10;
		dropEdgeBumpTick = (int)world.tickcount;
	}
	static const bool watchrooms = devenv("OPENC2E_WATCH_ROOMS") != nullptr;
	if (watchrooms && world.tickcount > dropEdgeTick + 2)
		fmt::print("* WATCH ROOM t{} unid {} stops at room {}'s {} end over a drop: foot {:.0f}, {:.0f} px from it (stride {:.0f}) x {:.0f}\n",
			world.tickcount, unid, downfootroom->id, east ? "east" : "west", fx, toEdge, stride, x);
	dropEdgeTick = world.tickcount;
	return true;
}

void SkeletalCreature::gaitTick() {
	if (!gaitgene)
		return;
	uint8_t pose = gaitgene->pose[gaiti];
	if (pose == 0) {
		if (gaiti == 0)
			return; // non-worky gait

		gaiti = 0;
		gaitTick();
		return;
	}

	std::map<unsigned int, creaturePoseGene*>::iterator i = posegenes.find(pose);
	if (i != posegenes.end()) {
		creaturePoseGene* poseg = i->second;
		assert(poseg->poseno == pose);
		std::string p = poseg->getPoseString();
		// C2: a walk goes the way the creature faces. The game's norns have
		// one walk (gait 13) whose four poses are all written to face east:
		// told to walk west, a norn with it faced west for an instant, turned
		// round and walked east (2026-11-22).
		// Nor does an approach keep the way it faced: a walk whose poses
		// keep the facing ('X': poses 61-64, the norns' gait 11) left a
		// creature approaching something behind it walking away from it. An
		// adult norn put on the temple's top floor facing east, going for
		// norns to its west, walked east into the floor's end and stepped
		// at it, its front foot out over the desert, until its approach
		// ended (2026-12-08). Approaching, it faces what it approaches.
		// (OPENC2E_NO_APPROACH_FACING to compare)
		static const bool noApproachFacing = devenv("OPENC2E_NO_APPROACH_FACING") != nullptr;
		if (engine.version == 2 && (p[0] == '2' || p[0] == '3' || (approaching && !noApproachFacing && p[0] == 'X')))
			p[0] = '?';
		gaitStep = poseShown = (int)gaiti;
		stepsTaken++;
		setPose(p);
		gaitStep = -1;
	}

	gaiti++;
	if (gaiti > 7)
		gaiti = 0;
}

CompoundPart* SkeletalCreature::part(unsigned int part_id) {
	// A C1/C2 creature is a single part; scripts that set PART for their own
	// object and then target a creature (C2's boats fling passengers ashore
	// with POSE 128 after PART 3) mean the creature itself. Throwing here
	// stopped the boat's script mid-trip with the boat still moving, so it
	// sailed round the world for ever.
	if (engine.version < 3)
		return skeleton;
	THROW_IFNOT(part_id == 0);
	return skeleton;
}

void SkeletalCreature::setZOrder(unsigned int plane) {
	Agent::setZOrder(plane);
	skeleton->zapZOrder();
	skeleton->addZOrder();
}

SkeletonPart::SkeletonPart(SkeletalCreature* p)
	: AnimatablePart(p, 0, 0, 0, 0) {
}

void SkeletonPart::tick() {
	updateAnimation();
}

void SkeletonPart::setPose(unsigned int p) {
	((SkeletalCreature*)parent)->setPoseGene(p);
}

void SkeletonPart::setFrameNo(unsigned int p) {
	assert(p < animation.size());
	frameno = p;
}

void SkeletonPart::partRender(class RenderTarget* renderer, int xoffset, int yoffset) {
	SkeletalCreature* c = dynamic_cast<SkeletalCreature*>(parent);
	c->render(renderer, xoffset, yoffset);
}

void SkeletalCreature::finishInit() {
	Agent::finishInit();

	processGenes();
	if (bodyWaits)
		return; // (made once, at its own age: bodyNow)
	skeletonInit();
	setPose(0);
}

void SkeletalCreature::bodyNow() {
	if (!bodyWaits)
		return;
	bodyWaits = false;
	skeletonInit();
	setPose(0);
}

void SkeletalCreature::creatureAged() {
	// TODO: adjust position to account for any changes..
	walkStride = 0; // (grown: its stride is measured again)

	processGenes();
	if (bodyWaits)
		return;
	skeletonInit();
	recalculateSkeleton();
}

std::string SkeletalCreature::getFaceSpriteName() {
	// TODO: we should store the face sprite when we first search for sprites (since it
	// has to be the baby sprite), rather than this horrible hackery
	for (auto& gene : creature->getGenome()->genes) {
		//if ((*i)->header.switchontime != creature->getStage()) continue;

		if (creatureAppearanceGene* x = dynamic_cast<creatureAppearanceGene*>(gene.get())) {
			if (x->part == 0) {
				// (a head turned into another breed: Assimilation.h)
				if (engine.version == 2)
					if (Assimilation::Breed turned = Assimilation::looksOf(this); turned.have[0])
						return std::string("a") + dataString(0, creature->isFemale(), geneBreedSpecies(turned.speciesByte[0]), geneBreedSlot(turned.speciesByte[0], turned.slotByte[0]));
				return std::string("a") + dataString(0, creature->isFemale(), engine.version > 1 ? geneBreedSpecies(x->species) : x->species,
											engine.version > 1 ? geneBreedSlot(x->species, x->variant) : x->variant);
			}
		}
	}

	THROW_IFNOT(false); // TODO: mmh
}

unsigned int SkeletalCreature::getFaceSpriteFrame() {
	return 9 + (eyesclosed ? 16 : 0) + (facialexpression * 32);
}

// the body part whose picture is drawn at a world point (the frontmost, as
// drawn), or -1 where the creature is see-through
int SkeletalCreature::partUnder(float wx, float wy) {
	wy += hopLift(); // (as drawn)
	unsigned int orderbuf[17];
	const unsigned int* order = drawOrder(orderbuf);
	for (int j = 16; j >= 0; j--) {
		int i = order[j];
		if (i >= SkeletalPartCount() || !images[i])
			continue;
		if (engine.version == 1 && (i == 6 || i == 13))
			continue;
		unsigned int frame = pictureFrame(i, pose[i]);
		if (frame >= images[i]->numframes())
			continue;
		int px = (int)std::floor(wx - (x + partx[i] + adjustx)), py = (int)std::floor(wy - (y + party[i] + adjusty));
		if (px < 0 || py < 0 || px >= (int)images[i]->width(frame) || py >= (int)images[i]->height(frame))
			continue;
		if (!images[i]->transparentAt(frame, px, py))
			return i;
	}
	return -1;
}

// the body or a leg (thigh, shin, foot): where the hand spanks and pushes
bool SkeletalCreature::bodyOrLeg(int p) {
	return p == 0 || p == 2 || p == 3 || p == 7 || p == 8 || p == 11 || p == 12;
}

// What a click of the hand does, by where it is on the creature (owner,
// 2026-11-15): over the head's picture (and ears and hair) it pets
// (tickle, the angel); on the body or a leg near the hips (the bottom
// half) it spanks (slap, the devil); elsewhere nothing
// (the click still selects the creature). Was: the top half of the
// creature's box tickled and the bottom half slapped. Pick up (right click)
// works anywhere on the creature; the push hand pushes on the body and legs.
int SkeletalCreature::handleClick(float clickx, float clicky) {
	if (engine.version <= 2 && images[0]) {
		int p = partUnder(clickx, clicky);
		clicky += hopLift();
		if (p == 1 || p == 14 || p == 15 || p == 16)
			return 1; // pet
		// spank: on the body or a leg, within a circle round the hips (the
		// middle of the two hip joints) half the body picture's height
		// across, so the bottom half (owner, 2026-11-15: first a few pixels
		// round the hips, then the whole body and legs, then this)
		if (bodyOrLeg(p) && att[0].nolines > pose[0] && att[0].noattachments[pose[0]] >= 6) {
			float hx = x + (attachmentX(0, 1) + attachmentX(0, 2)) / 2.0f, hy = y + (attachmentY(0, 1) + attachmentY(0, 2)) / 2.0f;
			unsigned int bf = pictureFrame(0, flightRow(0, pose[0]) ? pose[0] - FLIGHT_ROW : pose[0]); // (not its open wings)
			float r = (bf < images[0]->numframes() ? images[0]->height(bf) : 30) / 2.0f;
			if ((clickx - hx) * (clickx - hx) + (clicky - hy) * (clicky - hy) <= r * r)
				return 0; // spank
		}
		return -1;
	}
	// (no pictures yet: the old rule)
	return clicky - y >= getSkelHeight() / 2.0 ? 0 : 1;
}

// C2: a creature carries in the hand on the viewer's side, drawn in front
// of its body: facing right its right forearm (part 10) is drawn over the
// body and its left (9) behind, facing left the other way round. Before,
// everything was held in the left hand and drawn behind the body, so a toy
// gun jumped from the creature's hands to behind it as it turned (owner,
// 2026-11-10). Facing the viewer (posedirection 2) the hands are in front of
// the body too, so what it holds is in front; only facing away (3) is it
// behind (owner, 2026-11-10: the gun still flicked behind an ettin turning
// to face the viewer).
bool SkeletalCreature::carriesInFront() const {
	return engine.version == 2 && posedirection != 3;
}

std::pair<int, int> SkeletalCreature::getCarryPoint() {
	std::pair<int, int> carrypoint;

	int hand = (engine.version == 2 && posedirection == 0) ? 10 : 9;
	carrypoint.first = attachmentX(hand, 1);
	carrypoint.second = attachmentY(hand, 1);

	return carrypoint;
}

/* vim: set noet: */

// A creature landing from a fall of its own: up to 100 px is a step down and
// harmless; beyond that it hurts (Pain, chemical 1) more the further it
// fell, and past 300 px it is injured too (Injury, chemical 14). Landing in
// water does not hurt. The mind is told (lastFall), to learn which drops to
// keep away from (owner, 2026-11-13).
void SkeletalCreature::landed(float height) {
	if (height <= 0 || !world.map)
		return;
	std::shared_ptr<Room> r = world.map->roomAt(x + getWidth() / 2.0f, y + getHeight() - 2);
	bool water = r && r->type == 2;
	// (a giant falls harder: Lightning.h)
	float heavier = Lightning::fallFactor(this);
	if (auto* c = dynamic_cast<oldCreature*>(creature)) { // (brittle bones: Inbreeding.h)
		heavier *= c->inborn.falls;
		if (c->inborn.falls > 1.05f && !water && height > 100.0f && world.history)
			Inbreeding::noteTrouble(world.history->findMoniker(c->getGenome()), "brittlebones", fmt::format("a fall hurt them {:.1f} times as much.", c->inborn.falls));
	}
	auto* faller = dynamic_cast<oldCreature*>(creature);
	float pain = water ? 0.0f : std::clamp((height - 100.0f) * 0.6f * heavier * (faller ? CoatEffects::painFactor(faller->coat.coat) : 1.0f), 0.0f, 255.0f);
	float injury = water ? 0.0f : std::clamp((height - 300.0f) * 0.4f * heavier, 0.0f, 255.0f);
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (oc && pain > 0)
		oc->addChemical(1, (unsigned char)pain);
	if (oc && injury > 0)
		oc->addChemical(14, (unsigned char)injury);
	lastFall.height = height;
	lastFall.hurt = (pain + injury) / 255.0f;
	lastFall.tick = world.tickcount;
	if (pain > 0 || devenv("OPENC2E_WATCH_FALLS"))
		fmt::print("* {} fell {:.0f} px from {:.0f},{:.0f} to {:.0f},{:.0f}{}\n", world.history ? world.history->findMoniker(creature->getGenome()) : std::string("?"), height,
			lastFall.fromX, lastFall.fromY, x + getWidth() / 2.0f, y + getHeight(), pain > 0 ? fmt::format(": hurt (pain {:.0f}, injury {:.0f})", pain, injury) : std::string(water ? " into water" : ""));
}

void SkeletalCreature::scriptMoved() {
	downfootroom.reset();
	lastScriptMoveTick = world.tickcount;
}

std::string SkeletalCreature::describeParts() {
	std::string s = fmt::format("stage {} {}", (int)creature->getStage(), creature->isFemale() ? "female" : "male");
	for (int i = 0; i < 17; i++)
		if (images[i])
			s += fmt::format(" {}:{}f{}k{:.2f}", i, images[i]->getName(), pose[i], partk[i]);
	return s;
}

static int s_headFollowsHand = -1; // -1: not read yet

int headFollowsHand() {
	if (s_headFollowsHand < 0) {
		const char* e = devenv("OPENC2E_HEAD_FOLLOWS_HAND");
		const std::string v = e ? std::string(e) : readPlayerSetting("head-follows-hand");
		s_headFollowsHand = v == "0" ? HEAD_NEVER : v == "2" ? HEAD_WHEN_LOOKING : HEAD_ALWAYS;
	}
	return s_headFollowsHand;
}

void setHeadFollowsHand(int mode) {
	s_headFollowsHand = mode == HEAD_NEVER || mode == HEAD_WHEN_LOOKING ? mode : HEAD_ALWAYS;
	writePlayerSetting("head-follows-hand", std::to_string(s_headFollowsHand));
}

// C2's creatures watch the hand: the head angles up or down toward it (a
// player, relayed 2026-11-26: "their head follows it, angling up and
// down"). While the hand shows (not in Invisible mode), within 350 px
// across and 250 up or down of the head, and on the side it faces, an awake
// creature's head takes the angle toward it (as a pose's "look at it" part
// does: down, level, up, well up); not while it goes to something (its
// head is on that), unless it is waved at (creatures/HandWave.h: its eyes
// are on the hand, whatever it does). With HEAD_WHEN_LOOKING, only while
// it attends to the hand or is waved at. (Waved at, it turns from a head
// the pose has facing out to the hand too.) When the hand goes, the pose's
// own angle comes back.
std::string SkeletalCreature::headState() const {
	return fmt::format("dir {} head pose {} (own {}) eyes {} approaching {}", posedirection, pose[1], poseHead, eyesclosed ? "closed" : "open", approaching);
}

void SkeletalCreature::setSuckling(bool on, bool east, bool bob) {
	if (suckling && !on && pose[1] != poseHead) {
		pose[1] = poseHead;
		recalculateSkeleton();
	}
	suckling = on;
	suckleEast = east;
	suckleBob = bob;
}

// Every part turned round to face east (0) or west (1), angles kept; a part
// facing out or away, C2's one front and one back picture, 8 and 9, turned
// level. The skeleton is not worked out again here (true: it needs it).
bool SkeletalCreature::turnBody(unsigned int want) {
	if (posedirection == want)
		return false;
	auto turned = [&](unsigned int p) { return PoseTurn::turned(p, want, true); };
	for (int i = 0; i < SkeletalPartCount(); i++)
		pose[i] = turned(pose[i]);
	poseHead = turned(poseHead);
	posedirection = want;
	direction = want == 0 ? 2 : 3;
	return true;
}

// ---- holding hands (HandHolding.h) ----

// (standing: the genomes' own poses 59 and 60)
static const std::string STANDING = "?22122120112XX";

void SkeletalCreature::setLed(bool on, int way, bool east, float pace) {
	const Led was = led;
	if (!on) {
		if (led.on) {
			walking = false;
			if (!led.stood && !falling && !carriedby && !invehicle && !water.on && !air.on && !eyesclosed && creature && creature->isAlive())
				setPose(std::string(posedirection == 1 ? "3" : "2") + STANDING); // (not left in the middle of a step)
		}
		led = Led();
		led.leading = was.leading, led.held = was.held;
		return;
	}
	led.on = true;
	led.way = way;
	led.east = east;
	led.pace = pace;
	led.inHand = led.directed = false;
}

void SkeletalCreature::ledInHand(bool east) {
	setLed(true, 0, east);
	led.inHand = true;
	led.stood = false;
}

void SkeletalCreature::directWalk(int way) {
	setLed(way != 0, way, way > 0);
	led.directed = way != 0;
}

void SkeletalCreature::setLeading(bool on, float share) {
	led.leading = on;
	led.held = share;
}

// Before its walk's steps: led along, or standing where it is held.
void SkeletalCreature::ledTick() {
	if (!led.on || engine.version != 2 || eyesclosed)
		return;
	approaching = false;
	const bool dry = !water.on && !air.on && !falling;
	if (led.inHand) { // (it steps as the other does: stepWith)
		walking = false;
		return;
	}
	if (led.way) {
		led.stood = false;
		if (dry && turnBody(led.way > 0 ? 0 : 1))
			recalculateSkeleton();
		direction = led.way > 0 ? 2 : 3;
		walking = true;
		return;
	}
	walking = false;
	if (dry && (!led.stood || led.stoodEast != led.east)) {
		led.stood = true, led.stoodEast = led.east;
		setPose(std::string(led.east ? "2" : "3") + STANDING);
	}
}

void SkeletalCreature::stepWith(unsigned int gait, int step, float every, float neckTo) {
	if (engine.version != 2 || !creature || eyesclosed || falling || carriedby || invehicle || water.on || air.on || swim.on || hop.on)
		return;
	if (turnBody(led.east ? 0 : 1))
		recalculateSkeleton();
	direction = led.east ? 2 : 3;
	setGaitGene(gait);
	gaiti = (unsigned int)std::clamp(step, 0, 7);
	nextStepIn = std::clamp(every, 1.0f, 8.0f);
	gaitTick();
	nextStepIn = 0;
	stepTiredness();
	BrainOrgan::stepped(creature);
	// (its foot slips the little that the other's longer or shorter step
	// makes; a wall or a shut door still stops it: snapDownFoot)
	if (const float dx = neckTo - neckX(); std::fabs(dx) < 40.0f)
		moveTo(x + dx, y);
	snapDownFoot();
	glideSettle();
	watchWalk("with");
}

// ---- dancing (Dancing.h) ----

void SkeletalCreature::setDancing(bool on) {
	if (on == dance.on)
		return;
	dance = Dance();
	dance.on = on;
	if (on) {
		ledInHand(posedirection != 1);
		return;
	}
	setArm(false);
	setLed(false);
}

float SkeletalCreature::feetMiddle() {
	return x + (attachmentX(11, 1) + attachmentX(12, 1)) / 2.0f;
}

void SkeletalCreature::danceTo(const std::string& to, float over, float at) {
	if (!dance.on || engine.version != 2 || !creature || eyesclosed || falling || carriedby || invehicle || water.on || air.on || swim.on || hop.on)
		return;
	nextStepIn = std::clamp(over, 1.0f, 8.0f);
	dance.stepping = true;
	setPose(to);
	dance.stepping = false;
	nextStepIn = 0;
	// (its weight over the one spot, whichever foot it is on; a wall still
	// stops it: snapDownFoot)
	if (const float dx = at - feetMiddle(); std::fabs(dx) < 40.0f)
		moveTo(x + dx, y);
	snapDownFoot();
	glideSettle();
}

void SkeletalCreature::leap(float height, int ticks) {
	dance.leap = height;
	dance.leapAt = world.tickcount;
	dance.air = ticks;
}

unsigned int SkeletalCreature::walkGait() const {
	return creature ? creature->getGait() : 0;
}

float SkeletalCreature::neckX() const {
	return x + adjustx + partx[0] + (float)(int)att[0].attachments[pose[0]][0] + glide.evenTo;
}

float SkeletalCreature::neckDrawnX() const {
	const float at = x + adjustx + partx[0] + (float)(int)att[0].attachments[pose[0]][0];
	float dx, dy;
	return drawnHeadShift(dx, dy) ? at + dx : at;
}

static const int REACH_PARTS[4] = {4, 5, 9, 10}; // left and right humerus, left and right radius

void SkeletalCreature::setArm(bool on, bool farOne, int angles, bool withStep) {
	reach.on = on;
	reach.farOne = farOne;
	reach.angles = angles;
	if (!withStep)
		reachNow();
}

void SkeletalCreature::tuckFarArm(bool on) {
	if (on == (reach.tuck >= 0))
		return;
	HandSwing::Hand hands[HandSwing::ARMS];
	if (on && !armHands(true, hands))
		return;
	reach.tuck = on ? HandSwing::tucked(hands) : -1;
	reachNow();
}

bool SkeletalCreature::armHands(bool farOne, HandSwing::Hand hands[HandSwing::ARMS]) const {
	if (posedirection > 1)
		return false;
	const int upper = armPart(farOne, posedirection == 0), side = (int)posedirection * 4;
	auto& b = att[0].attachments[pose[0]];
	const float sx = x + adjustx + partx[0] + (float)(int)b[(upper - 1) * 2], sy = y + adjusty + party[0] + (float)(int)b[(upper - 1) * 2 + 1];
	const float hw = images[1] ? images[1]->width(pose[1]) * 0.45f : 0.0f, hh = images[1] ? images[1]->height(pose[1]) * 0.45f : 0.0f;
	const float faceX = x + adjustx + partx[1] + hw / 0.9f, faceY = y + adjusty + party[1] + hh / 0.9f;
	for (int k = 0; k < HandSwing::ARMS; k++) {
		auto &u = att[upper].attachments[k / 4 + side], &f = att[upper + 5].attachments[k % 4 + side];
		auto& h = hands[k];
		h.swing = (float)((int)u[2] - (int)u[0] + (int)f[2] - (int)f[0]);
		h.forward = sx + h.swing;
		h.y = sy + (float)((int)u[3] - (int)u[1] + (int)f[3] - (int)f[1]);
		h.face = hw > 0 && hh > 0 && std::hypot((h.forward - faceX) / hw, (h.y - faceY) / hh) < 1.0f;
		if (posedirection == 1)
			h.swing = -h.swing;
	}
	return true;
}

bool SkeletalCreature::reachRestore() {
	if (!reach.posed)
		return false;
	reach.posed = false;
	bool changed = false;
	for (int k = 0; k < 4; k++)
		// (one a turn, a swim or a hop has posed since is let be)
		if (pose[REACH_PARTS[k]] == reach.set[k] && reach.own[k] != reach.set[k]) {
			pose[REACH_PARTS[k]] = reach.own[k];
			changed = true;
		}
	return changed;
}

// The arm held, over whatever pose it is in.
void SkeletalCreature::reachNow() {
	const bool holds = reach.on || reach.tuck >= 0;
	if (engine.version != 2 || (!holds && !reach.posed))
		return;
	unsigned int before[4];
	for (int k = 0; k < 4; k++)
		before[k] = pose[REACH_PARTS[k]];
	reachRestore();
	if (holds && !eyesclosed && !water.on && !air.on && !swim.on && !hop.on && posedirection < 2) {
		for (int k = 0; k < 4; k++)
			reach.own[k] = pose[REACH_PARTS[k]];
		auto put = [&](bool farOne, int angles) {
			const int upper = armPart(farOne, posedirection == 0);
			pose[upper] = (unsigned int)(angles / 4) + posedirection * 4;
			pose[upper + 5] = (unsigned int)(angles % 4) + posedirection * 4;
		};
		if (reach.tuck >= 0)
			put(true, reach.tuck);
		if (reach.on)
			put(reach.farOne, reach.angles);
		for (int k = 0; k < 4; k++)
			reach.set[k] = pose[REACH_PARTS[k]];
		reach.posed = true;
	}
	bool changed = false;
	for (int k = 0; k < 4; k++)
		changed = changed || pose[REACH_PARTS[k]] != before[k];
	if (!changed)
		return;
	glideArms();
	armsOnly = true; // (it stands on the foot it stood on)
	recalculateSkeleton();
	armsOnly = false;
}

bool SkeletalCreature::hazardAhead(bool east, float hurts) {
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (!downfootroom || !oc || falling || water.on || air.on || downfootroom->type == 2)
		return false;
	const float edge = east ? (float)downfootroom->x_right : (float)downfootroom->x_left;
	const float toEdge = east ? edge - footX() : footX() - edge;
	if (toEdge > std::max(48.0f, walkStride + 14.0f))
		return false;
	const int fit = std::max(1, size);
	if (!NewVerbs::swimming() && !oc->breathesWater() && !hasTail() && walkOffEndsInWater(*downfootroom, east, fit))
		return true;
	if (walkOffIsDropWall(*downfootroom, east, fit)) // (it would not walk off that anyway: no treading at it)
		return true;
	auto next = walkOnRoom(*downfootroom, east, fit);
	if (!next || next->type == 2)
		return false;
	// (by the floors it walks on: a lift's shaft has one across it, well over
	// the room's own bottom)
	const float over = east ? (float)next->x_left : (float)next->x_right; // (its near end: across the seam too)
	return walkFloorAt(*next, over, fit) - walkFloorAt(*downfootroom, edge, fit) > hurts;
}

bool SkeletalCreature::goingNow() const {
	return (int)world.tickcount - goingTick >= 0 && (int)world.tickcount - goingTick <= 3;
}

Agent* SkeletalCreature::goingTo() const {
	return goingNow() ? goingAfter.get() : nullptr;
}

// Suckling (Nursing.h): facing its nurser, its head angled forward and a
// little up, then level, about three times a second; drawn from its own
// pictures (no new art)
void SkeletalCreature::suckleTick() {
	if (engine.version != 2 || !creature || !creature->isAlive() || eyesclosed)
		return;
	bool changed = turnBody(suckleEast ? 0 : 1);
	const unsigned int head = suckleBob ? ((ticks / 3) % 2 ? 2u : 1u) + posedirection * 4 : poseHead;
	if (pose[1] != head) {
		pose[1] = head;
		changed = true;
	}
	if (changed)
		recalculateSkeleton();
}

void SkeletalCreature::lookAtHand() {
	auto restore = [&]() {
		if (headOnHand) {
			headOnHand = false;
			if (pose[1] != poseHead) {
				pose[1] = poseHead;
				recalculateSkeleton();
			}
		}
	};
	PointerAgent* hand = world.hand();
	auto* oc = dynamic_cast<oldCreature*>(creature);
	const bool waved = oc && oc->wavedAt;
	const int mode = headFollowsHand();
	const bool lookingAtHand = waved || (creature && creature->getAttentionFocus().get() == static_cast<Agent*>(hand));
	if (engine.version != 2 || mode == HEAD_NEVER || (mode == HEAD_WHEN_LOOKING && !lookingAtHand) || !hand || world.handInvisible || eyesclosed || !creature ||
		!creature->isAlive() || (approaching && !waved) || posedirection > 1 || (poseHead >= 8 && !waved)) {
		restore();
		return;
	}
	float headx = x + attachmentX(1, 0), heady = y + attachmentY(1, 0);
	float dx = hand->x - headx, dy = hand->y - heady;
	bool inFront = posedirection == 0 ? dx > -20.0f : dx < 20.0f;
	if (!inFront || std::fabs(dx) > 350.0f || std::fabs(dy) > 250.0f) {
		restore();
		return;
	}
	int angle = dy > 30.0f ? 0 : dy < -70.0f ? 3 : dy < -30.0f ? 2 : 1;
	unsigned int head = (unsigned int)angle + posedirection * 4;
	// developer aid: OPENC2E_WATCH_HEAD prints each turn of a head to the hand
	static const bool watchHead = devenv("OPENC2E_WATCH_HEAD") != nullptr;
	if (watchHead && (!headOnHand || pose[1] != head))
		fmt::print("* HEAD unid {} t{} to the hand: angle {} (hand {:.0f},{:.0f} from the head), was pose {}\n", getUNID(), world.tickcount, angle, dx, dy, pose[1]);
	headOnHand = true;
	if (pose[1] != head) {
		pose[1] = head;
		recalculateSkeleton();
	}
}
