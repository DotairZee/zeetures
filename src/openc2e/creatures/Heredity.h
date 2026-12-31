/*
 * Heredity.h
 * openc2e (Zeetures)
 *
 * Zeetures' own inherited genes, beside the creature's C2 genome (owner,
 * 2026-12-17, after a player asked for colour mutations: "real genetics",
 * made so other features can use it). Each creature has two copies of each
 * gene ("locus") here, one from each parent, as real animals do: at
 * conception the child takes one of its mother's two copies and one of its
 * father's, each at random, and now and then a copy mutates on the way.
 * Whether a variant shows depends on how it is inherited:
 *   RECESSIVE  shows with two copies; one copy is carried unseen, so two
 *              carriers have about one young in four showing it
 *   DOMINANT   shows with one copy or two
 *   PARTIAL    one copy shows part of it, two show all of it
 * A creature with nothing on record (from a world saved before this, a
 * breed pack's or the Hatchery's egg, an imported creature) gets its copies
 * once, at random by its moniker, at the "founder" rates, so the variants
 * are already hidden in a population and can come out through breeding.
 *
 * The first genes are the colour morphs (Morphs below: SkeletalCreature
 * draws them), print depth, which sets how bold speckled's print is, the
 * three tone genes, which set a monochrome coat's tone, and Rich milk
 * (group "care"), how much milk a nurser gives, and Milk-seeking, by which a
 * hungry baby goes to find it (Nursing.h); a Kai-type founder (its genome
 * digests Milk) always has two copies of both.
 * A new gene is one more Locus in loci() and, if it changes the body,
 * something that reads copies() or strength().
 *
 * Kept with the world (heredity-... lines). C2's exported creatures (.exp)
 * cannot carry it: an imported creature is rolled as a founder.
 */

#pragma once

#include <array>
#include <iosfwd>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

class Agent;

namespace Heredity {

enum Dominance { RECESSIVE,
	DOMINANT,
	PARTIAL };

struct Locus {
	const char* key; // saved name ("albino")
	const char* name; // for the player ("Albino")
	const char* partName; // PARTIAL: one copy's look ("Dusky"), else null
	Dominance dominance;
	float mutation; // chance a copy passed down turns into the variant
	float founder; // chance each of a founder's copies is the variant
	const char* description; // one line for the player
	const char* group; // what it belongs to ("colour"), for the kits
};
const std::vector<Locus>& loci();
const Locus* findLocus(const std::string& key);

// a creature's two copies of a gene: 0 the usual (wild) one, 1 the variant
using Pair = std::array<uint8_t, 2>;

// copies of the variant: 0, 1 or 2 (a creature with nothing on record is
// rolled as a founder first)
int copies(const std::string& moniker, const std::string& locus);
int copies(Agent* creature, const std::string& locus);
// how much it shows: 0, 0.5 (PARTIAL with one copy) or 1
float strength(const std::string& moniker, const std::string& locus);
float strength(Agent* creature, const std::string& locus);
// it has a copy but does not show it (RECESSIVE with one copy)
bool carries(const std::string& moniker, const std::string& locus);

// what shows and what is carried, for the player, by group ("colour") or
// all: "Albino", "Dusky (melanistic, one copy)"; "Piebald"
std::vector<std::string> shownNames(const std::string& moniker, const char* group = nullptr);
std::vector<std::string> carriedNames(const std::string& moniker, const char* group = nullptr);

// ---- passing it down: Experiments' hooks call these --------------------------
// a child conceived (its genome's name, which becomes its moniker): its
// copies from its parents' (either may be "" for none known; the same
// creature twice for a lone egg; the Metamorph Device's remade creature
// keeps its own)
void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade);
// it hatched: what it was given under its genome's name (`genome`) is now
// its own, under the moniker it was given as it hatched (`moniker`; empty:
// the genome's name). A C2 creature never keeps its genome's name: until
// 2026-12-23 these genes were left under it, where nothing looks, so every
// baby bred in a world was rolled as a founder instead (Bunni's report: two
// piebald carriers' baby carrying xanthic). (achievements noted)
void hatched(std::shared_ptr<Agent> baby, const std::string& genome, const std::string& moniker = "");
// a creature raised from the dead under a new moniker keeps its genes
void risen(const std::string& moniker, const std::string& was);

