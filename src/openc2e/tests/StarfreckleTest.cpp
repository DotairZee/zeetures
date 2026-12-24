// The starfreckle color gene (2026-12-19): partly dominant, its marks
// (Starfreckle::marksOf) and its surge (Starfreckle::surgeStep).
#include "World.h"
#include "creatures/Heredity.h"
#include "creatures/Starfreckle.h"
#include "historyManager.h"

#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>

namespace {

using Heredity::Pair;

struct History {
	std::unique_ptr<historyManager> was;
	History(std::initializer_list<const char*> monikers) {
		was = std::move(world.history);
		world.history = std::make_unique<historyManager>();
		for (const char* m : monikers)
			world.history->addRecord(m, 1, 1);
	}
	~History() { world.history = std::move(was); }
};

void breed(const std::string& child, const std::string& mum, const std::string& dad) {
	Heredity::conceived(child, mum, dad, false);
	Heredity::hatched(nullptr, child);
}

void readAll(const std::string& text) {
	std::istringstream in(text);
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		Heredity::readLine(key, l);
	}
}

bool named(const std::string& m, const std::string& want) {
	for (auto& s : Heredity::shownNames(m, "colour"))
		if (s == want)
			return true;
	return false;
}

// a 565 picture of gray fur, w x h, with (on request) a blue iris and a
// black pupil at (ex, ey)
Image fur(int w, int h, int ex = -1, int ey = -1) {
	Image im;
	im.width = w, im.height = h, im.format = if_rgb565;
	im.data = shared_array<uint8_t>((size_t)w * h * 2);
	auto put = [&](int x, int y, int r, int g, int b) {
		const uint16_t v = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
		std::memcpy(im.data.data() + ((size_t)y * w + x) * 2, &v, 2);
	};
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			put(x, y, 140, 120, 100);
	if (ex >= 0) {
		for (int y = ey - 1; y <= ey + 1; y++)
			for (int x = ex - 1; x <= ex + 1; x++)
				put(x, y, 40, 80, 220);
		put(ex, ey, 8, 8, 8);
	}
	return im;
}

} // namespace

TEST(Starfreckle, OneCopyShowsSoftlyTwoBrightly) {
	Heredity::reset();
	const std::string m = "TEST-FRECKLE";
	Heredity::setPair(m, "starfreckle", Pair{0, 0});
	EXPECT_EQ(Heredity::strength(m, "starfreckle"), 0.0f);
	Heredity::setPair(m, "starfreckle", Pair{1, 0});
	EXPECT_EQ(Heredity::strength(m, "starfreckle"), 0.5f);
	EXPECT_TRUE(named(m, "Starfreckle (soft)"));
	Heredity::setPair(m, "starfreckle", Pair{1, 1});
	EXPECT_EQ(Heredity::strength(m, "starfreckle"), 1.0f);
	EXPECT_TRUE(named(m, "Starfreckle (bright)"));
	// it shows through albino (its lights are not pigment)
	Heredity::setPair(m, "albino", Pair{1, 1});
	EXPECT_TRUE(named(m, "Starfreckle (bright)"));
	Heredity::reset();
}

TEST(Starfreckle, DominantInheritance) {
	Heredity::reset();
	History h{"BRIGHT", "PLAIN", "SOFT1", "SOFT2"};
	Heredity::setPair("BRIGHT", "starfreckle", Pair{1, 1});
	Heredity::setPair("PLAIN", "starfreckle", Pair{0, 0});
	Heredity::setPair("SOFT1", "starfreckle", Pair{1, 0});
	Heredity::setPair("SOFT2", "starfreckle", Pair{0, 1});
	const int n = 2000;
	int soft = 0;
	for (int i = 0; i < n; i++) {
		const std::string c = "A" + std::to_string(i);
		breed(c, "BRIGHT", "PLAIN"); // (every one glows softly)
		soft += Heredity::strength(c, "starfreckle") == 0.5f;
	}
	EXPECT_GE(soft, n - 3); // (all but a rare mutation: 1 in 4,000 a copy)
	int none = 0, half = 0, full = 0;
	for (int i = 0; i < n; i++) {
		const std::string c = "B" + std::to_string(i);
		breed(c, "SOFT1", "SOFT2"); // (1 : 2 : 1)
		const float s = Heredity::strength(c, "starfreckle");
		none += s == 0, half += s == 0.5f, full += s == 1;
	}
	EXPECT_GT(none, n * 0.2);
	EXPECT_LT(none, n * 0.3);
	EXPECT_GT(full, n * 0.2);
	EXPECT_LT(full, n * 0.3);
	EXPECT_GT(half, n * 0.44);
	EXPECT_LT(half, n * 0.56);
	Heredity::reset();
}

