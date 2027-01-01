/*
 *  Reasons.h
 *  openc2e (Zeetures)
 *
 *  "Why sad?": a creature asked why it feels something says what made it
 *  feel so (a playtester's idea; owner, 2027-01-01: "build the 'why
 *  [emotion]?' mechanic!"). C2 only.
 *
 *  Each creature remembers the last thing that raised each of its 17 needs:
 *  who or what, and how much (Cause). A cause fades by half each minute, a
 *  stronger one takes the place of a faded one, and it is forgotten after
 *  five minutes. What is not done to it but only is so (no food about, no
 *  company, a crowd) is looked for when it is asked.
 *
 *  It answers in words it knows, as all its speech is ("grendel hit me",
 *  "no food"), with a thought bubble that pictures the cause, so one without
 *  the words can still answer. Not feeling it, it says "no"; not knowing
 *  why, it says how it feels, and thinks a question mark. Nothing is made
 *  up: a cause is only ever one that was felt, or is so now.
 *
 *  Not saved with the world: causes last minutes.
 *
 *  Developer aid: OPENC2E_WATCH_REASONS prints each cause kept and answer.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#pragma once

#include <string>
#include <vector>

class Agent;
class oldCreature;
struct StimulusEvent;

namespace Reasons {

const int NEEDS = 17;

// what last raised a need
struct Cause {
	std::string who; // a creature's moniker, or "hand", or empty
	int kind = -1; // the category of who or what it was (1: the hand)
	int verb = -1; // what was done (a verb's word: 13 "hit"), -1 nothing to say
	bool noise = false; // it was a noise
	float weight = 0; // how much it raised the need when it did (0-1)
	unsigned int tick = 0; // world ticks (0: none)
};

const unsigned int FORGOTTEN = 3000; // world ticks: 5 minutes
// how much is left of a cause now
float left(const Cause& c, unsigned int now);
// the cause to keep of the one kept and a new one: the new one, unless the
// old still outweighs it; the same cause again adds up
Cause keep(const Cause& kept, const Cause& fresh);

// a stimulus was felt (oldCreature::handleStimulus): what it raised is kept
void felt(Agent* body, oldCreature* c, const StimulusEvent& s);
// something raised a need by another way (a noise: Noise.h)
void note(oldCreature* c, int need, const Cause& cause);

// its answer: words to say (the word list's numbers; the first of `words` to
// keep, when it can say only one, is `key`), and the pictures of its thought
struct Answer {
	bool feels = true; // false: it does not feel that
	bool known = false; // it knows why
	int key = -1;
	std::vector<int> words;
	std::vector<std::string> thought;
};
Answer why(Agent* body, oldCreature* c, int need);

} // namespace Reasons
