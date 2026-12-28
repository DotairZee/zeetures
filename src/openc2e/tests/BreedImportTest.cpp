// Breed packs and the pictures of breeds that change: a stray file or two
// from another slot is not taken for a second breed (BreedImportRules.h),
// and pictures cached by name are read again once breed files change, so
// a breed put in a slot another breed left shows its own (BreedSlots.h,
// imageManager). Both from a player's report, 2026-12-18.

#include "common/Image.h"
#include "common/creaturesImage.h"
#include "creatures/BreedSlots.h"
#include "imageManager.h"
#include "openc2eimgui/BreedImportRules.h"
#include "openc2eimgui/Breeds.h"

#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <vector>

using Openc2eImgui::PackSlotGroup;
using Openc2eImgui::StrayBreedGroups;

namespace {
// a whole breed: every part, pictures and body data
PackSlotGroup wholeBreed(int files) {
	PackSlotGroup g;
	g.files = files;
	g.bodyData = files / 2;
	for (char c = 'a'; c <= 'n'; c++)
		g.parts.insert(c);
	g.usedByGenome = true;
	return g;
}
PackSlotGroup pictures(int files, const std::string& parts) {
	PackSlotGroup g;
	g.files = files;
	for (char c : parts)
		g.parts.insert(c);
	return g;
}
} // namespace

TEST(BreedImport, DuckNornsStrayArmIsNotABreed) {
	// e76d-C2-DuckNorns.zip: 223 files in the ettin set's slot r, and one
	// female old-age arm in the grendel set's slot e
	auto stray = StrayBreedGroups({wholeBreed(223), pictures(1, "i")});
	EXPECT_FALSE(stray[0]);
	EXPECT_TRUE(stray[1]);
	// (in either order)
	stray = StrayBreedGroups({pictures(1, "i"), wholeBreed(223)});
	EXPECT_TRUE(stray[0]);
	EXPECT_FALSE(stray[1]);
}

TEST(BreedImport, OneBreedIsNeverStray) {
	EXPECT_FALSE(StrayBreedGroups({pictures(1, "i")})[0]);
	EXPECT_FALSE(StrayBreedGroups({wholeBreed(280)})[0]);
}

TEST(BreedImport, TwoWholeBreedsStay) {
	auto stray = StrayBreedGroups({wholeBreed(280), wholeBreed(224)});
	EXPECT_FALSE(stray[0]);
	EXPECT_FALSE(stray[1]);
	// a small second breed with body data of its own (one age only) stays too
	auto small = wholeBreed(20);
	small.usedByGenome = false;
	stray = StrayBreedGroups({wholeBreed(280), small});
	EXPECT_FALSE(stray[1]);
}

TEST(BreedImport, AGroupAGenomeUsesStays) {
	// the pack's genome wears it: a breed, however small
	auto g = pictures(2, "a");
	g.usedByGenome = true;
	EXPECT_FALSE(StrayBreedGroups({wholeBreed(223), g})[1]);
}

TEST(BreedImport, BodyDataMakesItMoreThanStray) {
	auto g = pictures(2, "i");
	g.bodyData = 1;
	EXPECT_FALSE(StrayBreedGroups({wholeBreed(223), g})[1]);
}

TEST(BreedImport, ManyPartsOrManyFilesAreNotStray) {
	// three body regions (head, body, arms)
	EXPECT_FALSE(StrayBreedGroups({wholeBreed(223), pictures(3, "abi")})[1]);
	// more than a tenth of the breed's files
	EXPECT_FALSE(StrayBreedGroups({wholeBreed(100), pictures(11, "ij")})[1]);
	EXPECT_TRUE(StrayBreedGroups({wholeBreed(100), pictures(10, "ij")})[1]);
	// two regions are still a part or two
	EXPECT_TRUE(StrayBreedGroups({wholeBreed(223), pictures(2, "im")})[1]);
}

TEST(BreedImport, ALaterVersionIsKnownByNameAndAuthor) {
	using Openc2eImgui::SameZeeturesBreed;
	EXPECT_TRUE(SameZeeturesBreed("Fern Ettin", "Ann", " fern ettin ", "ANN", false));
	EXPECT_TRUE(SameZeeturesBreed("Fern Ettin", "", "Fern Ettin", "", false));
	EXPECT_FALSE(SameZeeturesBreed("Fern Ettin", "Ann", "Fern Ettin", "Bo", true)); // (another player's)
	EXPECT_FALSE(SameZeeturesBreed("Fern Ettin", "Ann", "Reed Ettin", "Ann", true));
	EXPECT_FALSE(SameZeeturesBreed("", "Ann", "", "Ann", true));
	// one of them names no author: only with a picture in common
	EXPECT_TRUE(SameZeeturesBreed("Fern Ettin", "Ann", "Fern Ettin", "", true));
	EXPECT_FALSE(SameZeeturesBreed("Fern Ettin", "Ann", "Fern Ettin", "", false));
}

