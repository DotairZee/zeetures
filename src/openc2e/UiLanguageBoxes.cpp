#include "UiLanguageBoxes.h"

#include "UiLanguage.h"

#include <list>
#include <map>
#include <vector>

namespace UiLanguage {

bool simpleBox(SDL_MessageBoxFlags flags, const std::string& title, const std::string& text, SDL_Window* window) {
	return SDL_ShowSimpleMessageBox(flags, shown(title).c_str(), shown(text).c_str(), window);
}

bool box(const SDL_MessageBoxData* data, int* pressed) {
	SDL_MessageBoxData d = *data;
	const std::string title = shown(d.title ? d.title : ""), message = shown(d.message ? d.message : "");
	std::vector<std::string> names;
	std::vector<SDL_MessageBoxButtonData> buttons(d.buttons, d.buttons + d.numbuttons);
	for (auto& b : buttons)
		names.push_back(shown(b.text));
	for (size_t i = 0; i < buttons.size(); i++)
		buttons[i].text = names[i].c_str();
	d.title = title.c_str(), d.message = message.c_str(), d.buttons = buttons.data();
	return SDL_ShowMessageBox(&d, pressed);
}

const SDL_DialogFileFilter* filters(const SDL_DialogFileFilter* english, int count) {
	if (!english || current() == "en")
		return english;
	struct Kept {
		std::list<std::string> names;
		std::vector<SDL_DialogFileFilter> filters;
	};
	static std::map<std::pair<std::string, const SDL_DialogFileFilter*>, Kept> kept;
	Kept& k = kept[{current(), english}];
	if (k.filters.empty())
		for (int i = 0; i < count; i++) {
			k.names.push_back(shown(english[i].name));
			k.filters.push_back({k.names.back().c_str(), english[i].pattern});
		}
	return k.filters.data();
}

} // namespace UiLanguage
