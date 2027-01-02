// The Breed Builder's project files, its drawing sheet, and how far a walk
// carries a creature (openc2eimgui/BreedBuilder*.cpp): what needs no game.

#include "creatures/BreedSlots.h"
#include "openc2e/creatures/Flight.h"
#include "openc2e/openc2eimgui/BreedBuilderInternal.h"
#include "openc2e/openc2eimgui/BreedPictures.h"
#include "openc2e/openc2eimgui/BreedShelf.h"

#include <gtest/gtest.h>
#include <optional>
#include <set>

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

TEST(BreedBuilder, ProjectsKeepWhichInstalledBreedsTheyTakeFrom) {
	Project p;
	p.name = "Mixed Grendels", p.species = 1;
	const int ax = breedSlotFromName("ax");
	p.parts[1].from = ax;
	p.sources[ax] = {"Snapper", "snapper-grendel-1.0.zip"};
	Project back;
	ASSERT_TRUE(Deserialize(Serialize(p), back));
	ASSERT_EQ(back.sources.count(ax), 1u);
	EXPECT_EQ(back.sources[ax].name, "Snapper");
	EXPECT_EQ(back.sources[ax].file, "snapper-grendel-1.0.zip");
	EXPECT_EQ(Serialize(back), Serialize(p));
	// (no such breed here: said to be gone, and left as it was)
	EXPECT_TRUE(Openc2eImgui::Builder::SourceGone(back, ax));
	Openc2eImgui::Builder::SettleSources(back);
	EXPECT_EQ(back.parts[1].from, ax);
	// (one with none has no such line)
	EXPECT_EQ(Serialize(Project{}).find("taken="), std::string::npos);
}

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
	// (a slot can be called "none", which is what a part left out says)
	p.slot = breedSlotFromName("fern"), p.parts[1].from = breedSlotFromName("none");
	p.hers[2].taken = true, p.hers[2].from = breedSlotFromName("none");
	ASSERT_TRUE(Deserialize(Serialize(p), back));
	EXPECT_EQ(breedSlotName(back.slot), "fern");
	EXPECT_EQ(breedSlotName(back.parts[1].from), "none");
	EXPECT_EQ(back.parts[6].from, LEFT_OUT);
	EXPECT_EQ(breedSlotName(back.hers[2].from), "none");
}

namespace {
View Drawing(const char* file) {
	return View{file, {{1, 2}, {3, 4}}, false};
}
struct Fresh { // the open project, for a test
	Aside other;
	Fresh()
		: other(Project{}, {}) {}
};
} // namespace

TEST(BreedBuilder, FemalesFollowTheMalesButForTheirOwn) {
	Project p;
	p.parts[1].from = 3;
	p.parts[2].ages[0][0] = Drawing("baby.png"), p.parts[2].ages[4][0] = Drawing("his.png"), p.parts[2].ages[4][8] = Drawing("front.png");
	EXPECT_EQ(Serialize(p).find("female"), std::string::npos); // (nothing said of them while they are alike)
	p.hers[1].taken = true, p.hers[1].from = 7;
	p.hers[2].ages[4][0] = Drawing("hers with spaces.png");
	p.hers[2].sized = true, p.hers[2].autoSize = false, p.hers[2].percent = 12.5f;
	Project back;
	ASSERT_TRUE(Deserialize(Serialize(p), back));
	EXPECT_EQ(Serialize(back), Serialize(p));
	EXPECT_EQ(PartOf(back, 1, false).from, 3);
	EXPECT_EQ(PartOf(back, 1, true).from, 7);
	const Part his = PartOf(back, 2, false), hers = PartOf(back, 2, true);
	EXPECT_EQ(his.ages.at(4).at(0).file, "his.png");
	EXPECT_EQ(hers.ages.at(4).at(0).file, "hers with spaces.png");
	EXPECT_EQ(hers.ages.at(4).at(0).joints[1].y, 4);
	EXPECT_EQ(hers.ages.at(4).at(8).file, "front.png"); // (not drawn for her: his)
	EXPECT_EQ(hers.ages.at(0).at(0).file, "baby.png");
	EXPECT_TRUE(his.autoSize);
	EXPECT_FLOAT_EQ(hers.percent, 12.5f);
	// what only the females have, both wear
	Project only;
	only.hers[2].ages[4][0] = Drawing("hers.png");
	EXPECT_EQ(PartOf(only, 2, false).ages.at(4).at(0).file, "hers.png");
}

