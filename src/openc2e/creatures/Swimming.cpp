/*
 *  Swimming.cpp
 *  openc2e (Zeetures)
 *
 *  C2: the swim poses (owner, 2026-12-14). A creature's own pictures have
 *  no swimming in them: the body is drawn upright or tipped a little, the
 *  limbs at four angles each way. A swim pose is built from those same
 *  pictures, also turned in whole quarters (every pixel moved, none
 *  redrawn), with the joint points turned alike so the parts still meet.
 *  Each pose says which way each part should point (degrees, facing
 *  east: 0 ahead, 90 down, 180 back, 270 up), and for each creature the
 *  picture whose joint line points closest is chosen, so every breed swims
 *  with its own shapes. The poses were worked out on still pictures first
 *  (previews/swim-poses in the project folder: cycles.py, compose.py) and
 *  are the ones approved there:
 *
 *  - under water, a breaststroke with a frog kick, flat out, looking ahead,
 *    the whole stroke turned to the line of travel (diving, climbing);
 *  - at the surface, a dog paddle, head up, arms and legs in turn;
 *  - the feet always the game's foot picture at angle 0, turned whichever
 *    quarter points closest ("use that paddle feet sprite in whatever needed
 *    rotation for all aspects of swimming"), and in the stroke's reach a
 *    quarter further anticlockwise ("rotate them one notch counter-clockwise");
 *  - the head only as drawn (its faces are never turned), at a set angle:
 *    looking ahead under water, up at the surface, down or up as it dives
 *    or climbs;
 *  - the parts drawn in the game's own order, the near arm over the head
 *    (owner, 2026-12-14: "Arm over the head", after a comparison with the
 *    head drawn last; the arm then covers the face only on a climb's reach
 *    and kick, and a little on a dive's reach).
 *
 *  This file has the pictures, the choosing and the poses. What moves a
 *  creature through water (floating, sinking, the stroke's push, getting in
 *  and out) is not here yet: until it is, nothing in play swims, and
 *  OPENC2E_SWIM_DEMO shows the poses on a set route.
 *
 *  Turned pictures: for each part but the head, its pictures 0-7 (0-3
 *  facing east, 4-7 west) turned a quarter clockwise, a half, and a quarter
 *  anticlockwise, after its own (for the body, after each pregnancy's
 *  set). A part's pose 16 + 8 * turn + picture names one (turn 0 a quarter
 *  clockwise, 1 a half, 2 a quarter anticlockwise); its joint row is that
 *  row of its body data (attFile has room for them). Made the first time a
 *  creature swims, and again whenever its pictures are made again.
 */

#include "SkeletalCreature.h"

#include "Camera.h"
#include "Engine.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "creatures/Creature.h"
#include "fileformats/ImageUtils.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <vector>

extern unsigned int cee_zorder[4][17];

