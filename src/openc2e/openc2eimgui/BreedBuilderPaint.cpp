// What the Breed Builder paints into a breed's pictures, part by part: a
// colour, and a pattern over it (stars, lightning, spots, stripes) with a
// colour, opacity, and size of its own (late, 2027-01-02).
//
// A hand is not a picture of its own: it is the end of the lower arm's. Where
// it begins is told from its pictures, so it can have a colour of its own, or
// keep its own skin while the arm is painted.
//
// A pattern is laid out along the part, from the joint it hangs by to its
// other end, and worked out again for every picture of it: so it stays where
// it is on a leg as the leg swings, and no picture is ever bent or stretched.

#include "BreedBuilderInternal.h"
#include "fileformats/ImageUtils.h"

#include <algorithm>
#include <cmath>

namespace Openc2eImgui::Builder {

namespace {

const float PI = 3.14159265f;

float Luma(const uint8_t* p) {
	return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
}
float Smooth(float t) {
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3 - 2 * t);
}
uint32_t Mixed(uint32_t a, uint32_t b, uint32_t c) {
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
	h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
	h = (h ^ (h >> 12)) * 0x297A2D39u;
	return h ^ (h >> 15);
}
float Chance(uint32_t seed, int a, int b) { // 0 to 1
	return (Mixed(seed, (uint32_t)a, (uint32_t)b) & 0xFFFFFF) / (float)0x1000000;
}

// ---- how a part lies in a picture of it ----

struct Lie {
	Pt from; // the joint it hangs by
	float x = 0, y = 1; // the way along it
	float side = 1; // (facing left: the other way across)
};

int FacedIn(int key) {
	return (key >= FLYING ? key - FLYING : key) % 10;
}

float LongestOf(int part, const std::vector<std::vector<Pt>>& joints) {
	float most = 0, a, l;
	for (auto& j : joints)
		if (Direction(part, j, a, l))
			most = std::max(most, l);
	return most;
}

Lie LieOf(int part, const std::vector<Pt>& j, int view, float longest) {
	Lie at;
	float a = 0, l = 0;
	if (!j.empty())
		at.from = {std::round(j[0].x), std::round(j[0].y)};
	// (toward you or away, a part may point straight at you: then as it hangs)
	if (Direction(part, j, a, l) && l > longest * 0.3f) {
		at.x = std::cos(a), at.y = std::sin(a);
		if (part == 0) // (a body is laid out from the neck down)
			at.x = -at.x, at.y = -at.y;
	} else if (part == 1)
		at.y = -1;
	at.side = view >= 4 && view < 8 ? -1.0f : 1.0f;
	return at;
}

// ---- where the hand begins ----

// along the lower arm, as a share of its whole length: at the sharpest change
// of colour a hand could begin at, or where most do
float HandShare(int part, const std::vector<Pic>& frames, const std::vector<std::vector<Pt>>& joints) {
	const int BINS = 40;
	struct Bin {
		double r = 0, g = 0, b = 0, n = 0;
	};
	std::vector<Bin> bins(BINS);
	const float longest = LongestOf(part, joints);
	for (size_t f = 0; f < frames.size() && !joints.empty(); f++) {
		const Pic& pic = frames[f];
		const Lie at = LieOf(part, joints[f % joints.size()], FacedIn((int)f), longest);
		float end = 0;
		for (int pass = 0; pass < 2; pass++)
			for (int y = 0; y < pic.h; y++)
				for (int x = 0; x < pic.w; x++) {
					const uint8_t* p = pic.at(x, y);
					if (p[3] < 128)
						continue;
					const float u = (x - at.from.x) * at.x + (y - at.from.y) * at.y;
					if (!pass)
						end = std::max(end, u);
					else if (const float sum = p[0] + p[1] + p[2]; u >= 0 && end > 1 && sum > 110) { // (not its outline)
						Bin& b = bins[std::min(BINS - 1, (int)(u / end * BINS))];
						b.r += p[0] / sum, b.g += p[1] / sum, b.b += p[2] / sum, b.n += 1;
					}
				}
	}
	float best = 0.055f, share = 0.6f;
	for (int k = BINS * 42 / 100; k <= BINS * 74 / 100; k++) {
		Bin a, b;
		for (int i = k - BINS / 5; i < k + BINS / 5; i++)
			if (i >= 0 && i < BINS) {
				Bin& to = i < k ? a : b;
				to.r += bins[i].r, to.g += bins[i].g, to.b += bins[i].b, to.n += bins[i].n;
			}
		if (a.n < 8 || b.n < 8)
			continue;
		const float d = (float)(std::fabs(a.r / a.n - b.r / b.n) + std::fabs(a.g / a.n - b.g / b.n) + std::fabs(a.b / a.n - b.b / b.n));
		if (d > best)
			best = d, share = (float)k / BINS;
	}
	return share;
}

// the hand's share of a picture of the lower arm
std::vector<uint8_t> HandArea(const Pic& pic, const Lie& at, float share) {
	std::vector<uint8_t> out((size_t)pic.w * pic.h, 0);
	float end = 0;
	auto along = [&](int x, int y) { return (x - at.from.x) * at.x + (y - at.from.y) * at.y; };
	for (int y = 0; y < pic.h; y++)
		for (int x = 0; x < pic.w; x++)
			if (pic.at(x, y)[3] >= 128)
				end = std::max(end, along(x, y));
	// (close to where it begins, a pixel goes by whose colour it has)
	double mean[2][4] = {};
	auto colour = [&](int x, int y, float c[3]) {
		const uint8_t* p = pic.at(x, y);
		const float sum = std::max(1.0f, (float)(p[0] + p[1] + p[2]));
		for (int k = 0; k < 3; k++)
			c[k] = p[k] / sum;
		return sum > 110;
	};
	const float from = end * share, near = end * 0.09f;
	for (int pass = 0; pass < 2; pass++)
		for (int y = 0; y < pic.h; y++)
			for (int x = 0; x < pic.w; x++) {
				if (pic.at(x, y)[3] < 128)
					continue;
				const float u = along(x, y) - from;
				float c[3];
				const bool lit = colour(x, y, c);
				if (!pass) {
					if (lit && std::fabs(u) > near && u > -end * 0.35f) {
						for (int k = 0; k < 3; k++)
							mean[u > 0][k] += c[k];
						mean[u > 0][3] += 1;
					}
					continue;
				}
				bool hand = u > 0;
				if (lit && std::fabs(u) <= near && mean[0][3] > 4 && mean[1][3] > 4) {
					float d[2] = {};
					for (int s = 0; s < 2; s++)
						for (int k = 0; k < 3; k++)
							d[s] += std::fabs(c[k] - (float)(mean[s][k] / mean[s][3]));
					if (std::fabs(d[0] - d[1]) > 0.06f)
						hand = d[1] < d[0];
				}
				out[(size_t)y * pic.w + x] = hand;
			}
	return out;
}

// ---- patterns ----

// how much of the pattern's colour each pixel has
std::vector<float> Laid(const Pattern& p, const Pic& pic, const Lie& at, float unit, uint32_t seed) {
	std::vector<float> out((size_t)pic.w * pic.h, 0);
	const float cell = std::max(2.5f, unit * (0.1f + 0.5f * p.size / 100.0f));
	const float ax = -at.y * at.side, ay = at.x * at.side; // (across)
	float reach = 0;
	for (int k = 0; k < 4; k++)
		reach = std::max(reach, std::hypot((k & 1 ? pic.w : 0) - at.from.x, (k & 2 ? pic.h : 0) - at.from.y));
	auto put = [&](int x, int y, float a) {
		if (x >= 0 && y >= 0 && x < pic.w && y < pic.h)
			out[(size_t)y * pic.w + x] = std::max(out[(size_t)y * pic.w + x], a);
	};
	auto onPic = [&](float u, float v) { return Pt{at.from.x + u * at.x + v * ax, at.from.y + u * at.y + v * ay}; };
	if (p.kind == Pattern::SPOTS || p.kind == Pattern::STRIPES) {
		for (int y = 0; y < pic.h; y++)
			for (int x = 0; x < pic.w; x++) {
				const float dx = x - at.from.x, dy = y - at.from.y, u = dx * at.x + dy * at.y, v = dx * ax + dy * ay;
				float a = 0;
				if (p.kind == Pattern::SPOTS) {
					const int cu = (int)std::floor(u / cell), cv = (int)std::floor(v / cell);
					for (int j = cv - 1; j <= cv + 1; j++)
						for (int i = cu - 1; i <= cu + 1; i++) {
							const float su = (i + 0.28f + 0.44f * Chance(seed, i, j)) * cell, sv = (j + 0.28f + 0.44f * Chance(seed + 1, i, j)) * cell;
							const float r = std::max(0.9f, cell * (0.22f + 0.15f * Chance(seed + 2, i, j)));
							a = std::max(a, std::clamp(r - std::hypot(u - su, v - sv) + 0.5f, 0.0f, 1.0f));
						}
				} else {
					const float wave = 0.22f * std::sin(v / cell * 1.9f + Chance(seed, 0, 0) * 6.28f) + 0.09f * std::sin(v / cell * 4.3f + Chance(seed, 1, 0) * 6.28f);
					const float at = u / (cell * 1.15f) + wave, n = std::floor(at), off = std::fabs(at - n - 0.5f);
					const float half = 0.17f + 0.1f * Chance(seed, (int)n, 7);
					a = std::clamp((half - off) * cell * 1.15f + 0.5f, 0.0f, 1.0f);
				}
				put(x, y, a);
			}
		return out;
	}
	if (p.kind == Pattern::STARS) {
		const float grid = std::max(3.0f, cell * 0.75f);
		const int n = (int)std::ceil(reach / grid) + 1;
		for (int j = -n; j <= n; j++)
			for (int i = -n; i <= n; i++) {
				if (Chance(seed + 3, i, j) > 0.8f)
					continue;
				const Pt s = onPic((i + 0.15f + 0.7f * Chance(seed, i, j)) * grid, (j + 0.15f + 0.7f * Chance(seed + 1, i, j)) * grid);
				const int x = (int)std::lround(s.x), y = (int)std::lround(s.y);
				const float big = Chance(seed + 2, i, j);
				put(x, y, big < 0.35f ? 0.75f : 1);
				const int arms = big < 0.5f ? 0 : std::max(1, (int)std::lround(grid * (big < 0.85f ? 0.12f : 0.22f)));
				for (int k = 1; k <= arms; k++)
					for (auto [dx, dy] : {std::pair{k, 0}, {-k, 0}, {0, k}, {0, -k}})
						put(x + dx, y + dy, 0.75f / k);
			}
		return out;
	}
	// lightning: bolts down the part, each with a fork or two
	const float grid = cell * 1.9f, stroke = cell > 11 ? 1.0f : 0.0f;
	auto line = [&](Pt a, Pt b, float strong) {
		const int steps = std::max(1, (int)std::ceil(std::hypot(b.x - a.x, b.y - a.y) * 2));
		for (int k = 0; k <= steps; k++) {
			const int x = (int)std::lround(a.x + (b.x - a.x) * k / steps), y = (int)std::lround(a.y + (b.y - a.y) * k / steps);
			put(x, y, strong);
			for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
				put(x + dx, y + dy, (stroke > 0 ? 0.6f : 0.22f) * strong);
		}
	};
	const int n = (int)std::ceil(reach / grid) + 1;
	for (int j = -n; j <= n; j++)
		for (int i = -n; i <= n; i++) {
			if ((i + j) & 1)
				continue;
			float u = (i + 0.3f * Chance(seed, i, j)) * grid, v = (j + 0.5f * Chance(seed + 1, i, j)) * grid;
			const uint32_t own = Mixed(seed, (uint32_t)i, (uint32_t)j);
			const float lean = (Chance(own, 0, 0) - 0.5f) * 0.9f;
			for (int k = 0; k < 7; k++) {
				const float du = grid * (0.13f + 0.12f * Chance(own, k, 1)), dv = grid * ((k & 1 ? 0.2f : -0.2f) * (0.55f + 0.9f * Chance(own, k, 2)) + lean * 0.16f);
				line(onPic(u, v), onPic(u + du, v + dv), 1 - 0.06f * k);
				if (k == 1 || (k == 4 && Chance(own, k, 3) < 0.6f)) {
					const float fu = u + du * 1.1f, fv = v - dv * 1.5f;
					line(onPic(u, v), onPic(fu, fv), 0.8f);
					line(onPic(fu, fv), onPic(fu + du * 0.9f, fv - dv * 0.4f), 0.6f);
				}
				u += du, v += dv;
			}
		}
	return out;
}

// the pattern on a picture, by the lights and darks of the picture as it was
void LayOn(Pic& pic, const Pic& was, const Pattern& p, const std::vector<float>& laid, float mean, const std::vector<uint8_t>* area, bool inside, const std::vector<uint8_t>* keep) {
	const bool light = p.kind == Pattern::STARS || p.kind == Pattern::LIGHTNING;
	for (size_t i = 0; i < laid.size(); i++) {
		if (laid[i] <= 0 || pic.px[i * 4 + 3] < 128 || (area && (*area)[i] != inside) || (keep && (*keep)[i]))
			continue;
		const uint8_t* w = &was.px[i * 4];
		const float l = Luma(w), chroma = (float)std::max({w[0], w[1], w[2]}) - std::min({w[0], w[1], w[2]});
		// (its outline stays; what gives light is less in the shade)
		const float outline = Smooth((50 - l) / 18) * Smooth((40 - chroma) / 20) * (light ? 0.5f : 1);
		float v = std::pow(std::max(1.0f, l) / mean, 0.6f);
		if (light)
			v = 1 + (v - 1) * 0.35f;
		const float a = laid[i] * p.percent / 100.0f * (1 - outline);
		for (int k = 0; k < 3; k++) {
			const float c = p.rgb[k], to = v <= 1 ? c * v : c + (255 - c) * std::min(1.0f, (v - 1) / 1.2f);
			pic.px[i * 4 + k] = (uint8_t)std::clamp(std::lround(pic.px[i * 4 + k] + (to - pic.px[i * 4 + k]) * a), 0l, 255l);
		}
	}
}

// What a blink changes is the eyes, and also stray pixels along the edges of
// hair and ears, and the rim of the lids: only what is solid is kept, and of
// that what is large, and its rim goes with the skin where it is more like it.
void CleanEyes(std::vector<uint8_t>& area, const Pic& pic) {
	const int w = pic.w, h = pic.h;
	auto in = [&](const std::vector<uint8_t>& a, int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && a[(size_t)y * w + x]; };
	std::vector<uint8_t> solid(area.size(), 0), kept = solid;
	int inside = 0, red = 0; // (are the eyes themselves red, or yellow?)
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int n = 0, all = 0; // (an eye at the face's edge has nothing beyond it)
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++)
					if (x + dx >= 0 && y + dy >= 0 && x + dx < w && y + dy < h && pic.at(x + dx, y + dy)[3])
						all++, n += in(area, x + dx, y + dy);
			solid[(size_t)y * w + x] = in(area, x, y) && n >= 5 && n >= all - 1;
			if (const uint8_t* p = pic.at(x, y); solid[(size_t)y * w + x] && n == all)
				inside++, red += p[0] - std::max(p[1], p[2]) > 45;
		}
	std::vector<std::vector<int>> parts;
	std::vector<uint8_t> seen(area.size(), 0);
	size_t largest = 0;
	int top = 0, bottom = 0; // (of the largest)
	for (int i = 0; i < w * h; i++) {
		if (!solid[i] || seen[i])
			continue;
		std::vector<int> part{i};
		seen[i] = 1;
		for (size_t k = 0; k < part.size(); k++)
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++) {
					const int x = part[k] % w + dx, y = part[k] / w + dy;
					if (in(solid, x, y) && !seen[(size_t)y * w + x])
						seen[(size_t)y * w + x] = 1, part.push_back(y * w + x);
				}
		if (part.size() > largest) {
			const auto [a, b] = std::minmax_element(part.begin(), part.end());
			largest = part.size(), top = *a / w, bottom = *b / w;
		}
		parts.push_back(std::move(part));
	}
	for (auto& part : parts)
		if (const int middle = part[part.size() / 2] / w; part.size() * 12 >= largest && middle >= top - 1 && middle <= bottom + 1) // (one may be half hidden; they are level, as a lip is not)
			for (int i : part)
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++)
						if (in(area, i % w + dx, i / w + dy))
							kept[(size_t)(i / w + dy) * w + i % w + dx] = 1;
	if (!largest) // (eyes of a pixel or two)
		return;
	const bool redEyes = red * 7 > inside;
	auto apart = [&](const uint8_t* a, const uint8_t* b) { return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]); };
	for (int round = 0; round < 2; round++) {
		const std::vector<uint8_t> now = kept;
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				if (!in(now, x, y))
					continue;
				int skin = 999, eye = 999;
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++)
						if ((dx || dy) && x + dx >= 0 && y + dy >= 0 && x + dx < w && y + dy < h && pic.at(x + dx, y + dy)[3]) {
							int& least = in(now, x + dx, y + dy) ? eye : skin;
							least = std::min(least, apart(pic.at(x, y), pic.at(x + dx, y + dy)));
						}
				const uint8_t* p = pic.at(x, y);
				if (skin < 999 && (skin < eye || (!redEyes && p[0] - std::max(p[1], p[2]) > 25 && Luma(p) < 150))) // (or a reddish lid's line)
					kept[(size_t)y * w + x] = 0;
			}
	}
	area = std::move(kept);
}

