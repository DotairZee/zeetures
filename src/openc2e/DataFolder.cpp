/*
 *  DataFolder.cpp
 *  Zeetures: where the player's worlds and files are kept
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

#include "DataFolder.h"

#include "PathResolver.h"
#include "UiLanguageBoxes.h"
#include "common/devenv.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fmt/core.h>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace DataFolder {

std::string utf8(const fs::path& p) {
	auto s = p.u8string();
	return std::string(s.begin(), s.end());
}

fs::path fromUtf8(const std::string& s) {
	return fs::path(std::u8string(s.begin(), s.end()));
}

namespace {

bool isDir(const fs::path& p) {
	std::error_code ec;
	return !p.empty() && fs::is_directory(p, ec);
}

bool there(const fs::path& p) {
	std::error_code ec;
	return !p.empty() && fs::exists(p, ec);
}

FILE* openFile(const fs::path& p, const char* mode) {
#ifdef _WIN32
	std::wstring m(mode, mode + std::strlen(mode));
	return _wfopen(p.c_str(), m.c_str());
#else
	return std::fopen(p.c_str(), mode);
#endif
}

// written out to the disk, not only handed to the system (a copy is then
// really there before the old one is removed)
bool syncFile(FILE* f) {
	if (std::fflush(f) != 0)
		return false;
#ifdef _WIN32
	return _commit(_fileno(f)) == 0;
#else
	return fsync(fileno(f)) == 0;
#endif
}

// the logs, at the top of a base folder: copied if the destination has none,
// and removed afterwards whatever their size (this run goes on writing them)
bool isLogName(const fs::path& rel) {
	if (rel.has_parent_path())
		return false;
	const std::string n = utf8(rel);
	return n == "zeetures-log.txt" || n == "zeetures-log-previous.txt" || n == "zeetures-crash.dmp";
}

// the path made absolute, with links and dots resolved as far as it exists,
// and no separator at the end
fs::path normal(const fs::path& p) {
	std::error_code ec;
	fs::path a = fs::absolute(p, ec);
	if (ec)
		a = p;
	fs::path r = fs::weakly_canonical(a, ec);
	if (ec)
		r = a.lexically_normal();
	if (!r.has_filename() && r.has_relative_path())
		r = r.parent_path();
	return r;
}

bool sameName(const fs::path& a, const fs::path& b) {
#ifdef _WIN32
	// (Windows' names are the same in either case)
	std::string x = utf8(a), y = utf8(b);
	if (x.size() != y.size())
		return false;
	for (size_t i = 0; i < x.size(); i++)
		if (std::tolower((unsigned char)x[i]) != std::tolower((unsigned char)y[i]))
			return false;
	return true;
#else
	return a == b;
#endif
}

// whether inner is outer or inside it (both normal())
bool inside(const fs::path& inner, const fs::path& outer) {
	auto i = inner.begin();
	for (auto o = outer.begin(); o != outer.end(); ++o, ++i) {
		if (o->empty())
			continue;
		if (i == inner.end() || !sameName(*i, *o))
			return false;
	}
	return true;
}

struct State {
	bool started = false;
	Resolved r;
	fs::path usual;
	bool noWelcome = false; // -d, --world or -n given: a developer's or a test's start
	bool usualMade = false;
	std::function<void(const fs::path&)> logMover;
	std::atomic<bool> moving{false};
	std::vector<std::string> notes; // said once the log is open
	bool backupsRead = false;
	fs::path backups; // the chosen backups folder, read once
};

State& state() {
	static State s;
	return s;
}

void ensureStarted() {
	State& s = state();
	if (s.started)
		return;
	s.started = true;
	try {
		s.usual = usualBase();
	} catch (std::exception&) {
		return; // (storageBaseDirectory reports it)
	}
	s.r = resolve(s.usual, programDirectory());
	if (!s.r.missing.empty())
		s.r.where = Where::USUAL_THIS_TIME;
}

} // namespace

// ---- small pieces ------------------------------------------------------------

fs::path readPointer(const fs::path& file) {
	std::ifstream in(file, std::ios::binary);
	std::string line;
	bool first = true;
	while (std::getline(in, line)) {
		if (first && line.rfind("\xEF\xBB\xBF", 0) == 0)
			line.erase(0, 3); // (a byte-order mark, as Notepad may write)
		first = false;
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		size_t start = line.find_first_not_of(" \t");
		if (start == std::string::npos || line[start] == '#')
			continue;
		return fromUtf8(line.substr(start));
	}
	return {};
}

bool writePointer(const fs::path& file, const fs::path& folder, std::string& err) {
	std::error_code ec;
	if (folder.empty()) {
		fs::remove(file, ec);
		if (ec) {
			err = fmt::format("Couldn't remove {}: {}", utf8(file), ec.message());
			return false;
		}
		return true;
	}
	fs::create_directories(file.parent_path(), ec);
	fs::path tmp = file;
	tmp += ".new";
	FILE* f = openFile(tmp, "wb");
	if (!f) {
		err = fmt::format("Couldn't write {}.", utf8(tmp));
		return false;
	}
	const std::string text = "# Where Zeetures keeps your worlds and files (File > Preferences > Files).\n"
							 "# Without this file, Zeetures keeps them in this folder, the usual place.\n" +
							 utf8(folder) + "\n";
	bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
	ok = syncFile(f) && ok;
	ok = std::fclose(f) == 0 && ok;
	if (ok)
		fs::rename(tmp, file, ec);
	if (!ok || ec) {
		std::error_code ec2;
		fs::remove(tmp, ec2);
		err = fmt::format("Couldn't write {}{}.", utf8(file), ec ? ": " + ec.message() : "");
		return false;
	}
	if (readPointer(file) != folder) {
		err = fmt::format("{} did not read back as it was written.", utf8(file));
		return false;
	}
	return true;
}

bool holdsData(const fs::path& folder) {
	return (isDir(folder / "Creatures 2") || isDir(folder / "Creatures 1")) && !holdsUnfinishedCopy(folder);
}

bool holdsUnfinishedCopy(const fs::path& folder) {
	return there(folder / kUnfinishedName);
}

bool isOurs(const fs::path& name) {
	// (the game folders holdsData looks for; openc2e's for other games stay,
	// where openc2e finds them)
	static const char* const names[] = {"Creatures 2", "Creatures 1", "game-folder.txt", kPointerName, kBackupsPointerName, kLeftoversName, kUnfinishedName,
		"zeetures-log.txt", "zeetures-log-previous.txt", "zeetures-crash.dmp"};
	return std::any_of(std::begin(names), std::end(names), [&](const char* n) { return sameName(name, fs::path(n)); });
}

bool isEmptyFolder(const fs::path& folder) {
	std::error_code ec;
	if (!isDir(folder))
		return true;
	return fs::directory_iterator(folder, ec) == fs::directory_iterator();
}

Resolved resolve(const fs::path& usual, const fs::path& programDir) {
	Resolved r;
	if (!programDir.empty() && isDir(programDir / kPortableName)) {
		r.base = programDir / kPortableName;
		r.where = Where::PORTABLE;
		return r;
	}
	fs::path chosen = readPointer(usual / kPointerName);
	if (!chosen.empty()) {
		if (isDir(chosen)) {
			r.base = chosen;
			r.where = Where::CHOSEN;
		} else {
			r.base = usual;
			r.where = Where::USUAL;
			r.missing = chosen;
		}
		return r;
	}
	r.base = usual;
	r.where = Where::USUAL;
	r.firstStart = !holdsData(usual);
	return r;
}

// ---- copy, check, switch, remove ---------------------------------------------

TestHooks& testHooks() {
	// (developer aid: OPENC2E_TEST_DATA_FAIL_AT=N, the Nth file of a move
	// fails to copy, to try the game's own failure path)
	static TestHooks h = [] {
		TestHooks t;
		if (const char* n = devenv("OPENC2E_TEST_DATA_FAIL_AT"))
			t.failCopyAt = std::atoi(n);
		return t;
	}();
	return h;
}

bool checkTarget(const fs::path& from, const fs::path& to, std::string& err) {
	if (to.empty()) {
		err = "No folder was chosen.";
		return false;
	}
	const fs::path f = normal(from), t = normal(to);
	if (inside(t, f) && inside(f, t)) {
		err = "That is the folder in use now.";
		return false;
	}
	if (inside(t, f)) {
		err = fmt::format("{} is inside the folder in use now. Choose a folder outside it.", utf8(to));
		return false;
	}
	if (inside(f, t)) {
		err = fmt::format("The folder in use now is inside {}. Choose another folder, or make a new one.", utf8(to));
		return false;
	}
	return true;
}

bool makePlan(const fs::path& from, const fs::path& to, const std::vector<std::string>& skipTop, Plan& plan, std::string& err, Take take) {
	plan = Plan{};
	plan.from = from;
	plan.to = to;
	if (!checkTarget(from, to, err))
		return false;
	if (holdsUnfinishedCopy(to)) {
		err = fmt::format("{} holds a copy that did not finish (Zeetures closed part way through a move). Delete that folder, or choose another.", utf8(to));
		return false;
	}
	if (!isDir(from))
		return true; // (nothing there yet: nothing to copy)
	std::error_code ec;
	fs::recursive_directory_iterator it(from, ec), end;
	if (ec) {
		err = fmt::format("Couldn't read {}: {}", utf8(from), ec.message());
		return false;
	}
	int conflicts = 0;
	fs::path firstConflict;
	for (; it != end; it.increment(ec)) {
		if (ec)
			break;
		const fs::path rel = it->path().lexically_relative(from);
		std::error_code e2;
		const bool isDirectory = it->is_directory(e2);
		if (it.depth() == 0 && ((take == Take::OURS && !isOurs(rel)) || std::find(skipTop.begin(), skipTop.end(), utf8(rel)) != skipTop.end() || utf8(rel) == kLeftoversName || utf8(rel) == kUnfinishedName)) {
			if (isDirectory)
				it.disable_recursion_pending();
			continue;
		}
		if (it->is_symlink(e2) && isDirectory) {
			err = fmt::format("{} is a link to another folder, which Zeetures can't move. Nothing was copied.", utf8(it->path()));
			return false;
		}
		if (isDirectory) {
			plan.dirs.push_back(rel);
			continue;
		}
		if (!it->is_regular_file(e2))
			continue; // (sockets and the like)
		const std::uintmax_t size = it->file_size(e2);
		if (e2) {
			err = fmt::format("Couldn't read {}: {}", utf8(it->path()), e2.message());
			return false;
		}
		if (there(to / rel)) {
			if (isLogName(rel)) {
				plan.skipped.push_back(rel);
				continue;
			}
			if (conflicts++ == 0)
				firstConflict = rel;
			continue;
		}
		plan.files.push_back(rel);
		plan.sizes.push_back(size);
		plan.bytes += size;
	}
	if (ec) {
		err = fmt::format("Couldn't read everything in {}: {}", utf8(from), ec.message());
		return false;
	}
	if (conflicts) {
		err = fmt::format("{} has a {} of its own{}. Nothing was copied.", utf8(to), utf8(firstConflict),
			conflicts > 1 ? fmt::format(" (and {} more files of the same names)", conflicts - 1) : "");
		return false;
	}
	return true;
}

void undo(const Made& made) {
	std::error_code ec;
	for (auto it = made.files.rbegin(); it != made.files.rend(); ++it)
		fs::remove(*it, ec);
	// (made parents first: undone children first; a folder that is not empty
	// is not ours alone and stays)
	for (auto it = made.dirs.rbegin(); it != made.dirs.rend(); ++it)
		fs::remove(*it, ec);
}

namespace {

// Makes d and any parents missing, noting each one made
bool makeDirs(const fs::path& d, Made& made) {
	std::vector<fs::path> chain;
	for (fs::path p = d; !p.empty() && !there(p); p = p.parent_path()) {
		chain.push_back(p);
		if (p == p.parent_path())
			break;
	}
	for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
		std::error_code ec;
		if (!fs::create_directory(*it, ec) && !isDir(*it))
			return false;
		made.dirs.push_back(*it);
	}
	return isDir(d);
}

// changes the copy (TestHooks::corruptAt)
void corrupt(const fs::path& p) {
	std::error_code ec;
	if (fs::file_size(p, ec) == 0 || ec) {
		if (FILE* f = openFile(p, "ab")) {
			std::fputc('!', f);
			std::fclose(f);
		}
		return;
	}
	if (FILE* f = openFile(p, "r+b")) {
		int c = std::fgetc(f);
		std::fseek(f, 0, SEEK_SET);
		std::fputc(c ^ 0x5a, f);
		std::fclose(f);
	}
}

} // namespace

bool copyAndCheck(const Plan& plan, Progress& pr, Made& made, std::string& err) {
	made = Made{};
	pr.total = plan.bytes * 2;
	pr.done = 0;
	pr.filesTotal = (int)plan.files.size();
	pr.files = 0;
	pr.stage = 1;
	auto fail = [&](const std::string& why) {
		err = why;
		undo(made);
		made = Made{};
		pr.stage = 3;
		return false;
	};
	std::error_code ec;
	// room for it all (with a little to spare)
	{
		fs::path probe = plan.to;
		while (!probe.empty() && !there(probe) && probe != probe.parent_path())
			probe = probe.parent_path();
		const fs::space_info sp = fs::space(probe, ec);
		if (!ec && sp.available < plan.bytes + (16u << 20))
			return fail(fmt::format("There is not enough room there: {} is needed and {} is free.", sizeText(plan.bytes), sizeText(sp.available)));
		ec.clear();
	}
	if (!makeDirs(plan.to, made))
		return fail(fmt::format("Couldn't make the folder {}.", utf8(plan.to)));
	const fs::path unfinished = plan.to / kUnfinishedName;
	{
		FILE* f = openFile(unfinished, "wb");
		if (!f)
			return fail(fmt::format("Couldn't write in {}.", utf8(plan.to)));
		made.files.push_back(unfinished);
		const std::string text = "A copy of Zeetures' things that is not finished yet (or was cut short). Zeetures does not use a folder with this file in it.\n";
		bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
		ok = std::fclose(f) == 0 && ok;
		if (!ok)
			return fail(fmt::format("Couldn't write in {} (is the drive full?).", utf8(plan.to)));
	}
	for (auto& d : plan.dirs)
		if (!makeDirs(plan.to / d, made))
			return fail(fmt::format("Couldn't make the folder {}.", utf8(plan.to / d)));

	std::vector<char> a(1 << 20), b(1 << 20);
	for (size_t i = 0; i < plan.files.size(); i++) {
		if (pr.cancel)
			return fail("Stopped before it finished.");
		const fs::path src = plan.from / plan.files[i], dst = plan.to / plan.files[i];
		if (!makeDirs(dst.parent_path(), made))
			return fail(fmt::format("Couldn't make the folder {}.", utf8(dst.parent_path())));
		// (copied under another name and renamed when whole: a file of the
		// real name is always complete)
		fs::path part = dst;
		part += ".zeetures-part";
		FILE* in = openFile(src, "rb");
		if (!in)
			return fail(fmt::format("Couldn't read {}.", utf8(src)));
		FILE* out = openFile(part, "wb");
		if (!out) {
			std::fclose(in);
			return fail(fmt::format("Couldn't write {}.", utf8(part)));
		}
		made.files.push_back(part);
		bool ok = testHooks().failCopyAt != (int)i;
		while (ok) {
			size_t got = std::fread(a.data(), 1, a.size(), in);
			if (got > 0 && std::fwrite(a.data(), 1, got, out) != got)
				ok = false;
			pr.done += got;
			if (got < a.size()) {
				if (std::ferror(in))
					ok = false;
				break;
			}
			if (pr.cancel)
				ok = false;
		}
		ok = syncFile(out) && ok;
		ok = std::fclose(out) == 0 && ok;
		std::fclose(in);
		if (!ok)
			return fail(pr.cancel ? std::string("Stopped before it finished.") : fmt::format("Couldn't copy {} (is the drive full, or was it taken out?).", utf8(plan.files[i])));
		fs::rename(part, dst, ec);
		if (ec)
			return fail(fmt::format("Couldn't copy {}: {}", utf8(plan.files[i]), ec.message()));
		made.files.back() = dst;
		// (its time too, so the copy sorts and reads as the original did)
		auto t = fs::last_write_time(src, ec);
		if (!ec)
			fs::last_write_time(dst, t, ec);
		ec.clear();
		if (testHooks().corruptAt == (int)i)
			corrupt(dst);
		pr.files++;
	}

	// every copy compared with its original
	pr.stage = 2;
	pr.files = 0;
	for (size_t i = 0; i < plan.files.size(); i++) {
		if (pr.cancel)
			return fail("Stopped before it finished.");
		const fs::path src = plan.from / plan.files[i], dst = plan.to / plan.files[i];
		const std::string bad = fmt::format("The copy of {} is not the same as the original, so nothing was removed.", utf8(plan.files[i]));
		std::error_code e1, e2;
		if (fs::file_size(src, e1) != fs::file_size(dst, e2) || e1 || e2)
			return fail(bad);
		FILE* x = openFile(src, "rb");
		FILE* y = openFile(dst, "rb");
		bool same = x && y;
		while (same) {
			size_t n1 = std::fread(a.data(), 1, a.size(), x);
			size_t n2 = std::fread(b.data(), 1, b.size(), y);
			if (n1 != n2 || std::memcmp(a.data(), b.data(), n1) != 0 || std::ferror(x) || std::ferror(y))
				same = false;
			pr.done += n1;
			if (n1 < a.size())
				break;
		}
		if (x)
			std::fclose(x);
		if (y)
			std::fclose(y);
		if (!same)
			return fail(bad);
		pr.files++;
	}
	// whole and checked
	std::error_code ec2;
	if (!fs::remove(unfinished, ec2) || ec2)
		return fail(fmt::format("Couldn't finish the copy in {}.", utf8(plan.to)));
	made.files.erase(std::remove(made.files.begin(), made.files.end(), unfinished), made.files.end());
	pr.stage = 3;
	return true;
}

bool copyCheckSwitch(const Plan& plan, Progress& progress, const std::function<bool(std::string&)>& switchOver, std::string& err) {
	Made made;
	if (!copyAndCheck(plan, progress, made, err))
		return false;
	if (!switchOver(err)) {
		undo(made);
		return false;
	}
	return true;
}

Removal removeOld(const Plan& plan, bool removeFrom) {
	Removal r;
	for (size_t i = 0; i < plan.files.size(); i++) {
		const fs::path p = plan.from / plan.files[i];
		std::error_code ec;
		std::uintmax_t size = fs::file_size(p, ec);
		if (ec) {
			if (there(p))
				r.kept.push_back(p);
			continue; // (gone already)
		}
		if (!isLogName(plan.files[i]) && i < plan.sizes.size() && size != plan.sizes[i]) {
			r.kept.push_back(p); // (changed since it was copied: kept)
			continue;
		}
		if (fs::remove(p, ec) && !ec)
			r.removed++;
		else
			r.kept.push_back(p);
	}
	for (auto& s : plan.skipped) {
		std::error_code ec;
		fs::remove(plan.from / s, ec);
	}
	std::vector<fs::path> dirs = plan.dirs;
	std::sort(dirs.begin(), dirs.end(), [](const fs::path& x, const fs::path& y) {
		return std::distance(x.begin(), x.end()) > std::distance(y.begin(), y.end());
	});
	for (auto& d : dirs) {
		std::error_code ec;
		fs::remove(plan.from / d, ec); // (only if empty)
	}
	if (removeFrom) {
		std::error_code ec;
		fs::remove(plan.from, ec); // (only if empty)
	}
	return r;
}

bool writeLeftovers(const Plan& plan, std::string& err) {
	const fs::path file = plan.to / kLeftoversName;
	std::ofstream out(file, std::ios::binary | std::ios::trunc);
	out << "# The old copies of a move, removed by the next start of Zeetures\n";
	out << "from\t" << utf8(plan.from) << "\n";
	for (size_t i = 0; i < plan.files.size(); i++) {
		auto g = plan.files[i].generic_u8string();
		out << "file\t" << plan.sizes[i] << "\t" << std::string(g.begin(), g.end()) << "\n";
	}
	for (auto& d : plan.dirs) {
		auto g = d.generic_u8string();
		out << "dir\t" << std::string(g.begin(), g.end()) << "\n";
	}
	for (auto& s : plan.skipped) {
		auto g = s.generic_u8string();
		out << "skip\t" << std::string(g.begin(), g.end()) << "\n";
	}
	out.close();
	if (!out) {
		err = fmt::format("Couldn't write {}.", utf8(file));
		return false;
	}
	return true;
}

bool readLeftovers(const fs::path& base, Plan& plan) {
	plan = Plan{};
	plan.to = base;
	std::ifstream in(base / kLeftoversName, std::ios::binary);
	if (!in)
		return false;
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.empty() || line[0] == '#')
			continue;
		size_t tab = line.find('\t');
		if (tab == std::string::npos)
			continue;
		const std::string kind = line.substr(0, tab), rest = line.substr(tab + 1);
		// (the path is after the last tab: "file SIZE PATH", "dir PATH")
		if (kind != "from") {
			const fs::path rel = fromUtf8(rest.substr(rest.rfind('\t') + 1));
			// (never up and out of the folder: the list may have come with
			// somebody else's)
			if (rel.empty() || rel.is_absolute() || rel.has_root_path() || !isOurs(*rel.begin()) || std::find(rel.begin(), rel.end(), fs::path("..")) != rel.end())
				continue;
		}
		if (kind == "from")
			plan.from = fromUtf8(rest);
		else if (kind == "dir")
			plan.dirs.push_back(fromUtf8(rest));
		else if (kind == "skip")
			plan.skipped.push_back(fromUtf8(rest));
		else if (kind == "file") {
			size_t tab2 = rest.find('\t');
			if (tab2 == std::string::npos)
				continue;
			plan.sizes.push_back(std::strtoull(rest.substr(0, tab2).c_str(), nullptr, 10));
			plan.files.push_back(fromUtf8(rest.substr(tab2 + 1)));
		}
	}
	return !plan.from.empty();
}

// ---- this run ----------------------------------------------------------------

fs::path usualBase() {
#ifdef _WIN32
	fs::path dirname = "My Games";
#elif defined(__APPLE__)
	fs::path dirname = "Documents/openc2e Data";
#else
	fs::path dirname = ".openc2e";
#endif
	return homeDirectory() / dirname;
}

fs::path pointerFile() {
	ensureStarted();
	return state().usual / kPointerName;
}

fs::path programDirectory() {
#if defined(__linux__)
	// (inside an AppImage the program is in a read-only mount: beside the
	// .AppImage file is the program's folder to the player)
	if (const char* a = std::getenv("APPIMAGE"); a && *a)
		return fromUtf8(a).parent_path();
#endif
	const char* b = SDL_GetBasePath();
	if (!b || !*b)
		return {};
	fs::path p = fromUtf8(b);
	if (!p.has_filename() && p.has_relative_path())
		p = p.parent_path();
#ifdef __APPLE__
	// (.../Zeetures.app/Contents/Resources: the folder that holds the app)
	for (fs::path q = p; q.has_relative_path() && q != q.parent_path(); q = q.parent_path())
		if (q.extension() == ".app")
			return q.parent_path();
#endif
	return p;
}

fs::path portableFolder() {
	fs::path d = programDirectory();
	return d.empty() ? fs::path() : d / kPortableName;
}

const fs::path& base() {
	ensureStarted();
	return state().r.base;
}

Where where() {
	ensureStarted();
	return state().r.where;
}

const fs::path& missingFolder() {
	ensureStarted();
	return state().r.missing;
}

bool welcomeWanted() {
	ensureStarted();
	if (devenv("OPENC2E_TEST_WELCOME"))
		return true;
	return state().r.firstStart && state().r.where == Where::USUAL && !state().noWelcome;
}

bool languageWanted() {
	ensureStarted();
	const State& s = state();
	if (s.noWelcome || devenv("OPENC2E_TEST_WELCOME") || devenv("OPENC2E_LANGUAGE"))
		return false;
	return s.r.where == Where::PORTABLE ? !holdsData(s.r.base) : welcomeWanted();
}

void switchBase(const fs::path& newBase, Where w) {
	ensureStarted();
	State& s = state();
	s.r.base = newBase;
	s.r.where = w;
	s.r.firstStart = false;
	s.r.missing.clear();
	s.backupsRead = false;
}

bool usualMadeThisRun() {
	return state().usualMade;
}

void setLogMover(std::function<void(const fs::path&)> mover) {
	state().logMover = std::move(mover);
}

void moveLogTo(const fs::path& newBase) {
	if (state().logMover)
		state().logMover(newBase);
}

bool moving() {
	return state().moving;
}

void setMoving(bool on) {
	state().moving = on;
}

fs::path backupsPointerFile() {
	return base() / kBackupsPointerName;
}

fs::path chosenBackupsFolder() {
	State& s = state();
	if (!s.backupsRead) {
		s.backupsRead = true;
		s.backups = readPointer(backupsPointerFile());
	}
	return s.backups;
}

bool setChosenBackupsFolder(const fs::path& folder, std::string& err) {
	if (!writePointer(backupsPointerFile(), folder, err))
		return false;
	state().backups = folder;
	state().backupsRead = true;
	return true;
}

fs::path defaultBackupsFolder() {
	return storageDirectory() / "Backups";
}

fs::path worldBackupsFolder() {
	fs::path chosen = chosenBackupsFolder();
	return chosen.empty() ? defaultBackupsFolder() : chosen;
}

fs::path targetFor(const fs::path& chosen) {
	if (holdsData(chosen) || isEmptyFolder(chosen))
		return chosen;
	if (holdsData(chosen / kWrapName))
		return chosen / kWrapName;
	return chosen / kWrapName;
}

std::string sizeText(std::uintmax_t bytes) {
	const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
	if (bytes >= gb)
		return fmt::format("{:.1f} GB", bytes / gb);
	if (bytes >= 10 * mb)
		return fmt::format("{:.0f} MB", bytes / mb);
	if (bytes >= mb)
		return fmt::format("{:.1f} MB", bytes / mb);
	if (bytes >= kb)
		return fmt::format("{:.0f} KB", bytes / kb);
	return fmt::format("{} bytes", bytes);
}

// ---- the questions at start --------------------------------------------------

namespace {

// SDL's folder chooser answers in a callback, perhaps on another thread
struct Choice {
	std::mutex lock;
	bool done = false;
	bool failed = false;
	fs::path folder;
};

void SDLCALL onChosen(void* userdata, const char* const* filelist, int) {
	auto* c = static_cast<Choice*>(userdata);
	std::lock_guard<std::mutex> l(c->lock);
	if (!filelist)
		c->failed = true;
	else if (filelist[0])
		c->folder = fromUtf8(filelist[0]);
	c->done = true;
}

// the folder chooser, waited for (before the game's window is open);
// failed: there is no chooser on this system
fs::path chooseFolderNow(const fs::path& start, bool& failed) {
	Choice choice;
	std::string s = utf8(start);
	SDL_ShowOpenFolderDialog(onChosen, &choice, nullptr, s.empty() ? nullptr : s.c_str(), false);
	while (true) {
		{
			std::lock_guard<std::mutex> l(choice.lock);
			if (choice.done)
				break;
		}
		SDL_PumpEvents();
		SDL_Delay(20);
	}
	failed = choice.failed;
	return choice.folder;
}

// developer aid: OPENC2E_TEST_DATA_MISSING="again;usual;choose:PATH;afresh;quit"
// answers the missing-folder question, one answer each time it is asked
std::vector<std::string> testAnswers() {
	std::vector<std::string> v;
	if (const char* a = devenv("OPENC2E_TEST_DATA_MISSING")) {
		std::stringstream ss(a);
		std::string one;
		while (std::getline(ss, one, ';'))
			if (!one.empty())
				v.push_back(one);
	}
	return v;
}

// A chosen folder that is not there: look again, the usual place this time,
// another folder, or quit. Never a fresh start the player did not ask for.
void askMissing() {
	State& s = state();
	const fs::path missing = s.r.missing;
	std::vector<std::string> answers = testAnswers();
	const bool testing = !answers.empty();
	size_t next = 0;
	bool started = false;
	bool lookedAgain = false;
	while (true) {
		if (isDir(missing)) {
			s.r.base = missing;
			s.r.where = Where::CHOSEN;
			s.r.missing.clear();
			s.notes.push_back(fmt::format("* Zeetures folder: {} (found when looked for again)", utf8(missing)));
			break;
		}
		std::string answer;
		if (testing) {
			answer = next < answers.size() ? answers[next++] : "quit";
			fmt::print("* (test) The Zeetures folder {} is missing; answered {}\n", utf8(missing), answer);
		} else {
			if (!started)
				started = SDL_InitSubSystem(SDL_INIT_VIDEO);
			std::string text = fmt::format(
				"{}Zeetures keeps your worlds and files in\n\n{}\n\nbut that folder can't be found. If it is on a drive or a USB stick, plug it in and choose Look Again.\n\n"
				"Usual Place This Time plays from {} for now, without changing where your things are kept; nothing is copied or removed. "
				"Choose Another... picks the folder from somewhere else.",
				lookedAgain ? "It is still not there.\n\n" : "", utf8(missing), utf8(s.usual));
			const SDL_MessageBoxButtonData buttons[] = {
				{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Look Again"},
				{0, 2, "Usual Place This Time"},
				{0, 3, "Choose Another..."},
				{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"},
			};
			const SDL_MessageBoxData box = {SDL_MESSAGEBOX_WARNING | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, nullptr,
				"Zeetures: where are your worlds?", text.c_str(), 4, buttons, nullptr};
			int pressed = 0;
			if (!UiLanguage::box(&box, &pressed)) {
				fmt::print(stderr, "Zeetures keeps your worlds and files in {}, but that folder can't be found, and no window could be shown to ask what to do ({}). "
								   "Plug the drive in and start again, or delete {} to go back to the usual place.\n",
					utf8(missing), SDL_GetError(), utf8(s.usual / kPointerName));
				std::exit(1);
			}
			answer = pressed == 1 ? "again" : pressed == 2 ? "usual" : pressed == 3 ? "choose" : "quit";
		}
		if (answer == "again") {
			lookedAgain = true;
			continue;
		}
		if (answer == "usual") {
			s.r.base = s.usual;
			s.r.where = Where::USUAL_THIS_TIME;
			s.notes.push_back(fmt::format("* The Zeetures folder {} is missing; the usual place {} is used this time", utf8(missing), utf8(s.usual)));
			break;
		}
		if (answer == "quit") {
			fmt::print("* The Zeetures folder {} is missing; quit\n", utf8(missing));
			std::exit(0);
		}
		// choose another folder
		fs::path chosen;
		bool failed = false;
		if (answer.rfind("choose:", 0) == 0)
			chosen = fromUtf8(answer.substr(7));
		else if (!testing)
			chosen = chooseFolderNow(s.usual, failed);
		if (failed) {
			UiLanguage::simpleBox(SDL_MESSAGEBOX_ERROR, "Zeetures",
				fmt::format("This computer has no folder chooser Zeetures can use ({}).\n\nWrite the folder on a line of its own in\n{}", SDL_GetError(), utf8(s.usual / kPointerName)).c_str(), nullptr);
			continue;
		}
		if (chosen.empty())
			continue;
		fs::path target = holdsData(chosen) ? chosen : holdsData(chosen / kWrapName) ? chosen / kWrapName : fs::path();
		if (target.empty()) {
			// nothing of Zeetures' there: a fresh start, only if asked for
			bool afresh = false;
			if (testing) {
				afresh = next < answers.size() && answers[next] == "afresh";
				if (afresh)
					next++;
			} else {
				const std::string text = fmt::format("{}\n\nholds no Zeetures worlds. Keep your things there from now on, starting afresh?", utf8(chosen));
				const SDL_MessageBoxButtonData b2[] = {
					{0, 1, "Start Afresh There"},
					{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Back"},
				};
				const SDL_MessageBoxData box2 = {SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, nullptr, "Zeetures", text.c_str(), 2, b2, nullptr};
				int p2 = 0;
				afresh = UiLanguage::box(&box2, &p2) && p2 == 1;
			}
			if (!afresh)
				continue;
			target = targetFor(chosen);
			std::error_code ec;
			fs::create_directories(target, ec);
		}
		std::string err;
		if (!writePointer(s.usual / kPointerName, target, err)) {
			if (!testing)
				UiLanguage::simpleBox(SDL_MESSAGEBOX_ERROR, "Zeetures", err.c_str(), nullptr);
			fmt::print(stderr, "{}\n", err);
			continue;
		}
		s.r.base = target;
		s.r.where = Where::CHOSEN;
		s.r.missing.clear();
		s.notes.push_back(fmt::format("* The Zeetures folder {} was missing; {} chosen instead", utf8(missing), utf8(target)));
		break;
	}
	if (started)
		SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

// A move's old copies, removed now that this run uses the new folder (the
// run that moved them may have had them open until it ended)
void removeLeftovers() {
	State& s = state();
	Plan plan;
	if (s.r.base.empty() || !readLeftovers(s.r.base, plan))
		return;
	std::error_code ec;
	if (sameName(normal(plan.from), normal(s.r.base))) {
		// (the move did not happen after all: this is still the old folder)
		fs::remove(s.r.base / kLeftoversName, ec);
		return;
	}
	plan.to = s.r.base;
	Removal r = removeOld(plan, false);
	// (the run that moved them may still be ending: a moment, then again)
	for (int tries = 0; !r.kept.empty() && tries < 5; tries++) {
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		Removal again = removeOld(plan, false);
		r.removed += again.removed;
		r.kept = again.kept;
	}
	// the old base itself, once empty, unless it is the usual place (which
	// keeps the pointer) or the program's own folder
	if (!sameName(normal(plan.from), normal(s.usual)))
		fs::remove(plan.from, ec);
	fs::remove(s.r.base / kLeftoversName, ec);
	s.notes.push_back(fmt::format("* Moved from {}: {} old copies removed{}", utf8(plan.from), r.removed,
		r.kept.empty() ? "" : fmt::format(", {} kept (changed since the copy, or would not go), the first {}", r.kept.size(), utf8(r.kept.front()))));
}

} // namespace

void startUp(int argc, char* argv[]) {
	State& s = state();
	if (s.started)
		return;
	bool quiet = false; // --help, --version: nothing asked
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "-h" || a == "--help" || a == "-V" || a == "--version")
			quiet = true;
		if (a == "-d" || a.rfind("--data-path", 0) == 0 || (a.rfind("-d", 0) == 0 && a.size() > 2) || a == "--world" || a.rfind("--world=", 0) == 0 || a == "-n" || a == "--norun")
			s.noWelcome = true;
	}
	s.started = true;
	try {
		s.usual = usualBase();
	} catch (std::exception&) {
		return; // (storageBaseDirectory reports it)
	}
	s.usualMade = !there(s.usual);
	s.r = resolve(s.usual, programDirectory());
	if (s.r.where == Where::PORTABLE)
		s.notes.push_back(fmt::format("* Portable: everything is kept in {}", utf8(s.r.base)));
	else if (s.r.where == Where::CHOSEN)
		s.notes.push_back(fmt::format("* Zeetures folder (chosen): {}", utf8(s.r.base)));
	if (!s.r.missing.empty()) {
		if (quiet)
			s.r.where = Where::USUAL_THIS_TIME;
		else
			askMissing();
	}
	removeLeftovers();
}

void printStartNotes() {
	for (auto& n : state().notes)
		fmt::print("{}\n", n);
	state().notes.clear();
}

} // namespace DataFolder
