// How the Breed Builder shows a breed walking and standing (owner,
// 2026-12-24: "the walk animation in both the wizard and advanced seems
// off"). It is the walk the game itself would give them: the poses of the
// gait in the breed's own genome for the age and sex shown, at that age's
// pace, one foot kept planted on the ground from each pose to the next, and
// the poses between drawn as the game draws them (SmoothMovement.cpp). The
// creature stays in the middle of its box and the ground goes by under it.
//
// (Before, it was four poses made up here, and each picture was centered by
// its own width: the feet slid, and the body jumped to and fro.)

#include "BreedBuilderInternal.h"
#include "ImGuiUtils.h"
#include "creatures/SkeletalCreature.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <fstream>
#include <utility>

namespace Openc2eImgui::Builder {

namespace {

const float PI = 3.14159265f;
const float SHORT_BONE = 4, MOST_TURN = 100 * PI / 180, EVEN = 0.7f; // (as SmoothMovement.cpp has them)
const float STEP_SECONDS = 0.2f; // a pose every other tick, ten ticks a second
const int LEG[2][3] = {{2, 7, 11}, {3, 8, 12}}; // far and near: thigh, shin, foot

float Wrapped(float a) {
	while (a > PI)
		a -= 2 * PI;
	while (a < -PI)
		a += 2 * PI;
	return a;
}

// the breed's pictures and joints at one age and sex
struct Set {
	const std::vector<Pic>* pics[14] = {};
	const std::vector<std::vector<Pt>>* joints[14] = {};
	bool ok = false, female = false;
	int age = 0;

