// Creatures drawn in their pigment genes' colours. See Pigment.h.

#include "Pigment.h"

#include "fileformats/ImageUtils.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Pigment {

namespace {
// what the game's own norn, grendel and ettin genomes add up to
const float STOCK[3] = {134, 78, 166};
const int STOCK_BLEED[2][2] = {{143, 159}, {112, 96}}; // male, female: rotation, swap
const float STRENGTH = 0.25f; // (the owner's choice of the four shown, 2026-12-23)
// a genome this near neutral in everything is tinted less, down to none at
// neutral itself (the stock genes are 50 and 31 away)
const float NEAR_COLOUR = 16.0f, NEAR_BLEED = 15.0f;
} // namespace

Amounts amountsOf(const genomeFile& g, bool female) {
	Amounts a;
	float sum[3] = {0, 0, 0};
	int count[3] = {0, 0, 0};
	for (auto& gp : g.genes) {
		const auto& f = gp->header.flags;
		if (f.notexpressed || (f.maleonly && female) || (f.femaleonly && !female))
			continue;
		if (auto* p = dynamic_cast<const creaturePigmentGene*>(gp.get())) {
			if (p->color < 3) // (a mutated gene can name another)
				sum[p->color] += p->amount, count[p->color]++;
		} else if (auto* b = dynamic_cast<const creaturePigmentBleedGene*>(gp.get()))
			a.rotation = (a.rotation + b->rotation) / 2, a.swap = (a.swap + b->swap) / 2;
	}
	for (int i = 0; i < 3; i++)
		if (count[i])
			a.colour[i] = sum[i] / (float)count[i];
	return a;
}

Tint tintOf(const Amounts& a, bool female) {
	float away = 0;
	for (float c : a.colour)
		away = std::max(away, std::fabs(c - 128.0f));
	const float k = STRENGTH * std::min(1.0f, away / NEAR_COLOUR);
	const float bleedAway = (float)std::max(std::abs(a.rotation - 128), std::abs(a.swap - 128));
	const float kb = std::min(1.0f, bleedAway / NEAR_BLEED);
	const int* stock = STOCK_BLEED[female ? 1 : 0];
	Tint t;
	t.r = (int)std::lround(k * (a.colour[0] - STOCK[0]));
	t.g = (int)std::lround(k * (a.colour[1] - STOCK[1]));
	t.b = (int)std::lround(k * (a.colour[2] - STOCK[2]));
	// (which way it turns is the gene's: more and less than the stock turn
	// opposite ways, as the Hive-Mind Ettins' pink females need)
	t.turn = std::clamp((int)std::lround(kb * (float)(a.rotation - stock[0])), -128, 128);
	t.swap = std::min(128, (int)std::lround(kb * (float)std::abs(a.swap - stock[1])));
	return t;
}

Tint tintOf(const genomeFile& g, bool female) {
	return tintOf(amountsOf(g, female), female);
}

Shows showsAs(const Tint& t) {
	// what it does to a fur colour in the middle of the range
	const float fur[3] = {170, 125, 85};
	float c[3] = {fur[0], fur[1], fur[2]};
	ImageUtils::PigmentColour(c[0], c[1], c[2], t.r, t.g, t.b, t.turn, t.swap);
	const float d[3] = {c[0] - fur[0], c[1] - fur[1], c[2] - fur[2]};
	const float mean = (d[0] + d[1] + d[2]) / 3;
	const float h[3] = {d[0] - mean, d[1] - mean, d[2] - mean}; // the hue's part of it
	const float hi = std::max({h[0], h[1], h[2]}), lo = std::min({h[0], h[1], h[2]});
	Shows s;
	s.strength = hi - lo;
	if (s.strength < 10.0f)
		return s;
	// (two colours up together, or one)
	const bool up[3] = {h[0] > 0.5f * hi && h[0] > 0, h[1] > 0.5f * hi && h[1] > 0, h[2] > 0.5f * hi && h[2] > 0};
	s.word = up[0] && up[1] ? "yellower" : up[0] && up[2] ? "pinker" : up[1] && up[2] ? "more blue-green" : up[0] ? "redder" : up[1] ? "greener" : "bluer";
	return s;
}

std::string words(const Tint& t) {
	const Shows s = showsAs(t);
	return s.word.empty() || s.strength >= FAINT ? s.word : "a little " + s.word;
}

} // namespace Pigment
