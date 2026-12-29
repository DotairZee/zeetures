#include "ClipFrames.h"

#include "common/backend/Backend.h"

#include <algorithm>
#include <gtest/gtest.h>

// The pictures of a clip (Help > Record a Clip), the GIF made of them, and
// what its text file leaves out.

static ClipPicture plain(int w, int h, uint16_t color) {
	ClipPicture p;
	p.width = w;
	p.height = h;
	p.pixels.assign((size_t)w * h, color);
	return p;
}

// a picture that is different at every step
static ClipPicture busy(int w, int h, int step) {
	ClipPicture p = plain(w, h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			p.pixels[(size_t)y * w + x] = (uint16_t)(((x + step * 5) * 7 + y * 131 + ((x + step) * y >> 3)) & 0x7fff);
	return p;
}

TEST(ClipFrames, PicturesComeBackAsTheyWere) {
	ClipFrames f;
	for (int i = 0; i < 50; i++)
		f.add(i * 100, busy(40, 30, i / 2)); // (every other the same as the last)
	const ClipReel reel = f.reel(700, 4500);
	ClipReader r(reel);
	int n = 7;
	for (; const ClipFrame* got = r.next(); n++) {
		ASSERT_EQ(got->ms, n * 100);
		ASSERT_EQ(r.picture().pixels, busy(40, 30, n / 2).pixels) << n;
	}
	EXPECT_EQ(n, 46);
}

TEST(ClipFrames, OldPicturesAreLetGo) {
	ClipFrames f;
	size_t most = 0;
	for (int i = 0; i < 1000; i++) {
		f.add(i * 100, busy(40, 30, i));
		f.forgetBefore(i * 100 - 3000);
		most = std::max(most, f.count());
		if (i > 100) {
			ASSERT_LE(f.oldest(), i * 100 - 3000);
		}
	}
	EXPECT_LE(most, 51u); // (thirty, and as many as it takes to reach a whole one)
	const ClipReel reel = f.reel(97000, 99900);
	ClipReader r(reel);
	ASSERT_NE(r.next(), nullptr);
	EXPECT_EQ(r.picture().pixels, busy(40, 30, 970).pixels);
	f.clear();
	EXPECT_EQ(f.bytes(), 0u);
}

TEST(ClipFrames, AWindowThatChangesSizeIsLetterboxed) {
	ClipFrames f;
	f.add(0, plain(80, 60, 0x7fff));
	f.add(100, plain(80, 60, 0x7fff));
	f.add(200, plain(160, 40, 0x7c00)); // wide: black above and below
	f.add(300, plain(80, 60, 0x7fff));
	const ClipReel reel = f.reel(0, 400);
	ClipReader r(reel);
	r.next();
	r.next();
	ASSERT_NE(r.next(), nullptr);
	const ClipPicture boxed = fitPicture(r.picture(), 80, 60);
	EXPECT_EQ(boxed.pixels[0], 0);
	EXPECT_EQ(boxed.pixels[(size_t)19 * 80 + 40], 0);
	EXPECT_EQ(boxed.pixels[(size_t)30 * 80], 0x7c00);
	EXPECT_EQ(boxed.pixels[(size_t)39 * 80 + 79], 0x7c00);
	EXPECT_EQ(boxed.pixels[(size_t)40 * 80 + 40], 0);
	const ClipGif gif = makeClipGif(reel, 1000000, [](float) { return true; });
	EXPECT_EQ(gif.width, 80);
	EXPECT_EQ(gif.height, 60);
	EXPECT_EQ(gif.pictures, 3);
	EXPECT_NEAR(gif.seconds, 0.4, 0.001);
}

TEST(ClipFrames, AScreenIsAveragedDown) {
	// 1600 by 1000, columns of black and white by turns: grey at half the size
	std::vector<uint8_t> screen((size_t)1600 * 1000 * 4);
	for (size_t i = 0; i < screen.size(); i++)
		screen[i] = (i / 4) % 2 ? 255 : 0;
	ScreenFrame s;
	s.pixels = screen.data();
	s.width = 1600;
	s.height = 1000;
	s.pitch = 1600 * 4;
	const ClipPicture p = clipPicture(s, 800);
	ASSERT_EQ(p.width, 800);
	ASSERT_EQ(p.height, 500);
	for (uint16_t c : p.pixels)
		ASSERT_TRUE(c == ((15 << 10) | (15 << 5) | 15) || c == ((16 << 10) | (16 << 5) | 16)) << c;
	// one that fits is left alone, its channels wherever they are
	s.width = 2;
	s.height = 1;
	const uint8_t two[] = {0, 0, 255, 0, 0, 255, 0, 0};
	s.pixels = two;
	s.r = 2, s.g = 1, s.b = 0;
	const ClipPicture q = clipPicture(s, 800);
	ASSERT_EQ(q.width, 2);
	EXPECT_EQ(q.pixels[0], 31 << 10);
	EXPECT_EQ(q.pixels[1], 31 << 5);
}

TEST(ClipFrames, AGifKeepsToItsLimit) {
	ClipFrames f;
	for (int i = 0; i < 100; i++)
		f.add(i * 100, busy(400, 300, i));
	const ClipReel reel = f.reel(0, 10000);
	for (size_t limit : {(size_t)20000000, (size_t)2000000, (size_t)400000, (size_t)60000}) {
		const ClipGif gif = makeClipGif(reel, limit, [](float) { return true; });
		ASSERT_FALSE(gif.bytes.empty()) << limit;
		EXPECT_LE(gif.bytes.size(), limit);
		if (!gif.shortened) {
			EXPECT_NEAR(gif.seconds, 10.0, 0.02) << limit;
		}
	}
}

TEST(ClipFrames, AGifCanBeGivenUp) {
	ClipFrames f;
	for (int i = 0; i < 100; i++)
		f.add(i * 100, busy(100, 80, i));
	int asked = 0;
	const ClipGif gif = makeClipGif(f.reel(0, 10000), 10000000, [&](float) { return ++asked < 60; });
	EXPECT_TRUE(gif.bytes.empty());
	EXPECT_LT(asked, 62);
	EXPECT_TRUE(makeClipGif(ClipReel{}, 1000, [](float) { return true; }).bytes.empty());
}

TEST(ClipFrames, TheTextNamesNobody) {
	const std::vector<std::string> homes{"/home/ann-lee/"}, names{"ann-lee"};
	EXPECT_EQ(withoutPrivateThings("Loaded /home/ann-lee/.openc2e/x, /HOME/ann-lee, /home/ann-leeds/y", homes, names),
		"Loaded ~/.openc2e/x, ~, /home/ann-leeds/y");
	EXPECT_EQ(withoutPrivateThings("/run/media/Ann-Lee/usb: joann-lee, ann-lee's", homes, names), "/run/media/(user)/usb: joann-lee, (user)'s");
	EXPECT_EQ(withoutPrivateThings("/data/ann.lee@example.com/Drive, a @ b, x@y", homes, names), "/data/(address)/Drive, a @ b, x@y");
	const std::vector<std::string> windows{"C:\\Users\\Zoë\\"};
	EXPECT_EQ(withoutPrivateThings("C:\\Users\\Zoë\\Documents c:/users/Zoë/Documents \"C:\\\\Users\\\\Zoë\\\\a\"", windows, {"Zoë"}), "~\\Documents ~/Documents \"~\\\\a\"");
	EXPECT_EQ(withoutPrivateThings("nothing here", {"/", ""}, {"", "x"}), "nothing here");
}

TEST(ClipFrames, LastLines) {
	EXPECT_EQ(lastLines("a\nb\nc\n", 2), "b\nc\n");
	EXPECT_EQ(lastLines("a\nb\nc", 2), "b\nc");
	EXPECT_EQ(lastLines("a\n", 5), "a\n");
	EXPECT_EQ(lastLines("", 5), "");
}
