/*
 *  Flight.cpp
 *  openc2e (Zeetures)
 */

#include "Flight.h"
#include "creatures/NewVerbs.h"

#include "Achievements.h"
#include "Agent.h"
#include "BreedSlots.h"
#include "BreedTraits.h"
#include "CreatureAgent.h"
#include "CreatureSpeech.h" // readPlayerSetting
#include "Engine.h"
#include "SkeletalCreature.h"
#include "World.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"
#include "oldCreature.h"
#include "common/devenv.h"

#include <algorithm>
#include <ctime>
#include <fmt/format.h>
#include <map>
#include <random>
#include <set>

namespace Flight {

namespace {

const char* const NAMES[STYLE_COUNT] = {"Cannot fly", "Wingless", "Wings on the body", "Wings for arms"};
const char* const KEYS[STYLE_COUNT] = {"none", "wingless", "body-wings", "arm-wings"};

std::map<std::string, Gene> s_genes; // by moniker
std::map<std::string, Gene> s_unborn; // by the child's genome name
std::set<std::string> s_here; // creatures seen in the world since it loaded
bool s_looked = false;

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_FLIGHT") != nullptr;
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

std::shared_ptr<genomeFile> genomeOf(const std::string& moniker) {
	if (!world.history || moniker.empty())
		return nullptr;
	std::shared_ptr<genomeFile> g;
	if (world.history->hasMoniker(moniker))
		g = world.history->getMoniker(moniker).genome.lock();
	if (!g)
		g = world.history->goneGenome(moniker);
	if (!g) {
		try {
			g = world.loadGenome(moniker);
		} catch (std::exception&) {
		}
	}
	return g;
}

// the part whose breed says whether a creature is of a breed with this
// style: the one with the wings, else the head (as the kits name breeds)
int partFor(int style) {
	return style == BODY_WINGS ? 1 : style == ARM_WINGS ? 3 : 0;
}

bool ofBreed(genomeFile& g, int part, int species, int slot) {
	for (auto& gp : g.genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()); a && a->part == part)
			return geneBreedSpecies(a->species) == species && geneBreedSlot(a->species, a->variant) == slot;
	return false;
}

std::string breedKey(int species, int slot) {
	return fmt::format("flight-breed-{}-{}", species, breedSlotName(slot));
}

// the setting of the breed this creature is of, or -1
int settingFor(genomeFile& g) {
	// (each part's breed asked for, the wings' first)
	for (int part : {1, 3, 0})
		for (auto& gp : g.genes) {
			auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get());
			if (!a || a->part != part)
				continue;
			const int s = breedStyle(geneBreedSpecies(a->species), geneBreedSlot(a->species, a->variant));
			if (s >= 0 && partFor(s) == part)
				return s;
			break;
		}
	return -1;
}

void refresh(const std::string& mon) {
	if (!world.history || !world.history->hasMoniker(mon))
		return;
	if (watching())
		fmt::print("* WATCH FLIGHT t{} {}: {}\n", world.tickcount, mon, describe(s_genes[mon]));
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
	const bool a = g.copy[0].style != NONE, b = g.copy[1].style != NONE;
	// (one flight copy: it shows; two, or none: either)
	g.shown = a != b ? (b ? 1 : 0) : (coin() ? 1 : 0);
	return g;
}

bool on() {
	return readPlayerSetting("flight") == "1"; // (off by default)
}

void setOn(bool o) {
	writePlayerSetting("flight", o ? "1" : "0");
	NewVerbs::syncComputers(); // ("fly" on the verb computer)
}

int breedStyle(int species, int slot) {
	if (const std::string chosen = readPlayerSetting(breedKey(species, slot)); !chosen.empty())
		return styleFromKey(chosen);
	const BreedTraits::Traits* made = BreedTraits::of(species, slot); // (BreedTraits.h)
	return made && made->flight > 0 ? made->flight : -1;
}

void setBreedStyle(int species, int slot, int style) {
	writePlayerSetting(breedKey(species, slot), style < 0 ? "unset" : styleKey(style));
}

void forgetBreed(int species, int slot) {
	forgetPlayerSetting(breedKey(species, slot));
}

void breedMoved(int fromSpecies, int fromSlot, int toSpecies, int toSlot) {
	if (int s = breedStyle(fromSpecies, fromSlot); s >= 0) {
		setBreedStyle(toSpecies, toSlot, s); // (the old slot keeps its own, for creatures hatched before)
	}
}

std::vector<Agent*> livingOfBreed(int species, int slot, int style) {
	std::vector<Agent*> out;
	for (auto& a : world.agents) {
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		if (!c || !c->isAlive() || !c->getGenome())
			continue;
		const Source s = geneOf(a.get()).source;
		if (s != NO_RECORD && s != BY_BREED)
			continue;
		if (ofBreed(*c->getGenome(), partFor(style), species, slot))
			out.push_back(a.get());
	}
	return out;
}

