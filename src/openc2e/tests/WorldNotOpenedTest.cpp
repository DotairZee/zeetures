#include "openc2e/openc2eimgui/WorldChooser.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <string>

namespace fs = std::filesystem;
using namespace Openc2eImgui;

// Why a world would not open is kept across the restart into the chooser,
// and shown once.
TEST(WorldNotOpenedTest, NoteIsTakenOnce) {
	fs::path dir = fs::temp_directory_path() / ("zeetures-notopened-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
	fs::remove_all(dir);
	fs::path file = dir / "world-not-opened.txt";
	EXPECT_FALSE(TakeWorldNotOpened(file));
	NoteWorldNotOpened(file, {"My World", "one line\nand another"});
	auto note = TakeWorldNotOpened(file);
	ASSERT_TRUE(note);
	EXPECT_EQ(note->name, "My World");
	EXPECT_EQ(note->why, "one line\nand another");
	EXPECT_FALSE(TakeWorldNotOpened(file));
	EXPECT_FALSE(fs::exists(file));
	fs::remove_all(dir);
}
