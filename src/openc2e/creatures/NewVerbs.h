#pragma once

// "Fly" and "swim" as words (owner, 2026-12-23: "the verb computer should
// have 'fly' and 'swim' as words"), and the option for swimming beside the
// one for flight (Flight.h). C2's word list leaves two of its sixteen verb
// places blank, 14 and 15: these are theirs, so nothing else moves and old
// saves need no change. A word is in use only while its option is on: then
// the verb computer teaches it, and creatures hear, say, and do it
// (HomeostatMind.cpp, addTold). With the option off what they learned is
// kept, unused.

#include <string>
#include <vector>

namespace NewVerbs {

constexpr int FLY = 14, SWIM = 15;
// "message": the game left it blank in Spanish, German, and Italian (late,
// 2027-01-01)
constexpr int MESSAGE = 46;
// "Dance" (owner, 2027-01-01) has a place of its own after the list's last:
// said to them, and by them as they dance (Dancing.h). The verb computer does
// not teach it.
constexpr int DANCE = 82;
constexpr int LAST_VERB = 15; // (the word list's verbs are 0 to 15)

// "Creatures can swim" (Preferences > World; "swimming" in settings.txt, on
// unless 0). Off, deep water is as in Creatures 2: they sink and walk along
// the bottom, on the breath they hold. Those born to the water (their genes
// breathe it, or they have a fish's tail) swim all the same.
bool swimming();
void setSwimming(bool on);

// whether a word of the list is in use now (true for all but these three)
bool inUse(int word);

// the three words filled into a list in that language ("en", "de" ...), where
// it has none; an unknown language's are English (and "message" in
// the languages that lack it)
void fill(std::vector<std::string>& words, const std::string& language);

// the verb computers in the world given the words in use after their
// eighteen, or fewer: at a world's start, when an option changes, and now
// and then (for one just made)
void syncComputers();
void tick();

} // namespace NewVerbs
