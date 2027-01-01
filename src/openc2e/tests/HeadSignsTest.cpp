// The list of signs over creatures' heads (creatures/HeadSigns.h), which
// Preferences makes its boxes from.
#include "creatures/HeadSigns.h"

#include <gtest/gtest.h>
#include <set>
#include <string>

TEST(HeadSigns, EachHasABoxOfItsOwn) {
	std::set<std::string> labels;
	for (auto& k : HeadSigns::kinds()) {
		ASSERT_TRUE(k.label && *k.label && k.tip && *k.tip);
		EXPECT_TRUE(labels.insert(k.label).second) << k.label;
		EXPECT_EQ(std::string(k.tip).back(), '.') << k.label;
		EXPECT_TRUE(k.on && k.setOn && k.shown) << k.label;
	}
	EXPECT_TRUE(labels.count("Hiveminds"));
	EXPECT_TRUE(labels.count("Mating hearts"));
}

/* vim: set noet: */
