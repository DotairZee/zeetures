#include "FamilyRelations.h"

#include <algorithm>
#include <sstream>

namespace FamilyRelations {

std::vector<std::string> knownParents(const Records& r, const std::string& mon) {
	std::vector<std::string> v;
	auto it = r.find(mon);
	if (it == r.end())
		return v;
	const Parents& p = it->second;
	if (!p.mother.empty() && p.mother != mon && r.count(p.mother))
		v.push_back(p.mother);
	if (!p.father.empty() && p.father != mon && p.father != p.mother && r.count(p.father))
		v.push_back(p.father);
	return v;
}

static unsigned int bornOf(const Records& r, const std::string& mon) {
	auto it = r.find(mon);
	return it == r.end() ? 0 : it->second.born;
}

std::vector<Sibling> siblingsOf(const Records& r, const std::string& mon) {
	std::vector<Sibling> out;
	auto self = r.find(mon);
	if (self == r.end() || self->second.metamorph)
		return out;
	const std::vector<std::string> mine = knownParents(r, mon);
	if (mine.empty())
		return out;
	const Parents& sp = self->second;
	const bool sole = sp.mother == sp.father;
	const std::set<std::string> mineSet(mine.begin(), mine.end());
	for (auto& [other, op] : r) {
		if (other == mon || op.metamorph)
			continue;
		const std::vector<std::string> theirs = knownParents(r, other);
		const std::set<std::string> theirSet(theirs.begin(), theirs.end());
		std::string shared;
		for (auto& p : mine)
			if (theirSet.count(p)) {
				shared = p;
				break;
			}
		if (shared.empty())
			continue;
		SiblingKind kind;
		if (theirSet == mineSet)
			kind = SiblingKind::full;
		else if (sole)
			kind = SiblingKind::halfSole;
		else
			kind = shared == sp.mother ? SiblingKind::halfMother : SiblingKind::halfFather;
		out.push_back({other, kind});
	}
	std::stable_sort(out.begin(), out.end(), [&](const Sibling& a, const Sibling& b) { return bornOf(r, a.mon) < bornOf(r, b.mon); });
	return out;
}

std::vector<Mate> matesOf(const Records& r, const std::string& mon) {
	std::map<std::string, Mate> by;
	for (auto& [child, cp] : r) {
		if (child == mon || cp.mother == cp.father || cp.metamorph)
			continue;
		std::string other;
		if (cp.mother == mon)
			other = cp.father;
		else if (cp.father == mon)
			other = cp.mother;
		else
			continue;
		if (other.empty() || other == mon || !r.count(other))
			continue;
		Mate& m = by[other];
		if (m.children == 0) {
			m.mon = other;
			m.allSpliced = true;
			m.firstBorn = cp.born;
		}
		m.children++;
		m.allSpliced = m.allSpliced && cp.spliced;
		m.firstBorn = std::min(m.firstBorn, cp.born);
	}
	std::vector<Mate> out;
	for (auto& [k, m] : by)
		out.push_back(m);
	std::stable_sort(out.begin(), out.end(), [](const Mate& a, const Mate& b) { return a.firstBorn < b.firstBorn; });
	return out;
}

std::string foldList(const std::set<std::string>& up, const std::set<std::string>& down) {
	std::string out;
	for (auto& m : up)
		out += (out.empty() ? "" : ",") + ("up:" + m);
	for (auto& m : down)
		out += (out.empty() ? "" : ",") + ("down:" + m);
	return out;
}

void parseFoldList(const std::string& list, std::set<std::string>& up, std::set<std::string>& down) {
	std::stringstream ss(list);
	std::string item;
	while (std::getline(ss, item, ',')) {
		while (!item.empty() && (item.back() == ' ' || item.back() == '\r' || item.back() == '\n'))
			item.pop_back();
		item.erase(0, item.find_first_not_of(' '));
		if (item.rfind("up:", 0) == 0 && item.size() > 3)
			up.insert(item.substr(3));
		else if (item.rfind("down:", 0) == 0 && item.size() > 5)
			down.insert(item.substr(5));
	}
}

} // namespace FamilyRelations
