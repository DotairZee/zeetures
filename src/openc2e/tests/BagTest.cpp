// The Bag of Holding (Bag.h): what it reads from an item's record, how a
// twin's egg is renamed, and how it is saved.

#include "openc2e/Bag.h"
#include "openc2e/creatures/Breeding.h"

#include <cmath>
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
	// (a line of the first kind, without pocket and number, is read too)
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
	EXPECT_EQ(out.str(), "bag-item Bag\\\\of\\nthings\\tx\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n\t\t0\n"
						 "bag-set Picnic\nbag-set-item Carrot\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n\t\t0\nbag-batch 77\n");
	Bag::reset();
	EXPECT_TRUE(Bag::items().empty());
}

namespace {
// a bag of carrots called a, b, c...
void carrots(const std::string& names) {
	Bag::reset();
	int n = 0;
	for (char c : names) {
		std::istringstream l(fmt::format("{}\tpart 0 carr 8 0 0 0 2 1 0 0 anim 0\\n\t\t{}", c, ++n));
		Bag::readLine("bag-item", l);
	}
}
std::string order() {
	std::string o;
	for (auto& i : Bag::items())
		o += i.name + (i.pocket.empty() ? "" : "(" + i.pocket + ")");
	return o;
}
} // namespace

TEST(Bag, ThingsArePutInThePlayersOrder) {
	carrots("abcde");
	Bag::place({0}, 2, true, false);
	EXPECT_EQ(order(), "bcade");
	Bag::place({4}, 0, false, false);
	EXPECT_EQ(order(), "ebcad");
	Bag::place({1, 3}, 4, true, false); // (a pile of the same)
	EXPECT_EQ(order(), "ecdba");
	Bag::place({1}, 1, false, false); // (beside itself)
	Bag::place({1}, 9, false, false);
	EXPECT_EQ(order(), "ecdba");
	std::vector<size_t> keep = {0, 2};
	size_t one = 4;
	Bag::arrange({4, 3, 1}, keep, one); // (e and d were left out: last)
	EXPECT_EQ(order(), "abced");
	EXPECT_EQ(keep, (std::vector<size_t>{3, 4}));
	EXPECT_EQ(one, 0u);
	Bag::reset();
}

TEST(Bag, Pockets) {
	carrots("abc");
	std::string why;
	EXPECT_EQ(Bag::addPocket("  Picnic ", why), "Picnic");
	EXPECT_EQ(Bag::addPocket("Picnic", why), "");
	EXPECT_FALSE(why.empty());
	EXPECT_EQ(Bag::addPocket("  ", why), "");
	EXPECT_EQ(Bag::addPocket("Nursery", why), "Nursery");
	Bag::toPocket({0, 2}, "Picnic");
	Bag::toPocket({1}, "Nowhere");
	EXPECT_EQ(order(), "a(Picnic)bc(Picnic)");
	Bag::place({1}, 2, false, true); // (into the pocket of the one it is put beside)
	EXPECT_EQ(order(), "a(Picnic)b(Picnic)c(Picnic)");
	EXPECT_FALSE(Bag::renamePocket("Picnic", "Nursery", why));
	EXPECT_TRUE(Bag::renamePocket("Picnic", "Food\tbox", why));
	Bag::movePocket("Nursery", -1);
	Bag::movePocket("Nursery", -1);
	EXPECT_EQ(Bag::pockets(), (std::vector<std::string>{"Nursery", "Food\tbox"}));
	Bag::toPocket({0}, "");
	// saved and read back
	std::ostringstream out;
	Bag::save(out);
	Bag::reset();
	EXPECT_TRUE(Bag::pockets().empty());
	std::istringstream in(out.str());
	for (std::string l; std::getline(in, l);) {
		std::istringstream w(l);
		std::string key;
		w >> key;
		Bag::readLine(key, w);
	}
	EXPECT_EQ(Bag::pockets(), (std::vector<std::string>{"Nursery", "Food\tbox"}));
	EXPECT_EQ(order(), "ab(Food\tbox)c(Food\tbox)");
	EXPECT_EQ(Bag::items()[2].came, 3u);
	Bag::removePocket(Bag::pockets()[1]);
	EXPECT_EQ(order(), "abc");
	Bag::reset();
}

TEST(Bag, ThingsStayWhereTheyWereLeft) {
	carrots("ab");
	Bag::leave(1, -40.4f, 312.0f);
	std::ostringstream out;
	Bag::save(out);
	Bag::reset();
	std::istringstream in(out.str());
	for (std::string l; std::getline(in, l);) {
		std::istringstream w(l);
		std::string key;
		w >> key;
		Bag::readLine(key, w);
	}
	EXPECT_FALSE(Bag::items()[0].placed);
	EXPECT_TRUE(Bag::items()[1].placed);
	EXPECT_EQ(Bag::items()[1].x, -40.0f);
	EXPECT_EQ(Bag::items()[1].y, 312.0f);
	// a copy is to go beside it, not on it
	std::string why;
	ASSERT_TRUE(Bag::duplicate(1, why));
	EXPECT_FALSE(Bag::items()[2].placed);
	EXPECT_EQ(Bag::items()[2].y, 312.0f);
	Bag::reset();
}

TEST(Bag, AFreeSpotIsClearOfTheRest) {
	EXPECT_EQ(Bag::freeSpot({}, {5, 6, 10, 10}).x, 5.0f);
	std::vector<Bag::Box> taken;
	for (int i = 0; i < 60; i++) {
		const Bag::Box b = Bag::freeSpot(taken, {100, 100, 60.0f + (float)(i % 3) * 30, 80});
		for (auto& o : taken)
			EXPECT_TRUE(std::abs(o.x - b.x) >= (o.w + b.w) / 2 || std::abs(o.y - b.y) >= (o.h + b.h) / 2);
		EXPECT_LT(std::abs(b.x - 100), 700); // (close by)
		taken.push_back(b);
	}
}

TEST(Bag, NamesHaveEvenCapitals) {
	EXPECT_EQ(Bag::evenCapitals("Baby's Milk"), "Baby's milk");
	EXPECT_EQ(Bag::evenCapitals("FLOOD VOLCANO"), "Flood volcano");
	EXPECT_EQ(Bag::evenCapitals("red berries"), "Red berries");
	EXPECT_EQ(Bag::evenCapitals("Pearl-Drop Seed"), "Pearl-drop seed");
	EXPECT_EQ(Bag::evenCapitals("Vitamin C"), "Vitamin C");
	EXPECT_EQ(Bag::evenCapitals("Big Easter Egg"), "Big Easter egg");
	EXPECT_EQ(Bag::evenCapitals("The DS9 TV Set"), "The DS9 TV set");
	EXPECT_EQ(Bag::evenCapitals("Toy: Blue Ball"), "Toy: Blue ball");
	EXPECT_EQ(Bag::evenCapitals("Pink Valentine's Card"), "Pink Valentine's card");
	EXPECT_EQ(Bag::evenCapitals("TV"), "TV");
	EXPECT_EQ(Bag::evenCapitals(""), "");
}
