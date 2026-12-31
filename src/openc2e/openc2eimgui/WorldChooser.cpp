#include "WorldChooser.h"
#include "FileDialogs.h"
#include "ImGuiUtils.h"
#include "common/devenv.h"
#include "UiLanguage.h"

#include "ClipRecorder.h"
#include "Engine.h"
#include "PathResolver.h"
#include "GameFolder.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Breeding.h"
#include "WorldSave.h"
#include "common/Random.h"
#include "common/Ascii.h"
#include "common/backend/Backend.h"
#include "common/backend/BackendEvent.h"

#include <algorithm>
#include <fmt/core.h>
#include <fstream>
#include <iterator>
#include <imgui.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_dialog.h>
#include <mutex>
#include <cstdio>
#include <ctime>
#include <sstream>
#include <cstdlib>
#include <system_error>
#ifdef __linux__
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace Openc2eImgui {

// C1/C2 worlds, each a folder under <user data>/Worlds/<name>/ holding the
// world file it starts from (world.sfc, copied from a game world file such as
// Eden.sfc) and, later, the saved state.

fs::path GetWorldsDirectory() {
	return getUserDataDir() / "Worlds";
}

fs::path WorldFile(const fs::path& worlddir) {
	return worlddir / "world.sfc";
}

std::vector<WorldEntry> ListWorlds() {
	std::vector<WorldEntry> result;
	std::error_code ec;
	for (auto& entry : fs::directory_iterator(GetWorldsDirectory(), ec)) {
		if (entry.is_directory() && fs::exists(WorldFile(entry.path())))
			result.push_back({entry.path().filename().string(), entry.path()});
	}
	std::sort(result.begin(), result.end(), [](const WorldEntry& a, const WorldEntry& b) {
		return to_ascii_lowercase(a.name) < to_ascii_lowercase(b.name);
	});
	for (auto& w : result)
		UiLanguage::keep(w.name, true);
	return result;
}

std::optional<WorldEntry> FindWorld(const std::string& name) {
	for (auto& w : ListWorlds())
		if (to_ascii_lowercase(w.name) == to_ascii_lowercase(name))
			return w;
	return std::nullopt;
}

std::string Sha256Text(const std::string& text); // Updater.cpp

// lock.txt: "zeetures-world-lock 1 SALT HASH", the hash of salt + password
static bool readLock(const fs::path& dir, std::string& salt, std::string& hash) {
	std::ifstream in(dir / "lock.txt");
	std::string tag;
	int version = 0;
	return in >> tag >> version >> salt >> hash && tag == "zeetures-world-lock";
}

bool WorldProtected(const fs::path& dir) {
	std::string salt, hash;
	return readLock(dir, salt, hash);
}

bool WorldPasswordRight(const fs::path& dir, const std::string& password) {
	std::string salt, hash;
	if (!readLock(dir, salt, hash))
		return true;
	return Sha256Text(salt + password) == hash;
}

bool SetWorldPassword(const fs::path& dir, const std::string& password) {
	std::error_code ec;
	if (password.empty()) {
		fs::remove(dir / "lock.txt", ec);
		return !WorldProtected(dir);
	}
	std::string salt;
	for (int i = 0; i < 16; i++)
		salt += fmt::format("{:02x}", rand_int32(0, 255) ^ (int)((std::time(nullptr) >> (i % 8)) & 255));
	{
		std::ofstream out(dir / "lock.txt", std::ios::binary);
		out << "zeetures-world-lock 1 " << salt << " " << Sha256Text(salt + password) << "\n";
	}
	return WorldPasswordRight(dir, password) && WorldProtected(dir);
}

// Where Creatures 2 itself keeps the worlds it has played (its own
// Documents folder): under Steam's Proton on Linux, next to the game's
// Steam library; in the Documents folder on Windows
static std::vector<fs::path> PlayedWorldFolders() {
	std::vector<fs::path> result;
	std::error_code ec;
	fs::path game = GameFolder::currentFolder();
	for (fs::path p = game; !p.empty() && p != p.parent_path(); p = p.parent_path())
		if (p.filename() == "steamapps") {
			result.push_back(p / "compatdata/1818340/pfx/drive_c/users/steamuser/Documents/Creatures/Creatures 2");
			break;
		}
#ifdef _WIN32
	if (const char* home = std::getenv("USERPROFILE"))
		result.push_back(fs::path(home) / "Documents" / "Creatures" / "Creatures 2");
#endif
	std::vector<fs::path> found;
	for (auto& f : result)
		if (fs::is_directory(f, ec))
			found.push_back(f);
	return found;
}

bool IsPlayedWorld(const fs::path& tmpl) {
	for (auto& f : PlayedWorldFolders())
		if (tmpl.parent_path() == f)
			return true;
	return false;
}

std::vector<fs::path> ListWorldTemplates() {
	// .sfc files in the game's own data folders (not the user folder);
	// Eden.sfc, the game's fresh starting world, first
	std::vector<fs::path> result;
	auto dirs = getMainDirectories();
	fs::path user = getUserDataDir();
	for (auto& dir : dirs) {
		if (dir == user)
			continue;
		std::error_code ec;
		for (auto& entry : fs::directory_iterator(dir, ec)) {
			if (entry.is_regular_file() && to_ascii_lowercase(entry.path().extension().string()) == ".sfc")
				result.push_back(entry.path());
		}
	}
	// and the worlds played in Creatures 2 itself, after the game's own
	std::vector<fs::path> played;
	for (auto& dir : PlayedWorldFolders()) {
		std::error_code ec;
		for (auto& entry : fs::directory_iterator(dir, ec))
			if (entry.is_regular_file() && to_ascii_lowercase(entry.path().extension().string()) == ".sfc")
				played.push_back(entry.path());
	}
	std::sort(played.begin(), played.end());
	// the game's World.sfc is a byte-for-byte copy of Eden.sfc unless the
	// original game saved over it, so list it only when it differs: the
	// owner (2026-12-05) found two names for one fresh world confusing
	result.erase(std::remove_if(result.begin(), result.end(), [](const fs::path& p) {
		if (to_ascii_lowercase(p.filename().string()) != "world.sfc")
			return false;
		std::error_code ec;
		for (auto& entry : fs::directory_iterator(p.parent_path(), ec)) {
			if (to_ascii_lowercase(entry.path().filename().string()) != "eden.sfc")
				continue;
			if (fs::file_size(entry.path(), ec) != fs::file_size(p, ec))
				return false;
			std::ifstream a(p, std::ios::binary), b(entry.path(), std::ios::binary);
			return std::equal(std::istreambuf_iterator<char>(a), std::istreambuf_iterator<char>(),
				std::istreambuf_iterator<char>(b));
		}
		return false;
	}), result.end());
	std::sort(result.begin(), result.end(), [](const fs::path& a, const fs::path& b) {
		bool aeden = to_ascii_lowercase(a.filename().string()) == "eden.sfc";
		bool beden = to_ascii_lowercase(b.filename().string()) == "eden.sfc";
		if (aeden != beden)
			return aeden;
		return a < b;
	});
	result.insert(result.end(), played.begin(), played.end());
	// the player's own base worlds first (owner, 2026-12-12)
	auto bases = ListBaseWorlds();
	result.insert(result.begin(), bases.begin(), bases.end());
	return result;
}

// Base worlds (a playtester, 2026-12-12: "create and save a base world, so
// when you make a new world you can choose a base you've already
// customized"): File > Save as Base World keeps the open world as it is now,
// as Save World As would, in the user data folder's "Base Worlds"; the
// new-world form offers each first, and a world made from one is a copy of
// it, with its preferences and kit layout. Not its photos, the genes of its
// departed, or its census: those are its own history.
fs::path BaseWorldsDirectory() {
	return getUserDataDir() / "Base Worlds";
}

std::vector<fs::path> ListBaseWorlds() {
	std::vector<fs::path> result;
	std::error_code ec;
	for (auto& entry : fs::directory_iterator(BaseWorldsDirectory(), ec))
		if (entry.is_directory(ec) && entry.path().filename().string()[0] != '.' && fs::exists(WorldFile(entry.path()), ec))
			result.push_back(entry.path());
	std::sort(result.begin(), result.end());
	return result;
}

bool IsBaseWorld(const fs::path& tmpl) {
	std::error_code ec;
	return fs::is_directory(tmpl, ec) && tmpl.parent_path().lexically_normal() == BaseWorldsDirectory().lexically_normal();
}

static bool ValidWorldName(const std::string& name, std::string& error);

// which base world a world came from (base-world.txt in its folder, the
// name alone; Caitlin, playtesting, 2026-12-13: she edits a base world by
// opening a world made from it and saving it as that base again)
std::string BaseWorldOf(const fs::path& dir) {
	std::ifstream in(dir / "base-world.txt");
	std::string name;
	std::getline(in, name);
	if (!name.empty() && name.back() == '\r')
		name.pop_back();
	return name;
}

static void SetBaseWorldOf(const fs::path& dir, const std::string& name) {
	std::ofstream out(dir / "base-world.txt", std::ios::binary);
	out << name << "\n";
}

// the open world, as it is now, into folder dir
static bool SaveBaseWorldInto(const fs::path& dir, std::string& error) {
	std::error_code ec;
	fs::create_directories(dir, ec);
	if (!ec)
		fs::copy_file(WorldFile(engine.currentworlddir), WorldFile(dir), ec);
	for (const char* sub : {"Genetics", "Additions"})
		if (!ec && fs::is_directory(engine.currentworlddir / sub))
			fs::copy(engine.currentworlddir / sub, dir / sub, fs::copy_options::recursive, ec);
	for (const char* file : {"settings.txt", "kits.ini"})
		if (!ec && fs::exists(engine.currentworlddir / file))
			fs::copy_file(engine.currentworlddir / file, dir / file, ec);
	if (ec) {
		error = fmt::format("Couldn't save the base world: {}", ec.message());
		fs::remove_all(dir, ec);
		return false;
	}
	if (!WorldSave::SaveWorldState(dir, error)) {
		fs::remove_all(dir, ec);
		return false;
	}
	return true;
}

// (Replace: Caitlin, playtesting, 2026-12-13, editing her base world: "If
// it's possible to do a 'replace' save thing that would take away that extra
// step"; owner: yes, with the name filled in. The new one is saved beside the
// old, as ".saving NAME", and swapped in only once it is whole.)
bool SaveBaseWorld(const std::string& name, std::string& error, bool replace) {
	std::string ignored;
	if (!ValidWorldName(name, ignored) && ignored != "There is already a world with that name.") {
		error = ignored;
		return false;
	}
	if (engine.currentworlddir.empty()) {
		error = "No world is open.";
		return false;
	}
	fs::path dir = BaseWorldsDirectory() / name;
	std::error_code ec;
	bool exists = fs::exists(dir, ec);
	if (exists && !replace) {
		error = "There is already a base world with that name.";
		return false;
	}
	if (!exists) {
		if (!SaveBaseWorldInto(dir, error))
			return false;
	} else {
		// (names have no dots, so these are never a base world's own)
		fs::path saving = BaseWorldsDirectory() / (".saving " + name), old = BaseWorldsDirectory() / (".old " + name);
		fs::remove_all(saving, ec);
		fs::remove_all(old, ec);
		if (!SaveBaseWorldInto(saving, error))
			return false;
		fs::rename(dir, old, ec);
		if (!ec) {
			fs::rename(saving, dir, ec);
			if (ec) {
				std::error_code ec2;
				fs::rename(old, dir, ec2); // (the old one back)
			}
		}
		if (ec) {
			error = fmt::format("Couldn't replace the base world: {}", ec.message());
			fs::remove_all(saving, ec);
			return false;
		}
		fs::remove_all(old, ec);
	}
	SetBaseWorldOf(engine.currentworlddir, name);
	fmt::print("* {} base world '{}' from '{}'\n", exists ? "Replaced" : "Saved", name, engine.currentworld);
	return true;
}

bool RemoveBaseWorld(const fs::path& tmpl) {
	if (!IsBaseWorld(tmpl))
		return false;
	std::error_code ec;
	fs::remove_all(tmpl, ec);
	return !ec;
}

// How the new-world form names a world file: the game's fresh world,
// Eden.sfc, is shown as "Eden" (a playtester, 2026-12-13: "the fresh, fresh
// Albia with no preferences or anything like that would be Eden"; owner:
// "go ahead and change to Eden", in place of 2026-12-05's "World")
std::string WorldTemplateLabel(const fs::path& p) {
	if (IsBaseWorld(p))
		return p.filename().string() + "  (your base world)";
	std::string label = p.filename().string();
	if (to_ascii_lowercase(label) == "eden.sfc")
		return "Eden  (a fresh Albia)";
	if (IsPlayedWorld(p) || to_ascii_lowercase(label) == "world.sfc")
		label += "  (played in Creatures 2)";
	return label;
}

static bool ValidWorldName(const std::string& name, std::string& error) {
	if (name.empty()) {
		error = "Please give the world a name.";
		return false;
	}
	for (char c : name) {
		if (!(is_ascii_alnum(c) || c == ' ' || c == '-' || c == '_' || c == '\'')) {
			error = "Names can use letters, numbers, spaces, -, _, and '.";
			return false;
		}
	}
	// (on every system, so worlds can be copied between them: Windows drops
	// spaces at the end of a folder's name, so "Home " would open Home's
	// folder, and it keeps some names for devices)
	if (name.front() == ' ' || name.back() == ' ') {
		error = "Names can't start or end with a space.";
		return false;
	}
	{
		std::string stem = to_ascii_lowercase(name);
		static const char* const reserved[] = {"con", "prn", "aux", "nul"};
		bool bad = std::find(std::begin(reserved), std::end(reserved), stem) != std::end(reserved);
		if (stem.size() == 4 && (stem.rfind("com", 0) == 0 || stem.rfind("lpt", 0) == 0) && stem[3] >= '0' && stem[3] <= '9')
			bad = true;
		if (bad) {
			error = "That name is kept by Windows for devices; please choose another.";
			return false;
		}
	}
	if (FindWorld(name)) {
		error = "There is already a world with that name.";
		return false;
	}
	return true;
}

bool CreateWorld(const std::string& name, const fs::path& tmpl, std::string& error, const std::optional<fs::path>& prefs) {
	if (!ValidWorldName(name, error))
		return false;
	fs::path dir = GetWorldsDirectory() / name;
	std::error_code ec;
	// from a base world: a copy of it, its preferences and layout included
	if (IsBaseWorld(tmpl)) {
		fs::create_directories(GetWorldsDirectory(), ec);
		if (!ec)
			fs::copy(tmpl, dir, fs::copy_options::recursive, ec);
		if (ec) {
			error = fmt::format("Couldn't create the world: {}", ec.message());
			fs::remove_all(dir, ec);
			return false;
		}
		// remembered (BaseWorldOf); its preferences, unless others were chosen
		SetBaseWorldOf(dir, tmpl.filename().string());
		if (prefs)
			startWorldSettingsFrom(dir, *prefs);
		fmt::print("* Created world '{}' from base world '{}'{}\n", name, tmpl.filename().string(), prefs ? " with other preferences" : "");
		return true;
	}
	fs::create_directories(dir, ec);
	if (!ec)
		fs::copy_file(tmpl, WorldFile(dir), fs::copy_options::overwrite_existing, ec);
	if (ec) {
		error = fmt::format("Couldn't create the world: {}", ec.message());
		return false;
	}
	// a world played in Creatures 2: its creatures' genomes come too (from
	// the Genetics folder beside it, those whose moniker is in the world
	// file), so they can be brought in at its first opening
	int genomes = 0;
	if (fs::is_directory(tmpl.parent_path() / "Genetics", ec) && to_ascii_lowercase(tmpl.filename().string()) != "eden.sfc") {
		std::ifstream in(tmpl, std::ios::binary);
		std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		for (auto& entry : fs::directory_iterator(tmpl.parent_path() / "Genetics", ec)) {
			std::string stem = entry.path().stem().string();
			if (stem.size() != 4 || to_ascii_lowercase(entry.path().extension().string()) != ".gen" || bytes.find(stem) == std::string::npos)
				continue;
			std::error_code ec2;
			fs::create_directories(dir / "Genetics", ec2);
			fs::copy_file(entry.path(), dir / "Genetics" / entry.path().filename(), fs::copy_options::overwrite_existing, ec2);
			if (!ec2)
				genomes++;
		}
	}
	// its preferences: those chosen, or kept for new worlds, or the defaults
	// (CreatureSpeech.h)
	if (prefs)
		startWorldSettingsFrom(dir, *prefs);
	else
		startWorldSettings(dir);
	fmt::print("* Created world '{}' from {}{}\n", name, tmpl.filename().string(), genomes ? fmt::format(" (with {} creatures' genomes)", genomes) : "");
	return true;
}

bool CopyWorldExtras(const fs::path& from, const fs::path& to, std::string& error) {
	for (const char* name : {"photos", "departed", "Additions"}) {
		std::error_code ec;
		if (!fs::is_directory(from / name, ec))
			continue;
		fs::copy(from / name, to / name, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
		if (ec) {
			error = fmt::format("Couldn't copy the world's {} folder: {}", name, ec.message());
			return false;
		}
	}
	// its preferences and kit layout too (CreatureSpeech.h), and the base
	// world it came from
	for (const char* name : {"settings.txt", "kits.ini", "base-world.txt"}) {
		std::error_code ec;
		if (fs::exists(from / name, ec))
			fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing, ec);
	}
	return true;
}

// The command line to start this program again in the named world: the same
// options, with --world NAME in place of any --world given before.
static std::vector<std::string> RelaunchArgs(const std::string& name) {
	std::vector<std::string> args;
	const auto& orig = engine.getCommandLineArgs();
	for (size_t i = 0; i < orig.size(); i++) {
		if (orig[i] == "--world" && i + 1 < orig.size()) {
			i++;
			continue;
		}
		if (orig[i].rfind("--world=", 0) == 0)
			continue;
		args.push_back(orig[i]);
	}
	// (no name: the world chooser, as at a start; after Preferences > Files
	// switched to a folder without this world)
	if (!name.empty()) {
		args.push_back("--world");
		args.push_back(name);
	}
	return args;
}

// Windows and macOS (and Linux with OPENC2E_TEST_SPAWN_RELAUNCH set, to test
// this path): start a new copy of the program with SDL, after this one has
// saved and shut down, then leave. The program's own path is argv[0] made
// absolute (Windows and macOS give the full path when started from Explorer,
// Finder or a shortcut), or the base folder plus its name when it was found
// on the PATH.
static bool SpawnRelaunch(std::vector<std::string> args) {
	if (args.empty())
		return false;
	fs::path exe = args[0];
	std::error_code ec;
	if (!exe.has_parent_path()) {
		if (const char* base = SDL_GetBasePath())
			exe = fs::path(base) / exe;
	}
	exe = fs::absolute(exe, ec);
	if (ec)
		return false;
	args[0] = exe.string();
	std::vector<const char*> argv;
	for (auto& a : args)
		argv.push_back(a.c_str());
	argv.push_back(nullptr);
	SDL_Process* child = SDL_CreateProcess(argv.data(), false);
	if (!child) {
		fmt::print(stderr, "Couldn't start {}: {}\n", args[0], SDL_GetError());
		return false;
	}
	SDL_DestroyProcess(child); // (leaves it running)
	return true;
}

void RelaunchIntoWorld(const std::string& name) {
	std::vector<std::string> args = RelaunchArgs(name);
	fmt::print("* Switching to world '{}'\n", name);
	ClipRecorder::beforeQuit();
	engine.shutdown();
	ClipRecorder::finishAtQuit(); // (once the world is saved)
#ifdef __linux__
	if (!devenv("OPENC2E_TEST_SPAWN_RELAUNCH")) {
		std::vector<char*> argv;
		for (auto& a : args)
			argv.push_back(a.data());
		argv.push_back(nullptr);
		std::fflush(stdout); // (exec doesn't flush)
		std::fflush(stderr);
		execv("/proc/self/exe", argv.data());
		fmt::print(stderr, "Couldn't restart into world '{}'\n", name);
		_exit(1);
	}
#endif
	bool ok = SpawnRelaunch(args);
	if (!ok)
		fmt::print(stderr, "Couldn't restart into world '{}': run again with --world \"{}\"\n", name, name);
	std::fflush(stdout); // (_Exit doesn't flush)
	std::fflush(stderr);
	std::_Exit(ok ? 0 : 1);
}

// The new-world form, shared by the start-up chooser and the File menu.
// Returns the created world's name, or "" while still being filled in.
// With reset = true it only clears the form and draws nothing.
// New World > Preferences > From a file...: the file the open dialog chose
// (from its own thread)
static std::mutex s_prefsPickMutex;
static std::vector<std::string> s_prefsPicked;
static void prefsFilePicked(void*, const char* const* files, int) {
	if (!files || !*files)
		return;
	std::lock_guard<std::mutex> lock(s_prefsPickMutex);
	s_prefsPicked.push_back(*files);
}

std::string DrawNewWorldForm(bool reset) {
	static char s_name[64] = "";
	static int s_template = 0;
	// where its preferences come from (Caitlin, playtesting, 2026-12-13:
	// "save preferences, and a base world, separately"; owner chose this):
	// "own" a base world's, "kept" those kept for new worlds, "usual" the
	// defaults, "file" the file chosen
	static std::string s_prefs;
	static fs::path s_prefsFile;
	static std::string s_prefsFileError;
	static std::string s_error;
	static std::vector<fs::path> s_templates;
	static bool s_focus = false;
	if (reset)
		s_focus = true;
	if (reset || s_templates.empty()) {
		s_templates = ListWorldTemplates();
		s_template = 0;
		s_error.clear();
		s_prefs.clear();
		s_prefsFileError.clear();
		if (reset) {
			s_name[0] = 0;
			// starting from the fresh Albia (no base world of the player's
			// own comes first), the name offered is Eden, as in Creatures 1:
			// "Eden 2" and on if there is one already
			if (!s_templates.empty() && to_ascii_lowercase(s_templates[0].filename().string()) == "eden.sfc") {
				std::string offer = "Eden";
				for (int n = 2; FindWorld(offer) && n < 100; n++)
					offer = fmt::format("Eden {}", n);
				snprintf(s_name, sizeof(s_name), "%s", offer.c_str());
			}
		}
	}
	if (reset)
		return ""; // reset only; may be called outside an ImGui frame

	ImGui::Text("World name:");
	ImGui::SetNextItemWidth(260);
	if (ImGui::IsWindowAppearing() || s_focus)
		ImGui::SetKeyboardFocusHere(); // (ready to type the name)
	s_focus = false;
	bool enter = ImGui::InputText("##worldname", s_name, sizeof(s_name), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::Text("Start from:");
	ImGui::SetNextItemWidth(260);
	std::string preview = s_templates.empty() ? "(no world files found)" : WorldTemplateLabel(s_templates[s_template]);
	if (ImGui::BeginCombo("##template", preview.c_str())) {
		for (int i = 0; i < (int)s_templates.size(); i++) {
			std::string label = WorldTemplateLabel(s_templates[i]);
			if (ImGui::Selectable(label.c_str(), i == s_template))
				s_template = i;
		}
		ImGui::EndCombo();
	}
	// a base world of the player's own can be let go of here
	// (asked once more first: it cannot be undone)
	static fs::path s_removing;
	if (!s_templates.empty() && IsBaseWorld(s_templates[s_template])) {
		ImGui::SameLine();
		if (s_removing != s_templates[s_template]) {
			if (ImGui::SmallButton("Remove"))
				s_removing = s_templates[s_template];
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Deletes this base world. Worlds made from it are not changed.");
		} else {
			ImGui::TextUnformatted("Delete it for good?");
			ImGui::SameLine();
			if (ImGui::SmallButton("Delete")) {
				RemoveBaseWorld(s_removing);
				s_removing.clear();
				s_templates = ListWorldTemplates();
				s_template = 0;
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Keep"))
				s_removing.clear();
		}
	}
	// its preferences
	{
		const bool base = !s_templates.empty() && IsBaseWorld(s_templates[s_template]);
		struct Choice {
			std::string id, label, tip;
		};
		std::vector<Choice> choices;
		if (base)
			choices.push_back({"own", "Its own", "The base world's own preferences and keys."});
		if (newWorldSettingsKept())
			choices.push_back({"kept", "Kept for new worlds", "The preferences and keys kept with Use for new worlds\n(File > Preferences)."});
		choices.push_back({"usual", "The usual", "Every preference as the game comes,\nwith the keys you set most recently."});
		if (!s_prefsFile.empty())
			choices.push_back({"file", s_prefsFile.stem().string(), s_prefsFile.string()});
		// the first, unless the one chosen is still offered
		if (std::none_of(choices.begin(), choices.end(), [&](auto& c) { return c.id == s_prefs; }))
			s_prefs = choices[0].id;
		{
			std::lock_guard<std::mutex> lock(s_prefsPickMutex);
			for (auto& f : s_prefsPicked) {
				if (isPreferencesFile(f)) {
					s_prefsFile = f;
					s_prefs = "file";
					s_prefsFileError.clear();
				} else
					s_prefsFileError = fmt::format("{} isn't a Zeetures preferences file.", fs::path(f).filename().string());
			}
			s_prefsPicked.clear();
		}
		ImGui::Text("Preferences:");
		ImGui::SetNextItemWidth(260);
		std::string shown;
		for (auto& c : choices)
			if (c.id == s_prefs)
				shown = c.label;
		if (ImGui::BeginCombo("##prefs", shown.c_str())) {
			for (auto& c : choices) {
				if (ImGui::Selectable(c.label.c_str(), c.id == s_prefs))
					s_prefs = c.id;
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("%s", c.tip.c_str());
			}
			ImGui::Separator();
			if (ImGui::Selectable("From a file...")) {
				static const SDL_DialogFileFilter filters[] = {{"Zeetures preferences (txt)", "txt"}, {"All files", "*"}};
				FileDialogs::open("preferences", prefsFilePicked, nullptr, filters, 2, false, getUserDataDir() / "Preferences");
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Preferences saved with File > Preferences > Save to a file.");
			ImGui::EndCombo();
		}
		if (!s_prefsFileError.empty())
			ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_prefsFileError.c_str());
	}
	if (!s_error.empty())
		ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_error.c_str());
	if ((ImGui::Button("Create World") || enter) && !s_templates.empty()) {
		std::optional<fs::path> prefs; // ("own", and "kept" for a world that is not a base world: as before)
		if (s_prefs == "usual")
			prefs = fs::path();
		else if (s_prefs == "file")
			prefs = s_prefsFile;
		else if (s_prefs == "kept" && IsBaseWorld(s_templates[s_template]))
			prefs = newWorldSettingsFile();
		if (CreateWorld(s_name, s_templates[s_template], s_error, prefs)) {
			std::string created = s_name;
			s_name[0] = 0;
			return created;
		}
	}
	return "";
}

// (a setting is one word, and a world's name may have spaces: kept as slashes,
// which no name has)
static std::string worldSetting(const std::string& key) {
	std::string v = readPlayerSetting(key);
	std::replace(v.begin(), v.end(), '/', ' ');
	return v;
}

static void setWorldSetting(const std::string& key, std::string name) {
	std::replace(name.begin(), name.end(), ' ', '/');
	writePlayerSetting(key, name);
}

std::string DefaultWorld() {
	return worldSetting("default-world");
}

void SetDefaultWorld(const std::string& name) {
	setWorldSetting("default-world", name);
}

// The world opened without asking, if the player has chosen one (the
// chooser's checkbox, Preferences > World; a player's wish
// passed on by the owner, 2026-11-22). While it opens, a setting says so: if
// that start never finished, the next one shows the chooser, so a world that
// will not open can be got away from.
void DefaultWorldOpened() {
	if (!readPlayerSetting("default-world-opening").empty())
		writePlayerSetting("default-world-opening", "");
}

// ---- File > World Picker -------------------------------------------------------

namespace {
bool s_picker_open = false;
std::string s_picker_select;
} // namespace

// A copy of a world that is not open, whole (its password too)
static bool CopyClosedWorld(const WorldEntry& w, const std::string& name, std::string& error) {
	if (!ValidWorldName(name, error))
		return false;
	const fs::path to = GetWorldsDirectory() / name;
	std::error_code ec;
	if (fs::exists(to, ec)) { // (a folder with no world in it: not ours to fill or remove)
		error = "There is already a world with that name.";
		return false;
	}
	fs::copy(w.dir, to, fs::copy_options::recursive, ec);
	if (ec) {
		error = fmt::format("Couldn't create the world: {}", ec.message());
		fs::remove_all(to, ec);
		return false;
	}
	fmt::print("* Copied world '{}' to '{}'\n", w.name, name);
	return true;
}

// What can be done with a world of a list, and what that asks first: shared
// by the World Picker and the chooser at start-up, which had only Open
// (owner, 2026-12-31: "can you put delete and whatever other options we have
// elsewhere in here?")
namespace {
struct WorldActions {
	enum Asking { NONE,
		OPEN,
		PROTECT,
		UNPROTECT,
		DELETE,
		COPY };
	int asking = NONE;
	char old[128] = "", pw[128] = "", pw2[128] = "", name[64] = "";
	std::string message;
	std::string select; // the world to choose in the list next ("" as it is)
	bool deleted = false; // the one chosen went to the Trash, just now
	bool focus = false;

	void ask(int what) {
		asking = what;
		old[0] = pw[0] = pw2[0] = name[0] = 0;
		message.clear();
		focus = what != NONE;
	}

	// the next button beside the last one, or under it where it has no room
	static void beside(const char* label) {
		ImGui::SameLine();
		if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(label).x + 2 * ImGui::GetStyle().FramePadding.x)
			ImGui::NewLine();
	}

	void protectButtons(bool locked) {
		if (ImGui::Button(locked ? "Change Password..." : "Protect..."))
			ask(PROTECT);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("A password asked before the world opens here, is deleted, or is unprotected.\nIt keeps it from being opened in Zeetures; its files are not encrypted.");
		beside("Unprotect...");
		ImGui::BeginDisabled(!locked);
		if (ImGui::Button("Unprotect..."))
			ask(UNPROTECT);
		ImGui::EndDisabled();
	}

	void deleteButton(bool current) {
		ImGui::BeginDisabled(current);
		if (ImGui::Button("Delete..."))
			ask(DELETE);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip(current ? "Open another world first to delete this one." : "Puts the world in the Trash, with its save, photos, and settings.");
	}

	// what is asked, under the buttons, and what came of it; true once `w`
	// is to be opened
	bool draw(const WorldEntry& w, bool current) {
		const bool locked = WorldProtected(w.dir);
		if (asking == OPEN && !locked) {
			ask(NONE);
			return true;
		}
		bool open = false;
		if (asking != NONE) {
			ImGui::Separator();
			const bool needOld = locked && asking != COPY; // (its copy has the password too)
			if (asking == DELETE) {
				const float top = ImGui::GetCursorPosY();
				warningSign(ImGui::GetFontSize() * 2.6f);
				ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 3.6f, top));
				ImGui::BeginGroup();
				ImGui::TextWrapped("Delete %s? It goes to the Trash with its save, photos, and settings, and can be put back from there.", w.name.c_str());
				ImGui::EndGroup();
				// (in few words it is less high than the sign: Japanese)
				ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), top + ImGui::GetFontSize() * 2.6f + ImGui::GetStyle().ItemSpacing.y));
			} else if (asking == PROTECT)
				ImGui::TextWrapped(locked ? "A new password for %s:" : "A password for %s, asked before it opens, is deleted, or is unprotected:", w.name.c_str());
			else if (asking == UNPROTECT)
				ImGui::TextWrapped("Take the password off %s:", w.name.c_str());
			else if (asking == COPY)
				ImGui::TextWrapped("Name for the new world:");
			else
				ImGui::TextWrapped("%s is protected.", w.name.c_str());
			bool enter = false;
			// (the first box is ready to type in, and Enter in the last is
			// the button)
			auto box = [&](const char* label, char* text, size_t size, bool last, ImGuiInputTextFlags flags) {
				if (focus) {
					ImGui::SetKeyboardFocusHere();
					focus = false;
				}
				ImGui::SetNextItemWidth(220);
				if (ImGui::InputText(label, text, size, flags | (last ? ImGuiInputTextFlags_EnterReturnsTrue : 0)) && last)
					enter = true;
			};
			if (needOld)
				box("Its password##pickerold", old, sizeof(old), asking != PROTECT && asking != DELETE, ImGuiInputTextFlags_Password);
			if (asking == PROTECT) {
				box("New password", pw, sizeof(pw), false, ImGuiInputTextFlags_Password);
				box("Again", pw2, sizeof(pw2), true, ImGuiInputTextFlags_Password);
			}
			if (asking == COPY)
				box("##copyname", name, sizeof(name), true, 0);
			const char* go = asking == OPEN ? "Open it" : asking == PROTECT ? "Protect" : asking == UNPROTECT ? "Unprotect" : asking == COPY ? "Copy" : "Delete";
			ImGui::PushID("go"); // (the Copy that asks is there too)
			const bool pressed = asking == DELETE ? warningButton(w.name) : ImGui::Button(go);
			ImGui::PopID();
			if (asking != DELETE)
				ImGui::SameLine();
			const bool cancel = ImGui::Button("Cancel", asking == DELETE ? ImVec2(WIDTH, 0) : ImVec2(0, 0));
			if (pressed || enter)
				open = act(w, current, needOld);
			else if (cancel)
				ask(NONE);
		}
		if (!message.empty())
			ImGui::TextWrapped("%s", message.c_str());
		return open;
	}

