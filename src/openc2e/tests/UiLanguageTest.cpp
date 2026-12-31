// The program's text in other languages (UiLanguage.h)

#include "UiLanguage.h"

#include <fmt/format.h>

#include "EmbeddedFiles.h"

#include "imgui.h"
#include "imgui_internal.h"
#include "openc2eimgui/HelpWindow.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <span>

std::span<const uint8_t> EmbeddedLanguage(const std::string& name);
std::vector<std::string> EmbeddedLanguageNames();

using UiLanguage::Catalogue;

namespace {

std::string say(const Catalogue& c, const std::string& s, const std::string& window = "") {
	return c.find(s, window).text;
}

const char* const kFile =
	"# a comment\n"
	"name: Test\n"
	"plurals: one-other\n"
	"Autosave\n\tAutomatisch\n"
	"Open\n\tOffen\n"
	"norn\n\tNorn\n"
	"grendel\n\tGrendel\n"
	"and\n\tund\n"
	"asleep\n\tschlafend\n"
	"Every {1#} minutes\n\tAlle {1} Minuten\n"
	"{1} of {2=}\n\t{2}: {1}\n"
	"{1#} egg(s)\n\t{1} {1?Ei|Eier}\n"
	"It is asleep.\n\tEs schläft.\n"
	"Tint: {1} than a plain {2}.\n\tFarbe: {1} als ein {2}.\n"
	"redder\n\tröter\n"
	"One.\\nTwo.\n\tEins.\\nZwei.\n"
	"Norn Kit\n\t=\n"
	"@ Menu\n"
	"Open\n\tÖffnen\n"
	"@\n"
	"Close\n\tSchließen\n";

} // namespace

TEST(UiLanguage, FindsTexts) {
	Catalogue c;
	std::vector<std::string> errors;
	EXPECT_TRUE(c.load(kFile, &errors)) << (errors.empty() ? "" : errors[0]);
	EXPECT_EQ(c.name(), "Test");
	EXPECT_EQ(say(c, "Autosave"), "Automatisch");
	EXPECT_EQ(say(c, "  Autosave:"), "  Automatisch:");
	EXPECT_EQ(say(c, "Every 15 minutes"), "Alle 15 Minuten");
	EXPECT_EQ(say(c, "Every few minutes"), "Every few minutes"); // (a number belongs there)
	EXPECT_EQ(say(c, "norn of Autosave"), "Autosave: Norn"); // ({2=} stays as it is)
	EXPECT_EQ(say(c, "1 egg(s)"), "1 Ei");
	EXPECT_EQ(say(c, "12 egg(s)"), "12 Eier");
	EXPECT_EQ(say(c, "Norn Kit"), "Norn Kit");
	EXPECT_EQ(say(c, "Something new"), "Something new");
	EXPECT_EQ(say(c, "12.5%"), "12.5%");
}

TEST(UiLanguage, TakesTextApart) {
	Catalogue c;
	c.load(kFile);
	EXPECT_EQ(say(c, "One.\nTwo."), "Eins.\nZwei.");
	EXPECT_EQ(say(c, "It is asleep. Every 5 minutes\nAutosave"), "Es schläft. Alle 5 Minuten\nAutomatisch");
	EXPECT_EQ(say(c, "norn, grendel, asleep"), "Norn, Grendel, schlafend");
	EXPECT_EQ(say(c, "norn and grendel"), "Norn und Grendel");
	EXPECT_EQ(say(c, "norn, Bob"), "norn, Bob"); // (not half of a list)
	EXPECT_EQ(say(c, "Tint: redder than a plain norn."), "Farbe: röter als ein Norn.");
	EXPECT_EQ(say(c, "Asleep"), "Schlafend");
	EXPECT_EQ(say(c, "(asleep)"), "(schlafend)");
	// what it says it knows
	auto f = c.find("It is asleep. Nobody knows this.");
	EXPECT_LT(f.known, f.letters);
	f = c.find("Tint: redder than a plain norn.");
	EXPECT_EQ(f.known, f.letters);
}

