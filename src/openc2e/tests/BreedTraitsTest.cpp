// What a breed made in Zeetures has beside its pictures and genome
// (creatures/BreedTraits.h): written, and read back the same, and the words
// "breed" and "others" its rules may use (creatures/RuleText.h).

#include "openc2e/creatures/BreedTraits.h"
#include "openc2e/creatures/Lightning.h"
#include "openc2e/creatures/RuleText.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using BreedTraits::Traits;

namespace {
Traits everything() {
	Traits t;
	t.name = "Sapphire Norns", t.author = "A Maker", t.version = "1.2", t.about = "Blue.\nVery blue = lovely.", t.care = "Keep warm\\cool.", t.credits = "Me", t.tags = "blue";
	t.sharing = 2, t.flight = 2, t.flightCopies = 1, t.hops = 3, t.hopCopies = 1;
	t.founders = {{"albino", 0.0f}, {"xanthic", 1.0f}, {"piebald", 0.35f}};
	t.gifts = {{"giant", "", false, 2}, {"recipe:calming", "strength=strong", true, 1}};
	t.temperament[0] = {1.5f, 0.3f};
	t.mind[1] = {-1.0f, 0.2f};
	t.season = {1.2f, 0.5f};
	t.rules = "scent lullaby spread 0.12 fade 0.03\nbreed emit lullaby 1.0\nothers smell lullaby chem 44 3";
	t.egg.kind = BreedTraits::Egg::DRAWN, t.egg.pattern = BreedTraits::Egg::BANDED;
	t.egg.shell = {1, 2, 3}, t.egg.marks = {250, 251, 252}, t.egg.seed = 77, t.egg.picture = "egg-1.png", t.egg.x = -0.25f, t.egg.zoom = 1.5f, t.egg.clear = 0.4f;
	t.voice.tongue = "own", t.voice.syllables[0] = "ba", t.voice.syllables[20] = "zo", t.voice.pitch[0] = 2, t.voice.male = 0.7f;
	t.voice.sounds = {{"laugh", "laugh-1.wav"}};
	return t;
}
} // namespace

TEST(BreedTraits, WrittenAndReadBackTheSame) {
	const Traits t = everything();
	const std::string text = BreedTraits::write(t);
	const Traits back = BreedTraits::read(text);
	EXPECT_EQ(BreedTraits::write(back), text);
	EXPECT_EQ(back.name, t.name);
	EXPECT_EQ(back.about, t.about);
	EXPECT_EQ(back.care, t.care);
	EXPECT_EQ(back.rules, t.rules);
	EXPECT_EQ(back.sharing, 2);
	EXPECT_EQ(back.flight, 2);
	EXPECT_EQ(back.flightCopies, 1);
	EXPECT_EQ(back.hops, 3);
	EXPECT_EQ(back.hopCopies, 1);
	EXPECT_EQ(back.founders, t.founders);
	EXPECT_TRUE(morphsSet(t));
	// a breed new in the Breed Builder: no Rich milk, kept, and nothing its maker set
	Traits fresh;
	EXPECT_FALSE(foundersSet(fresh));
	fresh.founders["richmilk"] = 0;
	EXPECT_FALSE(foundersSet(fresh));
	EXPECT_EQ(BreedTraits::read(BreedTraits::write(fresh)).founders, fresh.founders);
	fresh.founders["richmilk"] = 0.5f;
	EXPECT_TRUE(foundersSet(fresh));
	EXPECT_FALSE(morphsSet(fresh));
	ASSERT_EQ(back.gifts.size(), 2u);
	EXPECT_EQ(back.gifts[1].key, "recipe:calming");
	EXPECT_EQ(back.gifts[1].options, "strength=strong");
	EXPECT_TRUE(back.gifts[1].recessive);
	EXPECT_EQ(back.gifts[1].copies, 1);
	EXPECT_FLOAT_EQ(back.temperament[0].middle, 1.5f);
	EXPECT_FLOAT_EQ(back.mind[1].spread, 0.2f);
	EXPECT_EQ(back.egg.marks, t.egg.marks);
	EXPECT_EQ(back.egg.picture, "egg-1.png");
	EXPECT_FLOAT_EQ(back.egg.x, -0.25f);
	EXPECT_EQ(back.voice.syllables, t.voice.syllables);
	EXPECT_FLOAT_EQ(back.voice.pitch[0], 2);
	EXPECT_FLOAT_EQ(back.voice.male, 0.7f);
	EXPECT_EQ(back.voice.sounds, t.voice.sounds);
}

