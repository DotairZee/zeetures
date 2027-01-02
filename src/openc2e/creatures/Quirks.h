/*
 *  Quirks.h
 *  openc2e
 *
 *  Quirks: a hundred small ways a creature can be different from the rest
 *  (from late's idea, 2026-12-30: "could we add some behavioural
 *  quirks? like, give them an interest in the tennis balls?"; owner: "build
 *  all of them! but probably heritability should be variable based on the
 *  kind of quirk, with some very heritable, and others not at all. some
 *  should be random, and some should be acquired through certain types of
 *  experiences. they should be written into the genes for sure, though").
 *
 *  Every quirk is written into the creature's own genes, kept beside its
 *  genome by moniker as Nature.h's are, so it goes with the creature into an
 *  exported file and other worlds. What differs is how one comes by it:
 *
 *  FAMILY   one gene; a single copy shows. A parent with one copy gives it to
 *           about half its young.
 *  PARTLY   three genes whose copies add up, and chance: with two such
 *           parents about 37% of the young have it, with one 12%, with
 *           neither 2.5%.
 *  CHANCE   rolled as it hatches, whatever its parents; not passed on. About a
 *           third of all creatures get one.
 *  LEARNED  written by something it lived through. Not passed on, but for
 *           the fears: about one baby in ten has a parent's, weaker, and
 *           hands it no further. A fear eases with time, stays in the genes,
 *           and comes back with a new fright.
 *
 *  Beside these any quirk can have a gene for it outright (the Breed Builder
 *  and the Cryolab write them): Allele.
 *
 *  At most four show at once; of two opposites one shows, a learned one
 *  before an inborn. Needs come before quirks (HomeostatMind::addQuirks).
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

#include <array>
#include <cstdint>
#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class Agent;
class oldCreature;
struct MindPerception;
namespace BreedTraits {
struct Traits;
}

namespace Quirks {

// (saved by key: the order may change)
enum Quirk {
	BALL_MAD,
	TRUE_TOY,
	FETCHES,
	MUSICAL,
	AUDIENCE,
	DOG_WALKER,
	SPINNER,
	BOXER,
	TOY_JEALOUS,
	GENEROUS,
	SWEET_TOOTH,
	CHEESE_FIEND,
	PICKY,
	ADVENTUROUS,
	PICNICKER,
	MIDNIGHT_SNACKER,
	SUN_SEEKER,
	RAIN_LOVER,
	STORM_WATCHER,
	WATER_BABY,
	HATES_WET,
	HOMEBODY,
	WANDERER,
	HEIGHTS,
	BURROWER,
	LIFT_RIDER,
	SAILOR,
	STARGAZER,
	SHADOW,
	MATCHMAKER,
	GREETER,
	GOSSIP,
	COPYCAT,
	PRANKSTER,
	PEACEMAKER,
	HAND_HOLDER,
	HANDS_PET,
	MOURNER,
	CHATTERBOX,
	QUIET_ONE,
	EARLY_RISER,
	SLEEPYHEAD,
	TIDY,
	COLLECTOR,
	BUTTON_PUSHER,
	NIGHT_LIGHT,
	DANCER,
	SLEEPWALKER,
	GARDENER,
	BUG_WATCHER,
	FISH_WATCHER,
	FLOWER_SNIFFER,
	FEARS_THUNDER,
	FEARS_DARK,
	FEARS_HEIGHTS,
	BEE_SHY,
	SHOW_OFF,
	GENTLE,
	TINKERER,
	DECORATOR,
	RACER,
	EASILY_BORED,
	ROOT_LOVER,
	NUT_CRACKER,
	BIG_APPETITE,
	LIGHT_EATER,
	COMFORT_EATER,
	SNOW_LOVER,
	WIND_CHASER,
	NIGHT_OWL,
	COSY,
	COOL_SEEKER,
	MACHINE_GAZER,
	GARDEN_LOVER,
	BEACHCOMBER,
	GATEKEEPER,
	BABY_LOVER,
	ELDERS_FRIEND,
	CUDDLER,
	GRUDGE,
	LOYAL,
	FICKLE,
	TEACHER,
	CARETAKER,
	BODYGUARD,
	ROMANTIC,
	BASHFUL,
	GOODNIGHT,
	GRUMBLER,
	CHEERFUL,
	FIDGET,
	DAYDREAMER,
	HEAVY_SLEEPER,
	LIGHT_SLEEPER,
	BOOKWORM,
	SUPERSTITIOUS,
	PET_KEEPER,
	HAND_SHY,
	FEARS_LIFTS,
	CLINGY,
	QUIRKS
};
enum Origin { FAMILY, PARTLY, CHANCE, LEARNED };
constexpr int MOST_SHOWN = 4;

const char* key(int q); // "ball-mad"
int fromKey(const std::string& key); // -1: none so called
const char* name(int q); // "Ball-mad" (British)
const char* says(int q);
Origin origin(int q);
const char* originName(Origin o); // "Runs in the family"
bool isFear(int q);
bool fits(int q, int genus); // whether that kind (1 norn, 2 grendel, 3 ettin) can show it
bool opposites(int a, int b);

// one copy of a gene for a quirk
enum Allele : uint8_t {
	NONE, // (as usual)
	SHOWS, // one copy is enough
	HIDDEN, // two are needed
	NEVER, // two: it cannot have it, however it might come by it
	EASILY // it learns it easily; the more with two
};

// ---- a creature's ----
bool on(); // Preferences: "Creatures have quirks"
void setOn(bool on);
// how strongly it shows, 0-1 (cheap: kept for ten seconds)
float strength(oldCreature* c, int q);
bool isInstrument(Agent* a); // (a drum, a guitar ...: Dancing.h)
bool isMachine(Agent* a);
inline bool has(oldCreature* c, int q) { return strength(c, q) > 0; }
struct Shown {
	int quirk;
	float strength;
	std::string from; // "From their mother", "Born with it", "Since a bad fall"
};
std::vector<Shown> shown(const std::string& moniker); // strongest first
// written in its genes but not showing: hidden by an opposite, one copy of
// two, eased, or one too many
std::vector<Shown> unseen(const std::string& moniker);
std::string about(const std::string& moniker, int q); // what its favourite toy, friend... is, or ""

// ---- a life ----
void inherit(const std::string& child, const std::string& mum, const std::string& dad, bool remade);
void hatched(const std::string& genome, const std::string& moniker);
void settle(oldCreature* c, const std::string& moniker); // a founder's, by its breed
void risen(const std::string& moniker, const std::string& was);
// a founder with no body (unit tests)
void founder(const std::string& moniker, const BreedTraits::Traits* breed = nullptr);

// something it lived through that may teach it a quirk: `amount` of the 1 it
// takes; who or what it was about
void lived(oldCreature* c, int q, float amount, const std::string& tie = "");
void livedAs(const std::string& moniker, int q, float amount, const std::string& tie = "", float reactivity = 0); // (tests)
void ease(const std::string& moniker, int q, float amount); // a fear
// the Cryolab's: written in, with a gene that passes it on or without
void give(const std::string& moniker, int q, bool pass, bool recessive);
void takeAway(const std::string& moniker, int q);
void giveUnborn(const std::string& genome, int q, bool recessive); // (its mother was given it while she carried it: her copy)
bool written(const std::string& moniker, int q); // shown or not

// ---- behaviour (QuirkWishes.cpp) ----
// each mind tick, once all it senses is known: what its quirks make of it
void look(oldCreature* c, MindPerception& p);
// it has begun an action
void acted(oldCreature* c, int decision, Agent* on);
void died(oldCreature* c); // for those who loved it
void struck(float x, float y); // lightning
void luck(oldCreature* c, int decision, int category, float reward, bool surprise); // how an action of its turned out
void lookedFor(); // (each world load)
// somewhere out of the sun it could walk to (CoatEffects.h)
bool nearestShade(oldCreature* c, MindPerception& p, float& x, float& y);
void urge(oldCreature* c, int q); // (developer aid: it wants to give in to it now)
void setAbout(const std::string& moniker, int q, const std::string& tie);
std::string learning(const std::string& moniker, int q); // what one not yet learned would be about

void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Quirks