private:
	static constexpr float WIDTH = 384; // px, of what asks before a world is deleted

	// Deleting is asked for with a warning sign and one big red button, and
	// never by Enter (owner, 2026-12-31: "make sure there is a big warning
	// button when you click to delete a world!")
	static void warningSign(float size) {
		const ImVec2 at = ImGui::GetCursorScreenPos() + ImVec2(2, 2);
		ImDrawList* d = ImGui::GetWindowDrawList();
		const ImU32 yellow = IM_COL32(255, 205, 40, 255), black = IM_COL32(20, 20, 20, 255);
		const float cx = at.x + size / 2;
		d->AddTriangleFilled(ImVec2(cx, at.y), ImVec2(at.x + size, at.y + size * 0.9f), ImVec2(at.x, at.y + size * 0.9f), yellow);
		d->AddRectFilled(ImVec2(cx - size * 0.05f, at.y + size * 0.3f), ImVec2(cx + size * 0.05f, at.y + size * 0.6f), black);
		d->AddRectFilled(ImVec2(cx - size * 0.05f, at.y + size * 0.68f), ImVec2(cx + size * 0.05f, at.y + size * 0.78f), black);
	}
	static bool warningButton(const std::string& world) {
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.08f, 0.08f, 1));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.93f, 0.16f, 0.14f, 1));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.6f, 0.04f, 0.04f, 1));
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
		ImGui::SetWindowFontScale(1.5f);
		const std::string named = "Delete " + world;
		const bool pressed = ImGui::Button(ImGui::CalcTextSize(named.c_str()).x < WIDTH - 16 ? named.c_str() : "Delete", ImVec2(WIDTH, ImGui::GetFontSize() * 2.4f));
		ImGui::SetWindowFontScale(1);
		ImGui::PopStyleColor(4);
		return pressed;
	}

	bool act(const WorldEntry& w, bool current, bool needOld) {
		if (needOld && !WorldPasswordRight(w.dir, old)) {
			message = "That is not its password.";
			old[0] = 0;
			focus = true;
			return false;
		}
		if (asking == PROTECT && (!pw[0] || std::string(pw) != pw2)) {
			message = !pw[0] ? "Type a password." : "The two passwords are not the same.";
			return false;
		}
		if (asking == COPY) {
			const std::string to = name;
			if (std::string why; !CopyClosedWorld(w, to, why)) {
				message = why;
				focus = true;
				return false;
			}
			ask(NONE);
			select = to;
			return false;
		}
		const int what = asking;
		const std::string password = pw;
		ask(NONE);
		if (what == OPEN)
			return true;
		if (what == PROTECT)
			message = SetWorldPassword(w.dir, password) ? w.name + " is protected." : "Couldn't protect it.";
		else if (what == UNPROTECT)
			message = SetWorldPassword(w.dir, "") ? w.name + " is no longer protected." : "Couldn't unprotect it.";
		else if (current)
			message = "Open another world first to delete this one.";
		else if (moveToTrash(w.dir)) {
			if (DefaultWorld() == w.name)
				SetDefaultWorld("");
			message = w.name + " is in the Trash.";
			deleted = true;
		} else
			message = "Couldn't move it to the Trash.";
		return false;
	}
};
} // namespace

