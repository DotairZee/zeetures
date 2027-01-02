#include "PictureEffects.h"

#include "Agent.h"
#include "Bubble.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PathResolver.h"
#include "Room.h"
#include "SkyTint.h"
#include "SpritePart.h"
#include "Weather.h"
#include "Workers.h"
#include "World.h"
#include "CallButton.h"
#include "Spray.h"
#include "common/Image.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/pngImage.h"
#include "common/io/FileReader.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace PictureEffects {

namespace {

const char* const KEYS[COUNT] = {"effect-leaves", "effect-water", "effect-glow", "effect-sharp", "effect-snow"};
int s_on[COUNT] = {-1, -1, -1, -1, -1};

float smooth(float a, float b, float x) {
	const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
	return t * t * (3 - 2 * t);
}

struct Box {
	int x0, y0, x1, y1;
	bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// The places in Creatures 2's own background (8352x2400). Everywhere else,
// and in other backgrounds, leaves are looked for wherever it is outdoors.
bool eden(MetaRoom* m) {
	return m->width() == 8352 && m->height() == 2400;
}
const Box JUNGLE{2150, 600, 4050, 2300}; // (indoors by the sky's trace, but full of leaves)
const Box SURFACE{900, 0, 6900, 620}; // (not the beach at either side: palms stay green)

// Where in the painted background leaves turn, and what is left as it is
// there (late, 2027-01-01: the boulder by the great tree turned brown, half
// of a tree did not turn, the domes' plants did; and ivy does not turn). East
// of the temple nothing does: its stones, the bell, and the dead tree only
// look like leaves. (Traced on a map of what was found.)
using Shape = std::vector<std::pair<int, int>>;
Shape boxed(int x0, int y0, int x1, int y1) {
	return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
}
const Box LOOK[] = {{1190, 380, 1440, 630}, {2095, 0, 4110, 620}, {2150, 600, 4050, 2300},
	{1690, 624, 1880, 802}, {1990, 622, 2180, 750}, {1594, 1050, 2150, 1262}}; // (the last three for TURN_TOO)
const Shape TURNS[] = {
	{{1195, 380}, {1440, 380}, {1440, 525}, {1290, 525}, {1290, 630}, {1195, 630}}, // the shrub before the great tree, above the boulder
	boxed(2095, 0, 4110, 620), boxed(2150, 600, 4050, 2300)};
// closed places with a climate of their own: the cave of the little bridge,
// the glass globe and the domes, and the sheltered rock beside them
const Box SHELTERED[] = {{1700, 1330, 2460, 2300}, {2460, 1760, 2900, 2300}};
const Shape STAYS[] = {
	boxed(2460, 1655, 2680, 1760), boxed(2150, 960, 2370, 1110), // ferns
	boxed(2095, 620, 2395, 690), boxed(2150, 690, 2395, 910), boxed(2645, 615, 2715, 810), // the big-leaved plant, a hanging vine
	{{2740, 775}, {2880, 775}, {2960, 850}, {2880, 870}, {2800, 860}}, // palms
	{{3130, 590}, {3170, 470}, {3220, 430}, {3310, 418}, {3400, 425}, {3500, 480}, {3480, 500}, {3400, 520}, {3350, 560}},
	boxed(3630, 600, 4050, 1020), boxed(3610, 945, 3790, 1065),
	boxed(3800, 960, 4050, 1200), boxed(3985, 590, 4110, 960), // the arches, with their ivy
	boxed(2110, 330, 2190, 700), {{3695, 960}, {3740, 410}, {3765, 410}, {3735, 960}}, {{3815, 355}, {3835, 355}, {3868, 615}, {3840, 615}}, boxed(3770, 545, 3812, 870), // posts
	boxed(3380, 770, 3690, 945), // the boulder under the bridge
	{{3245, 1405}, {3350, 1335}, {3450, 1335}, {3565, 1405}, {3535, 1420}, {3540, 1550}, {3265, 1550}}, // the huts
	{{3060, 1840}, {3160, 1780}, {3390, 1780}, {3475, 1840}, {3450, 1860}, {3470, 1985}, {3065, 1985}},
	{{2440, 1548}, {3350, 1606}, {3495, 1620}, {3548, 1680}, {3540, 1740}, {3480, 1754}, {3350, 1752}, {2440, 1690}}, // the glass tubes
	{{3518, 1548}, {3530, 1475}, {3590, 1425}, {3660, 1404}, {4050, 1404}, {4050, 1548}}};
const Box IVY[] = {{2745, 490, 2915, 715}, {3435, 455, 3680, 690}}; // on the rope bridge, before the misty trees: what is vivid here is ivy
// and leaves that turn all the same, each cluster traced by itself (owner,
// 2027-01-02, who circled them: "some leaf clusters that should change in
// autumn but don't"), with how vivid the least of them are: less so is stone,
// glass, or wood. (Not the great tree's ivy: "sorry, don't turn the great
// tree's ivy", owner, the same day.)
struct Cluster {
	Shape shape;
	float vivid;
};
const Cluster TURN_TOO[] = {
	{{{3435, 1556}, {3552, 1556}, {3552, 1664}, {3530, 1650}, {3500, 1640}, {3470, 1628}, {3440, 1612}}, 0.55f}, // above the glass tube's open end
	{boxed(1690, 624, 1880, 802), 0.2f}, {boxed(1990, 622, 2180, 750), 0.25f}, // the fern in the ruins, and the palm on the boulder
	{{{2190, 795}, {2235, 763}, {2395, 763}, {2395, 862}, {2320, 908}, {2262, 922}, {2228, 905}, {2212, 880}, {2216, 855}, {2208, 840}, {2200, 815}}, 0.3f}, // the big-leaved plant
	{{{2350, 735}, {2372, 700}, {2395, 690}, {2395, 755}, {2340, 755}}, 0.3f}, // and what is behind the log over it
	{boxed(1594, 1050, 2150, 1262), 0.3f}, // the trees in the cave
	{{{3642, 600}, {3965, 600}, {3965, 660}, {3998, 668}, {3998, 760}, {3972, 765}, {3960, 846}, {3935, 862}, {3925, 905}, {3925, 960}, {3995, 945}, {3990, 1005}, {3935, 1005}, {3880, 1045}, {3800, 1030}, {3800, 1000}, {3740, 1000}, {3700, 1070}, {3600, 1070}, {3600, 1000}, {3650, 930}, {3740, 860}, {3740, 770}, {3660, 770}, {3642, 730}}, 0.3f}, // the palms and bushes at the rope bridge's east end
	{boxed(3970, 755, 4035, 815), 0.45f}}; // and the fern on the pillar there
const Shape WOOD[] = { // the scaffold before those palms: its posts, its sign, and what one walks on
	{{3726, 570}, {3743, 570}, {3701, 965}, {3686, 965}}, boxed(3754, 678, 3770, 870), {{3776, 570}, {3790, 570}, {3806, 836}, {3795, 836}, {3785, 690}},
	boxed(3733, 645, 3794, 680), boxed(3670, 637, 3960, 651), boxed(3745, 846, 3955, 858)};
// Where light from above falls on the floor of the east sea: the sand, from
// the edge of it that is farthest off to the nearest (late, 2027-01-02, who
// found the light's net through all of the water "a bit much", and the owner:
// on the sea floor only, and not on "the seafloor cross-section (i.e., the
// brown part)"). Under the nearest edge is the earth, cut through.
const Shape SAND_FAR = {{6425, 1101}, {6450, 1095}, {6500, 1085}, {6540, 1074}, {6575, 1077}, {6610, 1092}, {6675, 1095}, {6700, 1099}, {6750, 1090}, {6900, 1081}, {6965, 1076}, {7050, 1067}, {7090, 1067}, {7115, 1081}, {7150, 1087}, {7250, 1115}, {7265, 1120}};
const Shape SAND_NEAR = {{6440, 1140}, {6484, 1146}, {6508, 1140}, {6532, 1129}, {6556, 1121}, {6584, 1119}, {6620, 1125}, {6660, 1133}, {6700, 1139}, {6740, 1141}, {6776, 1142}, {6812, 1135}, {6848, 1127}, {6884, 1125}, {6916, 1126}, {6948, 1135}, {6980, 1143}, {7012, 1143}, {7044, 1135}, {7100, 1131}, {7132, 1136}, {7164, 1143}, {7220, 1149}, {7236, 1152}, {7265, 1135}};
// and the earth, cut through, at both seas: in front of the water, and dry
const Shape EARTH[] = {
	{{6394, 1232}, {6440, 1180}, {6484, 1146}, {6508, 1140}, {6532, 1129}, {6556, 1121}, {6584, 1119}, {6620, 1125}, {6660, 1133}, {6700, 1139}, {6740, 1141}, {6776, 1142}, {6812, 1135}, {6848, 1127}, {6884, 1125}, {6916, 1126}, {6948, 1135}, {6980, 1143}, {7012, 1143}, {7044, 1135}, {7100, 1131}, {7132, 1136}, {7164, 1143}, {7220, 1149}, {7236, 1152}, {7262, 1115}, {7290, 1075}, {7300, 1030}, {7325, 985}, {7360, 985}, {7360, 1330}, {6394, 1330}},
	{{296, 862}, {333, 875}, {346, 898}, {378, 907}, {355, 930}, {369, 953}, {398, 966}, {365, 994}, {355, 1030}, {296, 1039}},
	{{160, 1025}, {278, 1030}, {215, 1144}, {160, 1144}},
	{{573, 1207}, {596, 1175}, {669, 1144}, {742, 1128}, {851, 1125}, {887, 1098}, {1010, 1098}, {1010, 1330}, {672, 1373}, {647, 1327}, {640, 1287}, {613, 1233}, {580, 1221}}};
const int NO_MIST = 740; // lower than this no leaf is pale with distance, and what is pale is stone

// that shape filled in, in a picture half the background's size
void fill(std::vector<uint8_t>& in, int w, int h, const Shape& s, uint8_t with) {
	for (int y = 0; y < h; y++) {
		const float py = y * 2 + 1.0f;
		std::vector<float> cuts;
		for (size_t i = 0; i < s.size(); i++) {
			const auto& a = s[i];
			const auto& b = s[(i + 1) % s.size()];
			if ((a.second <= py) != (b.second <= py))
				cuts.push_back((a.first + (py - a.second) * (b.first - a.first) / (b.second - a.second)) / 2.0f);
		}
		std::sort(cuts.begin(), cuts.end());
		for (size_t i = 0; i + 1 < cuts.size(); i += 2)
			for (int x = std::max(0, (int)std::lround(cuts[i])); x < std::min(w, (int)std::lround(cuts[i + 1])); x++)
				in[(size_t)y * w + x] = with;
	}
}

// How surely each pixel is a leaf: green for its surroundings, and broken up.
// Worked out at half the background's size, in the boxes asked for; `ours` is
// Creatures 2's own background, where more is known of what is not one.
std::vector<uint8_t> findLeaves(const Image& rgb, const std::vector<Box>& where, bool ours) {
	const int W = rgb.width, H = rgb.height, w2 = W / 2, h2 = H / 2;
	std::vector<uint8_t> out((size_t)w2 * h2, 0), too(ours ? out.size() : 0, 0); // (too: where TURN_TOO is, and how vivid it is there, in hundredths)
	if (ours) {
		for (auto& c : TURN_TOO)
			fill(too, w2, h2, c.shape, (uint8_t)std::lround(c.vivid * 100));
		for (auto& s : WOOD)
			fill(too, w2, h2, s, 0);
	}
	// (in tiles, shared out over the processor's cores; a few at a time, as
	// the creatures' thinking wants the same threads)
	const int TILE = 256, EDGE = 14;
	for (const Box& b : where) {
		const int across = (b.x1 - b.x0 + TILE - 1) / TILE, down = (b.y1 - b.y0 + TILE - 1) / TILE, tiles = across * down;
		const int batch = (int)Workers::count() * 2;
		for (int first = 0; first < tiles; first += batch)
			Workers::each(std::min(batch, tiles - first), [&](size_t item) {
				const int left = b.x0 + (first + (int)item) % across * TILE, top = b.y0 + (first + (int)item) / across * TILE;
				const int x0 = std::max(0, left - EDGE), x1 = std::min(W, std::min(b.x1, left + TILE) + EDGE);
				const int y0 = std::max(0, top - EDGE), y1 = std::min(H, std::min(b.y1, top + TILE) + EDGE);
				const int w = x1 - x0, h = y1 - y0;
				if (w <= 0 || h <= 0)
					return;
				std::vector<float> green((size_t)w * h), rough((size_t)w * h), light((size_t)w * h), vivid(ours ? (size_t)w * h : 0);
				for (int y = 0; y < h; y++)
					for (int x = 0; x < w; x++) {
						const uint8_t* p = rgb.data.data() + ((size_t)(y + y0) * W + x + x0) * 3;
						const float r = p[0] / 255.0f, g = p[1] / 255.0f, bl = p[2] / 255.0f;
						const float hi = std::max({r, g, bl}), lo = std::min({r, g, bl});
						light[(size_t)y * w + x] = 0.3f * r + 0.59f * g + 0.11f * bl;
						green[(size_t)y * w + x] = g >= r * 0.97f && g > bl * 1.06f && hi - lo > 0.12f * std::max(hi, 1e-3f) && hi > 0.07f ? 1.0f : 0.0f;
						if (ours)
							vivid[(size_t)y * w + x] = green[(size_t)y * w + x] * (hi - lo) / std::max(hi, 1e-3f);
					}
				for (int y = 0; y < h; y++)
					for (int x = 0; x < w; x++) {
						const size_t i = (size_t)y * w + x;
						rough[i] = std::min(1.0f, 4 * (std::fabs(light[i] - light[y ? i - w : i]) + std::fabs(light[i] - light[x ? i - 1 : i])));
					}
				auto blur = [&](std::vector<float> a, int r) {
					std::vector<float> t(a.size());
					const float k = 1.0f / (2 * r + 1);
					for (int y = 0; y < h; y++) {
						float sum = 0;
						for (int x = -r; x < w; x++) {
							sum += x + r < w ? a[(size_t)y * w + x + r] : 0;
							if (x - r - 1 >= 0)
								sum -= a[(size_t)y * w + x - r - 1];
							if (x >= 0)
								t[(size_t)y * w + x] = sum * k;
						}
					}
					std::vector<float> sums(w, 0.0f);
					for (int y = -r; y < h; y++)
						for (int x = 0; x < w; x++) {
							sums[x] += y + r < h ? t[(size_t)(y + r) * w + x] : 0;
							if (y - r - 1 >= 0)
								sums[x] -= t[(size_t)(y - r - 1) * w + x];
							if (y >= 0)
								a[(size_t)y * w + x] = sums[x] * k;
						}
					return a;
				};
				const auto around = blur(green, 4), close = blur(green, 1), broken = blur(rough, 5);
				const auto vividness = ours ? blur(vivid, 4) : vivid;
				for (int y = std::max(top, 0); y < std::min({b.y1, top + TILE, h2 * 2}); y++)
					for (int x = std::max(0, left); x < std::min({b.x1, left + TILE, w2 * 2}); x++) {
						const size_t i = (size_t)(y - y0) * w + x - x0;
						float leaf = std::clamp((around[i] * std::min(1.0f, broken[i] * 3.5f) - 0.28f) / 0.25f, 0.0f, 1.0f) * std::min(1.0f, green[i] + close[i]);
						const uint8_t least = ours ? too[(size_t)(y / 2) * w2 + x / 2] : 0;
						const float v = ours ? vividness[i] / std::max(around[i], 0.05f) : 0;
						if (least) // (big leaves are smooth, and thin ones far apart)
							leaf = std::clamp((around[i] - 0.15f) / 0.25f, 0.0f, 1.0f) * std::min(1.0f, green[i] + close[i]) * smooth(least / 100.0f - 0.06f, least / 100.0f + 0.06f, v);
						else if (ours && leaf > 0) {
							if (y >= NO_MIST)
								leaf *= smooth(0.30f, 0.42f, v);
							for (auto& b : IVY)
								if (b.has((float)x, (float)y))
									leaf *= 1 - smooth(0.32f, 0.45f, v);
						}
						uint8_t& o = out[(size_t)(y / 2) * w2 + x / 2];
						o = std::max(o, (uint8_t)(leaf * 255));
					}
			});
	}
	return out;
}

// The background's map for the shaders, half its size: r depth under water
// (255 is 500 px down), g how far outdoors, b water, a leaves.
Image mapOf(MetaRoom* m) {
	Image map;
	const int W = (int)m->width(), H = (int)m->height();
	map.width = W / 2;
	map.height = H / 2;
	map.format = if_rgba32;
	map.data = shared_array<uint8_t>((size_t)map.width * map.height * 4);
	uint8_t* p = map.data.data();
	std::fill(p, p + (size_t)map.width * map.height * 4, (uint8_t)0);
	const int CELL = 8;
	// (on one core: it is some 15 ms' work, and took 20 shared out)
	for (int y = 0; y < map.height; y += CELL / 2)
		for (int x = 0; x < map.width; x += CELL / 2) {
			const int wx = (int)m->x() + x * 2, wy = (int)m->y() + y * 2;
			const uint8_t v = (uint8_t)(255 * std::clamp(SkyTint::outdoors(m, wx, wy, wx + CELL - 1, wy + CELL - 1), 0.0f, 1.0f));
			for (int yy = y; yy < std::min(map.height, y + CELL / 2); yy++)
				for (int xx = x; xx < std::min(map.width, x + CELL / 2); xx++)
					p[((size_t)yy * map.width + xx) * 4 + 1] = v;
		}
	// water: each column's spans, from its rooms of water
	struct Span {
		float top, foot;
		bool sky = false; // it meets the sky
	};
	std::vector<std::vector<Span>> spans(map.width);
	for (auto& r : m->rooms) {
		if (!r || r->type != 2)
			continue;
		const float across = std::max(1.0f, (float)r->x_right - (float)r->x_left);
		for (int x = 0; x < map.width; x++) {
			const float wx = (float)m->x() + x * 2 + 1, t = (wx - (float)r->x_left) / across;
			if (t < 0 || t >= 1)
				continue;
			spans[x].push_back({(float)r->y_left_ceiling + ((float)r->y_right_ceiling - (float)r->y_left_ceiling) * t,
				(float)r->y_left_floor + ((float)r->y_right_floor - (float)r->y_left_floor) * t});
		}
	}
	// (joined where they meet, or nearly: a sea is several rooms with gaps of
	// rock between them that the rooms leave out)
	const float GAP = 100;
	for (auto& c : spans) {
		std::sort(c.begin(), c.end(), [](const Span& a, const Span& b) { return a.top < b.top; });
		std::vector<Span> joined;
		for (auto& s : c)
			if (!joined.empty() && s.top <= joined.back().foot + GAP)
				joined.back().foot = std::max(joined.back().foot, s.foot);
			else
				joined.push_back(s);
		c = joined;
	}
	bool anySky = false;
	// the surface is where it is painted: the east sea's rooms start 40 px
	// under it, so up from a room's top to the sky, if that is near
	for (int x = 0; x < map.width; x++)
		for (auto& s : spans[x]) {
			const int wx = (int)m->x() + x * 2, top = (int)s.top;
			for (int y = top; y > top - 60; y--)
				if (SkyTint::isSky(m, wx, y - 1) == 1) {
					s.top = (float)y;
					s.sky = anySky = true;
					break;
				}
		}
	// how deep a place is counts from its sea's surface, not its own room's
	// roof: of all the columns that join, the level most of them have (the sky
	// stops short of the east sea along part of it, 38 px up). A pool indoors,
	// that meets the sky nowhere, gets neither sun nor rain: it is left out,
	// unless this background has no such sea at all.
	const float INDOORS = 1e9f;
	std::vector<std::vector<float>> surface(map.width);
	for (int x = 0; x < map.width; x++)
		surface[x].assign(spans[x].size(), -1.0f);
	for (int x0 = 0; x0 < map.width; x0++)
		for (size_t i0 = 0; i0 < spans[x0].size(); i0++) {
			if (surface[x0][i0] >= 0)
				continue;
			std::vector<std::pair<int, size_t>> sea{{x0, i0}};
			std::map<int, int> levels; // (to the nearest 4 px: how many columns)
			surface[x0][i0] = 0;
			bool open = !anySky;
			for (size_t k = 0; k < sea.size(); k++) {
				const auto [x, i] = sea[k];
				const Span s = spans[x][i];
				levels[(int)std::lround(s.top / 4)]++;
				open = open || s.sky;
				for (int beside : {x - 1, x + 1})
					if (beside >= 0 && beside < map.width)
						for (size_t j = 0; j < spans[beside].size(); j++)
							if (surface[beside][j] < 0 && s.top < spans[beside][j].foot && spans[beside][j].top < s.foot) {
								surface[beside][j] = 0;
								sea.push_back({beside, j});
							}
			}
			const int level = std::max_element(levels.begin(), levels.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
			for (auto& [x, i] : sea)
				surface[x][i] = open ? (float)level * 4 : INDOORS;
		}
	// (from that level down: under the dock the rooms start in the air, and
	// the rings of the rain were drawn there, over the sky: late, 2027-01-01)
	for (int x = 0; x < map.width; x++)
		for (size_t i = 0; i < spans[x].size(); i++)
			for (int y = surface[x][i] == INDOORS ? map.height : std::max(0, (int)(std::max(spans[x][i].top, surface[x][i]) - m->y()) / 2); y < std::min(map.height, (int)(spans[x][i].foot - m->y()) / 2); y++) {
				uint8_t* q = p + ((size_t)y * map.width + x) * 4;
				q[0] = (uint8_t)std::clamp((y * 2 + (float)m->y() - surface[x][i]) * 0.5f, 0.0f, 255.0f);
				q[2] = 255;
			}
	if (eden(m)) {
		std::vector<uint8_t> earth((size_t)map.width * map.height, 0);
		for (auto& s : EARTH)
			fill(earth, map.width, map.height, s, 1);
		for (size_t i = 0; i < earth.size(); i++)
			if (earth[i])
				p[i * 4] = p[i * 4 + 2] = 0;
		auto at = [](const Shape& line, float x) { // how high it is there
			for (size_t i = 1; i < line.size(); i++)
				if (x < line[i].first)
					return line[i - 1].second + (line[i].second - line[i - 1].second) * (x - line[i - 1].first) / (line[i].first - line[i - 1].first);
			return (float)line.back().second;
		};
		for (int x = SAND_NEAR.front().first / 2; x < SAND_NEAR.back().first / 2; x++) {
			const float far = at(SAND_FAR, x * 2 + 1.0f), near = at(SAND_NEAR, x * 2 + 1.0f);
			for (int y = (int)far / 2; y * 2 + 1 < near; y++)
				if (uint8_t* q = p + ((size_t)y * map.width + x) * 4; q[2])
					q[3] = (uint8_t)std::clamp((y * 2 + 1 - far) / (near - far) * 255, 0.0f, 255.0f);
		}
	}
	return map;
}

struct Made {
	std::string background;
	Image map;
	std::future<std::vector<uint8_t>> leaves;
	std::shared_ptr<std::atomic<int>> leavesMs = std::make_shared<std::atomic<int>>(0);
	bool sent = false;
} s_made;

// ---- snow by slope ----

fs::path snowMapFile() {
	if (const char* f = devenv("OPENC2E_SNOW_MAP")) // developer aid: a map to try
		return f;
	return findZeeturesArtFile("snow/eden.png");
}

// How light Creatures 2's own painting is, in cells of 261x250 px down to
// y 2000: what the map was made for. A world that comes with another painting
// of the same size must not get this one's snow.
const uint8_t PAINTING[8][32] = {
	{136, 133, 133, 132, 105, 83, 55, 70, 95, 102, 102, 103, 106, 116, 129, 119, 112, 117, 123, 118, 121, 124, 123, 124, 121, 123, 123, 122, 120, 125, 123, 137},
	{142, 167, 168, 162, 149, 78, 74, 79, 96, 109, 120, 143, 123, 134, 131, 132, 131, 115, 115, 146, 146, 148, 96, 137, 147, 148, 149, 136, 136, 126, 45, 128},
	{124, 157, 160, 156, 138, 56, 58, 68, 86, 98, 115, 111, 103, 106, 78, 85, 80, 81, 97, 122, 110, 115, 84, 105, 144, 153, 162, 133, 69, 50, 28, 129},
	{48, 57, 57, 52, 44, 38, 35, 30, 57, 125, 115, 93, 118, 101, 72, 50, 62, 88, 85, 68, 75, 92, 56, 56, 75, 75, 98, 97, 44, 8, 4, 47},
	{40, 29, 28, 33, 35, 34, 37, 31, 34, 90, 89, 50, 61, 64, 32, 32, 32, 24, 31, 33, 32, 33, 47, 54, 48, 58, 71, 68, 34, 14, 10, 14},
	{47, 44, 28, 48, 53, 41, 65, 56, 53, 91, 104, 50, 68, 72, 57, 60, 106, 67, 41, 28, 30, 41, 56, 40, 27, 25, 42, 38, 15, 10, 17, 28},
	{20, 39, 41, 42, 39, 44, 40, 48, 46, 69, 89, 69, 68, 71, 55, 74, 74, 54, 35, 45, 32, 37, 39, 34, 42, 36, 28, 11, 14, 25, 5, 14},
	{18, 22, 38, 33, 39, 39, 44, 38, 65, 34, 81, 193, 79, 70, 37, 45, 54, 42, 64, 52, 53, 45, 30, 18, 34, 22, 20, 22, 68, 67, 30, 26},
};

// (read as snow is on its way and let go of once it has melted: it is some
// 40 MB of the card's memory)
struct Snow {
	std::future<std::shared_ptr<SnowMap>> reading;
	std::shared_ptr<SnowMap> map;
	bool failed = false; // the file is damaged
	std::weak_ptr<creaturesImage> asked; // the background last looked at
	bool ours = false; // and whether it is the painting the map was made for
} s_snow;

// developer aid: OPENC2E_DUMP_SNOW_PLACES=file writes what a map of the snow
// is made from: the background as raw RGB, then a byte for each pixel (1 sky,
// 2 water, 4 rain and snow fall there), then one for how far outdoors it is
void dumpPlaces(MetaRoom* m, const Image& picture) {
	static const char* file = devenv("OPENC2E_DUMP_SNOW_PLACES");
	if (!file)
		return;
	const Image rgb = ImageUtils::ToRGB24(picture);
	const int W = rgb.width, H = rgb.height;
	std::vector<uint8_t> places((size_t)W * H), outdoors((size_t)W * H);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const int wx = (int)m->x() + x, wy = (int)m->y() + y;
			places[(size_t)y * W + x] = (uint8_t)((SkyTint::isSky(m, wx, wy) == 1) | (s_made.map.data.data()[((size_t)(y / 2) * s_made.map.width + x / 2) * 4 + 2] ? 2 : 0) | (Weather::openSky((float)wx, (float)wy) ? 4 : 0));
			outdoors[(size_t)y * W + x] = s_made.map.data.data()[((size_t)(y / 2) * s_made.map.width + x / 2) * 4 + 1];
		}
	std::ofstream out(fs::path(file), std::ios::binary);
	out.write((const char*)rgb.data.data(), (std::streamsize)W * H * 3);
	out.write((const char*)places.data(), (std::streamsize)places.size());
	out.write((const char*)outdoors.data(), (std::streamsize)outdoors.size());
	fmt::print("* Picture effects: {}x{} written to {}\n", W, H, file);
	file = nullptr;
}

// the drums: Creatures 2's, and Creatures 1's in Old Albia
bool drum(Agent* a) {
	return a->family == 2 && ((a->genus == 13 && a->species == 16) || (a->genus == 9 && a->species == 439));
}

// Drums that were struck: how many ticks it has snowed on each since. Not in
// the save: a world loaded in the snow has its drums capped again.
struct Struck {
	unsigned int seen = 0;
	float snowed = 0;
};
std::map<int, Struck> s_struck; // by UNID

float gatheredOn(Agent* a) {
	auto it = s_struck.find(a->getUNID());
	if (it == s_struck.end())
		return 1;
	Struck& s = it->second;
	if (world.tickcount > s.seen && Weather::on() && Weather::spell() == Weather::SNOW)
		s.snowed += (float)(world.tickcount - s.seen);
	s.seen = world.tickcount;
	const float g = gathered(s.snowed);
	if (g >= 1)
		s_struck.erase(it);
	return g;
}

void snowFrame(MetaRoom* m) {
	if (const auto background = m->getCurrentBackground(); snowMapHere() && s_snow.asked.lock() != background) {
		s_snow.asked = background;
		s_snow.ours = eden(m) && paintingLikeness(background->images[0]) > 0.85f;
		if (eden(m) && !s_snow.ours)
			fmt::print("* Picture effects: not the painting the snow's map is for, so snow lies along the ground\n");
	}
	const float depth = snowLies() && eden(m) ? Weather::frostNow() : 0.0f;
	const bool coming = snowLies() && eden(m) && (depth > 0 || (Weather::on() && Weather::spell() == Weather::SNOW));
	if (!coming) {
		s_struck.clear();
		if (s_snow.map)
			get_backend()->setSnowMap(0, 0, nullptr);
		s_snow.map = nullptr;
		return;
	}
	if (!s_snow.map && !s_snow.failed) {
		if (!s_snow.reading.valid())
			s_snow.reading = std::async(std::launch::async, [file = snowMapFile()]() -> std::shared_ptr<SnowMap> {
				try {
					FileReader in(file);
					auto pictures = ReadPngFile(in);
					return pictures.empty() ? nullptr : std::make_shared<SnowMap>(readSnowMap(pictures[0]));
				} catch (const std::exception& e) {
					fmt::print("* Picture effects: the snow's map cannot be read ({})\n", e.what());
					return nullptr;
				}
			});
		if (s_snow.reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
			return;
		s_snow.map = s_snow.reading.get();
		if (!s_snow.map || s_snow.map->w != (int)m->width() || s_snow.map->h > (int)m->height()) {
			fmt::print("* Picture effects: the snow's map is damaged, so snow lies along the ground\n");
			s_snow.map = nullptr;
			s_snow.failed = true;
			return;
		}
		get_backend()->setSnowMap(s_snow.map->w, s_snow.map->h, s_snow.map->look.data());
		s_snow.map->look = {};
		fmt::print("* Picture effects: the snow's map is ready\n");
	}
	if (s_snow.map)
		g_effects.snow = depth;
}

// the surface of Eden's two seas: under it, and in the rock and the caves
// beside them, no snow falls (late, 2027-01-02: "snow falls on some surfaces
// in the water and in this cave")
int noSnowUnder(float x) {
	return x < 1500 ? 684 : x >= 6300 ? 694 : 1 << 20;
}

// how far out in the snow an object stands, 0-4: what stands still, or goes
// up and down on a rope, and is not alive
int snowOn(Agent* a) {
	if (g_effects.snow <= 0 || !s_snow.map || a->carriedby || a->invehicle || dynamic_cast<CreatureAgent*>(a) || dynamic_cast<Bubble*>(a))
		return 0;
	const bool plant = a->family == 1 || (a->family == 2 && a->genus == 3) || a->category == 4 || a->category == 24;
	// (and the drums, the buttons that call a lift, and eggs: late, 2027-01-02)
	const bool also = drum(a) || dynamic_cast<CallButton*>(a) || (a->family == 2 && a->genus == 5);
	const bool critter = a->family == 2 && a->genus >= 13 && a->genus <= 20 && !also;
	if (critter || !(plant || also || a->family == 3) || a->getWidth() < 10 || (a->getHeight() > 400 && a->getWidth() < 80)) // (the last: a lift's ropes, which go down into the ground)
		return 0;
	if (auto* part = dynamic_cast<SpritePart*>(a->part(0)); part && part->getSprite() && part->getSprite()->getName() == "dung")
		return 0; // (the earth cut away in front of the caves: its top edge is not the ground's)
	MetaRoom* m = world.map->metaRoomAt((unsigned int)std::max(0.0f, a->x), (unsigned int)std::max(0.0f, a->y));
	if (!m || !eden(m))
		return 0;
	const int x = (int)(a->x - m->x()), y = (int)(a->y - m->y());
	if (y >= noSnowUnder((float)x))
		return 0;
	return s_snow.map->exposed(x, y, x + (int)a->getWidth(), y + (int)a->getHeight());
}

// makes the map for this background, and the leaves in it on another thread
// (about a tenth of a second's work): they join it when they are ready
void prepare(MetaRoom* m) {
	auto bkgd = m->getCurrentBackground();
	if (!bkgd || bkgd->images.empty() || SkyTint::outdoors(m, (int)m->x(), (int)m->y(), (int)m->x() + 1, (int)m->y() + 1) < 0)
		return; // (the sky is not traced yet: it is as the world is first drawn)
	if (s_made.background != bkgd->getName()) {
		if (s_made.leaves.valid())
			s_made.leaves.wait();
		const auto t0 = std::chrono::steady_clock::now();
		s_made = {};
		s_made.background = bkgd->getName();
		s_made.map = mapOf(m);
		std::vector<Box> where{{0, 0, (int)m->width(), (int)m->height()}};
		if (eden(m))
			where.assign(std::begin(LOOK), std::end(LOOK));
		s_made.leaves = std::async(std::launch::async, [picture = bkgd->images[0], where, ours = eden(m), ms = s_made.leavesMs] {
			const auto from = std::chrono::steady_clock::now();
			auto found = findLeaves(ImageUtils::ToRGB24(picture), where, ours);
			*ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count();
			return found;
		});
		get_backend()->setEffectsMap(s_made.map);
		fmt::print("* Picture effects: the background's map in {} ms\n", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
	} else if (s_made.leaves.valid() && s_made.leaves.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
		const auto leaves = s_made.leaves.get();
		const bool ours = eden(m);
		size_t n = 0;
		std::vector<uint8_t> turns;
		if (ours) {
			const int w = s_made.map.width, h = s_made.map.height;
			turns.assign((size_t)w * h, 0);
			for (auto& s : TURNS)
				fill(turns, w, h, s, 1);
			for (auto& s : STAYS)
				fill(turns, w, h, s, 0);
			for (auto& b : SHELTERED)
				fill(turns, w, h, boxed(b.x0, b.y0, b.x1, b.y1), 0);
			for (auto& c : TURN_TOO)
				fill(turns, w, h, c.shape, 1);
			for (auto& s : WOOD)
				fill(turns, w, h, s, 0);
		}
		for (int y = 0; y < s_made.map.height; y++)
			for (int x = 0; x < s_made.map.width; x++) {
				const size_t i = (size_t)y * s_made.map.width + x;
				if (s_made.map.data.data()[i * 4 + 2]) // (under water: the sand)
					continue;
				const bool may = ours ? turns[i] != 0 : s_made.map.data.data()[i * 4 + 1] > 128;
				s_made.map.data.data()[i * 4 + 3] = may ? leaves[i] : 0;
				n += may && leaves[i] > 128;
			}
		get_backend()->setEffectsMap(s_made.map);
		fmt::print("* Picture effects: leaves found, {} px, in {} ms\n", n * 4, s_made.leavesMs->load());
	}
}

} // namespace

bool paintedLeavesTurn(int x, int y) {
	std::vector<uint8_t> in(1, 0);
	auto here = [&](Shape s, uint8_t with) {
		for (auto& p : s)
			p = {p.first - x, p.second - y};
		fill(in, 1, 1, s, with);
	};
	for (auto& s : TURNS)
		here(s, 1);
	for (auto& s : STAYS)
		here(s, 0);
	for (auto& b : SHELTERED)
		here(boxed(b.x0, b.y0, b.x1, b.y1), 0);
	for (auto& c : TURN_TOO)
		here(c.shape, 1);
	for (auto& s : WOOD)
		here(s, 0);
	return in[0] != 0;
}

bool on(Which w) {
	if (s_on[w] < 0)
		s_on[w] = readPlayerSetting(KEYS[w]) != "0";
	return s_on[w] > 0;
}

void set(Which w, bool on) {
	s_on[w] = on;
	writePlayerSetting(KEYS[w], on ? "1" : "0");
}

static int s_frameRate = -1;

int frameRate() {
	if (s_frameRate < 0) {
		const std::string saved = readPlayerSetting("effect-frame-rate");
		s_frameRate = saved.empty() ? 30 : std::clamp(atoi(saved.c_str()), 0, 60);
	}
	return s_frameRate;
}

void setFrameRate(int rate) {
	s_frameRate = std::max(0, rate);
	writePlayerSetting("effect-frame-rate", std::to_string(s_frameRate));
}

float stepped(float seconds, int rate) {
	return rate > 0 ? std::floor(seconds * rate + 0.001f) / rate : seconds;
}

bool gaveUp() {
	return readPlayerSetting("effects-starting") == "failed";
}

void tryAgain() {
	writePlayerSetting("effects-starting", "");
}

static bool s_trying = false;

void ask(Backend* b) {
	if (!on(LEAVES) && !on(WATER) && !on(GLOW) && !on(SHARP) && !(on(SNOW) && snowMapHere()))
		return;
	// (written down before the try and cleared once it has worked, so that a
	// graphics driver that ends the program does so once)
	const std::string was = readPlayerSetting("effects-starting");
	if (was == "1")
		writePlayerSetting("effects-starting", "failed");
	if (!was.empty()) {
		fmt::print("* Picture effects: left out, as the program ended while starting them last time\n");
		return;
	}
	writePlayerSetting("effects-starting", "1");
	s_trying = true;
	b->askEffects();
}

void survived() {
	if (s_trying)
		writePlayerSetting("effects-starting", "");
	s_trying = false;
}

Autumn autumnAt(int season, float days) {
	switch (season) {
		case 2: return {smooth(0.2f, 2.4f, days), 0};
		case 3: return {1, smooth(0, 2.5f, days)};
		case 0: return {1 - smooth(0, 1.5f, days), 1};
		default: return {0, 0};
	}
}

WaterLight waterLightAt(int timeofday, float through) {
	static const WaterLight lights[5] = {
		{{1.30f, 0.98f, 0.80f}, 0.60f, 0.85f, 0, 1.45f, 0.02f}, // dawn
		{{1.08f, 1.00f, 0.90f}, 0.90f, 1.00f, 0, 1.15f, 0}, // morning
		{{1.00f, 1.00f, 1.00f}, 1.00f, 1.00f, 0, 1.00f, 0}, // afternoon
		{{1.55f, 0.92f, 0.50f}, 0.65f, 0.95f, 0, 1.45f, 0.05f}, // evening
		{{0.80f, 0.95f, 1.10f}, 0.50f, 0.70f, 0, 1.60f, 0.10f}, // night
	};
	WaterLight l = lights[std::clamp(timeofday, 0, 4)];
	// (the sun crosses the sky from dawn to evening, the moon in the night)
	const float gone = timeofday == 4 ? through : (timeofday + through) / 4;
	l.slant = (timeofday == 4 ? 0.7f : 1.1f) * (1 - 2 * std::clamp(gone, 0.0f, 1.0f));
	return l;
}

WaterWeather waterWeatherAt(int spell, float mix, float frost) {
	static const WaterWeather weathers[Weather::SPELL_COUNT] = {
		{1.00f, 1.00f, 1.0f, 0.00f, 0.00f}, // clear
		{0.80f, 0.55f, 1.1f, 0.10f, 0.35f}, // light showers
		{0.60f, 0.20f, 1.3f, 0.25f, 0.65f}, // showers
		{0.40f, 0.00f, 1.9f, 0.75f, 0.85f}, // thunderstorm
		{0.35f, 0.00f, 1.6f, 0.55f, 1.00f}, // torrential rain
		{0.45f, 0.00f, 0.6f, 0.00f, 0.00f}, // fog
		{0.55f, 0.20f, 0.7f, 0.00f, 0.00f}, // snow
		{1.25f, 1.35f, 0.8f, 0.00f, 0.00f}, // heatwave
		{0.85f, 0.60f, 2.2f, 1.00f, 0.00f}, // windstorm
	};
	WaterWeather w = weathers[Weather::CLEAR];
	const WaterWeather& to = weathers[std::clamp(spell, 0, Weather::SPELL_COUNT - 1)];
	mix = std::clamp(mix, 0.0f, 1.0f);
	for (float WaterWeather::*part : {&WaterWeather::ripples, &WaterWeather::rays, &WaterWeather::speed, &WaterWeather::chop, &WaterWeather::patter})
		w.*part += (to.*part - w.*part) * mix;
	const float ice = smooth(0.3f, 1.0f, frost);
	w.ripples *= 1 - 0.45f * ice;
	w.rays *= 1 - ice;
	w.speed *= 1 - 0.65f * ice;
	w.chop *= 1 - ice;
	w.patter *= 1 - ice;
	return w;
}

// now: this time of day's, the last one's fading into it as the sky's does
static WaterLight waterLightNow() {
	const auto [from, to, f] = SkyTint::currentFade();
	const float through = (world.worldtickcount % 3600) / 3600.0f;
	WaterLight b = waterLightAt(to, through);
	if (f >= 1 || from < 0 || from == to)
		return b;
	const WaterLight a = waterLightAt(from, 1);
	for (int i = 0; i < 3; i++)
		b.color[i] = a.color[i] + (b.color[i] - a.color[i]) * f;
	b.ripples = a.ripples + (b.ripples - a.ripples) * f;
	b.fade = a.fade + (b.fade - a.fade) * f;
	b.own = a.own + (b.own - a.own) * f;
	b.rays = a.rays + (b.rays - a.rays) * f;
	if (from == 4 || to == 4) { // the sun and the moon change places: one's rays go before the other's come
		b.rays *= std::fabs(2 * f - 1);
		if (f < 0.5f)
			b.slant = a.slant;
	}
	return b;
}

void frame(MetaRoom* m, int camx, int camy, int w, int h, float zoom) {
	g_effects.leaves = g_effects.water = g_effects.glow = g_effects.snow = 0;
	g_effects.sharp = zoom > 1 && get_backend()->effectsReady() && on(SHARP);
	static int frames = 0;
	if (++frames == 30)
		survived();
	if (engine.version == 2 && world.season == 2 && world.dayofseason >= 2)
		Achievements::note("leaf_fall");
	if (!get_backend()->effectsReady() || !m || engine.version != 2)
		return;
	prepare(m);
	if (s_made.map.width == 0)
		return;
	if (on(LEAVES)) {
		Autumn a = autumnAt((int)world.season, world.dayofseason + (world.timeofday + (world.worldtickcount % 3600) / 3600.0f) / 5.0f);
		if (const char* s = devenv("OPENC2E_AUTUMN")) // developer aid: how far they have turned, and browned
			sscanf(s, "%f,%f", &a.turned, &a.browned);
		g_effects.leaves = a.turned;
		g_effects.browned = a.browned;
	}
	dumpPlaces(m, m->getCurrentBackground()->images[0]);
	snowFrame(m);
	const float vx = (float)(camx - (int)m->x()), vy = (float)(camy - (int)m->y());
	if (on(WATER)) {
		// (only where there is any in view)
		for (auto& r : m->rooms) {
			if (!r || r->type != 2 || (float)r->y_left_ceiling - 60 > camy + h || (float)r->y_left_floor < camy)
				continue;
			for (int k : {-1, 0, 1})
				if ((float)r->x_left + k * (float)m->width() < camx + w && (float)r->x_right + k * (float)m->width() > camx)
					g_effects.water = 1;
		}
	}
	g_effects.glow = on(GLOW) ? 1.0f : 0.0f;
	g_effects.viewx = vx;
	g_effects.viewy = vy;
	const WaterWeather weather = waterWeatherAt(Weather::on() ? Weather::spell() : Weather::CLEAR, Weather::mixNow(), Weather::frostNow());
	{
		// (a clock of its own, which the wind hurries: were the time itself
		// multiplied, all of it would leap as the wind rose)
		static float last = 0, clock = 0;
		const float now = stepped(((float)(world.worldtickcount % 36000) + engine.tickFraction()) * 0.1f, frameRate());
		clock = std::fmod(clock + std::clamp(now - last, 0.0f, 1.0f) * weather.speed, 3600.0f);
		last = now;
		g_effects.seconds = clock;
	}
	if (g_effects.water > 0) {
		const WaterLight l = waterLightNow();
		g_effects.sun = {l.color[0], l.color[1], l.color[2], l.ripples * weather.ripples};
		g_effects.rays = {l.slant, l.rays * weather.rays, l.fade, l.own};
		g_effects.sky = {weather.chop, weather.patter, 0, 0};
		g_effects.surface = (float)m->height();
		for (auto& r : m->rooms)
			if (r && r->type == 2)
				g_effects.surface = std::min(g_effects.surface, (float)r->y_left_ceiling - m->y());
	}
	const auto c = SkyTint::currentLight();
	g_effects.dark = std::clamp((3.0f - c[0] - c[1] - c[2]) / 3.0f / 0.55f, 0.0f, 1.0f);
	g_effects.keep.clear();
	if (g_effects.water > 0 || g_effects.glow > 0)
		for (auto& a : world.agents)
			if (a && !a->isDying() && dynamic_cast<Bubble*>(a.get()) && g_effects.keep.size() < 16)
				for (int k : {0, 1, -1}) {
					const float x = a->x - camx + k * (float)m->width(), y = a->y - camy;
					if (x < w && x + a->getWidth() > 0 && y < h && y + a->getHeight() > 0) {
						g_effects.keep.push_back({x - 1, y - 1, x + a->getWidth() + 1, y + a->getHeight() + 1});
						break;
					}
				}
}

bool snowMapHere() {
	static const bool here = [] { const fs::path f = snowMapFile(); std::error_code ec; return !f.empty() && fs::exists(f, ec); }();
	return here && !s_snow.failed;
}

bool snowLies() {
	return on(SNOW) && snowMapHere() && s_snow.ours && engine.version == 2 && get_backend()->effectsReady();
}

float paintingLikeness(const Image& picture) {
	const int W = 8352, H = 2000;
	if (picture.width != W || picture.height < H)
		return 0;
	int same = 0;
	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 32; c++) {
			int sum = 0, n = 0;
			for (int y = r * H / 8 + 4; y < (r + 1) * H / 8; y += 8)
				for (int x = c * W / 32 + 4; x < (c + 1) * W / 32; x += 8, n++) {
					const Color p = ImageUtils::GetPixelColor(picture, x, y);
					sum += (p.r * 3 + p.g * 6 + p.b) / 10;
				}
			same += std::abs(sum / n - PAINTING[r][c]) <= 8;
		}
	return same / 256.0f;
}

SnowMap readSnowMap(const Image& picture) {
	SnowMap s;
	if (picture.format != if_rgba32 || picture.width <= 0 || picture.height <= 0)
		return s;
	const int w = picture.width, h = picture.height, CELL = 8, ow = (w + CELL - 1) / CELL, oh = (h + CELL - 1) / CELL;
	s.w = w;
	s.h = h;
	s.look.resize((size_t)w * h * 2);
	s.open.assign((size_t)ow * oh, 0);
	const uint8_t* p = picture.data.data();
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++, p += 4) {
			uint8_t* q = s.look.data() + ((size_t)y * w + x) * 2;
			q[0] = p[0];
			q[1] = p[1];
			uint8_t& o = s.open[(size_t)(y / CELL) * ow + x / CELL];
			o = std::max(o, p[2]);
		}
	return s;
}

int SnowMap::exposed(int x0, int y0, int x1, int y1) const {
	if (w <= 0 || x1 <= x0 || y1 <= y0)
		return 0;
	// (its upper third, sampled: a tall thing's foot may stand in a hollow)
	const int ow = (w + 7) / 8, foot = y0 + std::max(1, (y1 - y0) / 3);
	int sum = 0, n = 0;
	for (int y = std::max(0, y0); y < std::min(foot, h); y += 8)
		for (int x = x0; x < x1; x += 8, n++)
			sum += open[(size_t)(y / 8) * ow + ((x % w + w) % w) / 8];
	return n ? (int)std::lround(sum / (float)n / 255 * 4) : 0;
}

// a picture cut out of the background, rock and all, so that the water in it
// can move: nothing in it is see-through, and its edges are the background's own
static bool pieceOfBackground(Agent* a, MetaRoom* m) {
	auto* part = dynamic_cast<SpritePart*>(a->part(0));
	if (!part || !part->getSprite() || a->getWidth() < 40 || a->getHeight() < 40)
		return false;
	static std::map<std::pair<std::string, unsigned int>, bool> known;
	auto& sprite = *part->getSprite();
	const unsigned int first = part->getFirstImg();
	if (first >= sprite.numframes())
		return false;
	const auto [at, fresh] = known.try_emplace({sprite.getName(), first}, false);
	if (!fresh)
		return at->second;
	const Image image = sprite.getImageForFrame(first);
	bool whole = true;
	for (int y = 0; y < image.height && whole; y += 3)
		for (int x = 0; x < image.width && whole; x += 3) {
			const Color c = ImageUtils::GetPixelColor(image, x, y);
			whole = c.a > 0 && (c.r || c.g || c.b); // (pure black is see-through)
		}
	auto bkgd = m->getCurrentBackground();
	if (!whole || !bkgd || bkgd->images.empty())
		return at->second;
	const Image& ground = bkgd->images[0];
	int edge = 0, same = 0;
	const auto compare = [&](int x, int y) {
		const int gx = (int)(a->x - m->x()) + x, gy = (int)(a->y - m->y()) + y;
		if (gx < 0 || gy < 0 || gx >= (int)ground.width || gy >= (int)ground.height)
			return;
		const Color c = ImageUtils::GetPixelColor(image, x, y), g = ImageUtils::GetPixelColor(ground, gx, gy);
		edge++;
		same += std::abs(c.r - g.r) + std::abs(c.g - g.g) + std::abs(c.b - g.b) < 40;
	};
	for (int x = 0; x < image.width; x += 2)
		compare(x, 0), compare(x, image.height - 1);
	for (int y = 0; y < image.height; y += 2)
		compare(0, y), compare(image.width - 1, y);
	return at->second = edge && same * 2 > edge;
}

static bool leafy(Agent* a);
// a plant that grows, withers, or walks about, and not scenery: it turns brown
// in its own pictures, so autumn leaves its colors alone (late, 2027-01-01);
// snow still lies on it
static bool grows(Agent* a) {
	return a->category == 4 || a->category == 24;
}

// a piece of Creatures 2's background drawn again in front of creatures, in
// the very place it was cut from: its leaves turn where the background's do
static bool cutout(Agent* a, MetaRoom* m) {
	if (!m || a->family != 1 || !eden(m))
		return false;
	auto* part = dynamic_cast<SpritePart*>(a->part(0));
	if (!part || !part->getSprite())
		return false;
	const std::string& name = part->getSprite()->getName();
	return name == "hall" || name == "fore" || name == "brig";
}

void drawing(Agent* a) {
	g_effects.greens = a && (g_effects.leaves > 0 || g_effects.snow > 0) && leafy(a) ? (a->category == 4 ? 2 : 1) : 0;
	g_effects.grows = g_effects.greens && grows(a);
	g_effects.exposed = a ? snowOn(a) : 0;
	g_effects.piece = 0;
	g_effects.share = g_effects.exposed && !s_struck.empty() && drum(a) ? gatheredOn(a) : 1;
	MetaRoom* m = a && (g_effects.exposed || g_effects.leaves > 0) ? world.map->metaRoomAt((unsigned int)std::max(0.0f, a->x), (unsigned int)std::max(0.0f, a->y)) : nullptr;
	if (!g_effects.greens && g_effects.leaves > 0 && a && cutout(a, m))
		g_effects.greens = 3;
	if (m && (g_effects.exposed || g_effects.greens == 3)) {
		g_effects.piece = pieceOfBackground(a, m) ? 1 : a->family == 1 || a->category == 3 ? 2 : 0;
		g_effects.piecex = std::floor(a->x - m->x());
		g_effects.piecey = std::floor(a->y - m->y());
		g_effects.under = (float)noSnowUnder(g_effects.piecex) - g_effects.piecey;
	}
	g_effects.drawing = (g_effects.greens && !(g_effects.grows && g_effects.snow <= 0)) || g_effects.exposed ? 2 : 0;
}

float gathered(float snowed) {
	return std::clamp((snowed - 50) / 900, 0.0f, 1.0f); // (bare for five seconds, whole again after a minute and a half of snowfall)
}

void struck(Agent* thing, const std::string& sound) {
	if (!thing || sound.size() < 3 || !drum(thing) || !snowOn(thing))
		return;
	std::string s = sound.substr(0, 3);
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	if (s != "dru" && s != "drm")
		return;
	if (gatheredOn(thing) * g_effects.snow > 0.08f)
		Spray::snowOff(thing);
	s_struck[thing->getUNID()] = {world.tickcount, 0};
}

bool turns(Agent* a) {
	return g_effects.leaves > 0 && leafy(a) && !grows(a);
}

void listLeafy() {
	for (auto& a : world.agents)
		if (a && !a->isDying() && !dynamic_cast<CreatureAgent*>(a.get()) && (leafy(a.get()) || a->family == 1 || snowOn(a.get()))) {
			auto* part = dynamic_cast<SpritePart*>(a->part(0));
			fmt::print("{}LEAFY {} {} {} at {:.0f},{:.0f} {}x{} sprite {} category {} in the snow {}{}\n", leafy(a.get()) ? "* " : "* NOT ", a->family, a->genus, a->species, a->x, a->y, a->getWidth(), a->getHeight(),
				part && part->getSprite() ? part->getSprite()->getName() : "-", a->category, snowOn(a.get()), dynamic_cast<CallButton*>(a.get()) ? ", calls a lift" : "");
		}
}

static bool leafy(Agent* a) {
	if (!a || a->carriedby || a->invehicle || dynamic_cast<CreatureAgent*>(a))
		return false;
	// plants, scenery (foliage in front), and the waterfalls' and trees'
	// pictures, which carry leaves; not what flies, crawls or swims
	const bool kind = a->family == 1 || (a->family == 2 && a->genus == 3) || a->category == 4 || a->category == 24;
	if (!kind || (a->family == 2 && a->genus >= 13 && a->genus <= 20) || a->getWidth() < 10)
		return false;
	if (auto* part = dynamic_cast<SpritePart*>(a->part(0)); part && part->getSprite()) {
		const std::string& name = part->getSprite()->getName();
		if (name == "hall" || name == "zths")
			return false; // (the jungle's glass tubes, scenery like the foliage)
		// pieces of the background drawn again in front of creatures: ivy,
		// ferns, rope, and stone (see cutout()), and one shrub, at the
		// bridge's west end
		if (a->family == 1 && (name == "fore" || name == "cut_" || (name == "brig" && part->getCurrentSprite() != 9)))
			return false;
		if (name == "spid")
			return false; // (a web)
	}
	MetaRoom* m = world.map->metaRoomAt((unsigned int)std::max(0.0f, a->x), (unsigned int)std::max(0.0f, a->y));
	if (!m)
		return false;
	const float x = a->x - m->x() + a->getWidth() / 2, y = a->y - m->y() + a->getHeight() / 2;
	if (eden(m))
		for (auto& b : SHELTERED)
			if (b.has(x, y))
				return false;
	if (eden(m) && x > LOOK[1].x1 && a->category != 4 && a->category != 24)
		return false; // (the temple's stones, and its bell, are a little green)
	if (eden(m))
		return JUNGLE.has(x, y) || (SURFACE.has(x, y) && SkyTint::outdoors(m, (int)a->x, (int)a->y, (int)(a->x + a->getWidth()), (int)(a->y + a->getHeight())) > 0.5f);
	return SkyTint::outdoors(m, (int)a->x, (int)a->y, (int)(a->x + a->getWidth()), (int)(a->y + a->getHeight())) > 0.5f;
}

} // namespace PictureEffects
