#pragma once

#include <iosfwd>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

class Agent;

// The Experimentation Chamber, in the domed lab (owner, 2026-12-10/11;
// plan: experiment-chamber-plan.md in the project folder). Phase 1, the
// unlock: each world counts its two-creature gene-lab splices (the
// splicer's console, 2 2 21, crossing two creatures' genomes; a one-pod copy
// and the Metamorph Device do not count). The 25th splice, or the first
// Frankenstein's creature to rise from a body (Lightning.h), unlocks the
// Cryolab in that world, for good (saved with the world). A world first
// loaded with this has its count seeded from its records (spliced
// creatures, and spliced eggs not yet hatched), and unlocks at once if it
// already met either (owner, 2026-12-11: "if requirements have already been
// met in a world prior to this install, then the Cryolab will automatically
// be activated").
// On unlock: the domed lab's power comes on if off (the generator, 3 10 11,
// through its own script), the cryo cabinet (2 8 210, additions/
// cryo-chamber.cos) is woken (its activate 1: it opens), the view swings to
// it, and a notice says so. Before then the cabinet's splice counter (2 3
// 303) shows the count (its POSE, 0-25), 26 once unlocked.
// Developer aids: OPENC2E_TEST_EXPERIMENT=unlock (at tick 30) or splices:N
// (the count set at load); the director's "experiment" cue (Engine.cpp);
// OPENC2E_WATCH_EXPERIMENT prints each count.
class genomeFile;

