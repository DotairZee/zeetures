/*
 *  oldCreature.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sat May 15 2010.
 *  Copyright (c) 2004-2010 Alyssa Milburn. All rights reserved.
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

#ifndef __OLDCREATURE_H
#define __OLDCREATURE_H

#include "creatures/CoatEffects.h"
#include "creatures/Inbreeding.h"
#include "BrainOrgan.h"
#include "Creature.h"
#include "CreatureMind.h"
#include "Dreams.h"
#include "KinSenses.h"
#include "LanguageMemory.h"

#include <cstdint>
#include "Reasons.h"
#include "Relationships.h"
#include "Temperament.h"
#include "MindGenes.h"
#include "FlightWeather.h"
#include "SwimPhysics.h"

#include <array>
#include <cassert>
#include <map>
#include <map>
#include <memory>

// c1/c2

// where a run of flights began, and where the last landed (floors)
struct FlyHome {
	bool set = false;
	float x = 0, y = 0, landX = 0, landY = 0;
};

class oldCreature : public Creature {
  protected:
	std::vector<std::pair<AgentRef, unsigned int>> passedover; // objects to notice last, until the tick given (see MindOutput::passOver)

  protected:
	// biochemistry
	unsigned char chemicals[256];
	unsigned int fallSeenTick = 0; // the latest fall of its own told to the mind

	class oldBrain* brain;

	unsigned int biochemticks;
	bioHalfLivesGene* halflives;

	// loci
	unsigned char floatingloci[8];
	unsigned char muscleenergy;
	unsigned char lifestageloci[7];
	unsigned char fertile, receptive, pregnant;
	// pregnancy starting (announced and logged); not on the first tick, when
	// a creature restored from a save may already be pregnant
	bool pregnancywatched = false, waspregnant = false;
	unsigned int keepcheck = 0; // ticks to the next out-of-the-ground check
	// where its middle stood (map x) the last time the check found it in the
	// world, and when: a creature rescued from a pocket goes back to that side
	float lastWorldMidX = 0;
	unsigned int lastWorldTick = 0;
	bool haveLastWorld = false;
	void keepInRoomSystem();
	unsigned int lastbaby = 0; // the baby's genome name (as BABY holds it) while pregnant: the egg's, once laid
	void watchPregnancy();
	unsigned char dead;
	unsigned char involaction[8];
	unsigned int involactionlatency[8];
	float involactionCredit[8] = {}; // graded reflexes: latency owed (CreatureAI.cpp)

	void addGene(gene*);
	void tickBrain();
	virtual void tickBiochemistry();

	// pluggable mind (--mind); null means the original oldBrain path
	std::unique_ptr<CreatureMind> mind;
	std::vector<StimulusEvent> pendingstimuli;
	bool mindborn = false, minddied = false;
	std::vector<MindAction> mindactions; // built on the first mind tick
	void buildMindActions();
	void tickMind();
	bool wasriding = false;
	MindPerception buildPerception();
	// what it sees of the things it has noticed (and the other creatures
	// about); reads the world and changes nothing in it
	void seeAround(MindPerception& p, const std::vector<AgentRef>& chosenagents, bool thingsOnly = false);
	void notifyMindOfDeath();
	void tickBody(); // a dead creature's body (see Creature.cpp)
	unsigned int deadTicks = 0;
	void applyStimulusChemistry(StimulusEvent& s);

	oldCreature(std::shared_ptr<genomeFile> g, bool is_female, unsigned char _variant, CreatureAgent* a);

	void processGenes();

	AgentRef selectRepresentativeAgent(int type, const std::vector<AgentRef>& possibles);

  public:
	// one thing, as it would see it if it were what it had noticed of its
	// kind; false if it is out of sight (Quirks.h)
	bool seeOne(Agent* a, SeenAgent& s);
	// a look about made ahead of the tick it is for (LookAhead.h)
	struct Near {
		bool mate = false, otherSex = false, kin[3] = {false, false, false};
	};
	Near whoIsNear();
	struct Look {
		bool ready = false, used = false, nearReady = false;
		bool acting = false; // was in the middle of an action when it looked
		unsigned int tick = 0, nearTick = 0;
		Near nearby;
		float sight = 1.0f;
		AgentRef attention; // what it attended to when it looked
		std::vector<AgentRef> chosen;
		std::vector<SeenAgent> visible;
	} look;
	bool looksNextTick();
	void lookInto(Look& l);
	bool useLook();

	// TODO: inline?
	unsigned int calculateTickMask(unsigned char);
	unsigned int calculateMultiplier(unsigned char);

	void addChemical(unsigned char id, unsigned char val);
	void subChemical(unsigned char id, unsigned char val);
	// Antibody (chemicals 240-247) put into the body from outside since
	// Disease last looked: an injection, a kit, a script, an object's
	// stimulus; not what its own organs make (bodyAtWork is set while they
	// work: c2Organ::tick). Disease (Disease.cpp) takes it each step as
	// "given" antibody, which fades faster and teaches the immune system
	// nothing (owner, 2026-12-13, Caitlin's question).
	unsigned short antibodyGiven[8] = {};
	static int bodyAtWork;
	unsigned char getChemical(unsigned char id) { return chemicals[id]; }
	void setChemicalLevel(unsigned char id, unsigned char v) { chemicals[id] = v; } // world loading
	virtual float breathLeft() const { return 1.0f; } // 1 = full breath, 0 = none left (under water)
	virtual bool mouthUnder() const { return false; } // its mouth is under water, whatever it breathes
	// It said a line this long there (idea from late, 2026-12-31): that costs
	// breath, if it was holding it, and the mind learns from what it cost
	// (HomeostatMind: holdTongue)
	virtual void spokeUnder(size_t /*letters*/) {}
	// under water, holding its breath, it has learned to keep its mouth shut,
	// and does so this time
	bool holdsTongue();
	virtual bool breathesWater() { return false; } // can breathe under water (C2: see c2Creature)
	virtual bool breathesAir() { return true; } // can breathe out of it
	// a genome that breathes only water (an adult MerNorn) gets a land form:
	// legs and air on land (c2Creature::hasLandForm, SkeletalCreature::landLegsTick)
	virtual bool hasLandForm() { return false; }
	bool breathesOnlyWater() { return breathesWater() && !breathesAir(); }
	// C2: out of energy for a while, the creature falls unconscious (see
	// c2Creature::updateConsciousness): it lies still and does not think
	bool unconscious = false;
	bool isUnconscious() const { return unconscious; }
	bool mateInSight = false; // the sight cell for a possible mate (feedSensoryCells)
	// family close by (KinSenses.h; feedSensoryCells): a sibling, a parent,
	// a child; for the young, one of its genus and the other sex close by,
	// and IT (what it attends to) of its genus and the other sex
	bool kinNear[3] = {false, false, false};
	bool otherSexNear = false, itOtherSex = false;
	// genome drives beyond C2's 17 that keep it near its young (KinSenses.h;
	// read from its instincts as they switch on, so not saved)
	std::vector<KinSenses::DriveBond> driveBonds;
	bool keepNearYoung(std::string& who, float& x, float& y, bool& seen, float& weight);
	virtual void setUnconscious(bool u) { unconscious = u; } // UNCS (CAOS); c2Creature faints or brings round
	virtual std::vector<float> getOrganState() { return {}; }
	virtual void setOrganState(const std::vector<float>&) {}

	// TODO: is it really worth having drives outside oldCreature?
	virtual unsigned char getDrive(unsigned int id) = 0;
	float holdTongue = 0; // how surely it keeps quiet when holding its breath, 0-1 (MindOutput)
	float spokenAway = 0; // breath talked away under water since the mind last looked (MindPerception)
	bool resistsleep = false; // the mind fights off the falling-asleep reflex (MindOutput)
	bool sleepseen = false; // (OPENC2E_WATCH_SLEEP)
	unsigned int strayAsleepTicks = 0; // asleep with no sleep script running (CreatureAI.cpp)
	unsigned int sleepseenat = 0;

	void handleStimulus(unsigned int id);
	void handleStimulus(const StimulusEvent& s);
	// the hand said "yes" (good) or "no" to it: a pat or slap's chemicals at
	// half strength, without the touch (CreatureSpeech answerHand)
	void hearPraise(bool good);
	float pendingPraise = 0; // for the mind's next tick (MindPerception::wordPraise)
	CreatureMind* getMind() { return mind.get(); }
	// reproductive loci, 0-255 (Breeder's Kit)
	unsigned char getFertile() const { return fertile; }
	unsigned char getReceptive() const { return receptive; }
	unsigned char getPregnant() const { return pregnant; }
	// C2: the reproductive switches (fertile, receptive) sum the signed
	// outputs of all their receptors each biochemistry tick, then clip; see
	// c2Organ::processReceptor
	int reproSum[2] = {0, 0};
	bool reproSet[2] = {false, false};
	unsigned char* reproLocus(int i) { return i == 0 ? &fertile : &receptive; }
	// conception (MATE) and a restored pregnancy set it; laying the egg clears it
	void setPregnant(unsigned char p) { pregnant = p; }
	void feedSensoryCells(); // C2 under a mind: see CreatureAI.cpp
	// C2 under a mind: the replaced brain's cells the genome's emitters read
	// (senses, drives, decision), set from what the creature perceives and
	// does; see CreatureAI.cpp
	void updateBrainCells(struct MindPerception& p);
	std::array<float, 32> senseFromStimuli{}; // sense cells lit by stimuli, fading
	AgentRef lastIt;
	float lastItDistance = -1;
	unsigned int lastWallBumps = 0;
	bool brainCellsStarted = false;
	int rewardChem = -1, punishChem = -1; // read from the genome on first use
	// its genome's brain add-ons (BrainProfiles.h), read at birth
	std::vector<std::pair<std::string, float>> brainSettings;
	bool brainProfileRead = false;
	void tickInvoluntaryActions(); // under a mind: see CreatureAI.cpp
	void sayNeed(); // SAYN: see CreatureAI.cpp
	// words heard and learned: for each word of the game's word list
	// (engine.wordlist), how familiar it is, 0-255 (known at WORD_KNOWN); see
	// CreatureSpeech.h. Empty until the first word is heard.
	std::vector<unsigned char> vocab;
	// a teaching machine's hearings that moved on a word it did not know yet,
	// since the mind last looked, and the machine's category (the mind's
	// curiosity about words still to learn there: MindPerception; not saved)
	int machineWordHearings = 0, machineWordCategory = -1;
	// and, under the experimental language system (Language.h), what else it
	// remembers of each word: how settled, its guessed meaning, when heard
	LanguageMemory lang;
	// its day, replayed in its sleep (Dreams.h), saved with it
	Dreams::State dreams;
	// Names of its own for kinds of thing, outside the game's word list
	// ("mummy" for the hand): for each word, how familiar it is as the name
	// of each category (0-255, known at WORD_KNOWN); learned from the hand
	// (answerHand) and from other creatures (hearOwnNames), saved with it
	std::map<std::string, std::map<int, int>> ownNames;
	// and, under the experimental language system, names for particular
	// types of thing (Language.h, "names for particular things": "cheese",
	// "mushroom"), by word: how familiar it is as the name of each type (the
	// type as Language::typeOf gives it), 0-255, known at WORD_KNOWN
	std::map<std::string, std::map<unsigned int, int>> itemNames;
	unsigned int namingType = 0; // the type the hand was last teaching a name for, 0 none
	std::string namingWord; // the last name the hand was teaching it
	int namingCategory = -1; // and for what
	unsigned int namingTick = 0, touchedTick = 0; // when, and when the hand last touched it
	std::string replyName; // a name it will say back (else replyWord)
	// what the hand last said to it (answerHand, CreatureSpeech.cpp): the
	// verb (0-13) and the thing (a category) it knows the words for, -1 none
	struct Spoken {
		int verb = -1, noun = -1;
		// the word it was said by ("norn"), which it may take to mean some
		// other kind of thing (noun: a flower), for the Mind Kit
		std::string nounWord;
		bool nounListed = false; // (one of the game's words, not a name of the player's own)
		bool named = false; // by its name
		unsigned int tick = 0; // world ticks (0: never)
		int answers = -1; // "then ...": the need it had just spoken of, which the line answers (-1: no answer)
	} spoken;
	// the need it last spoke of (the mind's need remark, SAYN, or its answer
	// to "why"), and when (world ticks; 0 never): the hand's "then ..." soon
	// after answers it (CreatureSpeech answerHand). Not saved: an answer
	// comes within seconds.
	int remarkNeed = -1;
	unsigned int remarkTick = 0;
	void noteNeedRemark(int need);
	// something it was called to look at, or has just been touched by: a
	// category, and when
	int calledCategory = -1;
	unsigned int calledTick = 0;
	// (toLookAtIt: told to look at the hand itself, "look" or "look hand",
	// so what it was looking at before is not kept)
	void callTo(int category, bool toLookAtIt = false);
	bool canSee(const AgentRef& a) { return agentInSight(a); }
	// what it was looking at when the hand called it round without being
	// told to look at the hand (calling it by name, or a baby
	// turning to the voice), and when (refreshed while it keeps looking at
	// the hand): a word the hand types then is about that thing, not the hand
	// (Language::heard; a playtester, 2026-12-03: babies taught "food" took
	// it for the hand, as each typing turned them to look at it). Not saved.
	AgentRef beforeHand;
	unsigned int beforeHandTick = 0;
	// the very thing the hand's "look" turned it to (of calledCategory; the
	// call's time is calledTick), or none
	AgentRef lookAt;
	// told to look at the hand itself ("look" with nothing by the hand, or
	// "look hand"): held as a "look" at a thing is (owner, 2026-12-09, from
	// Caitlin: until then the hand got a call's few seconds, "they look at
	// you for like a second then immediately look at something else")
	bool lookAtHandCalled = false;
	// Learning a lift ride by watching (owner, 2026-12-09: "let's make it so
	// creatures learn by watching another ride the elevator"): its own ride
	// on a lift, from where, by what action, and who on that floor saw it
	// set off (they learn it when it is let off on another floor); and the
	// rides it has seen others take, for its next mind tick. Not saved.
	struct RideWatch {
		bool on = false;
		float x = 0, y = 0;
		int decision = -1;
		std::vector<AgentRef> watchers;
	} rideWatch;
	std::vector<SeenRide> seenRides;
	void watchRide();
	// a swim across deep water, as others see it (watchSwim): where it was
	// last on dry land, and who saw it go in from there (they learn the
	// crossing when it climbs out far enough along). Not saved.
	struct SwimWatch {
		bool on = false, from = false;
		float dryX = 0, dryY = 0, fromX = 0, fromY = 0;
		unsigned int dryTick = 0;
		std::vector<AgentRef> watchers;
	} swimWatch;
	std::vector<SeenSwim> seenSwims;
	void watchSwim();
	// waved at (creatures/HandWave.h): the hand has been waved by its head
	// for a while, so its attention is on the hand, over everything else
	// (its head turned to it: SkeletalCreature::lookAtHand), until it is
	// told to "look" at something else, or the hand or it goes out of
	// earshot, or it sleeps;
	// and when the waving near it began and was last seen (HandWave::nowMs,
	// 0 none). Not saved.
	bool wavedAt = false;
	uint64_t waveSince = 0, waveLast = 0;
	void updateWave();
	void endWave(const char* why);
	// waved at: what its attention is held on, the thing the hand holds if
	// it holds one (not this creature), else the hand; and its category
	Agent* waveFocus() const;
	int waveCategory() const;
	const Agent* eyesOn = nullptr; // (developer aid, compared only: what it was looking at when last printed)
	AgentRef calledThing; // the thing the hand last asked it to look at ("look"), to name it in its reply
	int replyWord = -1; // what it will say back (-1: something of its own)
	// or the hand asked it a question it knows the word for: 1 "what" (it
	// says what it is doing), 2 "why" (the need behind it); or 3, told to
	// "look" (it names what it looks at); 4, it understood none of it; or 5,
	// asked how strongly it feels replyNeed ("sleepy?"); or 6, "look what"
	// (and with 2, the feeling asked about: "why sad", Reasons.h)
	// (it says what it is looking at); 0 none
	int replyQuestion = 0;
	int replyNeed = -1;
	// what last raised each of its needs (Reasons.h). Not saved.
	std::array<Reasons::Cause, Reasons::NEEDS> causes{};
	unsigned int replyAt = 0; // and when (0: nothing)
	// what it feels about each creature it has met, by moniker
	// (creatures/Relationships.h); saved with the world
	std::map<std::string, Bond> bonds;
	Bond handBond; // and about the hand (Relationships::handTouched)
	// a friend nearby was just hurt by this creature (Relationships::felt):
	// the mind may stand up for it until defendUntil (world ticks)
	AgentRef defendFrom;
	unsigned int defendUntil = 0;
	std::string defendFor;
	float defendWeight = 0; // (0 a friend; a rule's weight: phase 5's serve and defend)
	// a friend nearby has just hit this creature: it may join in
	AgentRef joinAgainst;
	unsigned int joinUntil = 0;
	std::string joinWith;
	// the owner's fertility setting for it (Breeder's Kit, owner 2026-11-14):
	// -1 the world's (Hatchery), 0 fertile, 1 infertile; saved
	int fertilityOverride = -1;
	// after mating (with or without an egg), desire rests: its Sex drive
	// (chemical 13) is held at or under 32 until this world tick (Breeding.cpp
	// matedNow; not saved, a short spell)
	unsigned int satedUntil = 0;
	unsigned int crossKissGiven = 0; // Kinds::crossKissInstinct, a bit for each genus gene given (this session)
	bool kindsKissGiven = false; // Kinds::kissInstinct handed to the mind (this session; the mind keeps it)
	// its own pace of ageing (owner, 2026-11-20): the Life chemical (76)
	// decays as if its half-life were this many times the genome's, so its
	// lifespan is about this many times its genome's. Drawn at hatching,
	// 0.9-1.1, most near 1, so creatures of one genome (all the world's
	// ettins; a hatching boom's norns) do not all die at one age; saved
	float lifespanScale = 1.0f;
	// what its hidden weaknesses and its line's inbreeding do to it
	// (Inbreeding.h; read again now and then: c2Creature::updateConsciousness)
	Inbreeding::Effects inborn;
	// what its coat does to it where it is now (CoatEffects.h, each second;
	// others' looks read it while they look about)
	CoatEffects::Body coat;
	// its kind's ways, as strong as its genes make them (Nature.h, which
	// reads them again now and then: waysRead is the tick after, 0 never)
	std::array<float, 32> ways{};
	unsigned int waysRead = 0;
	// how warm it likes it (Warmth.h), read again now and then as they are
	float warmth = 0;
	unsigned int warmthRead = 0;
	// its quirks (Quirks.h): how strongly each shows, 0-255, and which do;
	// read again now and then (quirksRead is the tick after, 0 never); and
	// what it is at because of them
	std::array<uint8_t, 100> quirks{};
	std::vector<uint8_t> quirksShown;
	unsigned int quirksRead = 0;
	std::shared_ptr<void> quirkLife;
	float lifeDecayDue = 0.0f; // (decay steps owed, between ticks)
	// world saving: the half-lives' clock (tickBiochemistry), kept so a
	// reload goes on where it was. Restarted at 0, every slowly fading
	// chemical took a step on the first tick after each load, the Life
	// chemical (76) too: each load aged every creature a little, and a
	// baby near its threshold grew into a child at once (2026-12-05).
	unsigned int getBiochemTicks() const { return biochemticks; }
	void restoreBiochemClock(unsigned int t, float lifeDue) {
		biochemticks = t;
		lifeDecayDue = lifeDue;
	}
	// inborn temperament, drawn at hatching (creatures/Temperament.h); saved
	Temperament temperament;
	// the one it was born with, and how life has shifted it while young
	// (Temperament.h, TemperamentDrift); temperament is the two together
	Temperament temperamentBorn;
	TemperamentDrift temperamentDrift;
	// the part its own C2 genes give (GenomeTraits.h), read from its genome
	// when it is made; temperament = born + drift + this, within +-2
	std::array<float, NUM_TRAITS> geneShift{};
	// the mind's own heritable settings (MindGenes.h); saved
	MindGenes mindGenes;
	// how well it swims, learned (SwimPhysics.h, Swimming.cpp); saved
	SwimPhysics::Skill swimSkill;
	// flight (Flying.cpp): how well it flies, learned (0-1), the strength it
	// has left for it (0-1), its flights, and the way home from where it
	// flew to, should flight be turned off; saved
	float flySkill = 0.0f, flyEnergy = 1.0f;
	unsigned int flights = 0;
	FlyHome flyHome;
	FlightWeather::Feelings flyWeather{}; // how flying in each kind of weather has gone; saved
	// where its mind would have it fly (MindOutput::flyX), and why
	bool mindFly = false;
	std::vector<SeenFlight> seenFlights;
	float mindFlyX = 0, mindFlyY = 0;
	// Amphibians dry out (Drying.h): how dry it is (0 wet .. 1 dried out),
	// and, fainted from it, how long it has lain dried out (saved)
	float dryness = 0.0f;
	unsigned int driedOutTicks = 0;
	bool driedOut = false;
	// its mind will go into deep water now (swimming, phase 4): walking up
	// to something, it steps off the edge into it (SkeletalCreature), and
	// in the water it swims on the way it walks (Swimming.cpp)
	bool mindIntoWater = false;
	float mindSwimTo = -1; // (MindOutput::swimToX)
	bool mindDive = false; // (MindOutput::dive)
	float mindDiveX = 0, mindDiveY = 0;
	bool mindSurface = false; // (MindOutput::surface)
	void refreshTemperament();
	// the part a child takes after (born + drift; the genes' part travels
	// with the genome itself)
	Temperament inheritableTemperament() const;
	std::array<float, NUM_TRAITS> driftLogged{};
	void temperamentExperience(int kind, float size); // CreatureAI.cpp
	// how strongly it fattens in autumn and saves in winter, inherited
	// (Temperament.h, SeasonalRhythm); saved with the world
	float seasonalZ = SeasonalRhythm::roll();
	// times a familiar toy has eased its fear (Comfort.h); saved with the
	// world, for the Owner's Kit
	unsigned int toyComforts = 0;
	// as a baby it came to know a word for the hand (half learned, or
	// more): it heeds what the hand says more, for life (Caitlin,
	// 2026-12-04: imprinting on the hand as on a parent). Saved.
	bool imprintedOnHand = false;
	// winter thrift: a share of biochemistry steps skipped (Biochemistry.cpp)
	float thriftCarry = 0.0f;
	// the brain organ (BrainOrgan.h): ATP owed toward its next whole unit,
	// whether it runs this step (every other one), and how dazed it is
	// (0-255); `brainLoaded` once its saved daze has been looked up
	float brainCarry = 0.0f;
	bool brainTurn = false;
	float brainDaze = 0.0f;
	bool brainLoaded = false;
	BrainOrgan::Life brainLife; // its growth, reserve, damage ... (BrainOrgan.h)
	// how many creatures it is bonded to are within radius (affinity at
	// least minAffinity), up to most; worked out every 20 ticks (company
	// warms in the cold, Creature.cpp)
	int companyNear(float radius, float minAffinity, int most);
	int companyCount = 0;
	unsigned int companyAt = 0;
	int lastNeedSaid = -2;
	unsigned int lastNeedTick = 0;

	oldBrain* getBrain() { return brain; }

	unsigned char* getLocusPointer(bool receptor, unsigned char o, unsigned char t, unsigned char l);

	void setInvolActionLatency(unsigned int id, unsigned int n) {
		if (id < 8) // (a script's own number)
			involactionlatency[id] = n;
	}
};