// the eyes in a picture of a head, for a pattern to go round
std::vector<uint8_t> EyesIn(const Pic& pic, const Pic* shut) {
	if (shut && !shut->empty())
		if (auto area = ImageUtils::EyeArea(ToImage(pic), ToImage(*shut)); area.size() == (size_t)pic.w * pic.h) {
			CleanEyes(area, pic);
			return area;
		}
	std::vector<uint8_t> out((size_t)pic.w * pic.h, 0), iris = out;
	for (size_t i = 0; i < iris.size(); i++) {
		const int r = pic.px[i * 4], g = pic.px[i * 4 + 1], b = pic.px[i * 4 + 2];
		iris[i] = pic.px[i * 4 + 3] && b - std::max(r, g) > 25;
	}
	for (int y = 0; y < pic.h; y++)
		for (int x = 0; x < pic.w; x++) {
			const uint8_t* p = pic.at(x, y);
			if (p[3] && (iris[(size_t)y * pic.w + x] || Luma(p) > 205 || Luma(p) < 40))
				for (int dy = -5; dy <= 5 && !out[(size_t)y * pic.w + x]; dy++)
					for (int dx = -5; dx <= 5; dx++)
						if (x + dx >= 0 && y + dy >= 0 && x + dx < pic.w && y + dy < pic.h && iris[(size_t)(y + dy) * pic.w + x + dx]) {
							out[(size_t)y * pic.w + x] = 1;
							break;
						}
		}
	return out;
}

