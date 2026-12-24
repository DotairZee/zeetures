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