// c1

struct c1Reaction {
	explicit c1Reaction(bioReactionGene*);
	bioReactionGene* data;
};

struct c1Receptor {
	c1Receptor(bioReceptorGene*, class c1Creature*);
	bioReceptorGene* data;
	unsigned char* locus;
};

struct c1Emitter {
	c1Emitter(bioEmitterGene*, class c1Creature*);
	bioEmitterGene* data;
	unsigned char* locus;
};

class c1Creature : public oldCreature {
  protected:
	std::vector<std::shared_ptr<c1Reaction> > reactions;
	std::vector<c1Receptor> receptors;
	std::vector<c1Emitter> emitters;

	// loci
	unsigned char senses[6];
	unsigned char gaitloci[8];
	unsigned char drives[16];

	// developer aid: OPENC2E_WATCH_CHEM keeps each creature's last 400 ticks
	// of chemistry and organ life force, and prints them once if its ATP
	// collapses (from 180 or more to under 30)
	std::deque<std::vector<unsigned char>> chemHistory;
	std::deque<std::vector<float>> organHistory;
	bool chemDumped = false;
	void watchChemistry();

	void addGene(gene*);
	void tickBiochemistry();
	void processReaction(c1Reaction&);
	void processEmitter(c1Emitter&);
	void processReceptor(c1Receptor&);

