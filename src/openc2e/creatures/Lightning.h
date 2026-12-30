#pragma once

#include <array>
#include <iosfwd>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include <utility>

class Agent;
class oldCreature;

// Lightning (owner, 2026-11-26: "jolt plus all options!", then twenty-two
// more, powers, and Frankenstein's creatures). C2's storm cloud (2 14 2)
// throws bolts of five segments (2 14 4) and meant a creature touching one
// to feel it (+200 Pain), but tested contact with a variable it never set;
// a script patch (script-patches.txt) makes the jolt work. This watches each
// new bolt segment for what it touches. With "Lightning has strange effects"
// ticked (on unless unticked) a strike may also do something stranger (one of
// thirty-odd effects, minutes to days), now and then give a power (longer,
// saved), and a creature struck just after dying may rise again as
// Frankenstein's creature: immortal and infertile, until it finds a bride
// (two of them mate: both mortal and fertile again) or is struck again
// (then it dies for good). A struck egg's unborn gains mutations, and a
// struck plant fruits. OPENC2E_STRANGE_LIGHTNING=0/1 (developer aid)
// whatever the setting; OPENC2E_WATCH_LIGHTNING prints every strike.
namespace Lightning {

bool strange();
void setStrange(bool on);

// a bolt of Zeetures' own weather (Weather.h) struck this rectangle of
// the world: what it touches is struck, as by C2's storm bolts
void strikeArea(float x0, float y0, float x1, float y1);

void reset(); // at each world load, before the save is read
void tick(); // each world tick

// what other parts of the game ask
enum Look { NONE, SCORCHED, GLOWING, PALLID };
Look lookOf(Agent* creature); // its body's colour (SkeletalCreature::skeletonInit)
// the creatures glowing now, each with how brightly: 1, fading to 0 over
// the glow's last 30 seconds (their light at night: SkyTint.h)
std::vector<std::pair<Agent*, float>> glowing();
float sizeFactor(Agent* creature); // drawn bigger or smaller (1: as usual)
float paceFactor(Agent* creature); // walks faster or slower (1: as usual)
float pitchFactor(Agent* creature); // its voice higher or lower (1: as usual)
bool backwards(Agent* creature); // its words come out reversed
// What lightning's changes cost (owner, 2026-12-13; the rest is in tick):
float fallFactor(Agent* creature); // a fall hurts this much more (a giant)
bool dazed(Agent* creature); // its mind slow to learn and easily lost
bool fearless(Agent* creature); // its mind slow to learn what is dangerous
bool weatherproof(Agent* creature); // its mind not told of cold or heat
bool beastFriend(Agent* creature); // critters' stings and bites do not hurt it
bool featherweight(Agent* creature); // knocked back by a blow, and it hurts more
bool agelessNow(const std::string& moniker); // ageless now: no young
// a backwards talker's words, picked up backwards by a listener, who says
// them backwards too for about an hour
void heardBackwards(oldCreature* listener, int word);
std::vector<int> backwardsWords(Agent* speaker);
bool parrotNow(Agent* creature); // says back what it hears (and it may now)
float learnFactor(oldCreature* listener); // learns words this much faster
float teachFactor(Agent* speaker); // others learn from it this much faster
bool electrophile(Agent* creature); // drawn to machines (HomeostatMind)
bool waterBreather(Agent* creature); // c2Creature::breathesWater
bool foodFinder(Agent* creature); // smells the nearest food (CreatureAI)
bool plantEater(Agent* creature); // eats only plants (Frankenstein's creature)
bool immortal(Agent* creature); // can't die (Frankenstein's creature)
// Frankenstein's creature feels that another of its kind is alive: which way
// the nearest is (false if none, or it is beside it)
bool kindredDirection(Agent* creature, float& dx, float& dy);
bool infertile(const std::string& moniker); // no young (Frankenstein's creature)
// two Frankenstein's creatures mating (Breeding): the spell broken for both
bool brideFound(const std::string& a, const std::string& b);
void slapped(Agent* creature); // Frankenstein's creature, spurned: angry
// the couples on the memorial stone (Bubble: its tablet): their names ("A
// and B") and the world tick they died
std::vector<std::pair<std::string, unsigned int>> couplesOnStone();
// the names of what it has now (Health Kit: nothing at all until struck)
std::vector<std::string> statusOf(Agent* creature);
// a sentence or two on what one of those names does (Health Kit: shown when
// the pointer rests on the name; owner, 2026-11-26), or "" if unknown
std::string describe(const std::string& name);
// a photo to take now (a creature just risen as Frankenstein's creature: the
// Owner's Kit takes it, as on its first day), or none
std::shared_ptr<Agent> takePhotoRequest();
// extra mutations owed to its next child (Breeding: taken at conception)
int takeGermline(const std::string& moniker);

// whether any creature has ever risen as Frankenstein's creature in this
// world (its saved records say so; Experiments.h)
bool someoneRose();

// ---- Choosing (owner, 2026-12-11: the Cryolab gives any of them) ----------

// What lightning can do, each with a key (typed and saved; never shown), a
// name and a line for the player (British spelling). Instant ones happen
// once; timed ones and gifts last a while; RAISE is Frankenstein's creature
// raised from a body.
enum class Kind { INSTANT, TIMED, POWER, RAISE };
struct EffectInfo {
	const char* key;
	const char* name;
	const char* description;
	Kind kind;
	unsigned int naturalTicks; // how long nature gives it (0: instant, or Frankenstein's)
};
const std::vector<EffectInfo>& catalogue();
const EffectInfo* findEffect(const std::string& keyOrName); // (either, any case), or null
// the effects' and gifts' own keys that name nothing in the catalogue (a
// test: on 2026-12-13 three keys were overwritten by descriptions, and
// Charged, Sudden word and Polyglot could not be found)
std::vector<std::string> unknownKeys();

// how much faster (or slower) a change makes a creature's drives rise and
// fall, by drive chemical (3 hunger ...), 1 as usual: the lasting costs of
// lightning's changes, which the Breed Builder shows for a breed's gifts
struct DriveCosts {
	std::array<float, 18> up, down;
	DriveCosts();
	void add(const std::string& key); // an effect's key
};

// How long a chosen effect lasts, in world ticks (ten a second), or one of
// these. A lifetime ends when it dies; forever is kept if it rises from the
// dead, and goes down every generation when passed down (Timer::inherit).
enum : long { NATURE = 0, LIFETIME = -1, FOREVER = -2 };
const long A_FEW_MINUTES = 3000, AN_HOUR = 36000, A_GAME_DAY = 18000, A_SEASON = 72000;
// "minutes", "hour", "day", "season", "lifetime", "forever", "nature", or a
// number of ticks; false if not one of those
bool durationNamed(const std::string& word, long& ticks);
std::string durationName(long ticks); // ("an hour", "for life", ...)

// Applies one (by key or name) to a living creature, or (RAISE) a body: for
// `ticks` (NATURE: as nature would), passed down to its young if `inherit`
// (Experiments::conceived and hatched: every generation after, bred,
// spliced, or remade by the Metamorph). Several gifts may run at once.
// Returns false, and why in *what, if it cannot happen now (not ill, knows no
// words yet ...); else true, and what happened in *what. Writes no life
// story line (the caller says how it came about).
bool apply(std::shared_ptr<Agent> creature, const std::string& key, long ticks = NATURE, bool inherit = false, std::string* what = nullptr);
// Takes an effect in force away (timed effects, gifts, Strange blood, and
// Frankenstein's creature's state: mortal and fertile again). False if it
// has none of it, or it cannot be undone (one that happened once).
bool undo(Agent* creature, const std::string& key, std::string* what = nullptr);
// One strike at nature's odds (a gift one time in 33, else something
// strange one time in 8, else only the jolt), whatever the "strange effects"
// setting and however lately it was struck. Returns the key of what it gave
// ("" for only the jolt) and what happened in *what. Not lethal to
// Frankenstein's creature (nature's second strike is).
std::string bolt(std::shared_ptr<Agent> creature, std::string* what = nullptr);
// A body raised as Frankenstein's creature, whatever nature's odds, the
// other-sex rule, how long it has lain, or old age (while the body is there);
// a young body at its own life stage (the Cryolab: owner, 2026-12-11), an
// older one grown to an adult, as nature's rising grows every one
bool raise(std::shared_ptr<Agent> body, std::string* what = nullptr);

struct InForce {
	std::string key, name;
	long ticksLeft; // or LIFETIME / FOREVER
	bool inherit;
};
std::vector<InForce> inForce(Agent* creature);
std::vector<InForce> inForceOf(const std::string& moniker); // (the same, by moniker: a parent at conception)
// Nature's odds for one strike, rolled but not given: the key of a gift it
// lacks (one time in 33), of something strange (one time in 8), or "" for
// only the jolt (the Cryolab's random zap: shown at once, given at the thaw)
std::string rollBolt(Agent* creature);

// Its effects' and gifts' clocks run at this rate (1 as usual, 0 stopped;
// the Cryolab's frozen creatures about 0.1). Not saved: whoever slows it
// sets it again at load.
void setTimeScale(const std::string& moniker, float factor);
float timeScale(const std::string& moniker);

void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

void danceStep(Agent* a, unsigned int step); // one step of the jig (a dancer's too: Quirks.h)

} // namespace Lightning
