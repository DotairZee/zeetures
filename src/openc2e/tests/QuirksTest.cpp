// Quirks as genes (Quirks.h): how each kind is come by and passed on, what
// shows, and that they are kept.

#include "World.h"
#include "creatures/BreedTraits.h"
#include "creatures/Quirks.h"

#include <gtest/gtest.h>
#include <map>
#include <set>
#include <sstream>

namespace {

struct Fresh {
	Fresh() { Quirks::reset(); }
	~Fresh() { Quirks::reset(); }
};

void readBack(const std::string& text) {
	std::istringstream in(text);
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		EXPECT_TRUE(Quirks::readLine(key, l)) << line.substr(0, 40);
	}
}

bool shows(const std::string& m, int q) {
	for (auto& s : Quirks::shown(m))
		if (s.quirk == q)
			return true;
	return false;
}

int young(const std::string& mum, const std::string& dad, int q, int n, const std::string& name, bool (*has)(const std::string&, int) = Quirks::written) {
	int with = 0;
	for (int i = 0; i < n; i++) {
		const std::string g = name + "g" + std::to_string(i), m = name + std::to_string(i);
		Quirks::inherit(g, mum, dad, false);
		Quirks::hatched(g, m);
		with += has(m, q);
	}
	return with;
}

} // namespace

TEST(Quirks, AHundredOfThem) {
	EXPECT_EQ((int)Quirks::QUIRKS, 100);
	std::set<std::string> keys, names;
	std::map<int, int> kinds;
	for (int q = 0; q < Quirks::QUIRKS; q++) {
		keys.insert(Quirks::key(q)), names.insert(Quirks::name(q));
		EXPECT_EQ(Quirks::fromKey(Quirks::key(q)), q);
		EXPECT_GT(std::string(Quirks::says(q)).size(), 10u) << q;
		kinds[Quirks::origin(q)]++;
		EXPECT_FALSE(Quirks::isFear(q) && Quirks::origin(q) != Quirks::LEARNED) << q;
	}
	EXPECT_EQ(keys.size(), 100u);
	EXPECT_EQ(names.size(), 100u);
	EXPECT_EQ(kinds[Quirks::FAMILY], 28);
	EXPECT_EQ(kinds[Quirks::PARTLY], 30);
	EXPECT_EQ(kinds[Quirks::CHANCE], 18);
	EXPECT_EQ(kinds[Quirks::LEARNED], 24);
	EXPECT_EQ(Quirks::fromKey("no such quirk"), -1);
}

TEST(Quirks, FoundersHaveAFewEach) {
	Fresh f;
	const int n = 2000;
	std::map<int, int> by;
	int shown = 0, none = 0;
	for (int i = 0; i < n; i++) {
		const std::string m = "F" + std::to_string(i);
		Quirks::founder(m);
		for (int q = 0; q < Quirks::QUIRKS; q++)
			if (Quirks::written(m, q))
				by[Quirks::origin(q)]++;
		const auto s = Quirks::shown(m);
		shown += (int)s.size(), none += s.empty();
		EXPECT_LE((int)s.size(), Quirks::MOST_SHOWN);
		for (auto& a : s)
			for (auto& b : s)
				EXPECT_FALSE(Quirks::opposites(a.quirk, b.quirk));
	}
	EXPECT_EQ(by[Quirks::LEARNED], 0); // (nobody hatches with one)
	EXPECT_NEAR(by[Quirks::CHANCE] / (double)n, 0.35, 0.05);
	EXPECT_NEAR(by[Quirks::PARTLY] / (double)n, 0.93, 0.15);
	EXPECT_NEAR(by[Quirks::FAMILY] / (double)n, 0.46, 0.08);
	EXPECT_GT(none, n / 30); // (some are quite ordinary)
	EXPECT_NEAR(shown / (double)n, 1.6, 0.25);
	// the same founder is the same again
	const auto was = Quirks::shown("F7");
	Quirks::reset();
	Quirks::founder("F7");
	const auto now = Quirks::shown("F7");
	ASSERT_EQ(was.size(), now.size());
	for (size_t i = 0; i < was.size(); i++)
		EXPECT_EQ(was[i].quirk, now[i].quirk);
}

