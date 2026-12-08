/*
 *  Dreams.h
 *  openc2e
 *
 *  Dreams (owner, 2026-12-07: "build all elements of that"; the design is
 *  the session's sketch of that day). A dream shows only what happened:
 *  a creature keeps a short reel of the day's notable moments, and its
 *  sleep replays them, strongest first, as pictures in a dream bubble.
 *  Replay is also when sleep does its work on them (sleep and memory: Wilson
 *  & McNaughton 1994, replay in sleep; Payne & Kensinger 2010, emotional
 *  memories favored; Walker & van der Helm 2009, sleep takes the sting out
 *  of them).
 *
 *  - The reel: up to 12 moments since it last slept, each with a weight
 *    (strong feelings most, first times next): words heard and learned,
 *    what went well or badly (the mind's outcomes), the hand's tickles and
 *    slaps, other creatures' kindness and blows, a new friend or enemy, a
 *    painful fall, a new place. When full, the weakest gives way.
 *  - A sleep: about a minute of deep sleep first (Z's; growth is kept and
 *    stress clears), then dream windows of four pictures, 4 s each, with
 *    40 s of deep sleep between, until the reel is replayed.
 *  - What a dream does: each picture settles some of the day's words (the
 *    one shown, and half of those left), so a full sleep settles them all,
 *    as before, and a sleep cut short only some; and a good outcome
 *    dreamed of firms up a little what the mind expects from it.
 *  - Nightmares: a creature that falls asleep stressed (over half: chronic)
 *    with a bad moment in its reel dreams the bad moments first, in a dark
 *    bubble: each raises its stress a little and its fear, stress clears no
 *    faster than awake that night, and one may wake it, startled. A tickle
 *    from the hand, kindness from another, or a friend or mate asleep or
 *    awake within reach turns it into an ordinary dream. Each nightmare
 *    takes some of the sting from its moment; one not soothed comes back the
 *    next night, weaker, for three nights at most.
 *
 *  Switch OPENC2E_NO_DREAMS (none of it: words settle on waking, as
 *  before); OPENC2E_WATCH_DREAMS logs moments and dreams;
 *  OPENC2E_TEST_DREAM_SOON=N starts the first window N ticks into a sleep
 *  (60 s: 600); OPENC2E_TEST_NIGHTMARE makes any sleep with a bad moment a
 *  nightmare night, whatever its stress.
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

#pragma once

#include <array>
#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class Agent;
class oldCreature;
struct MindMoment;

namespace Dreams {

enum Kind { WORD = 0,
	GOOD = 1,
	BAD = 2,
	CARE = 3,
	HARM = 4,
	FRIEND = 5,
	ENEMY = 6,
	FALL = 7,
	PLACE = 8 };

struct Moment {
	int kind = WORD;
	std::vector<std::string> items; // the pictures (Thoughts.h: symbols, "cat:N", "who:MONIKER", "hand")
	float weight = 0; // how much it matters, 0-1
	bool bad = false; // a moment for nightmares
	std::string key; // the same moment again is kept once (its weight the higher)
	unsigned int tick = 0; // world tick
	int word = -1; // a word heard (its settling)
	// a lesson (the mind's outcome): its category and action, and the needs'
	// changes, which a dream of it rehearses
	int category = -1, decision = -1;
	std::array<float, 17> change{};
	int nights = 0; // nights it has come back (a bad one not soothed)
};

// a creature's dreams (on oldCreature; saved with the world)
struct State {
	std::vector<Moment> reel;
	// the sleep under way
	bool wasAsleep = false;
	unsigned int asleepAt = 0; // world tick
	unsigned int nextFrame = 0; // world tick of the next picture (0: none due yet)
	int windowLeft = 0; // pictures left in this window
	int frames = 0; // pictures dreamed this sleep
	bool troubled = false; // a nightmare night, not yet soothed
	bool soothed = false; // was troubled, and soothed
	char night = 'n'; // this sleep's nightmares, as lastNightmare
	std::vector<std::string> played; // keys dreamed this sleep
	// the last sleep's dreams, for the Mind Kit: what, and whether
	// nightmares (n: none, s: soothed, w: woke it, y: had them)
	std::vector<std::string> lastDreams;
	char lastNightmare = 'n';
	unsigned int lastSleepTick = 0;
};

bool off();
bool watching();

// what happened to it, for its reel
void note(oldCreature* c, Moment m);
void noteWord(oldCreature* c, int word, bool learned);
void noteHand(oldCreature* c, bool pat);
void noteCreature(oldCreature* c, const std::string& who, bool kind, float amount);
void noteBond(oldCreature* c, const std::string& who, bool isFriend);
void noteFall(oldCreature* c, float hurt);
void notePlace(oldCreature* c);
void noteOutcome(oldCreature* c, const MindMoment& m);

// comfort for a sleeper: a nightmare turns into an ordinary dream
void soothe(oldCreature* c);

// each mind tick (CreatureAI, after the mind)
void tick(Agent* creature, oldCreature* c);

// a nightmare night under way: stress clears at the waking rate (BrainOrgan)
bool troubled(oldCreature* c);

// for the Mind Kit: the reel's moments, and the last sleep's dreams, in words
std::vector<std::string> reelWords(oldCreature* c);
std::vector<std::string> lastWords(oldCreature* c);
std::string itemWord(const std::string& item);

// world saving: one creature's lines, and reading one back
void save(oldCreature* c, std::ostream& out);
void readLine(oldCreature* c, const std::string& line);

} // namespace Dreams
