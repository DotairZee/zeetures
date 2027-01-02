#pragma once

// The language system (owner, 2026-11-25: "build it all", first as an
// experimental option; 2026-12-12: the only one, openc2e's stock way of
// learning words removed, "Words can be forgotten" kept as an option).
// Drawn from research on how children and groups learn to talk (the
// project's reports/Language acquisition for Zeetures.md; CITATIONS.md):
//
// - Grounding: a name of a thing is taken to mean the kind of thing in view
//   when it is heard (what the listener is looking at, or, from childhood,
//   what the speaker shows), and later hearings confirm or change the guess.
//   Naming what it already looks at teaches most. Unsure, it says "toy?".
// - Talk grows with words known: one word, then two, three, four; the
//   strength words last; each verb joins other words once it has been used
//   alone a few times. It understands a word before it can say it.
// - Who teaches whom: speech aimed at it teaches more than overheard talk;
//   babies learn little from machines and much from the hand and family;
//   adolescents take words from their peers; the old pause for words.
// - Memory: words fade unless heard again after a while; spaced hearings and
//   sleep settle them, and a settled word is kept for life; a forgotten word
//   comes back quickly. Repeating a word over and over teaches little more.
// - A colony's own words: with no word for a thing, a creature may make one
//   up in its own tongue; agreeing on a word, two creatures drop their other
//   words for that thing, so a colony settles on one, and places apart drift
//   into their own; the young keep to the commonest word. The game's word
//   for the thing, once taught, drives a made-up one out.
// - Mistakes: a young creature calls a thing by the word for a similar kind
//   it knows; a word heard for one thing only means just that thing.
// - Growing up out loud: babies babble ("ba-ba"), more when spoken to; the
//   young run words heard together into one ("eatfood") until heard apart.

#include "LanguageMemory.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

class Agent;
class oldCreature;

