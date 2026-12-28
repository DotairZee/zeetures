// Breed slots of one to four letters (creatures/BreedSlots.h): every slot
// there was before four letters keeps its number, its name, and its bytes in
// a genome, and a genome from before reads as it did, mutated part bytes and
// all (fileformats/genomeFile.h, creatureAppearanceGene).

#include "common/io/SpanReader.h"
#include "common/io/VectorWriter.h"
#include "creatures/BreedSlots.h"
#include "creatures/Breeding.h"
#include "fileformats/genomeFile.h"
#include "openc2eimgui/Breeds.h"

#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr int OLD_SLOTS = 16384; // before four letters

// the formulas as they were
std::string oldName(int slot) {
	if (slot < 26)
		return std::string(1, (char)('a' + slot));
	if (slot < 26 + 26 * 26) {
		int n = slot - 26;
		return std::string(1, (char)('a' + (n / 26) % 26)) + (char)('a' + n % 26);
	}
	int n = slot - 26 - 26 * 26;
	return std::string(1, (char)('a' + (n / 676) % 26)) + (char)('a' + (n / 26) % 26) + (char)('a' + n % 26);
}
uint8_t oldSlotByte(int slot) {
	return (uint8_t)(slot & 255);
}
uint8_t oldSpeciesByte(int species, int slot) {
	return (uint8_t)((species & 3) | (((slot >> 8) & 63) << 2));
}
int oldSlot(uint8_t speciesByte, uint8_t slotByte) {
	return slotByte | ((speciesByte >> 2) << 8);
}

// a C2 genome of appearance genes: each its flags, part, slot, and species bytes
std::vector<uint8_t> genomeOf(const std::vector<std::vector<uint8_t>>& genes) {
	std::vector<uint8_t> d{'d', 'n', 'a', '2'};
	for (auto& g : genes)
		for (uint8_t b : {(uint8_t)'g', (uint8_t)'e', (uint8_t)'n', (uint8_t)'e', (uint8_t)2, (uint8_t)2, (uint8_t)1, (uint8_t)0, (uint8_t)0, g[0], (uint8_t)128, g[1], g[2], g[3]})
			d.push_back(b);
	for (char c : {'g', 'e', 'n', 'd'})
		d.push_back((uint8_t)c);
	d.resize(C2_GENOME_BLOCK, 0);
	return d;
}
std::unique_ptr<genomeFile> parsed(const std::vector<uint8_t>& d) {
	auto g = std::make_unique<genomeFile>();
	SpanReader r(std::span<const uint8_t>(d.data(), d.size()));
	r >> *g;
	return g;
}
std::vector<uint8_t> written(const genomeFile& g) {
	VectorWriter w;
	w << g;
	return w.vector();
}
creatureAppearanceGene& looks(genomeFile& g, size_t i) {
	return *dynamic_cast<creatureAppearanceGene*>(g.genes.at(i).get());
}
// the four bytes of the i-th gene in a written genome (as genomeOf has them)
std::vector<uint8_t> bytesAt(const std::vector<uint8_t>& d, size_t i) {
	const size_t at = 4 + 14 * i;
	return {d[at + 9], d[at + 11], d[at + 12], d[at + 13]};
}

} // namespace

TEST(BreedSlots, NamesGoThereAndBack) {
	const std::vector<std::pair<int, std::string>> known{{0, "a"}, {25, "z"}, {26, "aa"}, {255, "iv"}, {256, "iw"}, {701, "zz"}, {702, "aaa"},
		{16383, "xfd"}, {16384, "xfe"}, {18277, "zzz"}, {18278, "aaaa"}, {18279, "aaab"}, {475253, "zzzz"}};
	for (auto& [slot, name] : known) {
		EXPECT_EQ(breedSlotName(slot), name);
		EXPECT_EQ(breedSlotFromName(name), slot);
	}
	EXPECT_EQ(BREED_SLOTS, 26 + 676 + 17576 + 456976);
	std::set<std::string> all;
	for (int slot = 0; slot < BREED_SLOTS; slot++) {
		const std::string name = breedSlotName(slot);
		ASSERT_EQ(breedSlotFromName(name), slot) << name;
		all.insert(name);
	}
	EXPECT_EQ((int)all.size(), BREED_SLOTS);
	EXPECT_EQ(breedSlotFromName("ZzZz"), 475253);
	EXPECT_EQ(breedSlotName(-1), "?");
	EXPECT_EQ(breedSlotName(BREED_SLOTS), "?");
	for (const char* no : {"", "aaaaa", "aa1a", "a-aa", "aaa ", "?"})
		EXPECT_EQ(breedSlotFromName(no), -1) << no;
}

