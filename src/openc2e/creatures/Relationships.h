/*
 *  Relationships.h
 *  openc2e
 *
 *  C2 under a mind: what each creature feels about each other creature it
 *  has met (owner, 2026-11-11). Our own design, drawn from animal bonding
 *  research (pair bonds from time together and mating, grooming and food
 *  sharing as social currency, bad events weighing more than good ones) and
 *  kept per direction: A's feeling for B is not B's for A.
 *
 *  A bond grows when the other does something the creature feels as help
 *  (a reward, a drive eased: a kiss, a tickle, food given) and shrinks,
 *  three times as hard, when it feels harm (pain, injury, punishment), which
 *  also adds fear. Time spent together makes the other familiar, and liked
 *  when the creature was lonely. Recent feeling fades in minutes; the slow
 *  "affinity" (the meter) fades only after long apart, slowest for mates.
 *
 *  Shared warmth (owner, 2026-12-08): creatures shut in together (riding
 *  something, as the sauna's seats) and warmed by the same thing at the same
 *  moment warm to each other,
 *  each as much as it needed the warmth (a freezing creature a lot, a warm
 *  one hardly at all), less when the same warmth crowds them, less each
 *  time with the same one lately, and not at all toward one it dislikes or
 *  fears: shut in with it, it grows more afraid and stressed instead.
 *
 *  Childhood friends (late's idea, 2027-01-01): babies and children who have
 *  good moments together (at the same toy, at a meal, dancing, a kindness,
 *  or only side by side for most of a childhood) become childhood friends,
 *  for life: they like each other more, make friends more easily, and the
 *  liking never fades away however long they are apart. Relatives are close
 *  by nature, less the more distantly they are related (Breeding.h,
 *  relatedness): they come to like each other by being together, part of it
 *  lasts when they are apart, and their childhood moments count for more.
 *
 *  Bonds act back: a liked partner of the other sex raises sex drive and
 *  the chance of conceiving, two who dislike or fear each other do not
 *  conceive, friends nearby ease fear and stress, and a bonded mate away
 *  makes the creature lonely. Brothers and sisters (and other close family)
 *  raised together are less drawn to each other as mates later; unrelated
 *  friends from childhood are not (owner, 2027-01-01).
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
#include <map>
#include <string>

class Agent;
class CreatureAgent;
class oldCreature;

// One creature's feeling about another (oldCreature::bonds, by moniker).
struct Bond {
	float familiarity = 0; // 0-1: time spent together
	float recent = 0; // -1..1: how the last minutes went (fades fast)
	float affinity = 0; // -1..1: the meter (slow)
	float fear = 0; // 0-1
	unsigned int lastContact = 0; // world tick last together or dealt with
	unsigned int lastHarm = 0;
	unsigned int lastDanced = 0; // (not saved)
	bool friend_ = false, enemy = false; // labels (with a gap, so they do not flicker)
	bool mate = false; // they conceived together
	bool coReared = false; // together as children
	// good moments shared while both were babies or children (1: childhood
	// friends); and the world tick of the last (not saved), to count each once
	float childhood = 0;
	unsigned int lastShared = 0;
	// shared warmth (owner, 2026-12-08): how much warming up together with
	// the other there has been lately (in "freezing seconds"; fades by half
	// in about 20 minutes), which makes each new time count for less; and
	// the world tick of the last (not saved), to count each time once
	float warmth = 0;
	unsigned int lastWarm = 0;
	std::map<std::string, int> events; // what happened, for the map: "kissed me" 3
};

namespace Relationships {

// A creature felt a stimulus another agent sent: if that agent is a
// creature, the creature's bond to it moves.
void felt(Agent* creature, oldCreature* c, Agent* source, const std::array<int, 4>& chems, const std::array<int, 4>& amounts);

// A world tick: every few seconds, time together, fading, labels, and the
// bonds' effects on the body (buffering, missing a mate, attraction).
void tick();

// What a creature feels about the hand (oldCreature::handBond; a playtester,
// 2026-12-29: "could the hand be added to the relationships tab?"). Pats and
// slaps come here from the mind's senses, as the creature's own script makes
// them its own stimuli; "yes", "no", and what the hand brought come through
// felt(). It is only shown: no behavior reads it, and the hand feels nothing
// back.
void handTouched(oldCreature* c, bool pat, const std::array<int, 4>& chems, const std::array<int, 4>& amounts);
bool metHand(const oldCreature* c);

// Woken by the noise someone made (Noise.h): it thinks a little less of them,
// the hand or a creature (harm and fear 0-1).
void annoyed(oldCreature* c, Agent* who, float harm, float fear);

// It did the same as `other`, in sight of it, to end a storm (HomeostatMind,
// "Rites"): it likes it a little better, whatever its kind, unless it fears it.
void sharedRite(oldCreature* c, const std::string& other);

// They danced, or one watched the other dance (Dancing.h): it likes it a
// little better, unless it fears it. True if that mended a quarrel: one it
// had begun to dislike is so no longer.
bool dancedTogether(oldCreature* c, const std::string& other, float warmth, bool watched = false);
// It minded what `other` did, a little (an event for its bond: "danced ...").
void minded(oldCreature* c, const std::string& other, float harm, const std::string& what);

// A pair conceived: each marks the other as its mate.
void conceived(CreatureAgent* mum, CreatureAgent* dad);

// For conception: 0 if either dislikes or fears the other, else 1 and up
// for a liked partner (not for close family, and lower if raised together).
float mateFactor(CreatureAgent* a, CreatureAgent* b);
// one side's share of it (family: they are close kin)
float bondFactor(const Bond& b, bool family);

// Groups (the owner, 2027-01-01): what another is to it, for crowding,
// leaving, and hitting; off only to compare (OPENC2E_NO_GROUPS)
enum To { FOE, NEUTRAL, FOND };
bool groupsOn();
To whatIs(float affinity, float fear);
To whatIs(oldCreature* c, Agent* other);

// Childhood friends, and still on good terms
bool childhoodFriend(const Bond& b);
// How close relatives are by nature (0-1), from how related they are
// (Breeding.h, relatedness): 1 for parents, children, brothers, and sisters,
// half for grandparents and half brothers, a quarter for cousins ...
float closeness(float relatedness);
// The liking (0-1) that time apart does not take away: of childhood friends
// (they stay friends), and of relatives by how close they are
float lasting(const Bond& b, float closeness);
// A good moment two young creatures shared, to one side's bond: how much it
// adds to its `childhood`. True when that makes them childhood friends.
bool childhoodMoment(Bond& b, float amount, float closeness, float open = 1);

// "mate", "friend", "childhood friend", "enemy", "feared", "fond", "wary", "known" or "".
std::string label(const Bond& b);

// The bond of `c` to the creature with moniker `other`, or null.
const Bond* bondOf(oldCreature* c, const std::string& other);

// World saving: a bond as one line's fields, and back.
std::string toLine(const std::string& other, const Bond& b);
bool fromLine(const std::string& fields, std::string& other, Bond& b);

} // namespace Relationships
