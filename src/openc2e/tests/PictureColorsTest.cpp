// The quick ways ImageUtils colors and turns pictures, against the plain sums
// they stand for (performance, 2026-12-24): every 16-bit color through Mute,
// Tinge, and Pigment, and turned pictures sample by sample.
#include "common/Image.h"
#include "fileformats/ImageUtils.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <gtest/gtest.h>
#include <random>
#include <utility>
#include <vector>

namespace {
Image everyColor(imageformat format) {
	Image im;
	im.width = im.height = 256;
	im.format = format;
	im.data = shared_array<uint8_t>(65536 * 2);
	for (unsigned int v = 0; v < 65536; v++) {
		const uint16_t w = (uint16_t)v;
		std::memcpy(&im.data[v * 2], &w, 2);
	}
	return im;
}

uint16_t at(const Image& im, size_t i) {
	uint16_t v;
	std::memcpy(&v, im.data.data() + i * 2, 2);
	return v;
}

template <typename Color>
uint16_t plainly(uint16_t v, bool six, bool nearest, Color color) {
	if (v == 0)
		return 0;
	float r = six ? ((v >> 11) & 31) * 255 / 31.f : ((v >> 10) & 31) * 255 / 31.f;
	float g = six ? ((v >> 5) & 63) * 255 / 63.f : ((v >> 5) & 31) * 255 / 31.f;
	float b = (v & 31) * 255 / 31.f;
	color(r, g, b);
	auto byte = [&](float f) { return nearest ? (unsigned int)std::lround(f) : (unsigned int)std::clamp(f, 0.f, 255.f); };
	const unsigned int R = byte(r), G = byte(g), B = byte(b);
	const uint16_t out = six ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
	return out ? out : 1 << 5;
}
} // namespace

TEST(PictureColors, EveryColorAsWorkedOutPlainly) {
	for (imageformat format : {if_rgb565, if_rgb555}) {
		const bool six = format == if_rgb565;
		const Image all = everyColor(format);
		// (ways of coloring taken in turn, and come back to)
		for (int round = 0; round < 2; round++)
			for (float amount : {0.25f, -1.0f, 0.55f}) {
				const Image muted = ImageUtils::Mute(all, amount, 0.08f), tinged = ImageUtils::Tinge(all, 120, 80, 45, std::fabs(amount));
				const int d = (int)(amount * 100);
				const Image pigment = ImageUtils::Pigment(all, d, -d, d / 2, d, std::abs(d));
				size_t wrong = 0;
				for (size_t v = 0; v < 65536; v++) {
					wrong += at(muted, v) != plainly((uint16_t)v, six, false, [&](float& r, float& g, float& b) { ImageUtils::MuteColour(r, g, b, amount, 0.08f); });
					wrong += at(tinged, v) != plainly((uint16_t)v, six, false, [&](float& r, float& g, float& b) { ImageUtils::TingeColour(r, g, b, 120, 80, 45, std::fabs(amount)); });
					wrong += at(pigment, v) != plainly((uint16_t)v, six, true, [&](float& r, float& g, float& b) { ImageUtils::PigmentColour(r, g, b, d, -d, d / 2, d, std::abs(d)); });
				}
				EXPECT_EQ(wrong, 0u) << "format " << format << " amount " << amount;
			}
	}
}

