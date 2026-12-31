// The monochrome colour morph (2026-12-19): a recessive colour gene whose
// tone comes from three recessive tone genes (brown, dilute, red), and its
// coat, ImageUtils::Monochrome.
#include "World.h"
#include "creatures/Heredity.h"
#include "fileformats/ImageUtils.h"
#include "historyManager.h"

#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>

namespace {

using Heredity::Pair;

void setTone(const std::string& m, int brown, int dilute, int red) {
	auto pair = [](int n) { return Pair{(uint8_t)(n >= 1), (uint8_t)(n >= 2)}; };
	Heredity::setPair(m, "tonebrown", pair(brown));
	Heredity::setPair(m, "tonedilute", pair(dilute));
	Heredity::setPair(m, "tonered", pair(red));
}

// a world history with these parents on record, for conceived(), put back
// as it was afterwards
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

// a child of mum and dad conceived and hatched (no agent: no achievements)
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

} // namespace

TEST(Monochrome, ToneFromTheThreeToneGenes) {
	Heredity::reset();
	const std::string m = "TEST-TONE";
	const char* const want[2][2][2] = {
		// [brown][dilute][red]
		{{"black", "rust"}, {"slate", "cream"}},
		{{"chocolate", "fawn"}, {"ash", "sandy"}},
	};
	for (int b = 0; b < 2; b++)
		for (int d = 0; d < 2; d++)
			for (int r = 0; r < 2; r++) {
				setTone(m, b * 2, d * 2, r * 2);
				EXPECT_STREQ(Heredity::Morphs::toneOf(m).key, want[b][d][r]) << b << d << r;
			}
	// one copy of a tone gene is carried unseen: the tone is as without it
	setTone(m, 1, 1, 1);
	EXPECT_STREQ(Heredity::Morphs::toneOf(m).key, "black");
	setTone(m, 2, 1, 0);
	EXPECT_STREQ(Heredity::Morphs::toneOf(m).key, "chocolate");
	EXPECT_EQ(Heredity::Morphs::tones().size(), 8u);
	Heredity::reset();
}

TEST(Monochrome, ShowsOnlyWithTwoCopiesAndNamesItsTone) {
	Heredity::reset();
	const std::string m = "TEST-MONO";
	Heredity::setPair(m, "albino", Pair{0, 0});
	setTone(m, 2, 0, 0);
	Heredity::setPair(m, "monochrome", Pair{1, 0});
	EXPECT_EQ(Heredity::strength(m, "monochrome"), 0.0f);
	EXPECT_TRUE(Heredity::carries(m, "monochrome"));
	EXPECT_FALSE(Heredity::Morphs::lookForMoniker(m, 'b').mono.on);
	Heredity::setPair(m, "monochrome", Pair{1, 1});
	EXPECT_EQ(Heredity::strength(m, "monochrome"), 1.0f);
	bool named = false;
	for (auto& s : Heredity::shownNames(m, "colour"))
		named |= s == "Monochrome (chocolate)";
	EXPECT_TRUE(named);
	// the tone genes are not colour morphs: never listed as carried colours
	for (auto& s : Heredity::carriedNames(m, "colour"))
		EXPECT_EQ(s.find("tone"), std::string::npos) << s;
	// the parts: darker points, a lighter belly, eyes and skin kept
	const auto foot = Heredity::Morphs::lookForMoniker(m, 'e').mono;
	EXPECT_TRUE(foot.on);
	EXPECT_NEAR(foot.value, 0.62f, 0.001f);
	EXPECT_TRUE(foot.keepSkin);
	EXPECT_NEAR(Heredity::Morphs::lookForMoniker(m, 'n').mono.value, 0.62f, 0.001f);
	EXPECT_LT(Heredity::Morphs::lookForMoniker(m, 'd').mono.value, 1.0f);
	EXPECT_GT(Heredity::Morphs::lookForMoniker(m, 'b').mono.belly, 0.0f);
	EXPECT_TRUE(Heredity::Morphs::lookForMoniker(m, 'a').mono.keepEyes);
	const auto& t = Heredity::Morphs::toneOf(m);
	EXPECT_EQ(foot.r, t.r);
	// albino wins: no coat at all
	Heredity::setPair(m, "albino", Pair{1, 1});
	EXPECT_FALSE(Heredity::Morphs::lookForMoniker(m, 'b').mono.on);
	Heredity::reset();
}

