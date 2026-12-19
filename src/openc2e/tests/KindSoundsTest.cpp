// Each kind's own voice (creatures/KindSounds.h, owner 2026-12-19): a voice
// table in code speaks like a .vce file's, and spells its syllables in full
// for the bubble; with none of our sound files found (no zeetures-art here),
// every sound falls back to the game's.
#include "PathResolver.h"
#include "VoiceData.h"
#include "creatures/KindSounds.h"

#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

namespace {

VoiceData table() {
	std::vector<VoiceEntry> e = {{"", 2, ""}, {"", 2, ""}, {"", 3, ""}, {"", 3, ""}};
	const char* start[] = {"tokk", "klok", "krru", "khuh", "mmok", "shuk", "tikk"};
	const char* end[] = {"oktk", "hurr", "hahk", "ruhm", "dukh", "hmmn", "aakh"};
	const char* mid[] = {"ekek", "tktk", "kutt", "chik", "nnuh", "wukk", "yikk", "tokk", "tikk", "klok", "kutt", "hurr", "mmok", "oktk"};
	for (auto n : start)
		e.push_back({n, 2, n});
	for (auto n : end)
		e.push_back({n, 3, n});
	for (auto n : mid)
		e.push_back({n, 2, n});
	return VoiceData(e, std::vector<uint32_t>(3 * 27, 0xffffffffu));
}

std::set<std::string> names(const char* const* list, size_t n) {
	return std::set<std::string>(list, list + n);
}

} // namespace

TEST(KindSounds, TableVoiceSpeaksByPlaceInTheWord) {
	VoiceData v = table();
	ASSERT_TRUE((bool)v);
	static const char* const starts[] = {"tokk", "klok", "krru", "khuh", "mmok", "shuk", "tikk"};
	static const char* const ends[] = {"oktk", "hurr", "hahk", "ruhm", "dukh", "hmmn", "aakh"};
	// a four-letter word: start, middle, end
	auto s = v.GetSyllablesFor("food");
	ASSERT_EQ(s.size(), 3u);
	EXPECT_TRUE(names(starts, 7).count(s[0].name)) << s[0].name;
	EXPECT_TRUE(names(ends, 7).count(s[2].name)) << s[2].name;
	for (auto& e : s)
		EXPECT_EQ(e.shown, e.name); // (spelt in full for the bubble)
	// the same word always sounds the same
	auto again = v.GetSyllablesFor("food");
	for (size_t i = 0; i < s.size(); i++)
		EXPECT_EQ(again[i].name, s[i].name);
	// two words: a pause between them
	auto two = v.GetSyllablesFor("go food");
	bool pause = false;
	for (auto& e : two)
		pause |= e.name.empty();
	EXPECT_TRUE(pause);
}

TEST(KindSounds, TableMustBeWhole) {
	EXPECT_THROW(VoiceData(std::vector<VoiceEntry>(3), std::vector<uint32_t>(81)), std::exception);
	EXPECT_THROW(VoiceData(std::vector<VoiceEntry>(32), std::vector<uint32_t>(80)), std::exception);
}

TEST(KindSounds, OursOrTheGamesSounds) {
	// ours when zeetures-art is beside the program (a C2 run), else the
	// game's; norns keep theirs either way
	auto ours = [](const char* n) { return !findSoundFile(std::string(n) + ".wav").empty(); };
	EXPECT_EQ(KindSounds::yelp(1, 0), "ow!1");
	EXPECT_EQ(KindSounds::yelp(2, 1), ours("gyl2") ? "gyl2" : "ow!2");
	EXPECT_EQ(KindSounds::yelp(3, 2), ours("eow3") ? "eow3" : "ow!3");
	EXPECT_STREQ(KindSounds::suckle(1), ours("nsuk") ? "nsuk" : "kis1");
	EXPECT_STREQ(KindSounds::suckle(2), ours("gsuk") ? "gsuk" : "gslp");
	EXPECT_STREQ(KindSounds::suckle(3), ours("esuk") ? "esuk" : "lap1");
	EXPECT_EQ(KindSounds::forScript(nullptr, "ow!1", 3), "ow!1");
}
