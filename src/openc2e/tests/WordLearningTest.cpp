// The learning curve (creatures/WordCurve.h): how many hearings each
// life stage needs to learn a word at best, and how little a hearing that
// comes again too soon adds.

#include "openc2e/creatures/WordCurve.h"

#include <gtest/gtest.h>

TEST(WordLearning, HearingsToLearnByStage) {
	EXPECT_EQ(hearingsToLearn(0), 5); // baby
	EXPECT_EQ(hearingsToLearn(1), 4); // child
	EXPECT_EQ(hearingsToLearn(2), 3); // adolescent: quickest
	EXPECT_EQ(hearingsToLearn(3), 3); // youth
	EXPECT_EQ(hearingsToLearn(4), 4); // adult
	EXPECT_EQ(hearingsToLearn(5), 5); // old
	EXPECT_EQ(hearingsToLearn(6), 7); // senile
	EXPECT_EQ(hearingsToLearn(-1), 4);
	// a baby's first words come quicker (FIRST_WORDS), and only a baby's
	EXPECT_EQ(hearingsToLearn(0, 0), FIRST_WORD_HEARINGS);
	EXPECT_EQ(hearingsToLearn(0, FIRST_WORDS - 1), FIRST_WORD_HEARINGS);
	EXPECT_EQ(hearingsToLearn(0, FIRST_WORDS), 5);
	EXPECT_EQ(hearingsToLearn(1, 0), 4);
	EXPECT_GT(hearingShare(0, 1.0f, false, 0), hearingShare(0, 1.0f, false, FIRST_WORDS));
}

TEST(WordLearning, ExactlyThatManySpacedHearingsAtBest) {
	for (int stage = 0; stage < 7; stage++) {
		const int n = hearingsToLearn(stage), share = hearingShare(stage, 1.0f, false);
		EXPECT_GE(n * share, WORD_KNOWN) << "stage " << stage;
		EXPECT_LT((n - 1) * share, WORD_KNOWN) << "stage " << stage;
	}
}

TEST(WordLearning, HammeringTeachesLittle) {
	for (int stage = 0; stage < 7; stage++)
		EXPECT_LE(hearingShare(stage, 1.0f, true), (int)(hearingShare(stage, 1.0f, false) * MASSED_SHARE) + 1);
}

TEST(WordLearning, ReadinessScalesTheShare) {
	EXPECT_GT(hearingShare(1, 1.5f, false), hearingShare(1, 1.0f, false)); // a thriving brain, a quick learner
	EXPECT_LT(hearingShare(1, 0.3f, false), hearingShare(1, 1.0f, false)); // dazed
	EXPECT_EQ(hearingShare(1, -1.0f, false), 0);
}
