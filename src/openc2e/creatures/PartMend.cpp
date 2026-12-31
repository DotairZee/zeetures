/*
 * Mends for breed packs made from the game's pictures: see PartMend.h.
 */

#include "PartMend.h"

#include "BodyDataMatch.h"
#include "BreedSlots.h"
#include "DrawnOver.h"
#include "PathResolver.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "common/io/FileReader.h"
#include "fileformats/ImageUtils.h"
#include "imageManager.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fmt/format.h>
#include <map>
#include <string>
#include <tuple>
#include <utility>

namespace PartMend {

namespace {

constexpr int SLIDE = 48; // (room round a mask to slide the other over it)
constexpr int WIDEST = Mask::WORDS * 64 - 2 * SLIDE;

Mask resized(const Mask& m, float k) {
	const int w = std::max(1, (int)std::lround(m.w * k)), h = std::max(1, (int)std::lround(m.h * k));
	Mask out;
	out.w = w, out.h = h;
	out.rows.assign(h, {});
	double sx = 0, sy = 0;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (m.at((int)(((float)x + 0.5f) / k), (int)(((float)y + 0.5f) / k))) {
				out.rows[y][x / 64] |= uint64_t(1) << (x % 64);
				out.count++, sx += x, sy += y;
			}
	if (out.count)
		out.cx = (float)(sx / out.count), out.cy = (float)(sy / out.count);
	return out;
}

// how many pixels two masks share, b moved by (dx, dy)
int shared(const Mask& a, const Mask& b, int dx, int dy) {
	int n = 0;
	const int by = dx + SLIDE, words = by / 64, bits = by % 64;
	if (by < 0)
		return 0;
	for (int y = std::max(0, dy); y < std::min(a.h, b.h + dy); y++) {
		const auto &p = a.rows[y], &q = b.rows[y - dy];
		// (both slid right by SLIDE, so that neither is ever shifted left)
		for (int i = 0; i < Mask::WORDS; i++) {
			const auto part = [&](const std::array<uint64_t, Mask::WORDS>& r, int w, int s) {
				const uint64_t low = i - w >= 0 ? r[i - w] << s : 0;
				return s && i - w - 1 >= 0 ? low | r[i - w - 1] >> (64 - s) : low;
			};
			n += std::popcount(part(p, SLIDE / 64, SLIDE % 64) & part(q, words, bits));
		}
	}
	return n;
}

Placed::View slide(const Mask& a, const Mask& b) {
	Placed::View best;
	if (!a.count || !b.count || a.w > WIDEST || b.w > WIDEST)
		return best;
	const int mx = (int)std::lround(a.cx - b.cx), my = (int)std::lround(a.cy - b.cy);
	auto look = [&](int dx, int dy) {
		const int both = shared(a, b, dx, dy);
		const float alike = (float)both / (float)(a.count + b.count - both);
		if (alike > best.alike)
			best = {(float)dx, (float)dy, alike};
	};
	for (int dy = -8; dy <= 8; dy += 2)
		for (int dx = -8; dx <= 8; dx += 2)
			look(mx + dx, my + dy);
	for (int around = 0; around < 2; around++) {
		const int x = (int)best.dx, y = (int)best.dy;
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++)
				look(x + dx, y + dy);
	}
	return best;
}

std::string stemOf(char part, int species, bool female, int stage, int slot) {
	return fmt::format("{}{}{}{}", part, species + (female ? 4 : 0), stage, breedSlotName(slot));
}

char partner(char c) {
	const std::string left = "cdeij", right = "fghkl";
	if (size_t i = left.find(c); i != std::string::npos)
		return right[i];
	if (size_t i = right.find(c); i != std::string::npos)
		return left[i];
	return c;
}

// how many points of a part's hang it or something on it (as BodyDataMatch)
int pointsUsed(char part) {
	return part == 'b' ? 6 : strchr("aehjln", part) ? 1 : 2;
}

bool sixteen(const Image& im) {
	return im.format == if_rgb565 || im.format == if_rgb555;
}

bool drawnAt(const Image& im, int x, int y) {
	const size_t at = (size_t)y * im.width + x;
	const uint8_t* d = im.data.data();
	return im.format == if_rgba32 ? d[at * 4 + 3] != 0 : d[at * 2] || d[at * 2 + 1];
}

std::array<int, 3> colourAt(const Image& im, int x, int y) {
	const size_t at = (size_t)y * im.width + x;
	const uint8_t* d = im.data.data();
	if (im.format == if_rgba32)
		return {d[at * 4], d[at * 4 + 1], d[at * 4 + 2]};
	uint16_t v;
	std::memcpy(&v, d + at * 2, 2);
	if (im.format == if_rgb565)
		return {(v >> 11 & 31) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31};
	return {(v >> 10 & 31) * 255 / 31, (v >> 5 & 31) * 255 / 31, (v & 31) * 255 / 31};
}

void paint(Image& im, int x, int y, const std::array<int, 3>& c) {
	uint8_t* d = im.data.data() + ((size_t)y * im.width + x) * (sixteen(im) ? 2 : 4);
	if (!sixteen(im)) {
		d[0] = (uint8_t)c[0], d[1] = (uint8_t)c[1], d[2] = (uint8_t)c[2];
		return;
	}
	uint16_t v = im.format == if_rgb565 ? (uint16_t)((c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3) : (uint16_t)((c[0] >> 3) << 10 | (c[1] >> 3) << 5 | c[2] >> 3);
	if (!v)
		v = 1; // (0 is see-through)
	std::memcpy(d, &v, 2);
}

Image copied(const Image& im) {
	Image out = im;
	const size_t bytes = (size_t)im.width * im.height * (sixteen(im) ? 2 : 4);
	out.data = shared_array<uint8_t>(bytes);
	std::memcpy(out.data.data(), im.data.data(), bytes);
	return out;
}

Image flipped(const Image& im) {
	Image out = copied(im);
	const int bytes = sixteen(im) ? 2 : 4;
	for (int y = 0; y < im.height; y++)
		for (int x = 0; x < im.width; x++)
			std::memcpy(out.data.data() + ((size_t)y * im.width + x) * bytes, im.data.data() + ((size_t)y * im.width + (im.width - 1 - x)) * bytes, bytes);
	return out;
}

bool samePicture(const Image& a, const Image& b) {
	return a.width == b.width && a.height == b.height && a.format == b.format && a.width * a.height > 36 && std::memcmp(a.data.data(), b.data.data(), (size_t)a.width * a.height * (sixteen(a) ? 2 : 4)) == 0;
}

// a part's picture, if it is of a kind and number of views to be judged
std::shared_ptr<creaturesImage> pictureOf(char part, const std::string& stem) {
	auto img = world.gallery ? world.gallery->getImage(stem, true) : nullptr;
	if (!img)
		return nullptr;
	img = world.gallery->withEveryPose(img, part == 'a');
	if (img->numframes() < VIEWS)
		return nullptr;
	for (unsigned int f = 0; f < img->numframes(); f++) {
		const Image& im = img->getImageForFrame(f);
		if (!sixteen(im) && im.format != if_rgba32)
			return nullptr;
	}
	return img;
}

Mask maskOf(const Image& im) {
	std::vector<bool> on((size_t)std::max(0, im.width) * std::max(0, im.height));
	for (int y = 0; y < im.height; y++)
		for (int x = 0; x < im.width; x++)
			on[(size_t)y * im.width + x] = drawnAt(im, x, y);
	return PartMend::maskOf(im.width, im.height, on);
}

std::array<Mask, VIEWS> masksOf(const creaturesImage& img) {
	std::array<Mask, VIEWS> out;
	for (int f = 0; f < VIEWS; f++)
		out[f] = maskOf(img.getImageForFrame(f));
	return out;
}

bool readJoints(const std::string& stem, attFile& out) {
	auto path = findBodyDataFile(stem + ".att");
	if (path.empty())
		return false;
	try {
		FileReader in(path);
		out = ReadAttFile(in);
		return out.nolines >= VIEWS;
	} catch (const std::exception&) {
		return false;
	}
}

float middle(std::vector<float> v) {
	std::sort(v.begin(), v.end());
	return v.empty() ? 0 : (v[(v.size() - 1) / 2] + v[v.size() / 2]) / 2;
}

struct Part {
	std::shared_ptr<creaturesImage> img;
	std::array<Mask, VIEWS> mine, theirs;
	Placed placed;
	attFile own, source;
	bool judged = false; // (it, its joints, and the source's were all found)
	float off = 0; // how far its own joints are from the source's, usually
	bool anothers = false; // its own are the source's at some other size
};

using Set = std::map<char, Mended>;

// the joints of part p, view f, as its source has them
std::array<float, 2> carried(const Part& p, int f, unsigned int j) {
	return p.placed.to(f, (float)(int)p.source.attachments[f][j], (float)(int)p.source.attachments[f][j + 1]);
}

// how far joints for a part are from the source's, usually; -1 if there are
// too few to say
float usualOff(char part, const Part& p, const attFile& att) {
	std::vector<float> offs;
	for (int f = 0; f < VIEWS; f++)
		if (p.placed.views[f].alike >= 0.7f)
			for (unsigned int j = 0; j < 2u * pointsUsed(part) && j + 1 < att.noattachments[f] && j + 1 < p.source.noattachments[f]; j += 2) {
				if (part == 'b' && j == 10)
					continue; // (a tail goes where its breed has it)
				const auto at = carried(p, f, j);
				offs.push_back(std::hypot(at[0] - (float)(int)att.attachments[f][j], at[1] - (float)(int)att.attachments[f][j + 1]));
			}
	return offs.size() >= 5 ? middle(offs) : -1;
}

void judge(char part, Part& p, const DrawnOver::Source& src) {
	p.off = usualOff(part, p, p.own);
	p.judged = p.off >= 0;
	if (p.off <= 1.5f)
		return;
	for (bool fem : {false, true})
		for (int st = 0; st <= 6 && !p.anothers; st++) {
			attFile other;
			if (!readJoints(stemOf(part, src.species, fem, st, src.slot), other))
				continue;
			std::vector<float> own, theirs;
			for (int f = 0; f < VIEWS; f++)
				for (int j = 0; j < 2 * pointsUsed(part); j++)
					own.push_back((float)(int)p.own.attachments[f][j]), theirs.push_back((float)(int)other.attachments[f][j]);
			p.anothers = shrunkBy(own, theirs) > 0;
		}
}

// Pictures of a part put right from the same limb's on its other side,
// mirrored, or for a head, body or tail from its other facing.
std::string putRight(char part, std::map<char, Part>& parts, std::vector<Image>& frames, std::array<Mask, VIEWS>& masks) {
	Part& p = parts[part];
	const char other = partner(part);
	const auto it = parts.find(other);
	if (it == parts.end() || !it->second.img || !it->second.judged)
		return "";
	const Part& q = it->second;
	// (the other side's files over again: the one less like its own source
	// is the copy)
	bool copy = other != part && p.placed.alike < q.placed.alike;
	for (int f = 0; f < VIEWS && copy; f++)
		copy = samePicture(p.img->getImageForFrame(f), q.img->getImageForFrame(f));
	std::string done;
	for (int f = 0; f < VIEWS; f++) {
		const int from = f < 8 ? f ^ 4 : f;
		if (other == part && f >= 8)
			break;
		const Mask m = mirrored(q.mine[from]);
		const auto as = placeView(m, p.theirs[f], p.placed.scale);
		const float now = p.placed.views[f].alike;
		bool repeated = false; // (a view that is another of the same facing)
		for (int g = f & ~3; f < 8 && g < (f & ~3) + 4; g++)
			repeated = repeated || (g != f && p.placed.views[g].alike > now + 0.05f && samePicture(p.img->getImageForFrame(f), p.img->getImageForFrame(g)));
		if (copy ? as.alike < 0.6f : as.alike < now + (repeated ? 0.05f : 0.15f))
			continue;
		for (size_t g = f; g < frames.size() && from + g - f < q.img->numframes(); g += VIEWS)
			frames[g] = flipped(q.img->getImageForFrame((unsigned int)(from + g - f)));
		masks[f] = m;
		done += fmt::format(" {}", f);
	}
	return done;
}

// an author's marks where the joints are: a red cross of four pixels, or a
// magenta dot, left in the picture
int unmark(Image& im, const Mask& body, const attFile& att, int view) {
	auto red = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= im.width || y >= im.height || !drawnAt(im, x, y))
			return false;
		const auto c = colourAt(im, x, y);
		return c[0] >= 240 && c[1] <= 16 && c[2] <= 16;
	};
	auto magenta = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= im.width || y >= im.height || !drawnAt(im, x, y))
			return false;
		const auto c = colourAt(im, x, y);
		return c[0] >= 70 && c[2] >= 70 && 3 * c[1] <= std::min(c[0], c[2]) && std::abs(c[0] - c[2]) <= 60;
	};
	std::vector<std::pair<int, int>> marks, adrift;
	for (int y = 0; y < im.height; y++)
		for (int x = 0; x < im.width; x++)
			if (red(x - 1, y) && red(x + 1, y) && red(x, y - 1) && red(x, y + 1) && !red(x - 1, y - 1) && !red(x + 1, y + 1) && !red(x - 1, y + 1) && !red(x + 1, y - 1))
				for (auto [dx, dy] : {std::pair{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}})
					marks.push_back({x + dx, y + dy});
	for (unsigned int j = 0; j + 1 < att.noattachments[view]; j += 2) {
		const int ax = (int)att.attachments[view][j], ay = (int)att.attachments[view][j + 1];
		int near0 = 0;
		// (one adrift: the game's own bodies have one over the neck, behind
		// the head; made smaller with the rest, it is as large as before)
		for (int y = std::max(0, ay - 3); y <= std::min(im.height - 1, ay + 3); y++)
			for (int x = std::max(0, ax - 3); x <= std::min(im.width - 1, ax + 3); x++)
				if (drawnAt(im, x, y) && !body.at(x, y))
					adrift.push_back({x, y}), near0++;
		if (near0 > 9) // (a mark is a dot or a small cross; more is drawing)
			adrift.resize(adrift.size() - near0);
		std::vector<std::pair<int, int>> dot;
		int near = 0;
		for (int y = ay - 4; y <= ay + 4; y++)
			for (int x = ax - 4; x <= ax + 4; x++)
				if (magenta(x, y)) {
					dot.push_back({x, y});
					near += std::abs(x - ax) <= 2 && std::abs(y - ay) <= 2;
				}
		if (near && dot.size() <= 4) // (more: something of its own that color)
			marks.insert(marks.end(), dot.begin(), dot.end());
	}
	std::sort(marks.begin(), marks.end());
	marks.erase(std::unique(marks.begin(), marks.end()), marks.end());
	// (each the mean of what is drawn round it)
	std::vector<std::pair<std::pair<int, int>, std::array<int, 3>>> with;
	for (auto& [x, y] : marks) {
		if (!drawnAt(im, x, y))
			continue;
		int n = 0;
		std::array<int, 3> sum{};
		for (int r = 1; r <= 3 && n < 3; r++)
			for (int v = y - r; v <= y + r; v++)
				for (int u = x - r; u <= x + r; u++)
					if (u >= 0 && v >= 0 && u < im.width && v < im.height && std::max(std::abs(u - x), std::abs(v - y)) == r && drawnAt(im, u, v) && !std::binary_search(marks.begin(), marks.end(), std::pair{u, v})) {
						const auto c = colourAt(im, u, v);
						for (int i = 0; i < 3; i++)
							sum[i] += c[i];
						n++;
					}
		if (n)
			with.push_back({{x, y}, {sum[0] / n, sum[1] / n, sum[2] / n}});
	}
	if (!with.empty() || !adrift.empty())
		im = copied(im);
	for (auto& [at, c] : with)
		paint(im, at.first, at.second, c);
	const int bytes = sixteen(im) ? 2 : 4;
	for (auto& [x, y] : adrift)
		std::memset(im.data.data() + ((size_t)y * im.width + x) * bytes, 0, bytes);
	return (int)(with.size() + adrift.size());
}

