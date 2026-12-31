// Laying one picture over another to carry its joints across (PartMend.h)

#include "creatures/PartMend.h"

#include <cmath>
#include <gtest/gtest.h>

using PartMend::Mask;

namespace {

// an L-shaped limb `size` pixels high, (x0, y0) in from its frame's corner,
// with a wing beside it if asked
Mask limb(int size, int x0, int y0, bool wing = false) {
	const int w = 90, h = 90;
	std::vector<bool> on(w * h);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const float u = ((float)(x - x0) + 0.5f) / (float)size, t = ((float)(y - y0) + 0.5f) / (float)size;
			const bool body = u >= 0 && t >= 0 && u < 0.7f && t < 1 && (u < 0.35f || t > 0.65f);
			on[y * w + x] = body || (wing && u >= 0.35f && u < 0.9f && t > -0.3f && t < 0.15f);
		}
	return PartMend::maskOf(w, h, on);
}

std::array<Mask, PartMend::VIEWS> all(const Mask& m) {
	std::array<Mask, PartMend::VIEWS> out;
	out.fill(m);
	return out;
}

} // namespace

TEST(PartMend, SpecksAreNotCounted) {
	std::vector<bool> on(40 * 40);
	for (int y = 10; y < 20; y++)
		for (int x = 10; x < 20; x++)
			on[y * 40 + x] = true;
	on[2 * 40 + 35] = true; // (a joint mark in the corner)
	const Mask m = PartMend::maskOf(40, 40, on);
	EXPECT_EQ(m.count, 100);
	EXPECT_FALSE(m.at(35, 2));
	EXPECT_FLOAT_EQ(m.cx, 14.5f);
}

TEST(PartMend, MirroredTwiceIsItself) {
	const Mask m = limb(40, 5, 9), n = PartMend::mirrored(m), o = PartMend::mirrored(n);
	EXPECT_EQ(m.rows, o.rows);
	EXPECT_TRUE(n.at(m.w - 1 - 6, 12));
	EXPECT_FLOAT_EQ(m.cx, o.cx);
}

TEST(PartMend, APointIsCarriedToTheSamePlace) {
	// (against the game's child's, the Devil Norns' children are a fifth larger)
	const auto p = PartMend::place(all(limb(48, 20, 11)), all(limb(40, 3, 5)));
	EXPECT_NEAR(p.scale, 1.2f, 0.05f);
	EXPECT_GT(p.alike, 0.93f);
	const auto at = p.to(0, 3 + 0.2f * 40, 5 + 0.9f * 40);
	EXPECT_NEAR(at[0], 20 + 0.2f * 48, 1.2f);
	EXPECT_NEAR(at[1], 11 + 0.9f * 48, 1.2f);
}

TEST(PartMend, APointIsCarriedToASmallPicture) {
	// (the Mice Norns: at half the size)
	const auto p = PartMend::place(all(limb(20, 8, 2)), all(limb(40, 3, 5)));
	EXPECT_NEAR(p.scale, 0.5f, 0.03f);
	const auto at = p.to(0, 3 + 0.2f * 40, 5 + 0.9f * 40);
	EXPECT_NEAR(at[0], 8 + 0.2f * 20, 0.8f);
	EXPECT_NEAR(at[1], 2 + 0.9f * 20, 0.8f);
}

TEST(PartMend, AWingDoesNotMoveTheRest) {
	const auto v = PartMend::placeView(limb(40, 20, 20, true), limb(40, 3, 5), 1);
	EXPECT_FLOAT_EQ(v.dx, 17);
	EXPECT_FLOAT_EQ(v.dy, 15);
	EXPECT_LT(v.alike, 0.95f);
}

TEST(PartMend, NothingDrawnIsNotPlaced) {
	const auto p = PartMend::place(all(Mask()), all(limb(40, 3, 5)));
	EXPECT_FLOAT_EQ(p.alike, 0);
}

TEST(PartMend, JointsShrunkByOneNumberAreAnothers) {
	std::vector<float> grown, child, placed;
	for (int i = 0; i < 40; i++) {
		grown.push_back((float)(5 + i * 17 % 43));
		child.push_back(std::floor(0.82f * grown.back()));
		placed.push_back(0.82f * grown.back() + (float)(i * 7 % 5) - 2); // (by hand)
	}
	EXPECT_NEAR(PartMend::shrunkBy(child, grown), 0.81f, 0.02f);
	EXPECT_NEAR(PartMend::shrunkBy(grown, grown), 1, 0.001f);
	EXPECT_FLOAT_EQ(PartMend::shrunkBy(placed, grown), 0);
	EXPECT_FLOAT_EQ(PartMend::shrunkBy({}, {}), 0);
}

TEST(PartMend, SpikesDoNotMoveWhatWasDrawnOver) {
	// (the same frame, with spikes on one side: it is where it was)
	const auto v = PartMend::placeView(limb(40, 10, 20, true), limb(40, 10, 20), 1);
	EXPECT_FLOAT_EQ(v.dx, 0);
	EXPECT_FLOAT_EQ(v.dy, 0);
}

TEST(PartMend, FeetAreLevelled) {
	EXPECT_EQ(PartMend::levelled(60, 60), (std::array<int, 2>{0, 0}));
	for (int off : {-4, -3, -2, -1, 1, 2, 3, 4}) {
		const auto up = PartMend::levelled(60 + off, 60);
		EXPECT_EQ(60 + off - up[0], 60 - up[1]) << off;
		EXPECT_LE(std::abs(up[0]), 2);
		EXPECT_LE(std::abs(up[1]), 2);
	}
	EXPECT_EQ(PartMend::levelled(70, 60), (std::array<int, 2>{0, 0})); // (drawn so)
}

TEST(PartMend, AnotherBreedsHeadIsSeatedOnTheBody) {
	auto block = [](int w, int h, int x0, int y0, int x1, int y1) {
		std::vector<bool> on((size_t)w * h);
		for (int y = y0; y < y1; y++)
			for (int x = x0; x < x1; x++)
				on[(size_t)y * w + x] = true;
		return PartMend::maskOf(w, h, on);
	};
	const Mask body = block(50, 40, 5, 5, 38, 38), head = block(40, 40, 2, 2, 38, 38);
	// (a neck on the body is left alone, however shallow the head's joint)
	EXPECT_EQ(PartMend::neckMove(body, 37, 20, head, 2, 20), (std::array<int, 2>{0, 0}));
	// off the body, under a head that reaches it: as its breed drew it
	EXPECT_EQ(PartMend::neckMove(body, 44, 20, head, 20, 20), (std::array<int, 2>{0, 0}));
	// off the body, with the joint at the head's edge: brought onto it
	const auto by = PartMend::neckMove(body, 44, 20, head, 3, 20);
	EXPECT_TRUE(body.at(44 + by[0], 20 + by[1]));
	EXPECT_LT(by[0], 0);
	EXPECT_GE(by[0], -10);
	EXPECT_EQ(by[1], 0);
	// nothing drawn: nothing to seat
	EXPECT_EQ(PartMend::neckMove(block(10, 10, 0, 0, 0, 0), 5, 5, head, 3, 20), (std::array<int, 2>{0, 0}));
}