// how long the body is in pictures of that part drawn at that size: what the
// sizes of patterns go by, so that they are the same all over them
float UnitOf(int part, const std::vector<std::vector<Pt>>& joints, int age) {
	const float own = LongestOf(part, joints);
	const float body = LongestOf(0, PartsOf(s_proj.refSlot, 0, age, false).joints);
	const float usual = part == 0 ? body : LongestOf(part, PartsOf(s_proj.refSlot, part, age, false).joints);
	return own > 0 && body > 0 && usual > 0 ? own / usual * body : body > 0 ? body : 30;
}

// the middle one of them by brightness, and those around it
std::array<uint8_t, 3> Middle(std::vector<std::array<uint8_t, 3>> px, float from, float to) {
	std::sort(px.begin(), px.end(), [](auto& a, auto& b) { return Luma(a.data()) < Luma(b.data()); });
	const size_t a = (size_t)(px.size() * from), b = std::max(a + 1, (size_t)(px.size() * to));
	double sum[3] = {};
	for (size_t i = a; i < b && i < px.size(); i++)
		for (int k = 0; k < 3; k++)
			sum[k] += px[i][k];
	std::array<uint8_t, 3> out{};
	for (int k = 0; k < 3; k++)
		out[k] = (uint8_t)std::lround(sum[k] / (double)(std::min(b, px.size()) - a));
	return out;
}

