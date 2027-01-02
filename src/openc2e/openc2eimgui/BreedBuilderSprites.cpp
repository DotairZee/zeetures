// The Breed Builder's sprite sheet (owner, 2026-12-29: "a sprite sheet with
// front/side/back and all expressions on one image. not all rotations"): the
// Sprites tab's third view, and a PNG of it. One age and sex at a time ("to
// make the sheets not out of control, let's have it so they are exported per
// life stage"): the whole creature, every part, and every face, from the side,
// the front, and the back. All the ages with pictures of their own can be
// saved at once, a sheet each. A sheet can be painted over and brought back
// in, to change the breed's pictures or to make a new breed ("make it so those
// sheets can be imported, as well, to create the breed sprites").

#include "BreedBuilderInternal.h"
#include "ImGuiUtils.h"
#include "creatures/Achievements.h"
#include "creatures/Flight.h"
#include "fileformats/pngImage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <fmt/format.h>
#include <map>
#include <set>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

bool s_spriteSheet = false;

namespace {

const int FRAMES[3] = {1, 8, 9}; // the angle they stand at from the side, toward you, away
const char* const VIEWS[3] = {"Side", "Front", "Back"};
// a foot has all its angles on the sheet: it bends as they walk, and one is
// not turned to make another (owner, 2026-12-29: "we also need the bent foot
// sprites for the sprite sheets", "have all the feet sprites in their own
// rows")
const int BENDS[3] = {0, 2, 3}; // (but for the one it stands at)
const std::pair<int, const char*> FOOT[6] = {{0, "Bend 1, heel up"}, {FRAMES[0], "Bend 2, standing"}, {2, "Bend 3, flat"}, {3, "Bend 4, toes up"}, {FRAMES[1], VIEWS[1]}, {FRAMES[2], VIEWS[2]}};
int s_zoom = 4;
bool s_labels = true;
struct Asked {
	int age = 4, zoom = 4;
	bool female = false, labels = true, every = false; // (every: all the ages, a sheet each)
} s_asked; // what is to be saved once a file is chosen

bool Anything(const Pic& p) {
	for (size_t i = 3; i < p.px.size(); i += 4)
		if (p.px[i] >= 128)
			return true;
	return false;
}

// (guides: a part still to draw is there too, as the grey shape of the breed
// it goes by, to draw over)
std::vector<SpriteBlock> Blocks(int age, bool female, bool guides) {
	std::vector<SpriteBlock> out;
	auto add = [&](SpriteBlock& b, int part, int key, const Pic& pic, const std::vector<Pt>& joints, bool guide) {
		const bool there = Anything(pic) && (int)joints.size() >= JointCount(part);
		b.pics.push_back(there ? pic : Pic());
		b.places.push_back(there ? SpritePlace{part, key, guide, joints} : SpritePlace());
	};
	auto frame = [&](SpriteBlock& b, int part, int key) {
		const std::vector<Pic>* frames = nullptr;
		const std::vector<std::vector<Pt>>* joints = nullptr;
		const bool mine = Mine(part, female) && !SourceGone(s_proj, PartOf(part, female).from); // (from a breed that is not installed any more: grey)
		if (PartOf(part, female).from == LEFT_OUT || (!mine && !guides) || !ShownPart(part, age, female, frames, joints) || key >= (int)frames->size() || key % 10 >= (int)joints->size())
			return add(b, part, key, Pic(), {}, false);
		add(b, part, key, (*frames)[key], (*joints)[key % 10], !mine);
	};
	SpriteBlock whole{{VIEWS[0], VIEWS[1], VIEWS[2]}, {"Whole"}, {}, {}};
	for (char facing : {'2', '1', '0'}) {
		std::string pose = STANDING;
		pose[0] = facing;
		auto placed = PlaceParts(age, female, pose);
		std::erase_if(placed, [&](const Placed& p) { return !Mine(p.part, female) || SourceGone(s_proj, PartOf(p.part, female).from); });
		whole.pics.push_back(PaintParts(placed));
	}
	out.push_back(std::move(whole));
	// the parts, but for the feet and the head: they are below, in every bend
	// and every feeling
	// (the legs to the right of the rest: owner, 2026-12-29)
	std::vector<int> parts, feet;
	for (int legs : {0, 1})
		for (int part : CELLS)
			if (IsFoot(part) && legs)
				feet.push_back(part);
			else if (part != 1 && !IsFoot(part) && (part == 2 || part == 3 || part == 7 || part == 8 || part == 11 || part == 12) == (legs == 1))
				parts.push_back(part);
	SpriteBlock b;
	for (int part : parts)
		b.across.push_back(PARTS[part].name);
	for (int v = 0; v < 3; v++) {
		b.down.push_back(VIEWS[v]);
		for (int part : parts)
			frame(b, part, FRAMES[v]);
	}
	out.push_back(std::move(b));
	SpriteBlock bends;
	for (auto& look : FOOT)
		bends.across.push_back(look.second);
	for (int part : feet) {
		bends.down.push_back(PARTS[part].name);
		for (auto& look : FOOT)
			frame(bends, part, look.first);
	}
	out.push_back(std::move(bends));
	SpriteBlock faces{{std::begin(EXPRESSIONS), std::end(EXPRESSIONS)}, {}, {}, {}};
	for (int v = 0; v < 3; v++)
		for (int shut = 0; shut < (v == 2 ? 1 : 2); shut++) { // (no eyes to shut from the back)
			faces.down.push_back(std::string(VIEWS[v]) + (shut ? ", eyes shut" : ""));
			for (int e = 0; e < 6; e++)
				frame(faces, 1, FaceBase(e, shut) + FRAMES[v]);
		}
	out.push_back(std::move(faces));
	// the body with its wings open, in each position there is
	if (const auto positions = WingPositions(age, female); !positions.empty()) {
		SpriteBlock wings;
		for (int p : positions)
			wings.across.push_back(positions.size() > 1 ? fmt::format("Wings open, {}", p + 1) : "Wings open");
		for (int v = 0; v < 3; v++) {
			wings.down.push_back(VIEWS[v]);
			for (int p : positions) {
				const Made& m = MadeFlight(age, female, p);
				const bool there = FRAMES[v] < (int)m.frames.size() && FRAMES[v] < (int)m.joints.size();
				add(wings, 0, FLYING + 10 * p + FRAMES[v], there ? m.frames[FRAMES[v]] : Pic(), there ? m.joints[FRAMES[v]] : std::vector<Pt>(), false);
			}
		}
		out.push_back(std::move(wings));
	}
	return out;
}

std::string InWords(int age) {
	std::string stage = AGES[age];
	stage[0] = (char)std::tolower((unsigned char)stage[0]);
	return stage;
}

std::string Title(int age, bool female) {
	return fmt::format("{}, {} {}", BreedName(), AGES[age], female ? "female" : "male");
}

// the life stages with pictures of their own, in any part: at the others
// they wear an earlier or later one's, resized
std::vector<int> Stages(bool female) {
	bool any = false;
	for (int i = 0; i < 14; i++)
		any |= Mine(i, female);
	std::vector<int> out;
	for (int age = 0; age < 7; age++) {
		bool own = false;
		for (int i = 0; i < 14 && !own; i++) {
			const Part pt = PartOf(i, female);
			if (any && !Mine(i, female))
				continue;
			if (pt.from == LEFT_OUT)
				continue;
			if (UsesDrawing(i, female))
				own = pt.drawnAt(age) || (pt.flight.count(age) && !pt.flight.at(age).empty());
			else {
				const PartSet& set = PartsOf(pt.from >= 0 ? pt.from : s_proj.refSlot, i, age, female);
				own = set.ok() && set.age == age;
			}
		}
		if (own)
			out.push_back(age);
	}
	if (out.empty())
		out.push_back(4);
	return out;
}

Pic MakeSpriteSheet(int age, bool female, int zoom, bool labels) {
	SpriteSheetInfo info;
	info.species = s_proj.species, info.slot = s_proj.refSlot, info.age = age, info.female = female, info.wings = s_proj.traits.flight == Flight::BODY_WINGS;
	return LayOutSprites(Title(age, female), Blocks(age, female, labels), zoom, labels, labels ? &info : nullptr);
}

// ---- brought back in ----

// is what was cut out of the sheet the picture the breed has there already?
bool SameAs(const SpriteCut& cut, const Pic& now) {
	if (cut.zoom != 1) {
		// (the sheet was scaled, which blurs it: the middle of each of the
		// game's pixels tells)
		const int z = cut.zoom;
		const int x0 = std::min(0, -cut.ox / z - 1), y0 = std::min(0, -cut.oy / z - 1), x1 = std::max(now.w, (cut.pic.w - cut.ox) / z + 1), y1 = std::max(now.h, (cut.pic.h - cut.oy) / z + 1);
		for (int y = y0; y < y1; y++)
			for (int x = x0; x < x1; x++) {
				float sum[4] = {};
				int n = 0;
				for (int py = (z - 1) / 2; py <= z / 2; py++)
					for (int px = (z - 1) / 2; px <= z / 2; px++, n++)
						if (const int cx = cut.ox + x * z + px, cy = cut.oy + y * z + py; cx >= 0 && cy >= 0 && cx < cut.pic.w && cy < cut.pic.h)
							if (const uint8_t* c = cut.pic.at(cx, cy); c[3] >= 128) {
								for (int i = 0; i < 3; i++)
									sum[i] += c[i];
								sum[3]++;
							}
				// (as it was, or as anything beside it was: a sharp edge moves a little)
				int low[3] = {255, 255, 255}, high[3] = {};
				bool in = false, out = false;
				for (int by = y - 1; by <= y + 1; by++)
					for (int bx = x - 1; bx <= x + 1; bx++)
						if (const uint8_t* b = bx >= 0 && by >= 0 && bx < now.w && by < now.h ? now.at(bx, by) : nullptr; b && b[3] >= 128) {
							in = true;
							for (int i = 0; i < 3; i++)
								low[i] = std::min<int>(low[i], b[i]), high[i] = std::max<int>(high[i], b[i]);
						} else { // (the paper's own colour, in a gap)
							out = true;
							for (int i = 0; i < 3; i++)
								low[i] = std::min(low[i], 214), high[i] = std::max(high[i], 222);
						}
				if (sum[3] * 2 < n ? !out : !in)
					return false;
				for (int i = 0; i < 3 && sum[3] * 2 >= n; i++)
					if (const float v = sum[i] / sum[3]; v < low[i] - 30 || v > high[i] + 30)
						return false;
			}
		return true;
	}
	for (int y = std::min(0, -cut.oy); y < std::max(cut.pic.h - cut.oy, now.h); y++)
		for (int x = std::min(0, -cut.ox); x < std::max(cut.pic.w - cut.ox, now.w); x++) {
			const int cx = x + cut.ox, cy = y + cut.oy;
			const uint8_t* a = cx >= 0 && cy >= 0 && cx < cut.pic.w && cy < cut.pic.h ? cut.pic.at(cx, cy) : nullptr;
			const uint8_t* b = x >= 0 && y >= 0 && x < now.w && y < now.h ? now.at(x, y) : nullptr;
			const bool ina = a && a[3] >= 128, inb = b && b[3] >= 128;
			if (ina != inb || (ina && (std::abs(a[0] - b[0]) > 5 || std::abs(a[1] - b[1]) > 5 || std::abs(a[2] - b[2]) > 5)))
				return false;
		}
	return true;
}

// The picture they have, with the room round it that it had on the sheet: what
// a sheet brings in loses its empty edges, so that the same sheet, brought in
// again, would seem changed all over. Its joints tell how far it went; false
// if they are as they were, or are not all moved alike
bool LaidAs(const Pic& now, const std::vector<Pt>& joints, const std::vector<Pt>& on, Pic& out) {
	if (joints.empty() || joints.size() != on.size())
		return false;
	const int dx = (int)std::lround(on[0].x - joints[0].x), dy = (int)std::lround(on[0].y - joints[0].y);
	if (!dx && !dy)
		return false;
	for (size_t i = 0; i < on.size(); i++)
		if (std::fabs(on[i].x - joints[i].x - dx) > 0.1f || std::fabs(on[i].y - joints[i].y - dy) > 0.1f)
			return false;
	out = NewPic(std::max(4, now.w + dx), std::max(4, now.h + dy));
	for (int y = 0; y < now.h; y++)
		for (int x = 0; x < now.w; x++)
			if (const uint8_t* c = now.at(x, y); c[3]) {
				if (x + dx < 0 || y + dy < 0)
					return false;
				std::copy(c, c + 4, out.at(x + dx, y + dy));
			}
	return true;
}

// a drawing's pixels made larger or smaller, whole ones kept whole
void Rescale(SpriteCut& cut, float k) {
	if (std::fabs(k - 1) < 0.001f)
		return;
	if (cut.zoom == 1 && k > 1) {
		Pic out = NewPic(std::max(1, (int)std::lround(cut.pic.w * k)), std::max(1, (int)std::lround(cut.pic.h * k)));
		for (int y = 0; y < out.h; y++)
			for (int x = 0; x < out.w; x++) {
				const uint8_t* from = cut.pic.at(std::min(cut.pic.w - 1, (int)((x + 0.5f) / k)), std::min(cut.pic.h - 1, (int)((y + 0.5f) / k)));
				std::copy(from, from + 4, out.at(x, y));
			}
		cut.pic = std::move(out);
	} else
		cut.pic = ScalePic(cut.pic, k);
	for (Pt& j : cut.joints)
		j = {(j.x + 0.5f) * k - 0.5f, (j.y + 0.5f) * k - 0.5f};
}

struct Files { // the pictures' new files in the project
	long long now = (long long)std::time(nullptr);
	int n = 0;
	std::string error;
	std::string save(const Pic& pic, int part) {
		std::error_code ec;
		fs::create_directories(s_dir / "pictures", ec);
		std::string name;
		do
			name = fmt::format("sprites-{}-{}-{}.png", PARTS[part].letter, now, n++);
		while (fs::exists(s_dir / "pictures" / name, ec));
		try {
			WritePngFile(ToImage(pic), (s_dir / "pictures" / name).string());
		} catch (const std::exception& e) {
			error = e.what();
		}
		return name;
	}
};

// The colour painted into a part (Colour tab), put into its drawings for good:
// a sheet shows them with it, and what is brought back has it already
void KeepPaint(int part, bool female, Files& files) {
	auto bake = [&](bool hers, const std::vector<std::pair<int, int>>& which) {
		const Part pt = PartOf(part, hers);
		struct Age {
			std::vector<Pic> pics;
			std::vector<std::vector<Pt>> joints;
			std::vector<int> keys;
		};
		std::map<std::pair<int, int>, Age> ages; // (and the body's with its wings open apart)
		for (auto [age, key] : which)
			if (const View* v = FindView(pt, age, key); v && !ViewPic(*v).empty()) {
				Age& a = ages[{age, key >= FLYING ? 1 + (key - FLYING) / 10 : 0}];
				a.pics.push_back(ViewPic(*v)), a.joints.push_back(v->joints), a.keys.push_back(key);
			}
		for (auto& [at, a] : ages) {
			PaintPictures(part, hers, a.pics, a.joints, at.first, &a.keys);
			for (size_t i = 0; i < a.keys.size(); i++) {
				View& v = OwnView(part, hers, at.first, a.keys[i]);
				v.file = files.save(a.pics[i], part), v.cut = false;
			}
		}
	};
	auto all = [](const auto&... maps) {
		std::vector<std::pair<int, int>> out;
		((void)[&] { for (auto& [age, views] : maps) for (auto& [key, v] : views) out.push_back({age, key}); }(), ...);
		return out;
	};
	if (UsesDrawing(part, female) || FlightAge(PartOf(part, female), 4) >= 0) {
		const Part pt = PartOf(part, female);
		// (the females' own drawings had the males' colour too, unless they have one)
		const Hers& h = s_proj.hers[part];
		const bool shared = !female && h.drawn() && !PaintedApart(part);
		const auto own = shared ? all(h.ages, h.flight) : std::vector<std::pair<int, int>>();
		if (shared && Painted(part, true))
			bake(true, own);
		bake(female, all(pt.ages, pt.flight));
	}
	Unpaint(part, female);
}

} // namespace

