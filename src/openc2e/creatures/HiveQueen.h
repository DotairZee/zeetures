#pragma once

// The Hive-Mind Ettins' way of life, read from their genes (owner,
// 2026-12-23: "see what you can do with making that breed's intended
// mechanics work, which in my mind should largely resemble the hivemind
// feature we already have installed"). Nothing of theirs ships: the breed
// (genome and COB by Cuff Droppin, male sprites by Christian Herwitz,
// packaged by Carolyn Horn; lobes from the Canny Norns by Lis Morris and
// Chris Double) is the player's own to import. What follows is our own
// design, after what their genes, notes, and COB set out to do.
//
// Who: a creature whose genes make a queen's sign (chemical 64), turn it with
// her hunger, desire, and anger into three more (65, 66, 67), and can feel
// the scents those are sent as (61, 62, 63) (genesOf). Of the 5,974 genomes
// at hand, only the breed's own does.
//
// - A hive is one (Hive.h): what one of them learns, the others near it
//   learn, as far as its scent carries, and those near feel a little of its
//   pain. No kiss brings another in: they are born to it.
// - A female is a queen from adolescence: her own body makes the sign.
// - Her needs go out as scents while they are strong: hunger, desire, and
//   anger. Drones (the males) who smell them feel it in their own bodies, by
//   their own genes: her desire stirs theirs, and her anger angers them.
// - Drones keep near their queen (the nearest), bring her food, the more so
//   when she is hungry, and go for whoever hurts her. While she is angry
//   they drive off creatures of other kinds from around her.
// - When what she needed eases, the drones near her are rewarded.
//
// All but the last two are rules in the scent language (RuleText.h), a set
// for each of them. No object is needed: their own, if it is injected, sends
// the same signs at full strength whatever her need, so from it they are
// not felt (fromTheirObject).
//
// How the females look (owner, 2026-12-24: "forest green eyes, rather than the
// red of the female worker ettins", and joints as the workers'). The pack's
// female head is the game's male worker's picture under a female name, with
// the female worker's body data: in one view (looking up) the two sets of
// joints are 7 px apart, and the head came off the neck. Its notes say the
// females are the game's own copied, so theirs is the female worker's head,
// as Zeetures draws it (ettinhead.cpp), with its own joints; and the eyes go
// on after the genes' tint, which would turn any green pink.
//
// Developer aids: OPENC2E_WATCH_QUEEN prints what happens;
// OPENC2E_QUEEN_REPORT=N prints every member each N ticks; OPENC2E_NO_QUEEN
// leaves them ordinary ettins, to compare with.

#include <memory>
#include <string>

class Agent;
class creaturesImage;
class genomeFile;

namespace HiveQueen {

const int QUEEN = 64, NEEDS_FOOD = 65, NEEDS_MATE = 66, ANGRY = 67; // in her body
const int FOOD_SIGN = 61, MATE_SIGN = 62, ANGER_SIGN = 63; // as others smell them
extern const char* const HIVE; // the hive's name (Hive.h)

bool genesOf(const genomeFile& g);
std::string rules(); // one member's rule set

bool member(Agent* creature); // alive, with the genes
bool any(); // (cheap: as last looked)
bool queen(Agent* creature);
// one the drones of this queen should drive off now, or null
Agent* intruder(Agent* drone, Agent* queen);
// a sign sent by the breed's own object, felt by one of them
bool fromTheirObject(Agent* creature, Agent* source, int chem);

// for the player: a name and a line about it, or "" (the Health Kit)
std::string describe(Agent* creature, std::string* name = nullptr);

// whether the ettins in this slot are the breed's pack, by the contents of
// its female head, whatever slot it is in and whenever it was imported
bool isPack(int species, int slot);
// the slot to take a part's picture and body data from: the workers' (a) for
// the pack's female head, or the slot itself
int pictureSlot(char part, int species, bool female, int slot);
// a female worker's head with the queens' green eyes laid over it (as it is
// if the eyes cannot be made, or the player's own picture is another size)
std::shared_ptr<creaturesImage> greenEyed(const std::shared_ptr<creaturesImage>& head);
constexpr unsigned char EYE_GREEN[3] = {34, 139, 34}; // (the ramp's middle: ettinhead.cpp)

void tick(); // each world tick
void reset(); // at each world load

} // namespace HiveQueen
