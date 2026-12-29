#pragma once

// The scent-rule language (pheromones.txt; the Cryolab's recipes,
// recipes.txt; later the Breed Builder's Rules tab), read into plain data:
// no world, no agents, no scents in rooms. Pheromones.h runs what it reads.
// Our own design (owner, 2026-11-11 onward; the recipe words 2026-12-11).
//
// A text is lines of:
//   scent NAME [spread S] [fade F] [habituate T]
//   signature [on|off] [spread S] [fade F] [strength X]
//   personalities ... end personalities      (the rules between are the
//                                             grendels' and ettins' own)
//   WHO emit SCENT STRENGTH [when CONDITIONS]
//   object FAMILY GENUS SPECIES emit SCENT STRENGTH
//   WHO smell SCENT chem CHEM AMOUNT [even-own] [when ...]   (AMOUNT < 0 eases it)
//   WHO smell SCENT follow|avoid [for DRIVE] [WEIGHT] [tend [any-kind] [heal]] [defend] [even-own] [when ...]
//   WHO smell SCENT bring CATS [WEIGHT] [drop D] [when ...]
//   WHO smell SCENT serve emitter [follow] [bring-food] [guard] [WEIGHT] [when ...]
//                                             (the creature giving the scent off
//                                             is its master: kept near, brought
//                                             food, and stood up for when hurt)
//   WHO mark harm|help|felt:N,N SCENT STRENGTH TICKS [when ...]
//   WHO feel CHEM AMOUNT [when ...]           (a body rule with no scent)
//   WHO mask SCENT [when ...]                 (gives none of it off, whatever
//                                             rules outside its own set say)
//   WHO seasonal Z [when ...]                 (its seasonal rhythm while it lasts)
//   WHO imprint [first-seen|creature|hand] [WEIGHT] [when ...]
//                                             (bonds, WEIGHT 0-1, to the first
//                                             creature or the hand it sees
//                                             once the rule holds, follows it,
//                                             and is lonely without it)
//   WHO hive NAME [near|world] [join kin|any|none] [WEIGHT] [when ...]
//                                             (a member of the hive NAME: each
//                                             finished action's outcome is
//                                             learned by the other members,
//                                             as from their own doing at a
//                                             share, WEIGHT 0-2 (1); "near":
//                                             falling off room to room as its
//                                             scent does, "world": anywhere;
//                                             "join": whom a kiss with a
//                                             member brings into it: its own
//                                             kind (the default), any kind,
//                                             or none; Hive.h)
//   WHO carry-germ NAME [pace TICKS|minutes|hour|day|season]
//       [spread touch,sneeze,blow] [parts tail,arms,legs,body,head]
//       [antibodies on|off] [passes all|self] [mind serve|free] [when ...]
//                                             (it carries a germ that turns
//                                             others into its own breed, one
//                                             body part each `pace` world
//                                             ticks (a game day), in the
//                                             order of `parts`, then their
//                                             genes; spread by touch and
//                                             sneezes; "antibodies on": their
//                                             immune system can fight it off;
//                                             "passes all": those it turns
//                                             pass it on too (else only it);
//                                             "mind serve": the turned serve
//                                             it, by the scent master-NAME's
//                                             owner gives off; Assimilation.h)
//   WHO shield SHARE [when ...]               (each blow from the same
//                                             creature hurts SHARE (0-1) of
//                                             the one before; Collective.h)
// "tend": on reaching the scent's source, tickle it and bring it food or a
// toy (its own kind's young, senile, ill or poisoned); "any-kind": of every
// kind; "heal": its touch eases pain and may cure illness. With either, the
// hurt (in pain) are tended too.
// "defend": a creature carrying the scent as a mark (a "mark" rule) and in
// sight is gone after and hit.
// SCENT "own-trail" (follow or avoid only): the creature's own signature
// scent, where it has been lately. "even-own": smelled even while it gives
// that scent off itself (a creature is otherwise used to its own odor).
//
// WHO: any[.WAY], norn, grendel[.boney|.bulbous|.grouchy], ettin; or one creature
// by moniker, mon:MONIKER; and in a creature's own rule set (Options::
// ownerWords) self (its owner), others (every creature but its owner), kin
// (others of its owner's kind), strangers (creatures of other kinds); then
// :female or :male; then @STAGE or @STAGE-STAGE.
// CONDITIONS, joined with "and": CHEM>N, CHEM<N, carrying, empty, dead,
// asleep, awake, ill, day, night, wary, hurt (harmed in the last five
// seconds), spring, summer, autumn, winter, others>N, others<N (living
// creatures within 200 px besides itself), content>X, content<X (the
// mind's contentment, 0-1); for smell rules also here>X, here<X.
//
// In a rule set's text, {self} is its owner's moniker and {kin} its kind
// (norn, grendel or ettin): bind() puts them in.

#include <functional>
#include <string>
#include <vector>

