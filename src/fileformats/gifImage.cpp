#include "gifImage.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <utility>

namespace {

int widen(int five) {
	return (five << 3) | (five >> 2);
}

std::array<int, 3> rgbOf(uint16_t c) {
	return {widen((c >> 10) & 31), widen((c >> 5) & 31), widen(c & 31)};
}

// (green counts most to the eye, red more than blue)
constexpr int kWeight[3] = {3, 6, 2};

int distance(const std::array<int, 3>& a, const std::array<int, 3>& b) {
	int d = 0;
	for (size_t i = 0; i < 3; i++)
		d += kWeight[i] * (a[i] - b[i]) * (a[i] - b[i]);
	return d;
}

// the 8x8 Bayer pattern: each of 0-63 once
int bayer(int x, int y) {
	int v = 0;
	for (int bit = 0; bit < 3; bit++) {
		const int bx = (x >> bit) & 1, by = (y >> bit) & 1;
		v |= ((bx ^ by) << (5 - 2 * bit)) | (by << (4 - 2 * bit));
	}
	return v;
}

struct BayerTable {
	uint8_t at[64];
	BayerTable() {
		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 8; x++)
				at[y * 8 + x] = (uint8_t)bayer(x, y);
	}
};
const BayerTable kBayer;

// ---- median cut ----

struct Bin {
	std::array<int, 3> rgb;
	double weight;
};

struct Box {
	size_t from, to; // bins
	double spread = 0; // how much the colors in it differ, by how common they are
	size_t axis = 0; // where they differ most
};

void measure(Box& box, const std::vector<Bin>& bins) {
	double w = 0, sum[3] = {}, squares[3] = {};
	for (size_t i = box.from; i < box.to; i++) {
		w += bins[i].weight;
		for (size_t k = 0; k < 3; k++) {
			sum[k] += bins[i].weight * bins[i].rgb[k];
			squares[k] += bins[i].weight * bins[i].rgb[k] * bins[i].rgb[k];
		}
	}
	box.spread = 0;
	double most = -1;
	for (size_t k = 0; k < 3; k++) {
		const double var = std::max(0.0, squares[k] - sum[k] * sum[k] / w) * kWeight[k];
		box.spread += var;
		if (var > most)
			most = var, box.axis = k;
	}
	if (box.to - box.from < 2)
		box.spread = -1; // (nothing to cut)
}

} // namespace

void GifHistogram::add(std::span<const uint16_t> pixels) {
	for (uint16_t p : pixels)
		counts[p & 0x7fff]++;
}

GifPalette::GifPalette(const GifHistogram& seen, int wanted, bool dither_)
	: mixes(32768), dither(dither_) {
	wanted = std::clamp(wanted, 2, 255);
	std::vector<Bin> bins;
	for (size_t c = 0; c < seen.counts.size(); c++)
		if (seen.counts[c])
			// (by the square root of how common it is: a small bright thing, a
			// red dot or a line of writing, keeps a color of its own beside a
			// sky of a million pixels)
			bins.push_back({rgbOf((uint16_t)c), std::sqrt((double)seen.counts[c])});
	if (bins.empty())
		bins.push_back({{0, 0, 0}, 1});
	std::vector<Box> boxes{{0, bins.size()}};
	measure(boxes[0], bins);
	while ((int)boxes.size() < wanted) {
		auto widest = std::max_element(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) { return a.spread < b.spread; });
		if (widest->spread <= 0)
			break; // (every color seen has its own)
		Box low = *widest;
		const size_t axis = low.axis;
		const auto from = bins.begin() + (std::ptrdiff_t)low.from, to = bins.begin() + (std::ptrdiff_t)low.to;
		std::sort(from, to, [axis](const Bin& a, const Bin& b) { return a.rgb[axis] != b.rgb[axis] ? a.rgb[axis] < b.rgb[axis] : a.rgb < b.rgb; });
		double half = 0;
		for (auto i = from; i != to; ++i)
			half += i->weight;
		half /= 2;
		size_t cut = low.from;
		for (double w = 0; cut < low.to - 1 && w < half; cut++)
			w += bins[cut].weight;
		cut = std::max(cut, low.from + 1);
		Box high{cut, low.to};
		low.to = cut;
		measure(low, bins);
		measure(high, bins);
		*widest = low;
		boxes.push_back(high);
	}
	for (auto& box : boxes) {
		double w = 0, sum[3] = {};
		for (size_t i = box.from; i < box.to; i++) {
			w += bins[i].weight;
			for (size_t k = 0; k < 3; k++)
				sum[k] += bins[i].weight * bins[i].rgb[k];
		}
		std::array<uint8_t, 3> c{};
		for (size_t k = 0; k < 3; k++)
			c[k] = (uint8_t)std::clamp((int)std::lround(sum[k] / w), 0, 255);
		colors.push_back(c);
	}
}