bool TakeSpriteSheetIn(const Pic& given, std::string& msg, int& found) {
	SpriteSheetInfo info;
	Pic page;
	bool resized = false;
	found = 0;
	if (!ReadSpriteStrip(given, info, page, resized))
		return false;
	struct Got {
		const SpritePlace* place;
		SpriteCut cut;
		bool same = false;
	};
	const auto now = Blocks(info.age, info.female, true); // what they have there already
	Pic moved;
	auto there = [&](const SpritePlace& p) -> const Pic* {
		for (auto& b : now)
			for (size_t i = 0; i < b.places.size(); i++)
				if (b.places[i].part == p.part && b.places[i].key == p.key && !b.places[i].guide)
					return LaidAs(b.pics[i], b.places[i].joints, p.joints, moved) ? &moved : &b.pics[i];
		return nullptr;
	};
	std::array<std::vector<Got>, 15> got; // (by part; 14 the body with its wings open)
	bool open = false, tail = false;
	for (auto& p : info.places) {
		tail |= p.part == 6 || p.part == 13;
		const Pic* was = there(p);
		if (Got g{&p, CutSprite(page, p, info.zoom, resized, was)}; !g.cut.pic.empty())
			g.same = was && SameAs(g.cut, *was), got[p.key >= FLYING ? 14 : p.part].push_back(std::move(g)), found++, open |= p.key >= FLYING;
	}
	if (!found) {
		msg = "Nothing is drawn on that sheet yet.";
		return true;
	}
	bool fresh = true; // (nothing of theirs yet: what the sheet says goes)
	for (int i = 0; i < 14; i++)
		fresh &= !Mine(i, false) && !Mine(i, true);
	const int age = info.age;
	const bool female = info.female && !fresh;
	OneChange change;
	if (fresh && info.species == s_proj.species && FindGameBreed(s_proj.species, info.slot) && s_proj.refSlot != info.slot)
		s_proj.refSlot = info.slot, s_gen++;
	if (info.wings && open && s_proj.traits.flight == Flight::NONE && !FlightDrawn())
		s_proj.traits.flight = Flight::BODY_WINGS;
	if (fresh && !tail) // (a sheet of a breed with none)
		SetFromBoth(6, LEFT_OUT), SetFromBoth(13, LEFT_OUT);
	Files files;
	int taken = 0;
	bool turned = false;
	std::string aside;
	const float dial = SizeDial();
	for (int which = 0; which < 15; which++) {
		auto& cells = got[which];
		if (std::all_of(cells.begin(), cells.end(), [](auto& g) { return g.same; }))
			continue;
		const int part = which == 14 ? 0 : which;
		if (which == 14 && s_proj.traits.flight != Flight::BODY_WINGS) {
			aside += (aside.empty() ? "" : ", ") + std::string("the open wings (choose wings on their body for them first)");
			continue;
		}
		const Part was = PartOf(part, female);
		const bool drawn = UsesDrawing(part, female), here = which == 14 ? was.flight.count(age) && !was.flight.at(age).empty() : drawn && was.drawnAt(age);
		// (at an age with drawings of its own only what was changed is new.
		// At any other, all of the part: they can't do without a side view)
		// (a foot's other bends: is one changed, or are they a breed's own?)
		const bool foot = which != 14 && IsFoot(part) && std::any_of(info.places.begin(), info.places.end(), [&](auto& p) { return p.part == part && p.key == BENDS[0]; });
		auto isBend = [&](const Got& g) { return foot && std::find(std::begin(BENDS), std::end(BENDS), g.place->key) != std::end(BENDS); };
		const bool bent = std::any_of(cells.begin(), cells.end(), [&](auto& g) { return isBend(g) && (!drawn || !g.same); });
		// (one drawing turned to all of them, until now: each is kept as it is)
		const bool parting = drawn && bent && !was.drawEach;
		if (here)
			std::erase_if(cells, [&](auto& g) { return g.same && !(parting && g.place->key < 4); });
		else if (which != 14 && std::none_of(cells.begin(), cells.end(), [](auto& g) { return g.place->key == FRAMES[0]; })) {
			aside += (aside.empty() ? "" : ", ") + std::string(PARTS[part].name);
			continue;
		}
		if (Painted(part, female)) {
			if (which != 14 && drawn) // (all it shows here has its colour in it: the rest is given it)
				KeepPaint(part, female, files);
			else if (which != 14)
				Unpaint(part, female);
			else
				KeepPaint(part, female, files);
			s_gen++;
		}
		// how many of a drawing's pixels go to one of the game's
		int fine = 1;
		for (auto& g : cells)
			fine = std::max(fine, g.cut.zoom);
		float scale = (float)fine;
		bool each = was.drawEach;
		// is their angle from the side one that it would not be turned to by itself?
		auto ownAngle = [&] {
			const PartSet& ref = PartsOf(s_proj.refSlot, part, age, female);
			float a, b, l;
			return std::any_of(cells.begin(), cells.end(), [&](auto& g) {
				return g.place->key == FRAMES[0] && ref.ok() && Direction(part, g.cut.joints, a, l) && Direction(part, ref.joints[FRAMES[0]], b, l) && std::fabs(std::remainder(a - b, 6.2831853f)) > 0.05f;
			});
		};
		if (which != 14 && !drawn) {
			// (what is left of it from before it was taken from a breed goes)
			(female ? s_proj.hers[part].ages : s_proj.parts[part].ages).clear();
			each = bent || ownAngle();
			if (!female || !s_proj.parts[part].drawn())
				s_proj.parts[part].drawEach = each;
			else
				each = s_proj.parts[part].drawEach;
			SetFrom(part, female, NOT_TAKEN);
			SetSize(part, female, false, 100 / scale / dial);
		} else if (which == 14 && !drawn) // (the body one of the game's: they are fitted to it)
			;
		else if (was.drawnAt(age))
			scale = 1 / SizeScale(part, age, female);
		else if (!was.autoSize)
			scale = 1 / (was.percent / 100 * dial);
		if (parting || (bent && !each) || (which != 14 && drawn && !here && !each && ownAngle())) {
			// (kept, then, at this stage and so at every one)
			for (auto* all : {&s_proj.parts[part].ages, &s_proj.hers[part].ages})
				for (auto& [stage, views] : *all) {
					std::map<int, View> moved;
					for (auto& [key, v] : views)
						moved[key % 10 == 0 ? key + FRAMES[0] : key] = v;
					views = std::move(moved);
				}
			s_proj.parts[part].drawEach = each = true;
		}
		if (!each)
			std::erase_if(cells, isBend); // (they are turned from the one)
		for (auto& g : cells) {
			Rescale(g.cut, scale / g.cut.zoom);
			int key = g.place->key;
			const int base = key - key % 10;
			if (key % 10 == FRAMES[0] && (which == 14 ? FindView(was, age, base) && !FindView(was, age, key) : !each))
				key = base; // (one drawing from the side, turned to every angle)
			View v;
			v.file = files.save(g.cut.pic, part), v.joints = g.cut.joints;
			OwnView(part, female, age, key) = v;
			taken++;
			// a breed with a drawing for each angle: the others from the side
			// are made from this one, turned as theirs were, or the old ones
			// would show between it as they walk
			// (a foot's are on the sheet, each its own: only the ones that
			// face left go by it)
			if (here && foot && key < 4) {
				const Part all = PartOf(part, female);
				if (const View* old = FindView(all, age, key + 4); old && ViewReady(part, old)) {
					const Pic p = FlipPic(g.cut.pic);
					View t;
					t.file = files.save(p, part), t.joints = g.cut.joints;
					for (Pt& q : t.joints)
						q.x = p.w - 1 - q.x;
					OwnView(part, female, age, key + 4) = t;
				}
				continue;
			}
			float now, then, l;
			if (!here || g.place->key % 10 != FRAMES[0] || !Direction(part, g.cut.joints, now, l))
				continue;
			for (int k = 0; k < 8; k++) {
				const Part all = PartOf(part, female);
				const View* old = base + k == key ? nullptr : FindView(all, age, base + k);
				if (!old || !ViewReady(part, old) || !Direction(part, old->joints, then, l))
					continue;
				Pic p = g.cut.pic;
				std::vector<Pt> j = g.cut.joints;
				float from = now;
				if (k >= 4) {
					p = FlipPic(p);
					for (Pt& q : j)
						q.x = p.w - 1 - q.x;
					Direction(part, j, from, l);
				}
				p = RotatePic(p, then - from, part == 0 ? j[5] : j[0], j);
				p = CropPic(p, j);
				p = RoomForJoints(p, j);
				View t;
				t.file = files.save(p, part), t.joints = j;
				OwnView(part, female, age, base + k) = t;
				turned = true;
			}
		}
		s_gen++;
	}
	s_age = age, s_previewFemale = female;
	if (!files.error.empty()) {
		msg = fmt::format("Couldn't save the pictures: {}", files.error);
		return true;
	}
	const std::string whose = fmt::format("the {} {}", InWords(age), female ? "females" : SexesDiffer() ? "males" : "creatures");
	if (!taken && aside.empty()) {
		msg = "Nothing on that sheet is different from the pictures they have already.";
		return true;
	}
	msg = taken ? fmt::format("{} picture{} brought in, for {}.", taken, taken == 1 ? "" : "s", whose) : "";
	if (turned)
		msg += " Their other angles from the side are made from the new ones.";
	if (!aside.empty())
		msg += fmt::format("{}Left out, with no side view to go by: {}.", msg.empty() ? "" : " ", aside);
	std::string left;
	for (auto& name : MissingParts())
		left += (left.empty() ? "" : ", ") + name;
	if (!left.empty())
		msg += " Still to draw: " + left + ".";
	found = taken;
	return true;
}

