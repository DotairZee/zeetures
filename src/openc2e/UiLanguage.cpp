#include "UiLanguage.h"

#include "DataFolder.h"
#include "PixelText.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "openc2eimgui/UiFont.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fmt/core.h>
#include <fstream>
#include <imgui.h>
#include <imgui_internal.h>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <sstream>

// the languages (data/languages), built in (scripts/embed_files.py)
std::span<const uint8_t> EmbeddedLanguage(const std::string& name);
std::vector<std::string> EmbeddedLanguageNames();

namespace UiLanguage {

// what the player's own game says in the language, by its English
// (UiLanguageGame.cpp)
std::vector<std::pair<std::string, std::string>> gameTexts(const std::string& code);

namespace {

std::string s_current = "en";
std::string s_early; // (chooseEarly)
bool s_waits = false; // (the settings could not be read yet)
std::unique_ptr<Catalogue> s_catalogue; // null in English

struct Hash {
	using is_transparent = void;
	size_t operator()(std::string_view s) const { return std::hash<std::string_view>()(s); }
};
using Shown = std::unordered_map<std::string, std::string, Hash, std::equal_to<>>;
// what was found, by the window it was asked for in ("" for the program's
// own code): a text is looked for once, then it is here. What is given out
// stays where it is until the next frame.
std::map<std::string, Shown, std::less<>> s_shown;
size_t s_shownSize = 0;
std::unordered_map<std::string, char, Hash, std::equal_to<>> s_names; // (keep)
bool s_forget = false;

// the check's findings (OPENC2E_LANGUAGE_LOG)
const char* s_log = nullptr;
std::map<std::string, std::string> s_missing; // "window\ttext"
std::set<std::string> s_given; // translations: no text to be missed when shown() put them there
struct Cut {
	int frames = 0, last = 0;
	float needs = 0, has = 0;
	bool too = false; // the English would not fit there either
};
std::map<std::string, Cut> s_cut;
std::map<std::string, Cut> s_narrow; // lines with one or two letters, not the last of their text
std::map<std::string, std::string, std::less<>> s_from; // (a translation, and its English)
int s_frame = 0;

std::string oneLine(std::string_view s) {
	std::string out;
	for (char c : s)
		if (c == '\n')
			out += "\\n";
		else if (c == '\t')
			out += ' ';
		else
			out += c;
	return out;
}

std::string_view windowNow() {
	ImGuiContext* g = ImGui::GetCurrentContext();
	return g && g->CurrentWindow ? windowName(g->CurrentWindow) : std::string_view();
}

// right-to-left windows (ImGui::g_Mirrored; Arabic, Hebrew)
bool s_mirror = false;
Shown s_joined; // (a translation, and its letters joined)
Shown s_laid[2]; // (a line, and its letters in the order they are laid; [1]: in a part kept from left to right)

void layLine(const char** text, const char** text_end, bool kept) {
	const std::string_view line(*text, (size_t)(*text_end - *text));
	Shown& all = s_laid[kept];
	auto it = all.find(line);
	if (it == all.end()) {
		if (all.size() > 20000)
			s_forget = true;
		std::u32string s = PixelText::lineOrder(PixelText::decode(line), !kept);
		if (!kept)
			s = PixelText::turnedRound(s);
		std::string laid = PixelText::encode(s);
		Openc2eImgui::UiFontNeed(laid);
		it = all.emplace(std::string(line), std::move(laid)).first;
	}
	*text = it->second.data();
	*text_end = it->second.data() + it->second.size();
}

const std::string& joined(const std::string& s) {
	if (!s_mirror)
		return s;
	auto it = s_joined.find(s);
	if (s_joined.size() > 20000)
		s_forget = true;
	if (it == s_joined.end())
		it = s_joined.emplace(s, PixelText::encode(PixelText::joined(PixelText::decode(s)))).first;
	return it->second;
}

const std::string& lookUp(std::string_view english, std::string_view window) {
	auto w = s_shown.find(window);
	if (w == s_shown.end())
		w = s_shown.emplace(std::string(window), Shown()).first;
	if (auto it = w->second.find(english); it != w->second.end())
		return it->second;
	Catalogue::Found f = s_catalogue->find(english, window);
	if (s_log && f.known < f.letters)
		s_missing.emplace(std::string(window) + "\t" + oneLine(english), std::string(english));
	else if (s_log)
		s_given.insert(oneLine(f.text)), s_from[f.text] = english, s_from[joined(f.text)] = english;
	if (++s_shownSize > 30000)
		s_forget = true; // (a clock's or a count's every reading, in the end)
	return w->second.emplace(std::string(english), std::move(f.text)).first->second;
}

void showText(const char** text, const char** text_end) {
	const char* end = *text_end ? *text_end : *text + std::strlen(*text);
	// (figures, signs, and single letters are the same in every language)
	bool letters = false;
	for (const char* c = *text; c + 1 < end && !letters; c++)
		letters = ((c[0] | 0x20) >= 'a' && (c[0] | 0x20) <= 'z') && ((c[1] | 0x20) >= 'a' && (c[1] | 0x20) <= 'z');
	if (!letters && s_mirror && std::any_of(*text, end, [](char c) { return (unsigned char)c >= 0xD8 && (unsigned char)c <= 0xDB; })) {
		// (Arabic already, the Help's or a text from shown(): measured, too,
		// with its letters joined)
		const std::string& s = joined(std::string(*text, end));
		*text = s.c_str(), *text_end = s.c_str() + s.size();
		return;
	}
	if (!letters || end - *text > 20000 || (end - *text > 2 && (*text)[0] == '#' && (*text)[1] == '#')) // ("##name": nothing is shown)
		return;
	const std::string& s = joined(lookUp(std::string_view(*text, (size_t)(end - *text)), windowNow()));
	*text = s.c_str();
	*text_end = s.c_str() + s.size();
}

void textCut(const char* text, const char* text_end, float needs, float has) {
	if (!text_end)
		text_end = text + std::strlen(text);
	bool too = false; // no room in English either: told apart
	if (auto e = s_from.find(std::string_view(text, (size_t)(text_end - text))); e != s_from.end()) {
		const ImGui::TextAsIs asIs;
		too = ImGui::CalcTextSize(e->second.c_str()).x > has + 1;
	}
	Cut& c = s_cut[std::string(windowNow()) + "\t" + oneLine(std::string_view(text, (size_t)(text_end - text)))];
	if (c.last != s_frame)
		c.frames++, c.last = s_frame;
	c.needs = needs, c.has = has, c.too = too;
}

void textNarrow(const char* text, const char* text_end, float letters, float has) {
	const char* end = text; // (enough of it to be found by)
	for (int n = 0; end < text_end && *end != '\n' && (n < 40 || (*end & 0xC0) == 0x80); n++)
		end++;
	Cut& c = s_narrow[std::string(windowNow()) + "\t" + oneLine(std::string_view(text, (size_t)(end - text)))];
	if (c.last != s_frame)
		c.frames++, c.last = s_frame;
	c.needs = c.frames > 1 ? std::min(c.needs, letters) : letters, c.has = has;
}

void use(const std::string& code, bool gameKnown = true) {
	s_shown.clear();
	s_shownSize = 0;
	s_catalogue.reset();
	s_joined.clear();
	s_current = "en";
	bool mirror = false;
	if (code != "en" && !code.empty()) {
		auto bytes = EmbeddedLanguage(code + ".txt");
		std::string file; // (a translator's, or a check's: not built in)
		if (code.size() > 4 && code.ends_with(".txt")) {
			std::ifstream in(code, std::ios::binary);
			file.assign(std::istreambuf_iterator<char>(in), {});
			bytes = std::span((const uint8_t*)file.data(), file.size());
		}
		if (!bytes.empty()) {
			s_catalogue = std::make_unique<Catalogue>();
			std::vector<std::string> errors;
			if (!s_catalogue->load(std::string_view((const char*)bytes.data(), bytes.size()), &errors))
				for (auto& e : errors)
					fmt::print("* Language {}: {}\n", code, e);
			if (gameKnown)
				for (auto& [english, translation] : gameTexts(code))
					s_catalogue->addFromGame(english, translation), Openc2eImgui::UiFontNeedAll(translation);
			const std::string_view all((const char*)bytes.data(), bytes.size());
			Openc2eImgui::UiFontNeedAll(all);
			const size_t direction = all.find("\ndirection: rtl"); // (among the file's first lines)
			mirror = direction != all.npos && direction < 2000;
			if (mirror)
				Openc2eImgui::UiFontNeedAll(PixelText::encode(PixelText::joined(PixelText::decode(all))));
			for (auto& [name, first] : s_names)
				s_catalogue->addName(name, first);
			s_current = code;
		} else
			fmt::print("* Language {}: not in this version, so English\n", code);
	}
	s_mirror = mirror; // (the windows turn round with the next frame: tick())
	ImGui::g_TextShown = s_catalogue ? showText : nullptr;
	// (the system's title bars, of kits in their own windows, are written
	// again only when their name changes)
	if (ImGuiContext* g = ImGui::GetCurrentContext())
		for (ImGuiViewportP* v : g->Viewports)
			v->LastNameHash = 0;
}

} // namespace

const std::vector<Choice>& choices() {
	static std::vector<Choice> all;
	if (all.empty()) {
		for (const std::string& file : EmbeddedLanguageNames()) {
			auto bytes = EmbeddedLanguage(file);
			std::string_view s((const char*)bytes.data(), bytes.size());
			size_t at = s.find("name: "); // (each file's first line that is no comment)
			if (at == std::string_view::npos || file.size() < 5)
				continue;
			s = s.substr(at + 6);
			all.push_back({file.substr(0, file.size() - 4), std::string(s.substr(0, s.find_first_of("\r\n")))});
		}
		std::sort(all.begin(), all.end(), [](const Choice& a, const Choice& b) { return a.name < b.name; });
		all.insert(all.begin(), {"en", "English"});
	}
	return all;
}

const std::string& current() {
	return s_current;
}

void choose(const std::string& code) {
	writePlayerSetting("language", code);
	if (code != s_current)
		use(code);
}

void chooseEarly(const std::string& code) {
	s_early = code;
	use(code, false);
}

void settled() {
	const bool again = s_waits || !s_early.empty();
	if (!s_early.empty())
		writePlayerSetting("language", s_early), s_early.clear();
	if (again)
		start();
}

void start() {
	s_log = devenv("OPENC2E_LANGUAGE_LOG");
	if (s_log)
		ImGui::g_TextCut = textCut, ImGui::g_TextNarrow = textNarrow;
	// (at a first start the folder with the settings is not known until the
	// player has said where it goes: settled())
	s_waits = !s_waits && DataFolder::welcomeWanted();
	std::string code = !s_early.empty() ? s_early : s_waits ? s_current : readPlayerSetting("language");
	if (const char* e = devenv("OPENC2E_LANGUAGE")) // (a code, or a language file)
		code = e;
	use(code);
}

void startEarly(const std::filesystem::path& settings) {
	std::ifstream in(settings);
	std::string code;
	for (std::string key, line; in >> key && std::getline(in, line);)
		if (key == "language")
			std::istringstream(line) >> code;
	if (!s_early.empty())
		code = s_early;
	if (const char* e = devenv("OPENC2E_LANGUAGE"))
		code = e;
	use(code, false);
}

void tick() {
	s_frame++;
	ImGui::g_Mirrored = s_mirror;
	ImGui::g_TextLine = s_mirror ? layLine : nullptr;
	if (s_forget) {
		s_forget = false;
		s_joined.clear();
		s_laid[0].clear(), s_laid[1].clear();
		s_shown.clear();
		s_shownSize = 0;
	}
}

// (the window a list or a menu opened from, for those)
std::string_view windowName(const ImGuiWindow* w) {
	for (int i = 0; i < 20; i++)
		if ((w->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Popup | ImGuiWindowFlags_ChildMenu)) && !(w->Flags & ImGuiWindowFlags_Modal) && w->ParentWindowInBeginStack && w->ParentWindowInBeginStack != w)
			w = w->ParentWindowInBeginStack;
		else
			break;
	std::string_view name(w->Name);
	name = name.substr(0, name.find("##"));
	// ("Breed Builder: Sapphire Norns", "Breed Builder   -   ...")
	return name.substr(0, std::min(name.find(": "), name.find("   ")));
}

