/*
 *  Breeding.cpp
 *  openc2e
 *
 *  C1/C2 breeding: a child's genome made from its parents' (crossover and
 *  mutation), and stored where a laid egg can find it again. See Breeding.h.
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

#include "Breeding.h"
#include "Achievements.h"
#include "CreatureSpeech.h"
#include "HandHolding.h"
#include "creatures/HeartSign.h"
#include "Lightning.h"
#include "common/PlainFileName.h"
#include "common/devenv.h"
#include "Exposure.h"
#include "Temperament.h"
#include "Relationships.h"
#include <mutex>
#include <shared_mutex>
#include <set>

#include "Agent.h"
#include "Engine.h"
#include "PathResolver.h"
#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "caosVM.h"
#include "historyManager.h"
#include "common/Random.h"
#include "common/io/FileReader.h"
#include "common/io/FileWriter.h"
#include "common/io/SpanReader.h"
#include "common/io/VectorWriter.h"
#include "fileformats/genomeFile.h"
#include "creatures/Kinds.h"
#include "TestCreatures.h"
#include "BreedSlots.h"
#include "creatures/Experiments.h"
#include "creatures/Warmth.h"
#include "Flight.h"
#include "Hopping.h"
#include "Interbreeding.h"
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif
#include <algorithm>
#include <cctype>
#include <ctime>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <fmt/core.h>
#include <map>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace {

// The rates (per gene): our own, kept gentle. A stock norn genome has about
// 770 genes, most marked able to mutate at full weighting, so a child gets
// about three small changes; a duplication or a loss is rare (about one
// child in four has one). OPENC2E_MUTATION_RATE scales all three (1 as
// here, 0 for none).
const float MUTATION_CHANCE = 1.0f / 250.0f;
const float DUPLICATION_CHANCE = 1.0f / 6000.0f;
const float DELETION_CHANCE = 1.0f / 6000.0f;
// the copying switches parent at random, on average every this many genes
const float SEGMENT_GENES = 40.0f;

struct Record {
	std::vector<uint8_t> bytes; // "gene", the header, the gene's own data
	uint8_t type() const { return bytes[4]; }
	uint8_t subtype() const { return bytes[5]; }
	uint8_t id() const { return bytes[6]; }
	uint8_t flags() const { return bytes[9]; }
	size_t dataStart(int version) const { return 10 + (version > 1 ? 1 : 0) + (version == 3 ? 1 : 0); }
	uint8_t weighting(int version) const { return version > 1 ? bytes[10] : 255; }
	std::tuple<uint8_t, uint8_t, uint8_t> key() const { return {type(), subtype(), id()}; }
};

std::vector<Record> records(genomeFile& g) {
	std::vector<Record> out;
	for (auto& gn : g.genes) {
		VectorWriter w;
		w << *gn;
		out.push_back(Record{w.vector()});
	}
	return out;
}

bool isOrgan(const Record& r) {
	return (r.type() == 0 && r.subtype() == 1) || (r.type() == 3 && r.subtype() == 0);
}

bool isGenus(const Record& r) {
	return r.type() == 2 && r.subtype() == 1;
}

float rateScale() {
	static const float k = devenv("OPENC2E_MUTATION_RATE") ? (float)atof(devenv("OPENC2E_MUTATION_RATE")) : 1.0f;
	return k;
}

// a small change to one byte of a gene's own data: mostly a nudge of a few
// steps up or down, now and then a new value altogether
void mutate(Record& r, int version) {
	size_t start = r.dataStart(version);
	if (r.bytes.size() <= start)
		return;
	size_t i = rand_size_t(start, r.bytes.size() - 1);
	int v = r.bytes[i];
	if (rand_float(0, 1) < 0.15f)
		v = rand_int32(0, 255);
	else {
		int step = rand_int32(1, 12);
		v += rand_bool() ? step : -step;
	}
	r.bytes[i] = (uint8_t)std::clamp(v, 0, 255);
}

// the organ each gene belongs to: its own organ gene's place, or -1 (before
// the first organ, and for genes that are no organ's: only the chemistry is)
std::vector<long> organOfEach(const std::vector<Record>& genes) {
	std::vector<long> out(genes.size(), -1);
	long organ = -1;
	for (size_t i = 0; i < genes.size(); i++) {
		if (isOrgan(genes[i]))
			organ = (long)i;
		if (organ == (long)i || genes[i].type() == 1)
			out[i] = organ;
	}
	return out;
}

// what the chemistry of a C2 genome makes and uses
struct Chemistry {
	std::set<uint8_t> emitted, made, used; // by its emitters; by its emitters and reactions; by its reactions
	std::map<uint8_t, std::set<long>> organs; // where: the organs whose emitters or reactions have it
};
Chemistry chemistryOf(const std::vector<Record>& genes, const std::vector<long>& organ) {
	Chemistry c;
	for (size_t i = 0; i < genes.size(); i++) {
		const Record& r = genes[i];
		const size_t at = r.dataStart(2);
		if (r.type() != 1)
			continue;
		if (r.subtype() == 1 && r.bytes.size() > at + 3) { // emitter: organ, tissue, locus, chemical
			const uint8_t ch = r.bytes[at + 3];
			c.emitted.insert(ch), c.made.insert(ch), c.organs[ch].insert(organ[i]);
		} else if (r.subtype() == 2 && r.bytes.size() > at + 7) { // reaction: amount and chemical, twice in and twice out
			for (size_t k : {1u, 3u})
				c.used.insert(r.bytes[at + k]), c.organs[r.bytes[at + k]].insert(organ[i]);
			for (size_t k : {5u, 7u})
				c.made.insert(r.bytes[at + k]), c.organs[r.bytes[at + k]].insert(organ[i]);
		}
	}
	return c;
}

// Organs that only work together (2026-12-24). A norn's organs store and
// release sugar on the word of two messengers that one of them gives out;
// grendels and ettins do without. Crossed gene by gene, a baby could have the
// organs that wait for the messenger from one parent and, from the other, the
// one that does not send it: in tests 37 of 96 norn hybrids died as children,
// nearly all of it, with no energy to live on; with this, 2 of 120.
// So where one parent's reactions use a messenger (a chemical its emitters
// give out) that nothing in the other's chemistry makes, every organ with
// that messenger comes whole from one parent, the same one for all of them.
// Two of one species make the same chemicals, and cross as they always have
// (all 1,606 norn genomes on the owner's computer, bred and imported).
// The organs are given by key.
std::set<std::tuple<uint8_t, uint8_t, uint8_t>> organsThatGoTogether(const std::vector<Record>& a, const std::vector<long>& organA,
	const std::vector<Record>& b, const std::vector<long>& organB) {
	std::set<std::tuple<uint8_t, uint8_t, uint8_t>> out;
	const Chemistry ca = chemistryOf(a, organA), cb = chemistryOf(b, organB);
	auto look = [&](const std::vector<Record>& genes, const Chemistry& has, const Chemistry& lacks) {
		for (uint8_t ch : has.emitted)
			if (ch != 0 && has.used.count(ch) && !lacks.made.count(ch))
				for (long o : has.organs.at(ch))
					if (o >= 0)
						out.insert(genes[(size_t)o].key());
	};
	look(a, ca, cb);
	look(b, cb, ca);
	// Breeding too: grendels' and ettins' genes for it are switched off, a
	// norn's are not (Kinds.h sterileGenes: the engine does it for those that
	// cannot). A child with some of them could do neither.
	auto breeds = [](const std::vector<Record>& genes, const std::vector<long>& organ) {
		std::set<long> at;
		for (size_t i = 0; i < genes.size(); i++) {
			const Record& r = genes[i];
			const size_t d = r.dataStart(2);
			if (r.type() == 1 && r.subtype() == 0 && r.bytes.size() > d + 1 && r.bytes[d] == 1 && r.bytes[d + 1] == 2 && !(r.flags() & 32) && organ[i] >= 0)
				at.insert(organ[i]);
		}
		return at;
	};
	const std::set<long> breedsA = breeds(a, organA), breedsB = breeds(b, organB);
	if (breedsA.empty() != breedsB.empty()) {
		for (long o : breedsA)
			out.insert(a[(size_t)o].key());
		for (long o : breedsB)
			out.insert(b[(size_t)o].key());
	}
	return out;
}

} // namespace

std::shared_ptr<genomeFile> crossGenomes(genomeFile& mum, genomeFile& dad, const std::string& mumMoniker,
	const std::string& dadMoniker, CrossReport* report) {
	CrossReport rep;
	const int version = mum.getVersion();
	std::vector<Record> m = records(mum), d = records(dad);

	// pair the father's genes with the mother's: the nth gene of a given
	// type, subtype and identifier in each
	std::map<std::tuple<uint8_t, uint8_t, uint8_t>, std::vector<size_t>> dadAt;
	for (size_t j = 0; j < d.size(); j++)
		dadAt[d[j].key()].push_back(j);
	std::map<std::tuple<uint8_t, uint8_t, uint8_t>, size_t> mumSeen;
	std::vector<long> pairOfMum(m.size(), -1);
	std::vector<bool> dadPaired(d.size(), false);
	for (size_t i = 0; i < m.size(); i++) {
		size_t n = mumSeen[m[i].key()]++;
		auto it = dadAt.find(m[i].key());
		if (it != dadAt.end() && n < it->second.size()) {
			pairOfMum[i] = (long)it->second[n];
			dadPaired[it->second[n]] = true;
		}
	}

	std::vector<Record> child;
	bool fromDad = rand_bool();
	const float scale = rateScale();
	auto take = [&](Record r) {
		// mutation, duplication and loss, as the gene's flags allow
		uint8_t f = r.flags();
		bool canMutate = (f & 1) && !isGenus(r);
		bool canDup = (f & 2) && !isOrgan(r) && !isGenus(r);
		bool canDel = (f & 4) && !isOrgan(r) && !isGenus(r);
		if (canDel && rand_float(0, 1) < DELETION_CHANCE * scale) {
			rep.deletions++;
			return;
		}
		if (canMutate && rand_float(0, 1) < MUTATION_CHANCE * scale * (r.weighting(version) / 255.0f)) {
			mutate(r, version);
			rep.mutations++;
		}
		child.push_back(r);
		if (canDup && rand_float(0, 1) < DUPLICATION_CHANCE * scale) {
			// the copy is a generation on (the gene header's generation,
			// byte 7); a mutation leaves it as it is. The brain places a
			// duplicated lobe after the rest (BrainProfiles::laterLobe), so
			// it does not renumber the lobes after it
			if (r.bytes[7] < 255)
				r.bytes[7]++;
			child.push_back(r);
			rep.duplications++;
		}
	};

	// (organs that only work together: all from the one parent)
	const std::vector<long> organM = organOfEach(m), organD = organOfEach(d);
	const auto together = version == 2 ? organsThatGoTogether(m, organM, d, organD) : std::set<std::tuple<uint8_t, uint8_t, uint8_t>>();
	const bool togetherDads = !together.empty() && rand_bool();
	auto dads = [&](const std::vector<Record>& genes, const std::vector<long>& organ, size_t i) {
		return !together.empty() && organ[i] >= 0 && together.count(genes[(size_t)organ[i]].key()) ? togetherDads : fromDad;
	};

	long lastDad = -1;
	for (size_t i = 0; i < m.size(); i++) {
		if (rand_float(0, 1) < 1.0f / SEGMENT_GENES) {
			fromDad = !fromDad;
			rep.crossovers++;
		}
		long j = pairOfMum[i];
		// the father's own genes (ones the mother has no copy of) that come
		// before this one in his genome, while copying from him
		if (j >= 0) {
			for (long k = lastDad + 1; k < j; k++)
				if (!dadPaired[k] && dads(d, organD, (size_t)k)) {
					take(d[k]);
					rep.fromDad++;
				}
			lastDad = std::max(lastDad, j);
		}
		const bool his = dads(m, organM, i);
		if (his && j >= 0) {
			take(d[j]);
			rep.fromDad++;
		} else if (!his && j < 0) {
			// the mother's own gene, while copying from her
			take(m[i]);
			rep.fromMum++;
		} else if (!his) {
			take(m[i]);
			rep.fromMum++;
		}
		// (copying from the father where he has no copy: the gene is left
		// out, as his genome has none there)
	}
	for (long k = lastDad + 1; k < (long)d.size(); k++)
		if (!dadPaired[k] && dads(d, organD, (size_t)k)) {
			take(d[k]);
			rep.fromDad++;
		}

	// read the child's genes back into a genome
	VectorWriter w;
	char majic[4] = {'d', 'n', 'a', static_cast<char>(version + 48)};
	w.write(majic, 4);
	for (auto& r : child)
		w.write(reinterpret_cast<const char*>(r.bytes.data()), r.bytes.size());
	w.write("gend", 4);
	auto out = std::make_shared<genomeFile>();
	SpanReader rd(std::span<const uint8_t>(w.vector().data(), w.vector().size()));
	rd >> *out;

	// its genus gene names its parents
	for (auto& gn : out->genes)
		if (auto* genus = dynamic_cast<creatureGenusGene*>(gn.get())) {
			genus->mum = mumMoniker;
			genus->dad = dadMoniker;
			genus->mum.resize(version == 3 ? 32 : 4, '\0');
			genus->dad.resize(version == 3 ? 32 : 4, '\0');
			break;
		}

	rep.genes = (int)out->genes.size();
	if (report)
		*report = rep;
	return out;
}

int genomeNameToInt(const std::string& name) {
	int v = 0;
	for (int i = 3; i >= 0; i--)
		v = (v << 8) | (unsigned char)(i < (int)name.size() ? name[i] : 0);
	return v;
}

std::string genomeNameFromInt(int value) {
	return std::string((char*)&value, 4);
}

std::shared_ptr<genomeFile> mutatedCopy(genomeFile& g, int count, int* applied) {
	int version = g.getVersion();
	std::vector<Record> recs = records(g);
	std::vector<size_t> can;
	for (size_t i = 0; i < recs.size(); i++)
		if ((recs[i].flags() & 1) && !isGenus(recs[i]) && recs[i].weighting(version) > 0)
			can.push_back(i);
	int made = 0;
	for (int k = 0; k < count && !can.empty(); k++) {
		Record& r = recs[can[rand_size_t(0, can.size() - 1)]];
		// a gene weighted to mutate less is hit less often
		if (rand_float(0, 1) < r.weighting(version) / 255.0f) {
			mutate(r, version);
			made++;
		}
	}
	VectorWriter w;
	char majic[4] = {'d', 'n', 'a', static_cast<char>(version + 48)};
	w.write(majic, 4);
	for (auto& r : recs)
		w.write(reinterpret_cast<const char*>(r.bytes.data()), r.bytes.size());
	w.write("gend", 4);
	auto out = std::make_shared<genomeFile>();
	SpanReader rd(std::span<const uint8_t>(w.vector().data(), w.vector().size()));
	rd >> *out;
	if (applied)
		*applied = made;
	return out;
}

std::string storeGenome(genomeFile& g) {
	static const char letters[] = "0123456789abcdefghijklmnopqrstuvwxyz";
	fs::path dir = getUserDataDir() / "Genetics";
	std::error_code ec;
	fs::create_directories(dir, ec);
	for (int attempt = 0; attempt < 1000; attempt++) {
		// "z" and three letters or digits: apart from the game's own names
		std::string name = "z";
		for (int i = 0; i < 3; i++)
			name += letters[rand_int32(0, 35)];
		if (!findGeneticsFiles(name + ".gen").empty() || fs::exists(dir / (name + ".gen")))
			continue;
		try {
			FileWriter f(dir / (name + ".gen"));
			f << g;
		} catch (std::exception& e) {
			fmt::print("* Couldn't write a child's genome: {}\n", e.what());
			return "";
		}
		return name;
	}
	return "";
}

std::string copyGenome(const std::string& from) {
	const auto files = findGeneticsFiles(from + ".gen");
	if (files.empty())
		return "";
	try {
		genomeFile g;
		FileReader f(files.front());
		f >> g;
		const std::string to = storeGenome(g);
		std::error_code ec;
		const fs::path dir = getUserDataDir() / "Genetics";
		for (const char* ext : {".season", ".temperament", ".mind"})
			if (!to.empty() && fs::exists(dir / (from + ext), ec))
				fs::copy_file(dir / (from + ext), dir / (to + ext), fs::copy_options::overwrite_existing, ec);
		return to;
	} catch (std::exception& e) {
		fmt::print("* Couldn't copy the genome {}: {}\n", from, e.what());
		return "";
	}
}

bool genomeParents(const std::string& from, std::string (&mon)[2]) {
	try {
		const auto files = findGeneticsFiles(from + ".gen");
		if (files.empty())
			return false;
		genomeFile g;
		FileReader f(files.front());
		f >> g;
		for (auto& gn : g.genes)
			if (auto* gg = dynamic_cast<creatureGenusGene*>(gn.get())) {
				mon[0] = gg->mum;
				mon[1] = gg->dad;
				break;
			}
	} catch (std::exception& e) {
		fmt::print("* Couldn't read the genome {}: {}\n", from, e.what());
		return false;
	}
	return !mon[0].empty() || !mon[1].empty();
}

std::string siblingGenome(const std::string& from, std::string& why) {
	std::string mon[2];
	if (!genomeParents(from, mon) && mon[0].empty()) {
		why = "Its parents aren't known in this world.";
		return "";
	}
	std::shared_ptr<genomeFile> genes[2];
	for (int i = 0; i < 2; i++) {
		if (mon[i].empty() || !world.history || !world.history->hasMoniker(mon[i])) {
			why = "Its parents aren't known in this world.";
			return "";
		}
		if (Agent* a = world.history->getMoniker(mon[i]).owner.get())
			if (auto* ca = dynamic_cast<CreatureAgent*>(a); ca && ca->getCreature())
				genes[i] = ca->getCreature()->getGenome();
		if (!genes[i]) {
			Temperament t;
			bool traits = false;
			float seasonal = 0;
			loadDepartedGenes(mon[i], genes[i], t, traits, seasonal);
		}
		if (!genes[i]) {
			why = "The genes of one of its parents are gone.";
			return "";
		}
	}
	CrossReport rep;
	std::shared_ptr<genomeFile> child = crossGenomes(*genes[0], *genes[1], mon[0], mon[1], &rep);
	const Flight::Gene flight = Flight::conceive(*child, mon[0], mon[1], false);
	const Hopping::Gene hops = Hopping::conceive(mon[0], mon[1], false);
	const std::string name = storeGenome(*child);
	if (name.empty())
		return "";
	Experiments::conceived(name, mon[0], mon[1]);
	Flight::conceived(name, flight);
	Hopping::conceived(name, hops);
	fmt::print("* SIBLING of {} from {} and {}: genome {} ({} genes, {} mutations)\n", from, mon[0], mon[1], name, rep.genes, rep.mutations);
	return name;
}

// Fertility by life stage (owner, 2026-11-10): none as a baby or child, low
// as an adolescent, moderate as a youth, highest as an adult, low again when
// old (0.2), none when senile. Both partners' shares multiply the chance.
float stageFertility(int stage) {
	static const float share[7] = {0.0f, 0.0f, 0.25f, 0.6f, 1.0f, 0.2f, 0.0f};
	return (stage >= 0 && stage < 7) ? share[stage] : 0.0f;
}

namespace {

std::set<std::string> ancestorsOf(const std::string& moniker) {
	std::set<std::string> out;
	std::vector<std::string> todo{moniker};
	for (int depth = 0; depth < 12 && !todo.empty(); depth++) {
		std::vector<std::string> next;
		for (auto& m : todo) {
			if (m.empty() || !world.history->hasMoniker(m))
				continue;
			monikerData& d = world.history->getMoniker(m);
			for (const std::string* parent : {&d.mother, &d.father})
				if (!parent->empty() && out.insert(*parent).second)
					next.push_back(*parent);
		}
		todo.swap(next);
	}
	return out;
}

std::string monikerOf(CreatureAgent* a) {
	oldCreature* c = a ? dynamic_cast<oldCreature*>(a->getCreature()) : nullptr;
	return c ? world.history->findMoniker(c->getGenome()) : std::string();
}

} // namespace

namespace {

// closeKin's answers, until the lineage changes (historyManager::
// lineageGeneration): creatures ask it for every possible mate in sight, and
// each answer walks both family trees (performance, 2026-11-16)
struct KinKeyHash {
	size_t operator()(const std::pair<std::string, std::string>& k) const {
		return std::hash<std::string>()(k.first) * 31 + std::hash<std::string>()(k.second);
	}
};
std::unordered_map<std::pair<std::string, std::string>, bool, KinKeyHash> kinAnswers;
unsigned int kinAnswersGeneration = (unsigned int)-1;
std::shared_mutex kinGuard; // (asked from several threads: LookAhead.h)

bool closeKinUncached(const std::string& a, const std::string& b);

} // namespace

bool closeKin(const std::string& a, const std::string& b) {
	if (a.empty() || b.empty() || a == b)
		return false;
	// the answer is symmetric: one entry for both orders
	auto key = a < b ? std::make_pair(a, b) : std::make_pair(b, a);
	{
		std::shared_lock<std::shared_mutex> lock(kinGuard);
		if (kinAnswersGeneration == historyManager::lineageGeneration)
			if (auto it = kinAnswers.find(key); it != kinAnswers.end())
				return it->second;
	}
	bool kin = closeKinUncached(a, b);
	std::unique_lock<std::shared_mutex> lock(kinGuard);
	if (kinAnswersGeneration != historyManager::lineageGeneration) {
		kinAnswers.clear();
		kinAnswersGeneration = historyManager::lineageGeneration;
	}
	kinAnswers.emplace(std::move(key), kin);
	return kin;
}

namespace {

bool closeKinUncached(const std::string& a, const std::string& b) {
	std::set<std::string> ancA = ancestorsOf(a), ancB = ancestorsOf(b);
	if (ancA.count(b) || ancB.count(a))
		return true; // one descends from the other
	if (!world.history->hasMoniker(a) || !world.history->hasMoniker(b))
		return false;
	monikerData& da = world.history->getMoniker(a);
	monikerData& db = world.history->getMoniker(b);
	auto shared = [](const std::string& x, const std::string& y) { return !x.empty() && x == y; };
	return shared(da.mother, db.mother) || shared(da.father, db.father) || shared(da.mother, db.father) || shared(da.father, db.mother);
}

// how many generations of known ancestors stand behind each: an ancestor has
// always fewer than any who descend from it
int generationsBehind(const std::string& m, const ParentsOf& parentsOf, std::unordered_map<std::string, int>& known) {
	if (m.empty())
		return -1;
	if (auto it = known.find(m); it != known.end())
		return it->second;
	known[m] = 0; // (a record that loops back on itself ends here)
	const auto [mother, father] = parentsOf(m);
	const int g = 1 + std::max(generationsBehind(mother, parentsOf, known), generationsBehind(father, parentsOf, known));
	return known[m] = g;
}

// the chance that a gene drawn from each is the same one handed down: of the
// two, the one with the longer line cannot be the other's ancestor, so its
// parents answer for it. `steps`: generations still to look through
float handedDown(const std::string& a, const std::string& b, const ParentsOf& parentsOf, std::unordered_map<std::string, int>& known, int steps) {
	if (a.empty() || b.empty())
		return 0;
	if (a == b)
		return 0.5f;
	if (steps <= 0)
		return 0;
	const bool first = generationsBehind(a, parentsOf, known) >= generationsBehind(b, parentsOf, known);
	const std::string& other = first ? b : a;
	const auto [mother, father] = parentsOf(first ? a : b);
	return 0.5f * (handedDown(mother, other, parentsOf, known, steps - 1) + handedDown(father, other, parentsOf, known, steps - 1));
}

} // namespace

float relatedness(const std::string& a, const std::string& b, const ParentsOf& parentsOf) {
	if (a.empty() || b.empty() || a == b)
		return 0;
	std::unordered_map<std::string, int> known;
	return std::min(1.0f, 2 * handedDown(a, b, parentsOf, known, 8));
}

float relatedness(const std::string& a, const std::string& b) {
	if (a.empty() || b.empty() || a == b)
		return 0;
	// (kept until the lineage changes, as closeKin's answers; the
	// generations behind each too)
	static std::mutex guard;
	static std::unordered_map<std::pair<std::string, std::string>, float, KinKeyHash> answers;
	static std::unordered_map<std::string, int> known;
	static unsigned int generation = (unsigned int)-1;
	std::lock_guard<std::mutex> lock(guard);
	if (generation != historyManager::lineageGeneration) {
		answers.clear();
		known.clear();
		generation = historyManager::lineageGeneration;
	}
	auto key = a < b ? std::make_pair(a, b) : std::make_pair(b, a);
	if (auto it = answers.find(key); it != answers.end())
		return it->second;
	const float r = std::min(1.0f, 2 * handedDown(
											a, b, [](const std::string& m) {
												if (!world.history->hasMoniker(m))
													return std::pair<std::string, std::string>();
												const monikerData& d = world.history->getMoniker(m);
												return std::pair<std::string, std::string>(d.mother, d.father); }, known, 8));
	answers.emplace(std::move(key), r);
	return r;
}

namespace {

bool c1NornSlot(int species, int slot) {
	return species == 0 && slot >= 0 && slot < 26 && std::strchr("abcdefg", 'a' + slot);
}

bool c1NornGenes(const genomeFile* g) {
	if (!g)
		return false;
	for (auto& gn : g->genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gn.get()))
			if (c1NornSlot(geneBreedSpecies(a->species), geneBreedSlot(a->species, a->variant)))
				return true;
	return false;
}

// an ancestor, by its moniker: a norn of a C1 breed
bool c1NornAncestor(const std::string& m) {
	if (!world.history->hasMoniker(m))
		return false;
	monikerData& d = world.history->getMoniker(m);
	if (d.genus != 1)
		return false;
	std::shared_ptr<genomeFile> g = d.genome.lock();
	if (!g)
		g = world.history->goneGenome(m);
	if (!g) {
		Temperament t;
		bool traits = false;
		float seasonal = 0;
		loadDepartedGenes(m, g, t, traits, seasonal);
	}
	if (g)
		return c1NornGenes(g.get());
	return d.variant >= 0 && c1NornSlot(0, d.variant);
}

} // namespace

bool c1NornLine(CreatureAgent* c) {
	Agent* body = dynamic_cast<Agent*>(c);
	oldCreature* oc = c ? dynamic_cast<oldCreature*>(c->getCreature()) : nullptr;
	if (!body || !oc || body->genus != 1)
		return false;
	if (c1NornGenes(oc->getGenome().get()))
		return true;
	for (auto& m : ancestorsOf(monikerOf(c)))
		if (c1NornAncestor(m))
			return true;
	return false;
}

bool kinBarred(CreatureAgent* a, CreatureAgent* b) {
	std::string ma = monikerOf(a), mb = monikerOf(b);
	if (!closeKin(ma, mb))
		return false;
	// an unrelated partner for either of them?
	for (CreatureAgent* self : {a, b}) {
		Agent* body = dynamic_cast<Agent*>(self);
		oldCreature* cs = dynamic_cast<oldCreature*>(self->getCreature());
		std::string ms = monikerOf(self);
		if (!body || !cs)
			continue;
		for (auto& other : world.agents) {
			if (!other || other.get() == body || other->isDying() || other->genus != body->genus || Experiments::frozen(other.get()))
				continue;
			CreatureAgent* ca = dynamic_cast<CreatureAgent*>(other.get());
			oldCreature* co = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (!co || ca == a || ca == b || !co->isAlive() || co->isFemale() == cs->isFemale())
				continue;
			int stage = (int)co->getStage();
			if (stage < 2 || stage > 5)
				continue;
			if (!closeKin(ms, monikerOf(ca)))
				return true;
		}
	}
	return false; // no one else: kin may breed
}

bool fertileBySetting(const oldCreature* c) {
	if (!c)
		return false;
	return c->fertilityOverride >= 0 ? c->fertilityOverride == 0 : world.kindFertile(const_cast<oldCreature*>(c)->getGenus());
}

static fs::path departedDir() {
	return engine.currentworlddir / "departed";
}

void keepDepartedGenes(const std::string& moniker, genomeFile& g, const Temperament& t, float seasonal, bool female) {
	if (!isPlainFileName(moniker) || engine.currentworlddir.empty())
		return;
	std::error_code ec;
	fs::create_directories(departedDir(), ec);
	try {
		FileWriter f(departedDir() / (moniker + ".gen"));
		f << g;
		std::ofstream tf(departedDir() / (moniker + ".traits"));
		tf << fmt::format("female {}\nseasonal {:.4f}\ntemperament", female ? 1 : 0, seasonal);
		for (float z : t.z)
			tf << fmt::format(" {:.4f}", z);
		tf << "\n";
	} catch (std::exception& e) {
		fmt::print("* Couldn't keep {}'s genes: {}\n", moniker, e.what());
	}
}

int departedSex(const std::string& moniker) {
	if (!isPlainFileName(moniker) || engine.currentworlddir.empty())
		return -1;
	std::ifstream tf(departedDir() / (moniker + ".traits"));
	std::string key;
	int v;
	while (tf >> key)
		if (key == "female" && (tf >> v))
			return v ? 1 : 0;
	return -1;
}

bool departedGenesKept(const std::string& moniker) {
	std::error_code ec;
	return isPlainFileName(moniker) && !engine.currentworlddir.empty() && fs::exists(departedDir() / (moniker + ".gen"), ec);
}

bool loadDepartedGenes(const std::string& moniker, std::shared_ptr<genomeFile>& g, Temperament& t, bool& hasTraits, float& seasonal) {
	hasTraits = false;
	if (!departedGenesKept(moniker))
		return false;
	try {
		g = std::make_shared<genomeFile>();
		FileReader f(departedDir() / (moniker + ".gen"));
		f >> *g;
	} catch (std::exception& e) {
		g.reset();
		return false;
	}
	std::ifstream tf(departedDir() / (moniker + ".traits"));
	std::string key;
	bool s = false, te = false;
	while (tf >> key) {
		if (key == "female") {
			int v;
			tf >> v;
		} else if (key == "seasonal")
			s = (bool)(tf >> seasonal);
		else if (key == "temperament") {
			te = true;
			for (auto& z : t.z)
				te = te && (bool)(tf >> z);
		}
	}
	hasTraits = s && te;
	return true;
}

// a file or folder to the system's Trash (recoverable); false if it could
// not be (the World Picker deletes worlds with it)
bool moveToTrash(const fs::path& file) {
	std::error_code ec;
#if defined(_WIN32)
	// the Recycle Bin (SHFileOperation with undo)
	std::wstring from = file.wstring();
	from.push_back(L'\0');
	from.push_back(L'\0');
	SHFILEOPSTRUCTW op{};
	op.wFunc = FO_DELETE;
	op.pFrom = from.c_str();
	op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
	return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
#elif defined(__APPLE__)
	const char* home = getenv("HOME");
	if (!home)
		return false;
	fs::path trash = fs::path(home) / ".Trash";
	fs::create_directories(trash, ec);
	fs::path to = trash / file.filename();
	for (int i = 1; fs::exists(to, ec) && i < 1000; i++)
		to = trash / fmt::format("{} {}{}", file.stem().string(), i, file.extension().string());
	fs::rename(file, to, ec);
	return !ec;
#else
	// the freedesktop.org Trash ($XDG_DATA_HOME/Trash, or ~/.local/share/Trash)
	fs::path base;
	if (const char* x = getenv("XDG_DATA_HOME"); x && *x)
		base = x;
	else if (const char* home = getenv("HOME"))
		base = fs::path(home) / ".local" / "share";
	else
		return false;
	fs::path files = base / "Trash" / "files", info = base / "Trash" / "info";
	fs::create_directories(files, ec);
	fs::create_directories(info, ec);
	std::string name = file.filename().string();
	for (int i = 1; (fs::exists(files / name, ec) || fs::exists(info / (name + ".trashinfo"), ec)) && i < 1000; i++)
		name = fmt::format("{}.{}{}", file.stem().string(), i, file.extension().string());
	{
		std::time_t now = std::time(nullptr);
		char when[32];
		std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S", std::localtime(&now));
		std::ofstream ti(info / (name + ".trashinfo"));
		ti << "[Trash Info]\nPath=" << fs::absolute(file).string() << "\nDeletionDate=" << when << "\n";
	}
	fs::rename(file, files / name, ec);
	if (ec) {
		// another drive: copy, then remove
		std::error_code ec2;
		if (fs::is_directory(file, ec2)) {
			fs::copy(file, files / name, fs::copy_options::recursive, ec2);
			if (!ec2)
				fs::remove_all(file, ec2);
		} else {
			fs::copy_file(file, files / name, ec2);
			if (!ec2)
				fs::remove(file, ec2);
		}
		if (ec2) {
			fs::remove(info / (name + ".trashinfo"), ec2);
			return false;
		}
	}
	return true;
#endif
}

static bool generatedName(const std::string& stem) {
	if (stem.size() != 4 || stem[0] != 'z')
		return false;
	for (size_t i = 1; i < 4; i++)
		if (!((stem[i] >= '0' && stem[i] <= '9') || (stem[i] >= 'a' && stem[i] <= 'z')))
			return false;
	return true;
}

void tidyGeneratedGenomes() {
	if (engine.version != 2 || devenv("OPENC2E_NO_GENOME_TIDY") || engine.currentworlddir.empty())
		return;
	std::error_code ec;
	fs::path genetics = getUserDataDir() / "Genetics";
	fs::path worlds = engine.currentworlddir.parent_path();
	if (!fs::is_directory(genetics, ec) || !fs::is_directory(worlds, ec))
		return;
	// every generated name any world's saved text mentions (an egg's genome,
	// a pregnancy's baby, a record): read whole, the names picked out
	std::set<std::string> used;
	int savesRead = 0;
	for (auto& w : fs::directory_iterator(worlds, ec)) {
		std::error_code e2;
		for (auto& f : fs::recursive_directory_iterator(w.path(), e2)) {
			if (!f.is_regular_file(e2) || f.path().extension() != ".txt")
				continue;
			std::ifstream in(f.path(), std::ios::binary);
			std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			if (f.path().filename() == "state.txt")
				savesRead++;
			for (size_t i = 0; i + 4 <= text.size(); i++) {
				if (text[i] != 'z' || (i > 0 && std::isalnum((unsigned char)text[i - 1])))
					continue;
				if (i + 4 < text.size() && std::isalnum((unsigned char)text[i + 4]))
					continue;
				std::string n = text.substr(i, 4);
				if (generatedName(n))
					used.insert(n);
			}
		}
	}
	if (savesRead == 0)
		return; // nothing read: keep everything
	auto cutoff = fs::file_time_type::clock::now() - std::chrono::hours(24);
	std::vector<fs::path> gone;
	for (auto& f : fs::directory_iterator(genetics, ec)) {
		std::error_code e2;
		if (!f.is_regular_file(e2))
			continue;
		std::string ext = f.path().extension().string(), stem = f.path().stem().string();
		if ((ext != ".gen" && ext != ".season" && ext != ".temperament" && ext != ".mind") || !generatedName(stem) || used.count(stem))
			continue;
		if (f.last_write_time(e2) > cutoff || e2)
			continue;
		gone.push_back(f.path());
	}
	if (gone.empty())
		return;
	auto t0 = std::chrono::steady_clock::now();
	int moved = 0, failed = 0;
	for (auto& f : gone)
		(moveToTrash(f) ? moved : failed)++;
	double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	fmt::print("* Tidied the Genetics folder: {} unused generated genome files to the Trash ({} kept: named in a world's save; {} could not be moved; {:.1f} s)\n",
		moved, used.size(), failed, secs);
}

std::string inseminationBlock(CreatureAgent* mumAgent) {
	if (!mumAgent || engine.version != 2)
		return "only in Creatures 2";
	oldCreature* mum = dynamic_cast<oldCreature*>(mumAgent->getCreature());
	Agent* body = dynamic_cast<Agent*>(mumAgent);
	if (!mum || !body || !mum->isAlive())
		return "they are not alive";
	if (!mum->isFemale())
		return "only a female can carry an egg";
	if ((int)mum->getStage() < 2)
		return "they are too young: creatures carry eggs from adolescence";
	if (TestCreatures::is(mum))
		return "they are a test creature from the Breed Builder";
	if (body->babymoniker != 0 || mum->getPregnant() != 0)
		return "they are already pregnant";
	if (!fertileBySetting(mum)) {
		if (mum->fertilityOverride >= 0)
			return "their Infertile box is ticked (Reproductive tab)";
		static const char* kinds[] = {"norns", "grendels", "ettins", "norns"}; // (geats follow norns)
		return fmt::format("breeding is off for {} (Preferences, World tab)", kinds[std::min(3, (int)mum->getGenus())]);
	}
	return "";
}

// (for the log: the seasonal rhythm and temperament its genes gave a child, Nature.h)
static std::pair<float, std::string> grownInto(const std::string& name) {
	float season = 0;
	Temperament t;
	SeasonalRhythm::load(name, season);
	Temperaments::load(name, t);
	return {season, Temperaments::toLine(t)};
}

bool inseminate(CreatureAgent* mumAgent, const InseminationDonor& donor, std::string& why) {
	why = inseminationBlock(mumAgent);
	if (why.empty() && !donor.genome)
		why = "the donor's genes could not be read";
	if (why.empty() && TestCreatures::is(donor.moniker))
		why = "the donor is a test creature from the Breed Builder";
	oldCreature* mum = mumAgent ? dynamic_cast<oldCreature*>(mumAgent->getCreature()) : nullptr;
	Agent* mumBody = dynamic_cast<Agent*>(mumAgent);
	if (why.empty()) {
		// the same kind, or one that may breed with it (Interbreeding.h): the genus gene's genus (0 norn, 1 grendel, 2 ettin)
		int donorGenus = -1;
		for (auto& gn : donor.genome->genes)
			if (auto* g = dynamic_cast<creatureGenusGene*>(gn.get())) {
				donorGenus = g->genus;
				break;
			}
		if (!Interbreeding::mayPair(donorGenus, (int)mum->getGenus()))
			why = "the donor is not of a kind they breed with";
	}
	std::string mumMon = mum ? world.history->findMoniker(mum->getGenome()) : std::string();
	std::string donorName = donor.moniker.empty() ? donor.label : donor.moniker;
	if (!why.empty()) {
		fmt::print("* INSEMINATE {} with {}: not done ({})\n", mumMon, donorName, why);
		return false;
	}
	CrossReport rep;
	std::shared_ptr<genomeFile> child = crossGenomes(*mum->getGenome(), *donor.genome, mumMon, donor.moniker, &rep);
	// flight (Flight.h): the copies it gets, and the look that goes with them
	const Flight::Gene flight = Flight::conceive(*child, mumMon, donor.moniker, false);
	const Hopping::Gene hops = Hopping::conceive(mumMon, donor.moniker, false); // (and hopping: Hopping.h)
	std::string name = storeGenome(*child);
	if (name.empty()) {
		why = "the baby's genome could not be stored";
		return false;
	}
	mumBody->babymoniker = genomeNameToInt(name);
	mum->setPregnant(255);
	Experiments::conceived(name, mumMon, donor.moniker, donor.genome.get()); // (Zeetures' own genes)
	Flight::conceived(name, flight);
	Hopping::conceived(name, hops);
	// her life story: pregnant, marked inseminated (the Chronicles Kit words
	// it so); the donor's too, if it is a creature with a record
	world.history->tell(mumMon, storyEntry::pregnant, donor.moniker, donor.moniker.empty() ? "inseminated:" + donor.label : "inseminated");
	if (!donor.moniker.empty())
		world.history->tell(donor.moniker, storyEntry::fathered, mumMon, "donor");
	const auto traits = grownInto(name);
	fmt::print("* INSEMINATE {} with {}: conceived, genome {} ({} genes: {} from her, {} from the donor, {} crossovers, {} mutations, {} duplications, {} losses; seasonal rhythm {:+.2f}; temperament {})\n",
		mumMon, donorName, name, rep.genes, rep.fromMum, rep.fromDad, rep.crossovers, rep.mutations, rep.duplications, rep.deletions, traits.first, traits.second);
	return true;
}

// The world at its population limit, as the game's own scripts see it (the
// norns at EGGL, which counts every creature: caosVM_variables.cpp)
static bool atPopulationLimit() {
	int limit = populationLimit();
	if (limit <= 0)
		return false;
	int creatures = 0;
	for (auto& a : world.agents)
		if (a && a->family == 4 && !a->isDying())
			creatures++;
	return creatures >= limit;
}

bool scarceAtLimit(int alive, int gameKeeps) {
	return alive < std::max(2, gameKeeps);
}

// Their eggs: the grendels' egg pile (2 5 4) and the egg machine's (2 5 3),
// and a norn-style egg (2 5 2) whose genome (OV00, a moniker) is a grendel's
// or an ettin's (laid by one). (Frankenstein's creature rises whatever the
// limit: Lightning.h.)
int grendelOrEttinEgg(Agent* egg) {
	if (!egg || egg->family != 2 || egg->genus != 5)
		return 0;
	if (egg->species == 4)
		return 2;
	if (egg->species == 3)
		return 3;
	if (egg->species != 2 || !egg->var[0].hasInt() || egg->var[0].getInt() == 0)
		return 0;
	std::string name = genomeNameFromInt(egg->var[0].getInt());
	std::shared_ptr<genomeFile> g;
	if (world.history->hasMoniker(name))
		g = world.history->getMoniker(name).genome.lock();
	if (!g)
		g = world.loadGenome(name);
	if (!g)
		return 0;
	for (auto& gn : g->genes)
		if (auto* genus = dynamic_cast<creatureGenusGene*>(gn.get()))
			return genus->genus == 1 ? 2 : genus->genus == 2 ? 3 : 0;
	return 0;
}

bool comesFirst(int genus) {
	if (genus != 2 && genus != 3)
		return false;
	int alive = 0;
	for (auto& a : world.agents) {
		if (!a || a->isDying())
			continue;
		if (a->family == 4 && a->genus == genus) {
			auto* ca = dynamic_cast<CreatureAgent*>(a.get());
			if (!ca || !ca->getCreature() || (ca->getCreature()->isAlive() && !TestCreatures::is(a.get())))
				alive++;
		} else if (a->family == 2 && a->genus == 5 && a->vm && a->vm->currentscript && a->vm->lock && grendelOrEttinEgg(a.get()) == genus)
			alive++; // (hatching)
	}
	return scarceAtLimit(alive, Kinds::gameKeeps(genus));
}

// After a mating, with an egg or (at the population limit) without, desire
// rests for both (owner, 2026-11-26: creatures should find each other to
// mate, and explore): company raises the Sex drive again within about half
// a minute, and a pair kissing at the limit was back at 200 in 70 mind
// ticks, so desire alone held crowds together. Held under 32 for
// OPENC2E_SATED_TICKS (developer aid) or 6000 world ticks, about ten minutes.
static void matedNow(oldCreature* c) {
	static const unsigned int ticks = devenv("OPENC2E_SATED_TICKS") ? (unsigned int)atoi(devenv("OPENC2E_SATED_TICKS")) : 6000u;
	c->satedUntil = world.tickcount + ticks;
	if (c->getChemical(13) > 32)
		c->subChemical(13, (unsigned char)(c->getChemical(13) - 32));
}

bool layLoneEgg(CreatureAgent* a) {
	oldCreature* mum = a ? dynamic_cast<oldCreature*>(a->getCreature()) : nullptr;
	Agent* body = dynamic_cast<Agent*>(a);
	if (!mum || !body || engine.version != 2 || !mum->isFemale() || !mum->getGenome() || TestCreatures::is(mum))
		return false;
	if (atPopulationLimit() && !comesFirst(body->genus))
		return false;
	if (body->babymoniker != 0 || mum->getPregnant() != 0)
		return false;
	if (Lightning::agelessNow(world.history->findMoniker(mum->getGenome()))) // (no young while ageless)
		return false;
	std::string mon = world.history->findMoniker(mum->getGenome());
	CrossReport rep;
	std::shared_ptr<genomeFile> child = crossGenomes(*mum->getGenome(), *mum->getGenome(), mon, mon, &rep);
	// flight (Flight.h): the copies it gets, and the look that goes with them
	const Flight::Gene flight = Flight::conceive(*child, mon, mon, false);
	const Hopping::Gene hops = Hopping::conceive(mon, mon, false); // (and hopping: Hopping.h)
	std::string name = storeGenome(*child);
	if (name.empty())
		return false;
	body->babymoniker = genomeNameToInt(name);
	mum->setPregnant(255);
	Experiments::conceived(name, mon, mon); // (lightning passed down, the Cryolab)
	Flight::conceived(name, flight);
	Hopping::conceived(name, hops);
	world.history->tell(mon, storyEntry::pregnant, mon, "alone");
	fmt::print("* LONE EGG {}: conceived on her own, genome {} ({} genes, {} mutations)\n", mon, name, rep.genes, rep.mutations);
	return true;
}

bool eggsInWater() { // (on unless unticked: owner, 2026-12-18)
	return readPlayerSetting("eggs-in-water") != "0";
}

void setEggsInWater(bool on) {
	writePlayerSetting("eggs-in-water", on ? "1" : "0");
}

bool tryConceive(CreatureAgent* a, CreatureAgent* b) {
	if (!a || !b || engine.version != 2 || a == b)
		return false;
	oldCreature* ca = dynamic_cast<oldCreature*>(a->getCreature());
	oldCreature* cb = dynamic_cast<oldCreature*>(b->getCreature());
	if (!ca || !cb || ca->isFemale() == cb->isFemale())
		return false;
	CreatureAgent* mumAgent = ca->isFemale() ? a : b;
	CreatureAgent* dadAgent = ca->isFemale() ? b : a;
	oldCreature* mum = ca->isFemale() ? ca : cb;
	oldCreature* dad = ca->isFemale() ? cb : ca;
	Agent* mumBody = dynamic_cast<Agent*>(mumAgent);
	if (!mumBody)
		return false;

	static const bool test = devenv("OPENC2E_TEST_CONCEIVE") != nullptr;
	// (the chance that a mating takes, but for inbred lines and their weaknesses)
	auto takes = [&] {
		return (mum->getFertile() / 255.0f) * (0.5f + 0.5f * mum->getReceptive() / 255.0f) *
											   stageFertility((int)mum->getStage()) * stageFertility((int)dad->getStage()) *
											   Relationships::mateFactor(a, b) *
											   // the breeding season (Temperament.h, SeasonalRhythm)
											   SeasonalRhythm::fertilityFactor((int)world.season, mum->seasonalZ, (int)mum->getStage(),
												   dad->seasonalZ, (int)dad->getStage()) *
											   // the air they have lived in (Warmth.h)
											   Warmth::fertility(mum, world.history->findMoniker(mum->getGenome())) *
											   Warmth::fertility(dad, world.history->findMoniker(dad->getGenome())) *
											   // radiation (Exposure.h; owner, 2026-11-21)
											   Exposure::fertilityFactor(world.history->findMoniker(mum->getGenome())) *
											   Exposure::fertilityFactor(world.history->findMoniker(dad->getGenome()));
	};
	const float luck = rand_float(0, 1);
	const char* why = nullptr;
	if (mumBody->babymoniker != 0 || mum->getPregnant() != 0)
		why = "she is already pregnant";
	else if (TestCreatures::is(mum) || TestCreatures::is(dad))
		why = "one is a test creature";
	else if (!fertileBySetting(mum))
		why = "she is set infertile";
	else if (!fertileBySetting(dad))
		why = "he is set infertile";
	// Frankenstein's creatures (Lightning.h): two of them, a match, mortal
	// and fertile again; one alone has no young
	else if (!test && !Lightning::brideFound(world.history->findMoniker(mum->getGenome()), world.history->findMoniker(dad->getGenome())) &&
			 (Lightning::infertile(world.history->findMoniker(mum->getGenome())) || Lightning::infertile(world.history->findMoniker(dad->getGenome()))))
		why = "Frankenstein's creature has no young";
	// ageless (Lightning.h): no young while it lasts (owner, 2026-12-13)
	else if (!test && (Lightning::agelessNow(world.history->findMoniker(mum->getGenome())) || Lightning::agelessNow(world.history->findMoniker(dad->getGenome()))))
		why = "an ageless one has no young";
	else if (kinBarred(a, b))
		why = "close kin, and an unrelated partner is alive";
	else if (!test && Relationships::mateFactor(a, b) <= 0.0f)
		why = "they dislike or fear each other";
	// At the population limit a willing pair's kiss is still a mating, but
	// no egg comes of it: it eases both their Sex drives (owner, 2026-11-26).
	// C2's kiss script never mated at the limit, so desire, which company
	// raises, stayed near its top in 68 of 80 creatures, and they gathered
	// in crowds of would-be mates kissing to no end.
	// (but for grendels and ettins while they are scarce: comesFirst)
	else if (!test && atPopulationLimit() && !comesFirst(mumBody->genus))
		why = "the world is at its population limit";
	else if (!test && mum->getFertile() == 0)
		why = "she is not fertile";
	else if (!test && dad->getFertile() == 0)
		why = "he is not fertile";
	// her receptiveness adds to the chance rather than being required: with
	// the body chemistry as openc2e runs it, a norn's fertility (105) rarely
	// climbs high enough for her genes to make her receptive (2026-11-10)
	else if (!test && luck > takes() * mum->inborn.fertility * dad->inborn.fertility) { // (Inbreeding.h)
		why = "chance";
		if (luck <= takes()) // (only that did it)
			for (auto* c : {mum, dad})
				if (c->inborn.fertility < 0.97f)
					Inbreeding::noteTrouble(world.history->findMoniker(c->getGenome()), "lowfertility");
	}
	std::string mumMon = world.history->findMoniker(mum->getGenome());
	std::string dadMon = world.history->findMoniker(dad->getGenome());
	// (with an egg or without: but not one it dislikes)
	if (!why || Relationships::mateFactor(a, b) > 0.0f) {
		HandHolding::mated(dynamic_cast<Agent*>(a), dynamic_cast<Agent*>(b));
		HeartSign::mated(dynamic_cast<Agent*>(a), dynamic_cast<Agent*>(b));
	}
	if (why) {
		fmt::print("* MATE {} and {}: no conception ({}; her fertile {} receptive {} stage {}, his fertile {} stage {})\n", mumMon, dadMon, why,
			(int)mum->getFertile(), (int)mum->getReceptive(), (int)mum->getStage(), (int)dad->getFertile(), (int)dad->getStage());
		if (std::string(why) == "the world is at its population limit") {
			int herSex = mum->getChemical(13), hisSex = dad->getChemical(13); // (C2: drive d is chemical d + 1)
			matedNow(mum);
			matedNow(dad);
			fmt::print("* MATE {} and {}: a kiss without an egg, Sex eased (hers {} to {}, his {} to {})\n", mumMon, dadMon, herSex,
				(int)mum->getChemical(13), hisSex, (int)dad->getChemical(13));
		}
		return false;
	}

	CrossReport rep;
	std::shared_ptr<genomeFile> child = crossGenomes(*mum->getGenome(), *dad->getGenome(), mumMon, dadMon, &rep);
	// a parent struck by lightning (Lightning.h) passes on strange changes
	if (int owed = Lightning::takeGermline(mumMon) + Lightning::takeGermline(dadMon); owed > 0) {
		int made = 0;
		if (auto m = mutatedCopy(*child, owed, &made); m && made > 0) {
			child = m;
			rep.mutations += made;
			fmt::print("* {} more mutation{} from lightning\n", made, made == 1 ? "" : "s");
		}
	}
	// flight (Flight.h): the copies it gets, and the look that goes with them
	const Flight::Gene flight = Flight::conceive(*child, mumMon, dadMon, false);
	const Hopping::Gene hops = Hopping::conceive(mumMon, dadMon, false); // (and hopping: Hopping.h)
	std::string name = storeGenome(*child);
	if (name.empty())
		return false;
	mumBody->babymoniker = genomeNameToInt(name);
	mum->setPregnant(255);
	Experiments::conceived(name, mumMon, dadMon); // (lightning passed down, the Cryolab)
	Flight::conceived(name, flight);
	Hopping::conceived(name, hops);
	matedNow(mum);
	matedNow(dad);
	Relationships::conceived(mumAgent, dadAgent);
	{ // (both of them under water)
		auto* sm = dynamic_cast<SkeletalCreature*>(mumAgent);
		auto* sd = dynamic_cast<SkeletalCreature*>(dadAgent);
		if (sm && sd && sm->stretchedOut() && sd->stretchedOut())
			Achievements::note("making_waves", mumMon);
	}
	world.history->tell(mumMon, storyEntry::pregnant, dadMon);
	world.history->tell(dadMon, storyEntry::fathered, mumMon);
	const auto traits = grownInto(name);
	fmt::print("* MATE {} and {}: conceived, genome {} ({} genes: {} from her, {} from him, {} crossovers, {} mutations, {} duplications, {} losses; seasonal rhythm {:+.2f} from {:+.2f} and {:+.2f}; temperament {})\n",
		mumMon, dadMon, name, rep.genes, rep.fromMum, rep.fromDad, rep.crossovers, rep.mutations, rep.duplications, rep.deletions, traits.first,
		mum->seasonalZ, dad->seasonalZ, traits.second);
	return true;
}
