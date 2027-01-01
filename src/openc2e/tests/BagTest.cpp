// The Bag of Holding (Bag.h): what it reads from an item's record, how a
// twin's egg is renamed, and how it is saved.

#include "openc2e/Bag.h"
#include "openc2e/creatures/Breeding.h"

#include <fmt/format.h>
#include <gtest/gtest.h>

namespace {
const std::string CARROT = "kind simp\nclassifier 2 6 3\nplane 4000\npos 10 20\npart 0 carr 8 0 0 0 2 1 0 0 anim 0\n";
std::string egg() {
	return fmt::format("kind simp\nclassifier 2 5 2\nvar 0 i {}\nvar 1 i {}\npart 0 eggs 0 0 0 0 8 3 0 0 anim 0\n"
					   "genome zabc\nunborn heredity-loci a b\nunborn nature-unborn zabc 1 2 3\n",
		genomeNameToInt("zabc"), genomeNameToInt("zabc") + 1);
}
} // namespace

TEST(Bag, ReadsARecord) {
	const Bag::Item i = Bag::read("Carrot", CARROT);
	EXPECT_EQ(i.family, 2);
	EXPECT_EQ(i.genus, 6);
	EXPECT_EQ(i.species, 3);
	EXPECT_FALSE(i.egg);
	ASSERT_EQ(i.pics.size(), 1u);
	EXPECT_EQ(i.pics[0].sprite, "carr");
	EXPECT_EQ(i.pics[0].frame, 11u); // first 8, base 2, pose 1
}

TEST(Bag, ATwinHasItsOwnGenomeName) {
	const std::string r = Bag::renamed(egg(), "zabc", "zxyz");
	EXPECT_EQ(r.find("zabc"), std::string::npos);
	EXPECT_NE(r.find(fmt::format("var 0 i {}\n", genomeNameToInt("zxyz"))), std::string::npos);
	EXPECT_NE(r.find(fmt::format("var 1 i {}\n", genomeNameToInt("zabc") + 1)), std::string::npos); // (not its genome)
	EXPECT_NE(r.find("unborn nature-unborn zxyz 1 2 3\n"), std::string::npos);
	EXPECT_NE(r.find("unborn heredity-loci a b\n"), std::string::npos);
	const Bag::Item i = Bag::read("Egg", r);
	EXPECT_TRUE(i.egg);
	EXPECT_EQ(i.genome, "zxyz");
}

TEST(Bag, EggsAreNeverStacked) {
	const Bag::Item c = Bag::read("Carrot", CARROT), e = Bag::read("Egg", egg());
	EXPECT_TRUE(Bag::alike(c, c));
	EXPECT_FALSE(Bag::alike(c, e));
	EXPECT_FALSE(Bag::alike(e, e));
}

TEST(Bag, SavedAndReadBack) {
	Bag::reset();
	std::istringstream a("Bag\\\\of\\nthings\\tx\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n"), s("Picnic"), si("Carrot\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n"), b("77");
	Bag::readLine("bag-item", a);
	Bag::readLine("bag-set", s);
	Bag::readLine("bag-set-item", si);
	Bag::readLine("bag-batch", b);
	ASSERT_EQ(Bag::items().size(), 1u);
	EXPECT_EQ(Bag::items()[0].name, "Bag\\of\nthings\tx");
	ASSERT_EQ(Bag::sets().size(), 1u);
	EXPECT_EQ(Bag::sets()[0].items.size(), 1u);
	std::ostringstream out;
	Bag::save(out);
	EXPECT_EQ(out.str(), "bag-item Bag\\\\of\\nthings\\tx\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n\n"
						 "bag-set Picnic\nbag-set-item Carrot\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n\nbag-batch 77\n");
	Bag::reset();
	EXPECT_TRUE(Bag::items().empty());
}