TEST(Starfreckle, RareFoundersAndOlderSavesRollIt) {
	Heredity::reset();
	int founders = 0;
	std::string m;
	for (int i = 0; i < 20000; i++) {
		const std::string f = "F" + std::to_string(i);
		if (Heredity::copies(f, "starfreckle") > 0) {
			founders++;
			if (m.empty())
				m = f;
		}
	}
	// (0.008 a copy: about 1.6% of founders have one)
	EXPECT_GT(founders, 20000 * 0.008);
	EXPECT_LT(founders, 20000 * 0.03);
	ASSERT_FALSE(m.empty());
	const int copies = Heredity::copies(m, "starfreckle");
	// a save from before it (its heredity-loci line without it): rolled
	Heredity::reset();
	readAll("heredity-loci albino,leucistic,melanistic,erythristic,xanthic,axanthic,monochrome,piebald,speckled,printdepth,tonebrown,tonedilute,tonered\nheredity " + m + " -\n");
	EXPECT_EQ(Heredity::copies(m, "starfreckle"), copies);
	// a save made now keeps it, none included
	Heredity::reset();
	Heredity::setPair(m, "starfreckle", Pair{0, 0});
	Heredity::setPair("OTHER", "starfreckle", Pair{1, 0});
	std::ostringstream out;
	Heredity::save(out);
	Heredity::reset();
	readAll(out.str());
	EXPECT_EQ(Heredity::copies(m, "starfreckle"), 0);
	EXPECT_EQ(Heredity::copies("OTHER", "starfreckle"), 1);
	Heredity::reset();
}

TEST(Starfreckle, SurgesWithFeelingAndFadesOverSeconds) {
	using namespace Starfreckle;
	// calm: none; adrenaline or fear high: full
	EXPECT_EQ(surgeFor(arousal(20, 20)), 0.0f);
	EXPECT_EQ(surgeFor(arousal(200, 0)), 1.0f);
	EXPECT_EQ(surgeFor(arousal(0, 220)), 1.0f);
	EXPECT_LT(arousal(0, 100), arousal(100, 0)); // (fear counts a little less)
	// up within about half a second (a tick is a tenth)
	float s = 0;
	int ticks = 0;
	while (s < 1 && ticks < 100)
		s = surgeStep(s, arousal(255, 0), 0.1f), ticks++;
	EXPECT_LE(ticks, 6);
	// held while the feeling lasts
	for (int i = 0; i < 50; i++)
		s = surgeStep(s, arousal(255, 0), 0.1f);
	EXPECT_EQ(s, 1.0f);
	// down over a few seconds once calm: still glowing after one, gone by five
	for (int i = 0; i < 10; i++)
		s = surgeStep(s, arousal(0, 0), 0.1f);
	EXPECT_GT(s, 0.6f);
	for (int i = 0; i < 40; i++)
		s = surgeStep(s, arousal(0, 0), 0.1f);
	EXPECT_EQ(s, 0.0f);
}

