/*
 *  Nursing.h
 *  openc2e (Zeetures)
 *
 *  Mothers nurse their babies (owner, 2026-12-19). A C2 genome cannot pass
 *  a chemical from one creature to another, so the Kai Norns (Lis Morris's
 *  genome, Wafuru's sprites, 1999) fake a mother's milk inside the baby:
 *  its "parent nearby" sense cell (lobe 5, cell 17) emits Maternal
 *  Pheromone (196), which its body turns into Milk (194). Here the engine
 *  does it for real: milk reaches a baby only while it nurses at a nurser,
 *  and it comes out of the nurser's own body.
 *
 *  Who nurses whom
 *  - Every mother nurses her own baby while it is a baby (from hatching
 *    until it becomes a child), and no other: mothers are not wet nurses.
 *    A mother whose genome uses Oxytocin (it makes a drive's chemical from
 *    it: the Kai Norns' Broodiness) nurses while her Oxytocin lasts, about
 *    twenty minutes, which is about babyhood.
 *  - A father (a male who has fathered young) nurses any baby of his own
 *    kind (genus) whose mother is not around: dead, out of the world
 *    (exported, or frozen in the Cryolab), or none on record (a Hatchery
 *    egg). A baby whose mother is alive and in the world is not wet-nursed,
 *    wherever she is. (Same genus: a norn father nursing a grendel from the
 *    mother machine was seen in the first tests and left out.)
 *  - While they nurse, both stand still (a walk already begun is stopped)
 *    and the baby is kept at their side; pain or fear from 0.6 in either,
 *    sleep, the hand, a lift or a fall ends it.
 *  - Only a Kai-type nurser (one whose genome digests Milk: GenomeDigests.h,
 *    DIGE 194) has what a Kai-type baby needs: such a baby gets real Milk
 *    from a Kai-type nurser only, and from any other comfort but no milk
 *    (Kai babies make no bile, so they cannot digest solid food). Every
 *    other baby gets milk's goodness ready to use from any nurser, as Baby's
 *    Milk gives it (additions/milk-vendor.cos): Glucose, Fatty Acid and
 *    Amino Acid, which need no digesting.
 *
 *  How much (the Rich milk gene, Heredity.h, PARTIAL): a nurser has a store
 *  of milk that fills again with time, by their copies of Rich milk. A
 *  "sip" is the milk vendor's (Hunger Decrease 75; Milk 100, or Glucose 50,
 *  Fatty Acid 20 and Amino Acid 15). A baby takes a sip in ten seconds of
 *  nursing. No copies: a store of one sip, filling at 0.3 sips a minute (a
 *  top-up beside solid food); one copy: two sips, 0.6 a minute; two copies:
 *  three sips, 1.2 a minute, about what a baby lives on (a bottle a minute
 *  kept a baby fed in the vendor's tests, 2026-12-19). The milk comes out
 *  of the nurser: each sip given takes Glucose 50, fat 20 and protein 15
 *  from them (Glucose, then Glycogen; Fatty Acid, then Adipose tissue, then
 *  Fat; Amino Acid, then Protein), so a nursing parent grows hungrier, and
 *  one with nothing left to give makes no milk. A Kai baby's Milk counts as
 *  a sip of the same goodness (the vendor's own equivalence).
 *
 *  Nursing happens in contact: the baby close beside the nurser, on the
 *  same floor (the two pictures overlapping or within CONTACT_GAP px), while
 *  the baby is awake, not carried, and hungry (Hunger drive from 0.15, with
 *  half a sip or a full store ready; it stops below 0.03, when the store
 *  runs dry, after 90 s, or when they come apart). It is put snug beside the nurser, faces them and suckles
 *  (its head bobs between two of its own pose angles: SkeletalCreature::
 *  setSuckling), with a soft drink sound at the start. Each second of it
 *  also comforts the baby (Loneliness Decrease 2, Fear Decrease 1.5,
 *  Reward 2: the vendor's per-sip comfort, spread out) and the nurser a
 *  little (Loneliness Decrease 1).
 *
 *  The genome's own route counts only while nursing. A baby whose genome
 *  makes Milk from its "parent nearby" cell (an emitter on lobe 5 cell 17
 *  whose chemical a reaction turns into Milk: the Kai Norns' #323 and
 *  #326/#327) has that cell lit only while it nurses at a Kai-type nurser,
 *  not by its parent being close by or attended to (KinSenses.h), so a Kai
 *  baby away from a Kai-type nurser makes no milk. For every other baby the
 *  cell is lit as before, so the stock genes' comfort from a parent close by
 *  (Parent Pheromone, #289) is kept. While the route runs, the engine adds
 *  only what it did not make of that second's sip (its Milk and Maternal
 *  Pheromone gained, against the sip), since the sex-gated reactions make
 *  none at a father (a male nearby destroys a daughter's Maternal Pheromone,
 *  #325; a son needs a female nearby, #327).
 *
 *  Oxytocin from hatching. The Kai genome gives a mother Oxytocin (198) when
 *  she lays (stimulus 29); its broodiness and her pause in fertility then
 *  ran from laying, not from her baby. Laying gives no Oxytocin now, in any
 *  genome (the stimulus's effect on that chemical is left out: CreatureAI.cpp
 *  applyStimulusChemistry), and when her baby hatches a mother whose genome
 *  uses Oxytocin gets it then, at the level her laying stimulus would have
 *  given (255 for the Kai Norns), so it fades over the baby's babyhood.
 *
 *  OPENC2E_NO_NURSING: none of this (no nursing, laying gives Oxytocin as
 *  the genome says, the parent cell lit as before), for comparison.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include "AgentRef.h"

#include <memory>
#include <string>

class Agent;
class genomeFile;
class oldCreature;

namespace Nursing {

// chemicals (C2's numbers; the Kai Norns' names) and the laying stimulus
const int MILK = 194, MATERNAL_PHEROMONE = 196, OXYTOCIN = 198;
const int LAYING_STIMULUS = 29;
// the sense lobe's "parent nearby" cell (KinSenses::PARENT)
const int PARENT_CELL = 17;

bool off(); // OPENC2E_NO_NURSING
// which kinds nurse (Preferences, "Nursing": a box each for norns, grendels
// and ettins, as Fertile has; the world's "nursing-norn", "nursing-grendel"
// and "nursing-ettin" settings, each off unless "1": the owner, 2026-12-19,
// "have nursing checked off by default for all species").
// Geats follow norns. A kind unticked: only its babies whose genome digests
// Milk (Kai-type) still nurse, as their genes call for; the
// Oxytocin-at-hatching rule stays either way.
// kind: 0 norns, 1 grendels, 2 ettins
bool kindNurses(int kind);
void setKindNurses(int kind, bool on);
// the kind (0-2) for a genus: 1 norns (and 4, geats), 2 grendels, 3 ettins
int kindOfGenus(int genus);
// the sound a nursing baby makes, each second they suckle: a stock C2 sound
// and its pitch, by kind (genus)
struct Sound {
	const char* name;
	float pitch;
};
Sound suckleSound(int genus);

// ---- the genome's part (pure: unit tests) -----------------------------------
// it digests Milk (DIGE 194) for this sex
bool kaiType(const genomeFile& g, bool female);
// a reaction (for this sex) takes Oxytocin and makes a chemical that a
// receptor feeds into the drive lobe (lobe 1): the Kai Norns' Broodiness
bool usesOxytocin(const genomeFile& g, bool female);
// what its laying stimulus (29) gives of Oxytocin: 0 none
int layingOxytocin(const genomeFile& g, bool female);
// an emitter on the sense lobe's cell 17 makes a chemical that a reaction
// (for this sex) turns into Milk: the Kai Norns' baby route
bool milkFromParentCell(const genomeFile& g, bool female);

// it lives on Milk (kaiType) and cannot yet digest solid food at this life
// stage: every reaction that breaks Starch down needs another chemical (Bile
// Acid) its body does not make yet (a Kai baby's Bilin emitter switches on at
// Child). Starch it eats then sits in it, and undigested Starch keeps its
// Hunger from rising: sixteen Hatchery Kai babies each ate once, were never
// hungry again until they were children, and so never sought milk
// (2026-12-23, Bunni's report). To such a baby solid food is not food
// (CreatureAI.cpp): it stays hungry, and hunger sends it to milk.
bool milkOnly(const genomeFile& g, bool female, int stage);
// Now (its genome's answer kept), and only while milk is to be had: a
// Kai-type nurser of its own in the world, or a bottle or a Baby's Milk vendor
// within MILK_REACH px. With none, solid food at least quiets its hunger, and
// it lives on its reserves until it is a child, as before.
bool milkOnly(oldCreature* c);
const float MILK_REACH = 1500.0f;
// Whether this baby goes looking for milk when hungry: the Milk-seeking gene
// (Heredity.h; owner, 2026-12-30), which every Kai norn has. One with it smells
// the nearest milk within MILK_REACH: its nurser with milk ready, a bottle, or
// a Baby's Milk vendor (CreatureAI.cpp), and a motherless one looks for a father
// as far as that (else 800 px). One that lives on milk but lacks the gene nurses
// when its nurser is close by, and drinks a bottle it comes across, but does
// not set out to find either. By moniker, from the last look round.
bool seeksMilk(oldCreature* c);
// How strongly a mother who uses Oxytocin keeps near her baby while it lasts
// (0-1; 0: none): half, and more the hungrier the baby is. Her Broodiness is
// made only while she sees her baby, so one step out of sight and it was gone
// within minutes: she spent most of its babyhood 300-1,400 px off (2026-12-23,
// Bunni's report). It joins her genome's own bond (oldCreature::keepNearYoung).
float motherPull(const std::string& mother);

// ---- how much: by copies of Rich milk (0-2) ------------------------------------
struct Supply {
	float store = 0; // sips it holds when full
	float perMinute = 0; // sips it fills by a minute of play
};
Supply supplyFor(int copies);
const float SIP_SECONDS = 10.0f; // a sip in ten seconds of nursing

// ---- who (pure: unit tests) ----------------------------------------------------
enum Role { NONE,
	MOTHER,
	WET_NURSE };
// what NURSER is to a baby: its MOTHER (she is around), a WET_NURSE (a
// father, and the baby's mother is not around), or NONE
Role roleFor(const std::string& nurser, bool nurserFemale, bool nurserFathered, const std::string& babyMother, bool motherAround);
// what passes: true, nourishment; false, comfort only (a Kai-type baby at a
// nurser who is not)
bool feeds(bool babyKai, bool nurserKai);

// ---- the world's -----------------------------------------------------------------
void reset(); // at each world load
void tick(); // each world tick
// a baby has just hatched (NEW: CREA, or the director once it has parents):
// a mother whose genome uses Oxytocin gets it now
void hatched(std::shared_ptr<Agent> baby, const std::string& moniker);
// the laying stimulus's Oxytocin is left out (applyStimulusChemistry)
bool dropFromStimulus(unsigned int stimulus, int chemical);

// ---- for the minds (CreatureAI.cpp) ---------------------------------------------
// a baby's nurser: who, whether they feed it, and whether it is in contact
// or nursing now
struct ForBaby {
	std::string who;
	AgentRef agent;
	bool feeds = false, contact = false, nursing = false, mother = false;
	float milk = 0; // sips they could give now (0: none ready, or not food for this baby)
};
bool forBaby(const std::string& baby, ForBaby& out);
// a nurser nursing now: whom
bool nursingNow(const std::string& nurser, std::string& baby, AgentRef& agent);
// a father near a hungry baby with no mother around (a wet nurse's pull)
bool hungryOrphanNear(const std::string& father, std::string& baby, AgentRef& agent, float& hunger);
// whether this creature's sense cell 17 ("parent nearby") may be lit by its
// parent being close by or attended to: false for a baby whose genome makes
// milk from it (then it is lit only while it nurses: milkCellLit)
bool parentCellByProximity(oldCreature* c);
bool milkCellLit(oldCreature* c);

// ---- developer aids (the director's "nurse" cue) ---------------------------------
// the store of milk of a nurser, set (0-1 of full) or printed
void setStore(const std::string& nurser, float share);
std::string describe(const std::string& moniker);

} // namespace Nursing
