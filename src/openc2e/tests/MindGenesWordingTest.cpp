// The mind genes' wording (creatures/MindGenes.h): the Mind Kit shows each
// gene by its label, while the internal keys (genes.csv's columns) stay as
// they were; each readiness names the needs behind it, and its low and high
// ends mirror each other.

#include "openc2e/creatures/MindGenes.h"

#include <gtest/gtest.h>
#include <string>

TEST(MindGenesWording, KeysUnchanged) {
	const char* keys[NUM_MIND_GENES] = {"learning", "decisiveness", "patience", "wanderlust", "danger", "food", "water", "company"};
	for (int i = 0; i < NUM_MIND_GENES; i++)
		EXPECT_STREQ(MindGeneSet::name(i), keys[i]) << "gene " << i;
}

TEST(MindGenesWording, ReadinessesAsPlainQuestions) {
	EXPECT_STREQ(MindGeneSet::label(MG_DANGER), "What hurts");
	EXPECT_STREQ(MindGeneSet::label(MG_FOOD), "What feeds them");
	EXPECT_STREQ(MindGeneSet::label(MG_WATER), "Under water");
	EXPECT_STREQ(MindGeneSet::label(MG_COMPANY), "Others");
	EXPECT_STREQ(MindGeneSet::label(MG_LEARNING), "Learning");
}

TEST(MindGenesWording, EndsMirrorAndNeedsAreNamed) {
	for (int i = 0; i < NUM_MIND_GENES; i++) {
		std::string low = MindGeneSet::lowWord(i), high = MindGeneSet::highWord(i);
		EXPECT_FALSE(low.empty());
		EXPECT_NE(low, high);
		if (i >= MG_DANGER) {
			// "slow to learn X" against "quick to learn X"
			ASSERT_EQ(low.rfind("slow to learn ", 0), 0u) << low;
			ASSERT_EQ(high.rfind("quick to learn ", 0), 0u) << high;
			EXPECT_EQ(low.substr(14), high.substr(15));
			ASSERT_NE(MindGeneSet::about(i), nullptr) << "gene " << i;
		} else {
			EXPECT_EQ(MindGeneSet::about(i), nullptr) << "gene " << i;
		}
	}
	EXPECT_NE(std::string(MindGeneSet::about(MG_WATER)).find("short of air"), std::string::npos);
	EXPECT_NE(std::string(MindGeneSet::about(MG_COMPANY)).find("Loneliness, crowding, and anger"), std::string::npos);
	EXPECT_STREQ(MindGeneSet::label(-1), "?");
	EXPECT_EQ(MindGeneSet::about(NUM_MIND_GENES), nullptr);
}
