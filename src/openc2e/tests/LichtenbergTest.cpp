// ImageUtils::Lichtenberg: the glowing look's lightning figures (SkeletalCreature)
// must draw only on a picture's opaque pixels, the same figures for the same
// seed, and leave pictures too small for a figure as they are.
#include "common/Image.h"
#include "fileformats/ImageUtils.h"

#include <cstring>
#include <gtest/gtest.h>

namespace {
// a W x H 16-bit picture, a mid-grey disc on a see-through ground
Image disc(int W, int H) {
	Image im;
	im.width = W;
	im.height = H;
	im.format = if_rgb565;
	im.data = shared_array<uint8_t>((size_t)W * H * 2);
	std::memset(im.data.data(), 0, (size_t)W * H * 2);
	const uint16_t grey = (uint16_t)((15 << 11) | (31 << 5) | 15);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const float dx = x - W / 2.0f, dy = y - H / 2.0f;
			if (dx * dx + dy * dy < (W / 2.5f) * (H / 2.5f))
				std::memcpy(im.data.data() + ((size_t)y * W + x) * 2, &grey, 2);
		}
	return im;
}
uint16_t at(const Image& im, int x, int y) {
	uint16_t v;
	std::memcpy(&v, im.data.data() + ((size_t)y * im.width + x) * 2, 2);
	return v;
}
} // namespace

TEST(Lichtenberg, DrawsOnlyOnOpaquePixels) {
	const Image src = disc(60, 60);
	const Image out = ImageUtils::Lichtenberg(src, 1234, 246, 228, 255, 160, 90, 255);
	int changed = 0;
	for (int y = 0; y < 60; y++)
		for (int x = 0; x < 60; x++) {
			if (at(src, x, y) == 0)
				EXPECT_EQ(at(out, x, y), 0) << x << "," << y;
			else
				changed += at(out, x, y) != at(src, x, y);
		}
	EXPECT_GT(changed, 40); // (figures were drawn)
}

TEST(Lichtenberg, SameSeedSameFigures) {
	const Image src = disc(50, 40);
	const Image a = ImageUtils::Lichtenberg(src, 77, 246, 228, 255, 160, 90, 255), b = ImageUtils::Lichtenberg(src, 77, 246, 228, 255, 160, 90, 255);
	const Image c = ImageUtils::Lichtenberg(src, 78, 246, 228, 255, 160, 90, 255);
	EXPECT_EQ(std::memcmp(a.data.data(), b.data.data(), 50 * 40 * 2), 0);
	EXPECT_NE(std::memcmp(a.data.data(), c.data.data(), 50 * 40 * 2), 0);
}

TEST(Lichtenberg, TinyPicturesAreLeftAlone) {
	const Image src = disc(5, 5);
	const Image out = ImageUtils::Lichtenberg(src, 9, 246, 228, 255, 160, 90, 255);
	EXPECT_EQ(std::memcmp(src.data.data(), out.data.data(), 5 * 5 * 2), 0);
}