std::string shown(const std::string& english, std::string_view window) {
	return s_catalogue ? lookUp(english, window) : english;
}

float room(float base, std::span<const char* const> texts, float gap) {
	if (s_catalogue)
		for (const char* t : texts)
			base = std::max(base, ImGui::CalcTextSize(t).x + gap);
	return base;
}

void keep(const std::string& name, bool first) {
	if (name.empty())
		return;
	auto [it, isNew] = s_names.emplace(name, 0);
	if (!isNew && it->second >= (int)first)
		return;
	it->second = first;
	if (s_catalogue)
		s_catalogue->addName(name, first), s_forget = true;
}

std::string searched(const std::string& english) {
	if (!s_catalogue)
		return forSearch(english);
	const std::string& s = lookUp(english, {});
	return forSearch(s == english ? english : unmarked(s) + "\n" + english);
}

std::string forSearch(const std::string& text) {
	std::string s = PixelText::lower(text);
	static const std::string DOTLESS = "\xC4\xB1"; // (Turkish: the capital of both that and i becomes i)
	for (size_t at = s.find(DOTLESS); at != std::string::npos; at = s.find(DOTLESS, at))
		s.replace(at, DOTLESS.size(), "i");
	return s;
}

std::string unmarked(std::string s) {
	static const std::string MARK = "\xE2\x80\x8B";
	for (size_t at = s.find(MARK); at != std::string::npos; at = s.find(MARK, at))
		s.erase(at, MARK.size());
	return s;
}