TEST(BreedTraits, BabiesAndAncientsAsDrawn) {
	for (int which = 0; which < 4; which++) {
		Traits t;
		t.babiesAsDrawn = which & 1, t.ancientsAsDrawn = which & 2;
		const std::string text = BreedTraits::write(t);
		EXPECT_EQ(text.find("as-drawn=") != std::string::npos, which != 0);
		const Traits back = BreedTraits::read(text);
		EXPECT_EQ(back.babiesAsDrawn, t.babiesAsDrawn) << which;
		EXPECT_EQ(back.ancientsAsDrawn, t.ancientsAsDrawn) << which;
	}
	EXPECT_FALSE(BreedTraits::read("as-drawn=everyone,,\n").babiesAsDrawn);
}

TEST(BreedTraits, OnlyWhatIsNotAsUsualIsWritten) {
	Traits t;
	t.name = "Plain";
	const std::string text = BreedTraits::write(t);
	for (const char* key : {"gift=", "founder=", "temperament=", "mind=", "egg=", "pitch=", "tongue=", "rules=", "flies=", "hops="})
		EXPECT_EQ(text.find(key), std::string::npos) << key;
}

TEST(BreedTraits, AStrangersFileIsReadSafely) {
	// (a zip comes from anyone: nonsense is left out, numbers are held in)
	const Traits t = BreedTraits::read("flies=99,7\nhops=99,7\negg=9,99,99,9,-9,9,1,99,99,-5,8\ntemperament=99,1,1\ntemperament=-1,1,1\nmind=0,1e30,nan\n"
									   "founder=xanthic,40\nsharing=77\nnonsense\n=\npitch=1\nsound=laugh,../../evil.wav\negg-picture=/etc/passwd\nunknown=1\n");
	EXPECT_LE(t.flightCopies, 2);
	EXPECT_GE(t.flight, 0);
	EXPECT_LE(t.flight, 3);
	EXPECT_LE(t.hops, 4);
	EXPECT_LE(t.hopCopies, 2);
	EXPECT_LT(t.egg.kind, 3);
	EXPECT_LT(t.egg.stock, 11);
	EXPECT_LT(t.egg.pattern, (int)BreedTraits::Egg::PATTERNS);
	EXPECT_GT(t.egg.zoom, 0);
	EXPECT_LE(t.egg.clear, 1);
	EXPECT_LT(t.sharing, (int)BreedTraits::sharingChoices().size());
	for (auto& [k, v] : t.founders)
		EXPECT_LE(v, 1) << k;
	EXPECT_TRUE(std::isfinite(t.mind[0].middle) && std::isfinite(t.mind[0].spread));
	for (auto& [k, v] : t.voice.sounds)
		EXPECT_EQ(v.find('/'), std::string::npos) << v;
	EXPECT_EQ(t.egg.picture.find('/'), std::string::npos);
}

TEST(BreedTraits, TheRulesWordsForTheBreed) {
	RuleText::Options o;
	o.extraWho = RuleText::breedWords("0-aa");
	o.scentKnown = [](const std::string&) { return false; };
	const auto p = RuleText::parse("scent lullaby spread 0.12 fade 0.03\nbreed:female@old-senile emit lullaby 1.0\nothers smell lullaby chem 44 3\n", o);
	EXPECT_TRUE(p.errors.empty());
	ASSERT_EQ(p.rules.size(), 2u);
	EXPECT_EQ(p.rules[0].who.extra, "0-aa");
	EXPECT_EQ(p.rules[0].who.sex, 1);
	EXPECT_EQ(p.rules[0].who.stageFrom, 5);
	EXPECT_EQ(p.rules[0].who.stageTo, 6);
	EXPECT_EQ(p.rules[1].who.extra, "!0-aa");
	// (words of a breed's own rules only: the game's file has no "breed")
	EXPECT_FALSE(RuleText::parse("scent lullaby spread 0.12 fade 0.03\nbreed emit lullaby 1.0\n").errors.empty());
}