namespace {

constexpr int PARTS = 14;
constexpr unsigned int FIRST_ROW = 16; // the first turned picture's pose
constexpr float NATIVE_SLACK = 25; // a picture as drawn wins over a turned one within this

float angleOf(float dx, float dy) {
	float a = std::atan2(dy, dx) * 180.0f / 3.14159265f;
	return a < 0 ? a + 360 : a;
}

float apart(float a, float b) {
	float d = std::fmod(std::fabs(a - b), 360.0f);
	return d > 180 ? 360 - d : d;
}

// One part's aim in a swim pose: its direction (degrees, facing east),
// the one picture it must use if any (lock: its angle 0-3; -1 none), and
// how many pictures round from the nearest to show (notch: + clockwise,
// - anticlockwise, facing east).
struct Aim {
	float deg = -1; // -1: no aim (the head)
	int lock = -1;
	int notch = 0;
};
struct Pose {
	Aim part[PARTS];
};

// the parts, as the engine numbers them
enum { BODY, HEAD, LTHIGH, RTHIGH, LARM, RARM, TAIL, LSHIN, RSHIN, LHAND, RHAND, LFOOT, RFOOT, TAILTIP };

// (the far side's part for each: facing west the left limbs are the near ones)
int otherSide(int i) {
	switch (i) {
		case LTHIGH: return RTHIGH;
		case RTHIGH: return LTHIGH;
		case LARM: return RARM;
		case RARM: return LARM;
		case LSHIN: return RSHIN;
		case RSHIN: return LSHIN;
		case LHAND: return RHAND;
		case RHAND: return LHAND;
		case LFOOT: return RFOOT;
		case RFOOT: return LFOOT;
		default: return i;
	}
}

// the feet: the game's foot picture at angle 0 throughout
constexpr int FEET_LOCK = 0;

Pose stroke(float arm, float hand, float thigh, float shin, float foot, float tail, int feetNotch = 0) {
	Pose p;
	p.part[BODY].deg = 350;
	p.part[TAIL].deg = p.part[TAILTIP].deg = tail;
	for (int side = 0; side < 2; side++) {
		p.part[side ? RARM : LARM].deg = arm;
		p.part[side ? RHAND : LHAND].deg = hand;
		p.part[side ? RTHIGH : LTHIGH].deg = thigh;
		p.part[side ? RSHIN : LSHIN].deg = shin;
		Aim& f = p.part[side ? RFOOT : LFOOT];
		f.deg = foot;
		f.lock = FEET_LOCK;
		f.notch = feetNotch;
	}
	return p;
}

// under water: glide, arms draw in, reach with the knees bent (the feet a
// quarter turn anticlockwise), kick, sweep back
const std::vector<Pose>& underCycle() {
	static const std::vector<Pose> cycle = {
		stroke(165, 175, 180, 180, 180, 185),
		stroke(110, 70, 160, 200, 190, 175),
		stroke(25, 5, 125, 225, 200, 165, -1),
		stroke(15, 0, 175, 180, 180, 195),
		stroke(70, 115, 180, 180, 180, 185),
	};
	return cycle;
}

struct Limb {
	float a, b, c;
};
Pose paddle(Limb nearArm, Limb farArm, Limb nearLeg, Limb farLeg) {
	Pose p;
	p.part[BODY].deg = 330;
	p.part[TAIL].deg = p.part[TAILTIP].deg = 180;
	p.part[RARM].deg = nearArm.a, p.part[RHAND].deg = nearArm.b;
	p.part[LARM].deg = farArm.a, p.part[LHAND].deg = farArm.b;
	p.part[RTHIGH].deg = nearLeg.a, p.part[RSHIN].deg = nearLeg.b, p.part[RFOOT].deg = nearLeg.c;
	p.part[LTHIGH].deg = farLeg.a, p.part[LSHIN].deg = farLeg.b, p.part[LFOOT].deg = farLeg.c;
	p.part[RFOOT].lock = p.part[LFOOT].lock = FEET_LOCK;
	return p;
}

// at the surface: reach and pull in turn, the legs kicking in turn
const std::vector<Pose>& surfaceCycle() {
	static const Limb REACH{35, 15, 0}, PULL{115, 135, 0}, MID{75, 70, 0};
	static const Limb KICK{150, 165, 175}, LIFT{110, 140, 150}, LEGMID{130, 150, 165};
	static const std::vector<Pose> cycle = {
		paddle(REACH, PULL, KICK, LIFT),
		paddle(MID, MID, LEGMID, LEGMID),
		paddle(PULL, REACH, LIFT, KICK),
		paddle(MID, MID, LEGMID, LEGMID),
	};
	return cycle;
}

// the head's picture (facing east) for a pitch (degrees, nose down +):
// 0 looks furthest down, 3 up
unsigned int headFor(float pitch) {
	return pitch >= 40 ? 0 : pitch >= 15 ? 1 : pitch >= -20 ? 2 : 3;
}

} // namespace

int SkeletalCreature::swimCycleLength(bool surface) {
	return (int)(surface ? surfaceCycle() : underCycle()).size();
}

