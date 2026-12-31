// The open and save dialogs, each starting in the last folder used
// (FileDialogs.h).

#include "FileDialogs.h"

#include "DataFolder.h"
#include "ImGuiUtils.h"
#include "UiLanguageBoxes.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>
#include <fmt/format.h>
#include <memory>

namespace fs = std::filesystem;

namespace FileDialogs {

namespace {

// one dialog, until it is answered
struct Asked {
	std::string kind, start;
	SDL_DialogFileCallback callback = nullptr;
	void* data = nullptr;
};

struct Used {
	std::string kind;
	fs::path folder;
};

void SDLCALL Remember(void* used) {
	const std::unique_ptr<Used> u((Used*)used);
	remember(u->kind, u->folder);
}

void SDLCALL Answered(void* asked, const char* const* files, int filter) {
	const std::unique_ptr<Asked> a((Asked*)asked);
	if (files && *files) {
		// (for a folder too, the one it is in: where the next is looked for)
		auto* used = new Used{a->kind, DataFolder::fromUtf8(files[0]).parent_path()};
		// (settings are read and written by the game's own thread alone)
		if (!SDL_RunOnMainThread(Remember, used, false))
			delete used;
	}
	a->callback(a->data, files, filter);
}

// developer aid: OPENC2E_TEST_FILE_DIALOG=PATH answers every dialog with that
// path at once, and prints where it would have started
bool testAnswer(Asked* a) {
	const char* path = devenv("OPENC2E_TEST_FILE_DIALOG");
	if (!path)
		return false;
	fmt::print("* FILE DIALOG {}: starts at \"{}\", answered {}\n", a->kind, a->start, path);
	const char* files[] = {path, nullptr};
	Answered(a, files, 0);
	return true;
}

bool there(const fs::path& folder) {
	std::error_code ec;
	return !folder.empty() && fs::is_directory(folder, ec);
}

} // namespace

fs::path startIn(const std::string& kind, const fs::path& first) {
	const fs::path same = DataFolder::fromUtf8(readPlayerSetting("folder-" + kind));
	if (there(same))
		return same;
	if (there(first))
		return first;
	const fs::path any = DataFolder::fromUtf8(readPlayerSetting("folder-last"));
	return there(any) ? any : fs::path();
}

void remember(const std::string& kind, const fs::path& folder) {
	if (!there(folder))
		return;
	const std::string f = DataFolder::utf8(folder);
	for (const std::string& key : {"folder-" + kind, std::string("folder-last")})
		if (readPlayerSetting(key) != f)
			writePlayerSetting(key, f);
}

void open(const std::string& kind, SDL_DialogFileCallback callback, void* data, const SDL_DialogFileFilter* filters, int count, bool many, const fs::path& first) {
	auto* a = new Asked{kind, DataFolder::utf8(startIn(kind, first)), callback, data};
	if (!testAnswer(a))
		SDL_ShowOpenFileDialog(Answered, a, ImGuiUtils::DialogParent(), UiLanguage::filters(filters, count), count, a->start.empty() ? nullptr : a->start.c_str(), many);
}

void openFolder(const std::string& kind, SDL_DialogFileCallback callback, void* data) {
	auto* a = new Asked{kind, DataFolder::utf8(startIn(kind)), callback, data};
	if (!testAnswer(a))
		SDL_ShowOpenFolderDialog(Answered, a, ImGuiUtils::DialogParent(), a->start.empty() ? nullptr : a->start.c_str(), false);
}

void save(const std::string& kind, SDL_DialogFileCallback callback, void* data, const SDL_DialogFileFilter* filters, int count, const std::string& name, const fs::path& first) {
	fs::path folder = startIn(kind, first);
	if (folder.empty())
		if (const char* documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS))
			folder = DataFolder::fromUtf8(documents);
	auto* a = new Asked{kind, DataFolder::utf8(folder / DataFolder::fromUtf8(name)), callback, data};
	if (!testAnswer(a))
		SDL_ShowSaveFileDialog(Answered, a, ImGuiUtils::DialogParent(), UiLanguage::filters(filters, count), count, a->start.c_str());
}

} // namespace FileDialogs

/* vim: set noet: */
