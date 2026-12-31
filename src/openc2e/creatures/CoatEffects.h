/*
 *  CoatEffects.h
 *  openc2e
 *
 *  What a creature's coat does for it, and against it (owner, 2026-12-31:
 *  "what effects might some skin conditions come with? albinism avoidance of
 *  daylight, perhaps...?", then "B": ways and mild effects). The coats are
 *  the colour genes (Heredity.h), so all of this is inherited with them and
 *  travels with an exported creature. Mild on purpose: nobody dies of their
 *  coat.
 *
 *  Albino       sees less far in bright daylight; gets sore in strong sun,
 *               and learns to find shade. Lively at dusk, at night, in caves.
 *  Melanistic   feels the heat sooner; keeps warm in the cold, and shakes
 *               off illness (dusky, with one copy, half of it).
 *  Piebald      calmer, quicker to grow fond of the hand; one with a white
 *               face may be hard of hearing.
 *  Erythristic  catches the sun a little; blows and falls hurt it less.
 *  Xanthic      attractive to mates while it is well; ill or very hungry,
 *               its gold dulls.
 *  Leucistic    keeps cooler; grendels notice it from further off.
 *  Axanthic     hard for grendels to spot by water and rock; a little less
 *               eye-catching to mates.
 *  Speckled     hard for grendels to spot among plants while it keeps still.
 *  Starfreckle  comforts others in the dark, draws fish and insects; cannot
 *               hide at night.
 *  Monochrome   nothing: only a base colour.
 *
 *  A coat that does not show does nothing (all but starfreckle under albino,
 *  red and gold under axanthic). The Plain coat gene (Heredity.h) makes any
 *  coat only a colour. Preferences > World turns it all off for a world.
 *
 *  OPENC2E_NO_COAT_EFFECTS: none (to compare); OPENC2E_WATCH_COATS logs.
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

#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class Agent;
class oldCreature;
struct MindPerception;

namespace CoatEffects {

// how strongly each coat shows (0-1, a dusky one 0.5), as far as it has
// effects
struct Coat {
	float albino = 0, dark = 0, piebald = 0, red = 0, gold = 0, pale = 0, slate = 0, speckled = 0, freckle = 0;
	bool hardOfHearing = false;
	bool any() const { return albino + dark + piebald + red + gold + pale + slate + speckled + freckle > 0; }
	float burns() const { return albino > 0 ? 1.0f : 0.25f * red; } // how easily it catches the sun
};
Coat inGenes(const std::string& moniker); // whether or not the effects are on
Coat coatOf(const std::string& moniker); // none while they are off
// what a coat does, by its gene's key, for the player ("" nothing)
const char* says(const std::string& key);

bool on(); // Preferences: "Coats have effects"
void setOn(bool on);

// ---- the sums (no world needed) ----
// how strong the sun is under the open sky, 0-1.25: the part of the day
// (0 dawn ... 4 night), the weather, and the season (3 winter)
float sunlight(int timeofday, int spell, float mix, int season);
constexpr float SORE_FROM = 0.35f; // soreness (0-1) felt from here
// a second more at that light
float soreAfter(float sore, float light, float burns);
struct Place {
	bool nearWater = false, rock = false, plants = false, still = false, dark = false;
};
// from how much further, or less far, a grendel notices it
float noticed(const Coat& c, const Place& where);
float appeal(const Coat& c, bool poorly); // to mates
float painFactor(const Coat& c); // of blows and falls
float catching(const Coat& c); // of its chance to catch an illness
float antibodyNeeded(const Coat& c); // of what gets it over one

// ---- in the world ----
struct Body { // kept with the creature, read again each second (tick)
	Coat coat;
	float seen = 1; // (noticed, where it is now)
	float sight = 1; // how far it sees itself
	float pace = 1;
	bool poorly = false; // (a gold one, dulled)
};
void tick();
void look(oldCreature* c, MindPerception& p); // each mind tick: shade
bool missed(oldCreature* c); // hard of hearing: it did not catch this
bool dulled(Agent* creature);

// ---- for the Health Kit: what the coat is doing to it now, or did lately ----
struct Trouble {
	std::string coat, what;
};
std::vector<Trouble> troubles(const std::string& moniker);
float soreness(const std::string& moniker);
float shadeLearnt(const std::string& moniker); // 0-1

void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace CoatEffects