unsigned int SkeletalCreature::pictureFrame(int i, unsigned int p) const {
	if (p >= FIRST_ROW) {
		if (i < PARTS && swimBase[i])
			return swimBase[i] + (i == 0 ? std::min(pregnancy, swimSets[i] - 1) * 24 : 0) + (p - FIRST_ROW);
		p = (p - FIRST_ROW) % 8; // (none made yet: the picture it would be turned from)
	}
	if (i == 0)
		return p + pregnancy * (engine.version < 3 ? 10 : 16);
	if (i == 1)
		return p + ((eyesclosed || blinkticks > 0) ? (engine.version < 3 ? 10 : 16) : 0) + facialexpression * (engine.version < 3 ? 20 : 32);
	return p;
}

// (swimming too: the near arm over the head, as the owner chose; to draw
// the head last instead, put part 1 at the end of buf when swim.on)
const unsigned int* SkeletalCreature::drawOrder(unsigned int buf[17]) const {
	(void)buf;
	return cee_zorder[posedirection < 4 ? posedirection : 0];
}

void SkeletalCreature::makeSwimFrames() {
	if (swimFramesMade || engine.version != 2)
		return;
	swimFramesMade = true;
	for (int i = 0; i < PARTS; i++) {
		swimBase[i] = 0;
		swimSets[i] = 1;
		swimChoices[i].clear();
		if (i == 1 || !images[i])
			continue;
		std::shared_ptr<creaturesImage> old = images[i];
		const unsigned int n = old->numframes();
		if (n < 8)
			continue;
		const unsigned int sets = i == 0 ? std::clamp(n / 10, 1u, 4u) : 1u;
		auto img = std::make_shared<creaturesImage>(old->getName());
		img->images = old->images;
		for (unsigned int s = 0; s < sets; s++)
			for (int t = 0; t < 3; t++)
				for (unsigned int src = 0; src < 8; src++)
					img->images.push_back(ImageUtils::QuarterTurn(old->images[s * 10 + src], t + 1));
		swimBase[i] = n;
		swimSets[i] = sets;
		images[i] = img;
		// the joint rows, turned the same way
		for (int t = 0; t < 3; t++)
			for (unsigned int src = 0; src < 8; src++) {
				const int w = (int)old->width(src), h = (int)old->height(src);
				const unsigned int row = FIRST_ROW + t * 8 + src;
				auto& from = att[i].attachments[src];
				auto& to = att[i].attachments[row];
				att[i].noattachments[row] = att[i].noattachments[src];
				for (unsigned int k = 0; k + 1 < from.size(); k += 2) {
					const int x = (int)from[k], y = (int)from[k + 1];
					int nx, ny;
					if (t == 0)
						nx = h - 1 - y, ny = x;
					else if (t == 1)
						nx = w - 1 - x, ny = h - 1 - y;
					else
						nx = y, ny = w - 1 - x;
					to[k] = (unsigned int)nx;
					to[k + 1] = (unsigned int)ny;
				}
			}
	}
	// what each part could show, and which way each points
	for (int i = 0; i < PARTS; i++) {
		if (i == 1 || !swimBase[i])
			continue;
		auto add = [&](unsigned int row) {
			auto& j = att[i].attachments[row];
			if (att[i].noattachments[row] < (i == 0 ? 6u : 4u))
				return;
			float dx, dy;
			if (i == 0) { // the body: from the middle of the hips to the neck
				dx = (float)(int)j[0] - ((float)(int)j[2] + (float)(int)j[4]) / 2;
				dy = (float)(int)j[1] - ((float)(int)j[3] + (float)(int)j[5]) / 2;
			} else { // a limb or the tail: from its joint to its far end
				dx = (float)(int)j[2] - (float)(int)j[0];
				dy = (float)(int)j[3] - (float)(int)j[1];
			}
			if (dx == 0 && dy == 0)
				return;
			const unsigned int src = row < FIRST_ROW ? row : (row - FIRST_ROW) % 8;
			swimChoices[i].push_back({row, angleOf(dx, dy), row < FIRST_ROW, src});
		};
		for (unsigned int row = 0; row < 8; row++)
			add(row);
		for (unsigned int row = FIRST_ROW; row < FIRST_ROW + 24; row++)
			add(row);
	}
}

