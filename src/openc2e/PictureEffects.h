#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Effects the graphics card makes (owner, 2027-01-01, from a player's idea on
// Discord; File > Preferences > Display): leaves that turn in autumn, light
// playing through the water, a glow round lava, flames and lamps, a sharper
// picture when the world is zoomed in, and snow that settles by slope. They
// need SDL's GPU renderer (Vulkan, Direct3D 12 or Metal): where it cannot
// start, the game is drawn as it always was, and the ticks are greyed out.
//
// This half says what is to be drawn; sdlbackend/Effects.cpp and its shaders
// draw it. Nothing is shipped or saved of the game's art: what the shaders
// need to know of the background is worked out from the player's own.

class Agent;
class Image;
class MetaRoom;
class Backend;

namespace PictureEffects {

enum Which { LEAVES, WATER, GLOW, SHARP, SNOW, COUNT };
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
// whether painted leaves turn there, in Creatures 2's own background
bool paintedLeavesTurn(int x, int y);
void listLeafy();
// this was played: a drum loses the snow that lies on it (late, 2027-01-02:
// "if snow could also gather on the drums, but be dispelled by striking it")
void struck(Agent* thing, const std::string& sound);
// how much of its snow has gathered again on a thing after so many ticks of
// snowfall since it was struck, 0-1
float gathered(float snowed); // (developer aid: prints them)
bool turns(Agent* a);
// before an object is drawn, and after (nullptr): says to the backend
// whether its leaves turn and how much snow reaches it
void drawing(Agent* a);

// Snow that settles by slope: on what faces up, ledges, and boughs, and not
// under what overhangs. It wants a map of the background, which says for each
// pixel how deep the snow must be before it lies there, and how bright it is.
// That map is made outside the game from the painting itself, so it is not
// in the repository or the packages (the game's art stays the player's own):
// where there is none (beside the program, zeetures-art/snow/eden.png), this
// effect is not offered, and snow lies as it always has (Weather.cpp).
bool snowMapHere();
// it is on, the card can, and there is a map: the snow on the ground keeps
// step with it (Weather.cpp)
bool snowLies();
// the map's own bytes, from a picture of it: r when (0 at the first flakes,
// 254 at the deepest, 255 never), g how bright, b how far out in the snow
struct SnowMap {
	int w = 0, h = 0;
	std::vector<uint8_t> look; // r and g
	std::vector<uint8_t> open; // b, one for each 8x8 px
	// how far out in the snow a place is, 0-4, the most along its top edge
	int exposed(int x0, int y0, int x1, int y1) const;
};
SnowMap readSnowMap(const Image& picture);
// how much (0-1) of a background is the painting the map was made for
float paintingLikeness(const Image& picture);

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
