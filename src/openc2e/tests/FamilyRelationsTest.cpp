// Siblings and mates in the Owner's Kit's family tree, found from the
// parent records (owner, 2026-12-19: "Add siblings and mates"), and the
// tree's folds written for kits.ini ("Keep folds open").

#include "openc2eimgui/FamilyRelations.h"

#include <gtest/gtest.h>

using namespace FamilyRelations;

namespace {
Parents born(const std::string& mother, const std::string& father, unsigned int tick) {
	Parents p;
	p.mother = mother;
	p.father = father;
	p.born = tick;
	return p;
}

std::vector<std::string> names(const std::vector<Sibling>& v) {
	std::vector<std::string> out;
	for (auto& s : v)
		out.push_back(s.mon);
	return out;
}

// MUM and DAD had KID1 (oldest), SELF and KID3; MUM also had HALF with
// OTH1, DAD had STEP with OTH2; SELF had two young with MATE and one with
// OTH2
Records family() {
	Records r;
	r["MUM_"] = born("", "", 1);
	r["DAD_"] = born("", "", 2);
	r["OTH1"] = born("", "", 3);
	r["OTH2"] = born("", "", 4);
	r["MATE"] = born("", "", 5);
	r["KID1"] = born("MUM_", "DAD_", 10);
	r["SELF"] = born("MUM_", "DAD_", 20);
	r["KID3"] = born("MUM_", "DAD_", 30);
	r["HALF"] = born("MUM_", "OTH1", 15);
	r["STEP"] = born("OTH2", "DAD_", 25);
	r["YNG1"] = born("SELF", "MATE", 100);
	r["YNG2"] = born("SELF", "MATE", 90);
	r["YNG3"] = born("OTH2", "SELF", 80);
	return r;
}
} // namespace

TEST(FamilyRelations, KnownParentsMotherFirst) {
	Records r = family();
	EXPECT_EQ(knownParents(r, "SELF"), (std::vector<std::string>{"MUM_", "DAD_"}));
	EXPECT_TRUE(knownParents(r, "MUM_").empty());
	// a parent with no record is not known
	r["LOST"] = born("GONE", "DAD_", 40);
	EXPECT_EQ(knownParents(r, "LOST"), (std::vector<std::string>{"DAD_"}));
}

TEST(FamilyRelations, FullAndHalfSiblingsOldestFirst) {
	Records r = family();
	auto s = siblingsOf(r, "SELF");
	ASSERT_EQ(names(s), (std::vector<std::string>{"KID1", "HALF", "STEP", "KID3"}));
	EXPECT_EQ(s[0].kind, SiblingKind::full);
	EXPECT_EQ(s[1].kind, SiblingKind::halfMother);
	EXPECT_EQ(s[2].kind, SiblingKind::halfFather);
	EXPECT_EQ(s[3].kind, SiblingKind::full);
	// SELF's own young are not its siblings, nor are its parents
	for (auto& x : s) {
		EXPECT_NE(x.mon, "YNG1");
		EXPECT_NE(x.mon, "MUM_");
	}
}

TEST(FamilyRelations, NoParentsNoSiblings) {
	Records r = family();
	EXPECT_TRUE(siblingsOf(r, "MUM_").empty());
	EXPECT_TRUE(siblingsOf(r, "NOBODY").empty());
}

TEST(FamilyRelations, ClonesOfOneParent) {
	Records r = family();
	r["CLN1"] = born("MUM_", "MUM_", 50);
	r["CLN2"] = born("MUM_", "MUM_", 60);
	auto s = siblingsOf(r, "CLN1");
	// the other clone is a full sibling; MUM_'s young with others are half,
	// through the sole parent
	ASSERT_FALSE(s.empty());
	bool sawClone = false, sawHalf = false;
	for (auto& x : s) {
		if (x.mon == "CLN2") {
			EXPECT_EQ(x.kind, SiblingKind::full);
			sawClone = true;
		}
		if (x.mon == "SELF") {
			EXPECT_EQ(x.kind, SiblingKind::halfSole);
			sawHalf = true;
		}
	}
	EXPECT_TRUE(sawClone);
	EXPECT_TRUE(sawHalf);
	// and from SELF's side, a clone of its mother is a half sibling on her side
	for (auto& x : siblingsOf(r, "SELF")) {
		if (x.mon == "CLN1") {
			EXPECT_EQ(x.kind, SiblingKind::halfMother);
		}
	}
}

