// zshe: the Shee statue's body (additions/throne-statue.cos; owner and
// Caitlin, 2026-12-14). The statue on its throne in the west cave is painted
// into the game's background; only its eyes and lit hands are objects. The
// body is an object of its own, 2 19 8, that creatures see and go to and
// that the Ecology Kit names, drawn with this picture: one frame, wholly
// clear, the size of the statue from its head to the throne's foot, so
// nothing is drawn over the game's own. Nothing of the game's is in it (no
// Python recipe: there is nothing to draw).

#include "MadeArt.h"

namespace MadeArt {
namespace {

constexpr int WIDTH = 246, HEIGHT = 262; // (x 1140-1386, y 2040-2302 in Eden's map)

std::vector<Rgba> clearBody() {
	return {Rgba(WIDTH, HEIGHT)};
}

static Register zshe("zshe", clearBody);

} // namespace
} // namespace MadeArt