template <typename T>
const T* For(const std::array<std::map<int, T>, 3>& of, int part, bool female) {
	for (int w : {female ? FEMALES : MALES, BOTH})
		if (auto it = of[w].find(part); it != of[w].end())
			return &it->second;
	return nullptr;
}

} // namespace

// ---- whose is which ----

const std::vector<Area>& Areas() {
	static const std::vector<Area> a = {{"Head", {1}}, {"Body", {0}}, {"Upper arms", {4, 5}}, {"Lower arms", {9, 10}}, {"Hands", {FAR_HAND, NEAR_HAND}}, {"Thighs", {2, 3}}, {"Shins", {7, 8}}, {"Feet", {11, 12}}, {"Tail", {6}}, {"Tail tip", {13}}};
	return a;
}
int ArmOf(int part) {
	return part == FAR_HAND ? 9 : part == NEAR_HAND ? 10 : part;
}
int HandOn(int part) {
	return part == 9 ? FAR_HAND : part == 10 ? NEAR_HAND : -1;
}
char PaintLetter(int part) {
	return part == FAR_HAND ? 'y' : part == NEAR_HAND ? 'z' : PARTS[part].letter;
}
int PaintIndex(char letter) {
	return letter == 'y' ? FAR_HAND : letter == 'z' ? NEAR_HAND : PartIndex(letter);
}

