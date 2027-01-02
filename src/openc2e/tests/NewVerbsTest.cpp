// NewVerbsTest: "fly" and "swim" filled into a word list's two blank places
#include "creatures/NewVerbs.h"

#include <gtest/gtest.h>

TEST(NewVerbs, FillTheBlanksOnly) {
	std::vector<std::string> w(80);
	w[13] = "hit";
	w[16] = "me";
	NewVerbs::fill(w, "de");
	EXPECT_EQ(w[NewVerbs::FLY], "flieg");
	EXPECT_EQ(w[NewVerbs::SWIM], "schwimm");
	EXPECT_EQ(w[13], "hit");
	EXPECT_EQ(w[16], "me");
	NewVerbs::fill(w, "en"); // (a word already there stays)
	EXPECT_EQ(w[NewVerbs::FLY], "flieg");
	w[NewVerbs::SWIM] = "  ";
	NewVerbs::fill(w, "a language it has no words for");
	EXPECT_EQ(w[NewVerbs::SWIM], "swim");
	ASSERT_GT(w.size(), (size_t)NewVerbs::DANCE); // (a place of its own after the list's last)
	EXPECT_EQ(w[NewVerbs::DANCE], "tanz");
}

TEST(NewVerbs, AShortListIsLeftAlone) {
	std::vector<std::string> none, few(10);
	NewVerbs::fill(none, "en");
	NewVerbs::fill(few, "en");
	EXPECT_TRUE(none.empty());
	EXPECT_EQ(few, std::vector<std::string>(10));
}

TEST(NewVerbs, TheGamesMissingMessageIsFilledIn) {
	for (auto [language, word] : {std::pair("es", "mensaje"), {"de", "Nachricht"}, {"it", "messaggio"}}) {
		std::vector<std::string> w(82);
		NewVerbs::fill(w, language);
		EXPECT_EQ(w[NewVerbs::MESSAGE], word);
		w[NewVerbs::MESSAGE] = "nota"; // (a player's own stays)
		NewVerbs::fill(w, language);
		EXPECT_EQ(w[NewVerbs::MESSAGE], "nota");
	}
}