TEST(FamilyRelations, MetamorphHasNoSiblings) {
	Records r = family();
	// KID1 went into the Metamorph Device and came out as LATR
	Parents p = born("KID1", "KID1", 70);
	p.metamorph = true;
	r["LATR"] = p;
	EXPECT_TRUE(siblingsOf(r, "LATR").empty());
	// nor is LATR a sibling of KID1's other young
	r["KDKD"] = born("KID1", "MATE", 75);
	for (auto& x : siblingsOf(r, "KDKD"))
		EXPECT_NE(x.mon, "LATR");
	// and a former self is not its later self's mate
	EXPECT_TRUE(matesOf(r, "LATR").empty());
	for (auto& m : matesOf(r, "KID1"))
		EXPECT_NE(m.mon, "KID1");
}

TEST(FamilyRelations, MatesInOrderOfFirstYoung) {
	Records r = family();
	auto m = matesOf(r, "SELF");
	ASSERT_EQ(m.size(), 2u);
	EXPECT_EQ(m[0].mon, "OTH2"); // first young at 80
	EXPECT_EQ(m[0].children, 1);
	EXPECT_EQ(m[1].mon, "MATE");
	EXPECT_EQ(m[1].children, 2);
	EXPECT_EQ(m[1].firstBorn, 90u);
	EXPECT_FALSE(m[1].allSpliced);
	// MUM_ had young with DAD_ (three) and OTH1 (one)
	auto mm = matesOf(r, "MUM_");
	ASSERT_EQ(mm.size(), 2u);
	EXPECT_EQ(mm[0].mon, "DAD_");
	EXPECT_EQ(mm[0].children, 3);
	EXPECT_EQ(mm[1].mon, "OTH1");
}

TEST(FamilyRelations, GeneLabPartners) {
	Records r = family();
	Parents p = born("OTH1", "MATE", 200);
	p.spliced = true;
	r["SPLC"] = p;
	auto m = matesOf(r, "OTH1");
	bool found = false;
	for (auto& x : m)
		if (x.mon == "MATE") {
			EXPECT_TRUE(x.allSpliced);
			found = true;
		}
	EXPECT_TRUE(found);
	// a clone's sole parent has no mate in it
	r["CLN1"] = born("MATE", "MATE", 210);
	for (auto& x : matesOf(r, "MATE"))
		EXPECT_NE(x.mon, "MATE");
}

TEST(FamilyRelations, MateWithoutRecordLeftOut) {
	Records r = family();
	r["ODD1"] = born("SELF", "GONE", 300);
	for (auto& x : matesOf(r, "SELF"))
		EXPECT_NE(x.mon, "GONE");
}

TEST(FamilyRelations, FoldListRoundTrip) {
	std::set<std::string> up = {"6QQD", "1VGS"}, down = {"8UMW"};
	std::string s = foldList(up, down);
	EXPECT_EQ(s, "up:1VGS,up:6QQD,down:8UMW");
	std::set<std::string> u2, d2;
	parseFoldList(s, u2, d2);
	EXPECT_EQ(u2, up);
	EXPECT_EQ(d2, down);
	// spaces, an empty item and a line end are let go
	std::set<std::string> u3, d3;
	parseFoldList(" up:AAAA,,down:BBBB \r\n", u3, d3);
	EXPECT_EQ(u3, (std::set<std::string>{"AAAA"}));
	EXPECT_EQ(d3, (std::set<std::string>{"BBBB"}));
	EXPECT_EQ(foldList({}, {}), "");
}