const Paint* PaintFor(int part, bool female) {
	const Paint* p = For(s_proj.paint, part, female);
	if (!p && ArmOf(part) != part) // (a hand nothing was chosen for: as the arm, which was one with it before 2027)
		p = For(s_proj.paint, ArmOf(part), female);
	return p && p->percent > 0 ? p : nullptr;
}
void SetPaint(int part, bool female, const Paint& p) {
	s_proj.paint[female ? FEMALES : s_proj.paint[MALES].count(part) ? MALES : BOTH][part] = p;
}
void ClearPaint(int part, bool female) {
	if (female)
		s_proj.paint[FEMALES].erase(part);
	else
		s_proj.paint[BOTH].erase(part), s_proj.paint[MALES].erase(part);
}
const Pattern* PatternFor(int part, bool female) {
	const Pattern* p = For(s_proj.pattern, part, female);
	return p && p->kind != Pattern::NONE && p->percent > 0 ? p : nullptr;
}
void SetPattern(int part, bool female, const Pattern& p) {
	s_proj.pattern[female ? FEMALES : s_proj.pattern[MALES].count(part) ? MALES : BOTH][part] = p;
}
void ClearPattern(int part, bool female) {
	if (female)
		s_proj.pattern[FEMALES].erase(part);
	else
		s_proj.pattern[BOTH].erase(part), s_proj.pattern[MALES].erase(part);
}

