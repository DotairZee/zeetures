// Heredity's saved lines (2026-12-18): only copies are written, so a gene a
// line leaves out has none, and only a gene the save did not know of is
// rolled as a founder's. (0.87.0 rolled every gene left out, so a creature
// with no copies got a founder's copies at each load.) T003's founder roll
// has an albino copy and a print depth copy.
#include "creatures/Heredity.h"

#include <gtest/gtest.h>
#include <sstream>
#include <string>

namespace {
void readAll(const std::string& text) {
	std::istringstream in(text);
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string key;
		l >> key;
		Heredity::readLine(key, l);
	}
}
} // namespace

TEST(HeredityLoad, NoCopiesStayNone) {
	Heredity::reset();
	Heredity::setPair("T003", "albino", Heredity::Pair{0, 0});
	Heredity::setPair("T003", "printdepth", Heredity::Pair{0, 0});
	Heredity::setPair("T003", "speckled", Heredity::Pair{1, 0});
	std::ostringstream out;
	Heredity::save(out);
	Heredity::reset();
	readAll(out.str());
	EXPECT_EQ(Heredity::copies("T003", "albino"), 0);
	EXPECT_EQ(Heredity::copies("T003", "printdepth"), 0);
	EXPECT_EQ(Heredity::copies("T003", "speckled"), 1);
	Heredity::reset();
}

TEST(HeredityLoad, OldSaveRollsOnlyNewGenes) {
	Heredity::reset();
	// (a save from before print depth: no heredity-loci line)
	readAll("heredity T003 speckled=10\n");
	EXPECT_EQ(Heredity::copies("T003", "albino"), 0); // (known then: none)
	EXPECT_EQ(Heredity::copies("T003", "speckled"), 1);
	EXPECT_EQ(Heredity::copies("T003", "printdepth"), 1); // (new: a founder's)
	Heredity::reset();
}
