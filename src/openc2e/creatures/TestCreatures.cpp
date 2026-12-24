// Test creatures (TestCreatures.h).

#include "TestCreatures.h"

#include "Creature.h"
#include "PathResolver.h"
#include "World.h"
#include "historyManager.h"

#include <set>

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

fs::path pictures() {
	static const fs::path dir = getUserDataDir() / "Breed Builder" / ".test creatures";
	return dir;
}

void clearPictures() {
	std::error_code ec;
	fs::remove_all(pictures(), ec);
}

} // namespace TestCreatures
