// A creature's health as a whole (KitHealthOf, C2Kits.cpp): the kits' and the
// status bar's one measure.

#include "openc2eimgui/C2KitsInternal.h"

#include <gtest/gtest.h>

using namespace Openc2eImgui;

TEST(Health, IsItsOrgansLessWhatAilsIt) {
	EXPECT_FLOAT_EQ(KitHealthSum(1, {}, 0), 1);
	// one organ of twenty gone for good leaves the rest to count (Caitlin)
	EXPECT_FLOAT_EQ(KitHealthSum(19 / 20.0f, {}, 0), 0.95f);
	// an illness takes less as it is beaten
	EXPECT_FLOAT_EQ(KitHealthSum(0.8f, {1}, 0), 0.65f);
	EXPECT_NEAR(KitHealthSum(0.8f, {0.1f}, 0), 0.785f, 1e-5f);
	EXPECT_NEAR(KitHealthSum(0.8f, {1, 1}, 1), 0.4f, 1e-5f);
	// never under nothing
	EXPECT_FLOAT_EQ(KitHealthSum(0.2f, {1}, 5), 0);
}

TEST(Health, AnOrganFailsOnlyWhileItCouldStillMend) {
	KitHealth h;
	EXPECT_FALSE(h.failing());
	h.worst = 0.1f, h.mends = 0.6f;
	EXPECT_TRUE(h.failing());
	h.mends = 0.1f; // (the harm is lasting: nothing more is being lost)
	EXPECT_FALSE(h.failing());
}
