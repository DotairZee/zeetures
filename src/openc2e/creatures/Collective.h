#pragma once

// The collective: Borg Norns' way of life, read from their genes (owner,
// 2026-12-23: "I want borg norns to function as originally intended when
// brought into Zeetures, but I don't want that to depend on a COB or a
// program"; and "don't have them included by default in the game, just have
// the game ready for any player who imports them"). Nothing of the Borg
// Norns ships: the breed (genetics Matthew Holmes, sprites Kate Skinner,
// body data Timothy Judge; its COBs Bill Murray and Jeff Croops) is the
// player's own to import. What follows is our own design, after what their
// genes, notes and COB set out to do; none of their scripts is used.
//
// Who: a creature whose own genes make both the collective's ID (chemical
// 81) and its nanoprobes (83), with half-lives that let them last
// (genesOf). Of the 1,625 genomes at hand, only the Borg packs' four do. It
// does not matter how the creature came: hatched, imported, bred (a child
// has it only if it inherited all that takes), or assimilated.
//
// - Linked, they are one: one hive (Hive.h) the whole world wide, each
//   learning from all the others' doings. Chemical 199 says they are linked,
//   as their COB had it, so the genes that ask it work.
// - A blow from one of them assimilates (Assimilation.h, germ COLLECTIVE):
//   part by part, minutes a part, the victim becomes one of them, keeping
//   its name and memories; at the end its genes take theirs (GeneGraft), so
//   its young can be born to it. Norns, and grendels and ettins if the
//   player ticks them (Preferences). Not in a vehicle. Never one the Cryolab
//   freed.
// - A blow to one of them teaches them all: the next from that attacker
//   hurts any of them half as much, and so on to nothing (forgotten after a
//   game day without one). One attacker in five is assimilated for it.
// - They mend themselves: poisons and germs' antigens cleared and wounds
//   healed, fast asleep and slowly awake.
// - Now and then one beams to someone not yet of them.
// - The link can be lost: struck by lightning, or, seldom, by itself. Cut
//   off, one is alone, hurt, and lonely until another stands beside it a while, or hits it. After a
//   game day it is its own person, for good unless hit.
//
// Saved with the world ("collective" lines, in Experiments' saving).
// Developer aids: OPENC2E_WATCH_COLLECTIVE prints what happens;
// OPENC2E_COLLECTIVE_REPORT=TICK[,TICK...] prints every member; the
// director's "collective blow WHO BY", "beam WHO TO", "cut WHO", "free WHO".

#include <iosfwd>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

class Agent;
class gene;
class genomeFile;
class oldCreature;
struct StimulusEvent;

namespace Collective {

const int ID = 81, NANOPROBES = 83, LINK_BREAKER = 67, DRONE = 199;
extern const char* const GERM; // the name of its germ (Assimilation.h) and hive

// ---- genes (pure; tests) ------------------------------------------------------

// whether this genome, in this sex, is one of the collective's
bool genesOf(const genomeFile& g, bool female);
// some of them, enough or not
bool someGenesOf(const genomeFile& g);

// the collective's genes put into another genome: an organ of their own
// chemistry (its reactions, emitters, receptors and starting amounts, and
// the stimuli and instincts that use it), half-lives for its chemicals, and
// their pigment genes in place of its own (which stay, switched off)
struct GeneGraft {
	int genes = 0; // how many were added, at the genome's end
	std::vector<std::pair<int, int>> halfLives; // chemical, and what it was
	std::vector<int> pigments; // its own pigment genes switched off (index)
	bool any() const { return genes > 0; }
};
GeneGraft graft(genomeFile& to, const genomeFile& from);
// taken out again; the genes removed (a living body may point at them yet)
std::vector<std::unique_ptr<gene>> ungraft(genomeFile& g, const GeneGraft& was);
std::string write(const GeneGraft& g);
GeneGraft read(const std::string& s);

// ---- the living ---------------------------------------------------------------

enum class Link { NONE, LINKED, CUT, FREE };
Link linkOf(Agent* creature);
bool linked(Agent* creature); // linkOf == LINKED
bool anyLinked();
// Their genes turn their own ID and the link-breaker (67) into Pain and
// Loneliness without end, linked or not; their COB kept relieving it. Here
// none of it builds up in a body with any of their genes (asked by
// oldCreature::addChemical), and being cut off hurts by itself (tick)
bool eases(Agent* creature, unsigned char chem);
// the genes of one of them, to take a graft from (nullptr if none lives)
std::shared_ptr<genomeFile> genomeToGive();

// whether this world has ever had one, or it has a kind the player may tick
bool known();
bool takesKind(int kind); // 0 norns, 1 grendels, 2 ettins
void setTakesKind(int kind, bool on);

// a creature is about to feel a blow from `by`: the share of it that hurts,
// 0-1, less with each blow the collective has had from that attacker (or,
// with the Cryolab's Shield recipe, that the creature itself has had)
float shield(Agent* creature, Agent* by);
// `by` hurt `creature` (oldCreature::handleStimulus)
void blow(Agent* creature, Agent* by);
// lightning struck it: its link is lost
void struck(Agent* creature);
// assimilated through (Assimilation.cpp), and freed by the Cryolab
void joined(const std::string& moniker);
void freed(const std::string& moniker, Agent* creature);

// the light on its body now, 0-1, with its colour (a beam's, a shield's)
float glow(Agent* creature, int rgb[3]);

// for the player: a name and a line about it, or "" (the Health Kit)
std::string describe(Agent* creature, std::string* name = nullptr);

void tick(); // each world tick
void reset(); // at each world load
void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);
void risen(const std::string& moniker, const std::string& was); // (Experiments::risen)
bool director(const std::string& what, Agent* a, Agent* b); // developer aid

} // namespace Collective
