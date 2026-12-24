#pragma once

// Creatures 1's world beneath Creatures 2's.
// When the player also has Creatures 1 installed, its Albia lies straight
// under C2's map, one continuous scroll: both are 8352 px wide and wrap, so
// C1's map sits at y 2500-3700 of C2's metaroom, under 100 px of earth below
// C2's own map (which ends at 2400). Nothing of either game is
// carried: C1's background, rooms and pictures are read from the player's
// own Creatures 1 folder.
//
// This first part finds that folder and draws C1's background under C2's
// map when the layer is open. The rooms, the join, the way down and the
// objects come next.

#include <filesystem>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

class MetaRoom;
class creaturesImage;

namespace C1Layer {

// where C1's map starts in C2's metaroom, and its height; and where C2's own
// map ends, MAP_FOOT, with GAP px of earth between (owner, 2026-12-08: the
// rock ceiling "just feels a bit too close", so Old Albia went 100 px lower:
// TOP was 2400, right at C2's foot; worlds saved before are moved down once
// as they load)
const unsigned int MAP_FOOT = 2400, TOP = 2500, HEIGHT = 1200, GAP = TOP - MAP_FOOT;
// C1's rooms are numbered from here (the file's room n is FIRST_ROOM + n)
const unsigned int FIRST_ROOM = 1000;

// The places in Old Albia that keep their light at night (lamps, candles,
// torches and fires in its rooms): boxes in C1 coordinates (x, and y from
// the top of C1's map), from additions/c1-rooms.txt's "lit" lines
struct LitBox {
	int left, right, top, bottom;
};
const std::vector<LitBox>& litPlaces();

// The player's Creatures 1 folder: the "Creatures 1" folder beside the
// Creatures 2 folder in use (Steam's and GOG's "Creatures The Albian Years"
// hold both). Empty if there is none, or it lacks what the layer reads
// (Eden.sfc, Images/back.spr, Palettes/palette.dta).
// (developer aid: OPENC2E_C1_DIR names the folder)
std::filesystem::path folder();

// The name it goes by in Preferences (both games call their world Albia)
const char* const NAME = "Old Albia";

// whether this world's layer has been found (the way down opened once):
// only then does Preferences show it. Saved with the world.
bool found();
// whether it is open now (Preferences can close it again): drawn, and
// reached, only while open. Saved with the world; changing it applies at
// once.
bool open();
// (from Preferences, once found: the way down closes, playing its opening
// backwards, or opens, playing it; c1-waydown.txt)
void setOpen(bool o);
// what Preferences shows: open, or as it last asked while the way down
// opens or closes (changing(): Preferences waits for that to finish)
bool wanted();
bool changing();
// the way down's closing has finished (CAOS C1LY 5, the nub's script)
void closedFromScript();

// for the kits' maps (C2Kits.cpp KitMapPicture), open or closed, once found:
// the layer's picture under metaroom m (null if m is not the map it goes
// under, or Creatures 1 is not installed), how far down it reaches, and the
// rock ceiling where the two meet (its world y in ceilingY)
std::shared_ptr<creaturesImage> mapBackground(MetaRoom* m);
unsigned int mapHeight();
std::shared_ptr<creaturesImage> mapCeiling(int& ceilingY);
// for scripts (CAOS C1LY): 0 not here (Creatures 1 not installed, or the
// world is not C2's own map), 1 here but not found yet, 2 found but closed
// (Preferences), 3 open
int state();
// the way down's opening (CAOS C1LY 1, from the root nub's script): found
// and open, without the way-down script made again (the nub's own script
// is building it, step by step); the layer's other scripts (the cable car)
// run
void openFromScript();
// the main view jumps to the way down (CAOS C1LY 4, the root nub's script,
// as it is pressed), no longer following anyone
void lookAtWayDown();

// whether its Grendel mother lays eggs: false for now (owner, 2026-12-04:
// disabled, and its Preferences checkbox hidden; the world's setting is
// still saved for when she comes back). Meant: she shares the egg pile's
// "Grendels the game hatches at a time"
bool grendelMother();
void setGrendelMother(bool on);

// after a world and its save have loaded (edenMap: the world was started
// from C2's own Eden.sfc): when C1 is installed and the layer is open, C1's
// background goes under the map and the map reaches down to it
// (developer aid: OPENC2E_C1_OPEN=1 finds and opens it)
void afterWorldLoad(bool edenMap);

// after the world's additions have run: the way down (additions/
// c1-waydown.txt) as this world's layer is: the root nub only while not
// found, the shaft, hatch, caller, pulley and lift once open, the nub and
// the shaft's empty picture while closed; then the cable car (additions/c1-cablecar.txt), at its west
// station while open; then the stream bed's earth (additions/
// c1-streambed.txt), cut at the rock ceiling while open; then Old Albia's
// incubator (additions/c1-incubator.txt) and objects (additions/
// c1-objects.txt), while open. The layer's objects are
// then put back as the world's save had them. Run again whenever
// Preferences opens or closes the layer.
void afterAdditions();

// the rock ceiling's edge (world y) at world x, while Old Albia is shown
// under the map; -1 when it is not (SkyTint: under the edge is C1's sky)
int ceilingEdge(int x);

void reset(); // at each world load, before the save is read
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace C1Layer
