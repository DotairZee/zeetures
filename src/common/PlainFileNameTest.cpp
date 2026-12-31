#include "common/PlainFileName.h"

#include <gtest/gtest.h>

using namespace std::string_literals;

TEST(PlainFileName, TakesOrdinaryNames) {
	for (auto s : {"b05a.s16", "Norn Mum.gen", "4oxl", "a.b.c.wav", "b\xf6ne.att", "console.s16", "com.wav", ".hidden", "it's (2).cob"})
		EXPECT_TRUE(isPlainFileName(s)) << s;
}

TEST(PlainFileName, RefusesPathsAndTricks) {
	for (auto s : {""s, "."s, ".."s, ".. "s, "../x.s16"s, "..\\x.s16"s, "/etc/x"s, "C:\\x.s16"s, "C:x.s16"s, "a/b.s16"s, "x.exe\0.cob"s, "a\nb"s, "nul"s, "CON.wav"s,
			 "aux .s16"s, "lpt1.s16"s, std::string(300, 'a')})
		EXPECT_FALSE(isPlainFileName(s)) << s;
}

TEST(PlainFileName, LastPartOnly) {
	EXPECT_EQ(plainFileName("Images/b05a.s16"), "b05a.s16");
	EXPECT_EQ(plainFileName("Body Data\\b05a.att"), "b05a.att");
	EXPECT_EQ(plainFileName("../../x.desktop"), "x.desktop"); // (into the folder it belongs in)
	EXPECT_EQ(plainFileName("a/.."), "");
	EXPECT_EQ(plainFileName("../new.desktop\0.cob"s), "");
}

TEST(PlainFileName, Photos) {
	EXPECT_TRUE(isPhotoName("photos/4OXL_123.png"));
	for (auto s : {"photos/../../x", "photos/", "x.png", "/photos/x.png", "\\\\server\\share\\x.png", "photos/a/b.png"})
		EXPECT_FALSE(isPhotoName(s)) << s;
}
