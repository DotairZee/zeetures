#include "SkyTint.h"
#include "C1Layer.h"
#include "common/devenv.h"

#include "Engine.h"
#include "MetaRoom.h"
#include "World.h"
#include "Profile.h"
#include "Map.h"
#include "Room.h"
#include "Agent.h"
#include "creatures/Lightning.h"
#include "creatures/Starfreckle.h"
#include "creatures/CreatureSpeech.h"
#include "CompoundAgent.h"
#include "SpritePart.h"
#include "common/backend/Backend.h"
#include <cstdio>
#include <cstdlib>
#include "common/creaturesImage.h"
#include "fileformats/ImageUtils.h"

#include <algorithm>
#include <cstdint>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <fmt/core.h>
#include <map>
#include <random>
#include <vector>

namespace SkyTint {

namespace {

// The light through the day (owner, 2026-11-11: a filter over the whole
// view rather than a recoloured sky). Everything in the world view, the
// background, objects and creatures alike, is multiplied by a colour for
// C2's time of day: rosy at dawn, warm at dusk, dark blue at night, none
// in the morning and afternoon. Caves and the underground get half of it:
// how much of the outdoors each spot is comes from the painted sky, traced
// once per background (full down to each column's lowest sky, fading over
// 400 px below to half), kept as a map at 1/8 size and stretched smoothly
// over the background. The hand and speech bubbles stay unfiltered.
struct Sky {
	bool built = false, any = false;
	int W = 0, H = 0; // the background's size
	int mw = 0, mh = 0; // the map's size (cells of 8 px)
	std::vector<float> share; // per cell: how much of the light applies (0.5-1)
	creaturesImage filter; // the colour to multiply by, per cell
	float shown[3] = {-1, -1, -1}; // the colour the filter was made for
	// Lamp-lit rooms keep their light (owner, 2026-11-26: "still dark in the
	// incubator area at night, even though we set it to be lighter"): per
	// cell, how much of a lit room (a light source, LSRC above 0) it is in,
	// feathered; the filter there takes only litShare of the colour. Kept
	// apart from `share`, which also says how much of a room is outdoors
	// (World::tickDaylight). Remade when the set of lit rooms changes.
	std::vector<float> lit;
	long litKey = -1;
	// the sky trace itself, a bit a pixel (isSky: the weather's rainbows
	// show only where the painted sky does)
	std::vector<bool> mask;
	// (C2's own background: 1 while the filter was made with Old Albia
	// open under the map, see makeFilter)
	int underKey = -1;
	// each cell's share as the filter takes it (after lamp light and Old
	// Albia's), which does not change with the colour (2026-12-12,
	// performance: it was worked out again for all ~300,000 cells every
	// tick of a fade at dawn and dusk); remade when what it comes from does
	unsigned int litGen = 0; // bumped whenever lit or share changes
	std::vector<float> eff;
	std::array<long, 6> effKey{};
	// glowing creatures' light (see glow): the filter made afresh (its
	// texture then made again from the picture, without the patches),
	// where the texture is patched now, and what for
	unsigned int filterGen = 0, patchedGen = ~0u;
	std::vector<Rect2i> patched;
	std::vector<std::array<float, 7>> patchedFor; // (each patch's light, as glowKeyOf gives it)
	std::vector<float> glowKey;
};
std::map<std::string, Sky> s_skies;
const int CELL = 8;

// the colour each of C2's times of day multiplies the outdoors by
std::array<float, 3> lightFor(int timeofday) {
	switch (timeofday) {
		case 0: return {1.00f, 0.90f, 0.84f}; // dawn: rosy gold
		case 3: return {1.00f, 0.80f, 0.70f}; // evening: warm, pinker
		case 4: return {0.32f, 0.38f, 0.64f}; // night: dark and blue
		default: return {1.0f, 1.0f, 1.0f}; // morning, afternoon: as painted
	}
}

void build(Sky& sky, creaturesImage& bkgd, bool wraps) {
	sky.built = true;
	if (bkgd.images.empty() || !bkgd.images[0])
		return;
	auto t0 = std::chrono::steady_clock::now();
	Image rgb = ImageUtils::ToRGB24(bkgd.images[0]);
	const int W = rgb.width, H = rgb.height;
	const uint8_t* px = rgb.data.data();
	auto at = [&](int x, int y) { return px + (size_t(y) * W + x) * 3; };
	auto skyColoured = [&](const uint8_t* p) {
		int r = p[0], g = p[1], b = p[2];
		int bright = (r + g + b) / 3;
		// blue skies, and the pink and violet painted dusk: bright, and
		// blue at least as strong as green
		return bright > 90 && b + 20 >= g && b > 70;
	};
	auto cloudy = [&](const uint8_t* p) {
		// white to blue-grey (the clouds' shading), not warm stone
		int r = p[0], g = p[1], b = p[2];
		int mx = std::max({r, g, b}), mn = std::min({r, g, b});
		return mn > 105 && mx - mn < 70 && b + 6 >= r;
	};
	// the painted sea by the boat is green-blue: greener than it is red or
	// blue, which no sky is (the sunset's oranges are redder than green)
	auto notSea = [&](const uint8_t* p) { return !(p[1] > p[0] + 8 && p[1] > p[2] + 6); };
	// the sky: grown from sky-coloured pixels on the top edge through
	// smoothly changing colour; then the clouds touching it
	std::vector<uint8_t> mask(size_t(W) * H, 0);
	std::deque<std::pair<int, int>> q;
	for (int x = 0; x < W; x++)
		if (skyColoured(at(x, 0))) {
			mask[x] = 1;
			q.push_back({x, 0});
		}
	const int tol = 22;
	auto grow = [&](auto accept) {
		while (!q.empty()) {
			auto [x, y] = q.front();
			q.pop_front();
			const uint8_t* a = at(x, y);
			const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
			for (int k = 0; k < 4; k++) {
				int nx = x + dx[k], ny = y + dy[k];
				if (nx < 0 || ny < 0 || nx >= W || ny >= H || mask[size_t(ny) * W + nx])
					continue;
				const uint8_t* b = at(nx, ny);
				if (accept(a, b)) {
					mask[size_t(ny) * W + nx] = 1;
					q.push_back({nx, ny});
				}
			}
		}
	};
	grow([&](const uint8_t* a, const uint8_t* b) {
		return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) < tol && (b[0] + b[1] + b[2]) / 3 > 60 && notSea(b);
	});
	// sky walled in by what stands in front of it (seen through the bell
	// tower's arches): sky-coloured pixels close to the colour of the sky
	// around them, grown on the same way
	{
		// (compared with the sky around it: the mean colour of the sky
		// within about 320 px across and 160 px up and down, on a grid of
		// 32 px blocks. Comparing along the row alone missed the sky seen
		// through the bell tower's arches, where the tower hides the rest
		// of the row; the painted sky also runs from blue in the west to
		// pink in the east)
		const int B = 32, nbx = (W + B - 1) / B, nby = (H + B - 1) / B;
		std::vector<double> bs(size_t(nbx + 1) * (nby + 1) * 4, 0.0);
		auto BI = [&](int bx, int by, int ch) -> double& { return bs[(size_t(by) * (nbx + 1) + bx) * 4 + ch]; };
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++)
				if (mask[size_t(y) * W + x]) {
					const uint8_t* p = at(x, y);
					int bx = x / B + 1, by = y / B + 1;
					BI(bx, by, 0) += p[0];
					BI(bx, by, 1) += p[1];
					BI(bx, by, 2) += p[2];
					BI(bx, by, 3) += 1;
				}
		for (int by = 1; by <= nby; by++)
			for (int bx = 1; bx <= nbx; bx++)
				for (int ch = 0; ch < 4; ch++)
					BI(bx, by, ch) += BI(bx - 1, by, ch) + BI(bx, by - 1, ch) - BI(bx - 1, by - 1, ch);
		for (int y = 0; y < H; y++) {
			int by = y / B;
			int y0 = std::max(0, by - 5), y1 = std::min(nby, by + 6);
			for (int x = 0; x < W; x++) {
				if (mask[size_t(y) * W + x])
					continue;
				const uint8_t* p = at(x, y);
				if (!skyColoured(p))
					continue;
				int bx = x / B;
				int x0 = std::max(0, bx - 10), x1 = std::min(nbx, bx + 11);
				double sum[4];
				for (int ch = 0; ch < 4; ch++)
					sum[ch] = BI(x1, y1, ch) - BI(x0, y1, ch) - BI(x1, y0, ch) + BI(x0, y0, ch);
				if (sum[3] < 200)
					continue;
				int mr = (int)(sum[0] / sum[3]), mg = (int)(sum[1] / sum[3]), mb = (int)(sum[2] / sum[3]);
				if (std::abs(p[0] - mr) + std::abs(p[1] - mg) + std::abs(p[2] - mb) < 48) {
					mask[size_t(y) * W + x] = 1;
					q.push_back({x, y});
				}
			}
		}
		grow([&](const uint8_t* a, const uint8_t* b) {
			return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) < tol && (b[0] + b[1] + b[2]) / 3 > 60 && notSea(b);
		});
	}
	// clouds: whitish pixels reached from the sky
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (mask[size_t(y) * W + x])
				for (int k = 0; k < 4; k++) {
					int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
					if (nx >= 0 && ny >= 0 && nx < W && ny < H && !mask[size_t(ny) * W + nx] && cloudy(at(nx, ny))) {
						mask[size_t(ny) * W + nx] = 1;
						q.push_back({nx, ny});
					}
				}
	grow([&](const uint8_t*, const uint8_t* b) { return cloudy(b); });

	// specks: small islands of the trace apart from the rest (sky-coloured
	// flecks in the dunes, which turned orange at dusk) are dropped; the sky
	// seen through the bell tower's arches comes in pieces of thousands
	{
		std::vector<uint8_t> seen(size_t(W) * H, 0);
		std::vector<size_t> comp;
		size_t dropped = 0;
		for (size_t i = 0; i < seen.size(); i++) {
			if (!mask[i] || seen[i])
				continue;
			comp.clear();
			comp.push_back(i);
			seen[i] = 1;
			for (size_t k = 0; k < comp.size(); k++) {
				int x = int(comp[k] % W), y = int(comp[k] / W);
				const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
				for (int d = 0; d < 4; d++) {
					int nx = x + dx[d], ny = y + dy[d];
					if (nx < 0 || ny < 0 || nx >= W || ny >= H)
						continue;
					size_t j = size_t(ny) * W + nx;
					if (mask[j] && !seen[j]) {
						seen[j] = 1;
						comp.push_back(j);
					}
				}
			}
			if (comp.size() < 300) {
				for (size_t j : comp)
					mask[j] = 0;
				dropped += comp.size();
			}
		}
		fmt::print("* Sky: {} px of specks dropped\n", dropped);
	}

	// the sea's horizon: a long, straight, sharp edge where the traced sky
	// turns to darker water below (within a few rows: the painted horizon
	// is not quite level). Whatever of the trace lies below it there is sea,
	// not sky: the sky's haze carried the trace round the rocks and down
	// into the sea, an arc of sky colour in the water at dusk and night.
	// Cleared, with everything below the horizon within 400 px either side.
	{
		auto edgeAt = [&](int x, int y) { // a sharp drop from sky to darker water between rows y and y + 1
			if (y < 0 || y + 1 >= H || !mask[size_t(y) * W + x] || !mask[size_t(y + 1) * W + x])
				return false;
			const uint8_t *a = at(x, y), *b = at(x, y + 1);
			int d = std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]);
			return d > 60 && (a[0] + a[1] + a[2]) - (b[0] + b[1] + b[2]) > 60;
		};
		std::vector<int> edgeRow(W);
		for (int y = 0; y + 1 < H; y++) {
			int run = 0;
			for (int x = 0; x <= W; x++) {
				int er = -1;
				if (x < W)
					for (int k = y; k <= y + 4 && er < 0; k++)
						if (edgeAt(x, k))
							er = k;
				if (er >= 0) {
					edgeRow[x] = er;
					run++;
					continue;
				}
				if (run >= 200) {
					int x0 = x - run, x1 = x - 1;
					int lo = std::max(0, x0 - 400), hi = std::min(W - 1, x1 + 400);
					size_t cleared = 0;
					for (int k = lo; k <= hi; k++) {
						int from = (k >= x0 && k <= x1) ? edgeRow[k] + 1 : y + 5;
						for (int yy = from; yy < H; yy++)
							if (mask[size_t(yy) * W + k]) {
								mask[size_t(yy) * W + k] = 0;
								cleared++;
							}
					}
					fmt::print("* Sky: sea horizon at y {}-{} from x {} to {}; {} px below it are sea\n", y, y + 4, x0, x1, cleared);
				}
				run = 0;
			}
		}
	}

	// the sky's extent
	size_t count = 0;
	for (uint8_t v : mask)
		count += v;
	sky.mask.assign(mask.size(), false);
	for (size_t i = 0; i < mask.size(); i++)
		sky.mask[i] = mask[i] != 0;
	if (count < 1000)
		return;
	sky.any = true;

	// How far down the outdoors reaches in each column: the lowest sky pixel
	// there, widened (the most within 250 px either side, so the ground under
	// a tree's canopy counts as outdoors) and smoothed, so
	// the grade's edge has no steps. Columns with no sky near them: none.
	std::vector<float> bottom(W, -1.0f);
	for (int x = 0; x < W; x++)
		for (int y = H - 1; y >= 0; y--)
			if (mask[size_t(y) * W + x]) {
				bottom[x] = (float)y;
				break;
			}
	{
		// (in a world that wraps, across the seam too: stopping at the
		// picture's edges left a hard edge in the light there, by the
		// volcano)
		auto col = [&](int k) { return wraps ? ((k % W) + W) % W : std::clamp(k, 0, W - 1); };
		std::vector<float> wide(W, -1.0f), smooth(W, -1.0f);
		for (int x = 0; x < W; x++)
			for (int k = x - 250; k <= x + 250; k++)
				if (wraps || (k >= 0 && k < W))
					wide[x] = std::max(wide[x], bottom[col(k)]);
		for (int x = 0; x < W; x++) {
			float sum = 0;
			int n = 0;
			for (int k = x - 60; k <= x + 60; k++)
				if ((wraps || (k >= 0 && k < W)) && wide[col(k)] >= 0) {
					sum += wide[col(k)];
					n++;
				}
			smooth[x] = n ? sum / n : -1.0f;
		}
		bottom = smooth;
	}
	const float fade = 400.0f; // the outdoors fades to the caves' share over this far below the sky
	const float caves = 0.5f; // the share of the light in caves and underground
	sky.W = W;
	sky.H = H;
	sky.mw = (W + CELL - 1) / CELL;
	sky.mh = (H + CELL - 1) / CELL;
	sky.share.assign(size_t(sky.mw) * sky.mh, caves);
	sky.litGen++;
	for (int cy = 0; cy < sky.mh; cy++)
		for (int cx = 0; cx < sky.mw; cx++) {
			int x = std::min(W - 1, cx * CELL + CELL / 2), y = cy * CELL + CELL / 2;
			float out = 0.0f;
			if (bottom[x] >= 0)
				out = y <= bottom[x] ? 1.0f : std::max(0.0f, 1.0f - (y - bottom[x]) / fade);
			sky.share[size_t(cy) * sky.mw + cx] = caves + (1.0f - caves) * out;
		}
	// developer aid: OPENC2E_SKY_DUMP=<prefix> writes the sky trace as
	// <prefix>mask.pgm and the outdoors map as <prefix>share.pgm
	if (const char* dump = devenv("OPENC2E_SKY_DUMP")) {
		if (FILE* f = std::fopen(fmt::format("{}mask.pgm", dump).c_str(), "wb")) {
			std::fprintf(f, "P5 %d %d 255\n", W, H);
			for (uint8_t v : mask) {
				uint8_t c = v ? 255 : 0;
				std::fwrite(&c, 1, 1, f);
			}
			std::fclose(f);
		}
		if (FILE* f = std::fopen(fmt::format("{}share.pgm", dump).c_str(), "wb")) {
			std::fprintf(f, "P5 %d %d 255\n", sky.mw, sky.mh);
			for (float v : sky.share) {
				uint8_t c = (uint8_t)std::lround(v * 255);
				std::fwrite(&c, 1, 1, f);
			}
			std::fclose(f);
		}
	}
	auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
	fmt::print("* Light: {} px of sky in {}, outdoors map {}x{} ({} ms)\n", count, bkgd.getName(), sky.mw, sky.mh, ms);
}

