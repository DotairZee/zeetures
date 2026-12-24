#pragma once

// File > Preferences > Files (owner, 2026-12-19): where Zeetures keeps the
// player's things, its size, a folder of their own for world backups, and
// the Creatures 2 game folder; the move between folders (DataFolder.h); and
// the first start's question of where to keep things.

#include <filesystem>
#include <string>

namespace Openc2eImgui {

// the tab's contents (C2ToolBar's DrawPreferences)
void DrawFilesPreferences();
// once a frame, outside any window: the folder chooser's answers, the move
// dialog and its progress
void PollFilesPreferences();

// The first start (nothing kept anywhere yet): asks where to keep things, in
// the game's window, before anything of the player's is read. False if the
// player chose Quit.
bool RunWelcome();

// developer aids (the director's cues): as if Change... (or, backups, the
// world backups' Somewhere else...) chose folder ("usual": the usual place;
// for backups, the folder above), and a press of the move dialog's button
// ("move", "asis", "cancel", "ok")
void FilesTestChoose(bool backups, const std::string& folder);
void FilesTestAnswer(const std::string& button);

} // namespace Openc2eImgui
