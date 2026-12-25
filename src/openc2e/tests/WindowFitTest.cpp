// A kit's window in a game window that changes size (WindowFit.h): the Breed
// Builder was left at its smallest after switching between the game and
// another program (owner, 2026-12-25).

#include "openc2eimgui/WindowFit.h"

#include <gtest/gtest.h>

using Openc2eImgui::WindowFit;

namespace {
struct Kit {
	WindowFit fit;
	ImVec2 size, at;
	bool look(float w, float h) {
		return fit.Look(ImVec2(w, h), size, at);
	}
};
void expectPlace(const Kit& kit, float x, float y, float width, float height) {
	EXPECT_EQ(kit.at.x, x);
	EXPECT_EQ(kit.at.y, y);
	EXPECT_EQ(kit.size.x, width);
	EXPECT_EQ(kit.size.y, height);
}
} // namespace

TEST(WindowFit, MinimizedGameChangesNothing) {
	Kit k{{}, ImVec2(1200, 640), ImVec2(10, 50)};
	EXPECT_FALSE(k.look(1280, 712));
	EXPECT_FALSE(k.look(0, 0));
	EXPECT_FALSE(k.look(1280, 712));
	expectPlace(k, 10, 50, 1200, 640);
}

TEST(WindowFit, ComesBackWithTheGameWindow) {
	Kit k{{}, ImVec2(1200, 640), ImVec2(30, 50)};
	k.look(1280, 712);
	EXPECT_TRUE(k.look(800, 600));
	expectPlace(k, 10, 50, 780, 540);
	EXPECT_TRUE(k.look(640, 356)); // (a quarter of the screen)
	expectPlace(k, 10, 50, 620, 296);
	EXPECT_TRUE(k.look(1280, 712));
	expectPlace(k, 30, 50, 1200, 640);
}

TEST(WindowFit, PlayersOwnSizeIsKept) {
	Kit k{{}, ImVec2(1200, 640), ImVec2(30, 50)};
	k.look(1280, 712);
	k.look(800, 600);
	k.size = ImVec2(700, 500); // (dragged while the game's window is small)
	EXPECT_FALSE(k.look(1280, 712));
	expectPlace(k, 10, 50, 700, 500);
	k.at = ImVec2(400, 100);
	EXPECT_FALSE(k.look(1280, 712));
	EXPECT_FALSE(k.look(1400, 900));
	expectPlace(k, 400, 100, 700, 500);
}

TEST(WindowFit, OnlyMovedIfItStillFits) {
	Kit k{{}, ImVec2(500, 300), ImVec2(700, 350)};
	k.look(1280, 712);
	EXPECT_TRUE(k.look(800, 600));
	expectPlace(k, 290, 290, 500, 300);
	EXPECT_TRUE(k.look(1280, 712));
	expectPlace(k, 700, 350, 500, 300);
}
