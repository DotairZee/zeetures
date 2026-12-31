#pragma once

// Mends for breed packs whose pictures were made from the game's by resizing
// or copying them (owner, 2026-12-24: "some are still a mess: devil, mice,
// eryx, from hell"). Each fault below is one of those packs' own:
//
// - The Devil Norns' babies and children have the grown-ups' pictures, but
//   joints made smaller for the age, so every limb hung 3 to 6 pixels
//   inside the one before it.
//   Three pictures of one forearm have the gaps between its spines filled
//   in, and one thigh has holes where its spots were black.
// - The Mice Norns' right arms and legs are the left ones' files over again
//   (from the front, both arms pointed the same way), and a few joints are
//   slips: a hip on the belly.
// - The Emerald Norns from Hell stand, facing right, with the pictures of
//   the crouch.
// - The Eryx Grendels have the author's red joint marks left in the
//   pictures, shins that hang under the feet from the front, and a tail tip
//   that floats beside the tail facing left.
//
// The joints come from the picture each part was drawn over, laid on it
// where the two shapes overlap best at one scale for the whole part. (By the
// edges of what is drawn, as BodyDataMatch lines them up, wings and spikes
// put them off.) They are kept in fractions of a pixel: a limb 15 pixels
// long, enlarged for a grown-up, shows the rounding.
//
// All of it is worked out from the player's own files while the game runs.

#include "fileformats/attFile.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

class creaturesImage;

namespace PartMend {

constexpr int VIEWS = 10;

// what is drawn of a picture, a bit for each pixel; a speck apart from the
// rest (a mark, a stray pixel) is not counted
struct Mask {
	static constexpr int WORDS = 5; // (up to 224 pixels wide, with room to slide)
	int w = 0, h = 0, count = 0;
	float cx = 0, cy = 0; // its middle
	std::vector<std::array<uint64_t, WORDS>> rows;
	bool at(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && (rows[y][x / 64] >> (x % 64) & 1); }
};
Mask maskOf(int w, int h, const std::vector<bool>& drawn);
Mask mirrored(const Mask& m);

// one part laid over another: a point (x, y) of theirs is at to(view, x, y)
// of mine
struct Placed {
	float scale = 1; // mine against theirs
	struct View {
		float dx = 0, dy = 0; // (in the pixels of the larger of the two)
		float alike = 0; // how much they overlap, 0 to 1
	};
	std::array<View, VIEWS> views;
	float alike = 0; // (on average)
	std::array<float, 2> to(int view, float x, float y) const;
};
Placed place(const std::array<Mask, VIEWS>& mine, const std::array<Mask, VIEWS>& theirs);
// one view of them, at a scale known
Placed::View placeView(const Mask& mine, const Mask& theirs, float scale);

// whether joints (x, y, x, y...) are another picture's all multiplied by one
// number, rounding apart: that number, or 0. (The Devil Norns' children have
// the grown-up joints at 82%, and their babies at 67%, on pictures left the
// size of the grown-ups'.)
float shrunkBy(const std::vector<float>& own, const std::vector<float>& theirs);

using Exact = std::array<std::array<float, 12>, VIEWS>;

struct Mended {
	std::shared_ptr<creaturesImage> image; // null: its own is fine
	bool joints = false; // whether att and exact are to be used
	bool wholeSet = false; // (its set's joints were all put in their place)
	attFile att;
	Exact exact{}; // (the same, unrounded)
};
// How far to raise the left and the right foot (pixels, down if negative)
// to stand level, their soles being at these heights; no more than a slip of
// rounding is put right. (On a breed 20 pixels high each joint from the hip
// down is rounded, and the "from Hell" norns stood with a foot in the air.)
std::array<int, 2> levelled(int leftSole, int rightSole);
// the lowest row drawn in a picture's view, -1 if none
int lowestDrawn(creaturesImage& img, unsigned int view);

// How far to move a body's neck so that another breed's head sits on it: a
// breed's own head may reach over a neck that is off its body's picture, and
// another's then hung in the air (a Lop Ear child's neck is 7 to 12 pixels out,
// under a head whose joint is deep inside it; a grendel's is near its edge).
// Nothing for a neck on the body, or a head that reaches it.
std::array<int, 2> neckMove(const Mask& body, int x, int y, const Mask& head, int headX, int headY);
// (the same, in one view of the pictures)
std::array<int, 2> neckMove(creaturesImage& body, int x, int y, creaturesImage& head, int headX, int headY, unsigned int view);

// a breed's part, mended where it needs it; nothing for the game's own
const Mended& mend(char part, int species, bool female, int stage, int slot);

} // namespace PartMend
