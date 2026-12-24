// Soft wrapping in the Owner's Kit's Notes (TextWrap): a note typed without
// spaces ran out of the box in one line (Caitlin, 2026-12-18).

#include "openc2eimgui/TextWrap.h"

#include <gtest/gtest.h>

using namespace TextWrap;

namespace {
// ten pixels a character (a UTF-8 character counts once)
float tenEach(const char* b, const char* e) {
	float w = 0;
	for (const char* c = b; c < e; c++)
		if (((unsigned char)*c & 0xC0) != 0x80)
			w += 10;
	return w;
}
} // namespace

TEST(TextWrap, BreaksAtSpaces) {
	Layout l = Wrap("the quick brown fox", 100, tenEach);
	EXPECT_EQ(l.shown, "the quick\nbrown fox");
	EXPECT_EQ(l.shown.size(), 19u);
	EXPECT_EQ(Unwrap(l.shown, l.kind), "the quick brown fox");
}

TEST(TextWrap, BreaksAWordWithNoSpaces) {
	// Caitlin's note
	const std::string note = "asdfasdfadfsdfasdfasdfs";
	Layout l = Wrap(note, 100, tenEach);
	EXPECT_EQ(l.shown, "asdfasdfad\nfsdfasdfas\ndfs");
	EXPECT_EQ(Unwrap(l.shown, l.kind), note);
	for (size_t i = 0, start = 0; i <= l.shown.size(); i++)
		if (i == l.shown.size() || l.shown[i] == '\n') {
			EXPECT_LE(tenEach(l.shown.data() + start, l.shown.data() + i), 100);
			start = i + 1;
		}
}

TEST(TextWrap, LongWordAfterShortOnes) {
	Layout l = Wrap("a bb ccccccccccccccc", 100, tenEach);
	EXPECT_EQ(l.shown, "a bb\ncccccccccc\nccccc");
	EXPECT_EQ(Unwrap(l.shown, l.kind), "a bb ccccccccccccccc");
}

TEST(TextWrap, KeepsWritersLineBreaks) {
	Layout l = Wrap("one\ntwo", 100, tenEach);
	EXPECT_EQ(l.shown, "one\ntwo");
	EXPECT_EQ(l.kind, std::vector<char>(7, WRITTEN));
}

TEST(TextWrap, NeverSplitsAUtf8Character) {
	// "é" is two bytes
	const std::string s = "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9";
	Layout l = Wrap(s, 30, tenEach);
	EXPECT_EQ(l.shown, "\xc3\xa9\xc3\xa9\xc3\xa9\n\xc3\xa9\xc3\xa9");
	EXPECT_EQ(Unwrap(l.shown, l.kind), s);
}

TEST(TextWrap, PlacesMapAcrossOurBreaks) {
	Layout l = Wrap("abcdefghijkl", 50, tenEach); // "abcde\nfghij\nkl"
	ASSERT_EQ(l.shown, "abcde\nfghij\nkl");
	EXPECT_EQ(ShownToValue(l.kind, 5), 5u); // end of the first line
	EXPECT_EQ(ShownToValue(l.kind, 6), 5u); // start of the second
	EXPECT_EQ(ShownToValue(l.kind, 14), 12u);
	EXPECT_EQ(ValueToShown(l.kind, 5), 6u); // to the next line, after our break
	EXPECT_EQ(ValueToShown(l.kind, 12), 14u);
	for (size_t v = 0; v <= 12; v++)
		EXPECT_EQ(ShownToValue(l.kind, ValueToShown(l.kind, v)), v);
}

TEST(TextWrap, TypingAtTheEndOfAFullLine) {
	Layout l = Wrap("abcdefghij", 50, tenEach); // "abcde\nfghij"
	ASSERT_EQ(l.shown, "abcde\nfghij");
	// "x" typed at the end of the text
	const std::string now = l.shown + "x";
	std::vector<char> kind = KindsAfterEdit(l.shown, l.kind, now);
	EXPECT_EQ(Unwrap(now, kind), "abcdefghijx");
	Layout again = Wrap(Unwrap(now, kind), 50, tenEach);
	EXPECT_EQ(again.shown, "abcde\nfghij\nx");
	// the cursor, after the x, stays after it
	EXPECT_EQ(ValueToShown(again.kind, ShownToValue(kind, now.size())), again.shown.size());
}

TEST(TextWrap, TypingInTheMiddleKeepsTheRest) {
	Layout l = Wrap("the quick brown fox", 100, tenEach); // "the quick\nbrown fox"
	// "very " typed before "quick"
	const std::string now = "the very quick\nbrown fox";
	std::vector<char> kind = KindsAfterEdit(l.shown, l.kind, now);
	EXPECT_EQ(Unwrap(now, kind), "the very quick brown fox");
}

TEST(TextWrap, BackspaceAtOurBreakIsSeen) {
	Layout l = Wrap("abcdefghij", 50, tenEach); // "abcde\nfghij"
	std::string now = l.shown;
	now.erase(5, 1);
	EXPECT_TRUE(RemovedOnlyWordBreaks(l.shown, l.kind, now));
	// a space shown as a break is the writer's: taking it out joins the words
	Layout s = Wrap("the quick brown fox", 100, tenEach);
	std::string joined = s.shown;
	joined.erase(9, 1);
	EXPECT_FALSE(RemovedOnlyWordBreaks(s.shown, s.kind, joined));
	EXPECT_EQ(Unwrap(joined, KindsAfterEdit(s.shown, s.kind, joined)), "the quickbrown fox");
}

TEST(TextWrap, CharacterLengths) {
	const std::string s = "a\xc3\xa9z";
	EXPECT_EQ(CharAt(s, 1), 2u);
	EXPECT_EQ(CharBefore(s, 3), 2u);
	EXPECT_EQ(CharBefore(s, 1), 1u);
	EXPECT_EQ(CharAt(s, 4), 0u);
}