  public:
	c1Creature(std::shared_ptr<genomeFile> g, bool is_female, unsigned char _variant, CreatureAgent* a);

	void tick();

	unsigned char getDrive(unsigned int id) {
		assert(id < 16);
		return drives[id];
	}

	unsigned char* getLocusPointer(bool receptor, unsigned char o, unsigned char t, unsigned char l);

	unsigned int getGait();
};

// c2

struct c2Reaction {
	explicit c2Reaction(bioReactionGene*);
	bioReactionGene* data;
	float carry = 0; // fraction of a unit left over (smooth rate curve)
};

struct c2Receptor {
	c2Receptor(bioReceptorGene*, class c2Organ*);
	bioReceptorGene* data;
	bool processed;
	unsigned char lastvalue;
	unsigned char* locus;
	unsigned int* receptors;
};

struct c2Emitter {
	c2Emitter(bioEmitterGene*, class c2Organ*);
	bioEmitterGene* data;
	unsigned char* locus;
};

class c2Organ {
  protected:
	friend struct c2Receptor;
	friend struct c2Emitter;

	class c2Creature* parent;
	organGene* ourGene;

	std::vector<std::shared_ptr<c2Reaction> > reactions;
	std::vector<c2Receptor> receptors;
	std::vector<c2Emitter> emitters;