TEST(Starfreckle, GlowByCopiesSurgeAndSleep) {
	using namespace Starfreckle;
	EXPECT_EQ(glowStrength(0, 1, false), 0.0f);
	// two copies glow brighter than one, calm or surging
	EXPECT_GT(glowStrength(1, 0, false), glowStrength(0.5f, 0, false));
	EXPECT_GT(glowStrength(1, 1, false), glowStrength(0.5f, 1, false));
	// a surge brightens; asleep dims
	EXPECT_GT(glowStrength(0.5f, 1, false), glowStrength(0.5f, 0, false));
	EXPECT_LT(glowStrength(1, 0, true), glowStrength(1, 0, false) * 0.5f);
	EXPECT_EQ(glowStrength(1, 1, false), 1.0f);
	// the soft light round them comes with a surge only
	EXPECT_EQ(haloStrength(1, 0), 0.0f);
	EXPECT_GT(haloStrength(1, 1), haloStrength(0.5f, 1));
	// the eyes: never with one copy, nor short of a full surge, nor when
	// glowing eyes are off (the default)
	setEyeGlow(EYES_WHITE);
	EXPECT_EQ(eyeStrength(0.5f, 1), 0.0f);
	EXPECT_EQ(eyeStrength(1, 0.5f), 0.0f);
	EXPECT_EQ(eyeStrength(1, 1), 1.0f);
	setEyeGlow(EYES_NORMAL);
	EXPECT_EQ(eyeStrength(1, 1), 0.0f);
}

TEST(Starfreckle, RingsAlongTheLimbAndClearOfTheEyes) {
	using namespace Starfreckle;
	// an arm 12 wide and 40 long, joint at the top
	const Image arm = fur(12, 40);
	const Marks a = marksOf(arm, 'c', 6, 0);
	ASSERT_EQ(a.mark.size(), 12u * 40u);
	int lit = 0, lowest = 0;
	for (int y = 0; y < 40; y++)
		for (int x = 0; x < 12; x++)
			if (a.mark[(size_t)y * 12 + x] > 0.5f)
				lit++, lowest = std::max(lowest, y);
	EXPECT_GT(lit, 12); // (several rings of dots)
	EXPECT_GT(lowest, 25); // (down to the hand)
	// the left arm's layout is the right arm's
	const Marks b = marksOf(arm, 'f', 6, 0);
	EXPECT_EQ(a.mark, b.mark);
	// rings of separate dots: no lit pixel touches another
	for (int y = 1; y < 39; y++)
		for (int x = 1; x < 11; x++) {
			if (a.mark[(size_t)y * 12 + x] == 0)
				continue;
			for (int ky = -1; ky <= 1; ky++)
				for (int kx = -1; kx <= 1; kx++)
					EXPECT_TRUE((!kx && !ky) || a.mark[(size_t)(y + ky) * 12 + x + kx] == 0) << x << "," << y;
		}
	// a head: marks on it, none on the eye; the eye found
	const Image head = fur(30, 30, 20, 16);
	const Marks h = marksOf(head, 'a', 6, 26);
	int onHead = 0;
	for (float v : h.mark)
		onHead += v > 0.5f;
	EXPECT_GT(onHead, 0);
	ASSERT_FALSE(h.eye.empty());
	for (int y = 15; y <= 17; y++)
		for (int x = 19; x <= 21; x++) {
			EXPECT_TRUE(h.eye[(size_t)y * 30 + x]) << x << "," << y;
			EXPECT_EQ(h.mark[(size_t)y * 30 + x], 0.0f);
		}
	// by day, faint pale marks: lighter where marked, the rest unchanged
	const Image day = dayLook(arm, a, 0.4f);
	auto px = [](const Image& im, size_t i) {
		uint16_t v;
		std::memcpy(&v, im.data.data() + i * 2, 2);
		return v;
	};
	for (size_t i = 0; i < a.mark.size(); i++) {
		if (a.mark[i] == 0) {
			EXPECT_EQ(px(day, i), px(arm, i));
		} else if (a.mark[i] > 0.5f) {
			EXPECT_GT((px(day, i) & 31), (px(arm, i) & 31)); // (bluer: paler toward the glow's color)
		}
	}
	// the glow picture: lit only where marked (and a pixel of bloom)
	const Image g = glowPicture(a);
	EXPECT_EQ(g.format, if_rgba32);
	EXPECT_EQ(g.width, 12u);
	// parts without marks: the body's pictures other than a-n
	EXPECT_TRUE(marksOf(arm, 'o', 6, 0).mark.empty());
}