void OpenWorldPicker(const std::string& select) {
	s_picker_open = true;
	s_picker_select = select;
}

void DrawWorldPicker() {
	// developer aids: OPENC2E_OPEN_KITS with "worldpicker" opens it;
	// OPENC2E_TEST_WORLD_PICKER="NAME,PASSWORD" protects that world, checks
	// the password right and wrong, unprotects it, then puts it in the Trash
	// (headless tests in a throwaway home), printing each step
	static bool s_test_done = false;
	if (!s_test_done) {
		s_test_done = true;
		if (const char* k = devenv("OPENC2E_OPEN_KITS"); k && std::string(k).find("worldpicker") != std::string::npos)
			OpenWorldPicker();
		if (const char* t = devenv("OPENC2E_TEST_WORLD_PICKER")) {
			std::string spec = t;
			size_t comma = spec.find(',');
			auto w = FindWorld(spec.substr(0, comma));
			std::string pw = comma == std::string::npos ? "secret" : spec.substr(comma + 1);
			if (w) {
				bool before = WorldProtected(w->dir);
				fmt::print("* WORLD PICKER test {}: protected {}\n", w->name, before);
				bool set = SetWorldPassword(w->dir, pw);
				bool locked = WorldProtected(w->dir);
				fmt::print("* WORLD PICKER test: protect {}, protected {}\n", set, locked);
				bool right = WorldPasswordRight(w->dir, pw), wrong = WorldPasswordRight(w->dir, pw + "x");
				fmt::print("* WORLD PICKER test: right password {}, wrong password {}\n", right, wrong);
				bool unset = SetWorldPassword(w->dir, "");
				locked = WorldProtected(w->dir);
				fmt::print("* WORLD PICKER test: unprotect {}, protected {}\n", unset, locked);
				SetWorldPassword(w->dir, pw);
				locked = WorldProtected(w->dir);
				bool trashed = moveToTrash(w->dir);
				bool still = (bool)FindWorld(w->name);
				fmt::print("* WORLD PICKER test: protected again {}; to the Trash {}, still there {}\n", locked, trashed, still);
			} else
				fmt::print("* WORLD PICKER test: no world {}\n", spec);
		}
	}
	if (!s_picker_open)
		return;
	static int s_selected = -1;
	static WorldActions s_act;
	auto worlds = ListWorlds();
	// (developer aid: OPENC2E_TEST_PICKER_ASK=delete or protect opens it
	// asking that, for snapshots)
	static bool s_test_ask = true;
	if (s_test_ask) {
		s_test_ask = false;
		if (const char* t = devenv("OPENC2E_TEST_PICKER_ASK"))
			s_act.ask(std::string(t) == "protect" ? WorldActions::PROTECT : WorldActions::DELETE);
	}
	if (!s_picker_select.empty()) {
		for (int i = 0; i < (int)worlds.size(); i++)
			if (worlds[i].name == s_picker_select)
				s_selected = i;
		s_picker_select.clear();
		s_act.ask(WorldActions::NONE);
	}
	if (s_selected < 0 || s_selected >= (int)worlds.size()) {
		s_selected = 0;
		for (int i = 0; i < (int)worlds.size(); i++)
			if (worlds[i].name == engine.currentworld)
				s_selected = i;
	}
	ImGuiIO& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGuiUtils::KeepInGameWindow();
	// (sized to what it holds, so a question or password box opens below
	// the buttons instead of out of sight; owner, 2026-11-27)
	if (!ImGui::Begin("World Picker", &s_picker_open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::End();
		return;
	}
	ImGui::TextUnformatted("Your worlds:");
	const float pickerWidth = 400;
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + pickerWidth);
	if (ImGui::BeginListBox("##pickerworlds", ImVec2(pickerWidth, 180))) {
		for (int i = 0; i < (int)worlds.size(); i++) {
			const auto& w = worlds[i];
			std::string label = w.name;
			if (w.name == engine.currentworld)
				label += "  " + UiLanguage::shown("(open now)");
			if (WorldProtected(w.dir))
				label += "  " + UiLanguage::shown("(protected)");
			if (w.name == DefaultWorld())
				label += "  " + UiLanguage::shown("(opens at launch)");
			const ImGui::TextAsIs asIs;
			if (ImGui::Selectable((label + "##" + w.name).c_str(), i == s_selected, ImGuiSelectableFlags_AllowDoubleClick)) {
				if (i != s_selected)
					s_act.ask(WorldActions::NONE);
				s_selected = i;
				if (ImGui::IsMouseDoubleClicked(0) && w.name != engine.currentworld)
					s_act.ask(WorldActions::OPEN);
			}
		}
		ImGui::EndListBox();
	}
	if (worlds.empty()) {
		ImGui::PopTextWrapPos();
		ImGui::End();
		return;
	}
	const WorldEntry w = worlds[s_selected];
	const bool current = w.name == engine.currentworld;
	// Open: at once, or after its password
	ImGui::BeginDisabled(current);
	if (ImGui::Button("Open"))
		s_act.ask(WorldActions::OPEN);
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip(current ? "This is the world you are playing." : "Saves this world and opens that one (Zeetures starts again in it).");
	ImGui::SameLine();
	s_act.protectButtons(WorldProtected(w.dir));
	WorldActions::beside("Delete...");
	s_act.deleteButton(current);
	const bool open = s_act.draw(w, current);
	if (s_act.deleted) {
		s_act.deleted = false;
		s_selected = -1;
	}
	if (open) {
		ImGui::PopTextWrapPos();
		ImGui::End();
		RelaunchIntoWorld(w.name);
		return;
	}
	ImGui::PopTextWrapPos();
	ImGui::End();
}