int giveToLiving(int species, int slot, int style) {
	int n = 0;
	for (Agent* a : livingOfBreed(species, slot, style)) {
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
	Look look;
	if (auto genome = genomeOf(moniker))
		look = lookOf(*genome);
	g.copy = {Copy{style, look}, Copy{style, look}};
	g.source = source;
	s_genes[moniker] = g;
	refresh(moniker);
}

void setGene(const std::string& moniker, const Gene& gene) {
	s_genes[moniker] = gene;
}

Look lookOf(genomeFile& genome) {
	Look l;
	for (auto& gp : genome.genes) {
		auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get());
		if (a && a->part == 1 && l.bodySlot < 0)
			l.bodySpecies = a->species, l.bodySlot = a->variant;
		if (a && a->part == 3 && l.armSlot < 0)
			l.armSpecies = a->species, l.armSlot = a->variant;
	}
	return l;
}

int dress(genomeFile& genome, const Look& look) {
	int n = 0;
	auto set = [&](creatureAppearanceGene* a, int species, int slot) {
		if (slot < 0 || species < 0 || (a->species == species && a->variant == slot))
			return;
		a->species = (decltype(a->species))species;
		a->variant = (decltype(a->variant))slot;
		n++;
	};
	for (auto& gp : genome.genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get())) {
			if (a->part == 1)
				set(a, look.bodySpecies, look.bodySlot);
			else if (a->part == 3)
				set(a, look.armSpecies, look.armSlot);
		}
	return n;
}

Gene conceive(genomeFile& child, const std::string& mum, const std::string& dad, bool remade) {
	Gene m = geneOf(mum), d = geneOf(dad);
	if (remade)
		return m; // (the same creature: as it was, with the look it has)
	if (m.source == NO_RECORD && d.source == NO_RECORD)
		return Gene(); // (no flight in the family: nothing touched)
	// a parent with nothing on record: two ordinary copies, of its own look
	auto ordinary = [](Gene& g, const std::string& who) {
		if (g.source != NO_RECORD)
			return;
		if (auto genome = genomeOf(who))
			g.copy[0].look = g.copy[1].look = lookOf(*genome);
	};
	ordinary(m, mum);
	ordinary(d, dad);
	Gene g = cross(m, d, toss);
	const int changed = dress(child, g.copy[g.shown].look);
	if (watching())
		fmt::print("* WATCH FLIGHT conceived by {} and {}: {}; {} appearance gene{} changed to match\n", mum, dad, describe(g), changed, changed == 1 ? "" : "s");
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
	if (g.power() > 0) {
		Achievements::note("born_to_fly", moniker);
		if (g.carried() != NONE)
			Achievements::note("two_ways_to_fly", moniker);
	}
	refresh(moniker);
}

void risen(const std::string& moniker, const std::string& was) {
	if (auto it = s_genes.find(was); it != s_genes.end() && moniker != was) {
		const Gene g = it->second;
		s_genes[moniker] = g;
	}
}

std::string describe(const Gene& gene) {
	static const char* const kinds[STYLE_COUNT] = {"no flight", "wingless flight", "flight by the wings on their body", "flight by their winged arms"};
	const float p = gene.power();
	if (p <= 0)
		return "No flight in their genes.";
	std::string s = p >= 1 ? "Full flight" : "Weak flight";
	s += fmt::format(" ({} of two copies): {}", p >= 1 ? "two" : "one", kinds[gene.style()]);
	if (gene.carried() != NONE)
		s += fmt::format(". They also carry {}, unseen", kinds[gene.carried()]);
	return s + ".";
}

