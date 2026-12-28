// The Breed Builder's drawing sheet (owner, 2026-12-24): one picture with a
// place for each of the 14 parts, seen from the side, to be drawn on in any
// paint program and brought back; and two more for those who want them, from
// the front and from the back (owner, 2026-12-28). Each place has a grey shape for the size
// (the player's own game's, of the breed chosen) and dots for the joints, so
// that a drawing over them needs no joints placed.

#include "BreedBuilderInternal.h"
#include "Breeds.h"
#include "PixelText.h"
#include "creatures/BreedSlots.h"
#include "fileformats/pngImage.h"

#include <cmath>
#include <ctime>
#include <tuple>
#include <utility>
#include <fmt/format.h>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

namespace {

using Colour = std::array<uint8_t, 3>;
const Colour PAPER{240, 240, 243}, PLACE{214, 216, 222}, SHAPE{150, 154, 164}, INK{58, 60, 70}, DOT_OWN{236, 172, 28}, DOT_NEXT{54, 126, 230};
const int CELL_W = 380, CELL_H = 330, GAP = 6, TOP = 84, LABEL = 30;
const int SHEET_W = CELL_W * 5 + GAP * 6, SHEET_H = TOP + (CELL_H + GAP) * 3;
const float DOT = 6;

void Put(Pic& p, int x, int y, const Colour& c) {
	if (x >= 0 && y >= 0 && x < p.w && y < p.h) {
		uint8_t* at = p.at(x, y);
		at[0] = c[0], at[1] = c[1], at[2] = c[2], at[3] = 255;
	}
}

void Fill(Pic& p, int x0, int y0, int w, int h, const Colour& c) {
	for (int y = y0; y < y0 + h; y++)
		for (int x = x0; x < x0 + w; x++)
			Put(p, x, y, c);
}

void Write(Pic& p, int x, int y, const std::string& text, int zoom, const Colour& c) {
	int ascent = 11, descent = 2;
	PixelText::fontLine("fusion-12.zpf", ascent, descent);
	for (char32_t letter : PixelText::decode(text)) {
		PixelText::Glyph g;
		if (!PixelText::fontGlyph("fusion-12.zpf", letter, g))
			continue;
		for (int gy = 0; gy < g.height && g.bits; gy++)
			for (int gx = 0; gx < g.width; gx++)
				if (g.bits[gy * ((g.width + 7) / 8) + gx / 8] & (0x80 >> (gx % 8)))
					Fill(p, x + (g.xoff + gx) * zoom, y + (ascent + g.top + gy) * zoom, zoom, zoom, c);
		x += g.advance * zoom;
	}
}

void Dot(Pic& p, Pt at, const Colour& c) {
	for (int y = (int)(at.y - DOT - 2); y <= at.y + DOT + 2; y++)
		for (int x = (int)(at.x - DOT - 2); x <= at.x + DOT + 2; x++) {
			const float d = std::hypot(x - at.x, y - at.y);
			if (d <= DOT + 1.2f)
				Put(p, x, y, d <= DOT ? c : INK);
		}
}

bool Alike(const uint8_t* a, const uint8_t* b, int within) {
	return std::abs(a[0] - b[0]) <= within && std::abs(a[1] - b[1]) <= within && std::abs(a[2] - b[2]) <= within;
}

} // namespace

int s_drawView = 0;

// (facing right, the near side is their right: on your left once they face
// you, and on your right when they face away)
std::string SheetPartName(int part, int view) {
	std::string name = PARTS[part].name;
	const size_t comma = name.find(", ");
	if (!view || comma == std::string::npos)
		return name;
	const bool nearer = name.substr(comma + 2) == "near";
	return name.substr(0, comma) + (nearer == (view == 8) ? ", your left" : ", your right");
}

