#include "fileformats/gifImage.h"

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <vector>

// Reads back what GifEncoder writes with a plain reader of the format, and
// compares the pictures.

namespace {

struct Picture {
	std::vector<std::array<uint8_t, 3>> pixels; // the canvas after it
	int delay = 0;
	int x = 0, y = 0, w = 0, h = 0; // the part it changed
};

struct Reader {
	const std::vector<uint8_t>& d;
	size_t at = 0;
	int byte() { return at < d.size() ? d[at++] : -1; }
	int two() {
		const int lo = byte();
		return lo | (byte() << 8);
	}
};

// (nullopt: not a proper GIF)
std::optional<std::vector<Picture>> readGif(const std::vector<uint8_t>& d, int& width, int& height) {
	Reader r{d};
	const std::vector<uint8_t> magic{'G', 'I', 'F', '8', '9', 'a'};
	if (d.size() < 13 || !std::equal(magic.begin(), magic.end(), d.begin()))
		return std::nullopt;
	r.at = 6;
	width = r.two();
	height = r.two();
	if (r.byte() != 0xf7)
		return std::nullopt;
	r.at += 2;
	std::vector<std::array<uint8_t, 3>> palette(256);
	for (auto& c : palette)
		for (auto& v : c)
			v = static_cast<uint8_t>(r.byte());
	std::vector<Picture> all;
	std::vector<std::array<uint8_t, 3>> canvas(static_cast<size_t>(width * height));
	int delay = 0, clear = -1;
	for (;;) {
		const int kind = r.byte();
		if (kind == 0x3b)
			return r.at == d.size() ? std::optional(all) : std::nullopt;
		if (kind == 0x21) {
			const int label = r.byte();
			if (label == 0xf9) {
				if (r.byte() != 4)
					return std::nullopt;
				const int flags = r.byte();
				delay = r.two();
				const int index = r.byte();
				clear = (flags & 1) ? index : -1;
				if (r.byte() != 0)
					return std::nullopt;
			} else
				for (int n = r.byte(); n > 0; n = r.byte())
					r.at += static_cast<size_t>(n);
			continue;
		}
		if (kind != 0x2c)
			return std::nullopt;
		Picture p;
		p.delay = delay;
		p.x = r.two();
		p.y = r.two();
		p.w = r.two();
		p.h = r.two();
		if (r.byte() != 0 || p.x + p.w > width || p.y + p.h > height)
			return std::nullopt;
		if (r.byte() != 8)
			return std::nullopt;
		std::vector<uint8_t> data;
		for (int n = r.byte(); n != 0; n = r.byte()) {
			if (n < 0)
				return std::nullopt;
			for (int i = 0; i < n; i++)
				data.push_back(static_cast<uint8_t>(r.byte()));
		}
		// LZW
		std::vector<std::vector<uint8_t>> table;
		auto startAgain = [&] {
			table.clear();
			for (int i = 0; i < 258; i++)
				table.push_back(i < 256 ? std::vector<uint8_t>{static_cast<uint8_t>(i)} : std::vector<uint8_t>{});
		};
		startAgain();
		std::vector<uint8_t> out;
		unsigned int bits = 0, held = 0, size = 9;
		int before = -1;
		bool ended = false;
		for (uint8_t b : data) {
			if (ended)
				return std::nullopt;
			bits |= static_cast<unsigned int>(b) << held;
			held += 8;
			while (held >= size && !ended) {
				const int code = static_cast<int>(bits & ((1u << size) - 1));
				bits >>= size;
				held -= size;
				if (code == 256) {
					startAgain();
					size = 9;
					before = -1;
					continue;
				}
				if (code == 257) {
					ended = true;
					continue;
				}
				std::vector<uint8_t> run;
				if (code < static_cast<int>(table.size()))
					run = table[static_cast<size_t>(code)];
				else if (code == static_cast<int>(table.size()) && before >= 0) {
					run = table[static_cast<size_t>(before)];
					run.push_back(run[0]);
				} else
					return std::nullopt;
				out.insert(out.end(), run.begin(), run.end());
				if (before >= 0 && table.size() < 4096) {
					auto entry = table[static_cast<size_t>(before)];
					entry.push_back(run[0]);
					table.push_back(entry);
					if (table.size() == (1u << size) && size < 12)
						size++;
				}
				before = code;
			}
		}
		if (!ended || out.size() != static_cast<size_t>(p.w * p.h))
			return std::nullopt;
		for (int y = 0; y < p.h; y++)
			for (int x = 0; x < p.w; x++) {
				const int c = out[static_cast<size_t>(y * p.w + x)];
				if (c != clear)
					canvas[static_cast<size_t>((p.y + y) * width + p.x + x)] = palette[static_cast<size_t>(c)];
			}
		p.pixels = canvas;
		all.push_back(p);
	}
}

uint16_t rgb(int r, int g, int b) { // (each 0-31)
	return static_cast<uint16_t>((r << 10) | (g << 5) | b);
}

std::array<uint8_t, 3> wide(uint16_t c) {
	auto w = [](int v) { return static_cast<uint8_t>((v << 3) | (v >> 2)); };
	return {w((c >> 10) & 31), w((c >> 5) & 31), w(c & 31)};
}

GifPalette paletteOf(const std::vector<std::vector<uint16_t>>& frames, int colors = 255, bool dither = true) {
	GifHistogram h;
	for (auto& f : frames)
		h.add(f);
	return GifPalette(h, colors, dither);
}

} // namespace

