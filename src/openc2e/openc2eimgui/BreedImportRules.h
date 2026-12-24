#pragma once

// Stray files in a breed pack (the Breeder's Kit's import, BreedersKit.cpp;
// tests/BreedImportTest.cpp). A pack's body-part files are grouped by the
// picture set and slot their names give ("a04r.c16": norn, slot r), and
// each group became a breed of its own. Some packs carry a file or two
// from another slot as well: the Duck Norns pack (e76d-C2-DuckNorns.zip)
// has its 223 files in the ettin set's slot r and one more, a female's
// old-age arm, in the grendel set's slot e, and that one file was
// installed as a second "breed" with no body data (a player's report,
// 2026-12-18). Such a group is most likely a file the authors left over
// from another breed: it is not folded into the pack's breed (its picture
// was drawn for another breed's body data, and may stand in for one the
// breed lacks), and is left out unless the player ticks it.
//
// Two more, from the packs of eem.foo's archive (owner, 2026-12-24: "if
// imported into a game, their life stages and ATTs work properly"):
// - body data alone, with no pictures, is never a breed: the Wizard Norns
//   have 57 such files, copies filed under other sets and slots, and came
//   in as three breeds, two of them with nothing to show;
// - a file that is exactly what the pack's breed lacks was misnamed, and is
//   put in its place (MisfiledPartFits): the Findhao Grendels' old male has
//   every part but a left forearm, which is there as "j15m" for "j15o", and
//   the Wizard Norns' missing tail joints are there as "m31h" for "m31x".

#include <set>
#include <tuple>
#include <vector>

namespace Openc2eImgui {

struct PackSlotGroup {
	int files = 0; // pictures and body data in that set and slot
	int bodyData = 0; // .att files among them
	std::set<char> parts; // body-part letters with pictures (a head ... n tail, o-q head extras)
	bool usedByGenome = false; // a genome or egg in the pack names that set and slot
};

// the body regions (head, body, legs, arms, tail, head extras) the parts cover
inline int BreedPartRegions(const std::set<char>& parts) {
	std::set<int> regions;
	for (char p : parts) {
		if (p == 'a')
			regions.insert(0);
		else if (p == 'b')
			regions.insert(1);
		else if (p >= 'c' && p <= 'h')
			regions.insert(2);
		else if (p >= 'i' && p <= 'l')
			regions.insert(3);
		else if (p == 'm' || p == 'n')
			regions.insert(4);
		else
			regions.insert(5);
	}
	return (int)regions.size();
}

// For each group, whether it is stray: not the pack's largest group, no
// genome or egg of the pack uses it, no body data, a part or two (at most
// two body regions), and a tenth of the largest group's files or fewer.
// A second breed with body data of its own (two breeds in one pack, the
// Snowfairies Ettins' slots) is never stray.
inline std::vector<bool> StrayBreedGroups(const std::vector<PackSlotGroup>& groups) {
	std::vector<bool> stray(groups.size(), false);
	if (groups.size() < 2)
		return stray;
	size_t largest = 0;
	for (size_t i = 1; i < groups.size(); i++)
		if (groups[i].files > groups[largest].files)
			largest = i;
	for (size_t i = 0; i < groups.size(); i++) {
		const PackSlotGroup& g = groups[i];
		if (i == largest || g.files <= 0)
			continue;
		if (g.parts.empty() && g.bodyData > 0 && !groups[largest].parts.empty()) {
			stray[i] = true; // (body data alone)
			continue;
		}
		if (g.usedByGenome || g.bodyData > 0)
			continue;
		stray[i] = BreedPartRegions(g.parts) <= 2 && g.files * 10 <= groups[largest].files;
	}
	return stray;
}

// A breed's file, without its set and slot
struct BreedPartFile {
	char part = 'a';
	bool female = false;
	int stage = 0;
	bool bodyData = false;
	bool operator<(const BreedPartFile& o) const {
		return std::tie(part, female, stage, bodyData) < std::tie(o.part, o.female, o.stage, o.bodyData);
	}
};

// Whether a file filed under another set or slot is one the breed lacks:
// body data for a picture that has none, or a picture of a set (that sex
// at that age) that is otherwise there but for a few parts.
inline bool MisfiledPartFits(const std::set<BreedPartFile>& breed, const BreedPartFile& f) {
	if (breed.count(f) || f.part > 'n')
		return false;
	if (f.bodyData)
		return breed.count({f.part, f.female, f.stage, false}) > 0;
	int others = 0;
	for (char p = 'a'; p <= 'l'; p++)
		others += (int)breed.count({p, f.female, f.stage, false});
	return others >= 9;
}

} // namespace Openc2eImgui