namespace RuleText {

struct Condition {
	enum Kind {
		ChemAbove,
		ChemBelow,
		Carrying,
		Dead,
		Asleep,
		Awake,
		HereAbove,
		HereBelow,
		Ill,
		Day,
		Night,
		Wary,
		Amphibious, // breathes water (Drying.h)
		Empty,
		Season, // `level`: 0 spring ... 3 winter
		OthersAbove,
		OthersBelow,
		ContentAbove,
		ContentBelow,
		Hurt
	} kind = ChemAbove;
	int chem = 0, level = 0;
	float strength = 0; // HereAbove/Below, ContentAbove/Below
};

// which creatures (or objects) a rule is for
struct Who {
	bool object = false; // an object by classifier (only for emit)
	int family = 0, genus = 0, species = 0; // object classifier (0 = any)
	// who, against the rule set's owner (Options::ownerWords), or one
	// creature by moniker
	enum Relation { ANYONE, SELF, OTHERS, KIN, STRANGERS, MONIKER } relation = ANYONE;
	std::string moniker; // MONIKER
	int creatureGenus = 0; // 0 any, 1 norn, 2 grendel, 3 ettin
	int way = -1; // any.WAY: those with that way in their genes (Nature.h), the rule as strong as it is in them
	int breed = 0; // grendels: 0 any, 1 Boney, 2 bulbous, 3 Grouchy (the C1 grendels)
	int sex = -1; // -1 either, 0 male, 1 female
	int stageFrom = 0, stageTo = 6;
	std::string extra; // a word taken by Options::extraWho (the Breed Builder's breed), kept for its caller
};

struct Rule {
	int line = 0;
	Who who;
	enum Kind { Emit, Chem, Follow, Avoid, Mark, Feel, Mask, Seasonal, Imprint, Hive, Germ, Shield } kind = Emit;
	std::string scent; // (none for Feel and Seasonal)
	bool ownTrail = false; // the scent is "own-trail": its own signature scent
	float strength = 0; // Emit, Mark: strength; Chem, Feel: amount a step; Follow/Avoid: weight; Seasonal: Z; Imprint: the bond, 0-1; Hive: the share; Shield: what is left of each blow after the last
	int chem = 0; // Chem, Feel
	int drive = -1; // Follow/Avoid: the drive the urge serves, or -1
	std::vector<int> felt; // Mark: the felt chemicals that set it off
	unsigned int ticks = 0; // Mark: how long the mark lasts
	bool tend = false;
	bool anyKind = false; // tend any-kind: every kind's needy, and the hurt
	bool heal = false; // tend ... heal: its touch eases pain, may cure
	bool defend = false; // follow ... defend: the marked one in sight is hit
	// serve emitter: the scent's giver is its master (Follow with serve)
	bool serve = false, serveFollow = false, serveBring = false, serveGuard = false;
	enum ImprintOn { EITHER, CREATURE, HAND } imprintOn = EITHER; // Imprint
	// Hive (phase 6): the hive's name, whether it reaches the whole world
	// (else as far as a member's scent), and whom a kiss brings in
	std::string hive;
	bool hiveWorld = false;
	enum HiveJoin { JOIN_KIN, JOIN_ANY, JOIN_NONE } hiveJoin = JOIN_KIN;
	// Germ (phase 7, "carry-germ"): the germ's name; world ticks between one
	// body part turning and the next; how it spreads; the parts in the order
	// they turn (appearance gene parts: 0 head, 1 body, 2 legs, 3 arms, 4
	// tail); whether antibodies can stop it; whether the turned pass it on;
	// whether their minds serve its carrier
	std::string germ;
	unsigned int germPace = 18000;
	bool germTouch = true, germSneeze = true, germBlow = false, germAntibodies = false, germPassesAll = true, germMind = true;
	std::vector<int> germParts{4, 3, 2, 1, 0};
	std::vector<int> bring;
	float dropAt = 0.5f;
	bool evenOwn = false; // smelled even while it gives the scent off itself
	bool personality = false; // inside "personalities" ... "end personalities"
	std::vector<Condition> when;
};

struct Scent {
	int line = 0;
	std::string name;
	float spread = 0.12f, fade = 0.02f, habituate = 0;
};

struct Signature {
	bool seen = false; // a "signature" line was read
	bool on = true;
	float spread = 0.2f, fade = 0.01f, strength = 1.0f;
};

struct Error {
	int line = 0;
	std::string text, why;
};

struct Parsed {
	std::vector<Scent> scents;
	std::vector<Rule> rules;
	Signature signature;
	std::vector<Error> errors; // (each wrong line is left out)
};

struct Options {
	bool ownerWords = false; // self, others, kin, strangers allowed (a creature's rule set)
	// scents named outside this text (a rule set may use the file's), or none
	std::function<bool(const std::string&)> scentKnown;
	// a WHO word of the caller's own (the Breed Builder: a breed), tried
	// first; true if it took the word (it may fill in `who`)
	std::function<bool(const std::string&, Who&)> extraWho;
};

// extraWho for a breed's own rules: "breed" is one of the breed `key`,
// "others" any creature that is not, each with ":female" and "@STAGE" as
// for the rest (Who::extra: key, or "!" and key)
std::function<bool(const std::string&, Who&)> breedWords(const std::string& key);

Parsed parse(const std::string& text, const Options& options = {});

// {self} and {kin} put in a rule set's text
std::string bind(const std::string& text, const std::string& self, const std::string& kin);
// "norn", "grendel" or "ettin" for a genus (1-3), else "creature"
const char* kinWord(int genus);

int driveIndex(const std::string& name); // "pain" ... "stress", or -1

} // namespace RuleText
