/*
 *  Noise.h
 *  openc2e (Zeetures)
 *
 *  Loud toys wake sleepers (a playtester, 2027-01-01: "i am banging the hell
 *  out of the drum/activating the guitar and norns are sleeping through it;
 *  should scare them/make them angry/hurt your relationship depending on how
 *  tired they are and their temperament?"). C2 only.
 *
 *  A drum, guitar, gong, horn or the like, played by the hand or a creature,
 *  disturbs those asleep near it: each note adds to how stirred a sleeper
 *  is, more the louder and nearer, and it fades in seconds. One lightly
 *  asleep wakes at a note or two; one worn out sleeps through several. What
 *  plays by itself (an object's own timer) wakes nobody.
 *
 *  One woken is startled (the shy and the reactive more) and cross (the
 *  hot-tempered more, and the more it still needed its sleep), and thinks a
 *  little less of whoever made the noise, the hand as much as a creature.
 *
 *  Developer aids: OPENC2E_WATCH_NOISE prints each; OPENC2E_NO_NOISE turns
 *  it off, to compare.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <string>

class Agent;
struct Temperament;

namespace Noise {

// how loud a sound is to sleep through, 0 (not at all) to about 1.2
float loudness(const std::string& sound);
// how much of it is heard this far off (0 beyond earshot)
float heard(float dx, float dy);
// how stirred a sleeper must be to wake, by how sleepy it still is (0-255)
float wakesAt(int sleepy, const Temperament& t);
// what waking it so does (0-1 each): fright, anger, and harm to how it
// feels about who did it
struct Upset {
	float fear = 0, anger = 0, harm = 0;
};
Upset upset(int sleepy, const Temperament& t);

// a script played a sound (caosVM_sounds.cpp): `by` is who set the script
// going (the hand or a creature count)
void made(Agent* from, Agent* by, const std::string& sound, bool loop);
// something else loud enough to disturb sleepers (feet coming down in a
// dance: Dancing.h), as loud as `loud` (loudness); what: for the printout
void stir(Agent* from, Agent* by, float loud, const char* what);

} // namespace Noise
