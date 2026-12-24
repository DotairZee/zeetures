#pragma once

// The hive mind (the Cryolab's phase 6, owner 2026-12-10/11; plan:
// experiment-chamber-plan.md, the "hive" rule word and recipe 3; "joined by
// kissing, as in the show Pluribus"). Our own design.
//
// Creatures of one hive learn as one: each action a member finishes on a
// kind of thing, with what each need it felt did (the mind's MindLesson),
// is learned by every other member as from its own doing at a share
// (CreatureMind::hiveLearn), unseen, tried or not. When one finds that a
// food eases hunger, the others come to expect the same.
//
// - Who is in a hive: a creature for whom a "WHO hive NAME ..." rule holds
//   (RuleText.h; Pheromones::hiveFor), in practice the Hive mind recipe
//   (Experiments.h keeps the hive's name with the recipe).
// - Reach: "world", every member wherever it is; "near", as far as the
//   member's own scent carries (its signature scent, Pheromones::
//   signatureIn): the share falls room by room as its scent does, the
//   level where the other is against the level where it is, and none below
//   a twentieth.
// - Not flooded: each member takes in at most three lessons at once and
//   one more every two seconds after (a lesson beyond that is let go).
// - Joining: a kiss (C2's kiss scripts, activate 1 or 2 on a creature of
//   the other sex: STM# WRIT from scripts 0 0 0 17 and 18) between a
//   member and one in no hive brings that one in, as the rule's "join"
//   allows (its own kind, any kind, or none): it is given the recipe as the
//   member has it (Experiments::joinHive). Two hives do not merge.
// - Safe: a lesson is handed over at once, so nothing waits to be saved; a
//   member frozen in the cryo cabinet, dead, or without a mind is passed by.
//
// Developer aids: OPENC2E_WATCH_HIVE prints each lesson shared and each
// joining; OPENC2E_HIVE_REPORT=TICK[,TICK...] prints, at those world ticks,
// every creature's hive and what it expects of each thing it knows; the
// director's "experiment kiss A B" (Engine.cpp).

#include <string>
#include <vector>

class Agent;
class oldCreature;
struct MindLesson;

namespace Hive {

void reset(); // at each world load
void tick(); // each world tick (the report)

// a creature's mind finished these actions (CreatureAI, after its tick)
void lessons(Agent* creature, oldCreature* c, const std::vector<MindLesson>& lessons);

// `a` kissed `b` (or the other way round): one in no hive may join the
// other's; true if one joined
bool kissed(Agent* a, Agent* b);

// how strongly a member hears another's lessons, 0-1 (`world`: 1)
float reach(Agent* from, const std::string& fromMoniker, Agent* to, bool world);

} // namespace Hive