namespace Language {

// ---- the words for kinds of thing ----
// C2's word for each of its 40 kinds of thing (categories) is the kind + 16
// ("button", 18, for kind 2), save one pair (owner and Caitlin, 2026-12-14):
// "Shee" (55, C2's word for kind 39, a Shee as a creature, of which there
// are none) names the Shee statue on its throne, an ordinary object of the
// kind C2 leaves unnamed and unused (34, whose own word slot, 50, is
// blank). Kind 39 takes that blank word in turn, so the pairing stays one
// to one. Every change between a kind and its word goes through these.
constexpr int SHEE_KIND = 34; // (World::findCategory: the statue, 2 19 8)
constexpr int SHEE_WORD = 55;
constexpr int wordOfKind(int kind) {
	return kind == SHEE_KIND ? SHEE_WORD : kind == 39 ? 16 + SHEE_KIND : 16 + kind;
}
constexpr int kindOfWord(int word) {
	return word == SHEE_WORD ? SHEE_KIND : word == 16 + SHEE_KIND ? 39 : word - 16;
}

// Preferences > Creatures > Language: whether words fade ("language-fading"
// in settings.txt, on unless 0)
bool fading();
void setFading(bool on);

// ---- words made up, and words taught (Caitlin, 2027-01-01) ----
// A name a creature made up gives way to the game's own word for the thing:
// each hearing of that word, from the hand most, makes the made-up name
// fainter; and a creature that knows the word (or nearly) neither makes up a
// name for the thing nor takes one up from others. Names the player taught
// are not made up, and keep their place beside the game's words, as does any
// name for the hand (creatures make up none for it).
//
// Preferences > Creatures > Language: whether creatures make up words
// ("language-own-words" in settings.txt, on unless 0). Off, none are made up
// or passed on, and those there are go unsaid (not forgotten).
bool ownWords();
void setOwnWords(bool on);
void reset(); // at each world load, before the save is read
// whether a creature made this word up (not the player), and the two ways
// that changes: made up, or taught by the hand
bool madeUp(const std::string& word);
void noteMadeUp(const std::string& word);
void noteTaught(const std::string& word);
// whether a word is two of these sounds run together, as made-up words are
// (to tell them apart in worlds saved before it was noted)
bool twoSounds(const std::string& word, const std::set<std::string>& sounds);
// it knows a word of the game's for the kind, or nearly (70% of knowing it)
bool knowsKind(oldCreature* c, int kind);
// a made-up name for a kind, heard from another: not taken up
bool refuses(oldCreature* c, const std::string& word, int kind);

// ---- rules (no world needed; tested in LanguageTest.cpp) ----
// the most words in a phrase, by life stage (0 baby ... 6 senile) and words known
int phraseLimit(int stage, int wordsKnown);
// whether the strength words (very ... extremely) are used yet
bool qualifiersAllowed(int stage, int wordsKnown);
// points of strength (0-255) a word loses a minute, by its stability
float fadePerMinute(float stability);
// a word this settled is kept for life
bool settled(float stability);
// kinds of thing alike enough for the young to confuse (C2's categories): a
// group number, or -1
int likeKind(int kind);
// how much a hearing teaches, before the life stage's rate: the source's
// weight for this listener (see weightFor)
enum Source { FROM_HAND, FROM_CREATURE, FROM_MACHINE, FROM_MACHINE_FAR, FROM_SELF };
// how much fainter (of 255) a hearing of the game's word makes the made-up
// names for its thing (atOnce: heard moments ago; its own voice: nothing)
int fainterBy(Source from, bool atOnce);
struct Weighing {
	Source source = FROM_CREATURE;
	int listenerStage = 4, speakerStage = 4;
	bool directed = false; // spoken to it (named, nearest, or looked at)
	bool kin = false; // the speaker is close kin
};
float weightFor(const Weighing& w);
// a hearing's effect on the guessed meaning: the kind in view (-1 none);
// returns the new guess and sureness
void updateGuess(int& guess, int& sure, int kindInView);

// names for particular things (below): a type's number from its classifier
unsigned int typeKey(int family, int genus, int species);
// how fast a name for a particular thing is learned at a life stage (the
// stage's own pace, the young faster still)
float itemNamePace(int stage);
// whether a kind's word heard for another type of thing broadens to the
// kind at this life stage (not a baby's)
bool broadensAt(int stage);
using ItemNames = std::map<std::string, std::map<unsigned int, int>>;
// the word strengthened as the name of the type by `more`; the word's other
// types and the type's other names fade by `fainter`; past `most` names the
// least familiar other one is forgotten
void strengthenItemName(ItemNames& names, const std::string& word, unsigned int type, int more, int fainter, size_t most);
// the type a word names among them (at least `known` familiar), 0 none
unsigned int itemNameIn(const ItemNames& names, const std::string& word, int known);

// ---- the creature's side ----
struct Hearing {
	Agent* speaker = nullptr;
	Source source = FROM_CREATURE;
	Agent* about = nullptr; // what the speaker shows or looks at
	bool directed = false;
	bool kin = false;
};
// a word heard (hearWord, when on): its strength goes up by what this
// returns, and its memory (guess, stability) is updated
int heard(Agent* listener, oldCreature* c, int word, int amount, const Hearing& h);
// whether it has known the word at some time (a forgotten word comes back
// quickly, and the learning curve does not hold it back: CreatureSpeech.h)
bool knewOnce(oldCreature* c, int word);
// the word's strength after a hearing (hearWord, after the learning curve):
// the most it has reached is kept
void reached(oldCreature* c, int word, int strength);
// it said the word itself: a little stronger, and more settled
void said(oldCreature* c, int word);
// fading and sleep's settling (each mind tick; cheap: once a minute at most)
void tick(Agent* creature, oldCreature* c);
// a dream's settling (Dreams.h): the word dreamed of, if heard since it last
// slept, and half of the rest of those; how many it settled
int settleInSleep(oldCreature* c, int word);
// how many words heard since it last slept are still to settle
int unsettled(oldCreature* c);
// the word's memory, filled in from vocab the first time
::WordMemory& memoryOf(oldCreature* c, int word);
// understands the word (half way to knowing it; off: knows it)
bool understands(oldCreature* c, int word);
// the kind of thing it takes a name of the game's (words 16-55) to mean, -1
// if it does not know; (off: the word's own kind)
int meaningOf(oldCreature* c, int word);
// heard for one thing only, and that is not the thing meant
bool tooNarrow(oldCreature* c, int word, Agent* thing);
// what it calls a kind of thing: a word of the game's, or a name of its
// own (made up now, if it may), and whether unsure or borrowed
struct Naming {
	int word = -1;
	std::string own;
	bool unsure = false, borrowed = false, coined = false;
	unsigned int type = 0; // own is a name for this type of thing (0: for the kind)
};
Naming nameFor(Agent* creature, oldCreature* c, int kind, bool mayCoin);
// two creatures agreed on a name: its other names for the kind fade
void agreed(oldCreature* c, const std::string& word, int kind);
// the young: words heard in order (to run neighbours together)
void heardInOrder(oldCreature* c, const std::vector<int>& words);
// the word run together with its usual neighbour ("eatfood"), and which
// word that is; empty when not
std::string runTogether(oldCreature* c, int word, int& partner);
// ---- names for particular things (owner, 2026-11-27: "model 2") ----
// The game's names are for its 40 kinds of thing (food, fruit, toy); a
// creature can also learn a name for one type of thing within a kind
// ("cheese", "mushroom"): taught by the hand (a word not in the game's list,
// said while it looks at the thing or the hand shows it), heard from other
// creatures, or made up for a type it often speaks of. It still knows the
// thing is of its kind. The young learn these first and fastest; the kind's
// own word, heard for one type, names only that type until heard for
// another, which a baby does not do (Rosch et al. 1976; Markman 1990).
// It calls a thing it looks at by its type's name when it knows one, else
// by the kind's word.
//
// a type of thing: its classifier as one number (family << 24, genus << 16,
// species); 0 for none (creatures, the hand, scenery)
unsigned int typeOf(Agent* a);
// the kind (the game's category) of a type of thing, -1 none
int kindOfType(unsigned int type);
// a name for a type of thing heard or said
void hearItemName(oldCreature* c, const std::string& word, unsigned int type, int amount);
// the type it knows a word to name, 0 none
unsigned int itemNameMeans(oldCreature* c, const std::string& word);
// its name for a type of thing (known), empty if none
std::string itemNameFor(oldCreature* c, unsigned int type);
// how many names for things it knows
int itemNamesKnown(oldCreature* c);
// what it calls a thing, as the Kits show it ("mushroom"), empty if nothing
// of its own (it does not know the kind's word either); itemName: whether
// that is a name for the thing's type
std::string callsThing(oldCreature* c, Agent* thing, bool* itemName = nullptr);

// a baby's babble, by how much it has been spoken to
std::string babble(Agent* creature, oldCreature* c);
// the old: a pause before a word, now and then
bool searchingForWord(oldCreature* c);

} // namespace Language