TEST(BreedImport, VersionsInOrder) {
	using Openc2eImgui::EarlierVersion;
	EXPECT_TRUE(EarlierVersion("1.0", "1.1"));
	EXPECT_TRUE(EarlierVersion("1.9", "1.10"));
	EXPECT_TRUE(EarlierVersion("1", "1.0.1"));
	EXPECT_TRUE(EarlierVersion("v1.2", "Version 2"));
	EXPECT_FALSE(EarlierVersion("1.0", "1"));
	EXPECT_FALSE(EarlierVersion("1", "1.0"));
	EXPECT_FALSE(EarlierVersion("2.0", "1.9"));
	EXPECT_FALSE(EarlierVersion("", ""));
}

TEST(BreedImport, BodyPartFileStems) {
	EXPECT_TRUE(isBreedFileStem("a04k"));
	EXPECT_TRUE(isBreedFileStem("I55E"));
	EXPECT_TRUE(isBreedFileStem("b25bq"));
	EXPECT_TRUE(isBreedFileStem("q73aaa"));
	EXPECT_FALSE(isBreedFileStem("a08k")); // (seven life stages, 0-6)
	EXPECT_FALSE(isBreedFileStem("r04k"));
	EXPECT_FALSE(isBreedFileStem("syst"));
	EXPECT_FALSE(isBreedFileStem("eggs"));
	EXPECT_FALSE(isBreedFileStem("a04"));
	EXPECT_FALSE(isBreedFileStem("a04kaaaa")); // (up to four letters: BreedSlotsTest)
}

TEST(BreedImport, ChangesAreSeenOnceByEachCache) {
	unsigned a = 0, b = 0;
	breedFilesChangedSince(a); // (catch up with any change before)
	breedFilesChangedSince(b);
	EXPECT_FALSE(breedFilesChangedSince(a));
	breedFilesChanged();
	EXPECT_TRUE(breedFilesChangedSince(a));
	EXPECT_FALSE(breedFilesChangedSince(a));
	EXPECT_TRUE(breedFilesChangedSince(b));
}

namespace {
std::shared_ptr<creaturesImage> picture(const std::string& name, uint16_t colour) {
	Image im;
	im.width = 8;
	im.height = 8;
	im.format = if_rgb565;
	im.data = shared_array<uint8_t>(8 * 8 * 2);
	for (int i = 0; i < 64; i++)
		std::memcpy(im.data.data() + i * 2, &colour, 2);
	auto img = std::make_shared<creaturesImage>(name);
	img->images.push_back(im);
	return img;
}
} // namespace

TEST(BreedImport, ScaledPictureIsTheSourcesOwn) {
	// two pictures of one name (a breed's arm, and the arm of the breed put
	// in its slot after it was removed): each scaled from itself, never
	// from the other while the old one lives on in a creature
	imageManager gallery;
	auto oldArm = picture("i55e", 0xF800), newArm = picture("i55e", 0x07E0);
	auto oldScaled = gallery.scaled(oldArm, 0.5f);
	auto newScaled = gallery.scaled(newArm, 0.5f);
	ASSERT_TRUE(oldScaled && newScaled);
	EXPECT_NE(oldScaled, newScaled);
	uint16_t was, now;
	std::memcpy(&was, oldScaled->images[0].data.data(), 2);
	std::memcpy(&now, newScaled->images[0].data.data(), 2);
	EXPECT_NE(was, now);
	// the same source and size: the cached one
	EXPECT_EQ(gallery.scaled(oldArm, 0.5f), oldScaled);
}

TEST(BreedImport, BreedsMadeInZeeturesTakeTurns) {
	using Turns = std::vector<std::vector<std::string>>;
	EXPECT_EQ(Openc2eImgui::BreedImportTurns({}), Turns{});
	// a breed in two zips stays one import
	EXPECT_EQ(Openc2eImgui::BreedImportTurns({{"sprites.zip", false}, {"genomes.zip", false}}), (Turns{{"sprites.zip", "genomes.zip"}}));
	EXPECT_EQ(Openc2eImgui::BreedImportTurns({{"mine.zip", true}, {"yours.zip", true}}), (Turns{{"mine.zip"}, {"yours.zip"}}));
	EXPECT_EQ(Openc2eImgui::BreedImportTurns({{"sprites.zip", false}, {"mine.zip", true}, {"genomes.zip", false}}), (Turns{{"sprites.zip", "genomes.zip"}, {"mine.zip"}}));
}

