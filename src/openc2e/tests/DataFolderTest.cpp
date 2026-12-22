// Where Zeetures keeps its things (DataFolder.h): the pointer, portable
// mode, and the copy-check-switch of a move, including failures part way.

#include "DataFolder.h"

#include <fstream>
#include <gtest/gtest.h>
#include <random>
#include <string>

namespace fs = std::filesystem;
using namespace DataFolder;

namespace {

struct TempDir {
	fs::path p;
	TempDir() {
		std::random_device rd;
		p = fs::temp_directory_path() / ("zeetures-datafolder-test-" + std::to_string(rd()));
		fs::create_directories(p);
	}
	~TempDir() {
		std::error_code ec;
		fs::remove_all(p, ec);
	}
};

void writeFile(const fs::path& p, const std::string& text) {
	fs::create_directories(p.parent_path());
	std::ofstream(p, std::ios::binary) << text;
}

std::string readFile(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return std::string(std::istreambuf_iterator<char>(in), {});
}

// a small data folder: a world, genomes, a log, the pointer and a name
// outside ASCII
void makeHome(const fs::path& base) {
	writeFile(base / "game-folder.txt", "/games/Creatures 2\n");
	writeFile(base / "zeetures-log.txt", "log\n");
	writeFile(base / kPointerName, "/elsewhere\n");
	writeFile(base / "Creatures 2" / "settings.txt", "a 1\n");
	writeFile(base / "Creatures 2" / "Worlds" / "Home" / "save" / "state.txt", std::string(300000, 'x'));
	writeFile(base / "Creatures 2" / "Genetics" / "abcd.gen", "genes");
	writeFile(base / fs::path(u8"Creatures 2/Worlds/Grüße 世界/photo.txt"), "picture");
	fs::create_directories(base / "Creatures 2" / "Eggs"); // (empty, kept)
}

struct NoHooks {
	~NoHooks() { testHooks() = TestHooks{}; }
};

} // namespace

TEST(DataFolder, PointerRoundTripWithLettersOutsideAscii) {
	TempDir t;
	const fs::path folder = t.p / fs::path(u8"Données de Zeetures/世界");
	std::string err;
	ASSERT_TRUE(writePointer(t.p / kPointerName, folder, err)) << err;
	EXPECT_EQ(readPointer(t.p / kPointerName), folder);
	EXPECT_FALSE(fs::exists(t.p / (std::string(kPointerName) + ".new")));
	// comments, a byte-order mark and Windows line ends are skipped
	writeFile(t.p / "p.txt", "\xEF\xBB\xBF# a note\r\n\r\n  /some/where  \r\n");
	EXPECT_EQ(readPointer(t.p / "p.txt"), fs::path("/some/where"));
	// an empty folder removes the pointer
	ASSERT_TRUE(writePointer(t.p / kPointerName, fs::path(), err)) << err;
	EXPECT_FALSE(fs::exists(t.p / kPointerName));
	EXPECT_TRUE(readPointer(t.p / kPointerName).empty());
}

TEST(DataFolder, ResolvesUsualChosenMissingAndPortable) {
	TempDir t;
	const fs::path usual = t.p / "usual", program = t.p / "program", chosen = t.p / fs::path(u8"Zeetürés");
	fs::create_directories(program);

	// nothing anywhere: the usual place, and the first start
	Resolved r = resolve(usual, program);
	EXPECT_EQ(r.where, Where::USUAL);
	EXPECT_EQ(r.base, usual);
	EXPECT_TRUE(r.firstStart);

	// the usual place with a game folder in it: not the first start
	fs::create_directories(usual / "Creatures 2");
	r = resolve(usual, program);
	EXPECT_EQ(r.where, Where::USUAL);
	EXPECT_FALSE(r.firstStart);

	// a pointer to a folder that is there
	std::string err;
	fs::create_directories(chosen);
	ASSERT_TRUE(writePointer(usual / kPointerName, chosen, err));
	r = resolve(usual, program);
	EXPECT_EQ(r.where, Where::CHOSEN);
	EXPECT_EQ(r.base, chosen);
	EXPECT_TRUE(r.missing.empty());

	// the folder gone (a drive taken out): said to be missing, never a
	// fresh start in it, nor the first start's question
	fs::remove_all(chosen);
	r = resolve(usual, program);
	EXPECT_EQ(r.missing, chosen);
	EXPECT_EQ(r.base, usual);
	EXPECT_FALSE(r.firstStart);
	fs::remove_all(usual / "Creatures 2");
	EXPECT_FALSE(resolve(usual, program).firstStart);

	// zeetures-data beside the program wins over the pointer
	fs::create_directories(chosen);
	fs::create_directories(program / kPortableName);
	r = resolve(usual, program);
	EXPECT_EQ(r.where, Where::PORTABLE);
	EXPECT_EQ(r.base, program / kPortableName);
	// (and with no program folder known, there is no portable mode)
	EXPECT_EQ(resolve(usual, fs::path()).where, Where::CHOSEN);
}

