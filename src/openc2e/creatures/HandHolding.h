/*
 *  HandHolding.h
 *  openc2e (Zeetures)
 *
 *  Creatures holding hands (owner, 2026-12-28: "can we make it so creatures
 *  can do that with each other?"; and 2026-12-29, of the ways filmed: "hands
 *  swinging"). C2 only.
 *
 *  One walking somewhere may take the hand of another beside it and bring
 *  them along: a parent its baby or child, or friends and mates each other
 *  (whyFor). The one who leads goes where it was going; its mind is left
 *  alone, and it only slows for short legs. Preferences: "Creatures hold
 *  hands" (on unless unticked).
 *
 *  The one led is drawn in front, a little behind, and gives its far hand;
 *  the one who leads, its near one. It comes to its place first, or waits
 *  for the other to pass; then the two walk in step, hands swinging
 *  (HandSwing.h). They hold hands standing too, where their arms reach.
 *
 *  Its mind goes on (it feels, thinks, and speaks) but starts nothing, as
 *  when it is carried. How willing it is (willing) comes from its
 *  temperament, what it feels about the one leading it, and how it feels
 *  now: an unwilling one lets go. It lets go too at a drop that would hurt
 *  it, or at water it could not manage.
 *
 *  Two who mate hold hands face to face, through the kiss and a little
 *  after (mated). The one kissed turns to the other and stays; the other's
 *  kiss goes on as it was, but for the arm. A fond pair may then walk off
 *  hand in hand.
 *
 *  Nothing here is saved with the world: a save made while hands are held
 *  opens with them let go.
 *
 *  Developer aids: OPENC2E_WATCH_HOLDING prints each hold, its steps, and
 *  its end. OPENC2E_NO_HAND_HOLDING: creatures never take each other's
 *  hands. The director's "lead" cue (Engine.cpp).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <string>

class Agent;

namespace HandHolding {

// ---- the rules (pure: unit tests) ------------------------------------------
struct Mood {
	int stage = 4; // 0 baby ... 6 senile
	float bond = 0; // -1..1: its feeling for whoever leads it
	float boldness = 0, sociability = 0, temper = 0, energy = 0; // z-scores
	float pain = 0, hunger = 0, tired = 0, sleepy = 0, lonely = 0, crowded = 0, fear = 0, boredom = 0, anger = 0; // 0-1
	bool toFood = false; // led toward food
};
// how willing it is to be led, 0-1
float willing(const Mood& m);
// the chance that it will not come any further, each half second it is led
float balkChance(float will);
// Why one takes another's hand (owner, 2026-12-28, quoting an idea sent in:
// "parents leading babies/children to objects that they have positive
// associations with could be good. norn friends/mates leading each other
// around would be cute in general. when they have instinct to travel, they
// could also want to bring a friend with them? or when they see something
// they are curious about, or scared of even").
enum class Why { COMPANY, SHOWING, TRIP, CURIOUS, AFRAID };
struct Errand { // what the one in front is about, from its own mind
	bool afraid = false; // getting away from something
	bool trip = false; // off somewhere, to no one thing in sight
	bool toThing = false; // to something it sees
	float liked = 0; // ... how good that kind of thing has been to it, -1..1
	float novelty = 0; // ... and how much of its wish for it is its being new, 0-1
};
Why whyFor(const Errand& e, bool parent);
// the chance that it reaches for a willing hand beside it, each second
float reachChance(Why why, bool parent, float sociability);
const char* nameOf(Why why);
// the least willingness at which it gives its hand
constexpr float GIVES = 0.45f;

// Mates (owner, 2027-01-01: "I want two creatures mating to hold hands during
// and a little bit after"): face to face, from the kiss until this many ticks
// after it, by how fond they are of each other (the less fond of the two; -1..1)
unsigned int lingers(float bond);

// ---- the holds -------------------------------------------------------------
bool creaturesDo(); // Preferences: "Creatures hold hands"
void setCreaturesDo(bool on);
// one takes another's hand now, whatever their feelings (developer aid)
bool takeHand(Agent* leader, Agent* follower);
// two have mated (Breeding.cpp; `kisser`: whose kiss it was, if known). They
// join hands at the end of this tick, if they are face to face and can.
void mated(Agent* one, Agent* other);
bool isLed(const Agent* creature); // its mind starts nothing
bool startsNothing(const Agent* creature); // ... or it is kissing: it finishes that, and begins nothing else yet
bool isHolding(const Agent* creature); // led, or leading
void reset(); // at each world load
void tick(); // each world tick, once every creature has had its own, before the world's clock moves on
std::string describe(const Agent* creature); // developer aid

} // namespace HandHolding