// A creature new to the world (hatched, imported, thawed, made by a script)
// with no flight gene on record, of a breed with a setting, is given it. Those
// already here when the world loaded, or when the setting was made, are not
// (the Hatchery asks about them).
// developer aid: OPENC2E_FLIGHT_CENSUS=N prints, every N ticks, how the
// world and its fliers do: processor time a tick, those living and how many
// are fliers, in the air (and the longest any has been), flights since it
// started, skill and strength, and the means of their drives, to compare a
// world with flight to the same one without.
static void census(int every) {
	static std::map<unsigned int, unsigned int> since; // in the air from this tick, by unid
	static std::map<unsigned int, std::pair<unsigned int, unsigned int>> flown; // flights at first and now, by unid
	static std::clock_t before = std::clock();
	static unsigned int longest = 0, airTicks = 0, creatureTicks = 0;
	const bool report = world.tickcount % every == 0;
	int living = 0, fliers = 0, aloft = 0, asleep = 0, stuck = 0, styles[STYLE_COUNT] = {};
	float skill = 0, strength = 0, drives[17] = {};
	for (Agent* a : world.creaturesNow()) {
		auto* sk = dynamic_cast<SkeletalCreature*>(a);
		oldCreature* c = sk ? creatureOf(a) : nullptr;
		if (!c || !c->isAlive())
			continue;
		living++, creatureTicks++;
		const unsigned int id = a->getUNID();
		if (sk->flying()) {
			const unsigned int from = since.emplace(id, world.tickcount).first->second, up = world.tickcount - from;
			aloft++, airTicks++, longest = std::max(longest, up), stuck += up > 1500;
		} else
			since.erase(id);
		flown.emplace(id, std::make_pair(c->flights, c->flights)).first->second.second = c->flights;
		if (!report)
			continue;
		asleep += c->isAsleep();
		if (const int s = geneOf(a).style(); s != NONE)
			fliers++, styles[s]++, skill += c->flySkill, strength += c->flyEnergy;
		for (int d = 0; d < 17; d++)
			drives[d] += c->getDrive(d);
	}
	if (!report)
		return;
	unsigned int flights = 0, flew = 0;
	for (auto& [id, f] : flown)
		flights += f.second - f.first, flew += f.second > f.first;
	std::string means;
	for (float d : drives)
		means += fmt::format(" {:.0f}", d / std::max(1, living));
	const std::clock_t now = std::clock();
	fmt::print("* FLIGHT CENSUS t{} cpu {:.2f} ms/tick; living {} asleep {} fliers {} ({}/{}/{}); aloft {} ({:.2f}% of the time), longest {}, stuck {}; flights {} by {}; skill {:.2f} strength {:.2f}; drives{}\n", world.tickcount,
		1000.0 * (now - before) / CLOCKS_PER_SEC / every, living, asleep, fliers, styles[1], styles[2], styles[3], aloft, 100.0f * airTicks / std::max(1u, creatureTicks), longest, stuck, flights, flew,
		skill / std::max(1, fliers), strength / std::max(1, fliers), means);
	before = now, longest = airTicks = creatureTicks = 0;
}

void tick() {
	if (static const int every = devenv("OPENC2E_FLIGHT_CENSUS") ? std::max(1, atoi(devenv("OPENC2E_FLIGHT_CENSUS"))) : 0; every && engine.version == 2)
		census(every);
	if (engine.version != 2 || !world.history || world.tickcount % 10 != 0)
		return;
	for (auto& a : world.agents) {
		oldCreature* c = a && !a->isDying() ? creatureOf(a.get()) : nullptr;
		if (!c || !c->getGenome())
			continue;
		const std::string mon = world.history->findMoniker(c->getGenome());
		if (mon.empty() || !s_here.insert(mon).second || !s_looked || s_genes.count(mon))
			continue;
		if (const int s = settingFor(*c->getGenome()); s >= 0)
			give(mon, (Style)s, BY_BREED);
	}
	s_looked = true;
}

void reset() {
	s_genes.clear();
	s_unborn.clear();
	s_here.clear();
	s_looked = false;
}

// flight-gene MONIKER SHOWN SOURCE, then for each copy: its kind and look
// (body species, slot, arm species, slot: the appearance genes' bytes)
void save(std::ostream& out) {
	auto line = [&](const char* key, const std::string& who, const Gene& g) {
		out << key << " " << who << " " << g.shown << " " << (int)g.source;
		for (auto& c : g.copy)
			out << " " << styleKey(c.style) << " " << c.look.bodySpecies << " " << c.look.bodySlot << " " << c.look.armSpecies << " " << c.look.armSlot;
		out << "\n";
	};
	for (auto& [mon, g] : s_genes)
		line("flight-gene", mon, g);
	for (auto& [name, g] : s_unborn)
		line("flight-unborn", name, g);
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "flight-gene" && key != "flight-unborn")
		return false;
	std::string who;
	Gene g;
	int source = 0;
	if (!(l >> who >> g.shown >> source))
		return true;
	for (auto& c : g.copy) {
		std::string style;
		if (!(l >> style >> c.look.bodySpecies >> c.look.bodySlot >> c.look.armSpecies >> c.look.armSlot))
			return true; // (a broken line: left out)
		c.style = (Style)std::max(0, styleFromKey(style));
	}
	g.shown = std::clamp(g.shown, 0, 1);
	g.source = (Source)std::clamp(source, (int)INHERITED, (int)BY_BREED);
	(key == "flight-gene" ? s_genes : s_unborn)[who] = g;
	return true;
}

} // namespace Flight

/* vim: set noet: */
