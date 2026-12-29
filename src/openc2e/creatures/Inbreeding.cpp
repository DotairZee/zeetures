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
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <set>
#include <utility>
#include <vector>

namespace Inbreeding {

namespace {

// a creature's vigour genes: which variant (0-4095) each copy is, the
// mother's and the father's
struct Genes {
	std::array<std::array<uint16_t, 2>, VIGOUR> copy{};
	bool founder = false; // (as its moniker gives them: not saved)
	bool before = false; // (hatched before close breeding did harm)
	int matching() const {
		return (int)std::count_if(copy.begin(), copy.end(), [](auto& c) { return c[0] == c[1]; });
	}
};
constexpr uint16_t VARIANTS = 4096; // (two characters in a save)
constexpr float MUTATION = 0.00025f; // a new variant, a copy (Heredity.cpp's rate)
std::map<std::string, Genes> s_genes; // by moniker
std::map<std::string, Genes> s_unborn; // by the child's genome name
std::map<std::string, int> s_doomed; // ticks left, by moniker
std::set<std::string> s_harmed; // hatched under 0.106.0, which kept no genes: not "before"
struct Event {
	unsigned int tick = 0;
	int times = 0;
	std::string what;
};
std::map<std::string, std::map<std::string, Event>> s_troubles; // by moniker, then weakness

bool off() {
	static const bool no = devenv("OPENC2E_NO_INBREEDING") != nullptr;
	return no;
}
bool watching() {
	static const bool on = devenv("OPENC2E_WATCH_INBREEDING") != nullptr;
	return on;
}

uint32_t hashOf(const std::string& s) { // (FNV-1a, its bits stirred: the same on every system)
	uint32_t h = 2166136261u;
	for (unsigned char c : s)
		h = (h ^ c) * 16777619u;
	h ^= h >> 16, h *= 0x7feb352du;
	h ^= h >> 15, h *= 0x846ca68bu;
	return h ^ h >> 16;
}

// a founder's copies, all different; the same each time for a moniker
uint16_t founderCopy(const std::string& moniker, int gene, int which) {
	const std::string g = "/vigour/" + std::to_string(gene) + "/";
	const uint32_t a = hashOf(moniker + g + "0") % VARIANTS;
	return (uint16_t)(which == 0 ? a : (a + 1 + hashOf(moniker + g + "1") % (VARIANTS - 1)) % VARIANTS);
}

// One seen for the first time: a founder's, or, with parents on record, a
// copy from each of theirs (by its moniker, so the same each time): the
// creatures of worlds from before these genes. A line is followed back
// without recursion, as long as it is.
Genes& genesOf(const std::string& moniker) {
	if (auto it = s_genes.find(moniker); it != s_genes.end())
		return it->second;
	auto parentsOf = [](const std::string& m) {
		std::pair<std::string, std::string> p;
		if (world.history && world.history->hasMoniker(m)) {
			const monikerData& d = world.history->getMoniker(m);
			p = {d.mother == m ? "" : d.mother, d.father == m ? "" : d.father};
		}
		return p;
	};
	std::vector<std::string> todo{moniker};
	std::set<std::string> begun;
	while (!todo.empty()) {
		const std::string m = todo.back();
		if (s_genes.count(m)) {
			todo.pop_back();
			continue;
		}
		const auto [mum, dad] = parentsOf(m);
		if (begun.insert(m).second) {
			bool wait = false;
			for (auto* p : {&mum, &dad})
				if (!p->empty() && !s_genes.count(*p) && !begun.count(*p)) // (begun: a broken record, its own ancestor)
					todo.push_back(*p), wait = true;
			if (wait)
				continue;
		}
		Genes g;
		g.founder = mum.empty() && dad.empty();
		g.before = !g.founder && !s_harmed.count(m);
		const bool remade = !mum.empty() && world.history->getMoniker(m).metamorph; // (the same creature)
		for (int i = 0; i < VIGOUR; i++)
			for (int k = 0; k < 2; k++) {
				const std::string& p = k == 0 ? mum : dad;
				auto from = p.empty() ? s_genes.end() : s_genes.find(p);
				if (remade && s_genes.count(mum))
					g.copy[i][k] = s_genes[mum].copy[i][k];
				else if (from == s_genes.end())
					g.copy[i][k] = founderCopy(p.empty() ? m : p, i, k);
				else
					g.copy[i][k] = from->second.copy[i][hashOf(m + "/from/" + std::to_string(i) + (k ? "/f" : "/m")) & 1];
			}
		s_genes[m] = g;
		todo.pop_back();
	}
	return s_genes[moniker];
}

const char* const LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string written(const Genes& g) {
	std::string s;
	for (auto& c : g.copy)
		for (uint16_t v : c)
			s += LETTERS[v >> 6 & 63], s += LETTERS[v & 63];
	return s;
}

bool readGenes(const std::string& s, Genes& g) {
	if (s.size() != VIGOUR * 4)
		return false;
	for (size_t i = 0; i < s.size(); i += 2) {
		const char *a = std::strchr(LETTERS, s[i]), *b = std::strchr(LETTERS, s[i + 1]);
		if (!a || !b || !*a || !*b)
			return false;
		g.copy[i / 4][i / 2 % 2] = (uint16_t)((a - LETTERS) << 6 | (b - LETTERS));
	}
	return true;
}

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

void founding(const std::string& moniker, const std::string& breed, int ancestors) {
	if (moniker.empty() || ancestors <= 0)
		return;
	Genes g;
	for (int i = 0; i < VIGOUR; i++)
		for (int k = 0; k < 2; k++) {
			const uint32_t from = hashOf(moniker + "/stock/" + std::to_string(i) + (k ? "/f" : "/m")) % (uint32_t)ancestors;
			g.copy[i][k] = (uint16_t)(hashOf(breed + "/ancestor/" + std::to_string(from) + "/" + std::to_string(i)) % VARIANTS);
		}
	s_genes[moniker] = g; // (not "founder": these are kept, its moniker alone does not give them)
}

float fade(float inbred) {
	return std::clamp((inbred - 0.25f) / 0.45f, 0.0f, 1.0f);
}

float severity(float inbred) {
	return 0.4f + 0.6f * std::clamp((inbred - 0.2f) / 0.4f, 0.0f, 1.0f);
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

int matching(const std::string& moniker) {
	return moniker.empty() ? 0 : genesOf(moniker).matching();
}

bool before(const std::string& moniker) {
	return !moniker.empty() && genesOf(moniker).before;
}

float of(const std::string& moniker) {
	return moniker.empty() || before(moniker) ? 0.0f : matching(moniker) / (float)VIGOUR;
}

// Each gene's chance to match, from the four ways the copies can fall; then
// how many match in all, gene by gene.
Young ofYoung(const std::string& mum, const std::string& dad) {
	Young y;
	if (mum.empty() || dad.empty())
		return y;
	const Genes m = genesOf(mum), d = genesOf(dad);
	std::array<double, VIGOUR + 1> chance{};
	chance[0] = 1;
	double sum = 0;
	for (int i = 0; i < VIGOUR; i++) {
		double p = 0;
		for (uint16_t a : m.copy[i])
			for (uint16_t b : d.copy[i])
				p += a == b ? 0.25 : 0;
		sum += p;
		for (int n = i + 1; n >= 0; n--)
			chance[n] = chance[n] * (1 - p) + (n > 0 ? chance[n - 1] * p : 0);
	}
	y.inbred = (float)(sum / VIGOUR);
	for (int n = 0; n <= VIGOUR; n++)
		if (lethal(n / (float)VIGOUR))
			y.dying += (float)chance[n];
	return y;
}

std::string prospects(const Young& y) { // (player-visible: British)
	if (y.inbred < 0.06f)
		return "";
	if (y.dying >= 0.95f)
		return "Hardly any of their young would live.";
	if (y.dying >= 0.05f)
		return fmt::format("About {} in 10 of their young would be born dying, and the rest frail.", std::clamp((int)std::lround(y.dying * 10), 1, 9));
	if (fade(y.inbred) > 0.05f)
		return "Their young would be weaker, less fertile, and shorter-lived, and hidden weaknesses likely.";
	return "Hidden weaknesses are likelier to show in their young.";
}

// ---- what is troubling them ----

void noteTrouble(const std::string& moniker, const char* key, const std::string& what) {
	if (moniker.empty() || off())
		return;
	Event& e = s_troubles[moniker][key];
	e.tick = world.worldtickcount;
	e.times++;
	if (!what.empty())
		e.what = what;
}

std::vector<Trouble> troubles(const std::string& moniker) {
	std::vector<Trouble> out;
	if (moniker.empty() || off())
		return out;
	const Effects e = effectsOf(moniker);
	auto name = [&](const char* key) {
		const Heredity::Locus* l = Heredity::findLocus(key);
		return l && Heredity::strength(moniker, key) > 0 ? std::string(l->name) : std::string("Low vigour");
	};
	if (doomedFor(moniker) >= 0)
		out.push_back({"Too inbred to live", fmt::format("{} of their {} vigour genes have matching copies. They will not wake, and nothing can save them.", matching(moniker), VIGOUR), true});
	if (e.pace < 0.97f)
		out.push_back({name("weaklegs"), fmt::format("they walk {:.0f}% slower.", (1 - e.pace) * 100), true});
	if (e.lifespan < 0.97f)
		out.push_back({name("shortlife"), fmt::format("they are ageing {:.0f}% faster.", (1 / e.lifespan - 1) * 100), true});
	std::vector<Trouble> past;
	if (auto it = s_troubles.find(moniker); it != s_troubles.end())
		for (auto& [key, ev] : it->second) {
			if (world.worldtickcount > ev.tick + 18000) // (a day of the world: half an hour)
				continue;
			const char* said = key == "weakimmunity" ? "they caught an illness they might have fought off." : key == "lowfertility" ? "a mating came to nothing."
																							   : key == "brittlebones"  ? "a fall hurt them more."
																							   : key == "shortbreath"   ? "their breath ran down faster under water."
																							   : key == "slowtongue"	? "a word they heard did not stick."
																														: "walking tired them sooner.";
			past.push_back({name(key.c_str()), ev.what.empty() ? said : ev.what, false, ev.tick, ev.times});
		}
	std::sort(past.begin(), past.end(), [](auto& a, auto& b) { return a.tick > b.tick; });
	out.insert(out.end(), past.begin(), past.end());
	return out;
}

int doomedFor(const std::string& moniker) {
	auto it = s_doomed.find(moniker);
	return off() || it == s_doomed.end() ? -1 : it->second;
}

int doomedTick(const std::string& moniker) {
	auto it = s_doomed.find(moniker);
	if (it == s_doomed.end())
		return -1;
	if (it->second > 0)
		it->second--;
	return it->second;
}

void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade) {
	if (child.empty())
		return;
	Genes g;
	if (remade && !mum.empty()) // (the Metamorph Device: the same creature remade)
		g = genesOf(mum);
	else
		for (int k = 0; k < 2; k++) {
			const std::string& p = k == 0 ? mum : dad;
			const Genes* from = p.empty() ? nullptr : &genesOf(p); // (no parent known: a founder's)
			for (int i = 0; i < VIGOUR; i++) {
				g.copy[i][k] = from ? from->copy[i][rand_bool() ? 1 : 0] : founderCopy(child, i, k);
				if (rand_float(0, 1) < MUTATION)
					g.copy[i][k] = (uint16_t)rand_int32(0, VARIANTS - 1);
			}
		}
	g.founder = false;
	s_unborn[child] = g;
	if (watching() || g.matching() >= VIGOUR / 4)
		fmt::print("* INBREEDING: {} conceived by {} and {}: {} of {} vigour genes match\n", child, mum, dad, g.matching(), VIGOUR);
}

void hatched(const std::string& genome, const std::string& moniker) {
	if (moniker.empty()) {
		s_unborn.erase(genome);
		return;
	}
	if (auto it = s_unborn.find(genome); it != s_unborn.end()) {
		s_genes[moniker] = it->second;
		s_unborn.erase(it);
	} else if (!s_genes.count(moniker)) // (an egg from before these genes)
		s_harmed.insert(moniker);
	const Genes g = genesOf(moniker);
	const float inbred = of(moniker);
	if (!off() && lethal(inbred))
		s_doomed[moniker] = DOOM_TICKS;
	const std::vector<std::string> weak = Heredity::shownNames(moniker, "health");
	if (watching() || !weak.empty() || doomedFor(moniker) >= 0) {
		std::string names;
		for (auto& w : weak)
			names += (names.empty() ? "" : ", ") + w;
		fmt::print("* INBREEDING: {} hatched, {} of {} vigour genes matching; weaknesses: {}{}\n", moniker, g.matching(), VIGOUR, names.empty() ? "none" : names, doomedFor(moniker) >= 0 ? "; born dying" : "");
	}
	if (off() || !world.history || !world.history->hasMoniker(moniker))
		return;
	const monikerData& m = world.history->getMoniker(moniker);
	if (m.mother.empty() || m.father.empty() || m.mother == m.father)
		return;
	for (auto* l : healthGenes())
		if (Heredity::copies(moniker, l->key) == 2 && Heredity::carries(m.mother, l->key) && Heredity::carries(m.father, l->key))
			Achievements::note("skeletons", moniker);
	if (weak.empty() && inbred < 0.06f && std::max(of(m.mother), of(m.father)) >= 0.37f)
		Achievements::note("fresh_blood", moniker);
}

void risen(const std::string& moniker, const std::string& was) {
	if (moniker.empty() || was.empty())
		return;
	Genes g = genesOf(was);
	g.founder = g.founder && moniker == was;
	s_genes[moniker] = g;
	s_doomed.erase(moniker);
}

void set(const std::string& moniker, int matching, bool doomed) {
	Genes g;
	for (int i = 0; i < VIGOUR; i++)
		g.copy[i] = {founderCopy(moniker, i, 0), founderCopy(moniker, i, i < matching ? 0 : 1)};
	s_genes[moniker] = g;
	if (doomed)
		s_doomed[moniker] = DOOM_TICKS;
	else
		s_doomed.erase(moniker);
}

void reset() {
	s_genes.clear();
	s_unborn.clear();
	s_doomed.clear();
	s_harmed.clear();
	s_troubles.clear();
}

// vigour MONIKER COPIES [before]; vigour-unborn GENOME COPIES (two letters a
// copy, mother's then father's, gene by gene); inbred-doomed MONIKER TICKS;
// inbred-trouble MONIKER WEAKNESS TICK TIMES WORDS. (A founder's are not
// written: its moniker gives them again.)
void save(std::ostream& out, bool founders) {
	for (auto& [m, g] : s_genes)
		if (!g.founder || founders)
			out << "vigour " << m << " " << written(g) << (g.before ? " before" : "") << "\n";
	for (auto& [n, g] : s_unborn)
		out << "vigour-unborn " << n << " " << written(g) << "\n";
	for (auto& [m, left] : s_doomed)
		out << "inbred-doomed " << m << " " << left << "\n";
	for (auto& [m, all] : s_troubles)
		for (auto& [key, e] : all)
			if (world.worldtickcount <= e.tick + 18000)
				out << "inbred-trouble " << m << " " << key << " " << e.tick << " " << e.times << " " << e.what << "\n";
}

bool readLine(const std::string& key, std::istringstream& l) {
	std::string who, w;
	if (key == "vigour" || key == "vigour-unborn") {
		Genes g;
		if (l >> who >> w && readGenes(w, g)) {
			g.before = (l >> w) && w == "before";
			(key == "vigour" ? s_genes : s_unborn)[who] = g;
		}
		return true;
	}
	if (key == "inbred-doomed") {
		int left = 0;
		if (l >> who >> left)
			s_doomed[who] = std::clamp(left, 0, DOOM_TICKS);
		return true;
	}
	if (key == "inbred-trouble") {
		Event e;
		if (l >> who >> w >> e.tick >> e.times) {
			std::getline(l >> std::ws, e.what);
			s_troubles[who][w] = e;
		}
		return true;
	}
	// 0.106.0's, which reckoned a share by the family tree and kept no genes:
	// inbred MONIKER SHARE TICKS-LEFT; inbred-unborn GENOME SHARE
	if (key == "inbred") {
		int left = -1;
		if (l >> who >> w) {
			s_harmed.insert(who);
			if (l >> left && left >= 0)
				s_doomed[who] = std::min(left, DOOM_TICKS);
		}
		return true;
	}
	return key == "inbred-unborn"; // (its genes come from its parents' as it hatches)
}

} // namespace Inbreeding
