// Volcano Garden (the owner's 1999 COB: pictures Christian Herwitz, scripts
// Jay Dino) in Zeetures: its picture without the hatch painted into it
// (additions/volcano-garden.cos; owner, 2026-12-21).
//
// The garden's backdrop (vsmp.s16, 1766 x 406, at 6484, 1943) has the
// volcano's southwest hatch painted in, standing open: a copy of the game's
// own door (dor2, frame 4). It lies behind the real hatch (2 9 10), so a hatch
// that was shut, as the west airlock's is while the volcano is flooded, still
// looked open. zvgd is the same picture with that copy clear: only the pixels
// that match the game's door where it was painted, so the plants in front of
// it and all the rest of the garden stay as they were drawn. The cavern's own
// background shows there instead.
//
// Read from the player's own copy of the COB's vsmp.s16 (put in their Images
// folder when the COB is added); nothing of the COB ships with Zeetures.

#include "MadeArt.h"

#include <algorithm>
#include <cstdlib>

namespace MadeArt {

namespace {

// where the hatch is painted, in the garden's picture
constexpr int HATCH_X = 72, HATCH_Y = 124;
// how far a painted pixel's colour may be from the door's (the picture was
// saved in fewer colours than the door)
constexpr int NEAR = 16;

static Register zvgd("zvgd", [] {
	std::vector<Rgba> garden = playerSprite("vsmp");
	if (garden.empty())
		return garden;
	garden.resize(1);
	Rgba& im = garden[0];
	const std::vector<Rgba> door = gameSprite("dor2");
	if (door.size() < 5)
		return garden; // (no door to compare with: the garden as it is)
	const Rgba& open = door[4];
	for (int y = 0; y < open.h && y + HATCH_Y < im.h; y++)
		for (int x = 0; x < open.w && x + HATCH_X < im.w; x++) {
			const uint8_t* d = open.at(x, y);
			uint8_t* p = im.at(x + HATCH_X, y + HATCH_Y);
			if (!d[3] || !p[3])
				continue;
			if (std::abs(d[0] - p[0]) <= NEAR && std::abs(d[1] - p[1]) <= NEAR && std::abs(d[2] - p[2]) <= NEAR)
				std::fill(p, p + 4, uint8_t(0));
		}
	return garden;
});

} // namespace

} // namespace MadeArt
