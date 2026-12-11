#pragma once

#include <iosfwd>
#include <sstream>
#include <string>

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
namespace Experiments {

const int SPLICES_TO_UNLOCK = 25;

void reset(); // at each world load, before the save is read
void afterLoad(); // after the world's additions ran (the cabinet and counter are made anew)
void tick(); // each world tick

// NEW: GENE crossed mum's and dad's genomes, run by `by`'s script
void spliced(Agent* by, const std::string& mum, const std::string& dad);
// a body rose as Frankenstein's creature (Lightning)
void risen(const std::string& moniker);

bool unlocked();
int splices();
void setSplices(int n); // (developer aid; may unlock)
void unlock(const std::string& reason); // (developer aid: "test"); at the next tick
// the toolbar's snowflake to be highlighted once (the Cryolab's kit, later)
bool takeHighlightRequest();

void save(std::ostream& out);
bool readLine(const std::string& key, std::istringstream& line);

} // namespace Experiments