TEST(BreedSlots, SlotsFromBeforeAreWhereTheyWere) {
	auto g = parsed(genomeOf({{7, 0, 0, 0}}));
	auto& a = looks(*g, 0);
	for (int slot = 0; slot < OLD_SLOTS; slot++) {
		ASSERT_EQ(breedSlotName(slot), oldName(slot));
		for (int species = 0; species < 4; species++) {
			a.part = (uint8_t)(slot % 5);
			setGeneBreed(a.species, a.variant, species, slot);
			ASSERT_EQ(a.bytes(), (std::array<uint8_t, 4>{7, a.part, oldSlotByte(slot), oldSpeciesByte(species, slot)})) << slot;
		}
	}
	EXPECT_EQ(bytesAt(written(*g), 0), (std::vector<uint8_t>{7, 3, 255, 255})); // (species 3, slot 16383)
}

TEST(BreedSlots, EverySlotGoesThroughAGenome) {
	std::vector<int> slots{0, 25, 26, 255, 256, 701, 702, OLD_SLOTS - 1, OLD_SLOTS, FOUR_LETTER_SLOT - 1, FOUR_LETTER_SLOT, BREED_SLOTS - 1};
	for (int s = 0; s < BREED_SLOTS; s += 997)
		slots.push_back(s);
	for (int slot : slots)
		for (int species = 0; species < 4; species++) {
			auto g = parsed(genomeOf({{1, 0, 0, 0}, {0, 1, 0, 0}, {7, 2, 0, 0}, {33, 3, 0, 0}, {17, 4, 0, 0}}));
			for (size_t part = 0; part < 5; part++)
				setGeneBreed(looks(*g, part).species, looks(*g, part).variant, species, slot);
			const auto d = written(*g);
			ASSERT_EQ(d.size(), C2_GENOME_BLOCK);
			auto back = parsed(d);
			ASSERT_EQ(back->genes.size(), 5u);
			for (size_t part = 0; part < 5; part++) {
				auto& a = looks(*back, part);
				ASSERT_EQ(a.part, part);
				ASSERT_EQ(geneBreedSpecies(a.species), species);
				ASSERT_EQ(geneBreedSlot(a.species, a.variant), slot);
				ASSERT_EQ(a.header.flags(), looks(*g, part).header.flags());
				ASSERT_EQ((bytesAt(d, part)[0] & creatureAppearanceGene::FAR_SLOT) != 0, slot >= OLD_SLOTS);
			}
			ASSERT_EQ(written(*back), d);
			// back to a slot from before: nothing left of the far one
			for (size_t part = 0; part < 5; part++)
				setGeneBreed(looks(*back, part).species, looks(*back, part).variant, species, 7);
			ASSERT_EQ(bytesAt(written(*back), 1), (std::vector<uint8_t>{0, 1, 7, (uint8_t)species}));
		}
}

TEST(BreedSlots, GenomesFromBeforeReadAsTheyDid) {
	// any part byte (a mutation can make it anything: 10, 11, 212, and 222
	// are in creatures the owner has), and any species byte
	for (int part = 0; part < 256; part++)
		for (int species = 0; species < 256; species++) {
			const uint8_t flags = (uint8_t)(part * 5 + species) & 63, slot = (uint8_t)(part ^ species);
			const auto d = genomeOf({{flags, (uint8_t)part, slot, (uint8_t)species}});
			auto g = parsed(d);
			auto& a = looks(*g, 0);
			ASSERT_EQ(a.part, part);
			ASSERT_EQ(a.variant, slot);
			ASSERT_EQ(a.species, species);
			ASSERT_EQ(geneBreedSpecies(a.species), species & 3);
			ASSERT_EQ(geneBreedSlot(a.species, a.variant), oldSlot((uint8_t)species, slot));
			ASSERT_EQ(written(*g), d);
		}
}

TEST(BreedSlots, OnlyAFlagMakesAFarSlot) {
	// a mutated old gene never comes to name a far slot, whichever byte it was
	const auto old = parsed(genomeOf({{1, 0, 7, 0}, {1, 1, 7, 0}, {1, 2, 7, 0}, {1, 3, 7, 0}, {1, 4, 7, 0}}));
	int strayParts = 0;
	for (int i = 0; i < 400; i++) {
		auto g = mutatedCopy(*old, 5);
		ASSERT_EQ(g->genes.size(), 5u);
		for (size_t k = 0; k < 5; k++) {
			auto& a = looks(*g, k);
			strayParts += a.part > 7;
			ASSERT_LT(geneBreedSlot(a.species, a.variant), OLD_SLOTS);
			ASSERT_EQ(bytesAt(written(*g), k)[0], 1);
		}
	}
	EXPECT_GT(strayParts, 0);
	// a far one keeps its flag through mutation, and is written as it is read
	auto far = parsed(genomeOf({{1, 0, 7, 0}, {1, 4, 7, 0}}));
	for (size_t k = 0; k < 2; k++)
		setGeneBreed(looks(*far, k).species, looks(*far, k).variant, 1, breedSlotFromName("fern"));
	for (int i = 0; i < 400; i++) {
		auto g = mutatedCopy(*far, 3);
		const auto d = written(*g);
		ASSERT_EQ(written(*parsed(d)), d);
		// (named or past zzzz, it always has a name to look for)
		for (size_t k = 0; k < 2; k++)
			ASSERT_FALSE(breedSlotName(geneBreedSlot(looks(*g, k).species, looks(*g, k).variant)).empty());
	}
}