	// data
	unsigned char energycost, atpdamagecoefficient;

	// variables
	float lifeforce, shorttermlifeforce, longtermlifeforce;
	float zeroenergydamage; // short-term life force lost per activation without enough ATP
	int injuryTenthShown = 10; // (OPENC2E_WATCH_INJURY; 10: never injured)
	// what has harmed it lately, for the Life Story to say why it failed
	// (Caitlin, playtesting, 2026-12-13; owner: "6: a"): the short-term life
	// force lost to each cause, fading by half in about 1,400 activations
	int injuryChem = -1; // this activation's main injury receptor's chemical (harmByChem)
	float injuryChemGives = 0; // and how much it gave

	// locuses
	unsigned char damagerate, repairrate, clockrate, injurytoapply;
	unsigned int clockratereceptors, repairratereceptors, injuryreceptors;

	unsigned int biotick, biochemticks;
	size_t genesprocessed = 0; // genes[] entries already turned into reactions/emitters/receptors

	void processReaction(c2Reaction&);
	void processEmitter(c2Emitter&);
	void processReceptor(c2Receptor&, bool checkchem);

	unsigned char* getLocusPointer(bool receptor, unsigned char o, unsigned char t, unsigned char l, unsigned int** receptors);

  public:
	c2Organ(c2Creature* p, organGene* g);
	void tick();
	organGene* getGene() { return ourGene; }