int fillHoles(Image& im, const Mask& theirs, float scale) {
	const Mask mine = maskOf(im);
	const auto by = placeView(mine, theirs, scale);
	if (by.alike < 0.7f)
		return 0;
	Placed placed;
	placed.scale = scale, placed.views[0] = by;
	std::vector<bool> seen((size_t)im.width * im.height);
	std::vector<std::pair<int, int>> fill;
	for (int y0 = 0; y0 < im.height; y0++)
		for (int x0 = 0; x0 < im.width; x0++) {
			if (seen[(size_t)y0 * im.width + x0] || drawnAt(im, x0, y0))
				continue;
			std::vector<std::pair<int, int>> hole{{x0, y0}};
			seen[(size_t)y0 * im.width + x0] = true;
			bool open = false;
			for (size_t k = 0; k < hole.size(); k++) {
				const auto [x, y] = hole[k];
				for (auto [dx, dy] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
					const int u = x + dx, v = y + dy;
					if (u < 0 || v < 0 || u >= im.width || v >= im.height)
						open = true;
					else if (!seen[(size_t)v * im.width + u] && !drawnAt(im, u, v))
						seen[(size_t)v * im.width + u] = true, hole.push_back({u, v});
				}
			}
			if (open || hole.size() > 8)
				continue;
			// (where the source has it drawn too)
			const auto zero = placed.to(0, 0, 0), one = placed.to(0, 1, 1);
			const auto [x, y] = hole[hole.size() / 2];
			if (theirs.at((int)std::lround(((float)x - zero[0]) / (one[0] - zero[0])), (int)std::lround(((float)y - zero[1]) / (one[1] - zero[1]))))
				fill.insert(fill.end(), hole.begin(), hole.end());
		}
	if (fill.empty() || fill.size() > 12) // (more: a pattern)
		return 0;
	std::vector<std::array<int, 3>> with;
	for (auto& [x, y] : fill) {
		std::array<int, 3> darkest{255, 255, 255};
		for (int r = 1; r <= 3 && darkest[0] + darkest[1] + darkest[2] == 765; r++)
			for (int v = std::max(0, y - r); v <= std::min(im.height - 1, y + r); v++)
				for (int u = std::max(0, x - r); u <= std::min(im.width - 1, x + r); u++)
					if (drawnAt(im, u, v))
						if (const auto c = colourAt(im, u, v); c[0] + c[1] + c[2] < darkest[0] + darkest[1] + darkest[2])
							darkest = c;
		with.push_back(darkest);
	}
	im = copied(im);
	for (size_t k = 0; k < fill.size(); k++) {
		paint(im, fill[k].first, fill[k].second, with[k]);
		if (!sixteen(im))
			im.data.data()[((size_t)fill[k].second * im.width + fill[k].first) * 4 + 3] = 255;
	}
	return (int)fill.size();
}