bool SaveSpriteSheet(const fs::path& to, int age, bool female, int zoom, bool labels) {
	try {
		const Pic sheet = MakeSpriteSheet(age, female, zoom, labels);
		if (sheet.empty())
			return false;
		WritePngFile(ToImage(sheet), to.string());
		return true;
	} catch (const std::exception&) {
		return false;
	}
}

// all of it done as one change, however many there are
void TakeSpriteSheets(const std::vector<fs::path>& files, std::string& msg) {
	if (files.size() == 1) {
		if (int view = 0; TakeSheet(LoadPic(files[0]), view, msg) && view)
			s_drawView = view;
		return;
	}
	OneChange change;
	int pictures = 0, sheets = 0;
	std::string none, missing;
	for (auto& f : files) {
		std::string said;
		int found = 0;
		if (!TakeSpriteSheetIn(LoadPic(f), said, found))
			none += (none.empty() ? "" : ", ") + f.filename().string();
		else if (found)
			pictures += found, sheets++;
	}
	for (auto& name : MissingParts())
		missing += (missing.empty() ? "" : ", ") + name;
	msg = pictures ? fmt::format("{} picture{} brought in, from {} sheet{}.", pictures, pictures == 1 ? "" : "s", sheets, sheets == 1 ? "" : "s") : "Nothing on those sheets is different from the pictures they have already.";
	if (!none.empty())
		msg += " Not sprite sheets with their labels: " + none + ".";
	if (!missing.empty() && pictures)
		msg += " Still to draw: " + missing + ".";
}

