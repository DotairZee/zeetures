/*
 * Heredity.cpp
 * openc2e (Zeetures)
 *
 * Zeetures' own inherited genes: see Heredity.h.
 */

#include "Heredity.h"

#include "Agent.h"
#include "World.h"
#include "common/Random.h"
#include "creatures/Achievements.h"
#include "creatures/Nature.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Pigment.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "fileformats/genomeFile.h"
#include "openc2e/GenomeDigests.h"

#include <algorithm>
#include <fmt/core.h>
#include <map>
#include <set>
#include <ostream>

namespace Heredity {

// Rates (owner, 2026-12-17: morphs by rare mutation, spreading through
// families): a new variant arises in about one egg in 2,000 per gene, so
// about one egg in 300 brings a new one of the seven; a founder has about
// one copy in 25 of each recessive morph (one in 12 carries it; one in 600
// shows it), fewer of those that show with one copy.
const std::vector<Locus>& loci() {
	static const std::vector<Locus> all = {
		{"albino", "Albino", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"Snow white all over, whatever their breed; only their eyes keep their colour. Hides every other colour morph.", "colour"},
		{"leucistic", "Leucistic", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"Pale, washed-out colours.", "colour"},
		{"melanistic", "Melanistic", "Dusky", PARTIAL, 0.00025f, 0.012f,
			"Dark, nearly black. One copy makes a creature dusky, two make it melanistic.", "colour"},
		{"erythristic", "Erythristic", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"Reddened colours.", "colour"},
		{"xanthic", "Xanthic", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"Golden-yellow colours.", "colour"},
		// (owner, 2026-12-19: look B of the mock-ups, slate)
		{"axanthic", "Axanthic", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"No yellow or red: slate greys and blues, as in axanthic reptiles and axolotls. Hides reddened and golden colours.", "colour"},
		// (owner, 2026-12-19: look B of the mock-ups, "shaded by region";
		// its tone comes from the tone genes below)
		{"monochrome", "Monochrome", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"One natural tone all over, such as cream, rust, chocolate or slate: darker at the feet, hands and tail tip, lighter on the belly, the eyes and bare skin unchanged. The tone comes from three tone genes, so it runs in families.", "colour"},
		{"piebald", "Piebald", nullptr, RECESSIVE, 0.00025f, 0.04f,
			"White patches: some parts of the body are white, set from birth.", "colour"},
		{"speckled", "Speckled", nullptr, DOMINANT, 0.00025f, 0.008f,
			"A jaguar print on the body, never the face: thick dark rings round a rust-brown middle. Shows with one copy; how bold it is comes from its copies and the print depth gene's, faint to full.", "colour"},
		// (owner, 2026-12-19: style C of the bioluminescent mock-ups; drawn
		// by Starfreckle.h) one copy glows softly, two brighter; as rare as
		// speckled, the other color that shows with one copy
		{"starfreckle", "Starfreckle", nullptr, PARTIAL, 0.00025f, 0.008f,
			"Tiny rings of light along the head, spine and tail and down the arms and legs, as on a firefly or a lanternfish: faint pale marks by day, a soft glow after dark, and a bright surge with a soft light about them when they are frightened or excited. One copy glows softly, two brighter. Shows through every other colour.", "colour"},
		// (owner, 2026-12-18: the print's strength "depending on a gene
		// function") common in founders and unseen on its own: each copy,
		// with each copy of speckled, makes a print a step bolder
		{"printdepth", "Print depth", nullptr, PARTIAL, 0.00025f, 0.35f,
			"How bold a jaguar print is: each copy makes it a step bolder. Unseen without the print.", "pattern"},
		// A monochrome coat's tone (2026-12-19): three recessive genes, as
		// the self colours of cats and rabbits are set by a few genes (B
		// brown, D dilute, O or E red), not one gene with a colour each.
		// Common in founders (half the copies) and unseen without the
		// coat, so every creature passes a tone on: two monochrome
		// parents of one tone share its recessive genes and mostly have
		// young of their tone; a parent that hides one can give another.
		{"tonebrown", "Brown tone", nullptr, RECESSIVE, 0.00025f, 0.5f,
			"Unseen unless the coat is monochrome. Two copies make the tone brown: black to chocolate, slate to ash, rust to fawn, cream to sandy.", "tone"},
		{"tonedilute", "Dilute tone", nullptr, RECESSIVE, 0.00025f, 0.5f,
			"Unseen unless the coat is monochrome. Two copies soften the tone: black to slate, chocolate to ash, rust to cream, fawn to sandy.", "tone"},
		{"tonered", "Red tone", nullptr, RECESSIVE, 0.00025f, 0.5f,
			"Unseen unless the coat is monochrome. Two copies warm the tone: black to rust, chocolate to fawn, slate to cream, ash to sandy.", "tone"},
		// Coats have gifts and drawbacks (CoatEffects.h, 2026-12-31); with
		// this gene a coat is only a colour. No founder has it: it comes by
		// mutation, or from a breed made so in the Breed Builder
		{"plaincoat", "Plain coat", nullptr, DOMINANT, 0.00025f, 0.0f,
			"Their coat is only a colour: it brings none of the gifts and drawbacks a coat can. One copy is enough.", "coat"},
		// Rich milk (owner, 2026-12-19): how much milk a nurser gives
		// (Nursing.h). Uncommon in founders, 0.15 a copy: about 72% of them
		// have none (a modest top-up beside solid food), 26% one copy (more),
		// 2% two (milk a baby can live on), so a world of twenty founders
		// has a few good nursers to breed from and one in two has a rich
		// one; rarer, and most worlds would have no line to build on;
		// commoner, and breeding for it would not matter. A founder whose
		// genome is Kai-type (it digests Milk) always has two copies
		// (founderPair): the Kai Norns' babies live on milk.
		{"richmilk", "Rich milk", nullptr, PARTIAL, 0.00025f, 0.15f,
			"How much milk they give when they nurse a baby. With no copies, a modest top-up beside solid food; one copy gives more; two give milk a baby can live on. Kai Norns are born with two.", "care"},
		// Milk-seeking (owner, 2026-12-30: "build into the kai genome that they
		// seek rich milk as babies--either from kai parents, or from the
		// dispenser"): a hungry baby with it makes for the nearest milk
		// (Nursing::seeksMilk). A Kai-type founder always has two copies
		// (founderPair); no other founder has any.
		{"milkseeking", "Milk-seeking", nullptr, DOMINANT, 0.00025f, 0.0f,
			"As a baby, when hungry, they go looking for milk: a parent who can feed them, a bottle, or the Baby's Milk vendor. One copy is enough. Kai Norns are born with two.", "care"},
		// Hidden weaknesses (late, playtesting, and the owner, 2026-12-29:
		// close breeding should do harm: Inbreeding.h). Founders carry each
		// at twice this rate but never show one (founderPair)
		{"weakimmunity", "Weak immunity", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"They catch illnesses more easily.", "health"},
		{"lowfertility", "Low fertility", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"They seldom conceive.", "health"},
		{"shortlife", "Short life", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"They grow old sooner.", "health"},
		{"weaklegs", "Weak legs", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"They walk slowly.", "health"},
		{"brittlebones", "Brittle bones", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"Falls hurt them more.", "health"},
		{"shortbreath", "Short breath", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"They cannot hold their breath for long under water.", "health"},
		{"slowtongue", "Slow to learn words", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"They need to hear a word more often to learn it.", "health"},
		{"quicktiring", "Tires quickly", nullptr, RECESSIVE, 0.00025f, 0.08f,
			"Walking tires them sooner.", "health"},
	};
	return all;
}

const Locus* findLocus(const std::string& key) {
	for (auto& l : loci())
		if (key == l.key)
			return &l;
	return nullptr;
}

namespace {

using Genotype = std::map<std::string, Pair>; // by locus key
std::map<std::string, Genotype> s_genes; // by moniker
std::map<std::string, Genotype> s_unborn; // by the child's genome name
// the genes the save being read knew of (its heredity-loci line): one of
// these missing from a creature's line has no copies; one the save did not
// know of is rolled as a founder's when first asked for (genotypeOf)
std::set<std::string> s_savedLoci;
using Traits = std::map<std::string, Trait>; // by key
std::map<std::string, Traits> s_traits; // by moniker
std::map<std::string, Traits> s_unbornTraits; // by the child's genome name

uint32_t hashOf(const std::string& s) { // (FNV-1a: the same on every system)
	uint32_t h = 2166136261u;
	for (unsigned char c : s)
		h = (h ^ c) * 16777619u;
	return h;
}

// a Kai-type genome (one that digests Milk, DIGE 194: GenomeDigests.h),
// for the founder rule below; set by the unit tests
bool (*s_kaiCheck)(const std::string&) = nullptr;

bool kaiFounder(const std::string& moniker) {
	if (s_kaiCheck)
		return s_kaiCheck(moniker);
	if (!world.history || moniker.empty())
		return false;
	std::shared_ptr<genomeFile> g;
	int gender = 0;
	if (world.history->hasMoniker(moniker)) {
		g = world.history->getMoniker(moniker).genome.lock();
		gender = world.history->getMoniker(moniker).gender;
	}
	if (!g)
		g = world.history->goneGenome(moniker);
	if (!g) {
		try {
			g = world.loadGenome(moniker);
		} catch (std::exception&) {
		}
	}
	if (!g)
		return false;
	// (by their own sex, if it is known; else either)
	if (gender == 1 || gender == 2)
		return genomeDigests(*g, 194, gender == 2);
	return genomeDigests(*g, 194, true) || genomeDigests(*g, 194, false);
}

// a founder's copies: the same every time for the same moniker, so a
// creature seen before the world is saved is not rolled differently later.
// A Kai-type founder always has two copies of Rich milk (owner, 2026-12-19)
// and of Milk-seeking (2026-12-30): Hatchery eggs, imported creatures and old
// worlds' creatures alike.
bool kaiGene(const Locus& l) {
	return std::string(l.key) == "richmilk" || std::string(l.key) == "milkseeking";
}

Pair founderPair(const std::string& moniker, const Locus& l) {
	if (kaiGene(l) && kaiFounder(moniker))
		return Pair{1, 1};
	Pair p{};
	if (std::string(l.group) == "health") { // (carried unseen, never two)
		p[0] = (hashOf(moniker + "/" + l.key) % 100000) < (uint32_t)(l.founder * 200000) ? 1 : 0;
		return p;
	}
	for (int i = 0; i < 2; i++) {
		const uint32_t h = hashOf(moniker + "/" + l.key + "/" + std::to_string(i));
		p[i] = (h % 100000) < (uint32_t)(l.founder * 100000) ? 1 : 0;
	}
	return p;
}

Genotype& genotypeOf(const std::string& moniker) {
	auto it = s_genes.find(moniker);
	if (it != s_genes.end()) {
		// (a gene added since it was recorded: rolled for it now)
		if (it->second.size() < loci().size())
			for (auto& l : loci())
				if (!it->second.count(l.key))
					it->second[l.key] = founderPair(moniker, l);
		return it->second;
	}
	Genotype& g = s_genes[moniker];
	for (auto& l : loci())
		g[l.key] = founderPair(moniker, l);
	return g;
}

std::string monikerOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	oldCreature* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

bool showsWith(const Locus& l, int n) {
	return l.dominance == RECESSIVE ? n == 2 : n > 0;
}

} // namespace

int copies(const std::string& moniker, const std::string& locus) {
	if (moniker.empty() || !findLocus(locus))
		return 0;
	const Pair& p = genotypeOf(moniker)[locus];
	return p[0] + p[1];
}

int copies(Agent* creature, const std::string& locus) {
	return copies(monikerOf(creature), locus);
}

float strength(const std::string& moniker, const std::string& locus) {
	const Locus* l = findLocus(locus);
	if (!l)
		return 0;
	const int n = copies(moniker, locus);
	if (!showsWith(*l, n))
		return 0;
	return l->dominance == PARTIAL && n == 1 ? 0.5f : 1.0f;
}

float strength(Agent* creature, const std::string& locus) {
	return strength(monikerOf(creature), locus);
}

bool carries(const std::string& moniker, const std::string& locus) {
	const Locus* l = findLocus(locus);
	const int n = copies(moniker, locus);
	return l && n > 0 && !showsWith(*l, n);
}

std::vector<std::string> shownNames(const std::string& moniker, const char* group) {
	std::vector<std::string> out;
	if (moniker.empty())
		return out;
	const bool albino = strength(moniker, "albino") > 0;
	for (auto& l : loci()) {
		if (group && std::string(group) != l.group)
			continue;
		const int n = copies(moniker, l.key);
		if (!showsWith(l, n))
			continue;
		std::string name = l.dominance == PARTIAL && n == 1 && l.partName ? l.partName : l.name;
		if (std::string(l.key) == "speckled")
			name += Morphs::printNote(Morphs::printStrength(moniker));
		if (std::string(l.key) == "monochrome")
			name += fmt::format(" ({})", Morphs::toneOf(moniker).key);
		if (std::string(l.key) == "starfreckle")
			name += n == 1 ? " (soft)" : " (bright)";
		if (std::string(l.key) == "richmilk")
			name += n == 1 ? " (one copy)" : " (two copies)";
		// (its lights show through albino: Starfreckle.h)
		if (albino && std::string(l.key) != "albino" && std::string(l.key) != "starfreckle" && std::string(l.group) == "colour")
			name += " (hidden by albino)";
		out.push_back(name);
	}
	return out;
}

std::vector<std::string> carriedNames(const std::string& moniker, const char* group) {
	std::vector<std::string> out;
	if (moniker.empty())
		return out;
	for (auto& l : loci())
		if ((!group || std::string(group) == l.group) && carries(moniker, l.key))
			out.push_back(l.name);
	return out;
}

// ---- traits -------------------------------------------------------------------

void giveTrait(const std::string& moniker, const std::string& key, Dominance d, long ticks, const std::string& options, int copies) {
	if (moniker.empty() || key.empty())
		return;
	Trait t{key, d, ticks, options, copies > 0 ? std::min(copies, 2) : d == RECESSIVE ? 2 : 1};
	s_traits[moniker][key] = t;
	fmt::print("* HEREDITY: {} given the {} gene for {} ({} cop{})\n", moniker, d == RECESSIVE ? "recessive" : "dominant", key, t.copies, t.copies == 1 ? "y" : "ies");
}

bool takeTrait(const std::string& moniker, const std::string& key) {
	auto it = s_traits.find(moniker);
	if (it == s_traits.end() || !it->second.erase(key))
		return false;
	if (it->second.empty())
		s_traits.erase(it);
	fmt::print("* HEREDITY: {} no longer has the gene for {}\n", moniker, key);
	return true;
}

const Trait* traitOf(const std::string& moniker, const std::string& key) {
	auto it = s_traits.find(moniker);
	if (it == s_traits.end())
		return nullptr;
	auto t = it->second.find(key);
	return t == it->second.end() ? nullptr : &t->second;
}

std::vector<Trait> traitsOf(const std::string& moniker) {
	std::vector<Trait> out;
	if (auto it = s_traits.find(moniker); it != s_traits.end())
		for (auto& [k, t] : it->second)
			out.push_back(t);
	return out;
}

void giveTraitUnborn(const std::string& genome, const Trait& t) {
	if (genome.empty() || t.copies <= 0)
		return;
	auto& u = s_unbornTraits[genome];
	auto it = u.find(t.key);
	if (it == u.end())
		u[t.key] = t;
	else
		it->second.copies = std::min(2, it->second.copies + t.copies);
}

std::vector<Trait> unbornTraitsOf(const std::string& genome) {
	std::vector<Trait> out;
	if (auto it = s_unbornTraits.find(genome); it != s_unbornTraits.end())
		for (auto& [k, t] : it->second)
			out.push_back(t);
	return out;
}

void forgetUnborn(const std::string& genome) {
	s_unborn.erase(genome);
	s_unbornTraits.erase(genome);
}

// a child's traits: one copy from each parent, each at random of the two
// that parent has (a parent without the gene gives none)
void conceivedTraits(const std::string& child, const std::string& mum, const std::string& dad) {
	Traits out;
	for (const std::string* p : {&mum, &dad}) {
		if (p->empty())
			continue;
		auto it = s_traits.find(*p);
		if (it == s_traits.end())
			continue;
		for (auto& [k, t] : it->second) {
			const int passed = t.copies >= 2 ? 1 : t.copies == 1 ? (rand_bool() ? 1 : 0) : 0;
			if (!passed)
				continue;
			auto o = out.find(k);
			if (o == out.end()) {
				Trait n = t;
				n.copies = 1;
				out[k] = n;
			} else
				o->second.copies = std::min(2, o->second.copies + 1);
		}
	}
	if (out.empty())
		s_unbornTraits.erase(child);
	else
		s_unbornTraits[child] = out;
}

void conceived(const std::string& child, const std::string& mum, const std::string& dad, bool remade) {
	if (child.empty())
		return;
	if (remade && !mum.empty()) { // (the Metamorph Device: the same creature remade)
		s_unborn[child] = genotypeOf(mum);
		if (auto it = s_traits.find(mum); it != s_traits.end())
			s_unbornTraits[child] = it->second;
		return;
	}
	conceivedTraits(child, mum, dad);
	Genotype g;
	for (auto& l : loci()) {
		auto fromParent = [&](const std::string& p) -> uint8_t {
			uint8_t v;
			if (p.empty() || !world.history || !world.history->hasMoniker(p))
				v = (kaiGene(l) && kaiFounder(child)) || rand_float(0, 1) < l.founder ? 1 : 0; // (no parent known: as a founder's)
			else
				v = genotypeOf(p)[l.key][rand_bool() ? 1 : 0];
			if (v == 0 && rand_float(0, 1) < l.mutation) {
				v = 1;
				fmt::print("* HEREDITY: a new {} gene arose in {}\n", l.key, child);
			}
			return v;
		};
		g[l.key] = Pair{fromParent(mum), fromParent(dad)};
	}
	s_unborn[child] = g;
}

// the tint of its pigment genes (Pigment.h), and one neither parent shows
// (both of them in the world, to be compared)
static void hatchedTint(Agent* baby, const std::string& moniker) {
	auto showsOf = [](Agent* a, bool& known) {
		auto* ca = dynamic_cast<CreatureAgent*>(a);
		Creature* c = ca ? ca->getCreature() : nullptr;
		known = c && c->getGenome();
		return known ? Pigment::showsAs(Pigment::tintOf(*c->getGenome(), c->isFemale())) : Pigment::Shows();
	};
	bool known = false;
	const Pigment::Shows own = showsOf(baby, known);
	if (!known || own.word.empty() || own.strength < Pigment::FAINT || !CreaturesTinted())
		return; // (or tints turned off in Preferences: nothing to see)
	Achievements::note("shade_of_their_own", moniker);
	if (!world.history || !world.history->hasMoniker(moniker))
		return;
	const monikerData& m = world.history->getMoniker(moniker);
	for (const std::string& p : {m.mother, m.father}) {
		if (p.empty() || !world.history->hasMoniker(p))
			return;
		auto a = world.history->getMoniker(p).owner.lock();
		const Pigment::Shows theirs = showsOf(a.get(), known);
		if (!known || theirs.word == own.word)
			return;
	}
	Achievements::note("new_shade", moniker);
}

void hatched(std::shared_ptr<Agent> baby, const std::string& genome, const std::string& name) {
	const std::string moniker = name.empty() ? genome : name;
	if (moniker.empty())
		return;
	auto it = s_unborn.find(genome);
	if (it != s_unborn.end()) {
		s_genes[moniker] = it->second;
		s_unborn.erase(it);
		// (drawn already, before it had a name to find its genes by)
		if (auto* sk = dynamic_cast<SkeletalCreature*>(baby.get()))
			sk->skeletonInit();
	}
	if (auto t = s_unbornTraits.find(genome); t != s_unbornTraits.end()) {
		s_traits[moniker] = t->second;
		s_unbornTraits.erase(t);
	}
	// two copies of Rich milk (Land of Milk)
	if (copies(moniker, "richmilk") == 2)
		Achievements::note("land_of_milk", moniker);
	hatchedTint(baby.get(), moniker);
	const std::vector<std::string> shown = shownNames(moniker, "colour");
	if (shown.empty())
		return;
	fmt::print("* HEREDITY: {} hatched {}\n", moniker, describe(moniker));
	Achievements::note("colour_morph", moniker);
	for (auto& l : loci()) // (each morph seen, toward Every Colour; dusky counts as melanistic; starfreckle shows through albino)
		if (std::string(l.group) == "colour" && strength(moniker, l.key) > 0 && (strength(moniker, "albino") == 0 || std::string(l.key) == "albino" || std::string(l.key) == "starfreckle"))
			Achievements::noteItem("morph_collector", l.key, moniker);
	if (strength(moniker, "albino") > 0)
		Achievements::note("albino_hatched", moniker);
	else {
		if (strength(moniker, "axanthic") > 0)
			Achievements::note("axanthic_hatched", moniker);
		if (strength(moniker, "monochrome") > 0)
			Achievements::note("monochrome_hatched", moniker);
	}
	if (Morphs::printStrength(moniker) >= 0.75f && strength(moniker, "albino") == 0)
		Achievements::note("full_print", moniker);
	// a recessive morph from two parents who do not show it: both carried it
	if (!world.history || !world.history->hasMoniker(moniker))
		return;
	const monikerData& m = world.history->getMoniker(moniker);
	if (m.mother.empty() || m.father.empty() || m.mother == m.father)
		return;
	for (auto& l : loci())
		if (l.dominance == RECESSIVE && std::string(l.group) == "colour" && copies(moniker, l.key) == 2 && carries(m.mother, l.key) && carries(m.father, l.key)) {
			fmt::print("* HEREDITY: {} shows {} from two carriers ({} and {})\n", moniker, l.key, m.mother, m.father);
			Achievements::note("hidden_inheritance", moniker);
			break;
		}
}

void risen(const std::string& moniker, const std::string& was) {
	if (moniker.empty() || was.empty() || moniker == was)
		return;
	if (auto it = s_genes.find(was); it != s_genes.end())
		s_genes[moniker] = it->second;
	if (auto it = s_traits.find(was); it != s_traits.end())
		s_traits[moniker] = it->second;
}

void setKaiCheck(bool (*check)(const std::string& moniker)) {
	s_kaiCheck = check;
}

void setPair(const std::string& moniker, const std::string& locus, Pair p) {
	if (!moniker.empty() && findLocus(locus))
		genotypeOf(moniker)[locus] = p;
}

std::string describe(const std::string& moniker) {
	std::string out;
	for (auto& l : loci()) {
		const Pair& p = genotypeOf(moniker)[l.key];
		if (p[0] + p[1] == 0)
			continue;
		out += fmt::format("{}{} {}/{}", out.empty() ? "" : ", ", l.key, p[0] ? "v" : "+", p[1] ? "v" : "+");
	}
	for (auto& t : traitsOf(moniker))
		out += fmt::format("{}{} ({}, {} cop{})", out.empty() ? "" : ", ", t.key, t.dominance == RECESSIVE ? "recessive" : "dominant", t.copies, t.copies == 1 ? "y" : "ies");
	return out.empty() ? "no variants" : out;
}

void reset() {
	s_genes.clear();
	s_unborn.clear();
	s_savedLoci.clear();
	s_traits.clear();
	s_unbornTraits.clear();
}

// heredity MONIKER locus=ab locus=ab ...; heredity-unborn GENOME locus=ab ...
// (only the variants: a gene not listed is +/+)
void save(std::ostream& out) {
	// (the genes this save knows of, first: a gene added later is then told
	// from one a creature has no copies of, as only copies are written)
	std::string known;
	for (auto& l : loci())
		known += (known.empty() ? "" : ",") + std::string(l.key);
	out << "heredity-loci " << known << "\n";
	auto line = [&](const char* key, const std::string& who, const Genotype& g) {
		std::string genes;
		for (auto& [k, p] : g)
			if (p[0] || p[1])
				genes += fmt::format(" {}={}{}", k, (int)p[0], (int)p[1]);
		out << key << " " << who << (genes.empty() ? " -" : genes) << "\n";
	};
	for (auto& [mon, g] : s_genes)
		line("heredity", mon, g);
	for (auto& [gen, g] : s_unborn)
		line("heredity-unborn", gen, g);
	// heredity-trait WHO KEY dominant|recessive COPIES TICKS OPTIONS
	auto traitLines = [&](const char* key, const std::map<std::string, Traits>& all) {
		for (auto& [who, ts] : all)
			for (auto& [k, t] : ts)
				out << key << " " << who << " " << k << " " << (t.dominance == RECESSIVE ? "recessive" : "dominant") << " " << t.copies << " " << t.ticks << " " << (t.options.empty() ? "-" : t.options) << "\n";
	};
	traitLines("heredity-trait", s_traits);
	traitLines("heredity-trait-unborn", s_unbornTraits);
}

void importing(bool on) {
	static std::set<std::string> worlds;
	if (on)
		worlds.swap(s_savedLoci), s_savedLoci.clear();
	else
		s_savedLoci.swap(worlds), worlds.clear();
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key == "heredity-trait" || key == "heredity-trait-unborn") {
		std::string who, dom, options;
		Trait t;
		if (l >> who >> t.key >> dom >> t.copies >> t.ticks && t.copies > 0) {
			l >> options;
			t.options = options == "-" ? "" : options;
			t.dominance = dom == "recessive" ? RECESSIVE : DOMINANT;
			t.copies = std::min(2, t.copies);
			(key == "heredity-trait" ? s_traits : s_unbornTraits)[who][t.key] = t;
		}
		return true;
	}
	if (key == "heredity-loci") {
		std::string list;
		l >> list;
		std::stringstream ss(list);
		for (std::string k; std::getline(ss, k, ',');)
			s_savedLoci.insert(k);
		return true;
	}
	if (key != "heredity" && key != "heredity-unborn")
		return false;
	std::string who, w;
	if (!(l >> who))
		return true;
	Genotype g;
	while (l >> w) {
		const size_t eq = w.find('=');
		if (eq == std::string::npos || w.size() != eq + 3 || !findLocus(w.substr(0, eq)))
			continue;
		g[w.substr(0, eq)] = Pair{(uint8_t)(w[eq + 1] == '1'), (uint8_t)(w[eq + 2] == '1')};
	}
	// Only copies are written, so a gene the save knew of and the line leaves
	// out has none. A save without a heredity-loci line (before 2026-12-18)
	// knew the seven colour morphs. A gene the save did not know of (print
	// depth, in a world saved before it) is left out here, and genotypeOf
	// rolls it as a founder's. (0.87.0 rolled every gene a line left out,
	// so a creature with no copies got a founder's on each load.)
	static const char* const firstLoci[] = {"albino", "leucistic", "melanistic", "erythristic", "xanthic", "piebald", "speckled"};
	for (auto& lo : loci()) {
		if (g.count(lo.key))
			continue;
		const bool knew = s_savedLoci.empty() ? std::find_if(std::begin(firstLoci), std::end(firstLoci), [&](const char* k) { return std::string(k) == lo.key; }) != std::end(firstLoci) : s_savedLoci.count(lo.key) > 0;
		if (knew)
			g[lo.key] = Pair{0, 0};
	}
	(key == "heredity" ? s_genes : s_unborn)[who] = g;
	return true;
}

