#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Openc2eImgui {

struct WorldEntry {
	std::string name;
	std::filesystem::path dir;
};

std::filesystem::path GetWorldsDirectory();
std::filesystem::path WorldFile(const std::filesystem::path& worlddir);
std::vector<WorldEntry> ListWorlds();
std::optional<WorldEntry> FindWorld(const std::string& name);
std::vector<std::filesystem::path> ListWorldTemplates();
std::string WorldTemplateLabel(const std::filesystem::path& tmpl);
// a world file Creatures 2 itself played (in its Documents folder)
bool IsPlayedWorld(const std::filesystem::path& tmpl);
// prefs: where its preferences come from (CreatureSpeech.h,
// startWorldSettingsFrom): a file, or an empty path for the defaults; none
// given, a base world's own, or those kept for new worlds (Preferences > Use
// for new worlds), or the defaults
bool CreateWorld(const std::string& name, const std::filesystem::path& tmpl, std::string& error, const std::optional<std::filesystem::path>& prefs = std::nullopt);

// Base worlds (File > Save as Base World): the open world, as it is now,
// kept as a starting point the new-world form offers first
std::filesystem::path BaseWorldsDirectory();
std::vector<std::filesystem::path> ListBaseWorlds();
bool IsBaseWorld(const std::filesystem::path& tmpl);
// replace: one of that name may be replaced (otherwise that is an error);
// the old one goes only once the new one is saved
bool SaveBaseWorld(const std::string& name, std::string& error, bool replace = false);
bool RemoveBaseWorld(const std::filesystem::path& tmpl);
// the base world a world was made from, or last saved as ("" none): what
// Save as Base World offers to replace
std::string BaseWorldOf(const std::filesystem::path& worlddir);

// Copies what a world keeps beside its save (its photos, the genes of its
// departed, its own Additions) into another world's folder: Save World As.
bool CopyWorldExtras(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error);

// Restarts openc2e with --world <name> (C1/C2 worlds load once, at start-up);
// an empty name starts it at the world chooser.
void RelaunchIntoWorld(const std::string& name);

// The new-world form; returns the created world's name once created.
// reset = true only clears the form (draws nothing).
std::string DrawNewWorldForm(bool reset);

// A world that would not open: it is noted in the user data folder and the
// program starts again at the chooser, which shows the note above the list of
// worlds, once. (A fresh start, as the world may be half built by then.)
struct WorldNotOpened {
	std::string name, why;
};
void NoteWorldNotOpened(const std::filesystem::path& file, const WorldNotOpened& note);
std::optional<WorldNotOpened> TakeWorldNotOpened(const std::filesystem::path& file); // (and removes it)
void ReturnToChooser(const WorldNotOpened& note);

// Start-up chooser, run before the world loads. Returns "" if the user quits.
// A world the player chose to open at every launch is returned at once.
std::string RunWorldChooser();
// the world opened at launch without asking ("": ask)
std::string DefaultWorld();
void SetDefaultWorld(const std::string& name);
// once the world has loaded
void DefaultWorldOpened();

// Worlds with a password (owner, 2026-11-27: "choose to password protect or
// unprotect a world"): asked before the world opens, is deleted, or loses
// it. A lock against opening it here, not encryption: its files stay as
// they are. Kept as a salt and a SHA-256 in the world's folder (lock.txt).
bool WorldProtected(const std::filesystem::path& worlddir);
bool WorldPasswordRight(const std::filesystem::path& worlddir, const std::string& password);
bool SetWorldPassword(const std::filesystem::path& worlddir, const std::string& password); // "" unprotects

// File > World Picker (and, but for the open world, the chooser at start-up): every world, to open, protect, unprotect or delete
// (to the Trash); called every frame, drawn while open. OpenWorldPicker
// opens it, a world selected ("" none).
void OpenWorldPicker(const std::string& select = "");
void DrawWorldPicker();

} // namespace Openc2eImgui