const float litShare = 0.2f;

static void feather(const Sky& sky, std::vector<float>& lit);

// which cells are in lamp-lit rooms (see Sky::lit); false if unchanged
bool updateLit(Sky& sky, MetaRoom* m) {
	static const bool off = devenv("OPENC2E_NO_LAMP_LIGHT") != nullptr; // developer aid: as before
	if (!world.map || !m || off)
		return false;
	long key = 0;
	std::vector<Room*> lamps;
	for (auto& r : world.map->getRooms())
		if (r && r->lsrc > 0 && r->x_left >= m->x() && r->x_right <= m->x() + (int)m->width() && r->y_left_ceiling >= m->y() &&
			std::max(r->y_left_floor, r->y_right_floor) <= m->y() + (int)m->height()) {
			lamps.push_back(r.get());
			key = key * 31 + (long)r->id * 7 + r->lsrc;
		}
	key = key * 31 + (long)lamps.size();
	if (key == sky.litKey && sky.lit.size() == sky.share.size())
		return false;
	sky.litKey = key;
	std::vector<float> lit(sky.share.size(), 0.0f);
	for (Room* r : lamps) {
		int x0 = std::max(0, ((int)r->x_left - (int)m->x()) / CELL), x1 = std::min(sky.mw - 1, ((int)r->x_right - (int)m->x()) / CELL);
		for (int cx = x0; cx <= x1; cx++) {
			float wx = m->x() + cx * CELL + CELL / 2.0f;
			float t = std::clamp((wx - r->x_left) / std::max(1.0f, (float)r->x_right - r->x_left), 0.0f, 1.0f);
			float top = r->y_left_ceiling + (r->y_right_ceiling - (float)r->y_left_ceiling) * t;
			float bot = r->y_left_floor + (r->y_right_floor - (float)r->y_left_floor) * t;
			int y0 = std::max(0, (int)((top - m->y()) / CELL)), y1 = std::min(sky.mh - 1, (int)((bot - m->y()) / CELL));
			for (int cy = y0; cy <= y1; cy++)
				lit[size_t(cy) * sky.mw + cx] = 1.0f;
		}
	}
	feather(sky, lit);
	sky.lit.swap(lit);
	sky.litGen++;
	return true;
}

