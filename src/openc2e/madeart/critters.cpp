// Pictures for the crabs that breed (additions/crabs.cos), the steamed crab
// (additions/sauna.cos), and the flytraps that seed (additions/flytraps.cos):
// late's suggestions, 2027-01. All come from the player's own copy of the
// game's crab and flytrap (crab.s16, vnus.s16):
//
//   zcr1, zcr2  a young crab, newly hatched and half grown: the crab's own 16
//               pictures, smaller
//   zcrr        the steamed crab, three sizes (grown, half grown, small): 0-2
//               red, 3-5 gone stale; 6-8 an old crab's empty shell
//   zvf1-zvf3   a flytrap growing, in three sizes: its 28 swaying pictures
//   zvf4        one grown from a seed: every picture of the game's, rooted in
//               a mound of earth (the game's own stands in a pot drawn in the
//               background, and its stem ends at the picture's edge)
//   zvsd        its seed, drawn here: black and shiny, and then withered

#include "CritterArt.h"

#include <algorithm>
#include <cmath>

namespace MadeArt {

namespace {

uint8_t byte(float v) {
	return (uint8_t)std::clamp((int)std::lround(v), 0, 255);
}

float light(const uint8_t* p) {
	return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
}

// the crab's own orange and brown, not the grey and white of its eyes
bool shell(const uint8_t* p) {
	return p[3] && p[0] > p[2] + 12;
}

// a fixed speckle, 0 to 1
float speckle(int x, int y) {
	unsigned n = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
	n = (n ^ (n >> 13)) * 1274126177u;
	return ((n ^ (n >> 16)) & 255) / 255.0f;
}

} // namespace

Rgba smaller(const Rgba& f, int num, int den) {
	if (!f.w || !f.h || num <= 0 || den <= 0)
		return {};
	Rgba o(std::max(1, (f.w * num + den / 2) / den), std::max(1, (f.h * num + den / 2) / den));
	for (int y = 0; y < o.h; y++)
		for (int x = 0; x < o.w; x++) {
			const float x0 = (float)x * f.w / o.w, x1 = (float)(x + 1) * f.w / o.w;
			const float y0 = (float)y * f.h / o.h, y1 = (float)(y + 1) * f.h / o.h;
			float sum[3] = {}, solid = 0, all = 0;
			for (int sy = (int)y0; sy < f.h && sy < y1; sy++)
				for (int sx = (int)x0; sx < f.w && sx < x1; sx++) {
					const float part = (std::min(x1, sx + 1.0f) - std::max(x0, (float)sx)) * (std::min(y1, sy + 1.0f) - std::max(y0, (float)sy));
					const uint8_t* p = f.at(sx, sy);
					all += part;
					if (!p[3])
						continue;
					solid += part;
					for (int c = 0; c < 3; c++)
						sum[c] += p[c] * part;
				}
			if (solid < all * 0.5f || solid <= 0)
				continue;
			uint8_t* q = o.at(x, y);
			for (int c = 0; c < 3; c++)
				q[c] = byte(sum[c] / solid);
			q[3] = 255;
		}
	return o;
}

Rgba cooked(const Rgba& crab) {
	Rgba o = crab;
	for (int y = 0; y < o.h; y++)
		for (int x = 0; x < o.w; x++) {
			uint8_t* p = o.at(x, y);
			if (!shell(p))
				continue;
			const float l = light(p);
			const float shine = std::max(0.0f, l - 120.0f); // the highlights stay light
			p[0] = byte(l * 1.9f + 14);
			p[1] = byte(l * 0.38f + shine * 0.75f);
			p[2] = byte(l * 0.22f + shine * 0.75f);
		}
	return o;
}

Rgba stale(const Rgba& cookedCrab) {
	Rgba o = cookedCrab;
	for (int y = 0; y < o.h; y++)
		for (int x = 0; x < o.w; x++) {
			uint8_t* p = o.at(x, y);
			if (!p[3])
				continue;
			const float l = light(p);
			p[0] = byte(p[0] * 0.35f + l * 0.75f);
			p[1] = byte(p[1] * 0.35f + l * 0.62f);
			p[2] = byte(p[2] * 0.35f + l * 0.38f);
		}
	return o;
}

Rgba emptyShell(const Rgba& crab) {
	Rgba o = crab;
	for (int y = 0; y < o.h; y++)
		for (int x = 0; x < o.w; x++) {
			uint8_t* p = o.at(x, y);
			if (!p[3])
				continue;
			// its eyes are gone: dark hollows
			const bool eye = !shell(p) && light(p) > 40;
			const float l = eye ? 34.0f : light(p) * 1.15f + 34;
			p[0] = byte(l * 1.06f), p[1] = byte(l * 0.98f), p[2] = byte(l * 0.84f);
		}
	return o;
}

Rgba planted(const Rgba& flytrap, const Rgba& leaves) {
	if (flytrap.w != FLYTRAP_W || flytrap.h != FLYTRAP_H || leaves.w != FLYTRAP_W || leaves.h != FLYTRAP_H)
		return {};
	Rgba o(FLYTRAP_W, PLANTED_H);
	std::copy(flytrap.px.begin(), flytrap.px.end(), o.px.begin());
	// the sliver of the pot: blue-gray, where the stem is olive
	for (int y = 80; y < FLYTRAP_H; y++)
		for (int x = 100; x < 112; x++) {
			uint8_t* p = o.at(x, y);
			if (p[3] && p[2] + 4 >= p[0])
				p[0] = p[1] = p[2] = p[3] = 0;
		}
	// (and any speck of its dark edge left on its own)
	std::vector<char> seen(size_t(o.w) * o.h, 0);
	for (int i = 0; i < o.w * o.h; i++) {
		if (seen[i] || !o.px[size_t(i) * 4 + 3])
			continue;
		std::vector<int> piece{i};
		seen[i] = 1;
		for (size_t k = 0; k < piece.size(); k++) {
			const int px = piece[k] % o.w, py = piece[k] / o.w;
			for (int y = std::max(0, py - 1); y <= std::min(o.h - 1, py + 1); y++)
				for (int x = std::max(0, px - 1); x <= std::min(o.w - 1, px + 1); x++)
					if (const int n = y * o.w + x; !seen[n] && o.px[size_t(n) * 4 + 3])
						seen[n] = 1, piece.push_back(n);
		}
		if (piece.size() < 20)
			for (int n : piece)
				std::fill_n(&o.px[size_t(n) * 4], 4, uint8_t(0));
	}
	// two of its own stem's leaves growing out from under the mound, one each
	// way
	auto lay = [&](int x0, int x1, int toX, int toY) {
		for (int y = 69; y < 80; y++)
			for (int x = x0; x < x1; x++)
				if (const uint8_t* s = leaves.at(x, y); s[3]) {
					const int tx = x - x0 + toX, ty = y - 69 + toY;
					if (tx >= 0 && tx < o.w && ty >= 0 && ty < o.h)
						std::copy(s, s + 4, o.at(tx, ty));
				}
	};
	lay(73, 91, PLANTED_X - 39, PLANTED_H - 11);
	lay(95, 109, FLYTRAP_W - 14, PLANTED_H - 11);
	// the mound: lit from the left, as the plant is, speckled, its edge dark
	const float half = 30, high = 14;
	const int foot = PLANTED_H - 1;
	auto inMound = [&](int x, int y) {
		const float dx = (x - PLANTED_X) / half, dy = (foot + 0.5f - y) / high;
		return y <= foot && dx * dx + dy * dy <= 1;
	};
	for (int y = PLANTED_H - 16; y < PLANTED_H; y++)
		for (int x = 0; x < FLYTRAP_W; x++) {
			if (!inMound(x, y))
				continue;
			const bool edge = !inMound(x - 1, y) || !inMound(x + 1, y) || !inMound(x, y - 1);
			const float dx = (x - PLANTED_X) / half, dy = (foot - y) / high;
			float l = 0.5f + 0.5f * dy - 0.32f * dx + (speckle(x, y) - 0.5f) * 0.36f;
			if (edge)
				l *= 0.5f;
			uint8_t* p = o.at(x, y);
			p[0] = byte(106 * l), p[1] = byte(74 * l), p[2] = byte(42 * l), p[3] = 255;
		}
	return o;
}

namespace {

std::vector<Rgba> crabs(int num, int den) {
	std::vector<Rgba> frames = gameSprite("crab");
	for (auto& f : frames)
		f = smaller(f, num, den);
	return frames;
}

const int SIZES[3][2] = {{1, 1}, {7, 10}, {9, 20}}; // grown, half grown, small

std::vector<Rgba> cookedCrabs() {
	const std::vector<Rgba> crab = gameSprite("crab");
	if (crab.empty())
		return {};
	const Rgba red = cooked(crab[0]);
	std::vector<Rgba> frames;
	for (const Rgba& look : {red, stale(red), emptyShell(crab[0])})
		for (auto& s : SIZES)
			frames.push_back(smaller(look, s[0], s[1]));
	return frames;
}

std::vector<Rgba> flytraps(size_t count, int num, int den) {
	const std::vector<Rgba> game = gameSprite("vnus");
	if (game.size() < 47)
		return {};
	std::vector<Rgba> frames;
	for (size_t i = 0; i < std::min(count, game.size()); i++) {
		Rgba f = planted(game[i], game[16]);
		if (!f.w)
			return {};
		frames.push_back(num == den ? f : smaller(f, num, den));
	}
	return frames;
}

// the seed, 10 x 12: a drop, and the same withered
std::vector<Rgba> seeds() {
	std::vector<Rgba> frames;
	for (int withered = 0; withered < 2; withered++) {
		Rgba f(10, 12);
		for (int y = 0; y < f.h; y++)
			for (int x = 0; x < f.w; x++) {
				// round below, drawn up to a point above
				const float t = y / 11.0f, half = withered ? 3.1f : 4.4f;
				const float wide = half * std::sin(3.14159f * std::pow(t * 0.94f + 0.03f, 1.55f));
				const float dx = x - 4.5f;
				if (std::fabs(dx) > wide)
					continue;
				const float shade = 1 - std::hypot(dx + 1.6f, (y - 6.0f) * 0.8f) / 5.0f;
				uint8_t* p = f.at(x, y);
				if (withered) {
					const float l = 62 + 46 * shade + 30 * (speckle(x, y) - 0.5f);
					p[0] = byte(l * 1.05f), p[1] = byte(l * 0.84f), p[2] = byte(l * 0.6f);
				} else {
					const float l = 26 + 40 * std::max(0.0f, shade) + (shade > 0.86f ? 120 : 0);
					p[0] = byte(l * 0.95f), p[1] = byte(l), p[2] = byte(l * 0.82f);
				}
				p[3] = 255;
			}
		frames.push_back(std::move(f));
	}
	return frames;
}

} // namespace

static Register zcr1("zcr1", [] { return crabs(SIZES[2][0], SIZES[2][1]); });
static Register zcr2("zcr2", [] { return crabs(SIZES[1][0], SIZES[1][1]); });
static Register zcrr("zcrr", [] { return cookedCrabs(); });
static Register zvf1("zvf1", [] { return flytraps(28, 3, 10); });
static Register zvf2("zvf2", [] { return flytraps(28, 1, 2); });
static Register zvf3("zvf3", [] { return flytraps(28, 3, 4); });
static Register zvf4("zvf4", [] { return flytraps(47, 1, 1); });
static Register zvsd("zvsd", [] { return seeds(); });

} // namespace MadeArt
