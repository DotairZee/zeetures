// The program's text in other languages (UiLanguage.h)

#include "UiLanguage.h"

#include <fmt/format.h>

#include "EmbeddedFiles.h"

#include "imgui.h"
#include "imgui_internal.h"
#include "openc2eimgui/HelpWindow.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <span>
#include <sstream>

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

TEST(UiLanguage, TemperaturesAreTheSameEverywhere) {
	Catalogue c;
	ASSERT_TRUE(c.load("name: Test\nplurals: one-other\nIt is {1} here.\n\tHier sind es {1}.\n"));
	const auto f = c.find("It is 25°C here.", "");
	EXPECT_EQ(f.text, "Hier sind es 25°C.");
	EXPECT_EQ(f.known, f.letters); // (nothing left to translate)
	EXPECT_EQ(c.find("It is -4°F here.", "").known, c.find("It is -4°F here.", "").letters);
}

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

// the Mind Kit's reasons, made of two and three texts, leave no English over
// in any language
TEST(UiLanguage, ReasonsOfTheMindKit) {
	const char* const PUT_TOGETHER[] = {
		"following the scent of a female norn", "avoiding the scent of Grouchy Grendels", "following the scent of their own trail", "avoiding the scent of the dead",
		"following the scent of Quillon", "following the scent of Quillon (dread)", "following the scent \"musk\"", "bringing it to the scent \"musk\"", "avoiding the scent \"dread\"", "to take it to the incubator",
		"serving Quillon", "nursing Quillon", "nursing", "standing up for Quillon", "sharing food with Quillon", "go where they last met Quillon", "go to nurse Quillon",
		"You told them \"push toy\" 25 s ago. They did as they were told.",
		"You told them \"push\" 1 min ago. They can't do that here just now.",
		"look for Quillon\n  your word: 0.45\n  done 3 times to this kind of thing\n  following the scent of a female norn\n  (\"norn-female\" among the Ecology Kit's scents)"};
	for (auto& file : EmbeddedLanguageNames()) {
		auto bytes = EmbeddedLanguage(file);
		Catalogue c;
		c.load(std::string_view((const char*)bytes.data(), bytes.size()));
		c.addName("Quillon");
		for (const char* english : PUT_TOGETHER) {
			const std::string text = say(c, english);
			for (const char* word : {"scent", "following", "avoiding", "serving", "nursing", "standing", "bringing", "sharing", "their", "They", "told", "your", " the "})
				EXPECT_EQ(text.find(word), std::string::npos) << file << ": " << english << " -> " << text;
			for (const char* name : {"Quillon", "\"push", "musk", "dread", "norn-female", "0.45"})
				EXPECT_EQ(text.find(name + (name[0] == '"')) == std::string::npos, std::string(english).find(name) == std::string::npos) << file << ": " << english << " -> " << text;
		}
	}
}

