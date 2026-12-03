// a{sex}{stage}{slot} for the C1 norns (slots a, b, c, e, f, g; sexes 0 and
// 4; stages 0, 1, 3 and 5): the owner's new surprised and sleepy faces
// toward the camera (owner, 2026-12-02; frames 88, 98 and 108: surprised
// with eyes open and shut, sleepy with eyes open; for the old, every face
// toward the camera, from the adult's). Every other frame is the game's,
// pixel for pixel.
//
// The faces come from art/c1_faces_embed.py (c1_faces_data.inc), which
// keeps only what the owner drew: each new frame is pieces of the game's
// own frames of the same file (a frame and an offset), plus pixels of its
// own. A baby's, child's or old creature's face is the adult's new face
// carried over (scaled, no blending: each pixel the commonest color under
// it) so its eyes lie where that set's own eyes are, then pieced the same
// way. A file that is not the one the faces were made on (another copy of
// the game, or heads replaced) is left as it is.
//
// Old age: the new faces have no old-age art of their own (the breeds' old
// faces gray only the hair), so the old and senile are grayed whole, faces
// and all, by SkeletalCreature (c1FacesMade, below), not here: grayed faces
// on a creature in its own colors looked wrong (owner, 2026-12-03).

#include "MadeArt.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace MadeArt {

std::vector<Rgba> unboxedHead(const std::string& name); // head_box.cpp

namespace {

#include "c1_faces_data.inc"

// a frame as the file stores it: 565, 0 clear
struct Px {
	int w = 0, h = 0;
	std::vector<uint16_t> v;
	uint16_t at(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? 0 : v[size_t(y) * w + x]; }
};

Px to565(const Rgba& a) {
	Px p;
	p.w = a.w, p.h = a.h;
	p.v.resize(size_t(a.w) * a.h);
	for (int y = 0; y < a.h; y++)
		for (int x = 0; x < a.w; x++) {
			const uint8_t* c = a.at(x, y);
			p.v[size_t(y) * a.w + x] = c[3] ? uint16_t(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)) : 0;
		}
	return p;
}

Rgba toRgba(const Px& p) {
	Rgba a(p.w, p.h);
	for (int y = 0; y < p.h; y++)
		for (int x = 0; x < p.w; x++)
			if (uint16_t v = p.v[size_t(y) * p.w + x]) {
				uint8_t* c = a.at(x, y);
				c[0] = uint8_t(((v >> 11) & 31) << 3), c[1] = uint8_t(((v >> 5) & 63) << 2), c[2] = uint8_t((v & 31) << 3), c[3] = 255;
			}
	return a;
}

long long fdiv(long long a, long long b) {
	long long q = a / b;
	return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
}

// art/c1_faces_embed.py resample(): src at scale S/1000, offset (TX, TY)/1000
Px carried(const Px& src, int S, int TX, int TY, int w, int h) {
	Px out;
	out.w = w, out.h = h;
	out.v.assign(size_t(w) * h, 0);
	auto span = [&](int i, int T, int n) {
		long long a = fdiv(fdiv((i * 1000LL - T) * 1000, S) + 500, 1000);
		long long b = fdiv(fdiv(((i + 1) * 1000LL - T) * 1000, S) + 500, 1000);
		return std::make_pair((int)std::max(0LL, a), (int)std::min((long long)n, b));
	};
	std::vector<uint16_t> opaque;
	std::vector<std::pair<uint16_t, int>> counts;
	for (int y = 0; y < h; y++) {
		auto [ya, yb] = span(y, TY, src.h);
		if (yb <= ya)
			continue;
		for (int x = 0; x < w; x++) {
			auto [xa, xb] = span(x, TX, src.w);
			if (xb <= xa)
				continue;
			opaque.clear();
			for (int sy = ya; sy < yb; sy++)
				for (int sx = xa; sx < xb; sx++)
					if (uint16_t v = src.at(sx, sy))
						opaque.push_back(v);
			if (opaque.empty() || opaque.size() * 2 < size_t(yb - ya) * (xb - xa))
				continue;
			counts.clear();
			for (uint16_t v : opaque) {
				auto it = std::find_if(counts.begin(), counts.end(), [&](auto& c) { return c.first == v; });
				if (it == counts.end())
					counts.push_back({v, 1});
				else
					it->second++;
			}
			// the commonest, the first seen of equals
			auto best = counts.begin();
			for (auto it = counts.begin(); it != counts.end(); ++it)
				if (it->second > best->second)
					best = it;
			out.v[size_t(y) * w + x] = best->first;
		}
	}
	return out;
}

const int kRefFrames[] = {8, 18, 28, 38, 48, 58, 88, 98, 108, 118};

