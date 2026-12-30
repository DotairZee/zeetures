// What the player's own copy of the game says in other languages: Creatures 2
// came with its chemicals' names, groups, and mixtures in several, side by
// side (allchemicals.str, allchemicalsDE.str). They are read from there as
// they are needed; none of them is in this program. A language the game was
// not sold in shows them in English.

#include "Engine.h"
#include "PathResolver.h"
#include "common/encoding.h"
#include "common/trim.h"
#include "fileformats/strFile.h"
#include "fileformats/verticalbarFile.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <fmt/core.h>
#include <string>
#include <utility>
#include <vector>

namespace UiLanguage {

std::vector<std::pair<std::string, std::string>> gameTexts(const std::string& code) {
	std::vector<std::pair<std::string, std::string>> out;
	if (engine.version != 2 || code.size() < 2)
		return out;
	std::string end = code.substr(0, 2);
	for (char& c : end)
		c = (char)std::toupper((unsigned char)c);
	// (the game's own misspelling, put right as ChemicalNamesManager does)
	auto text = [](std::string s) {
		s = trim(cp1252_to_utf8(s));
		for (size_t at; (at = s.find("heramon")) != std::string::npos;)
			s.replace(at, 7, "heromon");
		return s;
	};
	auto add = [&](const std::string& english, const std::string& other) {
		if (std::string a = text(english), b = text(other); !a.empty() && !b.empty())
			out.push_back({a, b});
	};
	try {
		auto a = findMainDirectoryFile("allchemicals.str"), b = findMainDirectoryFile("allchemicals" + end + ".str");
		if (!a.empty() && !b.empty()) {
			auto x = ReadStrFile(a), y = ReadStrFile(b);
			for (size_t i = 0; i < std::min(x.size(), y.size()); i++)
				add(x[i], y[i]);
		}
		for (const std::string file : {"Applet Data/ChemGroups", "Applet Data/ChemMixtures"}) {
			auto c = findMainDirectoryFile(file), d = findMainDirectoryFile(file + end);
			if (c.empty() || d.empty())
				continue;
			auto x = ReadVerticalBarSeparatedValuesFile(c), y = ReadVerticalBarSeparatedValuesFile(d);
			if (x.size() != y.size())
				continue;
			for (size_t i = 0; i < x.size(); i++)
				for (size_t k = 0; k < std::min({x[i].size(), y[i].size(), (size_t)2}); k++)
					if (std::any_of(x[i][k].begin(), x[i][k].end(), [](unsigned char l) { return std::isalpha(l); }))
						add(x[i][k], y[i][k]);
		}
	} catch (const std::exception& e) {
		fmt::print("* Language {}: the game's own texts: {}\n", code, e.what());
	}
	return out;
}

} // namespace UiLanguage