// lamp light feathered (two box blurs of 4 cells each way: about 30 px)
static void feather(const Sky& sky, std::vector<float>& lit) {
	auto blur = [&](bool across) {
		std::vector<float> out(lit.size(), 0.0f);
		const int R = 4;
		for (int cy = 0; cy < sky.mh; cy++)
			for (int cx = 0; cx < sky.mw; cx++) {
				float sum = 0;
				int n = 0;
				for (int k = -R; k <= R; k++) {
					int x = across ? cx + k : cx, y = across ? cy : cy + k;
					if (x < 0 || y < 0 || x >= sky.mw || y >= sky.mh)
						continue;
					sum += lit[size_t(y) * sky.mw + x];
					n++;
				}
				out[size_t(cy) * sky.mw + cx] = n ? sum / n : 0.0f;
			}
		lit.swap(out);
	};
	for (int pass = 0; pass < 2; pass++) {
		blur(true);
		blur(false);
	}
}

// Old Albia's lamp-lit places (C1Layer::litPlaces), on its own filter: its
// rooms lie under C2's map, where updateLit does not look. Once, as they
// do not change.
static void updateUnderLit(Sky& under) {
	if (under.lit.size() == under.share.size() || under.share.empty())
		return;
	std::vector<float> lit(under.share.size(), 0.0f);
	for (const auto& b : C1Layer::litPlaces()) {
		int x0 = std::max(0, b.left / CELL), x1 = std::min(under.mw - 1, b.right / CELL);
		// (C1's y: its picture comes C1Layer::GAP rows under the map's foot)
		int y0 = std::max(0, (b.top + (int)C1Layer::GAP) / CELL), y1 = std::min(under.mh - 1, (b.bottom + (int)C1Layer::GAP) / CELL);
		for (int cy = y0; cy <= y1; cy++)
			for (int cx = x0; cx <= x1; cx++)
				lit[size_t(cy) * under.mw + cx] = 1.0f;
	}
	feather(under, lit);
	under.lit.swap(lit);
	under.litGen++;
}

