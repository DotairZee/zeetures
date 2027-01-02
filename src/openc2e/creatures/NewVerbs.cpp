/*
 * NewVerbs.cpp
 * openc2e (Zeetures)
 *
 * "Fly" and "swim" as words: see NewVerbs.h.
 */

#include "NewVerbs.h"

#include "Blackboard.h"
#include "CreatureSpeech.h"
#include "Dancing.h"
#include "Engine.h"
#include "Flight.h"
#include "World.h"
#include "caosValue.h"

#include <algorithm>
#include <map>
#include <utility>

namespace NewVerbs {

namespace {
// The computer's words in order: C2's seventeen, "stay", then these. Its
// scripts (additions/script-patches.txt) read the last word's place from
// OV04, and the pictures of the two places after "stay" from OV05 and OV06.
constexpr int OWN_WORDS = 18;
constexpr int FLY_PICTURE = 92, SWIM_PICTURE = 96; // in acmp (madeart/verb_computer_stay.cpp)

bool blank(const std::string& s) {
	return s.find_first_not_of(' ') == std::string::npos;
}
} // namespace

bool swimming() {
	return readPlayerSetting("swimming") != "0"; // (on by default)
}

void setSwimming(bool on) {
	writePlayerSetting("swimming", on ? "1" : "0");
	syncComputers();
}

bool inUse(int word) {
	return word == FLY ? Flight::on() : word == SWIM ? swimming() : word == DANCE ? Dancing::on() : true;
}

void fill(std::vector<std::string>& words, const std::string& language) {
	static const std::map<std::string, std::pair<const char*, const char*>> own = {
		{"en", {"fly", "swim"}}, {"de", {"flieg", "schwimm"}}, {"fr", {"vole", "nage"}}, {"it", {"vola", "nuota"}}, {"nl", {"vlieg", "zwem"}}, {"es", {"volar", "nadar"}}};
	if (words.size() <= (size_t)SWIM)
		return;
	auto it = own.find(language);
	const auto& w = it == own.end() ? own.at("en") : it->second;
	if (blank(words[FLY]))
		words[FLY] = w.first;
	if (blank(words[SWIM]))
		words[SWIM] = w.second;
	static const std::map<std::string, const char*> dance = {{"en", "dance"}, {"de", "tanz"}, {"fr", "danse"}, {"it", "balla"}, {"nl", "dans"}, {"es", "baila"}};
	if (words.size() >= 80) { // (a whole list, not a part of one)
		if (words.size() <= (size_t)DANCE)
			words.resize((size_t)DANCE + 1);
		auto d = dance.find(language);
		if (blank(words[DANCE]))
			words[DANCE] = d == dance.end() ? "dance" : d->second;
	}
	static const std::map<std::string, const char*> message = {{"de", "Nachricht"}, {"it", "messaggio"}, {"es", "mensaje"}};
	if (auto m = message.find(language); m != message.end() && words.size() > (size_t)MESSAGE && blank(words[MESSAGE]))
		words[MESSAGE] = m->second;
}

void syncComputers() {
	if (engine.version != 2 || engine.wordlist.size() <= (size_t)SWIM)
		return;
	for (auto& a : world.agents) {
		auto* b = a && a->family == 3 && a->genus == 3 && a->species == 1 ? dynamic_cast<Blackboard*>(a.get()) : nullptr;
		if (!b)
			continue;
		int at = OWN_WORDS;
		for (auto [word, picture] : {std::pair{FLY, FLY_PICTURE}, {SWIM, SWIM_PICTURE}})
			if (inUse(word)) {
				b->addBlackboardString(at, word, engine.wordlist[word], true);
				b->var[5 + at - OWN_WORDS] = caosValue(picture);
				at++;
			}
		for (int k = at; k < OWN_WORDS + 2; k++)
			b->clearBlackboardString(k);
		b->var[4] = caosValue(at - 1);
		if (b->var[0].hasInt() && b->var[0].getInt() >= at) // (it was showing one now gone)
			b->var[0] = caosValue(at - 1);
	}
}

void tick() {
	if (world.tickcount % 100 == 0)
		syncComputers();
}

} // namespace NewVerbs
