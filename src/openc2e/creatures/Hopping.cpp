/*
 *  Hopping.cpp
 *  openc2e (Zeetures)
 *
 *  The hopping gene, its settings, and the shapes of the hops (Hopping.h).
 *  How a creature makes them: Hops.cpp.
 */

#include "Hopping.h"

#include "Achievements.h"
#include "Agent.h"
#include "BreedSlots.h"
#include "BreedTraits.h"
#include "CreatureAgent.h"
#include "CreatureSpeech.h" // readPlayerSetting
#include "Engine.h"
#include "PathResolver.h"
#include "World.h"
#include "common/devenv.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"
#include "oldCreature.h"

#include <algorithm>
#include <cctype>
#include <fmt/format.h>
#include <fstream>
#include <map>
#include <random>
#include <set>

namespace Hopping {

namespace {

const char* const NAMES[STYLE_COUNT] = {"Does not hop", "Little hops", "Frog leaps", "Kangaroo bounds", "Little hops and bounds"};
const char* const KEYS[STYLE_COUNT] = {"none", "little", "frog", "kangaroo", "mixed"};
constexpr int LEGS = 2; // the appearance gene's part: whose legs a creature has says which breed's hops

std::map<std::string, Gene> s_genes; // by moniker
std::map<std::string, Gene> s_unborn; // by the child's genome name
std::set<std::string> s_here; // creatures seen in the world since it loaded
bool s_looked = false;

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_HOPS") != nullptr;
	return w;
}

bool toss() {
	static std::mt19937 rng{std::random_device{}()};
	return std::uniform_int_distribution<int>(0, 1)(rng) != 0;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(Agent* a) {
	oldCreature* c = creatureOf(a);
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

creatureAppearanceGene* legsOf(genomeFile& g) {
	for (auto& gp : g.genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()); a && a->part == LEGS)
			return a;
	return nullptr;
}

std::string breedKey(int species, int slot) {
	return fmt::format("hop-breed-{}-{}", species, breedSlotName(slot));
}

} // namespace

const char* styleName(int style) {
	return style >= 0 && style < STYLE_COUNT ? NAMES[style] : "Not set";
}

const char* styleKey(int style) {
	return style >= 0 && style < STYLE_COUNT ? KEYS[style] : "";
}

int styleFromKey(const std::string& key) {
	for (int i = 0; i < STYLE_COUNT; i++)
		if (key == KEYS[i])
			return i;
	return -1;
}

Gene cross(const Gene& mum, const Gene& dad, const std::function<bool()>& coin) {
	Gene g;
	g.copy[0] = mum.copy[coin() ? 1 : 0];
	g.copy[1] = dad.copy[coin() ? 1 : 0];
	g.source = INHERITED;
	const bool a = g.copy[0] != NONE, b = g.copy[1] != NONE;
	// (one hopping copy: it shows; two, or none: either)
	g.shown = a != b ? (b ? 1 : 0) : (coin() ? 1 : 0);
	return g;
}

bool on() {
	return readPlayerSetting("hopping") == "1"; // (off by default)
}

void setOn(bool o) {
	writePlayerSetting("hopping", o ? "1" : "0");
}

bool frogLine(const std::string& line) {
	std::istringstream in(line);
	std::string species, slot, name, source, genome;
	for (std::string* s : {&species, &slot, &name, &source, &genome})
		if (!std::getline(in, *s, '|'))
			break;
	for (char& c : name)
		c = (char)std::tolower((unsigned char)c);
	for (char& c : genome)
		c = (char)std::tolower((unsigned char)c);
	return name.find("frog") != std::string::npos || genome.rfind("frog", 0) == 0;
}

bool bornTo(int species, int slot) {
	if (species != 0 || engine.version != 2)
		return false;
	static std::map<int, bool> installed; // the player's own norn breeds, by slot: a frog's or not
	static unsigned seen = ~0u;
	if (breedFilesChangedSince(seen)) {
		installed.clear();
		std::ifstream in(getUserDataDir() / "breeds.txt");
		for (std::string line; std::getline(in, line);)
			if (line.rfind("0|", 0) == 0)
				if (const size_t end = line.find('|', 2); end != std::string::npos)
					installed[breedSlotFromName(line.substr(2, end - 2))] = frogLine(line);
	}
	const auto it = installed.find(slot);
	return it != installed.end() ? it->second : slot == breedSlotFromName("l"); // (C2's own frog norn)
}

int breedStyle(int species, int slot) {
	if (const std::string chosen = readPlayerSetting(breedKey(species, slot)); !chosen.empty())
		return styleFromKey(chosen);
	const BreedTraits::Traits* made = BreedTraits::of(species, slot); // (BreedTraits.h)
	if (made && made->hops > 0)
		return made->hops;
	return bornTo(species, slot) ? FROG : -1;
}

void setBreedStyle(int species, int slot, int style) {
	writePlayerSetting(breedKey(species, slot), style < 0 ? "unset" : styleKey(style));
}

void forgetBreed(int species, int slot) {
	forgetPlayerSetting(breedKey(species, slot));
}

void breedMoved(int fromSpecies, int fromSlot, int toSpecies, int toSlot) {
	if (int s = breedStyle(fromSpecies, fromSlot); s >= 0)
		setBreedStyle(toSpecies, toSlot, s); // (the old slot keeps its own, for creatures hatched before)
}

std::vector<Agent*> livingOfBreed(int species, int slot) {
	std::vector<Agent*> out;
	for (auto& a : world.agents) {
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		if (!c || !c->isAlive() || !c->getGenome())
			continue;
		const Source s = geneOf(a.get()).source;
		if (s != NO_RECORD && s != BY_BREED)
			continue;
		if (auto* l = legsOf(*c->getGenome()); l && geneBreedSpecies(l->species) == species && geneBreedSlot(l->species, l->variant) == slot)
			out.push_back(a.get());
	}
	return out;
}

int giveToLiving(int species, int slot, int style) {
	int n = 0;
	for (Agent* a : livingOfBreed(species, slot)) {
		give(monikerOf(a), (Style)std::clamp(style, 0, STYLE_COUNT - 1), BY_BREED);
		n++;
	}
	return n;
}

Gene geneOf(const std::string& moniker) {
	auto it = s_genes.find(moniker);
	return it != s_genes.end() ? it->second : Gene();
}

Gene geneOf(Agent* creature) {
	return s_genes.empty() ? Gene() : geneOf(monikerOf(creature));
}

void give(const std::string& moniker, Style style, Source source) {
	if (moniker.empty())
		return;
	Gene g;
	g.copy = {style, style};
	g.source = source;
	s_genes[moniker] = g;
	if (watching())
		fmt::print("* WATCH HOPS t{} {}: {}\n", world.tickcount, moniker, describe(g));
}

void setGene(const std::string& moniker, const Gene& gene) {
	s_genes[moniker] = gene;
}

Gene conceive(const std::string& mum, const std::string& dad, bool remade) {
	const Gene m = geneOf(mum), d = geneOf(dad);
	if (remade)
		return m; // (the same creature: as it was)
	if (m.source == NO_RECORD && d.source == NO_RECORD)
		return Gene(); // (no hopping in the family)
	const Gene g = cross(m, d, toss);
	if (watching())
		fmt::print("* WATCH HOPS conceived by {} and {}: {}\n", mum, dad, describe(g));
	return g;
}

void conceived(const std::string& child, const Gene& gene) {
	if (!child.empty() && gene.source != NO_RECORD)
		s_unborn[child] = gene;
}

void hatched(const std::string& genome, const std::string& moniker) {
	auto it = s_unborn.find(genome);
	if (it == s_unborn.end())
		return;
	const Gene g = it->second;
	s_genes[moniker] = g;
	s_unborn.erase(it);
	if (g.power() > 0)
		Achievements::note("spring_in_their_step", moniker);
}

void risen(const std::string& moniker, const std::string& was) {
	if (auto it = s_genes.find(was); it != s_genes.end() && moniker != was) {
		const Gene g = it->second;
		s_genes[moniker] = g;
	}
}

std::string describe(const Gene& gene) {
	static const char* const kinds[STYLE_COUNT] = {"no hopping", "little hops", "frog leaps", "kangaroo bounds", "little hops, and bounds in a hurry"};
	const float p = gene.power();
	if (p <= 0)
		return "No hopping in their genes.";
	std::string s = fmt::format("{} hopper ({} of two copies): {}", p >= 1 ? "Strong" : "Weak", p >= 1 ? "two" : "one", kinds[gene.style()]);
	if (gene.carried() != NONE)
		s += fmt::format(". They also carry {}, unseen", kinds[gene.carried()]);
	return s + ".";
}

// A creature new to the world (hatched, imported, thawed, made by a script)
// with no hopping gene on record, of a breed with a setting, is given it, as
// Flight::tick gives flight. Those already here when the world loaded, or when
// the setting was made, are not (the Hatchery asks about them).
void tick() {
	if (engine.version != 2 || !world.history || world.tickcount % 10 != 0)
		return;
	for (Agent* a : world.creaturesNow()) {
		oldCreature* c = a && !a->isDying() ? creatureOf(a) : nullptr;
		if (!c || !c->getGenome())
			continue;
		const std::string mon = world.history->findMoniker(c->getGenome());
		if (mon.empty() || !s_here.insert(mon).second || s_genes.count(mon))
			continue;
		if (auto* l = legsOf(*c->getGenome())) {
			const int species = geneBreedSpecies(l->species), slot = geneBreedSlot(l->species, l->variant);
			if (!s_looked && !(bornTo(species, slot) && readPlayerSetting(breedKey(species, slot)).empty()))
				continue; // (frogs here already are given it too: no one has chosen otherwise)
			if (const int s = breedStyle(species, slot); s >= 0)
				give(mon, (Style)s, BY_BREED);
		}
	}
	s_looked = true;
}

void reset() {
	s_genes.clear();
	s_unborn.clear();
	s_here.clear();
	s_looked = false;
}

// hop-gene MONIKER SHOWN SOURCE COPY COPY
void save(std::ostream& out) {
	auto line = [&](const char* key, const std::string& who, const Gene& g) {
		out << key << " " << who << " " << g.shown << " " << (int)g.source << " " << styleKey(g.copy[0]) << " " << styleKey(g.copy[1]) << "\n";
	};
	for (auto& [mon, g] : s_genes)
		line("hop-gene", mon, g);
	for (auto& [name, g] : s_unborn)
		line("hop-unborn", name, g);
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "hop-gene" && key != "hop-unborn")
		return false;
	std::string who, a, b;
	Gene g;
	int source = 0;
	if (!(l >> who >> g.shown >> source >> a >> b))
		return true; // (a broken line: left out)
	g.copy = {(Style)std::max(0, styleFromKey(a)), (Style)std::max(0, styleFromKey(b))};
	g.shown = std::clamp(g.shown, 0, 1);
	g.source = (Source)std::clamp(source, (int)INHERITED, (int)BY_BREED);
	(key == "hop-gene" ? s_genes : s_unborn)[who] = g;
	return true;
}