TEST(Monochrome, TwoMonochromeParentsOfOneToneHaveYoungOfIt) {
	Heredity::reset();
	History h{"MUM", "DAD"};
	for (const char* p : {"MUM", "DAD"}) {
		Heredity::setPair(p, "monochrome", Pair{1, 1});
		setTone(p, 2, 0, 0); // (chocolate, carrying neither dilute nor red)
	}
	for (int i = 0; i < 300; i++) {
		const std::string c = "KID" + std::to_string(i);
		breed(c, "MUM", "DAD");
		EXPECT_EQ(Heredity::copies(c, "monochrome"), 2) << c;
		EXPECT_STREQ(Heredity::Morphs::toneOf(c).key, "chocolate") << c;
	}
	Heredity::reset();
}

TEST(Monochrome, CarriersHideAToneTheirYoungCanShow) {
	Heredity::reset();
	History h{"MUM", "DAD"};
	// two black monochrome parents, each carrying dilute once: about one
	// young in four is slate
	for (const char* p : {"MUM", "DAD"}) {
		Heredity::setPair(p, "monochrome", Pair{1, 1});
		setTone(p, 0, 1, 0);
	}
	int slate = 0, black = 0;
	const int n = 2000;
	for (int i = 0; i < n; i++) {
		const std::string c = "KID" + std::to_string(i);
		breed(c, "MUM", "DAD");
		const std::string tone = Heredity::Morphs::toneOf(c).key;
		slate += tone == "slate";
		black += tone == "black";
	}
	EXPECT_EQ(slate + black, n); // (brown and red come only by mutation: 1 in 4,000 a copy, never two)
	EXPECT_GT(slate, n * 0.20);
	EXPECT_LT(slate, n * 0.30);
	Heredity::reset();
}

TEST(Monochrome, RecessiveInheritance) {
	Heredity::reset();
	History h{"MONO", "PLAIN", "CARRIER1", "CARRIER2"};
	Heredity::setPair("MONO", "monochrome", Pair{1, 1});
	Heredity::setPair("PLAIN", "monochrome", Pair{0, 0});
	Heredity::setPair("CARRIER1", "monochrome", Pair{1, 0});
	Heredity::setPair("CARRIER2", "monochrome", Pair{0, 1});
	const int n = 2000;
	int shown = 0, carried = 0;
	for (int i = 0; i < n; i++) {
		const std::string c = "A" + std::to_string(i);
		breed(c, "MONO", "PLAIN"); // (every one carries it, none shows it)
		shown += Heredity::strength(c, "monochrome") > 0;
		carried += Heredity::carries(c, "monochrome");
	}
	// (all but a rare mutation: 1 in 4,000 a copy)
	EXPECT_LE(shown, 3);
	EXPECT_GE(carried, n - 3);
	shown = 0;
	for (int i = 0; i < n; i++) {
		const std::string c = "B" + std::to_string(i);
		breed(c, "CARRIER1", "CARRIER2"); // (about one in four shows it)
		shown += Heredity::strength(c, "monochrome") > 0;
	}
	EXPECT_GT(shown, n * 0.20);
	EXPECT_LT(shown, n * 0.30);
	Heredity::reset();
}

TEST(Monochrome, OlderSavesRollItAsAFoundersAndNewerKeepIt) {
	// a moniker whose founder roll has a copy of monochrome, and its copies
	// of the tone genes (the same every time for the same moniker)
	Heredity::reset();
	std::string m;
	int founder = 0, brown = 0;
	for (int i = 0; i < 1000 && !founder; i++) {
		m = "F" + std::to_string(i);
		founder = Heredity::copies(m, "monochrome");
		brown = Heredity::copies(m, "tonebrown");
	}
	ASSERT_GT(founder, 0);
	// a save from before it (its heredity-loci line without it): rolled
	Heredity::reset();
	readAll("heredity-loci albino,leucistic,melanistic,erythristic,xanthic,axanthic,piebald,speckled,printdepth\nheredity " + m + " -\n");
	EXPECT_EQ(Heredity::copies(m, "monochrome"), founder);
	EXPECT_EQ(Heredity::copies(m, "tonebrown"), brown);
	EXPECT_EQ(Heredity::copies(m, "albino"), 0); // (known then: none)
	// a save made now names it: left out, it has none; written, it stays
	Heredity::reset();
	Heredity::setPair(m, "monochrome", Pair{0, 0});
	setTone(m, 0, 0, 0);
	Heredity::setPair("OTHER", "monochrome", Pair{1, 1});
	setTone("OTHER", 0, 2, 2);
	std::ostringstream out;
	Heredity::save(out);
	EXPECT_NE(out.str().find("monochrome"), std::string::npos);
	EXPECT_NE(out.str().find("tonered"), std::string::npos);
	Heredity::reset();
	readAll(out.str());
	EXPECT_EQ(Heredity::copies(m, "monochrome"), 0);
	EXPECT_EQ(Heredity::copies(m, "tonebrown"), 0);
	EXPECT_EQ(Heredity::copies("OTHER", "monochrome"), 2);
	EXPECT_STREQ(Heredity::Morphs::toneOf("OTHER").key, "cream");
	Heredity::reset();
}

