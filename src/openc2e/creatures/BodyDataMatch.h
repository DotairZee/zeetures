#pragma once

// Joints for a breed's picture that came without them (owner, 2026-12-24:
// "make it so if imported into a game, their life stages and ATTs work
// properly"). Many packs lack a body data file or two, and some lack a
// whole age's (the Cat, Fluffy, Melange and Spotted Norns). The game then
// took a male's at the creature's age, or another breed's, whatever its
// pictures were like, and the part hung crooked.
//
// Pictures of the same sizes have the same joints: a breed's ages and sexes
// are mostly recolored copies of one another, or of the game's own. So the
// joints come from the picture most like it in size: of the breed's own at
// any age and of either sex, or, if none is the same size and one of the
// game's breeds is, that. Where the sizes differ a little, the points are
// moved in proportion.

#include "fileformats/attFile.h"

namespace BodyDataMatch {

// null if there is nothing like it
const attFile* joints(char part, int species, bool female, int stage, int slot);

// Joints in place of a picture's own that lie off it; null if its own are
// as good. Some packs drew a part another size and kept the joints: the
// Foxy and Pegasus Norns are the game's own pictures made smaller, with the
// game's joints as they were, so tails and arms floated beside the body;
// the Devil Norns' babies are drawn the size of the grown, with a baby's
// joints, so the legs were up in the body. The first get the joints moved
// in proportion, the second those of the breed's own picture of the same
// size at another age: only where a part's joints lie well off what is
// drawn, and the others much nearer it. Where most of a set's joints are
// wrong, none of them is believed (the Denali Norns' male child).
const attFile* better(char part, int species, bool female, int stage, int slot);

// were the same joints of a left and a right limb moved up or down alike, by
// their author?
bool movedAlike(float one, float other);

// for the tests: how unlike in size two pictures' ten views are (0 the same)
struct Size {
	int width, height;
};
float apart(const Size* a, const Size* b, int views);
// a joint moved in proportion from one view's size to another's
int moved(int point, int from, int to);
// whether joints `other` pixels off a picture should take the place of its
// own, `own` pixels off it
bool worthTaking(float own, float other);
// how far from where its source has it, in pixels, a joint is a slip: well
// beyond the part's other joints (`usual`, their median distance) and
// noticeable at the picture's size. If the usual joint is off too, they were
// all placed by hand (the Shee Norns' bodies), and none is.
float strayAt(float usual, float size);

} // namespace BodyDataMatch