// ---- Traits the Cryolab passes down (owner, 2026-12-17) ---------------------
// A change the Cryolab makes with "Pass down to their young" is a gene here,
// not a mark on the creature: a lightning effect's key ("giant") or
// "recipe:KEY", inherited as the morphs are, two copies a creature, one
// from each parent. The player chooses how it is inherited: DOMINANT (the
// treated creature gets one copy, so about half their young show it) or
// RECESSIVE (two copies: their young carry it unseen, and it shows when
// two carriers' lines meet). A baby whose copies show it is given the
// change when it hatches (Experiments::hatched), for the time the Cryolab
// gave it; one that carries it unseen has nothing done to them. The gene
// stays with the creature whether the change is in force or has run out;
// the Cryolab's undo takes it away. (Before, each creature carried a "passed
// down" mark and a list of what it carried unseen, by fixed odds: a world
// saved then has those made into genes as it loads.)
struct Trait {
	std::string key; // a lightning effect's key, or "recipe:KEY"
	Dominance dominance = DOMINANT;
	long ticks = 0; // how long it lasts once shown (Lightning's durations)
	std::string options; // a recipe's chosen options
	int copies = 0; // 1 or 2
	bool shows() const { return dominance == RECESSIVE ? copies >= 2 : copies >= 1; }
};
// given as the Cryolab gives it (copies 0: one if DOMINANT, two if
// RECESSIVE), replacing any it had of that key
void giveTrait(const std::string& moniker, const std::string& key, Dominance d, long ticks, const std::string& options, int copies = 0);
bool takeTrait(const std::string& moniker, const std::string& key);
const Trait* traitOf(const std::string& moniker, const std::string& key);
std::vector<Trait> traitsOf(const std::string& moniker);
// a baby not yet hatched (by its genome's name) given copies of one (a
// treated mother's egg: the copy she passes it), added to any it has
void giveTraitUnborn(const std::string& genome, const Trait& t);
std::vector<Trait> unbornTraitsOf(const std::string& genome);
void forgetUnborn(const std::string& genome); // (the odds trials)
// the traits alone of a child conceived by MUM and DAD (their colours left
// alone: no new genes arise), for the odds trials
void conceivedTraits(const std::string& child, const std::string& mum, const std::string& dad);

// how a founder's genome is told Kai-type (it digests Milk: GenomeDigests.h)
// for the Rich milk and Milk-seeking founder rule; null: the world's genomes (unit tests set
// their own)
void setKaiCheck(bool (*check)(const std::string& moniker));

// developer aids (the director's "heredity" cue) and the kits
void setPair(const std::string& moniker, const std::string& locus, Pair p);
std::string describe(const std::string& moniker); // "albino a/a, piebald +/p, ..."

void reset(); // at each world load, before the save is read
void save(std::ostream& out);
// a line of an exported creature's (WorldSave.cpp), whose own list of the
// genes its save knew of (heredity-loci) comes first and holds for it alone
void importing(bool on);
bool readLine(const std::string& key, std::istringstream& line);

// ---- Colour morphs (the first genes here) ---------------------------------
namespace Morphs {
// How a creature's pictures are recoloured for its morphs, part by part
// (C2's body part letters, 'a' head ... 'n' tail tip). Each step is a mute
// (grey share, lift) or a tinge (colour, amount), as SkeletalCreature's own
// steps are; rosettes is the jaguar print over the part (its opacity 0-1).
struct Step {
	bool tinge = false;
	float a = 0, b = 0; // mute: grey, lift; tinge: amount
	int r = 0, g = 0, bl = 0;
};
// The monochrome coat (owner, 2026-12-19: look B of the mock-ups, "shaded
// by region"), drawn before the steps on the picture as found: every
// pixel takes the tone at its own lightness, the part's value scaled
// (darker points), the body lighter toward its lower edge (the belly); the
// eyes, near-black pixels and, on hands and feet, pink bare skin kept.
struct Mono {
	bool on = false;
	int r = 0, g = 0, b = 0; // the tone
	float value = 1.0f; // the part's lightness, as a share of the tone's
	float belly = 0.0f; // how much lighter the lowest part of the picture is
	bool keepSkin = false; // hands and feet: pink bare skin kept
	bool keepEyes = false; // the head: irises and the whites round them kept
};
struct PartLook {
	bool snow = false; // albino, or a piebald one's patch: a snow-white coat, their eyes as they were (ImageUtils::Snow)
	Mono mono;
	std::vector<Step> steps;
	float rosettes = 0;
	uint32_t seed = 0;
};
PartLook lookFor(Agent* creature, char part);
// the same for a moniker (lookFor reads the creature's moniker)
PartLook lookForMoniker(const std::string& moniker, char part);
// the same for a creature that is not there: these copies of each gene
// (locus -> 0-2) and none of the rest; seed: which patches and which print
// (the Breed Builder's previews)
PartLook lookForCopies(const std::map<std::string, int>& copies, const std::string& seed, char part);
// A monochrome creature's tone, from its three tone genes (brown, dilute,
// red; each recessive, unseen without the monochrome coat), as in the
// self colours of cats and rabbits: black; brown makes chocolate, dilute
// slate, red rust; two of them ash, fawn or cream; all three sandy.
struct Tone {
	const char* key; // "chocolate"
	int r, g, b;
};
const Tone& toneOf(const std::string& moniker);
// the eight, by brown + 2 dilute + 4 red (0 black ... 7 sandy)
const std::vector<Tone>& tones();
// the parts a piebald creature has white, by its moniker ("abcd...")
std::string piebaldParts(const std::string& moniker);
// a speckled creature's jaguar print, how strongly it shows: 0 (none), 0.3,
// 0.45, 0.6 or 0.75, a step for each copy of speckled and of print depth; and
// the word for it ("faint", "soft", "bold", "full")
float printStrength(const std::string& moniker);
const char* printNote(float strength); // " (bold print)"
const char* printIs(float strength); // "so the print is bold"
// any morph shows (the kits' Body tab, the achievements)
bool anyShown(const std::string& moniker);
} // namespace Morphs

} // namespace Heredity
