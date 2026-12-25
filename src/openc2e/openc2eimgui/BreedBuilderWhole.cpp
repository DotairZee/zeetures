// The Breed Builder's Whole creature view: the breed walking, swimming and
// flying, and every joint checked for gaps. The poses are the game's own
// (creatures/PoseModel.h): it swims and flies with a breed's pictures turned
// by quarters, so a joint that looks right standing can come apart there.

#include "BreedBuilderInternal.h"
#include "ImGuiUtils.h"
#include "creatures/Flight.h"
#include "creatures/FlyPoses.h"
#include "creatures/PoseModel.h"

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
	std::map<std::pair<int, unsigned int>, Pic> pics; // (as drawn, turned ones too)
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
		auto it = m.pics.find({d.part, d.frame});
		if (it == m.pics.end())
			it = m.pics.emplace(std::make_pair(d.part, d.frame), FromImage(*d.image)).first;
		Placed p;
		p.part = d.part, p.frame = (int)d.frame, p.pic = &it->second;
		p.x = d.x, p.y = d.y, p.jx = d.jointX, p.jy = d.jointY;
		out.push_back(p);
	}
	return out;
}

// ---- the poses --------------------------------------------------------------------------

struct PoseRef {
	enum { WALKING, SURFACE, UNDER, CLIMBING, FLYING } kind = WALKING;
	int n = 0;
	float pitch = 0;
};

std::vector<Placed> Posed(Model& m, const PoseRef& p) {
	switch (p.kind) {
		case PoseRef::WALKING: {
			const auto& w = WalkPoses(m.age, m.female);
			return PlaceParts(m.age, m.female, w[p.n % w.size()]);
		}
		case PoseRef::SURFACE: return m.ok ? Take(m, m.body->swim(true, p.n, 0)) : std::vector<Placed>();
		case PoseRef::UNDER: return m.ok ? Take(m, m.body->swim(false, p.n, p.pitch)) : std::vector<Placed>();
		case PoseRef::CLIMBING: return m.ok ? Take(m, m.body->swim(true, 0, 0, p.n)) : std::vector<Placed>();
		case PoseRef::FLYING: return m.ok ? Take(m, m.body->fly(p.n)) : std::vector<Placed>();
	}
	return {};
}

struct Card {
	std::string name;
	enum { GROUND, SURFACE, WATER, LEDGE, AIR } where;
	std::vector<PoseRef> poses; // in turn while playing; the first when not
	float seconds; // each pose
};