	void processGenes();

	unsigned char getClockRate() { return clockrate; }
	unsigned char getRepairRate() { return repairrate; }
	unsigned char getDamageRate() { return damagerate; }
	unsigned char getEnergyCost() { return energycost; }
	unsigned char getInjuryToApply() { return injurytoapply; }
	unsigned int getActivations() const { return biochemticks; }
	float getInitialLifeforce() { return lifeforce; }
	float getShortTermLifeforce() { return shorttermlifeforce; }
	float getLongTermLifeforce() { return longtermlifeforce; }
	unsigned char getATPDamageCoefficient() { return atpdamagecoefficient; }

	size_t getReceptorCount() { return receptors.size(); }
	size_t getEmitterCount() { return emitters.size(); }
	const std::vector<c2Emitter>& getEmitters() const { return emitters; }
	size_t getReactionCount() { return reactions.size(); }
	const std::vector<std::shared_ptr<c2Reaction>>& getReactions() const { return reactions; }

	void applyInjury(float);
	// its life force no more than this share of a whole organ's (one born dying: Inbreeding.h)
	void waneTo(float share);
	// what has harmed it most lately: HARM_ENERGY (no energy), HARM_AGE (its
	// life force wearing away), a chemical (an injury receptor's), or
	// HARM_NONE
	static constexpr int HARM_NONE = -3, HARM_ENERGY = -1, HARM_AGE = -2;
	float harmEnergy = 0, harmAge = 0;
	std::map<int, float> harmByChem; // injury, by the chemical of the receptor giving most
	int mainHarm() const {
		int best = HARM_NONE;
		float most = 0;
		if (harmEnergy > most)
			best = HARM_ENERGY, most = harmEnergy;
		if (harmAge > most)
			best = HARM_AGE, most = harmAge;
		for (auto& [chem, lost] : harmByChem)
			if (lost > most)
				best = chem, most = lost;
		return best;
	}
	void restoreLifeforce(float shortterm, float longterm) {
		shorttermlifeforce = shortterm;
		longtermlifeforce = longterm;
	}

