#pragma once

// Who is whose sibling and mate, worked out from the world's parent records,
// for the Owner's Kit's family tree (owner, 2026-12-19: "Add siblings and
// mates"); and the tree's folded branches written as text, to keep them in
// kits.ini ("Keep folds open"). Kept apart from the kit's drawing so they can
// be tested on their own.

#include <map>
#include <set>
#include <string>
#include <vector>

namespace FamilyRelations {

// what the records say of one creature
struct Parents {
	std::string mother, father; // monikers; empty when not known
	unsigned int born = 0; // world tick it hatched (or was first seen)
	bool metamorph = false; // its sole parent is its own former self
	bool spliced = false; // made in the gene lab from its two parents
};
using Records = std::map<std::string, Parents>; // by moniker

// its parents on record, mother first; a sole parent (a clone's, or a former
// self) once; never itself
std::vector<std::string> knownParents(const Records& r, const std::string& mon);

enum class SiblingKind {
	full, // the same parents (or the same sole parent)
	halfMother, // only its mother in common
	halfFather, // only its father in common
	halfSole, // only its sole parent in common (it is a clone)
};

struct Sibling {
	std::string mon;
	SiblingKind kind;
};

// every creature sharing a known parent with this one, oldest first; none
// for a creature changed in the Metamorph Device (its "parent" is its own
// former self, whose children are not its brothers and sisters), and no
// such changed creature counts as anyone's sibling
std::vector<Sibling> siblingsOf(const Records& r, const std::string& mon);

struct Mate {
	std::string mon;
	int children = 0; // young the two had together
	bool allSpliced = false; // every one of them made in the gene lab
	unsigned int firstBorn = 0; // when their first young hatched
};

// everyone on record this creature had young with, in the order of their
// first young together
std::vector<Mate> matesOf(const Records& r, const std::string& mon);

// The folded branches of one creature's tree as "up:A,up:B,down:C" (the
// form OPENC2E_TEST_TREE_FOLD takes), and back.
std::string foldList(const std::set<std::string>& up, const std::set<std::string>& down);
void parseFoldList(const std::string& list, std::set<std::string>& up, std::set<std::string>& down);

} // namespace FamilyRelations