TEST(BreedImport, JointsAloneAreNotABreed) {
	// 8cb3 Wizard Norns: 112 pictures and their joints in the geat set's slot
	// x, and copies of joints under two other letters
	PackSlotGroup joints;
	joints.files = joints.bodyData = 42;
	EXPECT_EQ(StrayBreedGroups({wholeBreed(223), joints}), (std::vector<bool>{false, true}));
	joints.usedByGenome = true;
	EXPECT_EQ(StrayBreedGroups({joints, wholeBreed(223)}), (std::vector<bool>{true, false}));
	// (a pack of joints alone, for a breed one has: left as it was)
	EXPECT_FALSE(StrayBreedGroups({joints})[0]);
}

TEST(BreedImport, MisfiledPartGoesWhereItIsMissing) {
	using Openc2eImgui::BreedPartFile;
	using Openc2eImgui::MisfiledPartFits;
	std::set<BreedPartFile> breed;
	for (char c = 'a'; c <= 'n'; c++)
		for (int stage : {0, 5})
			for (bool bodyData : {false, true})
				breed.insert({c, false, stage, bodyData});
	// 00c6 Findhao Grendels: "j15m.s16", their old male's forearm
	const BreedPartFile forearm{'j', false, 5, false}, itsJoints{'j', false, 5, true};
	EXPECT_FALSE(MisfiledPartFits(breed, forearm)); // (it has one)
	breed.erase(forearm);
	EXPECT_TRUE(MisfiledPartFits(breed, forearm));
	EXPECT_FALSE(MisfiledPartFits(breed, {'j', false, 3, false})); // (no pictures at that age at all)
	EXPECT_FALSE(MisfiledPartFits(breed, {'j', true, 5, false})); // (or for that sex)
	breed.insert(forearm);
	breed.erase(itsJoints);
	EXPECT_TRUE(MisfiledPartFits(breed, itsJoints));
	EXPECT_FALSE(MisfiledPartFits(breed, {'j', false, 3, true})); // (joints for no picture)
}

namespace {

// one gene of a C2 genome: its kind, twelve bytes of header, its own bytes
void addGene(std::vector<uint8_t>& to, uint8_t type, uint8_t subtype, std::vector<uint8_t> own) {
	for (uint8_t b : {(uint8_t)'g', (uint8_t)'e', (uint8_t)'n', (uint8_t)'e', type, subtype, (uint8_t)1, (uint8_t)0, (uint8_t)0, (uint8_t)1, (uint8_t)128})
		to.push_back(b);
	to.insert(to.end(), own.begin(), own.end());
}

void addText(std::vector<uint8_t>& to, const char* text) {
	to.insert(to.end(), text, text + 4);
}

} // namespace

TEST(BreedImport, GenusIsFoundWhereverItIs) {
	using Openc2eImgui::GenomeGenus;
	const std::vector<uint8_t> ettin{2, 'M', 'U', 'M', 'S', 'D', 'A', 'D', 'S'}, look{0, 6, 3};
	std::vector<uint8_t> first, last, none, after;
	for (auto* g : {&first, &last, &none, &after})
		addText(*g, "dna2");
	addGene(first, 2, 1, ettin);
	addGene(first, 2, 2, look);
	addText(first, "gend");
	addGene(last, 2, 2, look); // (1623 God Norns: after 811 others)
	addGene(last, 2, 1, ettin);
	addText(last, "gend");
	addGene(none, 2, 2, look);
	addText(none, "gend");
	addGene(after, 2, 2, look); // (what is left of another genome after the end)
	addText(after, "gend");
	addGene(after, 2, 1, ettin);
	addText(after, "gend");
	EXPECT_EQ(GenomeGenus(first), 2);
	EXPECT_EQ(GenomeGenus(last), 2);
	EXPECT_EQ(GenomeGenus(none), -1);
	EXPECT_EQ(GenomeGenus(after), -1);
}

TEST(BreedImport, GenomeWithLeftoversIsStillMoved) {
	using namespace Openc2eImgui;
	std::vector<uint8_t> genome;
	addText(genome, "dna2");
	addGene(genome, 2, 2, {0, 6, 3});
	const size_t gene = genome.size() - 3;
	addText(genome, "gend");
	addGene(genome, 2, 2, {1, 6, 3}); // (left over from a longer genome: 14 packs)
	addText(genome, "gend");
	const auto moved = GenomeWithBreedsMoved(genome, {{{3, 6}, {0, 4}}});
	ASSERT_EQ(moved.size(), genome.size());
	EXPECT_EQ(moved[gene], 0); // (the part: a head)
	EXPECT_EQ(GenomeAppearanceSlots(moved), (std::set<std::pair<int, int>>{{0, 4}}));
	EXPECT_EQ(moved[gene + 1 + 2 + 4 + 11 + 1], 6); // (what follows the end is left be)
}