// (a sheet from the side must stay as it is, to the pixel: those saved before
// are known by it when they are brought in)
Sheet LayOutSheet(const std::array<SheetShape, 14>& shapes, const std::string& title, int view, int most, bool filled) {
	Sheet s;
	s.pic = NewPic(SHEET_W, SHEET_H);
	Fill(s.pic, 0, 0, SHEET_W, SHEET_H, PAPER);
	Write(s.pic, 14, 10, title, 2, INK);
	Write(s.pic, 14, 46, filled ? std::string("Paint over them where they are, or trace them on a layer above this one and save both. Each part turns where it did: keep it in its place.") : fmt::format("Draw over the grey, facing {}, dots and all. The dots are where parts join: gold the one before, blue the next. {}", view == 8 ? "you" : view == 9 ? "away" : "right", view ? "Any part can be left as it is." : "A part left as it is stays undrawn."), 2, INK);
	int widest = 1, highest = 1;
	for (auto& q : shapes)
		widest = std::max(widest, q.pic.w), highest = std::max(highest, q.pic.h);
	s.zoom = std::clamp(std::min((CELL_W - 40) / widest, (CELL_H - LABEL - 30) / highest), 1, most > 0 ? most : 8);
	for (int i = 0; i < 15; i++) {
		const int x = GAP + (i % 5) * (CELL_W + GAP), y = TOP + (i / 5) * (CELL_H + GAP);
		if (i == 14) {
			int line = y + 14;
			using Lines = std::array<const char*, 9>;
			for (const char* t : filled ? Lines{"One face is enough:", "neutral, eyes open.", "", "A place left empty is", view ? "not drawn from here." : "a part not drawn.", "", "Keep the size and", "the shape of this", "whole picture."} : view ? Lines{"One face is enough:", "neutral, eyes open.", "", "A part left as it is", "shows its side view.", "", "Keep the size and", "the shape of this", "whole picture."} : Lines{"One face is enough:", "neutral, eyes open.", "", "Leave both tail", "places for no tail.", "", "Keep the size and", "the shape of this", "whole picture."})
				Write(s.pic, x + 20, line, t, 2, INK), line += 30;
			break;
		}
		const int part = CELLS[i];
		s.cells[part] = {x, y, CELL_W, CELL_H};
		Fill(s.pic, x, y, CELL_W, CELL_H, PLACE);
		Write(s.pic, x + 10, y + 3, SheetPartName(part, view), 2, INK);
		const SheetShape& q = shapes[part];
		const int joints = JointCount(part);
		std::vector<Pt>& dots = s.dots[part];
		if (q.pic.empty() || (int)q.joints.size() < joints || q.pic.w < 6) {
			// (none to go by: somewhere to draw one all the same)
			dots.assign(joints, Pt());
			for (int j = 0; j < joints; j++)
				dots[j] = {x + CELL_W * 0.68f - j * 20.0f * s.zoom, y + CELL_H * 0.5f};
		} else {
			const int ox = x + (CELL_W - q.pic.w * s.zoom) / 2, oy = y + LABEL + (CELL_H - LABEL - q.pic.h * s.zoom) / 2;
			for (int py = 0; py < q.pic.h; py++)
				for (int px = 0; px < q.pic.w; px++)
					if (q.pic.at(px, py)[3] >= 128)
						Fill(s.pic, ox + px * s.zoom, oy + py * s.zoom, s.zoom, s.zoom, SHAPE);
			for (int j = 0; j < joints; j++)
				dots.push_back({ox + (q.joints[j].x + 0.5f) * s.zoom, oy + (q.joints[j].y + 0.5f) * s.zoom});
		}
		for (int j = joints - 1; j >= 0; j--)
			if (part != 1 || j == 0) // (a head's chin only follows the neck)
				if (part != 13 || j == 0)
					Dot(s.pic, dots[j], j == 0 && part != 0 ? DOT_OWN : DOT_NEXT);
	}
	return s;
}

// ---- whose pictures are on it ----