float offMask(const Mask& m, float x, float y) {
	float least = 1e9f;
	for (int v = 0; v < m.h; v++)
		for (int u = 0; u < m.w; u++)
			if (m.at(u, v))
				least = std::min(least, std::hypot((float)u - x, (float)v - y));
	return least;
}

// is it in frames of its source's size, as when drawn over it?
bool sameFrames(const std::array<Mask, VIEWS>& mine, const std::array<Mask, VIEWS>& theirs) {
	int same = 0;
	for (int f = 0; f < VIEWS; f++)
		same += mine[f].w == theirs[f].w && mine[f].h == theirs[f].h;
	return same >= VIEWS - 2;
}

Set mendSet(int species, bool female, int stage, int slot) {
	Set out;
	const DrawnOver::Source src = DrawnOver::sourceOf(species, slot);
	std::map<char, Part> parts;
	// the source's picture for each: the one it is most like, or for a part
	// like none (a body with wings), of the age most of the others are from
	std::map<std::pair<bool, int>, int> ages;
	std::map<char, std::string> from;
	for (char c = 'a'; c <= 'n' && src.species >= 0; c++)
		for (auto& m : DrawnOver::matches(c, species, female, stage, slot))
			if (m.species == src.species && m.slot == src.slot) {
				from[c] = m.stem, ages[{m.female, m.stage}]++;
				break;
			}
	std::pair<bool, int> usual{female, src.drawnAge};
	int most = 0;
	for (auto& [who, n] : ages)
		if (n > most)
			most = n, usual = who;
	for (char c = 'a'; c <= 'n'; c++) {
		const std::string stem = stemOf(c, species, female, stage, slot);
		Part p;
		p.img = pictureOf(c, stem);
		if (!p.img || !readJoints(stem, p.own))
			continue;
		if (c >= 'm') // (as BodyDataMatch would have a tail's)
			if (const attFile* better = BodyDataMatch::better(c, species, female, stage, slot))
				p.own = *better;
		p.mine = masksOf(*p.img);
		if (src.species < 0) // (mostly its own drawing, but this part perhaps not)
			if (const auto& like = DrawnOver::matches(c, species, female, stage, slot); !like.empty())
				from[c] = like[0].stem;
		if (src.species >= 0 || from.count(c)) {
			// (one in the frames of the age the rest are from is from it too,
			// if spikes have made it more like another age's: the Devil Norns'
			// thighs, from two ages, left one foot higher than the other)
			if (src.species >= 0)
				if (const std::string rest = stemOf(c, src.species, usual.first, usual.second, src.slot); !from.count(c) || from[c] != rest)
					if (auto theirs = pictureOf(c, rest); !from.count(c) || (theirs && sameFrames(p.mine, masksOf(*theirs))))
						from[c] = rest;
			if (auto theirs = pictureOf(c, from[c]); theirs && readJoints(from[c], p.source)) {
				p.theirs = masksOf(*theirs);
				p.placed = place(p.mine, p.theirs);
				judge(c, p, src);
			}
		}
		parts[c] = std::move(p);
	}
	// Both of a pair at one scale, and all at the game's own size if most
	// are: horns or spikes put a part's own measure off, and with one leg
	// taken for larger than the other the feet were not level.
	// (frames of the game's own size mean its author drew over them: spikes,
	// and a shin drawn short, had one of the Devil Norns' legs 82%)
	std::vector<float> measured;
	size_t over = 0;
	for (auto& [c, p] : parts)
		if (c >= 'c' && c <= 'l' && p.judged)
			measured.push_back(p.placed.scale), over += sameFrames(p.mine, p.theirs);
	const bool ownSize = measured.size() >= 6 && (std::fabs(middle(measured) - 1) < 0.03f || over * 4 >= measured.size() * 3);
	for (auto& [c, p] : parts) {
		if (!p.judged || src.species < 0)
			continue;
		const auto q = parts.find(partner(c));
		float s = p.placed.scale;
		if (ownSize && (std::fabs(s - 1) < 0.12f || sameFrames(p.mine, p.theirs)))
			s = 1;
		else if (q != parts.end() && q->first > c && q->second.judged)
			s = std::sqrt(s * q->second.placed.scale);
		else if (q != parts.end() && q->first < c && q->second.judged)
			s = q->second.placed.scale; // (made one with it already)
		if (std::fabs(s - p.placed.scale) < 0.002f)
			continue;
		p.placed.scale = s, p.placed.alike = 0;
		for (int f = 0; f < VIEWS; f++)
			p.placed.views[f] = placeView(p.mine[f], p.theirs[f], s), p.placed.alike += p.placed.views[f].alike / VIEWS;
		p.anothers = false;
		judge(c, p, src);
	}
	int anothers = 0, limbs = 0;
	std::vector<float> scales, offs, likes, lengths;
	for (auto& [c, p] : parts)
		if (c >= 'c' && c <= 'l' && p.judged) {
			limbs++, anothers += p.anothers;
			scales.push_back(p.placed.scale), offs.push_back(p.off), likes.push_back(p.placed.alike);
			if (const auto* o = DrawnOver::outlineOf(stemOf(c, species, female, stage, slot)))
				lengths.push_back(o->size());
		}
	// (what is drawn now: the joints BodyDataMatch puts in their place may be
	// near enough already, as the Pegasus Norns' are)
	std::vector<float> after;
	for (auto& [c, p] : parts)
		if (c >= 'c' && c <= 'l' && p.judged) {
			const attFile* better = BodyDataMatch::better(c, species, female, stage, slot);
			after.push_back(better ? usualOff(c, p, *better) : p.off);
		}
	const auto body = parts.find('b');
	const float bodyLike = body != parts.end() && body->second.judged ? body->second.placed.alike : 0;
	const float scale = middle(scales), off = middle(offs), like = middle(likes);
	// Tiny ones made from the game's: a joint a pixel out shows, and their
	// authors' own are rounded. (Larger ones' are left as their authors
	// have them.)
	constexpr float TINY = 10; // (pixels, a limb's; the game's own babies' are 13 to 15)
	const bool wrongSize = src.species >= 0 && limbs >= 6 && anothers * 2 >= limbs && like >= 0.78f && bodyLike >= 0.75f && middle(after) > 2.6f; // (the Bird Norns' are 2.3 off and look right, the Devil Norns' 3 to 5)
	const bool madeAnew = !wrongSize && src.species >= 0 && limbs >= 6 && scale < 0.85f && like >= 0.78f && off <= 1.5f && middle(lengths) < TINY;
	const std::string name = stemOf('?', species, female, stage, slot);
	if (wrongSize || madeAnew)
		fmt::print("* MENDED {}: the pictures of {} at {:.0f}% (body {:.2f}), with {}\n", name, stemOf('?', src.species, usual.first, usual.second, src.slot), 100 * scale, bodyLike, wrongSize ? fmt::format("joints for another size ({:.1f} px off)", off) : fmt::format("their joints ({:.1f} px off)", off));
	auto tailAsSource = [&] {
		auto it = parts.find('m');
		return it != parts.end() && it->second.judged && it->second.placed.alike >= 0.8f;
	}();
	for (auto& [c, p] : parts) {
		Mended made;
		std::vector<Image> frames;
		for (unsigned int f = 0; f < p.img->numframes(); f++)
			frames.push_back(p.img->getImageForFrame(f));
		bool redrawn = false;
		made.att = p.own;
		for (int f = 0; f < VIEWS; f++)
			for (int j = 0; j < 12; j++)
				made.exact[f][j] = (float)(int)p.own.attachments[f][j];
		std::string said;
		auto masks = p.mine;
		if ((wrongSize || madeAnew) && p.judged && (c <= 'l' || p.placed.alike >= 0.8f)) {
			if (const std::string done = putRight(c, parts, frames, masks); !done.empty()) {
				redrawn = true;
				said += "; views from its other side:" + done;
			}
			Placed now = p.placed;
			for (int f = 0; f < VIEWS; f++)
				now.views[f] = placeView(masks[f], p.theirs[f], now.scale);
			for (int f = 0; f < VIEWS; f++) {
				if (now.views[f].alike < (p.anothers ? 0.5f : 0.6f))
					continue;
				for (unsigned int j = 0; j + 1 < std::min(p.own.noattachments[f], p.source.noattachments[f]); j += 2) {
					if (c == 'b' && j == 10 && !p.anothers && !tailAsSource)
						continue;
					const auto at = now.to(f, (float)(int)p.source.attachments[f][j], (float)(int)p.source.attachments[f][j + 1]);
					made.exact[f][j] = std::max(0.0f, at[0]), made.exact[f][j + 1] = std::max(0.0f, at[1]);
					made.joints = true;
				}
			}
		} else if (c <= 'l' && c != 'a' && src.species >= 0 && p.judged && p.placed.alike >= 0.85f) {
			// (the rest of the set is sound: a view that is not drawn as the
			// others are, and is on its other side, with its joints)
			if (const std::string done = putRight(c, parts, frames, masks); !done.empty()) {
				redrawn = true;
				said += "; views from its other side:" + done;
				Placed now = p.placed;
				for (int f = 0; f < VIEWS; f++) {
					if (masks[f].rows == p.mine[f].rows)
						continue;
					now.views[f] = placeView(masks[f], p.theirs[f], now.scale);
					for (unsigned int j = 0; j + 1 < std::min(p.own.noattachments[f], p.source.noattachments[f]); j += 2) {
						const auto at = now.to(f, (float)(int)p.source.attachments[f][j], (float)(int)p.source.attachments[f][j + 1]);
						made.exact[f][j] = std::max(0.0f, at[0]), made.exact[f][j + 1] = std::max(0.0f, at[1]);
						made.joints = true;
					}
				}
			}
		} else if (c >= 'm') {
			// a tail's pictures facing left are those facing right mirrored
			// (if not always in the same order: the Eryx Grendels'), so its
			// joints are too: where one lies off the picture and the other
			// does not, the other's. (One such is a slip; with more, it is
			// how its author bent it.)
			struct Slip {
				int f, j;
				float x, y;
			};
			std::vector<Slip> slips;
			for (int f = 0; f < 8; f++) {
				Mask m;
				Placed::View by;
				int as = -1;
				for (int g : {f ^ 4, f ^ 5, f ^ 6, f ^ 7}) {
					const Mask one = mirrored(masks[g]);
					if (const auto v = placeView(masks[f], one, 1); v.alike >= 0.9f && v.alike > by.alike + 0.02f)
						by = v, m = one, as = g;
				}
				if (as < 0)
					continue;
				for (int j = 0; j < 2 * pointsUsed(c); j += 2) {
					const float x = (float)(m.w - 1 - (int)p.own.attachments[as][j]) + by.dx, y = (float)(int)p.own.attachments[as][j + 1] + by.dy;
					if (x >= 0 && y >= 0 && offMask(masks[f], made.exact[f][j], made.exact[f][j + 1]) > offMask(masks[f], x, y) + 1.5f)
						slips.push_back({f, j, x, y});
				}
			}
			if (slips.size() == 1) {
				const Slip& s = slips[0];
				made.exact[s.f][s.j] = s.x, made.exact[s.f][s.j + 1] = s.y, made.joints = true;
				said += fmt::format("; joint {}/{} as facing the other way", s.f, s.j / 2);
			}
		}
		for (int f = 0; f < VIEWS; f++)
			for (int j = 0; j < 12; j++)
				if (made.joints)
					made.att.attachments[f][j] = (unsigned int)std::max(0L, std::lround(made.exact[f][j]));
		if (src.species >= 0 || c >= 'm') {
			// (a head's marks only from behind: its eyes may be red)
			int marks = 0;
			for (size_t f = 0; f < frames.size(); f++)
				if (c != 'a' || f % VIEWS == 9)
					marks += unmark(frames[f], c == 'a' ? maskOf(frames[f]) : masks[f % VIEWS], made.att, (int)(f % VIEWS));
			if (marks) {
				redrawn = true;
				said += fmt::format("; {} pixels of joint marks painted out", marks);
			}
		}
		// Holes in a part where its source is drawn: black spots, which
		// became the see-through color. (Darkest of what is round them.)
		if (p.judged && c != 'a' && c <= 'l' && p.placed.alike >= 0.85f) {
			int holes = 0;
			for (int f = 0; f < VIEWS; f++)
				holes += fillHoles(frames[f], p.theirs[f], p.placed.scale);
			if (holes) {
				redrawn = true;
				said += fmt::format("; {} pixels of holes filled", holes);
			}
		}
		// A shin with both its ends in one place, clear of what is drawn,
		// was folded away: with the foot at the knee, the picture, the
		// game's own, has nowhere to hang but under the foot.
		if ((c == 'd' || c == 'g') && p.judged)
			for (int f = 8; f < VIEWS; f++) {
				const auto& e = p.own.attachments[f];
				if (p.placed.views[f].alike >= 0.95f && std::hypot((float)(int)e[0] - (float)(int)e[2], (float)(int)e[1] - (float)(int)e[3]) <= 1 && offMask(masks[f], (float)(int)e[0], (float)(int)e[1]) >= 1) {
					frames[f] = copied(frames[f]);
					std::memset(frames[f].data.data(), 0, (size_t)frames[f].width * frames[f].height * (sixteen(frames[f]) ? 2 : 4));
					redrawn = true;
					said += fmt::format("; folded away in view {}", f);
				}
			}
		if (!said.empty())
			fmt::print("* MENDED {}{}\n", stemOf(c, species, female, stage, slot), said);
		if (redrawn)
			made.image = imageManager::fromFrames(p.img->getName(), std::move(frames));
		made.wholeSet = wrongSize || madeAnew;
		if (made.image || made.joints)
			out[c] = std::move(made);
	}
	return out;
}

} // namespace

