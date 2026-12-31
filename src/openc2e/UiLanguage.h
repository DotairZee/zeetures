#pragma once

// The program's own text (menus, kits, notices, tooltips) in other
// languages (owner, 2026-12-30; the plan: multi-language-plan.md in the
// project folder). The creatures' words are another matter: WordLists.h.
//
// The program is written in English, and its text stays English all the way
// through: what it compares, saves, logs, and names its windows and buttons
// by. A text is put into the player's language only as it is measured or
// drawn: Dear ImGui passes every text it shows to us (ImGui::g_TextShown,
// externals/imgui), and the few places that draw text otherwise call
// shown(). So nothing needs doing where text is written, a change of
// language shows at once, and the English cannot change.
//
// The languages are data/languages/*.txt (built in), a text and its
// translation in turn:
//
//   name: Deutsch
//   plurals: one-other
//   Autosave
//   	Automatisch speichern
//   Every {1#} minutes
//   	Alle {1} Minuten
//
// The English stands at the line's start and the translation under it after
// a tab; "\n" is a line break, "\\" a backslash, and "#" starts a comment
// (a text that starts with one of these, or with "@", has a "\" before it).
// A translation of "=" means the same as in English. {1}, {2}... stand for
// what the program fills in, in the English's order; the translation may
// put them in any order, or leave one out:
//   {1}    text, itself translated if it is known
//   {1=}   shown as it is (a creature's, world's, or file's name)
//   {1#}   a number
// and in a translation {1?Minute|Minuten} is the form for the number in 1,
// by the language's plural rule. "@ Breed Builder" on a line of its own
// starts texts for that window only (one word with two meanings); "@" alone
// ends it.
//
// Text put together from several (a list, two sentences) is taken apart at
// its line breaks, sentences, and commas, and each known part translated.
// scripts/languages.py collects the English from the source, and checks each
// language against it.

#include <filesystem>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct ImGuiWindow;

namespace UiLanguage {

// One language's texts (nothing here needs the game, for the tests)
class Catalogue {
  public:
	Catalogue();
	~Catalogue();
	// false (with the lines at fault in errors) if anything in it is wrong;
	// what is right is used all the same
	bool load(std::string_view file, std::vector<std::string>* errors = nullptr);
	const std::string& name() const { return m_name; }
	size_t size() const { return m_size; }
	// a text from the player's own game and the game's translation of it,
	// for what the catalogue itself lacks
	void addFromGame(const std::string& english, const std::string& translation);
	// a name (a creature's, a world's, a file's), to be shown as it is
	void addName(const std::string& name, bool first = false);

	struct Found {
		std::string text;
		int letters = 0; // how many letters the English has
		int known = 0; // how many of them were translated, or are to stay
	};
	// window: the title of the window it is in, for texts of its own
	Found find(std::string_view english, std::string_view window = {}) const;

	// the plural form (0, 1, 2...) for a number, by rule name
	static int pluralForm(const std::string& rule, long long n);

  private:
	struct Impl;
	std::unique_ptr<Impl> m;
	std::string m_name;
	size_t m_size = 0;
};

struct Choice {
	std::string code, name; // "de", "Deutsch"
};
// English first, then the others by name
const std::vector<Choice>& choices();
// the language in use, by its code ("en")
const std::string& current();
// from now on, and remembered for this computer (settings.txt, "language")
void choose(const std::string& code);

// the same before there is a place to write it (the first start's question:
// LanguageWindow.h): used at once, and kept by settled(), which is called
// when the player's folder is known
void chooseEarly(const std::string& code);
void settled();

// reads the player's choice and has ImGui show text in it (once, at startup;
// OPENC2E_LANGUAGE=de, a developer aid, has the last word)
void start();
// the same before the game is known, for a box that asks for its folder:
// settings is the file the player's choice is in
void startEarly(const std::filesystem::path& settings);
// before each frame
void tick();

// the text as the player sees it, for text not drawn by ImGui (the system's
// own boxes, notices drawn in the world), and for text measured or cut up
// by the program itself before it is drawn. In English, the text itself.
// (window: its name, for the words that mean something else there)
std::string shown(const std::string& english, std::string_view window = {});
std::string_view windowName(const ImGuiWindow* window);
// how wide a column made for English is to be: base in English, and in
// another language as much more as its widest text needs (with gap after it)
float room(float base, std::span<const char* const> texts, float gap = 8);
inline float room(float base, std::initializer_list<const char*> texts, float gap = 8) {
	return room(base, std::span<const char* const>(texts.begin(), texts.size()), gap);
}
// a name the player or a pack's maker gave, about to be shown among the
// program's own words: it stays as it is (unless it is one of those words;
// where a name stands alone, ImGui::TextAsIs keeps it whatever it is).
// first: within a sentence, a name before a word (a world called "Home")
void keep(const std::string& name, bool first = false);
// for a search box to look in: the text as the player sees it, and the
// English after it if that is another, both as forSearch has them
std::string searched(const std::string& english);
// text to be compared in a search: in lower case, in any alphabet
std::string forSearch(const std::string& text);

// the text without the marks that show where a line may break (Thai has them
// between its words, scripts/languages.py): for finding what somebody types
std::string unmarked(std::string text);

// OPENC2E_LANGUAGE_LOG=FILE (developer aid; scripts/languages.py reads it):
// at the end of the run, every text shown that is not (all) translated, and
// every text that had less room than it needs, by window
void writeLog();

} // namespace UiLanguage