TEST(UiLanguage, TriesEachWayToSplit) {
	Catalogue c;
	ASSERT_TRUE(c.load("name: Test\npick up\n\taufheben\nstay still\n\tstillhalten\nnature\n\tNatur\n{1} {2}: done {3} times\n\t{2} {1}: {3}-mal getan\n"));
	EXPECT_EQ(say(c, "pick up nature: done 13 times"), "Natur aufheben: 13-mal getan");
	EXPECT_EQ(say(c, "stay still nature: done 2 times"), "Natur stillhalten: 2-mal getan");
}

TEST(UiLanguage, OneWordInTwoWindows) {
	Catalogue c;
	c.load(kFile);
	EXPECT_EQ(say(c, "Open"), "Offen");
	EXPECT_EQ(say(c, "Open", "Menu"), "Öffnen");
	EXPECT_EQ(say(c, "Open", "Hatchery"), "Offen");
	EXPECT_EQ(say(c, "Close", "Menu"), "Schließen");
}

TEST(UiLanguage, SaysWhatIsWrong) {
	Catalogue c;
	std::vector<std::string> errors;
	EXPECT_FALSE(c.load("name: X\nOne {1}\n\tEins {2}\nTwo\nThree\n\tDrei\nFour {\n\tVier\n\tFünf\n", &errors));
	ASSERT_EQ(errors.size(), 4u);
	EXPECT_NE(errors[0].find("{2} is not in the English"), std::string::npos);
	EXPECT_NE(errors[1].find("no translation"), std::string::npos);
	EXPECT_EQ(say(c, "Three"), "Drei"); // (what is right is used)
}

TEST(UiLanguage, Plurals) {
	EXPECT_EQ(Catalogue::pluralForm("one-other", 1), 0);
	EXPECT_EQ(Catalogue::pluralForm("one-other", 0), 1);
	EXPECT_EQ(Catalogue::pluralForm("zero-one-other", 0), 0);
	EXPECT_EQ(Catalogue::pluralForm("none", 7), 0);
	EXPECT_EQ(Catalogue::pluralForm("east-slavic", 21), 0);
	EXPECT_EQ(Catalogue::pluralForm("east-slavic", 11), 2);
	EXPECT_EQ(Catalogue::pluralForm("east-slavic", 33), 1);
	EXPECT_EQ(Catalogue::pluralForm("polish", 21), 2);
	EXPECT_EQ(Catalogue::pluralForm("arabic", 5), 3);
}

// every language built in reads without a fault
TEST(UiLanguage, BuiltInLanguagesAreWhole) {
	for (auto& name : EmbeddedLanguageNames()) {
		auto bytes = EmbeddedLanguage(name);
		Catalogue c;
		std::vector<std::string> errors;
		EXPECT_TRUE(c.load(std::string_view((const char*)bytes.data(), bytes.size()), &errors)) << name << ": " << (errors.empty() ? "" : errors[0]);
		EXPECT_FALSE(c.name().empty()) << name;
	}
}

// the German, on texts put together in the ways the kits do
TEST(UiLanguage, PutTogetherTexts) {
	auto bytes = EmbeddedLanguage("de.txt");
	ASSERT_FALSE(bytes.empty());
	Catalogue c;
	c.load(std::string_view((const char*)bytes.data(), bytes.size()));
	c.addName("Open Door");
	// names, numbers, and monikers stay, and the words around them do not
	EXPECT_EQ(say(c, "Norn 1152"), "Norn 1152");
	EXPECT_EQ(say(c, "Norn 1009  (4OXL), adult"), "Norn 1009  (4OXL), erwachsen");
	EXPECT_EQ(say(c, "Open Door"), "Open Door");
	EXPECT_EQ(say(c, "Open Door, adult"), "Open Door, erwachsen");
	// lists, with no comma before "und", and with a place of two pieces in them
	EXPECT_EQ(say(c, "Body, Head, and 9 more"), "Körper, Kopf und 9 weitere");
	EXPECT_EQ(say(c, "Body, Thigh, far, and 9 more"), "Körper, Oberschenkel, hinten und 9 weitere");
	// one word, two windows
	EXPECT_EQ(say(c, "Light"), "Licht");
	EXPECT_EQ(say(c, "Light", "Breed Builder"), "Leicht");
	// a sentence of its own is not swallowed by the one before
	EXPECT_EQ(say(c, "Leucistic: 1 copy. A creature gets over an illness."), "Leuzistisch: 1 Kopie. " + say(c, "A creature gets over an illness."));
}