std::vector<Card> Cards(int flight, int steps) { // (steps: the poses in their walk)
	using namespace FlyPoses;
	auto fly = [](std::vector<int> which) {
		std::vector<PoseRef> v;
		for (int w : which)
			v.push_back({PoseRef::FLYING, w, 0});
		return v;
	};
	std::vector<Card> c = {
		{"Walking", Card::GROUND, {}, 0.28f},
		{"Paddling at the surface", Card::SURFACE, {{PoseRef::SURFACE, 0}, {PoseRef::SURFACE, 1}, {PoseRef::SURFACE, 2}, {PoseRef::SURFACE, 3}}, 0.32f},
		{"Under water: the stroke", Card::WATER, {{PoseRef::UNDER, 2}, {PoseRef::UNDER, 3}, {PoseRef::UNDER, 4}, {PoseRef::UNDER, 0}, {PoseRef::UNDER, 1}}, 0.3f},
		{"Under water: diving", Card::WATER, {{PoseRef::UNDER, 0, 45}, {PoseRef::UNDER, 1, 45}, {PoseRef::UNDER, 2, 45}, {PoseRef::UNDER, 3, 45}, {PoseRef::UNDER, 4, 45}}, 0.3f},
		{"Climbing out", Card::LEDGE, {{PoseRef::CLIMBING, 1}, {PoseRef::CLIMBING, 2}, {PoseRef::CLIMBING, 3}}, 0.6f},
	};
	for (int i = 0; i < steps; i++)
		c[0].poses.push_back({PoseRef::WALKING, i});
	if (flight == Flight::BODY_WINGS) {
		c.push_back({"Hanging in the air", Card::AIR, fly({HANG, HANG_FWD, HANG, HANG_BACK}), 0.35f});
		c.push_back({"Setting off", Card::AIR, fly({HANG_FWD, HANG}), 0.5f});
		c.push_back({"Coming down", Card::AIR, fly({FLARE, HANG}), 0.6f});
	} else if (flight == Flight::ARM_WINGS) {
		c.push_back({"Hovering", Card::AIR, fly({BEAT_UP, BEAT_MID, BEAT_DOWN, BEAT_MID}), 0.16f});
		c.push_back({"Climbing in the air", Card::AIR, fly({STROKE_UP, STROKE_MID, STROKE_DOWN, STROKE_MID}), 0.18f});
		c.push_back({"Flying level", Card::AIR, fly({ROW_FWD, ROW_MID, ROW_BACK, ROW_UNDER}), 0.2f});
	} else {
		c.push_back({"Hovering", Card::AIR, fly({HOVER, HOVER2}), 0.6f});
		c.push_back({"Climbing in the air", Card::AIR, fly({LEAN, HOVER}), 0.8f});
		c.push_back({"Flying level", Card::AIR, fly({SUPER, DRIFT1, SUPER, DRIFT3}), 0.8f});
	}
	return c;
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
	std::vector<Card> cards;
	for (int style : {(int)Flight::WINGLESS, (int)Flight::BODY_WINGS, (int)Flight::ARM_WINGS})
		if (s_proj.traits.flight == style || (s_proj.traits.flight == 0 && style == Flight::WINGLESS) || style == Flight::WINGLESS)
			for (auto& c : Cards(style, (int)WalkPoses(age, female).size()))
				if (std::none_of(cards.begin(), cards.end(), [&](const Card& o) { return o.name == c.name && o.poses.size() == c.poses.size() && o.poses[0].n == c.poses[0].n; }))
					cards.push_back(c);
	for (auto& card : cards)
		for (auto& pose : card.poses)
			Gaps(Posed(m, pose), fields, [&](const Placed& p, const Placed& above, float gap) {
				if (gap < LOOSE || (!UsesDrawing(p.part, female) && !UsesDrawing(above.part, female)))
					return;
				int& here = s_check.poses[{card.name, p.part}];
				here = std::max(here, (int)std::lround(gap));
				Gap& g = s_check.worst[p.part];
				if ((int)std::lround(gap) <= g.px)
					return;
				g.part = p.part, g.px = (int)std::lround(gap), g.pose = card.name, g.age = age, g.female = female;
				// whose joint lies outside its own drawing, and by more
				const float own = FieldOf(fields, p).at(p.jx - p.x, p.jy - p.y), up = FieldOf(fields, above).at(p.jx - above.x, p.jy - above.y);
				const bool mine = (own >= up || !UsesDrawing(above.part, female)) && UsesDrawing(p.part, female);
				g.fixPart = mine ? p.part : above.part;
				g.fixJoint = mine ? 0 : above.part == 0 ? PARTS[p.part].order : 1;
			});
}

// ---- drawing ------------------------------------------------------------------------------