// NAME-1-baby.png and so on; none that is there already is written over, as
// it may have been painted on
int SaveSpriteSheets(const fs::path& to, bool female, int zoom, bool labels, std::string& msg) {
	const std::vector<int> stages = Stages(female);
	auto file = [&](int age, int again) {
		return to.parent_path() / fmt::format("{}{}-{}-{}.png", to.stem().string(), again > 1 ? fmt::format("-{}", again) : "", age + 1, InWords(age));
	};
	std::error_code ec;
	int again = 1;
	while (again < 1000 && std::any_of(stages.begin(), stages.end(), [&](int age) { return fs::exists(file(age, again), ec); }))
		again++;
	int saved = 0;
	for (int age : stages)
		if (SaveSpriteSheet(file(age, again), age, female, zoom, labels))
			saved++;
		else {
			msg = fmt::format("Couldn't save {}.", file(age, again).string());
			return saved;
		}
	msg = fmt::format("Saved {} sprite sheet{}, {}{}.", saved, saved == 1 ? "" : "s", file(stages.front(), again).filename().string(), saved == 1 ? "" : " to " + file(stages.back(), again).filename().string());
	return saved;
}

void TakeSpriteSheet() {
	fs::path got;
	if (std::vector<fs::path> files; TakeFiles("sprite-sheet-in", files))
		TakeSpriteSheets(files, s_message);
	if (!TakeFile("sprite-sheet", got))
		return;
	if (got.extension() != ".png")
		got += ".png";
	if (s_asked.every) {
		if (SaveSpriteSheets(got, s_asked.female, s_asked.zoom, s_asked.labels, s_message))
			Achievements::note("model_sheet");
	} else if (SaveSpriteSheet(got, s_asked.age, s_asked.female, s_asked.zoom, s_asked.labels)) {
		s_message = fmt::format("Saved the sprite sheet as {}.", got.filename().string());
		Achievements::note("model_sheet");
	} else
		s_message = fmt::format("Couldn't save {}.", got.string());
}

