// a{sex}{stage}{slot} for the C1 norns (slots a, b, c, e, f, g; sexes 0 and
// 4; stages 0, 1, 3 and 5): the owner's new surprised and sleepy faces
// toward the camera (owner, 2026-12-02; frames 88, 98 and 108: surprised
// with eyes open and shut, sleepy with eyes open; for the old, also 118,
// sleepy with eyes shut, from the adult's). Every other frame is the game's,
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
// faces gray only the hair), so they are muted toward gray (owner,
// 2026-12-02: "make sure they tint in such a way to make them gray"), as
// far as the senile tint mutes a creature (SkeletalCreature: 0.55 gray,
// 0.08 lift). Breeds without old-age bodies (Brown Mouse, White Haired
// Pixie, Horse) are already muted whole by the engine's old tint (0.25,
// 0.04; OPENC2E_OLD_TINT), so their faces get only the rest; senile
// creatures get the senile tint on top, as every picture does.

#include "MadeArt.h"
#include "PathResolver.h"
#include "common/devenv.h"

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

// muted as ImageUtils::Mute does an RGBA picture
void mute(Rgba& a, float gray, float lift) {
	for (int y = 0; y < a.h; y++)
		for (int x = 0; x < a.w; x++) {
			uint8_t* p = a.at(x, y);
			if (p[3] == 0)
				continue;
			float r = p[0], g = p[1], b = p[2];
			float l = 0.299f * r + 0.587f * g + 0.114f * b;
			r += (l - r) * gray, g += (l - g) * gray, b += (l - b) * gray;
			r += (255 - r) * lift, g += (255 - g) * lift, b += (255 - b) * lift;
			p[0] = (uint8_t)std::clamp(r, 0.f, 255.f), p[1] = (uint8_t)std::clamp(g, 0.f, 255.f), p[2] = (uint8_t)std::clamp(b, 0.f, 255.f);
		}
}

bool hasImage(const std::string& name) {
	for (const char* ext : {".s16", ".c16", ".png"})
		if (!findImageFile(name + ext).empty())
			return true;
	return false;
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
		// old age: the sleepy face with its eyes shut (118, left as the
		// game's in the owner's sheet) is the adult's, carried over as the
		// eyes-open one (108) is, so the old show no old-age art on any new
		// face (owner, 2026-12-03)
		if (name[2] == '5' && p.frame == 108 && p.carry[0])
			frames[118] = carried(adult[118], p.carry[0], p.carry[1], p.carry[2], p.w, p.h);
	}
	out = frames;
	return out;
}

std::vector<Rgba> withFaces(const std::string& name) {
	std::vector<Px> faces = facesOf(name);
	if (faces.empty())
		return name == "a03a" ? unboxedHead(name) : std::vector<Rgba>{};
	std::vector<Rgba> rgba = name == "a03a" ? unboxedHead(name) : gameSprite(name);
	// old age: muted to the senile tint's gray in all; less where the engine
	// mutes the whole creature already (no old-age bodies, by the head's
	// own breed: the old tint)
	float gray = 0.55f, lift = 0.08f;
	const bool oldBodies = hasImage(std::string("b") + name[1] + "5" + name[3]) || (name[1] == '4' && hasImage(std::string("b05") + name[3]));
	if (!oldBodies) {
		float og = 0.25f, ol = 0.04f;
		if (const char* e = devenv("OPENC2E_OLD_TINT"))
			if (sscanf(e, "%f,%f", &og, &ol) < 1)
				og = ol = 0.0f;
		gray = 1.0f - (1.0f - gray) / (1.0f - og);
		lift = 1.0f - (1.0f - lift) / (1.0f - ol);
	}
	const bool old = name[2] == '5';
	std::vector<int> made;
	for (const C1FacePatch& p : kC1FacePatches)
		if (name == p.name)
			made.push_back(p.frame);
	if (old)
		made.push_back(118);
	for (int f : made) {
		rgba[f] = toRgba(faces[f]);
		if (old)
			mute(rgba[f], gray, std::max(0.0f, lift));
	}
	return rgba;
}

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
