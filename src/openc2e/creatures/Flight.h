/*
 *  Flight.h
 *  openc2e (Zeetures)
 *
 *  Who can fly, and how (owner, 2026-12-22). The flight gene, its
 *  inheritance, and the player's settings; the flying itself is in
 *  Flying.cpp and FlightPhysics.h.
 *
 *  Flight never comes by chance: only a creature the player says can fly
 *  (the Health Kit), one of a breed the player says can (the Hatchery), and
 *  their descendants have the gene. All of it is off until Preferences >
 *  "Creatures can fly" is ticked; unticked again, the genes are kept and
 *  passed on, and nobody flies.
 *
 *  The gene
 *  - Two copies, one from each parent. A copy is ordinary (no flight) or one
 *    of three kinds of flight: wingless, wings on the body, wings for arms.
 *  - Each copy also remembers the look that goes with it: the breeds of the
 *    body part and of the arms part (C2's appearance genes) of the creature
 *    it was given to. Those genes are inherited each on its own, so without
 *    this a baby could have wings and no flight, or winged flight and no
 *    wings; the baby's genome is given the look of the copy that shows
 *    (owner: "the wingless creature has wingless flight, and the winged
 *    creature has winged flight").
 *  - Partial (owner's choice): one flight copy gives a weak flier, two a
 *    full one. Two copies of different kinds: a full flier, one of the two
 *    picked at random to show, look and style together (never both sets of
 *    wings), the other carried and passed on as likely as the first. Two
 *    ordinary copies in a family of fliers: no flight, and the look of one
 *    of the two ordinary copies.
 */

#pragma once

#include <array>
#include <functional>
#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class Agent;
class genomeFile;

namespace Flight {

enum Style { NONE, WINGLESS, BODY_WINGS, ARM_WINGS, STYLE_COUNT };

// the four, as every list of them in the kits has them ("Cannot fly",
// "Wingless", "Wings on the body", "Wings for arms"), and in saves
const char* styleName(int style);
const char* styleKey(int style);
int styleFromKey(const std::string& key); // -1: none of them

// the breeds of the body part and the arms part, as the appearance genes'
// two bytes (-1: not known)
struct Look {
	int bodySpecies = -1, bodySlot = -1, armSpecies = -1, armSlot = -1;
	bool operator==(const Look&) const = default;
};
struct Copy {
	Style style = NONE;
	Look look;
	bool operator==(const Copy&) const = default;
};
enum Source { NO_RECORD, INHERITED, BY_HAND, BY_BREED };
struct Gene {
	std::array<Copy, 2> copy;
	int shown = 0; // which of the two shows
	Source source = NO_RECORD;
	Style style() const { return copy[shown].style; }
	// 0 none, 0.5 one flight copy, 1 two
	float power() const { return ((copy[0].style != NONE) + (copy[1].style != NONE)) * 0.5f; }
	// a kind of flight it has a copy of and does not show (NONE: none)
	Style carried() const { return copy[1 - shown].style != style() ? copy[1 - shown].style : NONE; }
};

// a child of two such parents, `coin` giving each fair toss
Gene cross(const Gene& mum, const Gene& dad, const std::function<bool()>& coin);

// ---- the player's settings ----
bool on(); // Preferences: "Creatures can fly" (off by default)
void setOn(bool on);
// a breed's setting, by picture set and slot (Breeds.h): -1 not set, or a
// Style. A breed made with flight has it in every world until the player
// chooses otherwise in one (the setting itself is each world's own).
int breedStyle(int species, int slot);
void setBreedStyle(int species, int slot, int style);
void forgetBreed(int species, int slot); // what was chosen for it, in every world
void breedMoved(int fromSpecies, int fromSlot, int toSpecies, int toSlot);
// the creatures in the world whose flight that breed's setting may change:
// of the breed (by the part that style is about: the body, the arms, or
// else the head), with no gene on record or one from the breed's setting
std::vector<Agent*> livingOfBreed(int species, int slot, int style);
int giveToLiving(int species, int slot, int style); // how many were changed

// ---- creatures' genes ----
Gene geneOf(const std::string& moniker);
Gene geneOf(Agent* creature);
// both copies of this kind, with the look its genome has now
void give(const std::string& moniker, Style style, Source source);
// at conception, before the child's genome is stored: its copies from its
// parents, and its genome dressed to match. remade: the Metamorph Device
// (the same creature again). Then, by the name its genome is stored under:
Gene conceive(genomeFile& child, const std::string& mum, const std::string& dad, bool remade);
void conceived(const std::string& child, const Gene& gene);
void hatched(const std::string& genome, const std::string& moniker); // (its genome's name, and its own)
void risen(const std::string& moniker, const std::string& was);

Look lookOf(genomeFile& genome);
int dress(genomeFile& genome, const Look& look); // appearance genes changed

// the Health Kit's line: "Full flight, wings for arms; carries wingless flight."
std::string describe(const Gene& gene);

void tick(); // each world tick: creatures newly come to the world
void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);
void setGene(const std::string& moniker, const Gene& gene); // (the unit tests, the director)

} // namespace Flight
