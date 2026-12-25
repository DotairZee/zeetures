/*
 * BorgNorns.cpp
 * openc2e (Zeetures)
 *
 * The Borg Norns pack's pictures and joints put right: see BorgNorns.h.
 */

#include "BorgNorns.h"

#include "BreedSlots.h"
#include "Collective.h"
#include "PathResolver.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "fileformats/ImageUtils.h"
#include "common/io/FileReader.h"
#include "common/io/SpanReader.h"
#include "fileformats/genomeFile.h"
#include "imageManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fmt/format.h>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace BorgNorns {

namespace {

constexpr int NEAR = 14; // px: how far two pictures are tried apart

// a picture as opaque or not, and its colours
struct Pixels {
	int w = 0, h = 0;
	std::vector<uint8_t> on;
	std::vector<float> rgb;
	int count = 0, midX = 0, midY = 0;
};

Pixels pixelsOf(const Image& im) {
	Pixels p;
	if (!im || (im.format != if_rgb565 && im.format != if_rgb555 && im.format != if_rgba32))
		return p;
	p.w = im.width, p.h = im.height;
	const size_t n = (size_t)p.w * p.h;
	p.on.assign(n, 0);
	p.rgb.assign(n * 3, 0);
	int x0 = p.w, x1 = -1, y0 = p.h, y1 = -1;
	for (size_t i = 0; i < n; i++) {
		float* c = &p.rgb[i * 3];
		if (im.format == if_rgba32) {
			const uint8_t* s = im.data.data() + i * 4;
			if (s[3] == 0)
				continue;
			c[0] = s[0], c[1] = s[1], c[2] = s[2];
		} else {
			uint16_t v;
			std::memcpy(&v, im.data.data() + i * 2, 2);
			if (v == 0)
				continue;
			const bool six = im.format == if_rgb565;
			c[0] = ((v >> (six ? 11 : 10)) & 31) * 255 / 31.f;
			c[1] = six ? ((v >> 5) & 63) * 255 / 63.f : ((v >> 5) & 31) * 255 / 31.f;
			c[2] = (v & 31) * 255 / 31.f;
		}
		p.on[i] = 1;
		p.count++;
		const int x = (int)(i % p.w), y = (int)(i / p.w);
		x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
	}
	p.midX = (x0 + x1) / 2, p.midY = (y0 + y1) / 2;
	return p;
}

// The latest release's pictures that no other breed has, by their contents:
// the zip holds each twice, for 16-bit and for 15-bit colour (its folders
// Images and Images555), and either may be the one installed. With only the
// first known, 8.3 installed from the archive's own zip was taken for an
// earlier version and switched off (found 2026-12-24).
struct Telling {
	const char* part;
	uint64_t is565, is555;
	bool operator==(uint64_t hash) const { return hash == is565 || hash == is555; }
};
constexpr Telling TELLING[] = {{"b00", 0x21a1c345d9a74a62ull, 0x6ebd507d27e97448ull}, {"c03", 0xb6ef953e1cd7c786ull, 0xf4c0a0a24fe7b191ull}, {"b40", 0x2e192b693133c434ull, 0x6d2f1c8ec726e522ull}};

uint64_t hashOf(const std::vector<uint8_t>& data) {
	uint64_t h = 14695981039346656037ull; // (FNV-1a)
	for (uint8_t b : data)
		h = (h ^ b) * 1099511628211ull;
	return h;
}

uint64_t contentsHash(const std::string& name) {
	const auto path = findImageFile(name);
	if (path.empty())
		return 0;
	std::ifstream in(path, std::ios::binary);
	return hashOf(std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {}));
}

std::string stemOf(char part, bool female, int stage, const std::string& slot) {
	return fmt::format("{}{}{}{}", part, female ? 4 : 0, stage, slot);
}

// the game's own picture that one of the pack's was drawn over
std::string modelFor(char part, bool female, int stage) {
	if (part == 'l' && !female && (stage == 1 || stage == 2))
		return "l00i"; // (the boy's machine forearm is drawn on the baby's)
	if (part == 'n' && female && stage == 2)
		return "n43j";
	if (part == 'b' && female && stage == 3)
		female = false; // (the grown-up machine body is one for both)
	const std::string slot = female ? "j" : "i";
	for (bool f : {female, !female})
		for (int st = stage; st >= 0; st--) {
			const std::string stem = stemOf(part, f, st, slot);
			if (world.gallery->getImage(stem, true) && !findBodyDataFile(stem + ".att").empty())
				return stem;
		}
	return {};
}

} // namespace