TEST(DataFolder, TargetForAChosenFolder) {
	TempDir t;
	fs::create_directories(t.p / "empty");
	EXPECT_EQ(targetFor(t.p / "empty"), t.p / "empty");
	EXPECT_EQ(targetFor(t.p / "new"), t.p / "new");
	writeFile(t.p / "busy" / "holiday.jpg", "x");
	EXPECT_EQ(targetFor(t.p / "busy"), t.p / "busy" / kWrapName);
	fs::create_directories(t.p / "stick" / "Creatures 2");
	EXPECT_EQ(targetFor(t.p / "stick"), t.p / "stick");
	EXPECT_TRUE(holdsData(t.p / "stick"));
	EXPECT_FALSE(holdsData(t.p / "busy"));
}

TEST(DataFolder, RefusesTheSameOrNestedFolders) {
	TempDir t;
	makeHome(t.p / "a");
	Plan plan;
	std::string err;
	EXPECT_FALSE(makePlan(t.p / "a", t.p / "a", {}, plan, err));
	EXPECT_FALSE(makePlan(t.p / "a", t.p / "a" / "inside", {}, plan, err));
	EXPECT_FALSE(makePlan(t.p / "a" / "Creatures 2", t.p / "a", {}, plan, err));
	EXPECT_TRUE(makePlan(t.p / "a", t.p / "b", {}, plan, err)) << err;
}

TEST(DataFolder, CopyCheckSwitchThenRemove) {
	TempDir t;
	const fs::path from = t.p / "usual", to = t.p / fs::path(u8"USB Stick/Zeetüres");
	makeHome(from);
	Plan plan;
	std::string err;
	ASSERT_TRUE(makePlan(from, to, {kPointerName, kLeftoversName}, plan, err)) << err;
	EXPECT_EQ(plan.files.size(), 6u); // (not the pointer)
	Progress pr;
	bool switched = false;
	ASSERT_TRUE(copyCheckSwitch(plan, pr, [&](std::string& e) {
		switched = writePointer(from / kPointerName, to, e);
		return switched;
	},
		err))
		<< err;
	EXPECT_TRUE(switched);
	EXPECT_EQ(pr.stage, 3);
	EXPECT_EQ(pr.done.load(), pr.total.load());
	// every file there, the same; the empty folder too; times kept
	for (auto& f : plan.files)
		EXPECT_EQ(readFile(from / f), readFile(to / f)) << f;
	EXPECT_TRUE(fs::is_directory(to / "Creatures 2" / "Eggs"));
	EXPECT_EQ(fs::last_write_time(from / "Creatures 2" / "Genetics" / "abcd.gen"), fs::last_write_time(to / "Creatures 2" / "Genetics" / "abcd.gen"));
	EXPECT_FALSE(fs::exists(to / kPointerName));
	EXPECT_FALSE(fs::exists(to / kUnfinishedName));
	EXPECT_TRUE(holdsData(to));
	EXPECT_EQ(resolve(from, fs::path()).base, to);

	// the list of old copies, read back by the next start, removes them
	ASSERT_TRUE(writeLeftovers(plan, err)) << err;
	Plan left;
	ASSERT_TRUE(readLeftovers(to, left));
	EXPECT_EQ(left.from, from);
	EXPECT_EQ(left.files, plan.files);
	EXPECT_EQ(left.sizes, plan.sizes);
	// (a file changed since the copy is kept, not removed)
	writeFile(from / "Creatures 2" / "settings.txt", "changed after the copy\n");
	Removal r = removeOld(left, false);
	EXPECT_EQ(r.removed, 5);
	ASSERT_EQ(r.kept.size(), 1u);
	EXPECT_EQ(r.kept[0], from / "Creatures 2" / "settings.txt");
	EXPECT_FALSE(fs::exists(from / "Creatures 2" / "Worlds"));
	EXPECT_FALSE(fs::exists(from / "game-folder.txt"));
	EXPECT_TRUE(fs::exists(from / kPointerName)); // (the pointer stays)
	// the new folder still whole
	EXPECT_EQ(readFile(to / "Creatures 2" / "Genetics" / "abcd.gen"), "genes");
}