Mask maskOf(int w, int h, const std::vector<bool>& drawn) {
	Mask m;
	m.w = std::max(0, w), m.h = std::max(0, h);
	m.rows.assign(m.h, {});
	if (w > Mask::WORDS * 64)
		return m;
	// (the pieces it is in)
	std::vector<int> piece(drawn.size(), -1), sizes, todo;
	for (int s = 0; s < (int)drawn.size(); s++) {
		if (!drawn[s] || piece[s] >= 0)
			continue;
		const int id = (int)sizes.size();
		sizes.push_back(0);
		piece[s] = id, todo.push_back(s);
		while (!todo.empty()) {
			const int k = todo.back(), x = k % w, y = k / w;
			todo.pop_back();
			sizes[id]++;
			for (int v = std::max(0, y - 1); v <= std::min(h - 1, y + 1); v++)
				for (int u = std::max(0, x - 1); u <= std::min(w - 1, x + 1); u++)
					if (const int n = v * w + u; drawn[n] && piece[n] < 0)
						piece[n] = id, todo.push_back(n);
		}
	}
	const int most = sizes.empty() ? 0 : *std::max_element(sizes.begin(), sizes.end());
	double sx = 0, sy = 0;
	for (int k = 0; k < (int)drawn.size(); k++)
		if (drawn[k] && sizes[piece[k]] >= std::max(std::min(3, most), most / 25)) {
			const int x = k % w, y = k / w;
			m.rows[y][x / 64] |= uint64_t(1) << (x % 64);
			m.count++, sx += x, sy += y;
		}
	if (m.count)
		m.cx = (float)(sx / m.count), m.cy = (float)(sy / m.count);
	return m;
}

