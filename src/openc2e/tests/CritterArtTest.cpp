// The crabs' and flytraps' other pictures (madeart/critters.cpp), made from
// made-up ones here: no picture of the game's is needed.

#include "madeart/CritterArt.h"

#include <gtest/gtest.h>

using namespace MadeArt;

static void fill(Rgba& f, int x0, int y0, int x1, int y1, int r, int g, int b) {
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) {
			uint8_t* p = f.at(x, y);
			p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b, p[3] = 255;
		}
}

TEST(CritterArt, SmallerKeepsColourAndShape) {
	Rgba f(40, 20);
	fill(f, 0, 0, 20, 20, 200, 100, 40);
	const Rgba s = smaller(f, 1, 2);
	ASSERT_EQ(s.w, 20);
	ASSERT_EQ(s.h, 10);
	EXPECT_EQ(s.at(3, 3)[0], 200);
	EXPECT_EQ(s.at(3, 3)[3], 255);
	EXPECT_EQ(s.at(9, 9)[3], 255);
	EXPECT_EQ(s.at(10, 0)[3], 0); // nothing of it beyond the edge
	// its own size: the same picture
	EXPECT_EQ(smaller(f, 1, 1).px, f.px);
	// never nothing at all, and nothing from nothing
	EXPECT_EQ(smaller(f, 1, 100).w, 1);
	EXPECT_EQ(smaller(Rgba(), 1, 2).w, 0);
	EXPECT_EQ(smaller(f, 0, 2).w, 0);
}

TEST(CritterArt, ACookedCrabIsRedWithItsOwnEyes) {
	Rgba f(4, 1);
	fill(f, 0, 0, 1, 1, 180, 100, 20); // shell
	fill(f, 1, 0, 2, 1, 120, 150, 160); // eye
	fill(f, 2, 0, 3, 1, 0, 0, 0); // outline
	const Rgba red = cooked(f);
	EXPECT_GT(red.at(0, 0)[0], 180);
	EXPECT_LT(red.at(0, 0)[1], 80);
	EXPECT_LT(red.at(0, 0)[2], 80);
	EXPECT_EQ(red.at(1, 0)[2], 160);
	EXPECT_EQ(red.at(2, 0)[0], 0);
	EXPECT_EQ(red.at(3, 0)[3], 0);
	// stale, it is less red; a shell is nearly gray, with dark eyes
	const Rgba old = stale(red);
	EXPECT_LT(old.at(0, 0)[0] - old.at(0, 0)[1], red.at(0, 0)[0] - red.at(0, 0)[1]);
	const Rgba shell = emptyShell(f);
	EXPECT_LT(shell.at(0, 0)[0] - shell.at(0, 0)[2], 50);
	EXPECT_LT(shell.at(1, 0)[0], 60);
	EXPECT_EQ(shell.at(3, 0)[3], 0);
}

TEST(CritterArt, APlantedFlytrapStandsInItsMound) {
	Rgba f(FLYTRAP_W, FLYTRAP_H);
	fill(f, 88, 40, 95, 100, 90, 90, 20); // the stem, to the picture's edge
	fill(f, 104, 86, 107, 100, 60, 90, 90); // the sliver of pot
	const Rgba p = planted(f, f);
	ASSERT_EQ(p.w, FLYTRAP_W);
	ASSERT_EQ(p.h, PLANTED_H);
	EXPECT_EQ(p.at(90, 50)[1], 90); // the plant is as it was
	EXPECT_EQ(p.at(105, 87)[3], 0); // no sliver
	for (int x = 88; x < 95; x++) // the stem goes into earth, which reaches the foot
		for (int y = 98; y < PLANTED_H; y++) {
			EXPECT_EQ(p.at(x, y)[3], 255);
			EXPECT_GT(p.at(x, y)[0], p.at(x, y)[1]);
		}
	// a picture of another size is not the game's flytrap
	EXPECT_EQ(planted(Rgba(40, 40), f).w, 0);
	EXPECT_EQ(planted(f, Rgba(40, 40)).w, 0);
}