TEST(GifImage, FewColorsComeBackExactly) {
	const int w = 37, h = 21;
	std::vector<std::vector<uint16_t>> frames(3, std::vector<uint16_t>(static_cast<size_t>(w * h), rgb(4, 9, 20)));
	for (int i = 0; i < 3; i++) // a red square that moves
		for (int y = 5; y < 9; y++)
			for (int x = 0; x < 4; x++)
				frames[static_cast<size_t>(i)][static_cast<size_t>(y * w + x + 10 + i)] = rgb(31, 0, 0);
	GifEncoder gif(w, h, paletteOf(frames));
	for (auto& f : frames)
		gif.addFrame(f, 10);
	int gw = 0, gh = 0;
	const auto back = readGif(gif.finish(), gw, gh);
	ASSERT_TRUE(back);
	EXPECT_EQ(gw, w);
	EXPECT_EQ(gh, h);
	ASSERT_EQ(back->size(), 3u);
	for (size_t i = 0; i < 3; i++) {
		EXPECT_EQ((*back)[i].delay, 10);
		for (size_t p = 0; p < frames[i].size(); p++)
			ASSERT_EQ((*back)[i].pixels[p], wide(frames[i][p])) << "picture " << i << " pixel " << p;
	}
	// only what changed: the column left and the column reached
	EXPECT_EQ((*back)[1].x, 10);
	EXPECT_EQ((*back)[1].y, 5);
	EXPECT_EQ((*back)[1].w, 5);
	EXPECT_EQ((*back)[1].h, 4);
}

TEST(GifImage, SamePictureOnlyLastsLonger) {
	std::vector<uint16_t> still(64, rgb(1, 2, 3)), other(64, rgb(9, 9, 9));
	GifEncoder gif(8, 8, paletteOf({still, other}));
	for (int i = 0; i < 25; i++)
		gif.addFrame(still, 10);
	gif.addFrame(other, 40);
	EXPECT_EQ(gif.frames(), 2);
	int w, h;
	const auto back = readGif(gif.finish(), w, h);
	ASSERT_TRUE(back);
	ASSERT_EQ(back->size(), 2u);
	EXPECT_EQ((*back)[0].delay, 250);
	EXPECT_EQ((*back)[1].delay, 40);
}

TEST(GifImage, LongStillnessKeepsItsLength) {
	std::vector<uint16_t> still(64, rgb(1, 2, 3));
	GifEncoder gif(8, 8, paletteOf({still}));
	for (int i = 0; i < 3; i++)
		gif.addFrame(still, 60000);
	int w, h, total = 0;
	const auto back = readGif(gif.finish(), w, h);
	ASSERT_TRUE(back);
	for (auto& p : *back)
		total += p.delay;
	EXPECT_EQ(total, 180000);
}

// noise fills the reader's table many times over, and every code length
TEST(GifImage, NoiseSurvivesTheTableFillingUp) {
	const int w = 200, h = 150;
	unsigned int seed = 7;
	std::vector<std::vector<uint16_t>> frames(4, std::vector<uint16_t>(static_cast<size_t>(w * h)));
	for (auto& f : frames)
		for (auto& p : f) {
			seed = seed * 1103515245u + 12345u;
			const int v = static_cast<int>((seed >> 16) % 200);
			p = rgb(v % 6 * 6, v / 6 % 6 * 6, v / 36 * 5);
		}
	GifEncoder gif(w, h, paletteOf(frames));
	for (auto& f : frames)
		gif.addFrame(f, 5);
	int gw, gh;
	const auto back = readGif(gif.finish(), gw, gh);
	ASSERT_TRUE(back);
	ASSERT_EQ(back->size(), 4u);
	for (size_t i = 0; i < 4; i++)
		for (size_t p = 0; p < frames[i].size(); p++)
			ASSERT_EQ((*back)[i].pixels[p], wide(frames[i][p]));
}

// more colors than a palette holds: near, and the same place gives the same
// index each time
TEST(GifImage, ManyColorsAreMixedNearEnough) {
	const int w = 256, h = 128;
	std::vector<uint16_t> f(static_cast<size_t>(w * h));
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			f[static_cast<size_t>(y * w + x)] = rgb(x / 8, y / 4, (x / 8 + y / 4) / 2);
	auto palette = paletteOf({f});
	EXPECT_LE(palette.entries().size(), 255u);
	double off = 0, bias = 0;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const uint16_t c = f[static_cast<size_t>(y * w + x)];
			const uint8_t i = palette.at(c, x, y);
			ASSERT_NE(i, GifEncoder::kTransparent);
			ASSERT_EQ(i, palette.at(c, x + 8, y + 16));
			for (size_t k = 0; k < 3; k++) {
				off += std::abs(palette.entries()[i][k] - wide(c)[k]);
				bias += palette.entries()[i][k] - wide(c)[k];
			}
		}
	EXPECT_LT(off / (w * h * 3), 9.0); // (of 255)
	EXPECT_LT(std::abs(bias / (w * h * 3)), 1.0);
}

TEST(GifImage, PaletteKeepsASmallBrightThing) {
	std::vector<uint16_t> f(100000);
	for (size_t i = 0; i < f.size(); i++)
		f[i] = rgb(0, static_cast<int>(i % 32), static_cast<int>(i / 32 % 32)); // a sky of a thousand blues
	for (size_t i = 0; i < 40; i++)
		f[i * 97] = rgb(31, 0, 0);
	auto palette = paletteOf({f});
	const auto& c = palette.entries()[palette.at(rgb(31, 0, 0), 3, 3)];
	EXPECT_GT(c[0], 240);
	EXPECT_LT(c[1], 40);
}

TEST(GifImage, FewerColorsWhenAsked) {
	std::vector<uint16_t> f(32768);
	for (size_t i = 0; i < f.size(); i++)
		f[i] = static_cast<uint16_t>(i);
	EXPECT_EQ(paletteOf({f}, 48, false).entries().size(), 48u);
}
