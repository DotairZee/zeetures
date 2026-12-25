// Body data (.att) files as breed packs have them: a minus sign, a DOS
// end-of-file mark (Ctrl-Z). A file the parser still can't read is passed
// over by SkeletalCreature::skeletonInit for another (GitHub issue #2).

#include "common/io/SpanReader.h"
#include "fileformats/attFile.h"

#include <gtest/gtest.h>
#include <string>

static attFile parse(const std::string& text) {
	SpanReader r(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
	return ReadAttFile(r);
}

TEST(AttFile, PlainLines) {
	attFile a = parse("10 20 30 40\r\n11 21 31 41\r\n");
	EXPECT_EQ(a.nolines, 2u);
	EXPECT_EQ(a.noattachments[0], 4u);
	EXPECT_EQ(a.attachments[1][3], 41u);
}

TEST(AttFile, MinusSignIsTheEdge) {
	attFile a = parse("-3 20 30 40\n11 21 31 41\n");
	EXPECT_EQ(a.nolines, 2u);
	EXPECT_EQ(a.attachments[0][0], 0u);
	EXPECT_EQ(a.attachments[0][1], 20u);
}

TEST(AttFile, DosEndOfFileMark) {
	attFile a = parse("10 20 30 40\r\n11 21 31 41\r\n\x1a");
	EXPECT_EQ(a.nolines, 2u);
	EXPECT_EQ(a.attachments[1][0], 11u);
}

TEST(AttFile, ControlCharacterIsASpace) {
	// (the Zodiac Norns' l20.att)
	attFile a = parse("10 20 30 8\x7f\r\n11 21 31 41\r\n");
	EXPECT_EQ(a.nolines, 2u);
	EXPECT_EQ(a.attachments[0][3], 8u);
	EXPECT_EQ(a.noattachments[0], 4u);
}

TEST(AttFile, StrayCharacterStillThrows) {
	// (the caller passes such a file over)
	EXPECT_THROW(parse("10 20 x 40\n"), std::exception);
}