namespace {
// squares in the top right corner, dark for 1: eight that are always the same,
// the species (2 bits), the view (2), the sex (1), the slot (19), a sum (6)
const int MARKS = 38, MARK = 8, MARK_X = SHEET_W - GAP - MARKS * MARK, MARK_Y = 12;
const uint64_t MARK_IS = 0xb2;

uint64_t MarkSum(uint64_t v) {
	uint64_t sum = 0x2d;
	for (; v; v >>= 6)
		sum = (sum * 5 + (v & 63)) & 63;
	return sum;
}
} // namespace

void WriteMark(Pic& p, const SheetMark& m) {
	const uint64_t what = (uint64_t)(m.species & 3) | (uint64_t)(m.view ? m.view - 7 : 0) << 2 | (uint64_t)m.female << 4 | (uint64_t)(m.slot & 0x7ffff) << 5;
	const uint64_t all = MARK_IS | what << 8 | MarkSum(what) << 32;
	Fill(p, MARK_X - MARK, MARK_Y - 4, MARKS * MARK + MARK, MARK * 2 + 8, PAPER);
	for (int i = 0; i < MARKS; i++)
		if (all >> i & 1)
			Fill(p, MARK_X + i * MARK, MARK_Y, MARK, MARK * 2, INK);
}

bool ReadMark(const Pic& p, SheetMark& m) {
	if (p.w != SHEET_W || p.h != SHEET_H)
		return false;
	uint64_t all = 0;
	for (int i = 0; i < MARKS; i++) {
		const uint8_t* c = p.at(MARK_X + i * MARK + MARK / 2, MARK_Y + MARK);
		if (c[3] < 128)
			return false;
		all |= (uint64_t)(c[0] + c[1] + c[2] < 3 * 150) << i;
	}
	const uint64_t what = all >> 8 & 0xffffff;
	if ((all & 0xff) != MARK_IS || all >> 32 != MarkSum(what) || (what >> 2 & 3) == 3)
		return false;
	m.species = what & 3, m.view = (what >> 2 & 3) ? (int)(what >> 2 & 3) + 7 : 0, m.female = what >> 4 & 1, m.slot = (int)(what >> 5);
	return true;
}

Pic FillSheet(Sheet& s, const std::array<SheetShape, 14>& shapes) {
	// (the grey, and the dots on it, are gone from under the pictures: the
	// joints are known by the place)
	std::vector<std::tuple<int, int, const uint8_t*>> all;
	for (int part = 0; part < 14; part++) {
		const SheetShape& q = shapes[part];
		if (q.pic.empty() || q.pic.w < 6 || (int)q.joints.size() < JointCount(part) || s.dots[part].empty())
			continue;
		const int ox = (int)std::lround(s.dots[part][0].x - (q.joints[0].x + 0.5f) * s.zoom), oy = (int)std::lround(s.dots[part][0].y - (q.joints[0].y + 0.5f) * s.zoom);
		for (int y = 0; y < q.pic.h; y++)
			for (int x = 0; x < q.pic.w; x++)
				if (const uint8_t* c = q.pic.at(x, y); c[3] >= 128)
					all.push_back({ox + x * s.zoom, oy + y * s.zoom, c});
	}
	for (auto& [x, y, c] : all)
		Fill(s.pic, x, y, s.zoom, s.zoom, PLACE);
	Pic out = s.pic;
	for (auto& [x, y, c] : all)
		Fill(out, x, y, s.zoom, s.zoom, {c[0], c[1], c[2]});
	return out;
}

float SheetLikeness(const Pic& drawn, const Sheet& s) {
	if (drawn.w != s.pic.w || drawn.h != s.pic.h)
		return 0;
	size_t same = 0, seen = 0;
	for (size_t i = 0; i + 3 < drawn.px.size(); i += 4)
		if (drawn.px[i + 3] >= 32)
			seen++, same += Alike(&drawn.px[i], &s.pic.px[i], 12);
	return seen ? (float)same / seen : 0;
}