// "and" between two words, with the blanks each way of writing has
TEST(UiLanguage, JoiningWords) {
	auto both = [](const char* head, const char* body, const char* joint) {
		Catalogue c;
		c.load(fmt::format("name: Test\nHead\n\t{}\nBody\n\t{}\nand\n\t{}\n", head, body, joint));
		return say(c, "Head and Body");
	};
	EXPECT_EQ(both("Kopf", "Bauch", "und"), "Kopf und Bauch");
	EXPECT_EQ(both("голова", "тело", "и"), "голова и тело");
	EXPECT_EQ(both("頭", "体", "と"), "頭と体");
	EXPECT_EQ(both("머리", "몸", "및"), "머리 및 몸");
	EXPECT_EQ(both("الرأس", "الجسم", "و"), "الرأس والجسم");
	// the end of a long list
	auto list = [](const char* joint, const char* more, const char* some) {
		Catalogue c;
		c.load(fmt::format("name: Test\nHead\n\tH\nBody\n\tB\n, and\n\t{}\n{{1}} more\n\t{}\nand {{1#}} more\n\t{}\n", joint, more, some));
		return say(c, "Head, Body, and 9 more");
	};
	EXPECT_EQ(list("und", "{1} weitere", "und {1} weitere"), "H, B und 9 weitere");
	EXPECT_EQ(list(", и", "ещё {1}", "и ещё {1}"), "H, B, и ещё 9");
	EXPECT_EQ(list("、", "ほか{1}", "ほか{1}件"), "H, B、ほか9件");
	EXPECT_EQ(list("和", "还有{1}项", "另有{1}个"), "H, B，另有9个");
}

// ImGui shows the other language's text, sized for it, and keeps the
// English for ids; what the player types stays as it is
TEST(UiLanguage, ImGuiShowsItAndKeepsIds) {
	ImGuiContext* ctx = ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.DisplaySize = ImVec2(800, 600);
	io.DeltaTime = 1.0f / 60.0f;
	unsigned char* px;
	int w, h;
	io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
	static std::string said;
	auto frame = [] {
		ImGui::NewFrame();
		ImGui::Begin("Kit");
		ImGui::Button("Go");
		const ImGuiID id = ImGui::GetItemID();
		const float wide = ImGui::GetItemRectSize().x;
		char typed[8] = "Go";
		ImGui::InputText("##typed", typed, sizeof(typed));
		ImGui::End();
		ImGui::Render();
		return std::make_pair(id, wide);
	};
	auto english = frame();
	ImGui::g_TextShown = [](const char** text, const char** end) {
		std::string_view s(*text, *end ? *end - *text : strlen(*text));
		said += std::string(s) + "|";
		static const char german[] = "Los geht es";
		if (s == "Go")
			*text = german, *end = german + sizeof(german) - 1;
	};
	auto german = frame();
	ImGui::g_TextShown = nullptr;
	EXPECT_EQ(english.first, german.first);
	EXPECT_GT(german.second, english.second + 40);
	EXPECT_NE(ImGui::FindWindowByName("Kit"), nullptr);
	EXPECT_EQ(ImGui::g_TextAsIs, 0);
	// (asked for as the button is measured and drawn, not for the text box,
	// and never for its own answer)
	EXPECT_EQ(said.find("Los geht es"), std::string::npos);
	size_t n = 0;
	for (size_t at = 0; (at = said.find("|Go|", at)) != std::string::npos; at++)
		n++;
	EXPECT_LE(n, 2u);
	EXPECT_GE(n, 1u);
	ImGui::DestroyContext(ctx);
}

