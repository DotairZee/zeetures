// The Breed Builder's test creatures leave nothing in a save (TestCreatures.h).

#include "creatures/TestCreatures.h"

#include <gtest/gtest.h>

TEST(TestCreatures, SavesNameNoneOfThem) {
	const std::string text = "metat 3LNQ 93 2239\nmetat 2YUM 89 2239\nbond 2YUM 0.5\r\nname 2YUMMY\nstory 5 1 2YUM fell\ndream moment 4 do:36:2:2YUM\ndream moment 4 harm:2YUM,pain\ngenome-data ab+2YUM/x\nnotice 1 2YUM";
	EXPECT_EQ(TestCreatures::without(text), text); // none yet
	TestCreatures::add("2YUM");
	EXPECT_TRUE(TestCreatures::is("2YUM"));
	EXPECT_FALSE(TestCreatures::is("3LNQ"));
	// whole words only
	EXPECT_EQ(TestCreatures::without(text), "metat 3LNQ 93 2239\nname 2YUMMY\ngenome-data ab+2YUM/x\n");
	TestCreatures::add("3LNQ");
	EXPECT_EQ(TestCreatures::without("a 2YUM 3LNQ 2YUM\nb\n3LNQ"), "b\n");
	EXPECT_EQ(TestCreatures::without(""), "");
}