std::array<SheetShape, 14> CutSheet(const Pic& drawn, const Sheet& s, bool resized, const Pic* filled) {
	std::array<SheetShape, 14> out;
	if (drawn.w != s.pic.w || drawn.h != s.pic.h)
		return out;
	for (int part = 0; part < 14; part++) {
		const auto [x0, y0, w, h] = s.cells[part];
		const size_t n = size_t(w) * h;
		// 0 as the sheet was, 1 drawn on
		std::vector<uint8_t> drew(n, 0);
		std::vector<uint8_t> kept(filled ? n : 0, 0); // (the picture that was there, as it was)
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const uint8_t* now = drawn.at(x0 + x, y0 + y);
				if (now[3] < 32)
					continue; // (a layer of its own, the sheet hidden)
				// (the grey or a dot rubbed out with the paper's own colour is bare too)
				bool same = Alike(now, s.pic.at(x0 + x, y0 + y), 12) || Alike(now, PLACE.data(), 2);
				if (!same && resized) {
					// (edges are blurred: anything between what is close by)
					Colour lo{255, 255, 255}, hi{0, 0, 0};
					for (int dy = -2; dy <= 2; dy++)
						for (int dx = -2; dx <= 2; dx++) {
							const uint8_t* q = s.pic.at(x0 + std::clamp(x + dx, 0, w - 1), y0 + std::clamp(y + dy, 0, h - 1));
							for (int c = 0; c < 3; c++)
								lo[c] = std::min(lo[c], q[c]), hi[c] = std::max(hi[c], q[c]);
						}
					same = true;
					for (int c = 0; c < 3; c++)
						same &= now[c] + 12 >= lo[c] && now[c] <= hi[c] + 12;
				}
				if (filled && !Alike(filled->at(x0 + x, y0 + y), s.pic.at(x0 + x, y0 + y), 0)) {
					const uint8_t* was = filled->at(x0 + x, y0 + y);
					if (Alike(now, was, resized ? 12 : 2) && !Alike(now, s.pic.at(x0 + x, y0 + y), 0)) // (else painted out)
						same = false, kept[size_t(y) * w + x] = 1;
				}
				drew[size_t(y) * w + x] = !same;
			}
		// specks are not drawings
		std::vector<uint8_t> seen(n, 0);
		std::vector<int> stack, piece;
		size_t total = 0;
		for (size_t i = 0; i < n; i++) {
			if (!drew[i] || seen[i])
				continue;
			piece.clear(), stack = {(int)i}, seen[i] = 1;
			while (!stack.empty()) {
				const int at = stack.back(), ax = at % w, ay = at / w;
				stack.pop_back(), piece.push_back(at);
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++)
						if (const int bx = ax + dx, by = ay + dy, b = by * w + bx; bx >= 0 && by >= 0 && bx < w && by < h && drew[b] && !seen[b])
							seen[b] = 1, stack.push_back(b);
			}
			if (piece.size() < 24)
				for (int at : piece)
					drew[at] = 0;
			else
				total += piece.size();
		}
		if (total < 60)
			continue;
		// what was left as it was and is open to the edge is not theirs; the
		// rest is (a shape only gone round keeps its grey)
		std::vector<uint8_t> outside(n, 0);
		stack.clear();
		auto open = [&](int x, int y) {
			if (const int b = y * w + x; x >= 0 && y >= 0 && x < w && y < h && !drew[b] && !outside[b])
				outside[b] = 1, stack.push_back(b);
		};
		for (int x = 0; x < w; x++)
			open(x, 0), open(x, h - 1);
		for (int y = 0; y < h; y++)
			open(0, y), open(w - 1, y);
		while (!stack.empty()) {
			const int at = stack.back(), ax = at % w, ay = at / w;
			stack.pop_back();
			open(ax + 1, ay), open(ax - 1, ay), open(ax, ay + 1), open(ax, ay - 1);
		}
		// (small bits left bare inside a drawing are not meant to show: of the
		// paper alone, and then of paper, grey, and dots together)
		std::vector<uint8_t> pocket(n, 0);
		for (bool greyToo : {false, true}) {
			std::fill(seen.begin(), seen.end(), 0);
			auto bare = [&](size_t b) { return !outside[b] && !drew[b] && !seen[b] && (greyToo || !Alike(s.pic.at(x0 + int(b % w), y0 + int(b / w)), SHAPE.data(), 2)); };
			for (size_t i = 0; i < n; i++) {
				if (!bare(i))
					continue;
				piece.clear(), stack = {(int)i}, seen[i] = 1;
				while (!stack.empty()) {
					const int at = stack.back(), ax = at % w, ay = at / w;
					stack.pop_back(), piece.push_back(at);
					for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
						if (const int bx = ax + dx, by = ay + dy, b = by * w + bx; bx >= 0 && by >= 0 && bx < w && by < h && bare(b))
							seen[b] = 1, stack.push_back(b);
				}
				if (piece.size() < 400)
					for (int at : piece)
						pocket[at] = 1;
			}
		}
		Pic p = NewPic(w, h);
		std::vector<int> holes; // dots still showing inside a drawing
		int lx = w, ly = h, hx = -1, hy = -1;
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const int at = y * w + x;
				if (outside[at])
					continue;
				const uint8_t *from = drawn.at(x0 + x, y0 + y), *was = s.pic.at(x0 + x, y0 + y);
				uint8_t* to = p.at(x, y);
				std::copy(from, from + 4, to);
				if (from[3] < 32) {
					to[3] = 0;
					continue;
				}
				lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x), hy = std::max(hy, y);
				if (!drew[at] && (pocket[at] || (!Alike(was, SHAPE.data(), 2) && !Alike(was, PLACE.data(), 2))))
					holes.push_back(at), to[3] = 1;
				else if (drew[at] && !(filled && kept[at]) && (x == 0 || y == 0 || x == w - 1 || y == h - 1 || outside[at - 1] || outside[at + 1] || outside[at - w] || outside[at + w])) {
					// (a soft brush's edge has the paper in it)
					const int off = std::max({std::abs(from[0] - was[0]), std::abs(from[1] - was[1]), std::abs(from[2] - was[2])});
					to[3] = (uint8_t)std::min<int>(from[3], off * 255 / 72);
				}
			}
		while (!holes.empty()) { // filled from around them
			std::vector<int> left;
			std::vector<std::pair<int, std::array<int, 3>>> now;
			for (int at : holes) {
				const int ax = at % w, ay = at / w;
				std::array<int, 3> sum{};
				int of = 0;
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++)
						if (ax + dx >= 0 && ay + dy >= 0 && ax + dx < w && ay + dy < h)
							if (const uint8_t* q = p.at(ax + dx, ay + dy); q[3] > 1) {
								for (int c = 0; c < 3; c++)
									sum[c] += q[c];
								of++;
							}
				if (of)
					now.push_back({at, {sum[0] / of, sum[1] / of, sum[2] / of}});
				else
					left.push_back(at);
			}
			if (now.empty())
				break;
			for (auto& [at, c] : now) {
				uint8_t* q = p.at(at % w, at / w);
				q[0] = (uint8_t)c[0], q[1] = (uint8_t)c[1], q[2] = (uint8_t)c[2], q[3] = 255;
			}
			holes.swap(left);
		}
		// cut to size, its joints inside
		SheetShape& got = out[part];
		for (Pt j : s.dots[part]) {
			got.joints.push_back({j.x - x0, j.y - y0});
			lx = std::min(lx, (int)got.joints.back().x), ly = std::min(ly, (int)got.joints.back().y), hx = std::max(hx, (int)got.joints.back().x), hy = std::max(hy, (int)got.joints.back().y);
		}
		lx = std::max(0, lx - 1), ly = std::max(0, ly - 1), hx = std::min(w - 1, hx + 1), hy = std::min(h - 1, hy + 1);
		got.pic = NewPic(hx - lx + 1, hy - ly + 1);
		for (int y = ly; y <= hy; y++)
			std::copy(p.at(lx, y), p.at(lx, y) + size_t(got.pic.w) * 4, got.pic.at(0, y - ly));
		for (Pt& j : got.joints)
			j.x -= lx, j.y -= ly;
	}
	return out;
}