void lineUp(const Image& a, const Image& b, int& dx, int& dy, float* likeness) {
	const Pixels A = pixelsOf(a), B = pixelsOf(b);
	dx = dy = 0;
	float best = 0;
	if (A.count && B.count) {
		// (from where the two middles meet, if that is far off: some of the
		// pack's pictures sit in a corner of a much bigger frame)
		int ox = A.midX - B.midX, oy = A.midY - B.midY;
		if (std::max(std::abs(ox), std::abs(oy)) <= NEAR)
			ox = oy = 0;
		for (int y = oy - NEAR; y <= oy + NEAR; y++)
			for (int x = ox - NEAR; x <= ox + NEAR; x++) {
				const int y0 = std::max(0, y), y1 = std::min(A.h, B.h + y), x0 = std::max(0, x), x1 = std::min(A.w, B.w + x);
				if (y1 <= y0 || x1 <= x0)
					continue;
				int n = 0;
				for (int v = y0; v < y1; v++) {
					const uint8_t *pa = &A.on[(size_t)v * A.w + x0], *pb = &B.on[(size_t)(v - y) * B.w + x0 - x];
					for (int u = 0; u < x1 - x0; u++)
						n += pa[u] & pb[u];
				}
				const float shape = (float)n / (float)(A.count + B.count - n);
				if (!n || shape <= best)
					continue; // (colour only takes away)
				float off = 0;
				for (int v = y0; v < y1; v++)
					for (int u = x0; u < x1; u++) {
						const size_t ia = (size_t)v * A.w + u, ib = (size_t)(v - y) * B.w + u - x;
						if (A.on[ia] && B.on[ib])
							for (int c = 0; c < 3; c++)
								off += std::fabs(A.rgb[ia * 3 + c] - B.rgb[ib * 3 + c]);
					}
				const float score = shape - 0.3f * off / (3.0f * 255.0f * n);
				if (score > best)
					best = score, dx = x, dy = y;
			}
	}
	if (likeness)
		*likeness = best;
}

const char* const LATEST_PAGE = "https://eem.foo/archive/downloads/a2b7-borg-norn-v8-3";

int versionIn(const std::string& text) {
	static const std::regex named(R"(borg[ -]?norns?[^\r\n]{0,40}?\bv(?:ersion|\.)?[ ]*([0-9]{1,2})(?:\.([0-9]{1,2}))?)", std::regex::icase);
	std::smatch m;
	if (!std::regex_search(text, m, named))
		return 0;
	const std::string part = m[2].str();
	return std::stoi(m[1].str()) * 100 + (part.empty() ? 0 : std::stoi(part));
}

std::string Release::versionName() const {
	return version ? fmt::format("{}.{}", version / 100, version % 100) : std::string();
}

bool namedBorg(const std::string& name) {
	static const std::regex borg("(^|[^a-z])borg", std::regex::icase);
	return std::regex_search(name, borg);
}

Release releaseOf(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, const std::string& packName) {
	Release r;
	bool genes = false, named = namedBorg(packName);
	std::set<std::string> telling;
	bool pictures = false;
	for (auto& [path, data] : files) {
		std::string name = path.substr(path.find_last_of("/\\") + 1); // (npos + 1: the whole of it)
		named |= namedBorg(name);
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		const std::string ext = name.size() > 4 ? name.substr(name.size() - 4) : "";
		if (ext == ".txt" || ext == ".rtf") { // (the name of the thing is at its head: others only mention it)
			if (const int v = versionIn(std::string(data.begin(), data.begin() + (long)std::min<size_t>(data.size(), 1500))))
				r.version = std::max(r.version, v);
		} else if (ext == ".s16") {
			pictures = true;
			for (auto& t : TELLING)
				if (name.compare(0, 3, t.part) == 0 && t == hashOf(data))
					telling.insert(t.part);
		} else if (ext == ".gen" && !genes) {
			try {
				genomeFile g;
				SpanReader in(std::span<const uint8_t>(data.data(), data.size()));
				in >> g;
				genes = Collective::genesOf(g, false) || Collective::genesOf(g, true);
			} catch (...) {
			}
		}
	}
	const bool same = telling.size() >= std::size(TELLING);
	// (a breed of the player's own making that has only their genes is not
	// taken for them)
	r.borg = same || r.version > 0 || (genes && named);
	// (genomes or eggs alone, with nothing to say how old they are: let be)
	r.latest = same || r.version >= LATEST || (!r.version && !pictures);
	return r;
}

bool isPack(int species, int slot) {
	if (species != 0 || slot < 0)
		return false;
	static std::map<int, bool> known;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		known.clear();
	if (auto it = known.find(slot); it != known.end())
		return it->second;
	const std::string s = breedSlotName(slot) + ".s16";
	const bool is = std::all_of(std::begin(TELLING), std::end(TELLING), [&](auto& t) { return t == contentsHash(t.part + s); });
	return known[slot] = is;
}

