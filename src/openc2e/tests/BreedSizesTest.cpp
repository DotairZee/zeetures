// How large the parts of a breed are shown at each age
// (SkeletalCreature::growthOf): a pack's young that were drawn as a shrunk
// adult are given a young one's proportions, and a breed made in Zeetures,
// which the Breed Builder has fitted already, is left as it was made.

#include "Engine.h"
#include "PathResolver.h"
#include "creatures/BreedSlots.h"
#include "creatures/BreedTraits.h"
#include "creatures/SkeletalCreature.h"

#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <gtest/gtest.h>
#include <random>

namespace fs = std::filesystem;

namespace {

struct PlayersData { // a player's data folder, for a test
	fs::path at;
	std::vector<DataDirectory> was = data_directories;
	int version = engine.version;
	PlayersData() {
		at = fs::temp_directory_path() / ("zeetures-breed-sizes-" + std::to_string(std::random_device()()));
		fs::create_directories(at / "Images");
		data_directories.push_back(DataDirectory(at));
		engine.version = 2;
		breedFilesChanged();
	}
	~PlayersData() {
		data_directories = was;
		engine.version = version;
		breedFilesChanged();
		std::error_code ec;
		fs::remove_all(at, ec);
	}
	// ten pictures of a part, each a solid block that size
	void part(char letter, int age, int slot, int w, int h) const {
		std::string out;
		auto put16 = [&](uint32_t v) { out += (char)(v & 255), out += (char)((v >> 8) & 255); };
		auto put32 = [&](uint32_t v) { put16(v & 0xffff), put16(v >> 16); };
		put32(1), put16(10);
		for (int f = 0; f < 10; f++)
			put32(6 + 8 * 10 + f * w * h * 2), put16(w), put16(h);
		for (int i = 0; i < 10 * w * h; i++)
			put16(0x5555);
		std::ofstream(at / "Images" / fmt::format("{}0{}{}.s16", letter, age, breedSlotName(slot)), std::ios::binary) << out;
	}
	// a breed with babies and grown-ups: its babies as the game's own norn's,
	// and a grown-up head `crest` times that one's
	void breed(int slot, int crest) const {
		for (char letter = 'a'; letter <= 'n'; letter++) {
			const int w = 20 + (letter - 'a') % 5, h = 30 - (letter - 'a') % 7;
			for (int age : {0, 1, 2, 3, 4})
				part(letter, age, slot, letter == 'a' ? (age ? 40 * crest : 36) : age ? w : w * 7 / 10, letter == 'a' ? (age ? 40 * crest : 36) : age ? h : h * 7 / 10);
		}
	}
};

} // namespace

TEST(BreedSizes, ABabyMadeInZeeturesIsAsItWasMade) {
	PlayersData here;
	const int made = breedSlotFromName("aa"), pack = breedSlotFromName("ab");
	here.breed(breedSlotFromName("h"), 1);
	here.breed(made, 2), here.breed(pack, 2);
	BreedTraits::Traits t;
	t.name = "Crested";
	ASSERT_TRUE(BreedTraits::install(t, 0, made, here.at, [](const std::string&) { return std::vector<uint8_t>(); }));
	breedFilesChanged();
	ASSERT_TRUE(BreedTraits::of(0, made));
	ASSERT_FALSE(BreedTraits::of(0, pack));
	for (bool female : {false, true})
		for (int age = 0; age <= 4; age++)
			for (char letter = 'a'; letter <= 'n'; letter++)
				EXPECT_FLOAT_EQ(SkeletalCreature::growthOf(letter, 0, female, made, age, age), 1) << letter << " at age " << age;
	// (the same pictures in a pack: its babies' heads look too small beside
	// the grown-ups' crests)
	EXPECT_GT(SkeletalCreature::growthOf('a', 0, false, pack, 0, 0), 1.2f);
}
