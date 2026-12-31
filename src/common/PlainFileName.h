#pragma once

#include <algorithm>
#include <string>
#include <string_view>

// Names that come out of files made by strangers (a COB's pictures and
// sounds, a breed pack's files, a creature's moniker or photos) and are then
// used as file names. Only a plain name is one: no folders, no "..", no drive,
// no control characters (a NUL ends the name early for the system, and hides
// what comes before it from a check of the extension), and none of Windows's
// device names. Anything else could write outside the game's own folders.
inline bool isPlainFileName(std::string_view name) {
	if (name.empty() || name.size() > 200)
		return false;
	if (name.find_first_not_of(". ") == std::string_view::npos)
		return false; // ".", "..", and what Windows takes for them
	for (unsigned char c : name)
		if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':')
			return false;
	std::string stem(name.substr(0, name.find('.')));
	while (!stem.empty() && stem.back() == ' ')
		stem.pop_back();
	std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : (char)c; });
	if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL")
		return false;
	return !(stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3] >= '0' && stem[3] <= '9');
}

// the last part of a name that may have folders before it (either slash, as
// zips and old installers have), or nothing if it is not a plain name
inline std::string plainFileName(std::string_view name) {
	if (auto at = name.find_last_of("/\\"); at != std::string_view::npos)
		name.remove_prefix(at + 1);
	return isPlainFileName(name) ? std::string(name) : std::string();
}

// "photos/NAME", as the game itself writes a creature's photos
inline bool isPhotoName(std::string_view path) {
	return path.starts_with("photos/") && isPlainFileName(path.substr(7));
}
