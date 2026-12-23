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

TEST(Pigment, WordsForWhatShows) {
	EXPECT_EQ(Pigment::words(Pigment::tintOf(amounts(134, 230, 166, 143, 159), false)), "greener");
	EXPECT_EQ(Pigment::words(Pigment::Tint()), "");
	EXPECT_EQ(Pigment::words(Pigment::tintOf(amounts(134, 125, 166, 143, 159), false)), "a little greener");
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