GifPalette::Mix GifPalette::find(uint16_t color) const {
	const std::array<int, 3> want = rgbOf(color);
	auto entry = [&](size_t i) { return std::array<int, 3>{colors[i][0], colors[i][1], colors[i][2]}; };
	// the nearest few
	constexpr size_t kFew = 8;
	std::array<std::pair<int, size_t>, kFew> closest;
	closest.fill({std::numeric_limits<int>::max(), 0});
	for (size_t i = 0; i < colors.size(); i++) {
		std::pair<int, size_t> d{distance(want, entry(i)), i};
		if (d >= closest.back())
			continue;
		closest.back() = d;
		for (size_t k = kFew - 1; k > 0 && closest[k] < closest[k - 1]; k--)
			std::swap(closest[k], closest[k - 1]);
	}
	Mix best;
	best.known = true;
	best.a = best.b = (uint8_t)closest[0].second;
	if (!dither || closest[0].first == 0)
		return best;
	// or two of them mixed, if that comes nearer: a pair far apart is marked
	// down, as its pattern would show
	double bestError = closest[0].first;
	for (size_t i = 0; i < kFew; i++)
		for (size_t j = i + 1; j < kFew && closest[j].first != std::numeric_limits<int>::max(); j++) {
			const auto a = entry(closest[i].second), b = entry(closest[j].second);
			const int apart = distance(a, b);
			if (apart == 0)
				continue;
			double along = 0;
			for (size_t k = 0; k < 3; k++)
				along += (double)kWeight[k] * (want[k] - a[k]) * (b[k] - a[k]);
			const int level = std::clamp((int)std::lround(64.0 * along / apart), 0, 63);
			if (level == 0)
				continue;
			const double t = level / 64.0;
			double error = 0.12 * apart;
			for (size_t k = 0; k < 3; k++) {
				const double off = a[k] + (b[k] - a[k]) * t - want[k];
				error += kWeight[k] * off * off;
			}
			if (error < bestError) {
				bestError = error;
				best.a = (uint8_t)closest[i].second;
				best.b = (uint8_t)closest[j].second;
				best.level = (uint8_t)level;
			}
		}
	return best;
}

uint8_t GifPalette::at(uint16_t color, int x, int y) {
	Mix& m = mixes[color & 0x7fff];
	if (!m.known)
		m = find(color & 0x7fff);
	return kBayer.at[(y & 7) * 8 + (x & 7)] < m.level ? m.b : m.a;
}

// ---- the file ----

namespace {
constexpr size_t kHashSize = 16384; // (at most 4096 in use)
constexpr int kLongestDelay = 65535;
} // namespace

GifEncoder::GifEncoder(int width_, int height_, GifPalette palette_)
	: width(width_), height(height_), palette(std::move(palette_)), hashKeys(kHashSize), hashCodes(kHashSize) {
	assert(width > 0 && height > 0 && width < 65536 && height < 65536);
	for (char c : {'G', 'I', 'F', '8', '9', 'a'})
		out.push_back((uint8_t)c);
	put16(width);
	put16(height);
	out.push_back(0xf7); // a global palette of 256, 8 bits a channel
	out.push_back(0); // background
	out.push_back(0); // square pixels
	const auto& c = palette.entries();
	for (size_t i = 0; i < 256; i++)
		for (size_t k = 0; k < 3; k++)
			out.push_back(i < c.size() ? c[i][k] : 0);
	// loop for ever
	const uint8_t loop[] = {0x21, 0xff, 11, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 3, 1, 0, 0, 0};
	out.insert(out.end(), std::begin(loop), std::end(loop));
	next.resize((size_t)width * (size_t)height);
}

void GifEncoder::put16(int v) {
	out.push_back((uint8_t)(v & 0xff));
	out.push_back((uint8_t)((v >> 8) & 0xff));
}

