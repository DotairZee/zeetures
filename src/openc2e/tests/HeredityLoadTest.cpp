// Heredity's saved lines (2026-12-18): only copies are written, so a gene a
// line leaves out has none, and only a gene the save did not know of is
// rolled as a founder's. (0.87.0 rolled every gene left out, so a creature
// with no copies got a founder's copies at each load.) T003's founder roll
// has an albino copy and a print depth copy.
#include "World.h"
#include "creatures/Heredity.h"
#include "historyManager.h"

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

// A C2 baby is given a moniker of its own as it hatches; what it inherited is
// on record under its genome's name (Bunni's report, 2026-12-23)
TEST(Heredity, ABabyKeepsWhatItInheritedUnderItsNewMoniker) {
	// (parents the world has no record of would count as unknown)
	auto was = std::move(world.history);
	world.history = std::make_unique<historyManager>();
	Heredity::reset();
	for (const char* parent : {"MUMP", "DADP"}) {
		world.history->addRecord(parent, 1, 1);
		for (auto& l : Heredity::loci())
			Heredity::setPair(parent, l.key, Heredity::Pair{0, 0});
		Heredity::setPair(parent, "piebald", Heredity::Pair{1, 1});
	}
	int piebald = 0, axanthic = 0;
	for (int i = 0; i < 100; i++) {
		const std::string genome = "zk" + std::to_string(i), own = "7K" + std::to_string(i);
		Heredity::conceived(genome, "MUMP", "DADP", false);
		Heredity::hatched(nullptr, genome, own);
		piebald += Heredity::copies(own, "piebald") == 2;
		axanthic += Heredity::copies(own, "axanthic") > 0;
	}
	EXPECT_EQ(piebald, 100);
	EXPECT_LE(axanthic, 3); // (only by a rare mutation)
	world.history = std::move(was);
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
