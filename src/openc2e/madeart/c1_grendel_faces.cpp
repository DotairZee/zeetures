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

#include "MadeArt.h"
#include "common/Image.h"

#include <cctype>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace MadeArt {

namespace {

#include "c1_grendel_faces_data.inc"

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

std::set<std::string>& withFaces() {
	static std::set<std::string> s;
	return s;
}

std::string lower(std::string s) {
	for (char& c : s)
		c = char(std::tolower((unsigned char)c));
	return s;
}

} // namespace

bool drawGrendelFaces(std::vector<Image>& frames) {
	if (frames.size() != 120)
		return false;
	for (const Image& f : frames)
		if (f.format != if_rgb565 || f.width <= 0 || f.height <= 0 || f.data.size() < size_t(f.width) * f.height * 2)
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
	return true;
}

void addGrendelFaces(const std::string& name, std::vector<Image>& frames) {
	const std::string key = lower(name); // a{1 or 5}{stage}{slot}: a grendel's head
	if (key.size() < 4 || key[0] != 'a' || (key[1] != '1' && key[1] != '5'))
		return;
	if (drawGrendelFaces(frames))
		withFaces().insert(key);
	else
		withFaces().erase(key);
}

bool grendelFacesIn(const std::string& name) {
	return withFaces().count(lower(name)) > 0;
}

} // namespace MadeArt