uint32_t fingerprint(const std::vector<Px>& game) {
	uint32_t h = 2166136261u;
	auto add = [&](int v) {
		for (int byte : {v & 255, (v >> 8) & 255})
			h = (h ^ uint32_t(byte)) * 16777619u;
	};
	for (int r : kRefFrames) {
		const Px& a = game[r];
		add(a.w), add(a.h);
		for (uint16_t v : a.v)
			add(v);
	}
	return h;
}

// the file's frames with the new faces (as 565), or none
std::vector<Px> facesOf(const std::string& name) {
	static std::map<std::string, std::vector<Px>> made;
	if (auto it = made.find(name); it != made.end())
		return it->second;
	std::vector<Px>& out = made[name];
	// (as drawn: a03a's boxed frames, unboxed by head_box.cpp, are not
	// among the pieces' frames)
	std::vector<Rgba> rgba = gameSprite(name);
	if (rgba.size() != 120)
		return out;
	std::vector<Px> game;
	for (const Rgba& f : rgba)
		game.push_back(to565(f));
	bool known = false;
	for (const auto& f : kC1FaceFiles)
		if (name == f.name)
			known = fingerprint(game) == f.fnv;
	if (!known)
		return out;
	std::vector<Px> adult;
	if (name[2] != '3') {
		adult = facesOf(std::string("a") + name[1] + '3' + name[3]);
		if (adult.empty())
			return out;
	}
	std::vector<Px> frames = game;
	for (const C1FacePatch& p : kC1FacePatches) {
		if (name != p.name)
			continue;
		Px carry;
		if (p.carry[0])
			carry = carried(adult[p.frame], p.carry[0], p.carry[1], p.carry[2], p.w, p.h);
		Px f;
		f.w = p.w, f.h = p.h;
		f.v.assign(size_t(p.w) * p.h, 0);
		size_t i = 0;
		int color = p.color0;
		for (int r = 0; r < p.nruns; r++) {
			int code = kC1FaceRuns[(p.run0 + r) * 2], n = kC1FaceRuns[(p.run0 + r) * 2 + 1];
			for (int k = 0; k < n && i < f.v.size(); k++, i++) {
				int x = int(i % p.w), y = int(i / p.w);
				if (code == 15)
					f.v[i] = kC1FaceColors[color++];
				else if (code >= 1 && code <= p.npieces) {
					const int* pc = p.pieces[code - 1];
					const Px& ref = pc[0] < 0 ? carry : game[pc[0]];
					f.v[i] = ref.at(x + pc[1], y + pc[2]);
				}
			}
		}
		frames[p.frame] = f;
		// Old age: every face toward the camera is the sheet's (the adult's:
		// normal, happy, sad and angry as the game draws them, surprised and
		// sleepy as the owner did), carried over as the sleepy one (108) is,
		// so the old show none of the game's old-age art from the front
		// (owner, 2026-12-02: "replace the old face sprites with my new ones
		// across all sexes and expressions"; 2026-12-03: the normal face
		// was still the game's). The Brown Mouse male's angry faces (68, 78)
		// come unboxed (head_box.cpp).
		if (name[2] == '5' && p.frame == 108 && p.carry[0]) {
			std::vector<Px> unboxed;
			if (name == "a05a")
				for (const Rgba& r : unboxedHead("a03a"))
					unboxed.push_back(to565(r));
			for (int e = 0; e < 6; e++)
				for (int shut : {0, 10}) {
					int fr = e * 20 + 8 + shut;
					if (fr == 88 || fr == 98 || fr == 108)
						continue; // (the owner's, made above)
					const Px& src = !unboxed.empty() && (fr == 68 || fr == 78) ? unboxed[fr] : adult[fr];
					frames[fr] = carried(src, p.carry[0], p.carry[1], p.carry[2], std::max(p.w, game[fr].w), std::max(p.h, game[fr].h));
				}
		}
	}
	out = frames;
	return out;
}

std::vector<Rgba> withFaces(const std::string& name) {
	std::vector<Px> faces = facesOf(name);
	if (faces.empty())
		return name == "a03a" ? unboxedHead(name) : std::vector<Rgba>{};
	std::vector<Rgba> rgba = name == "a03a" ? unboxedHead(name) : gameSprite(name);
	std::vector<int> made;
	for (const C1FacePatch& p : kC1FacePatches)
		if (name == p.name)
			made.push_back(p.frame);
	if (name[2] == '5')
		for (int fr : {8, 18, 28, 38, 48, 58, 68, 78, 118})
			made.push_back(fr);
	for (int f : made)
		rgba[f] = toRgba(faces[f]);
	return rgba;
}

} // namespace

bool c1FacesMade(const std::string& name) {
	return !facesOf(name).empty();
}

namespace {

struct RegisterAll {
	RegisterAll() {
		for (const auto& f : kC1FaceFiles) {
			std::string name = f.name;
			Register(name, [name] { return withFaces(name); }, true);
		}
	}
} registerAll;

} // namespace

} // namespace MadeArt
