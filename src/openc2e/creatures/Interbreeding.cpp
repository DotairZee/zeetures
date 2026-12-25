/*
 *  Interbreeding.cpp
 *  openc2e (Zeetures)
 */

#include "Interbreeding.h"

#include "Agent.h"
#include "CreatureSpeech.h"

#include <algorithm>

namespace Interbreeding {

namespace {
struct Row {
	const char* name;
	const char* key;
};
const Row ROWS[SETTING_COUNT] = {
	{"None", "none"},
	{"All species", "all"},
	{"Norns and grendels", "norns-grendels"},
	{"Norns and ettins", "norns-ettins"},
	{"Ettins and grendels", "ettins-grendels"},
};
} // namespace

const char* settingName(int setting) {
	return ROWS[setting >= 0 && setting < SETTING_COUNT ? setting : 0].name;
}

const char* settingKey(int setting) {
	return ROWS[setting >= 0 && setting < SETTING_COUNT ? setting : 0].key;
}

int settingFromKey(const std::string& key) {
	for (int i = 0; i < SETTING_COUNT; i++)
		if (key == ROWS[i].key)
			return i;
	return -1;
}

bool allowed(int setting, int genusA, int genusB) {
	if (genusA < 0 || genusB < 0 || genusA > 3 || genusB > 3)
		return false;
	if (genusA == genusB)
		return true;
	if (setting == ALL)
		return true;
	// (geats go with norns; a norn and a geat are two kinds all the same)
	const int a = genusA == 3 ? 0 : genusA, b = genusB == 3 ? 0 : genusB;
	auto pair = [&](int x, int y) { return (a == x && b == y) || (a == y && b == x); };
	switch (setting) {
		case NORNS_GRENDELS: return pair(0, 1);
		case NORNS_ETTINS: return pair(0, 2);
		case ETTINS_GRENDELS: return pair(1, 2);
		default: return false;
	}
}

// (kept with the world's preferences, as nursing is, so that "Use for new
// worlds", "Copy to..." and the preferences files take it along)
static const char* const KEY = "interbreeding";

int current() {
	return std::max(0, settingFromKey(readPlayerSetting(KEY)));
}

void setCurrent(int setting) {
	writePlayerSetting(KEY, settingKey(setting));
}

bool mayPair(int genusA, int genusB) {
	// (nearly always one kind: no need to look the setting up)
	return allowed(genusA == genusB ? (int)NONE : current(), genusA, genusB);
}

bool mayPair(const Agent* a, const Agent* b) {
	// (a creature's classifier has its genus gene's number and one more)
	return a && b && a->family == 4 && b->family == 4 && mayPair((int)a->genus - 1, (int)b->genus - 1);
}

unsigned int partners(int genus, int setting) {
	unsigned int bits = 0;
	for (int g = 0; g <= 3; g++)
		if (allowed(setting, genus, g))
			bits |= 1u << g;
	return bits;
}

unsigned int partners(int genus) {
	return partners(genus, current());
}

} // namespace Interbreeding
