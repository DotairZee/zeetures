// The Breed Builder (BreedBuilder.h). A project is a folder in the user data
// folder ("Breed Builder/<name>"): project.txt, the player's own pictures
// copied in unchanged (pictures/), and the undo history. The pictures are
// never altered: removing a background, scaling and turning are applied
// when the game's pictures are made from them.
//
// How the game's pictures are made (Sprites tab). A C2 body part has ten
// pictures per life stage: four angles facing right (0-3), the same four
// facing left (4-7), toward the camera (8) and away (9); a head has those
// ten with eyes open and shut for each of six expressions (120). The body
// data (.att) gives each of the ten its joints: two for a limb (the one it
// hangs from, then the one its child hangs from), the neck and a second
// point for a head, six for a body (neck, far thigh, near thigh, far arm,
// near arm, tail). The angle each picture shows is read from the reference
// breed's own body data (the line from one joint to the next), so nothing
// about the game's poses is written here.
//
//  * "Rotate one drawing": the side view is turned about its first joint to
//    each of the reference's four angles; facing left is the side view
//    mirrored (or the player's own facing-left drawing).
//  * "Draw each bend" (feet, owner 2026-11-22: a foot can't just be
//    rotated): each angle is its own drawing, placed at its joint and never
//    turned; a missing one is the nearest drawn bend turned to fit.
//  * Size: a drawing may be larger than the game's (owner, 2026-11-22). Auto
//    scales it so its joint-to-joint length matches the reference's; or a
//    percentage. A life stage not drawn is the nearest drawn one, scaled to
//    grow evenly between the ages drawn on either side of it (owner,
//    2026-12-24: an adolescent the size of a child); younger or older than
//    any drawn, by how much the game's reference breed grows.
//  * A head's faces (owner, 2026-11-23): each of the six feelings, eyes open
//    and shut, may have its own drawing for every view, the back view too
//    (ears may move with a feeling). A face not drawn shows another: eyes
//    shut, the same feeling's open eyes (or Neutral's shut, if the feeling
//    is not drawn at all); else Neutral's. Nothing is painted on (the owner
//    dropped generated eyelids the same day).

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "BreedImportRules.h"
#include "WindowFit.h"

#include "Breeds.h"
#include "Camera.h"
#include "C2KitsInternal.h"
#include "EmbeddedFiles.h"
#include "Engine.h"
#include "Hatchery.h"
#include "FileDialogs.h"
#include "ImGuiUtils.h"
#include "creatures/Achievements.h"
#include "creatures/BreedTraits.h"
#include "creatures/Experiments.h"
#include "creatures/Flight.h"
#include "creatures/Hopping.h"
#include "WorldSave.h"
#include "creatures/Lightning.h"
#include "creatures/Pheromones.h"
#include "VoiceData.h"
#include "PathResolver.h"
#include "PointerAgent.h"
#include "UiLanguage.h"
#include "World.h"
#include "common/Random.h"
#include "common/backend/Backend.h"
#include "common/devenv.h"
#include "common/io/FileReader.h"
#include "common/io/SpanReader.h"
#include "creatures/BreedSlots.h"
#include "creatures/Breeding.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/TestCreatures.h"
#include "creatures/oldCreature.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/attFile.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"

#include <chrono>
#include <SDL3/SDL_dialog.h>
#include <algorithm>
#include <imgui_internal.h>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <imgui.h>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <sstream>

namespace fs = std::filesystem;

namespace Openc2eImgui {

bool ImportBreedPackQuietly(const std::string& path, const std::string& name, bool inPlaceOfGame, std::string& message, const std::string& clashSlot); // BreedersKit.cpp

namespace Builder {

// ---- body parts ---------------------------------------------------------------------

int JointCount(int pi) {
	return pi == 0 ? 6 : 2;
}
bool IsFoot(int pi) {
	return PARTS[pi].letter == 'e' || PARTS[pi].letter == 'h';
}
int PartIndex(char letter) {
	for (int i = 0; i < 14; i++)
		if (PARTS[i].letter == letter)
			return i;
	return -1;
}

// ---- pictures -----------------------------------------------------------------------

Pic NewPic(int w, int h) {
	Pic p;
	p.w = std::max(0, w);
	p.h = std::max(0, h);
	p.px.assign(size_t(p.w) * p.h * 4, 0);
	return p;
}

Pic FromImage(const ::Image& im) {
	Pic p = NewPic(im.width, im.height);
	const uint8_t* d = im.data.data();
	for (int i = 0; i < im.width * im.height; i++) {
		uint8_t* o = &p.px[size_t(i) * 4];
		switch (im.format) {
			case if_rgba32:
				std::memcpy(o, d + size_t(i) * 4, 4);
				break;
			case if_rgb565:
			case if_rgb555: {
				uint16_t v = d[i * 2] | (d[i * 2 + 1] << 8);
				if (im.format == if_rgb565)
					o[0] = ((v >> 11) & 31) << 3, o[1] = ((v >> 5) & 63) << 2, o[2] = (v & 31) << 3;
				else
					o[0] = ((v >> 10) & 31) << 3, o[1] = ((v >> 5) & 31) << 3, o[2] = (v & 31) << 3;
				o[3] = v ? 255 : 0; // the game's pictures: black is see-through
				break;
			}
			case if_rgb24:
				o[0] = d[i * 3], o[1] = d[i * 3 + 1], o[2] = d[i * 3 + 2], o[3] = 255;
				break;
			case if_bgr24:
				o[0] = d[i * 3 + 2], o[1] = d[i * 3 + 1], o[2] = d[i * 3], o[3] = 255;
				break;
			case if_index8: {
				Color c = im.palette ? im.palette[d[i]] : Color{d[i], d[i], d[i], 255};
				o[0] = c.r, o[1] = c.g, o[2] = c.b, o[3] = 255;
				break;
			}
		}
	}
	return p;
}

::Image ToImage(const Pic& p) {
	::Image im;
	im.width = p.w;
	im.height = p.h;
	im.format = if_rgba32;
	im.data = shared_array<uint8_t>(p.px.begin(), p.px.end());
	return im;
}

Pic LoadPic(const fs::path& path) {
	try {
		MultiImage m = ImageUtils::ReadImage(path);
		if (!m.empty() && m[0])
			return FromImage(m[0]);
	} catch (const std::exception&) {
	}
	return {};
}

// A picture's plain background made see-through: every pixel joined to the
// edge whose colour is close to the corners' (for drawings saved without
// transparency). A picture with any see-through pixel is left as it is.
Pic CutBackground(const Pic& src) {
	Pic p = src;
	if (p.empty())
		return p;
	for (size_t i = 3; i < p.px.size(); i += 4)
		if (p.px[i] < 250)
			return p;
	const uint8_t* c = p.at(0, 0);
	int br = c[0], bg = c[1], bb = c[2];
	auto near_ = [&](int x, int y) {
		const uint8_t* q = p.at(x, y);
		return std::abs(q[0] - br) + std::abs(q[1] - bg) + std::abs(q[2] - bb) < 60 && q[3] > 0;
	};
	std::vector<std::pair<int, int>> stack;
	for (int x = 0; x < p.w; x++)
		stack.push_back({x, 0}), stack.push_back({x, p.h - 1});
	for (int y = 0; y < p.h; y++)
		stack.push_back({0, y}), stack.push_back({p.w - 1, y});
	while (!stack.empty()) {
		auto [x, y] = stack.back();
		stack.pop_back();
		if (x < 0 || y < 0 || x >= p.w || y >= p.h || !near_(x, y))
			continue;
		p.at(x, y)[3] = 0;
		stack.push_back({x + 1, y}), stack.push_back({x - 1, y}), stack.push_back({x, y + 1}), stack.push_back({x, y - 1});
	}
	return p;
}

// premultiplied sample at a pixel (0 outside)
inline void Premul(const Pic& p, int x, int y, float out[4]) {
	if (x < 0 || y < 0 || x >= p.w || y >= p.h) {
		out[0] = out[1] = out[2] = out[3] = 0;
		return;
	}
	const uint8_t* q = p.at(x, y);
	float a = q[3] / 255.f;
	out[0] = q[0] * a, out[1] = q[1] * a, out[2] = q[2] * a, out[3] = a;
}

void PutPremul(Pic& p, int x, int y, const float s[4]) {
	uint8_t* o = p.at(x, y);
	if (s[3] <= 0.001f) {
		o[0] = o[1] = o[2] = o[3] = 0;
		return;
	}
	for (int c = 0; c < 3; c++)
		o[c] = (uint8_t)std::clamp(s[c] / s[3] + 0.5f, 0.f, 255.f);
	o[3] = (uint8_t)std::clamp(s[3] * 255.f + 0.5f, 0.f, 255.f);
}

// scaled by k: averaged over each new pixel's area when smaller, smooth when larger
Pic ScalePic(const Pic& src, float k) {
	if (src.empty() || std::fabs(k - 1) < 0.001f)
		return src;
	int w = std::max(1, (int)std::lround(src.w * k)), h = std::max(1, (int)std::lround(src.h * k));
	Pic out = NewPic(w, h);
	float kx = (float)src.w / w, ky = (float)src.h / h;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			float acc[4] = {0, 0, 0, 0}, s[4];
			if (k < 1) {
				int x0 = (int)(x * kx), x1 = std::max(x0 + 1, (int)((x + 1) * kx));
				int y0 = (int)(y * ky), y1 = std::max(y0 + 1, (int)((y + 1) * ky));
				int n = 0;
				for (int yy = y0; yy < y1; yy++)
					for (int xx = x0; xx < x1; xx++, n++) {
						Premul(src, xx, yy, s);
						for (int c = 0; c < 4; c++)
							acc[c] += s[c];
					}
				for (int c = 0; c < 4; c++)
					acc[c] /= std::max(1, n);
			} else {
				float fx = (x + 0.5f) * kx - 0.5f, fy = (y + 0.5f) * ky - 0.5f;
				int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
				float tx = fx - ix, ty = fy - iy;
				for (int j = 0; j < 4; j++) {
					int dx = j & 1, dy = j >> 1;
					float wgt = (dx ? tx : 1 - tx) * (dy ? ty : 1 - ty);
					Premul(src, ix + dx, iy + dy, s);
					for (int c = 0; c < 4; c++)
						acc[c] += s[c] * wgt;
				}
			}
			PutPremul(out, x, y, acc);
		}
	return out;
}

Pic FlipPic(const Pic& src) {
	Pic out = NewPic(src.w, src.h);
	for (int y = 0; y < src.h; y++)
		for (int x = 0; x < src.w; x++)
			std::memcpy(out.at(src.w - 1 - x, y), src.at(x, y), 4);
	return out;
}

// turned by `a` radians (clockwise on screen) about `pivot`; the joints are
// carried along. The picture grows to hold every corner.
Pic RotatePic(const Pic& src, float a, Pt pivot, std::vector<Pt>& joints) {
	if (src.empty() || std::fabs(a) < 0.0005f)
		return src;
	float c = std::cos(a), s = std::sin(a);
	auto fwd = [&](float x, float y) { return Pt{c * (x - pivot.x) - s * (y - pivot.y) + pivot.x, s * (x - pivot.x) + c * (y - pivot.y) + pivot.y}; };
	float lx = 1e9, ly = 1e9, hx = -1e9, hy = -1e9;
	for (auto [x, y] : {std::pair<float, float>{-0.5f, -0.5f}, {src.w - 0.5f, -0.5f}, {-0.5f, src.h - 0.5f}, {src.w - 0.5f, src.h - 0.5f}}) {
		Pt p = fwd(x, y);
		lx = std::min(lx, p.x), ly = std::min(ly, p.y), hx = std::max(hx, p.x), hy = std::max(hy, p.y);
	}
	int ox = (int)std::floor(lx + 0.5f), oy = (int)std::floor(ly + 0.5f);
	Pic out = NewPic((int)std::ceil(hx - 0.5f) - ox + 1, (int)std::ceil(hy - 0.5f) - oy + 1);
	for (int y = 0; y < out.h; y++)
		for (int x = 0; x < out.w; x++) {
			float dx = x + ox - pivot.x, dy = y + oy - pivot.y;
			float sx = c * dx + s * dy + pivot.x, sy = -s * dx + c * dy + pivot.y;
			int ix = (int)std::floor(sx), iy = (int)std::floor(sy);
			float tx = sx - ix, ty = sy - iy, acc[4] = {0, 0, 0, 0}, v[4];
			for (int j = 0; j < 4; j++) {
				int ddx = j & 1, ddy = j >> 1;
				float wgt = (ddx ? tx : 1 - tx) * (ddy ? ty : 1 - ty);
				Premul(src, ix + ddx, iy + ddy, v);
				for (int k = 0; k < 4; k++)
					acc[k] += v[k] * wgt;
			}
			PutPremul(out, x, y, acc);
		}
	for (auto& j : joints)
		if (j.set()) {
			Pt p = fwd(j.x, j.y);
			j = {p.x - ox, p.y - oy};
		}
	return out;
}

// cut to what shows (alpha at least half), sides a multiple of 4 as the game's own
Pic CropPic(const Pic& src, std::vector<Pt>& joints) {
	int lx = src.w, ly = src.h, hx = -1, hy = -1;
	for (int y = 0; y < src.h; y++)
		for (int x = 0; x < src.w; x++)
			if (src.at(x, y)[3] >= 128)
				lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x), hy = std::max(hy, y);
	if (hx < 0)
		return NewPic(4, 4);
	int w = (hx - lx + 4) / 4 * 4, h = (hy - ly + 4) / 4 * 4;
	Pic out = NewPic(w, h);
	for (int y = ly; y <= hy; y++)
		for (int x = lx; x <= hx; x++)
			std::memcpy(out.at(x - lx, y - ly), src.at(x, y), 4);
	for (auto& j : joints)
		if (j.set())
			j = {j.x - lx, j.y - ly};
	return out;
}

// (the game's joints have no minus sign: one left of its picture or above it
// would be put at the edge, and what hangs there would be out of its place)
Pic RoomForJoints(const Pic& src, std::vector<Pt>& joints) {
	int left = 0, above = 0;
	for (auto& j : joints)
		left = std::max(left, (int)std::ceil(-j.x)), above = std::max(above, (int)std::ceil(-j.y));
	if (!left && !above)
		return src;
	Pic out = NewPic((src.w + left + 3) / 4 * 4, (src.h + above + 3) / 4 * 4);
	for (int y = 0; y < src.h; y++)
		std::memcpy(out.at(left, y + above), src.at(0, y), 4 * (size_t)src.w);
	for (auto& j : joints)
		j = {j.x + left, j.y + above};
	return out;
}

std::vector<uint8_t> S16Bytes(const std::vector<Pic>& frames) {
	std::vector<uint8_t> out;
	auto put16 = [&](uint32_t v) { out.push_back(v & 255), out.push_back((v >> 8) & 255); };
	auto put32 = [&](uint32_t v) { put16(v & 0xffff), put16(v >> 16); };
	put32(1); // RGB 565
	put16((uint32_t)frames.size());
	uint32_t offset = 6 + 8 * (uint32_t)frames.size();
	for (auto& f : frames) {
		put32(offset);
		put16(f.w);
		put16(f.h);
		offset += f.w * f.h * 2;
	}
	for (auto& f : frames)
		for (int y = 0; y < f.h; y++)
			for (int x = 0; x < f.w; x++) {
				const uint8_t* q = f.at(x, y);
				uint16_t v = q[3] < 128 ? 0 : (uint16_t)(((q[0] >> 3) << 11) | ((q[1] >> 2) << 5) | (q[2] >> 3));
				if (q[3] >= 128 && v == 0)
					v = 1 << 5; // a black that shows (0 is see-through)
				put16(v);
			}
	return out;
}
void WriteS16(const fs::path& path, const std::vector<Pic>& frames) {
	const auto out = S16Bytes(frames);
	std::ofstream(path, std::ios::binary).write((const char*)out.data(), out.size());
}

std::string AttText(const std::vector<std::vector<Pt>>& joints) {
	std::string s;
	for (auto& line : joints) {
		for (size_t i = 0; i < line.size(); i++)
			s += fmt::format("{}{} {}", i ? " " : "", std::max(0, (int)std::lround(line[i].x)), std::max(0, (int)std::lround(line[i].y)));
		s += "\r\n";
	}
	return s;
}
void WriteAtt(const fs::path& path, const std::vector<std::vector<Pt>>& joints) {
	std::ofstream(path, std::ios::binary) << AttText(joints);
}

// ---- the project ----------------------------------------------------------------------

Project s_proj;
bool s_haveProject = false;
fs::path s_dir;
std::vector<std::string> s_undo, s_redo;
int s_gen = 1; // raised on every change to the pictures: made pictures are remade
int s_textGen = 1; // raised on every change
int s_opened = 0; // raised with each project opened or begun
double s_savedAt = -1;
std::string s_message;

fs::path ProjectsRoot() {
	return getUserDataDir() / "Breed Builder";
}

std::string JointsText(const std::vector<Pt>& j) {
	std::string s;
	for (size_t i = 0; i < j.size(); i++)
		s += fmt::format("{}{:.1f},{:.1f}", i ? ";" : "", j[i].x, j[i].y);
	return s;
}

// a slot, where a project file may say "none" instead: the slot of that name
// goes in capitals, which are read as any others
std::string SlotOrNone(int slot) {
	if (slot >= OTHER_KIND) // ("1/h": a grendel's. An older Builder makes nothing of it, and has the part to be drawn)
		return fmt::format("{}/{}", slot / OTHER_KIND - 1, breedSlotName(slot % OTHER_KIND));
	const std::string name = slot == LEFT_OUT ? "none" : breedSlotName(slot);
	return slot != LEFT_OUT && name == "none" ? "NONE" : name;
}
int SlotFrom(const std::string& text) { // (-1: none)
	const bool other = text.size() > 2 && text[1] == '/' && text[0] >= '0' && text[0] <= '2';
	const int slot = breedSlotFromName(other ? text.substr(2) : text);
	return slot < 0 || slot >= BREED_SLOTS ? -1 : other ? slot + OTHER_KIND * (text[0] - '0' + 1) : slot;
}

std::string Serialize(const Project& p) {
	std::string s = "zeetures-breed-builder 1\n";
	s += "name=" + p.name + "\n";
	s += fmt::format("species={}\n", p.species);
	s += "slot=" + (p.slot >= 0 ? breedSlotName(p.slot) : std::string()) + "\n";
	s += "reference=" + (p.refSlot >= 0 ? breedSlotName(p.refSlot) : std::string()) + "\n";
	s += "installed=" + p.installed + "\n";
	if (p.way == DRAWN)
		s += "way=drawn\n";
	if (p.step)
		s += fmt::format("step={}\n", p.step);
	for (int w = 0; w < 3; w++) {
		for (auto& [part, c] : p.paint[w])
			s += fmt::format("paint={},{},{},{},{},{}{}\n", w, PaintLetter(part), c.rgb[0], c.rgb[1], c.rgb[2], c.percent, c.mouth ? ",mouth" : "");
		for (auto& [part, c] : p.pattern[w])
			s += fmt::format("pattern={},{},{},{},{},{},{},{}\n", w, PaintLetter(part), c.kind, c.rgb[0], c.rgb[1], c.rgb[2], c.percent, c.size);
		if (const TintGenes& t = p.tint[w]; t.on)
			s += fmt::format("tint={},{},{},{},{},{}\n", w, t.v[0], t.v[1], t.v[2], t.v[3], t.v[4]);
	}
	if (p.paintEyes)
		s += "painteyes=1\n";
	if (!p.genomeFile.empty())
		s += "genome=" + p.genomeFile + "\ngenomelabel=" + p.genomeLabel + "\n";
	if (!p.character.empty())
		s += "character=" + p.character + "\n";
	for (auto& [k, v] : p.dials)
		if (v)
			s += fmt::format("dial={},{}\n", k, v);
	for (int g : p.cutGenes)
		s += fmt::format("cutgene={}\n", g);
	for (auto& [at, v] : p.geneBytes)
		s += fmt::format("genebyte={},{},{}\n", at.first, at.second, v);
	for (auto& g : p.addedGenes) {
		s += "addgene=";
		for (uint8_t b : g)
			s += fmt::format("{:02x}", b);
		s += "\n";
	}
	if (p.milkOnly)
		s += "milkonly=1\n";
	if (!p.tried.empty())
		s += "tried=" + p.tried + "\n";
	std::istringstream traits(BreedTraits::write(p.traits));
	for (std::string line; std::getline(traits, line);)
		s += "trait " + line + "\n";
	for (auto& [slot, from] : p.sources) // (which breeds those are: BreedBuilderSources.cpp)
		if (std::any_of(std::begin(p.parts), std::end(p.parts), [&](auto& pt) { return pt.from == slot; }) || std::any_of(std::begin(p.hers), std::end(p.hers), [&](auto& h) { return h.taken && h.from == slot; }))
			s += fmt::format("taken={}|{}|{}\n", SlotOrNone(slot), from.name, from.file);
	for (int i = 0; i < 14; i++) {
		const Part& pt = p.parts[i];
		s += fmt::format("part {} drawEach={} auto={} percent={:.1f} mirror={}{}\n", PARTS[i].letter, (int)pt.drawEach, (int)pt.autoSize, pt.percent, (int)pt.mirror, pt.from >= 0 || pt.from == LEFT_OUT ? " from=" + SlotOrNone(pt.from) : "");
		for (auto& [age, vs] : pt.ages)
			for (auto& [key, v] : vs)
				s += fmt::format("view {} {} {} cut={} joints={} file={}\n", PARTS[i].letter, age, key, (int)v.cut, JointsText(v.joints), v.file);
		// (what the females have of their own; nothing here, and they are as the males)
		const Hers& h = p.hers[i];
		if (h.taken || h.sized)
			s += fmt::format("females {}{}{}\n", PARTS[i].letter, !h.taken ? "" : " from=" + (h.from >= 0 || h.from == LEFT_OUT ? SlotOrNone(h.from) : "drawn"), h.sized ? fmt::format(" auto={} percent={:.1f}", (int)h.autoSize, h.percent) : "");
		for (auto& [age, vs] : h.ages)
			for (auto& [key, v] : vs)
				s += fmt::format("view {} {} {} sex=female cut={} joints={} file={}\n", PARTS[i].letter, age, key, (int)v.cut, JointsText(v.joints), v.file);
		// (the body with its wings open: as a view, by another word, which a
		// Builder from before there were any passes over)
		for (auto* flight : {&pt.flight, &h.flight})
			for (auto& [age, vs] : *flight)
				for (auto& [key, v] : vs)
					s += fmt::format("flightview {} {} {}{}{} cut={} joints={} file={}\n", PARTS[i].letter, age, ViewOf(key), key >= FLYING + 10 ? fmt::format(" wings={}", (key - FLYING) / 10 + 1) : "", flight == &h.flight ? " sex=female" : "", (int)v.cut, JointsText(v.joints), v.file);
	}
	return s;
}