namespace {
// a 565 picture: grey fur of lightness `grey`, with a blue iris, a black
// pupil and a pink pad
Image testPicture(int w, int h) {
	Image im;
	im.width = w, im.height = h, im.format = if_rgb565;
	im.data = shared_array<uint8_t>((size_t)w * h * 2);
	auto put = [&](int x, int y, int r, int g, int b) {
		const uint16_t v = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
		std::memcpy(im.data.data() + ((size_t)y * w + x) * 2, &v, 2);
	};
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			put(x, y, 140, 140, 140);
	put(2, 2, 40, 80, 220); // (an iris)
	put(3, 2, 8, 8, 8); // (a pupil)
	put(5, 5, 230, 160, 160); // (pink skin)
	return im;
}
uint16_t at(const Image& im, int x, int y) {
	uint16_t v;
	std::memcpy(&v, im.data.data() + ((size_t)y * im.width + x) * 2, 2);
	return v;
}
void rgb(const Image& im, int x, int y, int& r, int& g, int& b) {
	const uint16_t v = at(im, x, y);
	r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
}
} // namespace

TEST(Monochrome, CoatTakesTheToneAndKeepsEyesAndSkin) {
	const Image src = testPicture(10, 20);
	// rust, on a head: the fur takes the tone, the eye and pupil are kept
	const Image head = ImageUtils::Monochrome(src, 166, 90, 52, 1.0f, 0.0f, false, true, 140.0f);
	int r, g, b;
	rgb(head, 8, 8, r, g, b);
	EXPECT_NEAR(r, 166, 9);
	EXPECT_NEAR(g, 90, 9);
	EXPECT_NEAR(b, 52, 9);
	EXPECT_EQ(at(head, 2, 2), at(src, 2, 2));
	EXPECT_EQ(at(head, 3, 2), at(src, 3, 2));
	// without keepEyes the iris is coated too
	EXPECT_NE(at(ImageUtils::Monochrome(src, 166, 90, 52, 1.0f, 0.0f, false, false, 140.0f), 2, 2), at(src, 2, 2));
	// a foot: darker (value 0.62), its pink pad mostly kept
	const Image foot = ImageUtils::Monochrome(src, 166, 90, 52, 0.62f, 0.0f, true, false, 140.0f);
	int fr, fg, fb;
	rgb(foot, 8, 8, fr, fg, fb);
	EXPECT_LT(fr, r - 40);
	int pr, pg, pb;
	rgb(foot, 5, 5, pr, pg, pb);
	EXPECT_GT(pr - pb, 40); // (still pink)
	// a body: the lower rows lighter (the belly), the top as the tone
	const Image body = ImageUtils::Monochrome(src, 166, 90, 52, 1.0f, 0.45f, false, false, 140.0f);
	int tr, tg, tb, br, bg, bb;
	rgb(body, 8, 0, tr, tg, tb);
	rgb(body, 8, 19, br, bg, bb);
	EXPECT_NEAR(tr, 166, 9);
	EXPECT_GT(bb, tb + 40);
	EXPECT_GT(bg, tg + 40);
	// see-through stays so
	Image holey = src;
	holey.data = shared_array<uint8_t>(src.data.size());
	std::memcpy(holey.data.data(), src.data.data(), src.data.size());
	std::memset(holey.data.data(), 0, 2);
	EXPECT_EQ(at(ImageUtils::Monochrome(holey, 166, 90, 52, 1.0f, 0.0f, false, false, 0.0f), 0, 0), 0);
}