// The picture for part i pointing `deg` (facing east; mirrored facing west).
unsigned int SkeletalCreature::swimPick(int i, float deg, bool east, int lock, int notch) const {
	const float want = east ? deg : std::fmod(540.0f - deg, 360.0f);
	std::vector<const SwimChoice*> c;
	for (auto& s : swimChoices[i])
		if ((s.src < 4) == east && (lock < 0 || (int)s.src == lock + (east ? 0 : 4)))
			c.push_back(&s);
	if (c.empty() && lock >= 0)
		return swimPick(i, deg, east, -1, notch);
	if (c.empty())
		return east ? 1 : 5;
	auto nearest = [&](bool nativeOnly) {
		const SwimChoice* best = nullptr;
		for (auto* s : c)
			if ((!nativeOnly || s->native) && (!best || apart(s->axis, want) < apart(best->axis, want)))
				best = s;
		return best;
	};
	const SwimChoice* best = nearest(false);
	if (lock < 0)
		if (const SwimChoice* bn = nearest(true); bn && apart(bn->axis, want) <= apart(best->axis, want) + NATIVE_SLACK)
			best = bn;
	if (notch) {
		std::vector<const SwimChoice*> ring = c;
		std::stable_sort(ring.begin(), ring.end(), [](auto* a, auto* b) { return a->axis < b->axis; });
		const int at = (int)(std::find(ring.begin(), ring.end(), best) - ring.begin());
		const int n = (int)ring.size(), step = east ? notch : -notch; // (mirrored facing west)
		best = ring[((at + step) % n + n) % n];
	}
	return best->row;
}

bool SkeletalCreature::bodyMiddle(float& mx, float& my) const {
	auto& j = att[0].attachments[pose[0]];
	if (att[0].noattachments[pose[0]] < 6)
		return false;
	const float hx = ((float)(int)j[2] + (float)(int)j[4]) / 2, hy = ((float)(int)j[3] + (float)(int)j[5]) / 2;
	mx = x + adjustx + ((float)(int)j[0] + hx) / 2;
	my = y + adjusty + ((float)(int)j[1] + hy) / 2;
	return true;
}

void SkeletalCreature::setSwimPose(bool surface, int frame, float pitch, bool east) {
	if (engine.version != 2)
		return;
	makeSwimFrames();
	float mx = 0, my = 0;
	const bool keep = calculated && bodyMiddle(mx, my);
	const auto& cycle = surface ? surfaceCycle() : underCycle();
	const int n = (int)cycle.size();
	const Pose& p = cycle[((frame % n) + n) % n];
	swim.on = true;
	swim.surface = surface;
	swim.frame = ((frame % n) + n) % n;
	swim.pitch = surface ? 0 : pitch;
	posedirection = east ? 0 : 1;
	for (int i = 0; i < PARTS; i++) {
		if (i == 1) {
			pose[i] = (surface ? 3 : headFor(pitch)) + (east ? 0 : 4);
			continue;
		}
		const Aim& a = p.part[east ? i : otherSide(i)];
		if (a.deg < 0)
			continue;
		pose[i] = swimPick(i, std::fmod(a.deg + swim.pitch + 720.0f, 360.0f), east, a.lock, a.notch);
	}
	recalculateSkeleton();
	// the middle of the body stays where it was (not a foot, as walking)
	float nx, ny;
	if (keep && bodyMiddle(nx, ny))
		moveTo(x + mx - nx, y + my - ny);
}

void SkeletalCreature::swimEnd() {
	swim.on = false;
}