bool Deserialize(const std::string& text, Project& p) {
	std::istringstream in(text);
	std::string line;
	if (!std::getline(in, line) || line.rfind("zeetures-breed-builder", 0) != 0)
		return false;
	p = Project{};
	for (int i = 0; i < 14; i++)
		p.parts[i].drawEach = IsFoot(i);
	auto field = [](const std::string& l, const std::string& key) -> std::string {
		size_t at = l.find(" " + key + "=");
		if (at == std::string::npos)
			return "";
		at += key.size() + 2;
		size_t end = key == "file" ? std::string::npos : l.find(' ', at);
		return l.substr(at, end == std::string::npos ? std::string::npos : end - at);
	};
	auto fromField = [](const std::string& from) {
		return from.empty() || from == "drawn" ? NOT_TAKEN : from == "none" ? LEFT_OUT : SlotFrom(from);
	};
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		auto eq = line.find('=');
		if (line.rfind("part ", 0) == 0 && line.size() > 6) {
			int i = PartIndex(line[5]);
			if (i < 0)
				continue;
			Part& pt = p.parts[i];
			pt.drawEach = field(line, "drawEach") == "1";
			pt.autoSize = field(line, "auto") != "0";
			pt.percent = (float)std::atof(field(line, "percent").c_str());
			if (pt.percent <= 0)
				pt.percent = 100;
			pt.mirror = field(line, "mirror") != "0";
			pt.from = fromField(field(line, "from"));
		} else if (line.rfind("females ", 0) == 0 && line.size() > 8) {
			const int i = PartIndex(line[8]);
			if (i < 0)
				continue;
			Hers& h = p.hers[i];
			const std::string from = field(line, "from");
			h.taken = !from.empty(), h.from = fromField(from);
			h.percent = (float)std::atof(field(line, "percent").c_str());
			h.sized = h.percent > 0, h.autoSize = field(line, "auto") != "0";
		} else if (const size_t word = line.rfind("view ", 0) == 0 ? 5 : line.rfind("flightview ", 0) == 0 ? 11 : 0; word && line.size() > word + 1) {
			const bool flight = word == 11;
			int i = PartIndex(line[word]);
			int age = -1, key = -1;
			if (i < 0 || std::sscanf(line.c_str() + word + 1, "%d %d", &age, &key) != 2 || age < 0 || age > 6 || key < 0 || key > (i == 1 ? 119 : 9) || (flight && i != 0))
				continue;
			View v;
			v.cut = field(line, "cut") == "1";
			v.file = field(line, "file");
			std::stringstream js(field(line, "joints"));
			std::string one;
			while (std::getline(js, one, ';')) {
				Pt q;
				if (std::sscanf(one.c_str(), "%f,%f", &q.x, &q.y) == 2)
					v.joints.push_back(q);
			}
			v.joints.resize(JointCount(i));
			const bool hers = field(line, "sex") == "female";
			const std::string wings = field(line, "wings"); // (1 if it does not say)
			const int position = wings.empty() ? 0 : std::atoi(wings.c_str()) - 1;
			if (flight && (position < 0 || position >= BreedTraits::WING_POSITIONS))
				continue;
			if (flight)
				(hers ? p.hers[i].flight : p.parts[i].flight)[age][FLYING + 10 * position + key] = v;
			else
				(hers ? p.hers[i].ages : p.parts[i].ages)[age][key] = v;
		} else if (line.rfind("trait ", 0) == 0 && eq != std::string::npos) {
			BreedTraits::readLine(line.substr(6, eq - 6), line.substr(eq + 1), p.traits);
		} else if (eq != std::string::npos) {
			std::string k = line.substr(0, eq), v = line.substr(eq + 1);
			int a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
			char letter = 0;
			if (k == "name")
				p.name = v;
			else if (k == "species")
				p.species = std::clamp(std::atoi(v.c_str()), 0, 3);
			else if (k == "slot")
				p.slot = v.empty() ? -1 : breedSlotFromName(v);
			else if (k == "reference")
				p.refSlot = v.empty() ? -1 : breedSlotFromName(v);
			else if (k == "taken") {
				const size_t one = v.find('|'), two = one == std::string::npos ? one : v.find('|', one + 1);
				const int slot = two == std::string::npos ? -1 : SlotFrom(v.substr(0, one));
				if (slot >= 0)
					p.sources[slot] = {v.substr(one + 1, two - one - 1), v.substr(two + 1)};
			} else if (k == "way")
				p.way = v == "drawn" ? DRAWN : MIXED;
			else if (k == "step")
				p.step = std::clamp(std::atoi(v.c_str()), 0, 7);
			else if (k == "flight")
				p.traits.flight = std::clamp(std::atoi(v.c_str()), 0, 3); // (before the Genome tab)
			else if (k == "paint" && std::sscanf(v.c_str(), "%d,%c,%d,%d,%d,%d", &a, &letter, &b, &c, &d, &e) == 6 && a >= 0 && a < 3 && PaintIndex(letter) >= 0)
				p.paint[a][PaintIndex(letter)] = Paint{{(uint8_t)b, (uint8_t)c, (uint8_t)d}, std::clamp(e, 0, 100), v.size() > 6 && v.compare(v.size() - 6, 6, ",mouth") == 0};
			else if (int size = 0; k == "pattern" && std::sscanf(v.c_str(), "%d,%c,%d,%d,%d,%d,%d,%d", &a, &letter, &f, &b, &c, &d, &e, &size) == 8 && a >= 0 && a < 3 && PaintIndex(letter) >= 0)
				p.pattern[a][PaintIndex(letter)] = Pattern{f < 0 || f > Pattern::STRIPES ? Pattern::NONE : f, {(uint8_t)b, (uint8_t)c, (uint8_t)d}, std::clamp(e, 0, 100), std::clamp(size, 0, 100)};
			else if (k == "painteyes")
				p.paintEyes = v == "1";
			else if (k == "tint" && std::sscanf(v.c_str(), "%d,%d,%d,%d,%d,%d", &a, &b, &c, &d, &e, &f) == 6 && a >= 0 && a < 3) {
				p.tint[a] = TintGenes{true, {b, c, d, e, f}};
				for (int& x : p.tint[a].v)
					x = std::clamp(x, -255, 510); // (beyond 0-255: see TintWanted)
			} else if (k == "genome")
				p.genomeFile = fs::path(v).filename().string();
			else if (k == "genomelabel")
				p.genomeLabel = v;
			else if (k == "character")
				p.character = v;
			else if (k == "dial" && v.find(',') != std::string::npos)
				p.dials[v.substr(0, v.find(','))] = std::clamp(std::atoi(v.c_str() + v.find(',') + 1), -100, 100);
			else if (k == "cutgene")
				p.cutGenes.insert(std::atoi(v.c_str()));
			else if (k == "genebyte" && std::sscanf(v.c_str(), "%d,%d,%d", &a, &b, &c) == 3 && a >= 0 && b >= 0)
				p.geneBytes[{a, b}] = std::clamp(c, 0, 255);
			else if (k == "addgene") {
				std::vector<uint8_t> g;
				for (size_t i = 0; i + 1 < v.size(); i += 2)
					g.push_back((uint8_t)std::strtoul(v.substr(i, 2).c_str(), nullptr, 16));
				if (g.size() >= 7)
					p.addedGenes.push_back(g);
			} else if (k == "milkonly")
				p.milkOnly = v == "1";
			else if (k == "tried")
				p.tried = v;
			else if (k == "installed")
				p.installed = v;
		}
	}
	return true;
}

std::string ReadText(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void SaveProject() {
	if (!s_haveProject)
		return;
	std::error_code ec;
	fs::create_directories(s_dir / "pictures", ec);
	std::ofstream(s_dir / "project.txt", std::ios::binary) << Serialize(s_proj);
	// the undo history is kept with the project, so it lasts between sessions
	std::ofstream h(s_dir / "history.txt", std::ios::binary);
	for (auto& u : s_undo)
		h << u << "=====\n";
	s_savedAt = ImGui::GetTime();
}

const View* FindView(const Part& pt, int age, int key); // (below)

// a female's drawing that is the males' after all (a joint clicked, and not
// moved) is not one of her own: she goes on following them
void Tidy() {
	if (!s_previewFemale)
		return;
	for (int i = 0; i < 14; i++)
		for (auto* ages : {&s_proj.hers[i].ages, &s_proj.hers[i].flight})
			for (auto a = ages->begin(); a != ages->end();) {
				std::erase_if(a->second, [&](auto& one) {
					const View *his = FindView(s_proj.parts[i], a->first, one.first), &v = one.second;
					return his && his->file == v.file && his->cut == v.cut && std::equal(v.joints.begin(), v.joints.end(), his->joints.begin(), his->joints.end(), [](Pt p, Pt q) { return p.x == q.x && p.y == q.y; });
				});
				a = a->second.empty() ? ages->erase(a) : std::next(a);
			}
}

// call before every change: keeps the state for Undo
int s_held = 0; // (OneChange)
OneChange::OneChange() {
	Change();
	s_held++;
}
OneChange::~OneChange() {
	if (!--s_held)
		Changed();
}

void Change() {
	if (s_held)
		return;
	s_undo.push_back(Serialize(s_proj));
	if (s_undo.size() > 60)
		s_undo.erase(s_undo.begin());
	s_redo.clear();
}
// call after every change
void Changed() {
	Tidy();
	s_gen++, s_textGen++;
	if (!s_held)
		SaveProject();
}
void ChangedText(bool save) {
	s_textGen++;
	if (save && !s_held)
		SaveProject();
}

// (the last of `from` that is not as the breed is now, which goes to `to`)
void Back(std::vector<std::string>& from, std::vector<std::string>& to) {
	const std::string now = Serialize(s_proj);
	while (!from.empty() && from.back() == now)
		from.pop_back();
	if (from.empty())
		return;
	const int step = s_proj.step;
	to.push_back(now);
	Deserialize(from.back(), s_proj);
	s_proj.name = s_dir.filename().string(); // (renamed since)
	s_proj.step = step; // (how far its maker has come is no change to it)
	SettleSources(s_proj);
	from.pop_back();
	Changed();
}
void Undo() {
	Back(s_undo, s_redo);
}
void Redo() {
	Back(s_redo, s_undo);
}

// Ctrl+Z and Ctrl+Y (owner, 2026-12-26), while the Builder is the window in
// use. A text box being typed in has them first, for its own words (ImGui
// gives the keys to the innermost who asks), and the game's own Undo of an
// object moved by hand not at all (BreedBuilderHasKey).
int s_inUse = -10; // the last frame it was
void UndoKeys() {
	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
		s_inUse = ImGui::GetFrameCount();
	const bool undo = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_Repeat);
	const bool redo = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_Repeat) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_Repeat);
	if (!s_haveProject || (!undo && !redo) || ImGui::IsMouseDown(ImGuiMouseButton_Left)) // (not amid a drag)
		return;
	undo ? Undo() : Redo();
	NameAgain();
}

int DefaultReference(int species) {
	// the species' standard breed: the game's own with every part, lowest
	// slot; one with a tail, if there is one (the norns brought over from
	// Creatures 1 come first and have tail files with nothing in them, so
	// a tail had nothing to be fitted to: found 2026-12-24)
	for (bool tail : {true, false})
		for (auto& b : KnownBreeds())
			if (b.species == species && b.inGame && b.parts.size() >= 14 && b.bodyData && (!tail || HasTail(species, b.slot)))
				return b.slot;
	for (auto& b : KnownBreeds())
		if (b.species == species && b.parts.size() >= 14)
			return b.slot;
	return 0;
}

bool OpenProject(const fs::path& dir) {
	Project p;
	if (!Deserialize(ReadText(dir / "project.txt"), p))
		return false;
	SettleSources(p);
	s_proj = p;
	s_dir = dir;
	s_haveProject = true;
	s_previewFemale = false;
	if (s_proj.refSlot < 0)
		s_proj.refSlot = DefaultReference(s_proj.species);
	s_undo.clear();
	s_redo.clear();
	std::string hist = ReadText(dir / "history.txt"), cur;
	std::istringstream hin(hist);
	std::string line;
	while (std::getline(hin, line)) {
		if (line == "=====") {
			s_undo.push_back(cur);
			cur.clear();
		} else
			cur += line + "\n";
	}
	s_gen++, s_textGen++, s_opened++;
	std::ofstream(ProjectsRoot() / "last.txt") << dir.filename().string();
	return true;
}

// a breed's name as its project's folder has it
std::string FolderName(const std::string& name) {
	std::string clean;
	for (char c : name)
		if (c != '/' && c != '\\' && c != ':' && c != '|' && c != '*' && c != '?' && c != '"' && c != '<' && c != '>' && (unsigned char)c >= ' ')
			clean += c;
	while (!clean.empty() && (clean.back() == ' ' || clean.back() == '.'))
		clean.pop_back();
	while (!clean.empty() && (clean.front() == ' ' || clean.front() == '.'))
		clean.erase(clean.begin());
	return clean;
}

bool ProjectExists(const std::string& name) {
	std::error_code ec;
	return fs::exists(ProjectsRoot() / FolderName(name), ec);
}

// (its folder with it, so that every list of them has the new name; false:
// there is one of that name, or the folder can't be renamed)
bool RenameProject(const std::string& name) {
	const std::string clean = FolderName(name);
	if (clean.empty())
		return false;
	const fs::path dir = ProjectsRoot() / clean;
	if (clean != s_dir.filename().string()) {
		std::error_code ec;
		if (fs::exists(dir, ec) && !fs::equivalent(dir, s_dir, ec)) // (the same one: only its capitals differ)
			return false;
		fs::rename(s_dir, dir, ec);
		if (ec)
			return false;
		s_dir = dir;
	}
	s_proj.name = clean;
	s_proj.traits.name = name == clean ? "" : name;
	std::ofstream(ProjectsRoot() / "last.txt") << clean;
	Changed();
	return true;
}

// a project's file read, without opening it
bool PeekProject(const fs::path& dir, Project& p) {
	if (!Deserialize(ReadText(dir / "project.txt"), p))
		return false;
	p.name = dir.filename().string();
	SettleSources(p);
	if (p.refSlot < 0)
		p.refSlot = DefaultReference(p.species);
	return true;
}

bool Untouched() {
	return s_undo.empty();
}

void CloseProject() {
	SaveProject();
	s_haveProject = false;
	s_proj = Project{};
	s_dir.clear();
	s_undo.clear(), s_redo.clear();
	s_gen++, s_textGen++;
}

// (with generations of its own, so that what was made for the open project is
// still good after)
Aside::Aside(Project p, fs::path dir)
	: proj(std::move(s_proj)), was(std::move(s_dir)), gen(s_gen), textGen(s_textGen) {
	static int apart = 1 << 29;
	s_proj = std::move(p), s_dir = std::move(dir);
	s_gen = s_textGen = ++apart;
}
Aside::~Aside() {
	s_proj = std::move(proj), s_dir = std::move(was);
	s_gen = gen, s_textGen = textGen;
}

bool NewProject(const std::string& name, int species) {
	const std::string clean = FolderName(name);
	if (clean.empty())
		return false;
	fs::path dir = ProjectsRoot() / clean;
	std::error_code ec;
	if (fs::exists(dir / "project.txt"))
		return OpenProject(dir);
	fs::create_directories(dir / "pictures", ec);
	s_proj = Project{};
	s_proj.name = clean;
	s_proj.species = species;
	s_proj.traits.founders["richmilk"] = 0; // (none, unless it is chosen: owner, 2026-12-26)
	s_proj.refSlot = DefaultReference(species);
	for (int i = 0; i < 14; i++)
		s_proj.parts[i].drawEach = IsFoot(i);
	s_dir = dir;
	s_haveProject = true;
	s_previewFemale = false;
	s_undo.clear();
	s_redo.clear();
	SaveProject();
	std::ofstream(ProjectsRoot() / "last.txt") << clean;
	s_gen++, s_textGen++, s_opened++;
	return true;
}

// A project copied, with all in it, to one of another name: a breed of its
// own, so not one that is installed or has been tried; and with no undo, as
// what would be undone is the other's.
bool DuplicateProject(const std::string& folder, const std::string& name) {
	const std::string clean = FolderName(name);
	const fs::path from = ProjectsRoot() / folder, to = ProjectsRoot() / clean;
	std::error_code ec;
	Project p;
	if (folder.empty() || clean.empty() || fs::exists(to, ec) || !PeekProject(from, p))
		return false;
	fs::copy(from, to, fs::copy_options::recursive, ec);
	bool ok = !ec;
	if (ok) {
		fs::remove(to / "history.txt", ec);
		p.name = clean, p.traits.name = name == clean ? "" : name;
		p.slot = -1, p.installed.clear(), p.tried.clear();
		std::ofstream out(to / "project.txt", std::ios::binary);
		out << Serialize(p);
		out.close();
		ok = (bool)out;
	}
	if (!ok) // (half a copy is no use: only what was made here)
		fs::remove_all(to, ec);
	return ok;
}

// A project to the Trash, with all in it. What it was installed as stays.
bool DeleteProject(const std::string& folder) {
	const fs::path dir = ProjectsRoot() / folder;
	std::error_code ec;
	if (folder.empty() || !fs::exists(dir / "project.txt", ec))
		return false;
	if (s_haveProject && dir == s_dir)
		CloseProject();
	return moveToTrash(dir);
}

// The example breed, Emerald Test Norns (owner, 2026-12-25: the one breed the
// Builder comes with), put among the player's the first time it opens. Only
// what it is made of comes with Zeetures (data/breeds): its pictures are the
// Emerald norn's in the player's own copy of the game, each part "from=i", so
// a copy without them has no example. Noted in examples.txt, so that one
// deleted stays deleted.
void PutExample() {
	static bool looked = false;
	if (looked)
		return;
	looked = true;
	const std::string name = "Emerald Test Norns";
	const fs::path root = ProjectsRoot(), note = root / "examples.txt", dir = root / name;
	std::error_code ec;
	if (("\n" + ReadText(note)).find("\n" + name + "\n") != std::string::npos)
		return;
	Project p;
	const auto text = EmbeddedFile("emerald-test-norns.txt"), egg = EmbeddedFile("emerald-test-norns-egg.png"), laugh = EmbeddedFile("emerald-test-norns-laugh.wav");
	if (text.empty() || egg.empty() || laugh.empty() || !Deserialize(std::string(text.begin(), text.end()), p) || !FindGameBreed(p.species, p.parts[0].from))
		return;
	bool there = fs::exists(dir, ec);
	for (auto& folder : ProjectNames()) { // (or under another folder's name)
		Project o;
		there = there || (PeekProject(root / folder, o) && o.traits.name == name);
	}
	if (!there) {
		fs::create_directories(dir / "pictures", ec);
		fs::create_directories(dir / "files", ec);
		std::ofstream(dir / "files" / "egg-1.png", std::ios::binary).write((const char*)egg.data(), (std::streamsize)egg.size());
		std::ofstream(dir / "files" / "laugh-1.wav", std::ios::binary).write((const char*)laugh.data(), (std::streamsize)laugh.size());
		std::ofstream out(dir / "project.txt", std::ios::binary);
		out << Serialize(p);
		out.close();
		if (!out) {
			fs::remove_all(dir, ec); // (only what was made here)
			return;
		}
		// (as old as can be: the player's own come first)
		fs::last_write_time(dir / "project.txt", fs::file_time_type::clock::now() - std::chrono::hours(24 * 365 * 20), ec);
		fmt::print("* Breed Builder: the example, {}, is among the breeds\n", name);
	}
	std::ofstream(note, std::ios::app) << name << "\n";
}

std::vector<std::string> ProjectNames() {
	std::vector<std::string> v;
	std::error_code ec;
	for (auto& e : fs::directory_iterator(ProjectsRoot(), ec))
		if (e.is_directory() && fs::exists(e.path() / "project.txt"))
			v.push_back(e.path().filename().string());
	std::sort(v.begin(), v.end());
	return v;
}

// ---- the reference breed's pictures and body data ---------------------------------------

std::string Stem(int pi, int species, bool female, int age, int slot) {
	return fmt::format("{}{}{}{}", PARTS[pi].letter, species + (female ? 4 : 0), age, breedSlotName(slot));
}

const PartSet& Reference(int pi, int age, bool female) {
	return PartsOf(s_proj.refSlot, pi, age, female);
}

// ---- parts taken from the game's own breeds (owner, 2026-12-24: the steps) ----------------
//
// A part need not be drawn: it can be another breed's, one of the game's own
// or one the player has installed (BreedBuilderSources.cpp). The project
// holds only which breed; the pictures are the player's own copy, read as
// they are needed, and never go into a zip (BreedBuilderExport.cpp).

bool Mine(int part, bool female) {
	const Part pt = PartOf(part, female);
	return pt.drawn() || pt.from != NOT_TAKEN;
}

bool UsesDrawing(int part, bool female) { // (a part taken from a breed keeps its drawings, for later)
	const Part pt = PartOf(part, female);
	return pt.drawn() && pt.from == NOT_TAKEN;
}

// ---- the females' own ----------------------------------------------------------------------
//
// The males' parts are everyone's, and the females have their own only where
// they were changed with the toggle at Female. A part only the females have
// is worn by both, as the game itself does with a breed that lacks one sex.

Part PartOf(const Project& p, int pi, bool female) {
	Part pt = p.parts[pi];
	const Hers& h = p.hers[pi];
	if (female || pt.flight.empty())
		for (auto& [age, vs] : h.flight)
			for (auto& [key, v] : vs)
				pt.flight[age][key] = v;
	if (!h.any() || (!female && (pt.from != NOT_TAKEN || pt.drawn())))
		return pt;
	// (drawings of her own show, whatever the males are given after)
	pt.from = h.taken ? h.from : h.drawn() ? NOT_TAKEN : pt.from;
	if (h.sized)
		pt.autoSize = h.autoSize, pt.percent = h.percent;
	for (auto& [age, vs] : h.ages)
		for (auto& [key, v] : vs)
			pt.ages[age][key] = v;
	return pt;
}
Part PartOf(int pi, bool female) {
	return PartOf(s_proj, pi, female);
}

void SetFrom(int pi, bool female, int from) {
	Hers& h = s_proj.hers[pi];
	if (female)
		h.from = from, h.taken = from != s_proj.parts[pi].from || (h.drawn() && from != NOT_TAKEN);
	else
		s_proj.parts[pi].from = from;
	NoteSource(s_proj, from);
}
void SetFromBoth(int pi, int from) {
	s_proj.parts[pi].from = from;
	SetFrom(pi, true, from);
}