TEST(BreedBuilder, AChangeIsForTheSexToggled) {
	Fresh fresh;
	OwnView(2, false, 4, 0) = Drawing("both.png");
	EXPECT_EQ(PartOf(2, true).ages.at(4).at(0).file, "both.png");
	EXPECT_FALSE(SexesDiffer());
	// a joint of hers moved: his stays
	OwnView(2, true, 4, 0).joints[0].x = 9;
	EXPECT_EQ(PartOf(2, true).ages.at(4).at(0).file, "both.png");
	EXPECT_EQ(PartOf(2, true).ages.at(4).at(0).joints[0].x, 9);
	EXPECT_EQ(PartOf(2, false).ages.at(4).at(0).joints[0].x, 1);
	EXPECT_TRUE(SexesDiffer());
	DropView(2, true, 4, 0);
	EXPECT_EQ(PartOf(2, true).ages.at(4).at(0).joints[0].x, 1);
	EXPECT_FALSE(SexesDiffer());
	// drawn for the females alone, then one of them for the males: the rest stays on both
	OwnView(3, true, 4, 0) = Drawing("side.png"), OwnView(3, true, 4, 8) = Drawing("front.png");
	OwnView(3, false, 4, 0) = Drawing("his side.png");
	EXPECT_EQ(PartOf(3, false).ages.at(4).at(8).file, "front.png");
	EXPECT_EQ(PartOf(3, false).ages.at(4).at(0).file, "his side.png");
	EXPECT_EQ(PartOf(3, true).ages.at(4).at(0).file, "side.png");
	// a head for all, one of hers, another for all
	SetFrom(1, false, 3), SetFrom(1, true, 7), SetFrom(1, false, 4);
	EXPECT_EQ(PartOf(1, true).from, 7);
	SetFrom(1, true, 4), SetFrom(1, false, 5);
	EXPECT_EQ(PartOf(1, true).from, 5); // (she chose his again: she follows)
	// her drawings show whatever he is given
	SetFrom(2, false, 3), OwnView(2, true, 4, 0) = Drawing("hers.png"), SetFrom(2, true, NOT_TAKEN);
	EXPECT_EQ(PartOf(2, true).from, NOT_TAKEN);
	EXPECT_EQ(PartOf(2, false).from, 3);
	SetSize(3, true, false, 50);
	EXPECT_TRUE(PartOf(3, false).autoSize);
	SetSize(3, false, false, 50), SetSize(3, true, false, 50);
	EXPECT_FALSE(s_proj.hers[3].sized);
}

TEST(BreedBuilder, FemalesHaveTheMalesColoursOrTheirOwn) {
	using Openc2eImgui::Builder::Paint;
	Fresh fresh;
	SetPaint(0, false, Paint{{58, 90, 190}, 80});
	ASSERT_TRUE(PaintFor(0, true));
	EXPECT_EQ(PaintFor(0, true)->percent, 80);
	SetPaint(0, true, Paint()); // (blue males, and females as drawn)
	EXPECT_FALSE(PaintFor(0, true));
	EXPECT_TRUE(PaintFor(0, false));
	ClearPaint(0, true);
	EXPECT_TRUE(PaintFor(0, true));
	// (a project from before the toggle, with colours for males alone)
	s_proj.paint[MALES][1] = Paint{{1, 2, 3}, 30};
	SetPaint(1, false, Paint{{4, 5, 6}, 55});
	EXPECT_EQ(PaintFor(1, false)->percent, 55);
	EXPECT_FALSE(PaintFor(1, true));
}

TEST(BreedBuilder, PartsCanBeFromAnotherKind) {
	using namespace Openc2eImgui::Builder;
	Project p;
	p.name = "Fen Norns", p.species = 0, p.refSlot = 7;
	const int grendels = FromOf(1, 0, 0), ettins = FromOf(2, breedSlotFromName("ax"), 0);
	EXPECT_EQ(FromOf(0, 7, 0), 7); // (their own kind's: the slot, as ever)
	EXPECT_EQ(FromOf(1, LEFT_OUT, 0), LEFT_OUT);
	EXPECT_EQ(KindOf(grendels, 0), 1);
	EXPECT_EQ(KindOf(ettins, 0), 2);
	EXPECT_EQ(KindOf(7, 0), 0);
	int species = 0, slot = ettins;
	Settle(species, slot);
	EXPECT_EQ(species, 2);
	EXPECT_EQ(slot, breedSlotFromName("ax"));
	p.parts[0].from = 7, p.parts[2].from = grendels, p.parts[4].from = ettins;
	p.hers[3].taken = true, p.hers[3].from = grendels;
	p.sources[ettins] = {"Leopard", "leopard.zip"};
	Project back;
	const std::string text = Serialize(p);
	ASSERT_TRUE(Deserialize(text, back));
	EXPECT_NE(text.find("from=1/a"), std::string::npos);
	EXPECT_NE(text.find("taken=2/ax|Leopard|leopard.zip"), std::string::npos);
	EXPECT_EQ(back.parts[0].from, 7);
	EXPECT_EQ(back.parts[2].from, grendels);
	EXPECT_EQ(back.parts[4].from, ettins);
	EXPECT_EQ(back.hers[3].from, grendels);
	ASSERT_EQ(back.sources.count(ettins), 1u);
	EXPECT_EQ(Serialize(back), text);
	// (no such kind, or no such slot: to be drawn)
	ASSERT_TRUE(Deserialize("zeetures-breed-builder 1\nname=Odd\npart a from=3/a\npart b from=1/a1\n", back));
	EXPECT_EQ(back.parts[1].from, NOT_TAKEN);
	EXPECT_EQ(back.parts[0].from, NOT_TAKEN);
}