bool Painted(int part, bool female) {
	const int hand = HandOn(part);
	return PaintFor(part, female) || PatternFor(part, female) || (hand >= 0 && (PaintFor(hand, female) || PatternFor(hand, female)));
}
bool PaintedApart(int part) {
	const int hand = HandOn(part);
	return s_proj.paint[FEMALES].count(part) || s_proj.pattern[FEMALES].count(part) || (hand >= 0 && (s_proj.paint[FEMALES].count(hand) || s_proj.pattern[FEMALES].count(hand)));
}
void Unpaint(int part, bool female) {
	for (int i : {part, HandOn(part)})
		if (i >= 0 && female) // (none, whatever the males have)
			SetPaint(i, true, Paint()), SetPattern(i, true, Pattern());
		else if (i >= 0)
			ClearPaint(i, false), ClearPattern(i, false);
}

void GiveColour(const std::vector<int>& parts, bool female, const Paint& p) {
	for (int i : parts)
		if (const int hand = HandOn(i); hand >= 0 && std::find(parts.begin(), parts.end(), hand) == parts.end() && !For(s_proj.paint, hand, female)) {
			const Paint* now = PaintFor(hand, female);
			SetPaint(hand, female, now ? *now : Paint());
		}
	for (int i : parts)
		if (p.percent > 0 || female)
			SetPaint(i, female, p);
		else
			ClearPaint(i, false);
	for (int i : parts) // (a hand with none is as its arm, unless it says so)
		if (!p.percent && !female && ArmOf(i) != i && PaintFor(ArmOf(i), false))
			SetPaint(i, false, Paint());
}

// ---- their colours as they are ----

bool MouthColour(bool female, std::array<uint8_t, 3>& rgb) {
	const std::vector<Pic>* fr = nullptr;
	const std::vector<std::vector<Pt>>* jt = nullptr;
	if (!Mine(1, female) || !ShownPart(1, 4, female, fr, jt) || fr->empty() || (*fr)[0].empty())
		return false;
	// (facing right: about the end of the muzzle, under the eye)
	const Pic& p = (*fr)[0];
	int lx = p.w, hx = 0, ly = p.h, hy = 0;
	for (int y = 0; y < p.h; y++)
		for (int x = 0; x < p.w; x++)
			if (p.at(x, y)[3] >= 128)
				lx = std::min(lx, x), hx = std::max(hx, x), ly = std::min(ly, y), hy = std::max(hy, y);
	std::vector<std::array<uint8_t, 3>> px;
	for (int y = ly + (hy - ly) * 55 / 100; y <= ly + (hy - ly) * 92 / 100; y++)
		for (int x = lx + (hx - lx) * 68 / 100; x <= hx; x++) {
			const uint8_t* q = p.at(x, y);
			const int most = std::max({q[0], q[1], q[2]}), least = std::min({q[0], q[1], q[2]});
			if (q[3] >= 128 && Luma(q) > 45 && !(most - least < 24 && Luma(q) > 185) && q[2] - std::max(q[0], q[1]) <= 25)
				px.push_back({q[0], q[1], q[2]});
		}
	if (px.size() < 6)
		return false;
	rgb = Middle(std::move(px), 0.3f, 0.7f); // (as AddMidLuminance: what a colour is painted to)
	return true;
}

bool ColourShown(int part, bool female, std::array<uint8_t, 3>& rgb) {
	const std::vector<Pic>* fr = nullptr;
	const std::vector<std::vector<Pt>>* jt = nullptr;
	const int arm = ArmOf(part);
	if (!ShownPart(arm, 4, female, fr, jt) || fr->empty() || (*fr)[0].w <= 5 || jt->empty())
		return false;
	std::vector<uint8_t> hand;
	if (HandOn(arm) >= 0)
		hand = HandArea((*fr)[0], LieOf(arm, (*jt)[0], 0, LongestOf(arm, *jt)), HandBegins(arm, 4, female));
	std::vector<std::array<uint8_t, 3>> px;
	for (size_t i = 0; i * 4 < (*fr)[0].px.size(); i++)
		if (const uint8_t* q = &(*fr)[0].px[i * 4]; q[3] >= 128 && (hand.empty() || hand[i] == (part != arm)))
			px.push_back({q[0], q[1], q[2]});
	if (px.empty())
		return false;
	rgb = Middle(std::move(px), 0.45f, 0.9f);
	return true;
}

