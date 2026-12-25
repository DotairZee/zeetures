// Creatures tinted by their pigment genes (owner, 2026-12-23): Pigment.h and
// ImageUtils::Pigment.
#include "common/Image.h"
#include "creatures/Pigment.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/genomeFile.h"

#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>

namespace {
void colour(genomeFile& g, int which, int amount, bool notExpressed = false, bool femaleOnly = false) {
	auto p = std::make_unique<creaturePigmentGene>(2);
	p->color = (uint8_t)which, p->amount = (uint8_t)amount;
	p->header.flags.notexpressed = notExpressed;
	p->header.flags.femaleonly = femaleOnly;
	g.genes.push_back(std::move(p));
}
void bleed(genomeFile& g, int rotation, int swap) {
	auto p = std::make_unique<creaturePigmentBleedGene>(2);
	p->rotation = (uint8_t)rotation, p->swap = (uint8_t)swap;
	g.genes.push_back(std::move(p));
}
Pigment::Amounts amounts(float r, float g, float b, int rot, int swap) {
	Pigment::Amounts a;
	a.colour[0] = r, a.colour[1] = g, a.colour[2] = b, a.rotation = rot, a.swap = swap;
	return a;
}
} // namespace

TEST(Pigment, StockAndNeutralGenomesHaveNoTint) {
	EXPECT_TRUE(Pigment::tintOf(amounts(134, 78, 166, 143, 159), false).none());
	EXPECT_TRUE(Pigment::tintOf(amounts(134, 78, 166, 112, 96), true).none());
	for (bool female : {false, true})
		EXPECT_TRUE(Pigment::tintOf(genomeFile(), female).none()); // (no pigment genes at all)
	// (and one step from neutral only a little)
	const Pigment::Tint t = Pigment::tintOf(amounts(128, 129, 128, 128, 128), false);
	EXPECT_LE(std::abs(t.g), 2);
}

TEST(Pigment, AveragesTheGenesExpressed) {
	genomeFile g;
	colour(g, 1, 100);
	colour(g, 1, 200);
	colour(g, 1, 10, true); // (not expressed)
	colour(g, 0, 250, false, true); // (females only)
	colour(g, 7, 255); // (a mutated gene naming no colour)
	bleed(g, 228, 128);
	const Pigment::Amounts m = Pigment::amountsOf(g, false), f = Pigment::amountsOf(g, true);
	EXPECT_FLOAT_EQ(m.colour[1], 150);
	EXPECT_FLOAT_EQ(m.colour[0], 128);
	EXPECT_FLOAT_EQ(f.colour[0], 250);
	EXPECT_EQ(m.rotation, 178);
}

// more and less rotation than the stock's turn the colours opposite ways
TEST(Pigment, TurnsTheWayTheGeneSays) {
	EXPECT_EQ(Pigment::tintOf(amounts(134, 78, 166, 203, 159), false).turn, 60);
	EXPECT_EQ(Pigment::tintOf(amounts(134, 78, 166, 83, 159), false).turn, -60);
	EXPECT_EQ(Pigment::tintOf(amounts(134, 78, 166, 255, 96), true).turn, 128);
	float r = 200, g = 100, b = 50;
	ImageUtils::PigmentColour(r, g, b, 0, 0, 0, 128, 0);
	EXPECT_FLOAT_EQ(r, 100);
	EXPECT_FLOAT_EQ(g, 50);
	EXPECT_FLOAT_EQ(b, 200);
	r = 200, g = 100, b = 50;
	ImageUtils::PigmentColour(r, g, b, 0, 0, 0, -128, 0);
	EXPECT_FLOAT_EQ(r, 50);
	EXPECT_FLOAT_EQ(g, 200);
	EXPECT_FLOAT_EQ(b, 100);
}

// a breed whose author says how it looks: the Hive-Mind Ettins ("Females are
// pink and males are blue")
TEST(Pigment, HiveMindEttinsArePinkAndBlue) {
	EXPECT_EQ(Pigment::showsAs(Pigment::tintOf(amounts(255, 0, 115, 234, 254), true)).word, "pinker");
	EXPECT_EQ(Pigment::showsAs(Pigment::tintOf(amounts(255, 0, 115, 123, 254), false)).word, "bluer");
}

TEST(Pigment, WordsForWhatShows) {
	EXPECT_EQ(Pigment::words(Pigment::tintOf(amounts(134, 230, 166, 143, 159), false)), "greener");
	EXPECT_EQ(Pigment::words(Pigment::Tint()), "");
	EXPECT_EQ(Pigment::words(Pigment::tintOf(amounts(134, 125, 166, 143, 159), false)), "a little greener");
}

// (a hive queen's green eyes, laid over her tinted head: HiveQueen.h)
TEST(Pigment, OverlayTakesOnlyWhatIsOpaque) {
	auto picture = [](std::vector<uint8_t> bytes, int w, imageformat fmt) {
		Image im;
		im.width = w, im.height = 1, im.format = fmt;
		im.data = shared_array<uint8_t>(bytes.size());
		std::memcpy(im.data.data(), bytes.data(), bytes.size());
		return im;
	};
	const Image under = picture({9, 9, 9, 255, 8, 8, 8, 255}, 2, if_rgba32), over = picture({0, 0, 0, 0, 34, 139, 34, 255}, 2, if_rgba32);
	const Image out = ImageUtils::Overlay(under, over);
	EXPECT_EQ(std::vector<uint8_t>(out.data.data(), out.data.data() + 8), (std::vector<uint8_t>{9, 9, 9, 255, 34, 139, 34, 255}));
	// (a 16-bit picture under it; and another size leaves it as it was)
	const Image out16 = ImageUtils::Overlay(picture({0xff, 0xff, 0xff, 0xff}, 2, if_rgb565), over);
	uint16_t q[2];
	std::memcpy(q, out16.data.data(), 4);
	EXPECT_EQ(q[0], 0xffff);
	EXPECT_EQ(q[1], (34 >> 3) << 11 | (139 >> 2) << 5 | 34 >> 3);
	const Image same = ImageUtils::Overlay(under, picture({1, 2, 3, 255}, 1, if_rgba32));
	EXPECT_EQ(same.data.data()[0], 9);
}

TEST(Pigment, KeepsBlackWhiteAndSeeThrough) {
	for (imageformat fmt : {if_rgb565, if_rgb555}) {
		Image im;
		im.width = 4, im.height = 1, im.format = fmt;
		im.data = shared_array<uint8_t>(8);
		const uint16_t white = fmt == if_rgb565 ? 0xffff : 0x7fff, mid = fmt == if_rgb565 ? (uint16_t)((16 << 11) | (32 << 5) | 16) : (uint16_t)((16 << 10) | (16 << 5) | 16);
		const uint16_t px[4] = {0, white, mid, mid};
		std::memcpy(im.data.data(), px, 8);
		const Image out = ImageUtils::Pigment(im, 0, 40, 0, 0, 0);
		uint16_t q[4];
		std::memcpy(q, out.data.data(), 8);
		EXPECT_EQ(q[0], 0);
		EXPECT_EQ(q[1], white);
		EXPECT_GT((q[2] >> 5) & 31, 0);
		EXPECT_NE(q[2], mid);
		EXPECT_EQ(q[2], q[3]);
	}
}