Mask mirrored(const Mask& m) {
	Mask out = m;
	for (auto& r : out.rows)
		r = {};
	for (int y = 0; y < m.h; y++)
		for (int x = 0; x < m.w; x++)
			if (m.at(m.w - 1 - x, y))
				out.rows[y][x / 64] |= uint64_t(1) << (x % 64);
	out.cx = (float)(m.w - 1) - m.cx;
	return out;
}

float shrunkBy(const std::vector<float>& own, const std::vector<float>& theirs) {
	float with = 0, itself = 0;
	for (size_t i = 0; i < own.size() && i < theirs.size(); i++)
		with += own[i] * theirs[i], itself += theirs[i] * theirs[i];
	if (own.size() != theirs.size() || itself <= 0)
		return 0;
	const float k = with / itself;
	std::vector<float> off;
	for (size_t i = 0; i < own.size(); i++)
		off.push_back(std::fabs(own[i] - k * theirs[i]));
	return middle(off) <= 0.5f ? k : 0;
}

std::array<float, 2> Placed::to(int view, float x, float y) const {
	const View& v = views[view];
	// (compared at the size of the larger of the two)
	if (scale < 1)
		return {(x + 0.5f + v.dx) * scale - 0.5f, (y + 0.5f + v.dy) * scale - 0.5f};
	return {(x + 0.5f) * scale + v.dx - 0.5f, (y + 0.5f) * scale + v.dy - 0.5f};
}