// (from its pictures before any colour of theirs: kept as they are painted)
static std::map<std::tuple<int, int, bool>, std::pair<int, float>> s_hands;
float HandBegins(int arm, int age, bool female) {
	const std::vector<Pic>* fr = nullptr;
	const std::vector<std::vector<Pt>>* jt = nullptr;
	if (!ShownPart(arm, age, female, fr, jt)) // (made now, if they were not)
		return 0.6f;
	auto& [gen, share] = s_hands[{arm, age, female}];
	if (gen != s_gen + 1)
		gen = s_gen + 1, share = HandShare(arm, *fr, *jt);
	return share;
}

std::array<uint8_t, 3> ColourOf(const Paint& p, bool female) {
	std::array<uint8_t, 3> rgb = p.rgb;
	if (p.mouth)
		MouthColour(female, rgb);
	return rgb;
}

// ---- onto the pictures ----

void PaintPictures(int part, bool female, std::vector<Pic>& frames, const std::vector<std::vector<Pt>>& joints, int age, const std::vector<int>* keys) {
	if (!Mine(part, female))
		return;
	const int hand = joints.empty() ? -1 : HandOn(part);
	float begins = 0.6f;
	if (hand >= 0 && !keys)
		begins = HandShare(part, frames, joints), s_hands[{part, age, female}] = {s_gen + 1, begins};
	else if (hand >= 0)
		begins = HandShare(part, frames, joints);
	if (!Painted(part, female))
		return;
	const Paint* paint[2] = {PaintFor(part, female), hand >= 0 ? PaintFor(hand, female) : nullptr};
	const Pattern* pattern[2] = {PatternFor(part, female), hand >= 0 ? PatternFor(hand, female) : nullptr};
	const bool apart = hand >= 0 && (pattern[0] || pattern[1] || (paint[0] != paint[1] && !(paint[0] && paint[1] && *paint[0] == *paint[1])));
	const float longest = LongestOf(part, joints);
	auto lie = [&](size_t i) { return LieOf(part, joints.empty() ? std::vector<Pt>() : joints[i % joints.size()], FacedIn(keys ? (*keys)[i] : (int)i), longest); };
	std::vector<std::vector<uint8_t>> hands(frames.size());
	if (apart)
		for (size_t i = 0; i < frames.size(); i++)
			if (!frames[i].empty())
				hands[i] = HandArea(frames[i], lie(i), begins);
	// (the arm without the hand, or the hand without the arm; else all of it)
	auto only = [&](size_t i, int which) {
		Pic p = frames[i];
		if (apart)
			for (size_t k = 0; k < hands[i].size(); k++)
				if (hands[i][k] != which)
					p.px[k * 4 + 3] = 0;
		return p;
	};
	// each pixel the colour at its own lightness, against the part's, so its
	// shading and its blacks stay (ImageUtils::Monochrome, as the
	// monochrome morph's coat)
	double sum[2] = {}, n[2] = {};
	size_t opaque = 0, eyeish = 0;
	for (size_t i = 0; i < frames.size(); i++) {
		const Pic& f = frames[i];
		if (f.empty())
			continue;
		for (int which = 0; which <= (int)apart; which++)
			ImageUtils::AddMidLuminance(ToImage(only(i, which)), sum[which], n[which]);
		for (size_t k = 0; part == 1 && k + 3 < f.px.size(); k += 4)
			if (f.px[k + 3]) {
				opaque++;
				eyeish += f.px[k + 2] - std::max(f.px[k], f.px[k + 1]) > 25 || f.px[k + 1] - std::max(f.px[k], f.px[k + 2]) > 30;
			}
	}
	// (eyes are told by their blue or green, which a blue or green face has all over)
	const bool keepEyes = part == 1 && !s_proj.paintEyes && eyeish * 8 < opaque;
	// (better, where there are pictures with them shut: by what a blink
	// changes, for yellow eyes, and for a green face with red ones)
	const bool whole = part == 1 && !s_proj.paintEyes && !keys && frames.size() >= 120;
	float mean[2];
	for (int which : {0, 1})
		mean[which] = n[which] > 0 ? (float)(sum[which] / n[which]) : 128.0f;
	if (!apart)
		mean[1] = mean[0];
	const float unit = pattern[0] || pattern[1] ? UnitOf(part, joints, age) : 0;
	const std::vector<Pic> was = pattern[0] || pattern[1] || whole ? frames : std::vector<Pic>();
	for (size_t i = 0; i < frames.size(); i++) {
		Pic& f = frames[i];
		if (f.empty())
			continue;
		std::vector<uint8_t> eyes;
		if (part == 1 && !s_proj.paintEyes && (pattern[0] || whole) && FacedIn(keys ? (*keys)[i] : (int)i) != 9 && (!whole || i / 10 % 2 == 0))
			eyes = EyesIn(was[i], whole ? &was[i + 10] : nullptr);
		const bool byBlink = whole && (i / 10 % 2 || FacedIn((int)i) == 9 || std::find(eyes.begin(), eyes.end(), 1) != eyes.end());
		for (int which = 0; which <= (int)apart; which++) {
			const Paint* p = paint[which];
			if (!p)
				continue;
			const auto rgb = part == 1 ? p->rgb : ColourOf(*p, female);
			const float share = p->percent / 100.0f;
			const Pic painted = FromImage(ImageUtils::Monochrome(ToImage(f), rgb[0], rgb[1], rgb[2], 1, 0, false, keepEyes && !byBlink, mean[which]));
			if (painted.px.size() != f.px.size())
				continue;
			for (size_t k = 0; k < f.px.size(); k++)
				if (k % 4 != 3 && (!apart || hands[i][k / 4] == which))
					f.px[k] = (uint8_t)std::lround(f.px[k] + (painted.px[k] - f.px[k]) * share);
		}
		for (size_t k = 0; byBlink && k < eyes.size(); k++)
			if (eyes[k])
				std::copy_n(&was[i].px[k * 4], 3, &f.px[k * 4]);
		for (int which = 0; which <= (int)apart; which++)
			if (const Pattern* p = pattern[which])
				LayOn(f, was[i], *p, Laid(*p, was[i], lie(i), unit, 101u + 31u * (uint32_t)part), mean[which], apart ? &hands[i] : nullptr, which, eyes.empty() ? nullptr : &eyes);
	}
}