bool isDamsBorg(int slot) {
	return contentsHash("j03" + breedSlotName(slot) + ".s16") == 0x6aa754ab60c5ebe7ull; // (the machine forearm)
}

bool leftOut(char part, int species, bool female, int stage, int slot) {
	const bool baby = !female && stage == 4 && part >= 'i' && part <= 'n'; // the baby girl's arms and tail
	const bool thigh = female && (stage == 1 || stage == 2) && std::strchr("cfh", part); // her thigh and foot again, or a picture in twice
	return (baby || thigh) && isPack(species, slot);
}

const attFile* joints(char part, int species, bool female, int stage, int slot) {
	if (!isPack(species, slot) || part < 'a' || part > 'n')
		return nullptr;
	struct Made {
		bool good = false;
		attFile att;
	};
	static std::map<std::tuple<char, bool, int, int>, Made> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	const auto key = std::make_tuple(part, female, stage, slot);
	auto it = made.find(key);
	if (it == made.end()) {
		Made m;
		const std::string model = modelFor(part, female, stage), own = stemOf(part, female, stage, breedSlotName(slot));
		auto mine = world.gallery->getImage(own, true), under = model.empty() ? nullptr : world.gallery->getImage(model, true);
		if (mine && under) {
			try {
				FileReader in(findBodyDataFile(model + ".att"));
				m.att = ReadAttFile(in);
				m.good = m.att.nolines >= 10 && mine->numframes() >= 10 && under->numframes() >= 10;
			} catch (const std::exception&) {
			}
		}
		if (m.good) {
			float least = 1;
			for (unsigned int f = 0; f < 10; f++) {
				int dx, dy;
				float alike;
				lineUp(mine->getImageForFrame(f), under->getImageForFrame(f), dx, dy, &alike);
				least = std::min(least, alike);
				for (unsigned int j = 0; j < m.att.noattachments[f]; j++)
					m.att.attachments[f][j] = (unsigned int)std::max(0, (int)m.att.attachments[f][j] + (j % 2 ? dy : dx));
			}
			if (devenv("OPENC2E_WATCH_BORG")) {
				fmt::print("* BORG {} from {} (likeness {:.2f} or more)", own, model, least);
				for (unsigned int f = 0; f < 10; f++) {
					fmt::print(" |");
					for (unsigned int j = 0; j < m.att.noattachments[f]; j++)
						fmt::print(" {}", m.att.attachments[f][j]);
				}
				fmt::print("\n");
			}
		}
		it = made.emplace(key, std::move(m)).first;
	}
	return it->second.good ? &it->second.att : nullptr;
}

bool childsLimb(char part, int foundStage, int stage) {
	return part >= 'c' && part <= 'n' && stage >= 3 && foundStage >= 0 && foundStage < 3;
}

std::shared_ptr<creaturesImage> machineGray(const std::shared_ptr<creaturesImage>& limb, const std::shared_ptr<creaturesImage>& body) {
	if (!limb || !body)
		return limb;
	auto brightness = [](const creaturesImage& im) {
		double r = 0, g = 0, b = 0, n = 0;
		for (unsigned int f = 0; f < im.numframes(); f++)
			ImageUtils::AddColours(im.getImageForFrame(f), r, g, b, n);
		return n > 0 ? (float)((r + g + b) / (3 * n)) : 0.0f;
	};
	// (kept while a creature wears it, by the pictures themselves: as
	// imageManager's muted)
	struct Entry {
		std::weak_ptr<creaturesImage> limb, body, result;
	};
	static std::map<std::pair<const creaturesImage*, const creaturesImage*>, Entry> cache;
	Entry& e = cache[{limb.get(), body.get()}];
	if (e.limb.lock() == limb && e.body.lock() == body)
		if (auto hit = e.result.lock())
			return hit;
	std::vector<Image> frames;
	for (unsigned int f = 0; f < limb->numframes(); f++)
		frames.push_back(ImageUtils::Mute(limb->getImageForFrame(f), 1.0f, 0.0f));
	auto gray = imageManager::fromFrames(limb->getName(), std::move(frames));
	const float mine = brightness(*gray), its = brightness(*body);
	const float k = mine > 0 && its > 0 ? std::min(1.0f, 1.15f * its / mine) : 1.0f;
	frames.clear();
	for (unsigned int f = 0; f < gray->numframes(); f++)
		frames.push_back(ImageUtils::ScaleChannels(gray->getImageForFrame(f), k, k, k * 1.03f));
	gray = imageManager::fromFrames(limb->getName() + "-machine", std::move(frames));
	e = Entry{limb, body, gray};
	return gray;
}

} // namespace BorgNorns