void SetSize(int pi, bool female, bool autoSize, float percent) {
	Part& pt = s_proj.parts[pi];
	Hers& h = s_proj.hers[pi];
	if (female) {
		h.autoSize = autoSize, h.percent = percent;
		h.sized = autoSize != pt.autoSize || (!autoSize && percent != pt.percent);
	} else
		pt.autoSize = autoSize, pt.percent = percent;
}

View& OwnView(int pi, bool female, int age, int key) {
	Part& pt = s_proj.parts[pi];
	Hers& h = s_proj.hers[pi];
	auto& hers = key >= FLYING ? h.flight : h.ages;
	auto& his = key >= FLYING ? pt.flight : pt.ages;
	if (female) {
		if (!FindView(pt, age, key) || (hers.count(age) && hers[age].count(key)))
			return hers[age][key];
		return hers[age][key] = his[age][key];
	}
	if (key >= FLYING ? his.empty() : !pt.drawn() && h.drawn()) // (they wore the females': all of those stay)
		his = hers;
	return his[age][key];
}

void DropView(int pi, bool female, int age, int key) {
	if (!female)
		OwnView(pi, false, age, key);
	Hers& h = s_proj.hers[pi];
	Part& pt = s_proj.parts[pi];
	auto& ages = key >= FLYING ? (female ? h.flight : pt.flight) : female ? h.ages : pt.ages;
	if (auto a = ages.find(age); a != ages.end()) {
		a->second.erase(key);
		if (a->second.empty())
			ages.erase(a);
	}
}

bool SexesDiffer() {
	return std::any_of(std::begin(s_proj.hers), std::end(s_proj.hers), [](auto& h) { return h.any(); }) || !s_proj.paint[MALES].empty() || !s_proj.paint[FEMALES].empty() || !s_proj.pattern[MALES].empty() || !s_proj.pattern[FEMALES].empty() || s_proj.tint[MALES].on || s_proj.tint[FEMALES].on;
}

// the direction a part points in one of its pictures: first joint to second
// (a body: tail to neck)
bool Direction(int pi, const std::vector<Pt>& j, float& angle, float& length) {
	Pt a, b;
	if (pi == 0) {
		if (j.size() < 6)
			return false;
		a = j[5], b = j[0];
	} else {
		if (j.size() < 2)
			return false;
		a = j[0], b = j[1];
	}
	if (!a.set() || !b.set())
		return false;
	float dx = b.x - a.x, dy = b.y - a.y;
	length = std::sqrt(dx * dx + dy * dy);
	angle = std::atan2(dy, dx);
	return length > 0.5f;
}

// ---- the player's pictures ---------------------------------------------------------------

const Pic& ViewPic(const View& v) {
	static std::map<std::string, Pic> cache;
	static int opened = 0;
	static Pic none;
	if (opened != s_opened) // (read again: one deleted may have had this name, or its files been changed)
		opened = s_opened, cache.clear();
	if (v.file.empty())
		return none;
	std::string key = (s_dir / v.file).string() + (v.cut ? "#cut" : "");
	auto it = cache.find(key);
	if (it != cache.end())
		return it->second;
	Pic p = LoadPic(s_dir / "pictures" / v.file);
	if (v.cut)
		p = CutBackground(p);
	return cache[key] = p;
}

const View* FindView(const Part& pt, int age, int key) {
	const auto& ages = key >= FLYING ? pt.flight : pt.ages;
	auto a = ages.find(age);
	if (a == ages.end())
		return nullptr;
	auto v = a->second.find(key);
	return v == a->second.end() || v->second.file.empty() ? nullptr : &v->second;
}

bool ViewReady(int pi, const View* v) {
	if (!v || ViewPic(*v).empty() || (int)v->joints.size() < JointCount(pi))
		return false;
	for (int k = 0; k < JointCount(pi); k++)
		if (!v->joints[k].set())
			return false;
	return true;
}

// the stage whose drawings stand in for `age`: its own, or the nearest drawn
int SourceAge(const Part& pt, int age) {
	if (pt.drawnAt(age))
		return age;
	int best = -1;
	for (auto& [a, vs] : pt.ages)
		if (!vs.empty() && (best < 0 || std::abs(a - age) < std::abs(best - age) || (std::abs(a - age) == std::abs(best - age) && a < best)))
			best = a;
	return best;
}

// the side view a part's size is judged from: facing right, or the first drawn
const View* SizingView(int pi, const Part& pt, int age) {
	for (int key : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9})
		if (const View* v = FindView(pt, age, key); ViewReady(pi, v))
			return v;
	return nullptr;
}

// how much the drawing at `age` is scaled for the game (auto: to the reference's length)
float SizeDial() {
	const auto size = s_proj.dials.find("size");
	return size == s_proj.dials.end() ? 1 : size->second > 0 ? 1 + 0.003f * size->second : 1 + 0.0025f * size->second;
}

// how long a part of the reference breed is at an age as the game shows it:
// grown for the ages it has no pictures of its own for (the game's ettins
// were drawn at one age only), as TakePart; 0 if it has none
float ReferenceLength(int pi, int age, bool female, int key) {
	const PartSet& ref = Reference(pi, age, female);
	float a, l;
	if (!ref.ok() || !Direction(pi, ref.joints[std::min(key, 9)], a, l))
		return 0;
	const float grown = SkeletalCreature::growthOf(PARTS[pi].letter, s_proj.species, ref.female, s_proj.refSlot, ref.age, age);
	return l * (std::fabs(grown - 1) > 0.01f ? grown : 1);
}

float SizeScale(int pi, int age, bool female, float* autoPercent) {
	const Part pt = PartOf(pi, female);
	float k = pt.percent / 100.f;
	const View* v = SizingView(pi, pt, age);
	float a1, l1;
	int key = 0;
	if (v)
		for (auto& [kk, vv] : pt.ages.at(age))
			if (&vv == v)
				key = kk;
	float autoK = -1;
	if (const float l2 = v ? ReferenceLength(pi, age, female, key) : 0; l2 > 0 && Direction(pi, v->joints, a1, l1))
		autoK = l2 / l1;
	if (autoPercent)
		*autoPercent = autoK > 0 ? autoK * 100 : -1;
	if (pt.autoSize && autoK > 0)
		k = autoK;
	// (the Genome tab's Size: every part alike)
	return k * SizeDial();
}

// how much the drawings of `src` are scaled to stand for `age`, which has none
float GrowthBetween(int pi, int src, int age, bool female) {
	const Part pt = PartOf(pi, female);
	int lo = -1, hi = -1; // the ages drawn on either side
	for (int a = 0; a < 7; a++)
		if (pt.drawnAt(a))
			(a < age ? lo : hi) = a < age || hi < 0 ? a : hi;
	// (a limb's length in the game, at an age drawn: with its partner's on the
	// other side, so that both legs, or both arms, grow alike)
	auto length = [&](int age) {
		float sum = 0;
		int n = 0;
		for (int part : {pi, PartnerOf(pi)}) {
			float a, l;
			const Part one = part < 0 ? Part() : PartOf(part, female);
			if (const View* v = SizingView(part, one, age); v && Direction(part, v->joints, a, l))
				sum += std::log(l * SizeScale(part, age, female)), n++;
		}
		return n ? sum / n : NAN;
	};
	if (lo >= 0 && hi >= 0) {
		const float a = length(lo), b = length(hi);
		if (std::isfinite(a) && std::isfinite(b))
			return std::exp(a + (b - a) * (float)(age - lo) / (float)(hi - lo) - (src == lo ? a : b));
	}
	// (its own pictures' joints when it has them, or the game's growth)
	const float now = ReferenceLength(pi, age, female, 0), then = ReferenceLength(pi, src, female, 0);
	return now > 0 && then > 0 ? now / then : 1;
}

// ---- a head's faces ------------------------------------------------------------------------


int FaceBase(int expr, int shut) {
	return 20 * expr + 10 * shut;
}

// the drawing a face uses for one view (0-9): its own; else, with eyes shut,
// the same feeling's open eyes (or Neutral's eyes shut, when the feeling
// itself is not drawn); else Neutral's. Null if none of them is drawn.
struct FaceSrc {
	const View* v = nullptr;
	bool own = false; // the face's own drawing
	int from = -1; // the key it came from
};
FaceSrc ResolveFace(int pi, const Part& pt, int age, int base, int k) {
	FaceSrc r;
	auto ready = [&](int key) {
		const View* v = FindView(pt, age, key);
		return ViewReady(pi, v) ? v : nullptr;
	};
	int expr = pi == 1 ? base / 20 : 0, shut = pi == 1 ? (base / 10) % 2 : 0;
	std::vector<int> order = {base};
	if (shut)
		order.push_back(FaceBase(expr, 0));
	if (base < FLYING) {
		order.push_back(FaceBase(0, shut));
		order.push_back(FaceBase(0, 0));
	}
	for (int b : order)
		if (const View* v = ready(b + k)) {
			r.v = v, r.own = b == base, r.from = b + k;
			return r;
		}
	return r;
}

// the game's ten pictures (one per view and angle) for one face of a head,
// or for any other part (base 0), from the player's drawings
// (src: the age they were drawn for, and k how much they are scaled; ref:
// whose angles a missing one is turned to)
void MakeViews(const Part& pt, int pi, int src, float k, const PartSet& ref, int base, Made& m) {
	FaceSrc look[10];
	for (int key = 0; key < 10; key++)
		look[key] = ResolveFace(pi, pt, src, base, key);
	auto has = [&](int key) { return look[key].v != nullptr; };
	int nearestRight = -1;
	for (int key : {0, 1, 2, 3})
		if (has(key) && nearestRight < 0)
			nearestRight = key;
	if (!has(0) && nearestRight < 0 && !has(4)) {
		m.error = pt.drawEach ? "no drawing facing right with its joints" : "no side view with its joints";
		if (pi == 1)
			m.error += " (Neutral, eyes open)";
		return;
	}
	std::map<const View*, Pic> scaled; // each drawing scaled once
	for (int f = 0; f < 10; f++) {
		if (base >= FLYING && f >= 8 && !has(f)) { // (nobody flies toward you or away: none, with no joints)
			m.frames.push_back(NewPic(4, 4));
			m.joints.push_back(std::vector<Pt>(JointCount(pi), Pt{0, 0}));
			continue;
		}
		int key = 0;
		bool flip = false, turn = true;
		if (!pt.drawEach) {
			if (f < 4)
				key = has(0) ? 0 : 4, flip = !has(0);
			else if (f < 8)
				key = (!pt.mirror && has(4)) || !has(0) ? 4 : 0, flip = key == 0;
			else if (has(f))
				key = f, turn = false;
			else
				key = has(0) ? 0 : 4, flip = !has(0) || f == 9;
		} else {
			int r = f < 4 ? f : f - 4;
			if (f < 4 && has(f))
				key = f, turn = false;
			else if (f >= 4 && f < 8 && !pt.mirror && has(f))
				key = f, turn = false;
			else if (f >= 4 && f < 8 && has(r))
				key = r, flip = true, turn = false;
			else if (f >= 8 && has(f))
				key = f, turn = false;
			else {
				// the nearest bend drawn, turned to fit
				int best = -1;
				for (int c : {0, 1, 2, 3})
					if (has(c) && (best < 0 || std::abs(c - r) < std::abs(best - r)))
						best = c;
				key = best >= 0 ? best : 4;
				flip = (f >= 4 && f < 8) || f == 9;
				if (best < 0)
					flip = !flip;
			}
		}
		const View* v = look[key].v;
		if (!v) {
			m.error = "a drawing is missing its joints";
			return;
		}
		auto sc = scaled.find(v);
		if (sc == scaled.end())
			sc = scaled.emplace(v, ScalePic(ViewPic(*v), k)).first;
		Pic p = sc->second;
		std::vector<Pt> j = v->joints;
		for (auto& q : j)
			q = {(q.x + 0.5f) * k - 0.5f, (q.y + 0.5f) * k - 0.5f};
		if (flip) {
			p = FlipPic(p);
			for (auto& q : j)
				q.x = p.w - 1 - q.x;
		}
		float as, ls, ar, lr;
		// (by less than three degrees it is left as it is: turning it would only blur it)
		if (turn && ref.ok() && f < (int)ref.joints.size() && Direction(pi, j, as, ls) && Direction(pi, ref.joints[f], ar, lr) && std::fabs(std::remainder(ar - as, 6.2831853f)) > 0.05f)
			p = RotatePic(p, ar - as, pi == 0 ? j[5] : j[0], j);
		p = CropPic(p, j);
		if (base >= FLYING)
			p = RoomForJoints(p, j);
		m.frames.push_back(p);
		if (base == 0 || base >= FLYING) {
			m.joints.push_back(j);
			m.own[f] = !turn || (f == 0 && key == 0) || (f == 4 && key == 4 && !flip);
		}
	}
}

void MakeFace(const Part& pt, int pi, int age, bool female, int base, Made& m) {
	const int src = SourceAge(pt, age);
	float k = SizeScale(pi, src, female);
	if (src != age)
		k *= GrowthBetween(pi, src, age, female);
	MakeViews(pt, pi, src, k, Reference(pi, age, female), base, m);
}

// ... for a part taken from another breed: its pictures, at the
// breed's size and in its colours
Made TakePart(int pi, int age, bool female) {
	Made m;
	const int from = PartOf(pi, female).from;
	if (SourceGone(s_proj, from)) {
		m.error = "the breed they are taken from, " + TakenName(s_proj.species, from) + ", is not installed any more";
		return m;
	}
	// (a part an installed breed has no pictures of at all is another's, as
	// the game would have it: down the slots)
	int whose = from;
	const PartSet* it = &(from >= 0 ? PartsOf(from, pi, age, female) : Reference(pi, age, female));
	const int others = whose >= OTHER_KIND ? whose / OTHER_KIND * OTHER_KIND : 0;
	while (whose > others && !it->ok() && pi != 6 && pi != 13)
		it = &PartsOf(whose = others + (whose - others > 26 ? 25 : whose - others - 1), pi, age, female);
	const PartSet& set = *it;
	if (!set.ok() && (pi == 6 || pi == 13)) {
		// (a breed with no tail at all, not even an empty one)
		m.frames.assign(10, NewPic(4, 4));
		m.joints.assign(10, {{1, 1}, {1, 1}});
		return m;
	}
	if (!set.ok()) {
		m.error = "this copy of the game has no pictures of it";
		return m;
	}
	m.frames = set.frames;
	m.joints = set.joints;
	// (the magenta dots the game's own artists marked joints with, where one
	// was left on its own beside the picture: hidden behind the part that
	// belongs there, but not always behind another breed's)
	for (auto& f : m.frames)
		for (int y = 0; y < f.h; y++)
			for (int x = 0; x < f.w; x++)
				if (uint8_t* p = f.at(x, y); p[3] && p[0] > 90 && p[2] > 90 && p[1] < 50 && std::abs(p[0] - p[2]) < 60) {
					int beside = 0;
					for (int dy = -1; dy <= 1; dy++)
						for (int dx = -1; dx <= 1; dx++)
							beside += (dx || dy) && x + dx >= 0 && y + dy >= 0 && x + dx < f.w && y + dy < f.h && f.at(x + dx, y + dy)[3];
					if (!beside)
						p[3] = 0;
				}
	if (from == LEFT_OUT) {
		for (auto& f : m.frames)
			f = NewPic(4, 4);
		m.joints.assign(m.joints.size(), {{1, 1}, {1, 1}});
		return m;
	}
	// (grown as the game grows that breed for the ages it has no pictures of
	// its own for: SkeletalCreature::growthOf)
	int species = s_proj.species;
	Settle(species, whose);
	const float grown = SkeletalCreature::growthOf(PARTS[pi].letter, species, set.female, whose, set.age, age);
	if (const float k = SizeDial() * (std::fabs(grown - 1) > 0.01f ? grown : 1); std::fabs(k - 1) > 0.001f) {
		for (auto& f : m.frames) {
			f = ScalePic(f, k);
			for (size_t i = 3; i < f.px.size(); i += 4)
				f.px[i] = f.px[i] >= 128 ? 255 : 0;
		}
		for (auto& line : m.joints)
			for (auto& q : line)
				q = {(q.x + 0.5f) * k - 0.5f, (q.y + 0.5f) * k - 0.5f};
	}
	PaintPictures(pi, female, m.frames, m.joints, age);
	return m;
}

// the game's pictures for one part at one stage, from the player's drawings
// (a head: all twelve faces, 120 pictures)
Made MakePart(int pi, int age, bool female) {
	Made m;
	const Part pt = PartOf(pi, female);
	if (pt.from != NOT_TAKEN)
		return TakePart(pi, age, female);
	if (SourceAge(pt, age) < 0) {
		m.error = "not drawn";
		return m;
	}
	if (pi != 1) {
		MakeFace(pt, pi, age, female, 0, m);
		if (m.error.empty())
			PaintPictures(pi, female, m.frames, m.joints, age);
		return m;
	}
	m.frames.reserve(120);
	for (int face = 0; face < 12 && m.error.empty(); face++) {
		int base = FaceBase(face / 2, face % 2);
		MakeFace(pt, pi, age, female, base, m);
		if (!m.error.empty() && base)
			m.error = fmt::format("{}{}: {}", EXPRESSIONS[face / 2], face % 2 ? ", eyes shut" : "", m.error);
	}
	if (!m.error.empty())
		m.frames.clear();
	else
		PaintPictures(pi, female, m.frames, m.joints, age);
	return m;
}

const Made& MadePart(int pi, int age, bool female) {
	static std::map<std::tuple<int, int, bool>, std::pair<int, Made>> cache;
	auto& slot = cache[{pi, age, female}];
	if (slot.first != s_gen)
		slot = {s_gen, MakePart(pi, age, female)};
	return slot.second;
}

// the pictures and joints a part shows in the game: the player's, or the reference's
bool ShownPart(int pi, int age, bool female, const std::vector<Pic>*& frames, const std::vector<std::vector<Pt>>*& joints) {
	if (Mine(pi, female)) {
		const Made& m = MadePart(pi, age, female);
		if (m.error.empty()) {
			frames = &m.frames, joints = &m.joints;
			return true;
		}
	}
	const PartSet& r = Reference(pi, age, female);
	if (!r.ok())
		return false;
	frames = &r.frames, joints = &r.joints;
	return true;
}

// ---- the body with its wings open -----------------------------------------------------------
//
// A breed that flies on wings on its body can have other pictures of its body
// for that (wing cases open, wings spread), which the game shows from
// take-off to landing (SkeletalCreature::addFlightPictures). They are made
// as the body's are, but to fit its own body: the same length from the tail
// to the neck, and for a lean not drawn, turned to the lean its body has.

int FlightAge(const Part& pt, int age, int position) {
	const int base = FLYING + 10 * position;
	int best = -1;
	for (auto& [a, vs] : pt.flight)
		if (std::any_of(vs.begin(), vs.end(), [&](auto& v) { return v.first >= base && v.first < base + 8 && ViewReady(0, &v.second); }) && (best < 0 || std::abs(a - age) < std::abs(best - age)))
			best = a;
	return best;
}

bool FlightDrawn() {
	return !s_proj.parts[0].flight.empty() || !s_proj.hers[0].flight.empty();
}

// how much the drawings of it at `src` are scaled to go with the body at `age`
float FlightScale(const Part& pt, int src, int age, bool female, int base) {
	auto length = [&](int age, int key) {
		const std::vector<Pic>* fr = nullptr;
		const std::vector<std::vector<Pt>>* jt = nullptr;
		float a, l;
		return ShownPart(0, age, female, fr, jt) && key < (int)jt->size() && Direction(0, (*jt)[key], a, l) ? l : 0.0f;
	};
	for (int key = 0; key < 8; key++)
		if (const View* v = FindView(pt, src, base + key); ViewReady(0, v)) {
			float a, l;
			const float usual = length(age, key), then = length(src, key);
			if (pt.autoSize || pt.from != NOT_TAKEN)
				return usual > 0 && Direction(0, v->joints, a, l) ? usual / l : 1;
			return pt.percent / 100.f * SizeDial() * (src != age && usual > 0 && then > 0 ? usual / then : 1);
		}
	return 1;
}

Made MakeFlight(int age, bool female, int position) {
	Made m;
	Part pt = PartOf(0, female);
	const int src = FlightAge(pt, age, position), base = FLYING + 10 * position;
	const std::vector<Pic>* fr = nullptr;
	const std::vector<std::vector<Pt>>* jt = nullptr;
	if (s_proj.traits.flight != Flight::BODY_WINGS)
		m.error = "they have no wings on their body";
	else if (src < 0)
		m.error = pt.flight.empty() ? "not drawn" : "no drawing has all its joints";
	else if (!ShownPart(0, age, female, fr, jt))
		m.error = "no body to go with it";
	if (!m.error.empty())
		return m;
	pt.drawEach = pt.drawEach || std::any_of(pt.flight.at(src).begin(), pt.flight.at(src).end(), [&](auto& v) { return v.first > base && v.first != base + 4 && v.first < base + 8; });
	PartSet body;
	body.frames.push_back(NewPic(1, 1)); // (only its joints are asked for)
	body.joints = *jt;
	MakeViews(pt, 0, src, FlightScale(pt, src, age, female, base), body, base, m);
	if (m.error.empty())
		PaintPictures(0, female, m.frames, m.joints, age);
	return m;
}

const Made& MadeFlight(int age, bool female, int position) {
	static std::map<std::tuple<int, bool, int>, std::pair<int, Made>> cache;
	auto& slot = cache[{age, female, position}];
	if (slot.first != s_gen)
		slot = {s_gen, MakeFlight(age, female, position)};
	return slot.second;
}
std::vector<int> WingPositions(int age, bool female) {
	std::vector<int> out;
	for (int position = 0; position < BreedTraits::WING_POSITIONS; position++)
		if (MadeFlight(age, female, position).error.empty())
			out.push_back(position);
	return out;
}

BreedTraits::Traits TraitsForGame() {
	BreedTraits::Traits t = s_proj.traits;
	t.name = BreedName();
	t.flightPictures.clear();
	for (bool female : {false, true})
		for (int age = 0; age < 7; age++)
			for (int position : WingPositions(age, female))
				t.flightPictures.push_back(BreedTraits::flightWhich(female, age, position));
	return t;
}

Bytes BreedFile(const std::string& name) {
	if ((name.size() == 10 || (name.size() == 12 && name[6] == '-' && name[7] >= '2' && name[7] < '1' + BreedTraits::WING_POSITIONS)) && name.rfind("fly-", 0) == 0 && name[5] >= '0' && name[5] <= '6') { // ("fly-m4.s16", "fly-m4-2.s16": BreedTraits::flightFile)
		const Made& m = MadeFlight(name[5] - '0', name[4] == 'f', name.size() == 12 ? name[7] - '1' : 0);
		if (!m.error.empty())
			return {};
		if (name.ends_with(".s16"))
			return S16Bytes(m.frames);
		const std::string joints = AttText(m.joints);
		return Bytes(joints.begin(), joints.end());
	}
	return ProjectFile(name);
}

