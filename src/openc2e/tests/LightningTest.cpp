// Lightning's catalogue (creatures/Lightning.h: the Cryolab chooses from
// it), its durations, and the Cryolab's unlock record (creatures/
// Experiments.h).

#include "openc2e/creatures/Experiments.h"
#include "openc2e/creatures/Lightning.h"

#include <gtest/gtest.h>
#include <set>
#include <sstream>
#include <string>

TEST(Lightning, CatalogueIsComplete) {
	const auto& cat = Lightning::catalogue();
	int instant = 0, timed = 0, powers = 0, raise = 0;
	std::set<std::string> keys, names;
	for (auto& e : cat) {
		EXPECT_TRUE(keys.insert(e.key).second) << e.key;
		EXPECT_TRUE(names.insert(e.name).second) << e.name;
		std::string d = e.description;
		EXPECT_FALSE(d.empty()) << e.key;
		EXPECT_EQ(d.back(), '.') << e.key;
		EXPECT_EQ(d.find(" ("), std::string::npos) << e.key; // (nature's time is added by describe)
		if (e.kind == Lightning::Kind::INSTANT) {
			instant++;
			EXPECT_EQ(e.naturalTicks, 0u) << e.key;
		} else if (e.kind == Lightning::Kind::TIMED) {
			timed++;
			EXPECT_GT(e.naturalTicks, 0u) << e.key;
		} else if (e.kind == Lightning::Kind::POWER) {
			powers++;
			EXPECT_EQ(e.naturalTicks, 36000u) << e.key;
		} else
			raise++;
	}
	// 13 at once; 18 that last, giant/tiny and squeaky/croaky two lines each;
	// 12 gifts; Frankenstein's creature
	EXPECT_EQ(instant, 13);
	EXPECT_EQ(timed, 20);
	EXPECT_EQ(powers, 12);
	EXPECT_EQ(raise, 1);
}

TEST(Lightning, EveryKeyIsInTheCatalogue) {
	for (auto& k : Lightning::unknownKeys())
		ADD_FAILURE() << "no catalogue entry for the key \"" << k << "\"";
}

TEST(Lightning, FoundByKeyOrName) {
	ASSERT_NE(Lightning::findEffect("ageless"), nullptr);
	EXPECT_STREQ(Lightning::findEffect("Ageless")->key, "ageless");
	EXPECT_STREQ(Lightning::findEffect("green thumb")->key, "greenthumb");
	EXPECT_STREQ(Lightning::findEffect("Machine-mad")->key, "machines");
	EXPECT_EQ(Lightning::findEffect("frozen"), nullptr); // (Ageless's old saved key is not a name)
	EXPECT_EQ(Lightning::findEffect(""), nullptr);
}

TEST(Lightning, Descriptions) {
	EXPECT_EQ(Lightning::describe("Ageless"), "Stops ageing for a while, and has no young while it lasts. Afterwards they age twice as fast until they have caught up, and an old one may age to death. (About an hour.)");
	EXPECT_EQ(Lightning::describe("Dancing"), "Breaks into a jig, cheering those near them; afterwards they are tired and hungry. (A few seconds.)");
	EXPECT_EQ(Lightning::describe("Charged"), "Full of static: creatures that come close get small shocks, and like them the less for it. (About a minute.)");
	EXPECT_EQ(Lightning::describe("Strange blood"), "Their next baby will be born with a few new mutations.");
	EXPECT_EQ(Lightning::describe("nonsense"), "");
}

TEST(Lightning, Durations) {
	long t = 1;
	for (auto& [word, ticks] : std::initializer_list<std::pair<const char*, long>>{{"nature", Lightning::NATURE}, {"minutes", 3000}, {"hour", 36000}, {"day", 18000},
			 {"season", 72000}, {"lifetime", Lightning::LIFETIME}, {"forever", Lightning::FOREVER}, {"Forever", Lightning::FOREVER}, {"250", 250}}) {
		EXPECT_TRUE(Lightning::durationNamed(word, t)) << word;
		EXPECT_EQ(t, ticks) << word;
	}
	EXPECT_FALSE(Lightning::durationNamed("fortnight", t));
	EXPECT_FALSE(Lightning::durationNamed("-5", t));
	EXPECT_EQ(Lightning::durationName(Lightning::FOREVER), "forever");
	EXPECT_EQ(Lightning::durationName(Lightning::A_GAME_DAY), "a day");
}

TEST(Experiments, RecordRoundTrip) {
	Experiments::reset();
	EXPECT_FALSE(Experiments::unlocked());
	EXPECT_EQ(Experiments::splices(), 0);
	std::istringstream a("12"), b("splices 4567");
	Experiments::readLine("experiment-splices", a);
	Experiments::readLine("experiment-unlocked", b);
	EXPECT_EQ(Experiments::splices(), 12);
	EXPECT_TRUE(Experiments::unlocked());
	std::ostringstream out;
	Experiments::save(out);
	EXPECT_EQ(out.str(), "experiment-splices 12\nexperiment-unlocked splices 4567\n");
	Experiments::reset(); // (the next world starts locked)
	EXPECT_FALSE(Experiments::unlocked());
	std::ostringstream fresh;
	Experiments::save(fresh);
	EXPECT_EQ(fresh.str(), "experiment-splices 0\n");
}

// active by the player's preference is not earned: the achievement and the
// setting are for a world that woke it itself
TEST(Experiments, ActiveByPreferenceIsNotEarned) {
	Experiments::reset();
	std::istringstream a("preference 30");
	Experiments::readLine("experiment-unlocked", a);
	EXPECT_TRUE(Experiments::unlocked());
	EXPECT_FALSE(Experiments::earned());
	std::ostringstream out;
	Experiments::save(out);
	EXPECT_EQ(out.str(), "experiment-splices 0\nexperiment-unlocked preference 30\n");
	Experiments::reset();
	std::istringstream b("frankenstein 30");
	Experiments::readLine("experiment-unlocked", b);
	EXPECT_TRUE(Experiments::earned());
	Experiments::reset();
}
