// Which of the game's pictures a breed's were drawn over (DrawnOver.h)

#include "creatures/DrawnOver.h"

#include <cmath>
#include <gtest/gtest.h>

using DrawnOver::Outline;

namespace {

// ten views of an L-shaped limb, `size` pixels high, `blank` pixels in from
// the edges of its frame; or of a round one
Outline drawing(int size, int blank, bool round = false) {
	Outline o;
	for (int v = 0; v < DrawnOver::VIEWS; v++) {
		const int w = size * (10 + v % 5) / 20, h = size;
		o.views[v] = DrawnOver::viewOf(w + 2 * blank, h + 2 * blank, [&](int x, int y) {
			const float u = ((float)(x - blank) + 0.5f) / (float)w, t = ((float)(y - blank) + 0.5f) / (float)h;
			if (u < 0 || u > 1 || t < 0 || t > 1)
				return false;
			return round ? std::hypot(u - 0.5f, t - 0.5f) < 0.5f : u < 0.45f || t > 0.7f;
		});
		o.drawn += o.views[v].w > 0;
	}
	return o;
}

} // namespace

TEST(DrawnOver, SizeIsWhatIsDrawnNotTheFrame) {
	EXPECT_FLOAT_EQ(drawing(40, 0).size(), drawing(40, 9).size());
	EXPECT_NEAR(drawing(80, 3).size() / drawing(40, 9).size(), 2.0f, 0.03f);
}

TEST(DrawnOver, NothingDrawnHasNoSize) {
	const auto v = DrawnOver::viewOf(12, 12, [](int, int) { return false; });
	EXPECT_EQ(v.w, 0);
	EXPECT_FLOAT_EQ(Outline().size(), 0);
}

TEST(DrawnOver, AlikeWhateverTheSize) {
	EXPECT_NEAR(DrawnOver::alike(drawing(40, 0), drawing(40, 5)), 1.0f, 0.001f);
	EXPECT_GT(DrawnOver::alike(drawing(40, 0), drawing(56, 2)), DrawnOver::SAME);
	EXPECT_GT(DrawnOver::alike(drawing(17, 1), drawing(40, 0)), DrawnOver::SAME); // (a "from Hell" norn's limb)
}

TEST(DrawnOver, AnotherShapeIsNotAlike) {
	EXPECT_LT(DrawnOver::alike(drawing(40, 0, true), drawing(40, 0)), DrawnOver::SAME);
	EXPECT_LT(DrawnOver::alike(drawing(17, 0, true), drawing(40, 0)), DrawnOver::SAME);
}

TEST(DrawnOver, TooFewViewsAreNotJudged) {
	Outline few = drawing(40, 0);
	for (int v = 3; v < DrawnOver::VIEWS; v++)
		few.views[v] = {};
	EXPECT_FLOAT_EQ(DrawnOver::alike(few, drawing(40, 0)), 0);
}
