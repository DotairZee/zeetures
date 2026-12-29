// The achievements' table and the world's record of them (creatures/
// Achievements.h).

#include "openc2e/creatures/Achievements.h"

#include <cctype>
#include <gtest/gtest.h>
#include <set>
#include <sstream>
#include <string>

TEST(Achievements, TableIsComplete) {
	const auto& t = Achievements::table();
	// (the owner asked for a hundred, ten of each kind, then: "as we add new
	// features, feel free to add achievements", 2026-12-15)
	ASSERT_GE(t.size(), 100u);
	std::set<std::string> keys, names;
	int perCategory[Achievements::NUM_CATEGORIES] = {};
	for (auto& d : t) {
		EXPECT_TRUE(keys.insert(d.key).second) << d.key;
		EXPECT_TRUE(names.insert(d.name).second) << d.name;
		// keys are plain: lower case and underscores (ACHV [key] in scripts)
		for (const char* c = d.key; *c; c++)
			EXPECT_TRUE(std::islower((unsigned char)*c) || *c == '_') << d.key;
		std::string desc = d.description;
		ASSERT_FALSE(desc.empty()) << d.key;
		EXPECT_TRUE(desc.back() == '.' || desc.back() == ')') << d.key;
		EXPECT_EQ(std::string(d.hint).empty(), !d.secret) << d.key; // (every secret has a hint, and only secrets)
		EXPECT_GE(d.target, 1) << d.key;
		EXPECT_GE(d.stars, 1) << d.key;
		EXPECT_LE(d.stars, 4) << d.key;
		ASSERT_GE(d.category, 0);
		ASSERT_LT(d.category, Achievements::NUM_CATEGORIES);
		perCategory[d.category]++;
		EXPECT_EQ(Achievements::find(d.key), &d);
	}
	for (int c = 0; c < Achievements::NUM_CATEGORIES; c++)
		EXPECT_GE(perCategory[c], 10) << Achievements::categoryTitle(c);
	EXPECT_EQ(Achievements::find("no_such_thing"), nullptr);
}

TEST(Achievements, RecordRoundTrip) {
	Achievements::reset();
	EXPECT_EQ(Achievements::earned("first_light"), nullptr);
	std::istringstream since("1200"), earned("first_light 1300 0 abcd"), found("dynasty 1200 1 - "), count("good_norn 7"),
		item("every_sky Fog"), gift("gifted 1400 0 efgh Polyglot");
	Achievements::readLine("achievement-since", since);
	Achievements::readLine("achievement-earned", earned);
	Achievements::readLine("achievement-earned", found);
	Achievements::readLine("achievement-earned", gift);
	Achievements::readLine("achievement-count", count);
	Achievements::readLine("achievement-item", item);
	std::istringstream other("x");
	EXPECT_FALSE(Achievements::readLine("experiment-splices", other));
	ASSERT_NE(Achievements::earned("first_light"), nullptr);
	EXPECT_EQ(Achievements::earned("first_light")->tick, 1300u);
	EXPECT_EQ(Achievements::earned("first_light")->moniker, "abcd");
	EXPECT_FALSE(Achievements::earned("first_light")->alreadyTrue);
	ASSERT_NE(Achievements::earned("dynasty"), nullptr);
	EXPECT_TRUE(Achievements::earned("dynasty")->alreadyTrue);
	EXPECT_EQ(Achievements::earned("dynasty")->moniker, "");
	EXPECT_EQ(Achievements::earned("gifted")->detail, "Polyglot");
	EXPECT_EQ(Achievements::progress("good_norn"), 7);
	EXPECT_EQ(Achievements::progress("dynasty"), 1);
	EXPECT_EQ(Achievements::earnedCount(), 3);
	EXPECT_EQ(Achievements::alreadyTrueCount(), 1);
	EXPECT_EQ(Achievements::since(), 1200u);
	std::ostringstream out;
	Achievements::save(out);
	EXPECT_EQ(out.str(),
		"achievement-since 1200\n"
		"achievement-earned dynasty 1200 1 - \n"
		"achievement-earned first_light 1300 0 abcd \n"
		"achievement-earned gifted 1400 0 efgh Polyglot\n"
		"achievement-count good_norn 7\n"
		"achievement-item every_sky Fog\n");
	Achievements::reset(); // (the next world starts with none)
	EXPECT_EQ(Achievements::earnedCount(), 0);
	std::ostringstream fresh;
	Achievements::save(fresh);
	EXPECT_EQ(fresh.str(), "");
}

TEST(Achievements, DaysInTheBookSortByDate) {
	EXPECT_EQ(Achievements::dateOrder("14 December 2026"), 20261214);
	EXPECT_LT(Achievements::dateOrder("30 November 2026"), Achievements::dateOrder("2 December 2026"));
	EXPECT_LT(Achievements::dateOrder("31 December 2026"), Achievements::dateOrder("1 January 2027"));
	EXPECT_EQ(Achievements::dateOrder(""), 0);
	EXPECT_EQ(Achievements::dateOrder("some day 2026"), 0);
}