// ---- Colour morphs ------------------------------------------------------------
namespace Morphs {

// the white patches a piebald creature can have, as groups of parts
// (C2's letters: a head, b body, c-e left leg, f-h right leg, i-j left arm,
// k-l right arm, m-n tail), by its genes (Nature.h: each patch its own)
std::string piebaldParts(const std::string& moniker) {
	struct Patch {
		const char* parts;
		int odds; // in 100
	};
	static const Patch patches[] = {
		{"eh", 70}, // white feet
		{"dg", 35}, // and shins (stockings)
		{"a", 45}, // a white face
		{"n", 60}, // a white tail tip
		{"m", 25}, // and tail
		{"jl", 45}, // white hands (forearms)
		{"ik", 20}, // and upper arms
		{"b", 12}, // a white body
	};
	std::string out;
	int i = 0;
	for (auto& p : patches) {
		// (stockings only over white feet, the whole tail only with its tip,
		// upper arms only with the hands)
		const bool needs = (i == 1 && out.find('e') == std::string::npos) || (i == 4 && out.find('n') == std::string::npos) || (i == 6 && out.find('j') == std::string::npos);
		if (!needs && Nature::patch(moniker, i) * 100 < p.odds)
			out += p.parts;
		i++;
	}
	if (out.empty())
		out = "eh"; // (at least white feet)
	return out;
}

// The print's strength (owner, 2026-12-18): its copies of speckled and of
// print depth added, one step each, so 1 copy in all is faint and 4 full;
// full is 75%, never solid ("let's not have 100%").
float printStrength(const std::string& moniker) {
	const int print = copies(moniker, "speckled");
	if (print == 0)
		return 0;
	static const float levels[] = {0.3f, 0.45f, 0.6f, 0.75f};
	return levels[std::clamp(print + copies(moniker, "printdepth"), 1, 4) - 1];
}

// (whole texts, for the other languages: "bold" alone is a temperament there)
const char* printNote(float k) {
	return k >= 0.75f ? " (full print)" : k >= 0.6f ? " (bold print)" : k >= 0.45f ? " (soft print)" : " (faint print)";
}

const char* printIs(float k) {
	return k >= 0.75f ? "so the print is full" : k >= 0.6f ? "so the print is bold" : k >= 0.45f ? "so the print is soft" : "so the print is faint";
}

bool anyShown(const std::string& moniker) {
	return !shownNames(moniker, "colour").empty();
}

// The tones (2026-12-19), by brown + 2 dilute + 4 red. Natural pigment
// colours, matched to the mock-up the owner picked (monochromatic-2.png,
// look B): each is the colour of the coat at the part's middle lightness.
const std::vector<Tone>& tones() {
	static const std::vector<Tone> all = {
		{"black", 50, 46, 44},
		{"chocolate", 106, 72, 50},
		{"slate", 102, 112, 124},
		{"ash", 148, 142, 134},
		{"rust", 166, 90, 52},
		{"fawn", 188, 148, 106},
		{"cream", 230, 214, 180},
		{"sandy", 206, 180, 134},
	};
	return all;
}

const Tone& toneOf(const std::string& moniker) {
	const int i = (strength(moniker, "tonebrown") > 0 ? 1 : 0) + (strength(moniker, "tonedilute") > 0 ? 2 : 0) + (strength(moniker, "tonered") > 0 ? 4 : 0);
	return tones()[i];
}

PartLook lookFor(Agent* creature, char part) {
	return lookForMoniker(monikerOf(creature), part);
}

PartLook lookForMoniker(const std::string& mon, char part) {
	PartLook look;
	if (mon.empty())
		return look;
	auto mute = [&](float grey, float lift) { look.steps.push_back({false, grey, lift}); };
	auto tinge = [&](int r, int g, int b, float amount) { look.steps.push_back({true, amount, 0, r, g, b}); };
	if (strength(mon, "albino") > 0) {
		// no pigment: snow white, hiding the rest
		look.snow = true;
		return look;
	}
	// the monochrome coat (owner, 2026-12-19: look B, "shaded by region"),
	// first, on the picture as found: it is the base coat, and the morphs
	// below change it as they would the breed's own colours (leucistic
	// paler, dusky or melanistic darker, erythristic and xanthic warmer,
	// axanthic greys it slate, piebald patches and the print over it)
	if (strength(mon, "monochrome") > 0) {
		const Tone& t = toneOf(mon);
		Mono& m = look.mono;
		m.on = true;
		m.r = t.r, m.g = t.g, m.b = t.b;
		switch (part) { // (C2's letters, as piebaldParts below)
			case 'e': case 'h': case 'j': case 'l': // (feet; forearms and hands)
				m.value = 0.62f, m.keepSkin = true;
				break;
			case 'n': m.value = 0.62f; break; // (the tail tip)
			case 'm': m.value = 0.8f; break; // (the tail)
			case 'd': case 'g': m.value = 0.78f; break; // (shins, a little dark)
			case 'c': case 'f': case 'i': case 'k': m.value = 0.9f; break; // (thighs, upper arms)
			case 'b': m.belly = 0.45f; break; // (the body: a lighter belly)
			case 'a': m.keepEyes = true; break;
			default: break;
		}
	}
	if (float k = strength(mon, "leucistic"); k > 0)
		mute(0.55f * k, 0.38f * k);
	if (float k = strength(mon, "melanistic"); k > 0)
		tinge(24, 20, 26, 0.62f * k), mute(0.25f * k, -0.42f * k);
	if (float k = strength(mon, "erythristic"); k > 0)
		tinge(196, 58, 36, 0.5f * k);
	if (float k = strength(mon, "xanthic"); k > 0)
		tinge(240, 196, 40, 0.5f * k);
	// (after the red and gold, so it takes them away: every colour greyed,
	// then a slate blue over it; dusky or melanistic first makes it darker)
	if (strength(mon, "axanthic") > 0)
		mute(1.0f, 0.0f), tinge(78, 100, 138, 0.45f);
	// (a patch has no pigment: snow white, as an albino's coat, and none of
	// the colours above; owner, 2026-12-31. The flat white before hid a white
	// face's eyes)
	if (strength(mon, "piebald") > 0 && piebaldParts(mon).find(part) != std::string::npos) {
		look.snow = true;
		look.mono = Mono();
		look.steps.clear();
	}
	// the jaguar print (owner, 2026-12-18), never on the face: the head and
	// Creatures Village's ears
	if (float k = printStrength(mon); k > 0 && part != 'a' && part != 'o' && part != 'p') {
		look.rosettes = k;
		look.seed = hashOf(mon + "/speckled");
	}
	return look;
}

PartLook lookForCopies(const std::map<std::string, int>& copies, const std::string& seed, char part) {
	const std::string who = "~" + seed; // (no moniker is written so; taken out again at once)
	Genotype g;
	for (auto& l : loci()) {
		auto it = copies.find(l.key);
		const int n = it == copies.end() ? 0 : it->second;
		g[l.key] = Pair{(uint8_t)(n > 0), (uint8_t)(n > 1)};
	}
	s_genes[who] = g;
	PartLook look = lookForMoniker(who, part);
	s_genes.erase(who);
	return look;
}

} // namespace Morphs

} // namespace Heredity
