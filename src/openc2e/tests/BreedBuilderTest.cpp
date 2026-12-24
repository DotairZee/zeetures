// The Breed Builder's project files, its drawing sheet, and how far a walk
// carries a creature (openc2eimgui/BreedBuilder*.cpp): what needs no game.

#include "openc2e/openc2eimgui/BreedBuilderInternal.h"

#include <gtest/gtest.h>

using namespace Openc2eImgui::Builder;

namespace {

// a plain oblong for every part, its joints near its ends
std::array<SheetShape, 14> Oblongs() {
	std::array<SheetShape, 14> shapes;
	for (int i = 0; i < 14; i++) {
		SheetShape& s = shapes[i];
		s.pic = NewPic(16 + i, 28);
		for (size_t k = 3; k < s.pic.px.size(); k += 4)
			s.pic.px[k] = 255;
		for (int j = 0; j < JointCount(i); j++)
			s.joints.push_back({6.0f + j, 5.0f + 3 * j});
	}
	return shapes;
}

void Dab(Pic& p, int x0, int y0, int w, int h, std::array<uint8_t, 3> c) {
	for (int y = y0; y < y0 + h; y++)
		for (int x = x0; x < x0 + w; x++)
			std::copy(c.begin(), c.end(), p.at(x, y));
}

} // namespace

TEST(BreedBuilder, ProjectsKeepWhereTheirPartsAreFrom) {
	Project p;
	p.name = "Sapphire Norns", p.way = DRAWN, p.step = 5, p.refSlot = 7;
	p.parts[1].from = 3, p.parts[6].from = p.parts[13].from = LEFT_OUT;
	p.paint[FEMALES][0] = Openc2eImgui::Builder::Paint{{58, 90, 190}, 80};
	p.dials["size"] = -50;
	Project back;
	ASSERT_TRUE(Deserialize(Serialize(p), back));
	EXPECT_EQ(back.way, DRAWN);
	EXPECT_EQ(back.step, 5);
	EXPECT_EQ(back.parts[1].from, 3);
	EXPECT_EQ(back.parts[6].from, LEFT_OUT);
	EXPECT_EQ(back.parts[0].from, NOT_TAKEN);
	EXPECT_EQ(back.paint[FEMALES][0].percent, 80);
	EXPECT_EQ(Serialize(back), Serialize(p));
	// (one from before parts could be taken)
	ASSERT_TRUE(Deserialize("zeetures-breed-builder 1\nname=Old\npart a drawEach=0 auto=1 percent=100.0 mirror=1\n", back));
	EXPECT_EQ(back.parts[1].from, NOT_TAKEN);
	EXPECT_EQ(back.step, 0);
}

TEST(BreedBuilder, NamesFitForFolders) {
	EXPECT_EQ(FolderName("  Sapphire Norns. "), "Sapphire Norns");
	EXPECT_EQ(FolderName("../a/b:c?"), "abc");
	EXPECT_EQ(FolderName(" .. "), "");
}

TEST(BreedBuilder, AnUntouchedSheetHasNothingOnIt) {
	const Sheet s = LayOutSheet(Oblongs(), "Test");
	EXPECT_FLOAT_EQ(SheetLikeness(s.pic, s), 1);
	for (auto& part : CutSheet(s.pic, s, false))
		EXPECT_TRUE(part.pic.empty());
}

TEST(BreedBuilder, ADrawingComesOffTheSheetWithItsJoints) {
	const Sheet s = LayOutSheet(Oblongs(), "Test");
	Pic drawn = s.pic;
	const auto& c = s.cells[0]; // the body: a box round its joints, dots and all
	const Pt first = s.dots[0][0];
	Dab(drawn, (int)first.x - 40, (int)first.y - 30, 160, 170, {200, 40, 30});
	Dab(drawn, c[0] + 5, c[1] + c[3] - 8, 3, 3, {0, 0, 0}); // a speck
	const auto parts = CutSheet(drawn, s, false);
	for (int i = 1; i < 14; i++)
		EXPECT_TRUE(parts[i].pic.empty()) << i;
	const SheetShape& body = parts[0];
	ASSERT_FALSE(body.pic.empty());
	ASSERT_EQ((int)body.joints.size(), JointCount(0));
	// (the picture, one pixel of room round it, and no speck)
	EXPECT_EQ(body.pic.w, 162);
	EXPECT_EQ(body.pic.h, 172);
	EXPECT_NEAR(body.joints[0].x, 41 + first.x - (int)first.x, 0.01f);
	EXPECT_NEAR(body.joints[1].x - body.joints[0].x, s.zoom, 0.01f);
	EXPECT_EQ(body.pic.at(80, 80)[0], 200);
	EXPECT_EQ(body.pic.at(80, 80)[3], 255);
	EXPECT_EQ(body.pic.at(0, 0)[3], 0);
}

TEST(BreedBuilder, DotsLeftShowingAreFilledIn) {
	const Sheet s = LayOutSheet(Oblongs(), "Test");
	Pic drawn = s.pic;
	const Pt dot = s.dots[3][0];
	for (int y = -60; y <= 60; y++)
		for (int x = -60; x <= 60; x++)
			if (x * x + y * y > 9 * 9) {
				uint8_t* p = drawn.at((int)dot.x + x, (int)dot.y + y);
				p[0] = 20, p[1] = 160, p[2] = 60;
			}
	const auto parts = CutSheet(drawn, s, false);
	ASSERT_FALSE(parts[3].pic.empty());
	const Pt at = parts[3].joints[0];
	const uint8_t* middle = parts[3].pic.at((int)at.x, (int)at.y);
	EXPECT_EQ(middle[3], 255);
	EXPECT_NEAR(middle[0], 20, 12);
	EXPECT_NEAR(middle[1], 160, 12);
}

TEST(BreedBuilder, ALayerOfItsOwnWillDo) { // (the sheet hidden, and only the drawing saved)
	const Sheet s = LayOutSheet(Oblongs(), "Test");
	Pic drawn = NewPic(s.pic.w, s.pic.h);
	const Pt at = s.dots[1][0];
	for (int y = -30; y < 30; y++)
		for (int x = -30; x < 30; x++) {
			uint8_t* p = drawn.at((int)at.x + x, (int)at.y + y);
			p[0] = 90, p[1] = 90, p[2] = 200, p[3] = 255;
		}
	const auto parts = CutSheet(drawn, s, false);
	ASSERT_FALSE(parts[1].pic.empty());
	EXPECT_EQ(parts[1].pic.at(30, 30)[2], 200);
	EXPECT_TRUE(parts[0].pic.empty());
}

TEST(BreedBuilder, APlantedFootCarriesThemOn) {
	// two steps of 10: the lower foot goes back under them, then the other
	const std::vector<std::array<Pt, 2>> feet = {{Pt{0, 40}, Pt{5, 50}}, {Pt{5, 50}, Pt{-5, 45}}};
	const WalkSteps w = StepsOf(feet);
	ASSERT_EQ(w.planted.size(), 2u);
	EXPECT_EQ(w.planted[0], 1);
	EXPECT_EQ(w.planted[1], 0);
	EXPECT_FLOAT_EQ(w.step[0], 10);
	EXPECT_FLOAT_EQ(w.step[1], 5);
	EXPECT_FLOAT_EQ(w.gone, 15);
}