TEST(PictureColors, TurnedAsSampledPlainly) {
	std::mt19937 rng(3);
	for (auto [w, h] : std::vector<std::pair<int, int>>{{1, 1}, {24, 9}, {40, 46}, {7, 31}}) {
		Image im;
		im.width = w, im.height = h, im.format = if_rgb565;
		im.data = shared_array<uint8_t>((size_t)w * h * 2);
		for (int i = 0; i < w * h; i++) {
			const uint16_t v = rng() % 4 ? (uint16_t)rng() : 0;
			std::memcpy(&im.data[i * 2], &v, 2);
		}
		for (int step = -18; step <= 18; step++) {
			const float angle = step * 5.0f * 3.14159265f / 180.0f;
			const int cx = (int)(rng() % w), cy = (int)(rng() % h);
			int R = 0;
			const Image out = ImageUtils::Turn(im, cx, cy, angle, R);
			const float c = std::cos(angle), s = std::sin(angle);
			// (a sample on the very line between two of the picture's pixels
			// may fall to either: math libraries differ in the last digit of
			// a sine, so a new pixel with such a sample is not judged)
			auto onLine = [](float f) { return std::fabs(f - std::round(f)) < 1e-4f; };
			size_t wrong = 0, unjudged = 0;
			for (int oy = 0; oy < out.height; oy++)
				for (int ox = 0; ox < out.width; ox++) {
					int count = 0;
					bool either = false;
					unsigned int sr = 0, sg = 0, sb = 0;
					for (int sy = 0; sy < 4; sy++)
						for (int sx = 0; sx < 4; sx++) {
							const float u = ox + (sx + 0.5f) / 4 - R - 0.5f, v = oy + (sy + 0.5f) / 4 - R - 0.5f;
							const float a = c * u, b = s * v, d = -s * u, e = c * v;
							either = either || onLine(a + b + cx + 0.5f) || onLine(d + e + cy + 0.5f);
							const int px = (int)std::floor(a + b + cx + 0.5f), py = (int)std::floor(d + e + cy + 0.5f);
							if (px < 0 || py < 0 || px >= w || py >= h)
								continue;
							const uint16_t q = at(im, (size_t)py * w + px);
							if (q == 0)
								continue;
							sr += ((q >> 11) & 31) * 255 / 31, sg += ((q >> 5) & 63) * 255 / 63, sb += (q & 31) * 255 / 31;
							count++;
						}
					uint16_t want = 0;
					if (count * 2 >= 16) {
						want = (uint16_t)(((sr / count >> 3) << 11) | ((sg / count >> 2) << 5) | (sb / count >> 3));
						want = want ? want : 1 << 5;
					}
					if (either)
						unjudged++;
					else
						wrong += at(out, (size_t)oy * out.width + ox) != want;
				}
			EXPECT_EQ(wrong, 0u) << w << "x" << h << " step " << step;
			EXPECT_LE(unjudged * 20, (size_t)out.width * out.height) << w << "x" << h << " step " << step;
		}
	}
}

// see-through dots inside a picture are filled (a white Norn's face showed
// the wall behind them by its pupils: the pictures have black dots there,
// which C1 and C2 draw as nothing); its outside, larger gaps, and gaps open
// to the edge are left
TEST(PictureColors, SpecksInsideAreFilled) {
	const char* const rows[] = {
		".........",
		".#######.",
		".#.###..#",
		".####...#",
		".####...#",
		".######.#",
		".##.....#",
		"..#######",
		"........."};
	Image im;
	im.width = 9, im.height = 9;
	im.format = if_rgb565;
	im.data = shared_array<uint8_t>(81 * 2);
	for (size_t i = 0; i < 81; i++) {
		const uint16_t w = rows[i / 9][i % 9] == '#' ? 0xffff : 0;
		std::memcpy(&im.data[i * 2], &w, 2);
	}
	const Image out = ImageUtils::FillSpecks(im, 8);
	EXPECT_NE(at(out, 2 * 9 + 2), 0); // the dot
	EXPECT_EQ(at(out, 3 * 9 + 6), 0); // the gap of 14
	EXPECT_EQ(at(out, 0), 0); // around it
	EXPECT_EQ(at(out, 7 * 9 + 1), 0);
	EXPECT_EQ(at(out, 9 + 1), 0xffff);
	int changed = 0;
	for (size_t i = 0; i < 81; i++)
		changed += at(out, i) != at(im, i);
	EXPECT_EQ(changed, 1);
}
