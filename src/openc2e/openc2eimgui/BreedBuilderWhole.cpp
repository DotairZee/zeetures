// The Breed Builder's Whole creature view: the breed walking, swimming and
// flying, and every joint checked for gaps. The poses are the game's own
// (creatures/PoseModel.h): it swims and flies with a breed's pictures turned
// by quarters, so a joint that looks right standing can come apart there. So
// is the movement (owner, 2026-12-25: "swimming and flying seemed off, so
// please just audit all of them"): each animation is a film of what the game's
// creatures do, at their pace, with the water, the air or the ground going by.
// One is shown at a time, chosen from a list (owner, 2026-12-25: "a dropdown
// from which I can choose different animations").

#include "BreedBuilderInternal.h"
#include "ImGuiUtils.h"
#include "common/backend/Backend.h"
#include "creatures/Flight.h"
#include "creatures/FlyPoses.h"
#include "creatures/PoseModel.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/SwimPhysics.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <fmt/format.h>
#include <functional>
#include <memory>

namespace Openc2eImgui::Builder {

namespace {

// ---- the body for one age and sex -------------------------------------------------------

// as the game's files hold it (16 bits a pixel, black see-through)
::Image GameImage(const Pic& p) {
	::Image im;
	im.width = p.w;
	im.height = p.h;
	im.format = if_rgb565;
	std::vector<uint8_t> d(size_t(p.w) * p.h * 2);
	for (size_t i = 0; i < size_t(p.w) * p.h; i++) {
		const uint8_t* q = &p.px[i * 4];
		uint16_t v = q[3] < 128 ? 0 : (uint16_t)(((q[0] >> 3) << 11) | ((q[1] >> 2) << 5) | (q[2] >> 3));
		if (q[3] >= 128 && !v)
			v = 1 << 5;
		d[i * 2] = v & 255, d[i * 2 + 1] = v >> 8;
	}
	im.data = shared_array<uint8_t>(d.begin(), d.end());
	return im;
}

struct Model {
	int gen = -1, age = -1;
	bool female = false, ok = false;
	std::shared_ptr<PoseModel> body;
	std::map<std::tuple<int, unsigned int, int>, Pic> pics; // (as drawn, turned ones too)
	std::map<std::string, PoseModel::Film> films; // by animation, and all that they depend on
};

void MakeModel(Model& m, int age, bool female) {
	if (m.gen == s_gen && m.age == age && m.female == female && m.ok)
		return;
	m = Model();
	m.gen = s_gen, m.age = age, m.female = female;
	std::array<PoseModel::Part, 14> parts;
	for (int i = 0; i < 14; i++) {
		const std::vector<Pic>* fr = nullptr;
		const std::vector<std::vector<Pt>>* jt = nullptr;
		if (!ShownPart(i, age, female, fr, jt))
			return;
		for (auto& p : *fr)
			parts[i].frames.push_back(GameImage(p));
		for (auto& line : *jt) {
			std::vector<std::pair<int, int>> l;
			for (auto& q : line)
				l.push_back({(int)std::lround(q.x), (int)std::lround(q.y)});
			parts[i].joints.push_back(l);
		}
	}
	m.body = std::make_shared<PoseModel>();
	m.ok = m.body->setParts(parts);
}

std::vector<Placed> Take(Model& m, const std::vector<PoseModel::Drawn>& drawn) {
	std::vector<Placed> out;
	for (auto& d : drawn) {
		auto it = m.pics.find({d.part, d.frame, d.turn});
		if (it == m.pics.end())
			it = m.pics.emplace(std::make_tuple(d.part, d.frame, d.turn), FromImage(*d.image)).first;
		Placed p;
		p.part = d.part, p.frame = (int)d.frame, p.pic = &it->second;
		p.x = d.x, p.y = d.y, p.jx = d.jointX, p.jy = d.jointY;
		out.push_back(p);
	}
	return out;
}

// ---- the poses --------------------------------------------------------------------------

struct PoseRef {
	enum { WALKING, RESTING, SURFACE, UNDER, CLIMBING, FLYING } kind = WALKING;
	int n = 0;
	float pitch = 0;
};

std::vector<Placed> Posed(Model& m, const PoseRef& p) {
	switch (p.kind) {
		case PoseRef::WALKING: {
			const auto& w = WalkPoses(m.age, m.female);
			return PlaceParts(m.age, m.female, w[p.n % w.size()]);
		}
		case PoseRef::RESTING: return PlaceParts(m.age, m.female, StandPose(m.age, m.female));
		case PoseRef::SURFACE: return m.ok ? Take(m, m.body->swim(true, p.n, 0)) : std::vector<Placed>();
		case PoseRef::UNDER: return m.ok ? Take(m, m.body->swim(false, p.n, p.pitch)) : std::vector<Placed>();
		case PoseRef::CLIMBING: return m.ok ? Take(m, m.body->swim(true, 0, 0, p.n)) : std::vector<Placed>();
		case PoseRef::FLYING: return m.ok ? Take(m, m.body->fly(p.n)) : std::vector<Placed>();
	}
	return {};
}

struct Animation {
	std::string name;
	enum { GROUND, WATER, AIR } where; // what fills the view
	PoseModel::Move move; // (walking: DrawWalker's)
	std::vector<PoseRef> poses; // every one it goes through, for the joint check
	const char* group() const { // (the list's headings)
		return poses[0].kind == PoseRef::FLYING ? "In the air" : where == GROUND ? "On the ground" : "In the water";
	}
};

// what they are, as moving goes: their stage of life, their wings, how well
// they fly, and what they breathe
PoseModel::Mover MoverOf(int age, bool female) {
	PoseModel::Mover who;
	who.stage = age;
	who.rest = StandPose(age, female);
	who.style = s_proj.traits.flight == Flight::NONE ? (int)Flight::WINGLESS : s_proj.traits.flight; // (shown as they would fly without wings)
	who.power = s_proj.traits.flight != Flight::NONE && s_proj.traits.flightCopies == 1 ? 0.5f : 1.0f;
	return who;
}
int Breathes() { // 0 air, 1 both, 2 only water
	auto it = s_proj.dials.find("breathes");
	return it == s_proj.dials.end() ? 0 : it->second;
}

std::vector<Animation> Animations(int age, bool female) {
	const int steps = (int)WalkPoses(age, female).size();
	using namespace FlyPoses;
	auto each = [](auto kind, std::vector<int> which, float pitch = 0) {
		std::vector<PoseRef> v;
		for (int w : which)
			v.push_back({kind, w, pitch});
		return v;
	};
	auto fly = [&](std::vector<int> which) { return each(PoseRef::FLYING, which); };
	std::vector<Animation> c = {
		{"Walking", Animation::GROUND, PoseModel::PADDLE, {}},
		{"Paddling", Animation::AIR, PoseModel::PADDLE, each(PoseRef::SURFACE, {0, 1, 2, 3})},
		{"Swimming under water", Animation::WATER, PoseModel::STROKE, each(PoseRef::UNDER, {0, 1, 2, 3, 4})},
		{"Diving", Animation::WATER, PoseModel::DIVE, each(PoseRef::UNDER, {0, 1, 2, 3, 4}, 45)},
	};
	for (int i = 0; i < steps; i++)
		c[0].poses.push_back({PoseRef::WALKING, i});
	c[0].poses.push_back({PoseRef::RESTING});
	// (amphibians hop out; those that breathe only water stay in)
	if (Breathes() == 0)
		c.push_back({"Climbing out", Animation::AIR, PoseModel::HAUL_OUT, each(PoseRef::CLIMBING, {SwimPhysics::CLIMB_GRAB, SwimPhysics::CLIMB_PULL, SwimPhysics::CLIMB_KNEE})});
	else if (Breathes() == 1)
		c.push_back({"Hopping out", Animation::AIR, PoseModel::HOP_OUT, each(PoseRef::CLIMBING, {SwimPhysics::HOP_CROUCH, SwimPhysics::HOP_STRETCH, SwimPhysics::HOP_LAND})});
	const PoseModel::Mover who = MoverOf(age, female);
	const bool fast = PoseModel::fliesFast(who); // (the smallest and the oldest only drift)
	if (who.style == Flight::BODY_WINGS) {
		c.push_back({"Taking off, landing", Animation::AIR, PoseModel::UP_AND_DOWN, fly({CROUCH, HANG_FWD, HANG, FLARE})});
		c.push_back({"Rising", Animation::AIR, PoseModel::RISE, fly({HANG_FWD, HANG, HANG_BACK})});
		c.push_back({"Gliding", Animation::AIR, PoseModel::ALONG, fly({HANG, HANG_BACK})});
	} else if (who.style == Flight::ARM_WINGS) {
		c.push_back({"Taking off, landing", Animation::AIR, PoseModel::UP_AND_DOWN, fly({CROUCH, BEAT_UP, BEAT_MID, BEAT_DOWN})});
		c.push_back({"Hovering", Animation::AIR, PoseModel::HOVER, fly({BEAT_UP, BEAT_MID, BEAT_DOWN})});
		c.push_back({"Flying slowly", Animation::AIR, PoseModel::SLOWLY, fly({STROKE_UP, STROKE_MID, STROKE_DOWN})});
		if (fast)
			c.push_back({"Flying fast", Animation::AIR, PoseModel::ALONG, fly({ROW_FWD, ROW_MID, ROW_BACK, ROW_UNDER})});
	} else {
		c.push_back({"Taking off, landing", Animation::AIR, PoseModel::UP_AND_DOWN, fly({CROUCH, HOVER, HOVER2, BRAKE})});
		c.push_back({"Hovering", Animation::AIR, PoseModel::HOVER, fly({HOVER, HOVER2})});
		c.push_back({"Flying slowly", Animation::AIR, PoseModel::SLOWLY, fly({DRIFT1, DRIFT2, DRIFT3, DRIFT4})});
		if (fast) {
			c.push_back({"Flying fast", Animation::AIR, PoseModel::ALONG, fly({SUPER})});
			c.push_back({"Climbing in the air", Animation::AIR, PoseModel::CLIMB, fly({LEAN})});
		}
	}
	return c;
}

// the one chosen, or the nearest to it that this age and these wings have
// (the choice is kept, for when they have it again)
const Animation& Chosen(const std::vector<Animation>& all) {
	static PoseModel::Move move = PoseModel::PADDLE; // (the chosen one's)
	static std::string group;
	for (auto& c : all)
		if (c.name == s_animation) {
			move = c.move, group = c.group();
			return c;
		}
	const Animation* nearest = nullptr;
	for (auto& c : all)
		if (c.group() == group && (!nearest || nearest->move != move)) // (the last, if none moves the same)
			nearest = &c;
	return nearest ? *nearest : all[0];
}

// ---- the joints, checked ------------------------------------------------------------------
//
// Two parts that meet should touch: a gap is how far the nearest drawn
// pixels of a part and of the one it hangs from are apart, in a pose. The
// reference breed's own gap in the same pose is taken off, so nothing is
// asked of a new breed that the game's own do not manage.

// how far each point round a picture is from its nearest drawn pixel
struct Field {
	static constexpr int PAD = 14;
	int w = 0, h = 0;
	std::vector<float> d;
	float at(int x, int y) const {
		x += PAD, y += PAD;
		return x < 0 || y < 0 || x >= w || y >= h ? 99.0f : d[size_t(y) * w + x];
	}
};
Field MakeField(const Pic& p) {
	Field f;
	f.w = p.w + 2 * Field::PAD, f.h = p.h + 2 * Field::PAD;
	f.d.assign(size_t(f.w) * f.h, 99.0f);
	for (int y = 0; y < p.h; y++)
		for (int x = 0; x < p.w; x++)
			if (p.at(x, y)[3] >= 128)
				f.d[size_t(y + Field::PAD) * f.w + x + Field::PAD] = 0;
	const float S = 1.0f, D = 1.4142f;
	auto pull = [&](int x, int y, int dx, int dy, float c) {
		const int xx = x + dx, yy = y + dy;
		if (xx >= 0 && yy >= 0 && xx < f.w && yy < f.h) {
			float& v = f.d[size_t(y) * f.w + x];
			v = std::min(v, f.d[size_t(yy) * f.w + xx] + c);
		}
	};
	for (int y = 0; y < f.h; y++)
		for (int x = 0; x < f.w; x++)
			pull(x, y, -1, 0, S), pull(x, y, 0, -1, S), pull(x, y, -1, -1, D), pull(x, y, 1, -1, D);
	for (int y = f.h - 1; y >= 0; y--)
		for (int x = f.w - 1; x >= 0; x--)
			pull(x, y, 1, 0, S), pull(x, y, 0, 1, S), pull(x, y, 1, 1, D), pull(x, y, -1, 1, D);
	return f;
}

struct Check {
	int gen = -1, next = 0; // (14 passes: each age, each sex)
	std::map<int, Gap> worst; // by part
	std::map<std::pair<std::string, int>, int> poses; // by pose's name and part: the widest gap there
} s_check;

using Fields = std::map<std::pair<int, int>, Field>;

const Field& FieldOf(Fields& fields, const Placed& p) {
	auto it = fields.find({p.part, p.frame});
	if (it == fields.end())
		it = fields.emplace(std::make_pair(p.part, p.frame), MakeField(*p.pic)).first;
	return it->second;
}

// each part's gap to the one above it, in one pose
void Gaps(const std::vector<Placed>& parts, Fields& fields, const std::function<void(const Placed& part, const Placed& above, float gap)>& f) {
	const Placed* by[14] = {};
	for (auto& p : parts)
		by[p.part] = &p;
	for (int i = 1; i < 14; i++) {
		const Placed *c = by[i], *a = by[PARTS[i].parent];
		if (!c || !a)
			continue;
		const Field& above = FieldOf(fields, *a);
		float best = 99;
		bool any = false;
		for (int y = 0; y < c->pic->h; y++)
			for (int x = 0; x < c->pic->w; x++)
				if (c->pic->at(x, y)[3] >= 128)
					any = true, best = std::min(best, above.at(c->x + x - a->x, c->y + y - a->y));
		if (any && best < 99) // (a part with nothing drawn, as a tailless breed's tail, has no gap)
			f(*c, *a, std::max(0.0f, best - 1));
		else if (any)
			f(*c, *a, (float)Field::PAD);
	}
}

const float LOOSE = 2.0f; // a gap this wide is shown

void CheckOne(int age, bool female) {
	Model m;
	MakeModel(m, age, female);
	Fields fields;
	for (auto& shown : Animations(age, female))
		for (auto& pose : shown.poses)
			Gaps(Posed(m, pose), fields, [&](const Placed& p, const Placed& above, float gap) {
				if (gap < LOOSE || (!UsesDrawing(p.part, female) && !UsesDrawing(above.part, female)))
					return;
				int& here = s_check.poses[{shown.name, p.part}];
				here = std::max(here, (int)std::lround(gap));
				Gap& g = s_check.worst[p.part];
				if ((int)std::lround(gap) <= g.px)
					return;
				g.part = p.part, g.px = (int)std::lround(gap), g.pose = shown.name, g.age = age, g.female = female;
				// whose joint lies outside its own drawing, and by more
				const float own = FieldOf(fields, p).at(p.jx - p.x, p.jy - p.y), up = FieldOf(fields, above).at(p.jx - above.x, p.jy - above.y);
				const bool mine = (own >= up || !UsesDrawing(above.part, female)) && UsesDrawing(p.part, female);
				g.fixPart = mine ? p.part : above.part;
				g.fixJoint = mine ? 0 : above.part == 0 ? PARTS[p.part].order : 1;
			});
}

// ---- drawing ------------------------------------------------------------------------------

// the water's or the air's drift: faint streaks, `gone` px of them gone by
// (what is not moving is what they are seen against)
void Drift(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec2 gone, float z, bool water) {
	const float w = b.x - a.x + 60, h = b.y - a.y + 20;
	auto wrap = [](float v, float by) { return v - by * std::floor(v / by); };
	const int many = std::clamp((int)(w * h / (900 * z)), 16, 60);
	for (int i = 0; i < many; i++) {
		const float x = a.x - 40 + wrap(i * 0.618034f * w - gone.x * z, w), y = a.y - 10 + wrap(i * 0.381966f * 2.7f * h - gone.y * z, h);
		if (water)
			dl->AddCircle(ImVec2(x, y), (0.6f + (i % 3) * 0.4f) * z, IM_COL32(130, 180, 206, 90));
		else
			dl->AddLine(ImVec2(x, y), ImVec2(x + (6 + (i % 3) * 4) * z, y), IM_COL32(150, 172, 204, 80), std::max(2.0f, z * 0.6f));
	}
}

// half of a ripple on the water: what is behind them, or before
void Ripple(ImDrawList* dl, ImVec2 at, float age, float size, float z, bool before) {
	constexpr float LIFE = 1.6f, PI = 3.14159265f; // (as Swimming.cpp draws them)
	if (age < 0 || age >= LIFE)
		return;
	const float t = age / LIFE, rx = (10 + 44 * size * std::sqrt(t)) * z, ry = rx * 0.22f, from = before ? 0.0f : PI;
	ImVec2 p[17];
	for (int k = 0; k <= 16; k++)
		p[k] = at + ImVec2(rx * std::cos(from + PI * k / 16), ry * std::sin(from + PI * k / 16));
	dl->AddPolyline(p, 17, IM_COL32(225, 240, 255, (int)(200 * (1 - t))), 0, std::max(1.0f, z));
}

void DrawAnimation(const Animation& shown, Model& m, ImVec2 size, bool joints, double now) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 a = ImGui::GetCursorScreenPos(), b = a + size;
	ImGui::Dummy(size);
	const ImU32 AIR = IM_COL32(64, 86, 116, 255), WATER = IM_COL32(32, 66, 94, 255), LINE = IM_COL32(150, 210, 236, 255), EARTH = IM_COL32(84, 70, 52, 255);
	dl->AddRectFilled(a, b, shown.where == Animation::GROUND ? IM_COL32(38, 52, 44, 255) : shown.where == Animation::WATER ? WATER : AIR);
	// one size for every animation and age, so they compare (smaller where it will not fit)
	float z = std::min((size.x - 20) / 110.0f, (b.y - a.y - 20) / 100.0f);
	z = std::clamp(std::floor(z * 2) / 2, 1.0f, 6.0f);
	std::vector<std::pair<int, ImVec2>> at; // the joints
	bool nothing = false;
	if (shown.where == Animation::GROUND) {
		const float earth = std::floor(std::clamp(size.y * 0.12f, 18.0f, 70.0f));
		dl->AddRectFilled(ImVec2(a.x, b.y - earth), b, EARTH);
		nothing = !DrawWalker(dl, a, b, b.y - earth + 4, true, m.age, m.female, 0, false, z, false, now, &at);
	} else if (!m.ok)
		nothing = true;
	else {
		const PoseModel::Mover who = MoverOf(m.age, m.female);
		const int rate = SkeletalCreature::creatureFrameRate();
		const std::string what = fmt::format("{}/{}/{}/{}/{}", (int)shown.move, who.style, who.power, who.rest, rate);
		auto it = m.films.find(what);
		if (it == m.films.end())
			it = m.films.emplace(what, m.body->film(shown.move, who, rate)).first;
		const PoseModel::Film& f = it->second;
		const int n = (int)f.moments.size();
		const double rounds = now / f.seconds;
		const float through = (float)(rounds - std::floor(rounds));
		const int k = std::clamp((int)(through * n), 0, n - 1);
		const auto& moment = f.moments[k];
		// The view goes along with them at their average pace: what they do
		// against that, faster after a kick, shows. The room is what all of
		// it needs, so that nothing jumps (owner, 2026-12-24).
		auto seenFrom = [&](int i) { return ImVec2(f.goneX * i / n, f.goneY * i / n); };
		ImVec4 r(1e6f, 1e6f, -1e6f, -1e6f);
		for (int i = 0; i < n; i++) {
			const auto& q = f.moments[i];
			const ImVec2 o = ImVec2(q.x - q.midX, q.y - q.midY) - seenFrom(i);
			for (auto& d : q.parts)
				r.x = std::min(r.x, o.x + d.x), r.y = std::min(r.y, o.y + d.y), r.z = std::max(r.z, o.x + d.x + d.image->width), r.w = std::max(r.w, o.y + d.y + d.image->height);
		}
		if (f.hasGround)
			r.w = std::max(r.w, f.ground + 8);
		z = std::min({z, (size.x - 8) / std::max(1.0f, r.z - r.x), (b.y - a.y - 6) / std::max(1.0f, r.w - r.y)});
		z = std::max(0.5f, std::floor(z * 4) / 4);
		const ImVec2 view = seenFrom(k);
		const ImVec2 mid((a.x + b.x) / 2 - (r.x + r.z) / 2 * z, (a.y + b.y) / 2 - (r.y + r.w) / 2 * z);
		auto screen = [&](float x, float y) { return ImVec2(std::floor(mid.x + (x - view.x) * z), std::floor(mid.y + (y - view.y) * z)); };
		dl->PushClipRect(a, b, true);
		// what is round them
		const ImVec2 gone((float)(std::floor(rounds) * f.goneX) + view.x, (float)(std::floor(rounds) * f.goneY) + view.y);
		const float surface = f.hasSurface ? screen(0, f.surface).y : b.y;
		if (f.hasSurface) {
			dl->AddRectFilled(ImVec2(a.x, surface), b, WATER);
			dl->PushClipRect(ImVec2(a.x, surface), b, true);
			Drift(dl, ImVec2(a.x, surface), b, gone, z, true);
			dl->PopClipRect();
			dl->AddLine(ImVec2(a.x, surface), ImVec2(b.x, surface), LINE, 2);
		} else
			Drift(dl, a, b, gone, z, shown.where == Animation::WATER);
		if (f.hasGround)
			dl->AddRectFilled(ImVec2(std::max(a.x, screen(f.edge, 0).x), screen(0, f.ground).y), b, EARTH);
		auto ripples = [&](bool before) {
			dl->PushClipRect(a, ImVec2(f.hasGround ? std::min(b.x, screen(f.edge, 0).x) : b.x, b.y), true);
			for (auto& q : f.ripples)
				for (int round = 0; round < (f.cut ? 1 : 2); round++)
					Ripple(dl, screen(q.x - round * f.goneX, f.surface), through * f.seconds - q.at + round * f.seconds, q.size, z, before);
			dl->PopClipRect();
		};
		ripples(false);
		// them; what is under water, in the water's colour (not while the joints are looked at)
		const std::vector<Placed> parts = Take(m, moment.parts);
		int ox = 0, oy = 0;
		Pic painted = PaintParts(parts, &ox, &oy);
		const float px = moment.x - moment.midX, py = moment.y - moment.midY;
		if (!joints && (f.hasSurface || shown.where == Animation::WATER)) {
			RenderOptions tint;
			SkeletalCreature::underWaterTint(shown.where == Animation::WATER ? 0.15f : 0.0f, tint);
			for (int y = 0; y < painted.h; y++)
				if (shown.where == Animation::WATER || py + oy + y >= f.surface)
					for (int x = 0; x < painted.w; x++) {
						uint8_t* q = painted.at(x, y);
						q[0] = (uint8_t)(q[0] * tint.tintr / 255), q[1] = (uint8_t)(q[1] * tint.tintg / 255), q[2] = (uint8_t)(q[2] * tint.tintb / 255);
					}
		}
		// (one texture, made again as the picture changes)
		static std::string last;
		static int gen = 0;
		if (const std::string is = fmt::format("{}/{}/{}/{}/{}/{}", what, m.gen, m.age, (int)m.female, (int)joints, k); is != last)
			last = is, gen++;
		const Tex& t = TexOf("whole", painted, gen);
		const ImVec2 corner = screen(px + ox, py + oy);
		if (t.t)
			dl->AddImage(t.t.as<ImTextureID>(), corner, corner + ImVec2(t.w * z, t.h * z));
		ripples(true);
		dl->PopClipRect();
		for (auto& p : parts)
			if (p.part)
				at.push_back({p.part, corner + ImVec2((p.jx - ox + 0.5f) * z, (p.jy - oy + 0.5f) * z)});
	}
	if (nothing)
		PaintText(dl, a + ImVec2(8, 8), IM_COL32(220, 220, 220, 255), shown.where == Animation::GROUND ? "No body or head to show." : "Open a world to see this.", b.x - a.x - 16);
	for (auto& [part, p] : at) {
		const bool loose = s_check.poses.count({shown.name, part}) > 0;
		if (joints)
			dl->AddCircleFilled(p, std::max(2.5f, z * 0.8f), loose ? IM_COL32(236, 176, 74, 255) : GOLD);
		if (loose)
			dl->AddCircle(p, std::max(14.0f, z * 5), IM_COL32(236, 176, 74, 255), 0, 2.5f);
	}
	dl->AddRect(a, b, IM_COL32(60, 64, 76, 255));
}

} // namespace

