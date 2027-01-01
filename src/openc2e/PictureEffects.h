#pragma once

#include <array>

// Effects the graphics card makes (owner, 2027-01-01, from a player's idea on
// Discord; File > Preferences > Display): leaves that turn in autumn, light
// playing through the water, a glow round lava, flames and lamps, and a
// sharper picture when the world is zoomed in. They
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

enum Which { LEAVES, WATER, GLOW, SHARP, COUNT };
bool on(Which w);
void set(Which w, bool on);

// How often what moves in them (the light in the water) does: 0 every frame,
// else that many times a second, the weather's own choices (Weather.h)
int frameRate();
void setFrameRate(int rate);
// a time in seconds, held still between that many steps a second
float stepped(float seconds, int rate);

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
void frame(MetaRoom* m, int camx, int camy, int w, int h, float zoom);
// whether this object's green turns in autumn: a plant or scenery, out in
// the open or in the jungle
bool turns(Agent* a);

// How far the leaves have turned (0-1) and browned, by the calendar: season
// 0 spring to 3 winter, and the days into it (0-4, with fractions).
struct Autumn {
	float turned, browned;
};
Autumn autumnAt(int season, float days);

// The light in the water at a time of day (0 dawn to 4 night, and how far
// through it, 0-1): low and rosy from the east at dawn, high and white at
// noon, amber from the west in the evening, and the moon's, faint and silver.
struct WaterLight {
	std::array<float, 3> color;
	float ripples, rays, slant, fade; // how strong, how the rays lean (from the east above 0), how fast it fades with depth
	float own; // how much of its color it adds to dark water, which has none to brighten
};
WaterLight waterLightAt(int timeofday, float through);

// What the weather does to it (a Weather::Spell, and how far in it is, 0-1):
// clouds take the rays and dim the ripples, rain patters on the surface, wind
// hurries and breaks them up, fog and snow make them faint and slow, a
// heatwave makes them strong and lazy, and ice (frost, 0-1) all but stills them.
struct WaterWeather {
	float ripples, rays; // how much of the light is left
	float speed, chop; // how fast it moves, and how broken up it is (0-1)
	float patter; // how hard the rain falls on it (0-1)
};
WaterWeather waterWeatherAt(int spell, float mix, float frost = 0);

} // namespace PictureEffects
