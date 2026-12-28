/*
 *  LookAhead.h
 *  openc2e
 *
 *  Creatures look about ahead of the tick they think on (2026-12-28).
 *
 *  What a creature notices and sees (oldCreature::lookInto) is most of the
 *  work of a busy world, and changes nothing in it: every line of sight,
 *  distance, and way to walk is only read. So the looks of those due to think
 *  on the next tick are made between ticks, side by side on several cores
 *  (Workers.h), a few in each frame while the picture keeps moving; the tick
 *  then only uses them. Each creature sees the world as the last tick left
 *  it, not half way through the next; what has gone since is left out
 *  (oldCreature::useLook).
 *
 *  Developer aids: OPENC2E_NO_LOOK_AHEAD (each looks in its own turn, as
 *  before), OPENC2E_CHECK_LOOK_AHEAD (every look made again on one thread at
 *  the same moment, and compared).
 */

#pragma once

class Agent;

namespace LookAhead {

void some(float ms); // between ticks: for about so long
void finish(); // as a tick begins: the rest
void forget(); // the world is paused: whatever was seen may be moved about

// Has food within its sight been made, moved, or taken since the looks for
// this tick were begun?
bool foodChangedNear(Agent* who);

} // namespace LookAhead