std::array<int, 2> levelled(int leftSole, int rightSole) {
	const int lower = leftSole - rightSole; // (how much lower the left is)
	if (std::abs(lower) > 4)
		return {0, 0}; // (more than rounding: as it was drawn)
	const int left = lower / 2 + lower % 2;
	return {left, left - lower};
}

int lowestDrawn(creaturesImage& img, unsigned int view) {
	if (view >= img.numframes())
		return -1;
	const Image im = img.getImageForFrame(view);
	for (int y = im.height - 1; y >= 0; y--)
		for (int x = 0; x < im.width; x++)
			if (drawnAt(im, x, y))
				return y;
	return -1;
}

Placed::View placeView(const Mask& mine, const Mask& theirs, float scale) {
	// drawn over in the source's own frame: where it was, unless it is much
	// better elsewhere (spikes on one side only are no reason to move it)
	if (scale == 1 && mine.w == theirs.w && mine.h == theirs.h && mine.count && theirs.count) {
		const int both = shared(mine, theirs, 0, 0);
		const float alike = (float)both / (float)(mine.count + theirs.count - both);
		if (const auto best = slide(mine, theirs); best.alike > alike + 0.12f)
			return best;
		return {0, 0, alike};
	}
	if (scale < 1)
		return slide(resized(mine, 1 / scale), theirs);
	return slide(mine, resized(theirs, scale));
}

