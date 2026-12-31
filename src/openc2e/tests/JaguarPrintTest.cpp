// The speckled morph's jaguar print (owner, 2026-12-18): ImageUtils::Rosettes
// draws only on a picture's opaque pixels, more strongly the higher its
// opacity; and Heredity's print strength steps up with each copy of
// speckled and of print depth.
#include "common/Image.h"
#include "creatures/Heredity.h"
#include "fileformats/ImageUtils.h"

#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>

namespace {
// a W x H 16-bit picture, a light tan disc on a see-through ground
Image disc(int W, int H) {
	Image im;
	im.width = W;
	im.height = H;
	im.format = if_rgb565;
	im.data = shared_array<uint8_t>((size_t)W * H * 2);
	std::memset(im.data.data(), 0, (size_t)W * H * 2);
	const uint16_t tan = (uint16_t)((26 << 11) | (40 << 5) | 10);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const float dx = x - W / 2.0f, dy = y - H / 2.0f;
			if (dx * dx + dy * dy < (W / 2.2f) * (H / 2.2f))
				std::memcpy(im.data.data() + ((size_t)y * W + x) * 2, &tan, 2);
		}
	return im;
}
uint16_t at(const Image& im, int x, int y) {
	uint16_t v;
	std::memcpy(&v, im.data.data() + ((size_t)y * im.width + x) * 2, 2);
	return v;
}
// how far a picture's red and green moved from the source's, in all
long moved(const Image& a, const Image& b) {
	long sum = 0;
	for (int y = 0; y < (int)a.height; y++)
		for (int x = 0; x < (int)a.width; x++) {
			const uint16_t p = at(a, x, y), q = at(b, x, y);
			sum += std::abs((p >> 11) - (q >> 11)) + std::abs(((p >> 5) & 63) - ((q >> 5) & 63));
		}
	return sum;
}
} // namespace

TEST(JaguarPrint, DrawsOnlyOnOpaquePixels) {
	const Image src = disc(60, 60);
	const Image out = ImageUtils::Rosettes(src, 1.0f, 1234);
	int changed = 0;
	for (int y = 0; y < 60; y++)
		for (int x = 0; x < 60; x++) {
			if (at(src, x, y) == 0)
				EXPECT_EQ(at(out, x, y), 0) << x << "," << y;
			else
				changed += at(out, x, y) != at(src, x, y);
		}
	EXPECT_GT(changed, 300); // (a print, not a few specks)
}

TEST(JaguarPrint, StrongerWithOpacity) {
	const Image src = disc(60, 60);
	long last = 0;
	for (float k : {0.3f, 0.45f, 0.6f, 0.75f}) {
		const long m = moved(src, ImageUtils::Rosettes(src, k, 99));
		EXPECT_GT(m, last) << k;
		last = m;
	}
	EXPECT_EQ(moved(src, ImageUtils::Rosettes(src, 0.0f, 99)), 0);
}

TEST(JaguarPrint, SameSeedSamePrint) {
	const Image src = disc(50, 40);
	const Image a = ImageUtils::Rosettes(src, 0.75f, 7), b = ImageUtils::Rosettes(src, 0.75f, 7), c = ImageUtils::Rosettes(src, 0.75f, 8);
	EXPECT_EQ(std::memcmp(a.data.data(), b.data.data(), 50 * 40 * 2), 0);
	EXPECT_NE(std::memcmp(a.data.data(), c.data.data(), 50 * 40 * 2), 0);
}

TEST(JaguarPrint, StrengthStepsWithEachCopy) {
	Heredity::reset();
	const std::string m = "TEST-PRINT";
	auto set = [&](int print, int depth) {
		Heredity::setPair(m, "speckled", Heredity::Pair{(uint8_t)(print >= 1), (uint8_t)(print >= 2)});
		Heredity::setPair(m, "printdepth", Heredity::Pair{(uint8_t)(depth >= 1), (uint8_t)(depth >= 2)});
		return Heredity::Morphs::printStrength(m);
	};
	EXPECT_EQ(set(0, 2), 0.0f); // (print depth alone shows nothing)
	EXPECT_EQ(set(1, 0), 0.3f);
	EXPECT_EQ(set(1, 1), 0.45f);
	EXPECT_EQ(set(2, 0), 0.45f);
	EXPECT_EQ(set(1, 2), 0.6f);
	EXPECT_EQ(set(2, 1), 0.6f);
	EXPECT_EQ(set(2, 2), 0.75f);
	EXPECT_STREQ(Heredity::Morphs::printNote(0.3f), " (faint print)");
	EXPECT_STREQ(Heredity::Morphs::printIs(0.75f), "so the print is full");
	Heredity::reset();
}