TEST(BreedSlots, ChildrenHaveTheirParentsSlots) {
	auto mum = parsed(genomeOf({{0, 0, 7, 0}, {0, 1, 7, 0}})), dad = parsed(genomeOf({{0, 0, 7, 0}, {0, 1, 7, 0}}));
	const int far = breedSlotFromName("fern");
	for (size_t k = 0; k < 2; k++)
		setGeneBreed(looks(*dad, k).species, looks(*dad, k).variant, 2, far);
	int his = 0, hers = 0;
	for (int i = 0; i < 100; i++) {
		auto child = crossGenomes(*mum, *dad, "MUMS", "DADS");
		for (size_t k = 0; k < child->genes.size(); k++) {
			auto& a = looks(*child, k);
			const int slot = geneBreedSlot(a.species, a.variant);
			ASSERT_LT(a.part, 2);
			ASSERT_TRUE((slot == far && geneBreedSpecies(a.species) == 2) || (slot == 7 && geneBreedSpecies(a.species) == 0));
			(slot == far ? his : hers)++;
		}
	}
	EXPECT_GT(his, 0);
	EXPECT_GT(hers, 0);
}

TEST(BreedSlots, GenomesAreMovedInPlace) {
	using namespace Openc2eImgui;
	const int far = breedSlotFromName("fern");
	const auto old = genomeOf({{1, 0, 5, 1}, {1, 1, 6, 1}, {1, 10, 5, 1}, {1, 4, 5, 0}});
	const auto moved = GenomeWithBreedsMoved(old, {{{1, 5}, {2, far}}});
	ASSERT_EQ(moved.size(), old.size());
	EXPECT_EQ(bytesAt(moved, 0)[0], 65);
	EXPECT_EQ(bytesAt(moved, 1), bytesAt(old, 1));
	EXPECT_EQ(bytesAt(moved, 3), bytesAt(old, 3));
	auto g = parsed(moved);
	EXPECT_EQ(looks(*g, 0).part, 0);
	EXPECT_EQ(geneBreedSpecies(looks(*g, 0).species), 2);
	EXPECT_EQ(geneBreedSlot(looks(*g, 0).species, looks(*g, 0).variant), far);
	EXPECT_EQ(looks(*g, 2).part, 10); // (still no part at all)
	EXPECT_TRUE(GenomeAppearanceSlots(moved).count({2, far}));
	// and home again, byte for byte
	EXPECT_EQ(bytesAt(GenomeWithBreedsMoved(moved, {{{2, far}, {1, 5}}}), 0), bytesAt(old, 0));
}

TEST(BreedSlots, FileNames) {
	for (const char* yes : {"a04aaaa", "Q73ZZZZ", "b25fern", "a04k", "a04xfe", "n60zzz"})
		EXPECT_TRUE(isBreedFileStem(yes)) << yes;
	for (const char* no : {"a04aaaaa", "a04fer1", "r04fern", "a84fern", "a07fern", "fern", "a04", "a04fe-n"})
		EXPECT_FALSE(isBreedFileStem(no)) << no;
	char part;
	int species, stage, slot;
	bool female;
	ASSERT_TRUE(Openc2eImgui::ParseBreedFileName("B65Fern.S16", part, species, female, stage, slot));
	EXPECT_EQ(part, 'b');
	EXPECT_EQ(species, 2);
	EXPECT_TRUE(female);
	EXPECT_EQ(stage, 5);
	EXPECT_EQ(breedSlotName(slot), "fern");
	EXPECT_FALSE(Openc2eImgui::ParseBreedFileName("b65ferns.s16", part, species, female, stage, slot));
	// only four letters can be another kind of picture's name
	EXPECT_FALSE(slotMayBeAWord(breedSlotFromName("zzz")));
	EXPECT_TRUE(slotMayBeAWord(breedSlotFromName("aaaa")));
}