Placed place(const std::array<Mask, VIEWS>& mine, const std::array<Mask, VIEWS>& theirs) {
	std::vector<float> sizes;
	for (int f = 0; f < VIEWS; f++)
		if (mine[f].count && theirs[f].count)
			sizes.push_back(std::sqrt((float)mine[f].count / (float)theirs[f].count));
	Placed best;
	const float usual = middle(sizes);
	if (usual < 0.2f || usual > 5)
		return best;
	std::vector<float> tries;
	for (float k : {0.92f, 0.96f, 1.0f, 1.04f, 1.08f})
		tries.push_back(usual * k);
	if (std::fabs(usual - 1) < 0.12f)
		tries.push_back(1); // (the same size, with something added)
	for (float s : tries) {
		Placed p;
		p.scale = s;
		int n = 0;
		for (int f = 0; f < VIEWS; f++)
			if (mine[f].count && theirs[f].count)
				p.views[f] = placeView(mine[f], theirs[f], s), p.alike += p.views[f].alike, n++;
		p.alike /= (float)std::max(1, n);
		if (p.alike > best.alike)
			best = p;
	}
	return best;
}

const Mended& mend(char part, int species, bool female, int stage, int slot) {
	static const Mended nothing;
	static std::map<std::tuple<int, bool, int, int>, Set> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	if (part < 'a' || part > 'n' || stage < 0 || DrawnOver::gameBreed(species, slot))
		return nothing;
	const auto key = std::make_tuple(species, female, stage, slot);
	auto it = made.find(key);
	if (it == made.end())
		it = made.emplace(key, mendSet(species, female, stage, slot)).first;
	const auto p = it->second.find(part);
	return p == it->second.end() ? nothing : p->second;
}