static fs::path worldNotOpenedFile() {
	return getUserDataDir() / "world-not-opened.txt";
}

void NoteWorldNotOpened(const fs::path& file, const WorldNotOpened& note) {
	std::error_code ec;
	fs::create_directories(file.parent_path(), ec);
	std::ofstream(file, std::ios::binary) << note.name << "\n"
										  << note.why;
}

std::optional<WorldNotOpened> TakeWorldNotOpened(const fs::path& file) {
	WorldNotOpened note;
	{
		std::ifstream in(file, std::ios::binary);
		if (!in || !std::getline(in, note.name) || note.name.empty())
			return std::nullopt;
		note.why.assign(std::istreambuf_iterator<char>(in), {});
	}
	std::error_code ec;
	fs::remove(file, ec);
	return note;
}

void ReturnToChooser(const WorldNotOpened& note) {
	NoteWorldNotOpened(worldNotOpenedFile(), note);
	RelaunchIntoWorld("");
}

std::string RunWorldChooser() {
	const std::optional<WorldNotOpened> notOpened = TakeWorldNotOpened(worldNotOpenedFile());
	std::string chosen;
	bool quit = false;
	bool creating = ListWorlds().empty();
	std::string byDefault = DefaultWorld();
	if (!byDefault.empty() && !FindWorld(byDefault))
		byDefault.clear(); // (renamed or deleted since)
	const bool failed = !byDefault.empty() && worldSetting("default-world-opening") == byDefault;
	// (a protected world is never opened without its password: the chooser
	// asks, with it selected)
	const bool lockedDefault = !byDefault.empty() && WorldProtected(FindWorld(byDefault)->dir);
	if (!byDefault.empty() && !failed && !lockedDefault && !notOpened) {
		setWorldSetting("default-world-opening", byDefault);
		return byDefault;
	}
	DefaultWorldOpened();
	bool always = failed || lockedDefault || (notOpened && !byDefault.empty()); // (kept ticked, not lost)
	DrawNewWorldForm(true);
	// developer aid: OPENC2E_TEST_CHOOSER_SHOT=FILE.bmp takes a picture of the
	// chooser, then quits
	const char* testShot = devenv("OPENC2E_TEST_CHOOSER_SHOT");
	int frames = 0;
	// developer aid: OPENC2E_TEST_CHOOSER_DO=FILE uses the chooser from a
	// list of lines, one every 12 frames: "click X Y" (in the game window),
	// "type TEXT", "enter", "shot FILE.bmp", "quit"
	std::vector<std::string> todo;
	size_t did = 0;
	if (const char* f = devenv("OPENC2E_TEST_CHOOSER_DO")) {
		std::ifstream in(f);
		for (std::string line; std::getline(in, line);)
			todo.push_back(line);
	}

	get_backend()->run([&] {
		if (testShot && ++frames == 20)
			get_backend()->requestScreenshot(testShot);
		if (testShot && frames == 40)
			quit = true;
		BackendEvent e;
		while (get_backend()->pollEvent(e)) {
			if (e.type == eventquit)
				quit = true;
		}
		if (did < todo.size()) {
			frames++;
			ImGuiIO& io = ImGui::GetIO();
			std::istringstream l(todo[did]);
			std::string what, rest;
			l >> what;
			float mx = 0, my = 0;
			if (what == "click" && l >> mx >> my) {
				const ImVec2 at = ImGuiUtils::GameWindowPos() + ImVec2(mx, my);
				io.AddMousePosEvent(at.x, at.y);
				if (frames % 12 == 4 || frames % 12 == 7)
					io.AddMouseButtonEvent(0, frames % 12 == 4);
			} else if (frames % 12 == 4) {
				std::getline(l >> std::ws, rest);
				if (what == "type")
					io.AddInputCharactersUTF8(rest.c_str());
				else if (what == "shot")
					get_backend()->requestScreenshot(rest);
				else if (what == "quit")
					quit = true;
			}
			if (what == "enter" && (frames % 12 == 4 || frames % 12 == 7))
				io.AddKeyEvent(ImGuiKey_Enter, frames % 12 == 4);
			if (frames % 12 == 11)
				did++;
		}
		if (quit)
			return false;
		get_backend()->getMainRenderTarget()->renderClear();

		ImGuiIO& io = ImGui::GetIO();
		ImGui::SetNextFrameWantCaptureMouse(true); // (the pointer shows everywhere: there is no hand yet)
		ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(400, 0));
		ImGuiUtils::KeepInGameWindow();
		ImGui::Begin("Choose a World", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
		static int s_selected = 0;
		static WorldActions s_act;
		auto worlds = ListWorlds();
		if (static bool first = true; first) {
			first = false;
			for (int i = 0; i < (int)worlds.size(); i++)
				if (worlds[i].name == byDefault)
					s_selected = i;
			if (lockedDefault && !failed)
				s_act.ask(WorldActions::OPEN); // (its password)
			// (developer aid: OPENC2E_TEST_CHOOSER_ASK=protect, copy or
			// delete opens it asking that, for snapshots)
			if (const char* t = devenv("OPENC2E_TEST_CHOOSER_ASK"))
				s_act.ask(std::string(t) == "protect" ? WorldActions::PROTECT : std::string(t) == "copy" ? WorldActions::COPY : WorldActions::DELETE);
		}
		if (!s_act.select.empty()) { // (the copy just made)
			for (int i = 0; i < (int)worlds.size(); i++)
				if (worlds[i].name == s_act.select)
					s_selected = i;
			s_act.select.clear();
		}
		if (!creating && !worlds.empty()) {
			if (notOpened) {
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.8f, 0.2f, 0.2f, 1.0f));
				ImGui::TextWrapped("%s could not be opened.", notOpened->name.c_str());
				ImGui::PopStyleColor();
				ImGui::TextWrapped("There is something in its world file that Zeetures cannot use. The file has not been changed. You can open another world, or start a new one.");
				if (!notOpened->why.empty())
					ImGui::TextWrapped("Details: %s", notOpened->why.c_str());
				ImGui::Separator();
			} else if (failed) {
				ImGui::TextWrapped("%s was not opened by itself this time, as Zeetures closed while opening it the last time.", byDefault.c_str());
				ImGui::Spacing();
			}
			ImGui::Text("Your worlds:");
			if (ImGui::BeginListBox("##worlds", ImVec2(-1, 160))) {
				for (int i = 0; i < (int)worlds.size(); i++) {
					std::string label = worlds[i].name;
					if (WorldProtected(worlds[i].dir))
						label += "  " + UiLanguage::shown("(protected)");
					const ImGui::TextAsIs asIs; // (a world's name)
					if (ImGui::Selectable((label + "##" + worlds[i].name).c_str(), i == s_selected, ImGuiSelectableFlags_AllowDoubleClick)) {
						if (i != s_selected)
							s_act.ask(WorldActions::NONE);
						s_selected = i;
						if (ImGui::IsMouseDoubleClicked(0))
							s_act.ask(WorldActions::OPEN);
					}
				}
				ImGui::EndListBox();
			}
			s_selected = std::clamp(s_selected, 0, (int)worlds.size() - 1);
			const WorldEntry w = worlds[s_selected];
			if (ImGui::Button("Copy"))
				s_act.ask(WorldActions::COPY);
			WorldActions::beside("Change Password...");
			s_act.protectButtons(WorldProtected(w.dir));
			WorldActions::beside("Delete...");
			s_act.deleteButton(false);
			if (s_act.draw(w, false))
				chosen = w.name;
			if (s_act.deleted) {
				s_act.deleted = false;
				if (w.name == byDefault)
					always = false; // (it was ticked for the one deleted)
			}
			ImGui::Separator();
			ImGui::Checkbox("Always open this world at launch", &always);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Skips this window from now on.\nPreferences > World turns it off again.");
			if (ImGui::Button("Open"))
				s_act.ask(WorldActions::OPEN);
			ImGui::SameLine();
			if (ImGui::Button("New World..."))
				creating = true;
			ImGui::SameLine();
			if (ImGui::Button("Quit"))
				quit = true;
		} else {
			ImGui::TextWrapped(worlds.empty() ? "Welcome! Name your first world." : "New world");
			ImGui::Separator();
			std::string created = DrawNewWorldForm(false);
			if (!created.empty())
				chosen = created;
			if (!worlds.empty()) {
				ImGui::SameLine();
				if (ImGui::Button("Back"))
					creating = false;
			}
			ImGui::SameLine();
			if (ImGui::Button("Quit"))
				quit = true;
		}
		ImGui::End();
		return chosen.empty() && !quit;
	});

	if (quit)
		return "";
	if (always) {
		SetDefaultWorld(chosen);
		setWorldSetting("default-world-opening", chosen);
	} else if (!DefaultWorld().empty())
		SetDefaultWorld("");
	return chosen;
}

} // namespace Openc2eImgui