	std::vector<gene*> genes;
};

class c2Creature : public oldCreature {
  public:
	// the company about it, as Loneliness feels it (Creature.cpp): friends
	// more, enemies hardly; the crowd sense itself (5) is how it is crowded
	unsigned char companyFelt = 0;
	const unsigned char* crowdSense() const { return &senses[5]; }

  protected:
	// biochemistry
	std::vector<std::shared_ptr<c2Organ> > organs;

	// loci
	unsigned char senses[14];
	int bubbletimer = 0;
	// Breath-holding (owner's choice, 2026-11-08): under water a creature
	// still gets air for breathTicks (80 seconds at C2's 10 ticks a second)
	// before its air runs out; surfacing refills the breath in a few seconds.
	// (It was 5 minutes; the owner, 2026-12-03, wanted drowning in about 3:
	// with the minute and a half its oxygen then lasts, a norn held under
	// falls unconscious about 3 minutes in.)
	unsigned int breathHeld = 0;
	bool mouthInWater = false; // (updateUnderwater)
	static constexpr unsigned int breathTicks = 800;
	// how long it has been under water without a break (c2Creature::tick:
	// its suffocation rises with it)
	unsigned int underwaterTicks = 0; // (constexpr: std::min takes it by reference, and a debug build then needs a definition)
	// What it breathes, read from the air and oxygen emitters its organs
	// have at its age (c2Creature::readBreathing): water, air, or both. Read
	// again as it ages, since a later gene takes over an earlier one's
	// emitter (MerNorns breathe air as babies, both as children, and water
	// only from youth).
	int breathingStage = -1;
	bool genomeWater = false, genomeAir = true;
	void readBreathing();
	bool inbornRead = false; // (inborn)
	unsigned int noEnergyTicks = 0, recoveringTicks = 0; // (updateConsciousness)
	bool kickstartPrimed = false; // (kickstart)
	void updateConsciousness();
	// starving, dehydrated and poisoned, for its life story: told as each
	// begins and ends (watchHealth). Not saved: the first look after a load
	// (or a birth) takes them from its story.
	bool healthWatched = false, starvingNow = false, dehydratedNow = false;
	int poisonNow = 0; // the poison's chemical (0: none)
	void watchHealth();
	// Kinds.h: fertility, longing and carrying for kinds whose genes switch
	// reproduction off; bulbous grendels' night (each biochemistry step)
	void kindsStep();
	int kindsGestation = 0; // steps carrying (not saved: a reload starts it again)
	unsigned int kindsSteps = 0;
	float kindsDesire = 0; // longing for a mate (not saved: it builds again)