// ---- textures -----------------------------------------------------------------------------

std::map<std::string, Tex> s_tex;

const Tex& TexOf(const std::string& key, const Pic& p, int gen) {
	Tex& t = s_tex[key];
	if (t.gen != gen || !t.t) {
		t.gen = gen;
		t.w = p.w, t.h = p.h;
		t.t = p.empty() ? Texture() : get_backend()->createTextureFromImage(ToImage(p));
	}
	return t;
}

void Checker(ImDrawList* dl, ImVec2 a, ImVec2 b, float s) {
	dl->AddRectFilled(a, b, CheckA);
	for (float y = a.y; y < b.y; y += s)
		for (float x = a.x; x < b.x; x += s)
			if ((int)((x - a.x) / s + (y - a.y) / s) % 2)
				dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + s, b.x), std::min(y + s, b.y)), CheckB);
}

// draws a picture fitted inside a box (centered, never larger than `maxZoom`);
// returns the zoom and where its corner is
float FitPic(ImDrawList* dl, const Tex& t, ImVec2 a, ImVec2 b, float maxZoom, ImVec2& corner) {
	if (!t.t || t.w <= 0)
		return 0;
	float z = std::min({(b.x - a.x - 8) / t.w, (b.y - a.y - 8) / t.h, maxZoom});
	if (z >= 1)
		z = std::floor(z * 4) / 4;
	ImVec2 size(t.w * z, t.h * z);
	corner = ImVec2(std::floor(a.x + (b.x - a.x - size.x) / 2), std::floor(a.y + (b.y - a.y - size.y) / 2));
	dl->AddImage(t.t.as<ImTextureID>(), corner, corner + size);
	return z;
}

void JointDot(ImDrawList* dl, ImVec2 p, ImU32 col, float r = 5) {
	dl->AddCircleFilled(p, r + 1.5f, IM_COL32(20, 20, 24, 255));
	dl->AddCircleFilled(p, r, col);
}

// ---- composing a whole creature (the live preview) -----------------------------------------

std::vector<Placed> PlaceParts(int age, bool female, const std::string& pose, int expression, bool shut) {
	int dir = pose[0] == '0' ? 3 : pose[0] == '1' ? 2 : pose[0] == '2' ? 0 : 1;
	int frame[14];
	for (int i = 0; i < 14; i++) {
		char ch = pose[1 + i];
		int n = ch == '4' ? 8 : ch - '0';
		if (n < 4)
			n = dir > 1 ? 6 + dir : n + dir * 4;
		frame[LOOKUP[i]] = n;
	}
	const std::vector<Pic>* fr[14] = {};
	const std::vector<std::vector<Pt>>* jt[14] = {};
	for (int i = 0; i < 14; i++)
		if (!ShownPart(i, age, female, fr[i], jt[i]))
			fr[i] = nullptr;
	if (!fr[0] || !fr[1])
		return {};
	Placed at[14];
	at[0].part = 0;
	for (int i = 1; i < 14; i++) {
		int par = PARTS[i].parent, f = frame[i], pf = frame[par];
		if (!fr[i] || at[par].part < 0 || f >= (int)jt[i]->size() || pf >= (int)jt[par]->size())
			continue;
		const auto& pj = (*jt[par])[pf];
		int ord = par == 0 ? PARTS[i].order : 1;
		if (ord >= (int)pj.size() || (*jt[i])[f].empty())
			continue;
		at[i].jx = at[par].x + (int)std::lround(pj[ord].x);
		at[i].jy = at[par].y + (int)std::lround(pj[ord].y);
		at[i].x = at[i].jx - (int)std::lround((*jt[i])[f][0].x);
		at[i].y = at[i].jy - (int)std::lround((*jt[i])[f][0].y);
		at[i].part = i;
	}
	std::vector<Placed> out;
	for (int z = 0; z < 14; z++) {
		int i = ZORDER[dir][z];
		int f = frame[i] + (i == 1 ? FaceBase(expression, shut) : 0);
		if (at[i].part < 0 || !fr[i] || f >= (int)fr[i]->size())
			continue;
		at[i].frame = f;
		at[i].pic = &(*fr[i])[f];
		out.push_back(at[i]);
	}
	return out;
}

Pic PaintParts(const std::vector<Placed>& parts, int* ox, int* oy) {
	int lx = 1 << 30, ly = 1 << 30, hx = -(1 << 30), hy = -(1 << 30);
	for (auto& a : parts)
		lx = std::min(lx, a.x), ly = std::min(ly, a.y), hx = std::max(hx, a.x + a.pic->w), hy = std::max(hy, a.y + a.pic->h);
	if (hx <= lx)
		return {};
	Pic out = NewPic(hx - lx, hy - ly);
	for (auto& a : parts)
		for (int yy = 0; yy < a.pic->h; yy++)
			for (int xx = 0; xx < a.pic->w; xx++) {
				const uint8_t* s = a.pic->at(xx, yy);
				if (s[3] < 128)
					continue;
				uint8_t* d = out.at(a.x - lx + xx, a.y - ly + yy);
				d[0] = s[0], d[1] = s[1], d[2] = s[2], d[3] = 255;
			}
	if (ox)
		*ox = lx;
	if (oy)
		*oy = ly;
	return out;
}

Pic Compose(int age, bool female, const std::string& pose, int expression, bool shut) {
	return PaintParts(PlaceParts(age, female, pose, expression, shut));
}

// ---- file choosing (SDL's dialog answers on another thread) -----------------------------------

std::mutex s_pickMutex;
std::vector<std::string> s_picked;
struct PickTarget {
	int part = -1, age = -1, key = -1;
	bool female = false;
} s_pickFor;

void SDLCALL PicturePicked(void*, const char* const* files, int) {
	if (!files || !*files)
		return;
	std::lock_guard<std::mutex> lock(s_pickMutex);
	s_picked.push_back(files[0]);
}

// a file picked for one of the other tabs, by what it is for
std::map<std::string, std::vector<fs::path>> s_files;
void SDLCALL FileChosen(void* what, const char* const* files, int) {
	auto* id = (std::string*)what;
	if (files && *files) {
		std::lock_guard<std::mutex> lock(s_pickMutex);
		auto& got = s_files[*id];
		got.clear();
		for (; *files; files++)
			got.push_back(*files);
	}
	delete id;
}
// (each starts in the folder last used for its kind: FileDialogs.h; a breed
// exported is brought in from the same place, by the Breeder's Kit)
void AskForFile(const std::string& id, const char* what, const char* pattern, bool save, const std::string& name, bool many) {
	static std::map<std::string, SDL_DialogFileFilter> filters; // (the dialog reads them later)
	SDL_DialogFileFilter& f = filters[id];
	f = {what, pattern};
	const std::string kind = id == "export" ? "breeds" : id == "egg" ? "pictures" : id.substr(0, id.find('-')) + "s"; // (genomes, sheets, sounds)
	if (save)
		FileDialogs::save(kind, FileChosen, new std::string(id), &f, 1, name);
	else
		FileDialogs::open(kind, FileChosen, new std::string(id), &f, 1, many);
}
bool TakeFiles(const std::string& id, std::vector<fs::path>& got) {
	std::lock_guard<std::mutex> lock(s_pickMutex);
	auto it = s_files.find(id);
	if (it == s_files.end())
		return false;
	got = it->second;
	s_files.erase(it);
	return true;
}
bool TakeFile(const std::string& id, fs::path& got) {
	std::vector<fs::path> files;
	if (!TakeFiles(id, files) || files.empty())
		return false;
	got = files[0];
	return true;
}

// the joints guessed: the reference's, placed by where the drawing shows
// within its outline
std::vector<Pt> GuessJoints(int pi, const Pic& p, int key) {
	std::vector<Pt> out(JointCount(pi));
	int lx = p.w, ly = p.h, hx = -1, hy = -1;
	for (int y = 0; y < p.h; y++)
		for (int x = 0; x < p.w; x++)
			if (p.at(x, y)[3] >= 128)
				lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x), hy = std::max(hy, y);
	const PartSet& ref = Reference(pi, 4, false);
	key = ViewOf(key);
	if (hx < 0 || !ref.ok() || key >= (int)ref.frames.size())
		return out;
	const Pic& rp = ref.frames[key];
	key %= 10;
	int rlx = rp.w, rly = rp.h, rhx = -1, rhy = -1;
	for (int y = 0; y < rp.h; y++)
		for (int x = 0; x < rp.w; x++)
			if (rp.at(x, y)[3] >= 128)
				rlx = std::min(rlx, x), rly = std::min(rly, y), rhx = std::max(rhx, x), rhy = std::max(rhy, y);
	if (rhx < 0 && pi < 2)
		return out;
	if (pi >= 2) {
		// a limb or tail: its two joints near the ends of its long axis, the
		// first at the end the reference's first joint is at
		double cx = 0, cy = 0, sxx = 0, syy = 0, sxy = 0;
		int n = 0;
		for (int y = 0; y < p.h; y++)
			for (int x = 0; x < p.w; x++)
				if (p.at(x, y)[3] >= 128)
					cx += x, cy += y, n++;
		cx /= n, cy /= n;
		for (int y = 0; y < p.h; y++)
			for (int x = 0; x < p.w; x++)
				if (p.at(x, y)[3] >= 128)
					sxx += (x - cx) * (x - cx), syy += (y - cy) * (y - cy), sxy += (x - cx) * (y - cy);
		double ang = 0.5 * std::atan2(2 * sxy, sxx - syy), ux = std::cos(ang), uy = std::sin(ang);
		float ra, rl;
		if (Direction(pi, ref.joints[key], ra, rl) && ux * std::cos(ra) + uy * std::sin(ra) < 0)
			ux = -ux, uy = -uy;
		double lo = 1e9, hi = -1e9;
		for (int y = 0; y < p.h; y++)
			for (int x = 0; x < p.w; x++)
				if (p.at(x, y)[3] >= 128) {
					double t = (x - cx) * ux + (y - cy) * uy;
					lo = std::min(lo, t), hi = std::max(hi, t);
				}
		double inset = (hi - lo) * 0.1;
		out[0] = {(float)(cx + ux * (lo + inset)), (float)(cy + uy * (lo + inset))};
		out[1] = {(float)(cx + ux * (hi - inset)), (float)(cy + uy * (hi - inset))};
		return out;
	}
	for (int k = 0; k < JointCount(pi) && k < (int)ref.joints[key].size(); k++) {
		float u = (ref.joints[key][k].x - rlx + 0.5f) / (rhx - rlx + 1), v = (ref.joints[key][k].y - rly + 0.5f) / (rhy - rly + 1);
		out[k] = {lx + u * (hx - lx + 1) - 0.5f, ly + v * (hy - ly + 1) - 0.5f};
	}
	return out;
}

void TakePicked() {
	std::vector<std::string> picked;
	{
		std::lock_guard<std::mutex> lock(s_pickMutex);
		picked.swap(s_picked);
	}
	if (picked.empty() || !s_haveProject || s_pickFor.part < 0)
		return;
	fs::path from = picked.back();
	Pic test = LoadPic(from);
	if (test.empty()) {
		s_message = fmt::format("Couldn't read {} as a picture (PNG, BMP or the game's own).", from.filename().string());
		return;
	}
	std::string ext = from.extension().string();
	const bool flight = s_pickFor.key >= FLYING;
	std::string name = fmt::format("{}{}-{}{}{}-{}{}", PARTS[s_pickFor.part].letter, s_pickFor.age, flight ? "flying" : "", s_pickFor.key % FLYING, s_pickFor.female ? "-female" : "", (int)std::time(nullptr), ext);
	std::error_code ec;
	fs::create_directories(s_dir / "pictures", ec);
	fs::copy_file(from, s_dir / "pictures" / name, fs::copy_options::overwrite_existing, ec);
	if (ec) {
		s_message = "Couldn't copy the picture into the project: " + ec.message();
		return;
	}
	Change();
	const Part before = PartOf(s_pickFor.part, s_pickFor.female);
	View& v = OwnView(s_pickFor.part, s_pickFor.female, s_pickFor.age, s_pickFor.key);
	if (!flight)
		SetFrom(s_pickFor.part, s_pickFor.female, NOT_TAKEN); // (a drawing takes the place of one of the game's)
	bool keepJoints = !v.file.empty();
	v.file = name;
	v.cut = false;
	bool anyClear = false;
	for (size_t i = 3; i < test.px.size(); i += 4)
		anyClear |= test.px[i] < 250;
	if (!anyClear)
		v.cut = true; // a plain background: taken away at once (undo to keep it)
	if (!keepJoints || (int)v.joints.size() != JointCount(s_pickFor.part)) {
		// a head's new face starts with the joints of the face it would
		// otherwise show (the same feeling's open eyes, else Neutral's),
		// scaled if the pictures differ in size
		const View* from = nullptr;
		if (s_pickFor.part == 1) {
			int key = s_pickFor.key, k = key % 10, e = key / 20, shut = (key / 10) % 2;
			for (int other : {FaceBase(e, 0) + k, FaceBase(0, shut) + k, FaceBase(0, 0) + k}) {
				const View* o = FindView(before, s_pickFor.age, other);
				if (other != key && ViewReady(1, o)) {
					from = o;
					break;
				}
			}
		}
		// (the body with its wings open, on a canvas the size of the usual
		// picture's: drawn over it, so its joints are where that has them)
		if (flight)
			for (int key : {FLYING + ViewOf(s_pickFor.key), ViewOf(s_pickFor.key)}) // (or the wings' first position's)
				if (const View* o = FindView(before, s_pickFor.age, key); !from && key != s_pickFor.key && ViewReady(0, o) && ViewPic(*o).w == test.w && ViewPic(*o).h == test.h)
					from = o;
		if (from) {
			const Pic& fp = ViewPic(*from);
			float sx = fp.w > 0 ? (float)test.w / fp.w : 1, sy = fp.h > 0 ? (float)test.h / fp.h : 1;
			auto scale = [&](Pt q) { return q.set() ? Pt{(q.x + 0.5f) * sx - 0.5f, (q.y + 0.5f) * sy - 0.5f} : q; };
			v.joints.clear();
			for (auto& q : from->joints)
				v.joints.push_back(scale(q));
		} else
			v.joints = GuessJoints(s_pickFor.part, v.cut ? CutBackground(test) : test, s_pickFor.key);
	}
	Changed();
	s_message = fmt::format("{} ({} x {}) for {}, {}{}.", from.filename().string(), test.w, test.h, flight ? "Body, wings open" : PARTS[s_pickFor.part].name, AGES[s_pickFor.age], s_pickFor.female ? ", the females'" : "");
}

// ---- installing -------------------------------------------------------------------------

std::string SpeciesWord(int s) {
	return s == 1 ? "Grendel" : s == 2 ? "Ettin" : s == 3 ? "Geat" : "Norn";
}

bool s_open = false; // the window

std::string Plural(int s) {
	return s == 1 ? "grendels" : s == 2 ? "ettins" : s == 3 ? "geats" : "norns";
}

void CloseWindow() {
	s_open = false;
}

bool SlotFree(int species, int slot) {
	if (const BreedInfo* b = FindBreed(species, slot)) {
		if (!b->imported || b->source.rfind("Breed Builder: ", 0) == 0)
			return b->imported && b->source == "Breed Builder: " + s_proj.name;
		// (this breed, brought in from its own zip: one takes the other's place)
		const BreedTraits::Traits* t = BreedTraits::of(species, slot);
		return t && SameZeeturesBreed(BreedName(), s_proj.traits.author, t->name, t->author, slot == s_proj.slot);
	}
	return true;
}

// The parts still to be drawn before the breed can go into the game, by
// name; empty when the set is complete (owner, 2026-12-23: "players should
// not be able to import breeds with incomplete sprite sets"). Complete:
// each of the 14 parts has a side view with its joints placed, at every age
// that has drawings. The rest is made from those (the other angles, views,
// ages and faces), so nothing is borrowed from the reference breed. A part
// taken from one of the game's breeds is whole as it is.
std::vector<std::string> MissingParts() {
	std::vector<std::string> out;
	auto whole = [](int i, const Part& pt) {
		if (pt.from != NOT_TAKEN)
			return true;
		bool ok = pt.drawn();
		for (auto& [age, views] : pt.ages) {
			if (views.empty())
				continue;
			bool side = ViewReady(i, FindView(pt, age, 0)) || ViewReady(i, FindView(pt, age, 4));
			for (int key = 1; key < 4 && pt.drawEach; key++)
				side |= ViewReady(i, FindView(pt, age, key));
			ok &= side;
		}
		return ok;
	};
	for (int i = 0; i < 14; i++) {
		const bool his = whole(i, PartOf(i, false)), hers = s_proj.hers[i].any() ? whole(i, PartOf(i, true)) : his;
		if (!his || !hers)
			out.push_back(std::string(PARTS[i].name) + (his ? " (females)" : hers ? " (males)" : ""));
	}
	return out;
}

std::string MissingText(const std::vector<std::string>& missing) {
	std::string list;
	for (size_t i = 0; i < missing.size() && i < 5; i++)
		list += (i ? ", " : "") + missing[i];
	if (missing.size() > 5)
		list += fmt::format(", and {} more", missing.size() - 5);
	return fmt::format("Every part needs a side view with its joints placed first, or another breed's in its place. Still to do ({} of 14): {}.", missing.size(), list);
}

bool ReadyForGame(std::string& msg) {
	if (auto missing = MissingParts(); !missing.empty()) {
		msg = MissingText(missing);
		return false;
	}
	for (int i = 0; i < 14; i++)
		for (int age = 0; age < 7; age++)
			for (bool female : {false, true})
				if (const Made& m = MadePart(i, age, female); !m.error.empty()) {
					msg = fmt::format("{} ({}, {}): {}.", PARTS[i].name, AGES[age], female ? "female" : "male", m.error);
					return false;
				}
	return true;
}

// writes every part's pictures and body data, for both sexes and every age,
// under a breed slot; the files' names go in `stems`. False if any can't be
// written.
bool WritePictures(const fs::path& images, const fs::path& body, int slot, std::vector<std::string>& stems, const std::function<bool(int, bool)>& want) {
	std::error_code ec;
	fs::create_directories(images, ec);
	fs::create_directories(body, ec);
	for (int i = 0; i < 14; i++)
		for (bool female : {false, true})
			for (int age = 0; age < 7 && (!want || want(i, female)); age++) {
				const std::vector<Pic>* fr = nullptr;
				const std::vector<std::vector<Pt>>* jt = nullptr;
				if (!ShownPart(i, age, female, fr, jt))
					return false;
				std::string stem = Stem(i, s_proj.species, female, age, slot);
				WriteS16(images / (stem + ".s16"), *fr);
				std::vector<std::vector<Pt>> lines(jt->begin(), jt->begin() + std::min<size_t>(10, jt->size()));
				WriteAtt(body / (stem + ".att"), lines);
				if (!fs::exists(images / (stem + ".s16"), ec) || !fs::exists(body / (stem + ".att"), ec))
					return false;
				stems.push_back(stem);
			}
	return true;
}

bool Install(std::string& msg) {
	if (!ReadyForGame(msg))
		return false;
	if (s_proj.slot < 0 || !SlotFree(s_proj.species, s_proj.slot)) {
		// from aa on: the single letters are where the old C2 packs go (a
		// breed made here is always a Zeetures breed: owner, 2026-12-23)
		int slot = 26;
		while (slot < BREED_SLOTS && !SlotFree(s_proj.species, slot))
			slot++;
		Change();
		s_proj.slot = slot;
		Changed();
	}
	fs::path main = getUserDataDir();
	fs::path images = BreedDataSubdir(main, "Images"), body = BreedDataSubdir(main, "Body Data");
	std::vector<std::string> files, stems;
	if (!WritePictures(images, body, s_proj.slot, stems)) {
		msg = "Couldn't write the breed's pictures into " + main.string() + ".";
		return false;
	}
	for (auto& stem : stems) {
		files.push_back((fs::relative(images, main) / (stem + ".s16")).generic_string());
		files.push_back((fs::relative(body, main) / (stem + ".att")).generic_string());
	}
	// its genome, and what it has beside (BreedTraits.h)
	const std::string genomeName = GenomeFileName(s_proj.slot);
	{
		const fs::path genetics = BreedDataSubdir(main, "Genetics");
		std::error_code ec;
		fs::create_directories(genetics, ec);
		const Bytes g = ProjectGenome(s_proj.species, s_proj.slot);
		std::ofstream out(genetics / genomeName, std::ios::binary);
		out.write((const char*)g.data(), (std::streamsize)g.size());
		if (g.empty() || !out) {
			msg = "Couldn't write the breed's genome into " + genetics.string() + ".";
			return false;
		}
		files.push_back((fs::relative(genetics, main) / genomeName).generic_string());
	}
	const BreedTraits::Traits traits = TraitsForGame();
	// (what the player chose in their worlds stays, unless the breed is new
	// or its own way of getting about has changed)
	bool sameWays = false;
	if (const BreedTraits::Traits* was = BreedTraits::of(s_proj.species, s_proj.slot))
		sameWays = was->flight == traits.flight && was->hops == traits.hops;
	if (!BreedTraits::install(traits, s_proj.species, s_proj.slot, main, BreedFile, &files)) {
		msg = "Couldn't write the breed's own file into " + BreedTraits::folder().string() + ".";
		return false;
	}
	// it hops and flies as it was made to, in every world (Hopping::breedStyle)
	if (!sameWays) {
		Hopping::forgetBreed(s_proj.species, s_proj.slot);
		Flight::forgetBreed(s_proj.species, s_proj.slot);
	}
	KnownBreeds(true);
	BreedInfo b;
	b.species = s_proj.species;
	b.slot = s_proj.slot;
	b.genome = genomeName;
	b.imported = true;
	b.name = traits.name;
	b.source = "Breed Builder: " + s_proj.name;
	b.files = files;
	bool merged = false;
	for (auto& k : KnownBreeds())
		if (k.species == b.species && k.slot == b.slot) {
			// (what the version it takes the place of had, and it has not)
			for (auto& f : k.files) {
				auto lists = [&](const BreedInfo& o) { return std::find(o.files.begin(), o.files.end(), f) != o.files.end(); };
				if (lists(b) || f.find("..") != std::string::npos || fs::path(f).is_absolute() || std::any_of(KnownBreeds().begin(), KnownBreeds().end(), [&](auto& o) { return &o != &k && o.imported && lists(o); }))
					continue;
				std::error_code ec;
				fs::remove(main / f, ec);
			}
			k.imported = true, k.name = b.name, k.source = b.source, k.files = b.files, k.genome = b.genome;
			merged = true;
		}
	if (!merged)
		KnownBreeds().push_back(b);
	SaveBreedRegistry();
	KnownBreeds(true);
	Change();
	s_proj.installed = fmt::format("{}", (long long)std::time(nullptr));
	Changed();
	Achievements::note("one_of_a_kind");
	if (traits.hops > 0)
		Achievements::note("made_to_bounce");
	if (SexesDiffer())
		Achievements::note("one_of_each");
	if (traits.egg.kind == BreedTraits::Egg::DRAWN)
		Achievements::note("a_good_egg");
	if (traits.babiesAsDrawn || traits.ancientsAsDrawn)
		Achievements::note("true_colours");
	std::set<int> kinds, patterns;
	for (int i = 0; i < PAINTED_PARTS; i++)
		for (bool female : {false, true}) {
			if (const int from = i < 14 ? PartOf(i, female).from : NOT_TAKEN; from >= 0)
				kinds.insert(KindOf(from, s_proj.species));
			if (const Pattern* p = PatternFor(i, female))
				patterns.insert(p->kind);
		}
	if (kinds.size() > 1)
		Achievements::note("odds_and_ends");
	if (patterns.size() > 1)
		Achievements::note("spots_and_stripes");
	if (!traits.flightPictures.empty())
		Achievements::note("spread_your_wings");
	if (WingPositions(4, false).size() > 1)
		Achievements::note("in_a_flap");
	if (!traits.rules.empty() || std::any_of(traits.gifts.begin(), traits.gifts.end(), [](auto& g) { return g.key.rfind("recipe:", 0) == 0; }))
		Achievements::note("house_rules");
	if (std::any_of(traits.quirks.begin(), traits.quirks.end(), [](auto& q) { return q.second != BreedTraits::QUIRK_NEVER; }))
		Achievements::note("bred_peculiar");
	msg = fmt::format("Installed as {} breed {}. Creatures already wearing them keep their old pictures until the next start.", SpeciesWord(s_proj.species),
		breedSlotName(s_proj.slot));
	if (traits.flight == Flight::BODY_WINGS && FlightDrawn() && traits.flightPictures.empty())
		msg += " Their pictures with the wings open were left out: place all their joints first.";
	const bool hopsOff = traits.hops > 0 && !Hopping::on(), flightOff = traits.flight > 0 && !Flight::on();
	if (hopsOff || flightOff)
		msg += fmt::format(" To see them {}, tick {} in File > Preferences > World.", hopsOff && flightOff ? "hop and fly" : hopsOff ? "hop" : "fly",
			hopsOff && flightOff ? "\"Creatures can hop\" and \"Creatures can fly\"" : hopsOff ? "\"Creatures can hop\"" : "\"Creatures can fly\"");
	return true;
}