// ---- the hops ----

// (from the animations the owner chose: previews/hopping, "legs a step
// apart". A tick is a tenth of a second.)
const Shape& shape(int kind) {
	static const Shape shapes[KINDS] = {
		{{{CROUCH, 1}, {PUSH, 1}}, {{AIR, 1}, {TOUCH, 1}}, 22, 9, 0.35f},
		{{{LAND, 1}, {DEEP, 6}, {PUSH, 1}}, {{PUSH, 1}, {TUCK, 3}, {REACH, 1}, {TOUCH, 1}}, 92, 40, 0.5f},
		{{{LAND, 1}, {PUSH, 1}}, {{PUSH, 1}, {AIR, 2}, {TOUCH, 1}}, 52, 24, 0.3f}};
	return shapes[std::clamp(kind, 0, KINDS - 1)];
}

int kindFor(int style, bool hurry) {
	switch (style) {
		case FROG: return LEAP;
		case KANGAROO: return BOUND;
		case MIXED: return hurry ? BOUND : SMALL;
		default: return SMALL;
	}
}

// Each part's own four pictures go the same way round in every breed (0 the
// furthest back or down ... 3 the furthest forward), so a pose is given by
// them and not by angles: the leading leg is then a picture ahead of the
// other whatever a breed's joints say, and the arms swing the other way.
std::array<uint8_t, 14> pictures(int pose, bool leftLeads) {
	struct Side {
		uint8_t thigh, shin, foot, arm, hand;
	};
	struct Whole {
		uint8_t body, tail, tip;
		Side lead, trail;
	};
	static const Whole poses[POSES] = {
		{2, 3, 1, {3, 1, 2, 0, 0}, {2, 1, 2, 1, 1}}, // CROUCH
		{1, 3, 1, {3, 1, 2, 0, 0}, {2, 0, 1, 1, 1}}, // DEEP
		{2, 3, 1, {1, 1, 0, 1, 2}, {0, 2, 0, 2, 2}}, // PUSH
		{2, 2, 1, {2, 1, 1, 1, 2}, {1, 1, 0, 2, 2}}, // AIR
		{2, 2, 1, {3, 1, 1, 1, 1}, {2, 1, 0, 2, 2}}, // TUCK
		{3, 2, 1, {3, 2, 3, 1, 1}, {2, 2, 2, 2, 2}}, // REACH
		{2, 3, 1, {2, 2, 2, 1, 1}, {2, 1, 2, 2, 2}}, // TOUCH
		{2, 3, 1, {3, 1, 2, 0, 1}, {2, 1, 2, 1, 1}}}; // LAND
	const Whole& w = poses[std::clamp(pose, 0, POSES - 1)];
	const Side &l = leftLeads ? w.lead : w.trail, &r = leftLeads ? w.trail : w.lead;
	return {w.body, 2, l.thigh, r.thigh, l.arm, r.arm, w.tail, l.shin, r.shin, l.hand, r.hand, l.foot, r.foot, w.tip};
}

float sizeOf(float leg) {
	constexpr float ADULT_LEG = 56; // px: a stock adult norn's
	return std::clamp(leg / ADULT_LEG, 0.35f, 1.5f);
}

float vigor(float power, int stage) {
	return (power < 1 ? 0.72f : 1.0f) * (stage >= senile ? 0.7f : stage == old ? 0.85f : 1.0f);
}

float arc(float high, float u) {
	return 4 * high * u * (1 - u);
}

} // namespace Hopping

/* vim: set noet: */