TEST(BreedBuilder, HandsAndPatternsAreKept) {
	using namespace Openc2eImgui::Builder;
	Fresh fresh;
	s_proj.name = "Fen";
	// (a project from before hands had colours of their own: as the arm)
	SetPaint(10, false, Paint{{58, 90, 190}, 80});
	ASSERT_TRUE(PaintFor(NEAR_HAND, false));
	EXPECT_EQ(*PaintFor(NEAR_HAND, false), *PaintFor(10, false));
	// (an arm given a colour leaves the hand as it was)
	ClearPaint(10, false);
	GiveColour({9, 10}, false, Paint{{1, 2, 3}, 70});
	EXPECT_TRUE(PaintFor(10, false));
	EXPECT_FALSE(PaintFor(NEAR_HAND, false));
	GiveColour({FAR_HAND, NEAR_HAND}, false, Paint{{200, 150, 120}, 90, true});
	EXPECT_TRUE(PaintFor(NEAR_HAND, true)->mouth);
	GiveColour({FAR_HAND, NEAR_HAND}, false, Paint()); // (and none is none, not the arm's)
	EXPECT_FALSE(PaintFor(NEAR_HAND, false));
	GiveColour({FAR_HAND, NEAR_HAND}, false, Paint{{200, 150, 120}, 90, true});
	Pattern spots = UsualPattern(Pattern::SPOTS);
	spots.size = 63, spots.percent = 41;
	SetPattern(0, false, spots);
	SetPattern(NEAR_HAND, true, UsualPattern(Pattern::STRIPES));
	EXPECT_EQ(*PatternFor(0, true), spots);
	EXPECT_FALSE(PatternFor(NEAR_HAND, false)); // (the females' alone)
	EXPECT_TRUE(Painted(10, true));
	Project back;
	ASSERT_TRUE(Deserialize(Serialize(s_proj), back));
	EXPECT_EQ(back.paint, s_proj.paint);
	EXPECT_EQ(back.pattern, s_proj.pattern);
	Unpaint(10, false), Unpaint(10, true);
	EXPECT_FALSE(Painted(10, false));
	EXPECT_FALSE(Painted(10, true));
}

