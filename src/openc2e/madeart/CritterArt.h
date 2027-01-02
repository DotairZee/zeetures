#pragma once

// The crabs' and the flytraps' other pictures, made from the game's own
// (critters.cpp): the recipes' steps on their own, for the tests.

#include "MadeArt.h"

namespace MadeArt {

// the picture at num/den of its size (at least a pixel): each pixel the mean
// of those it covers, and solid where at least half of them are
Rgba smaller(const Rgba& f, int num, int den);

// a cooked crab: its shell and legs red, its eyes and outline as they were
Rgba cooked(const Rgba& crab);
// one left too long: the red gone dull and brown
Rgba stale(const Rgba& cookedCrab);
// the empty shell an old crab leaves: pale and faded
Rgba emptyShell(const Rgba& crab);

// the flytrap's picture (132 x 100) for one growing in the open: the sliver
// of its greenhouse's pot drawn beside the stem taken out, and the foot of
// the stem in a low mound of earth, 6 px below the picture's old foot.
// leaves: the frame whose stem leaves also grow from under the mound
Rgba planted(const Rgba& flytrap, const Rgba& leaves);
const int FLYTRAP_W = 132, FLYTRAP_H = 100;
const int PLANTED_H = 106; // the height with the mound
const int PLANTED_X = 95; // the middle of the mound (flytraps.cos)

} // namespace MadeArt