// the filter for a colour: per cell, 1 - share x (1 - colour).
// With Old Albia open under the map (`under`, its own background's trace),
// the cells of C2's map under the rock ceiling's edge, where C1's sky
// shows, take Old Albia's light at its top instead of the underground's
// (owner, 2026-12-05: a hard line of darker blue along the ceiling at
// dusk and night, where the filter stopped at the map's bottom).
// Old Albia's own filter (`above`: C2's map over it) starts at the map's
// foot, and since Old Albia went 100 px lower (C1Layer.h GAP, 2026-12-08)
// its top is the rock's earth down to the edge: there it takes the light of
// C2's last row of cells over it (and its lamps' glow), going over to Old
// Albia's own by the edge, as C2's cells did before over the RAMP px above it.
static void makeEff(Sky& sky, const Sky* under, const Sky* above) {
	const float RAMP = 24.0f;
	std::vector<float>& eff = sky.eff;
	eff.assign(sky.share.size(), 0.0f);
	for (size_t i = 0; i < sky.share.size(); i++) {
		float sh = sky.share[i];
		float litv = i < sky.lit.size() ? sky.lit[i] : 0.0f;
		if (above && above->mw == sky.mw && above->mh > 0 && !above->share.empty()) {
			int cx = int(i % sky.mw), cy = int(i / sky.mw);
			int edge = C1Layer::ceilingEdge(std::min(sky.W - 1, cx * CELL + CELL / 2));
			float ym = (float)C1Layer::MAP_FOOT + cy * CELL + CELL / 2.0f;
			if (edge >= 0 && ym < edge) {
				size_t j = size_t(above->mh - 1) * above->mw + cx;
				float rock = above->share[j], rockLit = j < above->lit.size() ? above->lit[j] : 0.0f;
				float t = std::clamp((ym - (edge - RAMP)) / RAMP, 0.0f, 1.0f);
				t = t * t * (3 - 2 * t);
				sh = rock + (sh - rock) * t;
				litv = rockLit * (1 - t) + litv * t;
			}
		}
		float below = 0.0f; // how far this cell has taken Old Albia's light
		if (under && under->mw == sky.mw && !under->share.empty()) {
			// (the rock's bottom takes Old Albia's light gradually, over the
			// RAMP px above the edge, by where the cell's middle is: the
			// filter is drawn smoothed between cells' middles, so a ramp a
			// few cells tall has no steps. Before, a cell took it by how
			// much of it was under the edge, a ramp only one cell tall, and
			// with the lamp light below switched off at half, the rock's
			// rim at night went light and dark in blocks wherever the edge
			// crossed from one row of cells to the next, owner 2026-12-07:
			// "the ceiling above Old Albia is still weird and blocky at
			// night")
			// (Where the edge is under the map's foot, as everywhere since
			// Old Albia went lower, none of C2's cells take it: Old Albia's
			// own filter, from the foot down, goes over to it; see `above`.)
			int cx = int(i % sky.mw), cy = int(i / sky.mw);
			int edge = C1Layer::ceilingEdge(std::min(sky.W - 1, cx * CELL + CELL / 2));
			if (edge >= 0) {
				float e = (float)edge;
				float t = std::clamp((cy * CELL + CELL / 2.0f - (e - RAMP)) / RAMP, 0.0f, 1.0f);
				below = t * t * (3 - 2 * t);
				sh += (under->share[cx] - sh) * below;
			}
		}
		// (a lamp-lit room keeps its light; C1's sky keeps none of the light
		// of C2's lamp-lit rooms above it, owner 2026-12-05: the volcano's
		// glow, feathered down past the rock's edge, left a pale band of sky
		// there at night; and the rock's bottom keeps less of it the nearer
		// the edge it is)
		if (sh > litShare)
			sh -= (sh - litShare) * litv * (1.0f - below);
		eff[i] = sh;
	}
}

void makeFilter(Sky& sky, const std::array<float, 3>& c, const Sky* under = nullptr, const Sky* above = nullptr) {
	PROFILE_SCOPE("draw: sky filter remade");
	// (each cell's share, again only when what it comes from has changed)
	const std::array<long, 6> key = {(long)sky.litGen, (long)(intptr_t)under, under ? (long)under->litGen : -1L, (long)(intptr_t)above,
		above ? (long)above->litGen : -1L, C1Layer::ceilingEdge(0) >= 0 ? 1L : 0L};
	if (sky.eff.size() != sky.share.size() || key != sky.effKey) {
		makeEff(sky, under, above);
		sky.effKey = key;
	} else if (static const bool check = devenv("OPENC2E_CHECK_SKY") != nullptr; check) {
		// (developer aid: the kept shares against fresh ones, each time)
		static unsigned long asked = 0, differ = 0;
		std::vector<float> kept = sky.eff;
		makeEff(sky, under, above);
		asked++;
		if (kept != sky.eff)
			differ++;
		fmt::print("* CHECK_SKY {} kept share maps used, {} differ\n", asked, differ);
	}
	const std::vector<float>& eff = sky.eff;
	Image out;
	out.width = sky.mw;
	out.height = sky.mh;
	out.format = if_rgba32;
	out.data = shared_array<uint8_t>(size_t(sky.mw) * sky.mh * 4);
	uint8_t* o = out.data.data();
	// ((long)((double)v + 0.5) is std::lround(v) for every float from 0 to
	// 255, checked one by one, without the library call: it was most of
	// the time a rebuild took)
	for (size_t i = 0; i < eff.size(); i++) {
		const float sh = eff[i];
		for (int ch = 0; ch < 3; ch++)
			o[i * 4 + ch] = (uint8_t)(long)((double)(std::clamp(1.0f - sh * (1.0f - c[ch]), 0.0f, 1.0f) * 255) + 0.5);
		o[i * 4 + 3] = 255;
	}
	// developer aid: OPENC2E_DUMP_SKY=file.pgm writes, once, how much of the
	// day's and night's colour each 8 px cell takes (0 none, 255 all), after
	// lamp-lit rooms (a greyscale PGM, one pixel a cell); Old Albia's own,
	// under the map, to file.pgm.under.pgm
	if (static const char* dump = devenv("OPENC2E_DUMP_SKY"); dump && !sky.share.empty()) {
		static bool dumped[2] = {false, false};
		if (!dumped[above ? 1 : 0]) {
			dumped[above ? 1 : 0] = true;
			std::string name = std::string(dump) + (above ? ".under.pgm" : "");
			if (FILE* f = fopen(name.c_str(), "wb")) {
				fprintf(f, "P5\n%d %d\n255\n", sky.mw, sky.mh);
				for (size_t i = 0; i < sky.share.size(); i++)
					fputc((int)std::lround(std::clamp(eff[i], 0.0f, 1.0f) * 255), f);
				fclose(f);
				fmt::print("* Sky share map ({}x{} cells of {} px) written to {}\n", sky.mw, sky.mh, CELL, name);
			}
		}
	}
	sky.filter.images = {out};
	sky.filter.textures.clear();
	sky.filter.textures.resize(1);
	sky.filterGen++;
	for (int ch = 0; ch < 3; ch++)
		sky.shown[ch] = c[ch];
}