bool LayEgg(std::string& msg) {
	const BreedInfo* b = s_proj.slot >= 0 ? FindBreed(s_proj.species, s_proj.slot) : nullptr;
	if (!b) {
		msg = "Install the breed first.";
		return false;
	}
	auto genome = BreedBaseGenome(*b);
	if (genome.empty()) {
		msg = "No genome to start from (norn.gen, gren.gen or ettn.gen).";
		return false;
	}
	genome = GenomeWithBreed(genome, *b);
	std::string err;
	static int laid = 0;
	int sex = rand_int32(1, 2);
	const int frame = s_proj.traits.egg.kind == BreedTraits::Egg::STOCK ? s_proj.traits.egg.stock : rand_int32(0, 10);
	if (!LayC2Egg({genome}, sex, frame, fmt::format("u{:02d}", laid++ % 100), err)) {
		msg = "Couldn't lay the egg: " + err;
		return false;
	}
	msg = fmt::format("Laid a {} egg of {} by the incubator.", sex == 2 ? "female" : "male", BreedName());
	return true;
}

// ---- testing in the game --------------------------------------------------------------------
//
// Test in Game (owner, 2026-12-23, in place of a test room): a creature of
// the breed as it is now, in the hand, to be put down anywhere in the
// player's own world. Nothing is installed: the pictures go in the test
// creatures' own folder, under a slot from the top of the range, a new one
// each time (so one made before a change keeps its look, for comparing).
// What keeps the creature from staying or breeding is in TestCreatures.h.

int s_testGenome = 0, s_testAge = 4; // (genome 0: the breed's own)
std::vector<GenomeChoice> s_testGenomes;
bool s_showTestPopup = false; // (the developer aid's)

// the genomes a test creature can have: the breed's own as the Genome tab
// has it, or another to try the pictures with
void FindTestGenomes() {
	s_testGenomes.clear();
	s_testGenomes.push_back({"The breed's own (the Genome tab)", ProjectGenome()});
	for (auto& g : GenomesToStartFrom())
		s_testGenomes.push_back(std::move(g));
	if (s_testGenome >= (int)s_testGenomes.size())
		s_testGenome = 0;
}

// the test creatures in the world now, alive or dead
std::vector<AgentRef> TestCreaturesHere() {
	std::vector<AgentRef> out;
	for (auto& a : world.agents)
		if (a && !a->isDying() && a->family == 4 && TestCreatures::is(a.get()))
			out.push_back(AgentRef(a));
	return out;
}
bool TestCreatureHere() {
	return !TestCreaturesHere().empty();
}

// taken out of the world at once (owner, 2026-12-24): nobody dies, and
// nothing of them stays
void RemoveFromGame(std::string& msg) {
	int n = 0;
	for (auto& a : TestCreaturesHere())
		if (a) {
			if (a->carriedby)
				a->carriedby->dropCarried(a);
			if (a->invehicle)
				a->invehicle->dropCarried(a);
			a->kill();
			n++;
		}
	msg = n ? "The test creature is out of the world." : "There is no test creature in the world.";
}

// Test in Game, or Remove from Game while one is in the world; true when Test
// in Game was clicked
bool TestButton(const std::string& missing) {
	bool test = false;
	if (TestCreatureHere()) {
		if (ImGui::Button("Remove from Game"))
			RemoveFromGame(s_message);
		PointTo("Remove from Game");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Take the test creature out of the world, wherever they are. You can then test another.");
		return false;
	}
	ImGui::BeginDisabled(!missing.empty());
	test = ImGui::Button("Test in Game");
	PointTo("Test in Game");
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("%s", missing.empty() ? "Try the breed out in this world, without installing them." : missing.c_str());
	return test;
}

bool TestInGame(std::string& msg) {
	if (!ReadyForGame(msg))
		return false;
	if (TestCreatureHere()) {
		msg = "A test creature is in the world already: Remove from Game first.";
		return false;
	}
	if (!world.hand() || !world.map) {
		msg = "Open a world first.";
		return false;
	}
	if (world.hand()->carrying) {
		msg = "The hand is full: put down what it holds first.";
		return false;
	}
	FindTestGenomes();
	if (s_testGenomes[s_testGenome].bytes.empty()) {
		msg = "No genome to start from (norn.gen, gren.gen or ettn.gen).";
		return false;
	}
	static int nextSlot = BREED_SLOTS - 1;
	while (nextSlot > 0 && FindBreed(s_proj.species, nextSlot))
		nextSlot--;
	int slot = nextSlot--;
	std::vector<std::string> stems;
	if (!WritePictures(TestCreatures::pictures() / "Images", TestCreatures::pictures() / "Body Data", slot, stems)) {
		msg = "Couldn't write the test creature's pictures into " + TestCreatures::pictures().string() + ".";
		return false;
	}
	BreedInfo look;
	look.species = s_proj.species;
	look.slot = slot;
	for (auto& p : PARTS)
		look.parts.insert(p.letter);
	BreedTraits::install(TraitsForGame(), s_proj.species, slot, TestCreatures::pictures(), BreedFile);
	auto genome = ReadGenome(GenomeWithBreed(s_testGenomes[s_testGenome].bytes, look));
	if (!genome) {
		msg = "That genome can't be read.";
		return false;
	}
	const bool female = s_previewFemale; // (the toggle's)
	auto* a = new SkeletalCreature(4);
	oldCreature* c;
	try {
		c = new c2Creature(genome, female, 0, a);
	} catch (std::exception& ex) {
		delete a;
		msg = fmt::format("Couldn't make the test creature: {}", ex.what());
		return false;
	}
	a->setCreature(c);
	try {
		a->finishInit();
	} catch (std::exception& ex) {
		a->kill(); // (never left half made in the world)
		msg = fmt::format("Couldn't make the test creature: {}", ex.what());
		return false;
	}
	a->genome_slots[0] = genome;
	world.newMoniker(genome, "test", a);
	std::string mon = world.history->findMoniker(genome);
	TestCreatures::add(mon); // (before anything about them is recorded)
	world.history->getMoniker(mon).moveToCreature(a);
	world.history->getMoniker(mon).name = s_proj.name + " (test)";
	c->fertilityOverride = 1; // shown as Infertile in the Breeder's Kit; tryConceive refuses them besides
	bool wasQuiet = world.history->quiet;
	world.history->quiet = true; // no birth to announce
	for (int i = 0; i < s_testAge; i++)
		c->ageCreature();
	c->born();
	// (what the breed gives its founders: BreedTraits.h)
	BreedTraits::hatching(c, "test", true);
	Experiments::hatched(AgentRef(a).lock(), "test");
	BreedTraits::hatched(a, c, mon);
	a->skeletonInit();
	world.history->quiet = wasQuiet;
	world.hand()->addCarried(a);
	world.selectCreature(AgentRef(a).lock());
	s_proj.tried = fmt::format("{}", (long long)std::time(nullptr));
	ChangedText();
	Achievements::note("test_drive");
	msg = fmt::format("The hand holds a test {} {}: put them down anywhere.", female ? "female" : "male", s_proj.name);
	return true;
}

// ---- the window ---------------------------------------------------------------------------

int s_part = 1; // head
int s_age = 4; // adult
int s_key = 0; // the view being worked on (frame number 0-9)
int s_face = 0, s_shut = 0; // a head's: expression 0-5, eyes shut
int s_joint = 0; // the joint a click places
bool s_whole = false; // the Whole creature view
std::vector<std::string> s_animations = {"Walking"};
std::string s_goTab = "Sprites"; // a tab to turn to
std::string s_goPage; // and a page of it
int s_dragJoint = -1;
bool s_previewFemale = false;
int s_facing = FACING_RIGHT;
int FacingRound() {
	static const int ROUND[4] = {FACING_RIGHT, FACING_YOU, FACING_LEFT, FACING_AWAY};
	return ROUND[(int)(ImGui::GetTime() / 0.9) % 4];
}
int s_previewAge = 4;
int s_previewMode = 1; // 0 stand, 1 walk, 2 turn
int s_previewExpr = 0;
bool s_previewBlink = true, s_previewFaces = false;

// the body's pictures with the wings open are those being worked on
bool s_inFlight = false;
int s_wings = 0; // (and in that position)
bool InFlight() {
	return s_inFlight && s_part == 0 && s_proj.traits.flight == Flight::BODY_WINGS;
}

// the picture being worked on: the view, and for a head the face too
int CurKey() {
	return s_part == 1 ? s_key + FaceBase(s_face, s_shut) : InFlight() ? FLYING + 10 * s_wings + s_key : s_key;
}

// the views a part offers, in the View row: (frame key, label)
std::vector<std::pair<int, const char*>> ViewsOf(int pi) {
	const Part& pt = s_proj.parts[pi];
	if (pt.drawEach) {
		std::vector<std::pair<int, const char*>> v = {{0, "Bend 1"}, {1, "Bend 2"}, {2, "Bend 3"}, {3, "Bend 4"}};
		if (!pt.mirror)
			v.insert(v.end(), {{4, "Left 1"}, {5, "Left 2"}, {6, "Left 3"}, {7, "Left 4"}});
		v.insert(v.end(), {{8, "Toward you"}, {9, "Away"}});
		return v;
	}
	std::vector<std::pair<int, const char*>> v = {{0, "Facing right"}};
	if (!pt.mirror)
		v.push_back({4, "Facing left"});
	v.insert(v.end(), {{8, "Toward you"}, {9, "Away"}});
	return v;
}

// views drawn at an age (a head: each view of each feeling, eyes open), and of how many
int DrawnCount(int pi, int age) {
	const Part pt = PartOf(pi, s_previewFemale);
	int n = 0;
	for (int e = 0; e < (pi == 1 ? 6 : 1); e++)
		for (auto& [key, label] : ViewsOf(pi))
			n += ViewReady(pi, FindView(pt, age, key + FaceBase(e, 0)));
	return n;
}
// the body with its wings open: the four leans the game's bodies have
std::vector<std::pair<int, const char*>> FlightViewsOf(bool mirror) {
	std::vector<std::pair<int, const char*>> v = {{0, "Lean 1"}, {1, "Lean 2"}, {2, "Lean 3"}, {3, "Lean 4"}};
	if (!mirror)
		v.insert(v.end(), {{4, "Left 1"}, {5, "Left 2"}, {6, "Left 3"}, {7, "Left 4"}});
	return v;
}
int DrawnOf(int pi) {
	return (int)ViewsOf(pi).size() * (pi == 1 ? 6 : 1);
}
// every drawing ready at an age (a head's eyes shut too)
int AllDrawn(int pi, int age) {
	const Part pt = PartOf(pi, s_previewFemale);
	int n = 0;
	if (auto a = pt.ages.find(age); a != pt.ages.end())
		for (auto& [key, v] : a->second)
			n += ViewReady(pi, &v);
	return n;
}

void TestPopup() {
	if (!ImGui::BeginPopup("test in game"))
		return;
	ImGui::TextUnformatted("Genome");
	ImGui::SameLine(80);
	ImGui::SetNextItemWidth(260);
	if (ImGui::BeginCombo("##testgenome", s_testGenome < (int)s_testGenomes.size() ? s_testGenomes[s_testGenome].label.c_str() : "none found")) {
		for (int i = 0; i < (int)s_testGenomes.size(); i++)
			if (ImGui::Selectable(fmt::format("{}##{}", s_testGenomes[i].label, i).c_str(), i == s_testGenome))
				s_testGenome = i;
		ImGui::EndCombo();
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Age");
	ImGui::SameLine(80);
	ImGui::SetNextItemWidth(260);
	ImGui::Combo("##testage", &s_testAge, AGES, 7);
	ImGui::PushTextWrapPos(350);
	ImGui::TextDisabled("They live in your world for now only: they can't have young, are never saved, and are gone when you close the world or the game.");
	ImGui::PopTextWrapPos();
	if (ImGui::Button(s_previewFemale ? "Put a Female in the Hand" : "Put a Male in the Hand")) {
		if (TestInGame(s_message))
			s_open = false; // out of the way of the world (the toolbar opens it again, as it was)
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

bool s_projectMenu = false; // open it (OpenAdvanced, for a new breed)
void ProjectBar() {
	if (MainScreenButton())
		return;
	ImGui::SameLine();
	if (ImGui::Button("Project v") || s_projectMenu)
		s_projectMenu = false, ImGui::OpenPopup("project");
	static char newName[64] = "";
	static int newSpecies = 0;
	if (ImGui::BeginPopup("project")) {
		ImGui::TextUnformatted("New breed");
		ImGui::SetNextItemWidth(220);
		bool enter = ImGui::InputTextWithHint("##newname", "their name (Sapphire Norns)", newName, sizeof(newName), ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(110);
		const char* species[] = {"Norn", "Grendel", "Ettin"};
		ImGui::Combo("##newspecies", &newSpecies, species, 3);
		ImGui::SameLine();
		if ((ImGui::Button("Make it") || enter) && newName[0]) {
			if (NewProject(newName, newSpecies)) {
				newName[0] = 0;
				ImGui::CloseCurrentPopup();
			}
		}
		auto names = ProjectNames();
		if (!names.empty()) {
			ImGui::Separator();
			ImGui::TextUnformatted("Open");
			for (auto& n : names)
				if (ImGui::Selectable(n.c_str(), s_haveProject && n == s_proj.name))
					OpenProject(ProjectsRoot() / n);
		}
		ImGui::Separator();
		ImGui::PushTextWrapPos(420);
		ImGui::TextDisabled("Projects are kept in %s", ProjectsRoot().string().c_str());
		ImGui::PopTextWrapPos();
		ImGui::EndPopup();
	}
	if (!s_haveProject)
		return;
	ImGui::SameLine();
	if (ImGui::Button("Step by Step"))
		OpenWizard(std::clamp(s_proj.step, 1, 7));
	PointTo("to the steps");
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("This same breed in the seven simple steps.");
	ImGui::SameLine();
	if (ImGui::Button("Save"))
		SaveProject();
	ImGui::SameLine();
	ImGui::BeginDisabled(s_undo.empty());
	const char* const with = ImGui::GetIO().ConfigMacOSXBehaviors ? "Cmd" : "Ctrl";
	if (ImGui::Button("Undo"))
		Undo();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s+Z", with);
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(s_redo.empty());
	if (ImGui::Button("Redo"))
		Redo();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s+Y", with);
	ImGui::EndDisabled();
	ImGui::SameLine();
	double ago = s_savedAt < 0 ? -1 : ImGui::GetTime() - s_savedAt;
	// (the buttons on the right, to the edge: the Tutorial button is under
	// them there: owner, 2026-12-28)
	auto missing = MissingParts();
	const auto [done, of] = ChecklistCount();
	const std::string checklist = fmt::format("Checklist: {} of {}###checklist", done, of);
	const float edge = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
	float right = ButtonWidth(checklist.c_str()) + 4 * ImGui::GetStyle().ItemSpacing.x;
	for (const char* label : {TestCreatureHere() ? "Remove from Game" : "Test in Game", "Install in Game", "Lay an Egg", "Export Zip..."})
		right += ButtonWidth(label);
	bool below = false;
	{
		// (as much of it as leaves the buttons on the right their room)
		const std::string saved = ago < 0 ? "saved" : ago < 60 ? "saved just now" : fmt::format("saved {} min ago", (int)(ago / 60));
		const std::string what = fmt::format("{}, slot {}", SpeciesWord(s_proj.species), s_proj.slot >= 0 ? breedSlotName(s_proj.slot) : "chosen when installed");
		// (in a narrow window those buttons are a line of their own)
		below = ImGui::GetCursorPosX() + TextWidth(saved.c_str()) + 18 + right > edge;
		const float room = edge - (below ? 0 : right) - ImGui::GetCursorPosX() - 18;
		std::string shown = what + "   |   " + saved + "   |   undo kept between sessions";
		if (ImGui::CalcTextSize(shown.c_str()).x > room)
			shown = what + "   |   " + saved;
		if (ImGui::CalcTextSize(shown.c_str()).x > room)
			shown = saved;
		ImGui::TextDisabled("%s", shown.c_str());
	}
	if (!below)
		ImGui::SameLine();
	ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), edge - right));
	if (ImGui::Button(checklist.c_str()))
		OpenChecklist();
	Along(ButtonWidth(TestCreatureHere() ? "Remove from Game" : "Test in Game"));
	if (TestButton(missing.empty() ? "" : MissingText(missing)) || s_showTestPopup) {
		s_showTestPopup = false;
		FindTestGenomes();
		ImGui::OpenPopup("test in game");
	}
	TestPopup();
	Along(ButtonWidth("Install in Game"));
	ImGui::BeginDisabled(!missing.empty());
	if (ImGui::Button("Install in Game"))
		Install(s_message);
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !missing.empty())
		ImGuiUtils::SetTooltip("%s", MissingText(missing).c_str());
	else if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Make the game's pictures and body data for every part and age, and add the breed to your data folder.");
	Along(ButtonWidth("Lay an Egg"));
	ImGui::BeginDisabled(s_proj.slot < 0 || !FindBreed(s_proj.species, s_proj.slot));
	if (ImGui::Button("Lay an Egg"))
		LayEgg(s_message);
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("An egg of this breed by the incubator, for good (install the breed first). To try them out for now, use Test in Game.");
	Along(ButtonWidth("Export Zip..."));
	ImGui::BeginDisabled(!missing.empty());
	if (ImGui::Button("Export Zip..."))
		OpenExport();
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("%s", missing.empty() ? "One file to share: their pictures, genome, rules, egg, voice, and readme. Others import it in the Hatchery's Breeds tab." : MissingText(missing).c_str());
}

