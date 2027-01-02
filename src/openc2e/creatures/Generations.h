/*
 *  Generations.h
 *  openc2e (Zeetures)
 *
 *  How a world's creatures change over the generations: every now and then,
 *  the average of each inherited trait (Nature.h) among the creatures living,
 *  for the Ecology Kit's Generations page (the owner, 2027-01-02).
 *
 *  A small population's averages wander by chance alone, and a chart of them
 *  would seem to show adaptation where there is none. So each is set beside
 *  what chance would have made of it: made-up genes that do nothing are
 *  handed down the real family tree, as the real ones are (gene dropping,
 *  MacCluer et al. 1986), and how far those stray from where they began says
 *  how far any gene may. An average outside that (Chart::BAND) has gone where
 *  chance would take it about once in a hundred times; with some twenty traits
 *  to look at, one will now and then, all the same.
 *
 *  The creatures living when the record begins are its founders, and any who
 *  come later without parents on record.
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
#include <vector>

namespace Generations {

constexpr float BAND = 2.6f; // standard deviations either side: 99 in 100

struct Moment { // one moment's record of one trait
	unsigned int tick = 0;
	float climate = 0; // (Climate::now)
	int creatures = 0;
	float average = 0; // of the living
	float middle = 0; // the founders' average
	float chance = 0; // how far chance may have taken it from there (BAND of it)
};

int traits(); // how many are charted
const char* name(int trait); // "Warmth" ...
const char* lowWord(int trait); // what a low average means, and a high one
const char* highWord(int trait);
int warmth(); // which of them that one is

std::vector<Moment> chart(int trait); // oldest first
// whether it is beyond what chance would do: -1 under, 1 over, 0 neither
int beyond(const Moment& p);

void sample(const std::vector<std::string>& living); // (a record of now, of these monikers)
void tick();
void reset();
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Generations