  public:
	unsigned char sense(int i) const { return i >= 0 && i < 14 ? senses[i] : 0; } // (developer aids)
	void setUnconscious(bool u) override; // faints now, or brings round (UNCS)
	// kept out cold (the cryo cabinet's strain, Experiments.h): it does not
	// come round while this is called each tick
	void keepOut() {
		unconscious = true;
		recoveringTicks = 0;
	}
	// one step of the cryo cabinet's slow clock (Experiments.h), called every
	// tenth world tick while it is frozen: its age and chemistry (organs,
	// the Life chemical) go on at a tenth of their pace; its mind, senses
	// and the rest wait
	void tickSlowly();

	// Bringing back the newly dead (the Science Kit's Syringe; owner,
	// 2026-11-22: its kick-starting mixtures did nothing). How far it has got:
	// alive; can't (died of old age, or its body is floating away or gone);
	// dead (and may yet come back); primed (its stores are filled: the
	// Metabolism Transplant); revived (by the Defibrillant, once primed).
	enum Kickstart { notDead, tooLate, stillDead, primed, revived };
	Kickstart kickstartState();
	// after a mixture's chemicals were put into a dead body: `energy` and
	// `atp` how much Energy (98) and ATP (99) were in it
	Kickstart kickstart(int energy, int atp);
	// the body alone brought back, out cold, its failed organs a quarter
	// whole (kickstart's revival without its records: lightning, Lightning.h)
	void riseAgain();