// a word in quotation marks that the program does not know (a creature made it
// up) stays, and the text around it is still translated: every such text
TEST(UiLanguage, WordsNobodyKnows) {
	auto bytes = EmbeddedLanguage("de.txt");
	const std::string file((const char*)bytes.data(), bytes.size());
	Catalogue c;
	c.load(file);
	int n = 0;
	std::istringstream lines(file);
	for (std::string english; std::getline(lines, english);) {
		if (english.empty() || english[0] == '\t' || english[0] == '#' || english[0] == '@' || english.find("\"{") == std::string::npos)
			continue;
		std::string s;
		for (size_t i = 0; i < english.size(); i++) {
			if (english[i] == '\\' && i + 1 < english.size() && english[i + 1] == 'n') {
				s += '\n', i++;
				continue;
			}
			if (english[i] != '{') {
				s += english[i];
				continue;
			}
			const size_t end = english.find('}', i);
			const char kind = english[end - 1];
			s += i && english[i - 1] == '"' ? "nohmah" : kind == '#' ? "5" : kind == '=' ? "Norn 12" : "bored";
			i = end;
		}
		n++;
		const std::string text = say(c, s);
		EXPECT_NE(text, s);
		EXPECT_NE(text.find("nohmah"), std::string::npos) << s << " -> " << text;
	}
	EXPECT_GT(n, 15);
	EXPECT_EQ(say(c, "\"nohmah\" for badplant: 1, most in the far west").find("most"), std::string::npos);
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

// a text drawn past its window's edge is noticed, by a widget or by a page's
// own drawing, and none that fits or is out of view
TEST(UiLanguage, CutOffTextIsNoticed) {
	ImGuiContext* ctx = ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.DisplaySize = ImVec2(800, 600);
	io.DeltaTime = 1.0f / 60.0f;
	unsigned char* px;
	int w, h;
	io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
	static std::string cut;
	cut.clear();
	ImGui::g_TextCut = [](const char* text, const char* end, float needs, float has) {
		EXPECT_GT(needs, has);
		cut += std::string(text, end ? end : text + strlen(text)) + "|";
	};
	ImGui::NewFrame();
	ImGui::SetNextWindowPos(ImVec2(10, 10));
	ImGui::SetNextWindowSize(ImVec2(200, 100));
	ImGui::Begin("Kit");
	const ImVec2 at = ImGui::GetWindowPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddText(ImVec2(at.x + 10, at.y + 30), IM_COL32_WHITE, "it fits");
	dl->AddText(ImVec2(at.x + 170, at.y + 30), IM_COL32_WHITE, "too long for that");
	dl->AddText(ImVec2(at.x + 170, at.y + 400), IM_COL32_WHITE, "below, out of view");
	ImGui::TextUnformatted("a line of text that is far longer than its window");
	ImGui::End();
	ImGui::Render();
	ImGui::g_TextCut = nullptr;
	EXPECT_NE(cut.find("too long for that|"), std::string::npos) << cut;
	EXPECT_NE(cut.find("a line of text that is far longer than its window|"), std::string::npos) << cut;
	EXPECT_EQ(cut.find("it fits"), std::string::npos) << cut;
	EXPECT_EQ(cut.find("below"), std::string::npos) << cut;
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

// and each is as full as it can be: a line that may end between any two letters
// went back to the last place where it may not, and had one letter on it
TEST(UiLanguage, LinesWithoutBlanksAreFull) {
	ImFontAtlas atlas;
	ImFont* font = atlas.AddFontDefault();
	unsigned char* px;
	int w, h;
	atlas.GetTexDataAsRGBA32(&px, &w, &h); // (letters it has not are all as wide as "?")
	const float letter = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0, "?").x;
	static int narrow;
	narrow = 0;
	ImGui::g_TextNarrow = [](const char*, const char*, float, float) { narrow++; };
	for (std::string text : {"\xe9\xa1\x94\xe3\x81\xaf" "1\xe3\x81\xa4\xe3\x81\xa7\xe5\x8d\x81\xe5\x88\x86\xe3\x81\xa7\xe3\x81\x99\xe3\x80\x82\xe3\x80\x8c\xe4\xb8\x8a\xe7\xb4\x9a\xe3\x80\x8d\xe3\x81\xaa\xe3\x82\x89" "6\xe3\x81\xa4\xe3\x81\xae\xe6\xb0\x97\xe6\x8c\x81\xe3\x81\xa1\xe3\x81\xa8\xe9\x96\x89\xe3\x81\x98\xe3\x81\x9f\xe7\x9b\xae\xe3\x82\x82\xe4\xbd\xbf\xe3\x81\x88\xe3\x81\xbe\xe3\x81\x99\xe3\x80\x82",
			 "\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97",
			 "Norn \xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97 Ettin \xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97\xe6\xb1\x89\xe5\xad\x97"})
		for (int room = 6; room < 20; room++) {
			const char *s = text.data(), *const end = s + text.size();
			while (s < end) {
				const char* to = font->CalcWordWrapPositionA(1, s, end, (room + 0.5f) * letter);
				ASSERT_GT(to, s);
				ASSERT_TRUE(to == end || (*to & 0xC0) != 0x80); // (whole letters)
				const int n = (int)std::count_if(s, to, [](char c) { return (c & 0xC0) != 0x80; });
				EXPECT_LE(n, room);
				if (to < end && text[0] != 'N')
					EXPECT_GE(n, room - 2) << room << ": " << std::string(s, to); // (a bracket, a full stop)
				for (s = to; s < end && *s == ' ';)
					s++;
			}
		}
	EXPECT_EQ(narrow, 0);
	// one that must be noticed: no room for the word after it
	const std::string bad = "a Hatchery";
	font->CalcWordWrapPositionA(1, bad.data(), bad.data() + bad.size(), 8.5f * letter);
	EXPECT_EQ(narrow, 1);
	ImGui::g_TextNarrow = nullptr;
}

TEST(UiLanguage, SearchesInAnyAlphabet) {
	EXPECT_EQ(UiLanguage::forSearch("Весна, Ärger"), "весна, ärger");
	EXPECT_EQ(UiLanguage::forSearch("IŞIK"), UiLanguage::forSearch("ışık"));
	EXPECT_EQ(UiLanguage::searched("Spring"), "spring");
}