// a part's pictures: the player's drawings, or another breed's
void TakenMenu(int part) {
	const Part pt = PartOf(part, s_previewFemale);
	const bool tail = part == 6 || part == 13;
	ImGui::SetNextItemWidth(190);
	if (ImGui::BeginCombo("##taken", pt.from == NOT_TAKEN ? "Your drawings" : pt.from == LEFT_OUT ? "No tail" : TakenName(s_proj.species, pt.from).c_str())) {
		auto offer = [&](const char* name, int from) {
			if (ImGui::Selectable(name, pt.from == from) && pt.from != from) {
				Change();
				SetFrom(part, s_previewFemale, from);
				Changed();
			}
		};
		offer("Your drawings", NOT_TAKEN);
		if (tail)
			offer("No tail", LEFT_OUT);
		int kind = s_proj.species;
		for (auto& b : PartBreeds(s_proj.species)) {
			if (const int k = KindOf(b.slot, s_proj.species); k != kind)
				ImGui::SeparatorText(Plural(kind = k).c_str());
			if (!tail || b.tail)
				offer(fmt::format("{}##{}", b.name, b.slot).c_str(), b.slot);
		}
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Your own drawings of this part, or another breed's: the game's, or one you have installed. Drawings are kept either way.");
}

void PartsColumn() {
	const ImVec2 parts = ImGui::GetCursorScreenPos();
	ImGui::TextColored(ImColor(GOLD), "Body parts");
	for (int li = 0; li < 14; li++) {
		int pi = LIST[li];
		int n = DrawnCount(pi, s_age), of = DrawnOf(pi);
		const int from = PartOf(pi, s_previewFemale).from;
		if (from != NOT_TAKEN)
			n = of; // (whole as it is)
		bool drawn = Mine(pi, s_previewFemale);
		ImVec4 col = ImGui::GetStyleColorVec4(ImGuiCol_Text);
		if (n == of)
			col = ImColor(GREEN);
		else if (n == 0 && !drawn)
			col = ImColor(RED);
		ImGui::PushStyleColor(ImGuiCol_Text, col);
		std::string label = fmt::format("{} {}##p{}", n == of ? "+" : "o", PARTS[pi].name, pi);
		if (ImGui::Selectable(label.c_str(), s_part == pi, 0, ImVec2(150, 0))) {
			s_part = pi;
			s_joint = 0;
			bool ok = false;
			for (auto& [k, l] : ViewsOf(pi))
				ok |= k == s_key;
			if (!ok)
				s_key = 0;
		}
		ImGui::PopStyleColor();
		PointTo(PARTS[pi].name, s_part == pi);
		ImGui::SameLine(170);
		if (from == NOT_TAKEN)
			ImGui::TextDisabled("%d of %d", n, of);
		else
			ImGui::TextDisabled("%s", from == LEFT_OUT ? "none" : from >= OTHER_KIND ? KindWord(from).c_str() : breedSlotName(from).c_str());
		if (from >= 0 && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Taken from %s.", TakenName(s_proj.species, from).c_str());
	}
	PointAt("Body parts", parts, ImVec2(parts.x + 220, ImGui::GetItemRectMax().y));
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 220);
	ImGui::TextDisabled("Drawings for the age shown (the head: each view of each feeling). A letter: taken from that breed of the game's. Red: neither (needed before the breed can go into the game).");
	ImGui::PopTextWrapPos();
	ImGui::Spacing();

	// this part
	const Part pt = PartOf(s_part, s_previewFemale);
	ImGui::TextColored(ImColor(GOLD), "This part: %s", PARTS[s_part].name);
	TakenMenu(s_part);
	PointTo("This part");
	ImGui::TextColored(ImColor(GOLD), "Joints");
	for (int k = 0; k < JointCount(s_part); k++) {
		const char* what = k == 0 ? (s_part == 0 ? "the body's place for the head" : PARTS[s_part].parent == 0 ? "on the body" : "on the part above") : s_part == 0 ? "" : "the next part hangs here";
		if (s_part == 0 && k > 0)
			what = "a part hangs here";
		if (s_part == 1 && k == 1)
			what = "the head's second point";
		if (PARTS[s_part].letter == 'e' || PARTS[s_part].letter == 'h' || PARTS[s_part].letter == 'n')
			if (k == 1)
				what = "the end";
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 225);
		ImGui::Text("  %d  ", k + 1);
		ImGui::SameLine(0, 0); // (the words wrap under themselves)
		ImGui::TextWrapped("%s: %s", PARTS[s_part].joints[k], what);
		ImGui::PopTextWrapPos();
	}
	ImGui::TextColored(ImColor(GOLD), "Angles");
	int mode = pt.drawEach;
	ImGui::SetNextItemWidth(190);
	const char* modes[] = {"Rotate one drawing", "Draw each bend"};
	if (ImGui::Combo("##angles", &mode, modes, 2)) {
		Change();
		s_proj.parts[s_part].drawEach = mode; // (both sexes')
		Changed();
	}
	PointTo("Draw each bend", mode);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Rotate: one side view, turned to each of the four angles.\nDraw each bend: a drawing for each angle, never turned (feet bend as they walk).");
	ImGui::TextColored(ImColor(GOLD), "Size in the game");
	float autoPct = -1;
	SizeScale(s_part, std::max(0, SourceAge(pt, s_age)), s_previewFemale, &autoPct);
	if (ImGui::RadioButton(autoPct > 0 ? fmt::format("Auto: {:.0f}%##auto", autoPct).c_str() : "Auto##auto", pt.autoSize) && !pt.autoSize) {
		Change();
		SetSize(s_part, s_previewFemale, true, pt.percent);
		Changed();
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Its joint-to-joint length matched to the reference breed's.");
	ImGui::SameLine();
	if (ImGui::RadioButton("##manual", !pt.autoSize) && pt.autoSize) {
		Change();
		SetSize(s_part, s_previewFemale, false, autoPct > 0 ? std::round(autoPct) : pt.percent);
		Changed();
	}
	ImGui::SameLine();
	ImGui::SetNextItemWidth(70);
	float pct = pt.autoSize && autoPct > 0 ? autoPct : pt.percent;
	ImGui::BeginDisabled(pt.autoSize);
	if (ImGui::InputFloat("%##pct", &pct, 0, 0, "%.0f", ImGuiInputTextFlags_EnterReturnsTrue) && pct > 0) {
		Change();
		SetSize(s_part, s_previewFemale, false, pct);
		Changed();
	}
	ImGui::EndDisabled();
	ImGui::TextColored(ImColor(GOLD), "Its pictures");
	ImGui::Text("  %d made from your %d", s_part == 1 ? 120 : 10, AllDrawn(s_part, SourceAge(pt, s_age) < 0 ? s_age : SourceAge(pt, s_age)));
	const ImGui::TextAsIs asIs; // (their files)
	ImGui::TextDisabled("  %s.s16, .att", Stem(s_part, s_proj.species, s_previewFemale, s_age, s_proj.slot >= 0 ? s_proj.slot : 0).c_str());

}

// a part of one of the game's breeds, with its joints
void ReferenceBox(ImVec2 size, int slot) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 a = ImGui::GetCursorScreenPos(), b = a + size;
	const ImGui::KeepLeftToRight kept(a.x, b.x);
	Checker(dl, a, b);
	ImGui::Dummy(size);
	const PartSet& ref = PartsOf(slot, s_part, s_age, s_previewFemale);
	int f = ViewOf(CurKey());
	if (!ref.ok() || f >= (int)ref.frames.size()) {
		PaintText(dl, a + ImVec2(10, 10), IM_COL32(200, 200, 200, 255), "That breed has no such picture.", size.x - 20);
		return;
	}
	const Tex& t = TexOf(fmt::format("ref/{}/{}", ref.stem, f), ref.frames[f], (int)breedFilesGenerationRef());
	ImVec2 corner;
	float z = FitPic(dl, t, a, b, 6, corner);
	for (int k = 0; k < (int)ref.joints[f % 10].size(); k++) {
		ImVec2 s = corner + ImVec2((ref.joints[f % 10][k].x + 0.5f) * z, (ref.joints[f % 10][k].y + 0.5f) * z);
		JointDot(dl, s, k == 0 ? GOLD : BLUE, 4);
	}
	dl->AddText(ImVec2(a.x + 4, b.y - 16), IM_COL32(220, 220, 220, 200), fmt::format("{}, shown {:.0f}x", ref.stem, z).c_str());
}

// (with its project's folder: breeds name their pictures alike, and the one
// opened before showed here in the next; owner, 2026-12-26)
std::string ViewKey(const View& v) {
	return "view/" + (s_dir / v.file).string() + (v.cut ? "#cut" : "");
}

// "Your drawing": the picture being worked on, with its joints; click to
// place the chosen joint, drag a joint to move it
void DrawingBox(ImVec2 size) {
	Part pt = PartOf(s_part, s_previewFemale);
	if (pt.from >= 0 && !InFlight())
		return ReferenceBox(size, pt.from);
	View* v = nullptr; // (shown; a change is made to the project's own, and to this one for the rest of the frame)
	if (FindView(pt, s_age, CurKey()))
		v = &(InFlight() ? pt.flight : pt.ages)[s_age][CurKey()];
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 a = ImGui::GetCursorScreenPos(), b = a + size;
	const ImGui::KeepLeftToRight kept(a.x, b.x); // (the joints and the mouse with the drawing)
	Checker(dl, a, b);
	ImGui::InvisibleButton("drawing", size);
	if (!v && s_part == 1) {
		// what this face shows until it is drawn
		FaceSrc fs = ResolveFace(1, pt, s_age, FaceBase(s_face, s_shut), s_key);
		if (fs.v) {
			ImVec2 corner;
			FitPic(dl, TexOf(ViewKey(*fs.v), ViewPic(*fs.v), s_opened), a, b, 8, corner);
			dl->AddRectFilled(a, b, IM_COL32(30, 32, 39, 150));
			std::string t = "Not drawn: shows " + std::string(EXPRESSIONS[fs.from / 20]) + ((fs.from / 10) % 2 ? ", eyes shut" : ", eyes open");
			t += "\nChoose PNG... to draw this face.";
			PaintText(dl, a + ImVec2(8, 8), IM_COL32(230, 230, 230, 255), t.c_str(), size.x - 16);
			return;
		}
	}
	bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
	if (!v) {
		const char* t = "No drawing yet: Choose PNG...";
		dl->AddText(a + ImVec2((size.x - ImGui::CalcTextSize(t).x) / 2, size.y / 2 - 8), IM_COL32(200, 200, 200, 255), t);
		return;
	}
	const Pic& p = ViewPic(*v);
	const Tex& t = TexOf(ViewKey(*v), p, s_opened);
	ImVec2 corner;
	const float room = InFlight() ? 20.f : 0.f; // (round it, for a joint off the picture)
	float z = FitPic(dl, t, a + ImVec2(room, room), b - ImVec2(room, room), 8, corner);
	if (z <= 0)
		return;
	v->joints.resize(JointCount(s_part));
	int marks = JointCount(s_part);
	auto mark = [&](int k) -> const Pt& { return v->joints[k]; };
	auto put = [&](int k, Pt q) {
		View& own = OwnView(s_part, s_previewFemale, s_age, CurKey());
		own.joints.resize(marks);
		own.joints[k] = v->joints[k] = q;
	};
	auto toScreen = [&](Pt q) { return corner + ImVec2((q.x + 0.5f) * z, (q.y + 0.5f) * z); };
	ImVec2 m = ImGui::GetMousePos();
	Pt mp{(m.x - corner.x) / z - 0.5f, (m.y - corner.y) / z - 0.5f};
	if (InFlight()) // (anywhere in the box)
		mp = {(std::clamp(m.x, a.x, b.x) - corner.x) / z - 0.5f, (std::clamp(m.y, a.y, b.y) - corner.y) / z - 0.5f};
	else // (on the picture, or right of it or below)
		mp = {std::max(mp.x, 0.f), std::max(mp.y, 0.f)};
	if (hovered && ImGui::IsMouseClicked(0)) {
		s_dragJoint = -1;
		for (int k = 0; k < marks; k++)
			if (mark(k).set()) {
				ImVec2 s = toScreen(mark(k));
				if (std::hypot(s.x - m.x, s.y - m.y) < 9)
					s_dragJoint = k;
			}
		Change();
		if (s_dragJoint < 0) {
			s_dragJoint = s_joint;
			put(s_joint, mp);
			// on to the next joint not yet placed
			for (int k = 1; k <= JointCount(s_part); k++)
				if (!v->joints[(s_joint + k) % JointCount(s_part)].set()) {
					s_joint = (s_joint + k) % JointCount(s_part);
					break;
				}
		}
	}
	if (active && s_dragJoint >= 0 && ImGui::IsMouseDragging(0, 0)) {
		put(s_dragJoint, InFlight() ? mp : Pt{std::clamp(mp.x, 0.f, (float)p.w - 1), std::clamp(mp.y, 0.f, (float)p.h - 1)});
	}
	if (s_dragJoint >= 0 && ImGui::IsMouseReleased(0)) {
		s_dragJoint = -1;
		Changed();
	}
	for (int k = 0; k + 1 < (int)v->joints.size(); k++)
		if (s_part != 0 && v->joints[k].set() && v->joints[k + 1].set())
			dl->AddLine(toScreen(v->joints[k]), toScreen(v->joints[k + 1]), GOLD, 1);
	std::vector<std::pair<ImVec2, ImVec2>> names; // where each is written
	for (int k = 0; k < (int)v->joints.size(); k++)
		if (v->joints[k].set()) {
			ImVec2 s = toScreen(v->joints[k]);
			JointDot(dl, s, k == 0 ? GOLD : BLUE);
			// (its name inside the box, and below any joint's in the same place)
			const char* name = PARTS[s_part].joints[k];
			const float w = ImGui::CalcTextSize(name).x, h = ImGui::GetTextLineHeight();
			ImVec2 at = s + ImVec2(9, -7);
			if (at.x + w > b.x - 2)
				at.x = s.x - 9 - w;
			for (bool moved = true; moved;) {
				moved = false;
				for (auto& [p0, p1] : names)
					if (at.x < p1.x && at.x + w > p0.x && at.y < p1.y && at.y + h > p0.y)
						at.y = p1.y, moved = true;
			}
			names.push_back({at, at + ImVec2(w, h)});
			for (ImVec2 d : {ImVec2(-1, 0), ImVec2(1, 0), ImVec2(0, -1), ImVec2(0, 1)}) // (read over any drawing)
				dl->AddText(at + d, IM_COL32(0, 0, 0, 200), name);
			dl->AddText(at, k == 0 ? GOLD : BLUE, name);
		}
	dl->AddText(ImVec2(a.x + 4, b.y - 16), IM_COL32(220, 220, 220, 200), fmt::format("{} x {}, shown {:.0f}%", p.w, p.h, z * 100).c_str());
}

// a small picture in a box; true when clicked
bool Thumb(const char* id, const Pic* p, const std::string& key, int gen, ImVec2 size, bool selected, const char* missing = "missing") {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 a = ImGui::GetCursorScreenPos(), b = a + size;
	Checker(dl, a, b, 6);
	bool clicked = ImGui::InvisibleButton(id, size);
	if (p && !p->empty()) {
		ImVec2 c;
		FitPic(dl, TexOf(key, *p, gen), a, b, 3, c);
	} else if (missing) {
		ImVec2 ts = ImGui::CalcTextSize(missing);
		dl->AddText(a + ImVec2((size.x - ts.x) / 2, size.y / 2 - 7), RED, missing);
	}
	if (selected)
		dl->AddRect(a, b, GOLD, 0, 0, 2);
	return clicked;
}