namespace {

std::array<SheetShape, 14> ShapesOf(int species, int slot, int view, bool female = true) {
	std::array<SheetShape, 14> shapes;
	for (int i = 0; i < 14; i++) {
		// (a tail's place has a tail to go by, if any breed of the kind has one)
		const bool tail = i == 6 || i == 13;
		const PartSet& set = PartsOf(species, tail && !HasTail(species, slot) ? DefaultReference(species) : slot, i, 4, female);
		if (const int f = SheetFrame(view); set.ok() && (int)set.frames.size() > f)
			shapes[i] = {set.frames[f], set.joints[f]};
	}
	return shapes;
}

Sheet SheetOf(int species, int slot, int view) {
	const GameBreed* b = FindGameBreed(species, slot);
	const std::string title = fmt::format("Drawing sheet for the Breed Builder: {}, {}'s size", Plural(species), b ? b->name : breedSlotName(slot));
	int zoom = 0;
	if (view)
		zoom = LayOutSheet(ShapesOf(species, slot, 0), title).zoom; // (as large as that, so that nothing is lost in making them match)
	return LayOutSheet(ShapesOf(species, slot, view), title + (view == 8 ? ", from the front" : view == 9 ? ", from the back" : ""), view, zoom);
}

// the same with that breed's pictures on it, and (s) without them
Pic FilledSheet(const SheetMark& m, Sheet& s) {
	const BreedInfo* b = FindBreed(m.species, m.slot);
	const std::string title = fmt::format("Drawing sheet for the Breed Builder: the pictures of {}", b ? BreedLabel(*b) : breedSlotName(m.slot)) + (m.view == 8 ? ", from the front" : m.view == 9 ? ", from the back" : "");
	const int zoom = m.view ? LayOutSheet(ShapesOf(m.species, m.slot, 0, m.female), title).zoom : 0;
	auto shapes = ShapesOf(m.species, m.slot, m.view, m.female);
	s = LayOutSheet(shapes, title, m.view, zoom, true);
	if (!HasTail(m.species, m.slot))
		shapes[6].pic = shapes[13].pic = Pic(); // (another's, to go by)
	WriteMark(s.pic, m);
	return FillSheet(s, shapes);
}

// how many of a drawing's pixels go to one of the sheet's breed's, by the
// side view drawn of that part; 0 if there is no telling
float SideZoom(int part, bool female, const SheetMark& m) {
	const Part pt = PartOf(part, female);
	const PartSet& set = PartsOf(m.species, m.slot, part, 4, m.female);
	float a, drawn, l;
	for (int key : {0, 1, 2, 3, 4})
		if (const View* v = FindView(pt, 4, key); ViewReady(part, v))
			return set.ok() && set.joints.size() > 1 && Direction(part, v->joints, a, drawn) && Direction(part, set.joints[1], a, l) ? drawn / l : 0;
	return 0;
}

} // namespace