	Set(int age, bool female)
		: female(female), age(age) {
		for (int i = 0; i < 14; i++)
			if (!ShownPart(i, age, female, pics[i], joints[i]) || joints[i]->size() < 10 || pics[i]->size() < 10)
				pics[i] = nullptr;
		ok = pics[0] && pics[1];
	}
	// where a part's joint is from its own (a body's: from the neck)
	Pt off(int part, int id, int picture) const {
		const auto& j = (*joints[part])[picture];
		if (id >= (int)j.size() || j.empty())
			return {0, 0};
		return {std::round(j[id].x) - std::round(j[0].x), std::round(j[id].y) - std::round(j[0].y)};
	}
	// ... at a pose between two of its pictures
	Pt between(int part, int id, float p) const {
		const int a = (int)std::floor(p), b = (int)std::ceil(p);
		const Pt pa = off(part, id, a);
		if (a == b)
			return pa;
		const Pt pb = off(part, id, b);
		const float t = p - a, ra = std::hypot(pa.x, pa.y), rb = std::hypot(pb.x, pb.y);
		const float from = std::atan2(pa.y, pa.x), by = Wrapped(std::atan2(pb.y, pb.x) - from);
		if (ra < 1 || rb < 1 || std::fabs(by) > MOST_TURN)
			return {pa.x + (pb.x - pa.x) * t, pa.y + (pb.y - pa.y) * t};
		const float r = ra + (rb - ra) * t;
		return {r * std::cos(from + by * t), r * std::sin(from + by * t)};
	}
	// how far its nearest picture is turned to stand at that pose
	float turn(int part, float p) const {
		const int a = (int)std::floor(p), b = (int)std::ceil(p);
		if (a == b)
			return 0;
		auto line = [&](int q, float& angle) {
			Pt v = off(part, 1, q);
			if (part == 0) {
				const Pt u = off(0, 2, q);
				v = {-(v.x + u.x) / 2, -(v.y + u.y) / 2};
			}
			angle = std::atan2(v.y, v.x);
			return std::hypot(v.x, v.y) >= SHORT_BONE;
		};
		float aa, ab;
		if (!line(a, aa) || !line(b, ab))
			return 0;
		const float by = Wrapped(ab - aa);
		return std::fabs(by) > MOST_TURN ? 0 : by * (p - std::floor(p + 0.5f));
	}
};

using Pose = std::array<float, 14>; // each part's picture (between two: a fraction)

Pose PoseOf(const std::string& s) {
	Pose p{};
	for (int i = 0; i < 14; i++)
		p[LOOKUP[i]] = (float)(s[1 + i] == '4' ? 8 : s[1 + i] - '0');
	return p;
}

// every part's joint, from the neck
std::array<Pt, 14> Joints(const Set& set, const Pose& p) {
	std::array<Pt, 14> at{};
	for (int i = 1; i < 14; i++) {
		const int par = PARTS[i].parent;
		if (!set.pics[par])
			continue;
		const Pt o = set.between(par, par == 0 ? PARTS[i].order : 1, p[par]);
		at[i] = {at[par].x + o.x, at[par].y + o.y};
	}
	return at;
}

Pt FootOf(const Set& set, const Pose& p, int leg) {
	const int foot = LEG[leg][2];
	const Pt at = Joints(set, p)[foot], end = set.pics[foot] ? set.between(foot, 1, p[foot]) : Pt{0, 0};
	return {at.x + end.x, at.y + end.y};
}

// a picture of them in a pose, their neck at (nx, ny); its corner is in x and y
struct Shot {
	Pic pic;
	int x = 0, y = 0;
	std::vector<std::pair<int, Pt>> joints; // each part's, from the picture's corner
	std::vector<uint8_t> whose; // (WalkerMap)
};
// which part each pixel of it shows (parts as PaintParts was given them; each
// one's own joint at `own`, and its picture turned by `turned`)
struct Turned {
	Pt own;
	float turned = 0;
};
std::vector<uint8_t> WhoseOf(const Set& set, const std::vector<Placed>& parts, const std::vector<Turned>& lie, const Shot& s, float lx, float ly) {
	std::vector<uint8_t> out((size_t)s.pic.w * s.pic.h, 0);
	for (size_t i = 0; i < parts.size(); i++) {
		const Placed& p = parts[i];
		const auto& j = (*set.joints[p.part])[p.frame % 10];
		float end = 1, a = 0, l = 0;
		if (HandOn(p.part) >= 0 && Direction(p.part, j, a, l))
			for (int y = 0; y < p.pic->h; y++)
				for (int x = 0; x < p.pic->w; x++)
					if (p.pic->at(x, y)[3] >= 128)
						end = std::max(end, (x - lie[i].own.x) * std::cos(a + lie[i].turned) + (y - lie[i].own.y) * std::sin(a + lie[i].turned));
		for (int y = 0; y < p.pic->h; y++)
			for (int x = 0; x < p.pic->w; x++)
				if (p.pic->at(x, y)[3] >= 128)
					if (const int xx = p.x - (int)lx + x, yy = p.y - (int)ly + y; xx >= 0 && yy >= 0 && xx < s.pic.w && yy < s.pic.h)
						out[(size_t)yy * s.pic.w + xx] = (uint8_t)(1 + AreaAt(p.part, set.age, set.female, j, lie[i].turned, {x - lie[i].own.x, y - lie[i].own.y}, end));
	}
	return out;
}
// (in the steps, a baby in the colours the game gives them)
void AsAged(Pic& pic, int age) {
	if (float share, lift; !pic.empty() && AgeTint(age, &s_proj.traits, share, lift))
		pic = FromImage(ImageUtils::Mute(ToImage(pic), share, lift));
}
Shot Take(const Set& set, const Pose& p, float nx, float ny, int expression, bool shut, bool grey) {
	const auto at = Joints(set, p);
	std::array<Pic, 14> made;
	std::vector<Placed> parts;
	std::vector<Turned> lie;
	const int ox = (int)std::lround(nx), oy = (int)std::lround(ny);
	for (int i : ZORDER[0]) {
		if (!set.pics[i])
			continue;
		const int picture = (int)std::floor(p[i] + 0.5f);
		const int frame = picture + (i == 1 ? FaceBase(expression, shut) : 0);
		if (frame >= (int)set.pics[i]->size())
			continue;
		Pt own = (*set.joints[i])[picture][0];
		own = {std::round(own.x), std::round(own.y)};
		Placed q;
		q.part = i, q.frame = frame, q.pic = &(*set.pics[i])[frame];
		float turned = 0;
		if (const float turn = set.turn(i, p[i]); std::fabs(turn) > 0.04f) {
			turned = turn;
			std::vector<Pt> j = {own};
			made[i] = RotatePic(*q.pic, turn, own, j);
			q.pic = &made[i], own = j[0];
		}
		if (grey && !Mine(i, set.female))
			made[i] = Grey(*q.pic), q.pic = &made[i];
		q.x = ox + (int)std::lround(at[i].x - own.x), q.y = oy + (int)std::lround(at[i].y - own.y);
		parts.push_back(q);
		lie.push_back({own, turned});
	}
	Shot s;
	s.pic = PaintParts(parts, &s.x, &s.y);
	s.whose = WhoseOf(set, parts, lie, s, (float)s.x, (float)s.y);
	for (auto& q : parts)
		if (q.part)
			s.joints.push_back({q.part, {ox + at[q.part].x - s.x, oy + at[q.part].y - s.y}});
	if (grey)
		AsAged(s.pic, set.age);
	return s;
}

struct Film {
	std::vector<Shot> shots; // of one cycle
	float seconds = 1, gone = 0; // how long it lasts, and how far it takes them
	int lx = 0, ly = 0, hx = 0, hy = 0; // the room they need, from their neck and the ground
	float body = 0; // (turned: MakeTurned)
	int id = 0; // (its pictures' generation)
};

void Fit(Film& f) {
	f.lx = f.ly = 1 << 20, f.hx = f.hy = -(1 << 20);
	for (auto& s : f.shots)
		f.lx = std::min(f.lx, s.x), f.ly = std::min(f.ly, s.y), f.hx = std::max(f.hx, s.x + s.pic.w), f.hy = std::max(f.hy, s.y + s.pic.h);
}

Film MakeWalk(int age, bool female, int expression, bool shut, bool grey) {
	Film f;
	f.seconds = STEP_SECONDS;
	const Set set(age, female);
	if (!set.ok)
		return f;
	std::vector<Pose> poses;
	for (auto& s : WalkPoses(age, female))
		poses.push_back(PoseOf(s));
	const int n = (int)poses.size();
	const WalkSteps w = StepsOf([&] {
		std::vector<std::array<Pt, 2>> feet;
		for (auto& p : poses)
			feet.push_back({FootOf(set, p, 0), FootOf(set, p, 1)});
		return feet;
	}());
	// (as often between poses as the player has creatures drawn: View >
	// Creature Frame Rate, which counts from the game's own five a second)
	const int between = std::clamp(SkeletalCreature::creatureFrameRate() / 5, 1, 6);
	f.seconds = n * STEP_SECONDS / std::max(0.2f, SkeletalCreature::stagePace(age));
	f.gone = w.gone;
	float at = 0;
	for (int i = 0; i < n; i++) {
		const int next = (i + 1) % n, foot = w.planted[i], before = w.planted[(i + n - 1) % n];
		const Pt from = FootOf(set, poses[i], foot);
		// (the foot coming down is a little off the ground the last one stood
		// on: it settles there in the course of the step)
		const float high = from.y - FootOf(set, poses[i], before).y;
		for (int k = 0; k < between; k++) {
			const float t = (float)k / between;
			Pose p = poses[i];
			for (int j = 0; j < 14; j++)
				if (p[j] < 4 && poses[next][j] < 4)
					p[j] += (poses[next][j] - p[j]) * t;
			const Pt now = FootOf(set, p, foot);
			const float nx = at + from.x - now.x + w.even[i] + (w.even[next] - w.even[i]) * t - w.gone * (i + t) / n;
			f.shots.push_back(Take(set, p, nx, high * (1 - t) - now.y, expression, shut, grey));
		}
		at += w.step[i];
	}
	Fit(f);
	return f;
}

Film MakeStand(int age, bool female, int expression, bool shut, bool grey) {
	Film f;
	const Set set(age, female);
	if (!set.ok)
		return f;
	const Pose p = PoseOf(StandPose(age, female));
	f.shots.push_back(Take(set, p, 0, -std::max(FootOf(set, p, 0).y, FootOf(set, p, 1).y), expression, shut, grey));
	Fit(f);
	return f;
}

// standing, turned to one side of the four (DrawWalker's `facing`): the middle
// of the body at 0, and in `body` where it is when they face right
Film MakeTurned(int facing, int age, bool female, int expression, bool shut, bool grey) {
	Film f;
	std::string pose = StandPose(age, female);
	pose[0] = '2';
	for (auto& p : PlaceParts(age, female, pose, expression, shut)) // (from the neck, which is at 0 in MakeStand)
		f.body += p.part == 0 ? p.x + p.pic->w / 2.0f : p.part == 1 ? -p.jx : 0;
	pose[0] = "2130"[facing - 1]; // (right, toward you, left, away)
	auto parts = PlaceParts(age, female, pose, expression, shut);
	if (parts.empty())
		return f;
	float mid = 0;
	std::array<Pic, 14> greyed;
	for (auto& p : parts) {
		if (p.part == 0)
			mid = p.x + p.pic->w / 2.0f;
		if (grey && !Mine(p.part, female))
			greyed[p.part] = Grey(*p.pic), p.pic = &greyed[p.part];
	}
	Shot s;
	s.pic = PaintParts(parts, &s.x, &s.y);
	if (const Set set(age, female); set.ok) {
		std::vector<Turned> lie;
		for (auto& p : parts) {
			const auto& j = set.pics[p.part] ? (*set.joints[p.part])[p.frame % 10] : std::vector<Pt>();
			lie.push_back({j.empty() ? Pt{0, 0} : Pt{std::round(j[0].x), std::round(j[0].y)}, 0});
		}
		if (std::all_of(parts.begin(), parts.end(), [&](auto& p) { return set.pics[p.part]; }))
			s.whose = WhoseOf(set, parts, lie, s, (float)s.x, (float)s.y);
	}
	if (grey)
		AsAged(s.pic, age);
	s.x = (int)std::lround(s.x - mid), s.y = 2 - s.pic.h; // (on the lower foot)
	f.shots.push_back(std::move(s));
	Fit(f);
	return f;
}

const Film& FilmOf(bool walk, int age, bool female, int expression, bool shut, bool grey, int facing = 0) {
	static std::map<std::array<int, 7>, std::pair<std::string, Film>> kept;
	static int made = 0;
	std::string want = fmt::format("{}/{}/{}/{}", s_dir.string(), s_gen, SkeletalCreature::creatureFrameRate(), NewbornsVivid());
	if (walk)
		for (auto& p : WalkPoses(age, female))
			want += p;
	else
		want += StandPose(age, female);
	auto& [of, film] = kept[{walk, age, female, expression, shut, grey, facing}];
	if (of != want) {
		of = want;
		film = facing ? MakeTurned(facing, age, female, expression, shut, grey) : walk ? MakeWalk(age, female, expression, shut, grey) : MakeStand(age, female, expression, shut, grey);
		film.id = ++made;
	}
	return film;
}

} // namespace

// (developer aid, the step "film": every age's walk, both sexes, how far a
// cycle of it goes, and its pictures side by side on the ground they walk
// over, as film-<age><sex>.ppm in the project's folder)
void PrintWalks() {
	for (int age = 0; age < 7; age++)
		for (bool female : {false, true}) {
			const Film& f = FilmOf(true, age, female, 0, false, false);
			fmt::print("* Breed Builder: walk at age {} {}: {} poses, {} pictures, {:+.0f} px a cycle in {:.2f} s\n", age, female ? "f" : "m", WalkPoses(age, female).size(), f.shots.size(), f.gone, f.seconds);
			const int w = f.hx - f.lx + 6, h = -f.ly + 12, n = (int)f.shots.size();
			if (!n || w <= 0)
				continue;
			std::vector<uint8_t> px(size_t(w) * n * h * 3, 48);
			for (int k = 0; k < n; k++) {
				const Shot& s = f.shots[k];
				for (int x = 0; x < w; x++) // (the ground: a dark mark every 10 px of it, going by)
					for (int y = -f.ly + 2; y < h; y++) {
						const int at = (int)std::floor(x + f.gone * k / n + 1000);
						uint8_t* p = &px[(size_t(y) * w * n + k * w + x) * 3];
						p[0] = at % 10 ? 120 : 255, p[1] = at % 10 ? 100 : 255, p[2] = at % 10 ? 70 : 255;
					}
				for (int y = 0; y < s.pic.h; y++)
					for (int x = 0; x < s.pic.w; x++)
						if (const uint8_t* q = s.pic.at(x, y); q[3] >= 128) {
							const int xx = k * w + 3 + s.x - f.lx + x, yy = s.y - f.ly + y + 2;
							if (yy >= 0 && yy < h && xx >= 0 && xx < w * n)
								std::copy(q, q + 3, &px[(size_t(yy) * w * n + xx) * 3]);
						}
			}
			std::ofstream out(s_dir / fmt::format("film-{}{}.ppm", age, female ? "f" : "m"), std::ios::binary);
			out << fmt::format("P6 {} {} 255\n", w * n, h);
			out.write((const char*)px.data(), (std::streamsize)px.size());
		}
}

const std::string STANDING = "2" "11111111111111";

// Which foot stays on the ground from each pose to the next, and how far
// that takes the body (SkeletalCreature::walkCycleOf, for a creature facing
// right): the lower one, but where that would take them nowhere or back,
// and the other is about as low and would carry them on, the other.
WalkSteps StepsOf(const std::vector<std::array<Pt, 2>>& feet) {
	WalkSteps w;
	const int n = (int)feet.size();
	auto step = [&](int i, int foot) { return feet[i][foot].x - feet[(i + 1) % n][foot].x; };
	std::vector<int> low(n), chosen(n);
	float lower = 0, whole = 0;
	for (int i = 0; i < n; i++) {
		low[i] = feet[i][1].y < feet[i][0].y ? 0 : 1;
		const float mine = step(i, low[i]), other = step(i, 1 - low[i]);
		const bool swap = mine <= 0.5f && (other > 1 || other > mine + 8) && std::fabs(feet[i][0].y - feet[i][1].y) <= 6;
		chosen[i] = swap ? 1 - low[i] : low[i];
		lower += mine, whole += step(i, chosen[i]);
	}
	w.planted = whole > 0 && 4 * lower + whole >= 0 ? chosen : low; // (else a gait drawn to back away)
	for (int i = 0; i < n; i++)
		w.step.push_back(step(i, w.planted[i])), w.gone += w.step.back();
	// (part of the way to an even speed, as the game draws it)
	float at = 0, mean = 0;
	for (int i = 0; i < n; i++) {
		w.even.push_back(w.gone * i / n - at);
		mean += w.even[i] / n;
		at += w.step[i];
	}
	for (float& e : w.even)
		e = std::clamp((e - mean) * EVEN, -14.0f, 14.0f);
	return w;
}

// The poses of their everyday walk (gait 0) at an age, facing right, each
// "2" and a digit for each part: from the genes switched on by then, the
// later in place of the earlier, as the game takes them (processGenes)
static std::string Posed(std::string p, const std::string& last) { // (a part it leaves as it is: as in `last`)
	p.resize(15);
	p[0] = '2';
	for (int k = 1; k < 15; k++)
		if (p[k] == '?' || p[k] == '!')
			p[k] = '1'; // (looking at something level with them)
		else if (p[k] < '0' || p[k] > '4')
			p[k] = last[k];
	return p;
}
std::vector<std::string> WalkPosesOf(const genomeFile& g, int age, bool female, std::string* rest) {
	std::map<int, std::string> poses;
	const creatureGaitGene* gait = nullptr;
	for (int stage = 0; stage <= age; stage++)
		for (auto& gp : g.genes) {
			const geneFlags& flags = gp->header.flags;
			if (gp->header.switchontime != stage || flags.notexpressed || (flags.femaleonly && !female) || (flags.maleonly && female))
				continue;
			if (auto* p = dynamic_cast<creaturePoseGene*>(gp.get()))
				poses[p->poseno] = p->getPoseString();
			else if (auto* w = dynamic_cast<creatureGaitGene*>(gp.get()); w && w->drive % 16 == 0)
				gait = w;
		}
	// (at rest they take pose 12, as every creature's scripts have it)
	if (auto it = poses.find(12); rest && it != poses.end() && it->second.size() >= 15)
		*rest = Posed(it->second, STANDING);
	std::vector<std::string> out;
	std::string last = STANDING;
	// (twice round: a part a pose leaves as it is may have been put there by
	// one that comes after it in the cycle)
	for (int round = 0; gait && round < 2; round++) {
		out.clear();
		for (int i = 0; i < 8 && gait->pose[i]; i++) {
			auto it = poses.find(gait->pose[i]);
			if (it == poses.end() || it->second.size() < 15)
				continue;
			out.push_back(last = Posed(it->second, last));
		}
	}
	return out;
}

namespace {
struct Ways {
	std::vector<std::string> walk;
	std::string rest = STANDING;
};
const Ways& WaysOf(int age, bool female) {
	static std::map<std::pair<int, bool>, Ways> kept;
	static int gen = -1;
	static std::filesystem::path of;
	if (gen != s_textGen || of != s_dir)
		gen = s_textGen, of = s_dir, kept.clear();
	auto it = kept.find({age, female});
	if (it == kept.end()) {
		Ways p;
		if (auto g = ProjectGenomeRead())
			p.walk = WalkPosesOf(*g, age, female, &p.rest);
		if (p.walk.empty())
			p.walk = {p.rest}; // (no walk in their genes: they stand, as they would in the game)
		it = kept.emplace(std::make_pair(age, female), std::move(p)).first;
	}
	return it->second;
}
} // namespace
const std::vector<std::string>& WalkPoses(int age, bool female) {
	return WaysOf(age, female).walk;
}
const std::string& StandPose(int age, bool female) {
	return WaysOf(age, female).rest;
}

// what the ground is strewn with, `gone` px of it (as drawn) gone by
void Strewn(ImDrawList* dl, ImVec2 a, ImVec2 b, float ground, float gone, float z) {
	if (b.y - ground <= 8)
		return;
	const float apart = 46 * z, by = std::fmod(gone, apart * 3);
	for (int i = -1; a.x + i * apart - by < b.x + apart * 3; i++) {
		const float x = std::floor(a.x + i * apart - by), y = std::floor(ground + (b.y - ground) * (((i + 300) % 3) * 0.24f + 0.3f));
		const float l = 3 + ((i + 300) % 3) * 2.0f;
		dl->AddRectFilled(ImVec2(x, y), ImVec2(x + l * z, y + std::max(1.f, z)), IM_COL32(110, 94, 70, 255));
	}
}

// (a part still to be drawn, in the wizard)
Pic Grey(Pic p) {
	for (size_t i = 0; i + 3 < p.px.size(); i += 4)
		p.px[i] = 70, p.px[i + 1] = 84, p.px[i + 2] = 92;
	return p;
}

ImVec2 WalkerRoom(int age, bool female) {
	const Film& room = FilmOf(true, age, female, 0, false, false);
	return ImVec2((float)(room.hx - room.lx), (float)-room.ly);
}

// how large several of them can be in a box of that size, all at one size
float SameSize(ImVec2 box, const std::vector<int>& ages, float most) {
	for (int age : ages)
		for (bool female : {false, true})
			if (const ImVec2 need = WalkerRoom(age, female); need.x > 0 && need.y > 0)
				most = std::min({most, (box.x - 8) / need.x, (box.y - 4) / need.y});
	return std::max(0.25f, std::floor(most * 4) / 4);
}

// their head and shoulders, filling the box from a to b
void DrawPortrait(ImDrawList* dl, ImVec2 a, ImVec2 b, int age, bool female, int expression) {
	const Film& f = FilmOf(false, age, female, expression, false, true);
	if (f.shots.empty() || f.shots[0].pic.empty())
		return;
	const Shot& s = f.shots[0];
	const Tex& t = TexOf(fmt::format("walker/0/{}/{}/{}/0/1/0", age, (int)female, expression), s.pic, f.id);
	if (!t.t)
		return;
	const float z = std::max(0.25f, std::floor(std::min((b.x - a.x) / t.w, (b.y - a.y - 6) / (0.5f * t.h)) * 4) / 4);
	const ImVec2 p(std::floor((a.x + b.x - t.w * z) / 2), a.y + 6);
	dl->PushClipRect(a, b, true);
	dl->AddImage(t.t.as<ImTextureID>(), p, p + ImVec2(t.w * z, t.h * z));
	dl->PopClipRect();
}

// Them, walking or standing, in the box from a to b, the top of the ground
// at `ground`; false if there is no body or head to show
bool DrawWalker(ImDrawList* dl, ImVec2 a, ImVec2 b, float ground, bool walk, int age, bool female, int expression, bool shut, float most, bool grey, double at, std::vector<std::pair<int, ImVec2>>* joints, int facing, WalkerMap* map) {
	// (the room is the walk's, whatever is shown, so that they never change
	// size or place)
	const Film& room = FilmOf(true, age, female, 0, false, grey);
	if (room.shots.empty() || room.shots[0].pic.empty())
		return false;
	if (facing == FACING_RIGHT) // (as they stand)
		walk = false, facing = 0;
	const Film& f = FilmOf(walk && !facing, age, female, expression, shut, grey, facing);
	if (f.shots.empty())
		return false;
	const float w = (float)(room.hx - room.lx), h = (float)-room.ly;
	float z = std::floor(std::min({most, (b.x - a.x - 8) / w, (ground - a.y - 4) / h}) * 4) / 4;
	z = std::max(z, 0.25f);
	const double cycles = (at < 0 ? ImGui::GetTime() : at) / f.seconds;
	const int n = (int)f.shots.size(), k = std::min(n - 1, (int)((cycles - std::floor(cycles)) * n));
	const Shot& s = f.shots[k];
	const ImGui::KeepLeftToRight kept(dl, a.x, b.x, false); // (they face and walk to the right in every language)
	dl->PushClipRect(a, b, true);
	Strewn(dl, a, b, ground, walk && !facing ? (float)std::fmod((std::floor(cycles) + (double)k / n) * f.gone * z, 46 * z * 3) : 0, z);
	const Tex& t = TexOf(fmt::format("walker/{}/{}/{}/{}/{}/{}/{}", facing ? facing + 1 : (int)walk, age, (int)female, expression, (int)shut, (int)grey, k), s.pic, f.id);
	if (t.t) {
		// (facing left, as far from the middle as facing right, the other way:
		// the tail has its room on that side then)
		const float middle = (room.lx + room.hx) / 2.0f, off = !facing ? -middle : facing == FACING_LEFT ? middle - f.body : 0;
		ImVec2 p(std::floor((a.x + b.x) / 2 + (off + s.x) * z), std::floor(ground + s.y * z));
		if (facing && t.w * z <= b.x - a.x) // (a long tail the other way, in a narrow box)
			p.x = std::clamp(p.x, a.x, b.x - t.w * z);
		dl->AddImage(t.t.as<ImTextureID>(), p, p + ImVec2(t.w * z, t.h * z));
		if (map)
			*map = {p, z, s.whose.empty() ? 0 : s.pic.w, s.whose.empty() ? 0 : s.pic.h, s.whose};
		if (joints)
			for (auto& [part, q] : s.joints)
				joints->push_back({part, p + ImVec2((q.x + 0.5f) * z, (q.y + 0.5f) * z)});
	}
	dl->PopClipRect();
	return true;
}

} // namespace Openc2eImgui::Builder