void DrawCard(const Card& card, Model& m, ImVec2 size, bool joints, bool play) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 a = ImGui::GetCursorScreenPos(), b = a + size;
	ImGui::Dummy(size);
	const float label = 24;
	const ImU32 AIR = IM_COL32(64, 86, 116, 255), WATER = IM_COL32(32, 66, 94, 255), LINE = IM_COL32(150, 210, 236, 255);
	const ImVec2 pb(b.x, b.y - label);
	const float mid = a.y + (pb.y - a.y) * 0.5f;
	dl->AddRectFilled(a, pb, card.where == Card::GROUND ? IM_COL32(38, 52, 44, 255) : card.where == Card::WATER ? WATER : AIR);
	if (card.where == Card::GROUND)
		dl->AddRectFilled(ImVec2(a.x, pb.y - 18), pb, IM_COL32(84, 70, 52, 255));
	if (card.where == Card::SURFACE || card.where == Card::LEDGE) {
		dl->AddRectFilled(ImVec2(a.x, mid), pb, WATER);
		dl->AddLine(ImVec2(a.x, mid), ImVec2(b.x, mid), LINE, 2);
	}
	dl->AddRectFilled(ImVec2(a.x, pb.y), b, IM_COL32(27, 28, 33, 255));
	const int step = play ? (int)(ImGui::GetTime() / card.seconds) % (int)card.poses.size() : 0;
	const std::vector<Placed> parts = Posed(m, card.poses[step]);
	const bool gaps = std::any_of(s_check.poses.begin(), s_check.poses.end(), [&](auto& g) { return g.first.first == card.name; });
	if (parts.empty()) {
		PaintText(dl, a + ImVec2(8, 8), IM_COL32(220, 220, 220, 255), card.where == Card::GROUND ? "No body or head to show." : "Open a world to see this.", b.x - a.x - 16);
	} else if (card.where == Card::GROUND && play && !joints && !gaps) {
		DrawWalker(dl, a, pb, pb.y - 14, true, m.age, m.female, 0, false, std::max(1.0f, std::floor(std::min((size.x - 20) / 110.0f, (pb.y - a.y - 20) / 100.0f) * 2) / 2));
	} else {
		int ox = 0, oy = 0;
		const std::string key = fmt::format("whole/{}/{}/{}/{}/{}/{}", (int)card.poses[step].kind, card.poses[step].n, (int)card.poses[step].pitch, m.age, (int)m.female, s_proj.traits.flight);
		const Pic painted = PaintParts(parts, &ox, &oy);
		const Tex& t = TexOf(key, painted, s_gen);
		// the room all of its poses need, from the middle of the body: one
		// place and size for them all, so that nothing jumps from one to the
		// next (owner, 2026-12-24)
		auto middle = [](const std::vector<Placed>& ps) {
			for (auto& p : ps)
				if (p.part == 0)
					return ImVec2(p.x + p.pic->w / 2.0f, p.y + p.pic->h / 2.0f);
			return ImVec2(0, 0);
		};
		static std::map<std::string, ImVec4> rooms;
		static int roomsFor = -1;
		if (roomsFor != s_gen)
			roomsFor = s_gen, rooms.clear();
		auto [room, first] = rooms.emplace(fmt::format("{}/{}/{}/{}/{}", card.name, m.age, (int)m.female, s_proj.traits.flight, card.poses.size()), ImVec4(1e6f, 1e6f, -1e6f, -1e6f));
		ImVec4& r = room->second;
		if (first)
			for (auto& pose : card.poses) {
				const auto ps = Posed(m, pose);
				const ImVec2 c = middle(ps);
				for (auto& p : ps)
					r.x = std::min(r.x, p.x - c.x), r.y = std::min(r.y, p.y - c.y), r.z = std::max(r.z, p.x + p.pic->w - c.x), r.w = std::max(r.w, p.y + p.pic->h - c.y);
			}
		// one size for every card, so they compare
		float z = std::min((size.x - 20) / 110.0f, (pb.y - a.y - 20) / 100.0f);
		z = std::max(1.0f, std::floor(z * 2) / 2);
		z = std::min({z, (size.x - 8) / std::max(1.0f, r.z - r.x), (pb.y - a.y - 6) / std::max(1.0f, r.w - r.y)});
		const ImVec2 c = middle(parts);
		ImVec2 corner(std::floor((a.x + b.x) / 2 + (ox - c.x - (r.x + r.z) / 2) * z), 0);
		corner.y = card.where == Card::GROUND ? pb.y - 14 - t.h * z : std::floor((a.y + pb.y) / 2 + (oy - c.y - (r.y + r.w) / 2) * z);
		if (t.t)
			dl->AddImage(t.t.as<ImTextureID>(), corner, corner + ImVec2(t.w * z, t.h * z));
		for (auto& p : parts) {
			if (p.part == 0)
				continue;
			const ImVec2 at = corner + ImVec2((p.jx - ox + 0.5f) * z, (p.jy - oy + 0.5f) * z);
			const bool loose = s_check.poses.count({card.name, p.part}) > 0;
			if (joints)
				dl->AddCircleFilled(at, 2.5f, loose ? IM_COL32(236, 176, 74, 255) : GOLD);
			if (loose)
				dl->AddCircle(at, 14, IM_COL32(236, 176, 74, 255), 0, 2.5f);
		}
	}
	dl->AddText(ImVec2(a.x + 8, pb.y + 4), gaps ? GOLD : IM_COL32(225, 225, 225, 255), card.name.c_str());
	dl->AddCircleFilled(ImVec2(b.x - 14, pb.y + 12), 5, gaps ? IM_COL32(236, 176, 74, 255) : GREEN);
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
	const float side = std::clamp(room.x * 0.27f, 230.0f, 340.0f);
	const int across = std::clamp((int)((room.x - side - 40) / 196), 1, 4); // (each wide enough for its name)
	const float cw = std::floor((room.x - side - 40 - (across < 4 ? ImGui::GetStyle().ScrollbarSize : 0)) / across), ch = std::clamp(std::floor((room.y - 14) / 2), 150.0f, 330.0f);
	BeginPanel("cards", ImVec2(room.x - side - 10, 0));
	auto cards = Cards(s_proj.traits.flight, (int)WalkPoses(s_age, s_previewFemale).size());
	for (size_t i = 0; i < cards.size(); i++) {
		if (i % across)
			ImGui::SameLine();
		DrawCard(cards[i], model, ImVec2(cw, ch), joints, play);
	}
	ImGui::EndChild();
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
			s_age = g.age, s_previewFemale = g.female, joints = true;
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
