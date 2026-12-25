// The brain's lobes in the order a C2 genome's other genes number them,
// whatever their order in its file (BrainProfiles::lobesInOrder; the Leopard
// Ettins fainted for good soon after hatching, Bunni, 2026-12-25).
#include "creatures/BrainProfiles.h"
#include "fileformats/genomeFile.h"

#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <vector>

namespace {
// lobe genes by id (and generation), as they come in the file
genomeFile genomeOf(const std::vector<std::pair<int, int>>& lobes) {
	genomeFile g;
	for (auto [id, generation] : lobes) {
		auto l = std::make_unique<oldBrainLobeGene>(2);
		l->note.which = (uint8_t)id;
		l->header.generation = (uint8_t)generation;
		g.genes.push_back(std::move(l));
		g.genes.push_back(std::make_unique<organGene>(2, false)); // (other genes between)
	}
	return g;
}
std::vector<int> order(const genomeFile& g) {
	std::vector<int> out;
	for (auto* l : BrainProfiles::lobesInOrder(g))
		out.push_back(l->note.which + 100 * l->header.generation);
	return out;
}
} // namespace

TEST(LobeOrder, TheGamesOwnStayAsTheyAre) {
	auto g = genomeOf({{1, 0}, {2, 0}, {3, 0}, {4, 0}, {8, 0}, {9, 0}, {5, 0}, {6, 0}, {7, 0}, {10, 0}});
	EXPECT_EQ(order(g), (std::vector<int>{1, 2, 3, 4, 8, 9, 5, 6, 7, 10}));
	EXPECT_FALSE(BrainProfiles::lobesOutOfOrder(g));
}

TEST(LobeOrder, AddedLobesComeAfterAsTheyCome) { // Canny Norns
	auto g = genomeOf({{1, 0}, {2, 0}, {3, 0}, {4, 0}, {8, 0}, {9, 0}, {5, 0}, {6, 0}, {7, 0}, {10, 0}, {0, 0}, {11, 0}, {12, 0}});
	EXPECT_EQ(order(g), (std::vector<int>{1, 2, 3, 4, 8, 9, 5, 6, 7, 10, 0, 11, 12}));
	EXPECT_FALSE(BrainProfiles::lobesOutOfOrder(g));
}

TEST(LobeOrder, ShuffledLobesGoBackToTheirPlaces) { // Leopard Ettins
	auto g = genomeOf({{3, 0}, {4, 0}, {8, 0}, {9, 0}, {5, 0}, {6, 0}, {7, 0}, {10, 0}, {1, 0}, {2, 0}});
	EXPECT_EQ(order(g), (std::vector<int>{1, 2, 3, 4, 8, 9, 5, 6, 7, 10}));
	EXPECT_TRUE(BrainProfiles::lobesOutOfOrder(g));
}

TEST(LobeOrder, DuplicatedLobesComeLast) {
	auto g = genomeOf({{1, 0}, {2, 0}, {3, 0}, {3, 1}, {4, 0}, {8, 0}, {9, 0}, {5, 0}, {6, 0}, {7, 0}, {10, 0}, {0, 0}});
	EXPECT_EQ(order(g), (std::vector<int>{1, 2, 3, 4, 8, 9, 5, 6, 7, 10, 0, 103}));
	EXPECT_FALSE(BrainProfiles::lobesOutOfOrder(g));
}
