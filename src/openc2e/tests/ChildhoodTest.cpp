// Childhood friends, and the closeness of relatives (creatures/Relationships.h;
// late's idea, 2027-01-01): what makes them, what lasts of it, how it is
// saved, and how related two creatures are (creatures/Breeding.h).

#include "creatures/Breeding.h"
#include "creatures/Relationships.h"

#include <gtest/gtest.h>
#include <map>

using namespace Relationships;

namespace {
using Family = std::map<std::string, std::pair<std::string, std::string>>;

float related(const Family& f, const std::string& a, const std::string& b) {
	return relatedness(a, b, [&](const std::string& m) {
		auto it = f.find(m);
		return it == f.end() ? std::pair<std::string, std::string>() : it->second;
	});
}

// two founders' children ANN and BOB, each with young by an outsider, and
// theirs in turn; HAL is their half brother
const Family family{
	{"ANN", {"MUM", "DAD"}},
	{"BOB", {"MUM", "DAD"}},
	{"HAL", {"MUM", "OUT3"}},
	{"CAT", {"ANN", "OUT1"}},
	{"DOT", {"OUT2", "BOB"}},
	{"EVE", {"CAT", "OUT4"}},
	{"FAY", {"DOT", "OUT5"}},
};
} // namespace

TEST(Childhood, RelatednessHalvesWithEachStep) {
	EXPECT_FLOAT_EQ(related(family, "ANN", "MUM"), 0.5f);
	EXPECT_FLOAT_EQ(related(family, "MUM", "ANN"), 0.5f);
	EXPECT_FLOAT_EQ(related(family, "ANN", "BOB"), 0.5f);
	EXPECT_FLOAT_EQ(related(family, "ANN", "HAL"), 0.25f);
	EXPECT_FLOAT_EQ(related(family, "CAT", "DAD"), 0.25f); // grandparent
	EXPECT_FLOAT_EQ(related(family, "CAT", "BOB"), 0.25f); // uncle
	EXPECT_FLOAT_EQ(related(family, "CAT", "DOT"), 0.125f); // cousins
	EXPECT_FLOAT_EQ(related(family, "EVE", "FAY"), 1 / 32.0f); // second cousins
	EXPECT_EQ(related(family, "MUM", "DAD"), 0);
	EXPECT_EQ(related(family, "CAT", "OUT2"), 0);
	EXPECT_EQ(related(family, "ANN", "ANN"), 0);
	EXPECT_EQ(related(family, "", "ANN"), 0);
}

TEST(Childhood, ARecordThatLoopsEnds) {
	const Family loop{{"A", {"B", ""}}, {"B", {"A", ""}}};
	EXPECT_LE(related(loop, "A", "B"), 1.0f);
}

TEST(Childhood, TenPlaysMakeChildhoodFriends) {
	Bond b;
	int plays = 1;
	while (!childhoodMoment(b, 0.1f, 0) && plays < 100)
		plays++;
	EXPECT_NEAR(plays, 10, 1); // (sums of 0.1 may fall just short)
	EXPECT_FALSE(childhoodMoment(b, 0.1f, 0)); // (told only once)
	// sooner for family, the closer the sooner; later between kinds
	auto after = [](float close, float open) {
		Bond f;
		childhoodMoment(f, 0.1f, close, open);
		return f.childhood;
	};
	EXPECT_GT(after(1, 1), after(0.5f, 1));
	EXPECT_GT(after(0.5f, 1), after(0.25f, 1));
	EXPECT_GT(after(0.25f, 1), after(0, 1));
	EXPECT_LT(after(0, 0.6f), after(0, 1));
}

TEST(Childhood, NotWithOneItDislikesOrFears) {
	Bond disliked, feared;
	disliked.affinity = -0.4f;
	feared.fear = 0.6f;
	childhoodMoment(disliked, 0.5f, 1);
	childhoodMoment(feared, 0.5f, 1);
	EXPECT_EQ(disliked.childhood, 0);
	EXPECT_EQ(feared.childhood, 0);
}

TEST(Childhood, WhatLasts) {
	Bond b;
	EXPECT_EQ(lasting(b, 0), 0);
	EXPECT_GT(lasting(b, closeness(0.5f)), lasting(b, closeness(0.25f)));
	EXPECT_GT(lasting(b, closeness(0.25f)), lasting(b, closeness(0.125f)));
	EXPECT_GT(lasting(b, closeness(0.125f)), 0);
	b.childhood = 1;
	// more than the liking at which a friend is no longer one
	EXPECT_GT(lasting(b, 0), 0.35f);
	EXPECT_EQ(closeness(1), 1);
}

TEST(Childhood, Labels) {
	Bond b;
	b.childhood = 1;
	b.affinity = 0.45f;
	b.friend_ = true;
	EXPECT_EQ(label(b), "childhood friend");
	b.affinity = 0;
	b.friend_ = false;
	EXPECT_NE(label(b), "childhood friend");
	b.enemy = true;
	EXPECT_EQ(label(b), "enemy");
	EXPECT_FALSE(childhoodFriend(b));
}

TEST(Childhood, SavedWithTheWorld) {
	Bond b, back;
	std::string who;
	b.coReared = true;
	b.childhood = 0.4f;
	b.events["played with me"] = 4;
	ASSERT_TRUE(fromLine(toLine("ABCD", b), who, back));
	EXPECT_EQ(who, "ABCD");
	EXPECT_NEAR(back.childhood, 0.4f, 1e-3);
	EXPECT_EQ(back.events["played with me"], 4);
	EXPECT_EQ(back.events.size(), 1u);
	// friends, but not from childhood: still so after saving
	b.friend_ = true;
	b.childhood = 0;
	Bond again;
	ASSERT_TRUE(fromLine(toLine("ABCD", b), who, again));
	EXPECT_EQ(again.childhood, 0);
	// a world from before it was counted: friends who grew up together are
	Bond old;
	ASSERT_TRUE(fromLine("ABCD 0.8 0.1 0.6 0 100 0 fc", who, old));
	EXPECT_EQ(old.childhood, 1);
	Bond apart;
	ASSERT_TRUE(fromLine("ABCD 0.8 0.1 0.6 0 100 0 f", who, apart));
	EXPECT_EQ(apart.childhood, 0);
}
