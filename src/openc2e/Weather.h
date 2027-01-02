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
#include <sstream>
#include <string>

class MetaRoom;
class RenderTarget;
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

// the light of a bolt of lightning on everything near it, over the light of the
// day (SkyTint::draw), under the hand and speech bubbles
void drawStrikeLight(RenderTarget* surface, MetaRoom* m, int adjustx, int adjusty);
float strikeLight(float distance); // how much of it that far from the bolt (0 to 1)
float strikeLightBy(float daylight); // and in that much daylight (0 to 1)

// the flash floods, drawn among the objects (World::drawWorld): over
// creatures and the waterwheels, under the scenery drawn in front of them
// from FLOOD_PLANE up (a cave's front rock, a stream bed's earth; owner,
// 2026-11-28: "the overlay ... should rest behind the front rock layer");
// draw() leaves them out when this has drawn them this frame
const unsigned int FLOOD_PLANE = 8001;
void drawFloodLayer(RenderTarget* surface, MetaRoom* m, int adjustx, int adjusty);
// While one of these stands, drawing is for a photo (World::drawWorld): the
// weather as it is at that moment, with rain or snow of its own filling the
// photo's view, no time passing and no sound; the window's own weather is as
// it was once it goes.
struct InPhoto {
	InPhoto();
	~InPhoto();
	InPhoto(const InPhoto&) = delete;
	InPhoto& operator=(const InPhoto&) = delete;
};
// the rainbow, behind every object and creature: drawn after the
// background, before the objects, so only the far painted sky is behind it
// (owner, 2026-12-13: "the rainbows should all be behind scenery, and only
// in front of the distant background")
void drawRainbowBehind(RenderTarget* surface, MetaRoom* m, int adjustx, int adjusty);

// the shimmer of hot air, in a heatwave and over the volcano's lava: whether
// there is any in the view of w x h world pixels at camx, camy, so that the
// world should be drawn off-screen (Engine::drawWorld), and then the copy onto
// the window with the air over the hot ground wavering (the world drawn 1:1
// into `world`, the same view, scaled by zoom)
float shimmerAt(int temp); // how much in a room of that temperature (0 to 1)
bool shimmering(int camx, int camy, int w, int h);
void shimmer(RenderTarget* window, RenderTarget* world, float zoom, int camx, int camy);

// ---- the weather's effects on creatures (WeatherCreatures.cpp; owner,
// 2026-11-27: "build those weather effects on creatures") ----
// how far in the spell is (0 to 1), and the world tick it ends
float mixNow();
// how hard the cold snap's frost is (0-1): ice gathers on the seas with it
float frostNow();
unsigned int spellEnds();
// under the open sky there (rain, hail and snow reach it)
bool openSky(float wx, float wy);
// an egg with snow lying on it: it waits, unharmed, until the thaw, or until
// somebody carries it in (late, 2027-01-02)
bool snowedUnder(Agent* egg);
constexpr float EGG_FROST = 0.4f; // (how much snow has to lie)
// its timer, set back by the ticks since it was last looked at, so that none
// of them count (never past its start)
constexpr unsigned int heldBack(unsigned int counted, unsigned int since) { return counted > since ? counted - since : 0; }
// the wind a windsock there shows (WNDX for 2 9 6): its room's own, from the
// air pressure, unless a storm blows, always eastward, out in the open
int windsockWind(Agent* sock, int roomWind);
int stormOverRoomWind(int roomWind, float storm); // (the sum alone)
// the share of a room under the open sky (0-1)
float roomOpenness(Room* r);
// each world tick: wetting and drying, cold, heat, hail, storms, huddling
void tickCreatures();
// how far in a storm is (a thunderstorm, torrential rain, or a wind storm):
// 0-1, 0 in other weather; and whether a creature is where it would know:
// under the open sky, in an open room, or near enough under it to hear
float stormNow();
float rainingNow(); // and how far in rain is, light or heavy, a storm's too
bool knowsSky(Agent* creature);
// how wet a creature is (0-1), and how it looks for it: 0 dry, 1 damp, 2
// soaked (drawn darker: SkeletalCreature)
float wetness(Agent* creature);
int wetLook(Agent* creature);
// the room's pull toward the weather's warmth or cold (World::tickClimate):
// true and a target and a share of the gap a step, or false
bool inBiodome(float x, float y);
bool keepsItsClimate(Room* r); // (a biodome's: World::tickClimate)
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
// how many world ticks ago rain (or a storm with it) last ended: a very great
// number if none has since the world was opened, or it rains now
unsigned int sinceRain();
// a rainbow stands where one at (x, y) can see it
bool rainbowSeenFrom(float x, float y);
// some of the water shaken off: no wetter than `to` (0-1)
void shakeDry(Agent* creature, float to);
// the creature stands in a rain puddle, not a frozen one (Drying.h)
bool inPuddle(Agent* creature);

void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Weather