// Glowing creatures light the dark round them (owner, 2026-12-12: "emit
// light in real-time as they walk around ... outside at night"). Each
// frame the filter's texture is patched only round each glowing creature:
// a pool of pale gold light about GLOW_R px across from their middle, as a
// lamp-lit room's but moving with them, put back as it was where they have
// gone. The filter's picture itself is never changed, so a filter made
// afresh starts without them. A glow fades over its last 30 seconds.
//
// Some objects give light too (owner, 2026-12-12, "1-6!"): the glow bugs,
// the temple's braziers, the lab's flickering ceiling lamps, the volcano's
// flame jet, the teleporters while they beam, and, as Zeetures's own
// touch, the jellyfish and the cave fungus's mushrooms. Each kind has its
// colour, reach, and strength in objectLight; those whose pictures flicker
// or burst (the lamps, the braziers, the jet) light only as brightly as
// the frame showing now.
struct Glow {
	float x, y, k; // the middle, in the background's pixels from its corner; how bright
	float r = 150.0f; // how far it reaches, px
	std::array<float, 3> col = {1.0f, 0.96f, 0.80f}; // its colour (a creature's: pale gold)
	// its halo: the light itself seen in the dark, added over the view (see
	// drawHalos), this strong at its middle at night; and how far it
	// reaches, as a share of r
	float halo = 0.30f, haloR = 0.6f;
	// how bright for the filter, if steadier than k (a flicker or a pulse
	// shows in the halo only: the filter is patched again only when a
	// light moves or changes, not each tick it flickers)
	float steady = -1.0f;
	float patchK() const { return steady >= 0.0f ? steady : k; }
};

