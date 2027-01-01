/*
 *  CreatureMind.h
 *  openc2e
 *
 *  A narrow, pluggable interface for C1/C2 creature decision-making.
 *
 *  Each brain tick the engine fills a MindPerception (what the creature
 *  sees, its drives and chemistry, stimuli received since the last tick)
 *  and asks the mind for a MindOutput (what to attend to, which action to
 *  take). The world's own creature scripts (event 16 + decision) carry out
 *  the action. Minds never touch engine internals directly.
 *
 *  Select a mind with the --mind command-line option. Without it, the
 *  original oldBrain code path is used unchanged.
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

#include "AgentRef.h"
#include "lifestage.h"

#include <array>
#include <cmath>
#include <memory>
#include <functional>
#include <string>
#include <vector>

// A category of the mind's own, past C2's 40 (owner, 2026-11-21: "care +
// learned medicine"): the volcanic bushes' fruit (2 25 x with OV02 2), which
// gives EDTA and soothes heavy metals' pain. To the engine it is fruit (25);
// the mind sees it apart so what eating it does is learned apart (by the eater
// and by watchers), and carers can bring it on purpose. A choice of it always
// names the fruit itself (MindOutput::attentionAgent).
const int MIND_HEALING_FRUIT = 40;
// Our bushes' rotten fruit (2 25 149; owner, 2026-11-21), seen apart from good
// fruit in the same way, so a creature that eats one learns to leave them.
const int MIND_ROTTEN_FRUIT = 41;

struct SeenAgent {
	int category; // world category index (0-39 for C1/C2)
	AgentRef agent;
	float distance; // between centres, in world pixels
	float x = 0, y = 0; // the agent's centre, in world pixels
	float edible = 0; // scent: how nourishing its eat script is, 0-1 (see edibleScent)
	bool reachable = true; // overlaps the creature's height, so walking can reach it
	// in deep water (C2 room type 2: its middle), and so not reachable on
	// foot but by swimming (the creature is in that water, or it lies over
	// the edge it would step off toward it); under: below the surface, so
	// only by diving (swimming, phase 4: the mind decides whether it will)
	bool wet = false, swimReach = false, under = false;
	bool activatable = true; // its attributes let it be activated (C1/C2 attr 4)
	bool carryable = true; // creatures may pick it up (C1/C2 attr 1)
	// it can be eaten as it is now: false for food that cannot be yet or any
	// more (our fruit still on the bush, a fruit past its feeding poses, a core
	// or shell, an empty honey pot) and for what C2 marks as not to be eaten.
	// (Added among the fields above in 0.60.0, it took the place of
	// `reachable` in CreatureAI's list of values, which filled the fields in
	// order: every creature saw reachable things as eatable and things it
	// could not activate as out of reach, most food among them, and went
	// hungry. CreatureAI now sets each by name.)
	bool eatable = true;
	// another creature: which one (its moniker), and what this creature
	// feels about it (creatures/Relationships.h); empty for objects
	std::string who;
	float affinity = 0, fear = 0, familiarity = 0;
	// another creature's kind, sex and life stage (genus 0 norn, 1 grendel,
	// 2 ettin, 3 geat; -1 for objects): for remembering where mates were met
	int genus = -1;
	bool female = false;
	int stage = -1;
	// how hungry it looks (its hunger, 0-1: it says so and shows it)
	float hunger = 0;
	// close kin of this creature (a parent, grandparent or other forebear, a
	// child or other descendant, a brother, sister or half-sibling:
	// Breeding.h closeKin): who it learns most from by watching
	bool kin = false;
	bool ill = false; // ill (Disease.h): tended like the young (owner, 2026-11-21)
	bool poisoned = false; // heavy metals over 50 (Exposure.h): tended too
	float pain = 0; // its Pain drive, 0-1, as a carer can see it hurting
	// a teaching machine (the world's computers): the share of the words it
	// shows that this creature does not know yet, 0-1 (0 for anything else)
	float newWords = 0;
	// another creature: those in sight and near it that it likes, by moniker
	// (any creature can see who keeps company with whom)
	std::vector<std::string> friends;
};

// An instinct from the genome, translated into neutral terms (see
// gene-translation.md). For C2: "when these conditions hold, doing this action
// is rewarded (or punished), this strongly".
struct InnateCondition {
	enum Kind { Drive, Attention, HeardVerb, HeardNoun, Sense } kind;
	int index; // drive number, object category, word number or sense number
};
struct InnateInstinct {
	std::vector<InnateCondition> conditions;
	int decision = 0;
	bool reward = true; // false: punishment
	float strength = 0; // 0-1
	std::string signature; // identifies the gene, so it is applied once
};

// A stimulus sent to the creature by a world script. Two forms exist in
// C1/C2 scripts: a numbered stimulus (STM# WRIT) and a full description
// (STIM WRIT / STIM FROM). The engine passes them to the mind unchanged
// and applies nothing itself; what a stimulus does is the mind's business.
struct StimulusEvent {
	bool numbered = false; // true: only 'id' is meaningful
	unsigned int id = 0; // numbered form: stimulus number
	int significance = 0, input = 0, intensity = 0, features = 0; // full form
	std::array<int, 4> chem{}; // full form: chemical numbers (0 = none)
	std::array<int, 4> amount{}; // full form: amounts for each chemical
	AgentRef source; // the agent whose script sent it, if known
	std::string command; // e.g. "STM# WRIT", for logging
	// What the body actually received (either form, after the creature's
	// stimulus genes and sleep): chemical numbers and amounts, 0 = none.
	std::array<int, 4> feltChem{};
	std::array<int, 4> feltAmount{};
	// the sense cell it lights (C2: its stimulus gene's sensory neuron, or
	// the full form's input) and how strongly; -1 none
	int feltSense = -1, feltSenseIntensity = 0;
};

// An action the world's creature scripts make available (event 16 + decision).
struct MindAction {
	int decision;
	bool needsObject; // the script acts on the attended object (_it_, appr, aim:)
};

// A lift ride another creature was seen to take (oldCreature::watchRide):
// from where it set off, the floor it was let off on, and the action on the
// lift that set it going (1 push, 2 pull, 3 stop)
struct SeenRide {
	float x = 0, fromY = 0, toY = 0;
	int decision = 0;
};

// A swim across deep water another creature was seen to make
// (oldCreature::watchSwim): where it went in from dry land, and where it
// climbed out (the middle of its body, as MindPerception x and y)
struct SeenSwim {
	float fromX = 0, fromY = 0, toX = 0, toY = 0;
};

// Flight (Flying.cpp): a way the engine finds it could fly from here: the
// floor it would land on and the share of all its strength it takes; a
// floor near enough to fly to; and a flight another creature was seen to
// make (where from and to, as MindPerception x and y)
struct FlightOffer {
	float landY = 0, effort = 0, distance = 0;
};
struct FlightPerch {
	int room = -1;
	float x = 0, floor = 0, distance = 0;
	bool practice = false; // a little way along its own floor: a baby's or beginner's flutter
	bool covered = false; // out of the weather
};
struct SeenFlight {
	float fromX = 0, fromY = 0, toX = 0, toY = 0;
};

// a water room a creature that breathes water could swim to, a place in it,
// and how far that is through the water (SkeletalCreature::swimmableRooms)
struct WaterRoomNear {
	int id = -1;
	float x = 0, y = 0, distance = 0;
};

// What a quirk would have it do (Quirks.h, QuirkWishes.cpp): use a thing or
// someone in sight (DO), go somewhere, keep away from somewhere, stay where it
// is, or put down what it carries; and tastes and dislikes, which add to or
// take from doing `decision` to a thing of `category`
struct QuirkWish {
	enum Kind { DO, GO, AWAY, STAY, PUT } kind = GO;
	std::string quirk;
	float want = 0;
	bool fear = false;
	AgentRef target;
	int category = -1, decision = 0;
	float x = 0, y = 0;
};
struct QuirkPull {
	int category = -1, decision = 0;
	float by = 0;
};

struct MindPerception {
	int creatureId = 0; // the creature agent's UNID, for logging
	std::string self; // its moniker (C2), or empty
	unsigned int tick = 0; // creature age in brain ticks
	lifestage stage = baby;
	bool asleep = false;
	bool dozing = false; // the body's own falling asleep (the reflex, event 69) is running
	bool dreaming = false;
	bool electrophile = false; // struck by lightning, drawn to machines for a while (Lightning.h)
	bool plantEater = false; // Frankenstein's creature: eats only plants (Lightning.h)
	float brainDaze = 0; // 0 clear .. 1 dazed: the brain short of energy (BrainOrgan.h)
	float brainLearning = 1; // how fast its brain learns (BrainOrgan.h: Capacity)
	float stressLearning = 1; // its stress's effect on learning, an inverted U (BrainOrgan.h)
	float brainSymptoms = 0; // 0 .. 1: its brain's age showing (BrainOrgan.h)
	float brainFearScale = 1; // how hard fear and pain strike it (BrainOrgan.h: Resilience)
	bool female = false;
	int genus = -1; // 0 norn, 1 grendel, 2 ettin, 3 geat (the genus gene)
	float machineMinder = 0; // how strong its gene is for minding machines (Nature.h; an ettin's usual 1)
	// the sky, and what it takes for a sign (HomeostatMind, "Rites"): how much
	// of each there is (0-1: rain, a storm, great heat, snow), whether it is
	// where it would know (out in it, or near enough to hear it), and how much
	// it makes of what goes with what (Nature.h, SIGN_SENSE; usual 1)
	std::array<float, 4> sky{};
	bool skySeen = false;
	bool handHere = false; // the hand is about, where it can see it
	bool unwell = false; // it is ill itself (Disease.h)
	float signSense = 0;
	float companySense = 0; // how much it heeds who is on its side and who is not (Nature.h; usual 1)
	unsigned int breedsWith = 0; // the kinds it may have young with, a bit each (Interbreeding.h)
	bool mayBreedWith(int kind) const { return kind >= 0 && kind <= 31 && (kind == genus || (breedsWith >> kind & 1u)); }
	// Sense of place (owner, 2026-11-13): the room the creature is in (by its
	// feet, as its senses use; -1 outside every room), that room's middle
	// and floor, its metaroom, and the rooms next to it through doorways the
	// creature fits through (side: 10 west, 11 east, -1 up, 1 down)
	int room = -1, metaroom = -1;
	float roomX = 0, roomFloor = 0;
	struct RoomNear {
		int id = -1;
		int side = 0;
		float x = 0, floor = 0; // its middle and floor
		bool water = false;
	};
	std::vector<RoomNear> roomsNear;
	// a fall of its own just ended (owner, 2026-11-13): how far, how much it
	// hurt (0-1), and where it stepped off (its middle and feet then)
	float fellHeight = 0, fellHurt = 0, fellFromX = 0, fellFromY = 0;
	// how many times its walking has been pushed back by a wall so far, and
	// the way it was going the last time (10 west, 11 east)
	unsigned int walledCount = 0;
	int walledDir = 0;
	std::array<unsigned char, 17> drives{}; // C2 has 17, C1 uses the first 16
	const unsigned char* chemicals = nullptr; // 256 levels, read-only
	std::vector<SeenAgent> visible; // at most one agent per category
	std::vector<StimulusEvent> stimuli; // received since the last mind tick
	bool actionFinished = true; // the creature's current action script has stopped
	const std::vector<MindAction>* actions = nullptr; // read from the world's scripts
	int currentAttention = -1; // category index, or -1
	int currentDecision = -1; // decision index, or -1
	float x = 0, y = 0; // the creature's centre, in world pixels
	// the world wraps east-west this many pixels around (C1/C2: the far west
	// edge joins the far east); 0 for none. Distances across the seam are
	// the short way round.
	float wrapWidth = 0;
	bool riding = false; // carried by a vehicle (a lift, a boat)
	// a friend nearby was just hurt by this creature (or none): who hurt it,
	// and the friend's moniker
	AgentRef defendFrom;
	std::string defendFor;
	// how hard it stands up for them (0: a friend, as usual; else a rule's
	// weight, phase 5: a servant guarding its master, a guardian the young):
	// more wanted, and less held back by its own fear of the foe
	float defendWeight = 0;
	// ... and a friend nearby has just hit this creature (or none): it may
	// join in (HomeostatMind, addJoin)
	AgentRef joinAgainst;
	std::string joinWith;
	float openKinds = 1; // how readily it takes to other kinds (Nature.h; usual 1)
	bool groups = false; // crowds, leaving, and hitting go by who the others are to it
	bool carried = false; // held by the hand (or another agent): not moving by itself
	int carryingCategory = -1; // the category of what this creature holds, or -1
	bool scriptMoved = false; // moved by a script in the last few ticks (a stream, a launcher): not by its own power
	bool inRoom = true; // inside the room map (false: inside the ground, about to be lifted out)
	bool breathesWater = false; // amphibious (its genome raises no suffocation under water)
	float dryness = 0; // an amphibian on land: 0 wet .. 1 dried out (Drying.h)
	std::vector<WaterRoomNear> waterRooms; // one that breathes water, swimming: the water rooms it could swim to
	bool seaHome = false; // breathes water by nature and air only on its land legs (an adult MerNorn): the water is its home
	float waterX = -1, waterY = -1; // drying: the next step of the trip back to the water (Drying::waterTripStep); -1 none
	float waterLiftX = -1, waterLiftToY = -1; // drying: that step's lift on this floor, and the stop's floor it rides to; -1 none
	// food smell (C2, World::tickFoodScent): in this room, and the strongest
	// through the doors on each side
	float scentHere = 0, scentWest = 0, scentEast = 0, scentUp = 0, scentDown = 0;
	// C2: urges from smelled scents (pheromones.txt; creatures/Pheromones.h):
	// follow a scent up its gradient or move away from it. drive >= 0: worth
	// relieving that drive by `weight`; -1: a fixed want of `weight`.
	struct ScentUrge {
		std::string scent;
		bool avoid = false;
		int drive = -1;
		float weight = 1.0f;
		bool tend = false; // its source (a baby, a child, the senile) is tickled and brought food or a toy
		// things of these categories are carried up the scent and put down
		// where it is at least dropAt (pheromones.txt "bring"; Kinds.h)
		std::vector<int> bring;
		float dropAt = 0.5f;
		bool anyKind = false; // tended whatever its kind ("tend any-kind")
		bool tendHurt = false; // the hurt are tended too (any-kind, or a healer's "heal")
		// "serve emitter" (phase 5): its master, by moniker ("" if the
		// scent's giver is not known), kept near ("follow") and brought food
		bool serving = false;
		std::string serve;
		bool serveFollow = false, serveBring = false;
		float here = 0, west = 0, east = 0, up = 0, down = 0;
	};
	std::vector<ScentUrge> scentUrges;
	// whom it imprinted on (phase 5, the "imprint" rule; Experiments::
	// imprintOf): a creature (moniker) or the hand, the rule's strength,
	// and where it is when in sight (the hand: within reach of its senses);
	// it keeps near, and follows its own scent when out of sight
	struct Companion {
		std::string who; // a moniker, or "hand"; "" none
		float weight = 0;
		bool seen = false;
		float x = 0, y = 0;
		// a need of its own (0-1) that only being near eases, weighed as
		// one of its drives: a genome's drive to keep near its young
		// (KinSenses.h); 0 for an imprint
		float need = 0;
	};
	Companion companion;
	// nursing (owner, 2026-12-19; creatures/Nursing.h). A baby's nurser: its
	// mother, or a father as a wet nurse when its mother is not around;
	// whether they feed it (else comfort only: a Kai baby at a nurser with no
	// milk for it), the sips they could give now (0: none ready), where they
	// are when in sight,
	// and whether it is in contact with them or nursing now. A nurser's baby
	// nursing at them now. A wet-nurse father's hungry motherless baby close
	// by (its hunger 0-1).
	struct Nurse {
		std::string who; // a moniker; "" none
		AgentRef agent;
		bool mother = false, feeds = false, seen = false, contact = false, nursing = false;
		bool sensed = false; // (out of sight, but where they are known: Nursing::seeksMilk)
		float x = 0, y = 0, milk = 0, hunger = 0;
	};
	Nurse nurse, nursingBaby, orphan;
	std::vector<QuirkWish> quirkWishes;
	std::vector<QuirkPull> quirkPulls;
	// signature scents (Pheromones::signatureIn) of the creatures the mind
	// asked for (CreatureMind::wantedSignatures), by moniker: here and through
	// the doorways each way
	struct SignatureSense {
		std::string who;
		float here = 0, west = 0, east = 0, up = 0, down = 0;
	};
	std::vector<SignatureSense> signatures;
	// inborn temperament (creatures/Temperament.h): a z-score for each of
	// boldness, curiosity, energy, sociability, temper, reactivity,
	// steadiness; 0 is average
	std::array<float, 7> temperament{};
	// the mind's own heritable settings (creatures/MindGenes.h): learning,
	// decisiveness, patience, wanderlust, then readiness to learn about
	// danger, food, water and company; z-scores, 0 average
	std::array<float, 8> mindGenes{};
	// the season (0 spring, 1 summer, 2 autumn, 3 winter) and how strongly
	// this creature follows it (SeasonalRhythm::strength: 1 average)
	int season = -1;
	// the part of the day (0 dawn, 1 morning, 2 midday, 3 dusk, 4 night)
	int timeOfDay = -1;
	float seasonalStrength = 1.0f;
	// water (C2 room type 2): whether the creature is in it, and which way the
	// nearest dry room lies through open doors (10 west, 11 east, -1 up,
	// 1 down, 0 none found) and how many rooms away
	bool inWater = false;
	bool falling = false; // in the air (fell or stepped off an edge)
	float breath = 1.0f; // breath left while under water (1 full, 0 none: suffocating)
	float spokenAway = 0; // breath it has just talked away under water, as a share of a full one
	bool waterWest = false, waterEast = false; // the room through the door on that side is water (or a fall lands in water)
	// swimming (Swimming.cpp): afloat or diving in deep water, and how well
	// it swims (0-1: its staying up, stroke and finding the way out, on
	// average) and dives
	bool swimming = false;
	float swimSkill = 0, diveSkill = 0;
	bool canSwim = true; // (Preferences' "Creatures can swim", or born to it: NewVerbs.h)
	int waterWay = 0; // told to swim: which way open water is, along this floor (-1 west, 1 east, 0 none near)
	// flight: in the air; whether it could set off now (it has the gene, is
	// old enough, awake, dry, rested, and there is no storm); the strength
	// it has left for it (0-1); whether it could fly to the floor under a
	// point, and how; floors to fly to
	bool flying = false, canFly = false;
	float flyEnergy = 0;
	std::function<bool(float x, float y, FlightOffer& offer)> flightWay;
	std::vector<FlightPerch> perches;
	std::vector<SeenFlight> seenFlights; // since the last tick
	// the weather, as a flier takes it (FlightWeather.h): how drawn it is to
	// fly for fun (1 as on any day); what flights in weather like this have
	// taught it (-1 to 1); how much it wants cover from a storm (0-1); how
	// far it can see to fly somewhere it does not know (px, in fog)
	float flyUrge = 1, flyMood = 0, flyCover = 0, flyReach = 1e9f;
	float dropWest = 0, dropEast = 0; // how far the floor drops stepping through that side (0: no drop)
	// a wall right ahead on that side: the foot is at the room's edge and no
	// doorway it fits through goes on at walking height (nor a drop)
	bool wallWest = false, wallEast = false;
	int dryWay = 0, dryRooms = 0;
	std::vector<InnateInstinct> newInstincts; // genome instincts expressed since the last tick
	// C2: the 32 situation senses of the genomes' sense lobe (C2 CAOS guide,
	// "Offsets into SENSE_LOBE": 0 patted, 1 slapped, 2 bumped, 3 near a wall,
	// 4 in a vehicle ... 10 it is approaching, 15 it is a creature, 16-18 it
	// is my sibling, parent, child, 19 a mate in sight ... 30 falling, 31
	// landed), 0-255, as set for the genome's emitters (oldCreature::
	// updateBrainCells). Instincts that name a sense wait for it.
	std::array<unsigned char, 32> senses{};
	// The hand's speech (owner, 2026-11-22: creatures "look at you and
	// answer"; known verbs are weighed): the verb and the thing it knows the
	// words for, -1 none, and mind ticks since (-1: nothing lately)
	int heardVerb = -1, heardNoun = -1, heardAge = -1;
	bool heardNamed = false;
	// imprinted on the hand as a baby (oldCreature::imprintedOnHand): what
	// the hand says weighs more
	bool imprinted = false;
	// the line answered a need it had just spoken of ("hungry", and the hand
	// says "then eat food"): that need (C2 drive number), so the verb and
	// noun are advice about it; -1 a plain suggestion, or nothing heard
	int answeredNeed = -1;
	// called to look at a thing (the hand that spoke or touched it, or what
	// it named): its category, and mind ticks since
	int calledCategory = -1, calledAge = -1;
	// the call was the hand's "look": a stronger pull to look at it
	bool calledToLook = false;
	// waved at (oldCreature::wavedAt): its attention is held on the hand
	// (category 1), over everything else; it chooses only among what it can
	// do with the hand, or without anything (walking, resting)
	bool attentionOnHand = false;
	// what it is held on: 1 the hand, or the category of what the hand
	// holds (oldCreature::waveFocus)
	int heldCategory = 1;
	// lift rides it watched others take since the last mind tick (learned
	// as its own rides are: HomeostatMind::learnRide)
	std::vector<SeenRide> seenRides;
	std::vector<SeenSwim> seenSwims; // swims across, seen since the last tick
	// the hand has just patted or slapped it
	bool handPat = false, handSlap = false;
	// the hand has just said "yes" (+) or "no" (-) to it, a word it knows:
	// praise or blame as a pat or slap, less strongly (0 none)
	float wordPraise = 0;
	// a teaching machine's hearings that moved on a word it did not know yet,
	// since the last tick, and that machine's category (-1 none): curiosity
	// about words still to learn there (a player, 2026-11-30: the young should
	// use the learning computer more by themselves, "slow to learn" or not)
	int wordHearings = 0, wordHearingsCategory = -1;
	// the chemicals this genome rewards and punishes learning with (those
	// its decision lobe's first two chemical slots take: 52 and 53 in the
	// game's genomes)
	int rewardChem = 52, punishChem = 53;
	// a custom genome's brain add-ons, as the mind's settings to multiply
	// (creatures/BrainProfiles.h); null or empty: none
	const std::vector<std::pair<std::string, float>>* brainSettings = nullptr;
};

// An action of the mind's worth remembering (dreams: creatures/Dreams.h):
// one that turned out far better or worse than doing nothing, or hurt
struct MindMoment {
	int category = -1, decision = 0;
	std::string who; // a particular creature (moniker), or empty
	float reward = 0; // how much easier its needs became on the whole
	std::array<float, 17> change{}; // each need's change, 0-1 scale
	bool surprise = false; // far better than it expected
	bool hurt = false; // pain or injury rose
};
// What one finished action on a kind of thing did to each need it touched
// (felt: told by the body, as a taste), for others to learn from: the hive
// mind (phase 6, creatures/Hive.h) passes it to the hive's other members.
struct MindLesson {
	int category = -1, decision = 0;
	std::array<float, 17> change{}; // each felt need's change, 0-1 scale
	std::array<bool, 17> felt{};
};
struct MindOutput {
	int attentionCategory = -1; // -1 = no change
	int decision = -1; // -1 = no change; otherwise run creature event 16 + decision
	int sleep = -1; // -1 = no change, 0 = wake, 1 = fall asleep
	float holdTongue = 0; // how surely it keeps quiet while holding its breath under water, 0-1
	bool resistSleep = false; // fights off the body's own falling asleep (event 69) for now
	int expression = -1; // -1 = no change; else facial expression slot 0-5 in the head sprites
	// An object whose use keeps doing nothing for the creature: for a while,
	// notice others of its kind first (the engine notices one object per
	// category; without this a creature in the airlock only ever saw the sea
	// door, never the land door that lets it out).
	AgentRef passOver;
	// A particular agent to attend to (one of the creatures in view), when
	// the mind chose an individual rather than a kind; else the engine picks
	// one of attentionCategory.
	AgentRef attentionAgent;
	// Something to say (a meaning, worded by the engine for the creature's
	// age: CreatureSpeech.h), or empty.
	std::string say;
	// What it is thinking, as pictures for a thought cloud (owner,
	// 2026-11-13; creatures/Thoughts.h): each a symbol's name ("hunger",
	// "heart", "arrow_w"...), "cat:N" for a picture of a thing of category
	// N, or "who:MONIKER" for a creature's face; empty: no new thought.
	// thoughtKey names the thought, so one long trip is not shown again
	// and again.
	std::vector<std::string> thought;
	std::string thoughtKey;
	// an action tried mostly for its novelty (curiosity) has just turned out
	// well (+1) or badly (-1), or 0: what shapes a young creature's
	// curiosity (Temperament.h, EXPERIENCE_EXPLORE)
	int noveltyOutcome = 0;
	// something new to it (a first visit to a room, a first sight of a kind
	// of thing) satisfies its curiosity: this much (chemical units) eases its
	// boredom and need for pleasure (C2: chemicals 45 and 36), or 0
	float curiositySatisfied = 0;
	// actions just ended that are worth remembering (its dreams replay them)
	std::vector<MindMoment> moments;
	// actions on things just ended, with what each felt need did (a hive's
	// members learn them: Hive.h)
	std::vector<MindLesson> lessons;
	// creatures in sight that did what it did for the weather at about the same
	// time (by moniker): it likes them the better for it (Relationships.h)
	std::vector<std::string> sharedRite;
	// things just done worth marking, each a plain name the engine knows
	// (Achievements.h): "do_as_told" (did what it was told), "sound_advice"
	// (advice taken turned out well), "shees_shelter" (went to the Shee
	// statue when troubled), "well_travelled" (remembers 25 places),
	// "special_delivery" (an ettin put an egg down at the incubator)
	std::vector<std::string> happened;
	// it is willing to go into deep water (swimming, phase 4): walking up to
	// something past the water's edge, it steps off into it, and in the
	// water it swims on the way it walks
	bool intoWater = false;
	// swimming across to there (world x), a crossing it knows: the engine
	// swims it on the way it walks though it sees no way out that side yet;
	// -1 none
	float swimToX = -1;
	// one that breathes water: swim to (diveX, diveY), under water
	bool dive = false;
	float diveX = 0, diveY = 0;
	// ... or come up: it is on its way to something out of the water
	bool surface = false;
	// fly to the floor under (flyX, flyY)
	bool fly = false;
	float flyX = 0, flyY = 0;
};

// What a mind holds, for the Mind Kit (openc2e addition, owner 2026-11-11):
// a snapshot drawn on request, in the mind's own terms but plain enough to
// show. Ages are in mind ticks (about 2.5 a second in C1/C2).
struct MindView {
	unsigned int tick = 0; // now
	std::array<float, 17> drives{}; // 0-1
	// how much each need matters to this mind (its temperament changes
	// some), and how a need's pull grows with its level: pull = weight x
	// level ^ pullPower
	std::array<float, 17> weight{};
	float pullPower = 1;
	float content = 0; // 0-1: how far from its worst its needs are
	float x = 0, y = 0; // where it is

	// the options it weighed at its last choice, best first
	struct Option {
		int category = -1; // -1: needs no object
		int decision = 0;
		std::string who; // a particular creature (moniker), or empty
		float want = 0; // how much it expects its needs to ease
		float novelty = 0; // the pull of the untried
		float words = 0; // of which: curiosity about words still to learn there
		float score = 0;
		std::array<float, 17> ease{}; // want, split among the needs it eases
		int tried = 0; // times it has done this to this kind of thing
		int pats = 0, slaps = 0; // the hand's, while it did
		bool chosen = false;
		bool food = false, forage = false, route = false, escape = false, scent = false, travel = false;
		// (scent: food smell, which is no urge)
		std::string place; // a trip from the sense of place ("mate:<moniker>", "favourite:<need>", "leave:<need>", "explore")
		std::string urge; // what it is for, when not for a need of its own ("follow:<scent>", "avoid:<scent>", "tend:<moniker>", "quirk:<key>"...)
		float told = 0; // the pull of the hand's word
		bool toldTo = false; // the hand told it to do this
		int side = -1; // for an act on a creature: outnumbered (0), even (1), backed (2)
		bool wary = false; // less inclined to hit: lately struck back by a group
	};
	std::vector<Option> options;
	// the hand's last order: the verb and the kind of thing named (-1: none),
	// the mind tick it was heard, and what came of it
	enum Told { TOLD_WAITING, TOLD_NO_INSTINCT, TOLD_CANNOT, TOLD_OUTWEIGHED, TOLD_OBEYED };
	int toldVerb = -1, toldNoun = -1;
	unsigned int toldAt = 0;
	Told toldHow = TOLD_WAITING;
	// the hand's last tickle or slap, and what it was doing: what it learns
	// the touch is for (late, 2026-12-31: "i'm trying to teach this grendel to
	// not hit norns but i'm not seeing anything about punishment")
	struct Touch {
		unsigned int tick = 0;
		bool pat = false, slap = false;
		bool doing = false; // false: it was between two things, and learns nothing
		int category = -1, decision = 0; // as in Outcome
		std::string who;
		bool travel = false;
	};
	Touch touch;
	unsigned int choseAt = 0; // when it last chose
	bool busy = false; // still doing what it chose

	// what it has learned: the expected change in each need from doing
	// something to a kind of thing (or to one creature, `who`)
	struct Lesson {
		int category = -1, decision = 0;
		std::string who;
		int count = 0;
		int pats = 0, slaps = 0; // the hand's, while it did this
		std::array<float, 17> delta{};
		float value = 0; // how much it eased its needs on the whole, -1..1
	};
	std::vector<Lesson> lessons;
	// and of acts on creatures of a kind, apart for when it was outnumbered
	// (side 0), even (1), and backed (2)
	struct Sided {
		int category = -1, decision = 0, side = 1, count = 0;
		float seen = 0; // of others doing it, in tries of its own
		std::array<float, 17> delta{};
	};
	std::vector<Sided> sided;
	// what it believes brings something about (it does not, as a rule): doing
	// `decision` to a thing of `category` (-1: by itself) makes `happening`
	// come, or go (0 rain, 1 a storm, 2 great heat, 3 snow, 4 night, 5 the
	// hand, 6 food, 7 a friend, 8 an enemy; its own 9 illness, 10 pain, 11
	// fright, 12 loneliness)
	struct Belief {
		int happening = 0;
		bool comes = false;
		int category = -1, decision = 0;
		float strength = 0; // 0-1
		int tries = 0, worked = 0; // and how often it then happened
		float seen = 0; // of others doing it, in tries of its own
		bool doubting = false; // leaves it out this time, to see
	};
	std::vector<Belief> beliefs;

	// what it remembers of the world
	struct Spot {
		float x = 0, y = 0, w = 0, h = 0;
		unsigned int last = 0; // last there (0: not known)
	};
	std::vector<Spot> visited;
	struct Food {
		float x = 0, y = 0, confidence = 0;
		int meals = 0;
		unsigned int last = 0;
	};
	std::vector<Food> food;
	struct Ride {
		float x = 0, fromY = 0, toY = 0;
		int uses = 0;
	};
	std::vector<Ride> rides;
	// sense of place: the rooms it remembers (visits 0: only seen next door)
	struct PlaceMemory {
		int room = -1;
		float x = 0, floor = 0; // the room's middle and floor
		int visits = 0;
		unsigned int last = 0;
		float ticks = 0; // time spent there
		bool felt = false; // long enough there to know how it feels
		std::array<float, 17> feel{}; // each need's change over a stay, against the usual (+ worse)
		bool avoided = false;
		std::vector<int> goodFor; // needs it goes there for
		std::vector<std::pair<int, int>> things; // category, sightings
		std::vector<std::pair<std::string, int>> met; // moniker, meetings
		bool here = false;
	};
	std::vector<PlaceMemory> places;
	std::vector<std::pair<std::string, float>> longing; // creatures it longs to find again, 0-1
	// deep water (swimming, phase 4): how it feels about it from its swims
	// (-1 dreads it .. 1 at home), its ease there (0-1, with how well it
	// swims), whether that is enough to go in by choice, and swims counted
	float waterFeel = 0, waterEase = 0;
	bool swimsByChoice = false;
	int swims = 0;
	float holdTongue = 0; // how surely it has learned to keep quiet under water, 0-1
	int crossings = 0; // ways across deep water it knows
	int flightWays = 0, flights = 0; // flights it knows, and has made

	// how its last few choices turned out, oldest first: what it did, how
	// long it took, why it stopped and what happened to its needs
	struct Outcome {
		unsigned int tick = 0; // when it ended
		int category = -1, decision = 0;
		std::string who; // a particular creature (moniker), or empty
		bool travel = false; // going to find a kind of thing (category)
		unsigned int ticks = 0; // how long it lasted
		// "finished", "time", "stalled", "object gone", or the name of a
		// need that grew urgent enough to cut it short
		std::string why;
		float reward = 0; // how much easier its needs became on the whole
		std::array<float, 17> change{}; // each need's change, 0-1 scale
		int pats = 0, slaps = 0; // the hand's, meanwhile
	};
	std::vector<Outcome> outcomes;

	// how content it has been lately, and its strongest need then
	struct Moment {
		unsigned int tick = 0;
		float content = 0;
		int strongest = -1;
		float strength = 0;
	};
	std::vector<Moment> mood;
};

class CreatureMind {
  public:
	virtual ~CreatureMind() = default;
	virtual std::string name() const = 0;
	virtual void born(const MindPerception&) {}
	virtual MindOutput tick(const MindPerception&) = 0;
	virtual void died(const MindPerception&) {}
	virtual std::string debugState() const { return {}; }
	// a snapshot for the Mind Kit; false if this mind has none
	virtual bool view(MindView&) const { return false; }
	// what it believes brings something about, strongest first (all of a view's, cheaply)
	virtual std::vector<MindView::Belief> beliefs() const { return {}; }
	// how content it is now, 0-1 (the Mind Kit's measure), or -1 if this
	// mind has none; cheap enough to ask every tick (the music follows it)
	virtual float contentment() const { return -1; }
	// how many places it knows (BrainOrgan: new ones add to its Reserve), or -1
	virtual int placesKnown() const { return -1; }
	// how well it knows a kind of thing, 0-1, from its own record of it (used
	// often, with good outcomes, and not hurt doing it: creatures/Comfort.h),
	// and how many times it has used it (tries); 0 for a mind with no records
	virtual float familiarity(int category, int* tries = nullptr) const {
		if (tries)
			*tries = 0;
		(void)category;
		return 0.0f;
	}
	// World saving: the mind's learned state as text, and restoring it.
	virtual std::string saveState() const { return {}; }
	virtual void loadState(const std::string&) {}
	// what it expects doing `decision` to a thing of `category` to do to
	// need `drive` (its expected change, 0-1 scale: below 0 eases), tried or
	// only told of; NAN if it has no such expectation (developer aids:
	// OPENC2E_TEST_THEN)
	virtual float expectedChange(int /*category*/, int /*decision*/, int /*drive*/) const { return std::nanf(""); }
	// creatures (monikers) whose own scent it wants to smell next tick
	virtual std::vector<std::string> wantedSignatures() const { return {}; }
	// a dream of an action that went well (creatures/Dreams.h): what it
	// expects doing `decision` to a thing of `category` to do moves a little
	// toward what it did then (each need's change, 0-1 scale), by `strength`
	virtual void rehearse(int /*category*/, int /*decision*/, const std::array<float, 17>& /*change*/, float /*strength*/) {}
	// a lesson of another member of its hive (phase 6, Hive.h), rehearsed
	// as if it were its own at a share (`strength`, 0-1: the hive's reach
	// and weight): what it expects doing that to that kind of thing to do
	// moves toward what the other felt, tried or not; never counted as a try
	virtual void hiveLearn(const MindLesson& /*lesson*/, float /*strength*/) {}
};

// Returns nullptr for an empty or unknown name.
std::unique_ptr<CreatureMind> createCreatureMind(const std::string& name);

// The names createCreatureMind() accepts, for --help and error messages.
std::string availableCreatureMinds();
