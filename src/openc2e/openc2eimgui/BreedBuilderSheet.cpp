// The Breed Builder's drawing sheet (owner, 2026-12-24): one picture with a
// place for each of the 14 parts, seen from the side, to be drawn on in any
// paint program and brought back; and two more for those who want them, from
// the front and from the back (owner, 2026-12-28). Each place has a grey shape for the size
// (the player's own game's, of the breed chosen) and dots for the joints, so
// that a drawing over them needs no joints placed.

#include "BreedBuilderInternal.h"
#include "Breeds.h"
#include "ImGuiUtils.h"
#include "PixelText.h"
#include "UiLanguage.h"
#include "creatures/BreedSlots.h"
#include "fileformats/pngImage.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fmt/format.h>
#include <sstream>
#include <tuple>
#include <utility>
#include <zlib.h>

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

// the words on a sheet, in the player's language (or in English, to know
// again a sheet saved while the program was: TakeSheet)
bool s_inEnglish = false;
std::string Said(const std::string& english) {
	return s_inEnglish ? english : UiLanguage::shown(english, "Breed Builder");
}

// (Hebrew, Arabic, and Thai are not in that font)
bool Letter(char32_t letter, PixelText::Glyph& g) {
	if (PixelText::fontGlyph("fusion-12.zpf", letter, g))
		return true;
	if (letter < 0x80 || letter == 0x200B || !PixelText::uiGlyph(letter, g))
		return false;
	if (g.mark) // (it sits over the letter before it, as in the windows: UiFontUpdate)
		g.xoff = -(g.width + 6) / 2 - 1, g.advance = 0;
	return true;
}

std::u32string AsLaid(const std::string& text) {
	const std::u32string letters = PixelText::decode(text);
	return PixelText::lettersRun(text) > 0 ? PixelText::lineOrder(PixelText::joined(letters), true) : letters;
}

int WriteWidth(const std::string& text, int zoom) {
	int w = 0;
	for (char32_t letter : AsLaid(text))
		if (PixelText::Glyph g; Letter(letter, g))
			w += g.advance * zoom;
	return w;
}

void Write(Pic& p, int x, int y, const std::string& text, int zoom, const Colour& c) {
	int ascent = 11, descent = 2;
	PixelText::fontLine("fusion-12.zpf", ascent, descent);
	for (char32_t letter : AsLaid(text)) {
		PixelText::Glyph g;
		if (!Letter(letter, g))
			continue;
		for (int gy = 0; gy < g.height && g.bits; gy++)
			for (int gx = 0; gx < g.width; gx++)
				if (g.bits[gy * ((g.width + 7) / 8) + gx / 8] & (0x80 >> (gx % 8)))
					Fill(p, x + (g.xoff + gx) * zoom, y + (ascent + g.top + gy) * zoom, zoom, zoom, c);
		x += g.advance * zoom;
	}
}