void glow(Sky& sky, std::vector<Glow> glows, bool wraps, const std::array<float, 3>& c) {
	PROFILE_SCOPE("draw: lights patched");
	if (sky.filter.images.empty() || sky.eff.size() != sky.share.size())
		return;
	Texture& tex = sky.filter.getTextureForFrame(0);
	const bool fresh = !tex || sky.patchedGen != sky.filterGen;
	if (fresh) {
		sky.patched.clear(); // (a new texture has no patches)
		sky.patchedFor.clear();
	}
	// (what they are lit for: where, how bright, and the colour)
	auto glowKeyOf = [](const Glow& g) {
		return std::array<float, 7>{std::round(g.x / 2), std::round(g.y / 2), std::round(g.patchK() * 50), g.r, g.col[0], g.col[1], g.col[2]};
	};
	std::vector<float> key;
	for (auto& g : glows) {
		auto k = glowKeyOf(g);
		key.insert(key.end(), k.begin(), k.end());
	}
	key.insert(key.end(), {std::round(c[0] * 255), std::round(c[1] * 255), std::round(c[2] * 255)});
	if (!fresh && key == sky.glowKey)
		return;
	sky.glowKey = key;
	if (glows.empty() && sky.patched.empty()) {
		sky.patchedGen = sky.filterGen;
		return;
	}
	if (!tex)
		tex = get_backend()->createTextureFromImage(sky.filter.getImageForFrame(0));
	const Image& base = sky.filter.getImageForFrame(0);
	// (in a wrapping metaroom, its light shows over the seam, too)
	if (wraps)
		for (size_t i = 0, n = glows.size(); i < n; i++) {
			Glow l = glows[i], r = glows[i];
			l.x -= sky.W;
			r.x += sky.W;
			glows.push_back(l);
			glows.push_back(r);
		}
	auto cellsOf = [&](const Glow& g) {
		int x0 = std::max(0, (int)std::floor((g.x - g.r) / CELL)), x1 = std::min(sky.mw - 1, (int)std::floor((g.x + g.r) / CELL));
		int y0 = std::max(0, (int)std::floor((g.y - g.r) / CELL)), y1 = std::min(sky.mh - 1, (int)std::floor((g.y + g.r) / CELL));
		return Rect2i{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
	};
	// a part of the texture made again: as the filter has it, with the
	// light of every glow that reaches it
	auto upload = [&](Rect2i r, bool lit) {
		if (r.width <= 0 || r.height <= 0)
			return;
		// (only the lights reaching this part: with every light in the
		// world, flickering braziers made each patch slow)
		std::vector<const Glow*> near;
		if (lit)
			for (auto& g : glows) {
				Rect2i c = cellsOf(g);
				if (g.patchK() > 0.0f && c.x < r.right() && r.x < c.right() && c.y < r.bottom() && r.y < c.bottom())
					near.push_back(&g);
			}
		Image part;
		part.width = r.width;
		part.height = r.height;
		part.format = if_rgba32;
		part.data = shared_array<uint8_t>(size_t(r.width) * r.height * 4);
		uint8_t* o = part.data.data();
		for (int cy = r.y; cy < r.y + r.height; cy++)
			for (int cx = r.x; cx < r.x + r.width; cx++, o += 4) {
				const uint8_t* b = base.data.data() + (size_t(cy) * sky.mw + cx) * 4;
				float v[3];
				for (int ch = 0; ch < 3; ch++)
					v[ch] = b[ch] / 255.0f;
				float out[3] = {v[0], v[1], v[2]};
				for (const Glow* gp : near) {
					const Glow& g = *gp;
					float dx = cx * CELL + CELL / 2.0f - g.x, dy = cy * CELL + CELL / 2.0f - g.y;
					float d2 = (dx * dx + dy * dy) / (g.r * g.r);
					if (d2 >= 1.0f)
						continue;
					// (never quite daylight, even at its middle)
					float light = 0.85f * g.patchK() * (1.0f - d2) * (1.0f - d2);
					for (int ch = 0; ch < 3; ch++)
						out[ch] = std::max(out[ch], v[ch] + (g.col[ch] - v[ch]) * light);
				}
				for (int ch = 0; ch < 3; ch++)
					o[ch] = (uint8_t)std::lround(std::clamp(out[ch], 0.0f, 1.0f) * 255);
				o[3] = 255;
			}
		if (static const bool watch = devenv("OPENC2E_WATCH_LIGHTS") != nullptr; watch && lit && world.worldtickcount % 200 == 0) {
			int most = 0;
			for (size_t i = 0; i < size_t(r.width) * r.height; i++)
				for (int ch = 0; ch < 3; ch++) {
					int cx = r.x + int(i % r.width), cy = r.y + int(i / r.width);
					most = std::max(most, (int)part.data[i * 4 + ch] - (int)base.data[(size_t(cy) * sky.mw + cx) * 4 + ch]);
				}
			fmt::print("* Light patch {}x{} at cells {},{}: lifted by up to {}\n", r.width, r.height, r.x, r.y, most);
		}
		get_backend()->updateTexture(tex, r, part);
	};
	// Only the lights that changed are made again (each tick the glow bugs
	// and jellyfish move, and every patch made again cost a millisecond a
	// tick): where a light was and is no longer, and where one is now that
	// was not. Each is made from all the lights reaching it, so where it
	// overlaps one left as it was, that one's light stays.
	std::vector<Rect2i> now;
	std::vector<std::array<float, 7>> nowFor;
	for (auto& g : glows) {
		Rect2i r = cellsOf(g);
		if (r.width > 0 && r.height > 0 && g.patchK() > 0.0f) {
			now.push_back(r);
			nowFor.push_back(glowKeyOf(g));
		}
	}
	std::vector<bool> keptOld(sky.patchedFor.size(), false), keptNow(nowFor.size(), false);
	for (size_t i = 0; i < nowFor.size(); i++)
		for (size_t j = 0; j < sky.patchedFor.size(); j++)
			if (!keptOld[j] && sky.patchedFor[j] == nowFor[i]) {
				keptOld[j] = keptNow[i] = true;
				break;
			}
	for (size_t j = 0; j < sky.patched.size(); j++)
		if (!keptOld[j])
			upload(sky.patched[j], true);
	for (size_t i = 0; i < now.size(); i++)
		if (!keptNow[i])
			upload(now[i], true);
	sky.patched.swap(now);
	sky.patchedFor.swap(nowFor);
	sky.patchedGen = sky.filterGen;
}

// how bright a sprite's frame is: the share of its picture that is bright
// (light enough to give light), kept once worked out
float frameBrightness(creaturesImage& img, unsigned int frame) {
	static std::map<std::pair<std::string, unsigned int>, float> known;
	auto key = std::make_pair(img.getName(), frame);
	if (auto it = known.find(key); it != known.end())
		return it->second;
	float share = 0.0f;
	if (frame < img.numframes()) {
		Image rgb = ImageUtils::ToRGB24(img.getImageForFrame(frame));
		size_t bright = 0, any = 0;
		for (size_t i = 0; i + 2 < rgb.data.size(); i += 3) {
			int r = rgb.data[i], g = rgb.data[i + 1], b = rgb.data[i + 2];
			if (r + g + b == 0)
				continue; // (see-through)
			any++;
			if (std::max({r, g, b}) > 215) // (bright in any colour: a flame's orange counts)
				bright++;
		}
		share = any ? (float)bright / any : 0.0f;
	}
	known[key] = share;
	return share;
}

// a flicker for something burning: 0.8 to 1, changing a few times a
// second, each its own (by its id)
float flicker(Agent* a) {
	float t = world.worldtickcount * 0.7f + (float)(a->getUNID() % 97) * 1.3f;
	return 0.9f + 0.06f * std::sin(t) + 0.04f * std::sin(t * 2.7f + 1.0f);
}

// a slow pulse, 0.6 to 1, over a few seconds (for living lights)
float pulse(Agent* a, float period) {
	float t = world.worldtickcount * 6.2832f / period + (float)(a->getUNID() % 89) * 0.7f;
	return 0.8f + 0.2f * std::sin(t);
}

// the light an object gives now, if its kind gives any (see Glow);
// the middle as its own unless given
bool objectLight(Agent* a, Glow& g) {
	if (a->family == 2 && a->genus == 18 && (a->species == 4 || a->species == 5)) { // glow bugs
		g.halo = 0.75f;
		g.haloR = 0.45f;
		g.col = {0.82f, 1.0f, 0.55f};
		g.r = 80.0f;
		g.k = 0.85f * pulse(a, 40.0f);
		g.steady = 0.7f;
		return true;
	}
	if (a->family == 2 && a->genus == 3 && a->species == 10) { // braziers
		auto* sp = dynamic_cast<SpritePart*>(a->part(0));
		float b = sp && sp->getSprite() ? frameBrightness(*sp->getSprite(), sp->getCurrentSprite()) : 0.1f;
		g.halo = 0.45f;
		g.haloR = 0.5f;
		g.col = {1.0f, 0.70f, 0.40f};
		g.r = 150.0f;
		g.k = std::min(1.0f, 0.7f + b * 3.0f) * flicker(a);
		g.steady = 0.85f;
		return true;
	}
	if (a->family == 2 && a->genus == 3 && a->species == 12) { // the lab's ceiling lamps: lit on odd poses
		auto* sp = dynamic_cast<SpritePart*>(a->part(0));
		if (!sp || sp->getPose() % 2 == 0)
			return false;
		g.halo = 0.35f;
		g.haloR = 0.55f;
		g.col = {0.92f, 0.95f, 1.0f};
		g.r = 150.0f;
		g.k = 0.85f;
		return true;
	}
	if (a->family == 2 && a->genus == 3 && a->species == 14) { // the volcano's flame jet: frames 0-9 (10 is none)
		auto* sp = dynamic_cast<SpritePart*>(a->part(0));
		if (!sp || !sp->getSprite() || sp->getPose() >= 10)
			return false;
		// (as bright as this frame is next to the brightest of the burst)
		float most = 0.0f;
		const unsigned int first = sp->getCurrentSprite() - sp->getPose();
		for (unsigned int f = 0; f < 10; f++)
			most = std::max(most, frameBrightness(*sp->getSprite(), first + f));
		float b = most > 0 ? frameBrightness(*sp->getSprite(), sp->getCurrentSprite()) / most : 0.0f;
		g.halo = 0.65f;
		g.haloR = 0.5f;
		g.col = {1.0f, 0.62f, 0.30f};
		g.r = 280.0f;
		g.k = std::min(1.0f, 0.2f + b);
		// (the jet rises from the bottom of its picture: its light from
		// the lower third)
		g.y = a->y + a->getHeight() * 0.7f;
		return g.k > 0.02f;
	}
	if (a->family == 3 && a->genus == 8 && a->species != 1) { // the small teleporters, while they beam
		// (part 2 lit and part 1 sparking while in use. Not the big one by
		// the incubator, where they send creatures: its picture turns
		// between two frames all the time, and its light pulsed on and off
		// without end, owner 2026-12-12: "not appealing to look at")
		auto posed = [&](unsigned int id) {
			auto* p = dynamic_cast<SpritePart*>(a->part(id));
			return p && p->getPose() != 0;
		};
		if (!posed(1) && !posed(2))
			return false;
		g.halo = 0.55f;
		g.haloR = 0.55f;
		g.col = {0.68f, 0.86f, 1.0f};
		g.r = 170.0f;
		g.k = 1.0f;
		return true;
	}
	if (a->family == 2 && a->genus == 1 && a->species == 21) { // a teleporter's sparkle, carrying a creature
		g.halo = 0.55f;
		g.haloR = 0.6f;
		g.col = {0.68f, 0.86f, 1.0f};
		g.r = 110.0f;
		g.k = 0.9f;
		return true;
	}
	if (a->family == 2 && a->genus == 19 && a->species == 8) { // jellyfish
		g.halo = 0.45f;
		g.haloR = 0.55f;
		g.col = {0.60f, 0.85f, 1.0f};
		g.r = 90.0f;
		g.k = 0.6f * pulse(a, 60.0f);
		g.steady = 0.5f;
		return true;
	}
	if (a->family == 2 && a->genus == 25 && a->species == 16) { // the cave fungus's mushrooms, by how grown (pose 0-2)
		auto* sp = dynamic_cast<SpritePart*>(a->part(0));
		int grown = sp ? (int)std::min(2u, sp->getPose()) : 2;
		g.halo = 0.45f;
		g.haloR = 0.6f;
		g.col = {0.55f, 1.0f, 0.85f};
		g.r = 70.0f;
		g.k = (0.25f + 0.15f * grown) * pulse(a, 80.0f);
		g.steady = (0.25f + 0.15f * grown) * 0.8f;
		return true;
	}
	return false;
}

// the objects giving light, in world terms (kept for the tick: the
// filters of every view use them)
const std::vector<std::pair<Agent*, Glow>>& objectLights() {
	PROFILE_SCOPE("draw: object lights found");
	static std::vector<std::pair<Agent*, Glow>> lights;
	static unsigned int tick = ~0u;
	static const bool off = devenv("OPENC2E_NO_OBJECT_LIGHT") != nullptr; // developer aid: as before
	if (tick == world.worldtickcount || off)
		return lights;
	tick = world.worldtickcount;
	lights.clear();
	for (auto& p : world.agents) {
		Agent* a = p.get();
		if (!a || a->isDying() || a->family < 2 || a->family > 3)
			continue;
		Glow g{a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f, 0.0f};
		if (objectLight(a, g) && g.k > 0.0f)
			lights.push_back({a, g});
	}
	// developer aid: OPENC2E_WATCH_LIGHTS prints them every 200 ticks
	// (=N: every N ticks)
	static unsigned int lastWatch = 0;
	static const unsigned int every = devenv("OPENC2E_WATCH_LIGHTS") ? std::max(1, std::atoi(devenv("OPENC2E_WATCH_LIGHTS"))) : 0;
	if (every && tick - lastWatch >= every && (lastWatch = tick, fmt::print("* Lights: {} of {} agents\n", lights.size(), world.agents.size()), true))
		for (auto& [a, g] : lights)
			fmt::print("* Light {} {} {} at {:.0f},{:.0f} k {:.2f} r {:.0f}\n", (int)a->family, (int)a->genus, (int)a->species, g.x, g.y, g.k, g.r);
	return lights;
}

// The halos: each light seen in the dark, a soft round glow of its colour
// added over the view (the filter can only take the night's darkness away,
// so a light in a room already lit showed nothing). As strong as the night
// is dark: none by day.
void drawHalos(RenderTarget* surface, const std::vector<Glow>& glows, int destx, int desty, int wrapW, float dark) {
	static std::map<std::array<int, 3>, creaturesImage> images; // one for each colour
	if (dark <= 0.01f)
		return;
	for (auto& g : glows) {
		if (g.halo <= 0.0f || g.k <= 0.0f)
			continue;
		std::array<int, 3> key = {(int)std::lround(g.col[0] * 255), (int)std::lround(g.col[1] * 255), (int)std::lround(g.col[2] * 255)};
		creaturesImage& img = images[key];
		if (img.images.empty()) {
			const int N = 64;
			Image im;
			im.width = im.height = N;
			im.format = if_rgba32;
			im.data = shared_array<uint8_t>(size_t(N) * N * 4);
			for (int y = 0; y < N; y++)
				for (int x = 0; x < N; x++) {
					float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1;
					float d2 = std::min(1.0f, dx * dx + dy * dy);
					float a = (1 - d2) * (1 - d2) * (1 - d2); // (soft all the way to its edge)
					uint8_t* o = im.data.data() + (size_t(y) * N + x) * 4;
					o[0] = (uint8_t)key[0], o[1] = (uint8_t)key[1], o[2] = (uint8_t)key[2];
					o[3] = (uint8_t)std::lround(a * 255);
				}
			img.images = {im};
			img.textures.resize(1);
		}
		const float R = g.r * g.haloR;
		RenderOptions opt;
		opt.additive = true;
		opt.smooth = true;
		opt.alpha = (uint8_t)std::lround(std::clamp(g.halo * g.k * dark, 0.0f, 1.0f) * 255);
		opt.override_drawsize = true;
		opt.overridden_drawwidth = opt.overridden_drawheight = (int)(R * 2);
		for (int pass = 0; pass < (wrapW ? 2 : 1); pass++)
			surface->renderCreaturesImage(img, 0, destx + (int)(g.x - R) + pass * wrapW, desty + (int)(g.y - R), opt);
	}
}

// the glowing creatures and lit objects in this metaroom, as Glows for the
// filter whose background begins top px below the metaroom's top and is H
// px tall
std::vector<Glow> glowsIn(MetaRoom* m, const std::vector<std::pair<Agent*, float>>& creatures, float top, int H) {
	std::vector<Glow> out;
	if (!lightsOn())
		return out; // (none: the patches made before are put back)
	auto add = [&](Glow g) {
		g.x -= m->x();
		g.y -= m->y() + top;
		if (g.x < -g.r || g.x > m->width() + g.r || g.y < -g.r || g.y > H + g.r)
			return;
		out.push_back(g);
	};
	for (auto& [a, k] : creatures)
		add(Glow{a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f, k});
	for (auto& [a, g] : objectLights())
		add(g);
	return out;
}

} // namespace