TEST(Quirks, FamilyOnesPassToHalf) {
	Fresh f;
	readBack("quirk MUM f - g sweet-tooth 10\nquirk DAD f -\nquirk BOTH f - g sweet-tooth 11\n");
	EXPECT_TRUE(shows("MUM", Quirks::SWEET_TOOTH));
	EXPECT_NEAR(young("MUM", "DAD", Quirks::SWEET_TOOTH, 2000, "a"), 1000, 120);
	EXPECT_GT(young("BOTH", "DAD", Quirks::SWEET_TOOTH, 500, "b"), 490);
	EXPECT_LT(young("DAD", "DAD", Quirks::SWEET_TOOTH, 500, "c"), 8);
	int from = 0, all = 0;
	for (int i = 0; i < 2000; i++)
		for (auto& s : Quirks::shown("a" + std::to_string(i)))
			if (s.quirk == Quirks::SWEET_TOOTH)
				all++, from += s.from == "From their mother";
	EXPECT_GT(from, all * 0.95);
}

TEST(Quirks, PartlyInheritedOnesRunInFamilies) {
	Fresh f;
	std::vector<std::string> with, without;
	for (int i = 0; i < 4000; i++) {
		const std::string m = "P" + std::to_string(i);
		Quirks::founder(m);
		(Quirks::written(m, Quirks::BALL_MAD) ? with : without).push_back(m);
	}
	ASSERT_GT(with.size(), 100u);
	auto share = [](const std::vector<std::string>& a, const std::vector<std::string>& b, const std::string& name) {
		int n = 0;
		for (int i = 0; i < 1500; i++)
			n += young(a[(i * 7) % a.size()], b[(i * 13 + 5) % b.size()], Quirks::BALL_MAD, 1, name + std::to_string(i) + "x");
		return n / 1500.0;
	};
	EXPECT_NEAR(share(with, with, "ww"), 0.37, 0.07);
	EXPECT_NEAR(share(with, without, "wo"), 0.12, 0.05);
	EXPECT_NEAR(share(without, without, "oo"), 0.025, 0.02);
}

TEST(Quirks, ChanceOnesAreNotPassedOn) {
	Fresh f;
	readBack("quirk MUM f - w rain-lover 0.9 inborn - - 0\nquirk DAD f - w rain-lover 0.9 inborn - - 0\n");
	EXPECT_TRUE(shows("MUM", Quirks::RAIN_LOVER));
	EXPECT_NEAR(young("MUM", "DAD", Quirks::RAIN_LOVER, 2000, "a"), 2000 * 0.35 / 18, 30); // (as any other baby)
}

TEST(Quirks, LifeTeachesThem) {
	Fresh f;
	readBack("quirk A f -\nquirk CALM f -\nquirk NEVER f - g afraid 33 g fears-heights 33\nquirk EASY f - g fears-heights 44\n");
	Quirks::livedAs("A", Quirks::FEARS_HEIGHTS, 0.35f);
	Quirks::livedAs("A", Quirks::FEARS_HEIGHTS, 0.35f);
	EXPECT_FALSE(shows("A", Quirks::FEARS_HEIGHTS));
	Quirks::livedAs("A", Quirks::FEARS_HEIGHTS, 0.35f);
	ASSERT_TRUE(shows("A", Quirks::FEARS_HEIGHTS));
	EXPECT_EQ(Quirks::shown("A")[0].from, "Since a bad fall");
	// the easily frightened sooner, the steady later
	Quirks::livedAs("CALM", Quirks::FEARS_HEIGHTS, 1, "", -2);
	EXPECT_FALSE(shows("CALM", Quirks::FEARS_HEIGHTS));
	Quirks::livedAs("EASY", Quirks::FEARS_HEIGHTS, 0.42f);
	EXPECT_TRUE(shows("EASY", Quirks::FEARS_HEIGHTS));
	readBack("quirk NEVER f - g fears-heights 33\n");
	for (int i = 0; i < 9; i++)
		Quirks::livedAs("NEVER", Quirks::FEARS_HEIGHTS, 1);
	EXPECT_FALSE(shows("NEVER", Quirks::FEARS_HEIGHTS));
	// it wears off, stays in the genes, and comes back
	for (int i = 0; i < 100; i++)
		Quirks::ease("A", Quirks::FEARS_HEIGHTS, 0.01f);
	EXPECT_FALSE(shows("A", Quirks::FEARS_HEIGHTS));
	EXPECT_TRUE(Quirks::written("A", Quirks::FEARS_HEIGHTS));
	Quirks::livedAs("A", Quirks::FEARS_HEIGHTS, 0.35f);
	EXPECT_TRUE(shows("A", Quirks::FEARS_HEIGHTS));
	// what it is about: the one it met most
	for (int i = 0; i < 20; i++)
		Quirks::livedAs("CALM", Quirks::TRUE_TOY, 0.12f, i % 4 == 3 ? "2-13-6" : "2-13-5");
	ASSERT_TRUE(shows("CALM", Quirks::TRUE_TOY));
	EXPECT_EQ(Quirks::about("CALM", Quirks::TRUE_TOY), "2-13-5");
}

