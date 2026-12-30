/*
 *  FilesPreferences.cpp
 *  Zeetures: File > Preferences > Files, the move between folders, and the
 *  first start's question of where to keep things
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#include "FilesPreferences.h"
#include "UiLanguage.h"

#include "DataFolder.h"
#include "Engine.h"
#include "GameFolder.h"
#include "ImGuiUtils.h"
#include "PathResolver.h"
#include "UiLanguageBoxes.h"
#include "World.h"
#include "WorldChooser.h"
#include "WorldSave.h"
#include "common/backend/Backend.h"
#include "common/backend/BackendEvent.h"
#include "common/devenv.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_messagebox.h>
#include <algorithm>
#include <atomic>
#include <functional>
#include <chrono>
#include <cstdio>
#include <fmt/core.h>
#include <imgui.h>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using DataFolder::Where;

namespace Openc2eImgui {

namespace {

std::string u8(const fs::path& p) {
	return DataFolder::utf8(p);
}

const ImVec4 kWarn(0.9f, 0.55f, 0.3f, 1.0f);

// ---- the size, added up away from the game's own thread ------------------------

struct SizeResult {
	bool have = false, running = false;
	std::uintmax_t total = 0;
	std::vector<std::pair<std::string, std::uintmax_t>> parts; // biggest first, "the rest" last
	std::chrono::steady_clock::time_point when;
};
struct SizeScan {
	std::mutex m;
	SizeResult r;
};
std::shared_ptr<SizeScan> s_size = std::make_shared<SizeScan>();

std::uintmax_t folderSize(const fs::path& p) {
	std::error_code ec;
	if (fs::is_regular_file(p, ec)) {
		auto n = fs::file_size(p, ec);
		return ec ? 0 : n;
	}
	std::uintmax_t n = 0;
	fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end;
	for (; !ec && it != end; it.increment(ec)) {
		std::error_code e2;
		if (it->is_regular_file(e2)) {
			auto s = it->file_size(e2);
			if (!e2)
				n += s;
		}
	}
	return n;
}

void forEachEntry(const fs::path& dir, const std::function<void(const fs::directory_entry&)>& f) {
	std::error_code ec;
	fs::directory_iterator it(dir, ec), end;
	for (; !ec && it != end; it.increment(ec))
		f(*it);
}

void startSizeScan() {
	{
		std::lock_guard<std::mutex> l(s_size->m);
		if (s_size->r.running)
			return;
		s_size->r.running = true;
	}
	fs::path base, backups;
	try {
		base = storageBaseDirectory();
		backups = DataFolder::chosenBackupsFolder();
	} catch (std::exception&) {
	}
	const std::string game = engine.getGameName();
	auto scan = s_size;
	std::thread([scan, base, backups, game] {
		std::map<std::string, std::uintmax_t> parts;
		std::uintmax_t rest = 0;
		forEachEntry(base, [&](const fs::directory_entry& e) {
			std::error_code ec;
			if (!DataFolder::isOurs(e.path().filename()))
				return; // (another game's, in Documents\My Games)
			if (e.is_directory(ec) && u8(e.path().filename()) == game) {
				forEachEntry(e.path(), [&](const fs::directory_entry& g) {
					std::error_code e2;
					std::uintmax_t n = folderSize(g.path());
					if (g.is_directory(e2)) {
						std::string name = u8(g.path().filename());
						parts[backups.empty() && name == "Backups" ? "World backups" : name] += n;
					} else
						rest += n;
				});
			} else
				rest += folderSize(e.path());
		});
		if (!backups.empty())
			parts["World backups"] += folderSize(backups);
		SizeResult r;
		std::vector<std::pair<std::string, std::uintmax_t>> v(parts.begin(), parts.end());
		std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
		for (size_t i = 0; i < v.size(); i++) {
			r.total += v[i].second;
			if (i < 4 && v[i].second > 0)
				r.parts.push_back(v[i]);
			else
				rest += v[i].second;
		}
		r.total += rest;
		if (rest > 0)
			r.parts.push_back({"the rest", rest});
		r.have = true;
		r.when = std::chrono::steady_clock::now();
		std::lock_guard<std::mutex> l(scan->m);
		scan->r = r;
	}).detach();
}

SizeResult sizeNow() {
	std::lock_guard<std::mutex> l(s_size->m);
	return s_size->r;
}

void forgetSize() {
	std::lock_guard<std::mutex> l(s_size->m);
	if (!s_size->r.running)
		s_size->r.have = false;
}

std::string sizeLine(const SizeResult& r) {
	std::string s = fmt::format("{} in all", DataFolder::sizeText(r.total));
	for (size_t i = 0; i < r.parts.size(); i++)
		s += fmt::format("{}{} {}", i == 0 ? ": " : ", ", r.parts[i].first, DataFolder::sizeText(r.parts[i].second));
	return s + ".";
}

// ---- the folder chooser (its answer comes in a callback) --------------------------

enum Asking {
	ASK_NONE,
	ASK_DATA,
	ASK_BACKUPS,
	ASK_WELCOME,
};
struct Chooser {
	std::mutex m;
	int what = ASK_NONE; // waiting for an answer to this
	bool done = false, failed = false;
	fs::path folder;
};
Chooser s_chooser;

void SDLCALL onChosen(void*, const char* const* filelist, int) {
	std::lock_guard<std::mutex> l(s_chooser.m);
	if (!filelist)
		s_chooser.failed = true;
	else if (filelist[0])
		s_chooser.folder = DataFolder::fromUtf8(filelist[0]);
	s_chooser.done = true;
}

void chooseFolder(int what, const fs::path& start) {
	{
		std::lock_guard<std::mutex> l(s_chooser.m);
		if (s_chooser.what != ASK_NONE)
			return;
		s_chooser.what = what;
		s_chooser.done = s_chooser.failed = false;
		s_chooser.folder.clear();
	}
	std::string s = u8(start);
	std::error_code ec;
	SDL_ShowOpenFolderDialog(onChosen, nullptr, ImGuiUtils::DialogParent(), !s.empty() && fs::is_directory(start, ec) ? s.c_str() : nullptr, false);
}

// the chooser's answer for what, once there is one
bool chooserAnswer(int what, fs::path& folder, bool& failed) {
	std::lock_guard<std::mutex> l(s_chooser.m);
	if (s_chooser.what != what || !s_chooser.done)
		return false;
	s_chooser.what = ASK_NONE;
	folder = s_chooser.folder;
	failed = s_chooser.failed;
	return true;
}

void openFolder(const fs::path& p) {
	std::string url;
	const auto g = p.generic_u8string();
	for (char ch : std::string(g.begin(), g.end())) {
		if (ch == ' ' || ch == '%' || ch == '#' || ch == '?')
			url += fmt::format("%{:02X}", (unsigned char)ch);
		else
			url += ch;
	}
	// (a Windows path starts with its drive: file:///C:/...)
	SDL_OpenURL(((url.empty() || url[0] != '/' ? "file:///" : "file://") + url).c_str());
}

// ---- the move -------------------------------------------------------------------

struct Worker {
	DataFolder::Progress progress;
	DataFolder::Plan plan;
	DataFolder::Made made;
	std::atomic<bool> finished{false};
	bool ok = false;
	std::string err;
};

enum Stage {
	STAGE_NONE,
	STAGE_ASK,
	STAGE_RUNNING,
	STAGE_FAILED,
	STAGE_DONE,
};

struct Job {
	Stage stage = STAGE_NONE;
	bool popupOpen = false; // its window opened (OpenPopup) for this stage
	bool backups = false; // the world backups only
	fs::path from, target;
	bool toUsual = false; // the data, back to the usual place
	bool toDefault = false; // the backups, back to the folder above
	bool fromDefault = false; // the backups, from the folder above
	bool holds = false; // the target holds Zeetures' things (backups: anything)
	std::string problem; // why it can't be moved there (shown, Cancel only)
	std::string error, note;
	std::shared_ptr<Worker> worker;
	bool wasPaused = false;
	const char* iniWas = nullptr;
	bool settled = true; // pause, saving and the layout file as they were (false while a data move holds them)
};
Job s_job;

void setStage(Stage s) {
	s_job.stage = s;
	s_job.popupOpen = false;
}

// back as before the move started (it failed or was stopped)
void settle() {
	if (s_job.settled)
		return;
	s_job.settled = true;
	if (!s_job.backups) {
		DataFolder::setMoving(false);
		world.paused = s_job.wasPaused;
		ImGui::GetIO().IniFilename = s_job.iniWas;
	}
}

void openAsk(bool backups, const fs::path& chosen, bool special) {
	if (s_job.stage == STAGE_RUNNING)
		return;
	s_job = Job{};
	s_job.backups = backups;
	try {
		if (!backups) {
			s_job.from = DataFolder::base();
			s_job.toUsual = special;
			s_job.target = special ? DataFolder::usualBase() : DataFolder::targetFor(chosen);
			s_job.holds = DataFolder::holdsData(s_job.target);
		} else {
			s_job.from = DataFolder::worldBackupsFolder();
			s_job.toDefault = special;
			s_job.target = special ? DataFolder::defaultBackupsFolder() : chosen;
			s_job.holds = !DataFolder::isEmptyFolder(s_job.target);
			s_job.fromDefault = s_job.from == DataFolder::defaultBackupsFolder();
		}
	} catch (std::exception& e) {
		s_job.problem = e.what();
	}
	// (the quick checks of the move, so the dialog can say so at once; files
	// of the same names already there are found by the move itself, which
	// then copies nothing)
	std::string err;
	if (s_job.problem.empty() && !DataFolder::checkTarget(s_job.from, s_job.target, err))
		s_job.problem = err;
	if (s_job.problem.empty() && DataFolder::holdsUnfinishedCopy(s_job.target))
		s_job.problem = fmt::format("{} holds a copy that did not finish (Zeetures closed part way through a move). Delete that folder, or choose another.", u8(s_job.target));
	// (backups of their own inside Zeetures' folder would be left behind,
	// pointed at, when that folder moves)
	if (s_job.problem.empty() && backups && !special && !DataFolder::checkTarget(DataFolder::base(), s_job.target, err))
		s_job.problem = fmt::format("{} is in Zeetures' own folder. Choose a folder outside it, or keep the backups in the folder above.", u8(s_job.target));
	setStage(STAGE_ASK);
	fmt::print("* Files: asked to move {} from {} to {}{}\n", backups ? "the world backups" : "everything", u8(s_job.from), u8(s_job.target),
		s_job.problem.empty() ? "" : " (" + s_job.problem + ")");
}

void startMove() {
	s_job.settled = false;
	s_job.error.clear();
	if (!s_job.backups) {
		// the world saved first, then nothing more saved until it is done
		if (!engine.currentworlddir.empty()) {
			std::string err;
			if (!WorldSave::SaveWorldState(engine.currentworlddir, err)) {
				s_job.error = "The world could not be saved first, so nothing was moved: " + err;
				s_job.settled = true;
				setStage(STAGE_FAILED);
				return;
			}
		}
		s_job.wasPaused = world.paused;
		world.paused = true;
		DataFolder::setMoving(true);
		s_job.iniWas = ImGui::GetIO().IniFilename;
		ImGui::GetIO().IniFilename = nullptr; // (the kits' layout was saved with the world)
		std::fflush(stdout);
		std::fflush(stderr);
	}
	auto w = std::make_shared<Worker>();
	s_job.worker = w;
	const fs::path from = s_job.from, to = s_job.target;
	const DataFolder::Take take = s_job.backups ? DataFolder::Take::EVERYTHING : DataFolder::Take::OURS;
	std::thread([w, from, to, take] {
		if (DataFolder::makePlan(from, to, {DataFolder::kPointerName, DataFolder::kLeftoversName}, w->plan, w->err, take))
			w->ok = DataFolder::copyAndCheck(w->plan, w->progress, w->made, w->err);
		w->finished = true;
	}).detach();
	setStage(STAGE_RUNNING);
	fmt::print("* Files: moving {} from {} to {}\n", s_job.backups ? "the world backups" : "everything", u8(from), u8(to));
}

void failed(const std::string& why) {
	s_job.error = why;
	settle();
	setStage(STAGE_FAILED);
	fmt::print("* Files: the move did not finish: {}\n", why);
}

// the copy is made and checked: switch over
void finishMove() {
	auto w = s_job.worker;
	if (!w->ok)
		return failed(w->err);
	std::string err;
	if (s_job.backups) {
		if (!DataFolder::setChosenBackupsFolder(s_job.toDefault ? fs::path() : s_job.target, err)) {
			DataFolder::undo(w->made);
			return failed(err);
		}
		// nothing is open in the old backups: removed now (and the usual
		// Backups folder itself, left empty; a folder the player chose stays)
		DataFolder::Removal r = DataFolder::removeOld(w->plan, s_job.fromDefault);
		s_job.note = fmt::format("World backups are now kept in {}.", s_job.toDefault ? "the folder above" : u8(s_job.target));
		if (!r.kept.empty())
			s_job.note += fmt::format("\n{} old file{} could not be removed from {}.", r.kept.size(), r.kept.size() == 1 ? "" : "s", u8(s_job.from));
		fmt::print("* Files: world backups moved to {} ({} files; {} old copies removed, {} kept)\n", u8(s_job.target), w->plan.files.size(), r.removed, r.kept.size());
		settle();
		forgetSize();
		setStage(STAGE_DONE);
		return;
	}
	// the list of old copies, for the next start to remove; then the pointer
	if (!DataFolder::writeLeftovers(w->plan, err)) {
		std::error_code ec;
		fs::remove(s_job.target / DataFolder::kLeftoversName, ec);
		DataFolder::undo(w->made);
		return failed(err);
	}
	if (!DataFolder::writePointer(DataFolder::pointerFile(), s_job.toUsual ? fs::path() : s_job.target, err)) {
		std::error_code ec;
		fs::remove(s_job.target / DataFolder::kLeftoversName, ec);
		DataFolder::undo(w->made);
		return failed(err);
	}
	fmt::print("* Files: everything is now kept in {} ({} files, {} checked); starting again from there\n", u8(s_job.target), w->plan.files.size(), DataFolder::sizeText(w->plan.bytes));
	// (saved already; the old folder is not saved into again)
	engine.autosave = false;
	RelaunchIntoWorld(engine.currentworld);
}

void useAsItIs() {
	std::string err;
	if (s_job.backups) {
		if (!DataFolder::setChosenBackupsFolder(s_job.toDefault ? fs::path() : s_job.target, err))
			return failed(err);
		s_job.note = fmt::format("World backups are now kept in {}.", s_job.toDefault ? "the folder above" : u8(s_job.target));
		forgetSize();
		setStage(STAGE_DONE);
		return;
	}
	if (!DataFolder::writePointer(DataFolder::pointerFile(), s_job.toUsual ? fs::path() : s_job.target, err))
		return failed(err);
	// (this world opens again if the folder has it; else the world chooser)
	std::error_code ec;
	std::string name = engine.currentworld;
	if (name.empty() || !fs::is_directory(s_job.target / engine.getGameName() / "Worlds" / name, ec))
		name.clear();
	fmt::print("* Files: now using {} as it is; starting again from there\n", u8(s_job.target));
	RelaunchIntoWorld(name);
}

// a press of one of the dialog's buttons, by a click or a director's cue
std::string s_testPress;

bool pressed(const char* label, const char* testName, bool enabled = true) {
	ImGui::BeginDisabled(!enabled);
	bool p = ImGui::Button(label);
	ImGui::EndDisabled();
	if (enabled && s_testPress == testName) {
		s_testPress.clear();
		p = true;
	}
	return p;
}

void drawAsk() {
	const bool b = s_job.backups;
	const std::string where = b && s_job.toDefault ? "the folder above" : u8(s_job.target);
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 44);
	if (b)
		ImGui::TextWrapped("Keep world backups in  %s  from now on?", where.c_str());
	else if (s_job.toUsual)
		ImGui::TextWrapped("Keep everything in the usual place,  %s,  from now on?", where.c_str());
	else
		ImGui::TextWrapped("Keep everything in  %s  from now on?", where.c_str());
	ImGui::Spacing();
	if (!s_job.problem.empty()) {
		ImGui::TextColored(kWarn, "%s", s_job.problem.c_str());
		ImGui::Spacing();
		if (pressed("Cancel", "cancel") || pressed("OK", "ok"))
			setStage(STAGE_NONE);
		ImGui::PopTextWrapPos();
		return;
	}
	// (backups in a folder the player chose, which may hold other things, are
	// not moved out of it: nothing tells them from the rest)
	if (b && !s_job.fromDefault) {
		ImGui::TextDisabled("What is in %s now stays there.", u8(s_job.from).c_str());
		ImGui::Spacing();
		if (pressed("Keep them there", "move"))
			useAsItIs();
		ImGui::SameLine();
		if (pressed("Cancel", "cancel"))
			setStage(STAGE_NONE);
		ImGui::PopTextWrapPos();
		return;
	}
	SizeResult sz = sizeNow();
	if (b)
		ImGui::TextDisabled("The backups are copied there and checked, file by file; then the old copies are removed.");
	else
		ImGui::TextDisabled("%s copied there and checked, file by file; then the old copies are removed.",
			sz.have ? (DataFolder::sizeText(sz.total) + " is").c_str() : "Everything is");
	if (!b)
		ImGui::TextDisabled("Only Zeetures' own things are moved. Zeetures saves the world first and opens it again from the new place.");
	ImGui::TextDisabled("If anything goes wrong, nothing is removed and the old folder stays in use.");
	ImGui::Spacing();
	// (backups may go into a folder with other things in it; files of the
	// same names stop the move before anything is copied)
	const bool canMove = b || !s_job.holds;
	if (pressed("Move everything there", "move", canMove))
		startMove();
	if (!canMove && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("That folder holds Zeetures' things already: use it as it is, or choose an empty folder.");
	ImGui::SameLine();
	if (pressed("Use it as it is", "asis", s_job.holds))
		useAsItIs();
	if (!s_job.holds && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip(b ? "That folder is empty: there are no backups there to use." : "There are no Zeetures things in that folder to use.");
	ImGui::SameLine();
	if (pressed("Cancel", "cancel"))
		setStage(STAGE_NONE);
	ImGui::Spacing();
	if (b)
		ImGui::TextDisabled("Use it as it is: the folder already holds world backups; nothing is copied and the old folder is left alone.");
	else
		ImGui::TextDisabled("Use it as it is: the folder already holds Zeetures' things (another computer's, a copy on a USB stick); nothing is copied and the old folder is left alone.");
	ImGui::PopTextWrapPos();
}

void drawRunning() {
	auto w = s_job.worker;
	const int stage = w->progress.stage;
	const double total = (double)w->progress.total, done = (double)w->progress.done;
	ImGui::Text("%s to  %s", s_job.backups ? "Moving world backups" : "Moving Zeetures' things", u8(s_job.target).c_str());
	ImGui::Spacing();
	const float frac = total > 0 ? (float)std::min(1.0, done / total) : (stage >= 1 ? 1.0f : 0.0f);
	ImGui::ProgressBar(frac, ImVec2(ImGui::GetFontSize() * 30, 0));
	const std::uintmax_t half = w->progress.total / 2;
	if (stage == 0)
		ImGui::TextDisabled("Listing what there is...");
	else if (stage == 1)
		ImGui::TextDisabled("Copying: %s of %s (file %d of %d)", DataFolder::sizeText(std::min<std::uintmax_t>((std::uintmax_t)done, half)).c_str(), DataFolder::sizeText(half).c_str(), w->progress.files.load() + 1, w->progress.filesTotal.load());
	else
		ImGui::TextDisabled("Checking every copy against its original: file %d of %d", std::min(w->progress.files.load() + 1, w->progress.filesTotal.load()), w->progress.filesTotal.load());
	ImGui::Spacing();
	ImGui::BeginDisabled(w->progress.cancel);
	if (pressed("Stop", "cancel"))
		w->progress.cancel = true;
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Stops the move: what was copied is removed again, and the old folder stays in use.");
}

// developer aid: the folder chosen by a director's cue
struct TestChoice {
	bool pending = false, backups = false;
	std::string folder;
};
TestChoice s_testChoice;

} // namespace

void FilesTestChoose(bool backups, const std::string& folder) {
	s_testChoice = {true, backups, folder};
}

void FilesTestAnswer(const std::string& button) {
	s_testPress = button;
}

void PollFilesPreferences() {
	fs::path folder;
	bool chooserFailed = false;
	for (int what : {ASK_DATA, ASK_BACKUPS}) {
		if (!chooserAnswer(what, folder, chooserFailed))
			continue;
		if (chooserFailed)
			UiLanguage::simpleBox(SDL_MESSAGEBOX_ERROR, "Zeetures", fmt::format("This computer has no folder chooser Zeetures can use ({}).", SDL_GetError()).c_str(), ImGuiUtils::DialogParent());
		else if (!folder.empty())
			openAsk(what == ASK_BACKUPS, folder, false);
	}
	if (s_testChoice.pending) {
		s_testChoice.pending = false;
		const bool special = s_testChoice.folder == "usual";
		openAsk(s_testChoice.backups, special ? fs::path() : DataFolder::fromUtf8(s_testChoice.folder), special);
	}
	if (s_job.stage == STAGE_NONE)
		return;
	if (s_job.stage == STAGE_RUNNING && s_job.worker && s_job.worker->finished) {
		finishMove(); // (a data move ends by starting Zeetures again)
	}
	static const char* const titles[] = {"", "Move Zeetures' things?###filesmove", "Moving###filesmove-run", "The move did not finish###filesmove-failed", "Moved###filesmove-done"};
	const char* title = titles[s_job.stage];
	if (s_job.backups && s_job.stage == STAGE_ASK)
		title = "Move world backups?###filesmove";
	if (!s_job.popupOpen) {
		ImGui::OpenPopup(title);
		s_job.popupOpen = true;
	}
	ImGuiIO& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
		return;
	switch (s_job.stage) {
		case STAGE_ASK:
			drawAsk();
			break;
		case STAGE_RUNNING:
			drawRunning();
			break;
		case STAGE_FAILED:
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
			ImGui::TextColored(kWarn, "%s", s_job.error.c_str());
			ImGui::Spacing();
			ImGui::TextWrapped("Nothing was removed: Zeetures still keeps %s in %s.", s_job.backups ? "world backups" : "everything",
				s_job.backups ? u8(s_job.from).c_str() : u8(DataFolder::base()).c_str());
			ImGui::PopTextWrapPos();
			if (pressed("OK", "ok"))
				setStage(STAGE_NONE);
			break;
		case STAGE_DONE:
			ImGui::TextUnformatted(s_job.note.c_str());
			if (pressed("OK", "ok"))
				setStage(STAGE_NONE);
			break;
		default:
			break;
	}
	if (s_job.stage == STAGE_NONE || !s_job.popupOpen)
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

void DrawFilesPreferences() {
	const Where w = DataFolder::where();
	const bool busy = s_job.stage == STAGE_RUNNING;
	fs::path base;
	try {
		base = storageBaseDirectory();
	} catch (std::exception& e) {
		ImGui::TextColored(kWarn, "%s", e.what());
		return;
	}
	const float field = ImGui::GetFontSize() * 24;

	ImGui::SeparatorText("Where Zeetures keeps your things");
	ImGui::TextDisabled("Worlds, backups, eggs, imported breeds and objects, pictures, preferences.");
	std::string shown = u8(base);
	ImGui::SetNextItemWidth(field);
	ImGui::InputText("##datafolder", shown.data(), shown.size() + 1, ImGuiInputTextFlags_ReadOnly);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", shown.c_str());
	ImGui::SameLine();
	ImGui::BeginDisabled(busy || w == Where::PORTABLE || w == Where::USUAL_THIS_TIME);
	if (ImGui::Button("Change..."))
		chooseFolder(ASK_DATA, base.parent_path());
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip(w == Where::PORTABLE ? "Zeetures is portable: it keeps everything in zeetures-data, beside the program.\nTake that folder away (with Zeetures closed) to keep things elsewhere."
							   : w == Where::USUAL_THIS_TIME ? "Start Zeetures with your own folder there to change this."
															 : "Choose another folder for everything: it is copied there and checked, then the old copies are removed.");
	ImGui::SameLine();
	if (ImGui::Button("Open folder"))
		openFolder(base);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Shows the folder in your file manager.");
	if (w == Where::CHOSEN) {
		fs::path usual;
		try {
			usual = DataFolder::usualBase();
		} catch (std::exception&) {
		}
		ImGui::TextDisabled("The usual place is %s.", u8(usual).c_str());
		ImGui::SameLine();
		ImGui::BeginDisabled(busy);
		if (ImGui::SmallButton("Move back there"))
			openAsk(false, fs::path(), true);
		ImGui::EndDisabled();
	} else if (w == Where::PORTABLE) {
		ImGui::TextDisabled("Portable: kept beside the program, so it travels with it.");
	} else if (w == Where::USUAL_THIS_TIME) {
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + field * 1.6f);
		ImGui::TextColored(kWarn, "Your own folder, %s, could not be found when Zeetures started, so the usual place is used this time.", u8(DataFolder::missingFolder()).c_str());
		ImGui::PopTextWrapPos();
	}
	// the size, added up away from the game (again after half a minute)
	{
		SizeResult r = sizeNow();
		if (!r.running && (!r.have || std::chrono::steady_clock::now() - r.when > std::chrono::seconds(30)))
			startSizeScan();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + field * 1.6f);
		if (r.have)
			ImGui::TextDisabled("%s", sizeLine(r).c_str());
		else
			ImGui::TextDisabled("Adding up the size...");
		ImGui::PopTextWrapPos();
	}

	ImGui::SeparatorText("World backups");
	const fs::path chosenB = DataFolder::chosenBackupsFolder();
	std::string bshown = chosenB.empty() ? UiLanguage::shown("In the folder above") : u8(chosenB);
	ImGui::SetNextItemWidth(field);
	ImGui::InputText("##backupsfolder", bshown.data(), bshown.size() + 1, ImGuiInputTextFlags_ReadOnly);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", u8(DataFolder::worldBackupsFolder()).c_str());
	ImGui::SameLine();
	ImGui::BeginDisabled(busy || w == Where::USUAL_THIS_TIME);
	if (ImGui::Button("Somewhere else..."))
		chooseFolder(ASK_BACKUPS, chosenB.empty() ? base.parent_path() : chosenB);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Keep world backups in a folder of their own, on another drive, say.");
	if (!chosenB.empty()) {
		ImGui::SameLine();
		if (ImGui::Button("Back in the folder above"))
			openAsk(true, fs::path(), true);
	}
	ImGui::EndDisabled();
	ImGui::TextDisabled("Another drive keeps them safe if this one fails.");

	ImGui::SeparatorText("The Creatures 2 game folder");
	std::string gshown = u8(GameFolder::currentFolder());
	ImGui::SetNextItemWidth(field);
	ImGui::InputText("##gamefolder", gshown.data(), gshown.size() + 1, ImGuiInputTextFlags_ReadOnly);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", gshown.c_str());
	ImGui::SameLine();
	if (ImGui::Button("Choose another..."))
		GameFolder::chooseAnother(SDL_GetKeyboardFocus());
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Choose another Creatures 2 folder for the next start (the chooser opens at the one in use).");
	ImGui::TextDisabled("Only read, never changed: the game's own pictures, sounds and scripts.");
}

// ---- the first start ---------------------------------------------------------------

namespace {

// The answer to the first start's question: everything made so far (the
// log, the remembered game folder) goes to the place chosen. "" if done.
std::string keepThingsIn(const fs::path& target, Where w) {
	std::string err;
	const fs::path from = DataFolder::base();
	if (w == Where::CHOSEN && DataFolder::holdsData(target)) {
		// another computer's things, a copy on a USB stick: used as they are
		if (!DataFolder::writePointer(DataFolder::pointerFile(), target, err))
			return err;
		DataFolder::switchBase(target, w);
		DataFolder::moveLogTo(target);
		fmt::print("* Zeetures folder: {} (chosen at the first start, used as it is)\n", u8(target));
		std::fflush(stdout);
		return "";
	}
	DataFolder::Plan plan;
	if (!DataFolder::makePlan(from, target, {DataFolder::kPointerName, DataFolder::kLeftoversName, "zeetures-log.txt", "zeetures-log-previous.txt", "zeetures-crash.dmp"}, plan, err))
		return err;
	DataFolder::Progress progress;
	DataFolder::Made made;
	if (!DataFolder::copyAndCheck(plan, progress, made, err)) {
		if (w == Where::PORTABLE)
			err = fmt::format("Zeetures can't keep things beside the program, in {}: {}", u8(target.parent_path()), err);
		return err;
	}
	if (w == Where::CHOSEN && !DataFolder::writePointer(DataFolder::pointerFile(), target, err)) {
		DataFolder::undo(made);
		return err;
	}
	DataFolder::switchBase(target, w);
	DataFolder::moveLogTo(target);
	DataFolder::removeOld(plan, false);
	// portable on a computer that had nothing of Zeetures' before: the usual
	// place this start made goes again (our own files, then the folder if
	// that leaves it empty)
	if (w == Where::PORTABLE && DataFolder::usualMadeThisRun()) {
		std::vector<fs::path> ours;
		forEachEntry(from, [&](const fs::directory_entry& e) {
			if (DataFolder::isOurs(e.path().filename()))
				ours.push_back(e.path());
		});
		std::error_code ec;
		for (auto& p : ours)
			fs::remove_all(p, ec);
		fs::remove(from, ec);
	}
	fmt::print("* Zeetures folder: {} ({} at the first start)\n", u8(target), w == Where::PORTABLE ? "portable, chosen" : "chosen");
	std::fflush(stdout);
	return "";
}

} // namespace

bool RunWelcome() {
	enum { KEEP_USUAL,
		KEEP_ELSEWHERE,
		KEEP_PORTABLE };
	int choice = KEEP_USUAL;
	std::string elsewhere, error;
	bool quit = false, done = false;
	fs::path usual, portable = DataFolder::portableFolder();
	try {
		usual = DataFolder::usualBase();
	} catch (std::exception&) {
	}
	// developer aids: OPENC2E_TEST_WELCOME="usual", "portable" or a folder
	// answers it, or "ask", which leaves it there (after OPENC2E_TEST_WELCOME_SHOT=FILE.bmp, a picture of it)
	const char* testAnswer = devenv("OPENC2E_TEST_WELCOME");
	if (testAnswer && std::string(testAnswer) == "ask")
		testAnswer = nullptr; // (it stays, to be looked at: UiTour.h)
	const char* testShot = devenv("OPENC2E_TEST_WELCOME_SHOT");
	int frames = 0;
	auto apply = [&]() {
		error.clear();
		if (choice == KEEP_USUAL)
			return true;
		fs::path target;
		Where w = Where::CHOSEN;
		if (choice == KEEP_PORTABLE) {
			if (portable.empty()) {
				error = "Zeetures can't tell where the program is on this computer.";
				return false;
			}
			target = portable;
			w = Where::PORTABLE;
		} else {
			std::string t = elsewhere;
			t.erase(0, t.find_first_not_of(" \t"));
			t.erase(t.find_last_not_of(" \t") + 1);
			if (t.empty()) {
				error = "Choose a folder first.";
				return false;
			}
			fs::path chosen = DataFolder::fromUtf8(t);
			if (!chosen.is_absolute()) {
				error = "Give the whole path of the folder, or press Choose...";
				return false;
			}
			target = DataFolder::targetFor(chosen);
		}
		error = keepThingsIn(target, w);
		return error.empty();
	};
	get_backend()->run([&] {
		BackendEvent e;
		while (get_backend()->pollEvent(e)) {
			if (e.type == eventquit)
				quit = true;
		}
		if (quit)
			return false;
		get_backend()->getMainRenderTarget()->renderClear();
		fs::path folder;
		bool chooserFailed = false;
		if (chooserAnswer(ASK_WELCOME, folder, chooserFailed) && !folder.empty()) {
			elsewhere = u8(folder);
			choice = KEEP_ELSEWHERE;
		}
		ImGuiIO& io = ImGui::GetIO();
		ImGui::SetNextFrameWantCaptureMouse(true); // (there is no hand yet)
		ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGuiUtils::KeepInGameWindow();
		ImGui::Begin("Welcome to Zeetures", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::TextUnformatted("Where should Zeetures keep your worlds and files?");
		ImGui::Spacing();
		ImGui::RadioButton("The usual place:", &choice, KEEP_USUAL);
		ImGui::SameLine();
		ImGui::TextDisabled("%s", u8(usual).c_str());
		ImGui::RadioButton("Somewhere else:", &choice, KEEP_ELSEWHERE);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
		char buf[1024];
		std::snprintf(buf, sizeof buf, "%s", elsewhere.c_str());
		if (ImGui::InputText("##elsewhere", buf, sizeof buf)) {
			elsewhere = buf;
			choice = KEEP_ELSEWHERE;
		}
		ImGui::SameLine();
		if (ImGui::Button("Choose..."))
			chooseFolder(ASK_WELCOME, usual.parent_path());
		ImGui::RadioButton("Beside the program (portable: a USB stick you play from)", &choice, KEEP_PORTABLE);
		if (choice == KEEP_PORTABLE && !portable.empty())
			ImGui::TextDisabled("     %s", u8(portable).c_str());
		ImGui::Spacing();
		if (!GameFolder::currentFolder().empty())
			ImGui::TextDisabled("Creatures 2 is played from %s.", u8(GameFolder::currentFolder()).c_str());
		ImGui::TextDisabled("Both can be changed later in File > Preferences > Files.");
		if (!error.empty()) {
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
			ImGui::TextColored(kWarn, "%s", error.c_str());
			ImGui::PopTextWrapPos();
		}
		ImGui::Spacing();
		bool go = ImGui::Button("Continue");
		ImGui::SameLine();
		if (ImGui::Button("Quit"))
			quit = true;
		ImGui::End();
		frames++;
		if (testShot && frames == 20)
			get_backend()->requestScreenshot(testShot);
		if (testAnswer && frames == 40) {
			const std::string a = testAnswer;
			if (a == "portable")
				choice = KEEP_PORTABLE;
			else if (a != "usual" && a != "1") {
				choice = KEEP_ELSEWHERE;
				elsewhere = a;
			}
			go = true;
		}
		if (go && apply())
			done = true;
		if (go && !error.empty())
			fmt::print("* Welcome: {}\n", error);
		if (testAnswer && frames > 60 && !done)
			quit = true; // (a test's answer that did not work: give up)
		return !done && !quit;
	});
	return done;
}

} // namespace Openc2eImgui
