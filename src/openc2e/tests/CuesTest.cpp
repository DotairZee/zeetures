#include "openc2eimgui/Cues.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace Openc2eImgui;

namespace {

using V3 = std::array<double, 3>;
using M3 = std::array<V3, 3>;

// Color blindness at full strength, on linear light: Machado, Oliveira, and
// Fernandes, "A Physiologically-based Model for Simulation of Color Vision
// Deficiency", 2009; and no color vision at all, by lightness alone
const std::vector<std::pair<std::string, M3>> KINDS = {
	{"full color vision", {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}},
	{"protan", {{{0.152286, 1.052583, -0.204868}, {0.114503, 0.786281, 0.099216}, {-0.003882, -0.048116, 1.051998}}}},
	{"deutan", {{{0.367322, 0.860646, -0.227968}, {0.280085, 0.672501, 0.047413}, {-0.011820, 0.042940, 0.968881}}}},
	{"tritan", {{{1.255528, -0.076749, -0.178779}, {-0.078411, 0.930809, 0.147602}, {0.004733, 0.691367, 0.303900}}}},
	{"no color vision", {{{0.2126, 0.7152, 0.0722}, {0.2126, 0.7152, 0.0722}, {0.2126, 0.7152, 0.0722}}}},
};

V3 times(const M3& m, const V3& v) {
	V3 out;
	for (int i = 0; i < 3; i++)
		out[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
	return out;
}

// the color as that eye sees it, in OKLab x 100
V3 seen(ImU32 c, const M3& eye) {
	V3 l;
	const int shifts[3] = {IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT};
	for (int i = 0; i < 3; i++) {
		const double s = ((c >> shifts[i]) & 0xff) / 255.0;
		l[i] = s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
	}
	l = times(eye, l);
	for (double& x : l)
		x = std::clamp(x, 0.0, 1.0);
	V3 lms = times({{{0.4122214708, 0.5363325363, 0.0514459929}, {0.2119034982, 0.6806995451, 0.1073969566}, {0.0883024619, 0.2817188376, 0.6299787005}}}, l);
	for (double& x : lms)
		x = std::cbrt(x);
	V3 lab = times({{{0.2104542553, 0.7936177850, -0.0040720468}, {1.9779984951, -2.4285922050, 0.4505937099}, {0.0259040371, 0.7827717662, -0.8086757660}}}, lms);
	for (double& x : lab)
		x *= 100;
	return lab;
}

double apart(ImU32 a, ImU32 b, const M3& eye) {
	const V3 p = seen(a, eye), q = seen(b, eye);
	return std::sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
}

// every two of them at least that far apart, to every kind of eye (under 8 is
// hard to tell apart)
void allApart(const std::string& what, const std::vector<ImU32>& set, double least = 8, bool withoutColor = true) {
	for (auto& [kind, eye] : KINDS) {
		if (!withoutColor && kind == "no color vision")
			continue;
		for (size_t i = 0; i < set.size(); i++)
			for (size_t j = i + 1; j < set.size(); j++)
				EXPECT_GE(apart(set[i], set[j], eye), least) << what << " " << i << " and " << j << ", " << kind;
	}
}

const ImU32 GREEN = IM_COL32(77, 204, 77, 255), FAINT = IM_COL32(1, 2, 3, 90);

struct CuesTest : testing::Test {
	void TearDown() override { Cues::use(false); }
};

} // namespace

TEST_F(CuesTest, OffLeavesEveryColorAsItWas) {
	Cues::use(false);
	EXPECT_FALSE(Cues::on());
	for (ImU32 c : {GREEN, FAINT}) {
		for (Cues::Level l : {Cues::Good, Cues::Warn, Cues::Bad}) {
			EXPECT_EQ(Cues::fill(l, c), c);
			EXPECT_EQ(Cues::word(l, c), c);
		}
		for (int i = 0; i < Cues::SERIES; i++)
			EXPECT_EQ(Cues::series(i, c), c);
		for (float v : {-1.0f, 0.0f, 0.5f, 1.0f}) {
			EXPECT_EQ(Cues::dot(v, c), c);
			EXPECT_EQ(Cues::scale(v, c), c);
		}
		for (int k = 0; k < 3; k++)
			EXPECT_EQ(Cues::room(k, c), c);
	}
	const ImVec4 v(0.1f, 0.2f, 0.3f, 0.4f);
	EXPECT_EQ(Cues::fill(Cues::Good, v).x, v.x);
	EXPECT_EQ(Cues::word(Cues::Bad, v).w, v.w);
}

TEST_F(CuesTest, OnKeepsHowSeeThroughAColorIs) {
	Cues::use(true);
	EXPECT_TRUE(Cues::on());
	for (ImU32 c : {Cues::fill(Cues::Good, FAINT), Cues::word(Cues::Bad, FAINT), Cues::series(2, FAINT), Cues::dot(0.3f, FAINT), Cues::scale(0.7f, FAINT), Cues::room(1, FAINT)}) {
		EXPECT_EQ((c >> IM_COL32_A_SHIFT) & 0xff, 90u);
		EXPECT_NE(c, FAINT);
	}
}

TEST_F(CuesTest, TheMeasureFindsTheOldColorsAlike) {
	// (so that the tests below mean something: the bars' green and amber were
	// alike to protan eyes, and green and red far apart to most)
	EXPECT_LT(apart(IM_COL32(230, 179, 51, 255), GREEN, KINDS[1].second), 8);
	EXPECT_GT(apart(IM_COL32(225, 72, 58, 255), GREEN, KINDS[0].second), 25);
}

TEST_F(CuesTest, EverySetStaysApartForEveryEye) {
	Cues::use(true);
	std::vector<ImU32> fills, words, series, rooms;
	for (Cues::Level l : {Cues::Good, Cues::Warn, Cues::Bad}) {
		fills.push_back(Cues::fill(l, GREEN));
		words.push_back(Cues::word(l, GREEN));
	}
	for (int i = 0; i < Cues::SERIES; i++)
		series.push_back(Cues::series(i, GREEN));
	for (int k = 0; k < 3; k++)
		rooms.push_back(Cues::room(k, GREEN));
	allApart("bars", fills);
	allApart("words, good and bad", {words[Cues::Good], words[Cues::Bad]});
	allApart("words", words, 8, false);
	allApart("rooms", rooms);
	allApart("lines", {series.begin(), series.begin() + 6});
	// (the seventh, for a seventh pinned room, is told from the sixth by its
	// symbol alone where there is no color vision)
	allApart("pins", series, 8, false);
}

TEST_F(CuesTest, LearnedDotsStayApartEvenWhenFaint) {
	Cues::use(true);
	// (without color vision they are told apart by + and -)
	for (float v : {0.1f, 0.4f, 1.0f})
		allApart("dots", {Cues::dot(v, GREEN), Cues::dot(-v, GREEN)}, 12, false);
}

TEST_F(CuesTest, TheScaleGrowsLighterAllTheWay) {
	Cues::use(true);
	for (auto& [kind, eye] : KINDS) {
		double last = -1;
		for (int i = 0; i <= 20; i++) {
			const double light = seen(Cues::scale(i / 20.0f, GREEN), eye)[0];
			EXPECT_GT(light, last) << kind << " at " << i;
			last = light;
		}
	}
	EXPECT_EQ(Cues::scale(-3, GREEN), Cues::scale(0, GREEN));
	EXPECT_EQ(Cues::scale(7, GREEN), Cues::scale(1, GREEN));
}
