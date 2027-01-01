#pragma once

#include <array>

// The light through the day (C2; openc2e addition, owner 2026-11-11). A
// filter over the whole world view, multiplying everything by a colour for
// C2's time of day (rosy at dawn, warm at dusk, dark blue at night), with
// caves and the underground getting half of it. Where the outdoors is comes
// from the painted sky, traced once per background at load. Nothing is
// shipped or saved: it is all made from the player's own background.

class MetaRoom;
class RenderTarget;

namespace SkyTint {

// Draws the light filter for the current time of day over the world drawn
// with its background at (destx, desty) (and again one width to the right
// in a wrapping metaroom).
void draw(RenderTarget* surface, MetaRoom* m, int destx, int desty);

// the colour the outdoors is multiplied by now (1, 1, 1 by day)
std::array<float, 3> currentLight();
// the time of day that light fades from and to (-1 as the world opens), and how far (0-1)
struct Fade {
	int from, to;
	float f;
};
Fade currentFade();

// How far outdoors a rectangle of the metaroom is, 0 (caves, indoors) to 1
// (under the painted sky), averaged from the outdoors map traced from its
// background's sky; -1 while that map is not built yet (it is built the
// first time the background is drawn).
float outdoors(MetaRoom* m, int x0, int y0, int x1, int y1);

// Lights after dark (Preferences > World, for this world; owner
// 2026-12-13: on unless unticked): the light of creatures left glowing by
// lightning and of the objects that give it (glow bugs, braziers, lamps,
// the volcano's jet, teleporters, jellyfish, mushrooms).
bool lightsOn();
void setLightsOn(bool on);

// Whether a point of the world (x, y) is the background's painted sky, as
// traced: 1 sky, 0 not, -1 while the trace is not built yet.
int isSky(MetaRoom* m, int x, int y);

} // namespace SkyTint
