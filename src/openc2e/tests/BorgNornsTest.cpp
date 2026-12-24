// The Borg Norns' mends (2026-12-23): BorgNorns.h.
#include "common/creaturesImage.h"
#include "creatures/BorgNorns.h"
#include "fileformats/ImageUtils.h"
#include "imageManager.h"

#include <cstring>
#include <gtest/gtest.h>

namespace {

// an L shape with a bright toe, its corner at (x, y) in a w by h picture
Image shape(int w, int h, int x, int y, int r, int g, int b) {
	Image im;
	im.width = w, im.height = h, im.format = if_rgba32;
	im.data = shared_array<uint8_t>((size_t)w * h * 4);
	std::memset(im.data.data(), 0, (size_t)w * h * 4);
	auto dot = [&](int px, int py, int R, int G, int B) {
		uint8_t* p = im.data.data() + ((size_t)py * w + px) * 4;
		p[0] = (uint8_t)R, p[1] = (uint8_t)G, p[2] = (uint8_t)B, p[3] = 255;
	};
	for (int i = 0; i < 12; i++)
		for (int j = 0; j < 4; j++)
			dot(x + j, y + i, r, g, b), dot(x + i, y + 8 + j, i > 8 ? 250 : r, i > 8 ? 250 : g, b);
	return im;
}

TEST(BorgNorns, aPictureIsLinedUpWithTheOneUnderIt) {
	int dx, dy;
	float alike;
	BorgNorns::lineUp(shape(30, 30, 9, 4, 90, 90, 90), shape(24, 26, 3, 7, 120, 60, 60), dx, dy, &alike);
	EXPECT_EQ(dx, 6);
	EXPECT_EQ(dy, -3);
	EXPECT_GT(alike, 0.9f);
	// far off, in the corner of a much bigger picture
	BorgNorns::lineUp(shape(90, 80, 70, 60, 90, 90, 90), shape(24, 26, 3, 7, 120, 60, 60), dx, dy, &alike);
	EXPECT_EQ(dx, 67);
	EXPECT_EQ(dy, 53);
	// nothing to line up
	BorgNorns::lineUp(Image(), shape(24, 26, 3, 7, 120, 60, 60), dx, dy, &alike);
	EXPECT_EQ(dx, 0);
	EXPECT_EQ(alike, 0);
}

TEST(BorgNorns, onlyAChildsLimbsAreGrayedOnAGrownUp) {
	EXPECT_TRUE(BorgNorns::childsLimb('j', 2, 4));
	EXPECT_FALSE(BorgNorns::childsLimb('j', 2, 2)); // (a child's own)
	EXPECT_FALSE(BorgNorns::childsLimb('c', 3, 4)); // (machine already)
	EXPECT_FALSE(BorgNorns::childsLimb('a', 2, 4)); // (the head stays as it is)
	EXPECT_FALSE(BorgNorns::childsLimb('b', 2, 4));
}

TEST(BorgNorns, aLimbTakesTheBodysGray) {
	auto limb = imageManager::fromFrames("limb", {shape(24, 26, 3, 7, 200, 120, 40)});
	auto body = imageManager::fromFrames("body", {shape(24, 26, 3, 7, 60, 60, 60)});
	auto gray = BorgNorns::machineGray(limb, body);
	double r = 0, g = 0, b = 0, n = 0;
	ImageUtils::AddColours(gray->getImageForFrame(0), r, g, b, n);
	ASSERT_GT(n, 0);
	EXPECT_NEAR(r / n, g / n, 2);
	EXPECT_NEAR(b / n, g / n, 5);
	double br = 0, bg = 0, bb = 0, bn = 0;
	ImageUtils::AddColours(body->getImageForFrame(0), br, bg, bb, bn);
	EXPECT_LE(g / n, 1.2 * (br + bg + bb) / (3 * bn));
	EXPECT_EQ(BorgNorns::machineGray(limb, body), gray); // (made once)
}

TEST(BorgNorns, noOtherSpeciesIsTouched) {
	EXPECT_FALSE(BorgNorns::isPack(1, 0));
	EXPECT_FALSE(BorgNorns::leftOut('c', 1, true, 1, 8));
	EXPECT_FALSE(BorgNorns::leftOut('b', 0, true, 1, 8)); // (a good picture, whoever's it is)
	EXPECT_EQ(BorgNorns::joints('b', 1, false, 0, 8), nullptr);
}

} // namespace

TEST(BorgNorns, versionsAreReadFromTheirTexts) {
	EXPECT_EQ(BorgNorns::versionIn("The BorgNorns for Creatures 2, v8.3\r\nFrom Uncovered Projects"), 803);
	EXPECT_EQ(BorgNorns::versionIn("BORGNORNS V7"), 700);
	EXPECT_EQ(BorgNorns::versionIn("Borg Norns version 6.5 for C2"), 605);
	EXPECT_EQ(BorgNorns::versionIn("The Hive-Minds v.1.5"), 0);
	EXPECT_EQ(BorgNorns::versionIn("They get on with BorgNorns.\nThis breed is v2.0"), 0);
}

TEST(BorgNorns, earlierReleasesAreKnown) {
	auto text = [](const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); };
	auto old = BorgNorns::releaseOf({{"Borg/README.TXT", text("BorgNorns for Creatures 2, v7.1")}, {"b00d.s16", {1, 2, 3}}});
	EXPECT_TRUE(old.borg);
	EXPECT_FALSE(old.latest);
	EXPECT_EQ(old.versionName(), "7.1");
	auto now = BorgNorns::releaseOf({{"credits.txt", text("The BorgNorns for Creatures 2, v8.3")}, {"b00d.s16", {1, 2, 3}}});
	EXPECT_TRUE(now.borg);
	EXPECT_TRUE(now.latest);
	auto other = BorgNorns::releaseOf({{"readme.txt", text("Duck Norns v1.0")}, {"b00d.s16", {1, 2, 3}}});
	EXPECT_FALSE(other.borg);
}
