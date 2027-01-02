/*
 *  Nature.cpp
 *  openc2e
 *
 *  Temperament, mind, and the ways of a kind, as genes: see Nature.h.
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

#include "creatures/Nature.h"

#include "Engine.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/BreedTraits.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Kinds.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fmt/core.h>
#include <map>
#include <ostream>

namespace Nature {

namespace {

using Pair = std::array<float, 2>; // the mother's copy, the father's
struct Genes {
	std::array<std::array<Pair, GENES_EACH>, TRAITS> trait{}; // each copy N(0, 1) among all creatures
	std::array<Pair, WAYS> way{}; // strengths
	std::array<Pair, PATCHES> patch{}; // each copy even over 0-1
};
struct Unborn {
	Genes genes;
	std::array<float, TRAITS> z{}; // what it grows into
};
std::map<std::string, Genes> s_genes; // by moniker
std::map<std::string, Unborn> s_unborn; // by the child's genome name
std::map<std::string, std::array<float, TRAITS>> s_grown; // hatched, not yet settled

std::array<int, PATCHES> s_trying{-1, -1, -1, -1, -1, -1, -1, -1};

constexpr float TRAIT_MUTATION = 0.005f; // a copy: made anew
constexpr float WAY_MUTATION = 0.005f; // a copy: nudged by WAY_NUDGE (standard deviation)
constexpr float WAY_NUDGE = 0.35f;
constexpr float WAY_SPREAD = 0.2f; // between founders of a kind
constexpr float WAY_FAINT = 0.1f; // under it, nothing shows

struct WayInfo {
	const char *key, *name;
	std::array<float, 5> usual; // by Kind
	const char* says;
};
const WayInfo WAY[WAYS] = {
	{"lair-by-day", "Lairs by day", {0, 1, 0, 0, 0}, "Lies up at the grendels' lair by day."},
	{"night-prowler", "Night prowler", {0, 1, 0, 0, 0}, "Prowls after norns at night, when bored."},
	{"ettin-bully", "Bullies ettins", {0, 1, 0, 0, 0}, "Goes after ettins at night, when angry."},
	{"egg-thief", "Steals eggs", {0, 1, 0, 0, 0}, "Takes eggs they find to the lair."},
	{"night-waker", "Wakes at night", {0, 1, 0, 0, 0}, "Wide awake in the dark, and drowsy by day."},
	{"lair-by-night", "Lairs at night", {0, 0, 1, 0, 0}, "Goes home to the grendels' lair at night."},
	{"pack", "Runs in a pack", {0, 0, 1, 0, 0}, "Follows the pack, when lonely."},
	{"hunter", "Hunts the weak", {0, 0, 1, 0, 0}, "Goes for the weak, the young, and the ill, when hungry."},
	{"crowd-wary", "Fears crowds", {0, 0, 1, 0, 0}, "Runs from a crowd of norns."},
	{"egg-guard", "Guards eggs", {0, 0, 1, 0, 0}, "Mothers stay near the eggs."},
	{"word-gift", "Quick talker", {0, 0, 1, 0, 0}, "Learns words quickly."},
	{"warm-heart", "Warm-hearted", {0, 0, 1, 0, 0}, "Easily won over by kindness."},
	{"scavenger", "Scavenges", {0, 0, 1, 1, 0}, "A scavenger: drawn to the dead, when hungry."},
	{"food-thief", "Steals food", {0, 0, 1, 1, 0}, "A thief: snatches food by day, and carries it off to the lair."},
	{"loner", "A loner", {0, 0, 0, 1, 0}, "A loner: keeps away from norns and grendels, when crowded."},
	{"ettin-company", "Likes ettins", {0, 0, 0, 1, 0}, "Seeks out ettins, when lonely."},
	{"hand-deaf", "Heeds no hand", {0, 0, 0, 1, 0}, "Deaf to the hand: learns no words from it, and takes no orders."},
	{"lone-eggs", "Lone eggs", {0, 0, 0, 1, 0}, "Mostly barren: now and then a grown female lays a lone egg of their own."},
	{"germ-carrier", "Carries germs", {0, 1, 1, 0, 0}, "Carries germs without falling ill, and spreads them."},
	{"own-kind-kiss", "Born courting", {0, 1, 1, 0, 1}, "Knows from birth how to court their own kind."},
	{"hoarder", "Hoards", {0, 0, 0, 0, 1}, "Gathers gadgets and toys, and leaves them in a hoard somewhere quiet."},
	{"egg-keeper", "Minds eggs", {0, 0, 0, 0, 1}, "Carries eggs left lying about to the incubator."},
	{"feeder", "Feeds others", {0, 0, 0, 0, 1}, "Carries food to where creatures are hungry."},
	{"norn-company", "Likes norns", {0, 0, 0, 0, 1}, "Seeks out norns, when lonely."},
	{"crowd-leaver", "Leaves crowds", {0, 0, 0, 0, 1}, "Leaves a crowd."},
	{"grendel-shy", "Shuns grendels", {0, 0, 0, 0, 1}, "Keeps away from grendels."},
	{"machine-minder", "Minds machines", {0, 0, 0, 0, 1}, "Drawn to machines, and switches them on."},
	{"company-sense", "Reads the room", {1, 1, 1, 1, 1}, "Learns what goes well with friends near, and what goes badly when outnumbered."},
	{"sign-sense", "Sees signs", {1, 1, 1, 1, 1}, "Thinks that what they did just before something good happened is what did it."},
	{"open-kinds", "Open to other kinds", {1, 1, 1, 1, 1}, "Slowly takes to creatures of other kinds that leave them in peace."},
	{"dance-love", "Likes to dance", {1, 1, 1, 1, 1}, "Likes to dance."},
};

uint32_t hashOf(const std::string& s) { // (FNV-1a, its bits stirred: the same on every system)
	uint32_t h = 2166136261u;
	for (unsigned char c : s)
		h = (h ^ c) * 16777619u;
	h ^= h >> 16, h *= 0x7feb352du;
	h ^= h >> 15, h *= 0x846ca68bu;
	return h ^ h >> 16;
}

// chance that comes out the same for the same words, on every system
struct Chance {
	uint32_t s;
	explicit Chance(const std::string& words)
		: s(hashOf(words) | 1u) {}
	float even() { // 0-1
		s ^= s << 13, s ^= s >> 17, s ^= s << 5;
		return (float)((s >> 8) / 16777216.0);
	}
	float normal() {
		const float u = std::max(1e-7f, even()), v = even();
		return std::sqrt(-2.0f * std::log(u)) * std::cos(6.2831853f * v);
	}
};

float clip(float z) {
	return std::clamp(z, -2.0f, 2.0f);
}

// temperament's traits, from the shared part and each one's own (as
// Temperaments' own draw has them)
void compose(std::array<float, TRAITS>& own) {
	for (int i = 0; i < NUM_TRAITS; i++)
		own[i] = Temperaments::shared(i) * own[PROACTIVE] + std::sqrt(1.0f - Temperaments::shared(i) * Temperaments::shared(i)) * own[i];
	own[TEMPER] -= 0.15f * own[SOCIABILITY];
}

// ... and back: a shared part likely for these, and what each then has of its own
void takeApart(std::array<float, TRAITS>& z, float luck) {
	z[TEMPER] += 0.15f * z[SOCIABILITY];
	float sum = 0, weight = 1;
	for (int i = 0; i < NUM_TRAITS; i++) {
		const float l = Temperaments::shared(i), rest = 1.0f - l * l;
		sum += l * z[i] / rest, weight += l * l / rest;
	}
	z[PROACTIVE] = sum / weight + luck / std::sqrt(weight);
	for (int i = 0; i < NUM_TRAITS; i++)
		z[i] = (z[i] - Temperaments::shared(i) * z[PROACTIVE]) / std::sqrt(1.0f - Temperaments::shared(i) * Temperaments::shared(i));
}

// what each trait's genes come to, temperament's put together
std::array<float, TRAITS> scores(const Genes& g) {
	std::array<float, TRAITS> z{};
	for (int t = 0; t < TRAITS; t++) {
		for (auto& p : g.trait[t])
			z[t] += p[0] + p[1];
		z[t] /= std::sqrt(2.0f * GENES_EACH);
	}
	compose(z);
	return z;
}

// what a creature of these genes grows into: a part theirs, the rest chance
std::array<float, TRAITS> grow(const Genes& g, Chance chance) {
	std::array<float, TRAITS> z = scores(g), luck{};
	for (float& l : luck)
		l = chance.normal();
	compose(luck);
	for (int t = 0; t < TRAITS; t++) {
		const float h2 = heritability(t);
		z[t] = clip(std::sqrt(h2) * z[t] + std::sqrt(1.0f - h2) * luck[t]);
	}
	return z;
}

// a founder's genes: its kind's ways, and traits by chance, or such as fit
// what it is (z), as likely as they were to give it (always: what all of its
// breed or kind have of a trait, which is all genes)
Genes founder(const std::string& moniker, Kind kind, const std::array<float, TRAITS>* z, const std::array<float, TRAITS>& always = {}, const BreedTraits::Traits* breed = nullptr) {
	Genes g;
	Chance traits(moniker + "/traits"), ways(moniker + "/ways"), patches(moniker + "/patches");
	for (auto& t : g.trait)
		for (auto& p : t)
			for (float& c : p)
				c = traits.normal();
	if (z) {
		std::array<float, TRAITS> want{}, luck{};
		for (float& l : luck)
			l = traits.normal();
		compose(luck);
		for (int t = 0; t < TRAITS; t++) {
			const float h2 = heritability(t);
			want[t] = std::sqrt(h2) * ((*z)[t] - always[t]) + std::sqrt(1.0f - h2) * luck[t] + always[t] / std::sqrt(h2);
		}
		takeApart(want, traits.normal());
		for (int t = 0; t < TRAITS; t++) { // (its copies, moved together)
			float sum = 0;
			for (auto& p : g.trait[t])
				sum += p[0] + p[1];
			const float move = (want[t] * std::sqrt(2.0f * GENES_EACH) - sum) / (2 * GENES_EACH);
			for (auto& p : g.trait[t])
				p[0] += move, p[1] += move;
		}
	}
	for (int w = 0; w < WAYS; w++) {
		float usual = WAY[w].usual[kind];
		if (breed)
			if (auto it = breed->ways.find(WAY[w].key); it != breed->ways.end())
				usual = it->second;
		for (float& c : g.way[w])
			c = usual * std::clamp(1.0f + WAY_SPREAD * ways.normal(), 0.5f, 1.5f);
	}
	for (int i = 0; i < PATCHES; i++)
		for (float& c : g.patch[i]) {
			c = patches.even();
			if (breed && breed->patches[i] >= 0) // (well to one side of any patch's odds)
				c = breed->patches[i] ? 0.05f * c : 1.0f - 0.05f * c;
		}
	return g;
}

oldCreature* livingOne(const std::string& moniker) {
	if (moniker.empty() || !world.history || !world.history->hasMoniker(moniker))
		return nullptr;
	auto* a = dynamic_cast<CreatureAgent*>(world.history->getMoniker(moniker).owner.lock().get());
	return a ? dynamic_cast<oldCreature*>(a->getCreature()) : nullptr;
}

// the brain a founder starts with: growth, resilience
std::array<float, 2> founderBrain(const std::string& moniker, const BreedTraits::Traits* breed) {
	Chance chance(moniker + "/brain");
	std::array<float, 2> z{chance.normal(), chance.normal()};
	if (breed) {
		z[0] = breed->brainGrowth.middle + breed->brainGrowth.spread * z[0];
		z[1] = breed->brainResilience.middle + breed->brainResilience.spread * z[1];
	}
	return {clip(z[0]), clip(z[1])};
}

// how warm a founder likes it
float founderWarmth(const std::string& moniker, const BreedTraits::Traits* breed) {
	const float z = Chance(moniker + "/warmth").normal();
	return clip(breed ? breed->warmth.middle + breed->warmth.spread * z : z);
}

Genes fitted(oldCreature* c, const std::string& moniker, const BreedTraits::Traits* breed = nullptr) {
	std::array<float, TRAITS> z{};
	std::copy(c->temperamentBorn.z.begin(), c->temperamentBorn.z.end(), z.begin());
	std::copy(c->mindGenes.z.begin(), c->mindGenes.z.end(), z.begin() + FIRST_MIND);
	z[SEASON] = c->seasonalZ;
	z[AGEING] = clip((c->lifespanScale - 1.0f) / AGEING_SD);
	// (the brain's start is not kept once it has grown: by chance)
	const auto brain = founderBrain(moniker, breed);
	z[BRAIN_GROWTH] = brain[0], z[BRAIN_RESILIENCE] = brain[1];
	z[WARMTH] = founderWarmth(moniker, breed);
	const Kind kind = kindOf(c->getGenome().get());
	std::array<float, TRAITS> always{};
	if (breed) {
		for (int i = 0; i < NUM_TRAITS; i++)
			always[i] = breed->temperament[i].middle;
		for (int i = 0; i < NUM_MIND_GENES; i++)
			always[FIRST_MIND + i] = breed->mind[i].middle;
		always[SEASON] = breed->season.middle, always[AGEING] = breed->ageing.middle;
		always[BRAIN_GROWTH] = breed->brainGrowth.middle, always[BRAIN_RESILIENCE] = breed->brainResilience.middle;
		always[WARMTH] = breed->warmth.middle;
	}
	if (kind == GROUCHY && always[FIRST_MIND + MG_LEARNING] == 0) // (born quick learners, all of them: Creature.cpp)
		always[FIRST_MIND + MG_LEARNING] = 1;
	return founder(moniker, kind, &z, always, breed);
}

const Genes& genesOf(const std::string& moniker) {
	auto it = s_genes.find(moniker);
	if (it != s_genes.end())
		return it->second;
	if (oldCreature* c = livingOne(moniker))
		return s_genes[moniker] = fitted(c, moniker);
	Kind kind = NORN;
	if (world.history && world.history->hasMoniker(moniker)) // (gone: by the kind in its record)
		kind = world.history->getMoniker(moniker).genus == 2 ? BULBOUS : world.history->getMoniker(moniker).genus == 3 ? ETTIN : NORN;
	return s_genes[moniker] = founder(moniker, kind, nullptr);
}

float strengthOf(const Pair& p) {
	const float v = std::clamp((p[0] + p[1]) / 2.0f, 0.0f, 2.0f);
	return v < WAY_FAINT ? 0.0f : v;
}

const char* const LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void write(std::string& s, float v) { // (-8 to 8, in steps of 1/256: two letters)
	const int n = std::clamp((int)std::lround((v + 8.0f) * 256.0f), 0, 4095);
	s += LETTERS[n >> 6], s += LETTERS[n & 63];
}

// reads as many copies as the words hold; how many that was
template <size_t N>
int readPairs(const std::string& s, std::array<Pair*, N> into) {
	size_t i = 0;
	for (; i < N * 2 && i * 2 + 1 < s.size(); i++) {
		const char *a = std::strchr(LETTERS, s[i * 2]), *b = std::strchr(LETTERS, s[i * 2 + 1]);
		if (!a || !b || !*a || !*b)
			break;
		(*into[i / 2])[i % 2] = (float)((a - LETTERS) << 6 | (b - LETTERS)) / 256.0f - 8.0f;
	}
	return (int)i;
}

std::string written(const Genes& g) {
	std::string s;
	for (auto& t : g.trait)
		for (auto& p : t)
			write(s, p[0]), write(s, p[1]);
	s += " ";
	for (auto& p : g.way)
		write(s, p[0]), write(s, p[1]);
	s += " ";
	for (auto& p : g.patch)
		write(s, p[0]), write(s, p[1]);
	return s;
}

bool read(std::istringstream& l, Genes& g, const std::string& who) {
	std::string traits, ways, patches;
	if (!(l >> traits >> ways >> patches))
		return false;
	std::array<Pair*, TRAITS * GENES_EACH> t{};
	for (int i = 0; i < TRAITS * GENES_EACH; i++)
		t[i] = &g.trait[i / GENES_EACH][i % GENES_EACH];
	std::array<Pair*, WAYS> w{};
	for (int i = 0; i < WAYS; i++)
		w[i] = &g.way[i];
	g.way[COMPANY_SENSE] = g.way[SIGN_SENSE] = g.way[OPEN_KINDS] = g.way[DANCE_LOVE] = {1.0f, 1.0f}; // (every kind has it: those of older saves too)
	std::array<Pair*, PATCHES> p{};
	for (int i = 0; i < PATCHES; i++)
		p[i] = &g.patch[i];
	// (fewer ways than now: an older save, the rest none)
	// (one trait fewer: from before WARMTH, each copy by chance)
	const int copies = readPairs(traits, t);
	if (copies == WARMTH * GENES_EACH * 2) {
		Chance chance(who + "/warmth-genes");
		for (auto& p : g.trait[WARMTH])
			p = {chance.normal(), chance.normal()};
	} else if (copies != TRAITS * GENES_EACH * 2)
		return false;
	return readPairs(ways, w) > 0 && readPairs(patches, p) == PATCHES * 2;
}

} // namespace

const char* wayKey(int w) {
	return w >= 0 && w < WAYS ? WAY[w].key : "";
}

int wayFromKey(const std::string& key) {
	for (int w = 0; w < WAYS; w++)
		if (key == WAY[w].key)
			return w;
	return -1;
}

const char* wayName(int w) {
	return w >= 0 && w < WAYS ? WAY[w].name : "";
}

const char* waySays(int w) {
	return w >= 0 && w < WAYS ? WAY[w].says : "";
}

float usual(Kind k, int w) {
	return w >= 0 && w < WAYS ? WAY[w].usual[k] : 0.0f;
}

Kind kindOf(const genomeFile* g) {
	if (!g)
		return NORN;
	for (auto& gn : g->genes)
		if (auto* genus = dynamic_cast<creatureGenusGene*>(gn.get())) {
			if (genus->genus == 1)
				return Kinds::isC1Genome(g) ? GROUCHY : Kinds::reproGenes(g) ? BONEY : BULBOUS;
			return genus->genus == 2 ? ETTIN : NORN;
		}
	return NORN;
}

// (the seasonal rhythm and the warmth they like are the genes' alone. The
// heritability of temperament and mind is as it was: 0.4, about what
// twin and animal studies find for personality; of length of life, about a
// quarter to a third)
float heritability(int trait) {
	return trait == SEASON || trait == WARMTH ? 1.0f : trait == AGEING ? 0.3f : trait == BRAIN_GROWTH || trait == BRAIN_RESILIENCE ? 0.5f : 0.4f;
}

float geneScore(const std::string& moniker, int trait) {
	return trait < 0 || trait >= TRAITS ? 0.0f : scores(genesOf(moniker))[trait];
}

float wayOf(const std::string& moniker, int w) {
	return w < 0 || w >= WAYS || moniker.empty() ? 0.0f : strengthOf(genesOf(moniker).way[w]);
}

float way(oldCreature* c, int w) {
	if (!c || w < 0 || w >= WAYS || engine.version != 2 || Kinds::off())
		return 0.0f;
	// (asked for every creature and every scent rule: kept for ten seconds)
	if (c->waysRead == 0 || world.tickcount - (c->waysRead - 1) >= 100) {
		const std::string mon = world.history ? world.history->findMoniker(c->getGenome()) : std::string();
		if (mon.empty()) // (not in the world yet: its kind's)
			return WAY[w].usual[kindOf(c->getGenome().get())];
		const Genes& g = genesOf(mon);
		static_assert(WAYS <= std::tuple_size_v<decltype(c->ways)>);
		for (int i = 0; i < WAYS; i++)
			c->ways[i] = strengthOf(g.way[i]);
		c->waysRead = world.tickcount + 1;
	}
	return c->ways[w];
}

void tryingPatches(const std::array<int, PATCHES>& p) {
	s_trying = p;
}

float boneyLean(oldCreature* c) {
	float lean = 0;
	for (int w = 0; w < WAYS; w++)
		if (WAY[w].usual[BONEY] != WAY[w].usual[BULBOUS])
			lean += way(c, w) * (WAY[w].usual[BONEY] > 0 ? 1.0f / 9 : -1.0f / 5); // (nine such ways, and five)
	return lean;
}

float patch(const std::string& moniker, int i) {
	if (i < 0 || i >= PATCHES)
		return 1.0f;
	// ("~...": a look being tried on, no creature: Heredity.cpp lookForCopies)
	const bool trying = !moniker.empty() && moniker[0] == '~';
	if (trying && s_trying[i] >= 0)
		return s_trying[i] ? 0.0f : 1.0f;
	const Pair p = trying ? founder(moniker, NORN, nullptr).patch[i] : genesOf(moniker).patch[i];
	const float m = std::clamp((p[0] + p[1]) / 2.0f, 0.0f, 1.0f); // (two even chances' mean: even again)
	return m < 0.5f ? 2.0f * m * m : 1.0f - 2.0f * (1.0f - m) * (1.0f - m);
}

void inherit(const std::string& child, const std::string& mum, const std::string& dad, bool remade, const genomeFile* donor) {
	if (child.empty())
		return;
	Unborn u;
	oldCreature* was = remade ? livingOne(mum) : nullptr;
	if (remade && !mum.empty())
		u.genes = genesOf(mum);
	else {
		const Genes m = mum.empty() ? founder(child + "/mum", NORN, nullptr) : genesOf(mum),
					d = dad.empty() ? founder(child + "/dad", kindOf(donor), nullptr) : genesOf(dad);
		auto pass = [&](const Pair& a, const Pair& b) {
			return Pair{a[rand_bool() ? 1 : 0], b[rand_bool() ? 1 : 0]};
		};
		Chance fresh(child + "/mutation");
		for (int t = 0; t < TRAITS; t++)
			for (int k = 0; k < GENES_EACH; k++) {
				u.genes.trait[t][k] = pass(m.trait[t][k], d.trait[t][k]);
				for (float& c : u.genes.trait[t][k])
					if (rand_float(0, 1) < TRAIT_MUTATION)
						c = fresh.normal();
			}
		for (int w = 0; w < WAYS; w++) {
			u.genes.way[w] = pass(m.way[w], d.way[w]);
			for (float& c : u.genes.way[w])
				if (rand_float(0, 1) < WAY_MUTATION)
					c = std::clamp(c + WAY_NUDGE * fresh.normal(), -0.5f, 2.5f);
		}
		for (int i = 0; i < PATCHES; i++) {
			u.genes.patch[i] = pass(m.patch[i], d.patch[i]);
			for (float& c : u.genes.patch[i])
				if (rand_float(0, 1) < TRAIT_MUTATION)
					c = fresh.even();
		}
	}
	u.z = grow(u.genes, Chance(child + "/growth"));
	if (was) { // (the same creature: what it was born)
		std::copy(was->temperamentBorn.z.begin(), was->temperamentBorn.z.end(), u.z.begin());
		std::copy(was->mindGenes.z.begin(), was->mindGenes.z.end(), u.z.begin() + FIRST_MIND);
		u.z[SEASON] = was->seasonalZ;
		u.z[AGEING] = clip((was->lifespanScale - 1.0f) / AGEING_SD);
	}
	s_unborn[child] = u;
}

void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade, const genomeFile* donor) {
	if (child.empty())
		return;
	inherit(child, mum, dad, remade, donor);
	const Unborn& u = s_unborn[child];
	// beside its genome, where its hatching looks for them
	Temperament t;
	std::copy_n(u.z.begin(), NUM_TRAITS, t.z.begin());
	Temperaments::store(child, t);
	MindGenes mind;
	std::copy_n(u.z.begin() + FIRST_MIND, NUM_MIND_GENES, mind.z.begin());
	MindGeneSet::store(child, mind);
	SeasonalRhythm::store(child, u.z[SEASON]);
}

void hatched(const std::string& genome, const std::string& moniker) {
	auto it = s_unborn.find(genome);
	if (it == s_unborn.end())
		return;
	if (!moniker.empty()) {
		s_genes[moniker] = it->second.genes;
		s_grown[moniker] = it->second.z;
	}
	s_unborn.erase(it);
}

void settle(oldCreature* c, const std::string& moniker) {
	if (!c || moniker.empty())
		return;
	c->waysRead = 0;
	if (auto it = s_grown.find(moniker); it != s_grown.end()) {
		if (!devenv("OPENC2E_NO_LIFE_SPREAD"))
			c->lifespanScale = 1.0f + AGEING_SD * it->second[AGEING];
		if (kindOf(c->getGenome().get()) == NORN)
			for (int w = 0; w < WAYS; w++)
				if (wayOf(moniker, w) >= 0.25f) {
					Achievements::note("runs_in_the_family", moniker);
					break;
				}
	} else
		s_genes[moniker] = fitted(c, moniker, BreedTraits::of(c));
	static const bool watching = devenv("OPENC2E_WATCH_NATURE") != nullptr;
	if (watching) {
		std::string ways;
		for (int w = 0; w < WAYS; w++)
			if (const float v = wayOf(moniker, w); v > 0)
				ways += fmt::format(" {} {:.2f}", WAY[w].key, v);
		fmt::print("* NATURE {} {}: temperament {}; ageing x{:.3f}; ways:{}\n", moniker, s_grown.count(moniker) ? "born" : "founder", Temperaments::toLine(c->temperamentBorn), c->lifespanScale, ways.empty() ? " none" : ways);
	}
}

std::array<float, 2> startingBrain(oldCreature* c, const std::string& moniker) {
	if (const auto it = s_grown.find(moniker); it != s_grown.end())
		return {it->second[BRAIN_GROWTH], it->second[BRAIN_RESILIENCE]};
	return founderBrain(moniker, c ? BreedTraits::of(c) : nullptr);
}

void risen(const std::string& moniker, const std::string& was) {
	if (!moniker.empty() && !was.empty() && moniker != was) {
		const Genes g = genesOf(was); // (a copy: the map may move)
		s_genes[moniker] = g;
	}
}

void reset() {
	s_genes.clear();
	s_unborn.clear();
	s_grown.clear();
}

// nature MONIKER TRAITS WAYS PATCHES; nature-unborn GENOME ... Z, Z, ...
void save(std::ostream& out) {
	for (auto& [m, g] : s_genes)
		out << "nature " << m << " " << written(g) << "\n";
	for (auto& [n, u] : s_unborn) {
		out << "nature-unborn " << n << " " << written(u.genes);
		for (float z : u.z)
			out << " " << fmt::format("{:.3f}", z);
		out << "\n";
	}
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "nature" && key != "nature-unborn")
		return false;
	std::string who;
	Unborn u;
	if (!(l >> who) || !read(l, u.genes, who))
		return true; // (a broken line: left out, and fitted to the creature again)
	if (key == "nature") {
		s_genes[who] = u.genes;
		return true;
	}
	u.z = grow(u.genes, Chance(who + "/growth"));
	for (float& z : u.z)
		if (float v; l >> v)
			z = clip(v);
		else
			break;
	s_unborn[who] = u;
	return true;
}

} // namespace Nature
