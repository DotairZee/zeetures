/*
 *  CreatureSpeech.cpp
 *  openc2e
 *
 *  C1/C2 creatures speaking under a mind. See CreatureSpeech.h.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#include "CreatureSpeech.h"
#include "Dancing.h"
#include "NewVerbs.h"
#include "SkeletalCreature.h"
#include "HandWave.h"
#include "creatures/Achievements.h"
#include "creatures/KindSounds.h"
#include "creatures/Kinds.h"
#include "BrainOrgan.h"
#include "Lightning.h"
#include "PixelText.h"
#include "WordLists.h"
#include "common/devenv.h"

#include "Agent.h"
#include "AgentHelpers.h"
#include "Camera.h"
#include "common/backend/Backend.h"
#include "Bubble.h"
#include "SpritePart.h"
#include "Engine.h"
#include "PathResolver.h"
#include "VoiceData.h"
#include "BreedTraits.h"
#include "World.h"
#include "creatures/Nature.h"
#include "PointerAgent.h"
#include "historyManager.h"
#include "common/Random.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Breeding.h"
#include "creatures/oldCreature.h"
#include "creatures/Language.h"
#include "creatures/Reasons.h"
#include "creatures/Thoughts.h"
#include "creatures/Dreams.h"
#include "creatures/Temperament.h"
#include "creatures/Experiments.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fmt/core.h>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>
#include <sstream>
#include <vector>

bool agentOnCamera(Agent* targ, bool checkall = false); // caosVM_camera.cpp

namespace {

// the game's word list numbers (C2) for the words our meanings use
const int W_EAT = 12, W_HIT = 13, W_ME = 16, W_FOOD = 22, W_NORN = 52, W_DRIVE0 = 56, W_ANGRY = 67,
		  W_FRIENDLY = 68, W_HURT = 69, W_PAIN = 56, W_YES = 73, W_NO = 74, W_LOOK = 75, W_VERY = 77,
		  W_WHY = 8, W_REST = 9, W_WHAT = 76, W_BORED = 66;

bool watching() {
	static const bool watch = devenv("OPENC2E_WATCH_SPEECH") != nullptr;
	return watch;
}
// (developer aids: answers to a creature's needs, "then ...")
bool thenWatched() {
	static const bool watch = devenv("OPENC2E_WATCH_ADVICE") != nullptr || devenv("OPENC2E_TEST_THEN") != nullptr;
	return watch;
}

// (any language's letters: PixelText)
std::string lower(const std::string& s) {
	return PixelText::lower(s);
}

// a line said, for finding words in it: lower case, punctuation as spaces,
// padded with a space at each end
std::string spacedText(const std::string& text) {
	std::u32string out = U" ";
	for (char32_t c : PixelText::decode(lower(text))) {
		bool letter = c < 0x80 ? std::isalnum((int)c) != 0 : !((c >= 0x2000 && c <= 0x206F) || (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF00 && c <= 0xFF0F) || (c >= 0xFF1A && c <= 0xFF20) || c == 0xA0 || c == 0xBF || c == 0xA1 || c == 0xAB || c == 0xBB);
		out += letter ? c : U' ';
	}
	out += U' ';
	return PixelText::encode(out);
}

// a creature's name as a spaced line has it: lower case, punctuation as
// spaces, one space between its parts ("R2-D2" is "r2 d2"; until 0.66.2 a
// name with a hyphen, full stop or apostrophe was never matched, as the
// typed line was spaced and the name was not: Caitlin, 2026-12-07)
std::string spacedName(const std::string& name) {
	std::istringstream in(spacedText(name));
	std::string out;
	for (std::string w; in >> w;)
		out += (out.empty() ? "" : " ") + w;
	return out;
}

// whether a spaced line calls a creature by its name: the whole name, of
// at least two letters, with runs of spaces in the line taken as one
bool callsByName(const std::string& spaced, oldCreature* c) {
	std::string mon = c ? world.history->findMoniker(c->getGenome()) : std::string();
	if (mon.empty() || !world.history->hasMoniker(mon))
		return false;
	std::string name = spacedName(world.history->getMoniker(mon).name);
	if (PixelText::decode(name).size() < 2)
		return false;
	std::string line = " " + spacedName(spaced) + " ";
	return line.find(" " + name + " ") != std::string::npos;
}

// where a word of the list is in such a line (npos: not there). Words of
// the languages written without spaces (Chinese, Japanese, Thai) are found
// anywhere in it; the rest only whole.
size_t findWord(const std::string& spaced, const std::string& word) {
	std::u32string w = PixelText::decode(word);
	bool unspaced = !w.empty() && ((w[0] >= 0x2E80 && w[0] <= 0x9FFF) || (w[0] >= 0xF900 && w[0] <= 0xFAFF) || (w[0] >= 0x0E00 && w[0] <= 0x0E7F) || (w[0] >= 0xFF66 && w[0] <= 0xFF9F));
	if (unspaced)
		return spaced.find(word);
	return spaced.find(" " + word + " ");
}

std::string trim(const std::string& s);

// the list's words said in such a line, each where it is first said, in the
// order said. A word found only inside a longer one also said is not
// counted (Vietnamese "buồn ngủ", sleepy, held "buồn", sad, so saying
// sleepy also said sad; the same for any language whose words share a first
// syllable): the longest match wins. A word said again on its own still
// counts.
std::vector<std::pair<size_t, int>> wordsSaid(const std::string& spaced) {
	struct Hit {
		size_t at, len;
		int w;
	};
	std::vector<Hit> hits; // every place each word is found
	auto& en = WordLists::english();
	for (size_t w = 0; w < engine.wordlist.size(); w++) {
		std::vector<std::string> forms;
		std::string word = lower(trim(engine.wordlist[w]));
		if (!word.empty())
			forms.push_back(word);
		if (w < en.size() && !en[w].empty() && lower(en[w]) != word)
			forms.push_back(lower(en[w]));
		for (auto& f : forms) {
			size_t from = 0;
			while (true) {
				size_t at = findWord(spaced.substr(from), f);
				if (at == std::string::npos)
					break;
				at += from;
				// (a whole word is found with the spaces round it: its own
				// span is inside those)
				bool spacedForm = spaced.compare(at, 1, " ") == 0;
				size_t start = spacedForm ? at + 1 : at;
				hits.push_back({start, f.size(), (int)w});
				from = start + 1;
			}
		}
	}
	std::vector<std::pair<size_t, int>> said;
	std::vector<bool> seen(engine.wordlist.size(), false);
	std::vector<std::pair<size_t, int>> firsts;
	for (auto& h : hits) {
		bool inside = false;
		for (auto& o : hits)
			if (o.w != h.w && o.len > h.len && o.at <= h.at && h.at + h.len <= o.at + o.len) {
				inside = true;
				break;
			}
		if (inside)
			continue;
		firsts.push_back({h.at, h.w});
	}
	std::sort(firsts.begin(), firsts.end());
	for (auto& [at, w] : firsts)
		if (!seen[(size_t)w]) {
			seen[(size_t)w] = true;
			said.push_back({at, w});
		}
	return said;
}

std::string trim(const std::string& s) {
	size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool isWord(int w) {
	return w >= 0 && (size_t)w < engine.wordlist.size() && !trim(engine.wordlist[w]).empty() && NewVerbs::inUse(w);
}

oldCreature* creatureOf(Agent* a) {
	CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// (an agent with no picture yet, such as a blackboard just made: its corner)
float centreX(Agent* a) { return a->x + (a->part(0) ? a->getWidth() / 2.0f : 0.0f); }
float centreY(Agent* a) { return a->y + (a->part(0) ? a->getHeight() / 2.0f : 0.0f); }

// within earshot of a sound at (x, y)
bool inEarshot(Agent* listener, float x, float y) {
	return std::fabs(centreX(listener) - x) <= 350 && std::fabs(centreY(listener) - y) <= 150;
}

// how readily each life stage takes in words (baby ... senile)
float stageLearning(int stage) {
	static const float rate[7] = {0.75f, 1.25f, 1.1f, 1.0f, 0.9f, 0.7f, 0.4f};
	return (stage >= 0 && stage < 7) ? rate[stage] : 1.0f;
}

// a word with no voice to speak it: syllables of our own, always the same
std::string fallbackNative(const std::string& word) {
	static const char* syl[] = {"ba", "doo", "mi", "bo", "na", "lu"};
	uint32_t h = 2166136261u;
	for (char ch : word)
		h = (h ^ (unsigned char)ch) * 16777619u;
	std::string out = syl[h % 6];
	out += "-";
	out += syl[(h >> 8) % 6];
	return out;
}

// the word as the creature's bubble shows it: its own name for the thing
// (ownNames), the learned word, or its own tongue's
std::string showWord(Agent* creature, oldCreature* c, int w) {
	std::string word = isWord(w) ? trim(engine.wordlist[w]) : std::string();
	// (a thing by what it takes its words to mean)
	if (w > 16 && w < 56 && c) {
		Language::Naming n = Language::nameFor(creature, c, Language::kindOfWord(w), false);
		if (!n.own.empty())
			return n.own;
		if (n.word >= 0)
			return trim(engine.wordlist[n.word]) + (n.unsure ? "?" : "");
		return attemptWord(creature, c, w);
	}
	if (w >= 16 && w < 56)
		if (std::string own = ownNameFor(c, Language::kindOfWord(w)); !own.empty())
			return own;
	if (canSay(c, w))
		return word;
	return attemptWord(creature, c, w);
}

// meaning "kind:a:b" split
std::vector<std::string> parts(const std::string& m) {
	std::vector<std::string> out;
	size_t start = 0;
	for (;;) {
		size_t c = m.find(':', start);
		out.push_back(m.substr(start, c == std::string::npos ? std::string::npos : c - start));
		if (c == std::string::npos)
			break;
		start = c + 1;
	}
	return out;
}

// one way of putting a meaning: its words and which one carries it
struct Wording {
	std::vector<int> words;
	int key; // index into words
};

std::map<int, AgentRef> bubbles; // each speaker's bubble, by UNID

// The player's settings: "key value" lines. Each world keeps its own
// (owner, 2026-11-27: "all preferences ... have their defaults but any
// changes should be saved per world"), in settings.txt in its folder, beside
// its window and kit layout (kits.ini). Only what must be known before a
// world is open, or spans every world, stays in the user data folder's
// settings.txt: machineSetting. With no world open (the world chooser,
// headless runs without one) every setting is read from there.
// (the world opened at launch is read before any world is open, so it is
// the machine's: until 2026-12-10 Preferences > World kept it in the world
// open, where the launch never looked; a playtester ticked it in one world
// and the world chooser's old choice kept opening)
// (the effects the graphics card makes are the machine's: they choose the
// renderer before the window opens, PictureEffects.h)
// (the keys, Preferences > Keys, were the machine's from 2026-12-12, after a
// playtester's new world lost hers, until 2026-12-13, when each world kept
// its own again (owner, choosing among the designs for Caitlin's "save
// preferences as a file", so that, say, a parent and a child can each have
// theirs): keySetting. A world opened since keeps its own, marked
// "keys-own 1"; the user data folder's settings.txt keeps the keys last set
// in any world, which a new world starts with when its preferences bring none
// (pinKeys))
static bool keySetting(const std::string& key) {
	return key == "shortcuts" || key == "shortcuts-undo" || key == "shortcuts-clip" || key == "mousewheel" || key == "keys-wasd";
}
static const char* const kKeysOwn = "keys-own";

bool machineSetting(const std::string& key) {
	return key == "language" || key == "colour-marks" || key == "default-world" || key == "default-world-opening" || key == "update-auto" || key == "update-check" || key == "words-all-worlds" || key == "tips-at-launch" ||
		   key == "tips-seen" || key == "breed-builder-list" || key == "breed-tutorial" || key == "breed-tutorial-read" || key == "clip-keep" || key == "sections-folded" || key == "cryolab-earned" || key == "cryolab-everywhere" || key.rfind("effect", 0) == 0 || key.rfind("folder-", 0) == 0; // (the last folder used in each dialog: FileDialogs.h)
}

std::filesystem::path settingsFile() {
	return getUserDataDir() / "settings.txt";
}

static std::filesystem::path settingsFileFor(const std::string& key) {
	if (!machineSetting(key) && !engine.currentworlddir.empty())
		return engine.currentworlddir / "settings.txt";
	return settingsFile();
}

// Each file is read once and kept (2026-11-26: some settings were asked for
// every frame, which opened and read the file 60 times a second; on a
// Windows Documents folder watched by an antivirus or synced by OneDrive a
// single open can stall). writeSetting, the only writer, has it read again.
static std::map<std::filesystem::path, std::map<std::string, std::string>> s_settings;

// The answers already given, by key (2026-12-12, performance: settings
// asked for many times a tick, such as Kinds::off for every scent rule,
// built the file's path and searched the files' map each time, about 5% of
// the game's time). Emptied when any setting is written, a file is read
// again, or the open world changes.
static std::unordered_map<std::string, std::string> s_answers;
static std::filesystem::path::string_type s_answersDir; // (wide on Windows)

static void forgetAnswers() {
	s_answers.clear();
}

void writeSetting(const std::string& key, const std::string& value);

std::string readSetting(const std::string& key) {
	if (engine.currentworlddir.native() != s_answersDir) {
		s_answersDir = engine.currentworlddir.native();
		s_answers.clear();
	}
	if (auto a = s_answers.find(key); a != s_answers.end()) {
		// (developer aid: the kept answer against the file's, each time)
		if (static const bool check = devenv("OPENC2E_CHECK_SETTINGS") != nullptr; check) {
			static unsigned long asked = 0, differ = 0;
			std::string answer = a->second;
			s_answers.erase(a);
			std::string fresh = readSetting(key);
			asked++;
			if (fresh != answer)
				differ++;
			if (asked % 100000 == 0)
				fmt::print("* CHECK_SETTINGS {} kept answers used, {} differ\n", asked, differ);
			return fresh;
		}
		return a->second;
	}
	std::filesystem::path file = settingsFileFor(key);
	auto f = s_settings.find(file);
	if (f == s_settings.end()) {
		std::map<std::string, std::string> m;
		std::ifstream in(file);
		std::string line;
		while (std::getline(in, line)) {
			if (!line.empty() && line.back() == '\r')
				line.pop_back(); // (a file edited on Windows)
			std::istringstream l(line);
			std::string k, v;
			if (l >> k >> v) {
				// the rest of the line, spaces and all (a naming pattern,
				// "{name} G{gen}", or a list of names: "Ada, Bea")
				std::string rest;
				std::getline(l, rest);
				while (!rest.empty() && std::isspace((unsigned char)rest.back()))
					rest.pop_back();
				m.emplace(k, v + rest); // (the first line for a key, as before)
			}
		}
		f = s_settings.emplace(file, std::move(m)).first;
	}
	auto it = f->second.find(key);
	std::string v = it == f->second.end() ? "" : it->second;
	s_answers.emplace(key, v);
	return v;
}

static void writeSettingIn(const std::filesystem::path& file, const std::string& key, const std::string& value);

void writeSetting(const std::string& key, const std::string& value) {
	writeSettingIn(settingsFileFor(key), key, value);
	// keys set in a world are also the latest keys (keySetting)
	if (keySetting(key) && !engine.currentworlddir.empty())
		writeSettingIn(settingsFile(), key, value);
}

static void writeSettingIn(const std::filesystem::path& file, const std::string& key, const std::string& value) {
	std::vector<std::string> lines;
	{
		std::ifstream in(file);
		std::string line;
		while (std::getline(in, line)) {
			std::istringstream l(line);
			std::string k;
			if (!(l >> k && k == key))
				lines.push_back(line);
		}
	}
	if (!value.empty()) // (an empty value: the line goes, as it reads the same)
		lines.push_back(key + " " + value);
	{
		std::ofstream out(file, std::ios::binary);
		for (auto& l : lines)
			out << l << "\n";
	}
	s_settings.erase(file);
	forgetAnswers();
}

int s_bubbles_shown = -1; // -1: not read yet

} // namespace

// The learning curve (a player, 2026-11-30: babies' first words were learned
// "pretty instantly"; owner: "learning curve is a good idea"). See
// CreatureSpeech.h.
int hearingsToLearn(int stage, int wordsKnown) {
	static const int need[7] = {5, 4, 3, 3, 4, 5, 7};
	if (stage == 0 && wordsKnown < FIRST_WORDS)
		return FIRST_WORD_HEARINGS; // (a baby's first words)
	return (stage >= 0 && stage < 7) ? need[stage] : 4;
}

int hearingShare(int stage, float readiness, bool massed, int wordsKnown) {
	float share = (float)WORD_KNOWN / hearingsToLearn(stage, wordsKnown) * std::max(0.0f, readiness);
	if (massed)
		share *= MASSED_SHARE;
	return (int)std::ceil(share);
}

static bool fs_exists(const std::filesystem::path& p) {
	std::error_code ec;
	return std::filesystem::exists(p, ec);
}

std::string readPlayerSetting(const std::string& key) {
	return readSetting(key);
}

void writePlayerSetting(const std::string& key, const std::string& value) {
	writeSetting(key, value);
}

// A settings file's "key value" lines, without its comments and without the
// machine's settings (which a world's never holds)
static std::vector<std::string> preferenceLines(const std::filesystem::path& file) {
	std::vector<std::string> lines;
	std::ifstream in(file);
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r')
			line.pop_back(); // (a file edited on Windows)
		std::istringstream l(line);
		std::string k;
		if (l >> k && k[0] != '#' && !machineSetting(k))
			lines.push_back(line);
	}
	return lines;
}

void forgetPlayerSetting(const std::string& key) {
	std::vector<std::filesystem::path> files{settingsFile(), newWorldSettingsFile()};
	std::error_code ec;
	for (const char* folder : {"Worlds", "Base Worlds"})
		for (auto& e : std::filesystem::directory_iterator(getUserDataDir() / folder, ec))
			files.push_back(e.path() / "settings.txt");
	if (!engine.currentworlddir.empty())
		files.push_back(engine.currentworlddir / "settings.txt");
	for (auto& f : files) {
		std::ifstream in(f);
		bool has = false;
		for (std::string line, k; !has && std::getline(in, line);) {
			std::istringstream l(line);
			has = (l >> k) && k == key;
		}
		in.close();
		if (has) // (the others are not touched)
			writeSettingIn(f, key, "");
	}
}

static const char* const kWorldHeader = "# this world's preferences: only those changed from the defaults\n";

static bool writeLines(const std::filesystem::path& file, const char* header, const std::vector<std::string>& lines) {
	std::ofstream out(file, std::ios::binary);
	if (!out)
		return false;
	out << header;
	for (auto& l : lines)
		out << l << "\n";
	return (bool)out;
}

static bool hasKey(const std::vector<std::string>& lines, const std::string& key) {
	for (auto& line : lines) {
		std::istringstream l(line);
		std::string k;
		if (l >> k && k == key)
			return true;
	}
	return false;
}

// A world's keys are its own (keySetting): one whose preferences do not say
// so yet (opened first since 2026-12-13, or made from preferences that bring
// no keys) takes the latest keys, those last set in any world
static void pinKeys(const std::filesystem::path& dir) {
	std::vector<std::string> lines = preferenceLines(dir / "settings.txt");
	if (hasKey(lines, kKeysOwn))
		return;
	std::vector<std::string> kept;
	for (auto& line : lines) {
		std::istringstream l(line);
		std::string k;
		if (l >> k && !keySetting(k))
			kept.push_back(line);
	}
	for (auto& line : preferenceLines(settingsFile())) {
		std::istringstream l(line);
		std::string k, v;
		if (l >> k >> v && keySetting(k))
			kept.push_back(line);
	}
	kept.push_back(std::string(kKeysOwn) + " 1");
	writeLines(dir / "settings.txt", kWorldHeader, kept);
	s_settings.clear();
	forgetAnswers();
}

// Preferences > Load from a file: kept beside the world's settings until it
// opens again (the world is saved and opened again with them, so nothing
// read already keeps the old ones)
static std::filesystem::path pendingSettingsFile(const std::filesystem::path& dir) {
	return dir / "settings-from-file.txt";
}

// A world opened for the first time since preferences moved into worlds
// (2026-11-27) takes a copy of the shared settings and layout, so it plays
// on as before; a world made since starts with none (CreateWorld writes its
// empty settings.txt), that is, every default.
void prepareWorldSettings(const std::filesystem::path& dir) {
	std::error_code ec;
	if (dir.empty())
		return;
	if (fs_exists(pendingSettingsFile(dir))) {
		std::filesystem::rename(pendingSettingsFile(dir), dir / "settings.txt", ec);
		fmt::print("* Preferences: this world takes those loaded from a file{}\n", ec ? fmt::format(" (couldn't: {})", ec.message()) : "");
		// their keys are now the latest keys too (keySetting)
		std::vector<std::string> lines = preferenceLines(dir / "settings.txt");
		if (!ec && hasKey(lines, kKeysOwn))
			for (const char* key : {"shortcuts", "shortcuts-undo", "shortcuts-clip", "mousewheel", "keys-wasd"}) {
				std::string v;
				for (auto& line : lines) {
					std::istringstream l(line);
					std::string k, w;
					if (l >> k >> w && k == key)
						v = w;
				}
				writeSettingIn(settingsFile(), key, v);
			}
		s_settings.clear();
		forgetAnswers();
	}
	if (!fs_exists(dir / "settings.txt")) {
		std::ofstream out(dir / "settings.txt", std::ios::binary);
		out << kWorldHeader;
		int n = 0;
		for (auto& line : preferenceLines(settingsFile())) {
			out << line << "\n";
			n++;
		}
		bool kits = false;
		if (!fs_exists(dir / "kits.ini") && fs_exists(getUserDataDir() / "kits.ini")) {
			std::filesystem::copy_file(getUserDataDir() / "kits.ini", dir / "kits.ini", ec);
			kits = !ec;
		}
		fmt::print("* Preferences: this world takes a copy of the shared ones ({} settings{})\n", n, kits ? ", and the kit layout" : "");
		s_settings.clear();
		forgetAnswers();
	}
	pinKeys(dir);
}

// Preferences > Use for new worlds (owner, 2026-12-12): the open world's
// preferences, kept in the user data folder's new-world-settings.txt, are
// where each new world starts unless another set is chosen (a base world
// brings its own)
std::filesystem::path newWorldSettingsFile() {
	return getUserDataDir() / "new-world-settings.txt";
}

bool newWorldSettingsKept() {
	return fs_exists(newWorldSettingsFile());
}

bool keepSettingsForNewWorlds() {
	if (engine.currentworlddir.empty())
		return false;
	return writeLines(newWorldSettingsFile(), "# the preferences each new world starts with (Preferences > Use for new worlds)\n", preferenceLines(engine.currentworlddir / "settings.txt"));
}

// Preferences > Copy these preferences to... (Caitlin, playtesting,
// 2026-12-13: "save these preferences to, and then maybe a dropdown for the
// world"; owner: "sounds good"): the open world's preferences, keys
// included, replace another world's (its kit layout is left as it is)
bool copySettingsToWorld(const std::filesystem::path& dir) {
	if (engine.currentworlddir.empty() || dir.empty() || dir == engine.currentworlddir || !fs_exists(dir))
		return false;
	return writeLines(dir / "settings.txt", kWorldHeader, preferenceLines(engine.currentworlddir / "settings.txt"));
}

void forgetSettingsForNewWorlds() {
	std::error_code ec;
	std::filesystem::remove(newWorldSettingsFile(), ec);
}

void startWorldSettings(const std::filesystem::path& dir) {
	startWorldSettingsFrom(dir, newWorldSettingsFile());
}

void startWorldSettingsFrom(const std::filesystem::path& dir, const std::filesystem::path& from) {
	writeLines(dir / "settings.txt", kWorldHeader, from.empty() ? std::vector<std::string>{} : preferenceLines(from));
	pinKeys(dir);
}

// Preferences > Save to a file / Load from a file (Caitlin, playtesting,
// 2026-12-13: preferences "saved as a file that I back up onto my external
// hard drive, I just call it 'Caitlin's Shortcuts'"; owner chose files, with
// keys kept per world): the open world's preferences, keys included, as a
// text file anywhere. Not its kit layout or password.
static const char* const kFileHeader = "# Zeetures preferences";

bool savePreferencesFile(const std::filesystem::path& file, std::string& error) {
	if (engine.currentworlddir.empty()) {
		error = "No world is open.";
		return false;
	}
	std::vector<std::string> lines = preferenceLines(engine.currentworlddir / "settings.txt");
	if (!hasKey(lines, kKeysOwn))
		lines.push_back(std::string(kKeysOwn) + " 1");
	if (!writeLines(file, (std::string(kFileHeader) + " (File > Preferences > Load from a file)\n").c_str(), lines)) {
		error = fmt::format("Couldn't write {}.", file.filename().string());
		return false;
	}
	fmt::print("* Preferences saved to {} ({} settings)\n", file.string(), lines.size());
	return true;
}

bool isPreferencesFile(const std::filesystem::path& file) {
	std::ifstream in(file);
	std::string first;
	if (!std::getline(in, first))
		return false;
	// a file saved here, or a world's own settings.txt or the new-world ones
	return first.rfind(kFileHeader, 0) == 0 || first.rfind("# this world's preferences", 0) == 0 || first.rfind("# the preferences each new world starts with", 0) == 0;
}

bool loadPreferencesFileAtNextOpen(const std::filesystem::path& file, std::string& error) {
	if (engine.currentworlddir.empty()) {
		error = "No world is open.";
		return false;
	}
	if (!isPreferencesFile(file)) {
		error = fmt::format("{} isn't a Zeetures preferences file.", file.filename().string());
		return false;
	}
	if (!writeLines(pendingSettingsFile(engine.currentworlddir), kWorldHeader, preferenceLines(file))) {
		error = "Couldn't write this world's preferences.";
		return false;
	}
	fmt::print("* Preferences from {}: this world takes them when it opens again\n", file.string());
	return true;
}

static int s_babyWords = -1; // -1: not read yet

bool babyWords() {
	if (s_babyWords < 0) {
		if (const char* e = devenv("OPENC2E_BABY_WORDS"))
			s_babyWords = atoi(e) ? 1 : 0;
		else
			s_babyWords = readSetting("baby-words") == "1" ? 1 : 0;
	}
	return s_babyWords == 1;
}

void setBabyWords(bool on) {
	s_babyWords = on ? 1 : 0;
	writeSetting("baby-words", on ? "1" : "0");
}

static int s_wordAttempts = -1;

bool wordAttempts() {
	if (s_wordAttempts < 0) {
		if (const char* e = devenv("OPENC2E_WORD_ATTEMPTS"))
			s_wordAttempts = atoi(e) ? 1 : 0;
		else
			s_wordAttempts = readSetting("word-attempts") == "0" ? 0 : 1;
	}
	return s_wordAttempts == 1;
}

void setWordAttempts(bool on) {
	s_wordAttempts = on ? 1 : 0;
	writeSetting("word-attempts", on ? "1" : "0");
}

// How well it knows a word, for its tries at it: past ATTEMPT_START (about
// a third of the way to knowing it) the word's own start runs into its
// tongue; past ATTEMPT_CLOSE, the word a little off.
static const int ATTEMPT_START = 48, ATTEMPT_CLOSE = 88;

static bool isVowel(char ch) {
	return ch == 'a' || ch == 'e' || ch == 'i' || ch == 'o' || ch == 'u' || ch == 'y';
}

// the same slip each time for one creature and one word
static uint32_t slipHash(oldCreature* c, const std::string& word) {
	uint32_t h = 2166136261u;
	std::string key = (c && world.history ? world.history->findMoniker(c->getGenome()) : std::string()) + "|" + word;
	for (char ch : key)
		h = (h ^ (uint8_t)ch) * 16777619u;
	return h;
}

std::string attemptWord(Agent* creature, oldCreature* c, int w) {
	std::string word = isWord(w) ? trim(engine.wordlist[w]) : std::string();
	int v = c && w >= 0 && (size_t)w < c->vocab.size() ? c->vocab[w] : 0;
	if (word.empty() || !wordAttempts() || v < ATTEMPT_START)
		return nativeWord(creature, word);
	std::string low = lower(word);
	if (v < ATTEMPT_CLOSE) {
		// its start (to the end of its first vowels, and the next sound if
		// more follows), then the rest in its own tongue: "han-nah-do"
		size_t i = 0;
		while (i < low.size() && !isVowel(low[i]))
			i++;
		while (i < low.size() && isVowel(low[i]))
			i++;
		if (i + 1 < low.size())
			i++;
		std::string start = low.substr(0, std::max<size_t>(1, i));
		std::string native = nativeWord(creature, word);
		std::vector<std::string> syl;
		for (size_t a = 0, b; a <= native.size(); a = b + 1) {
			b = native.find('-', a);
			if (b == std::string::npos)
				b = native.size();
			if (b > a)
				syl.push_back(native.substr(a, b - a));
		}
		std::string out = start;
		for (size_t k = syl.size() > 1 ? 1 : 0; k < syl.size() && k < 3; k++)
			out += "-" + syl[k];
		return out;
	}
	// nearly: R as W, S as Th (not "sh")
	std::string out;
	for (size_t i = 0; i < low.size(); i++) {
		char ch = low[i];
		if (ch == 'r')
			out += 'w';
		else if (ch == 's' && !(i + 1 < low.size() && low[i + 1] == 'h'))
			out += "th";
		else
			out += ch;
	}
	if (out != low)
		return out;
	// or one sound slipped, the last one it can: "hanb"
	static const std::map<char, char> slip = {{'d', 'b'}, {'t', 'p'}, {'k', 't'}, {'g', 'd'}, {'n', 'm'}, {'m', 'n'}, {'p', 't'}, {'b', 'd'},
		{'l', 'w'}, {'f', 'p'}, {'v', 'b'}, {'z', 'd'}, {'x', 'k'}, {'c', 't'}, {'h', 'w'}, {'j', 'd'}, {'w', 'b'}};
	std::vector<size_t> where;
	for (size_t i = 0; i < out.size(); i++)
		if (slip.count(out[i]))
			where.push_back(i);
	if (where.empty())
		return out + out.substr(out.size() - 1); // (all vowels: drawn out)
	// mostly the last sound, sometimes the first
	size_t at = (slipHash(c, low) % 3 == 0) ? where.front() : where.back();
	out[at] = slip.at(out[at]);
	return out;
}

static int s_population_limit = -1; // -1: not read yet

int populationLimit() {
	if (s_population_limit < 0) {
		// developer aid: OPENC2E_POPULATION_LIMIT=n starts with that limit
		// (not saved), for tests that must not touch the player's settings
		if (const char* e = devenv("OPENC2E_POPULATION_LIMIT"))
			return s_population_limit = std::max(0, atoi(e));
		// (Zeetures: 150 until the player sets one; 0 is no limit)
		std::string v = readSetting("population-limit");
		s_population_limit = v.empty() ? 150 : std::max(0, atoi(v.c_str()));
	}
	return s_population_limit;
}

void setPopulationLimit(int norns) {
	s_population_limit = std::max(0, norns);
	writeSetting("population-limit", std::to_string(s_population_limit));
}

// how many grendels and ettins the game's own eggs keep alive (Kinds.h)
namespace Kinds {
int gameKeeps(int agentGenus) {
	std::string v = readSetting(agentGenus == 2 ? "game-grendels" : "game-ettins");
	return v.empty() ? 1 : std::clamp(atoi(v.c_str()), 0, 20);
}
void setGameKeeps(int agentGenus, int n) {
	writeSetting(agentGenus == 2 ? "game-grendels" : "game-ettins", std::to_string(std::clamp(n, 0, 20)));
}
} // namespace Kinds

static int s_autosave_minutes = -1; // -1: not read yet

int autosaveMinutes() {
	if (s_autosave_minutes < 0) {
		std::string v = readSetting("autosave-minutes");
		s_autosave_minutes = v.empty() ? 5 : std::max(0, atoi(v.c_str()));
	}
	return s_autosave_minutes;
}

void setAutosaveMinutes(int minutes) {
	s_autosave_minutes = std::max(0, minutes);
	writeSetting("autosave-minutes", std::to_string(s_autosave_minutes));
}

bool speechBubbleShowing(Agent* creature) {
	if (!creature)
		return false;
	auto it = bubbles.find(creature->getUNID());
	return it != bubbles.end() && it->second && !it->second->isDying();
}

bool speechBubblesShown() {
	if (s_bubbles_shown < 0)
		s_bubbles_shown = readSetting("speech-bubbles") == "0" ? 0 : 1;
	return s_bubbles_shown == 1;
}

void setSpeechBubblesShown(bool shown) {
	s_bubbles_shown = shown ? 1 : 0;
	writeSetting("speech-bubbles", shown ? "1" : "0");
	if (!shown) {
		for (auto& b : bubbles)
			if (b.second)
				b.second->kill();
		bubbles.clear();
	}
}

std::string nativeWord(Agent* creature, const std::string& word) {
	if (word.empty())
		return "";
	if (!creature || !creature->voice || !*creature->voice)
		return fallbackNative(lower(word));
	std::string out;
	for (auto& e : creature->voice->GetSyllablesFor(word)) {
		// the game's syllable sounds are named for the syllable, then where
		// it falls in a word (Doh0, Doh1, DohE; Do_0 for "do"); the ettin
		// tongue's are spelt in full (VoiceEntry::shown: "klok", "oktk")
		std::string syl = lower(e.shown.empty() ? e.name.substr(0, 3) : e.shown);
		syl.erase(std::remove(syl.begin(), syl.end(), '_'), syl.end());
		if (syl.empty())
			continue;
		out += (out.empty() ? "" : "-") + syl;
	}
	return out.empty() ? fallbackNative(lower(word)) : out;
}

bool knowsWord(oldCreature* c, int word) {
	if (c && word == W_ME)
		return true; // (known from birth: Caitlin, 2026-12-04)
	return c && word >= 0 && (size_t)word < c->vocab.size() && c->vocab[word] >= WORD_KNOWN;
}

// how far it has learned a word for the hand, 0-1: C2's "hand", or a name
// of its own for it (the player's word for it)
float handWordLearned(oldCreature* c) {
	if (!c)
		return 0.0f;
	float best = c->vocab.size() > 17 ? c->vocab[17] / (float)WORD_KNOWN : 0.0f;
	for (auto& [name, for_] : c->ownNames)
		if (auto it = for_.find(1); it != for_.end())
			best = std::max(best, it->second / (float)WORD_KNOWN);
	return std::min(1.0f, best);
}

// it can say a verb (the list's words 0-15), and so "me"
bool saysVerbs(oldCreature* c) {
	for (int w = 0; w <= NewVerbs::LAST_VERB; w++)
		if (isWord(w) && canSay(c, w))
			return true;
	return false;
}

bool canSay(oldCreature* c, int word) {
	if (!c || word < 0 || (size_t)word >= c->vocab.size())
		return false;
	float ready = Temperaments::learningFactor(c->temperament, Temperaments::SAY_READINESS);
	int needed = std::clamp((int)std::lround(WORD_KNOWN / ready), 96, 255);
	return c->vocab[word] >= needed;
}

int wordsKnown(oldCreature* c) {
	int n = 0;
	for (size_t i = 0; c && i < c->vocab.size(); i++)
		n += c->vocab[i] >= WORD_KNOWN && isWord((int)i);
	return n;
}

void hearWord(oldCreature* c, int word, int amount) {
	static const Language::Hearing plain;
	hearWord(c, word, amount, plain);
}

void hearWord(oldCreature* c, int word, int amount, const Language::Hearing& h) {
	if (!c || !isWord(word) || !c->isAlive() || c->isAsleep() || c->isUnconscious()) // (unconscious hears no more than asleep)
		return;
	if (h.speaker != c->getAgent() && CoatEffects::missed(c)) // (hard of hearing: CoatEffects.h)
		return;
	if (c->vocab.size() < engine.wordlist.size())
		c->vocab.resize(engine.wordlist.size(), 0);
	// struck by lightning, a parrot (Lightning.h): says back what it hears
	if (Agent* self = c->getAgent(); self && h.speaker != self && Lightning::parrotNow(self))
		creatureSays(self, (int)c->getStage(), wordUtterance(self, c, word));
	bool knew = c->vocab[word] >= WORD_KNOWN;
	// a word it once knew comes back without the curve's limit (the
	// language system's savings: Language.h)
	const bool relearning = Language::knewOnce(c, word);
	amount = Language::heard(c->getAgent(), c, word, amount, h);
	// the creature's own readiness to learn now: a polyglot, the Bony, a
	// dazed or thriving brain, stress
	const float readiness = Lightning::learnFactor(c) * c->inborn.words * (1.0f + 0.3f * Nature::way(c, Nature::WORD_GIFT)) * (1.0f - 0.9f * BrainOrgan::daze(c)) * BrainOrgan::learning(c) * BrainOrgan::stressLearning(c);
	int gain = (int)std::lround(amount * stageLearning((int)c->getStage()) * readiness);
	// heard from a backwards talker, the word is picked up backwards (owner,
	// 2026-12-13: Lightning.h)
	if (gain > 0 && h.speaker && h.speaker != c->getAgent() && Lightning::backwards(h.speaker))
		Lightning::heardBackwards(c, word);
	// a baby's first words: each hearing goes as far as the curve's best
	// for them (FIRST_WORD_HEARINGS in place of a baby's 5)
	if (!relearning && !knew && (int)c->getStage() == 0 && wordsKnown(c) < FIRST_WORDS)
		gain = (int)std::lround(gain * (float)hearingsToLearn(0) / FIRST_WORD_HEARINGS);
	if (!relearning && !knew) {
		// the learning curve: at best a share of knowing it, by age and
		// readiness (and temperament: the quick to learn new words take more);
		// heard again within MASSED_TICKS, a third of that (hearingShare)
		const unsigned int t = world.worldtickcount;
		const unsigned int who = c->getAgent() ? c->getAgent()->getUNID() : 0;
		static std::map<std::pair<unsigned int, int>, unsigned int> lastHeard;
		if (lastHeard.size() > 20000)
			for (auto it = lastHeard.begin(); it != lastHeard.end();)
				it = (t < it->second || t - it->second >= MASSED_TICKS) ? lastHeard.erase(it) : std::next(it);
		auto it = lastHeard.find({who, word});
		const bool massed = it != lastHeard.end() && t >= it->second && t - it->second < MASSED_TICKS;
		lastHeard[{who, word}] = std::max(1u, t);
		const float temper = Temperaments::learningFactor(c->temperament, Temperaments::LEARN_WORDS_NEW);
		gain = std::min(gain, hearingShare((int)c->getStage(), readiness * temper, massed, wordsKnown(c)));
	}
	if (!knew && c->inborn.words < 0.97f && amount > 0 && c->vocab[word] + gain < WORD_KNOWN)
		Inbreeding::noteTrouble(world.history->findMoniker(c->getGenome()), "slowtongue", fmt::format("they were slow to learn \"{}\".", trim(engine.wordlist[word])));
	int v = c->vocab[word] + gain;
	c->vocab[word] = (unsigned char)std::min(v, 255);
	Language::reached(c, word, c->vocab[word]);
	if (!knew && c->vocab[word] >= WORD_KNOWN)
		BrainOrgan::learnedWord(c); // (a new word: its brain's Reserve)
	if (gain > 0) // (a word of a thing, for its dreams: a new one most)
		Dreams::noteWord(c, word, !knew && c->vocab[word] >= WORD_KNOWN);
	if (!knew && c->vocab[word] >= WORD_KNOWN) {
		int n = wordsKnown(c);
		std::string mon = world.history->findMoniker(c->getGenome());
		if (n == 1)
			world.history->tell(mon, storyEntry::firstWord, "", trim(engine.wordlist[word]));
		else if (n == 10 || n == 25 || n == 50)
			world.history->tell(mon, storyEntry::words, "", std::to_string(n));
		if (watching())
			fmt::print("* LEARNS \"{}\" ({} words known)\n", trim(engine.wordlist[word]), n);
	}
}

int ownNameMeans(oldCreature* c, const std::string& word) {
	if (!c)
		return -1;
	auto it = c->ownNames.find(word);
	if (it == c->ownNames.end())
		return -1;
	int best = -1, most = WORD_KNOWN - 1;
	for (auto& [category, v] : it->second)
		if (v > most)
			most = v, best = category;
	return best;
}

std::string ownNameFor(oldCreature* c, int category) {
	std::string best;
	int most = WORD_KNOWN - 1;
	if (c)
		for (auto& [word, for_] : c->ownNames)
			if (auto it = for_.find(category); it != for_.end() && it->second > most && ownNameMeans(c, word) == category && (category == 1 || Language::ownWords() || !Language::madeUp(word)))
				most = it->second, best = word;
	return best;
}

void hearOwnName(oldCreature* c, const std::string& word, int category, int amount) {
	const size_t mostNames = 40;
	if (!c || word.empty() || category < 1 || category > 35 || !c->isAlive() || c->isAsleep() || c->isUnconscious())
		return;
	bool knew = ownNameMeans(c, word) == category;
	int more = (int)std::lround(amount * stageLearning((int)c->getStage()));
	int& v = c->ownNames[word][category];
	v = std::min(255, v + more);
	// a word comes to mean the one thing, and a thing to have the one name:
	// what it meant before, and the thing's other names, grow fainter
	// (the young keep to one name, the commonest they hear: Hudson Kam &
	// Newport 2005)
	const int fainter = (int)c->getStage() <= 2 ? more : more / 2;
	for (auto& [w, for_] : c->ownNames)
		for (auto& [cat, other] : for_)
			if ((w == word) != (cat == category))
				other = std::max(0, other - fainter);
	if (c->ownNames.size() > mostNames) {
		auto least = c->ownNames.end();
		int fewest = 1 << 30;
		for (auto it = c->ownNames.begin(); it != c->ownNames.end(); ++it) {
			int most = 0;
			for (auto& [cat, n] : it->second)
				most = std::max(most, n);
			if (it->first != word && most < fewest)
				fewest = most, least = it;
		}
		if (least != c->ownNames.end())
			c->ownNames.erase(least);
	}
	if (!knew && ownNameMeans(c, word) == category) {
		if (amount == HEAR_HAND) // (a name you taught it: What's My Name?)
			Achievements::note("whats_my_name", world.history->findMoniker(c->getGenome()), word);
		if (wordsKnown(c) == 0 && ownNamesKnown(c) == 1)
			world.history->tell(world.history->findMoniker(c->getGenome()), storyEntry::firstWord, "", word);
		if (watching())
			fmt::print("* LEARNS the name \"{}\" for category {}\n", word, category);
	}
}

int ownNamesKnown(oldCreature* c) {
	int n = 0;
	if (c)
		for (auto& [word, for_] : c->ownNames)
			n += ownNameMeans(c, word) >= 0;
	return n;
}

void learnAllWords(oldCreature* c) {
	if (!c)
		return;
	c->vocab.assign(engine.wordlist.size(), 255);
	// (every word with its meaning, kept for life; filled in
	// afresh from vocab when next needed)
	c->lang.words.clear();
	world.history->tell(world.history->findMoniker(c->getGenome()), storyEntry::allWords);
	if (watching())
		fmt::print("* LEARNS every word ({})\n", wordsKnown(c));
}

void hearSpeech(Agent* speaker, const std::string& text, int amount) {
	if (!speaker || engine.version >= 3 || engine.wordlist.empty())
		return;
	// the words in the text: lower case, punctuation as spaces, each padded
	std::string t = spacedText(text);
	// (in the order said: the young run neighbours together)
	std::vector<int> heard;
	for (auto& [at, w] : wordsSaid(t))
		heard.push_back(w);
	if (watching()) {
		std::string list;
		for (int w : heard)
			list += (list.empty() ? "" : ", ") + trim(engine.wordlist[(size_t)w]);
		fmt::print("* SAID \"{}\": words {}\n", trim(text), list.empty() ? "none" : list);
	}
	hearWords(speaker, heard, amount, t);
}

void hearWords(Agent* speaker, const std::vector<int>& heard, int amount, const std::string& text) {
	// (with no words it knows of, still heard as talk: its brain, BrainOrgan.h)
	if (!speaker || engine.version >= 3)
		return;
	amount = (int)std::lround(amount * Lightning::teachFactor(speaker)); // (a polyglot teaches faster: Lightning.h)
	float sx = centreX(speaker), sy = centreY(speaker);
	// family heard twice as well (owner, 2026-11-20: learning from parents,
	// "family most")
	oldCreature* sc = creatureOf(speaker);
	std::string from = sc ? world.history->findMoniker(sc->getGenome()) : std::string();
	static const bool noWatching = devenv("OPENC2E_NO_WATCHING") != nullptr; // (to compare)
	// (what the speaker shows or looks at, and at whom)
	Agent* about = nullptr;
	Agent* speakerFocus = sc ? sc->getAttentionFocus().get() : nullptr;
	if (speaker == (Agent*)world.hand())
		about = nullptr; // (what it shows each listener: handShowsTo, below)
	else if (sc)
		about = speakerFocus && !speakerFocus->isDying() ? speakerFocus : nullptr;
	for (auto& a : world.agents) {
		if (!a || a.get() == speaker || a->isDying() || Experiments::frozen(a.get())) // (frozen in the cryo cabinet: hears nothing)
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !inEarshot(a.get(), sx, sy))
			continue;
		if (speaker == (Agent*)world.hand() && Kinds::deafToHand(c))
			continue; // (C1 grendels: Kinds.h)
		int got = amount;
		// said to it (the hand: naming it, or close by; a creature: looking
		// at it), for its brain: a conversation's turns (BrainOrgan.h)
		bool directed;
		if (speaker == (Agent*)world.hand()) {
			const bool named = callsByName(text, c);
			const bool close = std::hypot(centreX(a.get()) - world.hand()->pointerX(), centreY(a.get()) - world.hand()->pointerY()) < 200;
			directed = named || close;
		} else
			directed = speakerFocus == a.get();
		BrainOrgan::spokenTo(c, speaker, directed);
		if (heard.empty())
			continue;
		const bool kin = !noWatching && !from.empty() && closeKin(from, world.history->findMoniker(c->getGenome()));
		// who it was said to, and about what (Language::weightFor)
		Language::Hearing h;
		h.speaker = speaker;
		h.kin = kin;
		h.source = speaker == (Agent*)world.hand() ? Language::FROM_HAND : Language::FROM_CREATURE;
		h.about = speaker == (Agent*)world.hand() ? handShowsTo(a.get()) : about;
		h.directed = directed; // (the hand: named, or close by)
		for (int w : heard)
			hearWord(c, w, got, h);
		Language::heardInOrder(c, heard);
	}
}

void hearMachineWord(Agent* machine, int word, bool aloud) {
	if (!machine || engine.version >= 3 || !isWord(word))
		return;
	float mx = centreX(machine), my = centreY(machine);
	// the machine's edges (a teaching computer is 157 px wide)
	float left = machine->x, right = machine->x + (machine->part(0) ? machine->getWidth() : 0.0f);
	float top = machine->y, bottom = machine->y + (machine->part(0) ? machine->getHeight() : 0.0f);
	for (auto& a : world.agents) {
		if (!a || a->isDying() || Experiments::frozen(a.get()))
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive() || c->isAsleep() || c->isUnconscious())
			continue;
		float cx = centreX(a.get()), cy = centreY(a.get());
		float dx = std::max({0.0f, left - cx, cx - right}), dy = std::max({0.0f, top - cy, cy - bottom});
		bool looking = c->getAttentionFocus() == AgentRef(machine) || (dx <= 120 && dy <= 80);
		if (looking) {
			Language::Hearing h;
			h.speaker = machine;
			h.source = Language::FROM_MACHINE;
			const int before = (size_t)word < c->vocab.size() ? c->vocab[word] : 0;
			hearWord(c, word, HEAR_MACHINE, h);
			// a word moved on that it did not know: what draws the young back
			// to a teaching machine (counted in hearings, not in how much,
			// so the slow to learn are drawn as much: MindPerception)
			if (before < WORD_KNOWN && (size_t)word < c->vocab.size() && c->vocab[word] > before) {
				c->machineWordHearings++;
				c->machineWordCategory = machine->category;
				// developer aid: OPENC2E_WATCH_TEACHING lists each of these
				static const bool watchTeaching = devenv("OPENC2E_WATCH_TEACHING") != nullptr;
				if (watchTeaching)
					fmt::print("* TEACHING {} {} {} word {} stage {} unid {}: {} -> {}\n", (int)machine->family, (int)machine->genus, machine->species, word, (int)c->getStage(),
						a->getUNID(), before, (int)c->vocab[word]);
			}
			// being taught, it says the word back: in its own tongue until it
			// has learned it, then the word itself (as C2's creatures repeat
			// what the machine shows)
			int stage = (int)c->getStage();
			if (stage >= 1 || (babyWords() && canSay(c, word))) {
				Utterance u;
				u.spoken = trim(engine.wordlist[word]);
				u.shown = canSay(c, word) ? u.spoken : attemptWord(a.get(), c, word);
				if (canSay(c, word))
					u.learned.push_back(word);
				creatureSays(a.get(), stage, u);
			}
		} else if (aloud && inEarshot(a.get(), mx, my)) {
			Language::Hearing h;
			h.speaker = machine;
			h.source = Language::FROM_MACHINE_FAR;
			hearWord(c, word, HEAR_MACHINE_FAR, h);
		}
	}
}

Utterance wordUtterance(Agent* creature, oldCreature* c, int word) {
	Utterance u;
	if (!isWord(word))
		return u;
	u.spoken = trim(engine.wordlist[word]);
	u.shown = showWord(creature, c, word);
	u.learned.push_back(word);
	return u;
}

int feelingAnswer(int level) {
	static const int above[6] = {25, 90, 123, 156, 189, 222};
	int much = -1;
	while (much < 5 && level > above[much + 1])
		much++;
	return much;
}

int feelingAsked(const std::string& typed, const std::vector<int>& words) {
	if (typed.find('?') == std::string::npos && typed.find("\uFF1F") == std::string::npos)
		return -1; // (U+FF1F: the full-width question mark)
	int need = -1;
	for (int w : words)
		if (w >= W_DRIVE0 && w <= W_DRIVE0 + 16)
			need = w - W_DRIVE0;
	return need;
}

Utterance phraseFor(const std::string& meaning, Agent* creature, oldCreature* c) {
	Utterance u;
	if (!creature || !c)
		return u;
	std::vector<std::string> p = parts(meaning);
	const std::string& kind = p[0];
	int a = p.size() > 1 ? atoi(p[1].c_str()) : 0;
	int b = p.size() > 2 ? atoi(p[2].c_str()) : 0;
	int stage = (int)c->getStage();
	std::string trail = stage >= 6 ? "..." : "";

	// says the given words: learned ones as words, the rest in its own tongue
	auto say = [&](const std::vector<int>& asked, const std::string& end) {
		// "me" is known from birth but said only once it can say a verb
		// (Caitlin, 2026-12-04: as C1's creatures knew it, while the young
		// still learn to talk as babies do)
		std::vector<int> words = asked;
		if (!saysVerbs(c))
			words.erase(std::remove(words.begin(), words.end(), W_ME), words.end());
		if (words.empty())
			return;
		// things by what it takes its words to mean ("toy?" for a ball,
		// a word borrowed from a like thing, or one made up), and the
		// young run words heard together into one
		for (size_t i = 0; i < words.size(); i++) {
			int w = words[i];
			if (!isWord(w))
				continue;
			std::string shown, spoken;
			if (w > 16 && w < 56) {
				Language::Naming n = Language::nameFor(creature, c, Language::kindOfWord(w), true);
				if (!n.own.empty() && n.type) {
					shown = spoken = n.own; // (a name for the very thing it is looking at)
					u.items.push_back({n.own, n.type});
				} else if (!n.own.empty()) {
					shown = spoken = n.own;
					if (n.unsure)
						shown += "?";
					u.own.push_back({n.own, Language::kindOfWord(w)});
				} else if (n.word >= 0) {
					spoken = trim(engine.wordlist[n.word]);
					shown = spoken + (n.unsure ? "?" : "");
					u.learned.push_back(n.word);
				} else {
					spoken = trim(engine.wordlist[w]);
					shown = attemptWord(creature, c, w);
				}
			} else if (int partner; knowsWord(c, w) && !Language::runTogether(c, w, partner).empty() && i + 1 < words.size() && words[i + 1] == partner) {
				shown = spoken = Language::runTogether(c, w, partner);
				u.learned.push_back(w);
				u.learned.push_back(partner);
				i++;
			} else if (canSay(c, w)) {
				shown = spoken = trim(engine.wordlist[w]);
				u.learned.push_back(w);
			} else {
				spoken = trim(engine.wordlist[w]);
				shown = attemptWord(creature, c, w);
			}
			if (shown.empty())
				continue;
			u.shown += (u.shown.empty() ? "" : " ") + shown;
			u.spoken += (u.spoken.empty() ? "" : " ") + spoken;
		}
		// (unsure of its last word: the question mark is the ending)
		if (!u.shown.empty() && !(u.shown.back() == '?' && trail.empty()))
			u.shown += trail.empty() ? end : trail;
	};

	// babies: cries, and the sounds of their own tongue
	auto babySounds = [&]() {
		Utterance b;
		if (kind == "ow") {
			b.shown = b.spoken = rand_float(0, 1) < 0.5f ? "waah!" : "eee!";
			return b;
		}
		if (kind == "yum" || kind == "love") {
			b.shown = b.spoken = "mmm";
			return b;
		}
		if (kind == "grr") {
			b.shown = b.spoken = "nnngh!";
			return b;
		}
		// (babble, doubled syllables, more when spoken to)
		b.shown = b.spoken = Language::babble(creature, c);
		return b;
	};
	// With first words (babyWords), a baby that knows the word for what it
	// means says that one word (Fenson et al. 1994: first words come about
	// the first birthday, one at a time); not knowing it, or half the time
	// when hurt, pleased or cross, it cries and babbles as before.
	const bool firstWords = stage <= 0 && babyWords();
	if (stage <= 0 && (!firstWords || ((kind == "ow" || kind == "yum" || kind == "love" || kind == "grr") && rand_float(0, 1) < 0.5f)))
		return babySounds();

	std::vector<Wording> ways;
	std::string end;
	if (kind == "need") {
		if (a < 0 || a > 16)
			return u;
		std::vector<int> w = {W_ME};
		// how strongly, past 200 of 255: very, really, seriously, intensely,
		// extremely (C2's words for it, after "very"), the strongest it
		// knows up to that; knowing none, "very" in its own tongue
		if (b > 200) {
			static const int above[5] = {200, 212, 225, 235, 245};
			int graded = 0;
			while (graded < 4 && b > above[graded + 1])
				graded++;
			int q = W_VERY;
			for (int i = graded; i >= 0; i--)
				if (knowsWord(c, W_VERY + i)) {
					q = W_VERY + i;
					break;
				}
			w.push_back(q);
		}
		w.push_back(W_DRIVE0 + a);
		ways.push_back({w, (int)w.size() - 1});
		end = b > 200 ? "!" : "";
	} else if (kind == "asked") {
		// asked how strongly it feels need a ("sleepy?"), at level b: "no",
		// "yes sleepy", or how much, by the strongest of C2's words for it
		// up to that which it knows ("really sleepy")
		if (a < 0 || a > 16)
			return u;
		const int much = feelingAnswer(b);
		int q = much < 0 ? W_NO : W_YES;
		for (int i = much - 1; i >= 0 && q == W_YES; i--)
			if (knowsWord(c, W_VERY + i) || i == 0)
				q = W_VERY + i;
		ways = {{q == W_NO ? std::vector<int>{W_NO} : std::vector<int>{q, W_DRIVE0 + a}, 0}};
		end = much >= 4 ? "!" : "";
	} else if (kind == "because") {
		// why it feels something (Reasons.h): the words after the first, the
		// first being the one to keep: "grendel hit me", "no food"
		std::vector<int> w;
		for (size_t i = 2; i < p.size(); i++)
			w.push_back(atoi(p[i].c_str()));
		const auto at = std::find(w.begin(), w.end(), a);
		if (at == w.end())
			return u;
		ways.push_back({w, (int)(at - w.begin())});
	} else if (kind == "ow") {
		ways = {{{W_PAIN}, 0}, {{W_HURT}, 0}, {{W_ME, W_HURT}, 1}};
		end = "!";
	} else if (kind == "yum") {
		ways = {{{W_FOOD}, 0}, {{W_EAT, W_FOOD}, 1}, {{W_YES, W_FOOD}, 1}};
		end = "!";
	} else if (kind == "eased") {
		// a need eased, as the hand said it would: glad, as after a meal
		// ("yes food!"), "yes" and what eased it, the word b ("yes rest!",
		// "yes toy!"); a child, the "yes" alone. (Not the need's own word:
		// "tired!" is how a creature says it is tired.)
		if (a < 0 || a > 16)
			return u;
		if (isWord(b) && b != W_YES)
			ways = {{{W_YES, b}, 0}};
		else
			ways = {{{W_YES}, 0}};
		end = "!";
	} else if (kind == "grr") {
		ways = {{{W_ME, W_ANGRY}, 1}, {{W_NO}, 0}, {{W_HIT}, 0}};
		end = "!";
	} else if (kind == "love") {
		ways = {{{W_FRIENDLY}, 0}, {{W_YES}, 0}, {{W_ME, W_FRIENDLY}, 1}};
	} else if (kind == "greet") {
		if (a < 1 || a > 3)
			return u;
		ways = {{{W_NORN + a - 1}, 0}, {{W_LOOK, W_NORN + a - 1}, 1}};
		end = "!";
	} else if (kind == "doing" || kind == "self") {
		// what it is doing, in words: "me push toy" (asked "what"); or, said
		// to itself as it sets about it, "push toy..." (private speech: a
		// child talking itself through what it does; owner, 2026-11-26)
		int decision = c->getDecisionId();
		Agent* focus = c->getAttentionFocus().get();
		if (focus == creature || (focus && focus->isDying()))
			focus = nullptr;
		if (decision == 7 && creature->carrying)
			focus = creature->carrying.get(); // (dropping: what it holds)
		int verb;
		auto* body = dynamic_cast<SkeletalCreature*>(creature);
		if (Dancing::isDancing(creature) && isWord(NewVerbs::DANCE)) {
			verb = NewVerbs::DANCE;
			focus = nullptr;
		} else if (body && body->flying() && isWord(NewVerbs::FLY)) {
			verb = NewVerbs::FLY;
			focus = nullptr;
		} else if (body && body->swimming() && isWord(NewVerbs::SWIM)) {
			verb = NewVerbs::SWIM;
			focus = nullptr;
		} else if (decision == 0 || decision == 8)
			verb = focus ? W_LOOK : W_REST; // watching it, or idling
		else if (decision >= 1 && decision <= 13)
			verb = decision; // C2's verbs are its decisions' words
		else if (decision == 25)
			verb = W_REST;
		else if (decision == 26 || decision == 27)
			verb = decision - 16; // walking west or east
		else
			verb = W_LOOK;
		std::vector<int> w = kind == "self" ? std::vector<int>{verb} : std::vector<int>{W_ME, verb};
		if (focus && focus->category >= 0 && focus->category < 40 && isWord(Language::wordOfKind(focus->category)))
			w.push_back(Language::wordOfKind(focus->category));
		ways.push_back({w, kind == "self" ? 0 : 1});
		if (kind == "self")
			end = "...";
	} else if (kind == "name") {
		// a thing's name (owner, 2026-11-20: the young learn words by hearing
		// others name things): C2's noun for category a follows its 16 verbs
		int w = Language::wordOfKind(a);
		if (a < 0 || a > 39 || !isWord(w))
			return u;
		ways = {{{w}, 0}, {{W_LOOK, w}, 1}};
		end = "!";
	} else {
		// nothing in particular: trying out a word it knows, or chatter in
		// its own tongue
		std::vector<int> known;
		for (size_t w = 0; w < c->vocab.size(); w++)
			if (knowsWord(c, (int)w) && isWord((int)w))
				known.push_back((int)w);
		// or a name of its own for a thing (so names pass on)
		std::vector<int> named;
		for (int category = 1; category <= 35; category++)
			if (!ownNameFor(c, category).empty() && isWord(Language::wordOfKind(category)))
				named.push_back(Language::wordOfKind(category));
		if (!named.empty() && rand_float(0, 1) < 0.25f) {
			say({named[rand_size_t(0, named.size() - 1)]}, "?");
			return u;
		}
		if (!known.empty() && rand_float(0, 1) < 0.35f) {
			say({known[rand_size_t(0, known.size() - 1)]}, "?");
			return u;
		}
		if (firstWords)
			return babySounds();
		// chatter: words it has not learned, in its own tongue. Picked from
		// the words it doesn't know; before, it drew at random until it had
		// enough unknown ones, which never ended for a creature that knows
		// every word (the Stone of Knowledge teaches them all) and froze the
		// game (2026-11-12, two force-quits). Knowing them all, it tries out
		// a word it knows instead.
		std::vector<int> unknown;
		for (size_t w = 0; w < engine.wordlist.size(); w++)
			if (isWord((int)w) && !knowsWord(c, (int)w))
				unknown.push_back((int)w);
		if (unknown.empty()) {
			if (!known.empty())
				say({known[rand_size_t(0, known.size() - 1)]}, "?");
			return u;
		}
		std::vector<int> chatter;
		int n = (int)rand_size_t(1, stage == 1 ? 1 : 3);
		for (int i = 0; i < n; i++)
			chatter.push_back(unknown[rand_size_t(0, unknown.size() - 1)]);
		say(chatter, "");
		return u;
	}

	// the wording it knows most of (ties at random)
	int best = 0, bestscore = -1;
	for (size_t i = 0; i < ways.size(); i++) {
		int score = 0;
		for (size_t j = 0; j < ways[i].words.size(); j++)
			score += knowsWord(c, ways[i].words[j]) ? ((int)j == ways[i].key ? 4 : 1) : 0;
		score = score * 8 + (int)rand_size_t(0, 7);
		if (score > bestscore) {
			bestscore = score;
			best = (int)i;
		}
	}
	const Wording& way = ways[best];
	// a baby: the one word, if it knows it
	if (firstWords) {
		// (or its try at it, nearly known: "han-nah-do")
		const int key = way.words[way.key];
		// (a name it knows for the very thing it is looking at will do:
		// babies learn the names of things first; Language.h)
		bool itemName = false;
		if (key > 16 && key < 56) {
			Language::Naming n = Language::nameFor(creature, c, Language::kindOfWord(key), false);
			itemName = !n.own.empty() && n.type;
		}
		if (!itemName && !knowsWord(c, key) && !(wordAttempts() && key >= 0 && (size_t)key < c->vocab.size() && c->vocab[key] >= ATTEMPT_START))
			return babySounds();
		say({way.words[way.key]}, end);
		return u;
	}
	// as long as its words allow (Language::phraseLimit): the strength
	// words go first, then "me", then the rest but the key word; a verb
	// joins other words only once it has been said alone a few times
	// (Tomasello 2000: verb islands)
	const int known = wordsKnown(c);
	std::vector<int> words = way.words;
	const int key = words[way.key];
	if (!Language::qualifiersAllowed(stage, known))
		words.erase(std::remove_if(words.begin(), words.end(), [&](int w) { return w >= W_VERY && w <= W_VERY + 4 && w != key; }), words.end());
	const size_t limit = (size_t)Language::phraseLimit(stage, known);
	while (words.size() > limit) {
		auto it = std::find(words.begin(), words.end(), W_ME);
		if (it == words.end() || *it == key)
			it = std::find_if(words.begin(), words.end(), [&](int w) { return w != key; });
		if (it == words.end())
			break;
		words.erase(it);
	}
	if (words.size() > 1)
		for (int w : words)
			if (((w >= 0 && w <= NewVerbs::LAST_VERB) || w == W_LOOK) && knowsWord(c, w) && Language::memoryOf(c, w).uses < 3) {
				words = {key};
				break;
			}
	say(words, end);
	return u;
}

float voicePitch(int stage) {
	static const float pitch[7] = {1.4f, 1.25f, 1.1f, 1.05f, 1.0f, 0.92f, 0.88f};
	return (stage >= 0 && stage < 7) ? pitch[stage] : 1.0f;
}

float voicePace(int stage) {
	static const float pace[7] = {0.8f, 1.0f, 1.1f, 1.15f, 1.0f, 0.85f, 0.7f};
	return (stage >= 0 && stage < 7) ? pace[stage] : 1.0f;
}

namespace {
std::deque<SpokenLine> s_history;
}

const std::deque<SpokenLine>& speechHistory() {
	return s_history;
}

// Only the hand's own lines (a playtester, 2026-12-10: as in C1, so the
// line Ctrl+R says again can be checked first, "essential for teaching
// norns"; with creatures' lines too, the box changed all the time with
// several creatures about). A line said again moves to the front, once.
void recordSpeech(Agent* speaker, const std::string& text) {
	if (!speaker || speaker != (Agent*)world.hand() || text.empty())
		return;
	for (auto it = s_history.begin(); it != s_history.end(); ++it)
		if (it->text == text) {
			s_history.erase(it);
			break;
		}
	s_history.push_front({AgentRef(speaker), text, world.worldtickcount});
	while (s_history.size() > 40)
		s_history.pop_back();
}

void handSays(const std::string& text) {
	Agent* hand = (Agent*)world.hand();
	if (!hand || text.empty() || engine.version >= 3)
		return;
	Bubble* b = Bubble::newBubble(hand, true, text);
	b->setTimeout(35);
	hearSpeech(hand, text, HEAR_HAND);
	recordSpeech(hand, text);
	answerHand(text);
}

void handSaysAgain() {
	for (auto& line : s_history)
		if (line.speaker && line.speaker.get() == (Agent*)world.hand()) {
			std::string text = line.text;
			handSays(text);
			return;
		}
}

// Being spoken to (a player, 2026-11-22: "the baby not looking at me, and
// there being no response to anything I say"; C2's manual has norns look,
// repeat and obey). Words are learned in hearWords, before this.

// (held by a creature, not the hand or a vehicle: a thing that can be
// shown. Until 2026-12-16 anything carried was passed over, so a thing a
// creature held was never what the hand showed, and the word went to
// whatever lay behind the pointer: Caitlin, naming a held item, got "?"
// "almost every time", and a held ball's "toy" was taken for the
// implement behind the norn.)
static bool heldByCreature(Agent* a) {
	return a && a->carriedby && creatureOf(a->carriedby.get()) && !a->invehicle;
}

// what the hand is showing: what it holds, or points at: the thing drawn
// under the pointer's tip, the topmost (a playtester, 2026-12-04: in the
// crowded nursery "everything gets crowded together", and the hand meant
// one thing and got another), else the smallest thing there (creatures in
// front, and scenery, don't count); a thing a creature holds counts
Agent* handShows() {
	Agent* hand = (Agent*)world.hand();
	if (!hand)
		return nullptr;
	Agent* shown = hand->carrying.get();
	if (!shown) {
		const int px = (int)world.hand()->pointerX(), py = (int)world.hand()->pointerY();
		for (CompoundPart* p : world.zorder) {
			Agent* a = p->getParent();
			if (!a || a == hand || a->isDying() || a->category < 2 || a->category > 35 || a->invisible() || (a->carriedby && !heldByCreature(a)) || !a->part(0))
				continue;
			auto* sp = dynamic_cast<SpritePart*>(p);
			const int ax = px - (int)a->x - p->x, ay = py - (int)a->y - p->y;
			if (sp && ax >= 0 && ay >= 0 && ax < (int)p->getWidth() && ay < (int)p->getHeight() && !sp->transparentAt(ax, ay))
				return a;
		}
	}
	if (!shown) {
		const float px = world.hand()->pointerX(), py = world.hand()->pointerY();
		float least = 1e9f;
		for (auto& a : world.agents) {
			if (!a || a->isDying() || a->category < 2 || a->category > 35 || a->invisible() || (a->carriedby && !heldByCreature(a.get())) || !a->part(0))
				continue;
			const float w = a->getWidth(), h = a->getHeight();
			if (px >= a->x - 10 && px <= a->x + w + 10 && py >= a->y - 10 && py <= a->y + h + 10 && w * h < least)
				least = w * h, shown = a.get();
		}
	}
	return shown;
}

Agent* handShowsTo(Agent* listener) {
	Agent* hand = (Agent*)world.hand();
	if (!hand)
		return nullptr;
	if (Agent* held = hand->carrying.get())
		return held;
	// what it holds itself: shown it with the hand on the thing; or at its
	// face or on its body with its eyes on the thing (the Creature's View
	// showing it). At its face, its eyes elsewhere (on the hand, waved at),
	// the hand means itself, as before.
	if (listener) {
		Agent* own = listener->carrying.get();
		if (own && !own->isDying() && own->category >= 2 && own->category <= 35) {
			const float px = world.hand()->pointerX(), py = world.hand()->pointerY();
			float headX, headY;
			HandWave::headOf(listener, headX, headY);
			auto over = [&](Agent* a, float margin) {
				return px >= a->x - margin && px <= a->x + a->getWidth() + margin && py >= a->y - margin && py <= a->y + a->getHeight() + margin;
			};
			oldCreature* lc = creatureOf(listener);
			const bool eyesOnIt = lc && lc->getAttentionFocus().get() == own && !lc->wavedAt;
			if (over(own, 10) || (eyesOnIt && (std::hypot(px - headX, py - headY) <= HandWave::AT_FACE || over(listener, 0))))
				return own;
		}
	}
	return handShows();
}

HandLine readHandLine(const std::string& spaced, const std::function<bool(const std::string&)>& listed, const std::set<std::string>& names) {
	HandLine line;
	{
		std::istringstream in(spaced);
		for (std::string w; in >> w;)
			line.tokens.push_back(w);
	}
	// "then" opening the line, after any name: an answer (a stream,
	// 2026-11-30: "hungry", and the player says "then eat food"). "then"
	// and "so" are filler, so neither is taken for a name being taught (each
	// was, as the one strange word of such a line); so are "there" and
	// "here" (2026-12-04: "hello there" named the toy under the hand
	// "there").
	for (auto& w : line.tokens) {
		if (names.count(w))
			continue;
		line.answer = w == "then";
		break;
	}
	static const std::set<std::string> filler = {"hello", "hi", "hey", "good", "bad", "please", "thanks", "thank", "the", "an", "is", "it", "its",
		"this", "that", "my", "you", "your", "and", "to", "for", "of", "in", "on", "at", "am", "are", "do", "dont", "not", "ok", "okay", "norn", "norns",
		"then", "so", "there", "here"};
	int strange = 0;
	for (auto& w : line.tokens)
		if (w.size() >= 2 && std::isalpha((unsigned char)w[0]) && !listed(w) && !names.count(w) && !filler.count(w)) {
			line.naming = w;
			strange++;
		}
	if (strange != 1)
		line.naming.clear();
	return line;
}

void answerHand(const std::string& text) {
	Agent* hand = (Agent*)world.hand();
	if (!hand || engine.version != 2 || engine.wordlist.empty())
		return;
	std::string t = spacedText(text);
	// the list's words in it, in the order said
	std::vector<std::pair<size_t, int>> said = wordsSaid(t);
	auto listed = [&](const std::string& w) {
		for (auto& l : engine.wordlist)
			if (lower(trim(l)) == w)
				return true;
		for (auto& l : WordLists::english())
			if (lower(l) == w)
				return true;
		return false;
	};
	std::set<std::string> creatureNames;
	for (auto& a : world.agents)
		if (oldCreature* c = a && a->family == 4 ? creatureOf(a.get()) : nullptr) {
			std::string mon = world.history->findMoniker(c->getGenome());
			if (!mon.empty() && world.history->hasMoniker(mon)) {
				std::istringstream in(spacedName(world.history->getMoniker(mon).name));
				for (std::string w; in >> w;)
					creatureNames.insert(w);
			}
		}
	// the words of it, a name it may be teaching, and whether it answers
	// what was just said ("then ...")
	const HandLine line = readHandLine(t, listed, creatureNames);
	const std::vector<std::string>& tokens = line.tokens;
	const std::string& naming = line.naming;

	struct Listener {
		Agent* a;
		oldCreature* c;
		float distance;
		bool named;
		bool waved = false; // waved at (HandWave.h): addressed with the others waved at
	};
	std::vector<Listener> all, named, waved;
	const float hx = centreX(hand), hy = centreY(hand);
	for (auto& a : world.agents) {
		if (!a || a->isDying())
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive() || c->isAsleep() || c->isUnconscious() || !inEarshot(a.get(), hx, hy) || Kinds::deafToHand(c) || CoatEffects::missed(c)) {
			// (a creature near the hand that did not hear, and why)
			if (c && c->isAlive() && watching() && std::hypot(centreX(a.get()) - hx, centreY(a.get()) - hy) < 400)
				fmt::print("* NOT HEARD unid {} stage {}: {}\n", a->getUNID(), (int)c->getStage(),
					c->isAsleep() ? "asleep" : c->isUnconscious() ? "unconscious" : Kinds::deafToHand(c) ? "deaf to the hand" : "out of earshot");
			continue;
		}
		Listener l{a.get(), c, std::hypot(centreX(a.get()) - hx, centreY(a.get()) - hy), false};
		l.waved = c->wavedAt;
		if (callsByName(t, c)) {
			l.named = true;
			named.push_back(l);
		}
		if (l.waved)
			waved.push_back(l);
		all.push_back(l);
	}
	// spoken to by name: only they are meant; else, a group waved at (Caitlin,
	// 2026-12-09: "you wave your cursor around them all to get their
	// attention, and write 'left'": each of them takes it as said to it, as
	// to one called by name, and the more suggestible go)
	std::vector<Listener>& meant = !named.empty() ? named : !waved.empty() ? waved : all;
	std::sort(meant.begin(), meant.end(), [](const Listener& a, const Listener& b) { return a.distance < b.distance; });
	// what the hand is showing: what it holds, or points at
	// (the smallest thing there: creatures in front, and scenery, don't count)
	Agent* const shownByHand = handShows();
	// who a "then ..." answers: one that spoke of a need lately, the one
	// that spoke last (or, named, each named one that did); the rest hear a
	// plain suggestion
	auto spokeLately = [&](oldCreature* c) {
		return line.answer && c->remarkNeed >= 0 && c->remarkTick != 0 && world.tickcount >= c->remarkTick && world.tickcount - c->remarkTick < ANSWER_TICKS;
	};
	oldCreature* answered = nullptr;
	if (named.empty())
		for (auto& l : meant)
			if (spokeLately(l.c) && (!answered || l.c->remarkTick > answered->remarkTick))
				answered = l.c;
	int rank = 0;
	// the thing right by the pointer (its picture within BY_POINTER px of it),
	// for a "look" that names no kind it knows: the hand is pointing at it.
	// Until 2026-12-09 the nearest within 200 px of it, so a "look hand" or
	// "look momma" to a baby that did not know the word yet, with the hand
	// at its face, turned it to a toy nearby instead (Caitlin: "they ALWAYS
	// look at something else... unless there is literally nothing else
	// around"); with nothing by the pointer it now looks at the hand.
	constexpr float BY_POINTER = 40.0f;
	auto byPointer = [&](Agent* self) -> Agent* {
		const float px = world.hand()->pointerX(), py = world.hand()->pointerY();
		Agent* best = nullptr;
		float least = BY_POINTER;
		for (auto& a : world.agents) {
			if (!a || a.get() == self || a.get() == hand || a->isDying() || a->category < 2 || a->category > 39 || a->invisible() || !a->part(0) ||
				(a->carriedby && a->carriedby.get() != hand))
				continue;
			const float dx = std::max({a->x - px, 0.0f, px - (a->x + a->getWidth())}), dy = std::max({a->y - py, 0.0f, py - (a->y + a->getHeight())});
			if (float d = std::hypot(dx, dy); d <= least)
				least = d, best = a.get();
		}
		return best;
	};
	// whether the pointer is on the creature's own picture
	auto pointerOn = [](Agent* self) {
		const int px = (int)world.hand()->pointerX(), py = (int)world.hand()->pointerY();
		for (CompoundPart* p : world.zorder) {
			auto* sp = p->getParent() == self ? dynamic_cast<SpritePart*>(p) : nullptr;
			const int ax = px - (int)self->x - p->x, ay = py - (int)self->y - p->y;
			if (sp && ax >= 0 && ay >= 0 && ax < (int)p->getWidth() && ay < (int)p->getHeight() && !sp->transparentAt(ax, ay))
				return true;
		}
		return false;
	};
	for (auto& l : meant) {
		// the hand at its face: it means the hand, not a thing behind (the
		// pointer over a big object's outline counted as showing it, so "look
		// momma" at a baby's face in front of a machine named the machine;
		// Caitlin, 2026-12-09); unless the hand holds the thing. (Waved at,
		// the hand moved over a thing is showing it: "prompt the norns to
		// 'look' at another item by hovering over what you want them to look
		// at", which ends the wave.)
		float headX, headY;
		HandWave::headOf(l.a, headX, headY);
		// (nor where the hand is on a thing just past its face, not on its
		// picture: a norn standing before a vendor took "look" there for the
		// hand, and "vendor", said with it, for the hand's name; Caitlin,
		// 2026-12-27)
		const float fromFace = std::hypot(world.hand()->pointerX() - headX, world.hand()->pointerY() - headY);
		const bool atFace = fromFace <= HandWave::AT_FACE && (!shownByHand || fromFace <= HandWave::ON_FACE || pointerOn(l.a));
		// (or what it holds itself, the hand on the thing, or at its face or
		// on its body with its eyes on the thing: handShowsTo; Caitlin,
		// 2026-12-16)
		Agent* const ownHeld = l.a->carrying.get() ? handShowsTo(l.a) : nullptr;
		Agent* const shown = ownHeld && ownHeld->carriedby.get() == l.a ? ownHeld
						   : shownByHand && (!atFace || shownByHand->carriedby.get() == hand) ? shownByHand
																						  : nullptr;
		const int shownCategory = shown && shown != hand && shown->category >= 2 && shown->category <= 35 ? shown->category : -1;
		oldCreature::Spoken s;
		int named = -1; // the thing it takes a strange name to be for
		bool nounSaid = false; // a word for a kind of thing (or a name of its own for one) it knows was said
		// names of its own it knows
		for (auto& w : tokens)
			if (int own = ownNameMeans(l.c, w); own >= 0)
				s.noun = own, s.nounWord = w, nounSaid = true;
			else if (unsigned int type = Language::itemNameMeans(l.c, w); type && Language::kindOfType(type) >= 0)
				s.noun = Language::kindOfType(type), s.nounWord = w, nounSaid = true; // (a name for one type of thing: still a thing of its kind)
		// "look" said, in a word it knows
		bool lookHeard = false;
		for (auto& [at, w] : said)
			if (w == W_LOOK && Language::understands(l.c, w))
				lookHeard = true;
		if (!naming.empty()) {
			const unsigned int now = world.tickcount;
			auto lately = [&](unsigned int then, unsigned int within) { return then != 0 && now >= then && now - then < within; };
			// (the thing meant, when it is one thing, so the name is that
			// type of thing's: Language.h, "names for
			// particular things")
			unsigned int namedType = 0;
			if ((ownNameMeans(l.c, naming) >= 0 || Language::itemNameMeans(l.c, naming)) && shownCategory < 0)
				named = -1; // (known, and nothing new shown: simply understood)
			else if (l.c->namingWord == naming && lately(l.c->namingTick, 150))
				named = l.c->namingCategory, namedType = l.c->namingType; // the same again
			// (until 2026-12-05, just touched by the hand: the hand's)
			else if (shownCategory >= 0)
				named = shownCategory, namedType = Language::typeOf(shown);
			// told to "look" as it is named: what the look turns it to, the
			// thing by the pointer or else the hand (until 2026-12-09, what it
			// was watching near the hand, so "look momma" with the hand at a
			// baby's face named the toy beside it "momma": Caitlin, "they
			// constantly think that other things are the hand")
			else if (lookHeard) {
				if (Agent* by = atFace ? nullptr : byPointer(l.a); by && by->category <= 35)
					named = by->category, namedType = Language::typeOf(by);
				else
					named = 1;
			} else if (l.c->wavedAt) {
				// (waved at: its eyes are on the hand, or what the hand holds)
				Agent* f = l.c->waveFocus();
				if (f && f != hand)
					named = f->category, namedType = Language::typeOf(f);
				else
					named = 1;
			}
			else if (Agent* it = l.c->getAttentionFocus().get(); it && it->category >= 2 && it->category <= 35 && std::hypot(centreX(it) - hx, centreY(it) - hy) < 90)
				named = it->category, namedType = Language::typeOf(it); // what it is looking at, the hand beside it
			else if (l.c->getAttentionFocus().get() == hand)
				named = 1; // looking at the hand: the hand's
			// (else nothing it can tell is meant: until 2026-12-04, the hand's)
			if (named >= 0) {
				Language::noteTaught(naming); // (the player's word from now on, whoever made it up)
				if (namedType)
					Language::hearItemName(l.c, naming, namedType, HEAR_HAND);
				else
					hearOwnName(l.c, naming, named, HEAR_HAND);
				l.c->namingType = namedType;
				l.c->namingWord = naming;
				l.c->namingCategory = named;
				l.c->namingTick = std::max(1u, now);
				s.noun = named, s.nounWord = naming;
			}
		}
		int praise = 0; // "yes" or "no", the last said (a word it knows)
		int question = 0; // "what" or "why", the last asked
		std::vector<int> knownWords; // (those it understood)
		bool look = false, dance = false;
		int understood = s.noun >= 0 ? 1 : 0; // words it took in (a name of its own, or one being taught, counts)
		for (auto& [at, w] : said) {
			// (understood before it can be said)
			if (!isWord(w) || !Language::understands(l.c, w))
				continue;
			understood++;
			knownWords.push_back(w);
			if (w == W_LOOK)
				look = true;
			else if (w == NewVerbs::DANCE)
				dance = true;
			else if (w == W_WHAT || w == W_WHY)
				question = w == W_WHAT ? 1 : 2; // (a question: "why" is among C2's verbs, but no order)
			else if (w <= NewVerbs::LAST_VERB)
				s.verb = w;
			else if (w >= 16 && w < 16 + 40) {
				// the noun's category (the kind it takes the word
				// to mean, which may be wrong, and only the one thing it heard
				// it for if only one)
				int means = Language::meaningOf(l.c, w);
				if (means >= 0 && !Language::tooNarrow(l.c, w, shown))
					s.noun = means, s.nounWord = lower(trim(engine.wordlist[w])), s.nounListed = true, nounSaid = true;
				else
					understood--;
			} else if (w == W_YES || w == W_NO)
				praise = w == W_YES ? 1 : -1;
		}
		// "sleepy?": how strongly it feels that (Caitlin, 2026-12-21: "if
		// you type an adjective with a question mark ... the norns will
		// reply with one of the intensifiers ... based on the level of the
		// drive asked about")
		// "look what": what it is looking at, its eyes left where they are
		// (they turned to the hand, or to what was by it, before it answered)
		if (question == 1 && look)
			question = 6, look = false;
		int feeling = question ? -1 : feelingAsked(text, knownWords);
		if (feeling >= 0)
			question = 5;
		// "why sad": what made it feel so (Reasons.h); a feeling whose word
		// it does not know puzzles it, rather than be taken for a plain "why"
		if (question == 2)
			for (auto& [at, w] : said)
				if (w >= W_DRIVE0 && w <= W_DRIVE0 + 16) {
					if (Language::understands(l.c, w))
						feeling = w - W_DRIVE0;
					else if (feeling < 0)
						question = 4;
				}
		if (feeling >= 0 && question == 4)
			question = 2;
		// "yes" praises it and "no" blames it, as a pat or slap does, less
		// strongly (C2's manual: "Reward a creature", "Punish a creature")
		if (praise != 0) {
			l.c->hearPraise(praise > 0);
			// a giggle for "yes" and a yelp for "no", as C1's creatures gave,
			// so the player hears it was taken as praise or blame (Caitlin,
			// 2026-12-04); grendels and ettins laugh and yelp in their own
			// voices (KindSounds.h: the yelps, 2026-12-19)
			static const char* const giggles[] = {"gig1", "gig2", "gig3"};
			const size_t pick = rand_size_t(0, 2);
			std::string sound = praise < 0 ? KindSounds::yelp(l.a->genus, (int)pick) : l.a->genus == 2 ? "glaf" : l.a->genus == 3 ? "elaf" : giggles[pick];
			const std::string own = BreedTraits::sound(l.a, sound, praise < 0 ? 0 : 1); // (a breed's own: recorded as they sound)
			l.a->playAudio(own.empty() ? sound : own, true, false, own.empty() ? BreedTraits::pitch(l.a, voicePitch((int)l.c->getStage()), (int)l.c->getStage()) : 1.0f);
			if (watching())
				fmt::print("* HEARS \"{}\": {} {} {}\n", praise > 0 ? "yes" : "no", (int)l.a->family, (int)l.a->genus, l.a->getUNID());
		}
		// asked to dance ("no dance": to stop); told to do something else, it stops
		bool unwilling = false;
		if (dance && question == 0) {
			if (praise < 0)
				Dancing::stop(l.a, "told not to");
			else
				unwilling = !Dancing::asked(l.a, l.c);
		} else if (s.verb >= 0 && question == 0 && Dancing::isDancing(l.a))
			Dancing::stop(l.a, "told to do something");
		s.named = l.named || l.waved;
		s.tick = world.tickcount;
		// "then ..." soon after it spoke of a need: an answer to it, which
		// its mind takes as advice about that need (HomeostatMind)
		if (spokeLately(l.c) && (l.named || l.c == answered))
			s.answers = l.c->remarkNeed;
		if (watching() || thenWatched())
			fmt::print("* HAND SAYS to unid {}: verb {} noun {}{}\n", l.a->getUNID(), s.verb, s.noun,
				s.answers >= 0 ? fmt::format(", answering need {} said {} ticks ago", s.answers, s.tick - l.c->remarkTick) : line.answer ? std::string(", \"then\" not to it") : std::string());
		l.c->spoken = s;
		// told to "look": at the thing the hand holds or points at, else the
		// one nearest the hand (of the kind named, if one is); it looks
		// round at it and names it, as the manual has it, "an easy way of
		// teaching your Norn the names of objects"
		Agent* lookAt = nullptr;
		if (look) {
			if (shown && shown != hand && shown != l.a && (s.noun < 0 || shown->category == s.noun))
				lookAt = shown;
			else if (s.noun < 0)
				lookAt = atFace ? nullptr : byPointer(l.a); // (nothing by it, or at its face: the hand)
			else {
				const float px = world.hand()->pointerX(), py = world.hand()->pointerY();
				float least = 200.0f;
				for (auto& a : world.agents) {
					if (!a || a.get() == l.a || a.get() == hand || a->isDying() || a->category < 2 || a->category > 39 || a->invisible() || !a->part(0) ||
						(a->carriedby && a->carriedby.get() != hand) || (s.noun >= 0 && a->category != s.noun))
						continue;
					float d = std::hypot(centreX(a.get()) - px, centreY(a.get()) - py);
					if (d < least)
						least = d, lookAt = a.get();
				}
				// none by the hand: the nearest it can see (it was only called to
				// the kind, more weakly and for a moment; Caitlin, 2026-12-27)
				if (!lookAt && s.noun >= 2) {
					float nearest = 1e9f;
					for (auto& a : world.agents)
						if (a && a.get() != l.a && !a->isDying() && a->category == s.noun && !a->invisible() && a->part(0) && !a->carriedby)
							if (float d = std::hypot(centreX(a.get()) - centreX(l.a), centreY(a.get()) - centreY(l.a)); d < nearest && l.c->canSee(AgentRef(a)))
								nearest = d, lookAt = a.get();
				}
			}
		}
		// what it looks round at (a playtester, 2026-12-04: norns turned to
		// the hand at every word, so teaching a new word was tedious and
		// they took it for the hand; "the hand should be treated like any
		// other object", looked at when told to): the thing it is told to
		// look at, or the kind named; the hand when told to look at it
		// ("look" with nothing by the hand, "look hand") or called by its
		// name; a baby, spoken to and not shown or told of something else,
		// turns to the hand too, as babies turn to a voice. Otherwise words
		// leave its eyes where they were: the hand is a thing like any
		// other, looked at if its mind chooses to. (A touch does not turn it
		// round: buildPerception.)
		//
		// What it is busy watching is held (owner, 2026-12-04, from a
		// playtester's video: teaching "food" to a baby looking at the food,
		// it "IMMEDIATELY looks at me instead"; and "just stay focused so I
		// can use Ctrl+S"): a baby watching a thing near it keeps watching
		// it when spoken to, turning to the hand only when its eyes are on
		// nothing in particular; and a thing it is told the word for while
		// watching it holds its eyes as "look" does (oldCreature::lookAt,
		// HomeostatMind's lookTicks).
		const bool baby = (int)l.c->getStage() == 0;
		Agent* focus = l.c->getAttentionFocus().get();
		const bool busy = focus && focus != hand && focus != l.a && !focus->isDying() && focus->category >= 2 && focus->category <= 39 &&
						  std::hypot(centreX(focus) - centreX(l.a), centreY(focus) - centreY(l.a)) < 150;
		Agent* held = nullptr; // watched, and held to it
		// waved at, and told to "look" at something else (the thing the hand
		// is on, or a kind it knows): its eyes go there, and the wave ends
		// (what the hand holds is not something else)
		if (l.c->wavedAt && look && (lookAt || (s.noun >= 0 && s.noun != 1)) &&
			!(lookAt ? lookAt == l.c->waveFocus() : s.noun == l.c->waveCategory()))
			l.c->endWave("told to look at something else");
		if (lookAt)
			l.c->callTo(lookAt->category);
		else if (s.noun >= 0 && s.noun != 1) {
			l.c->callTo(s.noun); // (or a name being taught for a thing shown or looked at)
			if (busy && focus->category == s.noun)
				held = focus;
		} else if (look || (nounSaid && s.noun == 1))
			l.c->callTo(1, true);
		else if (question == 6)
			; // (its eyes stay on what it is asked about)
		else if (l.named)
			l.c->callTo(1);
		else if (baby && !shown) {
			if (busy)
				l.c->callTo(focus->category), held = focus;
			else
				l.c->callTo(1);
		}
		if (held && watching())
			fmt::print("* HELD unid {}: watching {} {} {} (category {})\n", l.a->getUNID(), (int)held->family, (int)held->genus, held->species, held->category);
		if (watching())
			fmt::print("* CALLED unid {} stage {}: {}{}\n", l.a->getUNID(), (int)l.c->getStage(),
				l.c->calledTick != std::max(1u, world.tickcount) ? std::string("not turned") : l.c->calledCategory == 1 ? std::string("to the hand") : fmt::format("to category {}", l.c->calledCategory),
				shown ? fmt::format(" (the hand showing category {})", shown->category) : std::string());
		if (lookAt)
			l.c->lookAt = AgentRef(lookAt);
		else if (held)
			l.c->lookAt = AgentRef(held);
		l.c->calledThing = AgentRef(lookAt);
		if (look && watching())
			fmt::print("* LOOK unid {}: at {}\n", l.a->getUNID(), lookAt ? fmt::format("{} {} {} (category {})", (int)lookAt->family, (int)lookAt->genus, lookAt->species, lookAt->category) : s.noun >= 0 ? fmt::format("category {}, none near the hand", s.noun) : std::string("the hand"));
		// the nearest two (or those named) say it back
		if (rank < 2 || l.named) {
			l.c->replyQuestion = question ? question : lookAt ? 3 : 0;
			l.c->replyNeed = feeling;
			// (understanding none of it, it shows it: "?", which is not "no",
			// so a puzzled creature is told from an unwilling one)
			if (understood <= 0 && !said.empty() && l.c->replyQuestion == 0 && naming.empty())
				l.c->replyQuestion = 4;
			l.c->replyWord = unwilling ? (int)W_NO : said.empty() ? -1 : said.back().second;
			// (a name it is being taught, or one of its own, over the rest)
			l.c->replyName = naming;
			if (naming.empty())
				for (auto& w : tokens)
					if (ownNameMeans(l.c, w) >= 0 || Language::itemNameMeans(l.c, w))
						l.c->replyName = w;
			l.c->replyAt = world.tickcount + 8 + 9 * rank + rand_int32(0, 5);
		}
		rank++;
	}
	if (watching())
		fmt::print("* HAND SAYS \"{}\": {} listening{}\n", text, meant.size(), named.empty() ? "" : " (named)");
}

void tickReply(Agent* creature, oldCreature* c) {
	if (c->replyAt == 0 || world.tickcount < c->replyAt)
		return;
	c->replyAt = 0;
	if (!c->isAlive() || c->isAsleep() || c->isUnconscious())
		return;
	int stage = (int)c->getStage();
	// asked what it is doing, or why: it says so (C2's manual: "You can
	// find out what your Norn is thinking and why!")
	if (c->replyQuestion != 0) {
		int q = c->replyQuestion;
		c->replyQuestion = 0;
		c->replyName.clear();
		Utterance u;
		if (q == 4) {
			u.shown = "?";
			u.spoken = "";
		} else if (q == 6) {
			// "look what": the thing its eyes are on, by name, in the water
			// and the air too, where "me swim" and "me fly" hid it (Caitlin,
			// 2026-12-27); its eyes on nothing, what it is doing
			Agent* focus = c->getAttentionFocus().get();
			if (focus && focus != creature && !focus->isDying()) {
				AgentRef was = c->lookAt;
				c->lookAt = AgentRef(focus); // (that very thing's own name, if it has one)
				u = phraseFor(fmt::format("name:{}", focus->category), creature, c);
				c->lookAt = was;
			}
			if (u.shown.empty() && u.spoken.empty())
				u = phraseFor("doing", creature, c);
		} else if (q == 1)
			u = phraseFor("doing", creature, c);
		else if (q == 5 && c->replyNeed >= 0) {
			const int level = (int)c->getDrive((unsigned int)c->replyNeed);
			u = phraseFor(fmt::format("asked:{}:{}", c->replyNeed, level), creature, c);
			if (feelingAnswer(level) >= 0)
				c->noteNeedRemark(c->replyNeed); // (so "then ..." can answer it)
			if (stage > 0 || babyWords())
				Achievements::note("how_do_you_feel", world.history ? world.history->findMoniker(c->getGenome()) : "");
			if (watching())
				fmt::print("* FEELING asked of unid {}: need {} at {}: \"{}\"\n", creature->getUNID(), c->replyNeed, level, u.shown);
		} else if (q == 2 && c->replyNeed >= 0) {
			// "why sad?": what made it feel so, in its words and in pictures
			const int need = c->replyNeed, level = (int)c->getDrive((unsigned int)need);
			const Reasons::Answer r = Reasons::why(creature, c, need);
			if (!r.feels)
				u = phraseFor(fmt::format("asked:{}:{}", need, level), creature, c); // ("no")
			else {
				if (r.known) {
					std::string because = fmt::format("because:{}", r.key);
					for (int w : r.words)
						because += fmt::format(":{}", w);
					u = phraseFor(because, creature, c);
				} else
					u = phraseFor(fmt::format("need:{}:{}", need, level), creature, c);
				Thoughts::think(creature, r.known ? r.thought : std::vector<std::string>{"question"}, fmt::format("why:{}:{}", need, world.tickcount));
				c->noteNeedRemark(need); // (so "then ..." can answer it)
				if (r.known && (stage > 0 || babyWords()))
					Achievements::note("tell_me_why", world.history ? world.history->findMoniker(c->getGenome()) : "");
			}
			if (watching() || devenv("OPENC2E_WATCH_REASONS"))
				fmt::print("* WHY asked of unid {}: need {} at {}: {} \"{}\"\n", creature->getUNID(), need, level, !r.feels ? "not felt" : r.known ? "because" : "does not know", u.shown);
		} else if (q == 3) {
			// (its noun: the very thing asked about, so it can give that
			// thing's own name, before its eyes are on it)
			AgentRef was = c->lookAt;
			if (c->calledThing && !c->calledThing->isDying())
				c->lookAt = c->calledThing;
			u = phraseFor(fmt::format("name:{}", c->calledCategory), creature, c);
			c->lookAt = was;
		}
		else {
			// the need its last choice was most for (the mind's view of
			// that choice: what it expected each need to ease); a choice
			// made for no need but the untried is boredom; failing a
			// view, its strongest need
			int need = -1;
			MindView v;
			if (CreatureMind* m = c->getMind(); m && m->view(v))
				for (auto& o : v.options)
					if (o.chosen) {
						float most = 0.02f;
						for (int i = 0; i < 17; i++)
							if (o.ease[i] > most)
								most = o.ease[i], need = i;
						if (need < 0 && o.novelty > 0)
							need = W_BORED - W_DRIVE0;
						break;
					}
			if (need < 0) {
				int most = 0;
				for (int i = 0; i < 17; i++)
					if ((int)c->getDrive(i) > most)
						most = (int)c->getDrive(i), need = i;
			}
			u = need < 0 ? phraseFor("babble", creature, c) : phraseFor(fmt::format("need:{}:{}", need, (int)c->getDrive(need)), creature, c);
			if (need >= 0)
				c->noteNeedRemark(need); // (so "then ..." can answer it)
		}
		if (watching())
			fmt::print("* ASKED \"{}\": unid {} decision {} watching category {}\n", q == 1 ? "what" : q == 6 ? "look what" : q == 2 ? "why" : q == 3 ? "look" : q == 5 ? "how much" : "?", creature->getUNID(), c->getDecisionId(), c->getAttentionFocus() ? c->getAttentionFocus()->category : -1);
		creatureSays(creature, stage, u);
		return;
	}
	if (!c->replyName.empty()) {
		Utterance u;
		u.spoken = c->replyName;
		int category = ownNameMeans(c, c->replyName);
		// (or a name for a particular thing: Language.h)
		unsigned int type = category < 0 ? Language::itemNameMeans(c, c->replyName) : 0;
		bool knows = (stage > 0 || babyWords()) && (category >= 0 || type);
		u.shown = knows ? u.spoken : nativeWord(creature, u.spoken);
		if (knows && type)
			u.items.push_back({c->replyName, type});
		else if (knows)
			u.own.push_back({c->replyName, category});
		c->replyName.clear();
		creatureSays(creature, stage, u);
		return;
	}
	if (c->replyWord < 0 || !isWord(c->replyWord)) {
		creatureSays(creature, stage, phraseFor("babble", creature, c));
		return;
	}
	// in its own tongue until it has learned the word (a baby always, unless
	// it says its first words: babyWords)
	Utterance u;
	u.spoken = trim(engine.wordlist[c->replyWord]);
	bool knows = (stage > 0 || babyWords()) && canSay(c, c->replyWord);
	u.shown = knows ? u.spoken : stage > 0 || babyWords() ? attemptWord(creature, c, c->replyWord) : nativeWord(creature, u.spoken);
	if (knows)
		u.learned.push_back(c->replyWord);
	creatureSays(creature, stage, u);
}

void creatureSays(Agent* creature, int stage, const Utterance& said) {
	if (!creature || said.shown.empty() || engine.version >= 3)
		return;
	// a creature asleep, unconscious or dead says nothing: not the learning
	// computer's words back, not a need, not a reply (owner, 2026-12-13: "when
	// a creature is asleep or unconscious ... it cannot speak")
	if (oldCreature* sc = creatureOf(creature); sc && (!sc->isAlive() || sc->isAsleep() || sc->isUnconscious()))
		return;
	// Under water, one holding its breath may have learned to keep quiet
	// (oldCreature::spokeUnder)
	oldCreature* diver = creatureOf(creature);
	if (diver && diver->holdsTongue()) {
		if (world.history)
			Achievements::note("mums_the_word", world.history->findMoniker(diver->getGenome()));
		if (watching())
			fmt::print("* SAYS nothing, unid {}: holding their tongue under water (\"{}\")\n", creature->getUNID(), said.shown);
		return;
	}
	if (oldCreature* sc = creatureOf(creature))
		BrainOrgan::spoke(sc); // (an answer makes a turn: BrainOrgan.h)
	Utterance u = said;
	// struck by lightning (Lightning.h): each word backwards ("dnah!")
	if (Lightning::backwards(creature)) {
		auto reverseWords = [](const std::string& t) {
			std::string out, word;
			auto flush = [&]() {
				std::reverse(word.begin(), word.end());
				out += word;
				word.clear();
			};
			for (char ch : t) {
				if (std::isalpha((unsigned char)ch) || ch == '-' || ch == '\'')
					word += ch;
				else {
					flush();
					out += ch;
				}
			}
			flush();
			return out;
		};
		u.shown = reverseWords(u.shown);
		u.spoken = reverseWords(u.spoken);
	} else if (auto picked = Lightning::backwardsWords(creature); !picked.empty()) {
		// words picked up backwards from a backwards talker: those come out
		// backwards (whole words only)
		auto flip = [&](std::string t) {
			for (int w : picked) {
				if (w < 0 || (size_t)w >= engine.wordlist.size())
					continue;
				std::string word = engine.wordlist[w];
				if (auto tr = engine.wordlist_translations.find(word); tr != engine.wordlist_translations.end())
					word = tr->second; // (as said in the words in use)
				std::string back(word.rbegin(), word.rend());
				if (word.empty())
					continue;
				for (size_t at = 0; (at = t.find(word, at)) != std::string::npos; at += word.size()) {
					const bool startOk = at == 0 || !std::isalpha((unsigned char)t[at - 1]);
					const bool endOk = at + word.size() >= t.size() || !std::isalpha((unsigned char)t[at + word.size()]);
					if (startOk && endOk)
						t.replace(at, word.size(), back);
				}
			}
			return t;
		};
		u.shown = flip(u.shown);
		u.spoken = flip(u.spoken);
	}
	oldCreature* self = creatureOf(creature);
	if (self) {
		// the old reach for a word now and then; saying words is practice
		// (the pause comes before the last word, the one reached for)
		if (u.shown != "?" && Language::searchingForWord(self)) {
			size_t last = u.shown.rfind(' ');
			u.shown = last == std::string::npos ? "...um... " + u.shown : u.shown.substr(0, last + 1) + "...um... " + u.shown.substr(last + 1);
		}
		for (int w : u.learned)
			Language::said(self, w);
		// a name it tries out, it comes to know by using it
		for (auto& [word, category] : u.own)
			hearOwnName(self, word, category, 12);
		for (auto& [word, type] : u.items)
			Language::hearItemName(self, word, type, 12);
	}
	// one bubble at a time for each speaker (none with View > Speech
	// Bubbles off, or while it rides out of sight)
	auto it = bubbles.find(creature->getUNID());
	if (it != bubbles.end() && it->second)
		it->second->kill();
	if (speechBubblesShown() && !Bubble::hiddenRider(creature)) {
		Bubble* b = Bubble::newBubble(creature, true, u.shown);
		b->setTimeout(35); // 3.5 s
		bubbles[creature->getUNID()] = AgentRef(b);
	}
	hearWords(creature, u.learned, HEAR_CREATURE);
	// and its own names for things: names spread, family hearing them twice
	// as well
	if (!u.own.empty()) {
		std::string from = world.history->findMoniker(creatureOf(creature)->getGenome());
		float sx = centreX(creature), sy = centreY(creature);
		for (auto& a : world.agents) {
			oldCreature* c = a && a.get() != creature && !a->isDying() ? creatureOf(a.get()) : nullptr;
			if (!c || !inEarshot(a.get(), sx, sy))
				continue;
			int amount = HEAR_CREATURE * (!from.empty() && closeKin(from, world.history->findMoniker(c->getGenome())) ? 2 : 1);
			for (auto& [word, category] : u.own) {
				// (a name made up, for a thing it has the game's word for: no)
				if (Language::refuses(c, word, category))
					continue;
				// (a listener that already calls it so agrees, and both drop
				// their other names for it: the naming game)
				bool agrees = ownNameFor(c, category) == word;
				hearOwnName(c, word, category, amount);
				if (agrees) {
					Language::agreed(c, word, category);
					Language::agreed(self, word, category);
					// three or more living creatures call it so: a colony's
					// own word (Achievements: A Word of Their Own)
					int sayIt = 0;
					for (auto& a : world.agents)
						if (oldCreature* o = a && !a->isDying() ? creatureOf(a.get()) : nullptr)
							if (ownNameFor(o, category) == word && ++sayIt >= 3)
								break;
					if (sayIt >= 3)
						Achievements::note("word_of_their_own", world.history->findMoniker(c->getGenome()), word);
				}
			}
		}
	}
	// and its names for particular things: a listener learns one when it is
	// looking at a thing of that type too (the speaker names what it looks at)
	if (!u.items.empty()) {
		std::string from = world.history->findMoniker(creatureOf(creature)->getGenome());
		float sx = centreX(creature), sy = centreY(creature);
		for (auto& a : world.agents) {
			oldCreature* c = a && a.get() != creature && !a->isDying() ? creatureOf(a.get()) : nullptr;
			if (!c || !inEarshot(a.get(), sx, sy))
				continue;
			const unsigned int sees = Language::typeOf(c->getAttentionFocus().get());
			int amount = HEAR_CREATURE * (!from.empty() && closeKin(from, world.history->findMoniker(c->getGenome())) ? 2 : 1);
			for (auto& [word, type] : u.items)
				if ((sees == type || Language::itemNameMeans(c, word) == type) && !Language::refuses(c, word, Language::kindOfType(type)))
					Language::hearItemName(c, word, type, amount);
		}
	}
	try {
		creature->speak(u.spoken.empty() ? u.shown : u.spoken, BreedTraits::pitch(creature, voicePitch(stage), stage) * Lightning::pitchFactor(creature), BreedTraits::pace(creature, voicePace(stage), stage));
		// (Tinker's Tongue: an ettin heard speaking the ettin tongue)
		if (KindSounds::speaksOurTongue(creature) && agentOnCamera(creature))
			Achievements::note("tinkers_tongue", self && world.history ? world.history->findMoniker(self->getGenome()) : "");
	} catch (std::exception&) {
		// no voice for this creature: the bubble alone
	}
	if (self && self->mouthUnder()) {
		self->spokeUnder(u.shown.size());
		if (agentOnCamera(creature))
			Achievements::note("blub_blub", world.history ? world.history->findMoniker(self->getGenome()) : "");
	}
	if (watching())
		fmt::print("* SAYS {} {} {} {} (stage {}): \"{}\" ({}){}\n", (int)creature->family, (int)creature->genus, creature->getUNID(),
			self ? world.history->findMoniker(self->getGenome()) : "", stage, u.shown, u.spoken, Bubble::hiddenRider(creature) ? " out of sight, no bubble" : "");
}

static int thingOf() {
	static const int thing = devenv("OPENC2E_TEST_THEN_THING") ? atoi(devenv("OPENC2E_TEST_THEN_THING")) : 6;
	return thing;
}

// developer aid: OPENC2E_TEST_THEN="start,mode,trials[,subjects[,youngest,
// oldest]]" measures answers to a creature's needs. From tick `start`, up
// to `subjects` (6) awake norns of those life stages (1-4: child to adult)
// take turns. In each trial the subject is made hungry (Hunger, chemical 3,
// to at least 200), knows the words "eat", "hit" and "food", has a food set
// beside it, says its hunger (a need remark: what "then" answers), and 3 s
// later the hand beside it says the mode's line: then ("then eat food"),
// plain ("eat food"), bad ("then hit food"), badplain ("hit food"), or none
// (nothing said). For 25 s it is watched for eating (or, for bad advice,
// hitting) food. Each trial prints whether and when it did, and its
// expectations of what eating and hitting food do to hunger, before and
// after; at the end, a summary, and how many creatures have taken "then" or
// "so" for a name.
// OPENC2E_TEST_THEN_THING=25 uses fruit in place of food;
// OPENC2E_TEST_THEN_HUNGER=N makes it that hungry (0-255) in place of 200;
// OPENC2E_TEST_THEN_NEED=D and OPENC2E_TEST_THEN_VERB=V advise for need D
// (its chemical, D + 1, raised) with verb V in place of hunger and "eat"
// (the trial lines still say hunger, eating, and hitting);
// OPENC2E_TEST_THEN_FOLLOW=M prints each subject's expectations once a minute
// for M minutes after the trials;
// OPENC2E_TEST_THEN_SNAP=PREFIX saves pictures of each trial (it also knows
// "hungry" then, so its remark reads in the picture).
void testThenAnswers() {
	static const char* k = devenv("OPENC2E_TEST_THEN");
	if (!k || engine.version != 2 || !world.hand())
		return;
	struct Subject {
		AgentRef agent;
		int stage = 0;
	};
	static std::vector<Subject> subjects;
	static std::string mode;
	static int start = 0, trials = 0, most = 6, done = 0, current = -1, acted = 0, actedTicks = 0, tried = 0, youngest = 1, oldest = 4;
	static unsigned int at = 0, actedAt = 0;
	static float eatBefore = 0, hitBefore = 0, sumEat = 0, sumHit = 0;
	static bool parsed = false, picked = false, finished = false;
	static AgentRef food;
	// (OPENC2E_TEST_THEN_FOLLOW=M: after the trials, each subject's
	// expectations every minute for M minutes, untold: advice fading)
	static unsigned int finishedAt = 0;
	if (finished) {
		static const int follow = devenv("OPENC2E_TEST_THEN_FOLLOW") ? atoi(devenv("OPENC2E_TEST_THEN_FOLLOW")) : 0;
		const unsigned int since = world.tickcount - finishedAt;
		if (follow > 0 && since % 600 == 0 && since <= (unsigned int)follow * 600)
			for (auto& sj : subjects)
				if (oldCreature* c = sj.agent && !sj.agent->isDying() ? creatureOf(sj.agent.get()) : nullptr; c && c->getMind())
					fmt::print("* TEST THEN after {} min: unid {} expected hunger from eating it {:+.4f}, from hitting it {:+.4f}\n", since / 600, sj.agent->getUNID(),
						c->getMind()->expectedChange(thingOf(), W_EAT, 2), c->getMind()->expectedChange(thingOf(), W_HIT, 2));
		return;
	}
	if (!parsed) {
		parsed = true;
		std::vector<std::string> parts;
		std::istringstream in(k);
		for (std::string part; std::getline(in, part, ',');)
			parts.push_back(part);
		if (parts.size() < 3) {
			finished = true;
			return;
		}
		start = atoi(parts[0].c_str()), mode = parts[1], trials = atoi(parts[2].c_str());
		if (parts.size() > 3)
			most = std::max(1, atoi(parts[3].c_str()));
		if (parts.size() > 5)
			youngest = atoi(parts[4].c_str()), oldest = atoi(parts[5].c_str());
	}
	const unsigned int now = world.tickcount;
	if (now < (unsigned int)start)
		return;
	auto creature = [](const AgentRef& a) -> oldCreature* { return a && !a->isDying() ? creatureOf(a.get()) : nullptr; };
	// (OPENC2E_TEST_THEN_THING: the kind of food, 6 food by default, 25
	// fruit; OPENC2E_TEST_THEN_HUNGER: how hungry it is made, 200 of 255)
	static const int thing = thingOf();
	static const int hunger = devenv("OPENC2E_TEST_THEN_HUNGER") ? std::clamp(atoi(devenv("OPENC2E_TEST_THEN_HUNGER")), 0, 255) : 200;
	const int thingWord = Language::wordOfKind(thing);
	// (OPENC2E_TEST_THEN_NEED=D, OPENC2E_TEST_THEN_VERB=V: another need, its
	// chemical D + 1 raised in place of Hunger's, and the verb advised in
	// place of "eat": "then push toy" for boredom)
	static const int need = devenv("OPENC2E_TEST_THEN_NEED") ? std::clamp(atoi(devenv("OPENC2E_TEST_THEN_NEED")), 0, 16) : 2;
	static const int verb = devenv("OPENC2E_TEST_THEN_VERB") ? std::clamp(atoi(devenv("OPENC2E_TEST_THEN_VERB")), 0, 13) : W_EAT;
	auto expects = [](oldCreature* c, int decision) {
		CreatureMind* m = c ? c->getMind() : nullptr;
		return m ? m->expectedChange(thing, decision, need) : std::nanf("");
	};
	const bool bad = mode == "bad" || mode == "badplain";
	const int decision = bad ? W_HIT : verb;
	if (!picked) {
		picked = true;
		for (auto& a : world.agents) {
			oldCreature* c = a && a->family == 4 && a->genus == 1 ? creatureOf(a.get()) : nullptr;
			if (!c || !c->isAlive() || c->isAsleep() || c->isUnconscious() || !c->getMind() || (int)c->getStage() < youngest || (int)c->getStage() > oldest || (int)subjects.size() >= most)
				continue;
			subjects.push_back({AgentRef(a), (int)c->getStage()});
		}
		fmt::print("* TEST THEN mode {}: {} subjects, {} trials\n", mode, subjects.size(), trials);
		// (the kinds of thing of that category there are, and how nourishing)
		std::map<std::string, int> kinds;
		for (auto& f : world.agents)
			if (f && !f->isDying() && f->category == thing)
				kinds[fmt::format("{} {} {} (scent {:.2f})", (int)f->family, (int)f->genus, f->species, edibleScent(f.get()))]++;
		for (auto& [kind, n] : kinds)
			fmt::print("* TEST THEN category {}: {} x{}\n", thing, kind, n);
		at = now;
	}
	if (subjects.empty() || done >= trials) {
		if (!finished) {
			finished = true;
			finishedAt = world.tickcount;
			int thenNames = 0, soNames = 0;
			for (auto& a : world.agents)
				if (oldCreature* c = a && a->family == 4 ? creatureOf(a.get()) : nullptr) {
					thenNames += c->ownNames.count("then") ? 1 : 0;
					soNames += c->ownNames.count("so") ? 1 : 0;
				}
			fmt::print("* TEST THEN RESULT mode {} (category {}, hunger {}): acted in {} of {} trials (mean {:.1f} s after the line); mean change in expected hunger: eat it {:+.4f}, hit it {:+.4f}; "
					   "creatures with \"then\" as a name {}, \"so\" {}\n",
				mode, thing, hunger, acted, tried, acted ? actedTicks / 10.0f / acted : 0.0f, tried ? sumEat / tried : 0.0f, tried ? sumHit / tried : 0.0f, thenNames, soNames);
		}
		return;
	}
	const unsigned int t = now - at;
	if (current < 0) {
		// the next subject that is still awake
		for (size_t i = 0; i < subjects.size(); i++) {
			const int s = (done + (int)i) % (int)subjects.size();
			oldCreature* c = creature(subjects[(size_t)s].agent);
			if (c && c->isAlive() && !c->isAsleep() && !c->isUnconscious()) {
				current = s;
				break;
			}
		}
		if (current < 0) {
			done++;
			at = now;
			return;
		}
		Agent* a = subjects[(size_t)current].agent.get();
		oldCreature* c = creature(subjects[(size_t)current].agent);
		if (c->getChemical((unsigned char)(need + 1)) < hunger)
			c->setChemicalLevel((unsigned char)(need + 1), (unsigned char)hunger); // (C2's drive chemicals: Hunger is 3)
		if (c->vocab.size() < engine.wordlist.size())
			c->vocab.resize(engine.wordlist.size(), 0);
		for (int w : {verb, W_HIT, thingWord, devenv("OPENC2E_TEST_THEN_SNAP") ? W_DRIVE0 + need : verb})
			if ((size_t)w < c->vocab.size())
				c->vocab[(size_t)w] = std::max<unsigned char>(c->vocab[(size_t)w], (unsigned char)WORD_KNOWN);
		// a food beside it, at its feet
		food = AgentRef();
		float least = 1e9f;
		for (auto& f : world.agents)
			if (f && !f->isDying() && f->category == thing && !f->carriedby && !f->invisible() && f->part(0)) {
				const float d = std::hypot(f->x - a->x, f->y - a->y);
				if (d < least)
					least = d, food = AgentRef(f);
			}
		if (food) {
			food->moveTo(a->x + a->getWidth() + 8, a->y + a->getHeight() - food->getHeight());
			fmt::print("* TEST THEN trial {}: food {} {} {} set beside unid {}\n", done + 1, (int)food->family, (int)food->genus, food->species, a->getUNID());
		}
		eatBefore = expects(c, verb);
		hitBefore = expects(c, W_HIT);
		actedAt = 0;
		at = now;
		return;
	}
	Agent* a = subjects[(size_t)current].agent.get();
	oldCreature* c = creature(subjects[(size_t)current].agent);
	if (!c || !c->isAlive()) {
		current = -1;
		done++;
		at = now;
		return;
	}
	// (OPENC2E_TEST_THEN_SNAP=PREFIX: the view follows the subject, and
	// pictures are saved as it speaks, as the hand answers, and after:
	// PREFIX-N-T.bmp for trial N, T ticks in)
	if (const char* snap = devenv("OPENC2E_TEST_THEN_SNAP"); snap && engine.camera) {
		engine.zoom = 1.0f;
		engine.camera->moveToGlobal((int)(a->x + a->getWidth() / 2) - (int)engine.camera->getWidth() / 2, (int)(a->y + a->getHeight() / 2) - (int)engine.camera->getHeight() / 2, jump);
		for (unsigned int at : {24u, 56u, 70u, 90u, 120u, 160u})
			if (t == at && get_backend())
				get_backend()->requestScreenshot(fmt::format("{}-{}-{}.bmp", snap, done + 1, t));
	}
	if (t == 20) {
		// it says it is hungry (as its mind's need remark does)
		creatureSays(a, (int)c->getStage(), phraseFor(fmt::format("need:{}:{}", need, (int)c->getDrive((unsigned int)need)), a, c));
		c->noteNeedRemark(need);
	}
	const std::string noun = (size_t)thingWord < engine.wordlist.size() ? trim(engine.wordlist[(size_t)thingWord]) : std::string("food");
	const std::string verbWord = (size_t)verb < engine.wordlist.size() ? trim(engine.wordlist[(size_t)verb]) : std::string("eat");
	const std::string line = mode == "then" ? "then " + verbWord + " " + noun : mode == "plain" ? verbWord + " " + noun : mode == "bad" ? "then hit " + noun : mode == "badplain" ? "hit " + noun : std::string();
	if (t == 50 && !line.empty()) {
		world.hand()->moveTo(a->x + a->getWidth() + 30, a->y - 20);
		handSays(line);
	}
	if (t > 50 && !actedAt && c->getDecisionId() == decision) {
		Agent* it = c->getAttentionFocus().get();
		if (it && it->category == thing)
			actedAt = now;
	}
	if (t >= 300) {
		const float eatAfter = expects(c, verb), hitAfter = expects(c, W_HIT);
		auto delta = [](float before, float after) { return std::isnan(after) ? 0.0f : after - (std::isnan(before) ? 0.0f : before); };
		tried++;
		if (actedAt) {
			acted++;
			actedTicks += (int)(actedAt - (at + 50));
		}
		sumEat += delta(eatBefore, eatAfter);
		sumHit += delta(hitBefore, hitAfter);
		fmt::print("* TEST THEN trial {} mode {} unid {} stage {}: {} {} it{}; hunger now {}; expected hunger from eating it {:+.4f} -> {:+.4f}, from hitting it {:+.4f} -> {:+.4f}{}\n",
			done + 1, mode, a->getUNID(), (int)c->getStage(), actedAt ? "did" : "did not", bad ? "hit" : "eat", actedAt ? fmt::format(" after {:.1f} s", (actedAt - (at + 50)) / 10.0f) : std::string(),
			(int)c->getDrive((unsigned int)need), eatBefore, eatAfter, hitBefore, hitAfter, food ? "" : " (the food is gone)");
		current = -1;
		done++;
		at = now;
	}
}