bool lightsOn() {
	return readPlayerSetting("night-lights") != "0";
}

void setLightsOn(bool on) {
	writePlayerSetting("night-lights", on ? "1" : "0");
}

int isSky(MetaRoom* m, int x, int y) {
	if (engine.version != 2 || !m)
		return -1;
	auto bkgd = m->getCurrentBackground();
	if (!bkgd)
		return -1;
	auto it = s_skies.find(bkgd->getName());
	if (it == s_skies.end() || !it->second.built)
		return -1;
	const Sky& sky = it->second;
	if (sky.mask.empty())
		return 0;
	int bx = x - (int)m->x(), by = y - (int)m->y();
	if (sky.W > 0)
		bx = ((bx % sky.W) + sky.W) % sky.W;
	if (by < 0 || by >= sky.H)
		return by < 0 ? 1 : 0;
	return sky.mask[size_t(by) * sky.W + bx] ? 1 : 0;
}

float outdoors(MetaRoom* m, int x0, int y0, int x1, int y1) {
	if (engine.version != 2 || !m)
		return -1.0f;
	auto bkgd = m->getCurrentBackground();
	if (!bkgd)
		return -1.0f;
	auto it = s_skies.find(bkgd->getName());
	if (it == s_skies.end() || !it->second.built)
		return -1.0f;
	const Sky& sky = it->second;
	if (!sky.any)
		return 0.0f;
	// (the map's cells are in the background's terms, from the metaroom's corner)
	int cx0 = std::max(0, (x0 - (int)m->x()) / CELL), cy0 = std::max(0, (y0 - (int)m->y()) / CELL);
	int cx1 = std::min(sky.mw - 1, (x1 - (int)m->x()) / CELL), cy1 = std::min(sky.mh - 1, (y1 - (int)m->y()) / CELL);
	float sum = 0.0f;
	int n = 0;
	for (int cy = cy0; cy <= cy1; cy++)
		for (int cx = cx0; cx <= cx1; cx++) {
			sum += sky.share[size_t(cy) * sky.mw + cx];
			n++;
		}
	if (!n)
		return 0.0f;
	return std::clamp((sum / n - 0.5f) * 2.0f, 0.0f, 1.0f); // the share runs 0.5 (caves) to 1
}

