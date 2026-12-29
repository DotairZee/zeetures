/*
 *  Inbreeding.cpp
 *  openc2e (Zeetures)
 *
 *  See Inbreeding.h.
 */

#include "Inbreeding.h"

#include "Achievements.h"
#include "Heredity.h"
#include "World.h"
#include "historyManager.h"
#include "common/Random.h"
#include "common/devenv.h"

#include <algorithm>
#include <cstring>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <vector>

namespace Inbreeding {

namespace {

struct Record {
	float inbred = 0;
	int doomLeft = -1; // ticks, -1: not doomed
};
std::map<std::string, Record> s_records; // by moniker
std::map<std::string, float> s_unborn; // by the child's genome name

bool off() {
	static const bool no = devenv("OPENC2E_NO_INBREEDING") != nullptr;
	return no;
}
bool watching() {
	static const bool on = devenv("OPENC2E_WATCH_INBREEDING") != nullptr;
	return on;
}

// one remade by the Metamorph Device is its former self
std::string selfOf(std::string m) {
	for (int i = 0; i < 20 && world.history && world.history->hasMoniker(m) && world.history->getMoniker(m).metamorph; i++)
		m = world.history->getMoniker(m).mother;
	return m;
}

std::pair<std::string, std::string> recorded(const std::string& m) {
	if (!world.history || !world.history->hasMoniker(m))
		return {};
	const monikerData& d = world.history->getMoniker(m);
	return {selfOf(d.mother), selfOf(d.father)};
}

// Kinship (Wright, Malecot) within a pedigree cut off at DEPTH generations:
// phi(a, a) = (1 + phi(its parents)) / 2; phi(a, b) = the mean of phi(a's
// parents, b), a being the one of the two that is no ancestor of the other
struct Pedigree {
	std::map<std::string, int> index;
	std::vector<std::pair<int, int>> parents; // -1: unknown, or too far back
	std::vector<int> generation; // 0 without parents; an ancestor's is always lower
	std::map<std::pair<int, int>, double> known;

	int add(const std::string& m) {
		auto [it, isNew] = index.emplace(m, (int)parents.size());
		if (isNew)
			parents.push_back({-1, -1});
		return it->second;
	}
	int generationOf(int i, int guard = 0) {
		if (generation[i] >= 0 || guard > 64)
			return std::max(generation[i], 0);
		int g = 0;
		for (int p : {parents[i].first, parents[i].second})
			if (p >= 0)
				g = std::max(g, 1 + generationOf(p, guard + 1));
		return generation[i] = g;
	}
	double phi(int a, int b) {
		if (a < 0 || b < 0)
			return 0;
		if (generation[a] < generation[b] || (generation[a] == generation[b] && a < b))
			std::swap(a, b); // (a: the later one, never the other's ancestor)
		if (a != b && generation[a] == 0)
			return 0;
		auto it = known.find({a, b});
		if (it != known.end())
			return it->second;
		known[{a, b}] = 0; // (a broken record, someone their own ancestor, comes back here)
		const double v = a == b ? 0.5 * (1 + phi(parents[a].first, parents[a].second)) : 0.5 * (phi(parents[a].first, b) + phi(parents[a].second, b));
		known[{a, b}] = v;
		return v;
	}
};

const std::vector<const Heredity::Locus*>& healthGenes() {
	static const std::vector<const Heredity::Locus*> all = [] {
		std::vector<const Heredity::Locus*> v;
		for (auto& l : Heredity::loci())
			if (std::string(l.group) == "health")
				v.push_back(&l);
		return v;
	}();
	return all;
}

} // namespace

float ofPair(const std::string& a, const std::string& b, const Parents& parentsOf) {
	if (a.empty() || b.empty())
		return 0;
	Pedigree p;
	std::vector<std::string> now{a, b};
	const int ia = p.add(a), ib = p.add(b);
	std::map<std::string, bool> done;
	for (int depth = 1; depth < DEPTH && !now.empty(); depth++) {
		std::vector<std::string> next;
		for (auto& m : now) {
			if (done[m])
				continue;
			done[m] = true;
			const auto [mum, dad] = parentsOf(m);
			const int i = p.add(m), im = mum.empty() || mum == m ? -1 : p.add(mum), id = dad.empty() || dad == m ? -1 : p.add(dad);
			p.parents[i] = {im, id};
			for (auto* x : {&mum, &dad})
				if (!x->empty() && !done.count(*x))
					next.push_back(*x);
		}
		now.swap(next);
	}
	p.generation.assign(p.parents.size(), -1);
	for (size_t i = 0; i < p.parents.size(); i++)
		p.generationOf((int)i);
	return (float)p.phi(ia, ib);
}

float fade(float inbred) {
	return std::clamp((inbred - 0.25f) / 0.45f, 0.0f, 1.0f);
}

float severity(float inbred) {
	return 0.4f + 0.6f * std::clamp((inbred - 0.2f) / 0.4f, 0.0f, 1.0f);
}

float doomChance(float inbred) {
	return std::clamp((inbred - 0.55f) / 0.17f, 0.0f, 1.0f);
}

Effects effectsFor(unsigned int weaknesses, float inbred) {
	Effects e;
	const float s = severity(inbred), f = fade(inbred);
	auto has = [&](const char* key) {
		for (size_t i = 0; i < healthGenes().size(); i++)
			if (std::strcmp(healthGenes()[i]->key, key) == 0)
				return (weaknesses >> i & 1) != 0;
		return false;
	};
	// the weaknesses, at their worst a grave handicap in that one thing
	if (has("weakimmunity"))
		e.catching += 3.0f * s;
	if (has("lowfertility"))
		e.fertility *= 1 - 0.8f * s;
	if (has("shortlife"))
		e.lifespan *= 1 - 0.45f * s;
	if (has("weaklegs"))
		e.pace *= 1 - 0.4f * s;
	if (has("brittlebones"))
		e.falls += 2.0f * s;
	if (has("shortbreath"))
		e.breath += 1.5f * s;
	if (has("slowtongue"))
		e.words *= 1 - 0.7f * s;
	if (has("quicktiring"))
		e.tiring += 0.3f * s;
	// and the line's fading, a little of everything
	e.catching *= 1 + f;
	e.fertility *= 1 - 0.7f * f;
	e.lifespan *= 1 - 0.35f * f;
	e.pace *= 1 - 0.2f * f;
	e.words *= 1 - 0.3f * f;
	e.tiring += 0.1f * f;
	return e;
}

Effects effectsOf(const std::string& moniker) {
	if (off() || moniker.empty())
		return Effects();
	unsigned int w = 0;
	for (size_t i = 0; i < healthGenes().size(); i++)
		if (Heredity::strength(moniker, healthGenes()[i]->key) > 0)
			w |= 1u << i;
	return effectsFor(w, of(moniker));
}

float ofYoung(const std::string& mum, const std::string& dad) {
	return ofPair(selfOf(mum), selfOf(dad), recorded);
}

float of(const std::string& moniker) {
	auto it = s_records.find(moniker);
	return it == s_records.end() ? 0.0f : it->second.inbred;
}

std::string prospects(float f) { // (player-visible: British)
	if (f < 0.06f)
		return "";
	if (doomChance(f) >= 1)
		return "None of their young would live.";
	if (doomChance(f) > 0)
		return fmt::format("About {} in 10 of their young would be born dying, and the rest frail.", std::clamp((int)std::lround(doomChance(f) * 10), 1, 9));
	if (fade(f) > 0)
		return "Their young would be weaker, less fertile, and shorter-lived, and hidden weaknesses likely.";
	return "Hidden weaknesses are likelier to show in their young.";
}

int doomedFor(const std::string& moniker) {
	auto it = s_records.find(moniker);
	return off() || it == s_records.end() ? -1 : it->second.doomLeft;
}

int doomedTick(const std::string& moniker) {
	auto it = s_records.find(moniker);
	if (it == s_records.end() || it->second.doomLeft < 0)
		return -1;
	if (it->second.doomLeft > 0)
		it->second.doomLeft--;
	return it->second.doomLeft;
}

void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade) {
	if (child.empty())
		return;
	const float f = remade ? of(mum) : ofYoung(mum, dad);
	if (f > 0)
		s_unborn[child] = f;
	else
		s_unborn.erase(child);
	if (watching() || f >= 0.25f)
		fmt::print("* INBREEDING: {} conceived by {} and {}: {:.0f}% inbred\n", child, mum, dad, f * 100);
}