// a failure part way through the copy: nothing of the old folder is touched,
// what was copied is gone again, and the pointer still names the old folder
// Documents\\My Games on Windows is every game's: a move took them all along
// (a player's report, 2026-12-22)
TEST(DataFolder, OtherGamesStayWhereTheyAre) {
	TempDir t;
	const fs::path usual = t.p / "My Games", to = t.p / "D" / "Zeetures";
	makeHome(usual);
	writeFile(usual / "Skyrim" / "Saves" / "save1.ess", "dragons");
	writeFile(usual / "Terraria" / "Creatures 2" / "world.wld", "not ours either");
	writeFile(usual / "desktop.ini", "[x]");
	Plan plan;
	std::string err;
	ASSERT_TRUE(makePlan(usual, to, {kPointerName, kLeftoversName}, plan, err)) << err;
	for (auto& f : plan.files)
		EXPECT_TRUE(isOurs(*f.begin())) << f;
	for (auto& d : plan.dirs)
		EXPECT_TRUE(isOurs(*d.begin())) << d;
	Progress pr;
	Made made;
	ASSERT_TRUE(copyAndCheck(plan, pr, made, err)) << err;
	EXPECT_FALSE(fs::exists(to / "Skyrim"));
	EXPECT_TRUE(fs::exists(to / "Creatures 2" / "Worlds" / "Home" / "save" / "state.txt"));
	EXPECT_TRUE(fs::exists(to / "game-folder.txt"));
	EXPECT_TRUE(removeOld(plan, false).kept.empty());
	EXPECT_FALSE(fs::exists(usual / "Creatures 2"));
	EXPECT_EQ(readFile(usual / "Skyrim" / "Saves" / "save1.ess"), "dragons");
	EXPECT_EQ(readFile(usual / "Terraria" / "Creatures 2" / "world.wld"), "not ours either");
	EXPECT_TRUE(fs::exists(usual / "desktop.ini"));
}

// a list of old copies left by 0.90.0 or 0.91.0, which had taken them all
TEST(DataFolder, AnOldListRemovesNobodyElsesFiles) {
	TempDir t;
	const fs::path usual = t.p / "My Games", to = t.p / "D" / "Zeetures";
	makeHome(usual);
	writeFile(usual / "Skyrim" / "Saves" / "save1.ess", "dragons");
	Plan plan, back;
	std::string err;
	ASSERT_TRUE(makePlan(usual, to, {kPointerName}, plan, err, Take::EVERYTHING)) << err;
	fs::create_directories(to);
	ASSERT_TRUE(writeLeftovers(plan, err)) << err;
	ASSERT_TRUE(readLeftovers(to, back));
	EXPECT_EQ(back.files.size(), back.sizes.size());
	EXPECT_EQ(back.files.size() + 1, plan.files.size());
	removeOld(back, false);
	EXPECT_FALSE(fs::exists(usual / "Creatures 2"));
	EXPECT_EQ(readFile(usual / "Skyrim" / "Saves" / "save1.ess"), "dragons");
}

