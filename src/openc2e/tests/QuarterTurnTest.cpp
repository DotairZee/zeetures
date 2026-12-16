// ImageUtils::QuarterTurn: the swim poses' turned pictures (Swimming.cpp)
// must move every pixel whole, the way the joint points are turned.
#include "common/Image.h"
#include "fileformats/ImageUtils.h"

#include <cstring>
#include <gtest/gtest.h>

namespace {
// a 3 x 2 16-bit picture whose pixels are numbered 1-6, row by row
Image numbered() {
	Image im;
	im.width = 3;
	im.height = 2;
	im.format = if_rgb565;
	im.data = shared_array<uint8_t>(3 * 2 * 2);
	for (uint16_t k = 0; k < 6; k++) {
		uint16_t v = k + 1;
		std::memcpy(im.data.data() + k * 2, &v, 2);
	}
	return im;
}
uint16_t at(const Image& im, int x, int y) {
	uint16_t v;
	std::memcpy(&v, im.data.data() + ((size_t)y * im.width + x) * 2, 2);
	return v;
}
} // namespace

TEST(QuarterTurn, ClockwiseMovesXYToHeightLessYX) {
	Image src = numbered(), r = ImageUtils::QuarterTurn(src, 1);
	ASSERT_EQ(r.width, 2);
	ASSERT_EQ(r.height, 3);
	for (int y = 0; y < 2; y++)
		for (int x = 0; x < 3; x++)
			EXPECT_EQ(at(r, 2 - 1 - y, x), at(src, x, y));
}

TEST(QuarterTurn, HalfAndAnticlockwise) {
	Image src = numbered(), u = ImageUtils::QuarterTurn(src, 2), l = ImageUtils::QuarterTurn(src, 3);
	ASSERT_EQ(u.width, 3);
	ASSERT_EQ(l.width, 2);
	for (int y = 0; y < 2; y++)
		for (int x = 0; x < 3; x++) {
			EXPECT_EQ(at(u, 3 - 1 - x, 2 - 1 - y), at(src, x, y));
			EXPECT_EQ(at(l, y, 3 - 1 - x), at(src, x, y));
		}
}

TEST(QuarterTurn, FourQuartersComeBack) {
	Image src = numbered(), t = src;
	for (int k = 0; k < 4; k++)
		t = ImageUtils::QuarterTurn(t, 1);
	ASSERT_EQ(t.width, 3);
	for (int y = 0; y < 2; y++)
		for (int x = 0; x < 3; x++)
			EXPECT_EQ(at(t, x, y), at(src, x, y));
}

// ImageUtils::PixelTurn: the swim feet's eighth turns keep the pixel art's
// own colours (nothing blended) and turn about the pivot's middle
TEST(PixelTurn, KeepsColoursAndPivot) {
	Image src = numbered();
	for (float deg : {45.0f, 135.0f, 225.0f, 315.0f}) {
		int r = 0;
		Image t = ImageUtils::PixelTurn(src, 1, 0, deg * 3.14159265f / 180, r);
		ASSERT_EQ(t.width, 2 * r + 1);
		EXPECT_EQ(at(t, r, r), 2); // (pixel (1, 0) is numbered 2)
		for (int y = 0; y < t.height; y++)
			for (int x = 0; x < t.width; x++)
				EXPECT_LE(at(t, x, y), 6);
	}
}