void hatched(const std::string& genome, const std::string& moniker) {
	Record r;
	if (auto it = s_unborn.find(genome); it != s_unborn.end()) {
		r.inbred = it->second;
		s_unborn.erase(it);
	}
	if (moniker.empty())
		return;
	if (!off() && rand_float(0, 1) < doomChance(r.inbred))
		r.doomLeft = DOOM_TICKS;
	if (r.inbred > 0)
		s_records[moniker] = r;
	const std::vector<std::string> weak = Heredity::shownNames(moniker, "health");
	if (watching() || !weak.empty() || r.doomLeft >= 0) {
		std::string names;
		for (auto& w : weak)
			names += (names.empty() ? "" : ", ") + w;
		fmt::print("* INBREEDING: {} hatched {:.0f}% inbred; weaknesses: {}{}\n", moniker, r.inbred * 100, names.empty() ? "none" : names, r.doomLeft >= 0 ? "; born dying" : "");
	}
	if (off() || !world.history || !world.history->hasMoniker(moniker))
		return;
	const monikerData& m = world.history->getMoniker(moniker);
	if (m.mother.empty() || m.father.empty() || m.mother == m.father)
		return;
	for (auto* l : healthGenes())
		if (Heredity::copies(moniker, l->key) == 2 && Heredity::carries(m.mother, l->key) && Heredity::carries(m.father, l->key))
			Achievements::note("skeletons", moniker);
	if (weak.empty() && r.inbred < 0.06f && std::max(of(m.mother), of(m.father)) >= 0.37f)
		Achievements::note("fresh_blood", moniker);
}

void risen(const std::string& moniker, const std::string& was) {
	if (moniker.empty())
		return;
	if (auto it = s_records.find(was); it != s_records.end()) {
		Record r = it->second;
		r.doomLeft = -1;
		s_records[moniker] = r;
	}
}

void set(const std::string& moniker, float inbred, bool doomed) {
	s_records[moniker] = Record{inbred, doomed ? DOOM_TICKS : -1};
}

void reset() {
	s_records.clear();
	s_unborn.clear();
}

// inbred MONIKER SHARE TICKS-LEFT; inbred-unborn GENOME SHARE
void save(std::ostream& out) {
	for (auto& [m, r] : s_records)
		out << "inbred " << m << " " << fmt::format("{:.4f}", r.inbred) << " " << r.doomLeft << "\n";
	for (auto& [g, f] : s_unborn)
		out << "inbred-unborn " << g << " " << fmt::format("{:.4f}", f) << "\n";
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "inbred" && key != "inbred-unborn")
		return false;
	std::string who, share;
	if (!(l >> who >> share))
		return true;
	const float f = std::clamp((float)std::atof(share.c_str()), 0.0f, 1.0f);
	if (key == "inbred-unborn") {
		s_unborn[who] = f;
		return true;
	}
	Record r;
	r.inbred = f;
	if (!(l >> r.doomLeft))
		r.doomLeft = -1;
	s_records[who] = r;
	return true;
}

} // namespace Inbreeding