// on the drawing sheet, in letters twice their size; in another language, in
// small ones where there is no room for those
void WriteSaid(Pic& p, int x, int y, const std::string& english, int room) {
	const std::string text = Said(english);
	const bool small = text != english && WriteWidth(text, 2) > room;
	Write(p, x, y + (small ? 7 : 0), text, small ? 1 : 2, INK);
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
	WriteSaid(s.pic, 14, 10, title, SHEET_W - 28 - (filled ? 40 * 8 : 0)); // (the marks: WriteMark)
	WriteSaid(s.pic, 14, 46, filled ? std::string("Paint over them where they are, or trace them on a layer above this one and save both. Each part turns where it did: keep it in its place.") : fmt::format("Draw over the grey, facing {}, dots and all. The dots are where parts join: gold the one before, blue the next. {}", view == 8 ? "you" : view == 9 ? "away" : "right", view ? "Any part can be left as it is." : "A part left as it is stays undrawn."), SHEET_W - 28);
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
				WriteSaid(s.pic, x + 20, line, t, CELL_W - 24), line += 30;
			break;
		}
		const int part = CELLS[i];
		s.cells[part] = {x, y, CELL_W, CELL_H};
		Fill(s.pic, x, y, CELL_W, CELL_H, PLACE);
		WriteSaid(s.pic, x + 10, y + 3, SheetPartName(part, view), CELL_W - 20);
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
	if (int found = 0; TakeSpriteSheetIn(given, msg, found)) // (either kind of sheet will do)
		return found;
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
	// (saved while the program was in English: its words are not a drawing)
	if (UiLanguage::current() != "en") {
		Pic withWords;
		Sheet plain;
		s_inEnglish = true;
		if (marked)
			withWords = FilledSheet(mark, plain);
		else
			plain = SheetOf(s_proj.species, guide, view);
		s_inEnglish = false;
		if (const float l = SheetLikeness(sheet, plain); l > SheetLikeness(sheet, best)) {
			best = std::move(plain), filled = std::move(withWords);
			if (!marked)
				like = l;
		}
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

// ---- the sprite sheet: every picture that matters on one page ----

namespace {
// ("Upper arm, near" in two lines)
std::vector<std::string> InLines(const std::string& english) {
	// (a view: "Back" alone is the button that goes back)
	const std::string name = Said(english == "Back" && UiLanguage::current() != "en" ? "Back view" : english);
	if (english.find(", ") != std::string::npos)
		for (const char* comma : {", ", "\u060C ", "\u3001", "\uFF0C"}) // (the Arabic, Japanese, and Chinese ones)
			if (const size_t at = name.find(comma); at != std::string::npos)
				return {name.substr(0, at), name.substr(at + std::string_view(comma).size())};
	return {name};
}
} // namespace

// ---- ... and what it says of itself ----

namespace {

struct Out {
	std::string s;
	void put(int v, int bytes) {
		for (int i = 0; i < bytes; i++)
			s += (char)(v >> (8 * i) & 255);
	}
};
struct In {
	const std::string& s;
	size_t at = 0;
	bool ok = true;
	int get(int bytes) {
		if (at + bytes > s.size())
			return ok = false, 0;
		uint32_t v = 0;
		for (int i = 0; i < bytes; i++)
			v |= (uint32_t)(uint8_t)s[at++] << (8 * i);
		return bytes == 2 ? (int)(int16_t)v : (int)v; // (two bytes: with a sign)
	}
};

const int HEADER = 12; // bytes: "ZS", the sheet's width and height, how much follows, and its sum
int Edge(int text) { return 14 * text; }
int Square(int text) { return 2 * text; }

std::string PackInfo(const SpriteSheetInfo& info, int w, int h) {
	Out o;
	for (int v : {1, info.zoom, info.species, info.age, (int)info.female, (int)info.wings})
		o.put(v, 1);
	o.put(info.slot, 4);
	o.put((int)info.places.size(), 2);
	for (auto& p : info.places) {
		o.put(p.part, 1), o.put(p.key, 2), o.put(p.guide, 1);
		for (int v : {p.x, p.y, p.w, p.h, p.ox - p.x, p.oy - p.y})
			o.put(v, 2);
		for (int j = 0; j < JointCount(p.part); j++)
			for (float v : {p.joints[j].x, p.joints[j].y})
				o.put((int)std::lround(v * 8), 2);
	}
	uLongf size = compressBound((uLong)o.s.size());
	std::string packed(size, 0);
	if (compress2((Bytef*)packed.data(), &size, (const Bytef*)o.s.data(), (uLong)o.s.size(), 9) != Z_OK)
		return {};
	packed.resize(size);
	Out head;
	head.s = "ZS";
	head.put(w, 2), head.put(h, 2), head.put((int)packed.size(), 2);
	head.put((int)crc32(0, (const Bytef*)packed.data(), (uInt)packed.size()), 4);
	return head.s + packed;
}

bool UnpackInfo(const std::string& packed, int w, int h, SpriteSheetInfo& info) {
	uLongf size = 1 << 18;
	std::string raw(size, 0);
	if (uncompress((Bytef*)raw.data(), &size, (const Bytef*)packed.data(), (uLong)packed.size()) != Z_OK)
		return false;
	raw.resize(size);
	In in{raw};
	if (in.get(1) != 1)
		return false;
	info.zoom = in.get(1), info.species = in.get(1), info.age = in.get(1), info.female = in.get(1), info.wings = in.get(1), info.slot = in.get(4);
	if (!in.ok || info.zoom < 1 || info.zoom > 8 || info.species > 3 || info.age > 6)
		return false;
	info.places.clear();
	for (int n = in.get(2); n > 0 && in.ok; n--) {
		SpritePlace p;
		p.part = in.get(1), p.key = in.get(2), p.guide = in.get(1);
		p.x = in.get(2), p.y = in.get(2), p.w = in.get(2), p.h = in.get(2), p.ox = in.get(2) + p.x, p.oy = in.get(2) + p.y;
		if (p.part < 0 || p.part > 13 || p.key < 0 || p.key >= FLYING + 10 * BreedTraits::WING_POSITIONS || (p.key < FLYING && p.key >= (p.part == 1 ? 120 : 10)) || (p.key >= FLYING && p.part))
			return false;
		if (p.x < 0 || p.y < 0 || p.w < 1 || p.h < 1 || p.x + p.w > w || p.y + p.h > h || p.ox < p.x || p.oy < p.y || p.ox >= p.x + p.w || p.oy >= p.y + p.h)
			return false;
		for (int j = 0; j < JointCount(p.part); j++) {
			const float x = in.get(2) / 8.0f, y = in.get(2) / 8.0f;
			p.joints.push_back({x, y});
		}
		info.places.push_back(std::move(p));
	}
	return in.ok;
}

bool Near(const uint8_t* a, const Colour& c, int within) {
	return Alike(a, c.data(), within);
}

} // namespace

Pic LayOutSprites(const std::string& title, const std::vector<SpriteBlock>& blocks, int zoom, bool labels, SpriteSheetInfo* info) {
	zoom = std::clamp(zoom, 1, 8);
	// (with labels there is room round each to draw it larger)
	const int text = zoom > 2 ? 2 : 1, line = 15 * text, gap = labels ? 6 * text : 2 * zoom, apart = labels ? 16 * text : 4 * zoom, room = labels ? 3 * zoom : 0;
	struct Grid {
		std::vector<int> cols, rows, w, h; // (those with something in them, and their sizes)
		int names = 0, top = 0; // the room for the names, at the left and above
	};
	std::vector<Grid> grids;
	int wide = 0, high = 0;
	for (auto& b : blocks) {
		Grid g;
		const int across = (int)b.across.size(), down = (int)b.down.size();
		auto at = [&](int c, int r) -> const Pic& { return b.pics[size_t(r) * across + c]; };
		for (int c = 0; c < across; c++) {
			int w = 0;
			for (int r = 0; r < down; r++)
				w = std::max(w, at(c, r).w * zoom);
			if (!w)
				continue;
			w += 2 * room;
			if (labels) {
				const auto lines = InLines(b.across[c]);
				for (auto& t : lines)
					w = std::max(w, WriteWidth(t, text));
				g.top = std::max(g.top, (int)lines.size() * line + 2 * text);
			}
			g.cols.push_back(c), g.w.push_back(w);
		}
		for (int r = 0; r < down; r++) {
			int h = 0;
			for (int c = 0; c < across; c++)
				h = std::max(h, at(c, r).h * zoom);
			if (!h)
				continue;
			h += 2 * room;
			if (labels)
				for (auto& t : InLines(b.down[r]))
					g.names = std::max(g.names, WriteWidth(t, text) + gap), h = std::max(h, 2 * line);
			g.rows.push_back(r), g.h.push_back(h);
		}
		int w = g.names - gap, h = g.top - gap;
		for (int v : g.w)
			w += v + gap;
		for (int v : g.h)
			h += v + gap;
		if (!g.cols.empty())
			wide = std::max(wide, w), high += h + apart;
		grids.push_back(std::move(g));
	}
	if (std::all_of(grids.begin(), grids.end(), [](auto& g) { return g.cols.empty(); }))
		return {};
	const int edge = labels ? Edge(text) : 0, square = Square(text);
	std::vector<std::string> notes;
	if (labels) {
		wide = std::max(wide, HEADER * 8 * square);
		// (the words at the top, in as many lines as they need)
		std::string say = Said(title);
		if (info)
			say += Said(". To change them: paint over any picture on grey, in its place, and bring the sheet back in to the Breed Builder.");
		std::string now;
		std::stringstream words(say);
		for (std::string word; words >> word;) {
			const char* blank = " ";
			for (auto& part : ImGuiUtils::BreakableParts(word)) { // (Chinese, Japanese, and Thai have no blanks)
				if (!now.empty() && WriteWidth(now + blank + part, text) > wide)
					notes.push_back(now), now.clear();
				now += (now.empty() ? "" : blank) + part, blank = "";
			}
		}
		notes.push_back(now);
		high += (int)notes.size() * line + apart;
	}
	Pic out = NewPic(wide + 2 * edge, high - apart + 2 * edge);
	if (labels) {
		Fill(out, 0, 0, out.w, out.h, PAPER);
		for (size_t i = 0; i < notes.size(); i++)
			Write(out, edge, edge + (int)i * line, notes[i], text, INK);
	}
	if (info)
		info->zoom = zoom, info->places.clear();
	int y = edge + (labels ? (int)notes.size() * line + apart : 0);
	for (size_t i = 0; i < blocks.size(); i++) {
		const Grid& g = grids[i];
		if (g.cols.empty())
			continue;
		const SpriteBlock& b = blocks[i];
		int x = edge + g.names;
		for (size_t c = 0; c < g.cols.size() && labels; x += g.w[c++] + gap) {
			const auto lines = InLines(b.across[g.cols[c]]);
			for (size_t l = 0; l < lines.size(); l++)
				Write(out, x + (g.w[c] - WriteWidth(lines[l], text)) / 2, y + ((int)l - (int)lines.size()) * line + g.top - 2 * text, lines[l], text, INK);
		}
		y += g.top;
		for (size_t r = 0; r < g.rows.size(); y += g.h[r++] + gap) {
			if (labels) {
				const auto lines = InLines(b.down[g.rows[r]]);
				for (size_t l = 0; l < lines.size(); l++)
					Write(out, edge, y + (g.h[r] - (int)lines.size() * line) / 2 + (int)l * line, lines[l], text, INK);
			}
			x = edge + g.names;
			for (size_t c = 0; c < g.cols.size(); x += g.w[c++] + gap) {
				const size_t which = size_t(g.rows[r]) * b.across.size() + g.cols[c];
				const Pic& p = b.pics[which];
				if (p.empty())
					continue;
				const int ox = x + (g.w[c] - p.w * zoom) / 2, oy = y + (g.h[r] - p.h * zoom) / 2;
				const bool drawn = which < b.places.size() && b.places[which].part >= 0;
				const bool grey = drawn && b.places[which].guide;
				if (labels && drawn)
					Fill(out, x, y, g.w[c], g.h[r], PLACE);
				for (int py = 0; py < p.h; py++)
					for (int px = 0; px < p.w; px++)
						if (const uint8_t* from = p.at(px, py); from[3] >= 128) { // (as the game shows them)
							Colour c = grey ? SHAPE : Colour{from[0], from[1], from[2]};
							if (labels && (Near(from, PLACE, 2) || Near(from, PAPER, 2)))
								c[2] -= 5; // (told from the paper when it comes back, and not by eye)
							Fill(out, ox + px * zoom, oy + py * zoom, zoom, zoom, c);
						}
				if (info && drawn && (int)b.places[which].joints.size() >= JointCount(b.places[which].part)) {
					SpritePlace at = b.places[which];
					at.x = x, at.y = y, at.w = g.w[c], at.h = g.h[r], at.ox = ox, at.oy = oy;
					info->places.push_back(std::move(at));
				}
			}
		}
		y += apart - gap;
	}
	if (!info || !labels)
		return out;
	// the strip: squares, dark for 1, in rows from the foot up
	const int across = wide / square, note = line + 4 * text;
	int rows = 1;
	std::string code;
	int foot = 0;
	do { // (it says how high the sheet is, itself and all)
		rows = std::max<int>(rows, ((int)code.size() * 8 + across - 1) / across);
		foot = note + rows * square;
		code = PackInfo(*info, out.w, out.h + foot);
	} while (((int)code.size() * 8 + across - 1) / across > rows);
	Pic page = std::move(out);
	page.h += foot;
	page.px.resize(size_t(page.w) * page.h * 4);
	Fill(page, 0, page.h - foot, page.w, foot, PAPER);
	Write(page, edge, page.h - edge - rows * square - note + 2 * text, Said("Leave these squares as they are: they tell the Builder where the parts join."), text, INK);
	for (size_t i = 0; i < code.size() * 8; i++)
		if ((uint8_t)code[i / 8] >> (i % 8) & 1)
			Fill(page, edge + int(i % across) * square, page.h - edge - (int(i / across) + 1) * square, square, square, INK);
	return page;
}

bool ReadSpriteStrip(const Pic& given, SpriteSheetInfo& info, Pic& page, bool& resized) {
	if (given.empty())
		return false;
	auto read = [&](int wide, int text, size_t from, size_t count, std::string& to) {
		// (as it would be on a sheet of that width, wherever that is on this one)
		const double k = (double)given.w / wide;
		const int across = (wide - 2 * Edge(text)) / Square(text);
		to.assign(count, 0);
		for (size_t i = 0; i < count * 8; i++) {
			const size_t bit = from * 8 + i;
			const int x = (int)((Edge(text) + (bit % across + 0.5) * Square(text)) * k), y = (int)(given.h - (Edge(text) + (bit / across + 0.5) * Square(text)) * k);
			if (x < 0 || y < 0 || x >= given.w || y >= given.h)
				return false;
			const uint8_t* c = given.at(x, y);
			const bool dark = c[3] >= 128 && c[0] + c[1] + c[2] < 3 * 150;
			if (from == 0 && i < 16 && dark != (bool)("ZS"[i / 8] >> (i % 8) & 1))
				return false;
			to[i / 8] |= (char)(dark << (i % 8));
		}
		return true;
	};
	auto as = [&](int wide) {
		for (int text : {1, 2}) {
			std::string head, code;
			if ((wide - 2 * Edge(text)) / Square(text) < HEADER * 8 || !read(wide, text, 0, HEADER, head))
				continue;
			In in{head, 2};
			const int w = in.get(2), h = in.get(2), size = (uint16_t)in.get(2);
			const uint32_t sum = (uint32_t)in.get(4);
			if (w != wide || h < 1 || std::fabs((double)given.h * wide / given.w - h) > h * 0.02 + 1 || !read(wide, text, HEADER, size, code))
				continue;
			if (crc32(0, (const Bytef*)code.data(), (uInt)code.size()) != sum || !UnpackInfo(code, w, h, info))
				continue;
			resized = w != given.w || h != given.h;
			if (!resized)
				page = given;
			else {
				const Pic scaled = ScalePic(given, (float)w / given.w);
				page = NewPic(w, h);
				for (int y = 0; y < std::min(scaled.h, h); y++)
					std::copy(scaled.at(0, y), scaled.at(0, y) + size_t(std::min(scaled.w, w)) * 4, page.at(0, y));
			}
			return true;
		}
		return false;
	};
	if (as(given.w))
		return true;
	for (int wide = 200; wide <= 12000; wide++) // (scaled in a paint program)
		if (wide != given.w && as(wide))
			return true;
	return false;
}

SpriteCut CutSprite(const Pic& page, const SpritePlace& place, int zoom, bool resized, const Pic* was) {
	SpriteCut out;
	const int w = place.w, h = place.h, x0 = place.x, y0 = place.y, within = resized ? 12 : 2;
	if (x0 < 0 || y0 < 0 || x0 + w > page.w || y0 + h > page.h)
		return out;
	enum : uint8_t { BARE,
		LIGHT, // like the paper: bare if it is open to the edge, else theirs (the white of an eye)
		GREY,
		DRAWN };
	// (the paper gone from behind it: another plain colour at every corner)
	const uint8_t* corner = page.at(x0, y0);
	Colour behind{PLACE};
	if (corner[3] >= 250 && Alike(corner, page.at(x0 + w - 1, y0), 2) && Alike(corner, page.at(x0, y0 + h - 1), 2) && Alike(corner, page.at(x0 + w - 1, y0 + h - 1), 2))
		behind = {corner[0], corner[1], corner[2]};
	std::vector<uint8_t> is(size_t(w) * h, BARE);
	size_t drawn = 0;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const uint8_t* c = page.at(x0 + x, y0 + y);
			if (c[3] < 32 || (!resized && (Near(c, PLACE, 1) || Near(c, behind, 1)))) // (between fingers too)
				continue;
			const bool light = Near(c, PLACE, within) || Near(c, PAPER, within) || Near(c, behind, within);
			const bool grey = !light && place.guide && Near(c, SHAPE, within);
			is[size_t(y) * w + x] = light ? LIGHT : grey ? GREY : DRAWN;
			drawn += !light && !grey;
		}
	if (drawn < size_t(4 * zoom * zoom)) // (specks are not drawings)
		return out;
	{
		// (as is grey left round what was drawn: the guide's; shut in by it, it stays)
		std::vector<int> stack;
		std::vector<uint8_t> seen(is.size(), 0);
		auto open = [&](int x, int y) {
			if (const int b = y * w + x; x >= 0 && y >= 0 && x < w && y < h && !seen[b] && is[b] != DRAWN)
				seen[b] = 1, is[b] = BARE, stack.push_back(b);
		};
		for (int x = 0; x < w; x++)
			open(x, 0), open(x, h - 1);
		for (int y = 0; y < h; y++)
			open(0, y), open(w - 1, y);
		while (!stack.empty()) {
			const int x = stack.back() % w, y = stack.back() / w;
			stack.pop_back();
			open(x + 1, y), open(x - 1, y), open(x, y + 1), open(x, y - 1);
		}
	}
	if (resized) {
		// (blurred, a gap between fingers and the white of an eye are much
		// alike: what was there tells, or else whether it is mostly paper)
		std::vector<uint8_t> seen(is.size(), 0);
		for (size_t start = 0; start < is.size(); start++) {
			if (is[start] != LIGHT || seen[start])
				continue;
			std::vector<int> all{(int)start};
			seen[start] = 1;
			size_t paper = 0;
			for (size_t i = 0; i < all.size(); i++) {
				const int x = all[i] % w, y = all[i] / w;
				paper += Near(page.at(x0 + x, y0 + y), PLACE, 5) || Near(page.at(x0 + x, y0 + y), behind, 5);
				for (auto [nx, ny] : {std::pair{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}})
					if (const int b = ny * w + nx; nx >= 0 && ny >= 0 && nx < w && ny < h && is[b] == LIGHT && !seen[b])
						seen[b] = 1, all.push_back(b);
			}
			for (int b : all) {
				bool bare = paper * 2 >= all.size();
				if (was) {
					const int x = (int)std::floor((float)(x0 + b % w - place.ox) / zoom), y = (int)std::floor((float)(y0 + b / w - place.oy) / zoom);
					bare = x < 0 || y < 0 || x >= was->w || y >= was->h || was->at(x, y)[3] < 128;
				}
				if (bare)
					is[b] = BARE;
			}
		}
	}
	// drawn in the game's own pixels? Then it is kept so, to the pixel
	const int ox = place.ox - x0, oy = place.oy - y0, gx = ox % zoom, gy = oy % zoom, nw = (w - gx) / zoom, nh = (h - gy) / zoom;
	bool whole = !resized;
	for (int y = 0; y < h && whole; y++)
		for (int x = 0; x < w && whole; x++) {
			const bool inside = x >= gx && y >= gy && x < gx + nw * zoom && y < gy + nh * zoom;
			const uint8_t now = is[size_t(y) * w + x];
			if (!inside)
				whole = now == BARE;
			else {
				const int bx = gx + (x - gx) / zoom * zoom, by = gy + (y - gy) / zoom * zoom;
				whole = now == is[size_t(by) * w + bx] && (now == BARE || Alike(page.at(x0 + x, y0 + y), page.at(x0 + bx, y0 + by), 0));
			}
		}
	Pic pic;
	if (whole) {
		pic = NewPic(nw, nh);
		for (int y = 0; y < nh; y++)
			for (int x = 0; x < nw; x++)
				if (const int px = gx + x * zoom, py = gy + y * zoom; is[size_t(py) * w + px] != BARE) {
					std::copy(page.at(x0 + px, y0 + py), page.at(x0 + px, y0 + py) + 3, pic.at(x, y));
					pic.at(x, y)[3] = 255;
				}
		out.zoom = 1, out.ox = ox / zoom, out.oy = oy / zoom;
	} else {
		pic = NewPic(w, h);
		auto bare = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h || is[size_t(y) * w + x] == BARE; };
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				if (bare(x, y))
					continue;
				const uint8_t* c = page.at(x0 + x, y0 + y);
				uint8_t* to = pic.at(x, y);
				std::copy(c, c + 4, to);
				if (bare(x - 1, y) || bare(x + 1, y) || bare(x, y - 1) || bare(x, y + 1)) {
					// (a soft brush's edge has the paper in it)
					const int off = std::max({std::abs(c[0] - behind[0]), std::abs(c[1] - behind[1]), std::abs(c[2] - behind[2])});
					to[3] = (uint8_t)std::min<int>(c[3], off * 255 / 72);
				}
			}
		out.zoom = zoom, out.ox = ox, out.oy = oy;
	}
	for (Pt j : place.joints)
		out.joints.push_back({out.ox + (j.x + 0.5f) * out.zoom - 0.5f, out.oy + (j.y + 0.5f) * out.zoom - 0.5f});
	// cut to size, its joints inside
	int lx = pic.w, ly = pic.h, hx = -1, hy = -1;
	for (int y = 0; y < pic.h; y++)
		for (int x = 0; x < pic.w; x++)
			if (pic.at(x, y)[3])
				lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x), hy = std::max(hy, y);
	for (Pt j : out.joints)
		lx = std::min(lx, (int)std::floor(j.x)), ly = std::min(ly, (int)std::floor(j.y)), hx = std::max(hx, (int)std::ceil(j.x)), hy = std::max(hy, (int)std::ceil(j.y));
	out.pic = NewPic(hx - lx + 1, hy - ly + 1);
	for (int y = 0; y < pic.h; y++)
		for (int x = 0; x < pic.w; x++)
			if (pic.at(x, y)[3])
				std::copy(pic.at(x, y), pic.at(x, y) + 4, out.pic.at(x - lx, y - ly));
	for (Pt& j : out.joints)
		j.x -= lx, j.y -= ly;
	out.ox -= lx, out.oy -= ly;
	return out;
}

} // namespace Openc2eImgui::Builder
