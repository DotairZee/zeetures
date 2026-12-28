#pragma once

// Assimilation (the Cryolab's phase 7, owner 2026-12-10/11; plan:
// experiment-chamber-plan.md, recipe 2, and the owner's decisions of
// 2026-12-11). Our own design.
//
// A creature given the Assimilation recipe carries a germ ("WHO carry-germ
// NAME ...", RuleText.h; Pheromones::germFor) that turns others into its
// own breed: the original is the master, and the breed is the master's.
//
// - Catching it: by touch (bodies touching, a chance every five seconds)
//   and by sneezes (a sneeze, SNEZ, in reach), from the master, and from
//   those it has turned (from their first part turned) if the germ "passes
//   all". Any species can catch it: a grendel's germ turns a norn into a
//   grendel's breed. Not caught by a carrier of a germ, by one already
//   turning, by one cured of this germ, or by one whose genes are already
//   the master's breed in every part (a child of two turned through); with
//   "antibodies on", not by one whose antibody to the germ's antigen is
//   already up (as an illness, Disease.h).
// - Turning: one body part each `pace` world ticks (a game day), in the
//   rule's order (tail, arms, legs, body, head): that part is drawn as the
//   master's breed (SkeletalCreature::skeletonInit asks looksOf), kept and
//   saved with the world. While it turns it sneezes (histamine A, when the
//   germ spreads by sneezes), and with "antibodies on" its blood carries
//   the germ's antigen, so its immune organ makes the antibody; once that
//   is up, it has fought the germ off: it stops where it is.
// - Turned (every part): it keeps its name and memories, but its
//   appearance genes are rewritten as the master's breed, so its children
//   are born that breed (bred as any genes are). Its own genes are kept
//   (saved) for a cure.
// - Minds: with "mind serve", from its first changed part the turned
//   serves the master (a rule set of its own: the master's scent, master-
//   MASTER, followed, food brought, the master stood up for), more strongly
//   part by part.
// - The germ lives while the master carries it (the recipe in force): when
//   the recipe ends (its time, the master's death) the turning waits and
//   the minds are their own again; the looks and genes already changed
//   stay. Frozen in the cryo cabinet, a creature neither spreads nor turns.
// - Cured by the Cryolab's undo: undoing a turned creature's Assimilation
//   puts back its own looks and genes (so the young it conceives from then
//   are its own breed) and frees its mind, and it cannot catch that germ
//   again; undoing the master's recipe cures every creature it turned.
// - Safe: a creature dying keeps its record while its body lies (it may be
//   raised: risen() moves it to the new moniker); exported or gone, the
//   record goes (an exported creature takes its genes as they are). Each
//   record keeps the master's breed with it, so the master's death, or its
//   genome gone, changes nothing.
//
// Saved in Experiments' lines (experiment-assim...).
// Developer aids: OPENC2E_WATCH_ASSIMILATION prints each touch and sneeze
// that passes it on; OPENC2E_ASSIMILATION_REPORT=TICK[,TICK...] prints
// every creature's state at those world ticks (with
// OPENC2E_ASSIMILATION_REPORT_TO=MON, its distance from that one); the
// director's "experiment infect WHO FROM", "turn WHO", "cure WHO", "assim
// [WHO]" (Engine.cpp).

#include <iosfwd>
#include <sstream>
#include <string>
#include <vector>

class Agent;
class genomeFile;

namespace Assimilation {

// the germ's antigen (as an illness's, Disease.h): chemical 248 + this, its
// antibody 240 + this. Antigen 6: in a world that has lived a while, its
// antibody was the one no creature had (antibody 7, for one, was at 50-76 in
// most norns of the test world), so the antibodies the germ meets are its own
const int ANTIGEN = 6;
const int IMMUNE_ANTIBODY = 60; // with antibodies on: this much and it is not caught
const int FOUGHT_OFF_ANTIBODY = 90; // ... and this much stops the turning
const unsigned int STEP = 50; // its work is done every 50 world ticks

void reset(); // at each world load (Experiments::reset)
void tick(); // each world tick (Experiments::tick, after the recipes)
// a creature sneezed (SNEZ): those in reach may catch its germ
void sneezed(Agent* sneezer);

// body parts as appearance genes name them
enum Part { HEAD = 0, BODY = 1, LEGS = 2, ARMS = 3, TAIL = 4, NUM_PARTS = 5 };
const char* partName(int part); // "head" ... "tail"

// a breed, part by part, as an appearance gene's species and slot "bytes"
// (BreedSlots.h: the species' has more than 8 bits for a far slot)
struct Breed {
	bool have[NUM_PARTS] = {false, false, false, false, false};
	int speciesByte[NUM_PARTS] = {0, 0, 0, 0, 0}, slotByte[NUM_PARTS] = {0, 0, 0, 0, 0};
};
// the parts drawn as another breed now (part by part, before the genes)
Breed looksOf(Agent* creature);
// what a creature looks like, part by part (its genes, and its parts turned)
Breed drawnBreed(Agent* creature);

// a creature's turning
struct Info {
	std::string master, germ;
	std::vector<int> order; // the parts in the order they turn
	int done = 0; // parts turned
	bool turned = false; // every part, and its genes rewritten
	bool stopped = false; // its antibodies fought the germ off
	bool germAlive = false, serving = false; // (as last seen)
};
bool infoOf(const std::string& moniker, Info* out = nullptr);
bool curedOf(const std::string& moniker, const std::string& germ); // it cannot catch that germ again
// how many a master has turning and turned (living)
void countOf(const std::string& master, int* turning, int* turned);
// for the player: "Being turned into Hebe's breed: 2 of 5 parts (tail,
// arms)"
std::string describe(const std::string& moniker);

// the Cryolab's undo: cured (its own looks and genes back, its mind free,
// not caught again); false and why if it was not turning
bool cure(const std::string& moniker, std::string* what = nullptr);
// the master's recipe undone: every creature it turned cured; how many
int cureAllOf(const std::string& master);
// a body rose as Frankenstein's creature (a new moniker): its record goes
// with it, and those it turned are its own still
void risen(const std::string& moniker, const std::string& was);

// developer aids: `who` catches the germ of `from` (a carrier or one
// turning) now; the next part turned now
bool infect(Agent* who, Agent* from, std::string* why = nullptr);
bool turnNext(const std::string& moniker);

// `by` struck `who`: a germ that spreads by blows ("spread blow") may take
void blow(Agent* who, Agent* by);
// ... and one of the collective did (Collective.h, which asks who may be
// taken): it begins to turn into one of them, by the collective's own germ,
// and at the end is given its genes; false and why if it cannot
bool collectiveBlow(Agent* who, Agent* by, std::string* why = nullptr);

// Genes (pure; tests): each appearance gene's part and breed bytes, in the
// genome's order; every appearance gene of a part the breed has rewritten
// to it; put back as they were (false if the genome no longer matches)
struct GeneBreed {
	int part = 0, speciesByte = 0, slotByte = 0;
};
std::vector<GeneBreed> appearanceOf(const genomeFile& g);
int rewrite(genomeFile& g, const Breed& to);
bool restore(genomeFile& g, const std::vector<GeneBreed>& was);

// saved with Experiments' lines
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Assimilation
