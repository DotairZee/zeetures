/*
 *  HomeostatMind.cpp
 *  openc2e
 *
 *  Mind model v0 ("homeostat"): an original creature mind built from
 *  published research on motivation and learning. See mind-model-v0.md in
 *  the project notes for the design and references.
 *
 *  1. Drive and reward: overall drive D combines the body's 17 drives
 *     nonlinearly (severe needs dominate); an action's reward is the drop
 *     in D it produced (homeostatic reinforcement learning).
 *  2. Expectations: per (object category, action), the expected change in
 *     each drive, learned with the delta rule after every action.
 *  3. Wanting and choice: predicted drop in D given current needs, plus a
 *     curiosity bonus, minus a distance cost; softmax choice whose
 *     temperature falls as arousal rises; a commitment bonus for the
 *     current choice.
 *  4. Habituation: categories whose interactions change nothing lose
 *     attention, recovering over time.
 *  5. Affect: valence (running average of reward) and arousal (D) shape
 *     exploration.
 *  6. Instincts: weak innate expectations, overwritten by experience.
 *  7. Facial expression: chosen from affect (Anger, distress, recent mood,
 *     longer-term valence, overall drive).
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

#include "Comfort.h"
#include "CreatureMind.h"
#include "Language.h"
#include "Relationships.h"
#include "common/devenv.h"
#include "Temperament.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fmt/core.h>
#include <deque>
#include <map>
#include <numeric>
#include <queue>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

// The mind's running commentary: every creature's choices, outcomes, stimuli
// and what it learns, about six lines a decision (70 MB an hour in a world of
// a hundred). Off for players; OPENC2E_MIND_LOG=1 prints it (developer aid;
// the WATCH_ switches still print their own lines). The arguments are not
// worked out when it is off.
bool mindLogOn() {
	static const bool on = getenv("OPENC2E_MIND_LOG") != nullptr;
	return on;
}
#define MIND_LOG(...) \
	do { \
		if (mindLogOn()) \
			fmt::print(__VA_ARGS__); \
	} while (0)

constexpr int NUM_DRIVES = 17;

// Labels for log lines only (the order of drives in the owner's
// allchemicals.str, chemicals 1-17).
const char* const DRIVE_NAMES[NUM_DRIVES] = {
	"Pain", "Pleasure", "Hunger", "Cold", "Hot", "Tired", "Sleepy", "Lonely",
	"Crowded", "Fear", "Bored", "Anger", "Sex", "Injury", "Suffocate", "Thirst", "Stress"};
enum Drive { PAIN = 0,
	PLEASURE,
	HUNGER,
	COLD,
	HOT,
	TIRED,
	SLEEPY,
	LONELY,
	CROWDED,
	FEAR,
	BORED,
	ANGER,
	SEX,
	INJURY,
	SUFFOCATE,
	THIRST,
	STRESS };

// Action labels for log lines only, as read from the owner's world scripts.
std::string actionName(int decision) {
	switch (decision) {
		case 0: return "idle";
		case 1: return "activate1";
		case 2: return "activate2";
		case 3: return "deactivate";
		case 4: return "approach";
		case 6: return "pickup";
		case 7: return "drop";
		case 8: return "express";
		case 10: return "travel-a";
		case 11: return "travel-b";
		case 12: return "eat";
		case 13: return "hit";
		case 25: return "sleep";
		case 26: return "walk-a";
		case 27: return "walk-b";
		default: return fmt::format("action{}", decision);
	}
}

// Watching others (owner, 2026-11-20): each creature posts what it has just
// done here; every mind reads what was posted since its last tick and takes
// in what came from creatures it can see (watchOthers). Not saved: what was
// learned from it is.
struct Demo {
	enum Kind { OUTCOME, MEAL, HURT, FALL, PAID_BACK, RITE } kind = OUTCOME; // (RITE: something it did, perhaps to bring something about)
	unsigned long seq = 0;
	std::string who; // the one seen
	int category = -1, decision = -1; // OUTCOME, MEAL: what it acted on, and how
	std::array<float, NUM_DRIVES> delta{}; // OUTCOME: what it got; HURT: the change over `ticks`
	std::array<bool, NUM_DRIVES> felt{};
	float x = 0, y = 0; // where (MEAL: the place; FALL: where it stepped off)
	int room = -1, metaroom = -1; // HURT
	float roomX = 0, roomFloor = 0, ticks = 0;
	bool water = false;
	int dir = 0; // FALL
	float hurt = 0;
	int side = -1; // OUTCOME of an act on a creature, PAID_BACK for a hit: how the numbers were (sideOf)
};
struct DemoBoard {
	std::deque<Demo> demos;
	unsigned long seq = 0;
	void post(Demo d) {
		d.seq = ++seq;
		demos.push_back(std::move(d));
		while (demos.size() > 2048)
			demos.pop_front();
	}
};
DemoBoard& demoBoard() {
	static DemoBoard b;
	return b;
}
bool watchingOff() {
	static const bool off = devenv("OPENC2E_NO_WATCHING") != nullptr; // (to compare)
	return off;
}

// Every tunable number in one place, so they can become genes later.
struct Params {
	float driveExpN = 3.0f; // D = (sum w_i d_i^n)^(1/m), n > m
	float driveExpM = 2.0f;
	std::array<float, NUM_DRIVES> weights;
	float learningRate = 0.3f; // delta rule
	float individualPrior = 3.0f; // dealings with an individual before its own record counts half
	float retreatFear = 0.3f; // a creature feared this much, close by, is backed away from
	// Crowded this much (0-1), with this many others within crowdRadius px:
	// it walks off toward the emptier side, expecting Crowded to fall by
	// crowdRelief of itself
	float crowdLeaveAt = 0.5f, crowdRadius = 250.0f, crowdRelief = 0.5f;
	int crowdCount = 4;
	// Crowd sense: whatever would leave it among crowdCount or more others
	// (walking up to a creature in a crowd, acting on a thing in one, walking
	// toward one within crowdAhead px, or staying put in one) is expected to
	// raise Crowded by up to crowdJoin, less the more a survival need presses.
	// 0 turns it off.
	float crowdJoin = 1.0f, crowdAhead = 600.0f;
	// Temperament's signature behaviours (owner, 2026-11-11: traits must show),
	// each per unit of the trait's z-score: the bold drawn to strangers and the
	// shy put off (scaled by how strange), the shy backing away from strangers
	// close by, the sociable going toward company (more toward the liked), the
	// hot-tempered hitting sooner (more when angry), the energetic pacing about
	// and the placid settling when nothing presses.
	float strangerBias = 0.02f, shyRetreat = 0.015f, socialFollow = 0.012f, temperHit = 0.03f, energyPace = 0.006f;
	// struck by lightning, drawn to machines for a while (Lightning.h): pushing
	// or pulling anything electric (buttons, dispensers, lifts, computers,
	// media boxes, the incubator, teleporters, machines) pulls this much more
	float electrophilePull = 0.12f;
	float ettinMachinePull = 0.08f; // ettins and machines (Kinds.h)
	float wonOverAffinity = 0.4f; // a grendel this fond of a norn does not hit it
	int hitDecision = 13;
	// temperament (reactivity): outcomes worse than expected are learned at
	// this share of the rate, better ones at this share
	float worseLearning = 1.0f, betterLearning = 1.0f;
	// temperament and learning (Temperament.h, LearningChannel; owner,
	// 2026-11-27), each 1 for an average creature: its first tries at a kind
	// of thing (fading to 1 over about newThingsTries tries), all its own
	// doing, a fear proved wrong, relearning what it knew well (after
	// reversalAfter tries), what a slap teaches, and what hitting gets it
	float newThingsLearning = 1.0f, ownLearning = 1.0f, fearFadeLearning = 1.0f, reversalLearning = 1.0f;
	float slapLearning = 1.0f, fightLearning = 1.0f, placeLearning = 1.0f;
	float newThingsTries = 3.0f;
	int reversalAfter = 6;
	// readiness to learn about each need (MindGenes.h: danger, food, water,
	// company), times the learning rate for changes in that drive
	std::array<float, 17> driveLearning{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
	// Watching others (owner, 2026-11-20: learning from parents; "family
	// most", "young most", "about a third"): what another creature in sight
	// was seen to get from a thing, where it ate, where it was hurt and what
	// drop hurt it are learned as from its own doing, at this share
	float watchShare = 1.0f / 3.0f;
	float watchStranger = 0.35f; // one not of its family: this share of kin
	std::array<float, 7> watchStage{1.0f, 1.0f, 0.8f, 0.6f, 0.45f, 0.35f, 0.25f}; // by the watcher's life stage
	// The hivemind (phase 6, Hive.h): another member's finished action is
	// learned as from its own doing at this share (times the hive's reach
	// and weight), unseen, whatever its age: as if it had done it itself
	// (at a half, members' expectations of a food they never ate moved no
	// more than those of norns in a world without a hive, who see others
	// eat it: 6 runs, 2026-12-11)
	float hiveShare = 1.0f;
	// pain, injury, fear and suffocation risen this much over watchHurtTicks
	// in one room: others in sight see it hurt there
	float watchHurtMin = 0.04f;
	float watchHurtTicks = 10.0f;
	// naming: a child or older that has just used a thing says its name now
	// and then, and often when a young one of its family (a baby or child)
	// is in sight (CreatureSpeech "name:C"; hearers learn the word)
	float nameChance = 0.08f, nameTeachChance = 0.5f;
	unsigned int nameGap = 150, nameFresh = 25;
	// Felt effects: stimuli tell the body directly what an interaction did
	// (C2 chemicals 18-34 raise drive 1-17, 35-51 lower it), like a taste.
	// A drive an action's stimuli touched is learned from what was felt; the
	// others from the change observed beyond drift, more slowly, since that
	// mixes in whatever else was going on.
	int driveIncreaseChem = 18, driveDecreaseChem = 35;
	float unfeltLearningShare = 0.25f;
	float curiosity = 0.02f; // novelty bonus scale
	// Curiosity by learning progress (owner, 2026-11-16, from the citations
	// pass: Kidd & Hayden 2015; Gottlieb & Oudeyer 2018; Oudeyer, Gottlieb &
	// Lopes 2016). For its first firstTries tries a thing is worth trying
	// for being little known (curiosity / sqrt(1 + tries), as before);
	// after that, for how fast the creature is still learning about it:
	// the gap between its recent and longer-run prediction errors, an error
	// change of lpScale worth full curiosity, at most lpMax times. What is
	// fully known, and what is too random to learn, lose their pull; what
	// starts to surprise again regains it. OPENC2E_COUNT_CURIOSITY: rarity
	// alone, as before (for comparison).
	int firstTries = 3;
	float lpScale = 0.05f, lpMax = 1.5f;
	float boredomCuriosityGain = 2.0f; // Boredom raises curiosity
	float temperature = 0.015f; // softmax base temperature
	float arousalFocus = 2.0f; // high D lowers temperature
	float commitment = 0.01f; // bonus for repeating the current choice
	// Keeping a way on a food walk (2026-12-17): a frog at the top of the
	// x 2397 lift went west on its food map (a remembered place), then east
	// on the food smell, eight times over in 300 ticks, each 12-tick walk
	// weighed afresh and the two a few hundredths apart. A walk the other
	// way for food (a remembered place, a smell, a search) costs
	// turnBackCost for turnBackTicks after the last such walk; a planned
	// route neither pays it nor sets it (it may have to double back to a
	// lift), nor does a walk once the way it was going is blocked.
	float turnBackCost = 0.05f;
	unsigned int turnBackTicks = 36;
	float distanceCost = 0.00002f; // per pixel to the object
	int maxEpisodeTicks = 12; // looping actions are evaluated this often
	// Sleep: the world's sleep script keeps the creature asleep and resting
	// until it is rested, then wakes it. The mind lets it run, and wakes the
	// creature early only when another need rises sharply while it sleeps.
	int sleepDecision = 25;
	int maxSleepTicks = 3000;
	float wakeRise = 0.25f; // another drive has risen this much since falling asleep...
	float wakeLevel = 0.6f; // ...and is at least this high
	int noSleepAfterWaking = 100; // ticks before sleeping again after an urgent waking
	// The world's sleep script can refuse: C2's lets a creature sleep only
	// while its Tiredness is above 48, and a rested creature in the dark is
	// very sleepy all the same (grendels: walking tires them only once old).
	// A sleep that ends within this many ticks without the creature ever
	// falling asleep was refused; sleep is not offered again for a while.
	int refusedSleepTicks = 5;
	int noSleepAfterRefusal = 300;
	// Woken by cold or heat: the place is the trouble, not sleeping. Do not
	// sleep again near there for a while (so the creature sleeps somewhere
	// else), and do not learn that sleeping itself chills or overheats (a
	// creature woken by the cold at the west edge came to rank sleep so low
	// that it never slept again and ran out of energy)
	float badSleepNear = 300.0f;
	float poisonPain = 1.0f; // felt Pain per unit of poison taken in (see the stimulus loop)
	unsigned int badSleepTicks = 1200;
	// Hunger keeps a creature awake (starved animals sleep far less and
	// forage instead; fruit flies and rats both show it): at hunger
	// starveAwake or more, sleep is not chosen unless sleepiness or
	// tiredness has reached exhausted. (A starving norn slept 300 s at a
	// time: the sleep script's stimuli felt restful, its drives never fell,
	// and it never went looking for food.)
	float starveAwake = 0.85f, exhausted = 0.97f;
	// Eat before bed (owner, 2026-11-22: no cycle of being woken by hunger
	// before a full sleep; "creatures should aim to avoid sleep until they
	// have enough food"). A copy of the owner's world: of 49 sleeps hunger
	// cut short, the sleeper had gone to bed at hunger 76% (the median) and
	// was woken at 85%, while a whole sleep raises hunger only about 3%. So a
	// sleepy creature at bedtimeHunger or more does not sleep, nor drop off
	// where it stands, until it has eaten, unless exhausted; and once asleep,
	// hunger wakes it only when its sleepiness is down to sleepFirst, or it
	// is truly starving (starvingWake).
	float bedtimeHunger = 0.6f, sleepFirst = 0.15f, starvingWake = 0.95f;
	int maxObjectEpisodeTicks = 150; // actions on an object (walk there, then act): at most this long
	int stallTicks = 25; // ...and given up if not getting closer for this long
	float habituationRate = 0.7f; // multiplier after an uneventful interaction
	float habituationRecovery = 0.01f; // per tick, back toward 1
	float eventfulThreshold = 0.02f; // total |drive change| that counts as eventful
	float valenceRate = 0.1f; // running average of reward
	float driftRate = 0.1f; // running average of passive drive change per tick
	size_t choiceSetSize = 5; // softmax over the top few candidates only

	// Genome instincts (gene-translation.md): an instinct is an innate
	// expectation. At full strength it predicts this much change in its drive,
	// and counts as this many remembered experiences (resilience): learning
	// starts slow and speeds up as real experience outweighs it.
	float instinctDriveChange = 0.25f;
	float legacyInstinctResilience = 12.0f; // legacy genes have one number; scaled by strength squared
	float anyObjectInstinctWeight = 1.5f; // an instinct naming no object is a weak hunch about objects in general
	// Instincts that name no drive ("seeing a cliff edge: back away", "in a
	// vehicle: rest", "seeing a bad plant: don't eat it") are inborn nudges:
	// at full strength they add this much to an action's score while their
	// situation holds. Each counts as legacyInstinctResilience x strength^2
	// remembered tries; every try in that situation is judged by the
	// approval felt (the genome's reward chemical rising, its punishment
	// chemical falling; decision 1 of 2026-11-07), so a nudge that brings no
	// approval fades as experience outweighs it, and one that does holds.
	float innateNudge = 0.12f;
	// Spoken to by the hand (owner, 2026-11-22: creatures look at you and
	// answer; known verbs are "suggestions its mind weighs"). Called, it
	// looks round at what it was called to (decision 0, watch it) for about
	// callTicks; a heard verb it knows adds to its action's score through the
	// genome's own obedience instincts (hearing a verb: do it, rewarded),
	// fading over heardTicks, more to the good-tempered and sociable. Praise
	// (a pat) or a slap within praiseTicks of doing as it was told is what
	// that instinct is judged by, as the nudges above: unpraised, obeying
	// fades; slapped for not listening, it listens better next time.
	float callPull = 0.25f;
	float lookPull = 0.75f; // the hand's "look": the call pulls this much instead
	int callTicks = 8; // mind ticks, about 3 s
	// "look", or a thing it is told the word for while watching it (and a
	// baby, spoken to, keeps watching what it was): its eyes held there
	// about 12 s rather than 3 (owner, 2026-12-04, from a playtester's
	// "just stay focused so I can use ctrl+S"), at full pull for most of
	// it, unless a need this strong (pain, fear, hunger...) pulls it away
	int lookTicks = 30;
	float lookBreak = 0.6f; // (pain, fear, or no breath)
	float lookBreakSlow = 0.9f; // (hunger and the rest, which can wait 12 s: at 0.6, most of a day's creatures looked for 3 s; Caitlin, 2026-12-27)
	// (0.15 until 2026-12-30: everyday wants had grown past it, and creatures
	// did as told 1 time in 5, the grown 1 in 14; a playtester)
	float obey = 0.3f;
	float toldReluctance = 0.4f; // of its own dislike of what it is told to do, how much still counts (all of it, where it expects pain or fear)
	float toldFloor = 0.5f; // never slapped for it, obeying fades no further than this share of its inborn strength
	// imprinted on the hand as a baby (MindPerception::imprinted): what the
	// hand says and calls it to weighs this much more, for life (Caitlin,
	// 2026-12-04: "far more suggestible", as a young animal to a parent)
	float imprintObey = 1.75f;
	int heardTicks = 24; // about 10 s
	// a new order it knows ends what it is doing, as a call does, so it is
	// weighed while still fresh (0: only once it next chooses)
	float toldInterrupts = 1.0f;
	// "stay" (verb 0; Caitlin, 2026-12-14: in the word list but never
	// taught, and meaning nothing): stand still where it is, watching what
	// it watches (C2's quiescent action, decision 0), for about 16 s at
	// full pull for most of it, done over and over rather than once. No
	// genome has an instinct for it, so each creature has one as strong
	// as its own obedience to the other verbs (applyInstinct), praised and
	// slapped as they are; one with no obedience instincts ignores it.
	int stayTicks = 40;
	float stayObey = 1.0f; // its pull, against obey's
	// "fly" and "swim" (verbs 14 and 15; owner, 2026-12-23: NewVerbs.h): as
	// "stay", each creature has them as strongly as its obedience to the
	// other verbs. Told to fly, one that can sets off: to the thing named,
	// or the hand, or a perch near by. Told to swim, it goes to water near
	// by and in, and swims about for the rest of about 24 s; a novice goes
	// too (it floats, if badly, and so it learns), but not one that has come
	// to dread the water (swimDread), nor the tired (addTold).
	int swimTicks = 60;
	float toldPull = 1.0f, swimDread = -0.4f;
	int praiseTicks = 30;
	// A tickle or a slap this soon after it did something to a thing or a
	// creature is for that, not for what it has only just begun (mind ticks,
	// 0.4 s each; the shorter when it has begun on another thing). A hit is
	// over in 0.8 s, before any hand can answer it, and the slap was learned
	// as part of the walk that followed: 51 hits, and none remembered as
	// painful (late, 2026-12-31: "i'm trying to teach this grendel to not
	// hit norns"). Swift praise and blame, credited to the act before them:
	// as praiseTicks is for obeying.
	int touchLateTicks = 8, touchLateBusyTicks = 4;
	// Answers (a stream, 2026-11-30: a creature says "hungry", the player
	// "then eat food"): a line from the hand that answers a need it has just
	// spoken of is advice about that need. It is learned as something seen
	// in another creature's example is (watchShare, so its readiness to learn
	// by watching, and its life stage's watchStage), scaled by its trust in
	// the hand (handTrust): an expectation that the action eases that need,
	// toward easing it by adviceRelief (at most the need's level), never
	// counted as a try, and provisional: doing it then confirms or corrects
	// it like any other experience, and tried and found wrong, what the
	// advice added is taken back, so bad advice is unlearned at the first
	// try (OPENC2E_TEST_THEN measures it). The suggestion also weighs
	// answerWeight times a plain one. Taken up within adviceTicks, it was
	// followed; whether the need then eased is what its trust follows.
	float adviceRelief = 0.3f;
	float answerWeight = 1.5f;
	int adviceTicks = 60; // mind ticks, about 25 s
	// What advice added and the creature has not tried fades: halved every
	// adviceHalfLife mind ticks (750, about 5 minutes). Long enough to last
	// until the need comes round again and it can try it (a fed norn is
	// hungry again within minutes), short enough that a hint never tested
	// does not harden into a belief; tried, it is learned as anything else.
	float adviceHalfLife = 750.0f;
	// It shows it understood: taking the advice up, a child or adolescent
	// says the plan to itself (its private speech, "self"); when the need
	// then eases, it says so ("yum", or "yes" and what eased it). Advice
	// followed that eased the need is praise for listening, listenPraise
	// (a "yes" is 0.5, a pat 1) to the instinct to do as it is told.
	float listenPraise = 0.5f;
	int ackTicks = 10; // mind ticks (4 s) to say it in
	float approvalScale = 32.0f; // a change of this much reward minus punishment chemical is full approval
	unsigned char senseOn = 64; // a sense cell at least this lit counts as the situation holding

	// Seeking: when something wanted is out of sight, head for where it was
	// last seen (a first sense of place).
	float seekDiscount = 0.6f; // remembered relief counts for this share of seen relief
	float seekDistanceCost = 0.00015f; // per pixel to walk: something wanted 1000 px away loses 0.15
	float seekMinWant = 0.01f;
	float seekMaxHeight = 200.0f; // walking west/east cannot change floors
	float seekArrived = 40.0f; // closer than this and still not seen: forget the place

	// Changing floors (a first cognitive map). Innate: lifts (C2 category 27,
	// "lifts and up/down movers") and call buttons (2) are for changing floors;
	// which action goes which way is learned from rides, as links.
	int liftCategory = 27, buttonCategory = 2;

	// Edible scent (perceived): smelling nourishing makes eating expected to
	// relieve hunger, up to this much at full scent, weighted as this many
	// remembered experiences; no food smell removes the vague hope of a hunch.
	int eatDecision = 12;
	float scentHungerRelief = 0.4f;
	float scentWeight = 6.0f;

	// Following food smell through the rooms (World::tickFoodScent): when no
	// reachable food is in view, walk or ride toward stronger smell. Valued
	// as this share of the relief eating smelled food is expected to bring.
	float scentFollowShare = 0.5f;
	// Amphibians drying out (Drying.h; Caitlin's idea, 2026-12-15): following
	// the water's scent is worth this times its dryness squared on top, as a
	// drowning creature's escape is worth more than its want of air alone,
	// so a frog half dry heads for the water and one nearly dried out drops
	// almost anything for it
	std::string dryingScent = "water";
	float dryingUrgency = 0.5f;
	// and a planned trip to the water (addDryingTrip), from this dryness,
	// worth dryingTripWant times its dryness squared: the scent alone is too
	// faint far from the water to lead a frog back in time (a game day's
	// test, 2026-12-15: 22 of 42 frogs died of it)
	float dryingTripFrom = 0.35f;
	float dryingTripWant = 0.9f;
	// one whose home is the water (an adult MerNorn) goes back to it when
	// nothing calls for it on land, from this dryness (about two minutes),
	// wanting it at least this much
	float homeTripFrom = 0.02f;
	float homeTripWant = 0.04f;
	float dryingAwake = 0.5f; // (dryingAwake)
	float scentStronger = 1.1f; // a side must smell this much stronger than here
	float scentFloorStep = 300.0f; // how far up or down a floor change aims
	// Scents with behaviour rules (pheromones.txt): an urge tied to a drive
	// is worth relieving that drive by this much times the rule's weight
	// (then scaled like food smell, scentFollowShare); one with no drive is
	// worth its weight times this.
	float pheromoneRelief = 0.4f;
	// Tending (owner, 2026-11-15; pheromones.txt "... follow for lonely 1
	// tend"): a grown creature drawn by a care scent, with one who gives it
	// off (its own kind: a baby, a child, the senile) in sight, tickles it
	// (activate 1 on it) and brings it food or a toy: picks one up nearby,
	// walks it over and drops it beside them. Weighed as the scent's drive
	// (loneliness, the owner's choice). The same one is not tickled again
	// for tendAgain ticks, nor brought anything for bringAgain.
	float tendSee = 350.0f; // a tendee this near (in sight, reachable) is gone to
	float tendShare = 1.0f; // the tickle: this share of the urge's worth
	float bringShare = 0.9f; // picking up, carrying over and dropping: this share
	float bringSearch = 250.0f; // food or a toy this near is picked up to bring
	float bringDropNear = 60.0f; // dropped when this near (centres, x)
	unsigned int tendAgain = 900, bringAgain = 1800, bringFailWait = 600;
	// sharing with friends (addShare): only when its own hunger is at most
	// shareFed, for a friend (affinity at least shareFriend) whose hunger is
	// at least shareHungry; worth shareWant x (0.5 + affinity) x its hunger
	float shareFed = 0.35f, shareFriend = 0.4f, shareHungry = 0.6f, shareWant = 0.12f;
	// defending a friend (addDefend): worth defendWant, less as its own most
	// pressing need grows
	float defendWant = 0.10f;
	// Sides (the owner's go-ahead, 2027-01-01, from a player's idea: "how a
	// creature behaves would be influenced ... by the social dynamics of those
	// around it"): what comes of an act on another creature is remembered
	// apart for when it is outnumbered, even, and backed (sideOf). Each record
	// counts half after sidePrior such acts, times its gene (companySense), at
	// most sideMost. Nothing is known from birth: a lone one learns to leave a
	// guarded creature be only if the others do stand up for it. On its side:
	// those it likes this much (sideFond) within sideRadius px of it; on the
	// other's: the rest of the other's own kind within as much of the other.
	float sidePrior = 2.0f, sideMost = 0.9f, sideFond = 0.25f, sideRadius = 250.0f;
	// Struck back while outnumbered, it is less inclined to hit anyone while
	// outnumbered for a while (the owner, 2027-01-01: "try a few ideas, and
	// let's go with the least overbearing"): beside a full Anger the small
	// pain of a blow weighs next to nothing, so it hit the group again at
	// once. Tried against remembering a fright, counting heads, and stepping
	// away too: a lone grendel hit four friends 26% less often (14 to 36),
	// and they struck it as often as before.
	// Groups (the owner, 2027-01-01): the crowd round it counted by who they
	// are (Relationships, whatIs); and one it dislikes close by: the angry and
	// reactive hit, the less sociable and the steady leave, the sociable and
	// curious try to make it up, or to get to know a stranger ("decisions to
	// hit or leave should interact with temperament"). About even for a
	// middling creature, so that there is no more hitting in all.
	float foeNear = 250.0f, foeLeave = 0.03f, foeHit = 0.03f, makeFriends = 0.02f;
	// with friends by it: bolder toward one who has none ("loners finding
	// themselves picked on more may be a reality that is worth allowing");
	// and joining in when a friend hits somebody (addJoin), less than it
	// would defend one
	float gangHit = 0.02f, joinWant = 0.06f;
	float sideWary = 0.25f; // at its height, off the worth of hitting (about 0.15)
	float waryHalf = 120.0f; // mind ticks for it to halve (48 s)
	// Rites (owner, 2027-01-01: "superstitious/religious behavior might emerge,
	// which would be wild"; "not something you are explicitly building, but ...
	// underlying mechanics for that *could* lead to this kind of thing").
	// Nothing here says what weather is good, for whom, or what brings it: a
	// creature feels how its body was before the sky changed and after, and
	// takes what it happened to be doing for the cause. Tuned on paper for
	// lives of a few storms (about one an hour or two).
	float riteCredit = 0.7f; // of the way to certain, it was much better right after (the fearful more)
	float skyBefore = 250.0f; // mind ticks: how it has been is felt over about this long (100 s)
	unsigned int skyAfter = 150; // and how it is now over this long after the change (60 s)
	float skyRelief = 0.03f, skyReliefFull = 0.12f; // needs down by this much in all: better; by this: much better
	float skyRest = 0.3f; // what it did to its other needs counts for this much, beside the one it minded most
	float skyLearn = 0.5f; // each time, of the way to what it felt this time
	float skyFirst = 0.5f; // the first time may be chance: it counts for this much; after that, what it does each time
	float skyPress = 0.08f, skyPressFull = 0.25f; // a need that weather eases: not yet pressing; pressing in full
	float riteFear = 0.7f; // how much more, by temperament: reactive and shy, against steady-nerved and bold
	float riteCreditTicks = 300.0f; // mind ticks (2 minutes) back that it looks for what did it
	float riteCopy = 0.45f, riteCopyTo = 0.3f; // seeing another do it makes it want to try, no more
	float riteTogether = 0.08f, riteTogetherTicks = 100.0f; // doing it with others: the more convinced
	float riteFail = 0.03f, riteFailBy = 0.01f; // did it for that, and nothing has changed; or happened to do it
	float riteDoubt = 0.13f, riteTest = 0.3f; // the curious now and then leave it out, and if it happens all the same believe it less
	float riteTurn = 75.0f; // mind ticks (30 s): done over and over within it, it counts once for the last two
	float riteForget = 0.02f; // each time the sky changes
	float riteAct = 0.25f; // believed this much, it is done
	float riteWant = 1.2f; // and how much it wants to, when certain
	float riteRest = 120.0f; // mind ticks between one time and the next
	float riteReach = 1200.0f; // how far it goes for it
	// and beside the weather (HomeostatMind, "Superstitions"):
	float happenCredit = 0.5f; // these come round so much oftener that each counts for less
	float happenPress = 0.3f, happenPressFull = 0.7f; // a need not yet pressing; pressing in full
	float happenWant = 0.6f; // and how much it wants to do something about it that way
	float happenStay = 250.0f; // px: farther than this, and it has gone elsewhere
	unsigned int happenLasts = 12; // mind ticks (5 s) it must last to be news
	unsigned int happenSteps = 75; // mind ticks (30 s): walking puts nothing done since then out of its mind
	// A blow from the one it hit, or from one that was by then, within this
	// many mind ticks is for the hit, not for what it is doing by now
	unsigned int payBackTicks = 20;
	// (phase 5) a defence by a rule (a servant for its master, a guardian
	// for the young: MindPerception::defendWeight w): worth defendWant x
	// (1 + w), and its own fear of the foe holds it back only from
	// defendBoldFear (a friend's: from 0.5)
	float defendBoldFear = 0.85f;
	// Serving a master (phase 5, "serve emitter"): with it in sight, kept
	// within serveNear px (walking toward it, worth the urge), and food
	// brought to it, worth the urge x (serveBringBase + its hunger)
	float serveNear = 120.0f, serveBringBase = 0.3f;
	// Imprinting (phase 5, MindPerception::companion): kept within
	// companionNear px, worth easing loneliness by companionRelief x the
	// imprint's strength (as a scent urge for a drive), at least
	// companionWant x strength; out of sight, its own scent is followed
	float companionNear = 110.0f, companionRelief = 0.5f, companionWant = 0.15f;
	// Nursing (MindPerception::nurse, Nursing.h): a baby hungry from
	// nurseHunger (0-1) expects nursing to ease its hunger by nurseRelief
	// (all of it with two sips ready, less with fewer, so food close by can
	// win over a nurser with little to give), and while it nurses it is held
	// by nurseStay plus its hunger; a nurser stays put while a baby nurses at
	// them by nurserStay; a wet-nurse father goes to a hungry motherless baby
	// in sight by wetNursePull times its hunger (modest: about a scent urge)
	float nurseHunger = 0.12f, nurseRelief = 0.5f, nurseStay = 0.3f, nurserStay = 0.3f, wetNursePull = 0.12f;
	// a healer (tend any-kind) tends one in pain from this much (0-1)
	float tendPain = 0.25f;
	float tendCalmPower = 2.0f; // a tend urge without a drive: times (1 - most pressing need)^this
	std::vector<int> bringCategories{6, 25, 13, MIND_HEALING_FRUIT}; // food, fruit, toys, healing fruit
	float pheromoneWantScale = 0.1f;
	// Following a scent persists (owner chose this, 2026-11-13): mates apart
	// never met, as each follow was one 12-tick step re-weighed from scratch
	// and stopped wherever old scent had pooled ("here" strongest). Once a
	// creature sets off along a scent it keeps that way, its want raised by
	// followBoost, for up to followDecisions decisions while the urge holds;
	// it gives up when the scent falls below followKeepShare of the best it
	// smelled on the way, or after followOvershoot decisions with nothing
	// stronger ahead (it walks on through a pool rather than stopping in it).
	int followDecisions = 20;
	float followBoost = 1.5f;
	float followKeepShare = 0.5f;
	int followOvershoot = 4;
	float floorChangeDiscount = 0.5f; // share of the target's value for each step toward it
	float atPlace = 50.0f; // close enough to a lift's position to use it
	float sameLevel = 120.0f; // heights this close count as the same floor
	float minRide = 60.0f; // a ride shorter than this did not change floors

	// Blocked ways: walking west or east toward something that got the
	// creature nowhere means that way is blocked from here, for a while.
	// Food finding (2026-11-08). A food map: places where food was seen or a
	// meal eased hunger, kept with a confidence that falls when the creature
	// arrives and finds nothing (food regrows, so places are not forgotten
	// at once), and saved with the creature.
	float foodSeeEdible = 0.3f; // a visible object smelling this nourishing marks a food place
	// food less pleasant when full (alliesthesia): below this hunger, eating's
	// expected ease of other drives scales with hunger, down to satedLiking
	float satiationHunger = 0.35f, satedLiking = 0.2f;
	// full (Plague Bunni, 2026-12-17: norns ate every piece of food in front
	// of them, hungry or not, leaving none for the hungry): below fullHunger,
	// eating is expected to be unpleasant, up to fullCost when not hungry at
	// all, as satiety ends a meal (Cabanac 1971's alliesthesia, past neutral)
	float fullHunger = 0.25f, fullCost = 0.02f;
	// Food makers (owner, 2026-12-17: Bunni's norns never used the cheese
	// dispenser; only ettins, for their pull to machines). A device worked
	// (push, pull, stop) and soon followed by food that was not there
	// before, within makerNear of it, is remembered as making food (at most
	// makerMax, saved): when hungry with no food in sight, working it is
	// expected to ease hunger by makerMeal (times uses / (uses + 1); half
	// for the same kind of device elsewhere). Judged for makerWindow mind
	// ticks after the choice; three tries with nothing and it is forgotten.
	// A hungry creature with nothing to eat in sight is drawn to dispensers
	// (C2's category 8) not yet found to give nothing: makerTryPull times
	// hunger, from makerTryHunger.
	unsigned int makerWindow = 150;
	float makerNear = 180.0f, makerMeal = 0.3f, makerTryPull = 0.06f, makerTryHunger = 0.4f;
	size_t makerMax = 8;
	int dispenserCategory = 8;
	// autumn appetite: the share of the way to full hunger added to how
	// hungry it feels in autumn, times its seasonal strength, at most the max
	float autumnAppetite = 0.2f, autumnAppetiteMax = 0.45f;
	// anticipating hunger: the share of the way to full hunger added per cue
	// (dusk, sleepiness, scarcity), at most anticipateMax, with food at hand
	// within anticipateNear px
	float anticipate = 0.12f, anticipateMax = 0.3f, anticipateNear = 250.0f;
	// seasonal behavior (each times seasonal strength and stage weight): the
	// share of the way to full sex drive added in spring, the share taken
	// off in winter; the share added to loneliness and to sleepiness in
	// winter; the extra worth of novelty in summer
	float springSex = 0.25f, winterSexDamp = 0.4f, winterLonely = 0.25f, winterSleepy = 0.2f, summerPlay = 0.5f;
	float unreachableFoodConfidence = 0.3f; // a new place marked by food seen out of reach
	float foodMerge = 200.0f; // places this close (same floor) are one place
	size_t foodPlaceMax = 8;
	float foodArrived = 60.0f; // this close to a place: look whether food is there
	unsigned int foodRecheckTicks = 200; // a place is judged empty at most this often
	// Travel is valued by time (owner's idea), with walking speed taken as
	// constant: a remembered meal keeps half its value per travelHalf pixels
	// of walking (a floor change counts as floorChangeDistance pixels), and
	// hunger makes the creature more patient: travelHalf * (1 + hungerPatience
	// * hunger^2), so a starving creature will cross the world for food.
	float travelHalf = 700.0f;
	// The place map (a sense of place, owner 2026-11-11): the world in cells
	// of cellWidth x cellHeight, and the ways between them the creature has
	// found by walking, climbing, dropping and riding. Planned over for food
	// further than a straight walk (a route costs its pixels walked, a ride
	// floorChangeDistance); routeMaxCost bounds the search.
	float cellWidth = 120.0f, cellHeight = 100.0f;
	size_t placeEdgeMax = 6000;
	float routeMaxCost = 9000.0f;
	float hungerPatience = 6.0f;
	float floorChangeDistance = 400.0f;
	// a lift chosen for a change of floor and reached is waited for this
	// long (brain ticks) before another may be chosen (workLift)
	unsigned int liftWait = 200;
	// Foraging: hungry, nothing in sight, nothing remembered worth the trip,
	// no smell to follow: search, heading for the part of this floor visited
	// least recently, keeping the heading for a while.
	float forageHunger = 0.45f;
	float forageShare = 0.35f; // worth this share of an expected meal
	unsigned int forageCommit = 150; // mind ticks to keep a heading
	float visitBinWidth = 400.0f, visitBinHeight = 300.0f;
	// a boat ride to search across water is not taken to a shore visited
	// this recently (decisions)
	unsigned int forageRevisit = 3000;
	int forageLookBins = 4; // how far ahead (in bins) staleness is judged
	// Noticing lack of progress: a search heading that has not carried the
	// creature foragePass pixels after forageStuckTicks is turned around (both
	// ways stuck: another floor); a food trip that has not come foodTripGain
	// pixels closer in foodTripTicks makes that place "out of reach from
	// here": its confidence halves and it is not tried for foodCooldown ticks.
	// Restlessness (owner's idea): the longer a creature stays hungry without
	// a meal that eases it, the sooner and harder it searches, and the more
	// readily it leaves its own floor. It builds over restlessRamp mind ticks
	// spent at hunger restlessHunger or more, and resets with a good meal.
	float restlessHunger = 0.3f;
	float restlessRamp = 1500.0f; // about 10 game minutes
	float forageHungerRestless = 0.25f; // forage threshold at full restlessness
	float restlessBoost = 2.0f; // forage worth up to (1 + boost) times as much
	float restlessLeaveFloor = 0.6f; // chance per new heading of trying another floor, at full restlessness
	unsigned int floorSearched = 1500; // both ways visited this recently: the floor counts as searched

	// Sense of place (owner, 2026-11-13). Each creature remembers the rooms
	// it has been in: how often and how long, what it saw there, whom it met
	// there, and how its needs went while there, against how they go
	// anywhere (a room's "feel"). Uses: (1) finding things again: a wanted
	// thing out of sight, its last-seen spot already checked, is sought in
	// the room it was most often and most lately seen in; (2) mates: an adult
	// wanting to mate with no mate in view goes where it last met one; (3)
	// favourite places: a strong need sends it to the room that eased that
	// need best (a warm room when cold, its usual bed when sleepy), and
	// (4) avoided places: a room where pain, cold, heat, fear or injury rose
	// is left and not sought; (5) exploring: curiosity about rooms next door
	// it has never been in, more when bored.
	size_t roomMemoryMax = 500;
	float feelMinTicks = 60.0f; // mind ticks in a room before its feel counts
	float feelKeepTicks = 3000.0f; // older feel fades (halved past this)
	unsigned int sightingGap = 100; // a thing seen again after this long is another sighting
	float recallRecency = 30000.0f; // ticks for a sighting's weight to fall by e
	unsigned int recallEmptyTicks = 1500; // a room checked and found without it: not tried for this long
	float mateSex = 0.35f; // Sex drive (0-1) at which a creature goes to where it met a mate
	float mateSeekShare = 0.8f;
	unsigned int mateCheckedTicks = 1500;
	// Longing (owner, 2026-11-13): a male's Sex falls to nothing within a
	// minute of being apart, so wanting a mate is remembered in the mind:
	// time with an adult of its kind and the other sex while wanting to mate
	// builds a longing for that one, which fades over about half an hour
	// apart and, strong enough, sends the creature to where they met even
	// with no Sex drive left; together again, their bodies do the rest.
	float longingSex = 0.3f; // Sex at which time together builds longing
	float longingGain = 0.004f; // per tick together, times Sex (and liking)
	float longingFade = 15000.0f; // ticks to fade by e
	float longingSeek = 0.15f; // enough to go looking
	float longingWant = 0.12f; // what finding them is worth at full longing
	float favouriteNeed = 0.4f; // a need this strong sends it to a room that eased it
	// (pain, lower: a lasting ache, as heavy metals give, is about 0.25-0.35;
	// owner, 2026-11-21: poisoned creatures should find their way back to
	// where the volcano's fruit eased it)
	float favouritePainNeed = 0.25f;
	// how much easing of pain a kind of food must be known to bring, to be
	// carried to one in pain first (a meal's learned Pain change)
	float painCureKnown = 0.01f;
	float favouriteMinEase = 0.0004f; // per tick better than usual, for a room to count as good for a need
	float favouriteHorizon = 400.0f; // ticks of that easing it expects from going
	float favouriteShare = 0.6f;
	// resting and sleeping work anywhere: going to its usual bed is a stroll
	// while only fairly tired or sleepy, and not far; past this it lies down
	float bedNeedMax = 0.75f;
	float bedReach = 1200.0f;
	float avoidFeel = 0.0006f; // per tick worse than usual (pain, cold, heat, fear, injury, suffocation)
	float leaveNeed = 0.2f; // that need at least this high: leave the room
	float exploreWant = 0.05f; // curiosity about an unvisited room next door (doubled with the novelty rules, owner 2026-11-20: 0.025 explored in ~0.5% of decisions)
	float exploreReach = 1500.0f; // a known but unvisited room on this floor this near
	// (owner, 2026-11-20: counts fade, novelty returns, the young explore
	// most) a room's novelty is 1 / sqrt(1 + its visits), the visits fading
	// with time away (by e in noveltyReturn ticks, about halving in a game
	// hour), so rarely visited rooms keep drawing a bored creature and old
	// haunts become worth a look again (count-based exploration: Strehl and
	// Littman 2008, Bellemare et al. 2016; novelty and boredom: Berlyne
	// 1960). Rooms less novel than noveltyMin are not explored.
	float noveltyReturn = 52000.0f;
	float noveltyMin = 0.25f;
	// Curiosity across floors (owner, 2026-12-09: "I love your curiosity
	// suggestions--build it!"): rooms it knows of on another floor, never or
	// rarely been in, draw it too, by a lift it has learned (ridden or watched)
	// or one in sight, the more the more bored it is. Old Albia was known to
	// most norns only as the room at the foot of the way down, and seldom
	// gone to. exploreFloorReach: how far along the world such a room may
	// be; exploreFloorTicks: how long a try may go on without getting there
	// before that room is left alone for a while.
	float exploreFloorReach = 4000.0f;
	float exploreFloorWant = 1.0f;
	unsigned int exploreFloorTicks = 1500;
	// exploreStick: the room on another floor it is already trying for
	// counts this much more than others (owner, 2026-12-10, fix (c): norns
	// re-picked every 12 ticks and walked to and fro between rooms 1109, 40
	// and 37). frontierLift: an untried lift in sight, or one whose far stop
	// it has never been near, is as new as a room never seen (fix (a)).
	// targetLandWeight: in choosing a ride toward a target, each pixel the
	// ride lands above or below the target's floor costs this many pixels of
	// walking (fix (b)).
	float exploreStick = 1.6f;
	float frontierLift = 1.0f;
	float targetLandWeight = 2.0f;
	// Satisfaction: a first visit to a room, or a first sight of a kind of
	// thing, eases boredom and the need for pleasure a little (C2 chemicals
	// 45 and 36, the toys' own), less the more of the world it knows:
	// curiosityReward / sqrt(1 + curiosityFade * rooms visited); a new kind
	// gives curiosityKindShare of that (Berlyne 1960: novelty as reward).
	float curiosityReward = 40.0f;
	float curiosityFade = 0.05f;
	float curiosityKindShare = 0.5f;
	// how much each life stage explores (baby .. senile): the young most
	// (childhood as a time for exploring: Gopnik 2020)
	std::array<float, 7> stageExplore{1.0f, 1.5f, 1.35f, 1.15f, 1.0f, 0.8f, 0.6f};
	// a thought bubble of surprise when an action eases its needs this much
	// more than it expected
	float surpriseReward = 0.15f;
	// worth remembering, for its dreams (Dreams.h): an action that eased its
	// needs on the whole this much more (or less) than nothing, or raised
	// pain and injury together this much
	float momentReward = 0.08f;
	float momentHurt = 0.06f;
	float foragePass = 80.0f;
	unsigned int forageStuckTicks = 60;
	float foodTripGain = 100.0f;
	unsigned int foodTripTicks = 300, foodCooldown = 600;
	// Futile steps: an action on an object that ends "stalled" (never got any
	// nearer) with the creature no more than futileMove pixels from where it
	// began, futileAfter times in a row, is not offered again within
	// futileNear pixels of that spot for futileTicks. (A norn at the eastern
	// shore chose "row west" on a boat it could not reach thirty times while
	// it starved; steps toward a destination learn nothing themselves, so
	// nothing else ever told it to stop.)
	int futileAfter = 3;
	float futileMove = 30.0f;
	float futileNear = 400.0f;
	unsigned int futileTicks = 1500;

	// Moving attention on: an object used this many times in a row with no
	// benefit (no drop in overall drive, no ride to another floor) is passed
	// over for a while, so the next object of its kind gets noticed.
	int passOverAfter = 2;
	float passOverReward = 0.005f;

	// Escaping water (owner request): in water, getting out is worth the
	// relief of clearing Suffocate plus escapeUrgency (so it leaves before
	// suffocating). With a dry room reachable through open doors it heads
	// that way; without one it tries the devices in view (exits that worked
	// before first). Reaching dry land within exitWindow ticks of using an
	// object makes that object, there, a remembered exit (saved).
	float escapeUrgency = 0.06f;
	float escapeBreathUrgency = 0.3f; // plus this times (1 - breath left)^2
	float escapeDeviceShare = 0.7f; // trying a device: this share of the escape's worth
	float exitBonus = 1.5f; // a remembered exit nearby: this many times the escape's worth
	float exitNear = 400.0f;
	unsigned int exitWindow = 400;
	unsigned int waterSettle = 8; // ticks in (or out of) the water before it counts as a change
	size_t exitMax = 8;
	// Devices that did nothing for an escape (passed over) are not tried again
	// for this long (mind ticks); with none left untried in view, the creature
	// searches the room, walking away from the ones it has tried (in the
	// airlock's west end the land door is out of sight)
	unsigned int triedFor = 400;

	// Choosing the water (swimming, phase 4; owner, 2026-12-15). How it
	// feels about deep water (waterFeel: -1 dreads it .. 1 at home) is
	// learned from how its own swims went, at the pace of its readiness to
	// learn about water (mind gene), and a little from seeing others
	// struggle in it. Its ease in deep water (0-1) is how well it swims (the
	// engine's skills, learned by practice) times how it feels, plus a
	// little boldness. At swimWill or more it goes in on purpose: for what
	// it wants in the water or past it, and across water on its way; it
	// dives for what lies under the surface if it dives well enough too. At
	// swimForFun or more it wanders in as well. A novice never does: it
	// first learns to swim by falling in.
	float swimWill = 0.4f;
	float swimForFun = 0.7f;
	float swimDiveWill = 0.35f;
	float swimTired = 0.6f; // tired or sleepy past this: it stays out
	float swimBold = 0.05f; // boldness's share of its ease
	float waterFeelRate = 0.25f; // a swim moves its feel this share of the way (times its readiness)
	float waterFeelGood = 0.5f; // its breath never fell below this: a good swim
	float waterFeelBad = 0.25f; // below this: a bad one (worse, the lower)
	float waterFeelTicks = 40.0f; // a good swim this long (mind ticks) counts in full
	float waterFeelSeen = 0.06f; // seeing another suffocate in the water
	// at the surface, breathing, a creature at ease in the water is in no
	// hurry to leave: escaping is worth (1 - this x its ease) of the usual
	float swimEscapeEase = 0.8f;
	// Ways across deep water (owner, 2026-12-15: routes across water, learned
	// by swimming them and by watching): a swim from dry land to land at
	// least swimLinkMin px along is a crossing (swimLinkMax kept). On a route
	// it costs its length x (swimCostBase - its ease in the water); a trip
	// across is given up short of breath (swimTripBreath) or after
	// swimTripTicks mind ticks.
	float swimLinkMin = 150.0f;
	size_t swimLinkMax = 24;
	float swimCostBase = 2.5f;
	float swimTripBreath = 0.5f;
	unsigned int swimTripTicks = 300;
	// Flying or walking (owner, 2026-12-22: "what will dictate whether a
	// creature flies vs. walks in any given moment?"). Each choice weighs
	// the two against each other: a flight takes flyCost x the share of its
	// strength it needs off what the trip is worth, so it is for heights,
	// gaps and long ways round; along its own floor it walks anything
	// nearer than flyNear px. On a route, a flight counts as flyEffortPx px
	// of walking for all its strength. flyFun: flying for its own sake, to
	// somewhere near, when bored; flyFlee: up and away from what frightens
	// it. A flight that came to nothing is not tried again for flyRetry.
	float flyCost = 0.03f, flyNear = 600.0f, flyEffortPx = 900.0f;
	float flyFun = 0.05f, flyFlee = 0.5f;
	float flyShelter = 0.18f; // to cover from a storm, at its strongest
	float flyPractice = 0.12f; // added to the fun of it for a baby's or beginner's flutter
	unsigned int flyRetry = 400;
	size_t flightLinkMax = 40;
	float searchShare = 0.6f; // searching: this share of the escape's worth
	// Devices that flooded the creature (it was dry, used one, and was in water
	// soon after): not used again while dry near where that happened (the
	// airlock's sea door, or its pump once drained, which floods it again)
	float flooderNear = 200.0f;
	// devices worth trying to get out (C2 categories are genus numbers):
	// call buttons (2), machines such as the airlock pump (3), doors such as
	// the airlock's (9), lifts (27)
	std::vector<int> escapeDevices{2, 3, 9, 13, 27, 33}; // (33 teleporters: see starveLeave; 13 toys: the sea jump pads throw onto a shore, sea-pads.cos)

	// Boats (owner request): walking a trip into water is avoided; with a boat
	// in view, rowing that way is worth the trip. C2 boats (category 31): the
	// first activate rows east (back west on a second press), the second rows
	// west, and the boat puts its passengers out on the far shore. Rides are
	// learned (decision and how far east or west it carried the creature), so
	// the innate guess gives way to experience.
	int boatCategory = 31;
	// Travel links (owner's idea: think of boats as the airlock exit is
	// thought of): using a device, then soon being somewhere quite different
	// (a ride ending linkMove px or more away, or on another floor), is
	// remembered as "this object, used here, takes me there" (saved). A
	// creature heading somewhere uses a link that starts within linkNear of
	// it and ends at least linkGain px closer to where it wants to be.
	float linkMove = 300.0f;
	float linkNear = 350.0f;
	// Leaving a place to find food (2026-11-14): starving (Hunger at least
	// starveLeaveHunger) and long without a meal (restlessRamp), a creature
	// takes a known way from here that leads far off (a learned travel link
	// at least starveLeaveFar px away), or tries a teleporter (category 33)
	// in view, worth starveLeaveShare of a meal. The gene lab's lower room
	// has no way out but its teleporter; creatures that had learned it still
	// starved at the room's far end, acting on each other, as nothing offered
	// outweighed that. Doors and machines are left out (airlocks).
	float starveLeaveHunger = 0.85f;
	float starveLeaveFar = 800.0f;
	float starveLeaveShare = 0.7f;
	int teleporterCategory = 33;
	float linkGain = 400.0f;
	unsigned int linkWindow = 600;
	size_t linkMax = 16;
	float linkShare = 0.95f; // a known link: this share of the trip's worth
	float boatShare = 0.9f; // a boat crossing: this share of the trip's worth
	// Drops: walking off a ledge or dock more than cliffDrop px high is
	// avoided when searching or following smell, unless the trip is headed
	// that much lower anyway.
	float cliffDrop = 150.0f; // (no longer used: drops are judged by what falls have taught)
	// Falls (owner, 2026-11-13: creatures learn not to walk off ledges): a
	// drop up to harmlessDrop px is a step; beyond it, what a fall is expected
	// to hurt is learned, per pixel and per place, from falls that hurt.
	float harmlessDrop = 100.0f;
	float fallAvoidHurt = 0.05f; // keep from a drop expected to hurt this much
	float fallAvoidHurtGoingDown = 0.15f; // on a trip that leads lower anyway
	float fallSpotNear = 80.0f;
	float boatCallShare = 0.8f; // calling a boat over with a switch: this share of the crossing's
	// Learning what a switch does: a button pressed to call a boat, then a
	// boat within reach within boatCallWait ticks, is a known boat switch
	// (saved); a button that brought no boat counts against itself, and one
	// with more failures than successes is not pressed for boats again.
	unsigned int boatCallWait = 200;
	// a wall within this of where it rode a boat from counts as a crossing
	// (the boat away: a button may call it back)
	float boatCallNear = 200.0f;
	// A call button pressed blind (no lift in view, no known link) that brings
	// no lift into view and no ride within this many ticks is a dud there
	// (our boat switches are buttons too: two starving norns pressed one for
	// ever, owner 2026-11-10); no blind presses near it for dudButtonTicks.
	unsigned int blindPressWait = 100;
	unsigned int dudButtonTicks = 2000;
	float dudButtonNear = 150.0f;
	float boatCallKnownBonus = 1.2f; // a known boat switch: worth this much more
	float boatRide = 200.0f; // a ride carrying the creature this far counts
	unsigned int boatNoRide = 60; // pressed a boat, no ride this many ticks later: try the other action
	unsigned int boatFlip = 300; // ...for this long

	float blockedMove = 3.0f; // moved less than this in a walking episode (walking covers about 10)
	// past this Tiredness the genome's tired walk sets in (C2: drive above
	// 174 of 255), a shuffle of a few pixels a step: then only a much
	// smaller move counts as blocked (a starving, worn-out norn by the far
	// east lift shuffled 3-5 px a walk, took both ways for walls and rested
	// 335 times in a row; owner, 2026-11-11)
	float tiredWalk = 174.0f / 255.0f, tiredBlockedShare = 0.2f;
	float blockedNear = 40.0f; // still this close to where it got stuck
	float turnBumpWay = 30.0f; // a walk's bump behind it after less way than this toward it: turning, not a wall
	// a walk cut off sooner than this (another creature's poke or hit, a
	// stimulus) has not shown that the way is blocked
	int nowhereMinTicks = 6;
	unsigned int blockedTicks = 600;

	// 7. Facial expression from affect. Slots refer to the head sprites'
	// expression rows (in the owner's norn heads: 0 neutral, 1 happy,
	// 2 sad, 3 angry, 4 surprised, 5 sleepy: the same in every stock breed);
	// other breeds may differ, so these belong in a breed file.
	int faceNeutral = 0, faceHappy = 1, faceSad = 2, faceAngry = 3, faceSurprised = 4, faceSleepy = 5;
	unsigned int surprisedTicks = 30; // how long a surprise shows (about 3 s)
	float sleepyAt = 0.6f, sleepyUntil = 0.5f; // Sleepiness (0-1): looks sleepy from, and until
	float angryAt = 0.5f; // Anger drive level (0-1)
	float distressAt = 0.6f; // max of Pain, Fear, Lonely (0-1)
	float moodRate = 0.5f; // how fast the recent mood follows each reward
	float moodDecay = 0.95f; // per tick, recent mood fades toward neutral
	float happyMood = 0.04f, sadMood = -0.05f; // recent-mood thresholds
	float sadValence = -0.03f; // longer-term valence threshold
	float contentValence = 0.01f, contentDrive = 0.3f; // calm and content

	// Needs are not equal: what keeps the body alive outweighs comfort and
	// company. With D's cube, weight 1.5 against 0.5 makes Hunger at 0.5
	// count as much as Boredom at about 0.72.
	float survivalWeight = 1.5f; // Pain, Hunger, Cold, Hot, Injury, Suffocate, Thirst
	float comfortWeight = 0.5f; // Lonely, Crowded, Bored
	// Pressing survival needs quiet curiosity: at the strongest survival need
	// s, novelty is scaled by 1 - survivalCuriosityDamp * s.
	float survivalCuriosityDamp = 0.8f;
	// Curiosity about words still to learn (a player, 2026-11-30: the young
	// rarely use the learning computer by themselves; it should draw them,
	// "slow to learn" or not; owner: build it). A teaching machine's
	// hearings that moved on a word it did not know yet (MindPerception::
	// wordHearings) are learning progress at that kind of thing (Oudeyer,
	// Gottlieb & Lopes 2016; Kidd & Hayden 2015), counted in hearings, not in
	// how much was learned, so a slow learner keeps the pull longer rather
	// than losing it. wordProgress (0-1) rises with each press that taught
	// something new and falls with each that taught nothing; pressing or
	// pulling that kind of thing is worth wordCuriosity x wordProgress x the
	// life stage's weight (machines teach babies little; the grown have
	// less to learn), raised by boredom and a curious temper like all
	// curiosity, quieted by a pressing need.
	float wordCuriosity = 0.18f;
	// before it has pressed a kind of teaching machine (or since its record
	// faded away), one in sight with words still new to it counts as this
	// much progress: a thing that talks is worth finding out about
	float wordPrior = 0.5f;
	float wordProgressRise = 0.4f, wordProgressFall = 0.6f;

	Params() {
		weights.fill(1.0f);
		weights[SEX] = 0.3f;
		for (int i : {PAIN, HUNGER, COLD, HOT, INJURY, SUFFOCATE, THIRST})
			weights[i] = survivalWeight;
		for (int i : {LONELY, CROWDED, BORED})
			weights[i] = comfortWeight;
	}
};

// Weak innate expectations, keyed by decision number (instincts).
// Values are expected drive changes on the 0-1 scale.
std::array<float, NUM_DRIVES> instinctFor(int decision) {
	std::array<float, NUM_DRIVES> e{};
	switch (decision) {
		case 12: // eat
			e[HUNGER] = -0.05f;
			break;
		case 25: // sleep
			e[TIRED] = -0.05f;
			e[SLEEPY] = -0.05f;
			break;
		default:
			break;
	}
	return e;
}

// how long a call holds it (mind ticks): a "look" longer, while no need
// presses (Params::lookTicks)
template <class Drives>
static int callSpan(const Params& prm, const MindPerception& p, const Drives& d) {
	if (!p.calledToLook)
		return prm.callTicks;
	for (int i : {PAIN, FEAR, INJURY, HUNGER, THIRST, SUFFOCATE, COLD, HOT, SLEEPY})
		if (d[i] >= (i == PAIN || i == FEAR || i == SUFFOCATE ? prm.lookBreak : prm.lookBreakSlow))
			return prm.callTicks;
	return prm.lookTicks;
}

struct Expectation {
	std::array<float, NUM_DRIVES> delta{}; // expected change in each drive
	int count = 0; // times experienced
	int pats = 0, slaps = 0; // the hand's, while it did this (for the Mind Kit: what they taught is in delta)
	float prior = 0; // innate weight, in remembered experiences (from instincts)
	float seen = 0; // (by sides: what it saw others get, in experiences of its own)
	// how wrong the expectation has been lately (the summed size of its
	// errors over the drives): a fast and a slow running average. Their
	// difference is learning progress, which curiosity follows (see
	// Params::lpScale)
	float errFast = 0, errSlow = 0;
	void noteError(float err) {
		// (new, or loaded from a save made before errors were kept: start
		// both at this error, so no progress is read into the first one)
		if (count == 0 || (errFast == 0.0f && errSlow == 0.0f)) {
			errFast = errSlow = err;
			return;
		}
		errFast += 0.5f * (err - errFast);
		errSlow += 0.1f * (err - errSlow);
	}
	float progress() const { return std::fabs(errSlow - errFast); }
};

struct Place {
	float x = 0, y = 0;
	unsigned int tick = 0;
};

// A ride that changed floors: at this lift position, this action took the
// creature from one height to another.
struct Link {
	float x = 0, fromY = 0, toY = 0;
	int decision = 0;
	int uses = 0;
};

struct FoodPlace {
	float x = 0, y = 0;
	unsigned int tick = 0; // last seen or eaten there
	float confidence = 0.5f;
	int meals = 0;
	unsigned int checked = 0; // last time arriving there was judged
	unsigned int cooldownUntil = 0; // out of reach from here: not tried until then
	int category = -1; // what was seen or eaten there (a thought's picture; the cure trip, MIND_HEALING_FRUIT)
};

struct Candidate {
	int category; // -1 for actions that need no object
	int decision;
	float distance;
	float want; // predicted drop in D
	float novelty;
	float score;
	float words = 0; // of the novelty: curiosity about words still to learn there
	int seekCategory = -1; // >= 0: travelling toward where this category was last seen
	bool chain = false; // a step toward something else (changing floors): no drive learning
	bool scent = false; // following food smell
	std::string urge; // following or avoiding a scent (pheromones.txt): which, for logging
	AgentRef target; // a particular creature this acts on (individuals), or none
	std::string who; // its moniker
	int side = -1; // whose side the numbers are on (sideOf), for an act on a creature
	bool food = false; // heading for a remembered food place
	bool forage = false; // searching for food
	bool escape = false; // getting out of water
	bool maker = false; // working a device that has made food
	bool boatCall = false; // pressing a button to call a boat
	bool blindPress = false; // pressing a call button with no lift in view or known
	bool route = false; // a step along a route on the place map
	float stopX = NAN; // a walk that ends on reaching or passing this x (the route's lift: addDryingTrip; a food place: addFoodSeek)
	bool fly = false; // a flight, to the floor under (flyX, flyY)
	float flyX = 0, flyY = 0;
	int diveRoom = -1; // a swim under water to a room, to (diveX, diveY) in it (one that breathes water), and the ticks it may take
	float diveX = 0, diveY = 0;
	int diveTicks = 0;
	int swimLink = -1; // a step toward or across a learned crossing of deep water (swimLinks)
	bool looking = false; // looking round at what it was called to
	bool told = false; // flying or swimming as it was told (addTold)
	float toldPull = 0; // of the score: the hand's word (told to do this)
	std::string place; // a trip from the sense of place: "mate:<moniker>", "favourite:<need>", "leave:<need>", "explore"
};

struct CallButton {
	float x = 0, y = 0; // where it was pressed from
	int worked = 0, failed = 0;
};

struct BoatLink {
	int decision = 0;
	float dx = 0; // how far east (positive) or west the ride carried the creature
	int rides = 0;
};

struct TravelLink {
	float fromX = 0, fromY = 0, toX = 0, toY = 0;
	int category = -1, decision = -1;
	int uses = 0;
	int fails = 0; // tries that took it nowhere (not saved)
};

struct FoodMaker {
	float x = 0, y = 0; // where the device was
	int category = -1, decision = -1;
	int uses = 0; // times food came of it
	int fails = 0; // tries in a row with nothing
};

struct ExitLink {
	float x = 0, y = 0; // where the object was used
	int category = -1, decision = -1;
	int uses = 0;
};

class HomeostatMind : public CreatureMind {
  public:
	HomeostatMind() {
		habituation.fill(1.0f);
	}

	std::string name() const override { return "homeostat"; }

	void born(const MindPerception& p) override {
		if (p.brainSettings && *p.brainSettings != brainSettings) {
			brainSettings = *p.brainSettings;
			temperamentApplied = false;
		}
		applyTemperament(p.temperament, p.mindGenes, p.creatureId);
		rng.seed((unsigned int)p.creatureId);
		if (!mindLogOn())
			return;
		std::string acts;
		for (auto& a : *p.actions)
			acts += fmt::format(" {}{}", actionName(a.decision), a.needsObject ? "*" : "");
		MIND_LOG("[homeostat] creature {} born ({} {}); actions (* = on an object):{}\n",
			p.creatureId, p.stage, p.female ? "female" : "male", acts);
	}

	void died(const MindPerception& p) override {
		MIND_LOG("[homeostat] creature {} died at brain tick {}; {}\n", p.creatureId, p.tick, debugState());
	}

	// 7. Speaking (vocalizations, owner 2026-11-10): what the creature says,
	// as a meaning the engine words for its age (CreatureSpeech.h). It
	// speaks of what just happened to it or what it meets, not all the time:
	//   "ow"     Pain or Injury rose sharply
	//   "yum"    Hunger fell while eating
	//   "love"   Sex Drive fell after acting on one of its own kind
	//   "grr"    Anger high and rising
	//   "greet"  a creature of a kind not seen for a while came into view
	//   "need"   now and then, a pressing need (the "express need" action
	//            says it too, through SAYN)
	//   "babble" babies and children, now and then, when content
	//   "self"   children (adolescents less often), now and then, as they
	//            set about something: what they are doing, to themselves
	//            ("push toy..."; private speech, Vygotsky 1934, Winsler
	//            2009), fading as they grow up
	// Never asleep. A pause after anything said, and each kind of remark
	// has its own longer pause.
	struct SpeechState {
		std::array<float, NUM_DRIVES> prev{};
		bool havePrev = false;
		unsigned int lastSaid = 0;
		int lastDecision = -1;
		unsigned int decisionSince = 0; // the mind tick it began
		std::map<std::string, unsigned int> lastKind;
		std::map<int, unsigned int> lastSeenKind; // creature category -> mind tick last in view
	} speech;

	std::string chooseSpeech(const MindPerception& p, const std::array<float, NUM_DRIVES>& d) {
		SpeechState& s = speech;
		std::string say;
		unsigned int t = p.tick;
		auto ready = [&](const std::string& kind, unsigned int gap) {
			auto it = s.lastKind.find(kind);
			return it == s.lastKind.end() || t >= it->second + gap;
		};
		// creatures in view now (categories 36-39: norn, grendel, ettin, ...)
		std::map<int, bool> seenNow;
		for (auto& v : p.visible)
			if (v.category >= 36 && v.category <= 39)
				seenNow[v.category] = true;
		// about advice (Params::listenPraise): the plan said to itself while
		// it sets about it, or the relief, before anything else
		if (!ackSay.empty() && (p.asleep || t > ackUntil))
			ackSay.clear();
		if (!ackSay.empty() && (ackSay != "self" || (wordOf(p.currentDecision) == wordOf(ackDecision) && p.currentAttention == ackCategory))) {
			say = ackSay;
			ackSay.clear();
			if (adviceWatched())
				fmt::print("[homeostat] creature {} t{}: ADVICE says \"{}\"\n", p.creatureId, t, say);
		} else if (!p.asleep && s.havePrev && t >= s.lastSaid + 30) {
			auto rose = [&](int i, float by) { return d[i] - s.prev[i] > by; };
			auto fell = [&](int i, float by) { return s.prev[i] - d[i] > by; };
			if ((rose(PAIN, 0.12f) || rose(INJURY, 0.12f)) && ready("ow", 15))
				say = "ow";
			else if (fell(HUNGER, 0.06f) && p.currentDecision == prm.eatDecision && ready("yum", 60))
				say = "yum";
			else if (fell(SEX, 0.15f) && (p.currentDecision == 1 || p.currentDecision == 2) && p.currentAttention >= 36 && ready("love", 60))
				say = "love";
			else if (d[ANGER] > 0.7f && rose(ANGER, 0.03f) && ready("grr", 150))
				say = "grr";
			else if (lastUsedCategory >= 0 && t <= lastUsedTick + prm.nameFresh && (int)p.stage >= 1 && ready("name", prm.nameGap) && !watchingOff() &&
					 std::uniform_real_distribution<float>(0, 1)(rng) <
						 (std::any_of(p.visible.begin(), p.visible.end(), [](const SeenAgent& v) { return v.kin && v.stage >= 0 && v.stage <= 1; }) ? prm.nameTeachChance : prm.nameChance)) {
				// names the thing it has just used: often for a young one of its family
				say = fmt::format("name:{}", lastUsedCategory);
				lastUsedCategory = -1;
			} else {
				for (auto& [cat, yes] : seenNow) {
					auto it = s.lastSeenKind.find(cat);
					bool newcomer = it == s.lastSeenKind.end() || t > it->second + 600;
					if (newcomer && ready("greet", 120)) {
						say = fmt::format("greet:{}", cat - 35);
						break;
					}
				}
			}
			if (say.empty()) {
				int best = -1;
				float level = 0.8f;
				for (int i = 0; i < NUM_DRIVES; i++)
					if (d[i] > level) {
						level = d[i];
						best = i;
					}
				if (best >= 0 && ready("need", 250) && std::uniform_real_distribution<float>(0, 1)(rng) < 0.05f)
					say = fmt::format("need:{}:{}", best, (int)(level * 255));
				else if ((int)p.stage <= 1 && overallDrive(d) < 0.3f && ready("babble", 200) && std::uniform_real_distribution<float>(0, 1)(rng) < 0.02f)
					say = "babble";
				else if (((int)p.stage == 1 || (int)p.stage == 2) && t <= s.decisionSince + 10 && p.currentDecision > 0 && p.currentDecision != 8 &&
						 p.currentDecision != 25 && p.currentAttention >= 0 && ready("self", 300) &&
						 std::uniform_real_distribution<float>(0, 1)(rng) < ((int)p.stage == 1 ? 0.15f : 0.05f))
					say = "self";
			}
		}
		for (auto& [cat, yes] : seenNow)
			s.lastSeenKind[cat] = t;
		if (p.currentDecision != s.lastDecision) {
			s.lastDecision = p.currentDecision;
			s.decisionSince = t;
		}
		s.prev = d;
		s.havePrev = true;
		if (!say.empty()) {
			s.lastSaid = t;
			s.lastKind[say.substr(0, say.find(':'))] = t;
		}
		return say;
	}

	// Inborn temperament (creatures/Temperament.h): each trait scales some
	// settings by exp(k z). Survival needs are left alone; fear keeps at
	// least half its weight however bold the creature.
	std::array<float, 7> appliedTemperament{};
	std::array<float, 8> appliedMindGenes{};
	bool temperamentApplied = false;
	void applyTemperament(const std::array<float, 7>& z, const std::array<float, 8>& mg, int creatureId = 0) {
		if (temperamentApplied && z == appliedTemperament && mg == appliedMindGenes)
			return;
		temperamentApplied = true;
		appliedTemperament = z;
		appliedMindGenes = mg;
		prm = Params();
		// (a test's settings again: they were lost when a young creature's
		// temperament drifted and this ran again)
		if (devenv("OPENC2E_MIND_PARAMS"))
			overrideParams();
		// the mind's own heritable settings (MindGenes.h), each exp(k z)
		{
			auto g = [&](int i, float k) { return std::exp(k * mg[(size_t)i]); };
			prm.learningRate *= g(0, 0.3f); // learning
			prm.temperature *= g(1, -0.3f); // decisiveness
			prm.travelHalf *= g(2, 0.25f); // patience
			prm.exploreWant *= g(3, 0.35f); // wanderlust
			for (int d : {PAIN, INJURY, FEAR})
				prm.driveLearning[d] = g(4, 0.35f); // danger
			for (int d : {HUNGER, THIRST})
				prm.driveLearning[d] = g(5, 0.35f); // food
			prm.driveLearning[SUFFOCATE] = g(6, 0.35f); // water
			for (int d : {LONELY, CROWDED, ANGER})
				prm.driveLearning[d] = g(7, 0.35f); // company
		}
		auto f = [&](int t, float k) { return std::exp(k * z[t]); };
		// boldness (0): less fear, more drawn to the new
		prm.weights[FEAR] *= std::max(0.5f, f(0, -0.3f));
		// curiosity (1): novelty worth more, boredom bites harder
		prm.curiosity *= f(0, 0.15f) * f(1, 0.35f);
		prm.weights[BORED] *= f(1, 0.25f);
		// energy (2): restless sooner, tries more things
		prm.restlessRamp *= f(2, -0.3f);
		prm.temperature *= f(2, 0.2f);
		// sociability (3): loneliness bites harder, crowds less
		prm.weights[LONELY] *= f(3, 0.35f);
		prm.weights[CROWDED] *= f(3, -0.25f);
		// temper (4): anger bites harder
		prm.weights[ANGER] *= f(4, 0.3f);
		// reactivity (5): stress bites harder, moods swing, focus narrows
		// under need, and bad outcomes are learned faster than good ones
		prm.weights[STRESS] *= f(5, 0.3f);
		prm.moodRate = std::min(1.0f, prm.moodRate * f(5, 0.3f));
		prm.arousalFocus *= f(5, 0.25f);
		prm.worseLearning = f(5, 0.25f);
		prm.betterLearning = f(5, -0.1f);
		// steadiness (6): sticks with what it is doing
		prm.commitment *= f(6, 0.5f);
		// how it learns (Temperament.h, LearningChannel; owner, 2026-11-27)
		{
			auto L = [&](int channel) { return Temperaments::learningFactor(z, channel); };
			prm.newThingsLearning = L(Temperaments::LEARN_NEW_THINGS);
			prm.ownLearning = L(Temperaments::LEARN_OWN_DOING);
			for (int d : {PAIN, INJURY, FEAR})
				prm.driveLearning[d] *= L(Temperaments::LEARN_DANGER);
			prm.placeLearning = L(Temperaments::LEARN_PLACES);
			prm.watchShare *= L(Temperaments::LEARN_WATCHING);
			prm.watchStranger = std::min(1.0f, prm.watchStranger * L(Temperaments::LEARN_FROM_STRANGERS));
			// (stronger habituation: each uneventful time dulls it more)
			prm.habituationRate = std::pow(prm.habituationRate, L(Temperaments::LEARN_HABITUATION));
			prm.fearFadeLearning = L(Temperaments::LEARN_FEAR_FADES);
			prm.reversalLearning = L(Temperaments::LEARN_REVERSAL);
			prm.slapLearning = L(Temperaments::LEARN_FROM_SLAPS);
			prm.fightLearning = L(Temperaments::LEARN_FIGHTS);
		}
		// brain add-ons of a custom genome (BrainProfiles.h): their roles'
		// settings, as multipliers
		for (auto& [name, factor] : brainSettings) {
			if (name == "learningRate")
				prm.learningRate *= factor;
			else if (name == "betterLearning")
				prm.betterLearning *= factor;
			else if (name == "worseLearning")
				prm.worseLearning *= factor;
			else if (name == "unfeltLearningShare")
				prm.unfeltLearningShare = std::min(1.0f, prm.unfeltLearningShare * factor);
			else if (name == "curiosity")
				prm.curiosity *= factor;
			else if (name == "seekDiscount")
				prm.seekDiscount = std::min(1.0f, prm.seekDiscount * factor);
			else if (name == "forageShare")
				prm.forageShare *= factor;
			else if (name == "foodPlaceMax")
				prm.foodPlaceMax = (size_t)std::lround(prm.foodPlaceMax * factor);
			else if (name == "commitment")
				prm.commitment *= factor;
			else if (name == "temperature")
				prm.temperature *= factor;
			else {
				static std::set<std::string> told;
				if (told.insert(name).second)
					fmt::print("Warning: brain-profiles.txt names a setting the mind does not have: {}\n", name);
			}
		}
		if (devenv("OPENC2E_WATCH_CREATURES"))
			fmt::print("[homeostat] creature {} temperament z {:+.2f} {:+.2f} {:+.2f} {:+.2f} {:+.2f} {:+.2f} {:+.2f}: fear w {:.2f} lonely w {:.2f} bored w {:.2f} anger w {:.2f} "
					   "curiosity {:.3f} commitment {:.3f} worse/better learning {:.2f}/{:.2f}\n",
				creatureId, z[0], z[1], z[2], z[3], z[4], z[5], z[6], prm.weights[FEAR], prm.weights[LONELY], prm.weights[BORED], prm.weights[ANGER],
				prm.curiosity, prm.commitment, prm.worseLearning, prm.betterLearning);
	}

	float daze = 0.0f; // 0 clear .. 1 dazed (this tick's perception)
	float brainLearn = 1.0f, brainSymptoms = 0.0f; // its brain's Capacity and Symptoms (BrainOrgan.h)
	float stressLearn = 1.0f; // its stress now, sharpening or dulling its learning (BrainOrgan.h)
	float dazedLearning() const { return (1.0f - 0.9f * daze) * brainLearn * stressLearn; }
	int placesKnown() const override { return (int)rooms.size(); }
	// Familiarity with a kind (Comfort.h), from its records of what each
	// action on that kind did: how many times it has used it, how much that
	// eased its needs on the whole (not counting fear and stress, which a
	// comfort object eases itself, nor pain and injury, counted apart as
	// harm), and the pain and injury it has come to expect from it. Not
	// habituation, which makes the familiar dull.
	float familiarity(int category, int* tries) const override {
		int n = 0;
		float good = 0, harm = 0;
		for (auto it = expectations.lower_bound((category + 1) * 64); it != expectations.end() && it->first < (category + 2) * 64; ++it) {
			const Expectation& e = it->second;
			if (e.count <= 0)
				continue;
			float g = 0;
			for (int i = 0; i < NUM_DRIVES; i++)
				if (i != FEAR && i != STRESS && i != PAIN && i != INJURY)
					g -= prm.weights[i] * e.delta[i];
			n += e.count;
			good += e.count * g;
			harm = std::max(harm, std::max(0.0f, e.delta[PAIN]) + std::max(0.0f, e.delta[INJURY]));
		}
		if (tries)
			*tries = n;
		return Comfort::familiarity(n, n > 0 ? good / n : 0.0f, harm);
	}
	// its brain's age showing (BrainOrgan.h): now and then a place is
	// forgotten, a room it has known or a place it ate (places go before
	// words)
	void forgetWithAge() {
		if (brainSymptoms < 0.15f || std::uniform_real_distribution<float>(0, 1)(rng) >= brainSymptoms * 0.01f)
			return;
		if (!foodPlaces.empty() && std::uniform_real_distribution<float>(0, 1)(rng) < 0.3f) {
			foodPlaces.erase(foodPlaces.begin() + std::uniform_int_distribution<size_t>(0, foodPlaces.size() - 1)(rng));
			foodTrip = -1; // indices moved
			return;
		}
		if (rooms.size() < 2)
			return;
		auto it = rooms.begin();
		std::advance(it, std::uniform_int_distribution<size_t>(0, rooms.size() - 1)(rng));
		if (it->first != roomNow)
			rooms.erase(it);
	}

	MindOutput tick(const MindPerception& p) override {
		if (!paramsOverridden) {
			paramsOverridden = true;
			overrideParams();
		}
		for (auto& r : p.seenRides)
			learnSeenRide(p, r);
		for (auto& sw : p.seenSwims)
			learnSwimLink(p, sw.fromX, sw.fromY, sw.toX, sw.toY, true);
		wrapW = p.wrapWidth;
		if (firstTick == 0)
			firstTick = p.tick;
		wary *= std::exp2(-1.0f / std::max(1.0f, prm.waryHalf));
		if (const bool watching = onlyWatches(p); watching != wasOnlyWatching) { // (developer aid: what it has learned so far)
			wasOnlyWatching = watching;
			for (auto& [key, e] : bySide)
				if (key / 4 % 64 == prm.hitDecision)
					fmt::print("* {} t{} {}: category {}, {}, {} times, seen {:.2f}, pain {:+.3f}, all {:+.3f}; in general {:+.3f}\n", p.self, p.tick, watching ? "WATCHES" : "RELEASED", key / 256 - 1, sideName(key % 4), e.count, e.seen,
						e.delta[PAIN], std::accumulate(e.delta.begin(), e.delta.end(), 0.0f), std::accumulate(expectation(key / 256 - 1, prm.hitDecision).delta.begin(), expectation(key / 256 - 1, prm.hitDecision).delta.end(), 0.0f));
		}
		// a brain short of energy (BrainOrgan.h): learns more slowly and
		// chooses less surely
		daze = std::clamp(p.brainDaze, 0.0f, 1.0f);
		brainLearn = p.brainLearning;
		stressLearn = p.stressLearning;
		brainSymptoms = std::clamp(p.brainSymptoms, 0.0f, 1.0f);
		forgetWithAge();
		if (p.brainSettings && *p.brainSettings != brainSettings) {
			brainSettings = *p.brainSettings;
			temperamentApplied = false;
		}
		applyTemperament(p.temperament, p.mindGenes, p.creatureId);
		noteWordHearings(p);
		learnWater(p);
		learnFlights(p);
		learnTongue(p);
		MindOutput out = tickChoose(p);
		out.holdTongue = holdTongue;
		out.intoWater = goingIn(p) || stayingIn(p);
		out.swimToX = swimTrip >= 0 && swimTrip < (int)swimLinks.size() && p.inWater ? swimLinks[swimTrip].toX : -1.0f;
		// (one that breathes water: to a place under water, or up to the
		// surface for a trip out of it)
		if (inEpisode && p.swimming && p.breathesWater) {
			if (current.diveRoom >= 0)
				out.dive = true, out.diveX = current.diveX, out.diveY = current.diveY;
			else
				out.surface = current.category < 0 && (current.forage || current.chain || current.seekCategory >= 0);
		}
		if ((p.swimming || p.inWater) && !out.dive && hungryAshore(p))
			out.surface = true;
		if (inEpisode && current.fly && !p.flying && !flew && episodeTicks <= 2)
			out.fly = true, out.flyX = current.flyX, out.flyY = current.flyY;
		out.moments.swap(pendingMoments);
		pendingMoments.clear();
		out.lessons.swap(pendingLessons);
		out.sharedRite.swap(sharedRites);
		pendingLessons.clear();
		out.happened.swap(pendingHappened);
		pendingHappened.clear();
		out.noveltyOutcome = pendingNovelty;
		pendingNovelty = 0;
		out.curiositySatisfied = pendingCuriosity;
		pendingCuriosity = 0;
		if (gaitWalk && (out.decision == 10 || out.decision == 11))
			out.decision += 16; // walk-a / walk-b: the same way, by gait
		out.say = chooseSpeech(p, normalize(p.drives));
		// for the Mind Kit: how it feels now, and every 5 ticks (2 s) a
		// moment of its mood, the last 450 (15 minutes)
		viewDrives = normalize(p.drives);
		viewD = overallDrive(viewDrives);
		viewTick = p.tick;
		viewX = p.x;
		viewY = p.y;
		viewWaterEase = waterEase(p);
		viewBreathesWater = p.breathesWater;
		viewSwimsByChoice = willSwim(p);
		if (moodLog.empty() || p.tick >= moodLog.back().tick + 5) {
			int strongest = -1;
			float most = 0;
			for (int i = 0; i < NUM_DRIVES; i++)
				if (viewDrives[i] > most)
					most = viewDrives[i], strongest = i;
			moodLog.push_back({p.tick, contentOf(viewD), strongest, most});
			while (moodLog.size() > 450)
				moodLog.pop_front();
		}
		return out;
	}

	// 0-1: how far the needs are from all at their worst
	float contentOf(float D) const {
		std::array<float, NUM_DRIVES> all; // (its own weights: temperament changes them)
		all.fill(1.0f);
		float worst = overallDrive(all);
		return worst > 0 ? std::clamp(1.0f - D / worst, 0.0f, 1.0f) : 1.0f;
	}

	float contentment() const override { return contentOf(viewD); }

	bool view(MindView& v) const override {
		v.tick = viewTick;
		for (int i = 0; i < NUM_DRIVES && i < 17; i++) {
			v.drives[i] = viewDrives[i];
			v.weight[i] = prm.weights[i];
		}
		v.pullPower = prm.driveExpN;
		v.content = contentOf(viewD);
		v.x = viewX;
		v.y = viewY;
		v.waterFeel = waterFeel;
		v.holdTongue = holdTongue;
		v.waterEase = viewWaterEase;
		v.swimsByChoice = viewSwimsByChoice;
		v.swims = swims;
		v.crossings = (int)swimLinks.size();
		v.flightWays = (int)flightLinks.size();
		v.flights = flightsMade;
		v.choseAt = viewChose;
		v.toldVerb = viewToldVerb;
		v.toldNoun = viewToldNoun;
		v.toldAt = viewToldAt;
		v.toldHow = viewToldHow;
		v.touch = viewTouch;
		v.busy = inEpisode;
		for (size_t k = 0; k < viewCandidates.size(); k++) {
			const Candidate& c = viewCandidates[k];
			MindView::Option o;
			o.category = c.category;
			o.decision = c.decision;
			o.who = c.who;
			o.want = c.want;
			o.novelty = c.novelty;
			o.words = c.words;
			o.score = c.score;
			for (int i = 0; i < NUM_DRIVES && i < 17; i++)
				o.ease[i] = viewEase[k][i];
			if (auto it = expectations.find((c.category + 1) * 64 + c.decision); it != expectations.end())
				o.tried = it->second.count, o.pats = it->second.pats, o.slaps = it->second.slaps;
			o.chosen = k == 0;
			o.food = c.food;
			o.forage = c.forage;
			o.route = c.route;
			o.escape = c.escape;
			o.scent = c.scent && c.urge.empty();
			o.urge = c.urge;
			o.travel = c.seekCategory >= 0 || c.chain;
			o.place = c.place;
			o.told = c.toldPull;
			if (c.told)
				o.want = 0.0f; // (it is all the hand's word)
			o.toldTo = c.toldPull > 0.0f;
			o.side = c.side;
			o.wary = c.side == OUTNUMBERED && c.decision == prm.hitDecision && wary > 0.2f;
			v.options.push_back(o);
		}
		auto lesson = [&](int category, int decision, const std::string& who, const Expectation& e) {
			MindView::Lesson l;
			l.category = category;
			l.decision = decision;
			l.who = who;
			l.count = e.count;
			l.pats = e.pats;
			l.slaps = e.slaps;
			float good = 0;
			for (int i = 0; i < NUM_DRIVES && i < 17; i++) {
				l.delta[i] = e.delta[i];
				good -= prm.weights[i] * e.delta[i];
			}
			l.value = std::clamp(good * 2.0f, -1.0f, 1.0f);
			v.lessons.push_back(l);
		};
		for (auto& [key, e] : expectations)
			if (e.count > 0)
				lesson(key / 64 - 1, key % 64, "", e);
		for (auto& [who, byDecision] : individuals)
			for (auto& [decision, e] : byDecision)
				if (e.count > 0)
					lesson(-2, decision, who, e);
		for (auto& [key, e] : bySide) {
			MindView::Sided sd;
			sd.category = key / 256 - 1, sd.decision = key / 4 % 64, sd.side = key % 4, sd.count = e.count, sd.seen = e.seen;
			std::copy_n(e.delta.begin(), std::min<size_t>(NUM_DRIVES, 17), sd.delta.begin());
			v.sided.push_back(sd);
		}
		v.beliefs = beliefs();
		// where it has been: the place map's cells, with the time it was last
		// in the wider stretch around each
		for (auto& [cell, edges] : placeMap) {
			MindView::Spot sp;
			sp.x = cell.first * prm.cellWidth;
			sp.y = cell.second * prm.cellHeight;
			sp.w = prm.cellWidth;
			sp.h = prm.cellHeight;
			float cx = sp.x + sp.w / 2, cy = sp.y + sp.h / 2;
			if (auto it = visited.find({(int)std::floor(cx / prm.visitBinWidth), (int)std::floor(cy / prm.visitBinHeight)}); it != visited.end())
				sp.last = it->second;
			v.visited.push_back(sp);
		}
		for (auto& f : foodPlaces)
			v.food.push_back({f.x, f.y, f.confidence, f.meals, f.tick});
		for (auto& l : links)
			v.rides.push_back({l.x, l.fromY, l.toY, l.uses});
		for (auto& [id, r] : rooms) {
			MindView::PlaceMemory pm;
			pm.room = id;
			pm.x = r.x;
			pm.floor = r.floor;
			pm.visits = r.visits;
			pm.last = r.last;
			pm.ticks = r.ticks;
			pm.felt = r.feelTicks >= prm.feelMinTicks;
			for (int i = 0; i < NUM_DRIVES && i < 17; i++)
				pm.feel[i] = roomFeel(r, i) * prm.favouriteHorizon; // over a stay of favouriteHorizon ticks
			pm.avoided = roomAvoided(r);
			for (int need : {PAIN, COLD, HOT, TIRED, SLEEPY, LONELY})
				if (-roomFeel(r, need) >= prm.favouriteMinEase && !pm.avoided && (!r.water || viewBreathesWater))
					pm.goodFor.push_back(need);
			for (auto& [category, sg] : r.seen)
				pm.things.push_back({category, sg.times});
			for (auto& [who, n] : r.met)
				pm.met.push_back({who, n});
			pm.here = id == roomNow;
			v.places.push_back(pm);
		}
		for (auto& [who, m] : metAt)
			if (float L = longingNow(m, lastTickForView); L >= 0.05f)
				v.longing.push_back({who, L});
		for (auto& m : moodLog)
			v.mood.push_back({m.tick, m.content, m.strongest, m.strength});
		v.outcomes.assign(outcomeLog.begin(), outcomeLog.end());
		return true;
	}

	MindOutput tickChoose(const MindPerception& p) {
		MindOutput out;
		if (pendingPassOver) {
			out.passOver = pendingPassOver;
			pendingPassOver = AgentRef();
		}
		std::array<float, NUM_DRIVES> d = normalize(p.drives);
		// how hard fear and pain strike it (BrainOrgan.h: Resilience)
		d[FEAR] = std::min(1.0f, d[FEAR] * p.brainFearScale);
		d[PAIN] = std::min(1.0f, d[PAIN] * p.brainFearScale);
		bodyHunger = d[HUNGER]; // (as the body has them, before the season and anticipation)
		bodySleepy = d[SLEEPY];
		// Autumn appetite (owner, 2026-11-16: "should they eat more in autumn
		// to get through winter?"; the strength inherited, Temperament.h,
		// SeasonalRhythm): in autumn hunger is felt as if a share of the way
		// to full, so a creature looks for food sooner and eats past its
		// need; its own chemistry stores what it does not burn (glycogen,
		// fat) for the winter, when its body runs slower (Biochemistry.cpp).
		static const bool noSeasons = devenv("OPENC2E_NO_SEASONAL_BIOLOGY") != nullptr; // (to compare)
		if (!noSeasons && p.season == 2) {
			float a = std::min(prm.autumnAppetiteMax, prm.autumnAppetite * p.seasonalStrength);
			d[HUNGER] += (1.0f - d[HUNGER]) * a;
			autumnShare = a;
		} else
			autumnShare = 0.0f;
		// Seasonal behavior (owner, 2026-11-16: "A, B, and E", with "life
		// stage as a mediating factor"; Temperament.h, SeasonalRhythm),
		// each times the creature's seasonal strength and its life stage's
		// weight for that effect:
		// - the breeding season: the sex drive felt stronger in spring, and
		//   weaker in winter (and conceiving likelier in spring, less so in
		//   winter: Breeding.cpp);
		// - winter bonds: loneliness felt stronger in winter (and the
		//   company of creatures it is bonded to warms it in the cold:
		//   Creature.cpp);
		// - winter rest: sleepiness felt stronger in winter;
		// - summer play: the new and untried worth more in summer.
		seasonalCuriosity = 1.0f;
		if (SeasonalRhythm::behaviorOn() && p.season >= 0) {
			float s = std::min(2.0f, p.seasonalStrength);
			auto w = [&](int effect) { return s * SeasonalRhythm::stageWeight(effect, p.stage); };
			if (p.season == 0)
				d[SEX] += (1.0f - d[SEX]) * std::min(0.5f, prm.springSex * w(SeasonalRhythm::SEASON_BREEDING));
			if (p.season == 3) {
				d[SEX] *= std::max(0.2f, 1.0f - prm.winterSexDamp * w(SeasonalRhythm::SEASON_BREEDING));
				d[LONELY] += (1.0f - d[LONELY]) * std::min(0.5f, prm.winterLonely * w(SeasonalRhythm::SEASON_BONDS));
				d[SLEEPY] += (1.0f - d[SLEEPY]) * std::min(0.4f, prm.winterSleepy * w(SeasonalRhythm::SEASON_REST));
			}
			if (p.season == 1)
				seasonalCuriosity = 1.0f + prm.summerPlay * w(SeasonalRhythm::SEASON_PLAY);
		}
		// Anticipating hunger (owner, 2026-11-16, from the citations pass:
		// regulation also acts ahead of need, allostasis; Ramsay & Woods
		// 2014). With food at hand (reachable, within anticipateNear px),
		// and not yet very hungry, hunger is felt a share of the way to full
		// for each cue that a long time without food is coming: dusk (night
		// next; half at night), sleepiness (a sleep is due) and scarcity (it
		// knows at most one good food place). So it eats while it can.
		// OPENC2E_NO_ANTICIPATION turns this off (for comparison).
		{
			static const bool noAnticipation = devenv("OPENC2E_NO_ANTICIPATION") != nullptr;
			if (!noAnticipation && d[HUNGER] < prm.starveAwake) {
				bool foodAtHand = false;
				for (auto& s : p.visible)
					if (s.edible >= prm.foodSeeEdible && s.reachable && s.distance <= prm.anticipateNear) {
						foodAtHand = true;
						break;
					}
				if (foodAtHand) {
					float cues = 0.0f;
					if (p.timeOfDay == 3)
						cues += 1.0f;
					else if (p.timeOfDay == 4)
						cues += 0.5f;
					if (d[SLEEPY] >= 0.5f)
						cues += 1.0f;
					int good = 0;
					for (auto& fp : foodPlaces)
						good += fp.confidence >= 0.5f;
					if (good <= 1)
						cues += 1.0f;
					if (cues > 0.0f)
						d[HUNGER] += (1.0f - d[HUNGER]) * std::min(prm.anticipateMax, prm.anticipate * cues);
				}
			}
		}
		float D = overallDrive(d);
		lastFeltHunger = d[HUNGER];
		lastTickForView = p.tick;

		for (auto& h : habituation)
			h += prm.habituationRecovery * (1.0f - h);

		for (auto& inst : p.newInstincts)
			applyInstinct(p, inst);
		visited[{(int)std::floor(p.x / prm.visitBinWidth), (int)std::floor(p.y / prm.visitBinHeight)}] = p.tick;
		updatePlaceMap(p);
		updatePlaces(p, d);
		learnFromFall(p);
		senseSky(p, d);
		watchOthers(p);
		if (lastTick != 0 && p.tick > lastTick) {
			if (d[HUNGER] >= prm.restlessHunger)
				hungryTicks += (float)(p.tick - lastTick);
			else if (d[HUNGER] < prm.restlessHunger * 0.5f)
				hungryTicks = 0; // fed
		}
		lastTick = p.tick;
		// in or out of the water only once it has lasted waterSettle ticks: a
		// creature against a wall between a water room and a dry one read
		// wet and dry by turns every tick, and learned the device it had just
		// pressed as an exit and a flooder over and over, pressing it on
		// (the gene lab's pumps, owner's screencast 2026-11-13)
		if (p.inRoom && p.inWater != waterRaw) {
			waterRaw = p.inWater;
			waterRawSince = p.tick;
		}
		const bool inWaterSettled = (p.inRoom && waterRaw != wasInWater && p.tick >= waterRawSince + prm.waterSettle) ? waterRaw : wasInWater;
		// (outside every room is not out of the water: a norn that sank
		// through the underground pond's bed learned a button as its exit)
		if (wasInWater && !inWaterSettled && p.inRoom && lastObjectUse.category >= 0 && p.tick < lastObjectUseTick + prm.exitWindow) {
			bool known = false;
			for (auto& e : exits)
				if (e.category == lastObjectUse.category && e.decision == lastObjectUse.decision && std::fabs(e.x - lastObjectUse.x) < 200.0f && std::fabs(e.y - lastObjectUse.y) < prm.sameLevel) {
					e.uses++;
					known = true;
				}
			if (!known) {
				if (exits.size() >= prm.exitMax)
					exits.erase(exits.begin());
				ExitLink e = lastObjectUse;
				e.uses = 1;
				exits.push_back(e);
			}
			MIND_LOG("[homeostat] creature {} t{}: out of the water; remembers {}@{} at {:.0f},{:.0f} as an exit\n", p.creatureId, p.tick,
				actionName(lastObjectUse.decision), lastObjectUse.category, lastObjectUse.x, lastObjectUse.y);
		}
		// (only working a device counts: activate 1 or 2, deactivate; eating
		// or approaching near one taught creatures nonsense flooders)
		if (!wasInWater && inWaterSettled && lastObjectUse.category >= 0 && lastObjectUse.decision >= 1 && lastObjectUse.decision <= 3 && p.tick < lastObjectUseTick + prm.exitWindow) {
			bool known = false;
			for (auto& f : flooders)
				if (f.category == lastObjectUse.category && f.decision == lastObjectUse.decision && std::fabs(f.x - lastObjectUse.x) < prm.flooderNear && std::fabs(f.y - lastObjectUse.y) < prm.sameLevel) {
					f.uses++;
					known = true;
				}
			if (!known) {
				if (flooders.size() >= prm.exitMax)
					flooders.erase(flooders.begin());
				ExitLink f = lastObjectUse;
				f.uses = 1;
				flooders.push_back(f);
			}
			MIND_LOG("[homeostat] creature {} t{}: in the water; remembers {}@{} at {:.0f},{:.0f} as a flooder\n", p.creatureId, p.tick,
				actionName(lastObjectUse.decision), lastObjectUse.category, lastObjectUse.x, lastObjectUse.y);
		}
		wasInWater = inWaterSettled;
		// boat rides
		if (p.riding && !wasRiding) {
			rideStartX = p.x;
			rideDecision = (current.category == prm.boatCategory) ? current.decision : -1;
		} else if (!p.riding && wasRiding && rideDecision >= 0 && std::fabs(dxTo(p, rideStartX)) > prm.boatRide) {
			BoatLink& bl = boatLinks[rideDecision];
			bl.decision = rideDecision;
			bl.dx = (bl.dx * bl.rides + (-dxTo(p, rideStartX))) / (bl.rides + 1);
			bl.rides++;
			MIND_LOG("[homeostat] creature {} t{}: boat ride with {} took it {:.0f} px\n", p.creatureId, p.tick, actionName(rideDecision), -dxTo(p, rideStartX));
		}
		judgeFoodMaker(p);
		// travel links: a device use followed by a ride (or a floor change)
		// that ends somewhere quite different
		if (pendingLink.category >= 0) {
			if (p.riding)
				pendingRode = true;
			float moved = std::fabs(dxTo(p, pendingLink.fromX)) + std::fabs(p.y - pendingLink.fromY);
			bool landed = pendingRode ? !p.riding : std::fabs(p.y - pendingLink.fromY) > prm.minRide;
			// a ride is judged where it ends: a short one (the cave lift by the
			// waterwheel rises only 170 px) used to leave the link pending, and
			// the walk after it, up to linkWindow ticks, was taken for the
			// ride, so "press the lift" came to lead across the world and
			// hungry creatures crowded in its shaft riding it up and down
			// (owner, 2026-11-13)
			bool rideOver = pendingRode && !p.riding;
			// a lift, or a call button, that gave no ride took it nowhere:
			// walking off after a press is not the device's doing
			bool rideOnly = pendingLink.category == prm.liftCategory || pendingLink.category == prm.buttonCategory;
			if (rideOnly && !pendingRode && std::fabs(dxTo(p, pendingLink.fromX)) > prm.atPlace * 2)
				rideOver = true;
			if (rideOnly && !pendingRode)
				landed = false;
			if (landed && moved >= prm.linkMove && p.tick < pendingLinkTick + prm.linkWindow) {
				bool known = false;
				for (auto& tl : travelLinks)
					if (tl.category == pendingLink.category && tl.decision == pendingLink.decision &&
						std::fabs(tl.fromX - pendingLink.fromX) < 200.0f && std::fabs(tl.fromY - pendingLink.fromY) < prm.sameLevel) {
						tl.toX = (tl.toX * tl.uses + p.x) / (tl.uses + 1);
						tl.toY = (tl.toY * tl.uses + p.y) / (tl.uses + 1);
						tl.uses++;
						known = true;
					}
				if (!known) {
					if (travelLinks.size() >= prm.linkMax)
						travelLinks.erase(travelLinks.begin());
					TravelLink tl = pendingLink;
					tl.toX = p.x;
					tl.toY = p.y;
					tl.uses = 1;
					travelLinks.push_back(tl);
				}
				MIND_LOG("[homeostat] creature {} t{}: learned travel link {}@{} from {:.0f},{:.0f} to {:.0f},{:.0f}\n", p.creatureId, p.tick,
					actionName(pendingLink.decision), pendingLink.category, pendingLink.fromX, pendingLink.fromY, p.x, p.y);
				pendingLink.category = -1;
			} else if (rideOver || p.tick >= pendingLinkTick + prm.linkWindow) {
				// a known link that took it nowhere this time: twice, and it is
				// forgotten (a short ride counts: links wrongly learned from one
				// are forgotten this way)
				for (auto it = travelLinks.begin(); it != travelLinks.end(); ++it)
					if (it->category == pendingLink.category && it->decision == pendingLink.decision &&
						std::fabs(it->fromX - pendingLink.fromX) < 200.0f && std::fabs(it->fromY - pendingLink.fromY) < prm.sameLevel) {
						if (++it->fails >= 2) {
							MIND_LOG("[homeostat] creature {} t{}: forgot travel link {}@{} from {:.0f},{:.0f} (it took it nowhere)\n", p.creatureId, p.tick,
								actionName(it->decision), it->category, it->fromX, it->fromY);
							travelLinks.erase(it);
						}
						break;
					}
				pendingLink.category = -1;
			}
		}
		if (blindPending) {
			bool liftSeen = false;
			for (auto& sa : p.visible)
				if (sa.category == prm.liftCategory)
					liftSeen = true;
			if (liftSeen || p.riding || std::fabs(p.y - blindY) > prm.sameLevel)
				blindPending = false; // it brought something
			else if (p.tick > blindTick + prm.blindPressWait) {
				dudButtons.erase(std::remove_if(dudButtons.begin(), dudButtons.end(), [&](auto& d) { return p.tick >= d.until; }), dudButtons.end());
				if (dudButtons.size() < 16)
					dudButtons.push_back({blindX, blindY, p.tick + prm.dudButtonTicks});
				MIND_LOG("[homeostat] creature {} t{}: a call button at {:.0f},{:.0f} brought no lift; no blind presses there for {} ticks\n",
					p.creatureId, p.tick, blindX, blindY, prm.dudButtonTicks);
				blindPending = false;
			}
		}
		if (callPending) {
			bool boatHere = false;
			for (auto& sa : p.visible)
				if (sa.category == prm.boatCategory && sa.reachable)
					boatHere = true;
			bool done = boatHere || p.tick > callPressTick + prm.boatCallWait;
			if (done) {
				CallButton* cb = nullptr;
				for (auto& c : callButtons)
					if (std::fabs(c.x - callPressX) < 200.0f && std::fabs(c.y - callPressY) < prm.sameLevel)
						cb = &c;
				if (!cb) {
					if (callButtons.size() >= 16)
						callButtons.erase(callButtons.begin());
					callButtons.push_back({callPressX, callPressY, 0, 0});
					cb = &callButtons.back();
				}
				(boatHere ? cb->worked : cb->failed)++;
				MIND_LOG("[homeostat] creature {} t{}: pressed a button at {:.0f},{:.0f} to call a boat: {}\n", p.creatureId, p.tick, callPressX, callPressY,
					boatHere ? "the boat came (a boat switch)" : "no boat came");
				callPending = false;
			}
		}
		if (p.riding)
			boatTryDecision = -1; // the press worked
		else if (boatTryDecision >= 0 && p.tick > boatTryTick + prm.boatNoRide) {
			boatFlipUntil = p.tick + prm.boatFlip; // nothing happened: try the other one
			boatTryDecision = -1;
		}
		wasRiding = p.riding;
		bool foodInSight = false;
		// Food out of reach (fruit hanging over the floor, food behind a
		// wall) marks a place it may later be got, but neither renews a
		// place already known nor counts as finding food there: hungry
		// creatures waited for good at the seam corner (room 180) under the
		// tomato plants of room 118, whose fruit hangs about 100 px up,
		// the place renewed at every look (owner, 2026-11-16: "mind gives
		// up waiting"). Arriving and finding only such food halves the
		// place as finding nothing does, so it is given up and others tried.
		static const bool noReachCheck = devenv("OPENC2E_NO_FOOD_REACH_CHECK") != nullptr; // (to compare)
		for (auto& s : p.visible)
			if (s.edible >= prm.foodSeeEdible) {
				// (how sure a sighting makes it: its temperament, Temperament.h,
				// LEARN_PLACES)
				if (s.reachable || noReachCheck) {
					rememberFood(s.x, s.y, p.tick, std::min(1.0f, 0.6f * prm.placeLearning), false, s.category);
					foodInSight = true;
				} else if (!knowsFoodNear(s.x, s.y))
					rememberFood(s.x, s.y, p.tick, std::min(1.0f, prm.unreachableFoodConfidence * prm.placeLearning), false, s.category);
			}
		for (auto& fp : foodPlaces) {
			if (std::fabs(dxTo(p, fp.x)) < prm.foodArrived && std::fabs(fp.y - p.y) < prm.sameLevel && !foodInSight &&
				p.tick >= fp.checked + prm.foodRecheckTicks) {
				fp.confidence *= 0.5f; // came here and found nothing (for now)
				fp.checked = p.tick;
			}
		}
		size_t foodBefore = foodPlaces.size();
		foodPlaces.erase(std::remove_if(foodPlaces.begin(), foodPlaces.end(), [](const FoodPlace& f) { return f.confidence < 0.05f; }), foodPlaces.end());
		if (foodPlaces.size() != foodBefore)
			foodTrip = -1; // indices moved
		for (auto& s : p.visible) {
			places[s.category] = {s.x, s.y, p.tick};
			auto sc = scents.find(s.category);
			if (sc == scents.end() || s.edible > sc->second + 0.05f) {
				scents[s.category] = s.edible;
				applyScent(s.category, s.edible);
			}
		}

		// 7. facial expression from current affect; only sent when it changes
		mood *= prm.moodDecay;
		int face = chooseFace(d, D, p.tick);
		if (face != lastFace) {
			out.expression = face;
			MIND_LOG("[homeostat] creature {} t{}: face {} -> {} (mood {:+.3f}, valence {:+.3f}, Anger {:.2f})\n",
				p.creatureId, p.tick, lastFace, face, mood, valence, d[ANGER]);
			lastFace = face;
		}

		const bool late = (p.handPat || p.handSlap) && touchIsLate(p.tick);
		std::array<float, NUM_DRIVES> touchDid{}, backDid{};
		bool paidBack = false;
		for (auto& s : p.stimuli) {
			stimuliSeen++;
			const bool lateTouch = late && s.numbered && (s.id == 1 || s.id == 3);
			const bool back = !lateTouch && paysBack(p, s);
			paidBack |= back;
			if (!lateTouch)
				struckBack(p, s, back);
			for (int k = 0; k < 4; k++) {
				int c = s.feltChem[k];
				float amt = s.feltAmount[k] / 255.0f;
				if (lateTouch || back) {
					auto& did = lateTouch ? touchDid : backDid;
					if (c >= prm.driveIncreaseChem && c < prm.driveIncreaseChem + NUM_DRIVES)
						did[c - prm.driveIncreaseChem] += amt;
					else if (c >= prm.driveDecreaseChem && c < prm.driveDecreaseChem + NUM_DRIVES)
						did[c - prm.driveDecreaseChem] -= amt;
				} else if (c >= prm.driveIncreaseChem && c < prm.driveIncreaseChem + NUM_DRIVES) {
					felt[c - prm.driveIncreaseChem] += amt;
					feltAny[c - prm.driveIncreaseChem] = true;
				} else if (c >= prm.driveDecreaseChem && c < prm.driveDecreaseChem + NUM_DRIVES) {
					felt[c - prm.driveDecreaseChem] -= amt;
					feltAny[c - prm.driveDecreaseChem] = true;
				} else if (amt > 0 && (c == 140 || c == 141 || c == 143 || c == 144 || c == 145 || (c >= 234 && c <= 239) || c == 170)) {
					// a poison taken in is felt as harm, like a bitter, burning
					// taste (alcohol at half): one bite of the cyanide berries
					// teaches the creature to leave them alone
					felt[PAIN] += amt * (c == 170 ? 0.5f : 1.0f) * prm.poisonPain;
					feltAny[PAIN] = true;
				}
			}
			if (s.numbered)
				MIND_LOG("[homeostat] creature {} stimulus {} #{}\n", p.creatureId, s.command, s.id);
			else
				MIND_LOG("[homeostat] creature {} stimulus {} chems {}:{} {}:{} {}:{} {}:{}\n", p.creatureId, s.command,
					s.chem[0], s.amount[0], s.chem[1], s.amount[1], s.chem[2], s.amount[2], s.chem[3], s.amount[3]);
		}

		if (paidBack)
			learnPayBack(p, backDid);

		if (p.handPat || p.handSlap) {
			viewTouch = MindView::Touch();
			viewTouch.tick = p.tick;
			viewTouch.pat = p.handPat;
			viewTouch.slap = !p.handPat;
			if (late) {
				learnLateTouch(p.handPat, touchDid);
				viewTouch.category = lastDone.category;
				viewTouch.decision = lastDone.decision;
				viewTouch.who = lastDone.who;
				viewTouch.doing = true;
				MIND_LOG("[homeostat] creature {} t{}: {} for {}@{} {}, {} ticks after it\n", p.creatureId, p.tick, p.handPat ? "TICKLED" : "SLAPPED", actionName(lastDone.decision), lastDone.category,
					lastDone.who, p.tick - lastDone.tick);
			} else if (inEpisode) {
				(p.handPat ? touchPats : touchSlaps)++;
				viewTouch.category = current.seekCategory >= 0 ? current.seekCategory : current.category;
				viewTouch.decision = current.decision;
				viewTouch.who = current.who;
				viewTouch.travel = current.seekCategory >= 0;
				viewTouch.doing = true;
				MIND_LOG("[homeostat] creature {} t{}: {} during {}@{} {}\n", p.creatureId, p.tick, p.handPat ? "TICKLED" : "SLAPPED", actionName(current.decision), current.category, current.who);
			}
		}

		if (!p.actions || p.actions->empty())
			return out;

		// The body's drives read all zero until its chemistry has run once
		// (just born or just loaded): nothing to decide or learn from yet.
		if (!drivesSeen) {
			bool any = false;
			for (auto v : p.drives)
				any = any || v != 0;
			if (!any)
				return out;
			drivesSeen = true;
		}

		// hunger, water, or a place or need that has just woken it keep it
		// from dropping off where it stands, as they keep it from choosing
		// sleep (it dropped off and was woken again every second or so)
		out.resistSleep = p.tick < wokenUntil || badSleepAt(p) || starvingAwake(d) || bedtimeHungry(d) || (p.inWater && !p.breathesWater) || dryingAwake(p) || p.flying; // (and not on the wing: it lands first)

		// Dropped off where it stood: a very sleepy body's own reflex (event
		// 69, which interrupts whatever it was doing). It is a sleep like any
		// other: let it sleep. (Not noticed before, the mind's next choice woke
		// it within a second or two, as sleepy as ever, and a tired norn's day
		// was three seconds of sleep, one thing done, three seconds of sleep;
		// reported 2026-11-22.)
		if (p.dozing && !(inEpisode && current.category < 0 && current.decision == prm.sleepDecision)) {
			if (inEpisode)
				endEpisode(p, d, D, "dropped off");
			current = Candidate{};
			current.category = -1;
			current.decision = prm.sleepDecision;
			inEpisode = true;
			fellAsleep = false;
			episodeNudges.clear();
			episodeApprovalStart = approvalNow(p);
			episodeAgent = AgentRef();
			episodeTicks = 0;
			closest = 1e9f;
			lastProgress = 0;
			episodeWalledStart = p.walledCount;
			episodeStartX = startX = p.x;
			episodeStartY = startY = p.y;
			startDrives = sleepStartDrives = d;
			bedHunger = bodyHunger;
			startD = D;
			felt.fill(0.0f);
			feltAny.fill(false);
			touchPats = touchSlaps = 0;
			MIND_LOG("[homeostat] creature {} t{}: dropped off to sleep\n", p.creatureId, p.tick);
			thinkAbout(p, current, out);
			return out;
		}

		// Asleep: let the sleep script run unless something urgent wakes us.
		if (inEpisode && current.category < 0 && current.decision == prm.sleepDecision) {
			episodeTicks++;
			int urgent = wakeReason(d);
			// asleep in water (it rose round the creature, or it dozed off in
			// the shallows): wake at once, as for suffocation; two batch norns
			// drowned asleep in the seas. (Not one that breathes water, which may
			// choose to sleep in it: MerNorns and frog norns were woken within a
			// second of dropping off there; a player's report, 2026-12-21)
			if (p.inWater && !p.breathesWater && urgent < 0)
				urgent = SUFFOCATE;
			if (p.asleep)
				fellAsleep = true;
			bool done = p.actionFinished && episodeTicks > 1;
			if (!done && urgent < 0 && episodeTicks < prm.maxSleepTicks)
				return out;
			if (done && !fellAsleep && episodeTicks <= prm.refusedSleepTicks) {
				noSleepUntil = std::max(noSleepUntil, (unsigned int)(p.tick + prm.noSleepAfterRefusal));
				MIND_LOG("[homeostat] creature {} t{}: sleep refused (not tired enough); not offered for {} ticks\n", p.creatureId, p.tick,
					prm.noSleepAfterRefusal);
				sleepRefused = true; // not a sleep: nothing to learn about sleeping
			}
			// lay down only to rest (tired but not sleepy, sleep.cos): not a
			// sleep either. Learned as one, a few rests taught a norn that
			// sleep does not cure sleepiness, and it stopped choosing it
			// (reported 2026-11-22)
			if (done && !fellAsleep)
				sleepRefused = true;
			endEpisode(p, d, D, done ? "finished" : urgent >= 0 ? DRIVE_NAMES[urgent] : "time");
			sleepRefused = false;
			if (urgent >= 0) {
				MIND_LOG("[homeostat] creature {} t{}: woken by {}\n", p.creatureId, p.tick, DRIVE_NAMES[urgent]);
				noSleepUntil = wokenUntil = p.tick + prm.noSleepAfterWaking;
				if (urgent == COLD || urgent == HOT) {
					badSleepX = p.x;
					badSleepY = p.y;
					badSleepUntil = p.tick + prm.badSleepTicks;
				}
			}
		}

		// Spoken to, or touched by the hand: think again what to do (a choice
		// like any other: a starving creature may well go on eating)
		fadeProvisional(p);
		if (p.heardAge >= 0 && (lastHeardAge < 0 || p.heardAge < lastHeardAge) && p.answeredNeed >= 0)
			takeAdvice(p, d); // (an answer to a need it spoke of)
		if (advice.need >= 0 && !advice.followed && p.tick > advice.tick + (unsigned int)prm.adviceTicks) {
			if (adviceWatched())
				fmt::print("[homeostat] creature {} t{}: ADVICE not taken up ({} category {})\n", p.creatureId, p.tick, actionName(advice.decision), advice.category);
			advice = Advice();
		}
		if (p.heardAge < 0 || p.heardAge < lastHeardAge)
			heardDone = 0; // something new said
		const bool toldAnew = p.heardAge >= 0 && p.heardVerb >= 0 && (lastHeardAge < 0 || p.heardAge < lastHeardAge);
		lastHeardAge = p.heardAge;
		if (toldAnew) {
			viewToldVerb = p.heardVerb, viewToldNoun = p.heardNoun, viewToldAt = p.tick;
			const bool known = std::any_of(nudges.begin(), nudges.end(), [&](const Nudge& n) { return std::find(n.verbs.begin(), n.verbs.end(), p.heardVerb) != n.verbs.end(); });
			viewToldHow = known ? MindView::TOLD_WAITING : MindView::TOLD_NO_INSTINCT;
			if (devenv("OPENC2E_WATCH_OBEY"))
				fmt::print("[homeostat] creature {} t{}: TOLD verb {} noun {}, while {} {} category {}; {}{}{}{}{}{} at {:.0f},{:.0f}\n", p.creatureId, p.tick, p.heardVerb, p.heardNoun, inEpisode ? "doing" : "done with", actionName(current.decision), current.category,
					known ? "an instinct for it" : "NO INSTINCT for it",
					p.riding ? ", riding" : "", p.flying ? ", flying" : flew ? ", has flown" : "", p.inWater ? ", in water" : "", p.asleep ? ", asleep" : "", p.dozing ? ", dozing" : "", p.x, p.y);
		}
		if (p.calledAge < 0 || p.calledAge > 2)
			calledIn = false;
		else if (!calledIn) {
			calledIn = true;
			if (inEpisode && !p.riding && !p.inWater && !p.asleep && !(current.category < 0 && current.decision == prm.sleepDecision))
				endEpisode(p, d, D, "called");
		}
		// (an order in words alone does not turn its eyes, so it is no call)
		if (toldAnew && prm.toldInterrupts > 0.0f && inEpisode && !p.riding && !p.inWater && !p.asleep && !(current.category < 0 && current.decision == prm.sleepDecision) && viewToldHow != MindView::TOLD_NO_INSTINCT)
			endEpisode(p, d, D, "told");
		// praise and blame for doing as it was told, or for not listening
		// (a "yes" or "no" it knows counts as a pat or slap, by half)
		if (p.handPat || p.handSlap || p.wordPraise != 0) {
			const float praise = p.handPat ? 1.0f : p.handSlap ? -1.0f : p.wordPraise;
			if (!obeyed.empty() && p.tick < obeyedTick + prm.praiseTicks) {
				for (size_t i : obeyed)
					if (i < nudges.size())
						nudges[i].approvalSum += praise;
				obeyed.clear();
			} else if (praise < 0 && p.heardVerb >= 0 && p.heardAge >= 0 && p.heardAge < prm.praiseTicks)
				for (auto& n : nudges)
					if (std::find(n.verbs.begin(), n.verbs.end(), p.heardVerb) != n.verbs.end())
						n.approvalSum += 0.5f * -praise;
		}

		// Is the current episode over?
		if (inEpisode) {
			episodeTicks++;
			// in the air: until it lands (learnFlights). It never set off
			// (nothing came of it in 3 ticks): not tried again for a while
			if (p.flying || flew)
				return out;
			if (current.fly) {
				if (!flightLanded && episodeTicks <= 3)
					return out;
				if (!flightLanded)
					flightFailed(p, current.flyX, current.flyY);
				endEpisode(p, d, D, flightLanded ? "landed" : "did not set off");
			}
			flightLanded = false;
		}
		if (p.flying || flew)
			return out;
		if (inEpisode) {
			if (current.looking && (p.calledAge < 0 || p.calledAge >= callSpan(prm, p, d)))
				endEpisode(p, d, D, "looked");
		}
		if (inEpisode) {
			bool objectGone = current.category >= 0 && !isVisible(p, current.category);
			// or another of its kind in its place: the engine sees one thing
			// of each kind, and when the one acted on is gone (eaten) or out
			// of sight it takes up another, which the creature then walked to
			// though it might be out of reach (on a ledge above, past a
			// wall); a third of meals ended "stalled", many after the meal
			// itself had been eaten (2026-11-14)
			// (developer aid: OPENC2E_NO_STALLFIX=1 turns this and the
			// "helped" exception below off, for comparison)
			static const bool noStallFix = devenv("OPENC2E_NO_STALLFIX") != nullptr;
			if (current.category >= 0 && !objectGone && episodeAgent && !noStallFix) {
				bool same = false;
				for (auto& s : p.visible)
					if (s.category == current.category && s.agent == episodeAgent)
						same = true;
				objectGone = !same;
			}
			// (a swim to a room goes on when the walk it began as is done)
			const bool dive = current.diveRoom >= 0 && p.swimming;
			bool finished = p.actionFinished && episodeTicks > 1 && !dive;
			int limit = dive ? current.diveTicks : current.category >= 0 ? prm.maxObjectEpisodeTicks : prm.maxEpisodeTicks;
			bool stalled = false;
			if (current.category >= 0 && !objectGone) {
				float dist = 0;
				for (auto& s : p.visible)
					if (s.category == current.category)
						dist = s.distance;
				if (dist < closest - 5.0f) {
					closest = dist;
					lastProgress = episodeTicks;
				} else if (episodeTicks - lastProgress >= prm.stallTicks) {
					stalled = true;
					// developer aid: OPENC2E_WATCH_STALLS prints each stalled
					// action on an object: where both were and how far it got
					static const bool watchStalls = devenv("OPENC2E_WATCH_STALLS") != nullptr;
					if (watchStalls)
						for (auto& s : p.visible)
							if (s.category == current.category)
								fmt::print("[homeostat] creature {} t{}: STALL {}@{} creature {:.0f},{:.0f} (from {:.0f},{:.0f}) target {:.0f},{:.0f} dx {:.0f} dy {:.0f} dist {:.0f} closest {:.0f} reachable {} edible {:.2f} walled {}\n",
									p.creatureId, p.tick, actionName(current.decision), current.category, p.x, p.y, episodeStartX, episodeStartY, s.x, s.y,
									s.x - p.x, s.y - p.y, s.distance, closest, s.reachable ? 1 : 0, s.edible, p.walledCount - episodeWalledStart);
				}
			}
			// Walking into a wall, whatever the action (owner, 2026-11-13:
			// creatures paced into walls for long spells). The blocked-way
			// memory knew only its own walks east and west; walking up to
			// something on the far side of a wall (another creature, food, a
			// smell, or a genome action that walks to whatever it last
			// noticed) went on into the wall. Pushed back twice in one
			// action: it stops, keeps away from walking that way here for a
			// while, and an object it was walking to is passed over.
			bool walled = p.walledCount >= episodeWalledStart + 2 && (p.walledDir == 10 || p.walledDir == 11);
			// A walk's bumps behind it, with no way made toward that side, are
			// the creature turning at a wall, not a wall ahead: one standing
			// against a wall swings its foot past it as it turns to walk away,
			// and both ways were marked blocked there, so it never left.
			// Creatures starved pinned to the east wall of the ledge under the
			// east dock (room 14, x 6320), 4-5 of them at all times (owner,
			// 2026-11-16). Turning itself moves a creature's middle 14-20 px.
			// A creature whose "west" walk really goes east (its genes) makes
			// way that side first (200 px seen), and is still caught as before.
			{
				int walkDir = current.decision == 26 ? 10 : current.decision == 27 ? 11 : current.decision;
				static const bool noTurnBump = devenv("OPENC2E_NO_TURN_BUMP") != nullptr; // (to compare)
				if (walled && !noTurnBump && current.category < 0 && (walkDir == 10 || walkDir == 11) && p.walledDir != walkDir) {
					float towardBump = p.walledDir == 11 ? -dxTo(p, episodeStartX) : dxTo(p, episodeStartX);
					if (towardBump < prm.turnBumpWay)
						walled = false;
				}
			}
			if (walled && !finished) {
				noteBlocked(p, p.walledDir);
				// and the walk itself, if it was one: which way a creature's
				// travel actions go depends on its genes (some norns' "west"
				// walks east), so blocking only the way it was going left the
				// same action free; norns in the gene lab's lower room walked
				// into its end walls about 150 times a minute each
				if ((current.decision == 10 || current.decision == 11) && current.category < 0 && current.decision != p.walledDir)
					noteBlocked(p, current.decision);
				if (current.category >= 0 && episodeAgent && !current.chain)
					pendingPassOver = episodeAgent;
				// the place map's ways out of here that go that way count it
				// as a failure (twice over: a wall is plain), so a way wrongly
				// learned through the rock is soon left out of routes planned
				// from elsewhere too; one through a door that was shut comes
				// back as it is walked again
				if (auto it = placeMap.find(cellOf(p.x, p.y)); it != placeMap.end())
					for (auto& e : it->second)
						if (e.dir == p.walledDir)
							e.fails += 2;
				MIND_LOG("[homeostat] creature {} t{}: {}@{} walked into a wall going {} at x {:.0f}; stops\n", p.creatureId, p.tick,
					actionName(current.decision), current.category, p.walledDir == 10 ? "west" : "east", p.x);
				endEpisode(p, d, D, "walled", true);
			} else if (shoreStop(p)) {
				endEpisode(p, d, D, "water ahead");
			} else if (dive && std::hypot(dxTo(p, current.diveX), current.diveY - p.y) < 45.0f) {
				endEpisode(p, d, D, "swam there");
			} else if (dive && episodeTicks >= limit) {
				exploreBlockedUntil[current.diveRoom] = p.tick + prm.blockedTicks * 8;
				endEpisode(p, d, D, "did not swim there");
			} else if (!std::isnan(current.stopX) && current.category < 0 &&
					   (std::fabs(dxTo(p, current.stopX)) < 20.0f || (wrapD(current.stopX - episodeStartX) > 0) != (dxTo(p, current.stopX) > 0))) {
				// (at the lift, or past it: a walk ran its time and overshot,
				// and the frog paced to and fro past the lift at x 3589)
				endEpisode(p, d, D, "arrived");
			} else if (finished || objectGone || stalled || episodeTicks >= limit) {
				endEpisode(p, d, D, finished ? "finished" : objectGone ? "object gone" : stalled ? "stalled" : "time", stalled);
			} else {
				return out; // let the current action run
			}
		}

		// Riding a lift (or another vehicle): stay put until it lets us off,
		// then remember where it took us.
		if (p.riding) {
			chosenLift = ChosenLift();
			if (!riding) {
				riding = true;
				rideFromX = p.x;
				rideFromY = p.y;
			}
			return out;
		}
		if (riding) {
			riding = false;
			learnRide(p);
		}

		// Choose the next action.
		std::vector<Candidate> candidates = evaluate(p, d, D);
		if (p.tick < noSleepUntil || badSleepAt(p) || (p.inWater && !p.breathesWater) || starvingAwake(d) || bedtimeHungry(d) || dryingAwake(p)) // (never sleep in water, unless it breathes it)
			candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
								 [&](const Candidate& c) { return c.category < 0 && c.decision == prm.sleepDecision; }),
				candidates.end());
		if (!p.inWater && !flooders.empty())
			candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](const Candidate& c) { return isFlooder(p, c.category, c.decision); }),
				candidates.end());
		// a walk found blocked here, whatever it is for: food, smell and
		// route trips chose their walk without asking, and a starving norn in
		// the gene lab's lower room walked east into its end wall for good,
		// food being somewhere east (2026-11-13)
		candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](const Candidate& c) {
			return c.category < 0 && (c.decision == 10 || c.decision == 11) && (isBlocked(p, c.decision) || wallAhead(p, c.decision));
		}), candidates.end());
		if (!futile.empty()) {
			futile.erase(std::remove_if(futile.begin(), futile.end(), [&](const Futile& f) { return p.tick >= f.until; }), futile.end());
			candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](const Candidate& c) { return isFutile(p, c.category, c.decision); }),
				candidates.end());
		}
		senseCrowds(p, d, D, candidates);
		if (candidates.empty())
			return out;
		if (p.heardVerb >= 0 && p.heardAge >= 0 && p.heardAge < heardSpan(p) && (viewToldHow == MindView::TOLD_WAITING || viewToldHow == MindView::TOLD_CANNOT))
			viewToldHow = std::any_of(candidates.begin(), candidates.end(), [](const Candidate& c) { return c.toldPull > 0.0f; }) ? MindView::TOLD_OUTWEIGHED : MindView::TOLD_CANNOT;
		if (p.heardVerb >= 0 && p.heardAge >= 0 && p.heardAge < heardSpan(p) && devenv("OPENC2E_WATCH_OBEY")) {
			// (what it was told to do, beside the best of the rest)
			const Candidate *asTold = nullptr, *other = nullptr;
			for (auto& c : candidates) {
				const bool told = c.told || std::any_of(nudges.begin(), nudges.end(), [&](const Nudge& n) { return !n.verbs.empty() && nudgeHolds(n, p, c.category, c.decision); });
				const Candidate*& best = told ? asTold : other;
				if (!best || c.score > best->score)
					best = &c;
			}
			fmt::print("[homeostat] creature {} t{}: WEIGHS verb {} noun {} ({} ago): {}; best other {} category {} {:.3f} ({})\n", p.creatureId, p.tick, p.heardVerb, p.heardNoun, p.heardAge,
				asTold ? fmt::format("as told, category {}, {:.3f}", asTold->category, asTold->score) : std::string("CANNOT do it here"), other ? actionName(other->decision) : "-", other ? other->category : -1, other ? other->score : 0.0f, other ? other->urge + other->place : "");
			if (!asTold) {
				std::string seen;
				for (auto& s : p.visible)
					seen += fmt::format(" {}@{:.0f},{:.0f}{}{}{}", s.category, s.x - p.x, s.y - p.y, s.reachable ? "" : " unreachable", s.activatable ? "" : " fixed", s.eatable ? "" : " inedible");
				fmt::print("[homeostat] creature {} t{}: SEES{}\n", p.creatureId, p.tick, seen);
			}
		}
		auto foodWalk = [](const Candidate& c) { return c.category < 0 && (c.decision == 10 || c.decision == 11) && (c.food || c.scent || c.forage) && !c.route; };
		if (foodWalkDir != 0 && p.tick <= foodWalkTick + prm.turnBackTicks && !isBlocked(p, foodWalkDir) && !wallAhead(p, foodWalkDir))
			for (auto& c : candidates)
				if (foodWalk(c) && c.decision != foodWalkDir)
					c.score -= prm.turnBackCost;
		Candidate choice = pick(candidates, D);
		if (foodWalk(choice)) {
			if (foodWalkDir != 0 && choice.decision != foodWalkDir && p.tick <= foodWalkTick + prm.turnBackTicks)
				MIND_LOG("[homeostat] creature {} t{}: turns back on its food walk\n", p.creatureId, p.tick);
			foodWalkDir = choice.decision;
			foodWalkTick = p.tick;
		}
		noteChoiceForView(candidates, choice, d, D);
		// Asleep but not choosing to sleep (an interrupted sleep script, or
		// a world saved mid-sleep): wake up first, or no other action can run.
		bool chooseSleep = choice.category < 0 && choice.decision == prm.sleepDecision;
		if (p.asleep && !chooseSleep)
			out.sleep = 0;
		logChoice(p, choice, candidates, D);
		if (static const bool watchQuirks = devenv("OPENC2E_WATCH_QUIRKS") != nullptr; watchQuirks) {
			auto ofQuirk = [](const Candidate& c) { return c.urge.rfind("quirk:", 0) == 0 ? c.urge.substr(6) : c.place.rfind("quirk:", 0) == 0 ? c.place.substr(6) : std::string(); };
			if (const std::string q = ofQuirk(choice); !q.empty())
				fmt::print("* QUIRKS {} CHOSE {} {} on {}\n", p.self, q, choice.decision, choice.category);
			else if (!p.quirkWishes.empty()) {
				const Candidate* best = nullptr;
				for (auto& c : candidates)
					if (!ofQuirk(c).empty() && (!best || c.score > best->score))
						best = &c;
				fmt::print("* QUIRKS {} INSTEAD OF {} ({:.3f} of {:.3f}) {} on {} {} ({:.3f}) at {:.0f},{:.0f} for {:.0f},{:.0f} room {:.2f} hunger {:.2f} pain {:.2f} cold {:.2f} hot {:.2f} fear {:.2f} sleepy {:.2f} tired {:.2f} thirst {:.2f}\n", p.self, p.quirkWishes[0].quirk, best ? best->score : -1.0f, p.quirkWishes[0].want, choice.decision, choice.category, choice.urge, choice.score, p.x, p.y, p.quirkWishes[0].x, p.quirkWishes[0].y, quirkRoom(d, p.quirkWishes[0].fear), d[HUNGER], d[PAIN], d[COLD], d[HOT], d[FEAR], d[SLEEPY], d[TIRED], d[THIRST]);
			}
			for (auto& q : p.quirkPulls)
				if (q.category == choice.category && q.decision == choice.decision)
					fmt::print("* QUIRKS {} CHOSE {} {} on {}\n", p.self, q.by > 0 ? "taste" : "distaste", choice.decision, choice.category);
		}
		thinkAbout(p, choice, out);
		if (choice.urge.rfind("bring:", 0) == 0 && choice.decision == 6)
			bringPickupCategory = choice.category;
		if (choice.urge.rfind("tend:", 0) == 0 && choice.decision == 1 && !choice.who.empty()) {
			tendedUntil[choice.who] = p.tick + prm.tendAgain;
			if (devenv("OPENC2E_WATCH_TEND"))
				fmt::print("[homeostat] creature {} t{}: TEND tickles {}\n", p.creatureId, p.tick, choice.who);
		}

		// (only working the lift can take a creature up or down: activate 1
		// or 2, deactivate; see learnRide)
		if (choice.category == prm.liftCategory && ((choice.decision >= 1 && choice.decision <= 3) || devenv("OPENC2E_KEEP_BADLINKS")))
			lastLiftDecision = choice.decision;
		if (choice.place == "leave:Hunger") {
			starveLeaveTick = p.tick;
			starveLeaveX = p.x;
			starveLeaveY = p.y;
		}
		if (advice.need >= 0 && !advice.followed && p.tick <= advice.tick + (unsigned int)prm.adviceTicks && choice.category == advice.category &&
			wordOf(choice.decision) == wordOf(advice.decision)) {
			advice.followed = true;
			// (the young say the plan to themselves)
			if ((int)p.stage == 1 || (int)p.stage == 2) {
				ackSay = "self";
				ackDecision = choice.decision;
				ackCategory = choice.category;
				ackUntil = p.tick + (unsigned int)prm.ackTicks;
			}
			if (adviceWatched())
				fmt::print("[homeostat] creature {} t{}: ADVICE taken up after {} ticks: {} category {}\n", p.creatureId, p.tick, p.tick - advice.tick, actionName(choice.decision), choice.category);
		}
		// (marked for achievements: the Shee statue sought when troubled, an
		// ettin's egg put down at the incubator)
		if (choice.category == Language::SHEE_KIND && (d[FEAR] > 0.4f || d[LONELY] > 0.4f || d[PAIN] > 0.4f))
			pendingHappened.push_back("shees_shelter");
		if (choice.urge == "bring:incubator:drop" && p.carryingCategory == 5 && p.genus == 2) // (the genus gene: an ettin)
			pendingHappened.push_back("special_delivery");
		if (choice.urge.rfind("join:", 0) == 0)
			pendingHappened.push_back("all_for_one");
		if (choice.who.rfind("leaving ", 0) == 0)
			pendingHappened.push_back("better_part_of_valour");
		current = choice;
		if (static const bool watch = devenv("OPENC2E_WATCH_TEND") != nullptr; watch && (current.urge.rfind("join:", 0) == 0 || current.who.rfind("leaving ", 0) == 0))
			fmt::print("* {} {} t{}: {} ({})\n", current.who.rfind("leaving ", 0) == 0 ? "LEAVE" : "JOIN", p.self, p.tick, current.who, current.urge);
		standersBy.clear();
		if (choice.decision == prm.hitDecision && choice.side >= 0)
			if (const SeenAgent* other = seenWho(p, choice.who))
				for (auto& s : p.visible)
					if (onItsSide(*other, s))
						standersBy.push_back(s.who);
		// (developer aid: what each flight chosen is for, and the best choice on foot)
		if (static const bool watch = devenv("OPENC2E_WATCH_FLIGHT") != nullptr; watch && choice.fly) {
			const Candidate* foot = nullptr;
			for (auto& c : candidates)
				if (!c.fly && (!foot || c.score > foot->score))
					foot = &c;
			fmt::print("* WATCH FLIGHT creature {} t{} CHOOSES to fly to {:.0f},{:.0f} from {:.0f},{:.0f} for {}{} (score {:.4f}; best on foot {} {:.4f}; bored {:.2f} hungry {:.2f} tired {:.2f})\n", p.creatureId, p.tick, choice.flyX, choice.flyY, p.x, p.y,
				choice.place.empty() ? "a trip" : choice.place, choice.food ? ", food" : "", choice.score, foot ? actionName(foot->decision) : "-", foot ? foot->score : 0.0f, d[BORED], d[HUNGER], d[TIRED]);
		}
		// at the water's edge, setting off across a crossing it knows
		if (choice.swimLink >= 0 && choice.swimLink < (int)swimLinks.size() && !p.inWater && std::fabs(dxTo(p, swimLinks[choice.swimLink].fromX)) <= prm.atPlace) {
			swimTrip = choice.swimLink;
			swimTripFrom = p.tick;
			MIND_LOG("[homeostat] creature {} t{}: sets off across the water from {:.0f},{:.0f} for {:.0f},{:.0f}\n", p.creatureId, p.tick, p.x, p.y, swimLinks[swimTrip].toX, swimLinks[swimTrip].toY);
			if (devenv("OPENC2E_WATCH_SWIM"))
				fmt::print("* WATCH SWIM creature {} CROSSING sets off from {:.0f},{:.0f} for {:.0f},{:.0f} (used {}, failed {})\n", p.creatureId, p.x, p.y, swimLinks[swimTrip].toX, swimLinks[swimTrip].toY, swimLinks[swimTrip].uses, swimLinks[swimTrip].fails);
		}
		inEpisode = true;
		fellAsleep = false;
		episodeNudges.clear();
		for (size_t i = 0; i < nudges.size(); i++)
			if (nudgeHolds(nudges[i], p, choice.category, choice.decision) || (choice.told && nudges[i].verbs.size() == 1 && nudges[i].verbs[0] == p.heardVerb)) {
				episodeNudges.push_back(i);
				if (!nudges[i].verbs.empty()) {
					if (obeyedTick != p.tick)
						obeyed.clear();
					obeyed.push_back(i);
					obeyedTick = p.tick;
					viewToldHow = MindView::TOLD_OBEYED;
					pendingHappened.push_back("do_as_told");
					if (choice.told && choice.fly)
						pendingHappened.push_back("cleared_for_take_off");
					else if (choice.told && p.swimming)
						pendingHappened.push_back("everybody_in");
					if (devenv("OPENC2E_WATCH_OBEY"))
						fmt::print("[homeostat] creature {} t{}: OBEYS {} (effect {:+.2f}, {} tries)\n", p.creatureId, p.tick, actionName(choice.decision), nudges[i].effect(), nudges[i].tries);
				}
			}
		current.looking = choice.decision == 0 && choice.category >= 0 && choice.category == p.calledCategory && p.calledAge >= 0 && p.calledAge < callSpan(prm, p, d);
		if (current.looking && devenv("OPENC2E_WATCH_OBEY"))
			fmt::print("[homeostat] creature {} t{}: LOOKS at category {} ({}, held {} mind ticks; pain {:.2f} fear {:.2f} hunger {:.2f} thirst {:.2f} sleepy {:.2f} cold {:.2f} hot {:.2f})\n", p.creatureId, p.tick, choice.category,
				p.calledToLook ? "a look" : "a call", callSpan(prm, p, d), d[PAIN], d[FEAR], d[HUNGER], d[THIRST], d[SLEEPY], d[COLD], d[HOT]);
		episodeApprovalStart = approvalNow(p);
		if (choice.blindPress && !blindPending) {
			blindPending = true;
			blindX = p.x;
			blindY = p.y;
			blindTick = p.tick;
		}
		episodeAgent = AgentRef();
		if (choice.category >= 0)
			for (auto& s : p.visible)
				if (s.category == choice.category)
					episodeAgent = s.agent;
		// (only working a device can take a creature somewhere: activate 1 or
		// 2, deactivate. A grendel that ate the airlock's land door and was
		// soon let out far away learned "eat the door" as a way to travel,
		// and bit it for ever on its food trips; owner, 2026-11-10)
		if ((choice.category == prm.boatCategory || std::find(prm.escapeDevices.begin(), prm.escapeDevices.end(), choice.category) != prm.escapeDevices.end()) &&
			choice.decision >= 1 && choice.decision <= 3) {
			// working the same device again from the same spot while the last
			// try is still being judged: that try goes on being judged (a
			// creature pressing the west lab's fish-egg machine every few
			// ticks as a route step restarted the judging each time, so its
			// wrong link was never forgotten: 55 presses in a row, 5 eggs
			// each; 2026-11-14)
			bool again = pendingLink.category == choice.category && pendingLink.decision == choice.decision &&
				std::fabs(dxTo(p, pendingLink.fromX)) < 200.0f && std::fabs(p.y - pendingLink.fromY) < prm.sameLevel;
			if (!again) {
				pendingLink = {p.x, p.y, 0, 0, choice.category, choice.decision, 0};
				pendingLinkTick = p.tick;
				pendingRode = false;
			}
		}
		if (choice.boatCall) {
			callPressX = p.x;
			callPressY = p.y;
			callPressTick = p.tick;
			callPending = true;
		}
		if (choice.category == prm.boatCategory && boatTryDecision < 0) {
			boatTryDecision = choice.decision;
			boatTryTick = p.tick;
		}
		if (choice.category >= 0 && std::find(prm.escapeDevices.begin(), prm.escapeDevices.end(), choice.category) != prm.escapeDevices.end()) {
			// (only devices can be exits: leaving the water just after hitting a
			// norn taught one creature that hitting norns is a way out)
			lastObjectUse = {p.x, p.y, choice.category, choice.decision, 0};
			lastObjectUseTick = p.tick;
		}
		// food makers: a device (not food, not a creature) worked: is food
		// made by it? (working the same one again while it is judged goes on
		// being judged, from the first)
		// (not a way of getting about: lifts, their buttons, doors, boats.
		// Food comes and goes with them: lift buttons were "learned" as food
		// makers from what riders brought. A plant shaken for its fruit, or
		// the west lab's pump of fish eggs, is.)
		const bool getsAbout = choice.category == prm.boatCategory ||
			std::find(prm.escapeDevices.begin(), prm.escapeDevices.end(), choice.category) != prm.escapeDevices.end();
		if (choice.category >= 0 && !getsAbout && choice.decision >= 1 && choice.decision <= 3 && episodeAgent.get())
			for (auto& s : p.visible)
				if (s.agent == episodeAgent && s.who.empty() && s.edible < 0.05f) {
					bool again = pendingMaker.category == choice.category && pendingMaker.decision == choice.decision &&
						std::fabs(wrapD(s.x - pendingMaker.x)) < 60.0f && std::fabs(s.y - pendingMaker.y) < 60.0f;
					if (!again) {
						pendingMaker = {s.x, s.y, choice.category, choice.decision, 0, 0};
						pendingMakerTick = p.tick;
						makerReached = false;
						makerFoodBefore.clear();
					}
					break;
				}
		episodeTicks = 0;
		closest = 1e9f;
		lastProgress = 0;
		episodeWalledStart = p.walledCount;
		episodeStartX = p.x;
		episodeStartY = p.y;
		startDrives = d;
		startD = D;
		startX = p.x;
		startY = p.y;
		felt.fill(0.0f);
		feltAny.fill(false);
		touchPats = touchSlaps = 0;
		if (chooseSleep)
			sleepStartDrives = d;
			bedHunger = bodyHunger;

		if (choice.category >= 0)
			out.attentionCategory = choice.category;
		if (choice.target)
			out.attentionAgent = choice.target;
		out.decision = choice.decision;
		// developer aid: OPENC2E_WATCH_KINDS prints each choice made for a
		// "bring" urge (Kinds.h)
		static const bool watchKinds = devenv("OPENC2E_WATCH_KINDS") != nullptr;
		if (watchKinds && choice.urge.rfind("bring:", 0) == 0)
			fmt::print("* KINDS creature {} t{}: {} ({} on category {}) at {:.0f},{:.0f}, carrying {}\n", p.creatureId, p.tick, choice.urge, actionName(choice.decision),
				choice.category, p.x, p.y, p.carryingCategory);
		return out;
	}

	// a dream of an action that went well (Dreams.h): its expectation moves a
	// little toward what happened then; only one already learned
	void rehearse(int category, int decision, const std::array<float, 17>& change, float strength) override {
		auto it = expectations.find((category + 1) * 64 + decision);
		if (it == expectations.end() || it->second.count == 0 || strength <= 0)
			return;
		Expectation& e = it->second;
		const float k = std::min(1.0f, strength) * brainLearn;
		for (int i = 0; i < NUM_DRIVES && i < 17; i++)
			if (change[i] != 0.0f)
				e.delta[i] += k * (change[i] - e.delta[i]);
		if (dreamWatched())
			fmt::print("[homeostat] REHEARSE {} {} ({:.2f})\n", category, actionName(decision), k);
	}
	// a lesson from another member of its hive (Hive.h): learned as from
	// its own doing at a share (as one seen is: watchOthers), tried or not,
	// and not counted as a try
	void hiveLearn(const MindLesson& l, float strength) override {
		if (strength <= 0.0f || l.category < 0)
			return;
		const float w = prm.hiveShare * std::min(strength, 2.0f);
		Expectation& e = expectation(l.category, l.decision);
		float before = 0, after = 0;
		int shown = -1;
		for (int i = 0; i < NUM_DRIVES && i < 17; i++)
			if (l.felt[i]) {
				const float was = e.delta[i];
				e.delta[i] += std::min(1.0f, w * prm.learningRate * dazedLearning() * prm.driveLearning[i] * (l.change[i] > e.delta[i] ? prm.worseLearning : prm.betterLearning)) *
							  (l.change[i] - e.delta[i]);
				if (shown < 0 || std::fabs(l.change[i]) > std::fabs(l.change[shown])) {
					shown = i;
					before = was;
					after = e.delta[i];
				}
			}
		static const bool watch = devenv("OPENC2E_WATCH_HIVE") != nullptr;
		if (watch && shown >= 0)
			fmt::print("[homeostat] HIVE LEARN {} on category {}: expects {} {:+.3f} -> {:+.3f} (felt {:+.3f}, share {:.2f}, tried {})\n", actionName(l.decision), l.category,
				DRIVE_NAMES[shown], before, after, l.change[shown], w, e.count);
	}
	float expectedChange(int category, int decision, int drive) const override {
		auto it = expectations.find((category + 1) * 64 + decision);
		return it == expectations.end() || drive < 0 || drive >= NUM_DRIVES ? std::nanf("") : it->second.delta[drive];
	}

	// World saving: one fact per line, readable and hand-editable.
	// (learned numbers are written to 4 significant figures: at 9, with 145
	// creatures, the save was 28 MB; 2026-11-13)
	std::string saveState() const override {
		std::string s = fmt::format("statever 9\nvalence {}\nmood {}\nepisodes {}\nstimuli {}\n", valence, mood, episodes, stimuliSeen);
		if (swims > 0 || waterFeel != 0.0f)
			s += fmt::format("waterfeel {:.4g} {}\n", waterFeel, swims);
		if (holdTongue > 0)
			s += fmt::format("holdtongue {:.4g}\n", holdTongue);
		for (auto& sl : swimLinks)
			s += fmt::format("swimlink {:.0f} {:.0f} {:.0f} {:.0f} {} {}\n", sl.fromX, sl.fromY, sl.toX, sl.toY, sl.uses, sl.fails);
		if (flightsMade > 0)
			s += fmt::format("flights {}\n", flightsMade);
		for (auto& fl : flightLinks)
			s += fmt::format("flightlink {:.0f} {:.0f} {:.0f} {:.0f} {} {}\n", fl.fromX, fl.fromY, fl.toX, fl.toY, fl.uses, fl.fails);
		s += "drift";
		for (float f : drift)
			s += fmt::format(" {:.4g}", f);
		s += "\nhabituation";
		for (float f : habituation)
			s += fmt::format(" {:.4g}", f);
		s += "\n";
		for (auto& [category, wp] : wordProgress)
			s += fmt::format("wordprogress {} {:.4g}\n", category, wp);
		for (auto& [key, e] : expectations) {
			// (one never tried and with nothing in it is not written: as
			// good as absent)
			if (e.count <= 0 && e.prior <= 0 && std::all_of(std::begin(e.delta), std::end(e.delta), [](float f) { return f == 0.0f; }))
				continue;
			// key = (category + 1) * 64 + decision
			s += fmt::format("expect {} {} {}", key / 64 - 1, key % 64, e.count);
			for (float f : e.delta)
				s += fmt::format(" {:.4g}", f);
			s += "\n";
			if (e.pats || e.slaps)
				s += fmt::format("touches {} {} {} {}\n", key / 64 - 1, key % 64, e.pats, e.slaps);
			if (e.prior > 0)
				s += fmt::format("prior {} {} {}\n", key / 64 - 1, key % 64, e.prior);
			if (e.errFast > 0 || e.errSlow > 0)
				s += fmt::format("lp {} {} {:.4g} {:.4g}\n", key / 64 - 1, key % 64, e.errFast, e.errSlow);
		}
		for (auto& [who, decisions] : individuals)
			for (auto& [decision, e] : decisions) {
				// (one dealing only is not kept: two thirds of these records,
				// each counting a quarter against the general expectation)
				if (e.count <= 1)
					continue;
				s += fmt::format("individual {} {} {}", who, decision, e.count);
				for (float f : e.delta)
					s += fmt::format(" {:.4g}", f);
				s += "\n";
				if (e.pats || e.slaps)
					s += fmt::format("touchesby {} {} {} {}\n", who, decision, e.pats, e.slaps);
			}
		for (auto& [key, e] : bySide) {
			s += fmt::format("byside {} {} {} {}", key / 256 - 1, key / 4 % 64, key % 4, e.count);
			for (float f : e.delta)
				s += fmt::format(" {:.4g}", f);
			s += fmt::format(" {:.3g}\n", e.seen);
		}
		for (auto& [key, r] : rites)
			s += fmt::format("rite {} {} {} {:.4g} {} {} {:.3g}\n", key / RITE_SKY, key % RITE_SKY / 64 - 1, key % 64, r.belief, r.tries, r.worked, r.seen);
		for (int k = 0; k < SKY_CHANGES; k++)
			if (skyFelt[k].times > 0) {
				s += fmt::format("sky {} {}", k, skyFelt[k].times);
				for (float f : skyFelt[k].delta)
					s += fmt::format(" {:.4g}", f);
				s += "\n";
			}
		for (auto& [decision, e] : innateDefaults) {
			s += fmt::format("innate {} {}", decision, e.prior);
			for (float f : e.delta)
				s += fmt::format(" {:.4g}", f);
			s += "\n";
		}
		for (auto& sig : appliedInstincts)
			s += fmt::format("instinct {}\n", sig);
		for (auto& n : nudges)
			if (n.tries > 0)
				s += fmt::format("nudge {} {} {:.4g}\n", n.signature, n.tries, n.approvalSum);
		for (auto& [sig, st] : savedNudges)
			s += fmt::format("nudge {} {} {:.4g}\n", sig, st.first, st.second);
		for (auto& l : links)
			s += fmt::format("link {} {} {} {} {}\n", l.x, l.fromY, l.toY, l.decision, l.uses);
		for (auto& [category, edible] : scents)
			s += fmt::format("scent {} {}\n", category, edible);
		for (auto& fp : foodPlaces)
			s += fmt::format("food {} {} {} {} {} {}\n", fp.x, fp.y, fp.tick, fp.confidence, fp.meals, fp.category);
		s += fmt::format("restless {}\n", hungryTicks);
		if (adviceTried > 0)
			s += fmt::format("advice {} {}\n", adviceTried, adviceGood);
		for (auto& [k, v] : provisional)
			s += fmt::format("provisional {} {} {} {:.4g}\n", k / NUM_DRIVES / 64 - 1, (k / NUM_DRIVES) % 64, k % NUM_DRIVES, v);
		if (gaitWalk)
			s += "gaitwalk 1\n";
		for (auto& e : exits)
			s += fmt::format("exit {} {} {} {} {}\n", e.x, e.y, e.category, e.decision, e.uses);
		for (auto& f : flooders)
			s += fmt::format("flooder {} {} {} {} {}\n", f.x, f.y, f.category, f.decision, f.uses);
		for (auto& [decision, bl] : boatLinks)
			s += fmt::format("boat {} {} {}\n", decision, bl.dx, bl.rides);
		for (auto& tl : travelLinks)
			s += fmt::format("tlink {} {} {} {} {} {} {}\n", tl.fromX, tl.fromY, tl.toX, tl.toY, tl.category, tl.decision, tl.uses);
		for (auto& m : foodMakers)
			s += fmt::format("foodmaker {:.0f} {:.0f} {} {} {} {}\n", m.x, m.y, m.category, m.decision, m.uses, m.fails);
		for (auto& cb : callButtons)
			s += fmt::format("callbtn {} {} {} {}\n", cb.x, cb.y, cb.worked, cb.failed);
		for (auto& [from, edges] : placeMap)
			for (auto& e : edges)
				s += fmt::format("pedge {} {} {} {} {} {:.0f} {} {} {}\n", from.first, from.second, e.to.first, e.to.second, e.dir, e.cost, e.uses, e.fails, e.wet ? 1 : 0);
		s += fmt::format("fallrate {}\n", fallHurtPerPx);
		for (auto& f : painfulDrops)
			s += fmt::format("pdrop {:.0f} {:.0f} {} {}\n", f.x, f.y, f.dir, f.hurt);
		// sense of place
		s += fmt::format("feelbase {}", feelBaseTicks);
		for (float f : feelBase)
			s += fmt::format(" {:.4g}", f);
		s += "\n";
		for (auto& [id, r] : rooms) {
			s += fmt::format("room {} {:.0f} {:.0f} {} {} {} {} {} {:.0f} {:.0f}", id, r.x, r.floor, r.metaroom, r.water ? 1 : 0, r.visits, r.first, r.last, r.ticks, r.feelTicks);
			for (float f : r.feelSum)
				s += fmt::format(" {:.4g}", f);
			s += "\n";
			for (auto& [category, sg] : r.seen)
				s += fmt::format("rseen {} {} {:.0f} {:.0f} {} {}\n", id, category, sg.x, sg.y, sg.last, sg.times);
			for (auto& [who, n] : r.met)
				s += fmt::format("rmet {} {} {}\n", id, who, n);
		}
		for (auto& [who, m] : metAt)
			s += fmt::format("metat {} {} {:.0f} {:.0f} {} {} {} {} {} {} {}\n", who, m.room, m.x, m.y, m.last, m.genus, m.category, m.stage, m.female ? 1 : 0, m.longing, m.longingAt);
		return s;
	}

	void loadState(const std::string& state) override {
		std::istringstream in(state);
		std::string line;
		int version = 0;
		while (std::getline(in, line)) {
			std::istringstream l(line);
			std::string what;
			l >> what;
			if (what == "statever")
				l >> version;
			else if (what == "waterfeel") {
				float f;
				int n = 0;
				l >> f >> n;
				if (!l.fail() && std::isfinite(f)) {
					waterFeel = std::clamp(f, -1.0f, 1.0f);
					swims = std::max(0, n);
				}
			}
			else if (what == "holdtongue") {
				float f;
				l >> f;
				if (!l.fail() && std::isfinite(f))
					holdTongue = std::clamp(f, 0.0f, 1.0f);
			}
			else if (what == "swimlink") {
				SwimLink sl;
				l >> sl.fromX >> sl.fromY >> sl.toX >> sl.toY >> sl.uses >> sl.fails;
				if (!l.fail() && swimLinks.size() < prm.swimLinkMax)
					swimLinks.push_back(sl);
			}
			else if (what == "flights") {
				int n = 0;
				if (l >> n)
					flightsMade = std::max(0, n);
			}
			else if (what == "flightlink") {
				SwimLink fl;
				l >> fl.fromX >> fl.fromY >> fl.toX >> fl.toY >> fl.uses >> fl.fails;
				if (!l.fail() && flightLinks.size() < prm.flightLinkMax)
					flightLinks.push_back(fl);
			}
			else if (what == "wordprogress") {
				int category;
				float wp;
				l >> category >> wp;
				if (l && category >= 0)
					wordProgress[category] = std::clamp(wp, 0.0f, 1.0f);
			} else if (what == "prior") {
				int category, decision;
				float prior;
				l >> category >> decision >> prior;
				if (l)
					expectations[(category + 1) * 64 + decision].prior = prior;
			} else if (what == "innate") {
				int decision;
				Expectation e;
				l >> decision >> e.prior;
				for (float& f : e.delta)
					l >> f;
				if (l)
					innateDefaults[decision] = e;
			} else if (what == "scent") {
				int category;
				float edible;
				l >> category >> edible;
				if (l)
					scents[category] = edible;
			} else if (what == "callbtn") {
				CallButton cb;
				l >> cb.x >> cb.y >> cb.worked >> cb.failed;
				if (l && callButtons.size() < 16)
					callButtons.push_back(cb);
			} else if (what == "pedge") {
				Cell from;
				PlaceEdge e;
				l >> from.first >> from.second >> e.to.first >> e.to.second >> e.dir >> e.cost >> e.uses >> e.fails;
				if (l && (e.dir == 10 || e.dir == 11) && placeEdges < prm.placeEdgeMax) {
					int wet = 0;
					if (l >> wet) // (saves from before 2026-12-15 have none)
						e.wet = wet != 0;
					placeMap[from].push_back(e);
					placeEdges++;
				}
			} else if (what == "fallrate") {
				l >> fallHurtPerPx;
			} else if (what == "pdrop") {
				PainfulDrop f;
				l >> f.x >> f.y >> f.dir >> f.hurt;
				if (l && painfulDrops.size() < 32)
					painfulDrops.push_back(f);
			} else if (what == "feelbase") {
				l >> feelBaseTicks;
				for (float& f : feelBase)
					l >> f;
			} else if (what == "room") {
				int id, water;
				RoomMemory r;
				l >> id >> r.x >> r.floor >> r.metaroom >> water >> r.visits >> r.first >> r.last >> r.ticks >> r.feelTicks;
				for (float& f : r.feelSum)
					l >> f;
				r.water = water != 0;
				if (l && rooms.size() < prm.roomMemoryMax)
					rooms[id] = r;
			} else if (what == "rseen") {
				int id, category;
				RoomSighting sg;
				l >> id >> category >> sg.x >> sg.y >> sg.last >> sg.times;
				if (l && rooms.count(id))
					rooms[id].seen[category] = sg;
			} else if (what == "rmet") {
				int id, n;
				std::string who;
				l >> id >> who >> n;
				if (l && rooms.count(id))
					rooms[id].met[who] = n;
					trimMet(rooms[id].met, who);
			} else if (what == "metat") {
				std::string who;
				MetCreature m;
				int female;
				l >> who >> m.room >> m.x >> m.y >> m.last >> m.genus >> m.category >> m.stage >> female;
				m.female = female != 0;
				if (l) {
					float longing;
					unsigned int at;
					if (l >> longing >> at) {
						m.longing = longing;
						m.longingAt = at;
					}
					metAt[who] = m;
				}
			} else if (what == "foodmaker") {
				FoodMaker m;
				l >> m.x >> m.y >> m.category >> m.decision >> m.uses >> m.fails;
				if (l && foodMakers.size() < 2 * prm.makerMax && m.category >= 0 && m.decision >= 1 && m.decision <= 3)
					foodMakers.push_back(m);
			} else if (what == "tlink") {
				TravelLink tl;
				l >> tl.fromX >> tl.fromY >> tl.toX >> tl.toY >> tl.category >> tl.decision >> tl.uses;
				// (links by eating, picking up and the like, learned before
				// only device use counted, are dropped)
				if (l && travelLinks.size() < prm.linkMax && tl.decision >= 1 && tl.decision <= 3)
					travelLinks.push_back(tl);
			} else if (what == "boat") {
				BoatLink bl;
				l >> bl.decision >> bl.dx >> bl.rides;
				if (l)
					boatLinks[bl.decision] = bl;
			} else if (what == "exit") {
				ExitLink e;
				l >> e.x >> e.y >> e.category >> e.decision >> e.uses;
				if (l && exits.size() < prm.exitMax)
					exits.push_back(e);
			} else if (what == "flooder") {
				ExitLink f;
				l >> f.x >> f.y >> f.category >> f.decision >> f.uses;
				if (l && f.decision >= 1 && f.decision <= 3 && flooders.size() < prm.exitMax)
					flooders.push_back(f);
			} else if (what == "gaitwalk") {
				int v = 0;
				l >> v;
				gaitWalk = v != 0;
			} else if (what == "restless") {
				l >> hungryTicks;
			} else if (what == "food") {
				FoodPlace fp;
				l >> fp.x >> fp.y >> fp.tick >> fp.confidence >> fp.meals;
				if (l && foodPlaces.size() < prm.foodPlaceMax) {
					int cat;
					if (l >> cat) // (saves from before 2026-11-21 have none)
						fp.category = cat;
					foodPlaces.push_back(fp);
				}
			} else if (what == "link") {
				Link lk;
				l >> lk.x >> lk.fromY >> lk.toY >> lk.decision >> lk.uses;
				// (links by eating, picking up and the like are dropped: see learnRide)
				// (developer aid: OPENC2E_KEEP_BADLINKS keeps them, for comparison)
				if (l && ((lk.decision >= 1 && lk.decision <= 3) || devenv("OPENC2E_KEEP_BADLINKS")))
					links.push_back(lk);
			} else if (what == "instinct") {
				std::string sig;
				l >> sig;
				appliedInstincts.insert(sig);
			} else if (what == "nudge") {
				std::string sig;
				int tries = 0;
				float approval = 0;
				l >> sig >> tries >> approval;
				if (l)
					savedNudges[sig] = {tries, approval};
			} else if (what == "provisional") {
				int category = 0, decision = 0, need = 0;
				float v = 0;
				l >> category >> decision >> need >> v;
				if (l && category >= -1 && decision >= 0 && decision < 64 && need >= 0 && need < NUM_DRIVES && v < 0.0f)
					provisional[((category + 1) * 64 + decision) * NUM_DRIVES + need] = v;
			} else if (what == "advice") {
				int tried = 0, good = 0;
				l >> tried >> good;
				if (l && tried >= 0 && good >= 0 && good <= tried)
					adviceTried = tried, adviceGood = good;
			} else if (what == "valence")
				l >> valence;
			else if (what == "mood")
				l >> mood;
			else if (what == "episodes")
				l >> episodes;
			else if (what == "stimuli")
				l >> stimuliSeen;
			else if (what == "drift")
				for (float& f : drift)
					l >> f;
			else if (what == "habituation")
				for (float& f : habituation)
					l >> f;
			else if (what == "individual") {
				std::string who;
				int decision;
				Expectation e;
				l >> who >> decision >> e.count;
				for (float& f : e.delta)
					l >> f;
				if (l)
					individuals[who][decision] = e;
			} else if (what == "byside") {
				int category, decision, side;
				Expectation e;
				l >> category >> decision >> side >> e.count;
				for (float& f : e.delta)
					l >> f;
				const bool all = (bool)l;
				if (!(l >> e.seen))
					e.seen = 0;
				if (all && side >= OUTNUMBERED && side <= BACKED && decision >= 0 && decision < 64)
					bySide[sideKey(category, decision, side)] = e;
			} else if (what == "rite") {
				int change, category, decision;
				Rite r;
				if (l >> change >> category >> decision >> r.belief >> r.tries >> r.worked >> r.seen; l && change >= 0 && change < SKY_CHANGES && ((category > 1 && category < 36 && decision >= 1 && decision <= 3) || (category == -1 && actOfItsOwn(decision))))
					r.belief = std::clamp(r.belief, 0.0f, 1.0f), rites[change * RITE_SKY + (category + 1) * 64 + decision] = r;
			} else if (what == "sky") {
				int change = -1;
				SkyFelt f;
				l >> change >> f.times;
				int read = 0;
				for (float& x : f.delta) // (five in saves of before 2027-01-02)
					if (float v = 0; l >> v)
						x = v, read++;
				if (read >= 5 && change >= 0 && change < SKY_CHANGES)
					skyFelt[change] = f;
			} else if (what == "touches") {
				// (after its "expect" line, as "lp")
				int category, decision, pats, slaps;
				l >> category >> decision >> pats >> slaps;
				if (l)
					if (auto it = expectations.find((category + 1) * 64 + decision); it != expectations.end())
						it->second.pats = pats, it->second.slaps = slaps;
			} else if (what == "touchesby") {
				std::string who;
				int decision, pats, slaps;
				l >> who >> decision >> pats >> slaps;
				if (l)
					if (auto w = individuals.find(who); w != individuals.end())
						if (auto it = w->second.find(decision); it != w->second.end())
							it->second.pats = pats, it->second.slaps = slaps;
			} else if (what == "lp") {
				// learning progress of an expectation (after its "expect" line)
				int category, decision;
				float fast, slow;
				l >> category >> decision >> fast >> slow;
				if (l)
					if (auto it = expectations.find((category + 1) * 64 + decision); it != expectations.end()) {
						it->second.errFast = fast;
						it->second.errSlow = slow;
					}
			} else if (what == "expect") {
				int category, decision;
				Expectation e;
				l >> category >> decision >> e.count;
				for (float& f : e.delta)
					l >> f;
				if (l) {
					float prior = expectations.count((category + 1) * 64 + decision) ? expectations[(category + 1) * 64 + decision].prior : 0.0f;
					e.prior = prior;
					expectations[(category + 1) * 64 + decision] = e;
				}
			}
		}
		if (version == 2 || version == 3) {
			// Learned before felt effects (from drive changes alone, which mix
			// in everything else going on) and, before version 3, while sleep
			// was broken. Mostly noise: start learning again from the instincts
			// (they are applied again) and smells; rides between floors are kept.
			expectations.clear();
			innateDefaults.clear();
			appliedInstincts.clear();
			scents.clear();
			fmt::print("[homeostat] relearning from scratch (expectations saved before felt effects)\n");
		}
		if (version >= 2 && version <= 7) {
			// Saved while a sleep the world's sleep script refused (C2's: only
			// while Tiredness is above 48) was learned as sleeping that did
			// nothing: grendels and ettins, who hardly tire, learned that
			// sleep never helps. Grendels and ettins now sleep when sleepy
			// (sleep.cos, owner 2026-11-10): learn sleep afresh (its prior,
			// from the instincts, is kept). And, until version 8, while lying
			// down to rest was learned as sleeping, and sleep was broken off
			// within seconds.
			if (expectations.erase(prm.sleepDecision)) { // category -1
				// and let the sleep instincts seed it again (signatures end
				// "-action-drive-level")
				for (auto it = appliedInstincts.begin(); it != appliedInstincts.end();) {
					size_t a = it->find('-');
					if (a != std::string::npos && std::atoi(it->c_str() + a + 1) == prm.sleepDecision)
						it = appliedInstincts.erase(it);
					else
						++it;
				}
				fmt::print("[homeostat] relearning sleep (learned while sleep could be refused or cut short)\n");
			}
		}
		if (version < 9) {
			// Saved while instincts naming heard words waited (dormant), marked
			// read all the same. Unmark them, so they are read again.
			for (auto it = appliedInstincts.begin(); it != appliedInstincts.end();) {
				int v[6] = {0, 0, 0, 0, 0, 0};
				bool words = false;
				if (std::sscanf(it->c_str(), "%d.%d.%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6)
					for (int i = 0; i < 3; i++)
						words |= v[2 * i] == 3 || v[2 * i] == 4;
				if (words)
					it = appliedInstincts.erase(it);
				else
					++it;
			}
		}
		if (version < 7) {
			// Saved while lobe 7 was read as heard nouns (it is attention):
			// its instincts waited. Unmark them, so they are read again.
			for (auto it = appliedInstincts.begin(); it != appliedInstincts.end();) {
				int v[6] = {0, 0, 0, 0, 0, 0};
				bool seven = false;
				if (std::sscanf(it->c_str(), "%d.%d.%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6)
					for (int i = 0; i < 3; i++)
						seven |= v[2 * i] == 7;
				if (seven)
					it = appliedInstincts.erase(it);
				else
					++it;
			}
		}
		if (version < 6) {
			// Saved while instincts naming a sense, or no drive, waited
			// (dormant); their genes were marked read all the same. Unmark
			// them, so they are read again now that they take effect.
			// Signatures: "lobe.neuron.lobe.neuron.lobe.neuron-action-drive-level".
			for (auto it = appliedInstincts.begin(); it != appliedInstincts.end();) {
				int v[6] = {0, 0, 0, 0, 0, 0};
				bool words = false, sense = false, drive = false;
				if (std::sscanf(it->c_str(), "%d.%d.%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6)
					for (int i = 0; i < 3; i++) {
						words |= v[2 * i] == 3 || v[2 * i] == 7;
						sense |= v[2 * i] == 5 && v[2 * i + 1] != 19;
						drive |= v[2 * i] == 1;
					}
				if (!words && (sense || !drive))
					it = appliedInstincts.erase(it);
				else
					++it;
			}
		}
		if (version < 2) {
			// Saved before body chemistry ran (frozen bodies: every action seemed
			// to do nothing). That experience misleads, so start learning afresh.
			expectations.clear();
			drift.fill(0.0f);
			habituation.fill(1.0f);
			fmt::print("[homeostat] discarded learning saved before body chemistry worked\n");
		}
	}

	std::string debugState() const override {
		return fmt::format("homeostat: {} episodes, valence {:+.3f}, {} stimuli, {} expectations, instincts {} active {} dormant",
			episodes, valence, stimuliSeen, expectations.size(), activeInstincts, dormantInstincts);
	}

  private:
	Params prm;
	// developer aid: OPENC2E_MIND_PARAMS="name=value,..." sets travel
	// parameters for a test (hungerPatience, travelHalf,
	// floorChangeDistance, routeMaxCost, seekDistanceCost)
	bool paramsOverridden = false;
	void overrideParams() {
		const char* env = devenv("OPENC2E_MIND_PARAMS");
		if (!env)
			return;
		std::map<std::string, float*> known = {{"hungerPatience", &prm.hungerPatience}, {"travelHalf", &prm.travelHalf},
			{"floorChangeDistance", &prm.floorChangeDistance}, {"routeMaxCost", &prm.routeMaxCost}, {"seekDistanceCost", &prm.seekDistanceCost},
			{"wordCuriosity", &prm.wordCuriosity}, {"wordPrior", &prm.wordPrior}, {"exploreWant", &prm.exploreWant}, {"noveltyMin", &prm.noveltyMin}, {"noveltyReturn", &prm.noveltyReturn},
			{"crowdLeaveAt", &prm.crowdLeaveAt}, {"crowdRadius", &prm.crowdRadius}, {"crowdRelief", &prm.crowdRelief},
			{"crowdJoin", &prm.crowdJoin}, {"crowdAhead", &prm.crowdAhead},
			{"exploreFloorWant", &prm.exploreFloorWant}, {"exploreStick", &prm.exploreStick}, {"frontierLift", &prm.frontierLift}, {"targetLandWeight", &prm.targetLandWeight},
			{"fullHunger", &prm.fullHunger}, {"fullCost", &prm.fullCost}, {"turnBackCost", &prm.turnBackCost}, {"makerMeal", &prm.makerMeal}, {"makerTryPull", &prm.makerTryPull}, {"makerTryHunger", &prm.makerTryHunger},
			{"obey", &prm.obey}, {"toldReluctance", &prm.toldReluctance}, {"callPull", &prm.callPull}, {"toldInterrupts", &prm.toldInterrupts},
			{"sideWary", &prm.sideWary}, {"foeNear", &prm.foeNear}, {"foeLeave", &prm.foeLeave}, {"foeHit", &prm.foeHit}, {"makeFriends", &prm.makeFriends}, {"gangHit", &prm.gangHit}, {"joinWant", &prm.joinWant}, {"waryHalf", &prm.waryHalf},
			{"riteCredit", &prm.riteCredit}, {"riteFear", &prm.riteFear}, {"riteCopy", &prm.riteCopy}, {"riteCopyTo", &prm.riteCopyTo}, {"riteTogether", &prm.riteTogether}, {"riteFail", &prm.riteFail},
			{"riteDoubt", &prm.riteDoubt}, {"skyRest", &prm.skyRest}, {"happenCredit", &prm.happenCredit}, {"happenPress", &prm.happenPress}, {"happenPressFull", &prm.happenPressFull}, {"happenWant", &prm.happenWant}, {"happenStay", &prm.happenStay}, {"skyRelief", &prm.skyRelief}, {"skyReliefFull", &prm.skyReliefFull}, {"riteCreditTicks", &prm.riteCreditTicks}, {"riteFailBy", &prm.riteFailBy}, {"skyFirst", &prm.skyFirst}, {"riteTest", &prm.riteTest}, {"riteWant", &prm.riteWant}, {"riteRest", &prm.riteRest}, {"riteReach", &prm.riteReach}};
		std::stringstream ss(env);
		std::string item;
		while (std::getline(ss, item, ',')) {
			auto eq = item.find('=');
			if (eq == std::string::npos)
				continue;
			auto it = known.find(item.substr(0, eq));
			if (it != known.end())
				*it->second = std::strtof(item.c_str() + eq + 1, nullptr);
		}
		static bool told = false;
		if (!told) {
			told = true;
			fmt::print("* MIND PARAMS hungerPatience {} travelHalf {} floorChangeDistance {} routeMaxCost {} seekDistanceCost {}\n",
				prm.hungerPatience, prm.travelHalf, prm.floorChangeDistance, prm.routeMaxCost, prm.seekDistanceCost);
		}
	}
	std::map<int, Expectation> expectations; // key: (category + 1) * 64 + decision
	// Individuals (owner, 2026-11-11): what acting on a particular creature
	// did, by its moniker and the decision, alongside what acting on its kind
	// did. A stranger is judged by its kind; the more a creature has dealt
	// with an individual, the more its own record counts (weight n / (n +
	// individualPrior)), as a prototype gives way to known examples.
	std::map<std::string, std::map<int, Expectation>> individuals;
	// and what acts on creatures of a kind came to when outnumbered, even, and
	// backed (Params, sidePrior); key: ((category + 1) * 64 + decision) * 4 + side
	enum { OUTNUMBERED, EVEN, BACKED };
	std::map<int, Expectation> bySide;
	static int sideKey(int category, int decision, int side) { return ((category + 1) * 64 + decision) * 4 + side; }
	Expectation& sideRecord(int category, int decision, int side) { // (a new one: what it expects in general)
		const int key = sideKey(category, decision, side);
		auto it = bySide.find(key);
		if (it == bySide.end()) {
			it = bySide.emplace(key, Expectation()).first;
			it->second.delta = expectation(category, decision).delta;
		}
		return it->second;
	}
	// developer aid: OPENC2E_ONLY_WATCHES="MONIKER N": that creature hits
	// nobody for its first N mind ticks (to see what it learned by watching)
	unsigned int firstTick = 0;
	bool wasOnlyWatching = false;
	bool onlyWatches(const MindPerception& p) const {
		static const std::string who = [] { const char* e = devenv("OPENC2E_ONLY_WATCHES"); return std::string(e ? e : ""); }();
		const size_t gap = who.find(' ');
		return gap != std::string::npos && who.compare(0, gap, p.self) == 0 && p.tick < firstTick + (unsigned int)std::atoi(who.c_str() + gap);
	}
	bool onItsSide(const SeenAgent& other, const SeenAgent& s) const { // (of the other's, at the other's)
		// (its own kind, or any it is seen to like)
		return !s.who.empty() && s.who != other.who && s.stage >= 1 && s.affinity < prm.sideFond &&
			(s.genus == other.genus || std::find(other.friends.begin(), other.friends.end(), s.who) != other.friends.end()) &&
			std::hypot(wrapD(s.x - other.x), s.y - other.y) < prm.sideRadius;
	}
	int sideOf(const MindPerception& p, const SeenAgent& other) const {
		int lead = 0;
		for (auto& s : p.visible)
			if (onItsSide(other, s))
				lead--;
			else if (!s.who.empty() && s.who != other.who && s.stage >= 1 && s.affinity >= prm.sideFond && std::hypot(dxTo(p, s.x), s.y - p.y) < prm.sideRadius)
				lead++;
		return lead < 0 ? OUTNUMBERED : lead > 0 ? BACKED : EVEN;
	}
	// the last creature it hit, who stood by, and how the numbers were: for
	// what comes back of it (Params, payBackTicks)
	struct Blow {
		unsigned int tick = 0;
		int category = -1, side = -1; // (-1: none)
		std::string who;
		std::vector<std::string> by;
	} blow;
	std::vector<std::string> standersBy; // (of the hit it is at)
	bool paysBack(const MindPerception& p, const StimulusEvent& s) const {
		if (p.companySense <= 0.0f || blow.side < 0 || p.tick > blow.tick + prm.payBackTicks || !s.source)
			return false;
		if (inEpisode && current.decision == prm.hitDecision && !current.who.empty())
			return false; // (still at it: what it feels is that one's already)
		const int pain = prm.driveIncreaseChem + PAIN, injury = prm.driveIncreaseChem + INJURY;
		if (std::none_of(s.feltChem.begin(), s.feltChem.end(), [&](int c) { return c == pain || c == injury; }))
			return false;
		for (auto& a : p.visible)
			if (!a.who.empty() && a.agent == s.source)
				return a.who == blow.who || std::find(blow.by.begin(), blow.by.end(), a.who) != blow.by.end();
		return false;
	}
	// A blow from the one it hits (or has just hit), or from one standing by
	// that one, while it is outnumbered (Params, sideWary)
	float wary = 0.0f; // (0-1; not saved: it fades in a few minutes)
	void struckBack(const MindPerception& p, const StimulusEvent& s, bool afterwards) {
		const bool during = inEpisode && current.decision == prm.hitDecision && !current.who.empty() && current.category >= 0;
		const int category = afterwards ? blow.category : during ? current.category : -1;
		if (category < 0 || (afterwards ? blow.side : current.side) != OUTNUMBERED || p.companySense <= 0.0f || !s.source)
			return;
		float hurt = 0.0f;
		for (int k = 0; k < 4; k++)
			if (s.feltChem[k] == prm.driveIncreaseChem + PAIN || s.feltChem[k] == prm.driveIncreaseChem + INJURY)
				hurt += s.feltAmount[k] / 255.0f;
		const std::string& who = afterwards ? blow.who : current.who;
		const auto& by = afterwards ? blow.by : standersBy;
		if (hurt <= 0.0f || std::none_of(p.visible.begin(), p.visible.end(), [&](const SeenAgent& a) {
				return a.agent == s.source && !a.who.empty() && (a.who == who || std::find(by.begin(), by.end(), a.who) != by.end());
			}))
			return;
		wary = std::min(1.0f, wary + 0.5f);
		MIND_LOG("[homeostat] creature {} t{}: STRUCK BACK when outnumbered, {} by ({:.2f}), wary {:.2f}\n", p.creatureId, p.tick, by.size(), hurt, wary);
	}
	void learnPayBack(const MindPerception& p, const std::array<float, NUM_DRIVES>& did) {
		const float rate = prm.learningRate * dazedLearning() * 1.5f * prm.ownLearning * prm.fightLearning;
		auto learn = [&](Expectation& e) {
			for (int i = 0; i < NUM_DRIVES; i++)
				if (did[i] != 0.0f)
					e.delta[i] = std::clamp(e.delta[i] + std::min(1.0f, rate * prm.driveLearning[i] * (did[i] > 0 ? prm.worseLearning : prm.betterLearning)) * did[i], -1.0f, 1.0f);
		};
		if (auto it = bySide.find(sideKey(blow.category, prm.hitDecision, blow.side)); it != bySide.end())
			learn(it->second);
		if (auto w = individuals.find(blow.who); w != individuals.end())
			if (auto it = w->second.find(prm.hitDecision); it != w->second.end())
				learn(it->second);
		if (!p.self.empty() && !watchingOff()) { // (and those who see it)
			Demo dm;
			dm.kind = Demo::PAID_BACK;
			dm.who = p.self;
			dm.category = blow.category, dm.decision = prm.hitDecision, dm.side = blow.side;
			dm.delta = did;
			for (int i = 0; i < NUM_DRIVES; i++)
				dm.felt[i] = did[i] != 0.0f;
			demoBoard().post(std::move(dm));
		}
		MIND_LOG("[homeostat] creature {} t{}: PAID BACK for hitting {} when {}, {} ticks after it (pain {:.2f})\n", p.creatureId, p.tick, blow.who, sideName(blow.side), p.tick - blow.tick, did[PAIN]);
	}
	static const char* sideName(int side) { return side == OUTNUMBERED ? "outnumbered" : side == EVEN ? "even" : side == BACKED ? "backed" : ""; }
	std::map<int, Expectation> innateDefaults; // by decision: instincts about any object
	std::set<std::string> appliedInstincts;
	int activeInstincts = 0, dormantInstincts = 0;
	std::vector<std::pair<std::string, float>> brainSettings; // BrainProfiles: applied in applyTemperament
	int pendingNovelty = 0; // MindOutput::noveltyOutcome, for the next tick
	// curiosity about words still to learn (prm.wordCuriosity): progress at
	// each kind of teaching machine (category, 0-1, saved), and its latest
	// press: the new-word hearings that came of it (the machine speaks a
	// little after the press), settled wordPressWindow mind ticks after it
	std::map<int, float> wordProgress;
	struct WordPress {
		unsigned int at = 0;
		int hearings = 0;
		bool pending = false;
	};
	std::map<int, WordPress> wordPresses;
	static constexpr unsigned int wordPressWindow = 30;
	void settleWordPress(int category, WordPress& w) {
		// two new-word hearings (a press says its word twice) is full progress
		const float rate = std::min(1.0f, w.hearings / 2.0f);
		float& wp = wordProgress[category];
		wp += (rate > wp ? prm.wordProgressRise : prm.wordProgressFall) * (rate - wp);
		if (wp < 0.02f)
			wordProgress.erase(category);
		w.hearings = 0;
		w.pending = false;
	}
	void noteWordHearings(const MindPerception& p) {
		const bool pressing = inEpisode && current.category >= 0 && (current.decision == 1 || current.decision == 2);
		if (p.wordHearings > 0 && p.wordHearingsCategory >= 0) {
			const int category = p.wordHearingsCategory;
			WordPress& w = wordPresses[category];
			if ((pressing && current.category == category) || w.pending)
				w.hearings += p.wordHearings;
			else {
				// taught while near it, another pressing: a little drawn too
				const float rate = std::min(1.0f, p.wordHearings / 2.0f);
				float& wp = wordProgress[category];
				if (rate > wp)
					wp += 0.5f * prm.wordProgressRise * (rate - wp);
			}
		}
		for (auto& [category, w] : wordPresses)
			if (w.pending && p.tick >= w.at && p.tick - w.at > wordPressWindow)
				settleWordPress(category, w);
	}
	// the life stage's weight for curiosity about words (machines teach
	// babies little; the grown have little left to learn)
	static float wordStageWeight(int stage) {
		static const float w[7] = {0.3f, 1.0f, 1.0f, 0.6f, 0.3f, 0.2f, 0.1f};
		return stage >= 0 && stage < 7 ? w[stage] : 0.3f;
	}
	// inborn nudges (Params::innateNudge): from instincts that name no drive
	struct Nudge {
		std::string signature;
		int decision = 0;
		std::vector<int> categories; // empty: whatever it acts on (or nothing)
		std::vector<int> senses; // situation senses that must all be lit
		std::vector<int> verbs, nouns; // words just heard from the hand (verbs, categories)
		float value = 0; // +strength rewarded, -strength punished
		float weight = 1; // in remembered tries
		int tries = 0;
		float approvalSum = 0; // the approval felt over those tries
		float effect() const { return (value * weight + approvalSum) / (weight + tries); }
	};
	std::vector<Nudge> nudges;
	static inline const std::string kOurStay = "zeetures:stay"; // ("stay": Params::stayTicks)
	std::map<std::string, std::pair<int, float>> savedNudges; // signature -> tries, approval (until the gene is read again)
	std::vector<size_t> episodeNudges; // the nudges whose situation held when this episode began
	float episodeApprovalStart = 0;
	float approvalNow(const MindPerception& p) const {
		if (!p.chemicals)
			return 0.0f;
		float r = (p.rewardChem > 0 && p.rewardChem < 256) ? p.chemicals[p.rewardChem] : 0.0f;
		float q = (p.punishChem > 0 && p.punishChem < 256) ? p.chemicals[p.punishChem] : 0.0f;
		return r - q;
	}
	std::vector<size_t> obeyed; // the nudges of the last thing done as told, and when
	unsigned int obeyedTick = 0;
	// the last advice (Params::adviceRelief): the need it answered, the
	// action, when, and whether it was taken up; and how advice has turned
	// out (taken up, and the need eased), which its trust in the hand follows
	struct Advice {
		int need = -1, category = -1, decision = -1;
		unsigned int tick = 0;
		bool followed = false;
	} advice;
	int adviceTried = 0, adviceGood = 0;
	// something to say about advice (Params::listenPraise): "self" (the plan,
	// while doing it: that decision on that category) or a relief, until when
	std::string ackSay;
	int ackDecision = -1, ackCategory = -1;
	unsigned int ackUntil = 0;
	// what advice has added to expectations and doing has not yet borne out:
	// (expectation key * NUM_DRIVES + need) -> its share (below 0). Tried
	// and found wrong, it is taken back; borne out, it is the creature's own.
	// (Saved, so it goes on fading after a load.)
	std::map<int, float> provisional;
	unsigned int provisionalAt = 0; // when it last faded
	// untried advice fades (Params::adviceHalfLife): each share moves back
	// toward nothing, and the expectation with it (never past expecting
	// nothing of the action)
	void fadeProvisional(const MindPerception& p) {
		const unsigned int dt = provisionalAt && p.tick > provisionalAt ? p.tick - provisionalAt : 0;
		provisionalAt = p.tick;
		if (!dt || provisional.empty())
			return;
		const float keep = std::pow(0.5f, (float)dt / std::max(1.0f, prm.adviceHalfLife));
		for (auto it = provisional.begin(); it != provisional.end();) {
			const int need = it->first % NUM_DRIVES, key = it->first / NUM_DRIVES;
			const float gone = it->second * (1.0f - keep); // (below 0, as the share is)
			it->second -= gone;
			if (auto e = expectations.find(key); e != expectations.end() && e->second.delta[need] < 0.0f)
				e->second.delta[need] = std::min(0.0f, e->second.delta[need] - gone);
			if (it->second > -0.001f)
				it = provisional.erase(it);
			else
				++it;
		}
	}
	// the episode ending now was the advice taken up, done to the end or
	// until the need changed (cut short before that, it is not judged)
	bool adviceDone(const char* why) const {
		return advice.followed && advice.need >= 0 && advice.need < NUM_DRIVES && current.category == advice.category &&
			   wordOf(current.decision) == wordOf(advice.decision) && (feltAny[advice.need] || std::string(why) == "finished");
	}
	static bool dreamWatched() {
		static const bool watch = devenv("OPENC2E_WATCH_DREAMS") != nullptr;
		return watch;
	}
	static bool adviceWatched() {
		static const bool watch = devenv("OPENC2E_WATCH_ADVICE") != nullptr || devenv("OPENC2E_TEST_THEN") != nullptr;
		return watch;
	}
	// how far it trusts what the hand tells it, about 0.25-1.5 (1: as far as
	// it learns from watching another of its kind): how doing as it was told
	// has felt (its obedience instincts' effect against their inborn
	// strength) times how the hand's advice has turned out
	float handTrust() const {
		float sum = 0.0f;
		int n = 0;
		for (auto& nd : nudges)
			if (!nd.verbs.empty() && nd.value > 0.0f) {
				sum += std::clamp(nd.effect() / nd.value, 0.0f, 1.5f);
				n++;
			}
		const float obeying = n > 0 ? sum / (float)n : 1.0f;
		const float record = 2.0f * (adviceGood + 1.0f) / (adviceTried + 2.0f);
		return std::clamp(obeying * record, 0.25f, 1.5f);
	}
	// the hand's answer to a need it spoke of: advice about that need
	void takeAdvice(const MindPerception& p, const std::array<float, NUM_DRIVES>& d) {
		const int need = p.answeredNeed;
		if (need < 0 || need >= NUM_DRIVES || p.heardVerb < 0 || !p.actions)
			return;
		// the action the verb names (the world's walks for left and right,
		// its sleep for rest), and what to: the thing named, or for "come"
		// with none, the hand
		const MindAction* act = nullptr;
		for (auto& a : *p.actions)
			if (wordOf(a.decision) == p.heardVerb && (!act || a.decision == p.heardVerb))
				act = &a;
		if (!act)
			return;
		const int category = !act->needsObject ? -1 : p.heardNoun >= 0 ? p.heardNoun : p.heardVerb == 4 ? 1 : -2;
		if (category == -2)
			return; // ("then eat": eat what? nothing to tie to the need)
		const int stage = std::clamp((int)p.stage, 0, 6);
		const float trust = handTrust();
		const float w = prm.watchShare * trust * prm.watchStage[(size_t)stage];
		Expectation& e = expectation(category, act->decision);
		const float before = e.delta[need];
		const float target = -std::min(prm.adviceRelief, std::max(0.05f, d[need]));
		if (e.delta[need] > target)
			e.delta[need] += std::min(1.0f, w * prm.learningRate * dazedLearning() * prm.driveLearning[need] * prm.betterLearning) * (target - e.delta[need]);
		provisional[((category + 1) * 64 + act->decision) * NUM_DRIVES + need] += e.delta[need] - before;
		advice = {need, category, act->decision, p.tick, false};
		if (adviceWatched())
			fmt::print("[homeostat] creature {} t{}: ADVICE for {} ({:.2f}): {} category {}; expects {} {:+.3f} -> {:+.3f} (trust {:.2f}, weight {:.3f}, {} of {} advice eased)\n",
				p.creatureId, p.tick, DRIVE_NAMES[need], d[need], actionName(act->decision), category, DRIVE_NAMES[need], before, e.delta[need], trust, w, adviceGood, adviceTried);
	}
	int heardDone = 0, lastHeardAge = -1; // times it has done what was last said
	bool calledIn = false; // this call has been answered (looked round, or not)
	// the action a heard verb names, for this decision (the walks the world
	// lends go for left and right, its sleep for rest)
	static int wordOf(int decision) { return decision == 26 ? 10 : decision == 27 ? 11 : decision == 25 ? 9 : decision; }
	static constexpr int STAY_VERB = 0;
	static constexpr int FLY_VERB = 14, SWIM_VERB = 15; // (NewVerbs.h)
	static bool isStay(const Nudge& n) { return n.verbs.size() == 1 && n.verbs[0] == STAY_VERB; }
	// how long what was heard holds (mind ticks): "stay" longer
	int heardSpan(const MindPerception& p) const { return p.heardVerb == STAY_VERB ? prm.stayTicks : p.heardVerb == SWIM_VERB ? prm.swimTicks : prm.heardTicks; }
	// whether this kind of thing is what the hand named: the kind itself, or
	// for "food", anything here that can be eaten (the word is the name of
	// one kind, cheese and honey; told to "eat food" beside a fruit, a
	// creature did nothing; 2026-12-30)
	static bool isMeant(const MindPerception& p, int category, int meant) {
		constexpr int FOOD = 6;
		return category == meant || (meant == FOOD && std::any_of(p.visible.begin(), p.visible.end(), [&](const SeenAgent& s) { return s.category == category && s.eatable && s.edible >= 0.05f; }));
	}
	// how strongly it does as it is told: its instinct as experience has left
	// it, but never slapped for it, no less than toldFloor of it
	float obedience(const Nudge& n) const { return n.approvalSum < 0.0f || n.value <= 0.0f ? n.effect() : std::max(n.effect(), prm.toldFloor * n.value); }
	bool nudgeHolds(const Nudge& n, const MindPerception& p, int category, int decision) const {
		if (!n.verbs.empty() || !n.nouns.empty()) {
			if (p.heardAge < 0 || p.heardAge >= heardSpan(p))
				return false;
			if (!n.verbs.empty() && std::find(n.verbs.begin(), n.verbs.end(), p.heardVerb) == n.verbs.end())
				return false;
			if (!n.nouns.empty() && std::find(n.nouns.begin(), n.nouns.end(), p.heardNoun) == n.nouns.end())
				return false;
			// to the thing named; "come" with none named, to the hand; nothing
			// else is done to the hand unasked ("stay": still, watching
			// whatever it watches, the hand too)
			if (category >= 0 && !isStay(n)) {
				const int meant = p.heardNoun >= 0 ? p.heardNoun : p.heardVerb == 4 ? 1 : -1;
				if (meant >= 0 ? !isMeant(p, category, meant) : category == 1)
					return false;
			}
			if (wordOf(decision) != n.decision)
				return false;
		} else if (n.decision != decision)
			return false;
		if (!n.categories.empty() && std::find(n.categories.begin(), n.categories.end(), category) == n.categories.end())
			return false;
		for (int s : n.senses)
			if (s < 0 || s >= 32 || p.senses[s] < prm.senseOn)
				return false;
		return true;
	}
	std::map<int, Place> places; // where each category was last seen
	std::vector<Link> links; // learned rides between floors
	std::vector<FoodPlace> foodPlaces; // the food map
	std::map<std::pair<int, int>, unsigned int> visited; // (x bin, y bin) -> last mind tick there
	std::vector<ExitLink> exits; // objects that got the creature out of water
	std::vector<ExitLink> flooders; // objects that got the creature into water
	std::vector<std::pair<AgentRef, unsigned int>> triedDevices; // passed over while escaping, and when
	std::map<int, BoatLink> boatLinks; // decision -> learned ride
	std::vector<TravelLink> travelLinks;
	float lastFeltHunger = 0; // (the mind log: hunger as felt when it last chose)
	float autumnShare = 0; // the autumn appetite now (fullHunger: full a little later)
	std::vector<FoodMaker> foodMakers; // devices that made food (and dispensers that gave none)
	FoodMaker pendingMaker; // the device being worked, while it is judged
	unsigned int pendingMakerTick = 0;
	bool makerReached = false; // got to it
	std::vector<Agent*> makerFoodBefore; // the food around it when chosen (only compared)

	// ---- Sense of place: rooms remembered ----
	struct RoomSighting {
		float x = 0, y = 0; // where it was seen
		unsigned int last = 0; // last seen
		int times = 0; // sightings (one per sightingGap)
		unsigned int emptyAt = 0; // last time looked for here and not found
	};
	struct RoomMemory {
		float x = 0, floor = 0; // its middle and floor
		int metaroom = -1;
		bool water = false;
		int visits = 0; // 0: known only as a room next door
		unsigned int first = 0, last = 0;
		float ticks = 0; // mind ticks spent here
		std::array<float, NUM_DRIVES> feelSum{}; // drive change while here
		float feelTicks = 0;
		std::map<int, RoomSighting> seen; // by category
		std::map<std::string, int> met; // creatures met here: moniker -> meetings (the most met only; trimMet)
	};
	struct MetCreature {
		int room = -1;
		float x = 0, y = 0;
		unsigned int last = 0;
		int genus = -1, category = -1, stage = -1;
		bool female = false;
		unsigned int checked = 0; // gone there and not found
		float longing = 0; // as it was at longingAt (fades with time)
		unsigned int longingAt = 0;
	};
	float longingNow(const MetCreature& m, unsigned int tick) const {
		if (m.longing <= 0.0f)
			return 0.0f;
		return m.longing * std::exp(-(float)(tick > m.longingAt ? tick - m.longingAt : 0) / prm.longingFade);
	}
	std::map<int, RoomMemory> rooms;
	std::map<std::string, MetCreature> metAt; // where each creature was last met
	std::array<float, NUM_DRIVES> feelBase{}; // drive change anywhere (the usual)
	float feelBaseTicks = 0;
	std::array<float, NUM_DRIVES> placePrevD{};
	bool placePrevValid = false;
	int roomNow = -1;
	std::map<int, int> recalledFrom; // category -> room its seek target was recalled from

	// ---- The place map ----
	using Cell = std::pair<int, int>;
	struct PlaceEdge {
		Cell to;
		int dir = 0; // 10 west, 11 east: walking, climbing or dropping that way
		float cost = 0; // pixels covered
		int uses = 0; // times taken (0: only inferred, the way back along a level floor)
		int fails = 0; // tries that met a wall or got nowhere
		// made in deep water, or falling into it: never on a route (a way
		// across water is a swim link; once routes walked creatures off the
		// west shore, 2026-12-15)
		bool wet = false;
	};
	std::map<Cell, std::vector<PlaceEdge>> placeMap;
	size_t placeEdges = 0;
	bool mapWet = false, lastWet = false; // in deep water in the cell it was in; last tick
	struct RecentEdge {
		Cell from, to;
		int dir = 0;
		unsigned int tick = 0;
	};
	std::vector<RecentEdge> recentEdges; // the last few steps between cells, newest last
	Cell mapCell{0, 0};
	bool mapCellValid = false;
	float mapX = 0, mapY = 0;
	int routeTarget = -1; // food place the current route leads to
	float routeBest = 0; // the least cost left to it so far
	unsigned int routeSince = 0;
	std::vector<CallButton> callButtons; // buttons tried for calling boats
	struct DudButton {
		float x, y;
		unsigned int until;
	};
	std::vector<DudButton> dudButtons; // blind presses that brought nothing
	bool blindPending = false;
	float blindX = 0, blindY = 0;
	unsigned int blindTick = 0;
	float callPressX = 0, callPressY = 0; // a boat-call press waiting for a boat
	unsigned int callPressTick = 0;
	bool callPending = false;
	TravelLink pendingLink; // the latest device use, while it may still turn into a link
	unsigned int pendingLinkTick = 0;
	bool pendingRode = false;
	bool wasRiding = false;
	float rideStartX = 0;
	int rideDecision = -1;
	int boatTryDecision = -1; // last boat action pressed, and when
	unsigned int boatTryTick = 0;
	unsigned int boatFlipUntil = 0; // until then, use the other action than learned/guessed
	bool wasInWater = false;
	// deep water (swimming, phase 4): its feel for it, the swim under way
	// (its lowest breath, since when), and swims counted
	float waterFeel = 0;
	// ways across deep water it knows (learnSwimLink; saved), the one it is
	// crossing now (swimTrip, since swimTripFrom), and where it was last on
	// dry land on its feet (the start of a swim)
	struct SwimLink {
		float fromX = 0, fromY = 0, toX = 0, toY = 0;
		int uses = 0, fails = 0;
	};
	std::vector<SwimLink> swimLinks;
	// flights it knows (its own that got there, and ones it saw), apart from
	// the place map, whose ways are for walking: used only while it can fly
	std::vector<SwimLink> flightLinks;
	int flightsMade = 0;
	bool flew = false; // in the air since its flight began
	float flewFromX = 0, flewFromY = 0;
	struct FlyFailed {
		float x = 0, y = 0;
		unsigned int until = 0;
	};
	std::vector<FlyFailed> flyFailed;
	int swimTrip = -1;
	unsigned int swimTripFrom = 0;
	float swimDryX = 0, swimDryY = 0, swimInX = 0, swimInY = 0;
	unsigned int swimDryTick = 0;
	bool swimInFromLand = false;
	bool swimNow = false;
	float swimLowBreath = 1;
	unsigned int swimFrom = 0;
	int swims = 0;
	bool waterRaw = false;
	unsigned int waterRawSince = 0;
	ExitLink lastObjectUse; // the most recent object action, for exit learning
	unsigned int lastObjectUseTick = 0;
	AgentRef episodeAgent; // the object this episode acts on
	AgentRef lastUselessAgent;
	int uselessInARow = 0;
	AgentRef pendingPassOver;
	int forageHeading = 0; // 10 west, 11 east, 0 none
	unsigned int forageUntil = 0;
	float forageStartX = 0, forageStartY = 0;
	unsigned int forageStartTick = 0;
	int forageStuckFlips = 0; // turnarounds in a row without progress
	int forageVertical = 1; // which way to try another floor: -1 up, 1 down
	unsigned int lastFloorChangeTick = 0; // when a forage last reached another floor
	float hungryTicks = 0; // time hungry without a meal that eased it (restlessness)
	unsigned int lastTick = 0;
	int foodTrip = -1; // index in foodPlaces of the place being headed for
	float foodTripBest = 0;
	unsigned int foodTripSince = 0;
	float foodTripFromX = 0, foodTripFromY = 0; // where the creature was at the last progress
	struct Futile {
		int category = -1, decision = -1;
		float x = 0, y = 0;
		unsigned int until = 0;
	};
	std::vector<Futile> futile; // object actions that got nowhere from here
	int futileInARow = 0;
	int futileCategory = -1, futileDecision = -1;
	// tending: when each creature (by moniker) may be tickled or brought
	// something again, and who the last bring was for
	std::map<std::string, unsigned int> tendedUntil, broughtUntil;
	std::map<int, unsigned int> bringFailUntil; // a category whose pickup to bring left the hands empty: not tried again till then
	int bringPickupCategory = -1; // a pickup to bring was chosen: its category, to check it worked
	std::string bringingFor;
	int lastCarrying = -1;
	std::map<int, float> scents; // strongest edible scent smelled, by category
	// a scent being followed (persistent following): which, which way (10
	// west, 11 east, -1 up, 1 down), the strongest smelled on the way,
	// decisions left, and decisions since anything ahead smelled stronger
	struct Trail {
		std::string scent;
		int kind = 0;
		float best = 0;
		int left = 0;
		int pastPeak = 0;
	};
	// one for each scent: a single shared trail was taken over by any other
	// scent's step that was only offered, not chosen, so the care scent
	// (2026-11-15) cut mates' following by about a fifth
	std::map<std::string, Trail> trails;
	bool riding = false;
	float rideFromX = 0, rideFromY = 0;
	int lastLiftDecision = -1;
	std::array<float, 42> habituation; // (C2's 40 categories, MIND_HEALING_FRUIT and MIND_ROTTEN_FRUIT)
	float valence = 0.0f;
	std::mt19937 rng;

	bool inEpisode = false;
	// for the Mind Kit (view): the options weighed at the last choice (the
	// choice first), how each would ease each need, and a mood log
	std::vector<Candidate> viewCandidates;
	// the hand's last order, for the Mind Kit
	int viewToldVerb = -1, viewToldNoun = -1;
	unsigned int viewToldAt = 0;
	MindView::Told viewToldHow = MindView::TOLD_WAITING;
	std::vector<std::array<float, NUM_DRIVES>> viewEase;
	std::array<float, NUM_DRIVES> viewDrives{};
	float viewD = 0, viewX = 0, viewY = 0;
	float viewWaterEase = 0;
	bool viewBreathesWater = false;
	bool viewSwimsByChoice = false;
	unsigned int viewChose = 0, viewTick = 0;
	struct MoodSample {
		unsigned int tick;
		float content;
		int strongest;
		float strength;
	};
	std::deque<MoodSample> moodLog;
	std::deque<MindView::Outcome> outcomeLog; // the last few episodes (view)
	// Walking by gait (owner, 2026-11-12): travelling west or east runs the
	// world's stepping scripts (26/27: poses 61-64 played as an animation, the
	// planted foot carrying the body along). A grendel whose genes give those
	// poses no stride stepped on the spot for good, starving in the cave
	// under the bridge with food a short walk away, while its gait walk
	// (scripts 42/43, WALK) worked. A stepping walk that gets nowhere with
	// nothing ahead (no wall, water or drop) switches this mind to the gait
	// walk for travel.
	int stepFails = 0;
	bool gaitWalk = false;
	void noteChoiceForView(const std::vector<Candidate>& candidates, const Candidate& choice, const std::array<float, NUM_DRIVES>& d, float D) {
		std::vector<Candidate> sorted = candidates;
		std::sort(sorted.begin(), sorted.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
		viewCandidates.clear();
		viewCandidates.push_back(choice);
		for (auto& c : sorted) {
			if (viewCandidates.size() >= 6)
				break;
			if (c.category == choice.category && c.decision == choice.decision && c.who == choice.who)
				continue;
			// (told "left", the genome's walk and the world's are one to the reader)
			if (c.toldPull > 0.0f && std::any_of(viewCandidates.begin(), viewCandidates.end(), [&](const Candidate& v) { return v.toldPull > 0.0f && v.category == c.category && v.who == c.who && wordOf(v.decision) == wordOf(c.decision); }))
				continue;
			viewCandidates.push_back(c);
		}
		// what it was told to do is always shown, chosen or not
		auto toldTo = [](const Candidate& c) { return c.toldPull > 0.0f; };
		if (std::none_of(viewCandidates.begin(), viewCandidates.end(), toldTo))
			if (auto it = std::find_if(sorted.begin(), sorted.end(), toldTo); it != sorted.end()) {
				if (viewCandidates.size() >= 6)
					viewCandidates.pop_back();
				viewCandidates.push_back(*it);
			}
		// each option's expected ease, split among the needs: what easing
		// each need alone by what it expects would do
		viewEase.clear();
		for (auto& c : viewCandidates) {
			std::array<float, NUM_DRIVES> ease{};
			auto it = expectations.find((c.category + 1) * 64 + c.decision);
			float sum = 0;
			if (it != expectations.end())
				for (int i = 0; i < NUM_DRIVES; i++) {
					std::array<float, NUM_DRIVES> after = d;
					after[i] = std::clamp(d[i] + it->second.delta[i], 0.0f, 1.0f);
					ease[i] = std::max(0.0f, D - overallDrive(after));
					sum += ease[i];
				}
			float want = std::max(0.0f, c.want);
			for (auto& e : ease)
				e = sum > 0 ? e / sum * want : 0.0f;
			viewEase.push_back(ease);
		}
		viewChose = lastTickForView;
	}
	unsigned int lastTickForView = 0;
	float closest = 1e9f; // nearest the creature has been to its target this episode
	unsigned int episodeWalledStart = 0; // MindPerception::walledCount when it began
	int lastProgress = 0;
	float episodeStartX = 0, episodeStartY = 0; // where the creature was when it began
	Candidate current{};
	int episodeTicks = 0;
	std::array<float, NUM_DRIVES> startDrives{};
	float startD = 0.0f;
	unsigned int episodes = 0, stimuliSeen = 0;
	std::array<float, NUM_DRIVES> drift{}; // baseline drive change per tick
	std::array<float, NUM_DRIVES> sleepStartDrives{};
	unsigned int noSleepUntil = 0;
	unsigned int wokenUntil = 0; // (woken by an urgent need: awake until then)
	float bodyHunger = 0, bodySleepy = 0; // the body's own, this tick (0-1), before anticipation
	float bedHunger = 0; // the body's hunger as it went to sleep
	bool fellAsleep = false; // during the current sleep episode
	bool sleepRefused = false; // the episode ending now was a refused sleep
	float badSleepX = 0, badSleepY = 0; // where a sleep was cut short by cold or heat
	unsigned int badSleepUntil = 0;
	bool drivesSeen = false;
	std::array<float, NUM_DRIVES> felt{}; // drive changes this episode's stimuli delivered
	std::array<bool, NUM_DRIVES> feltAny{};
	// Talking under water costs breath (idea from late, 2026-12-31: "make it so
	// air-breathers do learn to avoid it if possible"): each line that does
	// makes it surer to keep quiet there, by how much breath went and how
	// little was left (a few lines said with the lungs nearly empty teach what
	// a dozen said on the way down do). Never quite sure: a word still slips.
	float holdTongue = 0;
	void learnTongue(const MindPerception& p) {
		if (p.spokenAway <= 0 || p.breathesWater)
			return;
		const float alarm = 1.0f + 2.0f * (1.0f - std::clamp(p.breath, 0.0f, 1.0f));
		const float learned = std::min(0.5f, 1.5f * p.spokenAway * alarm * dazedLearning());
		holdTongue += (0.95f - holdTongue) * std::max(0.0f, learned);
		MIND_LOG("[homeostat] creature {} t{}: talked {:.2f} of a breath away under water, {:.2f} left; holds its tongue there {:.2f}\n", p.creatureId, p.tick, p.spokenAway, p.breath, holdTongue);
	}
	// the hand's tickles and slaps during it, and the last one: when, and
	// what it was doing (MindView::Touch)
	int touchPats = 0, touchSlaps = 0;
	// what it last did to a thing or a creature, and how fast it learned from
	// it, for a tickle or a slap that comes just after (Params::touchLateTicks)
	struct LastDone {
		bool any = false;
		unsigned int tick = 0; // when it ended
		int category = -1, decision = 0;
		std::string who;
		float rate = 0, ownRate = 0; // (ownRate: of what it knows of that one creature)
		unsigned int outcome = 0; // its place in the outcomes (outcomesMade)
	} lastDone;
	unsigned int outcomesMade = 0;
	bool touchIsLate(unsigned int tick) const {
		static const bool off = devenv("OPENC2E_NO_LATE_TOUCH") != nullptr; // developer aid: as before (to compare)
		const bool busy = inEpisode && current.category >= 0 && current.seekCategory < 0 && !current.chain;
		return !off && lastDone.any && tick <= lastDone.tick + (busy ? prm.touchLateBusyTicks : prm.touchLateTicks);
	}
	// the tickle or slap, learned as if it had come during that (what an
	// action does is learned in proportion: its share is added)
	void learnLateTouch(bool pat, const std::array<float, NUM_DRIVES>& did) {
		auto learn = [&](Expectation& e, float rate) {
			for (int i = 0; i < NUM_DRIVES; i++)
				if (did[i] != 0.0f)
					e.delta[i] = std::clamp(e.delta[i] + std::min(1.0f, rate * prm.driveLearning[i] * (did[i] > 0 ? prm.worseLearning : prm.betterLearning)) * did[i], -1.0f, 1.0f);
			(pat ? e.pats : e.slaps)++;
		};
		learn(expectation(lastDone.category, lastDone.decision), lastDone.rate);
		if (!lastDone.who.empty())
			if (auto w = individuals.find(lastDone.who); w != individuals.end())
				if (auto it = w->second.find(lastDone.decision); it != w->second.end())
					learn(it->second, lastDone.ownRate);
		const unsigned int back = outcomesMade - lastDone.outcome;
		if (back < outcomeLog.size())
			(pat ? outcomeLog[outcomeLog.size() - 1 - back].pats : outcomeLog[outcomeLog.size() - 1 - back].slaps)++;
	}
	MindView::Touch viewTouch;
	float startX = 0;
	float startY = 0; // where the episode began (height)
	struct Blocked {
		float x = 0;
		unsigned int until = 0;
	};
	Blocked blocked[2]; // [0] west, [1] east
	// Ways found blocked, by place (owner's screencast, 2026-11-13: norns in
	// the volcano walked into its west wall again and again, a doorway too
	// narrow for them that looks open): each spot's block lasts longer each
	// time it is met again, up to 16 times blockedTicks.
	struct BlockedSpot {
		float x = 0, y = 0;
		int dir = 0; // 10 west, 11 east
		int times = 0;
		unsigned int until = 0;
	};
	std::vector<BlockedSpot> blockedSpots;
	void noteBlocked(const MindPerception& p, int dir) {
		BlockedSpot* spot = nullptr;
		for (auto& b : blockedSpots)
			if (b.dir == dir && std::fabs(dxTo(p, b.x)) < prm.blockedNear && std::fabs(b.y - p.y) < prm.sameLevel)
				spot = &b;
		if (!spot) {
			if (blockedSpots.size() >= 24)
				blockedSpots.erase(std::min_element(blockedSpots.begin(), blockedSpots.end(), [](const BlockedSpot& a, const BlockedSpot& b) { return a.until < b.until; }));
			blockedSpots.push_back({p.x, p.y, dir, 0, 0});
			spot = &blockedSpots.back();
		}
		spot->times = std::min(spot->times + 1, 5);
		spot->until = p.tick + prm.blockedTicks * (1u << (spot->times - 1));
		blocked[dir == 10 ? 0 : 1] = {p.x, spot->until};
	}
	std::map<int, unsigned int> exploreBlockedUntil; // room -> not explored toward until then
	int exploreTarget = -1; // the room the latest explore trip heads for
	int exploreFloorTarget = -1; // the room on another floor it is trying to get to
	unsigned int exploreFloorSince = 0; // since when
	float pendingCuriosity = 0; // MindOutput::curiositySatisfied, for the next tick
	unsigned int starveLeaveTick = 0; // the latest try at leaving for food (see starveLeaveHunger)
	int foodWalkDir = 0; // the way of the latest walk for food (10 west, 11 east; see turnBackCost)
	unsigned int foodWalkTick = 0;
	float starveLeaveX = 0, starveLeaveY = 0;

	// East-west distances the short way round a wrapping world (C2's joins
	// its far west edge to its far east): wrapD folds a difference into
	// (-W/2, W/2]; dxTo is how far east x lies from the creature (negative:
	// west).
	float wrapW = 0;
	float wrapD(float d) const {
		if (wrapW <= 0)
			return d;
		d = std::fmod(d, wrapW);
		if (d > wrapW / 2)
			d -= wrapW;
		else if (d <= -wrapW / 2)
			d += wrapW;
		return d;
	}
	float dxTo(const MindPerception& p, float x) const { return wrapD(x - p.x); }

	// Crowd sense: the other creatures in sight within crowdRadius of (x, y),
	// leaving out the one named (the creature acted on)
	static float crowds(const MindPerception& p, const SeenAgent& s) { // (a friend less, an enemy more)
		if (!p.groups)
			return 1.0f;
		const auto to = Relationships::whatIs(s.affinity, s.fear);
		return to == Relationships::FOND ? 0.5f : to == Relationships::FOE ? 2.0f : 1.0f;
	}
	float othersAround(const MindPerception& p, float x, float y, const std::string& besides = "") const {
		float n = 0;
		for (auto& s : p.visible)
			if (!s.who.empty() && s.who != besides && std::hypot(wrapD(s.x - x), s.y - y) < prm.crowdRadius)
				n += crowds(p, s);
		return n;
	}
	// and those ahead on a walk west (10) or east (11), from `from` px on to
	// crowdAhead, at about its height
	float othersAhead(const MindPerception& p, int dir, float from = 0.0f) const {
		float n = 0;
		for (auto& s : p.visible) {
			if (s.who.empty() || std::fabs(s.y - p.y) > 150.0f)
				continue;
			float ahead = dir == 10 ? -dxTo(p, s.x) : dxTo(p, s.x);
			if (ahead > from && ahead < prm.crowdAhead)
				n += crowds(p, s);
		}
		return n;
	}

	// Crowds are crowding (owner, 2026-11-26: "I want creatures to be social,
	// find each other to reduce loneliness and to mate--but also to
	// explore"). Crowded rises only after a creature has joined a crowd, too
	// late for joining to be learned as its cause, so they walked up to one
	// another until 4 or more stood together in a third of all choices, and
	// those who walked out walked into the next crowd. Whatever would leave it
	// among crowdCount or more others is expected to raise Crowded; one or two
	// companions cost nothing, and a pressing survival need (food among the
	// crowd) outweighs it.
	void senseCrowds(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, std::vector<Candidate>& cands) {
		if (prm.crowdJoin <= 0.0f)
			return;
		float survival = std::max({d[PAIN], d[HUNGER], d[COLD], d[HOT], d[INJURY], d[SUFFOCATE], d[THIRST]});
		float weight = 1.0f - std::clamp(survival, 0.0f, 1.0f);
		if (weight <= 0.0f)
			return;
		float here = othersAround(p, p.x, p.y);
		auto cost = [&](float n) {
			if (n < prm.crowdCount)
				return 0.0f;
			Expectation e;
			e.delta[CROWDED] = prm.crowdJoin * std::min(1.0f, (n - (float)prm.crowdCount + 1) / (float)prm.crowdCount);
			return weight * predictedRelief(d, D, e); // (negative)
		};
		for (auto& c : cands) {
			if (c.escape || c.boatCall || c.who == "out of the crowd" || c.who.rfind("away from ", 0) == 0 || c.who.rfind("leaving ", 0) == 0 || c.who.rfind("shy of ", 0) == 0)
				continue;
			int dir = c.decision == 26 ? 10 : c.decision == 27 ? 11 : c.decision;
			float n = here;
			if (c.category < 0 && (dir == 10 || dir == 11))
				n = othersAhead(p, dir);
			else if (c.category >= 0)
				for (auto& s : p.visible)
					if (s.category == c.category && (c.target ? s.agent == c.target : s.who.empty())) {
						n = othersAround(p, s.x, s.y, s.who);
						break;
					}
			c.score += cost(n);
		}
	}

	bool isBlocked(const MindPerception& p, int decision) const {
		int dir = decision == 26 ? 10 : decision == 27 ? 11 : decision;
		const Blocked& b = blocked[dir == 10 ? 0 : 1];
		if (p.tick < b.until && std::fabs(dxTo(p, b.x)) < prm.blockedNear)
			return true;
		for (auto& s : blockedSpots)
			if (s.dir == dir && p.tick < s.until && std::fabs(dxTo(p, s.x)) < prm.blockedNear && std::fabs(s.y - p.y) < prm.sameLevel)
				return true;
		return false;
	}
	float seasonalCuriosity = 1.0f; // summer play: novelty's extra worth this tick (tickChoose)
	float mood = 0.0f; // short-term affect: fast-following, decaying average of reward
	int lastFace = -1;
	unsigned int surprisedUntil = 0;

	// by the place whose cold or heat woke it a while ago
	bool badSleepAt(const MindPerception& p) const {
		return p.tick < badSleepUntil && std::fabs(dxTo(p, badSleepX)) < prm.badSleepNear && std::fabs(p.y - badSleepY) < prm.sameLevel;
	}
	// one that breathes water, hungry enough to search for food (addForage)
	// with none in sight: food grows on land, so it keeps to the surface, from
	// where it climbs out. (Frogs that knew of no food searched the bed and
	// the other rooms of the sea for it, and some starved there.)
	bool hungryAshore(const MindPerception& p) const {
		const float restless = std::clamp(hungryTicks / prm.restlessRamp, 0.0f, 1.0f);
		if (!p.breathesWater || bodyHunger < prm.forageHunger - (prm.forageHunger - prm.forageHungerRestless) * restless)
			return false;
		for (auto& s : p.visible)
			if (s.edible > 0.1f)
				return false;
		return true;
	}
	// too hungry to sleep (see prm.starveAwake)
	bool starvingAwake(const std::array<float, NUM_DRIVES>& d) const {
		return d[HUNGER] >= prm.starveAwake && d[SLEEPY] < prm.exhausted && d[TIRED] < prm.exhausted;
	}
	// too hungry to go to bed yet: eat first (see prm.bedtimeHunger). The
	// body's own hunger, not hunger as anticipation makes it felt
	bool bedtimeHungry(const std::array<float, NUM_DRIVES>& d) const {
		static const bool off = devenv("OPENC2E_NO_BEDTIME_MEAL") != nullptr; // (to compare)
		return !off && bodyHunger >= prm.bedtimeHunger && d[SLEEPY] < prm.exhausted && d[TIRED] < prm.exhausted;
	}
	// asleep: may hunger wake it yet? Not before the sleep has done most of
	// its work, unless it is starving outright
	bool hungerMayWake() const {
		static const bool off = devenv("OPENC2E_NO_BEDTIME_MEAL") != nullptr;
		// (starving already at bedtime, an exhausted creature, sleeps on: woken
		// at once it dropped off again within seconds, again and again)
		return off || bodySleepy <= prm.sleepFirst || (bodyHunger >= prm.starvingWake && bedHunger < prm.starvingWake);
	}

	// A bodily need that has risen sharply since falling asleep (hunger,
	// cold, pain from a slap...), or -1. Boredom or loneliness do not wake.
	int wakeReason(const std::array<float, NUM_DRIVES>& d) const {
		int worst = -1;
		for (int i : {PAIN, HUNGER, COLD, HOT, FEAR, INJURY, SUFFOCATE, THIRST}) {
			if (i == HUNGER && !hungerMayWake())
				continue;
			if (d[i] >= prm.wakeLevel && d[i] - sleepStartDrives[i] >= prm.wakeRise && (worst < 0 || d[i] > d[worst]))
				worst = i;
		}
		// starving and no longer near exhaustion: hunger wakes it (see
		// starveAwake; one that slept because exhausted was woken as soon as
		// it was a hair less so)
		if (worst < 0 && starvingAwake(d) && std::max(d[SLEEPY], d[TIRED]) < prm.exhausted - prm.wakeRise && hungerMayWake())
			worst = HUNGER;
		return worst;
	}

	int chooseFace(const std::array<float, NUM_DRIVES>& d, float D, unsigned int tick) const {
		if (tick < surprisedUntil)
			return prm.faceSurprised;
		float distress = std::max({d[PAIN], d[FEAR], d[LONELY]});
		if (d[ANGER] >= prm.angryAt)
			return prm.faceAngry;
		if (distress >= prm.distressAt)
			return prm.faceSad;
		if (d[SLEEPY] >= (lastFace == prm.faceSleepy ? prm.sleepyUntil : prm.sleepyAt))
			return prm.faceSleepy;
		if (mood <= prm.sadMood || valence <= prm.sadValence)
			return prm.faceSad;
		if (mood >= prm.happyMood || (valence >= prm.contentValence && D <= prm.contentDrive))
			return prm.faceHappy;
		return prm.faceNeutral;
	}

	static std::array<float, NUM_DRIVES> normalize(const std::array<unsigned char, 17>& raw) {
		std::array<float, NUM_DRIVES> d{};
		for (int i = 0; i < NUM_DRIVES; i++)
			d[i] = raw[i] / 255.0f;
		return d;
	}

	// food (not a creature) close to where a device is
	bool isFoodAround(const SeenAgent& f, float x, float y) const {
		return f.who.empty() && f.edible >= 0.05f && f.eatable && std::fabs(wrapD(f.x - x)) < prm.makerNear && std::fabs(f.y - y) < prm.makerNear;
	}

	// the food maker remembered for this device here (exact), or else for
	// its kind and use elsewhere (elsewhere: only one that has made food)
	const FoodMaker* foodMakerFor(int category, int decision, float x, float y, bool* exact) const {
		const FoodMaker* other = nullptr;
		for (auto& m : foodMakers)
			if (m.category == category && m.decision == decision) {
				if (std::fabs(wrapD(m.x - x)) < 200.0f && std::fabs(m.y - y) < prm.sameLevel) {
					*exact = true;
					return &m;
				}
				if (m.uses > 0 && (!other || m.uses > other->uses))
					other = &m;
			}
		*exact = false;
		return other;
	}

	void judgeFoodMaker(const MindPerception& p) {
		if (pendingMaker.category < 0)
			return;
		// (what food is there is noted on getting to it: food that came
		// into sight on the way there is not of its making)
		if (!makerReached && std::fabs(dxTo(p, pendingMaker.x)) < 120.0f && std::fabs(p.y - pendingMaker.y) < prm.sameLevel) {
			makerReached = true;
			for (auto& f : p.visible)
				if (isFoodAround(f, pendingMaker.x, pendingMaker.y))
					makerFoodBefore.push_back(f.agent.get());
			return;
		}
		auto find = [&]() -> FoodMaker* {
			for (auto& m : foodMakers)
				if (m.category == pendingMaker.category && m.decision == pendingMaker.decision &&
					std::fabs(wrapD(m.x - pendingMaker.x)) < 200.0f && std::fabs(m.y - pendingMaker.y) < prm.sameLevel)
					return &m;
			return nullptr;
		};
		// (makerMax of each: makers, and dispensers that gave nothing. One
		// list for both let the makers push out the duds, and hungry norns
		// pressed the medicine cabinet over and over: 500 times in a run.)
		auto add = [&](const FoodMaker& m) {
			const bool dud = m.uses == 0;
			if ((size_t)std::count_if(foodMakers.begin(), foodMakers.end(), [&](auto& f) { return (f.uses == 0) == dud; }) >= prm.makerMax) {
				// (the least used maker, or the oldest dud)
				auto worst = foodMakers.end();
				for (auto it = foodMakers.begin(); it != foodMakers.end(); ++it)
					if ((it->uses == 0) == dud && (worst == foodMakers.end() || (!dud && it->uses < worst->uses)))
						worst = it;
				if (worst != foodMakers.end())
					foodMakers.erase(worst);
			}
			foodMakers.push_back(m);
		};
		if (makerReached)
			for (auto& f : p.visible)
				if (isFoodAround(f, pendingMaker.x, pendingMaker.y) &&
					std::find(makerFoodBefore.begin(), makerFoodBefore.end(), f.agent.get()) == makerFoodBefore.end()) {
					if (FoodMaker* m = find()) {
						// (back to it for more, and it worked: an achievement)
						if (++m->uses == 2)
							pendingHappened.push_back("help_yourself");
						m->fails = 0;
					} else {
						FoodMaker learned = pendingMaker;
						learned.uses = 1;
						add(learned);
					}
					MIND_LOG("[homeostat] creature {} t{}: {}@{} at {:.0f},{:.0f} made food (category {})\n", p.creatureId, p.tick,
						actionName(pendingMaker.decision), pendingMaker.category, pendingMaker.x, pendingMaker.y, f.category);
					pendingMaker.category = -1;
					return;
				}
		if (p.tick >= pendingMakerTick + prm.makerWindow) {
			if (makerReached) {
				if (FoodMaker* m = find()) {
					if (++m->fails >= 3 && m->uses > 0) {
						MIND_LOG("[homeostat] creature {} t{}: forgot {}@{} at {:.0f},{:.0f} as a food maker\n", p.creatureId, p.tick,
							actionName(m->decision), m->category, m->x, m->y);
						// (a dispenser stays, as one that gives nothing; anything else is let go)
						if (m->category == prm.dispenserCategory)
							m->uses = 0;
						else
							foodMakers.erase(foodMakers.begin() + (m - foodMakers.data()));
					}
				} else if (pendingMaker.category == prm.dispenserCategory) {
					FoodMaker dud = pendingMaker;
					dud.fails = 1;
					add(dud);
				}
			}
			pendingMaker.category = -1;
		}
	}

	// 1. Overall drive: severe needs dominate several mild ones.
	float overallDrive(const std::array<float, NUM_DRIVES>& d) const {
		float sum = 0.0f;
		for (int i = 0; i < NUM_DRIVES; i++)
			sum += prm.weights[i] * std::pow(std::clamp(d[i], 0.0f, 1.0f), prm.driveExpN);
		return std::pow(sum, 1.0f / prm.driveExpM);
	}

	static bool isVisible(const MindPerception& p, int category) {
		for (auto& s : p.visible)
			if (s.category == category)
				return true;
		return false;
	}

	Expectation& expectation(int category, int decision) {
		int key = (category + 1) * 64 + decision;
		auto it = expectations.find(key);
		if (it == expectations.end()) {
			// A new category starts from what this action has done on other
			// categories so far; the instinct is the fallback before any
			// experience with the action (6. instincts as starting points).
			Expectation e;
			e.delta = instinctFor(decision);
			auto def = innateDefaults.find(decision);
			if (def != innateDefaults.end()) {
				e.delta = def->second.delta;
				e.prior = def->second.prior;
			}
			int total = 0;
			std::array<float, NUM_DRIVES> sum{};
			for (auto& [k, other] : expectations) {
				if (k % 64 == decision && other.count > 0) {
					for (int i = 0; i < NUM_DRIVES; i++)
						sum[i] += other.delta[i] * other.count;
					total += other.count;
				}
			}
			if (total > 0) {
				float w = total + e.prior;
				for (int i = 0; i < NUM_DRIVES; i++)
					e.delta[i] = (sum[i] + e.delta[i] * e.prior) / w;
			}
			it = expectations.emplace(key, e).first;
		}
		return it->second;
	}

	// 3. Wanting: predicted drop in D, given current needs.
	float predictedRelief(const std::array<float, NUM_DRIVES>& d, float D, const Expectation& e) const {
		std::array<float, NUM_DRIVES> after{};
		// A starving body does not recover from tiredness or sleepiness (in
		// C2's chemistry they stay where they are, whatever the rest and
		// sleep scripts report: a sleeping norn at hunger 254 kept Tired 136
		// through 1292 ticks, a resting one Tired 223 through hundreds of
		// rests). So while starving, nothing is expected to relieve them,
		// and food comes first (owner, 2026-11-11).
		bool starving = d[HUNGER] >= prm.starveAwake;
		for (int i = 0; i < NUM_DRIVES; i++) {
			float delta = e.delta[i];
			if (starving && (i == TIRED || i == SLEEPY) && delta < 0.0f)
				delta = 0.0f;
			after[i] = std::clamp(d[i] + delta, 0.0f, 1.0f);
		}
		return D - overallDrive(after);
	}

	std::vector<Candidate> evaluate(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D) {
		std::vector<Candidate> out;
		// 5. Affect: negative valence dampens curiosity; Boredom raises it;
		// a pressing survival need quiets it.
		float survival = std::max({d[PAIN], d[HUNGER], d[COLD], d[HOT], d[INJURY], d[SUFFOCATE], d[THIRST]});
		float curiosity = seasonalCuriosity * prm.curiosity * (1.0f + prm.boredomCuriosityGain * d[BORED]) * std::clamp(1.0f + 10.0f * valence, 0.2f, 1.5f)
			* (1.0f - prm.survivalCuriosityDamp * std::clamp(survival, 0.0f, 1.0f));
		// the teaching machines in sight with words still new to it
		std::map<int, float> newWordsAt;
		for (auto& s : p.visible)
			if (s.newWords > 0.0f)
				newWordsAt[s.category] = std::max(newWordsAt[s.category], s.newWords);
		const int span = callSpan(prm, p, d);
		// food it could eat in sight (food makers: worked only without)
		bool foodInView = false;
		for (auto& s : p.visible)
			if (s.who.empty() && s.eatable && s.edible >= 0.05f && (s.reachable || s.swimReach))
				foodInView = true;
		// (seen: the object itself, for where it is)
		auto add = [&](int category, int decision, float distance, float edible, const SeenAgent* who = nullptr, const SeenAgent* seen = nullptr) {
			// what smells of poison is never eaten (a grendel's single bite of
			// the game's cyanide berries was enough to collapse it)
			if (decision == prm.eatDecision && edible < 0.0f)
				return;
			// Frankenstein's creature eats only plants: fruit, seeds, leaves,
			// roots, flowers (Shelley: "my food is not that of man")
			if (p.plantEater && decision == prm.eatDecision && !(category == 4 || category == 21 || category == 22 || category == 23 || category == 24 || category == 25))
				return;
			// a grendel won over by a norn's kindness does not hit it (Kinds.h;
			// owner, 2026-11-26); it still defends its friends (addDefend)
			if (p.genus == 1 && decision == prm.hitDecision && who && who->genus == 0 && who->affinity >= prm.wonOverAffinity)
				return;
			if (decision == prm.hitDecision && onlyWatches(p))
				return;
			Expectation& kind = expectation(category, decision);
			Expectation blend = kind;
			int known = kind.count;
			const Expectation* record = &kind; // whose learning progress counts
			Candidate c{category, decision, distance, 0, 0, 0};
			if (who && !who->who.empty()) {
				// a particular creature: its own record, as far as it goes
				// (looked up, not made: only dealings make a memory)
				const Expectation* own = nullptr;
				if (auto it = individuals.find(who->who); it != individuals.end())
					if (auto jt = it->second.find(decision); jt != it->second.end())
						own = &jt->second;
				known = own ? own->count : 0;
				record = own;
				float w = known / (known + prm.individualPrior);
				if (own)
					for (int i = 0; i < NUM_DRIVES; i++)
						blend.delta[i] = (1.0f - w) * kind.delta[i] + w * own->delta[i];
				c.target = who->agent;
				c.who = who->who;
				// and how it went with the numbers as they are now
				if (p.companySense > 0.0f) {
					c.side = sideOf(p, *who);
					if (auto it = bySide.find(sideKey(category, decision, c.side)); it != bySide.end()) {
						const float n = (float)it->second.count + it->second.seen, much = std::min(prm.sideMost, p.companySense * n / (n + prm.sidePrior));
						for (int i = 0; i < NUM_DRIVES; i++)
							blend.delta[i] += much * (it->second.delta[i] - blend.delta[i]);
					}
				}
			}
			// the healing and the rotten fruit: always that very fruit (the
			// engine knows them as fruit)
			if ((category == MIND_HEALING_FRUIT || category == MIND_ROTTEN_FRUIT) && who)
				c.target = who->agent;
			const Expectation& e = blend;
			c.want = predictedRelief(d, D, e);
			// What does not smell of food is not expected to ease hunger (a
			// seed among fruit; the smell is read from what eating does), though
			// eating it may still be pleasant.
			if (decision == prm.eatDecision && edible < 0.05f && e.delta[HUNGER] < 0.0f) {
				Expectation unscented = e;
				unscented.delta[HUNGER] = 0.0f;
				c.want = predictedRelief(d, D, unscented);
			}
			// Food is less pleasant the fuller one is (negative alliesthesia:
			// Cabanac 1971; sensory-specific satiety, Rolls; Berridge 1991).
			// Eating eases the need for pleasure, boredom and stress (the
			// genomes' own eating stimulus), so full creatures ate for fun:
			// 68% of meals that fed went to creatures with Hunger under 64
			// and 13% to those at 150 or more, in a crowded world short of
			// food (2026-11-16). Below satiationHunger, what eating is
			// expected to ease besides hunger shrinks with hunger, to
			// satedLiking when full. OPENC2E_NO_ALLIESTHESIA turns it off.
			static const bool noAlliesthesia = devenv("OPENC2E_NO_ALLIESTHESIA") != nullptr;
			if (!noAlliesthesia && decision == prm.eatDecision && (category < 36 || category > 39) && d[HUNGER] < prm.satiationHunger) {
				float liking = std::max(prm.satedLiking, d[HUNGER] / prm.satiationHunger);
				Expectation sated = e;
				if (edible < 0.05f && sated.delta[HUNGER] < 0.0f)
					sated.delta[HUNGER] = 0.0f;
				for (int i = 0; i < NUM_DRIVES; i++)
					if (i != HUNGER && sated.delta[i] < 0.0f)
						sated.delta[i] *= liking;
				c.want = predictedRelief(d, D, sated);
			}
			// full: unpleasant (fullHunger), by the body's own hunger, as a
			// full stomach is felt (the season's appetite and eating ahead of
			// need raise how hungry it feels: a norn with no hunger at all
			// felt 0.48 and ate; in autumn it is full a little later)
			// (not a cure: the healing fruit is eaten full or not)
			if (!noAlliesthesia && decision == prm.eatDecision && (category < 36 || category > 39) && category != MIND_HEALING_FRUIT) {
				const float full = prm.fullHunger * (1.0f - autumnShare);
				if (bodyHunger < full)
					c.want = std::min(c.want, 0.0f) - prm.fullCost * (1.0f - bodyHunger / full);
			}
			// a device that has made food (foodMakers), when hungry with none
			// in sight; an untried dispenser, when hungrier
			float makerPull = 0.0f;
			if (seen && seen->who.empty() && seen->edible < 0.05f && decision >= 1 && decision <= 3 && !foodInView && d[HUNGER] >= prm.satiationHunger) {
				bool exact = false;
				const FoodMaker* m = foodMakerFor(category, decision, seen->x, seen->y, &exact);
				if (m && m->uses > 0) {
					Expectation made = e;
					made.delta[HUNGER] = std::min(made.delta[HUNGER], -prm.makerMeal * m->uses / (m->uses + 1.0f) * (exact ? 1.0f : 0.5f));
					c.want = std::max(c.want, predictedRelief(d, D, made));
					c.maker = true;
				} else if (!(m && exact) && category == prm.dispenserCategory && decision != 3 && d[HUNGER] >= prm.makerTryHunger)
					makerPull = prm.makerTryPull * d[HUNGER];
			}
			static const bool countCuriosity = devenv("OPENC2E_COUNT_CURIOSITY") != nullptr;
			if (countCuriosity || known < prm.firstTries || !record)
				c.novelty = curiosity / std::sqrt(1.0f + known);
			else
				c.novelty = curiosity * std::min(prm.lpMax, record->progress() / prm.lpScale);
			// curiosity about words still to learn there (prm.wordCuriosity), with
			// curiosity's boredom, temper and needs (against the default scale)
			// (only while the machine in sight still has words new to it)
			if (category >= 0 && (decision == 1 || decision == 2))
				if (auto nw = newWordsAt.find(category); nw != newWordsAt.end() && nw->second > 0.0f) {
					auto it = wordProgress.find(category);
					const float progress = it != wordProgress.end() ? it->second : prm.wordPrior;
					c.words = prm.wordCuriosity * wordStageWeight((int)p.stage) * progress * std::clamp(curiosity / 0.02f, 0.3f, 2.0f);
					c.novelty += c.words;
				}
			c.score = c.want + c.novelty - prm.distanceCost * distance;
			if (category >= 0 && category < (int)habituation.size()) {
				// 4. habituation scales the pull of an object
				float pull = c.want + c.novelty;
				c.score = pull * habituation[category] - prm.distanceCost * distance;
			}
			if (inEpisodeJustEnded && category == current.category && decision == current.decision)
				c.score += prm.commitment;
			c.score += makerPull;
			const auto& z = appliedTemperament;
			for (auto& n : nudges)
				if (nudgeHolds(n, p, category, decision)) {
					if (n.verbs.empty() && n.nouns.empty())
						c.score += prm.innateNudge * n.effect();
					else // told to: at full pull for the first half, then fading, and by its temper
						// and sociability ("stay": kept up, fading only in its last quarter)
						c.toldPull += prm.obey * obedience(n) * (isStay(n) ? prm.stayObey * std::min(1.0f, 4.0f * (1.0f - (float)p.heardAge / prm.stayTicks)) : std::min(1.0f, 2.0f * (1.0f - (float)p.heardAge / prm.heardTicks)) * (heardDone > 0 ? 0.25f : 1.0f)) * (p.heardNamed ? 1.25f : 1.0f) * (p.imprinted ? prm.imprintObey : 1.0f) * std::clamp(1.0f - 0.25f * z[4] + 0.15f * z[3], 0.3f, 1.6f) *
									  (p.answeredNeed >= 0 ? prm.answerWeight : 1.0f); // (an answer to a need it spoke of: more)
				}
			if (c.toldPull > 0.0f && c.score < 0.0f && e.delta[PAIN] < 0.05f && e.delta[FEAR] < 0.05f)
				c.score *= prm.toldReluctance;
			c.score += c.toldPull;
			// called: to look at what it was called to
			if (decision == 0 && category >= 0 && category == p.calledCategory && p.calledAge >= 0 && p.calledAge < span)
				// (told to do something it knows the word for: less; a held
				// look fades only in its last quarter)
				c.score += (p.calledToLook ? prm.lookPull : prm.callPull) * (p.heardVerb >= 0 && p.heardAge >= 0 && p.heardAge <= p.calledAge + 1 ? 0.35f : 1.0f) *
						   (span > prm.callTicks ? std::min(1.0f, 4.0f * (1.0f - (float)p.calledAge / span)) : 1.0f - 0.5f * p.calledAge / span) * (p.heardNamed ? 1.25f : 1.0f) * (p.imprinted ? prm.imprintObey : 1.0f) * std::clamp(1.0f + 0.2f * z[3], 0.5f, 1.5f);
			if (p.electrophile && (decision == 1 || decision == 2) &&
				(category == 2 || category == 8 || category == 27 || category == 28 || category == 29 || category == 32 || category == 33 || category == 35))
				c.score += prm.electrophilePull;
			// ettins keep the world's machines going (Nature.h, MACHINE_MINDER): drawn to push
			// and pull them, the more for boredom
			if (p.machineMinder > 0 && !p.electrophile && (decision == 1 || decision == 2) &&
				(category == 2 || category == 8 || category == 27 || category == 28 || category == 29 || category == 32 || category == 33 || category == 35))
				c.score += p.machineMinder * prm.ettinMachinePull * (0.5f + d[BORED]);
			for (auto& q : p.quirkPulls) // (its tastes: Quirks.h)
				if (q.category == category && q.decision == decision)
					c.score += q.by * (q.by < 0 && d[HUNGER] > 0.8f ? 0.0f : 1.0f);
			if (who && !who->who.empty()) {
				c.score += prm.strangerBias * z[0] * (1.0f - who->familiarity); // boldness
				if (decision == prm.hitDecision)
					c.score += prm.temperHit * z[4] * (0.3f + d[ANGER]); // temper
				if (decision == prm.hitDecision && c.side == OUTNUMBERED)
					c.score -= prm.sideWary * wary * std::min(2.0f, p.companySense);
				c.score += byGroup(p, d, *who, decision, c.side);
			}
			out.push_back(c);
		};
		for (auto& a : *p.actions) {
			if (a.needsObject) {
				for (auto& s : p.visible)
					if (p.attentionOnHand && s.category != p.heldCategory)
						continue; // (waved at: its attention is held on the hand, or what it holds)
					else if (a.decision == prm.eatDecision && !s.eatable)
						continue; // (see SeenAgent::eatable)
					else if (((s.reachable || (s.swimReach && willSwim(p, s.under))) && (s.activatable || (a.decision != 1 && a.decision != 2 && a.decision != 3))) ||
						// (called to look at it, or told to come to it: over its
						// head too, as the hand mostly is)
						(a.decision == 0 && s.category == p.calledCategory && p.calledAge >= 0 && p.calledAge < span) ||
						(a.decision == 4 && p.heardVerb == 4 && p.heardAge >= 0 && p.heardAge < prm.heardTicks && s.category == (p.heardNoun >= 0 ? p.heardNoun : 1) && std::fabs(s.y - p.y) < 160.0f))
						add(s.category, a.decision, s.distance, s.edible, (s.who.empty() && s.category != MIND_HEALING_FRUIT && s.category != MIND_ROTTEN_FRUIT) ? nullptr : &s, &s);
					else if (p.canFly && !s.reachable && !s.wet && a.decision != 0 && (s.activatable || a.decision > 3)) {
						// out of reach on foot: fly to it, for what doing that
						// with it is worth, less the flight
						FlightOffer o;
						if (!flightOffer(p, s.x, s.y, o) || o.landY - s.y > 70.0f || o.landY - s.y < -20.0f)
							continue;
						const size_t before = out.size();
						add(s.category, a.decision, s.distance, s.edible, (s.who.empty() && s.category != MIND_HEALING_FRUIT && s.category != MIND_ROTTEN_FRUIT) ? nullptr : &s, &s);
						if (out.size() > before) {
							Candidate c{-1, 0, s.distance, out.back().want, 0, out.back().score - prm.flyCost * o.effort};
							out.pop_back();
							c.chain = true;
							c.food = a.decision == prm.eatDecision;
							c.place = "reach";
							flyTo(c, s.x, s.y);
							out.push_back(c);
						}
					}
			} else {
				// plain wandering never walks off dry land into water (food,
				// forage and seeking trips already check; the pond's new ramp let
				// wandering norns walk in and wade there, regression batch reg3)
				// (a swimmer at home in the water wanders in: swimsForFun)
				int dir = (a.decision == 26) ? 10 : (a.decision == 27) ? 11 : a.decision;
				if ((dir == 10 || dir == 11) && waterSide(p, dir) && !swimsForFun(p))
					continue;
				// nor walks into a wall right ahead (owner, 2026-11-10)
				if ((dir == 10 || dir == 11) && wallAhead(p, dir))
					continue;
				// nor a way found blocked here lately
				if ((dir == 10 || dir == 11) && isBlocked(p, dir))
					continue;				// nor a drop it has learned hurts
				if ((dir == 10 || dir == 11) && cliffAhead(p, dir))
					continue;
				add(-1, a.decision, 0.0f, 0.0f);
			}
		}
		// temperament: the shy back away from strangers close by; the sociable
		// go toward company; the energetic pace about when nothing presses
		{
			const auto& z = appliedTemperament;
			const SeenAgent* company = nullptr;
			float best = -1e9f;
			for (auto& s : p.visible) {
				if (s.who.empty())
					continue;
				if (z[0] < -0.5f && s.familiarity < 0.2f && s.distance < 250.0f) {
					int dir = dxTo(p, s.x) < 0 ? 11 : 10;
					if (!waterAhead(p, dir) && !wallAhead(p, dir)) {
						Candidate c{-1, dir, 0, prm.shyRetreat * -z[0] * (1.0f - s.familiarity), 0, 0};
						c.score = c.want;
						c.chain = true;
						c.who = "shy of " + s.who;
						out.push_back(c);
					}
				}
				float liked = s.affinity + 0.5f * s.familiarity - s.fear;
				if (s.reachable && s.distance > 150.0f && liked > best) {
					best = liked;
					company = &s;
				}
			}
			if (company && z[3] > 0.3f && company->fear < prm.retreatFear) {
				int dir = dxTo(p, company->x) < 0 ? 10 : 11;
				if (!waterAhead(p, dir) && !wallAhead(p, dir) && !isBlocked(p, dir)) {
					Candidate c{-1, dir, 0, prm.socialFollow * z[3] * (0.5f + std::max(0.0f, company->affinity)), 0, 0};
					c.score = c.want;
					c.chain = true;
					c.who = "toward " + company->who;
					out.push_back(c);
				}
			}
			if (D < 0.25f)
				for (auto& c : out)
					if (c.category < 0 && (c.decision == 26 || c.decision == 27))
						c.score += prm.energyPace * z[2];
		}
		// a feared creature close by: back away from it
		for (auto& s : p.visible) {
			if (s.who.empty() || s.fear < prm.retreatFear || s.distance > 400.0f)
				continue;
			int dir = dxTo(p, s.x) < 0 ? 11 : 10;
			if (waterAhead(p, dir) || wallAhead(p, dir))
				continue;
			Expectation away;
			away.delta[FEAR] = -0.3f * s.fear;
			Candidate c{-1, dir, 0, predictedRelief(d, D, away), 0, 0};
			c.score = c.want;
			c.chain = true;
			c.who = "away from " + s.who;
			out.push_back(c);
		}
		addLeave(p, d, out);
		// Crowded: get out of the crowd, toward the side with fewer others.
		// Walking off eases Crowded only once the others are out of sight,
		// too late for the walk to be credited with it, so without this a
		// crowded creature never learns to leave (owner, 2026-11-26: a crowd
		// of 28 under the incubator, 17 of them there for a whole run).
		if (d[CROWDED] >= prm.crowdLeaveAt) {
			float west = 0, east = 0;
			for (auto& s : p.visible)
				if (!s.who.empty() && s.distance < prm.crowdRadius)
					(dxTo(p, s.x) < 0 ? west : east) += crowds(p, s);
			if (west + east >= prm.crowdCount) {
				int first = west > east ? 11 : 10;
				for (int dir : {first, 21 - first}) {
					const float ahead = dir == 11 ? east : west;
					// (nor toward another crowd further on: between the two
					// crowds of rooms 27 and 28 they walked back and forth,
					// three in four back within 600 ticks, 2026-11-26)
					if (ahead > (west + east) / 2 || othersAhead(p, dir, prm.crowdRadius) >= prm.crowdCount || waterAhead(p, dir) || wallAhead(p, dir) ||
						isBlocked(p, dir) || cliffAhead(p, dir))
						continue;
					Expectation away;
					away.delta[CROWDED] = -prm.crowdRelief * d[CROWDED];
					Candidate c{-1, dir, 0, predictedRelief(d, D, away), 0, 0};
					c.score = c.want;
					c.chain = true;
					c.who = "out of the crowd";
					out.push_back(c);
					break;
				}
			}
		}
		addSeekCandidates(p, d, D, out);
		addFlyAbout(p, d, D, out);
		addTold(p, out);
		inEpisodeJustEnded = false;
		return out;
	}
	bool inEpisodeJustEnded = false;

	// How much the best action on a category would help, counting only what
	// the creature has experienced or a specific instinct names: a vague hunch
	// ("eat anything when hungry") is reason to try what is at hand, not to
	// travel across the world for it.
	float knownRelief(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, int category) {
		float best = 0.0f;
		for (auto& a : *p.actions) {
			if (!a.needsObject)
				continue;
			Expectation& e = expectation(category, a.decision);
			if (e.count == 0 && e.prior <= 0.0f)
				continue;
			best = std::max(best, predictedRelief(d, D, e));
		}
		return best;
	}

	bool knowsFoodNear(float x, float y) const {
		for (auto& fp : foodPlaces)
			if (std::fabs(wrapD(fp.x - x)) < prm.foodMerge && std::fabs(fp.y - y) < prm.sameLevel)
				return true;
		return false;
	}

	void rememberFood(float x, float y, unsigned int tick, float confidence, bool meal, int category = -1) {
		for (auto& fp : foodPlaces)
			if (std::fabs(wrapD(fp.x - x)) < prm.foodMerge && std::fabs(fp.y - y) < prm.sameLevel) {
				fp.x = fp.x + wrapD(x - fp.x) / 4.0f; // (the short way round)
				fp.tick = tick;
				if (category >= 0)
					fp.category = category;
				fp.confidence = std::max(fp.confidence, confidence);
				fp.meals += meal ? 1 : 0;
				return;
			}
		if (foodPlaces.size() >= prm.foodPlaceMax) {
			// forget the least valuable: low confidence, few meals, long ago
			auto worst = std::min_element(foodPlaces.begin(), foodPlaces.end(), [](const FoodPlace& a, const FoodPlace& b) {
				return a.confidence * (1 + a.meals) < b.confidence * (1 + b.meals);
			});
			foodPlaces.erase(worst);
			foodTrip = -1; // indices moved
		}
		foodPlaces.push_back({x, y, tick, confidence, meal ? 1 : 0, 0});
		foodPlaces.back().category = category;
	}

	// What eating is expected to do for hunger: a typical meal, or the best
	// meal of something food-smelling it has had, if that was more.
	float expectedMealRelief(const std::array<float, NUM_DRIVES>& d, float D) {
		Expectation typical;
		typical.delta[HUNGER] = -prm.scentHungerRelief * 0.6f;
		for (auto& [key, e] : expectations) {
			auto sc = scents.find(key / 64 - 1);
			if (key % 64 == prm.eatDecision && e.count > 0 && sc != scents.end() && sc->second >= 0.2f)
				typical.delta[HUNGER] = std::min(typical.delta[HUNGER], std::max(e.delta[HUNGER], -prm.scentHungerRelief * 1.5f));
		}
		return predictedRelief(d, D, typical);
	}

	// ---- The place map ----
	Cell cellOf(float x, float y) const {
		if (wrapW > 0) {
			x = std::fmod(x, wrapW);
			if (x < 0)
				x += wrapW;
		}
		return {(int)std::floor(x / prm.cellWidth), (int)std::floor(y / prm.cellHeight)};
	}
	void addEdge(Cell from, Cell to, int dir, float cost, bool taken, bool wet = false) {
		auto& edges = placeMap[from];
		for (auto& e : edges)
			if (e.to == to && e.dir == dir) {
				if (wet)
					e.wet = true;
				if (taken) {
					int n = std::min(e.uses, 9);
					e.cost = (e.cost * n + cost) / (n + 1);
					e.uses++;
					e.fails = std::max(0, e.fails - 1);
				}
				return;
			}
		if (placeEdges >= prm.placeEdgeMax)
			return;
		edges.push_back({to, dir, cost, taken ? 1 : 0, 0, wet});
		placeEdges++;
	}
	// Every tick: a step from one cell into the next under the creature's
	// own power (walking, climbing, dropping; not riding or carried) is a way
	// between them. A level step is assumed to go back the same way too.
	// (Moved by a script is not its own power: the stream under the cave
	// lift carries creatures east along the channel 14 px a tick, which was
	// taken for walking east from the shaft's floor through the rock, and
	// creatures walked into that wall for ever; owner, 2026-11-13.)
	void updatePlaceMap(const MindPerception& p) {
		Cell c = cellOf(p.x, p.y);
		const bool wet = p.inWater || p.swimming;
		// into deep water just now: the steps down that brought it there
		// (off a dock, a shore) are wet too, the newest first
		if (wet && !lastWet)
			for (auto it = recentEdges.rbegin(); it != recentEdges.rend() && p.tick <= it->tick + 10 && it->to.second > it->from.second; ++it)
				for (auto& e : placeMap[it->from])
					if (e.to == it->to && e.dir == it->dir)
						e.wet = true;
		lastWet = wet;
		// (nor flown: the place map is of ways on foot, and a creature that
		// had flown off a ledge would walk off it; flights are learned apart,
		// learnFlights)
		if (!mapCellValid || p.riding || p.carried || p.scriptMoved || p.flying) {
			mapCell = c;
			mapX = p.x;
			mapY = p.y;
			mapWet = wet;
			mapCellValid = !p.riding && !p.carried && !p.scriptMoved && !p.flying;
			return;
		}
		if (c == mapCell) {
			mapWet = mapWet || wet;
			return;
		}
		bool walking = inEpisode && (current.category >= 0 || current.decision == 10 || current.decision == 11 || current.decision == 26 || current.decision == 27);
		float mx = -dxTo(p, mapX), my = p.y - mapY; // how far it came
		if (walking && std::fabs(mx) + std::fabs(my) < prm.cellWidth * 3) { // (no more in one go: a teleport)
			int dir = mx < -2.0f ? 10 : mx > 2.0f ? 11 : (current.decision == 10 || current.decision == 11) ? current.decision : 0;
			if (dir) {
				const bool w = mapWet || wet;
				addEdge(mapCell, c, dir, std::fabs(mx) + std::fabs(my), true, w);
				if (std::fabs(my) < prm.cellHeight * 0.3f)
					addEdge(c, mapCell, dir == 10 ? 11 : 10, std::fabs(mx), false, w);
				recentEdges.push_back({mapCell, c, dir, p.tick});
				if (recentEdges.size() > 6)
					recentEdges.erase(recentEdges.begin());
			}
		}
		mapWet = wet;
		mapCell = c;
		mapX = p.x;
		mapY = p.y;
	}

	// Food further than a straight walk: search the place map (and the
	// remembered rides) for the remembered meal best worth its way, and
	// offer the first step. Returns whether a step was offered.
	bool addRouteToFood(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float meal, std::vector<Candidate>& out) {
		struct Step {
			int dir = 0, category = -1, decision = -1;
			int lift = -1; // a learned lift ride (index in links): walk to it, call it, ride it
			int swim = -1; // a learned crossing (index in swimLinks): walk to where it goes in, swim it
			bool fly = false; // a flight from here, to (fx, fy)
			float fx = 0, fy = 0;
		};
		const bool canSwim = !p.inWater && willSwim(p);
		const float swimCost = prm.swimCostBase - waterEase(p);
		Cell start = cellOf(p.x, p.y);
		std::map<Cell, float> dist;
		std::map<Cell, Step> first;
		using QE = std::pair<float, Cell>;
		std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
		dist[start] = 0;
		q.push({0, start});
		while (!q.empty()) {
			auto [c0, cell] = q.top();
			q.pop();
			if (c0 > dist[cell] || c0 > prm.routeMaxCost)
				continue;
			auto relax = [&](Cell to, float w, Step step) {
				float nd = c0 + w;
				auto it = dist.find(to);
				if (it == dist.end() || nd < it->second) {
					dist[to] = nd;
					first[to] = cell == start ? step : first[cell];
					q.push({nd, to});
				}
			};
			if (auto it = placeMap.find(cell); it != placeMap.end())
				for (auto& e : it->second) {
					if (e.fails > e.uses + 2 || e.wet)
						continue; // tried and failed too often; in or into deep water
					if (cell == start && (isBlocked(p, e.dir) || wallAhead(p, e.dir) || waterAhead(p, e.dir)))
						continue;
					relax(e.to, e.cost * (1.0f + 0.5f * e.fails) * (e.uses == 0 ? 1.5f : 1.0f), {e.dir, -1, -1});
				}
			// rides: a device used from this cell (or next to it on the level)
			for (auto& tl : travelLinks) {
				if (tl.fails > tl.uses)
					continue;
				Cell from = cellOf(tl.fromX, tl.fromY);
				if (from.second != cell.second || std::abs(from.first - cell.first) > 1)
					continue;
				Step step{0, tl.category, tl.decision};
				if (cell == start) {
					bool ready = false;
					for (auto& sa : p.visible)
						if (sa.category == tl.category && sa.reachable && sa.activatable)
							ready = true;
					if (isFutile(p, tl.category, tl.decision))
						continue;
					if (!ready) {
						// not at hand from here: walk to where it was used
						if (std::fabs(dxTo(p, tl.fromX)) <= prm.atPlace)
							continue;
						int dir = dxTo(p, tl.fromX) < 0 ? 10 : 11;
						if (isBlocked(p, dir) || wallAhead(p, dir) || waterAhead(p, dir))
							continue;
						step = {dir, -1, -1};
					}
				}
				relax(cellOf(tl.toX, tl.toY), prm.floorChangeDistance + std::fabs(dxTo(p, tl.fromX)) * (cell == start ? 1.0f : 0.0f), step);
			}
			// learned lift rides: from the floor at the lift to the floor it took the creature to
			for (size_t i = 0; i < links.size(); i++) {
				const Link& l = links[i];
				Cell from = cellOf(l.x, l.fromY);
				if (from.second != cell.second || std::abs(from.first - cell.first) > 1)
					continue;
				Step step;
				step.lift = (int)i;
				relax(cellOf(l.x, l.toY), prm.floorChangeDistance, step);
			}
			// flights, by a creature that can fly now: from here, to any
			// remembered meal or the far end of a flight it knows, if the
			// engine finds a way; from further on, by the ones it knows
			if (p.canFly && cell == start) {
				auto fly = [&](float x, float y, float more) {
					FlightOffer o;
					if (cellOf(x, y) == start || nearOnFoot(p, x, y) || !flightOffer(p, x, y, o) || std::fabs(o.landY - y) > prm.sameLevel)
						return;
					Step step;
					step.fly = true, step.fx = x, step.fy = y;
					relax(cellOf(x, y), more * (prm.flyEffortPx * o.effort + 100.0f), step);
				};
				for (auto& fp : foodPlaces)
					if (p.tick >= fp.cooldownUntil)
						fly(fp.x, fp.y, 1.0f);
				for (auto& fl : flightLinks)
					if (fl.fails <= fl.uses + 1)
						fly(fl.toX, fl.toY, 1.0f);
			} else if (p.canFly)
				for (auto& fl : flightLinks) {
					Cell from = cellOf(fl.fromX, fl.fromY);
					if (fl.fails > fl.uses + 1 || from.second != cell.second || std::abs(from.first - cell.first) > 1)
						continue;
					Step step;
					step.fly = true, step.fx = fl.toX, step.fy = fl.toY;
					relax(cellOf(fl.toX, fl.toY), prm.floorChangeDistance + std::hypot(wrapD(fl.toX - fl.fromX), fl.toY - fl.fromY) * 1.5f, step);
				}
			// crossings of deep water, by a creature that will swim
			for (size_t i = 0; canSwim && i < swimLinks.size(); i++) {
				const SwimLink& sl = swimLinks[i];
				Cell from = cellOf(sl.fromX, sl.fromY);
				if (sl.fails > sl.uses + 1 || from.second != cell.second || std::abs(from.first - cell.first) > 1)
					continue;
				Step step;
				step.swim = (int)i;
				relax(cellOf(sl.toX, sl.toY), std::fabs(sl.toX - sl.fromX) * swimCost * (sl.uses == 0 ? 1.5f : 1.0f), step);
			}
		}
		// the meal best worth its way
		int bestIdx = -1;
		float bestWant = 0, bestCost = 0;
		Step bestStep;
		for (size_t i = 0; i < foodPlaces.size(); i++) {
			const FoodPlace& fp = foodPlaces[i];
			if (p.tick < fp.cooldownUntil)
				continue;
			Cell fc = cellOf(fp.x, fp.y);
			for (int ox = -1; ox <= 1; ox++)
				for (int oy = -1; oy <= 1; oy++) {
					Cell c{fc.first + ox, fc.second + oy};
					if (c == start)
						continue; // there already, or nearly: the walk or the food in sight takes over
					auto it = dist.find(c);
					if (it == dist.end())
						continue;
					float cost = it->second + (std::abs(ox) + std::abs(oy)) * prm.cellWidth;
					float want = meal * fp.confidence * travelDiscount(cost, 0, d[HUNGER]);
					if (want > bestWant) {
						bestWant = want;
						bestIdx = (int)i;
						bestCost = cost;
						bestStep = first[c];
					}
				}
		}
		if (bestIdx < 0 || bestWant < prm.seekMinWant || (bestStep.dir == 0 && bestStep.category < 0 && bestStep.lift < 0 && bestStep.swim < 0 && !bestStep.fly))
			return false;
		// a crossing: walk to where it goes in, then in, the way across
		if (bestStep.swim >= 0) {
			const SwimLink& sl = swimLinks[bestStep.swim];
			const bool there = std::fabs(dxTo(p, sl.fromX)) <= prm.atPlace;
			const int dir = there ? (dxTo(p, sl.toX) < 0 ? 10 : 11) : (dxTo(p, sl.fromX) < 0 ? 10 : 11);
			if (isBlocked(p, dir) || wallAhead(p, dir))
				return false;
			bestStep.dir = dir;
		}
		// a lift ride: get to the lift, ride it if it is here, else call it
		if (bestStep.lift >= 0) {
			const Link& l = links[bestStep.lift];
			const SeenAgent* lift = nullptr;
			const SeenAgent* button = nullptr;
			for (auto& sa : p.visible) {
				if (sa.category == prm.liftCategory)
					lift = &sa;
				if (sa.category == prm.buttonCategory && sa.reachable && sa.activatable && std::fabs(sa.y - p.y) < prm.sameLevel)
					button = &sa;
			}
			bool liftHere = liftAtHand(p, lift); // (else it is called)
			if (std::fabs(dxTo(p, l.x)) > prm.atPlace) {
				int dir = dxTo(p, l.x) < 0 ? 10 : 11;
				if (isBlocked(p, dir) || wallAhead(p, dir) || waterAhead(p, dir))
					return false;
				bestStep = {dir, -1, -1};
			} else if (liftHere && !isFutile(p, prm.liftCategory, l.decision))
				bestStep = {0, prm.liftCategory, l.decision};
			else if (button && !dudButtonAt(p) && !isFutile(p, prm.buttonCategory, 1))
				bestStep = {0, prm.buttonCategory, 1};
			else
				return false;
		}
		// a route that has not got any shorter for a while: that place is out
		// of reach from here for now
		if (bestIdx != routeTarget) {
			routeTarget = bestIdx;
			routeBest = bestCost;
			routeSince = p.tick;
		} else if (bestCost < routeBest - prm.foodTripGain) {
			routeBest = bestCost;
			routeSince = p.tick;
		} else if (p.tick > routeSince + prm.foodTripTicks * 2) {
			FoodPlace& t = foodPlaces[bestIdx];
			t.confidence *= 0.5f;
			t.cooldownUntil = p.tick + prm.foodCooldown;
			MIND_LOG("[homeostat] creature {} t{}: the way to food at {:.0f},{:.0f} gets no shorter; giving it a rest\n", p.creatureId, p.tick, t.x, t.y);
			routeTarget = -1;
			return false;
		}
		foodTrip = -1; // (the straight-line trip check does not apply)
		// developer aid: OPENC2E_WATCH_ROUTES (1, or a creature id) prints each
		// route step offered: the food it leads to and the step
		static const char* watchRoutes = devenv("OPENC2E_WATCH_ROUTES");
		if (watchRoutes && (std::string(watchRoutes) == "1" || std::to_string(p.creatureId) == watchRoutes)) {
			const FoodPlace& t = foodPlaces[bestIdx];
			fmt::print("[homeostat] creature {} t{}: ROUTE at {:.0f},{:.0f} cell {},{} to food {:.0f},{:.0f} cost {:.0f}: step dir {} cat {} dec {} lift {}\n", p.creatureId, p.tick, p.x,
				p.y, start.first, start.second, t.x, t.y, bestCost, bestStep.dir, bestStep.category, bestStep.decision, bestStep.lift);
		}
		Candidate c{bestStep.category, bestStep.category >= 0 ? bestStep.decision : bestStep.dir, bestCost, bestWant, 0, bestWant};
		c.chain = true;
		c.food = true;
		c.route = true;
		c.swimLink = bestStep.swim;
		if (bestStep.fly) {
			c.category = -1, c.decision = 0;
			flyTo(c, bestStep.fx, bestStep.fy);
		}
		out.push_back(c);
		return true;
	}

	float travelDiscount(float distance, int floors, float hunger) const {
		float half = prm.travelHalf * (1.0f + prm.hungerPatience * hunger * hunger);
		return std::pow(0.5f, (distance + floors * prm.floorChangeDistance) / half);
	}

	// Heading for the best place on the food map (same floor: walk; another
	// floor: steps toward changing floors).
	void addFoodSeek(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		for (auto& s : p.visible)
			if (s.reachable && s.edible > 0.1f)
				return; // food at hand
		float meal = expectedMealRelief(d, D);
		if (meal < prm.seekMinWant)
			return;
		const FoodPlace* bestSame = nullptr;
		const FoodPlace* bestOther = nullptr;
		float wantSame = 0.0f, wantOther = 0.0f;
		// progress on the current trip
		if (foodTrip >= 0 && foodTrip < (int)foodPlaces.size()) {
			FoodPlace& t = foodPlaces[foodTrip];
			float dist = std::fabs(dxTo(p, t.x)) + std::fabs(t.y - p.y);
			bool moved = std::fabs(dxTo(p, foodTripFromX)) + std::fabs(p.y - foodTripFromY) > prm.foodTripGain * 0.5f;
			if (dist < foodTripBest - prm.foodTripGain && moved) {
				foodTripBest = dist;
				foodTripSince = p.tick;
				foodTripFromX = p.x;
				foodTripFromY = p.y;
			} else if (p.tick > foodTripSince + prm.foodTripTicks) {
				t.confidence *= 0.5f; // out of reach from here, for now
				t.cooldownUntil = p.tick + prm.foodCooldown;
				foodTrip = -1;
			}
		}
		for (auto& fp : foodPlaces) {
			if (p.tick < fp.cooldownUntil)
				continue;
			float dx = std::fabs(dxTo(p, fp.x)), dy = std::fabs(fp.y - p.y);
			bool same = dy < prm.sameLevel;
			if (same && dx < prm.foodArrived)
				continue; // here already
			int floors = same ? 0 : std::max(1, (int)std::lround(dy / prm.scentFloorStep));
			float want = meal * fp.confidence * travelDiscount(dx, floors, d[HUNGER]);
			if (same && want > wantSame) {
				wantSame = want;
				bestSame = &fp;
			} else if (!same && want > wantOther) {
				wantOther = want;
				bestOther = &fp;
			}
		}
		// The place map steps in where a straight walk will not do: the best
		// meal is on another floor, or the walk toward it is barred (water, a
		// wall, a drop). A meal along this floor is walked to directly, even
		// to a spot not yet on the map. (Routes everywhere crowded out
		// searching: batch norns kept going back to remembered, emptied spots.)
		{
			bool walkable = false;
			if (bestSame && wantSame >= prm.seekMinWant && wantSame >= wantOther) {
				int dir = dxTo(p, bestSame->x) < 0 ? 10 : 11;
				walkable = !waterAhead(p, dir) && !((dir == 10 && !canWest) || (dir == 11 && !canEast) || isBlocked(p, dir) || cliffAhead(p, dir, bestSame->y));
			}
			if (!walkable && addRouteToFood(p, d, meal, out))
				return; // a known way, step by step
			if (walkable) {
				routeTarget = -1;
				addFlight(p, wantSame, bestSame->x, bestSame->y, "", out, true);
			}
		}
		// a known link toward the best place, if it saves a long way
		{
			const FoodPlace* target = (bestSame && wantSame >= wantOther) ? bestSame : bestOther;
			float want = std::max(wantSame, wantOther);
			Candidate t{};
			t.food = true;
			if (target && want >= prm.seekMinWant)
				addLinkToward(p, target->x, target->y, want, t, out);
		}
		auto startTrip = [&](const FoodPlace* fp) {
			int idx = (int)(fp - foodPlaces.data());
			if (idx != foodTrip) {
				foodTrip = idx;
				foodTripBest = std::fabs(dxTo(p, fp->x)) + std::fabs(fp->y - p.y);
				foodTripSince = p.tick;
				foodTripFromX = p.x;
				foodTripFromY = p.y;
			}
		};
		if (bestSame && wantSame >= prm.seekMinWant && wantSame >= wantOther) {
			startTrip(bestSame);
			int decision = dxTo(p, bestSame->x) < 0 ? 10 : 11;
			if (crossingAhead(p, decision)) {
				Candidate t{};
				t.food = true;
				addBoatInstead(p, decision, wantSame, t, out);
				return;
			}
			if (!((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision) || cliffAhead(p, decision, bestSame->y))) {
				Candidate c{-1, decision, std::fabs(dxTo(p, bestSame->x)), wantSame, 0, wantSame};
				c.chain = true;
				c.food = true;
				// (the walk ends at the place, not past it: a norn walked past
				// its food place at x 4200 and back, 650 px a walk, nine times
				// in 200 ticks, never arriving, so the empty place never lost
				// its confidence; 2026-12-17)
				c.stopX = bestSame->x;
				out.push_back(c);
				return;
			}
			// The way there is barred from here (a wall, a cliff, a way found
			// blocked) and no route was known: the place is out of reach from
			// here, as a trip that gets no nearer is, at once. It stood as the
			// best place, offering nothing, for foodTripTicks: hungry creatures
			// at the west wall of the seam corner (room 180) stood still,
			// waiting on food the short way round, across the seam, which is
			// shut at that height, or on tomatoes hanging out of reach
			// (owner, 2026-11-16: "mind gives up waiting").
			static const bool noBarredGiveUp = devenv("OPENC2E_NO_BARRED_GIVEUP") != nullptr; // (to compare)
			if (!noBarredGiveUp) {
				FoodPlace& t = foodPlaces[bestSame - foodPlaces.data()];
				t.confidence *= 0.5f;
				t.cooldownUntil = p.tick + prm.foodCooldown;
				foodTrip = -1;
			}
		}
		if (bestOther && wantOther >= prm.seekMinWant) {
			startTrip(bestOther);
			size_t before = out.size();
			addFloorChange(p, wantOther, bestOther->y, -1, canWest, canEast, out);
			for (size_t i = before; i < out.size(); i++)
				out[i].food = true;
		}
	}

	// Leaving a place to find food (see starveLeaveHunger)
	void addStarveLeave(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		// (developer aid: OPENC2E_NO_STARVELEAVE turns this off, for comparison)
		static const bool off = devenv("OPENC2E_NO_STARVELEAVE") != nullptr;
		if (off || p.inWater || d[HUNGER] < prm.starveLeaveHunger || hungryTicks < prm.restlessRamp)
			return;
		for (auto& s : p.visible)
			if (s.reachable && s.edible > 0.1f)
				return; // food at hand
		float want = expectedMealRelief(d, D) * prm.starveLeaveShare;
		if (want < prm.seekMinWant)
			return;
		// a try from here lately that took it nowhere (the big teleporter pad
		// by the incubator only receives: starving arrivals kept working it)
		if (p.tick < starveLeaveTick + 300 && std::fabs(dxTo(p, starveLeaveX)) < 300.0f && std::fabs(p.y - starveLeaveY) < prm.sameLevel)
			return;
		// a known way from here that leads far off
		const TravelLink* best = nullptr;
		float bestFar = prm.starveLeaveFar;
		for (auto& tl : travelLinks) {
			if (tl.category == prm.liftCategory || tl.category == prm.buttonCategory || tl.category == 3 || tl.category == 9)
				continue; // (lifts and their buttons: the floor-change steps have them; machines and doors: airlocks)
			if (std::fabs(dxTo(p, tl.fromX)) > prm.linkNear || std::fabs(tl.fromY - p.y) > prm.sameLevel)
				continue;
			bool usable = false;
			for (auto& sa : p.visible)
				if (sa.category == tl.category && sa.reachable && sa.activatable)
					usable = true;
			if (!usable || isFutile(p, tl.category, tl.decision))
				continue;
			float far = std::fabs(dxTo(p, tl.toX)) + std::fabs(tl.toY - p.y);
			if (far > bestFar) {
				bestFar = far;
				best = &tl;
			}
		}
		if (best) {
			Candidate c{best->category, best->decision, 0, want, 0, want};
			c.chain = true;
			c.food = true;
			c.place = "leave:Hunger";
			out.push_back(c);
			return;
		}
		// or a teleporter in view, tried
		for (auto& sa : p.visible)
			if (sa.category == prm.teleporterCategory && sa.reachable && sa.activatable && !isFutile(p, sa.category, 1)) {
				Candidate c{sa.category, 1, sa.distance, want * 0.8f, 0, want * 0.8f};
				c.chain = true;
				c.food = true;
				c.place = "leave:Hunger";
				out.push_back(c);
				return;
			}
		// or a lift (owner, 2026-11-20: "smarter lift use", for the west
		// airlock's corridor, rooms 120-118, whose only ways out are two cage
		// lifts): starving creatures there stayed for minutes at Hunger 255,
		// their food memories thousands of px off and so worth too little for
		// the floor-change steps, while this rule left lifts out. As a last
		// resort it rides a lift that is here (a way it has not found
		// futile; activate 1 and 2 go opposite ways), or calls one, or walks
		// to one in sight on its floor. A ride is learned as any other
		// (learnRide), so the way is remembered. OPENC2E_NO_STARVE_LIFT turns
		// this part off.
		static const bool noLift = devenv("OPENC2E_NO_STARVE_LIFT") != nullptr;
		if (!noLift) {
			const SeenAgent* lift = nullptr;
			const SeenAgent* button = nullptr;
			for (auto& sa : p.visible) {
				if (sa.category == prm.liftCategory && std::fabs(sa.y - p.y) < prm.sameLevel && (!lift || sa.distance < lift->distance))
					lift = &sa;
				if (sa.category == prm.buttonCategory && sa.reachable && sa.activatable && std::fabs(sa.y - p.y) < prm.sameLevel && !dudButtonAt(p))
					button = &sa;
			}
			bool liftHere = lift && std::fabs(dxTo(p, lift->x)) < prm.atPlace * 1.5f && lift->reachable;
			if (liftHere) {
				for (int dec : {1, 2})
					if (!isFutile(p, prm.liftCategory, dec)) {
						Candidate c{prm.liftCategory, dec, lift->distance, want * 0.7f, 0, want * 0.7f};
						c.chain = true;
						c.food = true;
						c.place = "leave:Hunger";
						out.push_back(c);
						return;
					}
			} else if (button && !isFutile(p, prm.buttonCategory, 1)) {
				Candidate c{prm.buttonCategory, 1, button->distance, want * 0.7f, 0, want * 0.7f};
				c.chain = true;
				c.food = true;
				c.place = "leave:Hunger";
				out.push_back(c);
				return;
			} else if (lift) {
				int decision = dxTo(p, lift->x) < 0 ? 10 : 11;
				if (!((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision))) {
					Candidate c{-1, decision, std::fabs(dxTo(p, lift->x)), want * 0.7f, 0, want * 0.7f};
					c.stopX = lift->x;
					c.seekCategory = prm.liftCategory;
					c.food = true;
					c.place = "leave:Hunger";
					out.push_back(c);
					return;
				}
			}
		}
		// or one out of view on this floor that it remembers: walk to it, and
		// it is used when in view (above). The gene lab's lower room has its
		// teleporter at the west end and starving creatures piled up at the
		// east end, 750 px away, out of its sight (owner's screencast,
		// 2026-11-14 night). OPENC2E_NO_STARVEWALK turns this part off.
		static const bool noWalk = devenv("OPENC2E_NO_STARVEWALK") != nullptr;
		if (noWalk)
			return;
		// (one in view but not yet in reach counts too: from the gene lab's
		// east wall the teleporter is in sight 700 px off, too far to be
		// "reachable", so neither part acted on it; 2026-11-14 night)
		float tx = 0, ty = 0;
		bool known = false;
		float nearest = 1e9f;
		for (auto& sa : p.visible)
			if (sa.category == prm.teleporterCategory && sa.distance < nearest) {
				nearest = sa.distance;
				tx = sa.x;
				ty = sa.y;
				known = true;
			}
		if (!known) {
			auto tp = places.find(prm.teleporterCategory);
			if (tp == places.end())
				return;
			tx = tp->second.x;
			ty = tp->second.y;
		}
		float dx = dxTo(p, tx), dy = ty - p.y;
		if (std::fabs(dy) > prm.seekMaxHeight || std::fabs(dx) < prm.seekArrived)
			return;
		int decision = dx < 0 ? 10 : 11;
		if ((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision))
			return;
		Candidate c{-1, decision, std::fabs(dx), want * 0.8f, 0, want * 0.8f};
		c.stopX = tx;
		c.seekCategory = prm.teleporterCategory;
		c.food = true;
		c.place = "leave:Hunger";
		out.push_back(c);
	}

	// Foraging: searching when nothing better is known.
	void addForage(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		float restless = std::clamp(hungryTicks / prm.restlessRamp, 0.0f, 1.0f);
		float threshold = prm.forageHunger - (prm.forageHunger - prm.forageHungerRestless) * restless;
		if (d[HUNGER] < threshold)
			return;
		for (auto& s : p.visible)
			if (s.edible > 0.1f)
				return;
		float want = expectedMealRelief(d, D) * prm.forageShare * (1.0f + prm.restlessBoost * restless) * (d[HUNGER] - threshold) / (1.0f - threshold);
		if (want < prm.seekMinWant)
			return;
		// something better to go on: a food trip or a smell worth at least
		// as much as searching. (Any lead used to stop the search: a norn
		// starving at the world's bottom-right corner remembered two food
		// places it had all but given up on (confidence 0.06), so it never
		// searched, and rested 135 times in a row; owner, 2026-11-11.)
		for (auto& c : out)
			if ((c.food || c.scent) && c.want >= want)
				return;
		auto open = [&](int dir) { return ((dir == 10 && canWest) || (dir == 11 && canEast)) && !isBlocked(p, dir) && !waterAhead(p, dir) && !cliffAhead(p, dir); };
		// a known link to somewhere not visited lately: a way to search further
		{
			const TravelLink* bestLink = nullptr;
			float bestStale = 3000.0f; // ticks since visited
			for (auto& tl : travelLinks) {
				if (std::fabs(dxTo(p, tl.fromX)) > prm.linkNear || std::fabs(tl.fromY - p.y) > prm.sameLevel)
					continue;
				auto it = visited.find({(int)std::floor(tl.toX / prm.visitBinWidth), (int)std::floor(tl.toY / prm.visitBinHeight)});
				float stale = it == visited.end() ? 100000.0f : (float)(p.tick - it->second);
				if (stale > bestStale) {
					bestStale = stale;
					bestLink = &tl;
				}
			}
			if (bestLink) {
				Candidate t{};
				t.forage = true;
				addLinkToward(p, bestLink->toX, bestLink->toY, want, t, out);
			}
		}
		// water ahead with a boat in view: rowing across is a way to search
		// further, but not back to a shore searched lately (a known ride that
		// way lands where it was not long ago): starving norns took the east
		// sea's boat to the palm side, found nothing, took it straight back,
		// found nothing, and so on, a ride every 40 decisions (owner's
		// screencast, 2026-11-19)
		auto searchedLately = [&](int dir) {
			for (auto& tl : travelLinks) {
				if (tl.category != prm.boatCategory || std::fabs(dxTo(p, tl.fromX)) > prm.linkNear || std::fabs(tl.fromY - p.y) > prm.sameLevel)
					continue;
				float go = wrapD(tl.toX - tl.fromX);
				if ((dir == 10) != (go < 0))
					continue;
				auto it = visited.find({(int)std::floor(tl.toX / prm.visitBinWidth), (int)std::floor(tl.toY / prm.visitBinHeight)});
				if (it != visited.end() && p.tick - it->second < prm.forageRevisit)
					return true;
			}
			return false;
		};
		for (int dir : {10, 11})
			if (crossingAhead(p, dir) && !searchedLately(dir)) {
				Candidate t{};
				t.forage = true;
				addBoatInstead(p, dir, want, t, out);
			}
		if (forageHeading != 0 && p.tick > forageStartTick + prm.forageStuckTicks) {
			float progress = forageHeading == 10 ? dxTo(p, forageStartX) : -dxTo(p, forageStartX);
			if (progress < prm.foragePass) {
				forageStuckFlips++;
				int other = forageHeading == 10 ? 11 : 10;
				forageHeading = forageStuckFlips >= 2 || !open(other) ? 0 : other; // both ways stuck: another floor
				forageUntil = p.tick + prm.forageCommit;
			} else
				forageStuckFlips = 0;
			forageStartX = p.x;
			forageStartTick = p.tick;
		}
		if (forageStuckFlips >= 2) {
			// both ways stuck on this floor: look for food on another one
			size_t before = out.size();
			addFloorChange(p, want, p.y + forageVertical * prm.scentFloorStep, -1, canWest, canEast, out);
			for (size_t i = before; i < out.size(); i++)
				out[i].forage = true;
			if (std::fabs(p.y - forageStartY) > prm.minRide) {
				forageStuckFlips = 0; // reached another floor
				forageHeading = 0;
				lastFloorChangeTick = p.tick;
			}
			return;
		}
		if (forageHeading == 0 || p.tick >= forageUntil || !open(forageHeading)) {
			forageStartX = p.x;
			forageStartY = p.y;
			forageStartTick = p.tick;
			// staleness of the next few bins each way on this floor
			int bx = (int)std::floor(p.x / prm.visitBinWidth), by = (int)std::floor(p.y / prm.visitBinHeight);
			auto stale = [&](int dir) {
				float total = 0.0f;
				for (int k = 1; k <= prm.forageLookBins; k++) {
					auto it = visited.find({bx + (dir == 10 ? -k : k), by});
					total += it == visited.end() ? 10000.0f : (float)(p.tick - it->second);
				}
				return total;
			};
			// another floor? the less recently visited of the floors above and
			// below; more likely the longer the creature has gone hungry, and
			// certain once this floor has been searched both ways
			auto staleRow = [&](int dy) {
				float total = 0.0f;
				for (int k = -prm.forageLookBins; k <= prm.forageLookBins; k++) {
					auto it = visited.find({bx + k, by + dy});
					total += it == visited.end() ? 10000.0f : (float)(p.tick - it->second);
				}
				return total;
			};
			forageVertical = staleRow(-1) >= staleRow(1) ? -1 : 1;
			float searched = (float)prm.floorSearched * prm.forageLookBins;
			bool floorDone = stale(10) < searched && stale(11) < searched;
			float roll = (float)((p.tick * 2654435761u) % 1000u) / 1000.0f;
			// just come from another floor, and that one is searched too:
			// changing floors again only rides back and forth (hungry
			// creatures crowded the cave lift's shaft riding it up and down
			// between two searched floors; owner, 2026-11-13). Walk on along
			// this floor instead, toward the less recently visited side,
			// past the nearby bins.
			float otherRow = staleRow(forageVertical);
			bool justChanged = p.tick < lastFloorChangeTick + prm.forageCommit * 2;
			if (justChanged && floorDone && otherRow < (float)prm.floorSearched * (2 * prm.forageLookBins + 1)) {
				int choice = 0;
				if (open(10) && open(11))
					choice = stale(10) >= stale(11) ? 10 : 11;
				else if (open(10))
					choice = 10;
				else if (open(11))
					choice = 11;
				if (choice) {
					forageHeading = choice;
					forageUntil = p.tick + prm.forageCommit * 3;
					forageStuckFlips = 0;
					floorDone = false;
					roll = 1.0f;
				}
			}
			if (floorDone || roll < prm.restlessLeaveFloor * restless) {
				forageStuckFlips = 2; // look on another floor (handled next tick)
				forageStartY = p.y;
				forageHeading = 0;
				forageUntil = p.tick + prm.forageCommit;
				return;
			}
			int choice = 0;
			if (open(10) && open(11))
				choice = stale(10) >= stale(11) ? 10 : 11;
			else if (open(10))
				choice = 10;
			else if (open(11))
				choice = 11;
			forageHeading = choice;
			forageUntil = p.tick + prm.forageCommit;
		}
		if (forageHeading != 0) {
			Candidate c{-1, forageHeading, 0, want, 0, want};
			c.chain = true;
			c.forage = true;
			out.push_back(c);
		} else {
			// both ways blocked: try another floor
			size_t before = out.size();
			addFloorChange(p, want, p.y + forageVertical * prm.scentFloorStep, -1, canWest, canEast, out);
			for (size_t i = before; i < out.size(); i++)
				out[i].forage = true;
		}
	}

	// Which boat action goes east (dir 11) or west (10): learned rides first,
	// then the innate guess (activate 1 east, activate 2 west; C2 decisions 1 and 2).
	int boatDecisionFor(int dir, unsigned int tick) const {
		int d = dir == 11 ? 1 : 2; // decisions: 1 activate 1, 2 activate 2
		for (auto& [decision, bl] : boatLinks)
			if (bl.rides > 0 && ((dir == 11 && bl.dx > 0) || (dir == 10 && bl.dx < 0))) {
				d = decision;
				break;
			}
		// a boat already moored on the far side ignores "that way": after a
		// press that gave no ride, try the other action for a while
		return tick < boatFlipUntil ? 3 - d : d;
	}

	// A trip walking dir would go into water: if a boat is in view, offer
	// rowing that way instead (and do not offer the walk).
	// A drop ahead it expects to hurt: learned from its own falls (none at
	// first: a young creature walks off ledges until a fall teaches it).
	float fallHurtExpected(const MindPerception& p, int dir) const {
		float drop = dir == 10 ? p.dropWest : dir == 11 ? p.dropEast : 0.0f;
		if (drop <= prm.harmlessDrop)
			return 0.0f;
		float expect = fallHurtPerPx * (drop - prm.harmlessDrop);
		for (auto& f : painfulDrops)
			if (f.dir == dir && std::fabs(dxTo(p, f.x)) < prm.fallSpotNear && std::fabs(f.y - p.y) < prm.sameLevel + 60.0f)
				expect = std::max(expect, f.hurt);
		return expect;
	}
	bool cliffAhead(const MindPerception& p, int dir, float targetY = -1e9f) const {
		float expect = fallHurtExpected(p, dir);
		if (expect <= 0.0f)
			return false;
		float drop = dir == 10 ? p.dropWest : dir == 11 ? p.dropEast : 0.0f;
		bool goingDown = targetY > p.y + drop * 0.5f; // a trip going that much lower
		return expect > (goingDown ? prm.fallAvoidHurtGoingDown : prm.fallAvoidHurt);
	}
	// what falls have taught
	float fallHurtPerPx = 0.0f;
	struct PainfulDrop {
		float x = 0, y = 0; // where it stepped off (its middle, its feet's height)
		int dir = 0;
		float hurt = 0;
	};
	std::vector<PainfulDrop> painfulDrops;
	void learnFromFall(const MindPerception& p) {
		if (p.fellHeight <= 0.0f)
			return;
		if (p.fellHurt <= 0.0f || p.fellHeight <= prm.harmlessDrop)
			return; // a step down, or into water: nothing to learn
		int dir = dxTo(p, p.fellFromX) > 0 ? 10 : 11; // it went from there to here
		float perPx = p.fellHurt / (p.fellHeight - prm.harmlessDrop);
		fallHurtPerPx = fallHurtPerPx <= 0.0f ? perPx : fallHurtPerPx + 0.5f * (perPx - fallHurtPerPx);
		bool known = false;
		for (auto& f : painfulDrops)
			if (f.dir == dir && std::fabs(dxTo(p, f.x)) < prm.fallSpotNear && std::fabs(f.y - p.fellFromY) < prm.sameLevel) {
				f.hurt = std::max(f.hurt, p.fellHurt);
				known = true;
			}
		if (!known) {
			if (painfulDrops.size() >= 32)
				painfulDrops.erase(painfulDrops.begin());
			// (its middle's height then, as the perception's y is its middle)
			painfulDrops.push_back({p.fellFromX, p.fellFromY - 40.0f, dir, p.fellHurt});
		}
		MIND_LOG("[homeostat] creature {} t{}: fell {:.0f} px and it hurt ({:.2f}); keeps away from that drop (and from falls like it: {:.4f} a px)\n",
			p.creatureId, p.tick, p.fellHeight, p.fellHurt, fallHurtPerPx);
		if (!p.self.empty() && !watchingOff()) {
			Demo dm;
			dm.kind = Demo::FALL;
			dm.who = p.self;
			dm.x = p.fellFromX;
			dm.y = p.fellFromY - 40.0f;
			dm.dir = dir;
			dm.hurt = p.fellHurt;
			demoBoard().post(std::move(dm));
		}
	}
	// a drop another was seen to fall from and be hurt (watchOthers)
	void learnSeenFall(const Demo& dm, float w) {
		float hurt = dm.hurt * w;
		if (hurt <= 0.0f)
			return;
		for (auto& f : painfulDrops)
			if (f.dir == dm.dir && std::fabs(wrapD(f.x - dm.x)) < prm.fallSpotNear && std::fabs(f.y - dm.y) < prm.sameLevel) {
				f.hurt = std::max(f.hurt, hurt);
				return;
			}
		if (painfulDrops.size() >= 32)
			painfulDrops.erase(painfulDrops.begin());
		painfulDrops.push_back({dm.x, dm.y, dm.dir, hurt});
	}

	// ---- Watching others (owner, 2026-11-20) ----
	std::array<float, NUM_DRIVES> hurtSum{}; // its own hurt in this room lately, to post
	float hurtTicks = 0;
	int hurtRoom = -1;
	int lastUsedCategory = -1; // a thing it has just used (to name it)
	unsigned int lastUsedTick = 0;
	unsigned long demoSeen = 0; // the board's last post read
	bool demoStarted = false;
	// What creatures in sight were seen to do, since the last tick, learned
	// as from its own doing at a share (Params::watchShare): kin count most
	// (watchStranger for the rest), the young most (watchStage). Its own
	// readiness to learn about each need (mind genes) applies as to its own
	// experience. Nothing from before it woke or was loaded.
	void watchOthers(const MindPerception& p) {
		DemoBoard& board = demoBoard();
		if (!demoStarted || p.asleep || p.self.empty() || watchingOff()) {
			demoStarted = true;
			demoSeen = board.seq;
			return;
		}
		if (board.seq == demoSeen)
			return;
		static const bool watch = devenv("OPENC2E_WATCH_WATCHING") != nullptr;
		static const bool noSideWatching = devenv("OPENC2E_NO_SIDE_WATCHING") != nullptr; // (to compare)
		int stage = std::clamp((int)p.stage, 0, 6);
		for (auto& dm : board.demos) {
			if (dm.seq <= demoSeen || dm.who == p.self)
				continue;
			const SeenAgent* sa = nullptr;
			for (auto& v : p.visible)
				if (v.who == dm.who) {
					sa = &v;
					break;
				}
			if (!sa)
				continue;
			float w = prm.watchShare * (sa->kin ? 1.0f : prm.watchStranger) * prm.watchStage[(size_t)stage];
			switch (dm.kind) {
				case Demo::OUTCOME: {
					Expectation& e = expectation(dm.category, dm.decision);
					for (int i = 0; i < NUM_DRIVES; i++)
						if (dm.felt[i])
							e.delta[i] += w * prm.learningRate * dazedLearning() * prm.driveLearning[i] * (dm.delta[i] > e.delta[i] ? prm.worseLearning : prm.betterLearning) *
										  (dm.delta[i] - e.delta[i]);
					// and how the numbers were for the one it watched (the owner,
					// 2027-01-01: "I'd like to know if creatures can learn this
					// from watching")
					if (dm.side >= 0 && p.companySense > 0.0f && !noSideWatching) {
						Expectation& sd = sideRecord(dm.category, dm.decision, dm.side);
						for (int i = 0; i < NUM_DRIVES; i++)
							if (dm.felt[i])
								sd.delta[i] += std::min(1.0f, w * 1.5f * prm.learningRate * dazedLearning() * prm.driveLearning[i] * (dm.delta[i] > sd.delta[i] ? prm.worseLearning : prm.betterLearning)) *
											   (dm.delta[i] - sd.delta[i]);
						sd.seen += w;
					}
					break;
				}
				case Demo::PAID_BACK: {
					if (dm.side < 0 || p.companySense <= 0.0f || noSideWatching)
						break;
					Expectation& sd = sideRecord(dm.category, dm.decision, dm.side);
					for (int i = 0; i < NUM_DRIVES; i++)
						if (dm.felt[i])
							sd.delta[i] = std::clamp(sd.delta[i] + std::min(1.0f, w * 1.5f * prm.learningRate * dazedLearning() * prm.driveLearning[i] * (dm.delta[i] > 0 ? prm.worseLearning : prm.betterLearning)) * dm.delta[i], -1.0f, 1.0f);
					break;
				}
				case Demo::MEAL: {
					float confidence = std::min(0.6f, 1.8f * w);
					if (confidence >= 0.1f)
						rememberFood(dm.x, dm.y, p.tick, confidence, false, dm.category);
					break;
				}
				case Demo::HURT: {
					if (dm.room < 0 || (!rooms.count(dm.room) && rooms.size() >= prm.roomMemoryMax))
						break;
					bool known = rooms.count(dm.room) > 0;
					RoomMemory& r = rooms[dm.room];
					if (!known) {
						r.x = dm.roomX;
						r.floor = dm.roomFloor;
						r.metaroom = dm.metaroom;
						r.water = dm.water;
					}
					// the hurt seen, over the time seen; its other needs as they go
					// anywhere (so the room reads neither better nor worse for them)
					float seenTicks = w * dm.ticks;
					for (int i = 0; i < NUM_DRIVES; i++) {
						if (dm.felt[i])
							r.feelSum[i] += w * prm.driveLearning[i] * dm.delta[i];
						else if (feelBaseTicks > 0.0f)
							r.feelSum[i] += feelBase[i] / feelBaseTicks * seenTicks;
					}
					r.feelTicks += seenTicks;
					// struggling for breath in deep water: it is warier of it
					if (dm.water && dm.felt[SUFFOCATE] && dm.delta[SUFFOCATE] > 0.02f)
						waterFeel = std::max(-1.0f, waterFeel - std::min(1.0f, w * prm.waterFeelSeen * prm.driveLearning[SUFFOCATE] / prm.watchShare) * (1.0f + waterFeel));
					break;
				}
				case Demo::RITE:
					sawRite(p, dm, w);
					break;
				case Demo::FALL:
					learnSeenFall(dm, w * prm.driveLearning[PAIN]);
					break;
			}
			if (watch)
				fmt::print("[homeostat] creature {} t{}: saw {} ({}) {} (weight {:.2f})\n", p.creatureId, p.tick, dm.who, sa->kin ? "kin" : "not kin",
					dm.kind == Demo::OUTCOME ? fmt::format("use {} on category {}", dm.decision, dm.category) : dm.kind == Demo::MEAL ? std::string("eat") : dm.kind == Demo::HURT ? fmt::format("hurt in room {}", dm.room) : dm.kind == Demo::PAID_BACK ? fmt::format("paid back when {}", sideName(dm.side)) : dm.kind == Demo::RITE ? fmt::format("do {} to category {}, perhaps for what it wants", dm.decision, dm.category) : std::string("fall"),
					w);
		}
		demoSeen = board.seq;
	}
	// A plain walk come to deep water on its side stops there (walks are
	// chosen away from water, waterAhead, but one under way walked on into
	// the next room and off the shore; 2026-12-15), unless it means to go
	// in (goingIn) or is on its way to a crossing it knows.
	// On its way to where a crossing goes in, it stops there, to set off
	// (or not) as it chooses again, rather than walk on into the water.
	bool shoreStop(const MindPerception& p) const {
		const int dir = current.decision == 26 ? 10 : current.decision == 27 ? 11 : current.decision;
		if (current.category >= 0 || (dir != 10 && dir != 11) || p.inWater || p.falling)
			return false;
		if (current.swimLink >= 0)
			return current.swimLink != swimTrip && current.swimLink < (int)swimLinks.size() && std::fabs(dxTo(p, swimLinks[current.swimLink].fromX)) <= prm.atPlace && episodeTicks > 0;
		return waterSide(p, dir) && !goingIn(p);
	}
	// deep water on that side (from dry land)
	bool waterSide(const MindPerception& p, int dir) const {
		return !p.inWater && ((dir == 10 && p.waterWest) || (dir == 11 && p.waterEast));
	}
	// (its ways on foot never lead into water: a swimmer goes in only for
	// something there, goingIn; one at ease enough wanders in, swimsForFun.
	// Once its routes walked swimmers off the west shore, back out and in
	// again, and again, 2026-12-15.)
	bool waterAhead(const MindPerception& p, int dir) const {
		return waterSide(p, dir);
	}

	// ---- Choosing the water (swimming, phase 4) ----
	float waterEase(const MindPerception& p) const {
		if (p.breathesWater)
			return 1.0f;
		return std::clamp(p.swimSkill * (0.6f + 0.4f * waterFeel) + prm.swimBold * appliedTemperament[0], 0.0f, 1.0f);
	}
	// it will go into deep water now (dive: and under it)
	bool willSwim(const MindPerception& p, bool dive = false, float least = -1) const {
		if (p.breathesWater)
			return true;
		if (p.stage < child || p.asleep || p.carried || p.riding)
			return false;
		if (!p.canSwim || std::max(p.drives[TIRED], p.drives[SLEEPY]) >= prm.swimTired * 255.0f)
			return false;
		return waterEase(p) >= (least >= 0 ? least : prm.swimWill) && (!dive || p.diveSkill >= prm.swimDiveWill);
	}
	bool swimsForFun(const MindPerception& p) const {
		return willSwim(p, false, prm.swimForFun);
	}
	// told to swim, it will (Params::swimTicks)
	bool swimsAsTold(const MindPerception& p) const {
		return p.heardVerb == SWIM_VERB && p.heardAge >= 0 && p.heardAge < prm.swimTicks && (p.breathesWater || waterFeel > prm.swimDread) && willSwim(p, false, 0.0f);
	}
	// how strongly what it was just told, one of those two, pulls: as any
	// obeyed verb (addCandidates), fading in its last quarter
	float toldTo(const MindPerception& p, int verb) const {
		if (p.heardVerb != verb || p.heardAge < 0 || p.heardAge >= heardSpan(p))
			return 0.0f;
		const auto& z = appliedTemperament;
		for (auto& n : nudges)
			if (n.verbs.size() == 1 && n.verbs[0] == verb)
				return prm.obey * obedience(n) * prm.toldPull * std::min(1.0f, 4.0f * (1.0f - (float)p.heardAge / heardSpan(p))) * (p.heardNamed ? 1.25f : 1.0f) * (p.imprinted ? prm.imprintObey : 1.0f) *
					   std::clamp(1.0f - 0.25f * z[4] + 0.15f * z[3], 0.3f, 1.6f);
		return 0.0f;
	}
	void addTold(const MindPerception& p, std::vector<Candidate>& out) {
		if (const float pull = toldTo(p, FLY_VERB); pull > 0.0f && p.canFly && heardDone == 0) {
			const int meant = p.heardNoun >= 0 ? p.heardNoun : -1;
			std::vector<std::pair<float, float>> to;
			for (auto& s : p.visible)
				if (s.category == meant)
					to.push_back({s.x, s.y});
			if (auto it = places.find(meant); to.empty() && meant >= 0 && it != places.end())
				to.push_back({it->second.x, it->second.y});
			const FlightPerch* best = nullptr; // (none named, or no way to it: somewhere not too near)
			for (auto& q : p.perches)
				if (!best || std::fabs(q.distance - 500.0f) < std::fabs(best->distance - 500.0f))
					best = &q;
			if (best)
				to.push_back({best->x, best->floor - 40.0f});
			for (auto& [x, y] : to) {
				FlightOffer o;
				if (!flightOffer(p, x, y, o))
					continue;
				Candidate c{-1, 0, o.distance, pull, 0, pull - prm.flyCost * o.effort};
				c.chain = c.told = true;
				c.toldPull = pull;
				c.place = "told";
				flyTo(c, x, y);
				out.push_back(c);
				break;
			}
		}
		if (p.heardVerb == SWIM_VERB && p.heardAge >= 0 && p.heardAge < prm.swimTicks && devenv("OPENC2E_WATCH_OBEY"))
			fmt::print("[homeostat] creature {} t{}: told to SWIM {} ago, at {:.0f},{:.0f}: pull {:.3f}, will {}, water beside {}{}, near {}\n", p.creatureId, p.tick, p.heardAge, p.x, p.y, toldTo(p, SWIM_VERB), swimsAsTold(p), waterSide(p, 10) ? "west" : "",
				waterSide(p, 11) ? "east" : "", p.waterWay);
		if (const float pull = toldTo(p, SWIM_VERB); pull > 0.0f && swimsAsTold(p) && !p.flying)
			for (int dir : {10, 11}) {
				const bool in = p.swimming || p.inWater;
				if (!in && !waterSide(p, dir) && p.waterWay != (dir == 10 ? -1 : 1))
					continue;
				if (isBlocked(p, dir) || wallAhead(p, dir))
					continue;
				Candidate c{-1, dir, 0, pull, 0, pull};
				c.toldPull = pull;
				if (in && inEpisodeJustEnded && current.decision == dir)
					c.score += prm.commitment;
				c.chain = c.told = true;
				out.push_back(c);
			}
	}
	// it means to go into the water now: what it is going for lies in the
	// water or past its edge (and it will swim, and dive if it lies under),
	// or it wanders in, at ease enough to swim for its own sake
	bool goingIn(const MindPerception& p) const {
		if (!inEpisode || p.inWater)
			return false;
		if (current.swimLink >= 0 && current.swimLink == swimTrip)
			return willSwim(p); // (a crossing it knows)
		// (the thing itself, or one of its kind: the engine picks which)
		if (episodeAgent || current.category >= 0) {
			for (auto& v : p.visible)
				if (episodeAgent ? v.agent == episodeAgent : v.category == current.category)
					return (v.wet || v.swimReach) && willSwim(p, v.under);
			return false;
		}
		const int dir = current.decision == 26 ? 10 : current.decision == 27 ? 11 : current.decision;
		return current.category < 0 && (dir == 10 || dir == 11) && waterSide(p, dir) && (swimsForFun(p) || (current.told && swimsAsTold(p)));
	}
	// in the water, swimming on the way it walks: across a crossing it
	// knows, or, at ease enough, for the swim (the engine then crosses if it
	// sees a way out that side, or knows one: swimToX)
	bool stayingIn(const MindPerception& p) const {
		if (!inEpisode || !p.swimming || current.category >= 0)
			return false;
		const int dir = current.decision == 26 ? 10 : current.decision == 27 ? 11 : current.decision;
		return (dir == 10 || dir == 11) && (swimTrip >= 0 || swimsForFun(p) || (current.told && swimsAsTold(p)));
	}
	// A way across deep water: its own swim from dry land to land far
	// enough along (learnWater), or another's it watched (seenSwims; owner,
	// 2026-12-15: learning crossings by watching). Only a creature that will
	// swim uses one (addRouteToFood); one seen counts as untried.
	void learnSwimLink(const MindPerception& p, float fx, float fy, float tx, float ty, bool seen) {
		if (std::fabs(tx - fx) < prm.swimLinkMin)
			return;
		for (auto& sl : swimLinks)
			if (std::fabs(sl.fromX - fx) < prm.cellWidth && std::fabs(sl.fromY - fy) < prm.sameLevel && std::fabs(sl.toX - tx) < prm.cellWidth && std::fabs(sl.toY - ty) < prm.sameLevel) {
				if (!seen)
					sl.uses++;
				return;
			}
		if (swimLinks.size() >= prm.swimLinkMax) {
			auto least = std::min_element(swimLinks.begin(), swimLinks.end(), [](const SwimLink& a, const SwimLink& b) { return a.uses - a.fails < b.uses - b.fails; });
			const int at = (int)(least - swimLinks.begin());
			if (swimTrip == at)
				swimTrip = -1;
			else if (swimTrip > at)
				swimTrip--;
			swimLinks.erase(least);
		}
		swimLinks.push_back({fx, fy, tx, ty, seen ? 0 : 1, 0});
		MIND_LOG("[homeostat] creature {} t{}: learned a way across the water{}: from {:.0f},{:.0f} to {:.0f},{:.0f}\n", p.creatureId, p.tick, seen ? " by watching" : "", fx, fy, tx, ty);
		if (devenv("OPENC2E_WATCH_SWIM"))
			fmt::print("* WATCH SWIM creature {} learned a crossing{} from {:.0f},{:.0f} to {:.0f},{:.0f}\n", p.creatureId, seen ? " by watching" : "", fx, fy, tx, ty);
	}
	// how a swim went, as it ends: a good one (its breath never low) eases it
	// in the water, more for a longer one; a bad one (its breath ran low:
	// sinking, lost, caught under) sets it against the water, the more the
	// lower its breath fell
	void learnWater(const MindPerception& p) {
		if (p.breathesWater)
			return;
		if (!p.swimming && !p.inWater && !p.carried && !p.riding && !p.falling) {
			swimDryX = p.x, swimDryY = p.y;
			swimDryTick = p.tick;
		}
		// a crossing set off on that never got it into the water
		if (swimTrip >= 0 && !swimNow && !p.inWater && current.swimLink != swimTrip && p.tick > swimTripFrom + 20)
			swimTrip = -1;
		if (p.swimming) {
			if (!swimNow) {
				swimNow = true;
				swimLowBreath = 1.0f;
				swimFrom = p.tick;
				swimInFromLand = p.tick <= swimDryTick + 6;
				swimInX = swimDryX, swimInY = swimDryY;
			}
			swimLowBreath = std::min(swimLowBreath, p.breath);
			return;
		}
		if (!swimNow)
			return;
		swimNow = false;
		swims++;
		// out on dry land far enough along: a way across
		if (swimInFromLand && !p.inWater && !p.carried && !p.riding)
			learnSwimLink(p, swimInX, swimInY, p.x, p.y, false);
		if (swimTrip >= 0 && swimTrip < (int)swimLinks.size()) {
			SwimLink& sl = swimLinks[swimTrip];
			const bool there = std::fabs(dxTo(p, sl.toX)) < prm.cellWidth && std::fabs(p.y - sl.toY) < prm.sameLevel;
			(there ? sl.uses : sl.fails)++;
			MIND_LOG("[homeostat] creature {} t{}: {} across the water at {:.0f},{:.0f} (for {:.0f},{:.0f})\n", p.creatureId, p.tick, there ? "got" : "did not get", p.x, p.y, sl.toX, sl.toY);
			if (devenv("OPENC2E_WATCH_SWIM"))
				fmt::print("* WATCH SWIM creature {} CROSSING {} at {:.0f},{:.0f} (for {:.0f},{:.0f})\n", p.creatureId, there ? "made" : "missed, out", p.x, p.y, sl.toX, sl.toY);
		}
		swimTrip = -1;
		float rate = prm.waterFeelRate * prm.driveLearning[SUFFOCATE], to = 0;
		if (swimLowBreath >= prm.waterFeelGood) {
			to = 1.0f;
			rate *= std::min(1.0f, (float)(p.tick - swimFrom) / prm.waterFeelTicks);
		} else if (swimLowBreath < prm.waterFeelBad) {
			to = -1.0f;
			rate *= 1.0f + (prm.waterFeelBad - swimLowBreath) / prm.waterFeelBad;
		} else
			rate *= 0.5f; // (a close thing: back toward neither)
		const float was = waterFeel;
		waterFeel = std::clamp(waterFeel + std::clamp(rate, 0.0f, 1.0f) * (to - waterFeel), -1.0f, 1.0f);
		MIND_LOG("[homeostat] creature {} t{}: out of deep water after {} ticks, breath fell to {:.2f}: feels {:.2f} about it (was {:.2f}), ease {:.2f}\n", p.creatureId, p.tick,
			p.tick - swimFrom, swimLowBreath, waterFeel, was, waterEase(p));
	}
	bool wallAhead(const MindPerception& p, int dir) const {
		return (dir == 10 && p.wallWest) || (dir == 11 && p.wallEast);
	}
	// A way on by boat: water ahead, or a wall ahead with a boat within reach.
	// Creatures 1's cable car (a boat to them, 3 6 160) waits at the end of a
	// walkway with only air beyond, where the walkway's end is a wall: at the
	// treehouse deck's west end and room 3's east end in C1's map (owner,
	// 2026-12-04: "Norns riding alone"). So is a wall where it has ridden a
	// boat from before, the boat away: then a button within reach may call it
	// back (owner, 2026-12-04: a caller for the car at each station). A wall
	// with neither is just a wall, as before.
	bool boatInReach(const MindPerception& p) const {
		for (auto& sa : p.visible)
			if (sa.category == prm.boatCategory && sa.reachable)
				return true;
		return false;
	}
	bool rodeBoatFromHere(const MindPerception& p) const {
		for (auto& tl : travelLinks)
			if (tl.category == prm.boatCategory && std::fabs(dxTo(p, tl.fromX)) < prm.boatCallNear && std::fabs(tl.fromY - p.y) < prm.sameLevel)
				return true;
		return false;
	}
	bool crossingAhead(const MindPerception& p, int dir) const {
		return waterAhead(p, dir) || (wallAhead(p, dir) && (boatInReach(p) || rodeBoatFromHere(p)));
	}
	void addBoatInstead(const MindPerception& p, int dir, float want, Candidate tmpl, std::vector<Candidate>& out) {
		bool reachableBoat = false; // seen from below or above, a boat cannot be boarded
		bool reachableButton = false;
		for (auto& sa : p.visible) {
			if (sa.category == prm.boatCategory && sa.reachable)
				reachableBoat = true;
			if (sa.category == prm.buttonCategory && sa.reachable && sa.activatable)
				reachableButton = true;
		}
		if (!reachableBoat) {
			// no boat on this side: a button within reach may call one over
			// (the boat call switches; lift buttons too, harmlessly)
			const CallButton* known = nullptr;
			for (auto& cb : callButtons)
				if (std::fabs(dxTo(p, cb.x)) < 300.0f && std::fabs(cb.y - p.y) < prm.sameLevel)
					known = &cb;
			if (known && known->failed > known->worked)
				reachableButton = false; // this button does not call boats
			if (reachableButton) {
				float w = want * prm.boatShare * prm.boatCallShare * (known && known->worked > 0 ? prm.boatCallKnownBonus : 1.0f);
				Candidate c{prm.buttonCategory, 1, 0, w, 0, w};
				c.boatCall = true;
				c.chain = true;
				c.food = tmpl.food;
				c.forage = tmpl.forage;
				c.scent = tmpl.scent;
				out.push_back(c);
			}
			return;
		}
		Candidate c{prm.boatCategory, boatDecisionFor(dir, p.tick), 0, want * prm.boatShare, 0, want * prm.boatShare};
		c.chain = true;
		c.food = tmpl.food;
		c.forage = tmpl.forage;
		c.scent = tmpl.scent;
		out.push_back(c);
	}

	// A known travel link that starts near here and ends much closer to the
	// goal: go and use its object (seen and reachable). Returns whether one
	// was offered.
	bool addLinkToward(const MindPerception& p, float goalX, float goalY, float want, Candidate tmpl, std::vector<Candidate>& out) {
		const TravelLink* best = nullptr;
		float bestGain = prm.linkGain;
		float here = std::fabs(dxTo(p, goalX)) + std::fabs(goalY - p.y) * 2.0f;
		for (auto& tl : travelLinks) {
			if (std::fabs(dxTo(p, tl.fromX)) > prm.linkNear || std::fabs(tl.fromY - p.y) > prm.sameLevel)
				continue;
			bool reachable = false;
			for (auto& sa : p.visible)
				if (sa.category == tl.category && sa.reachable && (sa.activatable || tl.decision < 1 || tl.decision > 3))
					reachable = true;
			if (!reachable)
				continue;
			float gain = here - (std::fabs(goalX - tl.toX) + std::fabs(goalY - tl.toY) * 2.0f);
			if (gain > bestGain) {
				bestGain = gain;
				best = &tl;
			}
		}
		if (!best)
			return false;
		Candidate c{best->category, best->decision, 0, want * prm.linkShare, 0, want * prm.linkShare};
		c.chain = true;
		c.food = tmpl.food;
		c.forage = tmpl.forage;
		out.push_back(c);
		return true;
	}

	void addEscape(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		// (a creature that breathes water is at home in it: it leaves for
		// food and the like, not in a hurry; owner, 2026-11-11, frog norns)
		if (!p.inWater || p.breathesWater)
			return;
		Expectation clear;
		clear.delta[SUFFOCATE] = -d[SUFFOCATE];
		// (at the surface, breathing, a swimmer at ease there is in no hurry)
		const float urgency = prm.escapeUrgency * (p.swimming && p.breath >= 0.95f ? 1.0f - prm.swimEscapeEase * waterEase(p) : 1.0f);
		float worth = predictedRelief(d, D, clear) + urgency + prm.escapeBreathUrgency * (1.0f - p.breath) * (1.0f - p.breath);
		auto mark = [&](size_t from) {
			for (size_t i = from; i < out.size(); i++) {
				out[i].escape = true;
				out[i].chain = true; // no drive learning from the steps themselves
			}
		};
		// across the water, by a crossing it knows: on toward the far side
		// while its breath and strength last
		if (swimTrip >= 0 && swimTrip < (int)swimLinks.size() && p.swimming) {
			const SwimLink& sl = swimLinks[swimTrip];
			if (p.breath >= prm.swimTripBreath && p.tick < swimTripFrom + prm.swimTripTicks) {
				Candidate c{-1, dxTo(p, sl.toX) < 0 ? 10 : 11, 0, worth, 0, worth};
				c.swimLink = swimTrip;
				out.push_back(c);
				mark(out.size() - 1);
				return;
			}
			MIND_LOG("[homeostat] creature {} t{}: gives up crossing the water (breath {:.2f}, {} ticks); out the nearest way\n", p.creatureId, p.tick, p.breath, p.tick - swimTripFrom);
			if (devenv("OPENC2E_WATCH_SWIM"))
				fmt::print("* WATCH SWIM creature {} CROSSING given up (breath {:.2f}, {} ticks)\n", p.creatureId, p.breath, p.tick - swimTripFrom);
			swimLinks[swimTrip].fails++;
			swimTrip = -1;
		}
		auto tried = [&](const AgentRef& a) {
			for (auto& t : triedDevices)
				if (t.first && t.first == a && p.tick < t.second + prm.triedFor)
					return true;
			return false;
		};
		auto shownTried = [&](int category) {
			for (auto& s : p.visible)
				if (s.category == category)
					return tried(s.agent);
			return false;
		};
		// a remembered exit in view and near
		for (auto& e : exits) {
			if (std::fabs(dxTo(p, e.x)) > prm.exitNear || std::fabs(e.y - p.y) > prm.sameLevel || !isVisible(p, e.category) || shownTried(e.category))
				continue;
			Candidate c{e.category, e.decision, 0, worth * prm.exitBonus, 0, worth * prm.exitBonus};
			c.escape = true;
			out.push_back(c);
			return;
		}
		if (p.dryWay == 10 || p.dryWay == 11) {
			if (!((p.dryWay == 10 && !canWest) || (p.dryWay == 11 && !canEast) || isBlocked(p, p.dryWay))) {
				Candidate c{-1, p.dryWay, 0, worth, 0, worth};
				out.push_back(c);
				mark(out.size() - 1);
				return;
			}
		} else if (p.dryWay == -1 || p.dryWay == 1) {
			size_t before = out.size();
			addFloorChange(p, worth, p.y + p.dryWay * prm.scentFloorStep, -1, canWest, canEast, out);
			mark(before);
			if (out.size() > before)
				return;
		}
		// no open way out: try the devices in view (passing over handles the
		// ones that do nothing)
		bool offered = false;
		float triedX = 0;
		int triedSeen = 0;
		for (auto& s : p.visible) {
			if (s.activatable && std::find(prm.escapeDevices.begin(), prm.escapeDevices.end(), s.category) != prm.escapeDevices.end()) {
				if (tried(s.agent)) {
					triedX += s.x;
					triedSeen++;
					continue;
				}
				for (int decision : {1, 2}) { // activate 1 and 2
					bool can = false;
					for (auto& a : *p.actions)
						if (a.needsObject && a.decision == decision)
							can = true;
					if (!can)
						continue;
					Candidate c{s.category, decision, s.distance, worth * prm.escapeDeviceShare, 0, worth * prm.escapeDeviceShare};
					c.escape = true;
					out.push_back(c);
					offered = true;
				}
			}
		}
		// every device in view already tried: search the room, walking away
		// from them (the other way if that side is closed)
		if (!offered && triedSeen > 0) {
			int away = dxTo(p, triedX / triedSeen) < 0 ? 11 : 10;
			for (int dir : {away, away == 10 ? 11 : 10}) {
				if ((dir == 10 && !canWest) || (dir == 11 && !canEast) || isBlocked(p, dir))
					continue;
				Candidate c{-1, dir, 0, worth * prm.searchShare, 0, worth * prm.searchShare};
				out.push_back(c);
				mark(out.size() - 1);
				break;
			}
		}
	}

	// A device that once flooded the creature, used the same way near the
	// same place
	bool isFutile(const MindPerception& p, int category, int decision) const {
		if (category < 0)
			return false;
		for (auto& f : futile)
			if (f.category == category && f.decision == decision && std::fabs(dxTo(p, f.x)) < prm.futileNear && std::fabs(p.y - f.y) < prm.sameLevel)
				return true;
		return false;
	}
	bool isFlooder(const MindPerception& p, int category, int decision) const {
		if (category < 0)
			return false;
		for (auto& f : flooders)
			if (f.category == category && f.decision == decision && std::fabs(dxTo(p, f.x)) < prm.flooderNear && std::fabs(f.y - p.y) < prm.sameLevel)
				return true;
		return false;
	}



	// ---- Thoughts (owner, 2026-11-13: thought clouds in pictures) ----
	// the symbol for a need
	static const char* needSymbol(int need) {
		switch (need) {
			case PAIN: return "pain";
			case HUNGER: return "hunger";
			case COLD: return "snow";
			case HOT: return "sun";
			case TIRED: return "tired";
			case SLEEPY: return "zzz";
			case LONELY: return "people";
			case FEAR: return "fear";
			case INJURY: return "injury";
			case SUFFOCATE: return "breath";
			default: return "question";
		}
	}
	static int needIndex(const std::string& name) {
		for (int i = 0; i < NUM_DRIVES; i++)
			if (name == DRIVE_NAMES[i])
				return i;
		return -1;
	}
	std::vector<std::string> pendingThought; // from the end of an episode (a surprise)
	std::vector<MindMoment> pendingMoments; // from the end of an episode (its dreams)
	std::vector<std::string> pendingHappened; // MindOutput::happened
	std::vector<MindLesson> pendingLessons; // from the end of an episode on a thing (its hive)
	std::string pendingThoughtKey;
	// What it is thinking as it starts something new: why it chose it.
	void thinkAbout(const MindPerception& p, const Candidate& c, MindOutput& out) {
		auto way = [&](int decision) -> std::string {
			return decision == 10 || decision == 26 ? "arrow_w" : decision == 11 || decision == 27 ? "arrow_e" : "";
		};
		std::vector<std::string> t;
		std::string key;
		if (c.place.rfind("mate:", 0) == 0) {
			t = {"heart", "who:" + c.place.substr(5)};
			key = c.place;
		} else if (c.place == "explore") {
			t = {"feet", "question"};
			key = "explore";
		} else if (c.place.rfind("favourite:", 0) == 0) {
			t = {needSymbol(needIndex(c.place.substr(10))), "home"};
			key = c.place;
		} else if (c.place.rfind("leave:", 0) == 0) {
			t = {needSymbol(needIndex(c.place.substr(6))), "cross"};
			key = c.place;
		} else if (c.food || c.route) {
			int cat = foodTrip >= 0 && foodTrip < (int)foodPlaces.size() ? foodPlaces[foodTrip].category : -1;
			t = {"hunger"};
			if (cat >= 0)
				t.push_back(fmt::format("cat:{}", cat));
			if (!way(c.decision).empty())
				t.push_back(way(c.decision));
			key = "food";
		} else if (c.scent && c.urge.empty()) {
			t = {"nose", "hunger"};
			key = "smell";
		} else if (c.forage) {
			t = {"hunger", "question"};
			key = "forage";
		} else if (c.escape) {
			t = {"breath"};
			if (!way(c.decision).empty())
				t.push_back(way(c.decision));
			key = "escape";
		} else if (c.seekCategory >= 0) {
			t = {fmt::format("cat:{}", c.seekCategory), "question"};
			key = fmt::format("seek:{}", c.seekCategory);
		} else if (c.who.rfind("away from ", 0) == 0) {
			t = {"fear", "who:" + c.who.substr(10)};
			key = "fear:" + c.who.substr(10);
		} else if (c.who.rfind("leaving ", 0) == 0) {
			t = {"who:" + c.who.substr(8)};
			if (!way(c.decision).empty())
				t.push_back(way(c.decision));
			key = "leaving:" + c.who.substr(8);
		} else if (c.category < 0 && c.decision == prm.sleepDecision) {
			t = {"zzz"};
			key = "sleep";
		}
		if (t.empty() && !pendingThought.empty()) {
			t = pendingThought;
			key = pendingThoughtKey;
		}
		pendingThought.clear();
		if (!t.empty()) {
			out.thought = t;
			out.thoughtKey = key;
		}
	}

	// ---- Sense of place ----
	// a room's feel for a need: how much faster (positive) or slower that
	// need rose there than it does anywhere, per tick; 0 until known
	float roomFeel(const RoomMemory& r, int need) const {
		if (r.feelTicks < prm.feelMinTicks || feelBaseTicks < prm.feelMinTicks)
			return 0.0f;
		return r.feelSum[need] / r.feelTicks - feelBase[need] / feelBaseTicks;
	}
	// how much worse than usual the body fared there (pain, cold, heat,
	// fear, injury, suffocation), and which need most
	float roomBadness(const RoomMemory& r, int* worst = nullptr) const {
		float bad = 0, most = 0;
		for (int need : {PAIN, COLD, HOT, FEAR, INJURY, SUFFOCATE}) {
			float f = std::max(0.0f, roomFeel(r, need));
			bad += f;
			if (f > most) {
				most = f;
				if (worst)
					*worst = need;
			}
		}
		return bad;
	}
	bool roomAvoided(const RoomMemory& r) const {
		return roomBadness(r) > prm.avoidFeel;
	}

	// A room's meetings are kept for the creatures met there most (6): with
	// 145 creatures every creature remembered every other one in every room,
	// and the save grew to 28 MB, 287,000 lines of meetings (2026-11-13).
	static void trimMet(std::map<std::string, int>& met, const std::string& keep) {
		while (met.size() > 6) {
			auto least = met.end();
			for (auto it = met.begin(); it != met.end(); ++it)
				if (it->first != keep && (least == met.end() || it->second < least->second))
					least = it;
			if (least == met.end())
				break;
			met.erase(least);
		}
	}
	void updatePlaces(const MindPerception& p, const std::array<float, NUM_DRIVES>& d) {
		if (p.room < 0 || p.riding || p.carried) {
			placePrevValid = false;
			return;
		}
		if (!rooms.count(p.room) && rooms.size() >= prm.roomMemoryMax) {
			// forget the room least lately been in (or only heard of)
			auto oldest = rooms.begin();
			for (auto it = rooms.begin(); it != rooms.end(); ++it)
				if (it->first != roomNow && it->second.last < oldest->second.last)
					oldest = it;
			rooms.erase(oldest);
		}
		RoomMemory& r = rooms[p.room];
		r.x = p.roomX;
		r.floor = p.roomFloor;
		r.metaroom = p.metaroom;
		r.water = p.inWater;
		if (p.room != roomNow) {
			r.visits++;
			if (r.visits == 1 && roomNow >= 0)
				satisfyCuriosity(p, 1.0f, "room", p.room);
			if (r.visits == 1 && std::count_if(rooms.begin(), rooms.end(), [](auto& kv) { return kv.second.visits > 0; }) >= 25)
				pendingHappened.push_back("well_travelled");
			if (p.room == exploreFloorTarget)
				exploreFloorTarget = -1;
			if (!r.first)
				r.first = p.tick;
			roomNow = p.room;
		}
		r.last = p.tick;
		r.ticks += 1.0f;
		// how its needs go here, and anywhere
		if (placePrevValid) {
			for (int i = 0; i < NUM_DRIVES; i++) {
				float change = d[i] - placePrevD[i];
				r.feelSum[i] += change;
				feelBase[i] += change;
			}
			r.feelTicks += 1.0f;
			feelBaseTicks += 1.0f;
			// others in sight see it hurt here (pain, injury, fear, suffocation)
			if (!watchingOff() && !p.self.empty()) {
				if (hurtRoom != p.room) {
					hurtSum = {};
					hurtTicks = 0;
					hurtRoom = p.room;
				}
				for (int i : {PAIN, INJURY, FEAR, SUFFOCATE})
					hurtSum[i] += d[i] - placePrevD[i];
				hurtTicks += 1.0f;
				if (hurtTicks >= prm.watchHurtTicks) {
					float rise = 0;
					for (int i : {PAIN, INJURY, FEAR, SUFFOCATE})
						rise += std::max(0.0f, hurtSum[i]);
					if (rise >= prm.watchHurtMin) {
						Demo dm;
						dm.kind = Demo::HURT;
						dm.who = p.self;
						dm.x = p.x;
						dm.y = p.y;
						dm.room = p.room;
						dm.metaroom = p.metaroom;
						dm.roomX = p.roomX;
						dm.roomFloor = p.roomFloor;
						dm.water = p.inWater;
						dm.ticks = hurtTicks;
						for (int i : {PAIN, INJURY, FEAR, SUFFOCATE}) {
							dm.felt[i] = true;
							dm.delta[i] = hurtSum[i];
						}
						demoBoard().post(std::move(dm));
					}
					hurtSum = {};
					hurtTicks = 0;
				}
			}
			if (r.feelTicks > prm.feelKeepTicks) {
				for (float& f : r.feelSum)
					f *= 0.5f;
				r.feelTicks *= 0.5f;
			}
			if (feelBaseTicks > prm.feelKeepTicks * 4) {
				for (float& f : feelBase)
					f *= 0.5f;
				feelBaseTicks *= 0.5f;
			}
		}
		placePrevD = d;
		placePrevValid = true;
		// what it sees from here, and whom it meets
		for (auto& s : p.visible) {
			if (s.who.empty()) {
				if (std::fabs(s.y - p.y) > prm.seekMaxHeight)
					continue; // seen on another level: not "here"
				if (!r.seen.count(s.category) && s.category >= 0 && roomNow >= 0) {
					bool knownKind = false;
					for (auto& [id, other] : rooms)
						if (other.seen.count(s.category)) {
							knownKind = true;
							break;
						}
					if (!knownKind)
						satisfyCuriosity(p, prm.curiosityKindShare, "kind", s.category);
				}
				RoomSighting& sg = r.seen[s.category];
				if (!sg.last || p.tick > sg.last + prm.sightingGap)
					sg.times++;
				sg.x = s.x;
				sg.y = s.y;
				sg.last = p.tick;
			} else {
				MetCreature& m = metAt[s.who];
				if (m.room != p.room || !m.last || p.tick > m.last + prm.sightingGap)
					r.met[s.who]++;
					trimMet(r.met, s.who);
				// found again after a while apart, while longing for it
				if (m.last && p.tick > m.last + 200 && longingNow(m, p.tick) >= prm.longingSeek)
					MIND_LOG("[homeostat] creature {} t{}: found {} again ({} ticks apart, longing {:.2f})\n", p.creatureId, p.tick, s.who,
						p.tick - m.last, longingNow(m, p.tick));
				m.room = p.room;
				m.x = s.x;
				m.y = s.y;
				m.last = p.tick;
				m.genus = s.genus;
				m.category = s.category;
				m.stage = s.stage;
				m.female = s.female;
				m.checked = 0;
				if (d[SEX] >= prm.longingSex && p.mayBreedWith(s.genus) && s.female != p.female && s.stage >= (int)youth && s.stage <= (int)old &&
					p.stage >= youth && p.stage <= old) {
					float now = longingNow(m, p.tick);
					m.longing = std::min(1.0f, now + prm.longingGain * d[SEX] * (1.0f + std::max(0.0f, s.affinity)));
					m.longingAt = p.tick;
				}
			}
		}
		// rooms next door: known of, if not yet been in
		for (auto& n : p.roomsNear) {
			if (rooms.count(n.id) || rooms.size() >= prm.roomMemoryMax)
				continue;
			RoomMemory& k = rooms[n.id];
			k.x = n.x;
			k.floor = n.floor;
			k.water = n.water;
			k.metaroom = p.metaroom;
		}
	}

	// a trip from the sense of place: walk toward (x, y) on this floor, or
	// take steps toward changing floors
	// A long trip is valued as food trips are, by time: worth half as much at
	// travelHalf pixels, and the stronger the need (`need`, 0-1) the more
	// patient the creature (a straight per-pixel cost made any mate across
	// the world worth less than nothing).
	// Amphibians drying out (Drying.h): back to the water by the shortest
	// route to water it can get into, a step at a time (the engine's
	// Drying::waterTripStep: along this floor, to a lift and up or down in
	// it, to the way in), walking off the shore into it (addGoTo lets this
	// trip in). The engine keeps the water chosen for the trip (here, before:
	// chosen afresh on each floor, a lift's two stops can each have another
	// nearest, and it rode up and down between them, 2026-12-15). Before the
	// route (2026-12-16) it aimed straight at the nearest water and took any
	// lift going the right way: frogs rode the hollow tree's lift between its
	// stops until they fainted.
	void addDryingTrip(const MindPerception& p, bool canWest, bool canEast, std::vector<Candidate>& out) {
		if (!p.breathesWater || p.inWater || p.dryness < (p.seaHome ? prm.homeTripFrom : prm.dryingTripFrom) || p.carried || p.riding || p.waterX < 0)
			return;
		const float want = std::max(prm.dryingTripWant * p.dryness * p.dryness, p.seaHome ? prm.homeTripWant : 0.0f);
		MIND_LOG("[drying] creature {} t{} trip at {:.0f},{:.0f}: step {:.0f},{:.0f} lift {:.0f} to {:.0f} (dx {:.0f})\n", p.creatureId, p.tick, p.x, p.y, p.waterX, p.waterY, p.waterLiftX,
			p.waterLiftToY, p.waterLiftX >= 0 ? dxTo(p, p.waterLiftX) : 0.0f);
		if (want >= prm.seekMinWant && p.waterLiftX >= 0 && std::fabs(dxTo(p, p.waterLiftX)) < prm.atPlace * 1.5f) {
			addRouteLift(p, want, canWest, canEast, out);
			return;
		}
		const size_t before = out.size();
		addGoTo(p, want, p.waterX, p.waterY, "water", canWest, canEast, out, p.dryness);
		if (p.waterLiftX >= 0)
			for (size_t i = before; i < out.size(); i++)
				if (out[i].category < 0 && (out[i].decision == 10 || out[i].decision == 11))
					out[i].stopX = p.waterLiftX;
	}
	// At a lift chosen for a change of floor, that lift and no other: in it
	// when it is here, going the way a ride learned from it went (else
	// either way: activate 1 and 2 go opposite ways); else its call button,
	// pressed again only now and then; else waiting for it. `dir` +1 down,
	// -1 up. Used by the trip back to the water at the lift its route rides
	// (p.waterLiftX) and by every floor change once its lift is reached
	// (addFloorChange, chosenLift). Before, the floor change picked its lift
	// afresh at every choice: a frog at the foot of the x 2397 lift pressed
	// its button, and while the pod was on its way chose a ride it had once
	// watched 1200 px east, and dried out on the walk (2026-12-16; in a
	// day's copies, most faints by lifts were at this one's stops and the
	// x 3589 one's). Owner, 2026-12-16: the same for every creature.
	// It waits only for a lift it has called (or another may have: it is
	// called on its way), never for one with no button in reach that nobody
	// called: in Home copies creatures gave up such waits about 260 times
	// each, at the foot of the x 3589 and x 4600 lifts and the hollow tree's
	// stops. False when it can do nothing about this lift from here.
	unsigned int liftCalledAt = 0;
	float liftCalledX = NAN;
	bool workLift(const MindPerception& p, float want, float liftX, float dir, const std::string& place, std::vector<Candidate>& out) {
		const SeenAgent* lift = nullptr;
		const SeenAgent* button = nullptr;
		for (auto& s : p.visible) {
			if (s.category == prm.liftCategory && std::fabs(dxTo(p, s.x) - dxTo(p, liftX)) < 100.0f && (!lift || std::fabs(s.y - p.y) < std::fabs(lift->y - p.y)))
				lift = &s;
			if (s.category == prm.buttonCategory && s.reachable && s.activatable && std::fabs(s.y - p.y) < prm.sameLevel &&
				(!button || std::fabs(dxTo(p, s.x)) < std::fabs(dxTo(p, button->x))))
				button = &s;
		}
		auto add = [&](int category, int decision, float share) {
			Candidate c{category, decision, 0, want * share, 0, want * share};
			c.chain = true;
			c.place = place;
			out.push_back(c);
		};
		if (liftAtHand(p, lift)) {
			int decision = -1;
			for (auto& l : links)
				if (std::fabs(l.x - lift->x) < prm.atPlace * 2.0f && std::fabs(l.fromY - p.y) <= prm.sameLevel && std::fabs(l.toY - l.fromY) > prm.sameLevel)
					decision = (l.toY - l.fromY) * dir > 0 ? l.decision : 3 - l.decision;
			if (decision == 1 || decision == 2)
				add(prm.liftCategory, decision, 1.0f);
			else {
				add(prm.liftCategory, 1, 0.6f);
				add(prm.liftCategory, 2, 0.6f);
			}
			return true;
		}
		const bool calledThis = !std::isnan(liftCalledX) && std::fabs(wrapD(liftCalledX - liftX)) < 100.0f && p.tick < liftCalledAt + prm.liftWait;
		if (button && (!calledThis || p.tick >= liftCalledAt + 60)) {
			liftCalledAt = p.tick, liftCalledX = liftX;
			add(prm.buttonCategory, 1, 0.9f);
			return true;
		}
		if (!calledThis)
			return false;
		add(-1, 0, 0.8f); // (waiting for it)
		return true;
	}
	void addRouteLift(const MindPerception& p, float want, bool canWest, bool canEast, std::vector<Candidate>& out) {
		if (!workLift(p, want, p.waterLiftX, p.waterLiftToY > p.y ? 1.0f : -1.0f, "water", out))
			addGoTo(p, want, p.waterX, p.waterY, "water", canWest, canEast, out, p.dryness); // (a lift it cannot call: as any floor change)
	}
	// the lift a floor change chose and reached (x, the floor it was reached
	// on, which way, when): waited for until prm.liftWait has passed, then
	// left alone for as long again
	struct ChosenLift {
		float x = NAN, y = 0, dir = 0;
		unsigned int at = 0;
	} chosenLift;
	float leftLiftX = NAN, leftLiftY = 0;
	unsigned int leftLiftAt = 0;

	void addGoTo(const MindPerception& p, float want, float x, float y, const std::string& why, bool canWest, bool canEast, std::vector<Candidate>& out, float need = 0.0f) {
		if (want < prm.seekMinWant)
			return;
		size_t before = out.size();
		float dx = dxTo(p, x), dy = y - p.y;
		if (std::fabs(dy) <= prm.seekMaxHeight) {
			if (std::fabs(dx) < prm.seekArrived)
				return;
			int decision = dx < 0 ? 10 : 11;
			const bool intoWater = why == "water" && p.breathesWater; // (a drying amphibian's trip: in it goes)
			if ((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision) || (waterAhead(p, decision) && !intoWater) || wallAhead(p, decision) ||
				cliffAhead(p, decision, y))
				return;
			Candidate c{-1, decision, std::fabs(dx), want, 0, 0};
			c.score = want / (1.0f + std::fabs(dx) / (prm.travelHalf * (1.0f + prm.hungerPatience * need * need)));
			c.chain = true;
			// (it ends there, not past it: a creature in pain walked to and fro
			// past its favourite place at x 2350, 2137 to 2578, for 100 ticks;
			// 2026-12-17)
			c.stopX = x;
			out.push_back(c);
		} else
			addFloorChange(p, want * prm.floorChangeDiscount, y, -1, canWest, canEast, out, x);
		if (why != "water")
			addFlight(p, want, x, y, why, out);
		for (size_t i = before; i < out.size(); i++)
			out[i].place = why;
	}

	// ---- Flying (Flying.cpp does it; see Params::flyCost) ----
	void flyTo(Candidate& c, float x, float y) const {
		c.fly = true;
		c.flyX = x;
		c.flyY = y;
	}
	// whether it could fly there and mind to: enough strength, and no flight
	// there came to nothing lately
	bool flightOffer(const MindPerception& p, float x, float y, FlightOffer& o) const {
		if (!p.canFly || !p.flightWay)
			return false;
		for (auto& f : flyFailed)
			if (p.tick < f.until && std::fabs(wrapD(f.x - x)) < prm.cellWidth && std::fabs(f.y - y) < prm.sameLevel)
				return false;
		if (!p.flightWay(x, y, o) || o.effort > 0.9f * p.flyEnergy)
			return false;
		// (in fog: only as far as it can see, or where it has flown before)
		return o.distance <= p.flyReach || std::any_of(flightLinks.begin(), flightLinks.end(), [&](const SwimLink& l) { return l.uses > 0 && std::fabs(wrapD(l.toX - x)) < 2 * prm.cellWidth && std::fabs(l.toY - y) < prm.cellHeight; });
	}
	void flightFailed(const MindPerception& p, float x, float y) {
		flyFailed.erase(std::remove_if(flyFailed.begin(), flyFailed.end(), [&](const FlyFailed& f) { return p.tick >= f.until; }), flyFailed.end());
		flyFailed.push_back({x, y, p.tick + prm.flyRetry});
	}
	// near, on this floor: on foot (unless its way there was found blocked,
	// and it is more than a step or two)
	bool nearOnFoot(const MindPerception& p, float x, float y) const {
		const float dx = dxTo(p, x);
		return std::fabs(y - p.y) <= prm.sameLevel && std::fabs(dx) < (isBlocked(p, dx < 0 ? 10 : 11) ? prm.cellWidth : prm.flyNear);
	}
	// A trip flown instead of walked: to another floor, or far along this
	// one. Beside the walk or lift there, if there is one: the choice is
	// between them.
	bool addFlight(const MindPerception& p, float want, float x, float y, const std::string& why, std::vector<Candidate>& out, bool food = false, bool practice = false) {
		FlightOffer o;
		if (want < prm.seekMinWant || !p.canFly)
			return false;
		const float dx = std::fabs(dxTo(p, x));
		if (!practice && nearOnFoot(p, x, y))
			return false;
		if (!flightOffer(p, x, y, o) || std::fabs(o.landY - y) > prm.sameLevel)
			return false;
		Candidate c{-1, 0, dx, want, 0, 0};
		c.score = want / (1.0f + o.distance / (2.0f * prm.travelHalf)) - prm.flyCost * o.effort * (practice ? 0.3f : 1.0f) * (1.0f - p.flyMood); // (being tired out is part of practice; weather it has known go badly counts against it)
		if (c.score <= 0.0f)
			return false;
		c.chain = true;
		c.food = food;
		c.place = why;
		flyTo(c, x, y);
		out.push_back(c);
		return true;
	}
	// For the fun of it when bored, somewhere it has been least; and up and
	// away from what frightens it.
	void addFlyAbout(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, std::vector<Candidate>& out) {
		if (!p.canFly || p.perches.empty())
			return;
		const float survival = std::max({d[PAIN], d[HUNGER], d[COLD], d[HOT], d[INJURY], d[THIRST]});
		const float fun = prm.flyFun * (0.3f + d[BORED]) * std::clamp(1.0f + 0.4f * appliedTemperament[1], 0.4f, 1.8f) * (1.0f - prm.survivalCuriosityDamp * std::clamp(survival, 0.0f, 1.0f)) *
						  std::clamp(1.0f - std::max(d[TIRED], d[SLEEPY]), 0.0f, 1.0f) * p.flyUrge;
		const FlightPerch* best = nullptr;
		const FlightPerch* farthest = nullptr;
		const FlightPerch* cover = nullptr;
		float bestNew = 0;
		for (auto& q : p.perches) {
			auto r = rooms.find(q.room);
			// (a baby's or beginner's practice is as good as somewhere new)
			const float nov = r == rooms.end() || q.practice ? 1.0f : 0.3f + 0.7f * roomNovelty(r->second, p.tick);
			const float worth = nov / (1.0f + q.distance / 1500.0f);
			if (worth > bestNew)
				bestNew = worth, best = &q;
			if (q.covered && !q.practice && (!cover || q.distance < cover->distance))
				cover = &q;
			if (!q.practice && (!farthest || q.distance > farthest->distance))
				farthest = &q;
		}
		// (the young practise for its own sake, bored or not)
		const float want = fun * bestNew * (best && best->practice ? 1.0f + prm.flyPractice / prm.flyFun : 1.0f);
		if (best && want >= prm.seekMinWant)
			addFlight(p, want, best->x, best->floor - 40.0f, best->practice ? "practice" : "fun", out, false, best->practice);
		// a storm come or coming, and no roof over it
		if (cover && p.flyCover > 0.2f)
			addFlight(p, prm.flyShelter * p.flyCover, cover->x, cover->floor - 40.0f, "shelter", out);
		if (farthest && d[FEAR] > 0.35f) {
			Expectation away;
			away.delta[FEAR] = -prm.flyFlee * d[FEAR];
			addFlight(p, predictedRelief(d, D, away), farthest->x, farthest->floor - 40.0f, "flee", out);
		}
	}
	// Every tick: a flight begun, and one landed; those it saw. Kept apart
	// from the walking map.
	bool flightLanded = false;
	void noteFlight(float fx, float fy, float tx, float ty, bool own) {
		if (std::fabs(ty - fy) <= prm.sameLevel && std::fabs(wrapD(tx - fx)) < prm.flyNear)
			return; // (it could as well have walked)
		for (auto& l : flightLinks)
			if (std::fabs(wrapD(l.fromX - fx)) < prm.cellWidth && std::fabs(l.fromY - fy) < prm.cellHeight && std::fabs(wrapD(l.toX - tx)) < prm.cellWidth && std::fabs(l.toY - ty) < prm.cellHeight) {
				if (own)
					l.uses++, l.fails = std::max(0, l.fails - 1);
				return;
			}
		if (flightLinks.size() >= prm.flightLinkMax)
			flightLinks.erase(std::min_element(flightLinks.begin(), flightLinks.end(), [](const SwimLink& a, const SwimLink& b) { return a.uses - a.fails < b.uses - b.fails; }));
		flightLinks.push_back({fx, fy, tx, ty, own ? 1 : 0, 0});
	}
	void learnFlights(const MindPerception& p) {
		for (auto& s : p.seenFlights)
			noteFlight(s.fromX, s.fromY, s.toX, s.toY, false);
		if (p.flying) {
			if (!flew) {
				flew = true;
				flightsMade++;
			}
			return;
		}
		if (!flew) {
			flewFromX = p.x, flewFromY = p.y; // (where it last stood)
			return;
		}
		if (p.falling && !p.inWater)
			return; // (its feet not down yet)
		flew = false;
		if (p.carried || p.riding || p.inWater)
			return;
		flightLanded = inEpisode && current.fly;
		if (current.fly) {
			if (std::fabs(dxTo(p, current.flyX)) < prm.cellWidth && std::fabs(current.flyY - p.y) < prm.sameLevel)
				noteFlight(flewFromX, flewFromY, p.x, p.y, true);
			else {
				flightFailed(p, current.flyX, current.flyY);
				for (auto& l : flightLinks)
					if (std::fabs(wrapD(l.toX - current.flyX)) < prm.cellWidth && std::fabs(l.toY - current.flyY) < prm.cellHeight)
						l.fails++;
			}
		}
	}

	// (1) Finding things again: for each wanted kind of thing out of sight
	// with no last-seen spot left to try, the room it was seen in most often
	// and most lately (not one checked lately and found without it, nor one
	// avoided) becomes where to look.
	void recallPlaces(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D) {
		std::map<int, std::pair<float, int>> best; // category -> (weight, room)
		for (auto& [id, r] : rooms) {
			if (r.visits == 0 || roomAvoided(r))
				continue;
			for (auto& [category, sg] : r.seen) {
				if (places.count(category) || isVisible(p, category))
					continue;
				if (sg.emptyAt && p.tick < sg.emptyAt + prm.recallEmptyTicks)
					continue;
				if (id == p.room)
					continue; // here, and not in sight
				float age = (float)(p.tick > sg.last ? p.tick - sg.last : 0);
				float dist = std::fabs(dxTo(p, sg.x)) + std::fabs(sg.y - p.y);
				float w = std::sqrt((float)sg.times) * std::exp(-age / prm.recallRecency) / (1.0f + dist / 1500.0f);
				auto it = best.find(category);
				if (it == best.end() || w > it->second.first)
					best[category] = {w, id};
			}
		}
		for (auto& [category, wr] : best) {
			if (knownRelief(p, d, D, category) * prm.seekDiscount < prm.seekMinWant)
				continue;
			const RoomSighting& sg = rooms[wr.second].seen[category];
			places[category] = {sg.x, sg.y, p.tick};
			recalledFrom[category] = wr.second;
			MIND_LOG("[homeostat] creature {} t{}: remembers seeing {} in room {} (seen there {} time{}); looks there\n", p.creatureId, p.tick,
				category, wr.second, sg.times, sg.times == 1 ? "" : "s");
		}
	}
	// a last-seen or recalled spot reached and the thing not there
	void placeFoundEmpty(const MindPerception& p, int category) {
		if (auto it = recalledFrom.find(category); it != recalledFrom.end()) {
			if (auto r = rooms.find(it->second); r != rooms.end())
				if (auto sg = r->second.seen.find(category); sg != r->second.seen.end())
					sg->second.emptyAt = p.tick;
			recalledFrom.erase(it);
		}
		if (auto r = rooms.find(p.room); r != rooms.end())
			if (auto sg = r->second.seen.find(category); sg != r->second.seen.end())
				sg->second.emptyAt = p.tick;
	}

	// (2) Finding mates: wanting to mate, an adult with no adult of its kind
	// (or of one it may breed with: Interbreeding.h)
	// and the other sex in view goes to where it last met one (most lately
	// met first, nearer first).
	void addMateSeek(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		auto adult = [](int stage) { return stage >= (int)youth && stage <= (int)old; };
		if (!adult((int)p.stage) || p.genus < 0)
			return;
		float strongest = 0;
		for (auto& [who, m] : metAt)
			strongest = std::max(strongest, longingNow(m, p.tick));
		if (d[SEX] < prm.mateSex && strongest < prm.longingSeek)
			return;
		for (auto& s : p.visible)
			if (!s.who.empty() && p.mayBreedWith(s.genus) && s.female != p.female && adult(s.stage))
				return; // one in view: the usual choosing takes over
		const std::string* bestWho = nullptr;
		float bestW = 0;
		for (auto& [who, m] : metAt) {
			if (!p.mayBreedWith(m.genus) || m.female == p.female || !adult(m.stage))
				continue;
			// gone from where they last met: only its own scent can lead on
			bool scentOnly = m.checked && p.tick < m.checked + prm.mateCheckedTicks;
			if (scentOnly && !smellsSignature(p, who))
				continue;
			if (!scentOnly)
				if (auto r = rooms.find(m.room); r != rooms.end() && roomAvoided(r->second))
					continue;
			float age = (float)(p.tick > m.last ? p.tick - m.last : 0);
			float dist = std::fabs(dxTo(p, m.x)) + std::fabs(m.y - p.y);
			if (!scentOnly && dist < prm.seekArrived && std::fabs(m.y - p.y) < prm.seekMaxHeight) {
				m.checked = p.tick; // here, and not here
				m.longing = longingNow(m, p.tick) * 0.7f; // a little less hopeful
				m.longingAt = p.tick;
				MIND_LOG("[homeostat] creature {} t{}: came to where it met {} and they are gone\n", p.creatureId, p.tick, who);
				continue;
			}
			// with the drive itself up, any mate will do; on longing alone,
			// the one longed for
			float L = longingNow(m, p.tick);
			if (d[SEX] < prm.mateSex && L < prm.longingSeek)
				continue;
			float w = std::exp(-age / prm.recallRecency) * (0.3f + L) / (1.0f + dist / 1500.0f);
			if (w > bestW) {
				bestW = w;
				bestWho = &who;
			}
		}
		if (!bestWho)
			return;
		const MetCreature& m = metAt[*bestWho];
		bool bestScentOnly = m.checked && p.tick < m.checked + prm.mateCheckedTicks;
		Expectation mating;
		mating.delta[SEX] = -0.3f * d[SEX];
		float L = longingNow(m, p.tick);
		float want = d[SEX] >= prm.mateSex ? std::max(knownRelief(p, d, D, m.category), predictedRelief(d, D, mating)) * prm.mateSeekShare : 0.0f;
		want = std::max(want, prm.longingWant * L);
		// its own scent, if smelled: follow it toward where it is stronger
		// (owner, 2026-11-14: "I want the seeking creature to be able to follow
		// a signature scent ... of that specific creature"); else to where
		// they last met
		// (first to where they last met, by the planned route; its scent
		// only once they were not found there: following the scent all the
		// way found the one sought less often, 60-64% against 66-68%)
		if (bestScentOnly) {
			followSignature(p, *bestWho, want, canWest, canEast, out);
			return;
		}
		addGoTo(p, want, m.x, m.y, "mate:" + *bestWho, canWest, canEast, out, std::max(d[SEX], L));
	}

	bool smellsSignature(const MindPerception& p, const std::string& who) const {
		static const bool off = devenv("OPENC2E_NO_SIGNATURES") != nullptr;
		if (off)
			return false;
		for (auto& ss : p.signatures)
			if (ss.who == who)
				return std::max({ss.here, ss.west, ss.east, ss.up, ss.down}) > 1e-6f;
		return false;
	}

	// A step toward the side where this creature's own scent is stronger
	// than here (Pheromones signature scents). False if it is not smelled, or
	// is strongest here (it is near: the usual looking takes over).
	bool followSignature(const MindPerception& p, const std::string& who, float want, bool canWest, bool canEast, std::vector<Candidate>& out, const char* why = "mate") {
		static const bool off = devenv("OPENC2E_NO_SIGNATURES") != nullptr;
		if (off)
			return false;
		for (auto& ss : p.signatures) {
			if (ss.who != who)
				continue;
			struct Side {
				float scent;
				int kind; // 10 west, 11 east, -1 up, 1 down
			};
			Side sides[4] = {{ss.west, 10}, {ss.east, 11}, {ss.up, -1}, {ss.down, 1}};
			std::sort(std::begin(sides), std::end(sides), [](const Side& a, const Side& b) { return a.scent > b.scent; });
			for (auto& side : sides) {
				if (side.scent <= ss.here * prm.scentStronger + 1e-6f)
					break;
				std::string label = why + (":" + who) + ":scent";
				if (side.kind == 10 || side.kind == 11) {
					if (waterAhead(p, side.kind) || (side.kind == 10 && !canWest) || (side.kind == 11 && !canEast) || isBlocked(p, side.kind) || cliffAhead(p, side.kind))
						continue;
					Candidate c{-1, side.kind, 0, want, 0, want};
					c.chain = true;
					c.place = label;
					out.push_back(c);
					return true;
				}
				size_t before = out.size();
				addFloorChange(p, want, p.y + side.kind * prm.scentFloorStep, -1, canWest, canEast, out);
				if (out.size() > before) {
					for (size_t i = before; i < out.size(); i++)
						out[i].place = label;
					return true;
				}
			}
			return false;
		}
		return false;
	}

	// the creatures whose own scent it wants to smell: the ones it longs for
	// most (CreatureMind::wantedSignatures)
	std::vector<std::string> wantedSignatures() const override {
		std::vector<std::pair<float, std::string>> list;
		for (auto& [who, m] : metAt) {
			float L = longingNow(m, lastTick);
			if (L >= 0.05f)
				list.push_back({L, who});
		}
		std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first > b.first; });
		std::vector<std::string> out;
		for (size_t i = 0; i < list.size() && i < 3; i++)
			out.push_back(list[i].second);
		return out;
	}

	// (3b) The cure (owner, 2026-11-21: "care + learned medicine"): in lasting
	// pain, having learned that the healing fruit (MIND_HEALING_FRUIT) eases
	// it (by eating it or watching it eaten), go to the nearest place it
	// remembers finding some, for what easing the pain is worth. In 12-day
	// Home copies (2026-11-21) it was seldom offered: most of the poisoned
	// live far from the volcano and had neither seen the fruit nor watched it
	// eaten, and those who ate it learned little relief (the soothing comes
	// as the meal ends). Knowledge spreads as creatures meet the fruit and
	// watch each other, over many days. OPENC2E_NO_CURE_SEEK turns it off.
	void addCureTrip(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		static const bool off = devenv("OPENC2E_NO_CURE_SEEK") != nullptr;
		if (off || d[PAIN] < prm.favouritePainNeed)
			return;
		// (OPENC2E_WATCH_CURE: why a creature in pain is or is not offered the trip)
		static const bool watch = devenv("OPENC2E_WATCH_CURE") != nullptr;
		auto why = [&](const char* w) {
			if (watch && p.tick % 50 == 0)
				fmt::print("* CURE creature {} pain {:.2f}: {}\n", p.creatureId, d[PAIN], w);
		};
		auto known = expectations.find((MIND_HEALING_FRUIT + 1) * 64 + prm.eatDecision);
		// (known from its own meals or from watching others eat it: watching
		// teaches what a thing does without counting as having tried it)
		if (known == expectations.end())
			return why("never ate it");
		if (known->second.delta[PAIN] > -prm.painCureKnown)
			return why(fmt::format("not known to ease pain ({:+.3f})", known->second.delta[PAIN]).c_str());
		for (auto& s : p.visible)
			if (s.category == MIND_HEALING_FRUIT && s.reachable)
				return why("in sight"); // in sight: eating it is offered already
		const FoodPlace* best = nullptr;
		float bestDist = 1e9f;
		for (auto& fp : foodPlaces) {
			if (fp.category != MIND_HEALING_FRUIT || fp.confidence < 0.2f || p.tick < fp.cooldownUntil)
				continue;
			float dist = std::fabs(dxTo(p, fp.x)) + std::fabs(fp.y - p.y);
			if (dist < bestDist) {
				bestDist = dist;
				best = &fp;
			}
		}
		if (!best)
			return why("no place known");
		// worth what easing the pain would be (not the rest of a meal, which
		// a creature not hungry may not want)
		Expectation ease;
		ease.delta[PAIN] = known->second.delta[PAIN];
		float want = predictedRelief(d, D, ease) * prm.favouriteShare;
		why(fmt::format("trip offered, want {:.3f}", want).c_str());
		addGoTo(p, want, best->x, best->y - 40.0f, "cure", canWest, canEast, out, d[PAIN]);
	}

	// ---- Water rooms, for one that breathes water: places like any other ----
	const WaterRoomNear* waterRoom(const MindPerception& p, int id) const {
		for (auto& w : p.waterRooms)
			if (w.id == id)
				return &w;
		return nullptr;
	}
	// a swim there, under water (the engine finds the way)
	void addDiveTo(const MindPerception& p, float want, const WaterRoomNear& w, const std::string& why, std::vector<Candidate>& out) const {
		if (want < prm.seekMinWant)
			return;
		Candidate c{-1, dxTo(p, w.x) < 0 ? 10 : 11, w.distance, want, 0, want / (1.0f + w.distance / prm.travelHalf)};
		c.chain = true;
		c.place = why;
		c.diveRoom = w.id, c.diveX = w.x, c.diveY = w.y;
		c.diveTicks = 40 + (int)(w.distance / 6.0f); // (about twice what it takes)
		out.push_back(c);
	}

	// (3) Favourite places: a strong need, and a room known to ease it
	// better than anywhere else (not this one, not one avoided): go there.
	void addFavourites(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		for (int need : {PAIN, COLD, HOT, TIRED, SLEEPY, LONELY}) {
			if (d[need] < (need == PAIN ? prm.favouritePainNeed : prm.favouriteNeed))
				continue;
			if (auto here = rooms.find(p.room); here != rooms.end() && -roomFeel(here->second, need) >= prm.favouriteMinEase)
				continue; // already somewhere good for it
			int bestId = -1;
			float bestScore = -1e9f, bestWant = 0;
			bool bed = need == TIRED || need == SLEEPY;
			if (bed && d[need] > prm.bedNeedMax)
				continue;
			for (auto& [id, r] : rooms) {
				if (id == p.room || r.visits == 0 || (r.water && !waterRoom(p, id)) || roomAvoided(r))
					continue;
				if (bed && std::fabs(dxTo(p, r.x)) + std::fabs(r.floor - p.y) > prm.bedReach)
					continue;
				float ease = -roomFeel(r, need);
				if (ease < prm.favouriteMinEase)
					continue;
				Expectation e;
				e.delta[need] = -std::min(0.5f, ease * prm.favouriteHorizon);
				float want = predictedRelief(d, D, e) * prm.favouriteShare;
				float score = want / (1.0f + (std::fabs(dxTo(p, r.x)) + std::fabs(r.floor - p.y)) / (prm.travelHalf * (1.0f + prm.hungerPatience * d[need] * d[need])));
				if (score > bestScore) {
					bestScore = score;
					bestWant = want;
					bestId = id;
				}
			}
			if (const WaterRoomNear* w = waterRoom(p, bestId))
				addDiveTo(p, bestWant, *w, std::string("favourite:") + DRIVE_NAMES[need], out);
			else if (bestId >= 0)
				addGoTo(p, bestWant, rooms[bestId].x, rooms[bestId].floor - 40.0f, std::string("favourite:") + DRIVE_NAMES[need], canWest, canEast, out, d[need]);
		}
	}

	// (4) Avoided places: in a room where the body fares worse than usual,
	// with that need up, leave it for the room next door that fared best.
	void addLeave(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		auto here = rooms.find(p.room);
		if (here == rooms.end())
			return;
		int worst = -1;
		if (roomBadness(here->second, &worst) <= prm.avoidFeel || worst < 0 || d[worst] < prm.leaveNeed)
			return;
		// a favourite place for that need already offered: go there instead
		for (auto& c : out)
			if (c.place == std::string("favourite:") + DRIVE_NAMES[worst])
				return;
		const MindPerception::RoomNear* way = nullptr;
		float bestBad = 1e9f;
		for (auto& n : p.roomsNear) {
			if (n.side != 10 && n.side != 11)
				continue;
			if (n.water && !p.inWater)
				continue;
			float bad = 0;
			if (auto r = rooms.find(n.id); r != rooms.end())
				bad = roomBadness(r->second);
			if (bad < bestBad) {
				bestBad = bad;
				way = &n;
			}
		}
		if (!way || bestBad > prm.avoidFeel)
			return;
		Expectation away;
		away.delta[worst] = -0.3f * d[worst];
		addGoTo(p, predictedRelief(d, D, away) * 0.6f, way->x, way->floor - 40.0f, std::string("leave:") + DRIVE_NAMES[worst], canWest, canEast, out);
	}

	// (5) Exploring: curiosity about rooms next door it has never been in
	// (or a known one not far along this floor), more when bored or curious
	// by temperament, quieted by pressing needs.
	bool fliesTo(const MindPerception& p, const RoomMemory& r) const {
		FlightOffer o;
		return flightOffer(p, r.x, r.floor - 40.0f, o) && std::fabs(o.landY - r.floor) < prm.sameLevel;
	}
	void addExplore(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, bool canWest, bool canEast, std::vector<Candidate>& out) {
		float survival = std::max({d[PAIN], d[HUNGER], d[COLD], d[HOT], d[INJURY], d[SUFFOCATE], d[THIRST]});
		float want = prm.exploreWant * (0.5f + d[BORED]) * std::clamp(1.0f + 0.5f * appliedTemperament[1], 0.3f, 2.0f) *
					 (1.0f - prm.survivalCuriosityDamp * std::clamp(survival, 0.0f, 1.0f));
		if (p.stage >= 0 && p.stage < 7)
			want *= prm.stageExplore[(size_t)p.stage];
		if (want < prm.seekMinWant)
			return;
		addExploreByNovelty(p, d, want, canWest, canEast, out);
	}

	// a room's novelty: 1 / sqrt(1 + visits), the visits fading with time away
	float roomNovelty(const RoomMemory& r, unsigned int tick) const {
		float away = tick > r.last ? (float)(tick - r.last) : 0.0f;
		float v = (float)r.visits * std::exp(-away / prm.noveltyReturn);
		return 1.0f / std::sqrt(1.0f + v);
	}

	// the room to explore: of the rooms next door and the known rooms on this
	// floor within reach, the one most novel for its distance (not the room
	// it is in, nor one it failed to reach lately)
	void addExploreByNovelty(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float want, bool canWest, bool canEast, std::vector<Candidate>& out) {
		auto blockedRoom = [&](int id) {
			auto it = exploreBlockedUntil.find(id);
			return it != exploreBlockedUntil.end() && p.tick < it->second;
		};
		const RoomMemory* target = nullptr;
		int targetId = -1;
		float best = 0.0f, bestNovelty = 0.0f;
		auto consider = [&](int id, const RoomMemory& r) {
			if (id == p.room || blockedRoom(id))
				return;
			float nov = roomNovelty(r, p.tick);
			if (nov < prm.noveltyMin)
				return;
			float score = nov / (1.0f + std::fabs(dxTo(p, r.x)) / prm.travelHalf);
			if (score > best) {
				best = score;
				bestNovelty = nov;
				target = &r;
				targetId = id;
			}
		};
		for (auto& n : p.roomsNear) {
			if ((n.side != 10 && n.side != 11) || (n.water && !p.inWater && !swimsForFun(p)))
				continue;
			if (waterRoom(p, n.id))
				continue; // (below: it swims there, whichever way it lies)
			auto r = rooms.find(n.id);
			if (r != rooms.end())
				consider(n.id, r->second);
		}
		// one that breathes water: the water rooms it can swim to, deep or
		// shallow, those it has never been in the newest
		const WaterRoomNear* swimTo = nullptr;
		float swimBest = 0.0f, swimNovelty = 0.0f;
		const bool toShore = hungryAshore(p);
		for (auto& w : p.waterRooms) {
			if (toShore || w.id == p.room || blockedRoom(w.id))
				continue;
			auto r = rooms.find(w.id);
			if (r != rooms.end() && roomAvoided(r->second))
				continue;
			const float nov = r == rooms.end() ? 1.0f : roomNovelty(r->second, p.tick);
			const float score = nov / (1.0f + w.distance / prm.travelHalf);
			if (nov >= prm.noveltyMin && score > swimBest)
				swimBest = score, swimNovelty = nov, swimTo = &w;
		}
		if (swimTo && swimBest > best) {
			exploreTarget = swimTo->id;
			addDiveTo(p, want * swimNovelty, *swimTo, "explore", out);
			return;
		}
		// rooms on other floors: the way there counts a floor change, and
		// only with a way to change floors that way (a learned lift from this
		// floor, or a lift in sight)
		const RoomMemory* upDown = nullptr;
		int upDownId = -1;
		float upDownBest = 0.0f, upDownNovelty = 0.0f;
		for (auto& [id, r] : rooms) {
			if (r.water || std::fabs(dxTo(p, r.x)) > (std::fabs(r.floor - p.roomFloor) > prm.seekMaxHeight ? prm.exploreFloorReach : prm.exploreReach))
				continue;
			if (std::fabs(r.floor - p.roomFloor) <= prm.seekMaxHeight) {
				consider(id, r);
				continue;
			}
			if (id == p.room || blockedRoom(id) || !(floorChangeWay(p, r.floor > p.roomFloor ? 1.0f : -1.0f) || fliesTo(p, r)))
				continue;
			float nov = roomNovelty(r, p.tick);
			if (nov < prm.noveltyMin)
				continue;
			float score = nov / (1.0f + (std::fabs(dxTo(p, r.x)) + prm.floorChangeDistance) / prm.travelHalf);
			if (id == exploreFloorTarget)
				score *= prm.exploreStick; // (keep at it: fix (c))
			if (score > upDownBest) {
				upDownBest = score;
				upDownNovelty = nov;
				upDown = &r;
				upDownId = id;
			}
		}
		// a lift in sight that may lead somewhere new (fix (a)): as new as a
		// room never seen, a floor change away. Its key in exploreBlockedUntil
		// and exploreFloorTarget: -1000 less its x in 100s.
		const SeenAgent* frontier = nullptr;
		int frontierId = -1;
		float frontierBest = 0.0f;
		for (auto& s : p.visible) {
			if (!(s.reachable || std::fabs(s.y - p.y) <= prm.seekMaxHeight) || !frontierLiftSeen(p, s))
				continue;
			int id = -1000 - (int)std::floor(s.x / 100.0f);
			if (blockedRoom(id))
				continue;
			float score = prm.frontierLift / (1.0f + (std::fabs(dxTo(p, s.x)) + prm.floorChangeDistance) / prm.travelHalf);
			if (id == exploreFloorTarget)
				score *= prm.exploreStick;
			if (score > frontierBest && score > upDownBest) {
				frontierBest = score;
				frontier = &s;
				frontierId = id;
			}
		}
		// the bored look further afield (another floor) more
		float floorWant = prm.exploreFloorWant * (0.5f + d[BORED]);
		// developer aid: OPENC2E_NO_CURIOSITY turns off both (to compare)
		static const bool noCuriosity = devenv("OPENC2E_NO_CURIOSITY") != nullptr;
		if (noCuriosity) {
			upDown = nullptr;
			frontier = nullptr;
		}
		if (frontier && frontierBest * floorWant > best) {
			if (frontierId != exploreFloorTarget) {
				exploreFloorTarget = frontierId;
				exploreFloorSince = p.tick;
			} else if (p.tick > exploreFloorSince + prm.exploreFloorTicks) {
				exploreBlockedUntil[frontierId] = p.tick + prm.blockedTicks * 8;
				MIND_LOG("[homeostat] creature {} t{}: could not work the lift at x {:.0f}; leaving it a while\n", p.creatureId, p.tick, frontier->x);
				exploreFloorTarget = -1;
				frontier = nullptr;
			}
			if (frontier) {
				exploreTarget = frontierId;
				float w = want * prm.frontierLift * floorWant;
				static const char* watchCur = devenv("OPENC2E_WATCH_CURIOSITY");
				if (watchCur && (std::string(watchCur) == "1" || std::to_string(p.creatureId) == watchCur))
					fmt::print("[homeostat] creature {} t{}: CURIOUS about the lift at {:.0f},{:.0f} (where it goes is new; want {:.3f})\n", p.creatureId, p.tick,
						frontier->x, frontier->y, w);
				size_t before = out.size();
				float dx = dxTo(p, frontier->x);
				if (std::fabs(dx) > prm.atPlace) {
					int decision = dx < 0 ? 10 : 11;
					if (!((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision))) {
						Candidate c{-1, decision, std::fabs(dx), w, 0, 0};
						c.score = w / (1.0f + std::fabs(dx) / prm.travelHalf);
						c.chain = true;
						c.stopX = frontier->x;
						out.push_back(c);
					}
				} else if (liftAtHand(p, frontier)) {
					// try what it does, either way
					for (int decision : {1, 2}) {
						Candidate c{prm.liftCategory, decision, 0, w * 0.6f, 0, 0};
						c.score = c.want;
						c.chain = true;
						out.push_back(c);
					}
				} else {
					// at another stop (out of reach): call it, as for a ride
					// (addFloorChange; owner, 2026-12-11, see liftAtHand)
					for (auto& sa : p.visible)
						if (sa.category == prm.buttonCategory && sa.reachable && sa.activatable && std::fabs(sa.y - p.y) < prm.sameLevel && !dudButtonAt(p) &&
							!isFutile(p, prm.buttonCategory, 1)) {
							Candidate c{prm.buttonCategory, 1, sa.distance, w * 0.6f, 0, 0};
							c.score = c.want;
							c.chain = true;
							out.push_back(c);
							break;
						}
				}
				for (size_t i = before; i < out.size(); i++)
					out[i].place = "explore";
				return;
			}
		}
		if (upDown && upDownBest * floorWant > best) {
			if (upDownId != exploreFloorTarget) {
				exploreFloorTarget = upDownId;
				exploreFloorSince = p.tick;
			} else if (p.tick > exploreFloorSince + prm.exploreFloorTicks) {
				// tried for long enough and not got there: leave it a while
				exploreBlockedUntil[upDownId] = p.tick + prm.blockedTicks * 8;
				MIND_LOG("[homeostat] creature {} t{}: could not get to room {} on another floor; leaving it a while\n", p.creatureId, p.tick, upDownId);
				exploreFloorTarget = -1;
				upDown = nullptr;
			}
			if (upDown) {
				exploreTarget = upDownId;
				static const char* watchCur = devenv("OPENC2E_WATCH_CURIOSITY");
				if (watchCur && (std::string(watchCur) == "1" || std::to_string(p.creatureId) == watchCur))
					fmt::print("[homeostat] creature {} t{}: CURIOUS about room {} at {:.0f},{:.0f} (another floor; novelty {:.2f}, want {:.3f})\n", p.creatureId, p.tick,
						upDownId, upDown->x, upDown->floor, upDownNovelty, want * upDownNovelty * floorWant);
				addGoTo(p, want * upDownNovelty * floorWant, upDown->x, upDown->floor - 40.0f, "explore", canWest, canEast, out, d[BORED]);
				return;
			}
		}
		if (target) {
			exploreTarget = targetId;
			addGoTo(p, want * bestNovelty, target->x, target->floor - 40.0f, "explore", canWest, canEast, out, d[BORED]);
		}
	}

	// a way to change floors from here, down (+1) or up (-1): a lift ride
	// learned from this floor, or a lift in sight
	bool floorChangeWay(const MindPerception& p, float direction) const {
		for (auto& l : links)
			if (std::fabs(l.fromY - p.y) <= prm.sameLevel && (l.toY - l.fromY) * direction > 0)
				return true;
		for (auto& s : p.visible)
			if (s.category == prm.liftCategory)
				return true;
		return false;
	}

	// what is new to it: a first visit to a room, a first sight of a kind of
	// thing (MindOutput::curiositySatisfied)
	void satisfyCuriosity(const MindPerception& p, float share, const char* what, int which) {
		static const bool noCuriosity = devenv("OPENC2E_NO_CURIOSITY") != nullptr;
		if (noCuriosity)
			return;
		int known = 0;
		for (auto& [id, r] : rooms)
			if (r.visits > 0)
				known++;
		float amount = prm.curiosityReward * share / std::sqrt(1.0f + prm.curiosityFade * (float)known);
		pendingCuriosity = std::min(pendingCuriosity + amount, prm.curiosityReward);
		static const char* watchCur = devenv("OPENC2E_WATCH_CURIOSITY");
		if (watchCur && (std::string(watchCur) == "1" || std::to_string(p.creatureId) == watchCur))
			fmt::print("[homeostat] creature {} t{}: NEW {} {} at {:.0f},{:.0f}: satisfied {:.1f} ({} rooms known)\n", p.creatureId, p.tick, what, which, p.x, p.y, amount, known);
	}

	// Seeking: for each remembered place whose category is out of sight, how
	// much would the best action on it help? If enough, offer walking toward
	// it (C2 decisions 10 and 11: travel west and east).
	void addSeekCandidates(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, std::vector<Candidate>& out) {
		bool canWest = false, canEast = false;
		for (auto& a : *p.actions) {
			if (!a.needsObject && a.decision == 10)
				canWest = true;
			if (!a.needsObject && a.decision == 11)
				canEast = true;
		}
		if (!canWest && !canEast)
			return;
		// a wall right ahead: no trip goes that way from here
		if (p.wallWest)
			canWest = false;
		if (p.wallEast)
			canEast = false;
		recallPlaces(p, d, D);
		std::vector<int> forget;
		std::vector<int> offLevel;
		for (auto& [category, place] : places) {
			if (isVisible(p, category))
				continue;
			float dx = dxTo(p, place.x), dy = place.y - p.y;
			if (std::fabs(dy) > prm.seekMaxHeight) {
				offLevel.push_back(category);
				continue;
			}
			if (std::fabs(dx) < prm.seekArrived) {
				forget.push_back(category); // here, and it is gone
				continue;
			}
			float want = knownRelief(p, d, D, category) * prm.seekDiscount;
			if (want < prm.seekMinWant)
				continue;
			int decision = dx < 0 ? 10 : 11;
			if ((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision))
				continue;
			Candidate c{-1, decision, std::fabs(dx), want, 0, 0};
			c.score = want - prm.seekDistanceCost * std::fabs(dx);
			c.seekCategory = category;
			c.stopX = place.x;
			out.push_back(c);
		}
		for (int category : forget) {
			places.erase(category);
			placeFoundEmpty(p, category);
		}

		// The most wanted thing remembered on another floor: take steps
		// toward changing floors.
		float bestWant = 0.0f;
		int bestCategory = -1;
		for (int category : offLevel) {
			float best = knownRelief(p, d, D, category);
			if (best > bestWant) {
				bestWant = best;
				bestCategory = category;
			}
		}
		if (bestCategory >= 0 && bestWant * prm.floorChangeDiscount >= prm.seekMinWant)
			addFloorChange(p, bestWant * prm.floorChangeDiscount, places[bestCategory].y, bestCategory, canWest, canEast, out, places[bestCategory].x);

		addEscape(p, d, D, canWest, canEast, out);
		addFoodSeek(p, d, D, canWest, canEast, out);
		addScentFollow(p, d, D, canWest, canEast, out);
		addScentUrges(p, d, D, canWest, canEast, out);
		addDryingTrip(p, canWest, canEast, out);
		addShare(p, d, canWest, canEast, out);
		addDefend(p, d, out);
		addJoin(p, d, out);
		addCompanion(p, d, D, canWest, canEast, out);
		addNursing(p, d, D, canWest, canEast, out);
		addForage(p, d, D, canWest, canEast, out);
		addStarveLeave(p, d, D, canWest, canEast, out);
		addMateSeek(p, d, D, canWest, canEast, out);
		addFavourites(p, d, D, canWest, canEast, out);
		addCureTrip(p, d, D, canWest, canEast, out);
		addLeave(p, d, D, canWest, canEast, out);
		addExplore(p, d, canWest, canEast, out);
		addQuirks(p, d, canWest, canEast, out);
		addRites(p, d, canWest, canEast, out);
	}

	// What its quirks would have it do (Quirks.h). Needs come first: the more
	// one presses, the less a quirk counts, and past a point not at all; a
	// fear gives way only to hunger and pain. Held as steps (chain), so that
	// nothing is learned from them about what eases which need.
	float quirkRoom(const std::array<float, NUM_DRIVES>& d, bool fear) const {
		float presses = std::max(d[HUNGER], d[PAIN]);
		if (!fear)
			presses = std::max({presses, d[COLD], d[HOT], d[THIRST], d[FEAR], d[SLEEPY] - 0.1f, d[TIRED] - 0.1f});
		return std::clamp((0.8f - presses) / 0.35f, 0.0f, 1.0f);
	}
	void addQuirks(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, bool canWest, bool canEast, std::vector<Candidate>& out) {
		if (p.carried || p.riding || p.attentionOnHand)
			return;
		for (auto& w : p.quirkWishes) {
			const float want = w.want * quirkRoom(d, w.fear);
			if (want < prm.seekMinWant)
				continue;
			const std::string label = "quirk:" + w.quirk;
			Candidate c{-1, 0, 0, want, 0, want};
			c.chain = true;
			c.urge = label;
			switch (w.kind) {
				case QuirkWish::DO: {
					const SeenAgent* s = nullptr;
					for (auto& v : p.visible)
						if (v.agent == w.target)
							s = &v;
					if (!s || isFutile(p, w.category, w.decision) || std::none_of(p.actions->begin(), p.actions->end(), [&](const MindAction& a) { return a.decision == w.decision && a.needsObject; }))
						break;
					c.category = s->category, c.decision = w.decision, c.distance = s->distance;
					c.score = want - prm.distanceCost * s->distance;
					c.target = s->agent, c.who = s->who;
					out.push_back(c);
					break;
				}
				case QuirkWish::GO: // (worth a longer walk than most places)
					addGoTo(p, want * (1.0f + std::min(std::fabs(dxTo(p, w.x)), 1500.0f) / (2.0f * prm.travelHalf)) * (std::fabs(w.y - p.y) > prm.seekMaxHeight ? 1.6f : 1.0f), w.x, w.y, label, canWest, canEast, out);
					break;
				case QuirkWish::AWAY: {
					const int dir = dxTo(p, w.x) < 0 ? 11 : 10;
					if ((dir == 10 ? canWest : canEast) && !waterAhead(p, dir) && !wallAhead(p, dir) && !isBlocked(p, dir) && !cliffAhead(p, dir)) {
						c.decision = dir;
						out.push_back(c);
					}
					break;
				}
				case QuirkWish::PUT:
					if (p.carryingCategory < 0)
						break;
					c.decision = 7;
					out.push_back(c);
					break;
				default: out.push_back(c); break; // (stays)
			}
		}
	}

	// ---- Superstitions (Params::riteCredit) ----
	// After B. F. Skinner's pigeons ("'Superstition' in the pigeon", 1948), fed
	// by a clock whatever they did, each of which went on doing what it had
	// been at when the food came (the owner, 2027-01-01: "should be able to
	// build around anything that happens in the context of other events"). A
	// change comes that does it good, by its own body's word, and it takes
	// what it was doing just then for the cause: using a kind of thing, saying
	// something, or walking one way. It does that again when it would feel
	// better for the same change, is tried by those who see it, grows surer in
	// company, and is doubted by the curious. The first four changes are the
	// weather's; the rest are whatever turns up, goes, or passes.
	enum Happening { RAIN,
		STORM,
		HEAT,
		SNOW,
		NIGHT,
		THE_HAND,
		FOOD_ABOUT,
		FRIEND_ABOUT,
		FOE_ABOUT,
		UNWELL,
		HURTING,
		FRIGHTENED,
		ALONE,
		HAPPENINGS };
	static constexpr int SKIES = 4; // (the first: MindPerception::sky)
	static constexpr int SKY_CHANGES = HAPPENINGS * 2; // each coming (2 x which + 1), or going (2 x which)
	static constexpr int RITE_SKY = 4096; // (in a rite's key, over (category + 1) * 64 + decision)
	enum Need { N_PAIN,
		N_COLD,
		N_HOT,
		N_FEAR,
		N_DRY,
		N_HUNGER,
		N_LONELY,
		N_BORED,
		N_ANGER,
		N_ILL,
		SKY_NEEDS };
	struct HappeningKind {
		const char* name;
		unsigned int needs; // those it may do good (a bit each)
		bool goodGoing, goodComing; // whether its end, and its coming, can be a good thing
		bool around; // about it where it is: only counts while it stays there, and lasts
		bool body; // its own state
	};
	static const HappeningKind& happening(int k) {
		static constexpr unsigned int WEATHER = 1u << N_PAIN | 1u << N_COLD | 1u << N_HOT | 1u << N_FEAR | 1u << N_DRY;
		static const HappeningKind kinds[HAPPENINGS] = {{"rain", WEATHER, true, true, false, false}, {"storm", WEATHER, true, true, false, false}, {"heat", WEATHER, true, true, false, false}, {"snow", WEATHER, true, true, false, false},
			{"night", 1u << N_COLD | 1u << N_HOT | 1u << N_FEAR, true, true, false, false},
			{"hand", 1u << N_PAIN | 1u << N_FEAR | 1u << N_LONELY | 1u << N_BORED, true, true, true, false},
			{"food", 1u << N_HUNGER, false, true, true, false},
			{"friend", 1u << N_LONELY | 1u << N_BORED | 1u << N_FEAR, false, true, true, false},
			{"foe", 1u << N_FEAR | 1u << N_PAIN | 1u << N_ANGER, true, false, true, false},
			{"illness", 1u << N_ILL | 1u << N_PAIN, true, false, false, true},
			{"hurt", 1u << N_PAIN, true, false, false, true},
			{"fright", 1u << N_FEAR, true, false, false, true},
			{"loneliness", 1u << N_LONELY, true, false, false, true}};
		return kinds[k];
	}
	static bool canBeGood(int change) { return change % 2 ? happening(change / 2).goodComing : happening(change / 2).goodGoing; }
	static constexpr bool actOfItsOwn(int decision) { return decision == 24 || decision == 16 || decision == 10 || decision == 11; } // (with no thing: says what it needs, fidgets, walks west or east)
	struct Rite {
		float belief = 0; // 0-1
		int tries = 0, worked = 0;
		float seen = 0;
	};
	std::map<int, Rite> rites;
	struct SkyFelt { // what a change did to it, as a rule
		int times = 0;
		std::array<float, SKY_NEEDS> delta{};
	};
	std::array<SkyFelt, SKY_CHANGES> skyFelt;
	std::array<float, SKY_NEEDS> skyBody{}; // how those needs have been lately
	bool skyBodyKnown = false;
	static constexpr std::array<int, HAPPENINGS> allUnknown() {
		std::array<int, HAPPENINGS> a{};
		for (int& x : a)
			x = -1;
		return a;
	}
	std::array<int, HAPPENINGS> skyIs = allUnknown(); // it is so (1), not (0), or it does not know yet (-1)
	std::array<unsigned int, HAPPENINGS> otherwiseFor{}; // mind ticks it has seemed other than that
	struct SkyTurn { // one just changed: being felt
		int change = -1, did = -1, doubted = -1;
		int with = -1; // the rain that came or went with a storm (that turn stands for both)
		bool partOf = false; // (or the rain's own)
		bool didFood = false; // (what it did was to food)
		unsigned int at = 0, didAt = 0;
		std::array<float, SKY_NEEDS> before{}, sum{};
		int ticks = 0;
	};
	std::vector<SkyTurn> skyTurns;
	std::array<float, SKY_CHANGES> skyWant{}; // how much it would like each now, 0-1
	int doubted = -1; // the rite it leaves out this time, to see
	int skyDid = -1; // what it did last ((category + 1) * 64 + decision), and when
	bool skyDidFood = false;
	unsigned int skyDidAt = 0, riteDoneAt = 0, riteFailedAt = 0, riteSharedAt = 0, skySeenAt = 0;
	float stayX = 0, stayY = 0; // where it has been since staySince
	unsigned int staySince = 0;
	unsigned int outsideAt = 0; // the last change outside it (what then eases in it is that one's doing)
	std::vector<std::string> sharedRites; // for the next output
	static bool ritesOff() {
		static const bool off = devenv("OPENC2E_NO_RITES") != nullptr; // (to compare)
		return off;
	}
	static bool onlyWeather() {
		static const bool only = devenv("OPENC2E_RITES_WEATHER_ONLY") != nullptr; // (to compare)
		return only;
	}
	static bool watchRites() {
		static const bool w = devenv("OPENC2E_WATCH_RITES") != nullptr;
		return w;
	}
	static std::string riteName(int key) {
		return fmt::format("{}-{}:{}-{}", happening(key / RITE_SKY / 2).name, key / RITE_SKY % 2 ? "comes" : "goes", key % 64, key % RITE_SKY / 64 - 1);
	}
	std::vector<MindView::Belief> beliefs() const override {
		std::vector<MindView::Belief> all;
		for (auto& [key, r] : rites)
			all.push_back({key / RITE_SKY / 2, key / RITE_SKY % 2 == 1, key % RITE_SKY / 64 - 1, key % 64, r.belief, r.tries, r.worked, r.seen, key == doubted});
		std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.strength > b.strength; });
		return all;
	}
	// how much better it would feel for that change now: from what it did to
	// it before, or from what the contrary did
	float wantsChange(int change) const {
		const int sky = change / 2;
		const bool comes = change % 2;
		if (!canBeGood(change) || skyIs[sky] < 0 || (skyIs[sky] == 1) == comes)
			return 0.0f; // (it is so already, or it cannot tell)
		const SkyFelt& f = skyFelt[change].times > 0 ? skyFelt[change] : skyFelt[change ^ 1];
		if (f.times == 0)
			return 0.0f;
		const float way = &f == &skyFelt[change] ? 1.0f : -1.0f;
		float most = 0.0f;
		for (int i = 0; i < SKY_NEEDS; i++)
			if (way * f.delta[i] < -0.03f)
				most = std::max(most, skyBody[i]);
		const float from = sky < SKIES ? prm.skyPress : prm.happenPress, full = sky < SKIES ? prm.skyPressFull : prm.happenPressFull;
		return std::clamp((most - from) / (full - from), 0.0f, 1.0f);
	}
	// whether it is so now: 1, 0, or -1 if it cannot tell from here
	int isSo(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, int k) const {
		auto level = [&](float x, float on, float off) { return x > on ? 1 : x < off ? 0 : skyIs[k]; };
		if (k < SKIES)
			return p.skySeen && !p.asleep ? level(p.sky[k], 0.5f, 0.3f) : -1;
		if (onlyWeather() || (p.asleep && !happening(k).body))
			return -1;
		auto someone = [&](auto&& is) {
			return std::any_of(p.visible.begin(), p.visible.end(), [&](const SeenAgent& s) { return !s.who.empty() && s.who != p.self && is(s); }) ? 1 : 0;
		};
		switch (k) {
			case NIGHT: return p.skySeen ? p.timeOfDay == 4 : -1;
			case THE_HAND: return p.handHere;
			case FOOD_ABOUT: return std::any_of(p.visible.begin(), p.visible.end(), [](const SeenAgent& s) { return s.who.empty() && s.edible > 0.1f && s.eatable && s.reachable; }) ? 1 : 0;
			case FRIEND_ABOUT: return someone([](const SeenAgent& s) { return s.affinity > 0.3f && s.distance < 350.0f; });
			case FOE_ABOUT: return someone([](const SeenAgent& s) { return (s.affinity < -0.2f || s.fear > 0.35f) && s.distance < 350.0f; });
			case UNWELL: return p.unwell;
			case HURTING: return level(d[PAIN], 0.3f, 0.1f);
			case FRIGHTENED: return level(d[FEAR], 0.35f, 0.12f);
			case ALONE: return level(d[LONELY], 0.5f, 0.25f);
			default: return -1;
		}
	}
	void senseSky(const MindPerception& p, const std::array<float, NUM_DRIVES>& d) {
		sharedRites.clear();
		if (p.signSense <= 0.0f || ritesOff())
			return;
		const std::array<float, SKY_NEEDS> body = {d[PAIN], d[COLD], d[HOT], d[FEAR], p.dryness, d[HUNGER], d[LONELY], d[BORED], d[ANGER], p.unwell ? 1.0f : 0.0f};
		if (!skyBodyKnown)
			skyBody = body, skyBodyKnown = true;
		// how it feels after a change, and what it makes of it
		for (auto& t : skyTurns) {
			for (int i = 0; i < SKY_NEEDS; i++)
				t.sum[i] += body[i];
			t.ticks++;
			if (p.tick - t.at >= prm.skyAfter)
				feltTurn(p, t);
		}
		skyTurns.erase(std::remove_if(skyTurns.begin(), skyTurns.end(), [&](const SkyTurn& t) { return p.tick - t.at >= prm.skyAfter; }), skyTurns.end());
		// (what it comes upon as it goes about did not turn up)
		if (staySince == 0 || std::fabs(dxTo(p, stayX)) > prm.happenStay || std::fabs(p.y - stayY) > 120.0f)
			stayX = p.x, stayY = p.y, staySince = std::max(1u, p.tick);
		const bool stayed = p.tick - staySince >= prm.happenLasts + 15;
		if (p.skySeen && !p.asleep)
			skySeenAt = p.tick;
		for (int k = 0; k < HAPPENINGS; k++) {
			const HappeningKind& kind = happening(k);
			const int is = isSo(p, d, k);
			if (is < 0) {
				if (k > NIGHT || p.tick - skySeenAt > 1500) // (so long out of sight of the sky that it has lost track)
					skyIs[k] = -1;
				continue;
			}
			if (is == skyIs[k]) {
				otherwiseFor[k] = 0;
				continue;
			}
			// (what comes and goes at once, as it turns about, is not news)
			if (skyIs[k] >= 0 && k >= SKIES && ++otherwiseFor[k] < prm.happenLasts)
				continue;
			otherwiseFor[k] = 0;
			const bool news = skyIs[k] >= 0 && canBeGood(2 * k + is) && (!kind.around || stayed) && !(kind.body && outsideAt && p.tick - outsideAt < prm.skyAfter);
			if (skyIs[k] >= 0 && !kind.body && (!kind.around || stayed))
				outsideAt = p.tick;
			skyIs[k] = is;
			if (!news)
				continue;
			SkyTurn t;
			t.change = 2 * k + is;
			t.at = p.tick;
			t.before = skyBody;
			t.did = skyDid, t.didAt = skyDidAt, t.didFood = skyDidFood;
			t.doubted = doubted >= 0 && doubted / RITE_SKY == t.change ? doubted : -1;
			if (t.doubted >= 0)
				doubted = -1;
			// (a storm brings its rain: two changes, but one thing happened)
			if (k == STORM && !skyTurns.empty() && skyTurns.back().at == t.at && skyTurns.back().change == is)
				t.with = is, skyTurns.back().partOf = true;
			skyTurns.push_back(t);
		}
		for (int i = 0; i < SKY_NEEDS; i++)
			skyBody[i] += (body[i] - skyBody[i]) / prm.skyBefore;
		// what it would like; and, as it begins to want it, whether it will
		// leave out what it would do for it, to see
		const auto& z = appliedTemperament;
		for (int c = 0; c < SKY_CHANGES; c++) {
			const float was = skyWant[c];
			skyWant[c] = wantsChange(c);
			if (was > 0.0f || skyWant[c] <= 0.0f || doubted >= 0)
				continue;
			int best = -1;
			for (auto& [key, r] : rites)
				if (key / RITE_SKY == c && r.belief > prm.riteAct && (best < 0 || r.belief > rites[best].belief))
					best = key;
			if (best >= 0 && std::uniform_real_distribution<float>(0, 1)(rng) < std::min(0.6f, prm.riteDoubt * std::exp(0.8f * z[1]))) {
				doubted = best;
				if (watchRites())
					fmt::print("* RITE {} t{} doubts {}\n", p.self, p.tick, riteName(best));
			}
		}
	}
	// whether what it did is known to ease that by itself (then it is no sign)
	bool knownToHelp(const SkyTurn& t) const {
		static constexpr int DRIVE[SKY_NEEDS] = {PAIN, COLD, HOT, FEAR, -1, HUNGER, LONELY, BORED, ANGER, -1};
		auto e = expectations.find(t.did);
		if (e == expectations.end() || e->second.count == 0)
			return false;
		for (int i = 0; i < SKY_NEEDS; i++)
			if (DRIVE[i] >= 0 && (happening(t.change / 2).needs >> i & 1u) && e->second.delta[DRIVE[i]] < -0.04f)
				return true;
		return false;
	}
	void feltTurn(const MindPerception& p, const SkyTurn& t) {
		SkyFelt& f = skyFelt[t.change];
		const int which = t.change / 2;
		const unsigned int needs = happening(which).needs;
		const float rate = f.times == 0 ? 1.0f : prm.skyLearn;
		// (by what it minded most before, and the rest a little: to one parched,
		// the rain is worth its thunder)
		int worst = -1;
		for (int i = 0; i < SKY_NEEDS; i++)
			if ((needs >> i & 1u) && (worst < 0 || t.before[i] > t.before[worst]))
				worst = i;
		float better = 0.0f;
		for (int i = 0; i < SKY_NEEDS; i++) {
			if (!(needs >> i & 1u))
				continue;
			const float now = t.sum[i] / (float)std::max(1, t.ticks) - t.before[i];
			// (a pain that happened to pass is not the sky's doing: only what
			// comes of it again, by as much as it did both times)
			const float was = f.delta[i];
			better -= (i == worst && t.before[i] >= prm.skyPress ? 1.0f : prm.skyRest) * (f.times == 0 ? prm.skyFirst * now : was * now <= 0.0f ? 0.0f : std::fabs(was) < std::fabs(now) ? was : now);
			f.delta[i] += rate * (now - f.delta[i]);
		}
		f.times++;
		for (auto& [key, r] : rites)
			if (key / RITE_SKY / 2 == which || (which < SKIES && key / RITE_SKY / 2 < SKIES))
				r.belief *= 1.0f - prm.riteForget;
		if (watchRites())
			fmt::print("* RITE {} t{} felt {} {:+.2f} (pain {:+.2f} cold {:+.2f} hot {:+.2f} fear {:+.2f} dry {:+.2f} hunger {:+.2f} lonely {:+.2f} bored {:+.2f})\n", p.self, p.tick, riteName(t.change * RITE_SKY + 1), better,
				f.delta[0], f.delta[1], f.delta[2], f.delta[3], f.delta[4], f.delta[5], f.delta[6], f.delta[7]);
		if (better < prm.skyRelief)
			return;
		const auto& z = appliedTemperament;
		const float ago = (float)(t.at - t.didAt);
		if (t.did >= 0 && ago <= prm.riteCreditTicks && !t.partOf && !(which == FOOD_ABOUT && t.didFood) && !(which >= SKIES && knownToHelp(t))) {
			// (was it the rain or the storm? what it believes already, or what
			// has done it more good as a rule)
			int change = t.change;
			if (t.with >= 0) {
				auto belief = [&](int c) { auto it = rites.find(c * RITE_SKY + t.did); return it == rites.end() ? 0.0f : it->second.belief; };
				auto good = [&](int c) { float g = 0; for (float x : skyFelt[c].delta) g -= x; return g; };
				const float mine = belief(change), rains = belief(t.with);
				if (rains > mine || (rains == mine && good(t.with) > good(change) + 0.01f))
					change = t.with;
			}
			Rite& r = rites[change * RITE_SKY + t.did];
			const float fearful = (z[5] - z[0]) / 1.414f;
			r.belief += std::min(1.0f, prm.riteCredit * (which < SKIES ? 1.0f : prm.happenCredit) * std::min(1.0f, better / prm.skyReliefFull) * p.signSense * std::exp(prm.riteFear * fearful) * (1.0f - 0.5f * ago / prm.riteCreditTicks)) * (1.0f - r.belief);
			r.worked++;
			if (watchRites())
				fmt::print("* RITE {} t{} credits {} ({:.2f})\n", p.self, p.tick, riteName(change * RITE_SKY + t.did), r.belief);
		}
		if (t.doubted >= 0) {
			Rite& r = rites[t.doubted];
			r.belief *= 1.0f - std::min(1.0f, prm.riteTest);
			if (watchRites())
				fmt::print("* RITE {} t{} tested {} ({:.2f})\n", p.self, p.tick, riteName(t.doubted), r.belief);
		}
		for (auto it = rites.begin(); it != rites.end();)
			it = it->second.belief < 0.02f ? rites.erase(it) : std::next(it);
	}
	// it has finished doing something: to a thing (not to a creature or the
	// hand), or by itself (category -1)
	void didUnderSky(const MindPerception& p, int category, int decision) {
		if (category == -1 && (decision == 26 || decision == 27))
			decision -= 16; // (the other way of walking west, or east)
		const bool byItself = category == -1 && actOfItsOwn(decision);
		if (p.signSense <= 0.0f || ritesOff() || (!byItself && (category < 2 || category > 35 || decision < 1 || decision > 3)) || (byItself && onlyWeather()))
			return;
		const int what = (category + 1) * 64 + decision;
		// (a few steps do not put what it did before them out of its mind)
		const bool steps = decision == 10 || decision == 11;
		if (!steps || skyDid < 0 || p.tick - skyDidAt > prm.happenSteps) {
			skyDid = what;
			skyDidAt = p.tick;
			skyDidFood = !byItself && std::any_of(p.visible.begin(), p.visible.end(), [&](const SeenAgent& s) { return s.category == category && s.edible > 0.1f; });
		}
		bool wanted = false;
		const bool counts = p.tick - riteFailedAt >= (unsigned int)prm.riteTurn; // (and nothing has changed since the last)
		for (int c = 0; c < SKY_CHANGES; c++) {
			if (skyWant[c] <= 0.0f)
				continue;
			wanted = true;
			const int key = c * RITE_SKY + what;
			auto it = rites.find(key);
			if (it == rites.end())
				continue;
			if (key == doubted)
				doubted = -1; // (it gave in)
			it->second.tries++;
			if (counts)
				riteFailedAt = p.tick, it->second.belief *= 1.0f - std::min(1.0f, (current.urge == "rite" ? prm.riteFail : prm.riteFailBy) * std::exp(-0.4f * appliedTemperament[6]));
			if (it->second.belief > prm.riteAct)
				riteDoneAt = p.tick;
			if (current.urge == "rite" && it->second.belief > prm.riteAct)
				pendingHappened.push_back(c / 2 < SKIES ? "weather_maker" : "pigeon_logic");
			if (watchRites())
				fmt::print("* RITE {} t{} does {} ({:.2f}{})\n", p.self, p.tick, riteName(key), it->second.belief, current.urge == "rite" ? ", on purpose" : "");
		}
		if (wanted && !steps && !p.self.empty() && !watchingOff()) {
			Demo dm;
			dm.kind = Demo::RITE;
			dm.who = p.self;
			dm.category = category, dm.decision = decision;
			dm.x = p.x, dm.y = p.y;
			demoBoard().post(std::move(dm));
		}
	}
	// it saw another do that, while it wants something to change itself: it
	// takes it to be for that (whatever the other meant by it); w: what
	// watching that one counts for
	void sawRite(const MindPerception& p, const Demo& dm, float w) {
		if (p.signSense <= 0.0f || ritesOff())
			return;
		int c = 0;
		for (int i = 1; i < SKY_CHANGES; i++)
			if (i / 2 < SKIES ? skyWant[i] >= skyWant[c] : skyWant[i] > skyWant[c]) // (a storm before its rain)
				c = i;
		if (skyWant[c] <= 0.0f)
			return;
		const int what = (dm.category + 1) * 64 + dm.decision;
		const float social = std::exp(0.3f * appliedTemperament[3]);
		Rite& r = rites[c * RITE_SKY + what];
		r.belief += std::min(1.0f, prm.riteCopy * w * p.signSense * social) * std::max(0.0f, prm.riteCopyTo - r.belief);
		r.seen += w;
		if (skyDid == what && p.tick - skyDidAt < (unsigned int)prm.riteTogetherTicks && p.tick - riteSharedAt >= (unsigned int)prm.riteTurn) {
			riteSharedAt = p.tick;
			r.belief += std::min(1.0f, prm.riteTogether * p.signSense * social) * (1.0f - r.belief);
			sharedRites.push_back(dm.who);
			if (watchRites())
				fmt::print("* RITE {} t{} with {} {} ({:.2f})\n", p.self, p.tick, dm.who, riteName(c * RITE_SKY + what), r.belief);
		}
	}
	// When it would be better for a change, it does what it believes brings
	// it, its other needs first.
	void addRites(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, bool canWest, bool canEast, std::vector<Candidate>& out) {
		if (p.signSense <= 0.0f || ritesOff() || p.carried || p.riding || p.attentionOnHand || (riteDoneAt && p.tick - riteDoneAt < (unsigned int)prm.riteRest))
			return;
		// (the very need it does this for stands less in its way, but one that
		// has grown dire does: nobody starves over it)
		auto room = [&](int which) {
			const float hunger = which == FOOD_ABOUT ? 0.75f * d[HUNGER] : d[HUNGER], pain = which == HURTING ? 0.75f * d[PAIN] : d[PAIN];
			return std::clamp((0.8f - std::max({hunger, pain, d[THIRST], d[SUFFOCATE], d[SLEEPY] - 0.1f, d[TIRED] - 0.1f})) / 0.35f, 0.0f, 1.0f);
		};
		for (auto& [key, r] : rites) {
			const int category = key % RITE_SKY / 64 - 1, decision = key % 64;
			const float want = prm.riteWant * (key / RITE_SKY / 2 < SKIES ? 1.0f : prm.happenWant) * r.belief * room(key / RITE_SKY / 2) * skyWant[key / RITE_SKY];
			if (key == doubted || r.belief < prm.riteAct || want < prm.seekMinWant)
				continue;
			if (category < 0) {
				if (!p.actions || std::none_of(p.actions->begin(), p.actions->end(), [&](const MindAction& a) { return a.decision == decision && !a.needsObject; }))
					continue;
				if (decision == 10 || decision == 11)
					if (!(decision == 10 ? canWest : canEast) || isBlocked(p, decision) || crossingAhead(p, decision) || cliffAhead(p, decision))
						continue;
				Candidate c{-1, decision, 0, want, 0, want};
				c.chain = true;
				c.urge = "rite";
				out.push_back(c);
				continue;
			}
			if (isFutile(p, category, decision))
				continue;
			const SeenAgent* s = nullptr;
			for (auto& v : p.visible)
				if (v.category == category && v.who.empty() && v.activatable && v.reachable && (!s || v.distance < s->distance))
					s = &v;
			if (s) {
				Candidate c{category, decision, s->distance, want, 0, want - prm.distanceCost * s->distance};
				c.chain = true;
				c.urge = "rite";
				c.target = s->agent;
				out.push_back(c);
			} else if (auto it = places.find(category); it != places.end() && std::fabs(dxTo(p, it->second.x)) < prm.riteReach)
				addGoTo(p, want, it->second.x, it->second.y, "rite", canWest, canEast, out);
		}
	}

	void addScentFollow(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		// food already within reach: no need to follow a smell
		for (auto& s : p.visible)
			if (s.reachable && s.edible > 0.1f)
				return;
		// what eating smelled food is expected to do: at a typical scent, or
		// what the best food it has eaten so far did, if that was more
		Expectation typical;
		typical.delta[HUNGER] = -prm.scentHungerRelief * 0.6f;
		for (auto& [key, e] : expectations) {
			auto sc = scents.find(key / 64 - 1);
			if (key % 64 == prm.eatDecision && e.count > 0 && sc != scents.end() && sc->second >= 0.2f)
				typical.delta[HUNGER] = std::min(typical.delta[HUNGER], std::max(e.delta[HUNGER], -prm.scentHungerRelief * 1.5f));
		}
		float want = predictedRelief(d, D, typical) * prm.scentFollowShare;
		if (want < prm.seekMinWant)
			return;
		float threshold = p.scentHere * prm.scentStronger + 0.01f;
		struct Side {
			float scent;
			int kind; // 10 west, 11 east, -1 up, 1 down
		};
		Side sides[4] = {{p.scentWest, 10}, {p.scentEast, 11}, {p.scentUp, -1}, {p.scentDown, 1}};
		const Side* best = nullptr;
		for (auto& side : sides)
			if (side.scent > threshold && (!best || side.scent > best->scent))
				best = &side;
		if (!best)
			return;
		if (best->kind == 10 || best->kind == 11) {
			if (crossingAhead(p, best->kind)) {
				Candidate t{};
				t.scent = true;
				addBoatInstead(p, best->kind, want, t, out);
				return;
			}
			if ((best->kind == 10 && !canWest) || (best->kind == 11 && !canEast) || isBlocked(p, best->kind) || cliffAhead(p, best->kind))
				return;
			Candidate c{-1, best->kind, 0, want, 0, want};
			c.chain = true;
			c.scent = true;
			out.push_back(c);
		} else {
			size_t before = out.size();
			addFloorChange(p, want, p.y + best->kind * prm.scentFloorStep, -1, canWest, canEast, out);
			for (size_t i = before; i < out.size(); i++)
				out[i].scent = true;
		}
	}

	// Scent urges (pheromones.txt): follow a scent toward its strongest side,
	// or move away from it, as food smell is followed.
	bool bringable(int category) const {
		return std::find(prm.bringCategories.begin(), prm.bringCategories.end(), category) != prm.bringCategories.end();
	}

	// Tending (see Params, tendSee): with one to tend in sight, tickle it and
	// bring it food or a toy. False when there is none to tend here.
	// A bring is over: what was carried for someone is no longer held (and a
	// pickup chosen to bring that left the hands empty is not tried again for
	// a while). Run before tending or sharing offers anything.
	void bringBookkeeping(const MindPerception& p) {
		if (bookkeptTick == p.tick)
			return;
		bookkeptTick = p.tick;
		// a bring finished: what was carried for someone is no longer held
		if (lastCarrying >= 0 && p.carryingCategory < 0 && !bringingFor.empty()) {
			broughtUntil[bringingFor] = p.tick + prm.bringAgain;
			static const bool watch = devenv("OPENC2E_WATCH_TEND") != nullptr;
			if (watch)
				fmt::print("[homeostat] creature {} t{}: TEND brought something to {}\n", p.creatureId, p.tick, bringingFor);
			bringingFor.clear();
		}
		lastCarrying = p.carryingCategory;
		// (a new decision is being made, so a pickup chosen before is over)
		if (bringPickupCategory >= 0) {
			if (p.carryingCategory < 0)
				bringFailUntil[bringPickupCategory] = p.tick + prm.bringFailWait;
			bringPickupCategory = -1;
		}
	}
	unsigned int bookkeptTick = UINT_MAX;

	// (phase 5, a healer's: anyKind, "tend any-kind": of every kind; hurt:
	// those in pain too; then the one most in need first, else the nearest)
	bool addTend(const MindPerception& p, float want, bool canWest, bool canEast, std::vector<Candidate>& out, bool anyKind = false, bool hurt = false) {
		bringBookkeeping(p);
		const SeenAgent* tendee = nullptr;
		auto needy = [&](const SeenAgent& s) {
			return s.stage == 0 || s.stage == 1 || s.stage == 6 || s.ill || s.poisoned || (hurt && s.pain >= prm.tendPain);
		};
		auto need = [&](const SeenAgent& s) { return (s.ill || s.poisoned ? 1.0f : 0.0f) + s.pain; };
		for (auto& s : p.visible)
			if ((anyKind ? s.genus >= 1 : s.genus == p.genus && s.genus >= 0) && needy(s) && s.reachable && !s.who.empty() && s.who != p.self &&
				s.distance < prm.tendSee &&
				(!tendee || ((anyKind || hurt) && need(s) != need(*tendee) ? need(s) > need(*tendee) : s.distance < tendee->distance)))
				tendee = &s;
		if (!tendee)
			return false;
		bool added = false;
		std::string lab = "tend:" + tendee->who;
		// the tickle
		auto tu = tendedUntil.find(tendee->who);
		if (tu == tendedUntil.end() || p.tick >= tu->second) {
			Candidate c{tendee->category, 1, tendee->distance, want * prm.tendShare, 0, 0};
			c.score = c.want - prm.distanceCost * tendee->distance;
			c.target = tendee->agent;
			c.who = tendee->who;
			c.urge = lab;
			out.push_back(c);
			added = true;
		}
		// the bring
		return addBring(p, *tendee, want * prm.bringShare, "bring:", canWest, canEast, out) || added;
	}

	// Bringing food or a toy to another creature: carry what is held over
	// and drop it beside them, or pick something up nearby to bring. False
	// when nothing was offered.
	bool addBring(const MindPerception& p, const SeenAgent& to, float bw, const std::string& prefix, bool canWest, bool canEast, std::vector<Candidate>& out,
		bool foodOnly = false) {
		auto bu = broughtUntil.find(to.who);
		if (bu != broughtUntil.end() && p.tick < bu->second)
			return false;
		auto ok = [&](int category) { return bringable(category) && (!foodOnly || category != 13); };
		if (ok(p.carryingCategory)) {
			float dx = dxTo(p, to.x);
			Candidate c{-1, 7, 0, bw, 0, bw}; // drop it beside them
			if (std::fabs(dx) > prm.bringDropNear) {
				int kind = dx < 0 ? 10 : 11; // or walk it over
				if ((kind == 10 && !canWest) || (kind == 11 && !canEast) || isBlocked(p, kind) || waterAhead(p, kind) || cliffAhead(p, kind))
					return false;
				c.decision = kind;
				c.chain = true;
			}
			c.urge = prefix + to.who;
			out.push_back(c);
			bringingFor = to.who;
			return true;
		}
		if (p.carryingCategory >= 0)
			return false; // holding something else
		// for one in pain, what this creature has learned eases pain when
		// eaten comes first: the healing fruit, once its use is known (owner,
		// 2026-11-21: carers bring the cure as part of caring)
		auto easesPain = [&](int category) { return expectation(category, prm.eatDecision).delta[PAIN] <= -prm.painCureKnown; };
		bool forPain = to.pain >= prm.favouritePainNeed;
		const SeenAgent* item = nullptr;
		for (auto& s : p.visible)
			if (ok(s.category) && s.carryable && s.reachable && s.distance < prm.bringSearch && s.edible >= 0.0f &&
				p.tick >= bringFailUntil[s.category]) {
				bool better = !item || s.distance < item->distance;
				if (forPain && item && easesPain(s.category) != easesPain(item->category))
					better = easesPain(s.category);
				if (better)
					item = &s;
			}
		if (!item)
			return false;
		Candidate c{item->category, 6, item->distance, bw, 0, 0}; // pick it up to bring
		c.score = bw - prm.distanceCost * item->distance;
		if (item->category == MIND_HEALING_FRUIT)
			c.target = item->agent;
		c.chain = true;
		c.urge = prefix + to.who;
		out.push_back(c);
		return true;
	}

	// Defending (owner's idea, 2026-11-11: defend friends): a friend nearby
	// was just hurt by a creature in sight; unless this one fears that
	// creature, is a baby, or has more pressing needs, it goes for it (hit).
	void addDefend(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, std::vector<Candidate>& out) {
		if (!p.defendFrom || p.stage == 0 || onlyWatches(p))
			return;
		const SeenAgent* foe = nullptr;
		for (auto& s : p.visible)
			if (s.agent == p.defendFrom && s.reachable)
				foe = &s;
		const bool byRule = p.defendWeight > 0; // (phase 5: a servant's or a guardian's)
		if (!foe || foe->fear >= (byRule ? prm.defendBoldFear : 0.5f) || foe->stage == 0)
			return;
		float pressing = std::max({d[PAIN], d[HUNGER], d[TIRED], d[SLEEPY], d[FEAR], d[INJURY], d[SUFFOCATE]});
		float want = prm.defendWant * (1.0f + p.defendWeight) * std::clamp(1.0f - pressing, 0.0f, 1.0f);
		if (want < prm.seekMinWant)
			return;
		Candidate c{foe->category, prm.hitDecision, foe->distance, want, 0, 0};
		c.score = want - prm.distanceCost * foe->distance;
		c.target = foe->agent;
		c.who = foe->who;
		if (p.companySense > 0.0f)
			c.side = sideOf(p, *foe);
		c.urge = "defend:" + p.defendFor;
		out.push_back(c);
		static const bool watch = devenv("OPENC2E_WATCH_TEND") != nullptr;
		if (watch)
			fmt::print("[homeostat] creature {} t{}: DEFEND offered: {} hurt {}\n", p.creatureId, p.tick, foe->who, p.defendFor);
	}

	// how much it dislikes that one, 0-1 (0: not, or it fears it, and backs
	// away: retreatFear)
	float dislikes(const SeenAgent& s) const {
		return s.affinity < -0.2f && s.fear < prm.retreatFear ? std::min(1.0f, -1.5f * s.affinity) : 0.0f;
	}
	static float pressed(const std::array<float, NUM_DRIVES>& d) { return 1.0f + 0.5f * d[CROWDED]; }
	// What to do about that one, by what it is to it and its own temperament
	// (Params, foeHit), and with friends by it or not
	float byGroup(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, const SeenAgent& s, int decision, int side) const {
		if (!p.groups || p.stage == 0 || s.stage <= 0)
			return 0.0f;
		const auto& z = appliedTemperament;
		const float foe = dislikes(s), sense = std::min(2.0f, p.companySense);
		if (decision == prm.hitDecision) {
			float by = prm.foeHit * foe * pressed(d) * std::clamp(0.5f * z[TEMPER] + 0.35f * z[REACTIVITY] - 0.25f * z[STEADINESS], -1.0f, 1.5f) * (side == OUTNUMBERED ? 0.5f : 1.0f);
			if (side == BACKED && s.friends.empty() && s.affinity < 0.1f && !s.kin)
				by += prm.gangHit * sense * std::clamp(0.2f + 0.5f * z[TEMPER] - 0.2f * z[SOCIABILITY], 0.0f, 1.5f);
			return by;
		}
		if (decision == 1 && s.affinity < 0.25f && s.fear < 0.2f) { // (a kiss, or a pat)
			const float friendly = std::clamp(0.5f * z[SOCIABILITY] + 0.35f * z[CURIOSITY] - 0.25f * z[TEMPER], -1.0f, 1.5f);
			return prm.makeFriends * friendly * (foe > 0 ? 0.6f : 1.0f - s.familiarity) * (s.genus == p.genus ? 1.0f : std::min(1.5f, p.openKinds));
		}
		return 0.0f;
	}
	// One it dislikes close by: it walks off, rather than put up with it
	void addLeave(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, std::vector<Candidate>& out) {
		if (!p.groups || p.stage == 0)
			return;
		const auto& z = appliedTemperament;
		const SeenAgent* worst = nullptr;
		for (auto& s : p.visible)
			if (!s.who.empty() && s.stage >= 1 && s.distance < prm.foeNear && dislikes(s) > 0 && (!worst || dislikes(s) > dislikes(*worst)))
				worst = &s;
		if (!worst)
			return;
		const int dir = dxTo(p, worst->x) < 0 ? 11 : 10;
		if (waterAhead(p, dir) || wallAhead(p, dir) || isBlocked(p, dir) || cliffAhead(p, dir))
			return;
		const float want = prm.foeLeave * dislikes(*worst) * pressed(d) * std::exp(std::clamp(-0.3f * z[SOCIABILITY] + 0.25f * z[STEADINESS] - 0.35f * z[TEMPER] - 0.2f * z[BOLDNESS], -1.5f, 1.2f)) *
			(p.companySense > 0 && sideOf(p, *worst) == OUTNUMBERED ? 1.5f : 1.0f);
		Candidate c{-1, dir, 0, want, 0, want};
		c.chain = true;
		c.who = "leaving " + worst->who;
		out.push_back(c);
	}
	// A friend has just hit somebody: it may join in, the hot-tempered and
	// the sociable sooner; not against one it likes or fears, nor a baby, nor
	// with the numbers against it
	void addJoin(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, std::vector<Candidate>& out) {
		if (!p.groups || !p.joinAgainst || p.stage == 0 || onlyWatches(p))
			return;
		const SeenAgent* foe = nullptr;
		for (auto& s : p.visible)
			if (s.agent == p.joinAgainst && s.reachable)
				foe = &s;
		if (!foe || foe->stage <= 0 || foe->kin || foe->affinity >= 0.2f || foe->fear >= 0.5f)
			return;
		const int side = sideOf(p, *foe);
		if (side == OUTNUMBERED)
			return;
		const auto& z = appliedTemperament;
		const float pressing = std::max({d[PAIN], d[HUNGER], d[TIRED], d[SLEEPY], d[FEAR], d[INJURY], d[SUFFOCATE]});
		const float want = prm.joinWant * std::min(2.0f, p.companySense) * (1.0f + dislikes(*foe)) * std::exp(std::clamp(0.4f * z[TEMPER] + 0.2f * z[SOCIABILITY] - 0.3f * z[STEADINESS], -1.5f, 1.0f)) * std::clamp(1.0f - pressing, 0.0f, 1.0f);
		if (want < prm.seekMinWant)
			return;
		Candidate c{foe->category, prm.hitDecision, foe->distance, want, 0, want - prm.distanceCost * foe->distance};
		c.target = foe->agent;
		c.who = foe->who;
		if (p.companySense > 0.0f)
			c.side = side;
		c.urge = "join:" + p.joinWith;
		out.push_back(c);
	}

	// the creature of that moniker in sight, or null
	const SeenAgent* seenWho(const MindPerception& p, const std::string& who) const {
		for (auto& s : p.visible)
			if (s.who == who)
				return &s;
		return nullptr;
	}

	// Imprinting (phase 5; MindPerception::companion): it keeps near whom it
	// imprinted on, a creature or the hand, worth easing its loneliness (the
	// imprint makes it lonely apart: Pheromones); out of sight, a creature's
	// own scent is followed
	void addCompanion(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		const auto& cp = p.companion;
		if (cp.who.empty() || cp.weight <= 0 || p.carried || p.riding)
			return;
		Expectation company;
		company.delta[LONELY] = -prm.companionRelief * cp.weight;
		float want = std::max(predictedRelief(d, D, company), prm.companionWant * cp.weight);
		if (cp.need > 0) {
			// a need of its own (a broody mother's for her young), weighed
			// as one of its drives is (weight 1, as Fear or Tired): being
			// near eases it. (Weighed as loneliness, a comfort need at half
			// weight, its pull was 0.02-0.34 and made no measurable
			// difference to where a broody mother went: 2026-12-19.)
			const float n = std::clamp(cp.need, 0.0f, 1.0f);
			const float with = std::pow(std::pow(D, prm.driveExpM) + std::pow(n, prm.driveExpN), 1.0f / prm.driveExpM);
			want = std::max(want, with - D);
		}
		static const bool watch = devenv("OPENC2E_WATCH_TEND") != nullptr;
		const std::string label = "imprint:" + cp.who;
		if (cp.seen) {
			if (std::fabs(dxTo(p, cp.x)) <= prm.companionNear && std::fabs(cp.y - p.y) <= prm.sameLevel)
				return; // (near enough)
			addGoTo(p, want, cp.x, cp.y, label, canWest, canEast, out);
		} else if (cp.who != "hand")
			followSignature(p, cp.who, want, canWest, canEast, out, "imprint");
		if (watch && p.tick % 20 == 0)
			fmt::print("[homeostat] creature {} t{}: IMPRINTED on {} ({}), want {:.3f}\n", p.creatureId, p.tick, cp.who,
				cp.seen ? fmt::format("in sight, {:.0f} px", std::fabs(dxTo(p, cp.x))) : std::string("out of sight"), want);
	}

	// Nursing (owner, 2026-12-19; MindPerception::nurse, Nursing.h). A hungry
	// baby takes its nurser for food, as it takes a milk bottle: it goes to
	// them, and once beside them stays while it nurses (the engine nurses it
	// on contact). What it expects is inborn, as a newborn's rooting and
	// suckling are, not learned: nursing eases its hunger, by as much as the
	// milk its nurser has ready allows (none ready: not sought). Held as a step (chain), so nothing about
	// watching a creature is learned from it. A nurser stays put while a baby
	// nurses at them; a wet-nurse father is drawn, modestly, to a hungry baby
	// in sight that has no mother about.
	void addNursing(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		if (p.carried || p.riding)
			return;
		static const bool watch = devenv("OPENC2E_WATCH_NURSING") != nullptr;
		auto stay = [&](const MindPerception::Nurse& n, float want, const char* why) {
			const SeenAgent* s = seenWho(p, n.who);
			if (!s)
				return;
			Candidate c{s->category, 0, s->distance, want, 0, want}; // (quiescent: still, watching them)
			c.target = s->agent;
			c.who = s->who;
			c.chain = true;
			c.urge = std::string(why) + n.who;
			out.push_back(c);
			if (watch && p.tick % 10 == 0)
				fmt::print("[homeostat] creature {} t{}: NURSE {}{} want {:.3f}\n", p.creatureId, p.tick, why, n.who, want);
		};
		const auto& n = p.nurse;
		if (!n.who.empty()) {
			if (n.nursing)
				stay(n, prm.nurseStay + d[HUNGER], "nursing:");
			else if (n.feeds && d[HUNGER] >= prm.nurseHunger && n.milk > 0) {
				// (as good as a meal with two sips or more ready; with less, food
				// nearby can win)
				Expectation milk;
				milk.delta[HUNGER] = -prm.nurseRelief * std::min(1.0f, 0.3f + 0.35f * n.milk);
				const float want = predictedRelief(d, D, milk);
				if (n.contact)
					stay(n, want, "nurse:");
				else if (n.seen || n.sensed) {
					addGoTo(p, want, n.x, n.y, "nurse:" + n.who, canWest, canEast, out, d[HUNGER]);
					if (watch && p.tick % 10 == 0)
						fmt::print("[homeostat] creature {} t{}: NURSE seek {} {:.0f} px want {:.3f}\n", p.creatureId, p.tick, n.who, std::fabs(dxTo(p, n.x)), want);
				} else // (out of sight: by their own scent, as a parent looks for it)
					followSignature(p, n.who, want, canWest, canEast, out, "nurse");
			}
		}
		if (!p.nursingBaby.who.empty())
			stay(p.nursingBaby, prm.nurserStay, "nursed:");
		const auto& o = p.orphan;
		if (!o.who.empty() && o.seen && p.nursingBaby.who.empty()) {
			addGoTo(p, prm.wetNursePull * o.hunger, o.x, o.y, "wetnurse:" + o.who, canWest, canEast, out);
			if (watch && p.tick % 10 == 0)
				fmt::print("[homeostat] creature {} t{}: WET NURSE pull to {} {:.0f} px want {:.3f}\n", p.creatureId, p.tick, o.who, std::fabs(dxTo(p, o.x)), prm.wetNursePull * o.hunger);
		}
	}

	// Sharing (owner's idea, 2026-11-11: share with friends): not hungry
	// itself, with a friend in sight who looks hungry, a creature brings it
	// food. The friend credits the gift to it when it eats (Relationships).
	void addShare(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, bool canWest, bool canEast, std::vector<Candidate>& out) {
		static const bool noShare = devenv("OPENC2E_NO_SHARE") != nullptr; // (to compare)
		if (noShare || d[HUNGER] > prm.shareFed)
			return;
		bringBookkeeping(p);
		const SeenAgent* friendIn = nullptr;
		for (auto& s : p.visible)
			if (!s.who.empty() && s.affinity >= prm.shareFriend && s.hunger >= prm.shareHungry && s.reachable && s.distance < prm.tendSee &&
				(!friendIn || s.hunger > friendIn->hunger))
				friendIn = &s;
		if (!friendIn)
			return;
		float want = prm.shareWant * (0.5f + friendIn->affinity) * friendIn->hunger;
		if (addBring(p, *friendIn, want, "share:", canWest, canEast, out, true)) {
			static const bool watch = devenv("OPENC2E_WATCH_TEND") != nullptr;
			if (watch)
				fmt::print("[homeostat] creature {} t{}: SHARE offered for {} (affinity {:.2f}, its hunger {:.2f})\n", p.creatureId, p.tick, friendIn->who,
					friendIn->affinity, friendIn->hunger);
		}
	}

	void addScentUrges(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, bool canWest, bool canEast, std::vector<Candidate>& out) {
		// a trail ends when its urge is gone (the drive eased, or the
		// creature no longer smells it as a releaser)
		for (auto& [name, t] : trails) {
			if (t.left <= 0)
				continue;
			bool held = false;
			for (auto& u : p.scentUrges)
				held = held || (!u.avoid && u.scent == name);
			if (!held)
				t.left = 0;
		}
		for (auto& u : p.scentUrges) {
			Trail& trail = trails[u.scent];
			float want;
			if (u.drive >= 0 && u.drive < NUM_DRIVES) {
				Expectation typical;
				typical.delta[u.drive] = -prm.pheromoneRelief * u.weight;
				// the water's scent, followed for Suffocate by a drying
				// amphibian (pheromones.txt): its dryness raised that drive
				// until 2026-12-18, and now has a bar of its own while the
				// drive stays at nothing (owner: "Separate Dryness bar"), so
				// the water's relief is judged on its dryness, as before
				if (u.scent == prm.dryingScent && p.breathesWater && u.drive == SUFFOCATE && p.dryness > d[SUFFOCATE]) {
					std::array<float, NUM_DRIVES> dry = d;
					dry[SUFFOCATE] = std::min(1.0f, p.dryness);
					want = predictedRelief(dry, overallDrive(dry), typical) * prm.scentFollowShare;
				} else
					want = predictedRelief(d, D, typical) * prm.scentFollowShare;
			} else
				want = u.weight * prm.pheromoneWantScale;
			if (u.scent == prm.dryingScent && p.breathesWater && !u.avoid) {
				// (on the trip back by its route, addDryingTrip, the scent is
				// not followed: it led frogs off the route, away from the
				// lift it was taking them to, 2026-12-16)
				if (!p.inWater && p.dryness >= prm.dryingTripFrom && p.waterX >= 0)
					continue;
				want += prm.dryingUrgency * p.dryness * p.dryness;
			}
			// a tend urge with no drive of its own is for when nothing is
			// pressing: it shrinks as the creature's most pressing need grows
			if (u.tend && u.drive < 0) {
				float pressing = std::max({d[PAIN], d[HUNGER], d[COLD], d[HOT], d[TIRED], d[SLEEPY], d[FEAR], d[INJURY], d[SUFFOCATE], d[THIRST]});
				float calm = std::clamp(1.0f - pressing, 0.0f, 1.0f);
				want *= std::pow(calm, prm.tendCalmPower);
			}
			static const bool watch = devenv("OPENC2E_WATCH_SCENTS") != nullptr;
			if (watch && p.tick % 20 == 0)
				fmt::print("[homeostat] creature {} t{}: scent {} {} want {:.3f} here {:.2f} W {:.2f} E {:.2f} U {:.2f} D {:.2f}\n", p.creatureId, p.tick,
					u.scent, u.avoid ? "avoid" : "follow", want, u.here, u.west, u.east, u.up, u.down);
			if (want < prm.seekMinWant)
				continue;
			// bring (Kinds.h): carrying a thing of these kinds, it is taken up
			// the scent and put down where the scent is strong enough; empty
			// handed, with the scent to follow, the nearest such thing is
			// picked up (not where the scent is already strong: it is home)
			if (!u.bring.empty() && !u.avoid) {
				auto isOne = [&](int category) { return std::find(u.bring.begin(), u.bring.end(), category) != u.bring.end(); };
				if (p.carryingCategory >= 0 && isOne(p.carryingCategory)) {
					if (u.here >= u.dropAt) {
						Candidate c{-1, 7, 0, want, 0, want}; // put it down here
						c.chain = true;
						c.urge = "bring:" + u.scent + ":drop";
						out.push_back(c);
						continue;
					}
					// (else carried along the trail, below)
				} else {
					if (p.carryingCategory >= 0 || u.here >= u.dropAt)
						continue;
					float trail = std::max({u.west, u.east, u.up, u.down});
					if (trail <= u.here * prm.scentStronger + 0.01f)
						continue; // no trail to carry it along
					const SeenAgent* item = nullptr;
					for (auto& s : p.visible)
						if (isOne(s.category) && s.carryable && s.reachable && s.distance < prm.bringSearch && p.tick >= bringFailUntil[s.category] &&
							(!item || s.distance < item->distance))
							item = &s;
					if (!item)
						continue;
					Candidate c{item->category, 6, item->distance, want, 0, 0}; // pick it up
					c.score = want - prm.distanceCost * item->distance;
					c.chain = true;
					c.urge = "bring:" + u.scent;
					out.push_back(c);
					continue;
				}
			}
			std::string label = (u.avoid ? "avoid:" : "follow:") + u.scent;
			// serving (phase 5, "serve emitter"): with its master in sight,
			// it keeps near it and brings it food; out of sight, the scent
			// itself (its master's own) is followed, below, if "follow"
			if (u.serving)
				if (const SeenAgent* m = u.serve.empty() ? nullptr : seenWho(p, u.serve)) {
					static const bool watch = devenv("OPENC2E_WATCH_TEND") != nullptr;
					bool added = false;
					if (u.serveBring) {
						bringBookkeeping(p);
						added = addBring(p, *m, want * (prm.serveBringBase + m->hunger), "serve:", canWest, canEast, out, true);
					}
					if (u.serveFollow && std::fabs(dxTo(p, m->x)) > prm.serveNear) {
						size_t before = out.size();
						addGoTo(p, want, m->x, m->y, "serve:" + u.serve, canWest, canEast, out);
						added |= out.size() > before;
					}
					if (watch && p.tick % 20 == 0)
						fmt::print("[homeostat] creature {} t{}: SERVE {} in sight at {:.0f} px (its hunger {:.2f}), want {:.3f}{}\n", p.creatureId, p.tick, u.serve,
							std::fabs(dxTo(p, m->x)), m->hunger, want, added ? "" : ", nothing to do");
					continue; // (in sight: no need to follow the scent)
				}
			if (u.serving && !u.serveFollow)
				continue; // (guarding or bringing only: nothing to follow)
			if (u.tend && !u.avoid && addTend(p, want, canWest, canEast, out, u.anyKind, u.tendHurt))
				continue; // one to tend is in sight: go to it rather than up the scent
			// a step west or east, or a change of floor, toward the scent
			auto go = [&](int kind, float w, const std::string& lab) {
				if (kind == 10 || kind == 11) {
					if (waterAhead(p, kind) || (kind == 10 && !canWest) || (kind == 11 && !canEast) || isBlocked(p, kind) || cliffAhead(p, kind))
						return false;
					Candidate c{-1, kind, 0, w, 0, w};
					c.chain = true;
					c.scent = true;
					c.urge = lab;
					out.push_back(c);
					return true;
				}
				size_t before = out.size();
				addFloorChange(p, w, p.y + kind * prm.scentFloorStep, -1, canWest, canEast, out);
				for (size_t i = before; i < out.size(); i++) {
					out[i].scent = true;
					out[i].urge = lab;
				}
				return out.size() > before;
			};
			if (!u.avoid) {
				// keep on along the trail already set out on
				if (trail.left > 0 && trail.scent == u.scent) {
					float ahead = trail.kind == 10 ? u.west : trail.kind == 11 ? u.east : trail.kind == -1 ? u.up : u.down;
					trail.best = std::max(trail.best, u.here);
					if (ahead > u.here * prm.scentStronger + 0.01f)
						trail.pastPeak = 0;
					else
						trail.pastPeak++;
					if (std::max(u.here, ahead) >= trail.best * prm.followKeepShare && trail.pastPeak <= prm.followOvershoot &&
						go(trail.kind, want * prm.followBoost, label + ":on")) {
						trail.left--;
						continue;
					}
					trail.left = 0; // lost it: read the scent afresh
				}
				float threshold = u.here * prm.scentStronger + 0.01f;
				struct Side {
					float scent;
					int kind; // 10 west, 11 east, -1 up, 1 down
				};
				Side sides[4] = {{u.west, 10}, {u.east, 11}, {u.up, -1}, {u.down, 1}};
				const Side* best = nullptr;
				for (auto& side : sides)
					if (side.scent > threshold && (!best || side.scent > best->scent))
						best = &side;
				if (!best)
					continue;
				if (go(best->kind, want, label)) {
					trail.scent = u.scent;
					trail.kind = best->kind;
					trail.best = std::max(u.here, best->scent);
					trail.left = prm.followDecisions;
					trail.pastPeak = 0;
				}
			} else {
				// away: if the scent is here or stronger on some side, walk
				// toward the weaker of west and east
				float strongest = std::max({u.here, u.west, u.east, u.up, u.down});
				if (strongest < 0.02f)
					continue;
				if (u.west < u.east)
					go(10, want, label);
				else if (u.east < u.west)
					go(11, want, label);
				else
					go(std::uniform_int_distribution<int>(0, 1)(rng) ? 10 : 11, want, label); // even both ways: either
			}
		}
	}

	// targetX: where the target is along the world, if known (NAN: a floor
	// up or down, anywhere). With it, the ride taken is the one that lands
	// nearest the target, not the nearest ride from this floor (owner,
	// 2026-12-10, fix (b): norns making for Old Albia's foot room walked
	// east off the shaft 239 times in 241, to a ride that dropped 67 px a
	// thousand pixels away), and an untried lift in sight is tried when it
	// is nearer the way than any ride known.
	void addFloorChange(const MindPerception& p, float want, float targetY, int target, bool canWest, bool canEast, std::vector<Candidate>& out, float targetX = NAN) {
		float direction = targetY > p.y ? 1.0f : -1.0f; // +1 down, -1 up
		const bool aimed = !std::isnan(targetX);
		// (OPENC2E_NO_LIFT_KEEP: lifts chosen afresh each time, and walks to
		// them not stopped there, as before 2026-12-16, to compare)
		static const bool noLiftKeep = devenv("OPENC2E_NO_LIFT_KEEP") != nullptr;
		auto walkTo = [&](float x) {
			int decision = dxTo(p, x) < 0 ? 10 : 11;
			if ((decision == 10 && !canWest) || (decision == 11 && !canEast) || isBlocked(p, decision))
				return;
			Candidate c{-1, decision, std::fabs(dxTo(p, x)), want, 0, 0};
			c.score = want - prm.seekDistanceCost * std::fabs(dxTo(p, x));
			c.seekCategory = target;
			c.chain = true;
			if (!noLiftKeep)
				c.stopX = x; // (a walk to a lift ends there, not past it)
			out.push_back(c);
		};
		// the lift chosen and reached already, this way from this floor:
		// kept to until it comes (workLift), or walked back to
		if (!noLiftKeep && !std::isnan(chosenLift.x)) {
			if (p.tick >= chosenLift.at + prm.liftWait) {
				MIND_LOG("[homeostat] creature {} t{}: gave up waiting for the lift at x {:.0f}\n", p.creatureId, p.tick, chosenLift.x);
				if (static const bool watch = devenv("OPENC2E_WATCH_RIDES") != nullptr; watch)
					fmt::print("* RIDE GAVE UP t{} creature {} at x {:.0f}, y {:.0f}\n", p.tick, p.creatureId, chosenLift.x, chosenLift.y);
				leftLiftX = chosenLift.x, leftLiftY = chosenLift.y, leftLiftAt = p.tick;
				chosenLift = ChosenLift();
			} else if (std::fabs(chosenLift.y - p.y) <= prm.sameLevel && chosenLift.dir == direction) {
				if (std::fabs(dxTo(p, chosenLift.x)) >= prm.atPlace * 1.5f) {
					walkTo(chosenLift.x);
					return;
				}
				if (workLift(p, want, chosenLift.x, direction, "", out))
					return;
				chosenLift = ChosenLift(); // (nothing to do about it from here)
			} else
				chosenLift = ChosenLift();
		}
		// reached a lift: kept to from now on (not one just given up on)
		auto choose = [&](float x) {
			if (noLiftKeep)
				return false;
			if (!std::isnan(leftLiftX) && p.tick < leftLiftAt + prm.liftWait && std::fabs(wrapD(x - leftLiftX)) < prm.atPlace * 2.0f &&
				std::fabs(leftLiftY - p.y) <= prm.sameLevel)
				return false;
			if (!workLift(p, want, x, direction, "", out))
				return false;
			chosenLift.x = x, chosenLift.y = p.y, chosenLift.dir = direction, chosenLift.at = p.tick;
			return true;
		};
		auto actOn = [&](int category, int decision, float share) {
			Candidate c{category, decision, 0, want * share, 0, 0};
			c.score = c.want;
			c.chain = true;
			out.push_back(c);
		};
		const SeenAgent* lift = nullptr;
		const SeenAgent* button = nullptr;
		float liftCost = 1e9f;
		for (auto& s : p.visible) {
			// (aimed: the lift nearest the way to the target; else, as before,
			// the last one seen)
			if (s.category == prm.liftCategory) {
				float cost = aimed ? std::fabs(dxTo(p, s.x)) + std::fabs(s.x - targetX) : 0.0f;
				if (!aimed || cost < liftCost) {
					lift = &s;
					liftCost = cost;
				}
			}
			// only a call button on this floor, within reach: far-east norns
			// on a ledge pressed the call button of the deck below them over
			// a thousand times
			if (s.category == prm.buttonCategory && s.reachable && s.activatable && std::fabs(s.y - p.y) < prm.sameLevel)
				button = &s;
		}
		// a known link from this floor in the right direction: nearest first,
		// or (aimed) the one landing nearest the target, a real change of
		// floor only
		const Link* link = nullptr;
		float linkCost = 1e9f;
		for (auto& l : links) {
			if (std::fabs(l.fromY - p.y) > prm.sameLevel || (l.toY - l.fromY) * direction <= 0)
				continue;
			if (aimed && std::fabs(l.toY - l.fromY) <= prm.sameLevel)
				continue;
			float cost = std::fabs(dxTo(p, l.x));
			if (aimed)
				cost += std::fabs(l.x - targetX) + prm.targetLandWeight * std::fabs(l.toY - targetY);
			if (!link || cost < linkCost) {
				link = &l;
				linkCost = cost;
			}
		}
		// aimed, an untried lift in sight on the way beats a known ride that
		// lands far from the target
		if (aimed && link && lift && !knownLiftAt(lift->x, p.y) && liftCost + prm.floorChangeDistance < linkCost)
			link = nullptr;
		bool liftHere = liftAtHand(p, lift); // (else it is called)
		if (link) {
			if (std::fabs(dxTo(p, link->x)) > prm.atPlace)
				walkTo(link->x);
			else if (choose(link->x))
				;
			else if (liftHere)
				actOn(prm.liftCategory, link->decision, 1.0f);
			else if (button)
				actOn(prm.buttonCategory, 1, 0.8f); // call the lift
			return;
		}
		// no link yet: go to the nearest lift and try what it does
		if (lift) {
			if (std::fabs(dxTo(p, lift->x)) > prm.atPlace)
				walkTo(lift->x);
			else if (choose(lift->x))
				;
			else if (liftHere) {
				actOn(prm.liftCategory, 1, 0.6f);
				actOn(prm.liftCategory, 2, 0.6f);
			} else if (button)
				actOn(prm.buttonCategory, 1, 0.8f);
		} else if (button && !dudButtonAt(p)) {
			actOn(prm.buttonCategory, 1, 0.5f);
			out.back().blindPress = true;
		}
	}
	// A lift it can work from where it stands: beside it, and within its
	// reach (its picture overlapping the creature's height, no wall between;
	// CreatureAI's `reachable`), as working one needs (the world's activate
	// scripts first walk the creature until it touches the object). This
	// used to be "its middle within sameLevel of the creature's", but the lab
	// lift's two platform stops are only 119 px apart (y 1739 and 1858), so
	// creatures on the right platform took the pod waiting at the left one,
	// just below their feet, for theirs: they tried to work it, could not
	// reach it, and stood in the shaft for minutes instead of calling it,
	// while only creatures at its own stop rode it (owner, 2026-12-11: "seems
	// to only take one creature at a time"). In a 2.5-minute Full copy 29 of
	// 41 creature activations of the pod were from the floor above it, and
	// none of the 63 on the world's own lifts were out of reach, so for them
	// this changes nothing; the starving last resort (lift->reachable)
	// already judged a lift this way. (OPENC2E_LIFT_BY_LEVEL: the old test,
	// to compare)
	bool liftAtHand(const MindPerception& p, const SeenAgent* lift) const {
		static const bool byLevel = devenv("OPENC2E_LIFT_BY_LEVEL") != nullptr;
		if (byLevel)
			return lift && std::fabs(dxTo(p, lift->x)) < prm.atPlace * 1.5f && std::fabs(lift->y - p.y) < prm.sameLevel;
		return lift && std::fabs(dxTo(p, lift->x)) < prm.atPlace * 1.5f && lift->reachable;
	}

	// a ride learned from this lift (at this x, from this floor)
	bool knownLiftAt(float x, float y) const {
		for (auto& l : links)
			if (std::fabs(l.x - x) < prm.atPlace * 2.0f && std::fabs(l.fromY - y) <= prm.sameLevel && std::fabs(l.toY - l.fromY) > prm.sameLevel)
				return true;
		return false;
	}
	// a lift in sight that may lead somewhere new: no ride learned from it on
	// this floor, or each ride learned from it (by watching another, say)
	// lands where it has never been
	bool frontierLiftSeen(const MindPerception& p, const SeenAgent& s) const {
		if (s.category != prm.liftCategory || !s.activatable)
			return false;
		for (auto& l : links) {
			if (std::fabs(l.x - s.x) >= prm.atPlace * 2.0f || std::fabs(l.fromY - p.y) > prm.sameLevel || std::fabs(l.toY - l.fromY) <= prm.sameLevel)
				continue;
			if (visited.count({(int)std::floor(l.x / prm.visitBinWidth), (int)std::floor(l.toY / prm.visitBinHeight)}))
				return false; // it has been where this ride goes
		}
		return true;
	}
	bool dudButtonAt(const MindPerception& p) const {
		for (auto& d : dudButtons)
			if (p.tick < d.until && std::fabs(dxTo(p, d.x)) < prm.dudButtonNear && std::fabs(d.y - p.y) < prm.sameLevel)
				return true;
		return false;
	}

	void applyScent(int category, float edible) {
		Expectation& e = expectation(category, prm.eatDecision);
		if (edible <= 0.0f) {
			if (e.count == 0 && e.delta[HUNGER] < 0.0f)
				e.delta[HUNGER] = 0.0f; // does not smell like food
			return;
		}
		float target = -prm.scentHungerRelief * edible;
		float old = e.count + e.prior;
		e.delta[HUNGER] = (e.delta[HUNGER] * old + target * prm.scentWeight) / (old + prm.scentWeight);
		e.prior += prm.scentWeight;
	}

	void learnRide(const MindPerception& p) {
		float dy = p.y - rideFromY;
		// (OPENC2E_WATCH_RIDES: each ride that changed floor, and each lift
		// given up on: workLift)
		if (std::fabs(dy) >= prm.minRide && devenv("OPENC2E_WATCH_RIDES"))
			fmt::print("* RIDE DONE t{} creature {} at x {:.0f} from y {:.0f} to {:.0f}\n", p.tick, p.creatureId, rideFromX, rideFromY, p.y);
		// A ride is credited to the creature's last action on the lift only if
		// that worked it (activate 1 or 2, deactivate). A creature that bit or
		// picked at the cave lift as another's ride moved it learned "eat the
		// lift to go up", and sat in the cabin eating it for good: 43% of the
		// 4,204 lift links saved in Home were by eating, picking up, hitting and
		// the like (2026-11-14). (Travel links had the same rule already.)
		if (std::fabs(dy) < prm.minRide || lastLiftDecision < 0 || ((lastLiftDecision < 1 || lastLiftDecision > 3) && !devenv("OPENC2E_KEEP_BADLINKS")))
			return;
		for (auto& l : links) {
			if (std::fabs(l.x - rideFromX) < prm.atPlace && std::fabs(l.fromY - rideFromY) < prm.sameLevel &&
				std::fabs(l.toY - p.y) < prm.sameLevel && l.decision == lastLiftDecision) {
				l.uses++;
				return;
			}
		}
		links.push_back({rideFromX, rideFromY, p.y, lastLiftDecision, 1});
		MIND_LOG("[homeostat] creature {} learned a ride: {} at x {:.0f} takes it from y {:.0f} to y {:.0f}\n", p.creatureId,
			actionName(lastLiftDecision), rideFromX, rideFromY, p.y);
	}

	// A ride watched (owner, 2026-12-09: creatures "learn by watching another
	// ride the elevator"): learned as its own (learnRide), from the floor the
	// rider set off from, which it was on.
	void learnSeenRide(const MindPerception& p, const SeenRide& r) {
		if (std::fabs(r.toY - r.fromY) < prm.minRide || r.decision < 1 || r.decision > 3)
			return;
		for (auto& l : links)
			if (std::fabs(l.x - r.x) < prm.atPlace && std::fabs(l.fromY - r.fromY) < prm.sameLevel && std::fabs(l.toY - r.toY) < prm.sameLevel && l.decision == r.decision)
				return; // (known already)
		links.push_back({r.x, r.fromY, r.toY, r.decision, 1});
		MIND_LOG("[homeostat] creature {} learned a ride by watching: {} at x {:.0f} takes one from y {:.0f} to y {:.0f}\n", p.creatureId, actionName(r.decision), r.x, r.fromY, r.toY);
		if (devenv("OPENC2E_WATCH_RIDES"))
			fmt::print("* RIDE LEARNED by watching: creature {} at x {:.0f}, y {:.0f} to {:.0f}\n", p.creatureId, r.x, r.fromY, r.toY);
	}

	// 6. Genome instincts become innate expectations (gene-translation.md).
	void applyInstinct(const MindPerception& p, const InnateInstinct& inst) {
		// A gene already read (a loaded creature's genes come again, stage
		// by stage, after its saved state): what an instinct with a drive did
		// is in the saved expectations, so it is not done twice; but an
		// inborn nudge lives only in `nudges`, which is not saved (only its
		// tries and approval are, in savedNudges), so it is built again.
		// (Until 2026-12-02 it was not: a creature lost every nudge,
		// obedience to the hand's verbs among them, each time its world
		// was loaded.)
		const bool readBefore = appliedInstincts.count(inst.signature) > 0;
		if (readBefore && std::any_of(nudges.begin(), nudges.end(), [&](const Nudge& n) { return n.signature == inst.signature; }))
			return;
		appliedInstincts.insert(inst.signature);
		std::vector<int> drives, categories, senses, verbs, nouns;
		bool dormant = false;
		for (auto& c : inst.conditions) {
			if (c.kind == InnateCondition::Drive && c.index >= 0 && c.index < NUM_DRIVES)
				drives.push_back(c.index);
			else if (c.kind == InnateCondition::Attention)
				categories.push_back(c.index);
			else if (c.kind == InnateCondition::Sense)
				senses.push_back(c.index);
			else if (c.kind == InnateCondition::HeardVerb)
				verbs.push_back(c.index);
			else if (c.kind == InnateCondition::HeardNoun)
				nouns.push_back(c.index);
			else
				dormant = true;
		}
		// (OPENC2E_NO_GENOME_BRIDGE: senses and no drive wait, as before)
		static const bool oldWay = devenv("OPENC2E_NO_GENOME_BRIDGE") != nullptr;
		if (oldWay && (drives.empty() || !senses.empty()))
			dormant = true;
		// (words with a drive, no such instinct in the game's genomes)
		if (!drives.empty() && (!verbs.empty() || !nouns.empty()))
			dormant = true;
		if (dormant) {
			dormantInstincts++;
			return;
		}
		if (readBefore && !drives.empty()) {
			activeInstincts++;
			return; // (in the saved expectations already)
		}
		// (with a drive, the situation senses only narrow when; the drive's
		// expectation below carries it, as before)
		if (drives.empty()) {
			// no drive: an inborn nudge, judged by approval (Params::innateNudge)
			Nudge n;
			n.signature = inst.signature;
			n.decision = inst.decision;
			n.categories = categories;
			n.senses = senses;
			n.verbs = verbs;
			n.nouns = nouns;
			n.value = (inst.reward ? 1.0f : -1.0f) * inst.strength;
			n.weight = 1.0f + (prm.legacyInstinctResilience - 1.0f) * inst.strength * inst.strength;
			if (auto it = savedNudges.find(inst.signature); it != savedNudges.end()) {
				n.tries = it->second.first;
				n.approvalSum = it->second.second;
				savedNudges.erase(it);
			}
			// (a genome's own "stay" takes the place of ours)
			if (isStay(n))
				nudges.erase(std::remove_if(nudges.begin(), nudges.end(), [](const Nudge& o) { return o.signature == kOurStay; }), nudges.end());
			nudges.push_back(n);
			activeInstincts++;
			MIND_LOG("[homeostat] creature {} instinct: {} nudged {}{}{} (strength {:.2f}, weight {:.1f})\n", p.creatureId, actionName(inst.decision),
				inst.reward ? "toward" : "against",
				[&] { std::string w; for (int c : categories) w += fmt::format(" seeing {}", c); return w; }(),
				[&] { std::string w; for (int s : senses) w += fmt::format(" when sense {}", s); return w; }(),
				inst.strength, n.weight);
			// its first obedience instinct (heard verb k: do k, rewarded)
			// brings "stay" with it at the same strength (Params::stayTicks)
			if (inst.reward && verbs.size() == 1 && verbs[0] > STAY_VERB && verbs[0] <= 13 && wordOf(inst.decision) == verbs[0] && nouns.empty() && categories.empty() && senses.empty() &&
				std::none_of(nudges.begin(), nudges.end(), [](const Nudge& o) { return isStay(o); })) {
				Nudge stay;
				stay.signature = kOurStay;
				stay.decision = 0;
				stay.verbs = {STAY_VERB};
				stay.value = n.value;
				stay.weight = n.weight;
				if (auto it = savedNudges.find(kOurStay); it != savedNudges.end()) {
					stay.tries = it->second.first;
					stay.approvalSum = it->second.second;
					savedNudges.erase(it);
				}
				nudges.push_back(stay);
				for (int verb : {FLY_VERB, SWIM_VERB}) { // (these too: addTold)
					Nudge own = stay;
					own.signature = verb == FLY_VERB ? "zeetures:fly" : "zeetures:swim";
					own.decision = 100 + verb; // (no action of the world's)
					own.verbs = {verb};
					own.tries = 0, own.approvalSum = 0;
					if (auto it = savedNudges.find(own.signature); it != savedNudges.end()) {
						own.tries = it->second.first;
						own.approvalSum = it->second.second;
						savedNudges.erase(it);
					}
					nudges.push_back(own);
				}
				MIND_LOG("[homeostat] creature {} instinct: stay when told (strength {:.2f}, as its obedience)\n", p.creatureId, inst.strength);
			}
			return;
		}
		std::array<float, NUM_DRIVES> delta{};
		for (int dr : drives)
			delta[dr] = (inst.reward ? -1.0f : 1.0f) * prm.instinctDriveChange * inst.strength;
		float weight = 1.0f + (prm.legacyInstinctResilience - 1.0f) * inst.strength * inst.strength;

		bool needsObject = false;
		for (auto& a : *p.actions)
			if (a.decision == inst.decision)
				needsObject = a.needsObject;
		auto blend = [&](Expectation& e) {
			float old = e.count + e.prior;
			for (int i = 0; i < NUM_DRIVES; i++)
				e.delta[i] = (e.delta[i] * old + delta[i] * weight) / (old + weight);
			e.prior += weight;
		};
		if (!needsObject) {
			blend(expectation(-1, inst.decision));
		} else if (!categories.empty()) {
			for (int c : categories)
				blend(expectation(c, inst.decision));
		} else {
			// any object: a weak hunch, the starting point for categories not
			// yet met and added to those already known; experience with each
			// kind of object soon outweighs it
			// The hunch sets the starting expectation but adds no weight
			// against experience: one disappointing try should undo it.
			weight = std::min(weight, prm.anyObjectInstinctWeight);
			auto hunch = [&](Expectation& e) {
				float old = e.count + e.prior;
				for (int i = 0; i < NUM_DRIVES; i++)
					e.delta[i] = (e.delta[i] * old + delta[i] * weight) / (old + weight);
			};
			hunch(innateDefaults[inst.decision]);
			for (auto& [key, e] : expectations)
				if (key % 64 == inst.decision && key / 64 - 1 >= 0)
					hunch(e);
		}
		activeInstincts++;
		MIND_LOG("[homeostat] creature {} instinct: {} {} when{} (strength {:.2f}, weight {:.1f})\n", p.creatureId,
			actionName(inst.decision), inst.reward ? "rewarded" : "punished",
			[&] { std::string w; for (int dr : drives) w += std::string(" ") + DRIVE_NAMES[dr]; for (int c : categories) w += fmt::format(" seeing {}", c); return w; }(),
			inst.strength, weight);
	}

	// Softmax choice; temperature falls as arousal (D) rises.
	// Softmax over the top few candidates (an attention bottleneck, so many
	// mediocre options cannot outweigh a clearly better one together).
	Candidate pick(std::vector<Candidate> all, float D) {
		// What to do, then what to do it to: keep only each action's best
		// object, so one action on many objects cannot crowd out the rest.
		std::map<int, Candidate> bestPerAction;
		for (auto& c : all) {
			const int act = c.fly ? 1000 : c.decision; // (flying: an action of its own)
			auto it = bestPerAction.find(act);
			if (it == bestPerAction.end() || c.score > it->second.score)
				bestPerAction[act] = c;
		}
		std::vector<Candidate> cands;
		for (auto& [decision, c] : bestPerAction)
			cands.push_back(c);
		std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
		if (cands.size() > prm.choiceSetSize)
			cands.resize(prm.choiceSetSize);
		float tau = prm.temperature / (1.0f + prm.arousalFocus * D) * (1.0f + 3.0f * daze + 1.5f * brainSymptoms); // (dazed, or its brain's age showing: less sure)
		std::vector<double> w;
		for (auto& c : cands)
			w.push_back(std::exp((c.score - cands[0].score) / tau));
		std::discrete_distribution<size_t> dist(w.begin(), w.end());
		return cands[dist(rng)];
	}

	// 1 and 2: reward and learning at the end of an episode.
	void endEpisode(const MindPerception& p, const std::array<float, NUM_DRIVES>& d, float D, const char* why, bool stalled = false) {
		// a press of a kind of thing: what it taught is settled a little later
		// (noteWordHearings)
		if (current.category >= 0 && (current.decision == 1 || current.decision == 2)) {
			WordPress& w = wordPresses[current.category];
			w.pending = true;
			w.at = p.tick;
		}
		if (current.decision == prm.eatDecision && current.category >= 0 && felt[HUNGER] < -0.05f)
		{
			rememberFood(p.x, p.y, p.tick, 1.0f, true, current.category); // a meal here eased hunger
			hungryTicks = 0;
			if (!p.self.empty() && !watchingOff()) {
				Demo dm;
				dm.kind = Demo::MEAL;
				dm.who = p.self;
				dm.category = current.category;
				dm.x = p.x;
				dm.y = p.y;
				demoBoard().post(std::move(dm));
			}
		}
		if (current.category >= 0 && current.category < 36 && current.seekCategory < 0) {
			lastUsedCategory = current.category; // a thing it may name (not a creature)
			lastUsedTick = p.tick;
			if (std::string(why) == "finished")
				didUnderSky(p, current.category, current.decision);
		} else if (current.category < 0 && std::string(why) == "finished")
			didUnderSky(p, -1, current.decision);
		if (current.looking && devenv("OPENC2E_WATCH_OBEY"))
			fmt::print("[homeostat] creature {} t{}: LOOKED at category {} for {} mind ticks ({})\n", p.creatureId, p.tick, current.category, episodeTicks, why);
		inEpisode = false;
		inEpisodeJustEnded = true;
		episodes++;
		if (!episodeNudges.empty()) {
			float approval = std::clamp((approvalNow(p) - episodeApprovalStart) / prm.approvalScale, -1.0f, 1.0f);
			// a slap teaches the easygoing more, the hot-tempered less
			// (Temperament.h, LEARN_FROM_SLAPS)
			if (approval < 0.0f)
				approval = std::max(-1.0f, approval * prm.slapLearning);
			static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
			for (size_t i : episodeNudges)
				if (i < nudges.size()) {
					if (!nudges[i].verbs.empty())
						heardDone++; // (once is doing as it was told)
					nudges[i].tries++;
					nudges[i].approvalSum += approval;
					if (watch)
						fmt::print("[homeostat] creature {} nudge {} tried ({} tries): approval {:+.2f}, now {:+.2f}\n", p.creatureId, actionName(nudges[i].decision),
							nudges[i].tries, approval, nudges[i].effect());
				}
			episodeNudges.clear();
		}
		std::array<float, NUM_DRIVES> change{};
		float total = 0.0f;
		for (int i = 0; i < NUM_DRIVES; i++) {
			change[i] = d[i] - startDrives[i];
			total += std::fabs(change[i]);
		}
		float reward = startD - D;
		const float expectedReward = current.want; // what it expected (the same scale: overall drive eased)
		// tried mostly for its novelty: how it turned out shapes a young
		// creature's curiosity (Temperament.h, EXPERIENCE_EXPLORE)
		if (current.novelty > current.want && current.novelty > 0.0f && std::fabs(reward) > 0.02f)
			pendingNovelty = reward > 0 ? 1 : -1;

		// an object action that keeps getting nowhere: stop offering it here
		if (current.category >= 0) {
			bool stayed = std::fabs(dxTo(p, startX)) < prm.futileMove && std::fabs(p.y - startY) < prm.futileMove;
			// (an action that eased its needs did something, stalled or not:
			// a norn chewing a many-bite food gets no nearer to it, and three
			// such meals in a row marked eating there futile)
			bool helped = reward > prm.surpriseReward * 0.2f || (current.decision == prm.eatDecision && felt[HUNGER] < -0.05f);
			if (devenv("OPENC2E_NO_STALLFIX"))
				helped = false;
			if (stalled && stayed && !helped) {
				bool same = current.category == futileCategory && current.decision == futileDecision;
				futileInARow = same ? futileInARow + 1 : 1;
				futileCategory = current.category;
				futileDecision = current.decision;
				// the object lies past water it can't breathe in, on the side
				// it was heading: once is enough (owner, 2026-11-12: a norn
				// stood at the pond's edge for about two minutes reaching for
				// food floating in it, three tries for each kind it saw)
				bool pastWater = false;
				if (episodeAgent && !p.inWater && !p.breathesWater && !willSwim(p))
					for (auto& v : p.visible)
						if (v.agent == episodeAgent) {
							float dx = dxTo(p, v.x);
							pastWater = (dx < 0 && p.waterWest) || (dx > 0 && p.waterEast);
							break;
						}
				// or past a wall the creature stands against on that side
				// (owner, 2026-11-12: creatures pressed against the east wall
				// of the dead-end pocket at the end of the lava corridor,
				// x ~8240, reaching for critters bouncing against it)
				bool pastWall = false;
				if (episodeAgent && !pastWater)
					for (auto& v : p.visible)
						if (v.agent == episodeAgent) {
							float dx = dxTo(p, v.x);
							pastWall = (dx < 0 && p.wallWest) || (dx > 0 && p.wallEast);
							break;
						}
				if (pastWater || pastWall)
					futileInARow = prm.futileAfter;
				if (futileInARow >= prm.futileAfter) {
					futile.push_back({current.category, current.decision, p.x, p.y, p.tick + prm.futileTicks});
					futileInARow = 0;
					MIND_LOG("[homeostat] creature {} t{}: {}@{} gets nowhere from {:.0f},{:.0f}{}; not tried here for a while\n", p.creatureId, p.tick,
						actionName(current.decision), current.category, p.x, p.y, pastWater ? " (it lies past water)" : pastWall ? " (a wall is in the way)" : "");
				}
			} else
				futileInARow = 0;
		}

		// an object that keeps doing nothing: notice another of its kind
		// (not for steps toward a destination, such as pressing a lift's call
		// button: their benefit comes later, from the ride)
		if (current.category >= 0 && episodeAgent && !current.chain && !current.food && !current.forage && !current.scent) {
			bool moved = std::fabs(p.y - startY) > prm.minRide || std::fabs(dxTo(p, startX)) > 300.0f;
			if (reward < prm.passOverReward && !moved) {
				uselessInARow = (episodeAgent == lastUselessAgent) ? uselessInARow + 1 : 1;
				lastUselessAgent = episodeAgent;
				if (uselessInARow >= prm.passOverAfter) {
					pendingPassOver = episodeAgent;
					if (current.escape) {
						triedDevices.erase(std::remove_if(triedDevices.begin(), triedDevices.end(), [&](auto& t) { return !t.first || t.first == episodeAgent || p.tick >= t.second + prm.triedFor; }), triedDevices.end());
						triedDevices.push_back({episodeAgent, p.tick});
					}
					uselessInARow = 0;
				}
			} else
				uselessInARow = 0;
		}

		// Learn what the action did beyond the passage of time: subtract the
		// baseline drift expected over this many ticks, then update the
		// baseline itself.
		int ticks = std::max(episodeTicks, 1);
		std::array<float, NUM_DRIVES> effect{};
		for (int i = 0; i < NUM_DRIVES; i++) {
			// (the passage of time cannot take a drive past its limits)
			float passiveChange = std::clamp(startDrives[i] + drift[i] * ticks, 0.0f, 1.0f) - startDrives[i];
			effect[i] = change[i] - passiveChange;
			drift[i] += prm.driftRate * (change[i] / ticks - drift[i]);
		}

		float blockedMove = prm.blockedMove * (d[TIRED] >= prm.tiredWalk ? prm.tiredBlockedShare : 1.0f);
		bool steppedNowhere = false;
		if ((current.decision == 10 || current.decision == 11) && current.category < 0 && !gaitWalk) {
			bool west = current.decision == 10;
			bool open = !(west ? p.wallWest : p.wallEast) && !(west ? p.waterWest : p.waterEast) && (west ? p.dropWest : p.dropEast) <= 0.0f;
			if (std::fabs(dxTo(p, startX)) < blockedMove && open && !p.inWater && !p.riding) {
				steppedNowhere = true;
				if (++stepFails >= 1) { // (once is enough: every creature's gait walk works)
					gaitWalk = true;
					blocked[0] = blocked[1] = Blocked{};
					MIND_LOG("[homeostat] creature {} t{}: stepping gets it nowhere with the way open; it walks by gait from now on\n", p.creatureId, p.tick);
				}
			} else if (std::fabs(dxTo(p, startX)) >= blockedMove)
				stepFails = 0;
		}
		// (any walk that got nowhere, plain wandering too; not one cut off
		// before it could: in a crowd, pokes and hits ended walks within
		// 2-6 ticks, and each marked its way blocked, so hungry creatures in
		// the crowd at room 14's east wall had both ways marked; 2026-11-16)
		static const bool noShortWalks = devenv("OPENC2E_NO_SHORT_WALK_CHECK") != nullptr; // (to compare)
		if ((current.decision == 10 || current.decision == 11) && current.category < 0 && !p.riding &&
			std::fabs(dxTo(p, startX)) < blockedMove && !(steppedNowhere && gaitWalk) &&
			(noShortWalks || episodeTicks >= prm.nowhereMinTicks)) {
			noteBlocked(p, current.decision);
			if (current.place == "explore" && exploreTarget != -1)
				exploreBlockedUntil[exploreTarget] = p.tick + prm.blockedTicks * 8;
			if (current.route)
				for (auto& e : placeMap[cellOf(p.x, p.y)])
					if (e.dir == current.decision)
						e.fails++;
			MIND_LOG("[homeostat] creature {} t{}: the way {} is blocked at x {:.0f}\n", p.creatureId, p.tick,
				current.decision == 10 ? "west" : "east", p.x);
		}

		if (current.category < 0 && current.decision == prm.sleepDecision) {
			// the place's warmth is not something sleeping does (see badSleepNear)
			for (int i : {COLD, HOT})
				if (!feltAny[i])
					effect[i] = 0.0f;
		}
		if (current.seekCategory < 0 && !current.chain && !sleepRefused) {
			Expectation& e = expectation(current.category, current.decision);
			// an innate prior counts as remembered experience: learning is slow
			// while it outweighs real experience and speeds up as that grows
			float rate = prm.learningRate * dazedLearning() * (e.count + 1.0f) / (e.count + 1.0f + e.prior);
			// its temperament (Temperament.h, LearningChannel): what it learns
			// from its own doing, its first tries at this kind of thing (the
			// boost fading over the first few), relearning what it knows well,
			// and what hitting gets it
			const bool fight = current.decision == prm.hitDecision && !current.who.empty();
			// (together held to the range one channel has, 0.5-2)
			const float byTemperament = std::clamp(prm.ownLearning * std::pow(prm.newThingsLearning, prm.newThingsTries / (prm.newThingsTries + (float)e.count)) *
													   (e.count >= prm.reversalAfter ? prm.reversalLearning : 1.0f) * (fight ? prm.fightLearning : 1.0f),
				0.5f, 2.0f);
			rate *= byTemperament;
			// a danger it expected and did not meet: the fear proved wrong fades
			// at its own rate (Temperament.h, LEARN_FEAR_FADES)
			auto fearFade = [&](int i, float target, float now) {
				return (i == PAIN || i == INJURY || i == FEAR) && now > 0.0f && target < now ? prm.fearFadeLearning : 1.0f;
			};
			// how wrong it was this time, before learning from it
			auto errorOf = [&](const Expectation& x) {
				float err = 0.0f;
				for (int i = 0; i < NUM_DRIVES; i++) {
					float target = feltAny[i] ? std::clamp(startDrives[i] + felt[i], 0.0f, 1.0f) - startDrives[i] : effect[i];
					err += (feltAny[i] ? 1.0f : prm.unfeltLearningShare) * std::fabs(target - x.delta[i]);
				}
				return err;
			};
			e.noteError(errorOf(e));
			// advice being tried (Params::adviceRelief), to the end or until
			// the need changed: the need it was told this eases is watched, so
			// what happened to it is learned in full, felt or not
			const int testedNeed = adviceDone(why) ? advice.need : -1;
			for (int i = 0; i < NUM_DRIVES; i++) {
				if (feltAny[i]) {
					// a drive cannot go below empty or above full
					float target = std::clamp(startDrives[i] + felt[i], 0.0f, 1.0f) - startDrives[i];
					// (a step never past the target, however fast it learns)
					e.delta[i] += std::min(1.0f, rate * prm.driveLearning[i] * (target > e.delta[i] ? prm.worseLearning : prm.betterLearning) * fearFade(i, target, e.delta[i])) *
								  (target - e.delta[i]);
				} else {
					float step = rate * prm.driveLearning[i] * (effect[i] > e.delta[i] ? prm.worseLearning : prm.betterLearning) * fearFade(i, effect[i], e.delta[i]) *
								 (i == testedNeed ? 1.0f : prm.unfeltLearningShare);
					if (i == testedNeed)
						step = std::min(1.0f, step); // (a step never past the target)
					e.delta[i] += step * (effect[i] - e.delta[i]);
				}
			}
			e.count++;
			e.pats += touchPats;
			e.slaps += touchSlaps;
			if (current.category >= 0 || !current.who.empty()) {
				lastDone = {true, p.tick, current.category, current.decision, current.target ? current.who : std::string(), rate, 0, outcomesMade + 1};
			}
			// others in sight see what it got from the thing
			if (current.category >= 0 && !p.self.empty() && !watchingOff()) {
				Demo dm;
				dm.kind = Demo::OUTCOME;
				dm.who = p.self;
				dm.category = current.category;
				dm.decision = current.decision;
				dm.side = current.side;
				dm.x = p.x;
				dm.y = p.y;
				for (int i = 0; i < NUM_DRIVES; i++)
					if (feltAny[i]) {
						dm.felt[i] = true;
						dm.delta[i] = std::clamp(startDrives[i] + felt[i], 0.0f, 1.0f) - startDrives[i];
					}
				demoBoard().post(std::move(dm));
			}
			// and its hive, if it has one, learns it too (Hive.h)
			if (current.category >= 0 && std::any_of(feltAny.begin(), feltAny.end(), [](bool f) { return f; })) {
				MindLesson ls;
				ls.category = current.category;
				ls.decision = current.decision;
				for (int i = 0; i < NUM_DRIVES && i < 17; i++)
					if (feltAny[i]) {
						ls.felt[i] = true;
						ls.change[i] = std::clamp(startDrives[i] + felt[i], 0.0f, 1.0f) - startDrives[i];
					}
				pendingLessons.push_back(ls);
				while (pendingLessons.size() > 4)
					pendingLessons.erase(pendingLessons.begin());
			}
			// and how it goes with the numbers as they were (sideOf)
			if (current.side >= 0 && current.category >= 0) {
				Expectation& sided = sideRecord(current.category, current.decision, current.side);
				const float r = prm.learningRate * dazedLearning() * 1.5f * prm.ownLearning * (fight ? prm.fightLearning : 1.0f); // (as of one individual)
				for (int i = 0; i < NUM_DRIVES; i++) {
					const float target = feltAny[i] ? std::clamp(startDrives[i] + felt[i], 0.0f, 1.0f) - startDrives[i] : effect[i];
					sided.delta[i] += std::min(1.0f, r * (feltAny[i] ? 1.0f : prm.unfeltLearningShare) * prm.driveLearning[i] * (target > sided.delta[i] ? prm.worseLearning : prm.betterLearning) * fearFade(i, target, sided.delta[i])) *
									  (target - sided.delta[i]);
				}
				sided.count++;
				if (fight)
					blow = {p.tick, current.category, current.side, current.who, standersBy};
			}
			// and from the particular creature acted on
			if (!current.who.empty() && current.target) {
				Expectation& own = individuals[current.who][current.decision];
				own.noteError(errorOf(own));
				float r = prm.learningRate * dazedLearning() * 1.5f * prm.ownLearning * (fight ? prm.fightLearning : 1.0f); // a single individual: learned a little faster than a kind
				for (int i = 0; i < NUM_DRIVES; i++) {
					float target = feltAny[i] ? std::clamp(startDrives[i] + felt[i], 0.0f, 1.0f) - startDrives[i] : effect[i];
					float share = feltAny[i] ? 1.0f : prm.unfeltLearningShare;
					own.delta[i] += r * share * prm.driveLearning[i] * (target > own.delta[i] ? prm.worseLearning : prm.betterLearning) * fearFade(i, target, own.delta[i]) *
									(target - own.delta[i]);
				}
				lastDone.ownRate = r;
				own.count++;
				own.pats += touchPats;
				own.slaps += touchSlaps;
			}
		}

		// advice taken up: did the need it answered ease? (what its trust in
		// the hand follows; the expectation itself was corrected above)
		// (cut short before it did anything to that need: not judged, and
		// it may take it up again while the advice is fresh)
		const bool tried = adviceDone(why);
		if (advice.followed && !tried)
			advice.followed = false;
		else if (tried) {
			const int need = advice.need;
			const float eased = feltAny[need] ? -felt[need] : -change[need];
			// what the advice added and doing did not bear out is taken back
			// (at most to expecting nothing of it); borne out, it stays
			Expectation& e = expectation(current.category, current.decision);
			auto pv = provisional.find(((current.category + 1) * 64 + current.decision) * NUM_DRIVES + need);
			if (pv != provisional.end()) {
				if (eased <= 0.02f && e.delta[need] < 0.0f)
					e.delta[need] += std::min(-pv->second, -e.delta[need]);
				provisional.erase(pv);
			}
			adviceTried++;
			if (eased > 0.02f) {
				adviceGood++;
				pendingHappened.push_back("sound_advice");
				// it says so, and listening was worth it
				if ((int)p.stage >= 1) {
					// (what eased it: the thing's word, or the action's when
					// it was done to nothing)
					const int what = advice.category >= 0 && advice.category < 40 ? Language::wordOfKind(advice.category) : wordOf(advice.decision);
					ackSay = need == HUNGER ? std::string("yum") : fmt::format("eased:{}:{}", need, what);
					ackUntil = p.tick + (unsigned int)prm.ackTicks;
				}
				const int verb = wordOf(advice.decision);
				for (auto& n : nudges)
					if (std::find(n.verbs.begin(), n.verbs.end(), verb) != n.verbs.end()) {
						n.approvalSum += prm.listenPraise;
						if (adviceWatched())
							fmt::print("[homeostat] creature {} t{}: ADVICE praise for listening: {} now {:+.2f}\n", p.creatureId, p.tick, actionName(n.decision), n.effect());
					}
			}
			if (adviceWatched())
				fmt::print("[homeostat] creature {} t{}: ADVICE {} {} ({:+.3f}); expects {} {:+.3f} now; {} of {} advice eased\n", p.creatureId, p.tick,
					eased > 0.02f ? "eased" : "did not ease", DRIVE_NAMES[need], -eased, DRIVE_NAMES[need], e.delta[need], adviceGood, adviceTried);
			advice = Advice();
		}

		// Mood follows how much better or worse this went than just letting
		// time pass (reward relative to the drift baseline).
		std::array<float, NUM_DRIVES> passive{};
		for (int i = 0; i < NUM_DRIVES; i++)
			passive[i] = std::clamp(startDrives[i] + (change[i] - effect[i]), 0.0f, 1.0f);
		float advantage = overallDrive(passive) - D;
		mood += prm.moodRate * (advantage - mood);

		valence += prm.valenceRate * (reward - valence);
		// a far better (or worse) result than expected: a moment of surprise
		// (a pleasant one only: a disappointment drawn as pain read as hurt)
		if (current.category >= 0 && current.seekCategory < 0 && !current.chain && reward - expectedReward > prm.surpriseReward) {
			surprisedUntil = p.tick + prm.surprisedTicks; // (and looks it: chooseFace)
			pendingThought = {"bang", fmt::format("cat:{}", current.category)};
			pendingThoughtKey = fmt::format("surprise:{}:{}", current.category, p.tick);
		}
		// worth remembering (its dreams: Dreams.h): far better or worse than
		// doing nothing, or it hurt
		if (current.seekCategory < 0 && !current.chain) {
			const std::string who = current.who.rfind("away from ", 0) == 0 || current.who.rfind("leaving ", 0) == 0 ? std::string() : current.who;
			const bool hurt = change[PAIN] + change[INJURY] > prm.momentHurt;
			if ((current.category >= 0 || !who.empty()) && (hurt || std::fabs(reward) > prm.momentReward)) {
				MindMoment mm;
				mm.category = current.category;
				mm.decision = current.decision;
				mm.who = who;
				mm.reward = reward;
				for (int i = 0; i < NUM_DRIVES && i < 17; i++)
					mm.change[i] = change[i];
				mm.surprise = reward - expectedReward > prm.surpriseReward;
				mm.hurt = hurt;
				pendingMoments.push_back(mm);
				while (pendingMoments.size() > 8)
					pendingMoments.erase(pendingMoments.begin());
			}
		}

		if (current.category >= 0 && current.category < (int)habituation.size()) {
			if (total < prm.eventfulThreshold)
				habituation[current.category] *= prm.habituationRate;
			else
				habituation[current.category] = 1.0f; // dishabituation
		}

		{
			MindView::Outcome oc;
			oc.tick = p.tick;
			oc.category = current.seekCategory >= 0 ? current.seekCategory : current.category;
			oc.decision = current.decision;
			oc.who = current.who;
			oc.travel = current.seekCategory >= 0;
			oc.ticks = (unsigned int)std::max(episodeTicks, 0);
			oc.why = why;
			oc.reward = reward;
			oc.pats = touchPats;
			oc.slaps = touchSlaps;
			for (int i = 0; i < NUM_DRIVES && i < 17; i++)
				oc.change[i] = change[i];
			outcomeLog.push_back(std::move(oc));
			outcomesMade++;
			while (outcomeLog.size() > 8)
				outcomeLog.pop_front();
		}
		if (!mindLogOn())
			return;
		// the three largest drive changes, for the log
		std::array<int, NUM_DRIVES> idx;
		for (int i = 0; i < NUM_DRIVES; i++)
			idx[i] = i;
		std::sort(idx.begin(), idx.end(), [&](int a, int b) { return std::fabs(change[a]) > std::fabs(change[b]); });
		std::string changes;
		for (int k = 0; k < 3; k++) {
			if (std::fabs(change[idx[k]]) < 0.005f)
				break;
			changes += fmt::format(" {} {:+.2f}", DRIVE_NAMES[idx[k]], change[idx[k]]);
		}
		std::sort(idx.begin(), idx.end(), [&](int a, int b) { return std::fabs(effect[a]) > std::fabs(effect[b]); });
		std::string effects;
		for (int k = 0; k < 3; k++) {
			if (std::fabs(effect[idx[k]]) < 0.005f)
				break;
			effects += fmt::format(" {} {:+.2f}", DRIVE_NAMES[idx[k]], effect[idx[k]]);
		}
		std::string feltText;
		for (int i = 0; i < NUM_DRIVES; i++)
			if (feltAny[i])
				feltText += fmt::format(" {} {:+.2f}", DRIVE_NAMES[i], felt[i]);
		MIND_LOG("[homeostat] creature {} t{}: {}@{} ended ({}, {} ticks): reward {:+.3f}{} | beyond drift:{} | felt:{} | D {:.2f} valence {:+.3f}\n",
			p.creatureId, p.tick, current.seekCategory >= 0 ? fmt::format("seek{}:{}", current.seekCategory, actionName(current.decision)) : actionName(current.decision),
			current.category, why, episodeTicks, reward,
			changes.empty() ? " (no drive change)" : changes, effects.empty() ? " nothing" : effects, feltText.empty() ? " nothing" : feltText, D, valence);
	}

	unsigned int dryWatchTick = 0; // (OPENC2E_WATCH_DRYING, below)
	// an amphibian more than half dry, out of the water, stays awake to get
	// back to it (Drying.h); in the water it sleeps as it likes
	bool dryingAwake(const MindPerception& p) const {
		return p.breathesWater && !p.inWater && p.dryness >= prm.dryingAwake;
	}
	void logChoice(const MindPerception& p, const Candidate& choice, const std::vector<Candidate>& candidates, float D) {
		// developer aid: OPENC2E_WATCH_CANDS (1, or a creature id) prints every
		// candidate of each choice, with the walls and blocked ways sensed
		// (OPENC2E_WATCH_DRYING: an amphibian over half dry, its three best
		// choices and the urge it went with, every 200 ticks; Drying.h)
		static const bool watchDrying = devenv("OPENC2E_WATCH_DRYING") != nullptr;
		if (watchDrying && p.breathesWater && p.dryness > 0.5f && p.tick >= dryWatchTick + 200) {
			dryWatchTick = p.tick;
			std::vector<Candidate> best = candidates;
			std::sort(best.begin(), best.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
			std::string top;
			for (size_t i = 0; i < best.size() && i < 3; i++)
				top += fmt::format(" {}{}{}@{}={:+.3f}", best[i].urge.empty() ? "" : best[i].urge + ":", best[i].place.empty() ? "" : "place:" + best[i].place + ":", actionName(best[i].decision), best[i].category, best[i].score);
			std::string water = "none";
			for (auto& u : p.scentUrges)
				if (u.scent == prm.dryingScent)
					water = fmt::format("here {:.2f} W {:.2f} E {:.2f} U {:.2f} D {:.2f}", u.here, u.west, u.east, u.up, u.down);
			fmt::print("[drying] creature {} t{} dry {:.2f} at {:.0f},{:.0f}: chose {}{}{} | top{} | water {} | to {:.0f},{:.0f}\n", p.creatureId, p.tick, p.dryness, p.x, p.y,
				choice.urge.empty() ? "" : choice.urge + ":", choice.place.empty() ? "" : "place:" + choice.place + ":", actionName(choice.decision), top, water, p.waterX, p.waterY);
		}
		static const char* watchCands = devenv("OPENC2E_WATCH_CANDS");
		const bool watch = watchCands && (std::string(watchCands) == "1" || std::to_string(p.creatureId) == watchCands);
		if (!mindLogOn() && !watch)
			return;
		std::vector<Candidate> cands = candidates;
		std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
		std::string top;
		for (size_t i = 0; i < cands.size() && i < 3; i++)
			top += fmt::format(" {}@{} {:+.3f}", actionName(cands[i].decision), cands[i].category, cands[i].score);
		std::string needs;
		for (int i = 0; i < NUM_DRIVES; i++)
			if (p.drives[i] >= 64)
				needs += fmt::format(" {} {}", DRIVE_NAMES[i], (int)p.drives[i]);
		MIND_LOG("[homeostat] creature {} t{}: chose {}@{} (want {:+.3f} novelty {:+.3f}) | top:{} | needs:{} | D {:.2f} | smell {:.2f} W {:.2f} E {:.2f} U {:.2f} D {:.2f} | at {:.0f},{:.0f} | restless {:.2f} | hunger felt {:.2f} body {:.2f} | food map {}{}\n",
			p.creatureId, p.tick, !choice.place.empty() ? fmt::format("place:{}:{}", choice.place, actionName(choice.decision)) : !choice.urge.empty() ? fmt::format("{}:{}", choice.urge, actionName(choice.decision)) : choice.route ? fmt::format("route:{}", actionName(choice.decision)) : choice.boatCall ? fmt::format("callboat:{}", actionName(choice.decision)) : choice.escape ? fmt::format("escape:{}", actionName(choice.decision)) : choice.food ? fmt::format("food:{}", actionName(choice.decision)) : choice.forage ? fmt::format("forage:{}", actionName(choice.decision)) : choice.scent ? fmt::format("scent:{}", actionName(choice.decision)) : choice.seekCategory >= 0 ? fmt::format("seek{}:{}", choice.seekCategory, actionName(choice.decision)) : actionName(choice.decision),
			choice.who.empty() ? fmt::format("{}", choice.category) : fmt::format("{}:{}", choice.category, choice.who), choice.want, choice.novelty,
			top, needs.empty() ? " none high" : needs, D, p.scentHere, p.scentWest, p.scentEast, p.scentUp, p.scentDown, p.x, p.y, std::clamp(hungryTicks / prm.restlessRamp, 0.0f, 1.0f), lastFeltHunger, bodyHunger,
			[&] { std::string m; for (auto& fp : foodPlaces) m += fmt::format(" {:.0f},{:.0f}x{:.2f}", fp.x, fp.y, fp.confidence); return m.empty() ? std::string(" none") : m; }(), choice.side >= 0 ? fmt::format(" | {}", sideName(choice.side)) : std::string());
		if (watch) {
			std::string all;
			for (auto& c : cands)
				all += fmt::format(" {}{}{}{}{}@{}={:+.3f}", c.scent ? "scent:" : "", c.forage ? "forage:" : "", c.route ? "route:" : "", c.escape ? "escape:" : "",
					actionName(c.decision), c.category, c.score);
			fmt::print("[homeostat] creature {} t{}: candidates{} | wall{}{} blocked{}{} | drop W {:.0f} E {:.0f}\n", p.creatureId, p.tick, all,
				p.wallWest ? " W" : "", p.wallEast ? " E" : "", isBlocked(p, 10) ? " W" : "", isBlocked(p, 11) ? " E" : "", p.dropWest, p.dropEast);
		}
	}
};

} // namespace

std::unique_ptr<CreatureMind> createHomeostatMind() {
	return std::make_unique<HomeostatMind>();
}
