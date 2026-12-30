// The Grouchy grendels' side faces (madeart/c1_grendel_faces.cpp) are drawn
// only into the pack's own head pictures: any other is left as it was.

#include "common/Image.h"
#include "madeart/MadeArt.h"

#include <cstring>
#include <gtest/gtest.h>

static std::vector<Image> plainHead(size_t n) {
	std::vector<Image> frames(n);
	for (auto& f : frames) {
		f.width = 36, f.height = 44, f.format = if_rgb565;
		f.data = shared_array<uint8_t>(36 * 44 * 2);
		std::memset(f.data.data(), 0x21, f.data.size());
	}
	return frames;
}

TEST(GrendelFaces, AnotherHeadIsLeftAlone) {
	for (size_t n : {0u, 10u, 120u}) {
		auto frames = plainHead(n);
		const auto before = frames;
		EXPECT_FALSE(MadeArt::drawGrendelFaces(frames));
		EXPECT_FALSE(MadeArt::mendGrendelPart(frames));
		ASSERT_EQ(frames.size(), before.size());
		for (size_t i = 0; i < n; i++)
			EXPECT_EQ(frames[i].data.data(), before[i].data.data());
	}
}

TEST(GrendelFaces, APictureOfAnotherKindOrCutShortIsNotRead) {
	auto frames = plainHead(120);
	frames[7].format = if_rgba32;
	EXPECT_FALSE(MadeArt::drawGrendelFaces(frames));
	EXPECT_FALSE(MadeArt::mendGrendelPart(frames));
	frames = plainHead(120);
	frames[7].data = shared_array<uint8_t>(10);
	EXPECT_FALSE(MadeArt::drawGrendelFaces(frames));
}

TEST(GrendelFaces, OnlyAGrendelsHeadIsLookedAt) {
	auto frames = plainHead(120);
	MadeArt::mendGrendel("a10b", frames);
	EXPECT_FALSE(MadeArt::grendelFacesIn("a10b"));
	EXPECT_FALSE(MadeArt::grendelFacesIn("a40b"));
	EXPECT_EQ(MadeArt::grayHaired(nullptr), nullptr);
}