void GifEncoder::addFrame(std::span<const uint16_t> pixels, int delay) {
	assert(pixels.size() == next.size());
	delay = std::max(delay, 0);
	size_t i = 0;
	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++, i++)
			next[i] = palette.at(pixels[i], x, y);
	if (canvas.empty()) {
		canvas = next;
		crop = next;
		writePicture(0, 0, width, height, delay, false);
		return;
	}
	// the rectangle that changed
	int x0 = width, x1 = -1, y0 = height, y1 = -1;
	for (int y = 0; y < height; y++) {
		const uint8_t* was = canvas.data() + (size_t)y * (size_t)width;
		const uint8_t* now = next.data() + (size_t)y * (size_t)width;
		if (std::equal(now, now + width, was))
			continue;
		y0 = std::min(y0, y);
		y1 = y;
		int a = 0, b = width - 1;
		while (was[a] == now[a])
			a++;
		while (was[b] == now[b])
			b--;
		x0 = std::min(x0, a);
		x1 = std::max(x1, b);
	}
	if (y1 < 0) {
		if (lastDelay + delay <= kLongestDelay) {
			lastDelay += delay;
			out[delayAt] = (uint8_t)(lastDelay & 0xff);
			out[delayAt + 1] = (uint8_t)(lastDelay >> 8);
			return;
		}
		x0 = x1 = y0 = y1 = 0; // (over ten minutes of stillness: one clear pixel)
	}
	const int w = x1 - x0 + 1, h = y1 - y0 + 1;
	crop.resize((size_t)w * (size_t)h);
	size_t o = 0;
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			const size_t at = (size_t)y * (size_t)width + (size_t)x;
			crop[o++] = next[at] == canvas[at] ? kTransparent : next[at];
			canvas[at] = next[at];
		}
	writePicture(x0, y0, w, h, delay, true);
}

void GifEncoder::writePicture(int x0, int y0, int w, int h, int delay, bool transparent) {
	delay = std::min(delay, kLongestDelay);
	// how it shows: left in place when the next comes
	out.insert(out.end(), {0x21, 0xf9, 4, (uint8_t)(transparent ? 0x05 : 0x04)});
	delayAt = out.size();
	lastDelay = delay;
	put16(delay);
	out.push_back(kTransparent);
	out.push_back(0);
	out.push_back(0x2c);
	put16(x0);
	put16(y0);
	put16(w);
	put16(h);
	out.push_back(0); // the global palette, not interlaced
	lzw(crop);
	written++;
}

void GifEncoder::lzw(const std::vector<uint8_t>& indices) {
	constexpr int kClear = 256, kEnd = 257, kFirst = 258, kMost = 4096;
	out.push_back(8); // bits an index
	size_t block = out.size(); // the length byte of the block being filled
	out.push_back(0);
	uint32_t bits = 0;
	int held = 0, codeSize = 9, nextCode = kFirst;
	auto byte = [&](uint8_t b) {
		if (out[block] == 255) {
			block = out.size();
			out.push_back(0);
		}
		out.push_back(b);
		out[block]++;
	};
	auto put = [&](int code) {
		bits |= (uint32_t)code << held;
		held += codeSize;
		while (held >= 8) {
			byte((uint8_t)(bits & 0xff));
			bits >>= 8;
			held -= 8;
		}
		// (a reader adds its entry as it reads this code, and reads longer
		// ones once its table has outgrown this length)
		if (nextCode >= (1 << codeSize) && codeSize < 12)
			codeSize++;
	};
	auto startAgain = [&] {
		std::fill(hashKeys.begin(), hashKeys.end(), -1);
		nextCode = kFirst;
		codeSize = 9;
	};
	put(kClear);
	startAgain();
	int run = indices[0];
	for (size_t i = 1; i < indices.size(); i++) {
		const int c = indices[i];
		const int32_t key = (run << 8) | c;
		size_t at = ((size_t)key * 40503u >> 4) & (kHashSize - 1);
		while (hashKeys[at] >= 0 && hashKeys[at] != key)
			at = (at + 1) & (kHashSize - 1);
		if (hashKeys[at] == key) {
			run = hashCodes[at];
			continue;
		}
		put(run);
		if (nextCode < kMost) {
			hashKeys[at] = key;
			hashCodes[at] = (uint16_t)nextCode++;
		} else {
			put(kClear);
			startAgain();
		}
		run = c;
	}
	put(run);
	put(kEnd);
	if (held > 0)
		byte((uint8_t)(bits & 0xff));
	if (out[block] != 0)
		out.push_back(0); // no more blocks
}

std::vector<uint8_t> GifEncoder::finish() {
	out.push_back(0x3b);
	return std::move(out);
}
