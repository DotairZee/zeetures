// A COB's scripts as the old engines ran them (CobManager::oneScript): an
// ENDM in the middle of one stops it there, and only its last ends it. The
// multi-vendors (derk5482, BoBCoB) end each case of their dispensing script
// with ENDM.

#include "openc2e/CobManager.h"

#include <gtest/gtest.h>
#include <string>

TEST(CobScript, MidScriptEndmStops) {
	EXPECT_EQ(CobManager::oneScript("scrp 2 8 1 1,doif pose eq 4,pose 3,endm,else,pose 4,endi,endm"),
		"scrp 2 8 1 1,doif pose eq 4,pose 3,stop,else,pose 4,endi,endm");
	// (any case, any separator)
	EXPECT_EQ(CobManager::oneScript("scrp 2 8 1 1 ENDM\nendi endm"), "scrp 2 8 1 1 stop\nendi endm");
}

TEST(CobScript, OneEndmOrWordsLeftAlone) {
	const std::string one = "inst,new: simp mvdr 16 0 1000 0,setv cls2 2 8 54860,edit,endm";
	EXPECT_EQ(CobManager::oneScript(one), one);
	// (a word containing it, or a string)
	const std::string words = "scrp 2 8 1 1,setv var0 endmx,sndf [endm],endm";
	EXPECT_EQ(CobManager::oneScript(words), words);
	EXPECT_EQ(CobManager::oneScript(""), "");
}