// (small: over the list of parts, in a narrow window; what is below the age is
// scrolled to)
void LivePreview(bool small) {
	ImGui::TextColored(ImColor(GOLD), "Live preview");
	static const char* about = "Test in Game puts one of them in your hand to try out, for now only. Install in Game adds the breed to your data folder for good, for both sexes and every age. Both need all 14 parts: drawn, each with at least a side view and its joints, or taken from one of the game's breeds.";
	ImVec2 a = ImGui::GetCursorScreenPos(), size(ImGui::GetContentRegionAvail().x, 300);
	// (a little shorter where the window is, so that nothing below needs scrolling to)
	const int more = size.x < ButtonWidth("Stand") + ButtonWidth("Walk") + ButtonWidth("Turn") + 2 * ImGui::GetStyle().ItemSpacing.x + 18 + FacingArrowsWidth(); // (the arrows on a row of their own)
	const float below = (6 + more) * ImGui::GetFrameHeightWithSpacing() + ImGui::CalcTextSize(about, nullptr, false, size.x).y;
	size.y = small ? std::floor(std::clamp(ImGui::GetContentRegionAvail().y - (2 + more) * ImGui::GetFrameHeightWithSpacing(), 110.f, 300.f))
				   : std::floor(std::clamp(ImGui::GetContentRegionAvail().y - below, 200.f, 300.f));
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float soil = size.y < 200 ? 20 : 50; // (little of it in a low box: the room is theirs)
	dl->AddRectFilled(a, a + ImVec2(size.x, size.y - soil), IM_COL32(38, 52, 44, 255));
	dl->AddRectFilled(a + ImVec2(0, size.y - soil), a + size, IM_COL32(84, 70, 52, 255));
	ImGui::Dummy(size);
	const double now = ImGui::GetTime();
	const int expr = s_previewFaces ? (int)(now / 1.2) % 6 : s_previewExpr;
	const bool shut = s_previewBlink && std::fmod(now, 3.1) < 0.16;
	if (!DrawWalker(dl, a, a + size, a.y + size.y - soil + 6, s_previewMode == 1, s_previewAge, s_previewFemale, expr, shut, 3, false, -1, nullptr, s_previewMode == 1 ? 0 : s_previewMode == 2 ? FacingRound() : s_facing))
		PaintText(dl, a + ImVec2(10, 40), IM_COL32(220, 220, 220, 255), "No body or head to show.", size.x - 20);
	if (!MissingParts().empty())
		PaintText(dl, a + ImVec2(8, 6), IM_COL32(200, 210, 200, 255), Mine(0, s_previewFemale) || Mine(1, s_previewFemale) ? "Yours (with the reference's parts where none are chosen)" : "The reference breed until you draw a part", size.x - 16);
	for (int m = 0; m < 3; m++) {
		if (m)
			ImGui::SameLine();
		const char* labels[3] = {"Stand", "Walk", "Turn"};
		ImGui::PushStyleColor(ImGuiCol_Button, m == s_previewMode ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
		if (ImGui::Button(labels[m]))
			s_previewMode = m;
		ImGui::PopStyleColor();
	}
	Along(FacingArrowsWidth(), 18);
	if (int facing = s_previewMode ? 0 : s_facing; FacingArrows(facing))
		s_previewMode = 0, s_facing = facing;
	ImGui::SetNextItemWidth(std::min(200.f, ImGui::GetContentRegionAvail().x - TextWidth("Age") - 8));
	ImGui::SliderInt("Age##preview", &s_previewAge, 0, 6, AGES[s_previewAge]);
	ImGui::SetNextItemWidth(110);
	ImGui::BeginDisabled(s_previewFaces);
	int shownFace = expr; // (every face in turn: the menu names the one shown)
	if (ImGui::Combo("Expression", &shownFace, EXPRESSIONS, 6))
		s_previewExpr = shownFace;
	ImGui::EndDisabled();
	ImGui::Checkbox("Blink", &s_previewBlink);
	Along(CheckWidth("Every face in turn"));
	ImGui::Checkbox("Every face in turn", &s_previewFaces);
	ImGui::Spacing();
	ImGui::PushTextWrapPos(0);
	ImGui::TextDisabled("%s", about);
	ImGui::PopTextWrapPos();
}

void SpritesTab() {
	TakePicked();
	TakeSpriteSheet();
	if (Choice("One part", !s_whole && !s_spriteSheet))
		s_whole = s_spriteSheet = false;
	PointTo("One part", !s_whole && !s_spriteSheet);
	ImGui::SameLine(0, 2);
	if (Choice("Whole creature", s_whole && !s_spriteSheet))
		s_whole = true, s_spriteSheet = false;
	PointTo("Whole creature", s_whole && !s_spriteSheet);
	ImGui::SameLine(0, 2);
	if (Choice("Sprite sheet", s_spriteSheet))
		s_spriteSheet = true;
	ImGui::SameLine();
	ImGui::TextDisabled(s_spriteSheet ? "Every part and every face on one picture, from the side, the front, and the back."
						: s_whole ? "No new drawings needed: the game swims and flies with the same pictures, turned by quarters. A joint a little off shows here first."
								: "Draw or bring in each part, and place its joints.");
	if (s_spriteSheet) {
		SpriteSheetView();
		return;
	}
	if (s_whole) {
		WholeCreature();
		return;
	}
	const bool flying = InFlight();
	const Part pt = [&] { // (as this frame began)
		Part p = PartOf(s_part, s_previewFemale);
		if (flying) // (drawn, whatever the body is)
			p.from = NOT_TAKEN, p.drawEach = true;
		return p;
	}();
	// (any lean of the body with its wings open, in that position)
	auto drawnOpen = [&](int age, int position) {
		const auto a = pt.flight.find(age);
		return a != pt.flight.end() && a->second.lower_bound(FLYING + 10 * position) != a->second.lower_bound(FLYING + 10 * position + 10);
	};
	auto drawnFor = [&](int age) { return flying ? drawnOpen(age, s_wings) : pt.drawnAt(age) || pt.from != NOT_TAKEN; };
	// three columns, or where they do not fit two, with the preview over the parts
	const float all = ImGui::GetContentRegionAvail().x, side = 240, gap = ImGui::GetStyle().ItemSpacing.x;
	const bool narrow = all < side + 600 + 220 + 2 * gap;
	ImGui::BeginGroup();
	if (narrow) {
		BeginPanel("preview", ImVec2(side, std::floor(std::clamp(ImGui::GetContentRegionAvail().y * 0.46f, 224.f, 400.f))), ImGuiChildFlags_Borders);
		LivePreview(true);
		ImGui::EndChild();
	}
	BeginPanel("parts", ImVec2(side, 0), ImGuiChildFlags_None);
	PartsColumn();
	ImGui::EndChild();
	ImGui::EndGroup();
	ImGui::SameLine();
	BeginPanel("middle", ImVec2(narrow ? 0 : std::min(716.f, all - side - 220 - 2 * gap), 0), ImGuiChildFlags_None);
	const float room = ImGui::GetContentRegionAvail().x; // (all below is fitted to it)
	// age
	const ImVec2 ages = ImGui::GetCursorScreenPos();
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "Age ");
	for (int age = 0; age < 7; age++) {
		Along(ButtonWidth(AGES[age]));
		bool drawn = drawnFor(age);
		ImGui::PushStyleColor(ImGuiCol_Button, age == s_age ? ImVec4(0.26f, 0.43f, 0.67f, 1) : drawn ? ImVec4(0.16f, 0.24f, 0.2f, 1) : ImVec4(0.17f, 0.18f, 0.21f, 1));
		if (ImGui::Button(fmt::format("{}##age", AGES[age]).c_str()))
			s_age = age;
		ImGui::PopStyleColor();
		PointTo(AGES[age], age == s_age);
	}
	PointAt("Age", ages, ImGui::GetItemRectMax());
	ImGui::TextDisabled("%s", pt.from == NOT_TAKEN ? "Green: drawn for that age; the others are the nearest one, sized to grow evenly." : pt.from == LEFT_OUT ? "They have no tail." : "Taken from one of the game's breeds, at every age.");
	// the body: with its wings closed, or open
	if (s_part == 0 && s_proj.traits.flight == Flight::BODY_WINGS) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(ImColor(GOLD), "Wings");
		for (bool open : {false, true}) {
			const char* label = open ? "Open, in flight" : "As they stand";
			Along(ButtonWidth(label));
			if (Choice(label, s_inFlight == open)) {
				s_inFlight = open, s_joint = 0;
				if (open && s_key >= 8)
					s_key = 0;
			}
		}
		if (flying)
			Hint("Shown from take-off until they land. One is enough: the other leans are turned from it. Place its joints on the same spots of the body as in the usual picture, and they neither jump nor change size; a joint may be outside the drawing. With none, they fly in their usual pictures.");
	}
	if (flying) {
		// where the wings are in their beat, and how fast they beat
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(ImColor(GOLD), "Beat ");
		for (int position = 0; position < BreedTraits::WING_POSITIONS; position++) {
			const std::string label = fmt::format("{} Position {}", drawnOpen(s_age, position) ? "+" : "o", position + 1);
			Along(ButtonWidth(label.c_str()));
			if (Choice(label.c_str(), s_wings == position))
				s_wings = position, s_joint = 0;
		}
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(ImColor(GOLD), "Speed");
		static const char* const how[] = {"Slow: about one beat a second", "Steady: two or three beats a second", "Quick: a buzz"};
		for (int beat = 0; beat < (int)BreedTraits::wingBeats().size(); beat++) {
			Along(ButtonWidth(BreedTraits::wingBeats()[beat]));
			if (Choice(BreedTraits::wingBeats()[beat], s_proj.traits.wingBeat == beat) && s_proj.traits.wingBeat != beat) {
				Change();
				s_proj.traits.wingBeat = beat;
				Changed();
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", how[beat]);
		}
		Hint("Draw the wings in two to four positions, from up to down, and they beat: there and back through them, all the while they fly. With one, they are held still. Whole creature shows them beating.");
	}
	// view
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "View");
	for (auto& [key, label] : flying ? FlightViewsOf(pt.mirror) : ViewsOf(s_part)) {
		Along(ButtonWidth(fmt::format("o {}", label).c_str()));
		bool done = pt.from != NOT_TAKEN || ViewReady(s_part, FindView(pt, s_age, flying ? FLYING + 10 * s_wings + key : key));
		ImGui::PushStyleColor(ImGuiCol_Button, key == s_key ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
		if (ImGui::Button(fmt::format("{} {}##view{}", done ? "+" : "o", label, key).c_str())) {
			s_key = key;
			s_joint = 0;
		}
		ImGui::PopStyleColor();
		PointTo(std::string(label).c_str(), key == s_key);
	}
	Along(CheckWidth("Mirror facing left"));
	bool mirror = pt.mirror;
	if (ImGui::Checkbox("Mirror facing left", &mirror)) {
		Change();
		s_proj.parts[s_part].mirror = mirror; // (both sexes')
		Changed();
		if (mirror && s_key >= 4 && s_key < 8)
			s_key -= 4;
	}
	PointTo("Mirror facing left", !mirror);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Facing left made from facing right, flipped. Untick to draw facing left yourself.");
	if (s_part == 1) {
		// the head: which face (the game's six feelings), eyes open or shut
		auto faceDrawn = [&](int base) {
			if (pt.from != NOT_TAKEN)
				return true;
			for (auto& [key, label] : ViewsOf(1))
				if (ViewReady(1, FindView(pt, s_age, base + key)))
					return true;
			return false;
		};
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(ImColor(GOLD), "Face");
		for (int e = 0; e < 6; e++) {
			Along(ButtonWidth(fmt::format("o {}", EXPRESSIONS[e]).c_str()));
			bool done = faceDrawn(FaceBase(e, 0));
			ImGui::PushStyleColor(ImGuiCol_Button, e == s_face ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
			if (ImGui::Button(fmt::format("{} {}##face{}", done ? "+" : "o", EXPRESSIONS[e], e).c_str()))
				s_face = e, s_joint = 0;
			ImGui::PopStyleColor();
		}
		if (pt.from == NOT_TAKEN) {
			Along(TextWidth("o  not drawn: shows Neutral"));
			ImGui::TextDisabled("o  not drawn: shows Neutral");
		}
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(ImColor(GOLD), "Eyes");
		for (int sh = 0; sh < 2; sh++) {
			ImGui::SameLine();
			bool done = faceDrawn(FaceBase(s_face, sh));
			ImGui::PushStyleColor(ImGuiCol_Button, sh == s_shut ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
			if (ImGui::Button(fmt::format("{} {}##eyes{}", done ? "+" : "o", sh ? "Shut" : "Open", sh).c_str()))
				s_shut = sh, s_joint = 0;
			ImGui::PopStyleColor();
			PointTo(sh ? "Shut" : "Open", sh == s_shut);
		}
	}

	// your drawing and the reference
	ImGui::Spacing();
	const float boxW = std::floor(std::clamp((room - 16) / 2, 120.f, narrow ? 400.f : 330.f)), boxH = boxW;
	const float boxLeft = ImGui::GetCursorPosX();
	ImGui::BeginGroup();
	const View* cur = FindView(pt, s_age, CurKey());
	const auto& hers = flying ? s_proj.hers[s_part].flight : s_proj.hers[s_part].ages;
	const bool own = hers.count(s_age) && hers.at(s_age).count(CurKey()); // (the females')
	const char* whose = !s_previewFemale || !cur ? "Your drawing" : own ? "The females' own" : "The males'";
	ImGui::AlignTextToFramePadding(); // (level with the reference's, which has a menu)
	if (pt.from != NOT_TAKEN)
		ImGui::TextColored(ImColor(GOLD), "%s", pt.from == LEFT_OUT ? "No tail" : (TakenName(s_proj.species, pt.from) + "'s").c_str());
	else if (const std::string full = fmt::format("{}: {}, eyes {}", whose, EXPRESSIONS[s_face], s_shut ? "shut" : "open"); s_part == 1 && TextWidth(full.c_str()) <= boxW)
		ImGui::TextColored(ImColor(GOLD), "%s", full.c_str());
	else
		ImGui::TextColored(ImColor(GOLD), "%s", whose);
	{
		const ImVec2 corner = ImGui::GetCursorScreenPos();
		DrawingBox(ImVec2(boxW, boxH));
		PointAt("Your drawing", corner, corner + ImVec2(boxW, boxH));
	}
	// (what is under it stays under it, or the reference would be pushed away)
	auto under = [&](float width) {
		if (ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + gap + width <= boxLeft + boxW)
			ImGui::SameLine();
	};
	if (ImGui::Button(cur ? "Replace..." : "Choose PNG...")) {
		s_pickFor = {s_part, s_age, CurKey(), s_previewFemale};
		static const SDL_DialogFileFilter filters[] = {{"Pictures (PNG, BMP, the game's own)", "png;bmp;s16;c16"}, {"All files", "*"}};
		FileDialogs::open("pictures", PicturePicked, nullptr, filters, 2);
	}
	PointTo("Choose PNG...");
	PointTo("a drawing", cur);
	if (cur) {
		under(CheckWidth("Remove background"));
		bool cut = cur->cut;
		if (ImGui::Checkbox("Remove background", &cut)) {
			Change();
			OwnView(s_part, s_previewFemale, s_age, CurKey()).cut = cut;
			Changed();
		}
		PointTo("Remove background", cut);
		if (!s_previewFemale || own) {
			under(ButtonWidth("Remove"));
			if (ImGui::Button("Remove")) {
				Change();
				DropView(s_part, s_previewFemale, s_age, CurKey());
				Changed();
			}
			if (s_previewFemale && ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Take the females' own away: they have the males' again.");
		}
		if (ImGui::Button("Guess the joints")) {
			Change();
			View& v = OwnView(s_part, s_previewFemale, s_age, CurKey());
			v.joints = GuessJoints(s_part, ViewPic(v), CurKey());
			Changed();
		}
		PointTo("Guess the joints");
		under(TextWidth("Place:"));
		ImGui::TextDisabled("Place:");
		// (a body has six: on to further rows, never wider than the drawing,
		// so that the reference stays beside it)
		for (int k = 0; k < JointCount(s_part); k++) {
			bool set = (int)cur->joints.size() > k && cur->joints[k].set();
			const std::string name = fmt::format("{}{}", PARTS[s_part].joints[k], set ? "" : "?");
			under(CheckWidth(name.c_str()));
			if (ImGui::RadioButton(fmt::format("{}##j{}", name, k).c_str(), s_joint == k))
				s_joint = k;
		}

	}
	ImGui::EndGroup();
	ImGui::SameLine(boxLeft + boxW + 16);
	ImGui::BeginGroup();
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "Reference");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(std::min(250.f, boxW - TextWidth("Reference") - gap));
	const BreedInfo* rb = FindBreed(s_proj.species, s_proj.refSlot);
	if (ImGui::BeginCombo("##ref", rb ? BreedLabel(*rb).c_str() : breedSlotName(s_proj.refSlot).c_str())) {
		for (auto& kb : KnownBreeds())
			if (kb.species == s_proj.species && kb.parts.size() >= 14 && kb.bodyData && !(kb.slot == s_proj.slot && kb.imported))
				if (ImGui::Selectable(fmt::format("{} ({})", BreedLabel(kb), breedSlotName(kb.slot)).c_str(), kb.slot == s_proj.refSlot)) {
					Change();
					s_proj.refSlot = kb.slot;
					Changed();
				}
		ImGui::EndCombo();
	}
	ReferenceBox(ImVec2(boxW, boxH), s_proj.refSlot);
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + boxW);
	ImGui::TextDisabled("The same part, age and picture from the breed chosen, with its joints: gold where it hangs, blue where the next part hangs. Its angles and sizes are what yours are fitted to.");
	ImGui::PopTextWrapPos();
	ImGui::EndGroup();

	// the pictures made
	ImGui::Spacing();
	const Made& made = flying ? MadeFlight(s_age, s_previewFemale, s_wings) : MadePart(s_part, s_age, s_previewFemale);
	ImGui::TextColored(ImColor(GOLD), flying ? "The pictures the Builder makes" : pt.drawEach ? "Your bends, and the pictures made from them" : "The pictures the Builder makes");
	if (pt.from != NOT_TAKEN)
		ImGui::TextDisabled("%s", (pt.from == LEFT_OUT ? std::string("They have no tail.") : "Taken from " + TakenName(s_proj.species, pt.from) + ".") .append(" Choose \"Your drawings\" on the left, or a PNG, to draw it yourself.").c_str());
	else if (flying && pt.flight.empty())
		ImGui::TextDisabled("Nothing drawn with the wings open: they fly in their usual pictures.");
	else if (!flying && !pt.drawn())
		ImGui::TextDisabled("Nothing drawn for this part: the reference breed's is shown until there is.");
	else if (!made.error.empty())
		ImGui::TextColored(ImColor(RED), "Can't make them yet: %s.", made.error.c_str());
	else {
		const char* names[10] = {"right 1", "right 2", "right 3", "right 4", "left 1", "left 2", "left 3", "left 4", "toward", "away"};
		int base = s_part == 1 ? FaceBase(s_face, s_shut) : 0;
		const float ten = std::floor((room - 9 * gap) / 10), each = ten < 50 ? 62 : std::min(62.f, ten);
		for (int f = 0; f < (flying ? 8 : 10); f++) {
			if (f && (f != 5 || ten >= 50)) // (or five to a row)
				ImGui::SameLine();
			ImGui::BeginGroup();
			Thumb(fmt::format("made{}", f).c_str(), &made.frames[base + f], fmt::format("made/{}/{}/{}/{}", s_part, s_age, (int)s_previewFemale, (flying ? FLYING + 10 * s_wings : base) + f), s_gen, ImVec2(each, each), false);
			ImGui::TextDisabled("%s", names[f]);
			ImGui::EndGroup();
		}
		if (flying)
			ImGui::TextDisabled("Made as long as their body, tail to neck. A lean not drawn is the nearest one, turned to the lean their body has.");
		else
			ImGui::TextDisabled(pt.drawEach ? "Each bend is your own drawing, placed at its joint; a missing one is the nearest bend turned to fit."
										 : "Turned about the first joint to each of the reference's angles; facing left %s.",
			pt.mirror ? "is mirrored" : "is your own drawing");
	}
	// a head: every face, each view of each feeling, eyes open and shut
	if (s_part == 1 && UsesDrawing(1, s_previewFemale) && made.error.empty()) {
		ImGui::Spacing();
		ImGui::TextColored(ImColor(GOLD), "Every face");
		Along(TextWidth("green: your drawing   dim: shows another face   click one to draw it"));
		ImGui::TextDisabled("green: your drawing   dim: shows another face   click one to draw it");
		ImDrawList* gdl = ImGui::GetWindowDrawList();
		// (the six feelings side by side, or in two rows of three)
		const int feelings = room - 144 >= 12 * 36 ? 6 : 3;
		const float cw = std::floor(std::min(46.f, (room - 92 - (feelings - 1) * 12 - 2) / (2 * feelings))), x0 = ImGui::GetCursorPosX();
		const float line = ImGui::GetTextLineHeight(); // ("shut" is a line lower: they would touch)
		auto colX = [&](int c) { return x0 + 92 + (c / 2) * (2 * cw + 10) + (c % 2) * (cw + 2); };
		for (int first = 0; first < 6; first += feelings) {
			ImGui::Dummy(ImVec2(80, 0));
			for (int c = 0; c < 2 * feelings; c++) {
				ImGui::SameLine(colX(c));
				ImGui::Dummy(ImVec2(cw, 14 + line));
				gdl->AddText(ImGui::GetItemRectMin() + ImVec2(0, c % 2 ? line : 0), c % 2 ? ImGui::GetColorU32(ImGuiCol_TextDisabled) : ImGui::GetColorU32(ImGuiCol_Text), c % 2 ? "shut" : EXPRESSIONS[first + c / 2]);
			}
			for (auto& [key, label] : ViewsOf(1)) {
				ImGui::BeginGroup();
				ImGui::Dummy(ImVec2(80, cw / 2 - 10));
				ImGui::TextDisabled("%s", label);
				ImGui::EndGroup();
				for (int c = 2 * first; c < 2 * (first + feelings); c++) {
					ImGui::SameLine(colX(c - 2 * first));
					int b = FaceBase(c / 2, c % 2);
					FaceSrc fs = ResolveFace(1, pt, s_age, b, key);
					int f = b + key;
					bool sel = c / 2 == s_face && c % 2 == s_shut && key == s_key;
					if (Thumb(fmt::format("face{}", f).c_str(), f < (int)made.frames.size() ? &made.frames[f] : nullptr, fmt::format("made/{}/{}/{}/{}", s_part, s_age, (int)s_previewFemale, f), s_gen, ImVec2(cw, cw), false, nullptr))
						s_face = c / 2, s_shut = c % 2, s_key = key, s_joint = 0;
					ImVec2 a0 = ImGui::GetItemRectMin(), a1 = ImGui::GetItemRectMax();
					if (fs.own)
						gdl->AddRect(a0, a1, GREEN, 0, 0, 2);
					else
						gdl->AddRectFilled(a0, a1, IM_COL32(30, 32, 39, 140));
					if (sel)
						gdl->AddRect(a0 - ImVec2(2, 2), a1 + ImVec2(2, 2), IM_COL32(255, 255, 255, 255), 0, 0, 2);
				}
			}
		}
		ImGui::TextDisabled(pt.mirror ? "Facing left is mirrored from facing right, face by face." : "Facing left is drawn face by face.");
	}

	// every age
	ImGui::Spacing();
	ImGui::TextColored(ImColor(GOLD), "Every age of this picture");
	const float seven = std::floor((room - 6 * gap) / 7), wide = std::max(seven < 71 ? 78 : std::min(90.f, seven), UiLanguage::room(0, AGES, 2)); // (0 in English)
	for (int age = 0; age < 7; age++) {
		if (age)
			Along(wide);
		ImGui::BeginGroup();
		const std::vector<Pic>* fr = nullptr;
		const std::vector<std::vector<Pt>>* jt = nullptr;
		const Pic* p = nullptr;
		if (flying) {
			if (const Made& m = MadeFlight(age, s_previewFemale, s_wings); m.error.empty() && s_key < (int)m.frames.size())
				p = &m.frames[s_key];
		} else if (ShownPart(s_part, age, s_previewFemale, fr, jt) && CurKey() < (int)fr->size())
			p = &(*fr)[CurKey()];
		if (Thumb(fmt::format("age{}", age).c_str(), p, fmt::format("age/{}/{}/{}/{}", s_part, age, (int)s_previewFemale, CurKey()), s_gen, ImVec2(wide, 74), age == s_age))
			s_age = age;
		bool drawn = drawnFor(age);
		ImGui::TextColored(drawn ? ImColor(GREEN) : ImColor(ImGui::GetStyleColorVec4(ImGuiCol_Text)), "%s", AGES[age]);
		ImGui::TextDisabled("%s", drawn ? "drawn" : flying ? p ? "scaled" : "none" : pt.drawn() ? "scaled" : "reference");
		ImGui::EndGroup();
	}
	ImGui::EndChild();
	if (!narrow) {
		ImGui::SameLine();
		BeginPanel("preview", ImVec2(0, 0), ImGuiChildFlags_Borders);
		LivePreview(false);
		ImGui::EndChild();
	}
}

void Along(float width, float apart) {
	const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
	const float gap = apart < 0 ? ImGui::GetStyle().ItemSpacing.x : apart;
	if (ImGui::GetItemRectMax().x + gap + width <= right)
		ImGui::SameLine(0, gap);
}
void FitInGame(const char* name, ImVec2 size, ImVec2 at) {
	const ImVec2 game = ImGui::GetIO().DisplaySize, corner = ImGui::GetMainViewport()->Pos;
	if (game.x < 1 || game.y < 1) // (minimized)
		return;
	const ImGuiWindow* w = ImGui::FindWindowByName(name);
	const bool tall = size.y <= 0; // (as tall as what is in it, always; as wide as the player likes)
	if (tall)
		ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(360.f, game.x - 20), 0), ImVec2(FLT_MAX, w && w->ViewportOwned ? FLT_MAX : game.y - 60));
	if (!w) {
		WindowFit::Fit(game, size, at);
		ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowPos(corner + at, ImGuiCond_FirstUseEver);
		return;
	}
	static std::map<ImGuiID, WindowFit> s_fit;
	size = w->SizeFull, at = w->Pos - corner;
	const bool moved = !w->ViewportOwned && s_fit[w->ID].Look(game, size, at);
	if (moved || tall)
		ImGui::SetNextWindowSize(ImVec2(size.x, tall ? 0 : size.y), ImGuiCond_Always);
	if (moved)
		ImGui::SetNextWindowPos(corner + at, ImGuiCond_Always);
}
float TextWidth(const char* text) {
	return ImGui::CalcTextSize(text, nullptr, true).x;
}
float ButtonWidth(const char* label) {
	return TextWidth(label) + ImGui::GetStyle().FramePadding.x * 2;
}
float CheckWidth(const char* label) {
	return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + TextWidth(label);
}