float JointCheck(std::vector<Gap>& gaps) {
	if (s_check.gen != s_gen) {
		s_check = Check();
		s_check.gen = s_gen;
	}
	if (s_check.next < 14) {
		// (the age and sex shown first, then the rest, one a frame)
		int k = (s_check.next + s_age * 2 + (int)s_previewFemale) % 14;
		CheckOne(k / 2, k % 2 != 0);
		s_check.next++;
	}
	gaps.clear();
	for (auto& [part, g] : s_check.worst)
		if (g.px > 0)
			gaps.push_back(g);
	return s_check.next / 14.0f;
}

// Moves a joint that lies outside its drawing to the nearest point inside
// it, in every drawing of the part where it does (as far in as the gap is
// wide, and a pixel more, as the game sees it).
void NudgeJoint(const Gap& g) {
	Change();
	bool moved = false;
	std::vector<std::tuple<int, int, View*, bool>> all; // (the females' own too)
	for (auto& [age, views] : s_proj.parts[g.fixPart].ages)
		for (auto& [key, v] : views)
			all.push_back({age, key, &v, false});
	for (auto& [age, views] : s_proj.hers[g.fixPart].ages)
		for (auto& [key, v] : views)
			all.push_back({age, key, &v, true});
	for (auto& [age, key, view, female] : all) {
		View& v = *view;
		if (g.fixJoint >= (int)v.joints.size() || !v.joints[g.fixJoint].set())
			continue;
		const Pic& p = ViewPic(v);
		Pt& j = v.joints[g.fixJoint];
		double cx = 0, cy = 0, n = 0;
		float nx = 0, ny = 0, best = 1e9f;
		for (int y = 0; y < p.h; y++)
			for (int x = 0; x < p.w; x++)
				if (p.at(x, y)[3] >= 128) {
					cx += x, cy += y, n++;
					const float d = std::hypot(x - j.x, y - j.y);
					if (d < best)
						best = d, nx = (float)x, ny = (float)y;
				}
		if (n < 1)
			continue;
		cx /= n, cy /= n;
		const float k = std::max(0.01f, SizeScale(g.fixPart, age, female));
		// (inside already: toward the middle, by the gap)
		const bool outside = best > 0.75f;
		const float fromX = outside ? nx : j.x, fromY = outside ? ny : j.y;
		if (outside && best * k > 4) {
			// (well away from its drawing: where the Builder would have put it)
			const std::vector<Pt> guess = GuessJoints(g.fixPart, p, key);
			if (g.fixJoint < (int)guess.size() && guess[g.fixJoint].set()) {
				j = guess[g.fixJoint], moved = true;
				continue;
			}
		}
		const float far = std::hypot((float)cx - fromX, (float)cy - fromY), in = std::min(far * 0.5f, (outside ? 1.5f : g.px + 1.0f) / k);
		if (far > 0.01f)
			j = {fromX + ((float)cx - fromX) / far * in, fromY + ((float)cy - fromY) / far * in}, moved = true;
	}
	Changed();
	s_message = moved ? fmt::format("Moved the {}'s joint \"{}\" in. Undo puts it back.", PARTS[g.fixPart].name, PARTS[g.fixPart].joints[g.fixJoint]) : "There was nothing to move.";
}