// An albino's coat (owner, 2026-12-29: snow): white, shaded as the picture
// was, whatever its colors
TEST(Snow, CoatIsWhiteAndKeepsItsShading) {
	const Image src = testPicture(10, 20);
	const Image body = ImageUtils::Snow(src, ImageUtils::NO_EYES, 140.0f);
	int r, g, b;
	rgb(body, 8, 8, r, g, b);
	EXPECT_GT(std::min({r, g, b}), 180);
	EXPECT_LT(std::max({r, g, b}) - std::min({r, g, b}), 20);
	float lr = 40, lg = 30, lb = 20, hr = 200, hg = 150, hb = 120;
	ImageUtils::SnowColour(lr, lg, lb, 140.0f);
	ImageUtils::SnowColour(hr, hg, hb, 140.0f);
	EXPECT_LT(lr, hr - 60);
	Heredity::reset();
	Heredity::setPair("TEST-SNOW", "albino", Pair{1, 1});
	EXPECT_TRUE(Heredity::Morphs::lookForMoniker("TEST-SNOW", 'b').snow);
	EXPECT_TRUE(Heredity::Morphs::lookForMoniker("TEST-SNOW", 'b').steps.empty());
	Heredity::setPair("TEST-SNOW", "albino", Pair{1, 0});
	EXPECT_FALSE(Heredity::Morphs::lookForMoniker("TEST-SNOW", 'b').snow);
	Heredity::reset();
}

// a piebald creature's patches are the same snow white, whatever else colors
// the rest of it, and its other parts are not
TEST(Snow, PiebaldPatches) {
	Heredity::reset();
	Heredity::setPair("TEST-PIE", "piebald", Pair{1, 1});
	Heredity::setPair("TEST-PIE", "xanthic", Pair{1, 1});
	const std::string white = Heredity::Morphs::piebaldParts("TEST-PIE");
	ASSERT_FALSE(white.empty());
	for (char part = 'a'; part <= 'n'; part++) {
		const auto look = Heredity::Morphs::lookForMoniker("TEST-PIE", part);
		const bool patch = white.find(part) != std::string::npos;
		EXPECT_EQ(look.snow, patch) << part;
		EXPECT_EQ(look.steps.empty(), patch) << part;
	}
	Heredity::reset();
}

// the eyes are where a head differs from itself with them shut: a brown iris
// is kept, and a blue speck in the fur is not
TEST(Snow, EyesOfAnyColour) {
	Image open;
	open.format = if_rgba32;
	open.width = open.height = 24;
	open.data = shared_array<uint8_t>(24 * 24 * 4);
	auto set = [](Image& im, int x, int y, int r, int g, int b) {
		uint8_t* p = im.data.data() + (y * 24 + x) * 4;
		p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b, p[3] = 255;
	};
	Image shut = open;
	shut.data = shared_array<uint8_t>(24 * 24 * 4);
	for (int y = 0; y < 24; y++)
		for (int x = 0; x < 24; x++)
			set(open, x, y, 150, 100, 60), set(shut, x, y, 150, 100, 60);
	for (Image* im : {&open, &shut})
		set(*im, 3, 3, 30, 40, 160), set(*im, 4, 3, 20, 20, 20), set(*im, 3, 4, 240, 240, 240);
	for (int y = 8; y < 15; y++)
		for (int x = 8; x < 15; x++)
			set(open, x, y, 240, 240, 240);
	for (int y = 10; y < 13; y++)
		for (int x = 10; x < 13; x++)
			set(open, x, y, 110, 70, 40);
	set(open, 11, 11, 10, 10, 10);
	const auto area = ImageUtils::EyeArea(open, shut);
	ASSERT_EQ(area.size(), 24u * 24u);
	EXPECT_EQ(area[10 * 24 + 10], 1);
	EXPECT_EQ(area[3 * 24 + 3], 0);
	EXPECT_TRUE(ImageUtils::EyeArea(open, open).empty());
	const Image snow = ImageUtils::Snow(open, ImageUtils::COOL_EYES, 110.0f, &area);
	const uint8_t* iris = snow.data.data() + (10 * 24 + 10) * 4;
	EXPECT_EQ(iris[0], 110);
	EXPECT_EQ(iris[2], 40);
	const uint8_t* speck = snow.data.data() + (3 * 24 + 3) * 4;
	EXPECT_LT(speck[2] - speck[0], 25);
}
