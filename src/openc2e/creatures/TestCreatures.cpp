// Test creatures (TestCreatures.h).

#include "TestCreatures.h"

#include "Creature.h"
#include "CreatureAgent.h"
#include "PathResolver.h"
#include "World.h"
#include "historyManager.h"

#include <cctype>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace TestCreatures {

static std::set<std::string> s_monikers;

void add(const std::string& moniker) {
	if (!moniker.empty())
		s_monikers.insert(moniker);
}

bool is(const std::string& moniker) {
	return !s_monikers.empty() && s_monikers.count(moniker) != 0;
}

bool is(Creature* c) {
	return c && !s_monikers.empty() && world.history && is(world.history->findMoniker(c->getGenome()));
}

bool is(Agent* a) {
	if (s_monikers.empty())
		return false;
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca && is(ca->getCreature());
}

std::string without(const std::string& text) {
	// where the lines to leave out start and end
	std::map<size_t, size_t> cut;
	// (a word of its own, also within a list, "who:2YUM,pain"; not letters
	// within a longer word, or a genome's data)
	auto edge = [&](size_t i) { return i >= text.size() || !(std::isalnum((unsigned char)text[i]) || std::strchr("+/=_", text[i])); };
	for (auto& mon : s_monikers)
		for (size_t at = text.find(mon); at != std::string::npos; at = text.find(mon, at + 1)) {
			if (!edge(at + mon.size()) || (at > 0 && !edge(at - 1)))
				continue;
			size_t start = text.rfind('\n', at), end = text.find('\n', at);
			cut[start == std::string::npos ? 0 : start + 1] = end == std::string::npos ? text.size() : end + 1;
		}
	std::string kept;
	size_t from = 0;
	for (auto& [start, end] : cut) {
		kept.append(text, from, start - from);
		from = end;
	}
	kept.append(text, from, std::string::npos);
	return kept;
}

bool any() {
	return !s_monikers.empty();
}

bool takeOutOf(const fs::path& file) {
	if (s_monikers.empty())
		return true;
	std::ostringstream all;
	{
		std::ifstream in(file, std::ios::binary);
		all << in.rdbuf();
		if (!in || !all)
			return false;
	}
	std::ofstream out(file, std::ios::binary);
	out << without(all.str());
	out.close();
	return (bool)out;
}

fs::path pictures() {
	static const fs::path dir = getUserDataDir() / "Breed Builder" / ".test creatures";
	return dir;
}

void clearPictures() {
	std::error_code ec;
	fs::remove_all(pictures(), ec);
}

} // namespace TestCreatures
