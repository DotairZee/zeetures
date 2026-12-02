/*
 *  Comfort.h
 *  openc2e
 *
 *  C2 under a mind: comfort objects (a player, stream of 2026-11-30: "do
 *  any items take away fear? toys or familiar objects should comfort a
 *  creature"; owner's choice, 2026-12-02: play that calms, learned, built
 *  on a familiarity value per kind).
 *
 *  Familiarity: how well a creature knows a kind of thing, 0-1, from its
 *  mind's own records of that kind (how many times it has used it, how well
 *  that went, and whether it was hurt doing it). It is kept apart from
 *  habituation, which makes the familiar dull: a well-known toy can be both
 *  a little boring and a comfort.
 *
 *  Play that calms: when a frightened creature plays with a toy (category
 *  13) it knows well, the toy eases its fear and stress a little, the more
 *  the better it knows it. Shy and reactive creatures gain most, and the
 *  young most of all. A kind it was hurt while playing with comforts less
 *  (until good play makes it safe again). The ease is felt, as a toy's
 *  other effects are, so the mind learns it as it learns anything a thing
 *  does: a creature that was comforted this way comes to reach for its toy
 *  when afraid. Nothing scripted makes it do so.
 *
 *  The size (owner, 2026-12-02): five times one step of a friend nearby
 *  (Relationships.h: fear and stress each eased by 1 every 5 seconds, all
 *  the time the friend is near), since that first size was lost against
 *  fear's own fading. A toy eases fear only while the creature is
 *  frightened and only as it plays, at most once every 5 seconds: by up to
 *  about 5 for an average grown creature that knows toys well, and at most
 *  12 for any (a shy, reactive baby), about what one of C2's own calming
 *  toys gives. Some of those toys already ease fear by themselves (their
 *  stimuli carry a fear decrease); this comes on top, and grows with
 *  familiarity.
 *
 *  Research: Winnicott (1953), Passman & Weisberg (1975), Harlow &
 *  Zimmermann (1959), Zajonc (1968), Hill (1978); see CITATIONS.md.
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

class Agent;
class oldCreature;
struct StimulusEvent;

namespace Comfort {

// C2's toy category
constexpr int TOY = 13;

// Familiarity with a kind, 0-1, from a creature's own record of it: `tries`
// times it has used it, `good` how much that eased its needs on average
// (the record's expected ease of needs other than fear and stress, by the
// mind's weights: about 0.1 for a toy that eases boredom well, negative for
// one that makes things worse), and `harm` the pain and injury the record
// expects from it (0-1 scale). Rises with good use (half at about five
// good plays), and falls to nothing once using it is expected to hurt.
float familiarity(int tries, float good, float harm);

// How strongly comfort works on a creature of this temperament (Temperament.h
// z-scores): the shy and the reactive most. exp(-0.3 boldness + 0.25
// reactivity), within 0.5-2.
float temperamentFactor(const std::array<float, 7>& z);

// How strongly comfort works at a life stage (0 baby .. 6 senile): the
// young most of all.
float stageWeight(int stage);

// The fear eased by one play (chemical units, 0-255 scale, fractional): 0
// unless the creature is frightened (fear above 32), more the more
// frightened (fully from 96), the more familiar the toy, and by
// temperament and stage.
// Stress is eased by stressShare of it.
float relief(float familiarity, int fear, float temperament, float stage);
constexpr float stressShare = 0.75f;

// Whether comfort objects are on (OPENC2E_NO_COMFORT_OBJECTS=1 turns them
// off, for comparison runs).
bool on();

// A creature felt a stimulus (oldCreature::handleStimulus): from a toy it
// is playing with while frightened, its fear and stress ease by its
// familiarity with toys, and the ease is added to what it felt (so its mind
// learns it).
void felt(Agent* creature, oldCreature* c, StimulusEvent& s);

// A world tick (the developer aid OPENC2E_TEST_COMFORT; nothing otherwise).
void tick();

} // namespace Comfort
