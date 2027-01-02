/*
 *  Generations.cpp
 *  openc2e (Zeetures)
 *
 *  The record of how inherited traits change: see Generations.h.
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


#include "creatures/Generations.h"

#include "Agent.h"
#include "Climate.h"
#include "Engine.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/MindGenes.h"
#include "creatures/Nature.h"
#include "creatures/Temperament.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <set>

namespace Generations {

namespace {

const unsigned int EVERY = 3600; // ticks: a part of the day
const size_t MOST = 240; // records kept: past it, every other one of the older half goes
constexpr int MARKERS = 64; // made-up genes that do nothing

// the traits charted, as Nature's (not the one temperament's traits share)
std::vector<int> order() {
	std::vector<int> v = {Nature::WARMTH, Nature::SEASON, Nature::AGEING, Nature::BRAIN_GROWTH, Nature::BRAIN_RESILIENCE};
	for (int i = 0; i < NUM_TRAITS; i++)
		v.push_back(i);
	for (int i = 0; i < NUM_MIND_GENES; i++)
		v.push_back(Nature::FIRST_MIND + i);
	return v;
}
const std::vector<int>& charted() {
	static const std::vector<int> v = order();
	return v;
}

struct Record {
	unsigned int tick = 0;
	float climate = 0, spread = 0; // (spread: of the markers' drift, in founders' standard deviations)
	int creatures = 0;
	struct One {
		float average = 0, middle = 0, varies = 1; // (varies: the founders' standard deviation)
	};
	std::vector<One> traits;
};
std::vector<Record> s_records;
std::set<std::string> s_first; // those living when it began
using Markers = std::array<float, MARKERS>;
std::map<std::string, Markers> s_markers; // (worked out again when needed: not saved)

// chance that comes out the same for the same words, on every system
struct Chance {
	uint64_t s;
	explicit Chance(const std::string& words) {
		s = 1469598103934665603ull;
		for (unsigned char c : words)
			s = (s ^ c) * 1099511628211ull;
	}
	double even() { // 0-1 (splitmix64)
		uint64_t z = (s += 0x9e3779b97f4a7c15ull);
		z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9ull;
		z = (z ^ z >> 27) * 0x94d049bb133111ebull;
		return (double)((z ^ z >> 31) >> 11) / 9007199254740992.0;
	}
	float normal() {
		const double u = std::max(1e-12, even()), v = even();
		return (float)(std::sqrt(-2 * std::log(u)) * std::cos(6.283185307179586 * v));
	}
};

bool known(const std::string& m) {
	return !m.empty() && world.history && world.history->hasMoniker(m);
}
std::pair<std::string, std::string> parentsOf(const std::string& m) {
	if (s_first.count(m) || !known(m))
		return {};
	const monikerData& d = world.history->getMoniker(m);
	return {d.mother, d.father};
}
bool founder(const std::string& m) {
	const auto [mum, dad] = parentsOf(m);
	return mum.empty() && dad.empty();
}

// the made-up genes of one creature: a founder's by chance, and a child's its
// parents' average and the luck of which copies it got, as the real ones come
const Markers& markersOf(const std::string& m) {
	if (const auto it = s_markers.find(m); it != s_markers.end())
		return it->second;
	// (up the tree without recursion: lines grow long)
	std::vector<std::string> todo{m};
	while (!todo.empty()) {
		const std::string who = todo.back();
		if (s_markers.count(who)) {
			todo.pop_back();
			continue;
		}
		const auto [mum, dad] = parentsOf(who);
		bool wait = false;
		for (const std::string& p : {mum, dad})
			if (!p.empty() && p != who && !s_markers.count(p) && std::find(todo.begin(), todo.end(), p) == todo.end())
				todo.push_back(p), wait = true;
		if (wait)
			continue;
		if (!mum.empty() && mum == dad && world.history->getMoniker(who).metamorph) { // (itself, remade)
			const Markers same = s_markers[mum];
			s_markers[who] = same;
			todo.pop_back();
			continue;
		}
		Markers mine{};
		Chance luck(who + "/markers");
		const bool first = mum.empty() && dad.empty();
		for (int k = 0; k < MARKERS; k++) {
			if (first) {
				mine[k] = luck.normal();
				continue;
			}
			float sum = 0;
			for (const std::string& p : {mum, dad}) {
				const auto it = s_markers.find(p);
				sum += it != s_markers.end() ? it->second[k] : luck.normal(); // (an unknown parent's)
			}
			mine[k] = sum / 2 + std::sqrt(0.5f) * luck.normal();
		}
		s_markers[who] = mine;
		todo.pop_back();
	}
	return s_markers[m];
}

std::vector<std::string> living() {
	std::vector<std::string> v;
	for (Agent* a : world.creaturesNow()) {
		auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a) : nullptr;
		auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (c && c->isAlive())
			if (const std::string m = world.history->findMoniker(c->getGenome()); !m.empty())
				v.push_back(m);
	}
	return v;
}

} // namespace

int traits() {
	return (int)charted().size();
}

int warmth() {
	return 0;
}

const char* name(int i) {
	if (i < 0 || i >= traits())
		return "";
	const int t = charted()[i];
	static std::array<std::string, NUM_TRAITS> names;
	if (t < NUM_TRAITS) {
		names[t] = Temperaments::traitName(t);
		names[t][0] = (char)std::toupper((unsigned char)names[t][0]);
		return names[t].c_str();
	}
	switch (t) {
		case Nature::WARMTH: return "Warmth they like";
		case Nature::SEASON: return "Seasonal rhythm";
		case Nature::AGEING: return "Ageing";
		case Nature::BRAIN_GROWTH: return "Young brain";
		case Nature::BRAIN_RESILIENCE: return "Resilience";
		default: return MindGeneSet::label(t - Nature::FIRST_MIND);
	}
}

const char* lowWord(int i) {
	if (i < 0 || i >= traits())
		return "";
	const int t = charted()[i];
	if (t < NUM_TRAITS)
		return Temperaments::lowWord(t);
	switch (t) {
		case Nature::WARMTH: return "likes the cold";
		case Nature::SEASON: return "little changed by the seasons";
		case Nature::AGEING: return "ages early";
		case Nature::BRAIN_GROWTH: return "less grown";
		case Nature::BRAIN_RESILIENCE: return "fragile";
		default: return MindGeneSet::lowWord(t - Nature::FIRST_MIND);
	}
}

const char* highWord(int i) {
	if (i < 0 || i >= traits())
		return "";
	const int t = charted()[i];
	if (t < NUM_TRAITS)
		return Temperaments::highWord(t);
	switch (t) {
		case Nature::WARMTH: return "likes the heat";
		case Nature::SEASON: return "much changed by the seasons";
		case Nature::AGEING: return "ages late";
		case Nature::BRAIN_GROWTH: return "more grown";
		case Nature::BRAIN_RESILIENCE: return "hardy";
		default: return MindGeneSet::highWord(t - Nature::FIRST_MIND);
	}
}

std::vector<Moment> chart(int i) {
	std::vector<Moment> v;
	for (const Record& r : s_records)
		if (i >= 0 && i < (int)r.traits.size()) {
			const auto& o = r.traits[i];
			v.push_back({r.tick, r.climate, r.creatures, o.average, o.middle, BAND * r.spread * o.varies});
		}
	return v;
}

int beyond(const Moment& p) {
	const float off = p.average - p.middle;
	return std::fabs(off) <= p.chance + 1e-3f ? 0 : off > 0 ? 1 : -1;
}

void sample(const std::vector<std::string>& now) {
	if (!world.history || now.empty())
		return;
	if (s_records.empty() && s_first.empty())
		s_first.insert(now.begin(), now.end());
	// every founder so far: those it began with, and newcomers in the records
	// who came after (the dead of before it began are no one's start here)
	const unsigned int began = s_records.empty() ? world.worldtickcount : s_records.front().tick;
	std::vector<std::string> first(s_first.begin(), s_first.end());
	for (auto& [m, d] : world.history->all())
		if (!s_first.count(m) && founder(m) && ((d.bornknown && d.borntick >= began) || std::find(now.begin(), now.end(), m) != now.end()))
			first.push_back(m);
	if (first.empty())
		return;
	Record r;
	r.tick = world.worldtickcount, r.climate = Climate::now(), r.creatures = (int)now.size();
	// how far chance takes a gene: the markers' averages among the living,
	// from their founders'
	Markers here{}, start{};
	for (const std::string& m : now) {
		const Markers& k = markersOf(m);
		for (int i = 0; i < MARKERS; i++)
			here[i] += k[i] / (float)now.size();
	}
	for (const std::string& m : first) {
		const Markers& k = markersOf(m);
		for (int i = 0; i < MARKERS; i++)
			start[i] += k[i] / (float)first.size();
	}
	float sum = 0;
	for (int i = 0; i < MARKERS; i++)
		sum += (here[i] - start[i]) * (here[i] - start[i]);
	r.spread = std::sqrt(sum / MARKERS);
	for (int t : charted()) {
		Record::One o;
		for (const std::string& m : now)
			o.average += Nature::geneScore(m, t) / (float)now.size();
		float squares = 0;
		for (const std::string& m : first) {
			const float v = Nature::geneScore(m, t);
			o.middle += v / (float)first.size(), squares += v * v / (float)first.size();
		}
		// (of a handful of founders, no less than all creatures vary)
		o.varies = std::max(first.size() < 10 ? 1.0f : 0.1f, std::sqrt(std::max(0.0f, squares - o.middle * o.middle)));
		r.traits.push_back(o);
	}
	s_records.push_back(r);
	if (s_records.size() > MOST) { // (the older half thinned out, the first kept)
		std::vector<Record> kept;
		for (size_t i = 0; i < s_records.size(); i++)
			if (i >= MOST / 2 || i % 2 == 0)
				kept.push_back(std::move(s_records[i]));
		s_records = std::move(kept);
	}
	if (const auto p = chart(warmth()); engine.version == 2 && Climate::on() && std::fabs(r.climate) > 0.3f && !p.empty() && beyond(p.back()) == (r.climate > 0 ? 1 : -1))
		Achievements::note("fit_for_the_times", "");
	static const bool watching = devenv("OPENC2E_WATCH_GENERATIONS") != nullptr;
	if (watching) {
		const auto p = chart(warmth()).back();
		fmt::print("* GENERATIONS {} climate {:+.2f}, {} living, {} founders: warmth {:+.3f} from {:+.3f}, chance {:.3f}\n", r.tick, r.climate, r.creatures, first.size(), p.average, p.middle, p.chance);
	}
}

void tick() {
	if (engine.version != 2 || !world.history || world.worldtickcount == 0 || world.worldtickcount % EVERY != 1)
		return;
	if (s_records.empty() || world.worldtickcount >= s_records.back().tick + EVERY / 2)
		sample(living());
}

void reset() {
	s_records.clear();
	s_first.clear();
	s_markers.clear();
}

// generations-first MONIKER ...; generations-at TICK CLIMATE SPREAD CREATURES,
// then each trait's average, founders' average, and founders' spread
void save(std::ostream& out) {
	if (s_records.empty())
		return;
	out << "generations-first";
	for (const std::string& m : s_first)
		out << " " << m;
	out << "\n";
	for (const Record& r : s_records) {
		out << fmt::format("generations-at {} {:.3f} {:.4f} {}", r.tick, r.climate, r.spread, r.creatures);
		for (auto& o : r.traits)
			out << fmt::format(" {:.3f} {:.3f} {:.3f}", o.average, o.middle, o.varies);
		out << "\n";
	}
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key == "generations-first") {
		for (std::string m; l >> m;)
			s_first.insert(m);
		return true;
	}
	if (key != "generations-at")
		return false;
	Record r;
	if (!(l >> r.tick >> r.climate >> r.spread >> r.creatures) || s_records.size() > MOST)
		return true;
	for (Record::One o; r.traits.size() < charted().size() && l >> o.average >> o.middle >> o.varies;)
		r.traits.push_back(o);
	r.climate = std::clamp(r.climate, -1.0f, 1.0f);
	if (!r.traits.empty() && (s_records.empty() || r.tick > s_records.back().tick))
		s_records.push_back(r);
	return true;
}

} // namespace Generations
