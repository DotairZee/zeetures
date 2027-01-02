/*
 *  Dancing.h
 *  openc2e (Zeetures)
 *
 *  Creatures dance (owner, 2027-01-01: "something I'd like to see: DANCING",
 *  and of the nine mocked up, with what dancing does to them and to others:
 *  "Build it all"). C2 only. The steps, and the rules of who wants to, are
 *  in DanceSteps.h.
 *
 *  Why: music near them, a creature's or the hand's (more so if they like
 *  the hand); others dancing; something good (a child hatched, a friend or
 *  mate back, a good meal after hunger); nothing to do and energy to spare;
 *  one they are drawn to beside them, at dusk most; rain; or being asked
 *  ("dance"). Pain, fear, hunger, weariness, anger, and grief stop it. How
 *  much they like to is a gene (Nature.h, DANCE_LOVE).
 *
 *  What it does: whoever dances is less bored, stressed, and cold, and less
 *  lonely in company, but tires and grows hungry, and sleeps the better for
 *  it. Those who dance together grow closer, and quarrels mend. Those who
 *  watch are cheered a little, drawn to a good dancer, and the young learn
 *  the steps, so a family or a place comes to have its own dance. But feet
 *  coming down wake light sleepers, the grumpy are annoyed, a mate who sees
 *  the other in a slow dance with somebody else is jealous, and the
 *  grendels' stomp frightens norns who did not grow up with it.
 *
 *  One dancing keeps its mind (it feels, thinks, and speaks) but starts
 *  nothing else, as when it is led by the hand (HandHolding.h).
 *
 *  Saved: how well each creature knows each dance ("dance" lines; they go
 *  with an exported creature). Who is dancing is not.
 *
 *  Developer aids: OPENC2E_WATCH_DANCING prints each dance, its reason, and
 *  its end; OPENC2E_NO_DANCING turns it off, to compare. The director's
 *  "dance" cue (Engine.cpp).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <iosfwd>
#include <sstream>
#include <string>

class Agent;
class oldCreature;

namespace Dancing {

bool on(); // Preferences: "Creatures dance"
void setOn(bool on);
bool isDancing(const Agent* creature); // its mind starts nothing
int danceOf(const Agent* creature); // DanceSteps::Dance, or -1

// begun now, whatever it feels (the director, a lightning strike); `with`:
// its partner in the slow dance; ticks 0: as long as that dance takes
bool make(Agent* creature, int dance, Agent* with = nullptr, unsigned int ticks = 0);
void stop(Agent* creature, const char* why);
// the hand said "dance" to it: whether it will
bool asked(Agent* creature, oldCreature* c);

// ---- what happens near them ----
// an instrument sounded (caosVM_sounds.cpp); by: who set it going, or null
void heard(Agent* from, Agent* by, const std::string& sound);
// something good happened to it (0-1)
void goodNews(oldCreature* c, float amount, const char* what);
void hatched(const std::string& moniker); // its parents' good news
void died(oldCreature* c); // those who loved it do not dance for a while

// "Loves the high kicks, and does them well." for the Health Kit, or ""
std::string about(const std::string& moniker);

void reset(); // at each world load
void tick(); // each world tick, once every creature has had its own
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);
std::string describe(const Agent* creature); // developer aid

} // namespace Dancing
