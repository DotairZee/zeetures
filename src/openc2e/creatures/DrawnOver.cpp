/*
 * What a breed's pictures were drawn over: see DrawnOver.h.
 */

#include "DrawnOver.h"

#include "BreedSlots.h"
#include "PathResolver.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "imageManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fmt/format.h>
#include <fstream>
#include <map>
#include <memory>
#include <tuple>
#include <utility>

namespace DrawnOver {

namespace {

// The game's breeds drawn at every age, whose growth and joints can be gone
// by (its norn l, drawn at one age, has joints up to 11 pixels from where
// every frog breed drawn over it hangs its limbs)
constexpr const char* NORNS = "abcefghijk";

std::string stemOf(char part, int species, bool female, int stage, int slot) {
	return fmt::format("{}{}{}{}", part, species + (female ? 4 : 0), stage, breedSlotName(slot));
}

// the first ten pictures of an .s16, without reading a head's other 110
bool readS16(const std::string& path, Outline& out) {
	std::ifstream in(path, std::ios::binary);
	std::array<uint8_t, 6 + 8 * VIEWS> head{};
	if (!in.read((char*)head.data(), head.size()))
		return false;
	auto u16 = [&](size_t at) { return (unsigned)head[at] | (unsigned)head[at + 1] << 8; };
	if (u16(4) < (unsigned)VIEWS)
		return false;
	std::vector<uint8_t> px;
	for (int f = 0; f < VIEWS; f++) {
		const size_t at = 6 + 8 * (size_t)f;
		const uint32_t offset = u16(at) | (uint32_t)u16(at + 2) << 16;
		const int w = (int)u16(at + 4), h = (int)u16(at + 6);
		if (w > 2048 || h > 2048)
			return false;
		if (!w || !h)
			continue;
		px.resize((size_t)w * h * 2);
		in.seekg(offset);
		if (!in.read((char*)px.data(), (std::streamsize)px.size()))
			return false;
		out.views[f] = viewOf(w, h, [&](int x, int y) { const size_t k = ((size_t)y * w + x) * 2; return px[k] || px[k + 1]; });
		out.drawn += out.views[f].w > 0;
	}
	return true;
}

bool readPicture(const std::string& stem, Outline& out) {
	auto img = world.gallery ? world.gallery->getImage(stem, true) : nullptr;
	if (!img || img->numframes() == 0)
		return false;
	for (unsigned int f = 0; f < std::min((unsigned int)VIEWS, img->numframes()); f++) {
		const Image& im = img->getImageForFrame(f);
		const int w = im.width, bytes = im.format == if_rgba32 ? 4 : im.format == if_rgb565 || im.format == if_rgb555 ? 2 : 1;
		const uint8_t* d = im.data.data();
		if (!d)
			continue;
		out.views[f] = viewOf(w, im.height, [&](int x, int y) {
			const uint8_t* p = d + ((size_t)y * w + x) * bytes;
			return bytes == 4 ? p[3] != 0 : bytes == 2 ? p[0] || p[1] : p[0] != 0;
		});
		out.drawn += out.views[f].w > 0;
	}
	return true;
}

} // namespace

bool gameBreed(int species, int slot) {
	if (species == 0)
		return slot <= 'l' - 'a';
	return species < 3 && slot == 0;
}

float Outline::size() const {
	float sum = 0;
	for (auto& v : views)
		sum += (v.w + v.h) / 2.0f;
	return drawn ? sum / drawn : 0;
}

const Outline* outlineOf(const std::string& stem) {
	static std::map<std::string, std::unique_ptr<Outline>> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	if (auto it = cache.find(stem); it != cache.end())
		return it->second.get();
	auto o = std::make_unique<Outline>();
	bool ok = false;
	if (findImageFile(stem + ".png").empty())
		if (const auto path = findImageFile(stem + ".s16"); !path.empty())
			ok = readS16(path.string(), *o);
	if (!ok) {
		*o = Outline();
		ok = readPicture(stem, *o);
	}
	if (!ok)
		o.reset();
	return (cache[stem] = std::move(o)).get();
}

float viewAlike(const Outline::View& p, const Outline::View& q) {
	if (p.w <= 0 || q.w <= 0)
		return 0;
	int both = 0, either = 0;
	for (size_t k = 0; k < p.on.size(); k++)
		both += std::min(p.on[k], q.on[k]), either += std::max(p.on[k], q.on[k]);
	return either ? (float)both / (float)either : 0;
}

float alike(const Outline& a, const Outline& b) {
	float sum = 0, sizes[2 * VIEWS], rounding[2 * VIEWS], small = 0;
	int n = 0;
	for (int i = 0; i < VIEWS; i++) {
		auto &p = a.views[i], &q = b.views[i];
		if (p.w * p.h <= 16 || q.w <= 0) // (a dot is like any other)
			continue;
		sum += viewAlike(p, q);
		sizes[2 * n] = std::log((float)p.w / (float)q.w);
		sizes[2 * n + 1] = std::log((float)p.h / (float)q.h);
		rounding[2 * n] = 0.5f / (float)p.w + 0.5f / (float)q.w;
		rounding[2 * n + 1] = 0.5f / (float)p.h + 0.5f / (float)q.h;
		small += 1.0f / (float)std::min({p.w, p.h, q.w, q.h});
		n++;
	}
	if (n < 8)
		return 0;
	// (made larger or smaller, it is so in every view and both ways)
	std::array<float, 2 * VIEWS> sorted{};
	std::copy(sizes, sizes + 2 * n, sorted.begin());
	std::sort(sorted.begin(), sorted.begin() + 2 * n);
	const float middle = (sorted[n - 1] + sorted[n]) / 2;
	// a picture made smaller is rounded to whole pixels, which moves a tiny
	// one's outline by a large part of it (the "from Hell" norns' limbs are
	// 10 to 20 pixels long): that much is not held against it
	const bool resized = std::fabs(middle) > 0.05f;
	float apart = 0;
	for (int i = 0; i < 2 * n; i++)
		apart += std::max(0.0f, std::fabs(sizes[i] - middle) - (resized ? rounding[i] : 0.0f));
	const float edges = resized ? std::min(0.08f, 0.8f * small / n) : 0;
	return std::min(1.0f, sum / n + edges) - 1.2f * apart / (2 * n);
}

const std::vector<Match>& matches(char part, int species, bool female, int stage, int slot) {
	static std::map<std::tuple<char, int, bool, int, int>, std::vector<Match>> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	const auto key = std::make_tuple(part, species, female, stage, slot);
	if (auto it = cache.find(key); it != cache.end())
		return it->second;
	std::vector<Match> out;
	const Outline* mine = part >= 'a' && part <= 'n' && !gameBreed(species, slot) ? outlineOf(stemOf(part, species, female, stage, slot)) : nullptr;
	if (mine && mine->drawn >= 8) {
		auto look = [&](int sp, int sl) {
			for (bool fem : {female, !female})
				for (int st = 0; st <= 6; st++) {
					const std::string stem = stemOf(part, sp, fem, st, sl);
					if (const Outline* theirs = outlineOf(stem))
						if (const float a = alike(*mine, *theirs); a >= SAME - 0.02f)
							out.push_back({stem, sp, st, sl, fem, a});
				}
		};
		// (a norn from a norn; the others from their own kind or a norn)
		for (const char* s = NORNS; *s; s++)
			look(0, *s - 'a');
		if (species == 1 || species == 2)
			look(species, 0);
		std::stable_sort(out.begin(), out.end(), [](const Match& a, const Match& b) { return a.alike > b.alike; });
	}
	return cache[key] = std::move(out);
}

const Source& sourceOf(int species, int slot) {
	static std::map<std::pair<int, int>, Source> cache;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		cache.clear();
	if (auto it = cache.find({species, slot}); it != cache.end())
		return it->second;
	Source s;
	if (!gameBreed(species, slot)) {
		int pictures = 0;
		std::map<std::pair<int, int>, int> votes;
		std::map<std::pair<int, int>, std::array<int, 7>> ages;
		for (char part = 'a'; part <= 'l'; part++)
			for (bool fem : {false, true})
				for (int st = 0; st <= 6; st++) {
					if (!outlineOf(stemOf(part, species, fem, st, slot)))
						continue;
					pictures++;
					const auto& m = matches(part, species, fem, st, slot);
					std::map<std::pair<int, int>, bool> voted;
					for (auto& one : m)
						if (one.alike >= SAME && one.alike >= m[0].alike - 0.015f && !voted[{one.species, one.slot}]) {
							voted[{one.species, one.slot}] = true;
							votes[{one.species, one.slot}]++;
							ages[{one.species, one.slot}][one.stage]++;
						}
				}
		int most = 0;
		for (auto& [who, n] : votes)
			if (n > most) {
				most = n;
				s.species = who.first, s.slot = who.second;
				auto& a = ages[who];
				s.drawnAge = (int)(std::max_element(a.begin(), a.end()) - a.begin());
			}
		if (pictures < 8 || most * 2 < pictures)
			s = Source();
		if (s.species >= 0)
			fmt::print("* DRAWN OVER species {} breed {}: the game's species {} breed {} ({} of {} pictures, mostly from age {})\n", species, breedSlotName(slot), s.species, breedSlotName(s.slot), most, pictures, s.drawnAge);
	}
	return cache[{species, slot}] = s;
}

bool fromSource(char part, int species, bool female, int stage, int slot) {
	const Source& s = sourceOf(species, slot);
	if (s.species < 0)
		return false;
	for (auto& m : matches(part, species, female, stage, slot))
		if (m.alike >= SAME && m.species == s.species && m.slot == s.slot)
			return true;
	return false;
}

} // namespace DrawnOver