bool SideDrawn(int part, bool female) {
	const Part pt = PartOf(part, female);
	for (int key : {0, 1, 2, 3, 4})
		if ((pt.drawEach || key == 0 || key == 4) && ViewReady(part, FindView(pt, 4, key)))
			return pt.from == NOT_TAKEN;
	return false;
}

Pic MakeSheet(int species, int slot, int view) {
	return SheetOf(species, slot, view).pic;
}

bool SaveSheet(const fs::path& to, int view) {
	try {
		WritePngFile(ToImage(MakeSheet(s_proj.species, s_proj.refSlot, view)), to.string());
		return true;
	} catch (const std::exception&) {
		return false;
	}
}

bool SaveSheet(const fs::path& to, const SheetMark& whose) {
	try {
		Sheet blank;
		WritePngFile(ToImage(FilledSheet(whose, blank)), to.string());
		return true;
	} catch (const std::exception&) {
		return false;
	}
}

int TakeSheet(const Pic& given, int& view, std::string& msg) {
	if (given.empty()) {
		msg = "Couldn't read that as a picture (PNG or BMP).";
		return 0;
	}
	Pic sheet = given;
	const bool resized = sheet.w != SHEET_W || sheet.h != SHEET_H;
	if (resized) {
		const float k = (float)SHEET_W / sheet.w;
		if (std::fabs(sheet.h * k - SHEET_H) > SHEET_H * 0.02f) {
			msg = "That picture is not the shape of the drawing sheet: draw on the sheet itself, and save the whole of it.";
			return 0;
		}
		sheet = ScalePic(sheet, k);
		Pic exact = NewPic(SHEET_W, SHEET_H);
		for (int y = 0; y < std::min(sheet.h, SHEET_H); y++)
			std::copy(sheet.at(0, y), sheet.at(0, y) + size_t(std::min(sheet.w, SHEET_W)) * 4, exact.at(0, y));
		sheet = std::move(exact);
	}
	// the breed it was made to the size of, and which way it faces: the sheet
	// that is most like it (with nothing of any left to see, what was said)
	int guide = s_proj.refSlot;
	const int said = view;
	// (or it says itself: one saved with a breed's pictures on it)
	SheetMark mark;
	const bool marked = ReadMark(sheet, mark);
	if (marked && !FindBreed(mark.species, mark.slot)) {
		msg = "That sheet was made from the pictures of a breed this copy of the game doesn't have. Install the breed first, so that the Builder knows where its parts join.";
		return 0;
	}
	Pic filled;
	Sheet best;
	if (marked)
		filled = FilledSheet(mark, best), view = mark.view;
	else
		best = SheetOf(s_proj.species, guide, view);
	float like = marked ? 1 : SheetLikeness(sheet, best);
	auto closer = [&](int slot, int facing) {
		if (slot == s_proj.refSlot && facing == said)
			return;
		Sheet other = SheetOf(s_proj.species, slot, facing);
		if (const float l = SheetLikeness(sheet, other); l > like && l >= 0.25f)
			like = l, guide = slot, view = facing, best = std::move(other);
	};
	for (int facing : SHEET_VIEWS) {
		if (marked)
			break;
		closer(s_proj.refSlot, facing);
		for (auto& b : GameBreeds(s_proj.species))
			if (b.slot != s_proj.refSlot)
				closer(b.slot, facing);
	}
	size_t clear = 0;
	for (size_t i = 3; i < sheet.px.size(); i += 4)
		clear += sheet.px[i] < 32;
	if (like < 0.25f && clear * 4 < sheet.px.size() / 4) {
		msg = "That does not look like the drawing sheet: draw on the sheet itself, and save the whole of it.";
		return 0;
	}
	auto parts = CutSheet(sheet, best, resized, marked ? &filled : nullptr);
	int found = 0;
	for (auto& p : parts)
		found += !p.pic.empty();
	if (!found) {
		msg = "Nothing is drawn on that sheet yet.";
		return 0;
	}
	const bool female = s_previewFemale; // (the toggle's: the females' own, or everyone's)
	const char* const which = view == 8 ? "front" : "back";
	std::string aside; // (nothing from the side for them to go by)
	int beside = 0;
	if (view)
		for (int i = 0; i < 14; i++)
			if (!parts[i].pic.empty() && !SideDrawn(i, female))
				aside += (aside.empty() ? "" : ", ") + SheetPartName(i, view), beside++, parts[i].pic = Pic();
	if (view && beside == found) {
		msg = fmt::format("That is a sheet from the {}. Bring in the same parts from the side first: the {} is made to match.", which, which);
		return 0;
	}
	if (!marked)
		mark = {s_proj.species, guide, view, true};
	// (how many are the breed's own still, never drawn on)
	int theirs = 0;
	if (marked && !resized)
		for (int i = 0; i < 14; i++) {
			const auto [x0, y0, w, h] = best.cells[i];
			bool as = !parts[i].pic.empty();
			for (int y = y0; y < y0 + h && as; y++)
				for (int x = x0; x < x0 + w && as; x++)
					as = Alike(sheet.at(x, y), filled.at(x, y), 2);
			theirs += as;
		}
	const std::string still = !theirs ? "" : fmt::format(" {} {} still {}'s own: draw over {} before you share the breed, or ask whoever drew {}.", theirs, theirs == 1 ? "is" : "are", BreedLabel(*FindBreed(mark.species, mark.slot)), theirs == 1 ? "it" : "them", theirs == 1 ? "it" : "them");
	OneChange change;
	if (!view && mark.species == s_proj.species)
		s_proj.refSlot = mark.slot;
	std::error_code ec;
	fs::create_directories(s_dir / "pictures", ec);
	const long long now = (long long)std::time(nullptr);
	for (int i = 0; i < 14; i++) {
		if (parts[i].pic.empty())
			continue;
		// (one scale for all a part's drawings: the side's, if that was drawn at another)
		if (const float zoom = view ? SideZoom(i, female, mark) / best.zoom : 1; zoom > 0 && std::fabs(zoom - 1) > 0.02f) {
			parts[i].pic = ScalePic(parts[i].pic, zoom);
			for (Pt& j : parts[i].joints)
				j = {(j.x + 0.5f) * zoom - 0.5f, (j.y + 0.5f) * zoom - 0.5f};
		}
		std::string name;
		for (int k = 0; name.empty() || fs::exists(s_dir / "pictures" / name, ec); k++)
			name = fmt::format("sheet-{}{}-{}{}.png", PARTS[i].letter, view ? fmt::format("-{}", which) : "", now, k ? fmt::format("-{}", k) : "");
		try {
			WritePngFile(ToImage(parts[i].pic), (s_dir / "pictures" / name).string());
		} catch (const std::exception& e) {
			msg = fmt::format("Couldn't save the pictures: {}", e.what());
			return 0;
		}
		View v;
		v.file = name, v.joints = parts[i].joints;
		OwnView(i, female, 4, view) = v;
		if (!view)
			SetFrom(i, female, NOT_TAKEN);
		// (of another kind: as large as it is there, for there is nothing here to size it by)
		if (!view && mark.species != s_proj.species)
			SetSize(i, female, false, 100.0f / best.zoom);
	}
	if (view) {
		int places = 0;
		for (int i = 0; i < 14; i++)
			places += PartOf(i, female).from != LEFT_OUT;
		msg = fmt::format("From the {}: {} of {} parts found{}.{}", which, found - beside, places, female ? ", for the females" : "", beside ? fmt::format(" Left out, with no side view to match: {}.", aside) : "") + still;
		return found - beside;
	}
	// (neither place of the tail drawn on, and none from before: they have none)
	const bool noTail = !PartOf(6, female).drawn() && !PartOf(13, female).drawn();
	if (noTail)
		SetFrom(6, female, LEFT_OUT), SetFrom(13, female, LEFT_OUT);
	std::string left;
	int missing = 0;
	for (auto& name : MissingParts())
		left += (left.empty() ? "" : ", ") + name, missing++;
	msg = fmt::format("{} of {} parts found{}.{}{}", found, noTail ? 12 : 14, female ? ", for the females" : "", noTail ? " No tail was drawn, so they have none." : "", missing ? " Still to draw: " + left + "." : "") + still;
	return found;
}

} // namespace Openc2eImgui::Builder
