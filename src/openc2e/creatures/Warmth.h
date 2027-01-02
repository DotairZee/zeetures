/*
 *  Warmth.h
 *  openc2e (Zeetures)
 *
 *  How warm a creature likes it, which it inherits (Nature.h, WARMTH; the
 *  owner, 2027-01-02, of Hex's idea that surroundings shape creatures). C2
 *  only. Two things come of it, and nothing else is arranged:
 *
 *  - Its comfortable range, 50 to 140 for an average creature, lies a little
 *    higher or lower. One that likes heat feels it later, and the cold
 *    sooner: nobody is hardy to both. Creatures learn for themselves which
 *    places feel bad, so they may come to live where it suits them.
 *  - How well the air it has lived in lately suits it has a say in how many
 *    of its matings give an egg. Real animals' fertility fails long before
 *    their lives do as it grows too hot or cold, and it foretells better
 *    where a species can live (Walsh et al. 2019; Parratt et al. 2021).
 *    Nobody falls ill or dies of it.
 *
 *  Time under water does not count: the seas keep a cold of their own.
 *
 *  Developer aid: OPENC2E_WATCH_WARMTH prints, every 3000 ticks, each
 *  creature's gene, the air it has lived in, and how well that suits it.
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

#include <iosfwd>
#include <sstream>
#include <string>

class oldCreature;

namespace Warmth {

// ---- the sums (pure: unit tests); z is the gene's score, 0 the average ----
constexpr float MIDDLE = 115; // what suits an average creature best (a room's temperature, of 255: 21 degrees C), and the
							  // middle of the air creatures live in in mild times (measured in a long run, 2027-01-02)
constexpr float EACH = 12; // ... and how much more suits one a step warmer
constexpr float RANGE_EACH = 10; // the comfortable range moves by this
constexpr float BREADTH = 30; // how far off still does, more or less
constexpr float LEAST = 0.5f; // the worst it does to fertility
inline float best(float z) { return MIDDLE + EACH * z; }
float suits(float z, float lived); // 1 just right, down to LEAST
float settling(float lived, float here, float ticks); // the air lived in lately, so many ticks on

// ---- the world's ----
float scoreOf(oldCreature* c); // its gene's (0 with the slow climate off)
float livedIn(const std::string& moniker); // the air it has lived in lately, or under 0 if not known
float fertility(oldCreature* c, const std::string& moniker); // 1, or less
const char* likes(float z); // "the cold", "middling warmth", "the heat" ...
std::string trouble(oldCreature* c, const std::string& moniker); // for the Health Kit, or ""
void tick();
void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Warmth