void writeLog() {
	if (!s_log)
		return;
	std::ofstream out(s_log);
	// (a translation that was cut into lines, or shortened, is no text of its own)
	auto letters = [](std::string_view s) {
		std::string l;
		for (size_t i = 0; i < s.size(); i++)
			if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n')
				i++;
			else if ((unsigned char)s[i] > ' ' && s[i] != '.')
				l += s[i];
		return l;
	};
	std::string given;
	for (auto& g : s_given)
		given += letters(g) + "\n";
	for (auto& [what, english] : s_missing) {
		if (Catalogue::Found f = s_catalogue->find(english, std::string_view(what).substr(0, what.find('\t'))); f.known >= f.letters)
			continue; // (it holds a name that was not known as one yet)
		if (given.find(letters(std::string_view(what).substr(what.find('\t') + 1))) == std::string::npos)
			out << "missing\t" << what << "\n";
	}
	// (a window that sizes itself to its text takes a few frames)
	for (auto& [what, c] : s_cut)
		if (c.frames > 20)
			out << (c.too ? "cut too\t" : "cut\t") << what << "\t" << (int)c.needs << "\t" << (int)c.has << "\n";
	for (auto& [what, c] : s_narrow)
		if (c.frames > 20)
			out << (c.needs > 0 ? "narrow\t" : "broken\t") << what << "\t" << (int)c.needs << "\t" << (int)c.has << "\n";
}

} // namespace UiLanguage
