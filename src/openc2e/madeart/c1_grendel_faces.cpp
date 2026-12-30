// The Grouchy grendels' faces from the side (owner, 2026-12-25). Their heads
// are the C1-in-C2 Grendel pack's (RudeDog; eem.foo 68a3), which shows every
// feeling toward the camera, but whose happy, sad, angry and surprised faces
// from the side are copies of the normal one.
//
// Nothing of the pack's is in here. art/c1_grendel_faces_embed.py wrote down
// only what is new (c1_grendel_faces_data.inc): each new frame is pieces of
// the pack's own frames, or of new ones made before it, plus the pixels newly
// painted, and it is put together from the player's own copy as the picture
// is read. A picture is known by what is in it, not by its name, as a breed
// is moved to another slot when its own is taken; any other is left alone.
//
// The pack's pictures also lost their black: Creatures 1's solid blacks and
// its clear came out as the same 0, so that the male's shut eyes, above all,
// were holes (owner, 2026-12-29: "why is there weird transparency stuff with
// the male sprite sheet?", "Fill them in"). Where they were is written down
// too (art/c1_grendel_ink_embed.py, c1_grendel_ink_data.inc), for every part.
// The females' arms were drawn with bites out of them, seen from the front and
// the back, which the males' do not have: those are filled as well, each pixel
// from one beside it.
//
// The pack has one age only. Once a Grouchy grendel is old their hair is gray
// (owner, 2026-12-26: "gray hair, and whatever is standard for creatures as
// they age relative to muting"), as the C1 norns' is: in full color while
// old, and muted, as every creature is, in the last stage.

#include "MadeArt.h"
#include "common/Image.h"
#include "common/creaturesImage.h"
#include "imageManager.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace MadeArt {

namespace {

#include "c1_grendel_faces_data.inc"
#include "c1_grendel_ink_data.inc"

uint16_t pixel(const Image& f, int x, int y) {
	uint16_t v;
	std::memcpy(&v, f.data.data() + (size_t(y) * f.width + x) * 2, 2);
	return v;
}

uint32_t fingerprint(const std::vector<Image>& frames) {
	uint32_t h = 2166136261u;
	auto add = [&](int v) {
		for (int byte : {v & 255, (v >> 8) & 255})
			h = (h ^ uint32_t(byte)) * 16777619u;
	};
	for (const Image& f : frames) {
		add(f.width), add(f.height);
		for (int y = 0; y < f.height; y++)
			for (int x = 0; x < f.width; x++)
				add(pixel(f, x, y));
	}
	return h;
}

bool readable(const std::vector<Image>& frames) {
	for (const Image& f : frames)
		if (f.format != if_rgb565 || f.width <= 0 || f.height <= 0 || f.data.size() < size_t(f.width) * f.height * 2)
			return false;
	return !frames.empty();
}

// the head pictures with the faces in, and where their hair starts in kHair
std::map<std::string, int>& withFaces() {
	static std::map<std::string, int> s;
	return s;
}

std::string lower(std::string s) {
	for (char& c : s)
		c = char(std::tolower((unsigned char)c));
	return s;
}

} // namespace

bool drawGrendelFaces(std::vector<Image>& frames, int* hair) {
	if (frames.size() != 120)
		return false;
	if (!readable(frames))
		return false;
	const uint32_t h = fingerprint(frames);
	const Pack* pack = nullptr;
	for (const Pack& p : kPacks)
		if (p.fnv == h)
			pack = &p;
	if (!pack)
		return false;
	const std::vector<Image> own = frames; // (the pictures are shared, not copied; the new ones get their own)
	for (int k = pack->face0; k < pack->face0 + pack->nfaces; k++) {
		const Face& face = kFaces[k];
		Image& to = frames[face.frame];
		shared_array<uint8_t> data(size_t(to.width) * to.height * 2);
		int color = face.color0, i = 0;
		for (int r = face.run0; r < face.run0 + face.nruns; r++)
			for (int n = kRuns[r * 2 + 1], code = kRuns[r * 2]; n > 0 && i < to.width * to.height; n--, i++) {
				uint16_t v = 0;
				if (code == 15)
					v = kColors[color++];
				else if (code >= 1 && code <= face.npieces) {
					const Piece& p = face.pieces[code - 1];
					const Image& from = (p.kind == 0 ? own : frames)[p.frame];
					int x = i % to.width - p.dx;
					const int y = i / to.width - p.dy;
					if (p.kind == 2)
						x = from.width - 1 - x;
					if (x >= 0 && y >= 0 && x < from.width && y < from.height)
						v = pixel(from, x, y);
				}
				std::memcpy(data.data() + size_t(i) * 2, &v, 2);
			}
		to.data = data;
	}
	if (hair)
		*hair = pack->hair0;
	return true;
}