TEST(Quirks, OnlyFearsReachTheYoungAndNoFurther) {
	Fresh f;
	readBack("quirk MUM f - w fears-thunder 1 life - - 5 w true-toy 1 life - 2-13-5 5\nquirk DAD f -\n");
	EXPECT_EQ(young("MUM", "DAD", Quirks::TRUE_TOY, 500, "t"), 0);
	const int n = 3000, had = young("MUM", "DAD", Quirks::FEARS_THUNDER, n, "a");
	EXPECT_NEAR(had, n * 0.1, 70);
	std::string heir;
	for (int i = 0; i < n && heir.empty(); i++)
		if (Quirks::written("a" + std::to_string(i), Quirks::FEARS_THUNDER))
			heir = "a" + std::to_string(i);
	EXPECT_EQ(young(heir, "DAD", Quirks::FEARS_THUNDER, 500, "b"), 0);
}

TEST(Quirks, OppositesHideAndFourShow) {
	Fresh f;
	// (a water baby that nearly drowned: the fear shows, the gene is passed on)
	readBack("quirk W f - g water-baby 11 w hates-wet 1 life - - 9\nquirk DAD f -\n"
			 "quirk MANY f - g musical 11 g sweet-tooth 11 g cheese-fiend 11 g burrower 11 g racer 10 g cosy 10\nquirk N f - g tinkerer 11\n");
	EXPECT_TRUE(shows("W", Quirks::HATES_WET));
	EXPECT_FALSE(shows("W", Quirks::WATER_BABY));
	bool unseen = false;
	for (auto& s : Quirks::unseen("W"))
		unseen |= s.quirk == Quirks::WATER_BABY;
	EXPECT_TRUE(unseen);
	EXPECT_EQ(young("W", "DAD", Quirks::WATER_BABY, 200, "a", shows) > 150, true);
	EXPECT_EQ(Quirks::shown("MANY").size(), 4u);
	EXPECT_EQ(Quirks::unseen("MANY").size(), 2u);
	EXPECT_FALSE(shows("N", Quirks::TINKERER)); // (an ettin's, carried unseen by a norn)
}

