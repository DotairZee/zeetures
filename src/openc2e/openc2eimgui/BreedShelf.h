#pragma once

// The Breed Builder's own breeds on its main screen: how they are shown and
// in what order (BreedBuilderWizard.cpp). What needs no window is here.

#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>
#include <string_view>

namespace Openc2eImgui::BreedShelf {

enum View { LARGE, MEDIUM, SMALL, LISTED, VIEWS };
enum By { CHANGED, NAME, KIND, PROGRESS, IN_GAME, WAYS };
inline const char* const VIEW_NAMES[VIEWS] = {"Large", "Medium", "Small", "List"};
inline const char* const BY_NAMES[WAYS] = {"Last changed", "Name", "Kind", "Progress", "In your game"};

struct Entry {
	std::string name;
	int species = 0;
	int step = 0; // reached, of 7 (0: made in Advanced)
	bool inGame = false;
	double age = 0; // seconds since it was last changed
};

// "Evo 2" before "Evo 10", "evo" beside "Evo"
inline int CompareNames(std::string_view a, std::string_view b) {
	auto digit = [](char c) { return std::isdigit((unsigned char)c) != 0; };
	size_t i = 0, j = 0;
	while (i < a.size() && j < b.size()) {
		if (digit(a[i]) && digit(b[j])) {
			while (i < a.size() && a[i] == '0')
				i++;
			while (j < b.size() && b[j] == '0')
				j++;
			size_t m = i, n = j;
			while (m < a.size() && digit(a[m]))
				m++;
			while (n < b.size() && digit(b[n]))
				n++;
			if (m - i != n - j)
				return m - i < n - j ? -1 : 1;
			if (const int c = a.substr(i, m - i).compare(b.substr(j, n - j)))
				return c < 0 ? -1 : 1;
			i = m, j = n;
			continue;
		}
		const int x = std::tolower((unsigned char)a[i++]), y = std::tolower((unsigned char)b[j++]);
		if (x != y)
			return x < y ? -1 : 1;
	}
	return i < a.size() ? 1 : j < b.size() ? -1 : 0;
}

// Each order begins as it is most useful: the newest, A to Z, the furthest
// along, and those in the game first; `backwards` turns that round. Those
// alike in it are by when they were changed, then by name, either way.
inline bool Before(const Entry& a, const Entry& b, By by, bool backwards) {
	auto cmp = [](auto x, auto y) { return x < y ? -1 : y < x ? 1 : 0; };
	int c = 0;
	switch (by) {
		case NAME: c = CompareNames(a.name, b.name); break;
		case KIND: c = cmp(a.species, b.species); break;
		case PROGRESS: c = cmp(b.step, a.step); break;
		case IN_GAME: c = cmp(b.inGame, a.inGame); break;
		default: c = cmp(a.age, b.age);
	}
	if (c)
		return (c < 0) != backwards;
	if ((c = cmp(a.age, b.age)))
		return c < 0;
	return CompareNames(a.name, b.name) < 0;
}

// the arrow for it: up for A to Z, down for the newest (or most) first
inline bool ArrowUp(By by, bool backwards) {
	return (by == NAME || by == KIND) != backwards;
}

// how it is kept in settings.txt: "medium name backwards"
struct Choice {
	View view = LARGE;
	By by = CHANGED;
	bool backwards = false;
	bool operator==(const Choice&) const = default;
};
inline const char* const VIEW_KEYS[VIEWS] = {"large", "medium", "small", "list"};
inline const char* const BY_KEYS[WAYS] = {"changed", "name", "kind", "progress", "in-game"};
inline std::string Write(const Choice& c) {
	return std::string(VIEW_KEYS[c.view]) + " " + BY_KEYS[c.by] + (c.backwards ? " backwards" : "");
}
inline Choice Read(const std::string& text) {
	Choice c;
	std::istringstream words(text);
	for (std::string w; words >> w;) {
		for (int i = 0; i < VIEWS; i++)
			if (w == VIEW_KEYS[i])
				c.view = (View)i;
		for (int i = 0; i < WAYS; i++)
			if (w == BY_KEYS[i])
				c.by = (By)i;
		if (w == "backwards")
			c.backwards = true;
	}
	return c;
}

} // namespace Openc2eImgui::BreedShelf