namespace Experiments {

const int SPLICES_TO_UNLOCK = 25;

void reset(); // at each world load, before the save is read
void afterLoad(); // after the world's additions ran (the cabinet and counter are made anew)
void tick(); // each world tick

// NEW: GENE crossed mum's and dad's genomes, run by `by`'s script
void spliced(Agent* by, const std::string& mum, const std::string& dad);
// a body rose as Frankenstein's creature (Lightning): its new moniker, and
// the one it had (its recipes kept forever go with it)
void risen(const std::string& moniker, const std::string& was = "");

bool unlocked();
// The Cryolab in worlds that have not earned it (owner, 2026-12-31: "after
// unlocking the Cryolab, make it so it becomes an option in Preferences that
// is default checked on to have it activated (so that new worlds can have
// it)"). Once any world has earned it, that is kept with the player's own
// settings (cryolab-earned), and Preferences > World offers
// "Cryolab active in every world" (cryolab-everywhere, on unless unticked):
// it is then active in every world, without the notice, the view's swing, or
// the achievement, which stay a world's own to earn.
bool earned(); // unlocked in this world's own right
bool everEarned(); // in any world of this player's
bool activeEverywhere();
void setActiveEverywhere(bool on);
// where the cryo cabinet's middle is now (true), or its usual place (false:
// not in the world): the view and the Cryolab's notice go there, wherever
// the cabinet has been put
bool cabinetMiddle(float& x, float& y);
int splices();
void setSplices(int n); // (developer aid; may unlock)
void unlock(const std::string& reason); // (developer aid: "test"); at the next tick
// the toolbar's snowflake to be highlighted once (the Cryolab's kit, later)
bool takeHighlightRequest();

// ---- The cryo cabinet (phase 2) ---------------------------------------------
// The hand drops a creature into the open cabinet (alive: adults, the old
// and the senile, the living young refused and set down outside; a body
// still lying, of any age), then a click on the cabinet shuts its door and
// freezes it: stood in the cabinet facing the viewer, its face still, its
// eyes shut, tinged icy cyan. While frozen its mind stops and its body runs
// on a slow clock (owner, 2026-12-11: ageing, chemistry, organs and
// lightning's clocks at a tenth of their pace, ageing all the way: it grows
// into its next life stage there, and the old can die of old age there, a
// body then that the Cryolab can raise; illness and a pregnancy held);
// other creatures cannot
// see, smell, hear, catch from or mate with it, nor can the hand take it
// out. Changes chosen for it wait in a list and are made when it is let out
// (Demolition Man rules); a body is raised first, once it is out. A quick
// thaw strains its heart (a pain, maybe a faint, an ache that the sauna
// eases); a slow thaw is safe but takes half a minute more. Changes strain
// it too; too much at once knocks it out when it wakes. A long stay leaves
// it longer cyan, and shivering.
enum class Pod { EMPTY, LOADED, CLOSING, FROZEN, THAWING_SLOWLY, THAWING, OPENING };
Pod pod();
const char* podWords(); // ("frozen", "thawing slowly" ...)
// the creature in the cabinet (loaded, frozen, thawing), or null
std::shared_ptr<Agent> podCreature();
unsigned int frozenFor(); // world ticks it has been frozen this time
// a number that is new each time a creature is put in the cabinet (and at
// each world load): the Cryolab's window starts afresh for each stay
unsigned int stayNumber();
extern Agent* g_still; // (the creature held still in the cabinet, or null: frozen())
// held still in the cabinet (from the door shutting until it is let out):
// the systems that walk every creature pass it by
inline bool frozen(const Agent* a) {
	return a && a == g_still;
}
// how cyan it is drawn, 0-1, in tenths (SkeletalCreature::skeletonInit)
float frost(Agent* creature);
bool isCabinet(const Agent* a);
// the cabinet's doorway, in world coordinates, while `a` is in it (put in,
// frozen, thawing, opening), or false: it is drawn only within it
// (SkeletalCreature::render), so no part of a wide or tall creature (a
// giant, a grendel's ears, a tail) shows past the cabinet's sides (owner,
// 2026-12-11: "no part of their body should be visible outside the cabinet")
bool cabinetClip(const Agent* a, float& x0, float& y0, float& x1, float& y1);
// the hand let go of `a` (Agent::beDropped): true if the cabinet took it, or
// refused it and set it down outside
bool handDropped(Agent* a, Agent* by);
// a left click of the hand at world x, y: true if the cabinet took it
bool handClick(float x, float y);
// the hand may not pick this up now (frozen in the cabinet)
bool refusesPickup(Agent* a);
// the creature in the cabinet stays there until it is let out (owner,
// 2026-12-11: "a creature in the cabinet cannot be moved in any way until
// thawed"; the lab lift, beside it, took a frozen norn with it as it went
// by, gathering whatever touched its cabin). Nothing but the cabinet may
// take it (Agent::addCarried): no lift or other vehicle (GPAS, SPAS), no
// creature, nor the hand once its door has shut (put in but not yet frozen,
// the hand may still take it out again). Held, no script moves it either
// (MVTO, MVBY, MVSF, MCRT, MVFT, FLTO, VELO: scriptMayMove), and should
// anything still have moved it, it is put back at the next tick.
bool keepsIn(const Agent* a, const Agent* taker);
// false (and the script's move left undone) for the creature held in the cabinet
bool scriptMayMove(const Agent* a);
// each world tick of a creature held still (SkeletalCreature::tick): its
// slow clock
void stillTick(Agent* creature);
// a short line for the status bar while it lasts (the cabinet's refusals), or ""
std::string statusLine();
// what a click on the frozen cabinet opens (the Cryolab's window); without
// one, the click thaws it slowly
void setKitOpener(void (*open)());

// ---- Changes, made when it is let out ---------------------------------------
// (RECIPE and UNDO_RECIPE: a recipe, Recipes.h, given or taken away;
// CURE: a creature being turned by Assimilation cured, Assimilation.h;
// QUIRK and UNDO_QUIRK: a quirk, Quirks.h, written into its genes or taken out)
enum class ChangeKind { LIGHTNING, ZAP, RAISE, REPAIR, UNDO, RECIPE, UNDO_RECIPE, CURE, QUIRK, UNDO_QUIRK };
struct Change {
	ChangeKind kind = ChangeKind::LIGHTNING;
	std::string key; // a Lightning catalogue key (LIGHTNING, UNDO; ZAP: what it rolled, "" only the jolt), or a recipe's, or a quirk's
	long ticks = 0; // how long (Lightning's durations)
	bool inherit = false; // "Pass down to its young": written into their genes (Heredity.h)
	std::string options; // a recipe's chosen options ("who=kin,strength=faint"; Recipes::readChosen)
	bool recessive = false; // passed down as a recessive gene (two copies), else dominant (one)
};
std::string changeName(const Change& c); // for the player ("Giant", "Random zap: Polyglot", ...)
int changeStrain(const Change& c); // what it adds to the heart's strain
const std::vector<Change>& changes(); // in the order they will be made
// adds one (frozen only); false and why if it cannot be
bool addChange(const Change& c, std::string* why = nullptr);
void removeChange(size_t i);
void setChangeTicks(size_t i, long ticks);
void setChangeInherit(size_t i, bool inherit, bool recessive = false);
int strain(); // the changes' strain on its heart, and the thaw's
const int STRAIN_KNOCKOUT = 60; // knocked out on waking at this or more
const int QUICK_THAW_STRAIN = 20;
// lets it out: quick (the heart strained) or slow (safe, longer); false if
// nothing is frozen
bool thaw(bool quick);
// damaged organs it has (under 90% of their start), for repair
int damagedOrgans(Agent* creature);

// ---- Recipes (phase 4) --------------------------------------------------------
// A recipe (Recipes.h) a creature has: its rules run (Pheromones::
// addRuleSet) while it lasts, for a few minutes to forever (Lightning's
// durations), counted at its clocks' rate (a tenth while frozen). A
// lifetime's end at its death; forever's go with it if it rises from the
// dead (a new moniker), and down every generation when passed down. Saved
// as recipes, not rules: a better recipe betters every creature that has it.
struct RecipeInForce {
	std::string key, name, options;
	long ticksLeft = 0; // or Lightning::LIFETIME / FOREVER
	bool inherit = false;
};
std::vector<RecipeInForce> recipesOf(const std::string& moniker);
std::vector<RecipeInForce> recipesOf(Agent* creature);
// gives one at once (the thaw, a hatching, the director's "give"): it
// replaces the same recipe if it has it; false and why if it cannot
bool giveRecipe(const std::string& moniker, const std::string& key, const std::string& options, long ticks, bool inherit, std::string* why = nullptr);
bool takeRecipe(const std::string& moniker, const std::string& key);
// the recipe and its options for the player: "Predator aura (faint, every creature)"
std::string recipeTitle(const std::string& key, const std::string& options);

// The Hive mind (phase 6; Hive.h): a recipe whose rules name {hive} keeps
// its hive's name with its options ("hive=hive-K3BX", named for the one
// that began it). Given in the Cryolab, it begins a hive of its own (or
// keeps the one it is in); passed down, the young join their parent's;
// a kiss gives it to another (joinHive). hiveOf: the hive its recipe puts
// it in, or "".
std::string hiveOf(const std::string& moniker);
// the rules a recipe gives this creature (its options and hive put in;
// {self} and {kin} left for RuleText::bind), as the Cryolab shows them
std::string recipeRules(const std::string& key, const std::string& options, const std::string& moniker);
// `joiner` joins `member`'s hive: given the recipe as `member` has it (its
// options, its time left, its "pass down"); false and why if it cannot be
bool joinHive(const std::string& joiner, const std::string& member, const std::string& hive, std::string* why = nullptr);

// Imprinting (phase 5; Pheromones' "imprint" rule, RuleText.h): whom each
// creature has imprinted on, by moniker: another creature's moniker, or
// "hand" (the player's). Set at the first sight after the rule began to hold
// (CreatureAI.cpp), saved here (experiment-imprint lines), and cleared when
// the rule set that made it is taken away, so a new one imprints afresh.
std::string imprintOf(const std::string& moniker);
void setImprint(const std::string& moniker, const std::string& on);
void clearImprint(const std::string& moniker);

// ---- Inheritance of what lightning gave ("Pass down to its young") ---------
// a child conceived (MATE, insemination, a lone egg, the gene splicer, the
// Metamorph Device): what its parents carry to pass down is owed to it
void conceived(const std::string& child, const std::string& mum, const std::string& dad, const genomeFile* donor = nullptr); // (donor: a father's genome who has no moniker)
// it hatched (NEW: CREA): given what it was owed
void hatched(std::shared_ptr<Agent> baby, const std::string& genome);
// Passed down as genes (Heredity.h; owner, 2026-12-17, replacing the fixed
// odds of 2026-12-13): two copies, one from each parent, dominant or
// recessive as the Cryolab's player chose. One remade by the Metamorph
// Device keeps what it had. What a creature carries unseen (one copy of a
// recessive gene) does nothing to it, and it passes it on, so a change may
// skip a generation. carriedBy: those, from its genes.
struct CarriedInfo {
	std::string key, name; // (a Lightning key, or "recipe:KEY")
	long ticksLeft = 0; // or Lightning::LIFETIME / FOREVER
};
std::vector<CarriedInfo> carriedBy(const std::string& moniker);
std::vector<CarriedInfo> carriedBy(Agent* creature);
std::string carriedName(const std::string& key, const std::string& options);
// developer aids (the director's "experiment carry" and "experiment odds")
bool giveCarried(const std::string& moniker, const std::string& key, long ticks);
std::string tryOdds(const std::string& mum, const std::string& dad, int n);

void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Experiments