bool Choice(const char* label, bool chosen) {
	ImGui::PushStyleColor(ImGuiCol_Button, chosen ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
	bool clicked = ImGui::Button(label);
	ImGui::PopStyleColor();
	return clicked;
}

// The one toggle for which sex is worked on: at the head of every section, in
// Advanced and in the steps. The males' is worn by both until something is
// changed with Female on.
void SexToggle(Section what) {
	if (Choice("Male", !s_previewFemale))
		s_previewFemale = false;
	ImGui::SameLine(0, 2);
	if (Choice("Female", s_previewFemale))
		s_previewFemale = true;
	PointTo("Female", s_previewFemale);
	const bool own = what == LOOKS ? std::any_of(std::begin(s_proj.hers), std::end(s_proj.hers), [](auto& h) { return h.any(); }) : what == COLOURS && (!s_proj.paint[FEMALES].empty() || !s_proj.pattern[FEMALES].empty() || s_proj.tint[FEMALES].on);
	ImGui::SameLine(0, 10);
	if (own && s_previewFemale) {
		if (ImGui::Button("Same as Males")) {
			Change();
			if (what == LOOKS)
				for (auto& h : s_proj.hers)
					h = Hers();
			else
				s_proj.paint[FEMALES].clear(), s_proj.pattern[FEMALES].clear(), s_proj.tint[FEMALES] = TintGenes();
			Changed();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip(what == LOOKS ? "Take away every picture, piece, and size the females have of their own." : "Take away every colour the females have of their own.");
		ImGui::SameLine(0, 10);
	}
	// (the tutorial at the end of the row, the words wrapped short of it)
	const float left = ImGui::GetCursorPosX(), end = left + ImGui::GetContentRegionAvail().x - ButtonWidth("Tutorial") - 12, top = ImGui::GetCursorPosY();
	TutorialButton();
	ImGui::SameLine();
	ImGui::SetCursorPos(ImVec2(left, top));
	ImGui::BeginGroup();
	ImGui::AlignTextToFramePadding();
	ImGui::PushTextWrapPos(end);
	ImGui::TextDisabled("%s", what == VOICES ? "This only chooses who you hear. How much deeper or higher the males are is the Males slider." : what == ALIKE ? "Males and females share everything here: this only chooses who you see, hear, and test." : s_previewFemale ? "What you change now is the females' alone. In all else they follow the males." : own ? "Females follow the males, but for what they have of their own." : "Females are the same, until you change something with Female on.");
	ImGui::PopTextWrapPos();
	ImGui::EndGroup();
}

void Heading(const char* text) {
	ImGui::TextColored(ImColor(GOLD), "%s", text);
}

void Hint(const char* text) {
	ImGui::PushTextWrapPos(0);
	ImGui::TextDisabled("%s", text);
	ImGui::PopTextWrapPos();
}

// A speckled egg and a pencil, drawn as the game's own toolbar pictures are
// (22 x 21, a black outline, white and cyan where the light falls, shaded by
// every other pixel, and only the sixteen colors of an old Windows icon), so
// that it sits among them. The medal beside it: art/toolbar_medal.py.
constexpr const char* EGG_AND_PENCIL[21] = {
	"...................K..",
	".....KKKK.........KRK.",
	"....KWWWWK.......KRRrK",
	"...KWWWWWWK.....KSRrK.",
	"..KWWWWWWWWK...KYSSK..",
	".KWWMmWWWWWWK.KYYyK...",
	".KWMmMmWWWWWKKYYyK....",
	".KWmMmMWWWWWKYYyK.....",
	"KWWWmMWWWWWKWYyK......",
	"KWWWWWWWWWWKWWK.......",
	"KWWWWWWWWWKWKK........",
	"KWWWWWWWWCKKWK........",
	"KWWGgWWWWWCWSK........",
	"KWGgGgWWWCWSCK........",
	"KWgGgGWWCWCCSK........",
	"KWWgGWWCMCCSSK........",
	".KWWWWCMmMSCK.........",
	".KKWWCWCMSCKK.........",
	"...KCWCCSCK...........",
	"....KKKKKK............",
	"......................",
};
constexpr struct {
	char letter;
	uint8_t r, g, b;
} INKS[] = {
	{'K', 0, 0, 0}, {'W', 255, 255, 255}, {'S', 192, 192, 192}, {'s', 128, 128, 128}, {'C', 0, 255, 255}, {'Y', 255, 255, 0}, {'y', 128, 128, 0},
	{'R', 255, 0, 0}, {'r', 128, 0, 0}, {'M', 255, 0, 255}, {'m', 128, 0, 128}, {'G', 0, 255, 0}, {'g', 0, 128, 0}, // ('.' is clear)
};

} // namespace Builder

using namespace Builder;

Texture BuilderIcon(int which) {
	static Texture icons[2];
	if (!icons[which]) {
		Pic p = NewPic(22, 21);
		for (int y = 0; y < 21; y++)
			for (int x = 0; x < 22; x++) {
				uint8_t* o = p.at(x, y);
				if (which == 0) {
					const char c = EGG_AND_PENCIL[y][x];
					for (auto& ink : INKS)
						if (ink.letter == c)
							o[0] = ink.r, o[1] = ink.g, o[2] = ink.b, o[3] = 255;
				} else if (x >= 4 && x <= 17 && y >= 5 && y <= 17) {
					// a box
					bool edge = x == 4 || x == 17 || y == 5 || y == 17 || y == 9;
					o[0] = edge ? 110 : 190, o[1] = edge ? 90 : 160, o[2] = edge ? 60 : 110, o[3] = 255;
				}
			}
		icons[which] = get_backend()->createTextureFromImage(ToImage(p));
	}
	return icons[which];
}

bool IsBreedBuilderEnabled() {
	return engine.version == 2;
}

void SetBreedBuilderOpen(bool open) {
	s_open = open;
}

bool IsBreedBuilderOpen() {
	return s_open;
}

bool BreedBuilderHasKey(int key, bool ctrl) {
	return s_open && ctrl && (key == OPENC2E_KEY_Z || key == OPENC2E_KEY_Y) && ImGui::GetFrameCount() - s_inUse <= 1;
}

void ToggleBreedBuilder() {
	s_open = !s_open;
}

// what the window shows, drawn; which other windows may go with it
enum Shown { NOTHING_OPEN,
	STEPS_SHOWN,
	WORK };
static Shown Contents() {
	if (WizardShown()) { // (the opening screen and the seven steps: BreedBuilderWizard.cpp)
		Wizard();
		return STEPS_SHOWN;
	}
	ProjectBar();
	if (WizardShown()) // (just gone to the main screen, or to the steps: shown from the next frame on)
		return NOTHING_OPEN;
	if (!s_message.empty()) {
		ImGui::PushTextWrapPos(0);
		ImGui::TextColored(ImColor(GOLD), "%s", s_message.c_str());
		ImGui::PopTextWrapPos();
	}
	if (!s_haveProject) {
		ImGui::Spacing();
		ImGui::TextWrapped("Make a new breed: Project > New breed, with a name and a species. Each breed is a project of its own, saved as you go.");
		return NOTHING_OPEN;
	}
	struct TabDef {
		const char* name;
		void (*draw)();
		Section sexes = ALIKE;
	};
	static const TabDef tabs[] = {
		{"Sprites", SpritesTab, LOOKS},
		{"Genome", GenomeTab},
		{"Rules", RulesTab},
		{"Colour", ColourTab, COLOURS},
		{"Egg", EggTab},
		{"Voice", VoiceTab, VOICES},
		{"Description", DescriptionTab},
	};
	if (ImGui::BeginTabBar("builder")) {
		for (auto& t : tabs) {
			const bool open = ImGui::BeginTabItem(t.name, nullptr, s_goTab == t.name ? ImGuiTabItemFlags_SetSelected : 0);
			PointTo(t.name, open);
			if (open) {
				if (s_goTab == t.name)
					s_goTab.clear();
				SexToggle(t.sexes);
				t.draw();
				ImGui::EndTabItem();
			}
		}
		ImGui::EndTabBar();
	}
	return WORK;
}


void DrawBreedBuilder() {
	if (engine.version != 2)
		return;
	// developer aid: OPENC2E_TEST_BREED_BUILDER="project[;part;age;view;steps]"
	// opens the Builder at that project (made if new), part letter, age and
	// view; steps (any of "guess,install,lay"): guess the joints of every
	// drawing without them, install the breed, lay an egg of it (once the
	// world runs); "whole": the Whole creature view ("move:Paddling+Diving":
	// those animations in it, as far as a comma); "tab:Colour": that tab;
	// "popup": open Test in Game's choices; "testf" or "testm" (with "baby", as
	// a baby): put a test creature in the hand, then
	// down where the hand is 40 ticks later, then every way of passing on
	// their genes is tried ("remove": and then they are taken out again; "stay":
	// the Builder stays open meanwhile).
	// Messages are printed.
	static bool tested = false;
	static bool layWhenReady = false;
	static unsigned files = 0;
	if (breedFilesChangedSince(files) && s_haveProject) // (one installed or removed, which a part may be from)
		SettleSources(s_proj), s_gen++, s_textGen++;
	if (layWhenReady && world.tickcount > 20) {
		layWhenReady = false;
		LayEgg(s_message);
		fmt::print("* Breed Builder: {}\n", s_message);
	}
	static bool bodies = false;
	if (bodies && world.tickcount > 20) {
		bodies = false;
		TryBodies();
	}
	static unsigned int testAt = 0, dropAt = 0, tellAt = 0;
	static AgentRef dropped;
	static bool removeAfter = false, stay = false;
	if (tellAt && world.tickcount > tellAt) {
		tellAt = 0;
		if (auto* t = dynamic_cast<CreatureAgent*>(dropped.get()))
			if (auto* c = dynamic_cast<oldCreature*>(t->getCreature())) {
				fmt::print("* Breed Builder: they give off {:.2f} of \"lullaby\"; tongue {}; laugh \"{}\"; air {}, oxygen {}; {}\n", Pheromones::levelAt("lullaby", dropped.get()), dropped->voice && dropped->voice->entries().size() > 6 ? dropped->voice->entries()[4].name + "-" + dropped->voice->entries()[5].name : "none", BreedTraits::sound(dropped.get(), "ha", 1), c->getChemical(96), c->getChemical(95), c->breathesWater() ? c->breathesAir() ? "breathes air and water" : "breathes water only" : "breathes air only");
			}
		if (auto* t = dynamic_cast<CreatureAgent*>(dropped.get()))
			fmt::print("* Breed Builder: the test creature is {} at {:.0f}, {:.0f}\n", t->getCreature()->isAlive() ? "alive" : "dead", dropped->x, dropped->y);
		for (auto& m : world.agents)
			if (m && m->family == 3 && m->genus == 10 && m->species == 13)
				fmt::print("* Breed Builder: the Metamorph Device is {}\n", m->actv == 0 ? "idle again" : "BUSY");
		float cx = 0, cy = 0;
		if (dropped && !devenv("OPENC2E_TEST_KILL") && Experiments::cabinetMiddle(cx, cy)) {
			dropped->moveTo(cx - dropped->getWidth() / 2.0f, cy - dropped->getHeight() / 2.0f);
			bool answered = Experiments::handDropped(dropped.get(), world.hand());
			fmt::print("* Breed Builder: the cryo cabinet {}\n", Experiments::podCreature() ? "TOOK THEM IN" : answered ? "refused" : "did not answer");
		}
		if (const char* k = devenv("OPENC2E_TEST_KILL"); k && dropped) {
			std::string what;
			bool up = Lightning::raise(dropped.lock(), &what);
			fmt::print("* Breed Builder: raised {} ({}), {}\n", up, what, TestCreatures::is(dropped.get()) ? "still a test creature" : "NOW A REAL ONE");
		}
		if (removeAfter) { // ("remove")
			const size_t before = TestCreaturesHere().size();
			std::string again;
			const bool second = TestInGame(again);
			RemoveFromGame(s_message);
			fmt::print("* Breed Builder: {} test creature, a second {} ({}); {} {} left\n", before, second ? "WORKED" : "refused", again, s_message, TestCreaturesHere().size());
		}
	}
	if (testAt && world.tickcount > testAt) {
		testAt = 0;
		bool ok = TestInGame(s_message);
		fmt::print("* Breed Builder: {}\n", s_message);
		for (auto& g : s_testGenomes)
			fmt::print("* Breed Builder: genome \"{}\"\n", g.label);
		dropAt = ok ? world.tickcount + 40 : 0;
		if (ok && !stay)
			s_open = false;
	}
	if (dropAt && world.tickcount > dropAt) {
		dropAt = 0;
		if (AgentRef held = world.hand()->carrying) {
			world.hand()->dropCarried(held);
			dropped = held;
			tellAt = world.tickcount + 200;
			engine.camera->trackAgent(held, 50, 50, flexible, none); // (for pictures)
			// each way their genes could be passed on, none of which may work
			auto* test = dynamic_cast<CreatureAgent*>(held.get());
			std::string mon = world.history->findMoniker(test->getCreature()->getGenome());
			for (auto& other : world.agents) {
				auto* ca = other ? dynamic_cast<CreatureAgent*>(other.get()) : nullptr;
				if (!ca || ca == test || !ca->getCreature()->isAlive() || ca->getCreature()->getStage() < adult ||
					ca->getCreature()->isFemale() == test->getCreature()->isFemale())
					continue;
				bool conceived = tryConceive(test, ca);
				std::string why;
				bool testIsMum = test->getCreature()->isFemale();
				bool given = inseminate(testIsMum ? test : ca, {(testIsMum ? ca : test)->getCreature()->getGenome(), testIsMum ? "" : mon, "test"}, why);
				fmt::print("* Breed Builder: mating {}, insemination {} ({})\n", conceived ? "WORKED" : "refused", given ? "WORKED" : "refused", why);
				break;
			}
			if (!devenv("OPENC2E_TEST_KILL"))
				Experiments::unlock("test");
			fmt::print("* Breed Builder: lone egg {}\n", layLoneEgg(test) ? "WORKED" : "refused");
			std::string error;
			bool exported = WorldSave::ExportCreature(held.lock(), engine.currentworlddir / "test.zex", error);
			fmt::print("* Breed Builder: export {} ({})\n", exported ? "WORKED" : "refused", error);
			// the machines that make genes: not taken in, by either way in, and
			// the machines work on (looked at again at tellAt)
			for (auto& m : world.agents) {
				if (!m || m->family != 3 || m->genus != 10 || (m->species != 5 && m->species != 6 && m->species != 13))
					continue;
				float x = held->x, y = held->y;
				held->moveTo(m->x + m->getWidth() / 2.0f - held->getWidth() / 2.0f, m->y + m->getHeight() / 2.0f - held->getHeight() / 2.0f);
				m->addCarried(held);
				fmt::print("* Breed Builder: machine 3 10 {} {}\n", m->species, held->invehicle ? "TOOK THEM IN" : "refused");
				if (m->species != 13)
					held->moveTo(x, y);
				else // (left standing in the cabin, and the hand sets it going)
					m->queueScript(1, AgentRef(world.hand()));
			}
		}
	}
	if (!tested) {
		tested = true;
		TestCreatures::clearPictures(); // (left by a game that did not end properly)
		if (const char* t = devenv("OPENC2E_TEST_BREED_BUILDER")) {
			std::stringstream ss(t);
			std::string name, part, age, view, steps;
			std::getline(ss, name, ';');
			std::getline(ss, part, ';');
			std::getline(ss, age, ';');
			std::getline(ss, view, ';');
			std::getline(ss, steps, ';');
			if (!name.empty())
				NewProject(name, 0);
			s_previewFemale = steps.find("female") != std::string::npos || (steps.find("test") != std::string::npos && steps.find("testm") == std::string::npos);
			if (steps.find("guess") != std::string::npos) {
				for (int i = 0; i < 14; i++)
					for (auto* ages : {&s_proj.parts[i].ages, &s_proj.hers[i].ages})
						for (auto& [a, vs] : *ages)
							for (auto& [k, v] : vs) {
								bool unset = false;
								v.joints.resize(JointCount(i));
								for (auto& j : v.joints)
									unset |= !j.set();
								if (unset)
									v.joints = GuessJoints(i, ViewPic(v), k);
							}
				Changed();
			}
			// "joints": print the joint check; "nudge": and move each one in
			if (const bool nudge = steps.find("nudge") != std::string::npos; nudge || steps.find("joints") != std::string::npos) {
				std::vector<Gap> gaps;
				for (int round = 0; round < (nudge ? 4 : 1); round++) {
					while (JointCheck(gaps) < 1)
						;
					for (auto& g : gaps)
						fmt::print("* Breed Builder: {} px gap at {} ({}, {} {}): joint {} of {}\n", g.px, PARTS[g.part].name, g.pose, AGES[g.age], g.female ? "female" : "male", g.fixJoint, PARTS[g.fixPart].name);
					fmt::print("* Breed Builder: {} loose joints\n", gaps.size());
					if (nudge && !gaps.empty())
						NudgeJoint(gaps[0]);
				}
			}
			bodies = steps.find("bodies") != std::string::npos;
			layWhenReady = steps.find("lay") != std::string::npos;
			s_showTestPopup = steps.find("popup") != std::string::npos;
			if (steps.find("baby") != std::string::npos)
				s_testAge = 0;
			if (steps.find("test") != std::string::npos) {
				testAt = 20;
				removeAfter = steps.find("remove") != std::string::npos;
				stay = steps.find("stay") != std::string::npos;
			}
			s_inFlight = steps.find("wings") != std::string::npos; // ("wings": the body with its wings open; "wings:2": in that position)
			if (const size_t at = steps.find("wings:"); at != std::string::npos)
				s_wings = std::clamp(std::atoi(steps.c_str() + at + 6) - 1, 0, BreedTraits::WING_POSITIONS - 1);
			s_whole = steps.find("whole") != std::string::npos;
			s_spriteSheet = steps.find("sprites") != std::string::npos;
			const size_t lesson = steps.find("lesson:"); // ("lesson:3": the tutorial, open there; "lesson:3/2": at that step; "all": all of it)
			if (const size_t at = steps.find("move:"); at != std::string::npos) {
				std::stringstream names(steps.substr(at + 5, steps.find(',', at) == std::string::npos ? std::string::npos : steps.find(',', at) - at - 5));
				s_animations.clear();
				for (std::string name; std::getline(names, name, '+');)
					s_animations.push_back(name);
			}
			if (const size_t at = steps.find("tab:"); at != std::string::npos)
				s_goTab = steps.substr(at + 4, steps.find(',', at) == std::string::npos ? std::string::npos : steps.find(',', at) - at - 4);
			if (const size_t at = s_goTab.find('/'); at != std::string::npos) // ("tab:Genome/Every gene")
				s_goPage = s_goTab.substr(at + 1), s_goTab.resize(at);
			// "take:i": every part from the game's breed in that slot
			if (const size_t at = steps.find("take:"); at != std::string::npos) {
				const int slot = breedSlotFromName(steps.substr(at + 5, steps.find(',', at) == std::string::npos ? std::string::npos : steps.find(',', at) - at - 5));
				for (int i = 0; i < 14; i++)
					SetFromBoth(i, slot);
				Changed();
			}
			// "wear:cdfg=1/a": those parts from that one (1/a: a grendel's); more of them after a +
			if (const size_t at = steps.find("wear:"); at != std::string::npos) {
				std::stringstream all(steps.substr(at + 5, steps.find(',', at) == std::string::npos ? std::string::npos : steps.find(',', at) - at - 5));
				for (std::string one; std::getline(all, one, '+');)
					if (const size_t is = one.find('='); is != std::string::npos)
						for (char letter : one.substr(0, is))
							if (const int i = PartIndex(letter); i >= 0)
								SetFromBoth(i, SlotFrom(one.substr(is + 1)) < 0 ? LEFT_OUT : FromOf(KindOf(SlotFrom(one.substr(is + 1)), s_proj.species), SlotFrom(one.substr(is + 1)) % OTHER_KIND, s_proj.species));
				Changed();
			}
			// (a file of lines as in a project's own, "pattern=0,b,3,108,74,160,75,40", over what it has)
			if (const char* lines = devenv("OPENC2E_TEST_BREED_LINES")) {
				std::ifstream in(lines);
				Project p;
				if (Deserialize(Serialize(s_proj) + std::string(std::istreambuf_iterator<char>(in), {}), p))
					s_proj = std::move(p), Changed();
			}
			if (steps.find("install") != std::string::npos) {
				Install(s_message);
				fmt::print("* Breed Builder: {} ({})\n", s_message, GenomeFileName(s_proj.slot));
			}
			// (the drawing sheet written, and one brought in)
			if (const char* sheet = devenv("OPENC2E_TEST_SHEET_OUT"))
				for (int view : SHEET_VIEWS) // (with -8 and -9 after the name for the front and back)
					fmt::print("* Breed Builder: sheet {}\n", SaveSheet(view ? fmt::format("{}-{}.png", std::string(sheet).substr(0, std::string(sheet).rfind('.')), view) : sheet, view) ? "saved" : "FAILED");
			// ("0,h;/tmp/a.png": that breed's pictures on them, likewise)
			if (const char* sheet = devenv("OPENC2E_TEST_SHEET_FILLED")) {
				char slot[8] = {}, to[512] = {};
				int species = 0;
				if (sscanf(sheet, "%d,%7[a-z];%511s", &species, slot, to) == 3)
					for (int view : SHEET_VIEWS)
						fmt::print("* Breed Builder: filled sheet {}\n", SaveSheet(view ? fmt::format("{}-{}.png", std::string(to).substr(0, std::string(to).rfind('.')), view) : to, SheetMark{species, breedSlotFromName(slot), view, false}) ? "saved" : "FAILED");
			}
			if (const char* sheet = devenv("OPENC2E_TEST_SHEET_IN")) {
				std::stringstream files(sheet); // ("side.png;front.png")
				for (std::string file; std::getline(files, file, ';');) {
					int view = 0;
					TakeSheet(LoadPic(file), view, s_message);
					fmt::print("* Breed Builder: {} ({})\n", s_message, view);
				}
			}
			// ("/tmp/a.png": their sprite sheets, all seven ages, with labels at 4x; the adults' at 1x, without; and those Save Every Age... saves)
			if (const char* sheet = devenv("OPENC2E_TEST_SPRITE_SHEET")) {
				const std::string stem = std::string(sheet).substr(0, std::string(sheet).rfind('.'));
				for (int a = 0; a < 7; a++)
					fmt::print("* Breed Builder: sprite sheet {}\n", SaveSpriteSheet(fmt::format("{}-{}.png", stem, a), a, a % 2, 4, true) ? "saved" : "FAILED");
				fmt::print("* Breed Builder: sprite sheet {}\n", SaveSpriteSheet(stem + "-plain.png", 4, false, 1, false) ? "saved" : "FAILED");
				SaveSpriteSheets(stem + "-every.png", false, 4, true, s_message);
				fmt::print("* Breed Builder: {}\n", s_message);
			}
			// (what those sheets make of a project with nothing in it: "/tmp/a.png", and its own saved after)
			if (const char* sheet = devenv("OPENC2E_TEST_SPRITES_BACK")) {
				std::vector<std::string> files; // ("a.png;b.png")
				std::stringstream names(sheet);
				for (std::string file; std::getline(names, file, ';');)
					files.push_back(file);
				TakeSpriteSheets({files.begin(), files.end()}, s_message);
				fmt::print("* Breed Builder: {}\n", s_message);
				fmt::print("* Breed Builder: sprite sheet {}\n", SaveSpriteSheet(files.back() + "-again.png", s_age, s_previewFemale, 4, true) ? "saved" : "FAILED");
			}
			s_drawView = steps.find("front") != std::string::npos ? 8 : steps.find("away") != std::string::npos ? 9 : 0; // (the sheet at Look)
			if (steps.find("film") != std::string::npos)
				PrintWalks(), PrintHops();
			if (steps.find("dials") != std::string::npos)
				PrintDials();
			if (steps.find("checklist") != std::string::npos)
				OpenChecklist();
			if (steps.find("exportwindow") != std::string::npos)
				OpenExport();
			if (const char* zip = devenv("OPENC2E_TEST_IMPORT_BREED")) {
				std::string message;
				const bool ok = ImportBreedPackQuietly(zip, "", false, message, "");
				fmt::print("* Breed Builder: import {} ({})\n", ok ? "worked" : "FAILED", message);
			}
			if (const char* zip = devenv("OPENC2E_TEST_EXPORT")) {
				const bool ok = ExportZip(zip, s_message);
				fmt::print("* Breed Builder: export {} ({})\n", ok ? "worked" : "FAILED", s_message);
			}
			if (!part.empty() && PartIndex(part[0]) >= 0)
				s_part = PartIndex(part[0]);
			if (!age.empty())
				s_age = std::clamp(std::atoi(age.c_str()), 0, 6);
			if (!view.empty()) {
				int f = std::clamp(std::atoi(view.c_str()), 0, s_part == 1 ? 119 : 9);
				s_key = f % 10, s_shut = (f / 10) % 2, s_face = f / 20;
			}
			// "wizard:3": that step (0 the opening screen); else Advanced
			if (const size_t at = steps.find("wizard:"); at != std::string::npos)
				OpenWizard(std::atoi(steps.c_str() + at + 7), steps.find("fresh") != std::string::npos);
			else
				OpenAdvanced(s_goTab);
			if (lesson != std::string::npos) {
				int which = 1, step = 1;
				std::sscanf(steps.c_str() + lesson + 7, "%d/%d", &which, &step);
				OpenTutorial(which - 1, step - 1, steps.find("all", lesson) != std::string::npos);
			}
			s_open = true;
		}
	}
	if (!s_open)
		return;
	PutExample();
	const ImVec2 disp = ImGui::GetIO().DisplaySize;
	// (its name was ###breedbuilder until 2026-12-25: a new one, so that the
	// smallest size it could be left at isn't remembered: WindowFit.h)
	FitInGame("###breedbuilderkit", ImVec2(1460, devenv("OPENC2E_TEST_BREED_BUILDER") ? 9999.f : 900.f), ImVec2(10, 50)); // (tests: as tall as the game's window, to see what is scrolled to)
	if (disp.x >= 1 && disp.y >= 1) // (else minimized)
		ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(620.f, disp.x - 20), std::min(400.f, disp.y - 60)), ImVec2(FLT_MAX, FLT_MAX)); // (everything fits down to this)
	std::string title = WizardShown() ? WizardTitle() + "###breedbuilderkit" : s_haveProject ? fmt::format("Breed Builder   -   {} (project)###breedbuilderkit", s_proj.name) : std::string("Breed Builder###breedbuilderkit");
	if (!ImGuiUtils::BeginWindow(title.c_str(), &s_open)) {
		if (s_open)
			ImGuiUtils::EndWindow();
		return;
	}
	ImGui::PushTextWrapPos(0); // (all the kit's text wraps: see BeginPanel)
	UndoKeys();
	// (the tutorial below the work; in the seven steps, over what is at the
	// foot: BreedBuilderWizard.cpp)
	const ImVec2 room = ImGui::GetContentRegionAvail();
	const float lesson = PageNow() > 0 && s_haveProject ? 0 : TutorialHeight(room);
	if (lesson > 0)
		BeginPanel("work", ImVec2(0, room.y - lesson - ImGui::GetStyle().ItemSpacing.y));
	const Shown shown = Contents();
	if (lesson > 0) {
		ImGui::EndChild();
		TutorialStrip(room);
	}
	TutorialEnd();
	ImGuiUtils::EndWindow();
	if (shown == WORK)
		ChecklistWindow();
	if (shown != NOTHING_OPEN)
		ExportWindow();
}

} // namespace Openc2eImgui