std::array<int, 2> neckMove(const Mask& body, int x, int y, const Mask& head, int headX, int headY) {
	if (!body.count || !head.count || body.at(x, y))
		return {0, 0};
	// the nearest of the body, and how far off it is
	float off = 1e9f;
	int nx = x, ny = y;
	for (int v = 0; v < body.h; v++)
		for (int u = 0; u < body.w; u++)
			if (body.at(u, v))
				if (const float d = std::hypot((float)(u - x), (float)(v - y)); d < off)
					off = d, nx = u, ny = v;
	// how deep in the head its joint is (below 0: outside it)
	const bool inside = head.at(headX, headY);
	float deep = 1e9f;
	for (int v = -1; v <= head.h; v++)
		for (int u = -1; u <= head.w; u++)
			if (head.at(u, v) != inside)
				deep = std::min(deep, std::hypot((float)(u - headX), (float)(v - headY)));
	if (!inside)
		deep = -deep;
	// (the game's own heads overlap their bodies by a sixth of their size or so)
	constexpr float OVERLAP = 0.14f, ONTO = 3.0f; // (at most this far onto the body)
	const float move = std::min(OVERLAP * (float)(head.w + head.h) / 2 - (deep - off), off + ONTO);
	if (move <= 0)
		return {0, 0};
	return {(int)std::lround((float)(nx - x) / off * move), (int)std::lround((float)(ny - y) / off * move)};
}

std::array<int, 2> neckMove(creaturesImage& body, int x, int y, creaturesImage& head, int headX, int headY, unsigned int view) {
	if (view >= body.numframes() || view >= head.numframes())
		return {0, 0};
	return neckMove(maskOf(body.getImageForFrame(view)), x, y, maskOf(head.getImageForFrame(view)), headX, headY);
}

} // namespace PartMend