  protected:

  public:
	bool breathesWater() override;
	bool breathesAir() override;
	bool hasLandForm() override;
	// its head under water now (the Observation Kit: drowning)
	bool headUnderWater() const { return underwaterTicks > 0; }
	// three quarters of its breath is gone (and it has no use for water)
	bool shortOfBreath() { return !breathesWater() && underwaterTicks > 0 && breathHeld > breathTicks * 3 / 4; }

  protected:
	void updateUnderwater();
	void updateDrying(); // (Drying.h)
	unsigned char gaitloci[16];
	unsigned char drives[17];
	unsigned char mutationchance, mutationdegree;

	// developer aid: OPENC2E_WATCH_CHEM keeps each creature's last 400 ticks
	// of chemistry and organ life force, and prints them once if its ATP
	// collapses (from 180 or more to under 30)
	std::deque<std::vector<unsigned char>> chemHistory;
	std::deque<std::vector<float>> organHistory;
	bool chemDumped = false;
	void watchChemistry();

	void addGene(gene*);
	void tickBiochemistry();
	void processGenes();
	std::shared_ptr<c2Organ> addingorgan; // organ the gene being added follows in the genome
	// the body organ every C2 creature has: chemistry genes before the
	// genome's first organ gene belong to it (made when the first one comes)
	std::unique_ptr<organGene> bodyOrganGene;
	bool organsMade = false; // (all at birth)

  public:
	c2Creature(std::shared_ptr<genomeFile> g, bool is_female, unsigned char _variant, CreatureAgent* a);
	// genes added at its genome's end, from this one on, put to work now
	// (those of its life stage and before: later ones join as it ages); and
	// genes taken out of its genome put out of its body (Collective.h)
	void takeGenes(size_t first);
	void dropGenes(const std::vector<std::unique_ptr<gene>>& gone);

	void tick();

	// the organs, for the Health and Science Kits (read only)
	const std::vector<std::shared_ptr<c2Organ>>& getOrgans() const { return organs; }
	unsigned char getDrive(unsigned int id) {
		assert(id < 17);
		return drives[id];
	}
	bool mouthUnder() const override { return mouthInWater; }
	void spokeUnder(size_t letters) override;
	float breathLeft() const override { return 1.0f - std::min(breathHeld, breathTicks) / (float)breathTicks; }

	unsigned char* getLocusPointer(bool receptor, unsigned char o, unsigned char t, unsigned char l);

	std::vector<float> getOrganState() override {
		std::vector<float> v;
		for (auto& o : organs) {
			v.push_back(o->getShortTermLifeforce());
			v.push_back(o->getLongTermLifeforce());
		}
		return v;
	}
	void setOrganState(const std::vector<float>& v) override {
		for (size_t i = 0; i < organs.size() && 2 * i + 1 < v.size(); i++)
			organs[i]->restoreLifeforce(v[2 * i], v[2 * i + 1]);
	}

	unsigned int getGait();
};

// how many biochemistry steps a C2 chemical takes to fall from one level to
// another at a half-life setting (it fades as in tickBiochemistry; -1: never)
int stepsToFade(int from, int to, unsigned char halflife);

#endif

/* vim: set noet: */