// whose pictures the sheet has of the parts not drawn: none (grey shapes), or
// any breed's there is (owner, 2026-12-29: "how do I make it so this extracts
// the actual sprites, and not just outlines?")
void UndrawnMenu() {
	std::vector<int> parts;
	std::set<int> from;
	for (int i = 0; i < 14; i++)
		if (const Part pt = PartOf(i, s_previewFemale); !pt.drawn() || pt.from != NOT_TAKEN) {
			parts.push_back(i);
			if (pt.from != LEFT_OUT || (i != 6 && i != 13)) // (a breed with no tail)
				from.insert(pt.from);
		}
	const char* const label = "Undrawn parts";
	Along(TextWidth(label) + 8 + 230, 18);
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "%s", label);
	ImGui::SameLine(0, 8);
	ImGui::SetNextItemWidth(230);
	ImGui::BeginDisabled(parts.empty());
	const int now = from.size() == 1 ? *from.begin() : LEFT_OUT;
	const std::string shown = parts.empty() ? "None: all are drawn" : from.size() > 1 ? "From several breeds" : now >= 0 ? TakenName(s_proj.species, now) + (SourceGone(s_proj, now) ? " (not installed)" : "") : "Grey shapes";
	if (ImGui::BeginCombo("##undrawn", shown.c_str(), ImGuiComboFlags_HeightLarge)) {
		auto offer = [&](const std::string& name, int slot, bool tail) {
			if (!ImGui::Selectable(fmt::format("{}##{}", name, slot).c_str(), slot == now) || slot == now)
				return;
			OneChange change;
			for (int i : parts)
				SetFrom(i, s_previewFemale, (i == 6 || i == 13) && !tail ? LEFT_OUT : slot);
		};
		offer("Grey shapes", NOT_TAKEN, true);
		bool installed = false;
		int kind = s_proj.species;
		for (auto& b : PartBreeds(s_proj.species)) {
			if (const int k = KindOf(b.slot, s_proj.species); k != kind)
				ImGui::SeparatorText(Plural(kind = k).c_str());
			else if (b.installed != installed)
				ImGui::Separator();
			installed = b.installed;
			offer(b.name, b.slot, b.tail);
		}
		ImGui::EndCombo();
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("What the parts you have not drawn are: a grey shape each, to draw over, or the pictures of any breed you have, the game's or installed. The breed being made wears them too. What you have drawn is kept.");
}

