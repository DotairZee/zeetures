#pragma once

#include <SDL3/SDL_dialog.h>
#include <filesystem>
#include <string>

// Every open and save dialog of the game (owner, 2026-12-25: "if there is any
// open or save dialog, make it default to the last one used"). Each kind of
// file ("breeds", "pictures", "objects" ...) starts in the folder where one of
// that kind was last opened or saved, in this session or an earlier one; a
// kind never used starts in `first` (a folder of the game's own for them), or
// else where any file was last chosen. A folder that is gone is passed over.
//
// The folders chosen as a setting (the data folder, the backups, Creatures 2
// itself) are not among them: those open on what is set now.
namespace FileDialogs {

// as SDL's own, whose callback is called once, perhaps on another thread
void open(const std::string& kind, SDL_DialogFileCallback callback, void* data, const SDL_DialogFileFilter* filters, int count, bool many = false, const std::filesystem::path& first = {});
void openFolder(const std::string& kind, SDL_DialogFileCallback callback, void* data);
void save(const std::string& kind, SDL_DialogFileCallback callback, void* data, const SDL_DialogFileFilter* filters, int count, const std::string& name, const std::filesystem::path& first = {});

// where a dialog of this kind would start (empty: wherever the system likes)
std::filesystem::path startIn(const std::string& kind, const std::filesystem::path& first = {});
void remember(const std::string& kind, const std::filesystem::path& folder);

} // namespace FileDialogs

/* vim: set noet: */
