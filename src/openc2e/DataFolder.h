#pragma once

// Where Zeetures keeps its things (owner, 2026-12-19: players choose the
// folder). The base folder holds what openc2e kept in ~/.openc2e
// (Documents\My Games on Windows, ~/Documents/openc2e Data on a Mac): the per-game
// folder ("Creatures 2": worlds, genomes, imported breeds, preferences), the
// remembered game folder (game-folder.txt) and the logs.
//
// Which base is used, in order:
//   - a "zeetures-data" folder beside the program: portable mode, wins over
//     everything (a USB stick played from on any computer);
//   - the folder named in data-folder.txt, the pointer, which stays in the
//     usual place;
//   - the usual place.
// A pointer to a folder that is not there (a drive unplugged) is never
// silently replaced by a fresh start: the player is asked (startUp).
//
// On Windows the usual place, Documents\My Games, is not ours alone: other
// games keep their saves there. So only our own things (isOurs) are ever
// counted, copied or removed. Until 0.91.0 a move, or a first start with
// another folder chosen, took everything in My Games with it (a player's
// report, 2026-12-22).
//
// What stays in the usual place whatever is chosen: the pointer itself, and
// the log of a start that could not reach the chosen folder (the player
// chose "the usual place this time", or quit at that question).
//
// Moving is copy, check, switch, then remove: every file is copied, then
// compared byte for byte with its original; only then is the pointer
// written, and only after that are the old copies removed (for the whole
// data folder by the next start, from a list left in the new folder, so
// nothing is removed while this run may still have it open). A failure at any step before the switch
// removes what the copy made and leaves the old folder whole and in use.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace DataFolder {

inline constexpr const char* kPointerName = "data-folder.txt";
inline constexpr const char* kPortableName = "zeetures-data";
inline constexpr const char* kBackupsPointerName = "backups-folder.txt";
inline constexpr const char* kLeftoversName = "zeetures-move-leftovers.txt";
// in a copy being made, until every file is checked: a copy cut short (the
// program closed part way) is never taken for a whole one
inline constexpr const char* kUnfinishedName = "zeetures-copy-unfinished.txt";
// the folder a chosen folder that already holds other things gets for us
inline constexpr const char* kWrapName = "Zeetures";

enum class Where {
	USUAL, // the usual place
	CHOSEN, // the folder in the pointer
	PORTABLE, // zeetures-data beside the program
	USUAL_THIS_TIME, // the chosen folder was missing; the usual place this run only
};

// ---- small pieces (unit tested) ----------------------------------------------

std::string utf8(const std::filesystem::path& p);
std::filesystem::path fromUtf8(const std::string& s);

// the folder named in a pointer file (its first line that is not a comment),
// or empty
std::filesystem::path readPointer(const std::filesystem::path& file);
// writes the pointer by a new file renamed over the old (never half
// written); an empty folder removes the pointer
bool writePointer(const std::filesystem::path& file, const std::filesystem::path& folder, std::string& err);

// whether a folder holds Zeetures' things: a per-game folder ("Creatures 2",
// or openc2e's "Creatures 1"), and no unfinished copy
bool holdsData(const std::filesystem::path& folder);
// whether a folder is missing or has nothing in it
bool isEmptyFolder(const std::filesystem::path& folder);
// whether a folder holds a copy that was cut short
bool holdsUnfinishedCopy(const std::filesystem::path& folder);

// whether a name at the top of a base folder is one Zeetures makes: a
// per-game folder, the remembered game folder, the pointers, the logs...
bool isOurs(const std::filesystem::path& name);

struct Resolved {
	std::filesystem::path base;
	Where where = Where::USUAL;
	std::filesystem::path missing; // the chosen folder, when it is not there
	bool firstStart = false; // nothing kept anywhere yet: ask where to keep things
};
// usual: the usual base; programDir: the folder the program is in (empty:
// no portable mode)
Resolved resolve(const std::filesystem::path& usual, const std::filesystem::path& programDir);

// ---- copy, check, switch, remove ---------------------------------------------

struct Plan {
	std::filesystem::path from, to;
	std::vector<std::filesystem::path> files; // relative to from
	std::vector<std::uintmax_t> sizes;
	std::vector<std::filesystem::path> dirs; // relative, parents first
	std::uintmax_t bytes = 0;
	std::vector<std::filesystem::path> skipped; // logs already at the destination (theirs kept)
};

struct Progress {
	std::atomic<std::uintmax_t> done{0}, total{0}; // bytes copied plus bytes checked
	std::atomic<int> files{0}, filesTotal{0};
	std::atomic<int> stage{0}; // 0 listing, 1 copying, 2 checking, 3 finished
	std::atomic<bool> cancel{false};
};

