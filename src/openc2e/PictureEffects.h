#pragma once

// Effects the graphics card makes (owner, 2027-01-01, from a player's idea on
// Discord; File > Preferences > Display): leaves that turn in autumn, light
// playing through the water, and a glow round lava, flames and lamps. They
// need SDL's GPU renderer (Vulkan, Direct3D 12 or Metal): where it cannot
// start, the game is drawn as it always was, and the ticks are greyed out.
//
// This half says what is to be drawn; sdlbackend/Effects.cpp and its shaders
// draw it. Nothing is shipped or saved of the game's art: what the shaders
// need to know of the background is worked out from the player's own.

class Agent;
class MetaRoom;
class Backend;

namespace PictureEffects {

enum Which { LEAVES, WATER, GLOW, COUNT };
bool on(Which w);
void set(Which w, bool on);

// Before the window opens: asks for the renderer that can draw them, unless
// none is wanted or the last try ended the program before it drew anything.
void ask(Backend* b);
// that try's end is known: called once the picture has been drawn a while
void survived();
// the last try failed that way; tryAgain forgets it
bool gaveUp();
void tryAgain();

// Before each frame's world is drawn: what is in view, and how far the
// leaves have turned
void frame(MetaRoom* m, int camx, int camy, int w, int h);
// whether this object's green turns in autumn: a plant or scenery, out in
// the open or in the jungle
bool turns(Agent* a);

// How far the leaves have turned (0-1) and browned, by the calendar: season
// 0 spring to 3 winter, and the days into it (0-4, with fractions).
struct Autumn {
	float turned, browned;
};
Autumn autumnAt(int season, float days);

} // namespace PictureEffects