TEST(DataFolder, FailureMidwayLeavesTheOldFolderInUse) {
	NoHooks restore;
	TempDir t;
	const fs::path from = t.p / "usual", to = t.p / "new";
	makeHome(from);
	std::string err;
	ASSERT_TRUE(writePointer(from / kPointerName, fs::path(), err)); // (the usual place in use)
	const Resolved before = resolve(from, fs::path());
	for (int which : {0, 1}) {
		for (int at : {0, 3, 5}) {
			testHooks() = TestHooks{};
			if (which == 0)
				testHooks().failCopyAt = at;
			else
				testHooks().corruptAt = at; // (found by the check)
			Plan plan;
			ASSERT_TRUE(makePlan(from, to, {kPointerName, kLeftoversName}, plan, err)) << err;
			Progress pr;
			bool switched = false;
			err.clear();
			EXPECT_FALSE(copyCheckSwitch(plan, pr, [&](std::string&) {
				switched = true;
				return true;
			},
				err));
			EXPECT_FALSE(err.empty());
			EXPECT_FALSE(switched) << "switched over after a failed copy";
			EXPECT_FALSE(fs::exists(to)) << "the half-made copy was left (failure at " << at << ")";
			Resolved now = resolve(from, fs::path());
			EXPECT_EQ(now.base, before.base);
			EXPECT_EQ(now.where, before.where);
			EXPECT_EQ(readFile(from / "Creatures 2" / "Worlds" / "Home" / "save" / "state.txt"), std::string(300000, 'x'));
			EXPECT_EQ(readFile(from / fs::path(u8"Creatures 2/Worlds/Grüße 世界/photo.txt")), "picture");
		}
	}
}

// the switch itself fails (the pointer can't be written): the copies go
TEST(DataFolder, FailedSwitchRemovesTheCopies) {
	TempDir t;
	const fs::path from = t.p / "usual", to = t.p / "new";
	makeHome(from);
	Plan plan;
	std::string err;
	ASSERT_TRUE(makePlan(from, to, {kPointerName}, plan, err));
	Progress pr;
	EXPECT_FALSE(copyCheckSwitch(plan, pr, [](std::string& e) {
		e = "no";
		return false;
	},
		err));
	EXPECT_EQ(err, "no");
	EXPECT_FALSE(fs::exists(to));
	EXPECT_TRUE(fs::exists(from / "Creatures 2" / "Genetics" / "abcd.gen"));
}

// a folder that already has files of the same names: nothing is copied
// (logs excepted: the destination's own are kept)
TEST(DataFolder, FilesAlreadyThereStopTheMove) {
	TempDir t;
	const fs::path from = t.p / "usual", to = t.p / "new";
	makeHome(from);
	writeFile(to / "zeetures-log.txt", "their log");
	Plan plan;
	std::string err;
	ASSERT_TRUE(makePlan(from, to, {kPointerName}, plan, err)) << err;
	ASSERT_EQ(plan.skipped.size(), 1u);
	writeFile(to / "Creatures 2" / "settings.txt", "theirs");
	EXPECT_FALSE(makePlan(from, to, {kPointerName}, plan, err));
	EXPECT_NE(err.find("settings.txt"), std::string::npos) << err;
	EXPECT_EQ(readFile(to / "Creatures 2" / "settings.txt"), "theirs");
}

// a copy cut short (the program closed part way) is never taken for a whole
// one, nor moved into
TEST(DataFolder, UnfinishedCopyIsNotData) {
	TempDir t;
	makeHome(t.p / "half");
	writeFile(t.p / "half" / kUnfinishedName, "");
	EXPECT_FALSE(holdsData(t.p / "half"));
	makeHome(t.p / "usual");
	Plan plan;
	std::string err;
	EXPECT_FALSE(makePlan(t.p / "usual", t.p / "half", {}, plan, err));
	EXPECT_NE(err.find("did not finish"), std::string::npos) << err;
}

// stopped by the player part way: as a failure
TEST(DataFolder, StoppedMoveIsUndone) {
	TempDir t;
	const fs::path from = t.p / "usual", to = t.p / "new";
	makeHome(from);
	Plan plan;
	std::string err;
	ASSERT_TRUE(makePlan(from, to, {}, plan, err));
	Progress pr;
	pr.cancel = true;
	Made made;
	EXPECT_FALSE(copyAndCheck(plan, pr, made, err));
	EXPECT_FALSE(fs::exists(to));
}

TEST(DataFolder, SizeText) {
	EXPECT_EQ(sizeText(512), "512 bytes");
	EXPECT_EQ(sizeText(12 * 1024), "12 KB");
	EXPECT_EQ(sizeText(950ull * 1024 * 1024), "950 MB");
	EXPECT_EQ(sizeText(1288490189ull), "1.2 GB");
}
