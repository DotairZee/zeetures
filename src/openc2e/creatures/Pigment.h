#ifndef OPENC2E_PIGMENT_H
#define OPENC2E_PIGMENT_H

// Creatures 2 creatures drawn in the colours of their own pigment genes
// (owner, 2026-12-23: "I want it on--and attached to genes").
//
// A C2 genome has pigment genes (red, green or blue, 128 neutral) and
// pigment bleed genes (how far the colours turn into one another, and red
// and blue change places). They were always inherited, crossed and mutated
// with the rest of the genome, but nothing drew them. The game's own norns,
// grendels and ettins all carry the same amounts, which are not neutral, so
// the tint is measured from those: a creature with the stock genes looks
// just as its pictures do, and what shows is what it inherited that is
// different. A genome left at neutral (some breed packs') gets no tint
// either, and one near it a little.
//
// How it is drawn is our own (ImageUtils::Pigment): the shift is greatest in
// the middle tones and nothing at black and white, so shading, whites and
// highlights stay.

#include <string>

class genomeFile;

namespace Pigment {

struct Tint {
	int r = 0, g = 0, b = 0; // the shift of a middle tone (0-255 scale)
	// the bleed: how far the colours turn into one another, up to 128 (all the
	// way) in either direction (above 0 with more of the gene than the stock,
	// below 0 with less), and how far red and blue change places, 0-128
	int turn = 0, swap = 0;
	bool none() const { return !r && !g && !b && !turn && !swap; }
	bool operator==(const Tint& o) const { return r == o.r && g == o.g && b == o.b && turn == o.turn && swap == o.swap; }
};

// the amounts its genes add up to: each colour the average of its genes that
// are expressed in this sex, the bleed as the genes come, from neutral
struct Amounts {
	float colour[3] = {128, 128, 128};
	int rotation = 128, swap = 128;
};
Amounts amountsOf(const genomeFile& g, bool female);
Tint tintOf(const Amounts& a, bool female);
Tint tintOf(const genomeFile& g, bool female);

// how it shows, for the player ("greener", "a little redder"), or "" when it
// hardly does; the colour word alone, and how strongly (0-255 scale)
std::string words(const Tint& t);
struct Shows {
	std::string word;
	float strength = 0;
};
Shows showsAs(const Tint& t);
const float FAINT = 26.0f; // below this, "a little"

} // namespace Pigment

#endif