void WholeCreature() {
	static bool joints = false, play = true;
	const auto loose = [](const Animation& c) { return std::any_of(s_check.poses.begin(), s_check.poses.end(), [&](auto& g) { return g.first.first == c.name; }); };
	const ImVec4 AMBER(0.93f, 0.69f, 0.29f, 1);
	{
		const auto all = Animations(s_age, s_previewFemale);
		const Animation& now = Chosen(all);
		ImGui::AlignTextToFramePadding();
		Heading("Animation");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(std::min(230.0f, ImGui::GetContentRegionAvail().x));
		const bool amber = loose(now);
		if (amber)
			ImGui::PushStyleColor(ImGuiCol_Text, AMBER);
		const bool open = ImGui::BeginCombo("##animation", now.name.c_str(), ImGuiComboFlags_HeightLargest);
		if (amber)
			ImGui::PopStyleColor();
		if (open) {
			const char* group = "";
			for (auto& c : all) {
				if (std::string(group) != c.group())
					ImGui::SeparatorText(group = c.group());
				const bool l = loose(c), chosen = &c == &now;
				if (l)
					ImGui::PushStyleColor(ImGuiCol_Text, AMBER);
				if (ImGui::Selectable(fmt::format("{}{}###{}", c.name, l ? " (loose joint)" : "", c.name).c_str(), chosen))
					s_animation = c.name;
				if (l)
					ImGui::PopStyleColor();
				if (chosen)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
	}
	Along(ImGui::CalcTextSize("Age").x + ImGui::GetStyle().ItemSpacing.x + ButtonWidth(AGES[0]), 24);
	ImGui::AlignTextToFramePadding();
	Heading("Age");
	for (int age = 0; age < 7; age++) {
		Along(ButtonWidth(AGES[age]));
		if (Choice(fmt::format("{}##wage", AGES[age]).c_str(), age == s_age))
			s_age = age;
	}
	Along(CheckWidth("Joints"), 24);
	ImGui::Checkbox("Joints", &joints);
	Along(CheckWidth("Play"));
	ImGui::Checkbox("Play", &play);

	static Model model;
	MakeModel(model, s_age, s_previewFemale);
	std::vector<Gap> gaps;
	const float done = JointCheck(gaps);

	const ImVec2 room = ImGui::GetContentRegionAvail();
	const float gap = ImGui::GetStyle().ItemSpacing.x, side = std::clamp(room.x * 0.21f, 230.0f, 340.0f);
	// (held where they are while not playing)
	static double now = 0;
	if (play)
		now += ImGui::GetIO().DeltaTime;
	const auto all = Animations(s_age, s_previewFemale);
	DrawAnimation(Chosen(all), model, ImVec2(std::max(120.0f, room.x - side - gap), std::max(120.0f, room.y)), joints, now);
	ImGui::SameLine();

	BeginPanel("joints", ImVec2(0, 0), ImGuiChildFlags_Borders);
	Heading("Joints, checked in every pose");
	if (done < 1)
		Hint(fmt::format("Checking every age and both sexes: {:.0f}%", done * 100).c_str());
	else
		Hint("Walking, swimming, and flying, at 7 ages, both sexes.");
	int drawn = 0;
	for (int i = 0; i < 14; i++)
		drawn += UsesDrawing(i, s_previewFemale);
	bool changed = false;
	for (auto& g : gaps) {
		ImGui::PushID(g.part);
		ImGui::TextColored(ImVec4(0.93f, 0.69f, 0.29f, 1), "%s", PARTS[g.part].name);
		ImGui::PushTextWrapPos(0);
		ImGui::Text("%d px gap at the %s. Widest: %s (%s, %s). Joint to look at: %s, %s.", g.px, PARTS[g.part].joints[0], g.pose.c_str(), g.female ? "female" : "male", AGES[g.age],
			PARTS[g.fixPart].name, PARTS[g.fixPart].joints[g.fixJoint]);
		ImGui::PopTextWrapPos();
		if (ImGui::Button("Move it in"))
			NudgeJoint(g), changed = true;
		Along(ButtonWidth("Show"));
		if (ImGui::Button("Show"))
			s_age = g.age, s_previewFemale = g.female, s_animation = g.pose, joints = true;
		Along(ButtonWidth("Go to the drawing"));
		if (ImGui::Button("Go to the drawing")) {
			s_part = g.fixPart, s_joint = g.fixJoint, s_key = 0, s_whole = false, s_previewFemale = g.female;
			if (const int from = SourceAge(PartOf(s_part, g.female), s_age); from >= 0)
				s_age = from;
		}
		ImGui::PopID();
		if (changed)
			break;
	}
	for (int i : {12, 11}) {
		const Part pt = PartOf(i, s_previewFemale);
		const int from = SourceAge(pt, s_age);
		if (!pt.drawEach || from < 0 || pt.ages.at(from).count(0))
			continue;
		ImGui::PushID(100 + i);
		ImGui::TextColored(ImVec4(0.93f, 0.69f, 0.29f, 1), "%s", PARTS[i].name);
		ImGui::TextWrapped("Bend 1 is not drawn. Swimming and flying use it all the time, so the nearest bend is turned to fit.");
		if (ImGui::Button("Draw bend 1"))
			s_part = i, s_key = 0, s_joint = 0, s_age = from, s_whole = false;
		ImGui::PopID();
	}
	if (done >= 1 && gaps.empty())
		ImGui::TextColored(ImColor(GREEN), drawn || std::any_of(std::begin(s_proj.parts), std::end(s_proj.parts), [](auto& p) { return p.from != NOT_TAKEN; }) || std::any_of(std::begin(s_proj.hers), std::end(s_proj.hers), [](auto& h) { return h.any(); }) ? "No gaps in any pose." : "Nothing drawn yet: this is the reference breed.");
	else if (done >= 1)
		ImGui::TextDisabled("The other %d parts: no gaps.", 14 - (int)gaps.size());
	ImGui::Spacing();
	ImGui::Separator();
	Heading("Wings");
	static const char* const what[4] = {"They stay on the ground. (Shown here as they would fly without wings.)", "They hover, then fly arms ahead.", "Draw the wings on the body's pictures.",
		"The arms' pictures are the wings; the game beats them."};
	for (int st = 0; st < 4; st++) {
		if (ImGui::RadioButton(st == 0 ? "Cannot fly" : Flight::styleName(st), s_proj.traits.flight == st) && s_proj.traits.flight != st) {
			Change();
			s_proj.traits.flight = st;
			Changed();
		}
		Hint(what[st]);
	}
	ImGui::EndChild();
}

} // namespace Openc2eImgui::Builder
