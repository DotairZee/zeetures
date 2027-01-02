/*
 *  Climate.h
 *  openc2e (Zeetures)
 *
 *  Albia's climate, which changes slowly over the years (an idea of Hex's, on
 *  Discord; the owner, 2027-01-02: "gene and climate!"). C2 only.
 *
 *  Mild times give way to a warm age or a cold one, and those to mild times
 *  again. A warm or cold age comes on over a year, and lasts three to five;
 *  mild times last one or two. At its height every room in Albia (but the
 *  biodomes) is a few degrees warmer or colder, as far as its doors and its
 *  own heat leave it so, and the weather leans the same way: more heatwaves,
 *  or more snow, and not only in winter.
 *
 *  Nothing here decides what creatures make of it. They inherit how warm they
 *  like it, and those whom the times suit have more young (creatures/Warmth.h);
 *  what a population comes to over the generations is its own affair, and is
 *  recorded (creatures/Generations.h).
 *
 *  Developer aids: OPENC2E_CLIMATE=-1..1 holds the climate there;
 *  OPENC2E_NO_CLIMATE: none of this, as before.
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
#include <iosfwd>
#include <sstream>

namespace Climate {

enum Age { MILD, WARM, COLD, AGES };
constexpr unsigned int YEAR = 3600u * 5 * 4 * 4; // ticks: parts, days, and seasons
constexpr float DEGREES = 24; // how much warmer a room is at a warm age's height (of 255: 7.5 degrees C)

// ---- the sums (pure: unit tests) ----
// the climate a tick later, on its way from `now` to `aim` (each -1 to 1)
float nearer(float now, float aim);
// the odds of the weather's spells (Weather::Spell's order), as the climate leans them
std::array<float, 9> lean(const int (&odds)[9], int season, float climate);

// ---- the world's ----
// it changes, in this world (Preferences > World; on unless unticked), and
// how warm they like it counts for creatures (off: as before all this)
bool on();
void setOn(bool on);
float now(); // -1 the height of a cold age, 1 of a warm one; 0 when off
float degrees(); // what that adds to a room
Age age(); // the one coming on, or here
const char* ageName(int age); // "A warm age"
const char* ageSays(); // how it stands, in a few words: "A warm age is coming on."
void begin(Age age); // that one, from now (the player's choice)
void tick();
void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Climate