// the Help in each language has the same topics, headings, and steps, and each
// step still has the player press the same control
TEST(UiLanguage, HelpKeepsItsShape) {
	const std::filesystem::path file = std::filesystem::temp_directory_path() / ("ui-language-help-" + std::to_string((long long)::testing::UnitTest::GetInstance()->random_seed()) + "-" + std::to_string((long long)&say) + ".txt");
	auto use = [&](const std::string& code) {
		std::ofstream(file) << "language " << code << "\n";
		UiLanguage::startEarly(file);
		ASSERT_EQ(UiLanguage::current(), code);
	};
	const std::string tutorial = "Breed Builder Tutorial";
	use("en");
	EXPECT_EQ(Openc2eImgui::HelpTopicTitle("The hand"), "The hand");
	const int n = Openc2eImgui::HelpSections(tutorial);
	ASSERT_GT(n, 5);
	std::vector<std::vector<Openc2eImgui::HelpStep>> steps;
	std::vector<std::string> titles;
	for (int i = 0; i < n; i++) {
		steps.push_back(Openc2eImgui::HelpSteps(tutorial, i));
		titles.push_back(Openc2eImgui::HelpSectionTitle(tutorial, i));
	}
	for (const auto& c : UiLanguage::choices()) {
		if (c.code == "en" || EmbeddedFile("help-" + c.code + ".txt").empty()) // (none yet: scripts/languages.py check tells)
			continue;
		use(c.code);
		EXPECT_NE(Openc2eImgui::HelpTopicTitle("The hand"), "The hand") << c.code;
		ASSERT_EQ(Openc2eImgui::HelpSections(tutorial), n) << c.code;
		int same = 0;
		for (int i = 0; i < n; i++) {
			same += Openc2eImgui::HelpSectionTitle(tutorial, i) == titles[i];
			const auto theirs = Openc2eImgui::HelpSteps(tutorial, i);
			ASSERT_EQ(theirs.size(), steps[i].size()) << c.code << ": " << titles[i];
			for (size_t k = 0; k < theirs.size(); k++) {
				EXPECT_EQ(theirs[k].number, steps[i][k].number) << c.code << ": " << titles[i];
				EXPECT_EQ(theirs[k].show, steps[i][k].show) << c.code << ": " << titles[i];
				EXPECT_EQ(theirs[k].name.empty(), steps[i][k].name.empty()) << c.code << ": " << titles[i] << ", " << steps[i][k].name;
			}
		}
		EXPECT_LT(same, n / 2) << c.code;
	}
	use("en");
	EXPECT_EQ(Openc2eImgui::HelpSectionTitle(tutorial, 0), titles[0]);
	std::filesystem::remove(file);
}

// the first start's answer is used at once, before there is anywhere to keep it
TEST(UiLanguage, FirstAnswerIsUsedAtOnce) {
	UiLanguage::chooseEarly("de");
	EXPECT_EQ(UiLanguage::current(), "de");
	EXPECT_EQ(UiLanguage::shown("Continue"), "Weiter");
	UiLanguage::chooseEarly("en");
	EXPECT_EQ(UiLanguage::shown("Continue"), "Continue");
}

// Chinese and Japanese lines may end between letters, but not before a full stop
TEST(UiLanguage, LinesWithoutBlanks) {
	auto may = ImGui::MayBreakBetween;
	EXPECT_TRUE(may(0x6F22, 0x5B57));
	EXPECT_TRUE(may(0x3042, 'N'));
	EXPECT_FALSE(may(0x5B57, 0x3002)); // (full stop)
	EXPECT_FALSE(may(0x300C, 0x5B57)); // (after an opening bracket)
	EXPECT_FALSE(may('a', 'b'));
	EXPECT_FALSE(may(0xAC00, 0xAC01)); // (Korean has blanks)
	EXPECT_FALSE(may(0x0E01, 0x0E02)); // (Thai: only where words are marked)
	EXPECT_TRUE(may(0x200B, 0x0E02));
	EXPECT_FALSE(may(0x0E02, 0x200B));
}

TEST(UiLanguage, SearchesInAnyAlphabet) {
	EXPECT_EQ(UiLanguage::forSearch("Весна, Ärger"), "весна, ärger");
	EXPECT_EQ(UiLanguage::forSearch("IŞIK"), UiLanguage::forSearch("ışık"));
	EXPECT_EQ(UiLanguage::searched("Spring"), "spring");
}