// the last time of day fading to this one over about 30 seconds
Fade currentFade() {
	static int s_from = -2, s_to = -2;
	static unsigned int s_changed = 0;
	int want = (int)world.timeofday;
	unsigned int now = world.worldtickcount;
	if (s_to == -2) { // first call: no fade
		s_from = s_to = want;
		s_changed = now;
	} else if (want != s_to) {
		s_from = s_to;
		s_to = want;
		s_changed = now;
	}
	const float fadeTicks = 300.0f; // about 30 seconds at C2's speed
	float f = std::clamp((now - s_changed) / fadeTicks, 0.0f, 1.0f);
	if (const char* l = devenv("OPENC2E_SKY_LAYER")) { // developer aid: =0 dawn, 1 dusk, 2 night, -1 none
		int k = std::atoi(l);
		s_from = s_to = k == 0 ? 0 : k == 1 ? 3 : k == 2 ? 4 : 1;
		f = 1.0f;
	}
	return {s_from, s_to, f};
}

// the colour the outdoors is multiplied by now
std::array<float, 3> currentLight() {
	const auto [from, to, f] = currentFade();
	auto a = lightFor(from), b = lightFor(to);
	std::array<float, 3> c;
	for (int ch = 0; ch < 3; ch++)
		c[ch] = a[ch] + (b[ch] - a[ch]) * f;
	return c;
}

void draw(RenderTarget* surface, MetaRoom* m, int destx, int desty) {
	if (engine.version != 2 || !m)
		return;
	auto bkgd = m->getCurrentBackground();
	if (!bkgd)
		return;
	Sky& sky = s_skies[bkgd->getName()];
	if (!sky.built)
		build(sky, *bkgd, m->wraparound());
	if (!sky.any)
		return;

	std::array<float, 3> c = currentLight();
	if (c[0] >= 0.999f && c[1] >= 0.999f && c[2] >= 0.999f)
		return; // daylight: nothing to do
	bool changed = false;
	for (int ch = 0; ch < 3; ch++)
		if (std::fabs(c[ch] - sky.shown[ch]) > 0.5f / 255)
			changed = true;
	if (updateLit(sky, m))
		changed = true;
	// Old Albia under the map (C1Layer.h), when open: its own background
	// traced as C2's is, its own filter drawn under C2's
	Sky* under = nullptr;
	if (auto below = m->belowBackground()) {
		under = &s_skies["(under) " + below->getName()];
		if (!under->built)
			build(*under, *below, m->wraparound());
		if (!under->any)
			under = nullptr;
		else if (under->lit.size() != under->share.size()) {
			updateUnderLit(*under);
			for (float& ch : under->shown)
				ch = -1.0f; // (its filter made again)
		}
	}
	if (sky.underKey != (under ? 1 : 0)) {
		sky.underKey = under ? 1 : 0;
		changed = true;
	}
	if (changed)
		makeFilter(sky, c, under);
	if (under) {
		bool redo = false;
		for (int ch = 0; ch < 3; ch++)
			if (std::fabs(c[ch] - under->shown[ch]) > 0.5f / 255)
				redo = true;
		if (redo || changed)
			makeFilter(*under, c, nullptr, &sky);
	}
	// glowing creatures' light (see glow), and the objects'
	std::vector<Glow> glowsHere, glowsUnder;
	{
		static const bool off = devenv("OPENC2E_NO_GLOW_LIGHT") != nullptr; // developer aid: as before
		auto all = off ? std::vector<std::pair<Agent*, float>>{} : Lightning::glowing();
		glowsHere = glowsIn(m, all, 0.0f, sky.H);
		glow(sky, glowsHere, m->wraparound(), c);
		if (under) {
			glowsUnder = glowsIn(m, all, (float)m->height(), under->H);
			glow(*under, glowsUnder, m->wraparound(), c);
		}
	}

	RenderOptions opt;
	opt.multiply = true;
	opt.smooth = true;
	opt.override_drawsize = true;
	opt.overridden_drawwidth = sky.W;
	opt.overridden_drawheight = sky.H;
	for (int pass = 0; pass < (m->wraparound() ? 2 : 1); pass++)
		surface->renderCreaturesImage(sky.filter, 0, destx + pass * (int)m->width(), desty, opt);
	if (under) {
		opt.overridden_drawwidth = under->W;
		opt.overridden_drawheight = under->H;
		for (int pass = 0; pass < (m->wraparound() ? 2 : 1); pass++)
			surface->renderCreaturesImage(under->filter, 0, destx + pass * (int)m->width(), desty + (int)m->height(), opt);
	}
	// the lights' halos over it, as strong as the night is dark (night's
	// colour is about a half darker, on average, than day's)
	const float dark = std::clamp((3.0f - c[0] - c[1] - c[2]) / 3.0f / 0.55f, 0.0f, 1.0f);
	const int wrapW = m->wraparound() ? (int)m->width() : 0;
	drawHalos(surface, glowsHere, destx, desty, wrapW, dark);
	drawHalos(surface, glowsUnder, destx, desty + (int)m->height(), wrapW, dark);
	// starfreckled creatures' lights (Starfreckle.h), over the darkness so it
	// never dims them, as strong as the night is dark
	Starfreckle::drawAfterNight(surface, dark);
}

} // namespace SkyTint