// developer aid: OPENC2E_SWIM_DEMO="x,y[,genus]" takes the first living
// creature (of that genus: 0 norn, 1 grendel, 2 ettin) and swims it on a
// set route with the middle of its body starting at (x, y), the water's
// surface: paddling east, tipping into a dive, diving, levelling out,
// swimming along, turning up, climbing, breaking the surface, paddling; then
// the same back west, and again. Nothing else moves it (no physics, no mind,
// no chemistry), and the view is kept centred on it. The route is the one of
// "Swim transitions.mp4" in previews/swim-poses.
bool SkeletalCreature::swimDemoTick() {
	static const char* spec = devenv("OPENC2E_SWIM_DEMO");
	if (!spec || engine.version != 2 || !creature)
		return false;
	static float sx = 0, sy = 0;
	static int genus = -1, unid = -1;
	static unsigned int start = 0;
	static float cx = 0, cy = 0;
	if (unid < 0) {
		if (sscanf(spec, "%f,%f,%d", &sx, &sy, &genus) < 2)
			return false;
		if (!creature->isAlive() || carriedby || invehicle || (genus >= 0 && (int)creature->getGenus() != genus))
			return false;
		unid = getUNID();
		start = world.tickcount;
		cx = sx;
		cy = sy;
		fmt::print("* SWIM DEMO creature {} genus {} from {},{}\n", unid, (int)creature->getGenus(), sx, sy);
	}
	if ((int)getUNID() != unid)
		return false;
	struct Step {
		float seconds;
		bool paddle;
		float pitch, speed; // the pitch at its end (eased to from the last), px a second
	};
	static const Step plan[] = {
		{2.6f, true, -30, 14},
		{1.2f, false, 50, 22}, // tip over into the dive
		{2.6f, false, 50, 42}, // dive
		{1.0f, false, 0, 36}, // level out
		{2.4f, false, 0, 42}, // swim along
		{1.0f, false, -50, 36}, // turn up
		{2.4f, false, -50, 42}, // climb
		{1.0f, false, -30, 20}, // break the surface
		{2.6f, true, -30, 14},
	};
	float total = 0;
	for (auto& s : plan)
		total += s.seconds;
	const float tps = 1000.0f / std::max(1u, world.ticktime); // ticks a second
	const unsigned int tick = world.tickcount - start;
	const float t = tick / tps;
	const int leg = (int)(t / total);
	const bool east = leg % 2 == 0;
	float u = std::fmod(t, total), at = 0, prev = plan[0].pitch;
	int k = 0;
	while (k < (int)std::size(plan) - 1 && u >= at + plan[k].seconds) {
		at += plan[k].seconds;
		prev = plan[k].pitch;
		k++;
	}
	const Step& s = plan[k];
	float e = std::min(1.0f, (u - at) / s.seconds);
	e = e * e * (3 - 2 * e);
	const float pitch = prev + (s.pitch - prev) * e;
	const float way = east ? 1.0f : -1.0f;
	if (s.paddle) {
		setSwimPose(true, (int)(t / 0.18f), 0, east);
		cx += way * s.speed / tps;
		cy += (sy - cy) * 0.4f; // floats back up to the surface
	} else {
		const int frame = (int)(t / 0.22f);
		setSwimPose(false, frame, pitch, east);
		const float surge = (frame % swimCycleLength(false) == 3 || frame % swimCycleLength(false) == 4) ? 1.4f : 0.6f; // (faster after the kick)
		cx += way * std::cos(pitch * 3.14159265f / 180) * s.speed * surge / tps;
		cy += std::sin(pitch * 3.14159265f / 180) * s.speed * surge / tps;
		cy = std::max(cy, sy);
	}
	float mx, my;
	if (bodyMiddle(mx, my))
		moveTo(x + cx - mx, y + cy - my);
	// the view centred on it (following a creature the view keeps to
	// lets it swim out of view, and the world may be following another)
	if (engine.camera) {
		if (engine.camera->trackedAgent())
			engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
		engine.camera->moveToGlobal((int)cx - (int)engine.camera->getWidth() / 2, (int)cy - (int)engine.camera->getHeight() / 2, jump);
	}
	return true;
}

/* vim: set noet: */