TEST(Quirks, TheCryolabsAndABreeds) {
	Fresh f;
	readBack("quirk A f -\nquirk B f -\nquirk DAD f -\nquirk R f -\nquirk S f -\n");
	Quirks::give("A", Quirks::RAIN_LOVER, false, false);
	Quirks::give("B", Quirks::RAIN_LOVER, true, false);
	Quirks::give("R", Quirks::RAIN_LOVER, true, true);
	Quirks::give("S", Quirks::RAIN_LOVER, true, true);
	EXPECT_TRUE(shows("A", Quirks::RAIN_LOVER) && shows("B", Quirks::RAIN_LOVER) && shows("R", Quirks::RAIN_LOVER));
	EXPECT_EQ(Quirks::shown("A")[0].from, "Given in the Cryolab");
	EXPECT_LT(young("A", "DAD", Quirks::RAIN_LOVER, 1000, "a"), 60);
	EXPECT_NEAR(young("B", "DAD", Quirks::RAIN_LOVER, 1000, "b"), 510, 80);
	EXPECT_LT(young("R", "DAD", Quirks::RAIN_LOVER, 1000, "r"), 60); // (carried unseen)
	EXPECT_EQ(young("R", "S", Quirks::RAIN_LOVER, 200, "s"), 200);
	Quirks::takeAway("B", Quirks::RAIN_LOVER);
	EXPECT_FALSE(Quirks::written("B", Quirks::RAIN_LOVER));
	EXPECT_LT(young("B", "DAD", Quirks::RAIN_LOVER, 1000, "n"), 60);

	BreedTraits::Traits t;
	t.quirks = {{"ball-mad", BreedTraits::QUIRK_ALWAYS}, {"musical", BreedTraits::QUIRK_NEVER}, {"rain-lover", BreedTraits::QUIRK_SOMETIMES}, {"hates-wet", BreedTraits::QUIRK_ALWAYS}, {"bee-shy", BreedTraits::QUIRK_EASILY}};
	EXPECT_EQ(BreedTraits::read(BreedTraits::write(t)).quirks, t.quirks);
	int balls = 0, music = 0, rain = 0;
	for (int i = 0; i < 1000; i++) {
		const std::string m = "Z" + std::to_string(i);
		Quirks::founder(m, &t);
		balls += Quirks::written(m, Quirks::BALL_MAD), music += Quirks::written(m, Quirks::MUSICAL), rain += Quirks::written(m, Quirks::RAIN_LOVER);
		EXPECT_TRUE(Quirks::written(m, Quirks::HATES_WET));
		EXPECT_FALSE(Quirks::written(m, Quirks::BEE_SHY));
	}
	EXPECT_EQ(balls, 1000);
	EXPECT_EQ(music, 0);
	EXPECT_NEAR(rain, 500, 70);
	EXPECT_EQ(young("Z1", "Z2", Quirks::BALL_MAD, 100, "zz"), 100); // (breeds true)
	EXPECT_EQ(young("Z1", "Z2", Quirks::MUSICAL, 300, "zy"), 0);
	Quirks::livedAs("Z1", Quirks::BEE_SHY, 0.42f, "2-18-1");
	EXPECT_TRUE(Quirks::written("Z1", Quirks::BEE_SHY));
}

TEST(Quirks, KeptWithTheWorld) {
	Fresh f;
	for (int i = 0; i < 40; i++)
		Quirks::founder("K" + std::to_string(i));
	Quirks::livedAs("K1", Quirks::MOURNER, 1, "4200,880");
	Quirks::livedAs("K2", Quirks::BOXER, 0.6f);
	Quirks::inherit("egg", "K1", "K2", false);
	std::ostringstream out;
	Quirks::save(out);
	Quirks::reset();
	readBack(out.str());
	std::ostringstream again;
	Quirks::save(again);
	EXPECT_EQ(out.str(), again.str());
	EXPECT_EQ(Quirks::about("K1", Quirks::MOURNER), "4200,880");
	Quirks::livedAs("K2", Quirks::BOXER, 0.5f);
	EXPECT_TRUE(Quirks::written("K2", Quirks::BOXER));
	Quirks::hatched("egg", "KID");
	EXPECT_FALSE(Quirks::written("KID", Quirks::MOURNER));
	// (one remade by the Metamorph Device is the same creature)
	Quirks::inherit("again", "K1", "K1", true);
	Quirks::hatched("again", "K1B");
	EXPECT_TRUE(Quirks::written("K1B", Quirks::MOURNER));
	std::istringstream broken("X");
	EXPECT_TRUE(Quirks::readLine("quirk", broken));
	std::istringstream other("X");
	EXPECT_FALSE(Quirks::readLine("nature", other));
}
