#pragma once

// Amphibians dry out (Caitlin's idea, owner approved 2026-12-15). A
// creature that breathes water (oldCreature::breathesWater: Frog Norns V3
// by Alex, or the lightning's water-breather gift) dries out on land: its
// dryness (0 wet .. 1 dried out) rises from nothing to full over three game
// days (54000 ticks, an hour and a half at normal speed), raising its Suffocation
// (chemical 15, drive 14) with it. Back in the water it is wet again at
// once, and standing in the rain does the same. Smaller water helps partway:
// each drink from a water fountain or pump takes off a quarter, and standing
// in a rain puddle (not a frozen one) takes it all off over half a minute.
// At full dryness it faints; left dry for five minutes it dies ("drying
// out"); carried to water, it is wet again and comes round.
//
// What counts as water: a water room (C2 room type 2), but not the pool
// under the bridge west of the incubator, which no creature can reach (the
// owner, 2026-12-15), and the flash floods while they last (Weather.h). The
// counted water gives off the scent "water" (pheromones.txt), which a drying
// amphibian follows to the pond as the hungry follow food.

class Agent;
class Room;
class oldCreature;

namespace Drying {

// full dryness from wet, out of water: three game days (owner, 2026-12-15;
// at one day, a day's test of Home had 17 of 42 amphibians die of it, and
// at three days none did)
constexpr float DRY_TICKS = 3 * 18000.0f;
constexpr float DRINK_SHARE = 0.25f; // a drink from a fountain or pump
constexpr float PUDDLE_TICKS = 300.0f; // a puddle takes off full dryness in this
constexpr unsigned int DRIED_OUT_DIES = 3000; // ticks dried out before it dies

// a room that counts as water (a water room, not the unreachable bridge pool)
bool countedWater(Room* r);
// counted water a creature can get into: where walking off the end of a dry
// floor ends in it, and the rest of that body of water (not the sealed
// pocket under the cave dock, the bog under its walkway, the bridge pool,
// or the pool under the incubator's boardwalk); what the scent and the trip
// back lead to (worked out again every 500 ticks: scripts open and close
// doors)
bool reachableWater(Room* r);
// the creature is in counted water (its middle or its feet) or in a flood
bool inWater(Agent* creature);
// how it is being wetted now: 0 not at all, 1 in a puddle (partway), 2 in
// water or the rain (all the way at once)
int wetting(Agent* creature);
// The water an amphibian standing on a raised floor at (x, feet) can hop
// down into: reachable water (so it can walk or hop out again) whose surface
// lies within HOP_DROP px straight below, with nothing but open air between
// (the incubator's boardwalk over its pool, a dock over the sea). The floor
// must stand above its room's bottom there: a floor that is its room's
// bottom is a wall between rooms, not planks over water. Gives the surface.
constexpr float HOP_DROP = 80.0f;
bool waterToHopInto(float x, float feet, float& surface);
// the nearest counted water's surface in the creature's own map area (by
// distance, the height counting thrice), for the mind's trip back to the
// water; false if there is none
bool nearestWater(Agent* creature, float& x, float& y);
// a creature stands in the room under its feet (every creature, each tick
// of its own: the ways into the water that count start from rooms walked)
void noteWalked(Agent* creature);
// a creature drank from a water fountain or pump (Agent::fireScript)
void drank(Agent* creature);
// each world tick: the water's scent (every 50 ticks)
void tickWorld();

} // namespace Drying