bool mendGrendelPart(std::vector<Image>& frames, int* hair) {
	if (!readable(frames) || (frames.size() != 10 && frames.size() != 120))
		return false;
	const uint32_t h = fingerprint(frames); // (as they came: before the faces)
	bool mended = drawGrendelFaces(frames, hair);
	int own = -1; // the frame that has its own copy (the pictures are shared)
	auto set = [&](int frame, int where, uint16_t v) {
		Image& f = frames[frame];
		const size_t size = size_t(f.width) * f.height * 2, at = size_t(where) * 2;
		if (at + 2 > size)
			return;
		if (own != frame)
			f.data = shared_array<uint8_t>(f.data.begin(), f.data.begin() + size), own = frame;
		std::memcpy(f.data.data() + at, &v, 2);
	};
	for (const Ink& ink : kInk)
		if (ink.fnv == h) {
			for (int s = ink.first; s < ink.first + ink.count; s++)
				set(kSpots[s].frame, kSpots[s].at, 0x0020); // black (565 0 is clear: the darkest green)
			mended = true;
		}
	for (const Ink& ink : kPatched)
		if (ink.fnv == h) {
			for (int s = ink.first; s < ink.first + ink.count; s++) { // (in order: some are copied on)
				const Patch& p = kPatches[s];
				const Image& f = frames[p.frame];
				const bool in = p.from < f.width * f.height;
				set(p.frame, p.at, in ? pixel(f, p.from % f.width, p.from / f.width) : 0);
			}
			mended = true;
		}
	return mended;
}

void mendGrendel(const std::string& name, std::vector<Image>& frames) {
	const std::string key = lower(name); // {part}{1 or 5}{stage}{slot}: a grendel's
	if (key.size() < 4 || key[0] < 'a' || key[0] > 'n' || (key[1] != '1' && key[1] != '5'))
		return;
	int hair = -1;
	mendGrendelPart(frames, &hair);
	if (key[0] != 'a')
		return;
	if (hair >= 0)
		withFaces()[key] = hair;
	else
		withFaces().erase(key);
}

bool grendelFacesIn(const std::string& name) {
	return withFaces().count(lower(name)) > 0;
}

std::shared_ptr<creaturesImage> grayHaired(const std::shared_ptr<creaturesImage>& head) {
	if (!head || !grendelFacesIn(head->getName()) || head->numframes() != 120)
		return head;
	// (kept while a creature wears it, by the picture itself, as
	// HiveQueen::greenEyed)
	struct Entry {
		std::weak_ptr<creaturesImage> head, result;
	};
	static std::map<const creaturesImage*, Entry> cache;
	if (auto it = cache.find(head.get()); it != cache.end() && it->second.head.lock() == head)
		if (auto hit = it->second.result.lock())
			return hit;
	for (auto it = cache.begin(); it != cache.end();)
		it = it->second.result.expired() ? cache.erase(it) : std::next(it);
	std::vector<Image> frames;
	int run = withFaces()[lower(head->getName())];
	for (unsigned int f = 0; f < head->numframes(); f++) {
		Image to = head->getImageForFrame(f);
		const int n = to.width * to.height;
		if (to.format != if_rgb565 || to.data.size() < size_t(n) * 2)
			return head;
		shared_array<uint8_t> data(to.data.begin(), to.data.begin() + size_t(n) * 2);
		bool hair = false;
		for (int i = 0; i < n; hair = !hair)
			for (int k = kHair[run++]; k > 0 && i < n; k--, i++) {
				if (!hair)
					continue;
				const uint16_t v = pixel(to, i % to.width, i / to.width);
				if (v == 0)
					continue;
				const float light = (0.3f * ((v >> 11) << 3) + 0.59f * (((v >> 5) & 63) << 2) + 0.11f * ((v & 31) << 3)) * 1.12f + 12;
				const int g = (int)std::min(light, 225.0f), b = (int)std::min(light * 1.03f, 225.0f);
				const uint16_t gray = uint16_t(((g >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
				std::memcpy(data.data() + size_t(i) * 2, &gray, 2);
			}
		to.data = data;
		frames.push_back(to);
	}
	auto made = imageManager::fromFrames(head->getName(), std::move(frames));
	cache[head.get()] = Entry{head, made};
	return made;
}

} // namespace MadeArt