TEST(BreedTraits, SoundsAndPicturesAreLookedAt) {
	EXPECT_FALSE(BreedTraits::isWav({}));
	EXPECT_FALSE(BreedTraits::isPng({}));
	EXPECT_FALSE(BreedTraits::isWav({'M', 'Z', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
	EXPECT_FALSE(BreedTraits::isPng({'R', 'I', 'F', 'F'}));
}

// The Help: every link in it goes to a topic there is, and the Breed Builder's
// lessons are numbered in order, eight and one more.
TEST(BreedTraits, TheHelpsLinksAndLessons) {
	std::ifstream in(std::filesystem::path(__FILE__).parent_path() / "../../../data/help/help-topics.md");
	if (!in)
		GTEST_SKIP() << "the help's text is not beside the source";
	std::set<std::string> topics, links;
	std::vector<std::string> lessons;
	std::string line, topic;
	while (std::getline(in, line)) {
		if (line.rfind("## ", 0) == 0)
			topics.insert(topic = line.substr(3));
		if (topic == "Breed Builder Tutorial" && line.rfind("### ", 0) == 0)
			lessons.push_back(line.substr(4));
		for (size_t at = 0; (at = line.find("[[", at)) != std::string::npos; at += 2) {
			const std::string to = line.substr(at + 2, line.find("]]", at) - at - 2);
			links.insert(to.substr(0, to.find('|')));
		}
	}
	for (auto& l : links)
		EXPECT_TRUE(topics.count(l)) << l;
	ASSERT_EQ(lessons.size(), 9u);
	for (int i = 0; i < 8; i++)
		EXPECT_EQ(lessons[i].rfind(std::to_string(i + 1) + ". ", 0), 0u) << lessons[i];
}

// What the lessons have the player press ("@show Look > Head", below a step):
// each is a name in the Breed Builder's source, below a numbered line or a
// bullet that begins with a name of its own.
TEST(BreedTraits, TheLessonsButtonsAreThere) {
	const auto root = std::filesystem::path(__FILE__).parent_path() / "../../..";
	std::ifstream in(root / "data/help/help-topics.md");
	if (!in)
		GTEST_SKIP() << "the help's text is not beside the source";
	auto low = [](std::string s) {
		for (char& c : s)
			c = (char)std::tolower((unsigned char)c);
		return s;
	};
	std::string source;
	for (const char* dir : {"src/openc2e/openc2eimgui", "src/openc2e/creatures"})
		for (auto& f : std::filesystem::directory_iterator(root / dir))
			if (const std::string name = f.path().filename().string(); (f.path().extension() == ".cpp" || f.path().extension() == ".h") && (name.rfind("BreedBuilder", 0) == 0 || std::string(dir).find("creatures") != std::string::npos))
				if (name != "BreedBuilderTutorial.cpp") {
					std::ifstream code(f.path());
					source += low(std::string(std::istreambuf_iterator<char>(code), {}));
				}
	std::string line, step;
	int shown = 0;
	while (std::getline(in, line)) {
		if (line.rfind("@show ", 0) != 0) {
			step = line;
			continue;
		}
		shown++;
		EXPECT_TRUE(step.rfind("- **", 0) == 0 || step.find(". **") == 1) << step;
		std::string names = low(line.substr(6)) + " > ";
		while (!names.empty()) {
			const size_t end = std::min(names.find(" > "), names.find(" + "));
			const std::string name = names.substr(0, end);
			EXPECT_TRUE(source.find('"' + name + '"') != std::string::npos || source.find('"' + name + "##") != std::string::npos) << name << ", for: " << step;
			names.erase(0, end + 3);
		}
	}
	EXPECT_GE(shown, 30);
}

// The Help's Pheromone Guide (data/help/help-topics.md): every rule it shows,
// in bold and beginning with who it is for, can be read as a breed's own.
TEST(BreedTraits, ThePheromoneGuidesRulesCanAllBeRead) {
	std::ifstream in(std::filesystem::path(__FILE__).parent_path() / "../../../data/help/help-topics.md");
	if (!in)
		GTEST_SKIP() << "the help's text is not beside the source";
	std::string line, rules;
	bool guide = false;
	int n = 0;
	while (std::getline(in, line)) {
		if (line.rfind("## ", 0) == 0)
			guide = line == "## Pheromone Guide";
		if (!guide || line.rfind("- **", 0) != 0)
			continue;
		std::string rule = line.substr(4, line.find("**", 4) - 4);
		if (rule.find(' ') == std::string::npos || !(rule.rfind("scent ", 0) == 0 || rule.rfind("breed", 0) == 0 || rule.rfind("others ", 0) == 0))
			continue;
		if (rule.back() == ':')
			rule.pop_back();
		rules += rule + "\n", n++;
	}
	EXPECT_GE(n, 18);
	RuleText::Options o;
	o.extraWho = RuleText::breedWords("0-aa");
	o.scentKnown = [](const std::string& s) { return s == "norn-care"; };
	const RuleText::Parsed p = RuleText::parse(rules, o);
	for (auto& e : p.errors)
		ADD_FAILURE() << e.text << ": " << e.why;
	EXPECT_EQ((int)(p.rules.size() + p.scents.size()), n);
}