// what a copy made at the destination, for undoing it
struct Made {
	std::vector<std::filesystem::path> files, dirs;
};

// The quick checks, without looking inside: to is not from, nor inside it,
// nor around it.
bool checkTarget(const std::filesystem::path& from, const std::filesystem::path& to, std::string& err);
// Lists what moving from into to would copy: of a base folder, only what is
// ours at its top (Take::OURS); of a folder that is all ours (the usual
// Backups folder), everything. skipTop: names at the top of
// from that are left out (the pointer, logs...). Fails, saying why, when to
// is from, one is inside the other, or a file is already there (except the
// logs, which are left as they are).
enum class Take { OURS, EVERYTHING };
bool makePlan(const std::filesystem::path& from, const std::filesystem::path& to, const std::vector<std::string>& skipTop, Plan& plan, std::string& err, Take take = Take::OURS);
// Copies every file of the plan, then compares each copy with its original
// (size, then every byte). On any failure (or progress.cancel) what it made
// is removed again and it returns false.
bool copyAndCheck(const Plan& plan, Progress& progress, Made& made, std::string& err);
void undo(const Made& made);
// The whole move up to the switch: copyAndCheck, then switchOver (writing
// the pointer). If switchOver fails, the copies are removed again. Nothing
// of plan.from is ever touched.
bool copyCheckSwitch(const Plan& plan, Progress& progress, const std::function<bool(std::string&)>& switchOver, std::string& err);

struct Removal {
	int removed = 0;
	std::vector<std::filesystem::path> kept; // changed since the copy, or would not go
};
// Removes the old copies: each file of the plan still the size it was
// copied at (logs whatever their size), then its folders that are left
// empty, deepest first, and plan.from itself if removeFrom and empty.
Removal removeOld(const Plan& plan, bool removeFrom);

// the list of old copies to remove, left in the new folder for the next
// start (kLeftoversName). Reading it leaves out what is not ours, so a list
// 0.90.0 or 0.91.0 wrote removes nobody else's files
bool writeLeftovers(const Plan& plan, std::string& err);
bool readLeftovers(const std::filesystem::path& base, Plan& plan);

// developer aids for the tests: the Nth file copied (from 0) fails, or its
// copy is changed after copying, so the check finds it
struct TestHooks {
	int failCopyAt = -1;
	int corruptAt = -1;
};
TestHooks& testHooks();

// ---- this run ----------------------------------------------------------------

// main(), before the log opens: works out the base; asks if the chosen
// folder is missing (and quits if the player says so); removes the old
// copies a move left. Command-line options that skip questions (-d, --world,
// --help...) are read from argv.
void startUp(int argc, char* argv[]);
// what startUp found, said once the log is open
void printStartNotes();

std::filesystem::path usualBase();
std::filesystem::path pointerFile();
// the folder the program is in (beside the AppImage, beside Zeetures.app)
std::filesystem::path programDirectory();
std::filesystem::path portableFolder();

// the base in use (worked out on first use if startUp was not called)
const std::filesystem::path& base();
Where where();
// the chosen folder that was missing at start (USUAL_THIS_TIME)
const std::filesystem::path& missingFolder();

// whether the first-start question should be shown (no data anywhere, a
// player's start: no -d, no --world)
bool welcomeWanted();
// whether the player is to be asked for a language (LanguageWindow.h): the
// same, or with an empty zeetures-data beside the program
bool languageWanted();
// this run's base becomes newBase (the first-start question's answer)
void switchBase(const std::filesystem::path& newBase, Where where);
// whether the usual base was made by this run (nothing was there before)
bool usualMadeThisRun();

// The log: main() says how to move it (reopening stdout and stderr on the
// new folder's zeetures-log.txt), and the crash file's place on Windows.
void setLogMover(std::function<void(const std::filesystem::path& newBase)> mover);
void moveLogTo(const std::filesystem::path& newBase);

// while a move runs, nothing may save into the folder being copied
bool moving();
void setMoving(bool on);

// World backups: their own folder if the player chose one (the backups
// pointer in the base), else Backups in the per-game folder
std::filesystem::path backupsPointerFile();
std::filesystem::path chosenBackupsFolder(); // empty: in the folder above
bool setChosenBackupsFolder(const std::filesystem::path& folder, std::string& err); // empty: back to the folder above
std::filesystem::path defaultBackupsFolder(); // storageDirectory()/Backups
std::filesystem::path worldBackupsFolder();

// the target for a folder the player chose: the folder itself if it holds
// Zeetures' things or is empty, else a "Zeetures" folder in it
std::filesystem::path targetFor(const std::filesystem::path& chosen);

// "1.2 GB", "950 MB", "12 KB"
std::string sizeText(std::uintmax_t bytes);

} // namespace DataFolder