void SpriteSheetView() {
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "Age ");
	for (int age = 0; age < 7; age++) {
		Along(ButtonWidth(AGES[age]));
		if (Choice(fmt::format("{}##sheetage", AGES[age]).c_str(), age == s_age))
			s_age = age;
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "Size");
	for (int zoom : {1, 2, 4}) {
		const std::string label = fmt::format("{}x", zoom);
		Along(ButtonWidth(label.c_str()));
		if (Choice(label.c_str(), zoom == s_zoom))
			s_zoom = zoom;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", zoom == 1 ? "As large as in the game." : fmt::format("Each of the game's pixels as {} by {}.", zoom, zoom).c_str());
	}
	Along(CheckWidth("Labels"), 18);
	ImGui::Checkbox("Labels", &s_labels);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("What each picture is, on a plain page, with a grey shape for each part still to draw. The sheet can be brought back in.\nWithout them, the pictures alone, see-through round them: to look at or use elsewhere.");
	UndrawnMenu();
	static Pic page;
	static std::vector<int> stages;
	static std::tuple<int, int, bool, bool, float> of{-1, 0, false, false, 0.f};
	static int gen = 0;
	const float room = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize - 4;
	if (const auto now = std::tuple(s_gen + s_textGen, s_age, s_previewFemale, s_labels, room); now != of) {
		of = now;
		// (shown as large as there is room for, whatever size it is saved at)
		for (int zoom : {4, 3, 2, 1}) {
			page = MakeSpriteSheet(s_age, s_previewFemale, zoom, s_labels);
			if (page.w <= room)
				break;
		}
		stages = Stages(s_previewFemale);
		gen++;
	}
	const std::string name = fmt::format("{}-{}", CleanName(BreedName()), s_previewFemale ? "female" : "male");
	ImGui::BeginDisabled(page.empty());
	Along(ButtonWidth("Save This Age..."), 18);
	if (ImGui::Button("Save This Age...")) {
		s_asked = {s_age, s_zoom, s_previewFemale, s_labels, false};
		AskForFile("sprite-sheet", "PNG pictures", "png", true, fmt::format("{}-{}-{}.png", name, s_age + 1, InWords(s_age)));
	}
	Along(ButtonWidth("Save Every Age..."));
	if (ImGui::Button("Save Every Age...")) {
		s_asked = {s_age, s_zoom, s_previewFemale, s_labels, true};
		AskForFile("sprite-sheet", "PNG pictures", "png", true, name + ".png");
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		std::string which;
		for (int age : stages)
			which += (which.empty() ? "" : ", ") + std::string(AGES[age]);
		ImGuiUtils::SetTooltip("A sheet for each age with pictures of its own: %s. The others wear one of those, resized.\nEach has its age after the name you choose. None you saved before is written over.", which.c_str());
	}
	ImGui::EndDisabled();
	Along(ButtonWidth("Bring in Sheets..."));
	if (ImGui::Button("Bring in Sheets..."))
		AskForFile("sprite-sheet-in", "Pictures", "png;bmp", false, "", true);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("One or more saved here with their labels, painted over in any paint program: the pictures you changed take the place of theirs. In a new breed, all of them are brought in. Undo takes it back.\nA sheet has its age and sex with it, whichever is shown now.");
	if (ImGui::BeginChild("sprite sheet", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
		if (page.empty())
			Hint("Nothing is drawn yet.");
		else if (const Tex& t = TexOf("sprite sheet", page, gen); t.t) {
			const ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2((float)t.w, (float)t.h);
			if (!s_labels)
				Checker(ImGui::GetWindowDrawList(), a, b);
			ImGui::GetWindowDrawList()->AddImage(t.t.as<ImTextureID>(), a, b);
			ImGui::Dummy(b - a);
		}
	}
	ImGui::EndChild();
}

} // namespace Openc2eImgui::Builder
