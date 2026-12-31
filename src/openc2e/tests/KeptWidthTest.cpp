#include "openc2eimgui/KeptWidth.h"

#include <gtest/gtest.h>

// The Observation Kit's columns: wider at once, narrower only after a while
TEST(KeptWidth, GrowsAtOnceAndComesBackLater) {
	KeptWidth w;
	w.fit(50, 0, 20);
	EXPECT_EQ(w.width, 50);
	w.fit(300, 1, 20); // a creature with many ailments
	EXPECT_EQ(w.width, 300);
	for (double t = 1.1; t < 20; t += 0.1) { // cured: no jump back
		w.fit(80, t, 20);
		EXPECT_EQ(w.width, 300);
	}
	for (double t = 20; t < 45; t += 0.1)
		w.fit(80, t, 20);
	EXPECT_EQ(w.width, 80); // the next longest
}

TEST(KeptWidth, NarrowsTheWidestFirst) {
	std::vector<float> w{40, 200, 120, 60};
	const std::vector<float> least{40, 50, 90, 60};
	narrowTo(420, w, least); // (they fit)
	EXPECT_EQ(w, (std::vector<float>{40, 200, 120, 60}));
	narrowTo(380, w, least); // only the widest gives way
	EXPECT_NEAR(w[1], 160, 0.5);
	EXPECT_EQ(w[2], 120);
	narrowTo(300, w, least);
	EXPECT_NEAR(w[1], 100, 0.5);
	EXPECT_NEAR(w[2], 100, 0.5);
	narrowTo(100, w, least); // never below what they need
	EXPECT_EQ(w, least);
}

TEST(KeptWidth, StaysPutWhileTextsComeAndGo) {
	KeptWidth w;
	int changes = 0;
	float was = 0;
	for (int i = 0; i < 2000; i++) { // a "Doing" that changes every second
		w.fit(i / 10 % 2 ? 120 : 90, i * 0.1, 20);
		changes += i > 20 && w.width != was;
		was = w.width;
	}
	EXPECT_EQ(changes, 0);
}
