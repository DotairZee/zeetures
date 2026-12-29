#pragma once

#include <iosfwd>
#include <map>
#include <set>
#include <string>
#include <vector>

class Agent;
struct storyEntry;
struct lifeLogEntry;

// Achievements (owner, 2026-12-14: "Zeetures ought to have achievements!!
// dream up 100 achievements, and a way to track them in-game"; the design
// is achievements-proposal.md in the project folder, and the owner's
// choices: kept both per world and in a player's book, an Achievements Kit
// of its own (first in the toolbar's Special band, where the Cryolab joins
// it once unlocked), old worlds credited with what their records prove,
// secrets hidden).
//
// Each world keeps its own: which were earned, when, by whom (saved with
// the world, "achievement-" lines), the counts toward those that count up,
// and the tick its tracking began. The player's book (achievements.txt in
// the game's user folder) keeps the first time each was earned in any
// world, with the world's name. Developer switches leave the book alone.
//
// What earns them: most are read from what the world already records (the
// life log, each creature's life story, the census, the records the
// Chronicles Kit shows), the rest from calls placed where the thing
// happens (the hand, the kits, the creature mind, lightning, the weather)
// and from our own Additions scripts through the C2 command ACHV.
//
// A world opened for the first time with achievements notes the tick:
// events before it are never awarded, but what its records still prove is
// awarded at once, marked "already true" (as the Cryolab's unlock treats
// worlds from before it), with one notice for them all.
//
// Developer aids: OPENC2E_TEST_ACHIEVEMENT=key[,key...] awards them at world
// tick 30; OPENC2E_WATCH_ACHIEVEMENTS prints each award and count.
namespace Achievements {

enum Category { CARE, BREEDING, LIFE, WORDS, PLACES, ECOLOGY, KITS, GRENDELS, RARE, LONG_HAUL, NUM_CATEGORIES };
const char* categoryName(int c); // "Care", for the kit's buttons
const char* categoryTitle(int c); // "Care and raising"

// what must be switched on for one to be earned (on unless unticked)
enum class Needs { NONE, STRANGE_LIGHTNING, PERSONALITIES, ZEETURES_WEATHER };
const char* needsWords(Needs n); // "Needs Lightning has strange effects"
bool needsMet(Needs n);

struct Def {
	const char* key;
	int category;
	const char* name; // (player text: British)
	const char* description;
	const char* hint; // a secret's hint, shown until it is earned
	bool secret;
	Needs needs;
	int target; // counts up to this (1: done at once)
	int stars; // 1-4: how hard
};
const std::vector<Def>& table();
const Def* find(const std::string& key);

struct Earned {
	unsigned int tick = 0; // world tick
	bool alreadyTrue = false; // found in the records when tracking began
	std::string moniker; // who, if one creature did it
	std::string detail; // a few words more ("Polyglot")
};

// ---- the world's own --------------------------------------------------------
void reset(); // at each world load, before the save is read
bool readLine(const std::string& key, std::istringstream& line);
void save(std::ostream& out);
void afterLoad(); // after the world loads: a world new to achievements credits its records
void setFromCreatures2(bool yes);
void setEdenMap(bool yes); // the world is from Eden.sfc: the places named are its rooms // before the save is read: a world played in Creatures 2, new to Zeetures
void tick(); // each world tick

const Earned* earned(const std::string& key); // nullptr: not yet
int progress(const std::string& key); // toward its target
int earnedCount();
int alreadyTrueCount();
int secretsHidden();
bool tracking(); // a C2 world is loaded
unsigned int since(); // the world tick tracking began

// ---- what happens -----------------------------------------------------------
// it happened: earned now (or one more toward its target)
void note(const std::string& key, const std::string& moniker = "", const std::string& detail = "");
// one of a set (a kind of weather, a medicine, a kit): earned when its
// target of different ones have been seen
void noteItem(const std::string& key, const std::string& item, const std::string& moniker = "");
void noteStory(const std::string& moniker, const storyEntry& e); // historyManager::tell
// a creature ate (a bite of) food (Agent::fireScript, event 12)
void ate(Agent* food, Agent* eater);
// creatures born from struck eggs (Lightning): their genome names, so
// their hatching earns Born Different
void noteStruckEgg(const std::string& genomeName);

// ---- the player's book ------------------------------------------------------
struct BookEntry {
	std::string date; // "14 December 2026"
	std::string world;
};
const std::map<std::string, BookEntry>& book();
int dateOrder(const std::string& date); // "14 December 2026" as 20261214, to sort by; 0 if it is no date
bool bookWritable(); // false while a developer switch is set

// ---- the interface ----------------------------------------------------------
std::string worldName();
// the kit opens at an achievement (a notice clicked); set by the interface
void setKitOpener(void (*open)(const std::string& key));
void openKitAt(const std::string& key);
std::string takeKitRequest(); // the key the kit was last opened at ("" once taken)
// the chime: the interface plays it (set by the interface)
void setChime(void (*chime)());

} // namespace Achievements