// ---- for the pages ----

const char* const PATTERNS[5] = {"None", "Stars", "Lightning", "Spots", "Stripes"};

Pattern UsualPattern(int kind) {
	static const std::array<uint8_t, 3> colours[5] = {{128, 128, 128}, {250, 244, 214}, {255, 226, 110}, {108, 74, 160}, {74, 46, 30}};
	Pattern p;
	p.kind = kind, p.rgb = colours[std::clamp(kind, 0, 4)];
	p.percent = kind == Pattern::STARS || kind == Pattern::LIGHTNING ? 90 : 75;
	return p;
}

// an egg in a colour with a pattern on it
Pic PatternSample(const std::array<uint8_t, 3>& rgb, const Pattern& p) {
	Pic pic = NewPic(30, 38);
	for (int y = 0; y < pic.h; y++)
		for (int x = 0; x < pic.w; x++) {
			const float v = (y - 20.5f) / 17.5f, u = (x - 14.5f) / (13.8f * (1 + 0.16f * v)), d = u * u + v * v;
			if (d > 1)
				continue;
			const float lit = std::clamp(1.15f - 0.55f * (u * 0.55f + v * 0.6f) - 0.55f * d * d, 0.12f, 1.5f);
			uint8_t* q = pic.at(x, y);
			for (int k = 0; k < 3; k++)
				q[k] = (uint8_t)std::clamp(rgb[k] * lit, 0.0f, 255.0f);
			q[3] = 255;
		}
	if (p.kind == Pattern::NONE)
		return pic;
	double sum = 0, n = 0;
	ImageUtils::AddMidLuminance(ToImage(pic), sum, n);
	Lie at;
	at.from = {14, 2};
	const Pic was = pic;
	LayOn(pic, was, p, Laid(p, was, at, 24, 77), n > 0 ? (float)(sum / n) : 128.0f, nullptr, false, nullptr);
	return pic;
}

// which of them a point of a part is: the hand, or the arm it is on
int AreaAt(int part, int age, bool female, const std::vector<Pt>& j, float turned, Pt at, float end) {
	if (HandOn(part) < 0 || j.empty())
		return part;
	float a = PI / 2, l = 0;
	Direction(part, j, a, l);
	const float u = at.x * std::cos(a + turned) + at.y * std::sin(a + turned);
	return u > end * HandBegins(part, age, female) ? HandOn(part) : part;
}

} // namespace Openc2eImgui::Builder
