#pragma once

// Zeetures' own weather (owner, 2026-11-27; reports/Weather proposal.md in
// the project folder). A weather spell is chosen for the whole world every
// so often, by the season's odds: clear, light showers, showers,
// thunderstorms (in summer sometimes with hail), torrential rain, fog, a
// cold snap with snow, a heatwave, or a wind storm. It draws all its own
// pictures (owner: "none of the stock weather sprites"): clouds across the
// sky on top of everything, thinner and paler the milder the weather; rain,
// hail and snow falling through open air to the first real surface; fog
// banks; blowing dust and leaves; and lightning, from the storm clouds, with
// Zeetures' strike effects on creatures. On by default; Preferences > World
// turns it off (saved with the world), which brings back Creatures 2's own
// clouds, rain and storms.
//
// Where weather can be is worked out once per background: from the rooms
// (their floors, ceilings, doors and water) and the background picture (a
// bridge's planks along its floor line), with a few outlines traced from
// Eden's background (the volcano's crater, the seas' surfaces, walkways the
// picture test misses), used only on a world with Eden's map.

#include <iosfwd>
#include <memory>
#include <sstream>
#include <string>

class MetaRoom;
class RenderTarget;
class creaturesImage;
class Room;
class Agent;

namespace Weather {

enum Spell {
	CLEAR,
	LIGHT_SHOWERS,
	SHOWERS,
	THUNDERSTORM,
	TORRENTIAL,
	FOG,
	SNOW,
	HEATWAVE,
	WINDSTORM,
	SPELL_COUNT
};

// the new weather in use in this world (Preferences > World; on unless
// turned off; OPENC2E_WEATHER=0 for the old weather)
bool on();
void setOn(bool on);

// how many times a second the rain, hail, snow, dust and clouds move on
// screen (Preferences > Display: 0, every frame drawn; or 30, the default
// since 2026-12-11, 20, 15, 12 or 10, held still between; owner, 2026-12-01).
// Saved per world as weather-frame-rate; OPENC2E_WEATHER_FPS=N overrides it
int frameRate();
void setFrameRate(int rate);

// the spell now, its name ("Thunderstorm"), and whether this one brings
// hail (a summer thunderstorm, now and then)
Spell spell();
const char* spellName(int spell);
bool hail();
// how long the spell has left, in world ticks
unsigned int ticksLeft();
// the player's choice from Preferences: this spell now, for a while
void setSpell(Spell s);

void reset(); // at each world load, before the save is read
void tick(); // each world tick

// draws the weather over the world just drawn (after every object, before
// the hand, speech bubbles and the light of the day), the view's top left
// corner at world (adjustx, adjusty)
void draw(RenderTarget* surface, MetaRoom* m, int adjustx, int adjusty);

// the flash floods, drawn among the objects (World::drawWorld): over
// creatures and the waterwheels, under the scenery drawn in front of them
// from FLOOD_PLANE up (a cave's front rock, a stream bed's earth; owner,
// 2026-11-28: "the overlay ... should rest behind the front rock layer");
// draw() leaves them out when this has drawn them this frame
const unsigned int FLOOD_PLANE = 8001;
void drawFloodLayer(RenderTarget* surface, MetaRoom* m, int adjustx, int adjusty);
// the rainbow, behind every object and creature: drawn after the
// background, before the objects, so only the far painted sky is behind it
// (owner, 2026-12-13: "the rainbows should all be behind scenery, and only
// in front of the distant background")
void drawRainbowBehind(RenderTarget* surface, MetaRoom* m, int adjustx, int adjusty);

// snow's cold cast (owner, 2026-12-16, in place of the snow haze: "1
// combined with some version of 3 ... selective with the cold color"): a
// paler, colder copy of the background faded in over it while it snows,
// as strongly as the view is open air (all of it from half the view open),
// bright warm colours (lamps, lit windows, fires) kept as they are; on the
// background only, so creatures and objects keep their own colours
void drawSnowCast(RenderTarget* surface, MetaRoom* m, creaturesImage& background, int destx, int desty, int adjustx, int adjusty);
// the same cast over the objects drawn after it in that view (scenery laid
// over the background, the waterfalls, plants and machines), so they match
// the background around them: how strong it is now (0 outside the main
// view's drawing, which endSnowCast closes), whether an agent takes it (not
// creatures, speech bubbles or the hand, which keep their own colours), and
// a frame's cold copy (made once, kept)
float snowCastNow();
void endSnowCast();
bool takesSnowCast(Agent* a);
std::shared_ptr<creaturesImage> coldFrame(const std::shared_ptr<creaturesImage>& sprite, unsigned int frame);

// the heatwave's shimmer: whether the world should be drawn off-screen so
// it can be (Engine::drawWorld), and the copy onto the window with the air
// over the open ground wavering (the world drawn 1:1 into `world`, the view's
// top left corner at world camx, camy, scaled by zoom)

bool shimmering();
void shimmer(RenderTarget* window, RenderTarget* world, float zoom, int camx, int camy);

// ---- the weather's effects on creatures (WeatherCreatures.cpp; owner,
// 2026-11-27: "build those weather effects on creatures") ----
// how far in the spell is (0 to 1), and the world tick it ends
float mixNow();
unsigned int spellEnds();
// under the open sky there (rain, hail and snow reach it)
bool openSky(float wx, float wy);
// the share of a room under the open sky (0-1)
float roomOpenness(Room* r);
// each world tick: wetting and drying, cold, heat, hail, storms, huddling
void tickCreatures();
// how wet a creature is (0-1), and how it looks for it: 0 dry, 1 damp, 2
// soaked (drawn darker: SkeletalCreature)
float wetness(Agent* creature);
int wetLook(Agent* creature);
// the room's pull toward the weather's warmth or cold (World::tickClimate):
// true and a target and a share of the gap a step, or false
bool climatePull(Room* r, float& target, float& pull);
// the weather's effect on a creature's walking pace (heat, and walking into
// or with the wind), and on how far it sees (fog)
float paceFactor(Agent* creature, bool east);
float sightFactor(Agent* creature);

// weather stage 2: how deep flash-flood water stands at a world point (0
// where there is none): a dip in the open ground that torrential rain has
// filled, where creatures wade
float floodDepthAt(float x, float y);
// the rain (or hail) falling on the creature now, under the open sky
// (Drying.h: it wets an amphibian through)
bool rainingOn(Agent* creature);
// the creature stands in a rain puddle, not a frozen one (Drying.h)
bool inPuddle(Agent* creature);

void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Weather