TEST(BreedBuilder, APatternChangesOnlyWhatItIsOn) {
	using namespace Openc2eImgui::Builder;
	const std::array<uint8_t, 3> teal = {64, 160, 150};
	const Pic plain = PatternSample(teal, Pattern());
	for (int kind = Pattern::STARS; kind <= Pattern::STRIPES; kind++) {
		const Pic one = PatternSample(teal, UsualPattern(kind));
		ASSERT_EQ(one.px.size(), plain.px.size());
		int changed = 0, solid = 0, shape = 0;
		for (size_t i = 0; i < one.px.size(); i += 4) {
			solid += plain.px[i + 3] > 0;
			shape += plain.px[i + 3] != one.px[i + 3];
			changed += !std::equal(&one.px[i], &one.px[i] + 3, &plain.px[i]);
		}
		EXPECT_EQ(shape, 0) << PATTERNS[kind];
		EXPECT_GT(changed, solid / 40) << PATTERNS[kind];
		EXPECT_LT(changed, solid * 7 / 10) << PATTERNS[kind];
		EXPECT_EQ(one.px, PatternSample(teal, UsualPattern(kind)).px); // (the same each time)
	}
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

TEST(BreedBuilder, AFrontAndABackHaveSheetsOfTheirOwn) {
	// facing right, the near side is their right: your left once they face you
	EXPECT_EQ(SheetPartName(PartIndex('b'), 8), PARTS[PartIndex('b')].name);
	for (int i = 0; i < 14; i++) {
		const std::string name = PARTS[i].name;
		EXPECT_EQ(SheetPartName(i, 0), name);
		if (name.find(", near") != std::string::npos) {
			EXPECT_NE(SheetPartName(i, 8).find(", your left"), std::string::npos) << name;
			EXPECT_NE(SheetPartName(i, 9).find(", your right"), std::string::npos) << name;
		}
	}
	// each is known from the others, and a drawing on it comes off as from the side
	const Sheet side = LayOutSheet(Oblongs(), "Test"), front = LayOutSheet(Oblongs(), "Test, from the front", 8, side.zoom), back = LayOutSheet(Oblongs(), "Test, from the back", 9, side.zoom);
	EXPECT_EQ(front.zoom, side.zoom);
	EXPECT_EQ(LayOutSheet(Oblongs(), "Test", 8, 2).zoom, 2);
	Pic drawn = front.pic;
	const Pt at = front.dots[1][0];
	Dab(drawn, (int)at.x - 50, (int)at.y - 50, 100, 100, {200, 40, 30});
	EXPECT_GT(SheetLikeness(drawn, front), SheetLikeness(drawn, side));
	EXPECT_GT(SheetLikeness(drawn, front), SheetLikeness(drawn, back));
	const auto parts = CutSheet(drawn, front, false);
	EXPECT_FALSE(parts[1].pic.empty());
	EXPECT_TRUE(parts[0].pic.empty());
}

TEST(BreedBuilder, ASheetSaysWhosePicturesAreOnIt) {
	Pic plain = LayOutSheet(Oblongs(), "Test").pic;
	SheetMark got;
	EXPECT_FALSE(ReadMark(plain, got));
	EXPECT_FALSE(ReadMark(NewPic(plain.w, plain.h), got));
	for (int slot : {0, 25, 26, 701, 702, 16383, 475253})
		for (int species = 0; species < 4; species++)
			for (int view : SHEET_VIEWS)
				for (bool female : {false, true}) {
					const SheetMark m{species, slot, view, female};
					WriteMark(plain, m);
					ASSERT_TRUE(ReadMark(plain, got)) << slot;
					EXPECT_TRUE(got == m) << slot << " " << species << " " << view;
				}
}

TEST(BreedBuilder, PicturesOnASheetComeBackAsTheyWere) {
	// (every colour there is, those of the sheet itself too: none is taken for paper)
	auto shapes = Oblongs();
	for (int i = 0; i < 14; i++)
		for (int y = 0; y < shapes[i].pic.h; y++)
			for (int x = 0; x < shapes[i].pic.w; x++) {
				uint8_t* p = shapes[i].pic.at(x, y);
				const std::array<uint8_t, 3> c = (x + y) % 4 == 0 ? std::array<uint8_t, 3>{212, 214, 220} : (x + y) % 4 == 1 ? std::array<uint8_t, 3>{150, 154, 164} : std::array<uint8_t, 3>{(uint8_t)(x * 9), (uint8_t)(y * 9), 40};
				std::copy(c.begin(), c.end(), p);
			}
	Sheet s = LayOutSheet(shapes, "Test", 0, 0, true);
	const Pic filled = FillSheet(s, shapes);
	for (auto& part : CutSheet(s.pic, s, false, &filled)) // (all painted out)
		EXPECT_TRUE(part.pic.empty());
	Pic wiped = filled; // (all of it, the dots too, with the paper's colour)
	for (auto& c : s.cells)
		Dab(wiped, c[0], c[1] + 40, c[2], c[3] - 40, {214, 216, 222});
	for (auto& part : CutSheet(wiped, s, false, &filled))
		EXPECT_TRUE(part.pic.empty());
	Pic drawn = filled;
	const auto& c = s.cells[2]; // one painted out
	Dab(drawn, c[0], c[1] + 40, c[2], c[3] - 40, {214, 216, 222});
	const auto parts = CutSheet(drawn, s, false, &filled);
	for (int i = 0; i < 14; i++) {
		if (i == 2) {
			EXPECT_TRUE(parts[i].pic.empty());
			continue;
		}
		ASSERT_FALSE(parts[i].pic.empty()) << i;
		const int left = (int)std::lround(parts[i].joints[0].x - (shapes[i].joints[0].x + 0.5f) * s.zoom), top = (int)std::lround(parts[i].joints[0].y - (shapes[i].joints[0].y + 0.5f) * s.zoom);
		int wrong = 0;
		for (int y = 0; y < shapes[i].pic.h; y++)
			for (int x = 0; x < shapes[i].pic.w; x++) {
				const uint8_t *was = shapes[i].pic.at(x, y), *now = parts[i].pic.at(left + x * s.zoom + s.zoom / 2, top + y * s.zoom + s.zoom / 2);
				wrong += now[3] != 255 || !std::equal(was, was + 3, now);
			}
		EXPECT_EQ(wrong, 0) << i;
	}
}

TEST(BreedBuilder, ASpriteSheetHasThePicturesAsTheyAre) {
	auto block = [](int w, int h, uint8_t red) {
		Pic p = NewPic(w, h);
		for (int i = 0; i < w * h; i++)
			p.px[i * 4] = red, p.px[i * 4 + 3] = 255;
		return p;
	};
	const SpriteBlock b{{"One", "None", "Two, near"}, {"Side", "Back"}, {block(5, 4, 200), Pic(), block(3, 2, 90), Pic(), Pic(), block(7, 6, 40)}};
	// alone: see-through but for them, the column with nothing in it left out
	const Pic plain = LayOutSprites("Test", {b}, 2, false);
	EXPECT_EQ(plain.w, (5 + 7) * 2 + 4);
	EXPECT_EQ(plain.h, (4 + 6) * 2 + 4);
	size_t solid = 0;
	for (size_t i = 3; i < plain.px.size(); i += 4)
		solid += plain.px[i] == 255;
	EXPECT_EQ(solid, size_t(4 * (5 * 4 + 3 * 2 + 7 * 6)));
	EXPECT_EQ(plain.at(0, 0)[0], 200);
	// with their names, on paper
	const Pic page = LayOutSprites("Test", {b, SpriteBlock{{"Empty"}, {"Side"}, {Pic()}}}, 4, true);
	EXPECT_GT(page.w, plain.w * 2);
	for (size_t i = 3; i < page.px.size(); i += 4)
		ASSERT_EQ(page.px[i], 255);
	EXPECT_TRUE(LayOutSprites("Test", {SpriteBlock{{"Empty"}, {"Side"}, {Pic()}}}, 1, true).empty());
}

// a sheet of a body and a tail, the tail still to draw
static Pic SpritePage(SpriteSheetInfo& info, int zoom, Pic& body) {
	body = NewPic(20, 16);
	for (int y = 0; y < 16; y++)
		for (int x = 2; x < 18; x++)
			if (x < 8 || x > 11 || y < 5 || y > 9) { // (a hole in it)
				uint8_t* c = body.at(x, y);
				c[0] = (uint8_t)(100 + x * 8), c[1] = (uint8_t)(y * 9), c[2] = 40, c[3] = 255;
			}
	Pic tail = NewPic(12, 6);
	for (size_t i = 0; i < tail.px.size(); i += 4)
		tail.px[i + 1] = 200, tail.px[i + 3] = 255;
	SpriteBlock b{{"Body", "Tail root"}, {"Side"}, {body, tail}, {{0, 1, false, {{4, 3}, {5, 12}, {14, 12}, {6, 5}, {13, 5}, {17.5f, 8}}}, {6, 1, true, {{11, 3}, {-1.5f, 2}}}}};
	info.species = 2, info.slot = 731, info.age = 1, info.female = true;
	return LayOutSprites("Test", {b}, zoom, true, &info);
}

TEST(BreedBuilder, ASpriteSheetComesBackToThePixel) {
	for (int zoom : {1, 2, 4}) {
		SpriteSheetInfo info, got;
		Pic body, page;
		const Pic sheet = SpritePage(info, zoom, body);
		bool resized = true;
		ASSERT_TRUE(ReadSpriteStrip(sheet, got, page, resized)) << zoom;
		EXPECT_FALSE(resized);
		EXPECT_EQ(got.zoom, zoom);
		EXPECT_EQ(got.species, 2);
		EXPECT_EQ(got.slot, 731);
		EXPECT_TRUE(got.female);
		ASSERT_EQ(got.places.size(), 2u);
		EXPECT_EQ(got.age, 1);
		EXPECT_TRUE(got.places[1].guide);
		// (the grey is a guide, not a drawing)
		EXPECT_TRUE(CutSprite(page, got.places[1], zoom, false).pic.empty());
		const SpriteCut cut = CutSprite(page, got.places[0], zoom, false);
		EXPECT_EQ(cut.zoom, 1);
		ASSERT_EQ(cut.joints.size(), 6u);
		EXPECT_FLOAT_EQ(cut.joints[5].x - cut.ox, 17.5f);
		EXPECT_FLOAT_EQ(cut.joints[5].y - cut.oy, 8);
		for (int y = 0; y < body.h; y++)
			for (int x = 0; x < body.w; x++) {
				const uint8_t* was = body.at(x, y);
				const int cx = x + cut.ox, cy = y + cut.oy;
				const bool in = cx >= 0 && cy >= 0 && cx < cut.pic.w && cy < cut.pic.h;
				ASSERT_EQ(in && cut.pic.at(cx, cy)[3] != 0, was[3] != 0) << x << "," << y;
				if (was[3])
					ASSERT_TRUE(std::equal(was, was + 4, cut.pic.at(cx, cy))) << x << "," << y;
			}
	}
}

TEST(BreedBuilder, ASpriteSheetKeepsEveryBendOfAFoot) {
	SpriteBlock b;
	const int keys[] = {0, 1, 2, 3, 8, 9};
	for (int part : {12, 11}) {
		b.down.push_back(part == 12 ? "Foot, near" : "Foot, far");
		for (int key : keys) {
			Pic p = NewPic(10 + key, 6 + part % 5);
			for (size_t i = 0; i < p.px.size(); i += 4)
				p.px[i] = (uint8_t)(20 * key + part), p.px[i + 3] = 255;
			b.pics.push_back(p);
			b.places.push_back({part, key, false, {{3, 1}, {(float)key, 5}}});
		}
	}
	for (int key : keys)
		b.across.push_back(std::to_string(key));
	SpriteSheetInfo info, got;
	Pic page;
	bool resized = true;
	ASSERT_TRUE(ReadSpriteStrip(LayOutSprites("Test", {b}, 4, true, &info), got, page, resized));
	ASSERT_EQ(got.places.size(), 12u);
	for (size_t i = 0; i < 12; i++) {
		EXPECT_EQ(got.places[i].part, b.places[i].part);
		EXPECT_EQ(got.places[i].key, b.places[i].key);
		const SpriteCut cut = CutSprite(page, got.places[i], 4, false);
		ASSERT_FALSE(cut.pic.empty());
		EXPECT_EQ(cut.pic.at(cut.pic.w / 2, cut.pic.h / 2)[0], 20 * b.places[i].key + b.places[i].part);
	}
}

TEST(BreedBuilder, ASpriteSheetCanBePaintedOnAndScaled) {
	SpriteSheetInfo info, got;
	Pic body, page;
	Pic sheet = SpritePage(info, 4, body);
	const SpritePlace tail = info.places[1];
	// a brush over the grey, not in whole pixels of the game's, some grey left round it
	for (int y = tail.oy + 5; y < tail.oy + 18; y++)
		for (int x = tail.ox + 7; x < tail.ox + 42; x++) {
			uint8_t* c = sheet.at(x, y);
			c[0] = 20, c[1] = 30, c[2] = 150;
		}
	bool resized = true;
	ASSERT_TRUE(ReadSpriteStrip(sheet, got, page, resized));
	SpriteCut cut = CutSprite(page, got.places[1], 4, resized);
	ASSERT_FALSE(cut.pic.empty());
	EXPECT_EQ(cut.zoom, 4);
	size_t solid = 0;
	for (size_t i = 3; i < cut.pic.px.size(); i += 4)
		solid += cut.pic.px[i] >= 128;
	EXPECT_EQ(solid, 13u * 35u);
	EXPECT_NEAR(cut.joints[1].x, cut.ox + (-1.5f + 0.5f) * 4 - 0.5f, 0.01f); // (off its picture, and kept)
	// scaled in a paint program, up and down
	for (float k : {2.0f, 1.37f, 0.8f}) {
		SpriteSheetInfo again;
		ASSERT_TRUE(ReadSpriteStrip(ScalePic(sheet, k), again, page, resized)) << k;
		EXPECT_TRUE(resized);
		EXPECT_EQ(page.w, sheet.w);
		EXPECT_EQ(page.h, sheet.h);
		cut = CutSprite(page, again.places[1], 4, true);
		ASSERT_FALSE(cut.pic.empty()) << k;
		EXPECT_EQ(cut.pic.at(cut.ox + 24, cut.oy + 11)[2], 150);
	}
	// white shut in by a drawing is part of it, not paper, though the sheet be blurred
	for (int y = tail.oy + 9; y < tail.oy + 15; y++)
		for (int x = tail.ox + 18; x < tail.ox + 30; x++)
			sheet.at(x, y)[0] = 238, sheet.at(x, y)[1] = 238, sheet.at(x, y)[2] = 236;
	for (float k : {1.0f, 1.5f}) {
		SpriteSheetInfo again;
		ASSERT_TRUE(ReadSpriteStrip(ScalePic(sheet, k), again, page, resized)) << k;
		cut = CutSprite(page, again.places[1], 4, resized);
		EXPECT_GT(cut.pic.at(cut.ox + 24, cut.oy + 12)[3], 250) << k;
		EXPECT_GT(cut.pic.at(cut.ox + 24, cut.oy + 12)[0], 230) << k;
	}
	// not one of these, or spoiled
	EXPECT_FALSE(ReadSpriteStrip(LayOutSheet(Oblongs(), "Test").pic, got, page, resized));
	for (int x = 0; x < sheet.w; x++)
		for (int y = sheet.h - 60; y < sheet.h; y++)
			sheet.at(x, y)[0] = sheet.at(x, y)[1] = sheet.at(x, y)[2] = (uint8_t)(x * 7 + y * 3);
	EXPECT_FALSE(ReadSpriteStrip(sheet, got, page, resized));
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

// ---- the body with its wings open (Part::flight) ----

namespace {
// that drawing (key: FLYING + the lean, or a usual one), or none
const View* Open(const Part& pt, int age, int key) {
	const auto& ages = key >= FLYING ? pt.flight : pt.ages;
	const auto a = ages.find(age);
	return a != ages.end() && a->second.count(key) ? &a->second.at(key) : nullptr;
}
// ... of the open project's body, now
std::optional<View> Now(bool female, int age, int key) {
	const Part pt = PartOf(0, female);
	const View* v = Open(pt, age, key);
	return v ? std::optional<View>(*v) : std::nullopt;
}
} // namespace

TEST(BreedBuilder, PicturesWithTheWingsOpenAreKeptApart) {
	Project p;
	p.traits.flight = Flight::BODY_WINGS;
	p.parts[0].ages[4][0] = Drawing("shut.png");
	const std::string without = Serialize(p);
	EXPECT_EQ(without.find("flightview"), std::string::npos); // (a project without any says nothing of them)
	p.parts[0].flight[4][FLYING] = Drawing("open.png"), p.parts[0].flight[4][FLYING + 4] = Drawing("open left.png");
	p.hers[0].flight[4][FLYING] = Drawing("hers.png");
	for (auto* views : {&p.parts[0].ages[4], &p.parts[0].flight[4], &p.hers[0].flight[4]})
		for (auto& [key, v] : *views)
			v.joints.resize(JointCount(0));
	const std::string text = Serialize(p);
	EXPECT_NE(text.find("\nflightview b 4 0 cut=0 joints="), std::string::npos);
	EXPECT_NE(text.find("\nflightview b 4 4 cut=0 joints="), std::string::npos);
	EXPECT_NE(text.find("\nflightview b 4 0 sex=female cut=0 joints="), std::string::npos);
	Project back;
	ASSERT_TRUE(Deserialize(text, back));
	EXPECT_EQ(Serialize(back), text);
	// (nothing that asks what is drawn counts them)
	EXPECT_EQ(back.parts[0].ages.size(), 1u);
	EXPECT_EQ(back.parts[0].ages.at(4).size(), 1u);
	EXPECT_FALSE(back.hers[0].drawn());
	const Part his = PartOf(back, 0, false), hers = PartOf(back, 0, true);
	ASSERT_TRUE(Open(his, 4, FLYING) && Open(hers, 4, FLYING) && Open(hers, 4, FLYING + 4));
	EXPECT_EQ(Open(his, 4, FLYING)->file, "open.png");
	EXPECT_EQ(Open(hers, 4, FLYING)->file, "hers.png");
	EXPECT_EQ(Open(hers, 4, FLYING + 4)->file, "open left.png");
	EXPECT_EQ(Open(hers, 4, 0)->file, "shut.png");
	// written by hand, some of it nonsense: only the body has them
	ASSERT_TRUE(Deserialize("zeetures-breed-builder 1\nname=Hand\nflightview a 4 0 cut=0 joints=1,2 file=x.png\nflightview b 9 0 cut=0 joints=1,2 file=x.png\nflightview b 4 10 cut=0 joints=1,2 file=x.png\nflightview\nflightview b\nflightview b 0 8 cut=1 joints=1,2;3,4;5,6;7,8;9,10;11,12 file=ok.png\n", back));
	EXPECT_TRUE(back.parts[1].flight.empty());
	ASSERT_EQ(back.parts[0].flight.size(), 1u);
	ASSERT_TRUE(Open(back.parts[0], 0, FLYING + 8));
	EXPECT_EQ(Open(back.parts[0], 0, FLYING + 8)->joints.size(), 6u);
}

TEST(BreedBuilder, AChangeToTheOpenWingsLeavesTheBodyAlone) {
	Fresh fresh;
	s_proj.parts[0].ages[4][0] = Drawing("shut.png");
	OwnView(0, false, 4, FLYING) = Drawing("open.png");
	EXPECT_EQ(s_proj.parts[0].ages.at(4).size(), 1u);
	EXPECT_EQ(Now(true, 4, FLYING)->file, "open.png"); // (hers too, until she has her own)
	OwnView(0, true, 4, FLYING).file = "hers.png";
	EXPECT_EQ(Now(false, 4, FLYING)->file, "open.png");
	EXPECT_EQ(Now(true, 4, FLYING)->file, "hers.png");
	EXPECT_TRUE(s_proj.hers[0].ages.empty());
	DropView(0, true, 4, FLYING);
	EXPECT_EQ(Now(true, 4, FLYING)->file, "open.png");
	DropView(0, false, 4, FLYING);
	EXPECT_FALSE(FlightDrawn());
	EXPECT_EQ(Now(false, 4, 0)->file, "shut.png");
	EXPECT_TRUE(TraitsForGame().flightPictures.empty());
}

TEST(BreedBuilder, AJointCanBeOffTheDrawing) { // (a neck past the edge of a body whose wings reach back)
	Project back;
	ASSERT_TRUE(Deserialize("zeetures-breed-builder 1\nname=Hand\nflightview b 4 4 cut=0 joints=-2.7,43.4;0,0;-1,5;5,-1;4,-0.5;-1,-1 file=x.png\n", back));
	const std::vector<Pt> read = Open(back.parts[0], 4, FLYING + 4)->joints;
	ASSERT_EQ(read.size(), 6u);
	for (int k = 0; k < 5; k++)
		EXPECT_TRUE(read[k].set()) << k;
	EXPECT_FALSE(read[5].set()); // (not placed yet)
	EXPECT_FALSE(Pt{}.set());

	// its picture is widened, so that the game's joints, with no minus sign,
	// are on the same spots
	Pic p = NewPic(8, 12);
	Dab(p, 3, 5, 1, 1, {200, 10, 20});
	std::vector<Pt> joints = {{-2.7f, 4}, {3, 5}, {10, -1.2f}};
	const Pic wide = RoomForJoints(p, joints);
	EXPECT_EQ(wide.w, 12);
	EXPECT_EQ(wide.h, 16);
	EXPECT_NEAR(joints[0].x, 0.3f, 0.001f);
	EXPECT_NEAR(joints[2].y, 0.8f, 0.001f);
	EXPECT_EQ(joints[1].x, 6);
	EXPECT_EQ(joints[1].y, 7);
	EXPECT_EQ(wide.at(6, 7)[0], 200);
	// (and left as it is when there is no need)
	joints = {{0, 0}, {20, 3}};
	const Pic same = RoomForJoints(p, joints);
	EXPECT_EQ(same.w, 8);
	EXPECT_EQ(same.px, p.px);
	EXPECT_EQ(joints[1].x, 20);
}

TEST(BreedBuilder, PositionsOfTheWingsAreKeptWithTheProject) {
	Project p;
	p.traits.flight = Flight::BODY_WINGS, p.traits.wingBeat = 2;
	for (int position : {0, 1, 3}) {
		View& v = p.parts[0].flight[4][FLYING + 10 * position + 4] = Drawing(("open" + std::to_string(position) + ".png").c_str());
		v.joints.resize(JointCount(0));
	}
	const std::string text = Serialize(p);
	EXPECT_NE(text.find("\nflightview b 4 4 cut=0 "), std::string::npos); // (the first says nothing of it)
	EXPECT_NE(text.find("\nflightview b 4 4 wings=2 cut=0 "), std::string::npos);
	EXPECT_NE(text.find("\nflightview b 4 4 wings=4 cut=0 "), std::string::npos);
	EXPECT_NE(text.find("\ntrait wing-beat=bee\n"), std::string::npos);
	Project back;
	ASSERT_TRUE(Deserialize(text, back));
	EXPECT_EQ(Serialize(back), text);
	EXPECT_EQ(back.traits.wingBeat, 2);
	EXPECT_EQ(Open(back.parts[0], 4, FLYING + 34)->file, "open3.png");
	EXPECT_EQ(ViewOf(FLYING + 34), 4);
	EXPECT_EQ(ViewOf(7), 7);
	// (no such position)
	ASSERT_TRUE(Deserialize("zeetures-breed-builder 1\nname=Hand\nflightview b 4 0 wings=5 cut=0 joints=1,2 file=x.png\nflightview b 4 0 wings=0 cut=0 joints=1,2 file=x.png\nflightview b 4 0 wings=x cut=0 joints=1,2 file=x.png\n", back));
	EXPECT_TRUE(back.parts[0].flight.empty());
}

TEST(BreedShelf, SortsEachWay) {
	using namespace Openc2eImgui::BreedShelf;
	const std::vector<Entry> all = {{"Evo 10", 0, 7, true, 50}, {"evo 2", 2, 0, false, 10}, {"Moss Ettins", 2, 7, false, 30}, {"Snappers", 1, 3, true, 20}};
	auto order = [&](By by, bool backwards) {
		auto v = all;
		std::stable_sort(v.begin(), v.end(), [&](auto& a, auto& b) { return Before(a, b, by, backwards); });
		std::string s;
		for (auto& e : v)
			s += e.name.substr(0, 1) + (e.name.back() == '0' ? "10 " : " ");
		return s;
	};
	EXPECT_EQ(order(CHANGED, false), "e S M E10 ");
	EXPECT_EQ(order(CHANGED, true), "E10 M S e ");
	EXPECT_EQ(order(NAME, false), "e E10 M S ");
	EXPECT_EQ(order(NAME, true), "S M E10 e ");
	EXPECT_EQ(order(KIND, false), "E10 S e M "); // (alike: the newest first)
	EXPECT_EQ(order(KIND, true), "e M S E10 "); // (... either way)
	EXPECT_EQ(order(PROGRESS, false), "M E10 S e ");
	EXPECT_EQ(order(IN_GAME, false), "S E10 e M ");
	EXPECT_TRUE(ArrowUp(NAME, false) && !ArrowUp(NAME, true));
	EXPECT_TRUE(!ArrowUp(CHANGED, false) && ArrowUp(CHANGED, true));
}

TEST(BreedShelf, KeepsThePlayersChoice) {
	using namespace Openc2eImgui::BreedShelf;
	using Kept = Openc2eImgui::BreedShelf::Choice;
	for (int v = 0; v < VIEWS; v++)
		for (int b = 0; b < WAYS; b++)
			for (bool back : {false, true}) {
				const Kept c{(Openc2eImgui::BreedShelf::View)v, (By)b, back};
				EXPECT_TRUE(Read(Write(c)) == c);
			}
	EXPECT_TRUE(Read("") == Kept{});
	EXPECT_TRUE(Read("enormous sideways") == Kept{});
}

// A breed's pictures saved as PNGs: every one of a part's has a name of its
// own, and a breed's name is safe as a folder's (Caitlin, 2026-12-27)
TEST(BreedPictures, NamesAreCleanAndDifferent) {
	EXPECT_EQ(BreedPictures::pictureName('b', 0), "body-right-1.png");
	EXPECT_EQ(BreedPictures::pictureName('c', 7), "thigh-far-left-4.png");
	EXPECT_EQ(BreedPictures::pictureName('n', 9), "tail-tip-back.png");
	EXPECT_EQ(BreedPictures::pictureName('b', 12), "body-extra-3.png");
	EXPECT_EQ(BreedPictures::pictureName('a', 8), "head-neutral-open-front.png");
	EXPECT_EQ(BreedPictures::pictureName('a', 35), "head-happy-shut-left-2.png");
	EXPECT_EQ(BreedPictures::pictureName('a', 119), "head-tired-shut-back.png");
	std::set<std::string> names;
	for (int i = 0; i < 130; i++)
		EXPECT_TRUE(names.insert(BreedPictures::pictureName('a', i)).second) << i;
	EXPECT_EQ(BreedPictures::folderName("Norn breed k"), "Norn breed k pictures");
	EXPECT_EQ(BreedPictures::folderName("Red/Blue: \"New\"?"), "Red-Blue- -New-- pictures");
	EXPECT_EQ(BreedPictures::folderName(" ..Dots.. "), "Dots pictures");
	EXPECT_EQ(BreedPictures::folderName("..."), "Breed pictures");
}
