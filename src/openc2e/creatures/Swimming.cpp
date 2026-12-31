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
 *    rotation for all aspects of swimming"); under water turned by the
 *    leg (footByLeg: "when the leg is extended, so is the foot; when the
 *    leg is bending, so does the foot"), which matched nearly all the
 *    owner's marks on a norn (underFeet, kept to compare);
 *  - the head only as drawn (its faces are never turned), at a set angle:
 *    looking ahead under water, up at the surface, down or up as it dives
 *    or climbs;
 *  - the parts drawn in the game's own order, the near arm over the head
 *    (owner, 2026-12-14: "Arm over the head", after a comparison with the
 *    head drawn last; the arm then covers the face only on a climb's reach
 *    and kick, and a little on a dive's reach).
 *
 *  This file has the pictures, the choosing and the poses, and (phase 1 of
 *  the water physics, "Water physics plan.md" in previews/swim-poses) what
 *  a creature does in deep water: it floats with its head above the
 *  surface and paddles, climbs out onto a ledge within reach, and stands
 *  up where the water gets shallow (swimTick; the sums in SwimPhysics.h).
 *  Diving, and choosing to go in, come later. OPENC2E_SWIM_DEMO shows the
 *  poses on a set route.
 *
 *  Turned pictures: for each part but the head, its pictures 0-7 (0-3
 *  facing east, 4-7 west) turned a quarter clockwise, a half, and a quarter
 *  anticlockwise, after its own (for the body, after each pregnancy's
 *  set). A part's pose 16 + 8 * turn + picture names one (turn 0 a quarter
 *  clockwise, 1 a half, 2 a quarter anticlockwise; a foot also 3-6, by
 *  45, 135, 225 and 315 degrees, turned the RotSprite way so no pixel is
 *  blended); its joint row is that row of its body data (attFile has room
 *  for them). Made the first time a creature swims, and again whenever its
 *  pictures are made again.
 */

#include "SkeletalCreature.h"
#include "creatures/Achievements.h"
#include "creatures/Drying.h"
#include "creatures/FlyPoses.h"
#include "creatures/Lightning.h"

#include "Camera.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "PaintedWater.h"
#include "SwimPhysics.h"
#include "PathResolver.h"
#include "SoundManager.h"
#include "World.h"
#include "historyManager.h"
#include "imageManager.h"
#include "AgentHelpers.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "creatures/Creature.h"
#include "creatures/CreatureAgent.h"
#include "creatures/MindGenes.h"
#include "creatures/NewVerbs.h"
#include "creatures/oldCreature.h"
#include "fileformats/ImageUtils.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <vector>

// (MSVC defines M_PI only with _USE_MATH_DEFINES: the Windows builds of
// 0.82.0 failed on it, as Agent.cpp once did)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

extern unsigned int cee_zorder[4][17];

namespace {

constexpr int PARTS = 14;
constexpr unsigned int FIRST_ROW = 16; // the first turned picture's pose
constexpr float NATIVE_SLACK = 25; // a picture as drawn wins over a turned one within this
constexpr float ELBOW_SLACK = 10; // a forearm may point this far behind its upper arm, no more
constexpr float ELBOW_SLACK_LEVEL = 35; // level under water: the glide's as the owner chose, ~30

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

// under water: glide, arms draw in, reach with the knees bent, kick, sweep
// back. The feet follow the leg (footByLeg), and climbing
// or diving (pitched LEVEL_PITCH or more) the glide and sweep back bend
// their elbows forward (levelArms: as they were, level); owner,
// 2026-12-15: the sweep back's elbow bent backwards, and level the arms as
// they were.
constexpr float LEVEL_PITCH = 15;
// the feet's notch (- a quarter turn anticlockwise facing east: toward the
// knee; 0 the game's foot as it is) in each frame of the stroke (glide,
// draw in, reach, kick, sweep back), by pitch: the nearest of -90 (straight
// up) to 90 (straight down) by 15 degrees, or level under LEVEL_PITCH. The
// same facing west, mirrored. The owner marked them on sheets of every
// direction (2026-12-15): first by 30 degrees ("rotate forward one notch",
// "rotate backward one notch"; nine of that sheet's pictures showed the
// next frame, and its marks are put to the frames they showed), then by 15
// ("rotate back", "rotate forward"). Cells never shown on a sheet kept
// their turn from before ("rotate them one notch counter-clockwise" in the
// reach; a quarter toward the knee climbing and diving).
constexpr int underFeet[13][5] = {
	{0, -1, -1, 0, 0},     // -90
	{-1, -1, -1, -1, -1},  // -75
	{-1, -1, -1, -1, -1},  // -60
	{0, 0, -1, 0, 0},      // -45
	{0, -1, -1, 0, 0},     // -30
	{0, -1, -1, 0, 0},     // -15
	{0, -1, -1, 0, 0},     // level
	{-1, -1, -1, -1, -1},  // 15
	{-1, -1, -1, -1, -1},  // 30
	{0, 0, -1, 0, 0},      // 45
	{0, 0, -1, 0, 0},      // 60
	{0, 0, -1, 0, 0},      // 75
	{0, -1, -1, 0, 0},     // 90
};
int underFeetRow(float pitch) {
	if (std::fabs(pitch) < LEVEL_PITCH)
		return 6;
	const int row = std::clamp((int)std::lround(pitch / 15.0f) + 6, 0, 12);
	return row != 6 ? row : pitch < 0 ? 5 : 7; // (never level at LEVEL_PITCH or more)
}
const std::vector<Pose>& underCycle() {
	static const std::vector<Pose> cycle = {
		stroke(165, 160, 180, 180, 180, 185),
		stroke(110, 70, 160, 200, 190, 175),
		stroke(25, 5, 125, 225, 200, 165),
		stroke(15, 0, 175, 180, 180, 195),
		stroke(80, 60, 180, 180, 180, 185),
	};
	return cycle;
}
// level: the glide's and sweep back's arms as first made (arm, forearm; -1 the cycle's)
constexpr float levelArms[5][2] = {{165, 175}, {-1, -1}, {-1, -1}, {-1, -1}, {70, 115}};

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
	static const Limb REACH{35, 15, 0}, PULL{115, 100, 0}, MID{75, 70, 0}; // (the elbows bent forward)
	static const Limb KICK{150, 165, 175}, LIFT{110, 140, 150}, LEGMID{130, 150, 165};
	static const std::vector<Pose> cycle = {
		paddle(REACH, PULL, KICK, LIFT),
		paddle(MID, MID, LEGMID, LEGMID),
		paddle(PULL, REACH, LIFT, KICK),
		paddle(MID, MID, LEGMID, LEGMID),
	};
	return cycle;
}

// Climbing out (owner, 2026-12-15, after the glide out of the water was
// "smooth and weird"). Angles as everywhere here: screen degrees facing
// east, 0 ahead, 90 down, 270 up (the body from the hips to the neck, a
// limb from its joint out); the near limbs the right ones.
using namespace SwimPhysics; // (ClimbPose: SwimPhysics.h)
Pose climbPoseOf(int which) {
	struct Angles {
		float body, arm, hand, nearThigh, nearShin, farThigh, farShin, foot;
	};
	static const Angles poses[] = {
		{},
		{300, 300, 330, 100, 95, 95, 90, 90},   // grab: upright at the wall, hands up over the ledge, legs hanging
		{320, 100, 75, 110, 100, 120, 100, 90}, // pull: the chest up over the ledge, hands pressing down on it
		{345, 95, 85, 20, 100, 125, 100, 90},   // knee: the near knee up onto the ledge, the far leg hanging
		{320, 120, 60, 40, 130, 40, 130, 90},   // hop, gathered: knees up under it
		{325, 320, 330, 160, 170, 165, 170, 170}, // hop, in the air: reaching ahead and up, legs out behind
		{0, 60, 80, 50, 120, 55, 120, 90},      // hop, landing: knees bent, arms out to catch itself
	};
	const Angles& a = poses[std::clamp(which, 1, 6)];
	Pose p;
	p.part[BODY].deg = a.body;
	p.part[TAIL].deg = p.part[TAILTIP].deg = 180;
	p.part[LARM].deg = p.part[RARM].deg = a.arm;
	p.part[LHAND].deg = p.part[RHAND].deg = a.hand;
	p.part[RTHIGH].deg = a.nearThigh, p.part[RSHIN].deg = a.nearShin;
	p.part[LTHIGH].deg = a.farThigh, p.part[LSHIN].deg = a.farShin;
	p.part[LFOOT].deg = p.part[RFOOT].deg = a.foot;
	p.part[LFOOT].lock = p.part[RFOOT].lock = FEET_LOCK;
	return p;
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
	if (flightRow(i, p)) {
		if (flightAt)
			return flightAt + (p - FLIGHT_ROW);
		p -= FLIGHT_ROW;
	}
	if (p >= FIRST_ROW) {
		if (i < PARTS && swimBase[i])
			return swimBase[i] + (i == 0 ? std::min(pregnancy, swimSets[i] - 1) * 24 : 0) + (p - FIRST_ROW);
		p = (p - FIRST_ROW) % 8; // (none made yet: the picture it would be turned from)
	}
	if (i == 0 && flightAt) // (never on into the flight pictures)
		return p + std::min(pregnancy, flightAt / 10 - 1) * 10;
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
		// a foot's sole: the joints (ankle to its other point) need not run
		// heel to toes (a grendel's foot is drawn L-shaped, its other point
		// at the claws' tips), so it is found in the picture: the long line
		// of what is drawn, pointing to the end away from the ankle
		if (i == LFOOT || i == RFOOT)
			for (unsigned int src = 0; src < 8; src++) {
				const Image& im = old->images[src];
				auto& j = att[i].attachments[src];
				if (!im || att[i].noattachments[src] < 4)
					continue;
				const int bpp = im.format == if_index8 ? 1 : im.format == if_rgba32 ? 4 : (im.format == if_bgr24 || im.format == if_rgb24) ? 3 : 2;
				auto drawnAt = [&](int x, int y) {
					const uint8_t* q = im.data.data() + ((size_t)y * im.width + x) * bpp;
					if (bpp == 4)
						return q[3] != 0;
					for (int b = 0; b < bpp; b++)
						if (q[b])
							return true;
					return false;
				};
				double n0 = 0, mx = 0, my = 0;
				for (int y = 0; y < im.height; y++)
					for (int x = 0; x < im.width; x++)
						if (drawnAt(x, y))
							n0++, mx += x, my += y;
				if (n0 < 4)
					continue;
				mx /= n0, my /= n0;
				double xx = 0, yy = 0, xy = 0;
				for (int y = 0; y < im.height; y++)
					for (int x = 0; x < im.width; x++)
						if (drawnAt(x, y))
							xx += (x - mx) * (x - mx), yy += (y - my) * (y - my), xy += (x - mx) * (y - my);
				const double t = 0.5 * std::atan2(2 * xy, xx - yy);
				float ux = (float)std::cos(t), uy = (float)std::sin(t);
				const float jx = (float)(int)j[0], jy = (float)(int)j[1];
				if (ux * ((float)mx - jx) + uy * ((float)my - jy) < 0) // (away from the ankle)
					ux = -ux, uy = -uy;
				const float dx = (float)(int)j[2] - jx, dy = (float)(int)j[3] - jy;
				if (dx || dy)
					swimSoleTurn[i][src] = std::fmod(angleOf(ux, uy) - angleOf(dx, dy) + 540.0f, 360.0f) - 180.0f;
				if (devenv("OPENC2E_SWIM_POSES"))
					fmt::print("* SWIM SOLE part {} picture {} joints {:.0f} sole {:.0f}\n", i, src, angleOf(dx, dy), angleOf(ux, uy));
			}
		const unsigned int sets = i == 0 ? std::clamp((flightAt ? flightAt : n) / 10, 1u, 4u) : 1u;
		auto img = std::make_shared<creaturesImage>(old->getName());
		img->images = old->images;
		for (unsigned int s = 0; s < sets; s++)
			for (int t = 0; t < 3; t++)
				for (unsigned int src = 0; src < 8; src++)
					img->images.push_back(ImageUtils::QuarterTurn(old->images[s * 10 + src], t + 1));
		// a foot, also by odd eighths (45, 135, 225 and 315 degrees
		// clockwise; the owner's tilt rule wants a slight tilt the quarters
		// cannot give): turned about its picture's middle, pixel art kept
		// whole (ImageUtils::PixelTurn)
		const bool eighths = (i == LFOOT || i == RFOOT) && !devenv("OPENC2E_SWIM_FEET_QUARTERS");
		int radius[4][8] = {};
		if (eighths)
			for (int e = 0; e < 4; e++)
				for (unsigned int src = 0; src < 8; src++)
					img->images.push_back(ImageUtils::PixelTurn(old->images[src], ((int)old->width(src) - 1) / 2, ((int)old->height(src) - 1) / 2,
						(float)((45 + 90 * e) * M_PI / 180), radius[e][src]));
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
		if (eighths)
			for (int e = 0; e < 4; e++)
				for (unsigned int src = 0; src < 8; src++) {
					const unsigned int row = FIRST_ROW + (3 + e) * 8 + src;
					const int cx = ((int)old->width(src) - 1) / 2, cy = ((int)old->height(src) - 1) / 2, R = radius[e][src];
					const float a = (float)((45 + 90 * e) * M_PI / 180), c = std::cos(a), sn = std::sin(a);
					auto& from = att[i].attachments[src];
					auto& to = att[i].attachments[row];
					att[i].noattachments[row] = att[i].noattachments[src];
					for (unsigned int k = 0; k + 1 < from.size(); k += 2) {
						const float u = (float)((int)from[k] - cx), v = (float)((int)from[k + 1] - cy);
						to[k] = (unsigned int)std::max(0L, std::lround(R + c * u - sn * v));
						to[k + 1] = (unsigned int)std::max(0L, std::lround(R + sn * u + c * v));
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
			swimChoices[i].push_back({row, angleOf(dx, dy), row < FIRST_ROW, src, row >= FIRST_ROW + 24});
		};
		for (unsigned int row = 0; row < 8; row++)
			add(row);
		if (i == 0 && flightAt) // (one with no joints is not drawn, and never chosen)
			for (unsigned int k = 0; k < 8; k++) {
				const size_t had = swimChoices[i].size();
				add(FLIGHT_ROW + k);
				if (swimChoices[i].size() > had)
					swimChoices[i].back() = {FLIGHT_ROW + k, swimChoices[i].back().axis, true, k, false, true};
			}
		const unsigned int made = (unsigned int)images[i]->numframes() - swimBase[i]; // (24, or 56 with a foot's eighths)
		for (unsigned int row = FIRST_ROW; row < FIRST_ROW + std::min(made, 56u); row++)
			add(row);
	}
}

// The picture for part i pointing `deg` (facing east; mirrored facing west).
// elbow: for a forearm, its upper arm's axis as drawn (-1 none): only
// pictures that bend the elbow forward, or nearly straight, are taken.
unsigned int SkeletalCreature::swimPick(int i, float deg, bool east, int lock, int notch, float elbow, float slack, bool eighths) const {
	const float want = east ? deg : std::fmod(540.0f - deg, 360.0f);
	std::vector<const SwimChoice*> c;
	auto bendsRight = [&](float axis) {
		if (elbow < 0)
			return true;
		float b = std::fmod(axis - elbow + 540.0f, 360.0f) - 180.0f; // (+: clockwise on screen)
		if (!east)
			b = -b; // (mirrored)
		return b <= slack && b >= -170.0f;
	};
	for (auto& s : swimChoices[i])
		if (!s.flight && (s.src < 4) == east && (lock < 0 || (int)s.src == lock + (east ? 0 : 4)) && bendsRight(s.axis) && (eighths || !s.eighth))
			c.push_back(&s);
	if (c.empty() && elbow >= 0)
		return swimPick(i, deg, east, lock, notch, -1, slack, eighths);
	if (c.empty() && lock >= 0)
		return swimPick(i, deg, east, -1, notch, elbow, slack, eighths);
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
	mx = x + adjustx + partx[0] + ((float)(int)j[0] + hx) / 2;
	my = y + adjusty + party[0] + ((float)(int)j[1] + hy) / 2;
	return true;
}

// ---- the body with its wings open (BreedTraits::FlightPictures) ----

void SkeletalCreature::addFlightPictures(const std::vector<BreedTraits::FlightPictures>& positions, int beat) {
	flightAt = wingPositions = 0;
	wingShift.clear();
	beatSpeed = beat;
	if (!images[0] || images[0]->numframes() < 10)
		return;
	const unsigned int plain = images[0]->numframes() / 10 * 10; // (the usual ones, for each stage of a pregnancy)
	// the middle of the body in a picture, four times over (as bodyMiddle)
	auto middle = [](const std::array<unsigned int, 12>& a, int c) { return 2 * (int)a[c] + (int)a[2 + c] + (int)a[4 + c]; };
	for (auto& p : positions) {
		if (!p.pictures || p.pictures->numframes() < 10 || p.joints.nolines < 10)
			continue;
		images[0] = imageManager::joined(images[0], plain + 10 * wingPositions, p.pictures, 10);
		for (unsigned int k = 0; k < 10; k++) {
			if (!wingPositions) {
				att[0].attachments[FLIGHT_ROW + k] = p.joints.attachments[k];
				att[0].noattachments[FLIGHT_ROW + k] = p.joints.noattachments[k];
			}
			const auto& first = att[0].attachments[FLIGHT_ROW + k];
			const auto& own = p.joints.attachments[k];
			wingShift.push_back({(int)std::lround((middle(first, 0) - middle(own, 0)) / 4.0f), (int)std::lround((middle(first, 1) - middle(own, 1)) / 4.0f)});
		}
		flightAt = plain;
		wingPositions++;
	}
}

unsigned int SkeletalCreature::beatingFrame(int part, unsigned int row, double ticks, int& dx, int& dy) const {
	const unsigned int first = pictureFrame(part, row);
	dx = dy = 0;
	if (!flightRow(part, row) || !flightAt || wingPositions < 2)
		return first;
	const unsigned int k = row - FLIGHT_ROW + 10 * FlyPoses::wingPosition(ticks, wingPositions, beatSpeed);
	dx = wingShift[k][0], dy = wingShift[k][1];
	return flightAt + k;
}

double SkeletalCreature::wingTicks() const {
	// (each creature in its own time, so that a flock does not beat as one)
	return (double)world.tickcount + (smoothMovement() ? drawnTickFraction() : 0.0f) + getUNID() % 16;
}

int SkeletalCreature::flightReach() const {
	if (!flightAt || !flightRow(0, pose[0]) || !images[0])
		return 0;
	int reach = 0;
	for (unsigned int k = pose[0] - FLIGHT_ROW; k < 10 * wingPositions; k += 10) {
		const int left = partx[0] + adjustx + wingShift[k][0], top = party[0] + adjusty + wingShift[k][1];
		reach = std::max({reach, -left, -top, left + (int)images[0]->width(flightAt + k) - drawnwidth, top + (int)images[0]->height(flightAt + k) - drawnheight});
	}
	return reach;
}

// the feet under water, by the owner's rule (2026-12-15): "when the leg is
// extended, so is the foot; when the leg is bending, so does the foot".
// A knee drawn bent more than FOOT_BENT degrees (the shin chosen, against
// the thigh chosen) keeps its foot at the angle it has to the shin
// standing (the breed's own pictures: foot 0 against shin 0), flexed; a
// straighter knee turns it a quarter further, toes along the shin. Tried
// against the owner's marks on a norn (underFeet, every 15 degrees, both
// ways): it chose the same foot in 128 of 130 cells, all but the draw in
// at 60 degrees diving (marked straight, its knee drawn bent 53-57).
// Then the owner's change (2026-12-15): "when legs are straight, only a
// slight forward-tilted foot. when they are bent, the ankle is also bent":
// straight, the sole (measured in the picture, heel to toes) along the
// shin tilted FOOT_TILT forward; bent, a quarter round from the shin. The
// quarter turns alone could not give a grendel's straight climbing kick a
// slight tilt (28 degrees forward or 62 back), so a foot is also turned
// by eighths (OPENC2E_SWIM_FEET_QUARTERS: quarters only, to compare).
// OPENC2E_SWIM_FEET_TABLE: underFeet instead (to compare);
// OPENC2E_SWIM_FEET_TILT: another tilt.
constexpr float FOOT_BENT = 40, FOOT_TILT = 20;
bool SkeletalCreature::footByLeg(int i, bool east, float& want) const {
	static const bool table = devenv("OPENC2E_SWIM_FEET_TABLE") != nullptr;
	static const float tilt = devenv("OPENC2E_SWIM_FEET_TILT") ? (float)std::atof(devenv("OPENC2E_SWIM_FEET_TILT")) : FOOT_TILT;
	if (table)
		return false;
	auto drawn = [&](int part, unsigned int row) {
		for (auto& c : swimChoices[part])
			if (c.row == row)
				return c.axis;
		return -1.0f;
	};
	const int shinPart = i == LFOOT ? LSHIN : RSHIN, thighPart = i == LFOOT ? LTHIGH : RTHIGH;
	float shin = drawn(shinPart, pose[shinPart]), thigh = drawn(thighPart, pose[thighPart]);
	if (shin < 0 || thigh < 0)
		return false;
	if (!east) // (to facing east's angles)
		shin = std::fmod(540.0f - shin, 360.0f), thigh = std::fmod(540.0f - thigh, 360.0f);
	const float bend = std::fmod(shin - thigh + 540.0f, 360.0f) - 180.0f; // (+: the shin folded back from the thigh)
	// the sole: the knee bent, the ankle bent, a quarter round toward the
	// front of the leg; else along the shin, tilted forward a little
	float sole = shin - (bend > FOOT_BENT ? 90.0f : tilt);
	// to the joints' axis swimPick compares (facing west: its own picture,
	// mirrored; swimPick mirrors the angle back)
	sole += east ? -swimSoleTurn[i][0] : swimSoleTurn[i][4];
	want = std::fmod(sole + 1080.0f, 360.0f);
	return true;
}

void SkeletalCreature::setSwimPose(bool surface, int frame, float pitch, bool east, int climbPose) {
	if (engine.version != 2)
		return;
	makeSwimFrames();
	float mx = 0, my = 0;
	const bool keep = calculated && bodyMiddle(mx, my);
	const auto& cycle = surface ? surfaceCycle() : underCycle();
	const int n = (int)cycle.size();
	Pose p = climbPose ? climbPoseOf(climbPose) : cycle[((frame % n) + n) % n];
	if (climbPose)
		surface = true; // (its angles are as the surface's; the head by `pitch`)
	if (!surface) {
		const int f = ((frame % n) + n) % n;
		if (std::fabs(pitch) < LEVEL_PITCH) {
			if (levelArms[f][0] >= 0)
				for (int side : {LARM, RARM}) {
					p.part[side].deg = levelArms[f][0];
					p.part[side == LARM ? LHAND : RHAND].deg = levelArms[f][1];
				}
		}
		p.part[LFOOT].notch = p.part[RFOOT].notch = underFeet[underFeetRow(pitch)][f];
	}
	if (carrying) // (holding it before the chest, both arms; the legs swim on)
		for (int side : {LARM, RARM}) {
			p.part[side].deg = surface ? 70 : 65;
			p.part[side == LARM ? LHAND : RHAND].deg = surface ? 20 : 15;
		}
	swim.on = true;
	swim.surface = surface;
	swim.frame = ((frame % n) + n) % n;
	swim.pitch = surface ? 0 : pitch;
	posedirection = east ? 0 : 1;
	for (int i = 0; i < PARTS; i++) {
		if (i == 1) {
			pose[i] = (surface && !climbPose ? 3 : headFor(pitch)) + (east ? 0 : 4);
			continue;
		}
		const Aim& a = p.part[east ? i : otherSide(i)];
		if (a.deg < 0)
			continue;
		float elbow = -1; // (a forearm: the axis of the upper arm just chosen)
		if (i == LHAND || i == RHAND)
			for (auto& s : swimChoices[i == LHAND ? LARM : RARM])
				if (s.row == pose[i == LHAND ? LARM : RARM])
					elbow = s.axis;
		const float slack = !surface && std::fabs(pitch) < LEVEL_PITCH ? ELBOW_SLACK_LEVEL : ELBOW_SLACK;
		float foot;
		if (!surface && (i == LFOOT || i == RFOOT) && a.lock >= 0 && footByLeg(i, east, foot))
			pose[i] = swimPick(i, foot, east, a.lock, 0, -1, 10, true);
		else
			pose[i] = swimPick(i, std::fmod(a.deg + swim.pitch + 720.0f, 360.0f), east, a.lock, a.notch, elbow, slack);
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

// developer aid: OPENC2E_SWIM_DEMO="x,y[,genus[,carry]]" takes the first living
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
	static int carryIt = 0;
	if (unid < 0) {
		if (sscanf(spec, "%f,%f,%d,%d", &sx, &sy, &genus, &carryIt) < 2)
			return false;
		if (!creature->isAlive() || carriedby || invehicle || (genus >= 0 && (int)creature->getGenus() != genus))
			return false;
		unid = getUNID();
		start = world.tickcount;
		cx = sx;
		cy = sy;
		fmt::print("* SWIM DEMO creature {} genus {} from {},{}\n", unid, (int)creature->getGenus(), sx, sy);
		// (",1" after the genus: it swims holding the nearest thing it can carry)
		if (carryIt && !carrying) {
			std::shared_ptr<Agent> best;
			float bestd = 1e9f;
			for (auto& a : world.agents)
				if (a && a.get() != this && !dynamic_cast<CreatureAgent*>(a.get()) && !a->carriedby && (a->attr & 2)) {
					const float d = std::hypot(a->x - x, a->y - y);
					if (d < bestd)
						bestd = d, best = a;
				}
			if (best) {
				carry(AgentRef(best));
				fmt::print("* SWIM DEMO carrying {} {} {}\n", (int)best->family, (int)best->genus, (int)best->species);
			}
		}
	}
	if ((int)getUNID() != unid)
		return false;
	// developer aid: OPENC2E_SWIM_POSES=DIR with the demo holds it still,
	// 150 px under, in each frame of the under-water stroke, pitched each
	// way (facing east, then west: from -90, straight up, to 90, straight
	// down, by 30 degrees or OPENC2E_SWIM_POSES_STEP), four ticks each, and saves a picture of the window at
	// each: DIR/pose-FACING-PITCH-FRAME.bmp. Then it stops the demo.
	static const char* posesDir = devenv("OPENC2E_SWIM_POSES");
	if (posesDir) {
		static const int step = std::clamp(devenv("OPENC2E_SWIM_POSES_STEP") ? std::atoi(devenv("OPENC2E_SWIM_POSES_STEP")) : 30, 5, 90); // (degrees between pitches)
		const int rows = 180 / step + 1, n = swimCycleLength(false), total = 2 * rows * n;
		const int k = (int)(world.tickcount - start) / 4;
		if (k >= total) {
			if (k == total && (world.tickcount - start) % 4 == 0)
				fmt::print("* SWIM POSES done\n");
			return true;
		}
		const bool east = k < rows * n;
		const int pitch = -90 + step * ((k % (rows * n)) / n), frame = k % n;
		setSwimPose(false, frame, (float)pitch, east);
		if ((world.tickcount - start) % 4 == 0) { // (each part's axis as drawn: thigh, shin, foot, near leg then far)
			auto axisOf = [&](int i) {
				for (auto& c : swimChoices[i])
					if (c.row == pose[i])
						return c.axis;
				return -1.0f;
			};
			fmt::print("* SWIM POSES axes {} {:+d} {} near {:.0f} {:.0f} {:.0f} far {:.0f} {:.0f} {:.0f}\n", east ? "east" : "west", pitch, frame,
				axisOf(east ? RTHIGH : LTHIGH), axisOf(east ? RSHIN : LSHIN), axisOf(east ? RFOOT : LFOOT),
				axisOf(east ? LTHIGH : RTHIGH), axisOf(east ? LSHIN : RSHIN), axisOf(east ? LFOOT : RFOOT));
		}
		float mx, my;
		if (bodyMiddle(mx, my))
			moveTo(x + sx - mx, y + sy + 150 - my);
		if (engine.camera) {
			if (engine.camera->trackedAgent())
				engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			engine.camera->moveToGlobal((int)sx - (int)engine.camera->getWidth() / 2, (int)(sy + 150) - (int)engine.camera->getHeight() / 2, jump);
		}
		if ((world.tickcount - start) % 4 == 2) // (in the middle: a picture is taken at the next drawing)
			get_backend()->requestScreenshot(fmt::format("{}/pose-{}-{:+03d}-{}.bmp", posesDir, east ? "east" : "west", pitch, frame));
		return true;
	}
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

// ---- phase 1: floating, paddling, climbing out ----

namespace {
float ceilingAt(const Room& r, float x) {
	const float w = std::max(1.0f, (float)r.x_right - (float)r.x_left);
	const float t = std::clamp((x - (float)r.x_left) / w, 0.0f, 1.0f);
	return (float)r.y_left_ceiling + ((float)r.y_right_ceiling - (float)r.y_left_ceiling) * t;
}
bool open(const std::shared_ptr<Room>& a, const std::shared_ptr<Room>& b) {
	return a == b || (world.map->hasDoor(a, b) && world.map->getDoorPerm(a, b) > 0);
}
// Whether one standing in a may be in b's water: the same room, a doorway
// between them, or a room between that opens to both. Not through a wall or
// a shut door.
bool reaches(const std::shared_ptr<Room>& a, const std::shared_ptr<Room>& b) {
	if (open(a, b))
		return true;
	for (auto& d : a->getDoors())
		if (d.first && d.second.perm > 0 && open(d.first, b))
			return true;
	return false;
}
constexpr int CLIMB_TICKS = 10;
const bool s_watch = devenv("OPENC2E_WATCH_SWIM") != nullptr; // developer aid: what each swimmer does
const bool s_throughWalls = devenv("OPENC2E_SWIM_THROUGH_WALLS") != nullptr; // developer aid: may start through a shut door, as before (to compare)
const bool s_noSwim = devenv("OPENC2E_NO_SWIM") != nullptr; // developer aid: deep water as before swimming (to compare)
// developer aid: OPENC2E_SWIM_SKILL=s sets every swimmer's three skills to s
// (0 to 1) as it goes in, for trying novices and strong swimmers
const float s_forceSkill = devenv("OPENC2E_SWIM_SKILL") ? (float)std::atof(devenv("OPENC2E_SWIM_SKILL")) : -1.0f;
// developer aid: OPENC2E_SWIM_AS_DROPPED=1 counts a creature a script
// moves (MVTO) into water under a ceiling as dropped there by the hand
const bool s_asDropped = devenv("OPENC2E_SWIM_AS_DROPPED") != nullptr;
constexpr float WATCH_RANGE_X = 400, WATCH_RANGE_Y = 250; // px: how near another must be to learn by watching

// its learning pace and ceiling (its Swimming gene and age)
void paceOf(Creature* c, float& rate, float& ceil) {
	const float z = c && dynamic_cast<oldCreature*>(c) ? dynamic_cast<oldCreature*>(c)->mindGenes.z[MG_SWIMMING] : 0.0f;
	rate = SwimPhysics::learnRate(z, c ? (int)c->getStage() : 3);
	ceil = SwimPhysics::ceiling(z);
}
} // namespace

// The water at or a little below (x, y): its surface (the top of the water
// rooms joined above, open floors between), its bed, and whether there is
// air above the surface.
static constexpr float UNDER_ROOF = 14.0f; // px: the middle of its body at least this far under a roof over the water (rock, a dock)
static constexpr float ON_BED = 8.0f; // px: and at least this far over the bed

bool SkeletalCreature::waterColumn(float x, float y, WaterColumn& c) {
	if (!world.map)
		return false;
	std::shared_ptr<Room> r;
	for (int dy = 0; dy <= 48 && !r; dy += 4)
		if (std::shared_ptr<Room> q = world.map->roomAt(x, y + dy); q && q->type == 2)
			r = q;
	// (nor in rock: a water-breather in the rock under the west dock swam in
	// it, was lifted onto the dock, and swam on where it had been, over and
	// over; owner, 2026-12-29: "weird jittery stuff happening with the
	// swimming creature on the western dock")
	if (!r || r->shutForGood())
		return false;
	c.room = r;
	std::shared_ptr<Room> top = r;
	for (int k = 0; k < 8; k++) {
		std::shared_ptr<Room> above = world.map->roomAt(x, ceilingAt(*top, x) - 2);
		if (!above || above->type != 2 || !open(top, above))
			break;
		top = above;
	}
	c.surface = ceilingAt(*top, x);
	std::shared_ptr<Room> air = world.map->roomAt(x, c.surface - 2);
	c.open = air && air->type != 2 && open(top, air) && air->floorYatX(x) >= c.surface - 3;
	// a dry strip on the water, thinner than a creature's head and
	// shoulders, is drawn as water: its top is the surface (Home's west sea,
	// room 131, y 682-720: its waves are drawn there)
	if (c.open && air->floorYatX(x) - ceilingAt(*air, x) < 45) {
		c.surface = ceilingAt(*air, x);
		// (open only where the strip's top is: under a dock whose planks
		// close it, room 133 over 131, it is water under a ceiling)
		std::shared_ptr<Room> over = world.map->roomAt(x, c.surface - 2);
		c.open = !over || over == air || open(air, over);
	}
	std::shared_ptr<Room> bottom = r;
	for (int k = 0; k < 8; k++) {
		std::shared_ptr<Room> below = world.map->roomAt(x, bottom->floorYatX(x) + 2);
		if (!below || below->type != 2 || !open(bottom, below))
			break;
		bottom = below;
	}
	c.bed = bottom->floorYatX(x);
	// (the wave is painted lower than the room's top in two pools)
	c.gap = 0;
	if (const float roomTop = ceilingAt(*top, x); c.surface == roomTop) {
		c.surface = PaintedWater::surface((float)top->x_left, (float)top->x_right, roomTop, x);
		c.gap = std::max(0.0f, c.surface - roomTop);
	}
	return true;
}

bool SkeletalCreature::underSurface(float x, float y) {
	std::shared_ptr<Room> r = world.map ? world.map->roomAt(x, y) : nullptr;
	return r && r->type == 2 && y >= PaintedWater::surface((float)r->x_left, (float)r->x_right, ceilingAt(*r, x), x);
}

// Whether it can paddle from fromX to toX at height y, in water whose
// surface is at `surface`: the same room, a doorway it fits through, or
// onto a beach (a dry floor no higher than that and no deeper than wading
// water: walking out of the water)
bool SkeletalCreature::swimPassable(float fromX, float toX, float y, float surface) const {
	std::shared_ptr<Room> a = world.map->roomAt(fromX, y), b = world.map->roomAt(toX, y);
	if (!b)
		return false;
	if (b->type != 2 && b->floorYatX(toX) < y - 6)
		return false; // (the ground beside the water)
	if (b->type != 2 && b->floorYatX(toX) > surface + SwimPhysics::WADE_DEPTH)
		return false; // (a dry room beside the water below its surface, as east of Home's west sea, room 200: no way out by paddling)
	if (!a || a == b)
		return true;
	return world.map->hasDoor(a, b) && world.map->getDoorPerm(a, b) >= size;
}

// A floor at x it could climb out onto from the water at `c`, or -1: the first dry room above the surface there, if its
// floor is a ledge within reach.
// (Water above the surface there is a sealed pocket, as under the east
// dock, room 31: passed over.)
float SkeletalCreature::ledgeAt(float x, const WaterColumn& c, float reach) const {
	const float surface = c.surface;
	for (float yy = surface - c.gap - 1; yy >= surface - reach - 4; yy -= 2) {
		std::shared_ptr<Room> r = world.map->roomAt(x, yy);
		if (!r || r->type == 2)
			continue;
		// (solid rock: room 161's floor is level with the flooded volcano's
		// water at its west end, and swimmers there climbed into the rock,
		// were lifted out, and came back; Plague Bunni, 2026-12-27)
		if (r->allDoorsShut())
			return -1;
		const float f = r->floorYatX(x);
		return SwimPhysics::climbable(surface, f, reach) ? f : -1;
	}
	return -1;
}

// Whether (x, y) is ground (rock, or below a dry room's floor): a ledge
// that juts out over the water stops a swimmer at the surface, whose head
// and shoulders are above it (east of the boat, room 142's floor rises to
// a ledge at x 7094 over the water of room 148).
bool SkeletalCreature::groundAt(float x, float y) {
	std::shared_ptr<Room> r = world.map->roomAt(x, y);
	return !r || (r->type != 2 && r->floorYatX(x) < y);
}

// The nearest way out along the surface that it notices: a ledge it can
// climb onto, or water shallow enough to stand in; within 600 px each way
// if it remembers it, else as far as it looks (SwimPhysics::sightAlong).
void SkeletalCreature::lookForWayOut(const WaterColumn& here) {
	water.outLooked = world.tickcount;
	water.outWay = 0;
	water.outWest = water.outEast = false;
	float best = 1e9f;
	const SwimPhysics::Skill& k = swimSkill();
	const float reach = SwimPhysics::reach(k), sight = SwimPhysics::sightAlong(k);
	auto noticed = [&](float cx, float cy) { return std::fabs(cx - water.x) <= sight || SwimPhysics::remembers(k, cx, cy); };
	for (int way : {-1, 1}) {
		float x = water.x, y = here.surface + 6;
		bool lastOpen = here.open; // (air over the water it has looked along so far)
		for (int step = 0; step < 60; step++) {
			const float nx = x + way * 10;
			WaterColumn c;
			const bool found = waterColumn(nx, y, c);
			// (under a ceiling, it looks on along the covered water to open
			// water; from open water, covered water ahead is the end)
			if (!swimPassable(x, nx, y, here.surface) || groundAt(nx, here.surface - here.gap - 6) || (found && !c.open && lastOpen)) {
				if (!lastOpen)
					break; // (no climbing out from under a ceiling)
				if (float f = ledgeAt(nx + way * 6, here, reach); f >= 0 && noticed(nx, f)) {
					(way < 0 ? water.outWest : water.outEast) = true;
					if (float d = std::fabs(nx - water.x); d < best)
						best = d, water.outWay = way, water.outX = nx;
				}
				break;
			}
			x = nx;
			if (found)
				lastOpen = c.open;
			if (!found || !SwimPhysics::deepEnough(c.surface, c.bed)) {
				if (noticed(x, here.surface)) {
					(way < 0 ? water.outWest : water.outEast) = true;
					if (float d = std::fabs(x - water.x); d < best)
						best = d, water.outWay = way, water.outX = x;
				}
				break;
			}
		}
	}
}

bool SkeletalCreature::deepWaterAt(float x, float y, float& surface, bool& open) {
	WaterColumn c;
	if (!world.map || !waterColumn(x, y, c) || !SwimPhysics::deepEnough(c.surface, c.bed))
		return false;
	surface = c.surface;
	open = c.open;
	return true;
}

SwimPhysics::Skill& SkeletalCreature::swimSkill() {
	static SwimPhysics::Skill skilled{1, 1, 1, 1, {}};
	auto* oc = dynamic_cast<oldCreature*>(creature);
	return oc ? oc->swimSkill : skilled;
}

// Each tick it swims: practice (afloat, or under water stroking; `moved` px swum, or tried), and, every
// second, what creatures near enough to watch learn from it.
void SkeletalCreature::swimLearnTick(float moved, bool under) {
	float rate, ceil;
	paceOf(creature, rate, ceil);
	SwimPhysics::Skill& k = swimSkill();
	if (under)
		SwimPhysics::learnUnder(k, rate, ceil);
	else
		SwimPhysics::learnAfloat(k, rate, ceil);
	SwimPhysics::learnStroke(k, rate, ceil, moved);
	if (world.tickcount < water.watchedAt + 10)
		return;
	const float ticks = water.watchedAt ? std::min(20.0f, (float)(world.tickcount - water.watchedAt)) : 10.0f;
	water.watchedAt = world.tickcount;
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* other = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!other || a.get() == this || !other->isAlive() || other->isAsleep() || other->isUnconscious())
			continue;
		if (std::fabs(a->x + a->getWidth() / 2.0f - water.x) > WATCH_RANGE_X || std::fabs(a->y + a->getHeight() / 2.0f - water.y) > WATCH_RANGE_Y)
			continue;
		float r, cl;
		paceOf(other, r, cl);
		SwimPhysics::learnByWatching(other->swimSkill, k, r, cl, ticks);
	}
}

// It found its way out at (x, y) (the floor it stands on, or the
// shallows' surface): it remembers that, and so does anyone watching.
void SkeletalCreature::swimLearnExit(float ex, float ey) {
	float rate, ceil;
	paceOf(creature, rate, ceil);
	SwimPhysics::learnExit(swimSkill(), rate, ceil, {ex, ey}, true);
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* other = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!other || a.get() == this || !other->isAlive() || other->isAsleep() || other->isUnconscious())
			continue;
		if (std::fabs(a->x + a->getWidth() / 2.0f - ex) > WATCH_RANGE_X || std::fabs(a->y + a->getHeight() / 2.0f - ey) > WATCH_RANGE_Y)
			continue;
		float r, cl;
		paceOf(other, r, cl);
		SwimPhysics::learnExit(other->swimSkill, r, cl, {ex, ey}, false);
	}
}

void SkeletalCreature::stopSwimming(const char* why, float floorY, float standX) {
	const float mx = water.x, my = water.y;
	const bool east = water.east;
	const bool out = water.climb >= 0 || std::string(why).rfind("shallow", 0) == 0;
	if (out && creature && creature->isAlive())
		swimLearnExit(floorY >= 0 ? standX : mx, floorY >= 0 ? floorY : my);
	water = Water();
	swimEnd();
	calculated = false;
	setPose(std::string(1, east ? '2' : '3') + std::string(14, '1'));
	float nx, ny;
	if (floorY >= 0) {
		// the lower foot on that floor, the middle of its body over standX
		const float feet = (float)std::max(attachmentY(11, 1), attachmentY(12, 1));
		if (bodyMiddle(nx, ny))
			moveTo(x + standX - nx, floorY - 1 - feet);
		// (and both feet on the ledge's side of its edge, which a climb puts
		// 22 px short of standX: with one out over the water, a climber fell
		// straight back in, or down through the rock into the little cave
		// under the west sea's east dock; about one climb in four there)
		if (out) {
			const float edge = standX - (east ? 22.0f : -22.0f);
			const float back = east ? std::min(attachmentX(11, 1), attachmentX(12, 1)) : std::max(attachmentX(11, 1), attachmentX(12, 1));
			const float over = east ? edge + 5 - (x + back) : edge - 5 - (x + back);
			if (east ? over > 0 : over < 0)
				moveTo(x + over, y);
		}
	} else if (bodyMiddle(nx, ny))
		moveTo(x + mx - nx, y + my - ny);
	velx = vely = 0;
	if (!carriedby && !invehicle)
		falling = true; // (its feet find the floor)
	if (s_watch)
		fmt::print("* WATCH SWIM t{} unid {} out at {:.0f},{:.0f} ({}); skill {:.2f} {:.2f} {:.2f} {:.2f}, {} ways out known\n", world.tickcount, getUNID(), x, y, why,
			swimSkill().stayUp, swimSkill().stroke, swimSkill().wayOut, swimSkill().under, swimSkill().exits.size());
}

// How a swimmer gets out onto a ledge (owner, 2026-12-15, from the mock-ups:
// the old glide was "smooth and weird"): amphibians hop out, everyone else
// hauls itself out (grab, pull, knee). Developer aid: OPENC2E_CLIMB_STYLE
// =hop has every swimmer hop out, =glide brings the old glide back.
static int climbStyleFor(bool amphibian) {
	static const char* e = devenv("OPENC2E_CLIMB_STYLE");
	if (e && std::string(e) == "hop")
		return 1;
	if (amphibian)
		return 1;
	return e && std::string(e) == "glide" ? 0 : 2;
}

void SkeletalCreature::startClimb(float ledge, float front, float dir, float surface) {
	auto* oc = dynamic_cast<oldCreature*>(creature);
	const bool amphibian = oc && oc->breathesWater();
	water.climb = 0;
	water.climbStyle = climbStyleFor(amphibian);
	swimRipple(water.x, surface, 0.9f);
	const Climb c = climbOnto(water.x, water.y, front, dir, ledge);
	water.fromX = c.fromX, water.fromY = c.fromY;
	water.toX = c.toX, water.toY = c.toY;
	water.floorY = c.floorY;
	water.standX = c.standX;
	water.east = c.east;
	// (from the bed: kicking up to the surface first, 12 px a tick)
	water.riseTicks = water.climbStyle == 1 ? std::max(0, (int)std::ceil((water.y - (surface + 8)) / 12.0f)) : 0;
	// a weak swimmer hauling itself out may not make it this time
	const float stroke = swimSkill().stroke;
	water.slips = water.climbStyle == 2 && stroke < 0.35f && ((getUNID() + world.tickcount / 64) % 3) != 0;
	if (s_watch)
		fmt::print("* WATCH SWIM t{} unid {} climbs out at {:.0f} onto floor {:.0f} ({}{})\n", world.tickcount, getUNID(), water.standX, ledge,
			water.climbStyle == 1 ? "hops" : water.climbStyle == 2 ? "hauls" : "glides", water.slips ? ", and slips back" : "");
}

bool SkeletalCreature::climbTick() {
	const int t = ++water.climb;
	// developer aid: OPENC2E_SHOT_CLIMBS=folder pictures every tick of each
	// climb out (the view on the climber), for looking at how it moves
	static const char* shots = devenv("OPENC2E_SHOT_CLIMBS");
	if (shots && engine.camera) {
		if (t == 1)
			engine.camera->moveToGlobal((int)water.fromX - (int)engine.camera->getWidth() / 2, (int)water.fromY - (int)engine.camera->getHeight() / 2 - 40, jump);
		get_backend()->requestScreenshot(fmt::format("{}/climb-{}-{:03}.png", shots, getUNID(), t));
		climbShotFrame = t; // (and on for a while after, as it stands: swimTick)
		climbShotsLeft = 50;
	}
	const auto ease = easeInOut;
	auto put = [&](float px, float py) {
		water.x = px, water.y = py;
		float mx, my;
		if (bodyMiddle(mx, my))
			moveTo(x + water.x - mx, y + water.y - my);
	};
	const float dir = water.east ? 1.0f : -1.0f;
	if (water.climbStyle == 1) {
		// hopping out (amphibians): kicking up from the bed, gathering at the
		// surface, then a hop in an arc onto the ledge
		const int rise = water.riseTicks;
		if (t <= rise) {
			setSwimPose(false, t / 2, -80, water.east);
			put(water.fromX, water.fromY - 12.0f * t);
			return true;
		}
		const ClimbStep s = hopOut({water.fromX, water.fromY - 12.0f * rise, water.toX, water.toY, water.floorY, water.standX, water.east}, t - rise);
		setSwimPose(true, 0, s.tip, water.east, s.pose);
		put(s.x, s.y);
		if (s.done)
			stopSwimming("hopped out", water.floorY, water.standX);
		return true;
	}
	if (water.climbStyle == 3) {
		// hopping in (amphibianHopIn): a crouch, then a hop up and out in an
		// arc down into the water, ripples where it goes in
		const int crouch = 3, arc = 9;
		if (t <= crouch) {
			setSwimPose(true, 0, 0, water.east, HOP_CROUCH);
			put(water.fromX, water.fromY + 2.0f * t);
			return true;
		}
		const float u = std::min(1.0f, (float)(t - crouch) / arc);
		const float y0 = water.fromY + 2.0f * crouch, y1 = water.toY, peak = y0 - 22;
		const float a = u < 0.3f ? (u / 0.3f) : (1 - u) / 0.7f;
		const float y = u < 0.3f ? y0 + (peak - y0) * (1 - (1 - a) * (1 - a)) : y1 + (peak - y1) * (1 - (1 - a) * (1 - a));
		const float before = water.y;
		setSwimPose(true, 0, u < 0.3f ? -30 : 45, water.east, HOP_STRETCH);
		put(water.fromX + (water.toX - water.fromX) * ease(u), y);
		if (before < water.floorY && water.y >= water.floorY)
			swimRipple(water.x, water.floorY, 1.0f);
		if (u >= 1) {
			// in: it falls into the water, and swims (swimTick) where it is
			// deep enough
			const bool east = water.east;
			water = Water();
			swimEnd();
			calculated = false;
			setPose(std::string(1, east ? '2' : '3') + std::string(14, '1'));
			velx = vely = 0;
			falling = true;
			if (s_watch) {
				auto* oc = dynamic_cast<oldCreature*>(creature);
				fmt::print("* WATCH SWIM t{} unid {} in the water at {:.0f},{:.0f} (hopped in; in water {}, dryness {:.2f})\n", world.tickcount, getUNID(), x, y,
					Drying::inWater(this) ? "yes" : "no", oc ? oc->dryness : -1.0f);
			}
		}
		return true;
	}
	if (water.climbStyle == 2) {
		// hauling out (SwimPhysics::haulOut)
		const ClimbStep s = haulOut({water.fromX, water.fromY, water.toX, water.toY, water.floorY, water.standX, water.east}, t);
		if (const int k = t - GRAB_TICKS - 1 - 2 * HEAVE_TICKS; water.slips && k >= 0 && k < HEAVE_TICKS) {
			// not strong enough for the third heave: sliding back into the water
			const float gx = water.fromX + dir * 4, gy = water.fromY - 4, at = gy + 2.0f / 3.0f * (water.floorY - 20 - gy);
			setSwimPose(true, 0, 0, water.east, CLIMB_GRAB);
			const float back = (float)(k + 1) / HEAVE_TICKS;
			put(gx + (water.fromX - gx) * back, at + (water.fromY - at) * back);
			if (k + 1 >= HEAVE_TICKS) {
				water.climb = -1;
				water.climbStyle = 0;
				water.climbAgain = world.tickcount + 60;
				swimRipple(water.x, water.fromY - 10, 0.7f);
				if (s_watch)
					fmt::print("* WATCH SWIM t{} unid {} slips back into the water\n", world.tickcount, getUNID());
			}
			return true;
		}
		setSwimPose(true, 0, 0, water.east, s.pose);
		put(s.x, s.y);
		if (s.done)
			stopSwimming("climbed out", water.floorY, water.standX);
		return true;
	}
	// the glide, as it was
	const float u = (float)t / CLIMB_TICKS;
	const float e = ease(u);
	setSwimPose(false, u < 0.5f ? 2 : 3, -60, water.east);
	put(water.fromX + (water.toX - water.fromX) * e, water.fromY + (water.toY - water.fromY) * e);
	if (t >= CLIMB_TICKS)
		stopSwimming("climbed out", water.floorY, water.standX);
	return true;
}

// An amphibian walking the bed (as it likes, walksTheBed, or in water too
// shallow to swim in); walking into the wall below a ledge that is in
// reach above the water, it kicks up and hops out (owner, 2026-12-15:
// "definitely B for amphibians"). Before, a wall under the water's edge
// stopped it for good.
bool SkeletalCreature::amphibianHopOut() {
	if (walledCount == hopWalledSeen)
		return false;
	hopWalledSeen = walledCount;
	if (!(walking || approaching) || eyesclosed || creature->isAsleep())
		return false;
	auto* oc = dynamic_cast<oldCreature*>(creature);
	// (one that breathes only water, an adult MerNorn, stays in it)
	if (!oc || oc->isUnconscious() || oc->breathesOnlyWater())
		return false;
	float mx, my;
	if (!bodyMiddle(mx, my))
		return false;
	WaterColumn c;
	if (!waterColumn(mx, my, c) || !c.open || my < c.surface)
		return false;
	const float dir = posedirection == 0 ? 1.0f : -1.0f;
	// the water's edge that way, at the surface (within 60 px)
	float front = mx;
	for (int i = 0; i < 12; i++) {
		WaterColumn a;
		if (!waterColumn(front + dir * 5, c.surface + 6, a) || !a.open || std::fabs(a.surface - c.surface) > 4)
			break;
		front += dir * 5;
	}
	if (std::fabs(front - mx) >= 60)
		return false;
	const float ledge = ledgeAt(front + dir * 8, c, SwimPhysics::MOST_REACH);
	if (ledge < 0)
		return false;
	water = Water();
	water.on = true;
	water.x = mx;
	water.y = my;
	startClimb(ledge, front, dir, c.surface);
	return true;
}

// A drying amphibian walking on raised planks over water it can get into
// (Drying::waterToHopInto: the incubator's boardwalk over its pool, a dock
// over the sea) crouches and hops down into it, forward and in an arc: the
// hop out, backwards. The incubator's pool lies wholly under its boardwalk,
// with no edge to walk in at, and frogs paced the boardwalk over it until
// they fainted (20 of 42 in a day's test of Home; 2026-12-15).
bool SkeletalCreature::amphibianHopIn() {
	if (world.tickcount < hopInAgain || falling || eyesclosed || creature->isAsleep())
		return false;
	hopInAgain = world.tickcount + 4; // (looked for a few times a second)
	auto* oc = dynamic_cast<oldCreature*>(creature);
	// (one that breathes only water hops in at once: it suffocates out of it)
	if (!oc || oc->isUnconscious() || (oc->dryness < 0.3f && !oc->breathesOnlyWater()) || Drying::inWater(this))
		return false;
	float mx, my;
	if (!bodyMiddle(mx, my))
		return false;
	const float feet = y + getHeight(), dir = posedirection == 0 ? 1.0f : -1.0f;
	float surface, landing;
	if (!Drying::waterToHopInto(mx, feet, surface))
		return false;
	// a little ahead if there is water there too, under the same planks (at
	// the west dock's end, a frog hopped ahead onto the shore: the check from
	// the dock's height passed through the shore's floor; 2026-12-16)
	const float ahead = mx + dir * 30.0f;
	const bool samePlanks = world.map->roomAt(ahead, feet - 2) == world.map->roomAt(mx, feet - 2);
	landing = samePlanks && Drying::waterToHopInto(ahead, feet, landing) ? ahead : mx;
	if (WaterColumn c; waterColumn(landing, surface + 2, c) && c.surface > surface)
		surface = c.surface; // (the wave painted, lower than the room's top)
	water = Water();
	water.on = true;
	water.x = water.fromX = mx;
	water.y = water.fromY = my;
	water.toX = landing;
	water.toY = surface + 26.0f; // (its middle just under the surface)
	water.floorY = surface;
	water.east = dir > 0;
	water.climb = 0;
	water.climbStyle = 3;
	hopInAgain = world.tickcount + 200;
	if (s_watch)
		fmt::print("* WATCH SWIM t{} unid {} hops into the water at {:.0f},{:.0f} from {:.0f},{:.0f}\n", world.tickcount, getUNID(), landing, surface, mx, feet);
	return true;
}

// A creature that breathes water swims like the rest, or sinks and walks
// the bed as it did before, as it likes (owner, 2026-12-16: "amphibians
// *can* also walk on the seabed, if they like"): spells of each, of half a
// minute to a minute and a half, two in five of them on the bed.
bool SkeletalCreature::walksTheBed() {
	static const bool never = devenv("OPENC2E_NO_BED_WALK") != nullptr; // developer aid: it always swims
	if (never)
		return false;
	if (world.tickcount >= bedSpellUntil) {
		const unsigned int h = (getUNID() * 2654435761u) ^ (world.tickcount * 40503u);
		const bool was = bedWalking;
		bedWalking = (h >> 7) % 100 < 40;
		bedSpellUntil = world.tickcount + 300 + (h >> 13) % 600;
		if (s_watch && bedWalking != was)
			fmt::print("* WATCH SWIM t{} unid {} {} for {} ticks\n", world.tickcount, getUNID(), bedWalking ? "walks the bed" : "swims", bedSpellUntil - world.tickcount);
	}
	return bedWalking;
}

// One with a land form (an adult MerNorn, oldCreature::hasLandForm) has
// its fish's tail in the water and legs out of it (owner, 2026-12-16): its
// tail is drawn as its leg parts (c-h), so out of the water those are drawn
// from its childhood's legs, grown to its size (skeletonInit). The form changes once it has been in or out of the
// water for 8 ticks, so the waterline does not flicker it.
void SkeletalCreature::landLegsTick() {
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (engine.version != 2 || !world.map || !oc || !(oc->hasLandForm() || tailLegs)) {
		if (landLegs == 1) {
			landLegs = -1;
			skeletonInit();
		}
		landLegs = -1;
		return;
	}
	if (paused)
		return;
	const int want = water.on || Drying::inWater(this) ? 0 : 1;
	if (landLegs < 0) {
		landLegs = want;
		if (want)
			skeletonInit();
		return;
	}
	if (want == landLegs) {
		landLegsFor = 0;
		return;
	}
	if (++landLegsFor < 8)
		return;
	landLegsFor = 0;
	landLegs = want;
	skeletonInit();
	// (achievements: legs on land; the tail again, back in the water)
	if (world.history) {
		const std::string mon = world.history->findMoniker(creature->getGenome());
		if (want == 1) {
			Achievements::note("sea_legs", mon);
			grewLegs = true;
		} else if (grewLegs)
			Achievements::note("ebb_and_flow", mon);
	}
	if (s_watch)
		fmt::print("* WATCH SWIM t{} unid {} {} at {:.0f},{:.0f}\n", world.tickcount, getUNID(), want ? "grows legs" : "grows its tail", x + getWidth() / 2.0f, y + getHeight());
}

bool SkeletalCreature::swimTick() {
	if (engine.version != 2 || !world.map || !creature || s_noSwim)
		return false;
	// (OPENC2E_SHOT_CLIMBS: the pictures go on after a climb, as it stands)
	if (climbShotsLeft > 0 && water.climb < 0)
		if (const char* shots = devenv("OPENC2E_SHOT_CLIMBS")) {
			climbShotsLeft--;
			get_backend()->requestScreenshot(fmt::format("{}/climb-{}-{:03}.png", shots, getUNID(), ++climbShotFrame));
		}
	auto* oc = dynamic_cast<oldCreature*>(creature);
	// (the dead sink, as before)
	// (an amphibian hopping out from the bed: amphibianHopOut; or in off
	// raised planks: amphibianHopIn)
	const bool breather = oc && oc->breathesWater();
	// ("Creatures can swim" unticked: as in C2, all but those born to it)
	if (!breather && !tailLegs && !NewVerbs::swimming()) {
		if (water.on)
			stopSwimming("swimming is off");
		return false;
	}
	if (breather && !carriedby && !invehicle && !heldByScript() && creature->isAlive() && (water.climb >= 0 || amphibianHopOut() || amphibianHopIn()))
		return climbTick();
	if (carriedby || invehicle || heldByScript() || !creature->isAlive()) {
		hatchedInWater = false; // (helped out)
		if (water.on)
			stopSwimming(carriedby ? "carried" : invehicle ? "in a vehicle" : heldByScript() ? "held by a script" : "died");
		return false;
	}
	// (developer aid: on land too, so its mind knows it can swim)
	if (s_forceSkill >= 0 && oc)
		oc->swimSkill.stayUp = oc->swimSkill.stroke = oc->swimSkill.wayOut = oc->swimSkill.under = std::clamp(s_forceSkill, 0.0f, 1.0f);
	// A creature whose genome breathes water (Frog Norns, MerNorns) swims
	// like the rest (owner, 2026-12-16: "all creatures should swim like the
	// rest"; before, it sank and walked the bed), and is born to it: the
	// best of swimmers, from the first (not the lightning's water-breathing,
	// which passes). Its swim needs no air: it dives with a full breath
	// (breathLeft), and it never tires afloat.
	// So is one with a fish's tail (hasTail), whatever it breathes.
	else if ((breather && !Lightning::waterBreather(this)) || tailLegs)
		oc->swimSkill.stayUp = oc->swimSkill.stroke = oc->swimSkill.wayOut = oc->swimSkill.under = 1.0f;
	// and it walks the bed when it likes (walksTheBed): it sinks, and walks
	// (never one with a fish's tail: it always swims; owner, 2026-12-16)
	// (nor one that is hungry, or on its way to something out of the water)
	if (breather && !tailLegs && !(oc && oc->mindSurface) && walksTheBed()) {
		if (water.on && water.climb < 0)
			stopSwimming("walks the bed");
		if (!water.on)
			return false;
	}
	// (a baby hatched in the water, on dry land by its own way)
	if (hatchedInWater && !water.on && !falling && world.tickcount % 10 == 0) {
		float mx, my;
		std::shared_ptr<Room> r = calculated && bodyMiddle(mx, my) ? world.map->roomAt(mx, my) : nullptr;
		if (r && r->type != 2) {
			hatchedInWater = false;
			Achievements::note("in_at_the_deep_end", world.history->findMoniker(creature->getGenome()));
		}
	}
	if (!water.on) {
		float mx, my;
		WaterColumn c;
		if (!calculated || !bodyMiddle(mx, my) || !waterColumn(mx, my, c) || !SwimPhysics::deepEnough(c.surface, c.bed) || my < c.surface - 2)
			return false;
		// The water it leans over must be water it can get to from where its
		// feet are: one against the airlock's wall has its middle over the sea
		// on the other side, and swam away through the shut door (owner's
		// clip, 2026-12-31: "that shouldn't be possible").
		// (Falling, as one just let go by the hand, by where its foot is, not
		// its box: against that wall the box's middle is over the sea too.)
		std::shared_ptr<Room> stands = !falling ? downfootroom : nullptr;
		if (!stands) {
			const int foot = downfoot_left ? 11 : 12;
			stands = world.map->roomAt(x + (float)attachmentX(foot, 1), y + (float)attachmentY(foot, 1) - 2.0f);
		}
		if (stands && c.room && !s_throughWalls && !reaches(stands, c.room)) {
			if (s_watch && world.tickcount % 20 == 0)
				fmt::print("* WATCH SWIM t{} unid {} kept from water at {:.0f},{:.0f}: room {} does not open to {}\n", world.tickcount, getUNID(), mx, my, stands->id, c.room->id);
			return false;
		}
		// Under a ceiling it swims only when dropped there (by the hand,
		// or another that carried it), its feet in the water too, and where
		// there is a way through the water to air. Otherwise such water is
		// walked as before swimming: Home's seabed below the submarine,
		// where the submarine sets creatures down to explore on a held
		// breath; and a creature against the wall of a dry room beside water
		// behind shut doors (rooms 14 and 155) is not swimming through it.
		if (!c.open) {
			const bool dropped = (lastCarriedTick && world.tickcount <= lastCarriedTick + 50) || (s_asDropped && lastScriptMoveTick && world.tickcount <= lastScriptMoveTick + 50);
			// (one with a fish's tail swims there too, and one that breathes water)
			if (!dropped && !tailLegs && !livesUnderWater())
				return false;
			std::shared_ptr<Room> feet = world.map->roomAt(x + getWidth() / 2.0f, y + getHeight() - 2.0f);
			std::shared_ptr<Room> wet = world.map->roomAt(mx, my);
			if (!feet || feet->type != 2 || !wet || wet->type != 2)
				return false;
			std::vector<std::pair<float, float>> pts;
			float len;
			// (no way up to air: fine for a tail that breathes water)
			if (!swimRoute(mx, my, -1, 0, pts, len) && !(tailLegs && breather) && !livesUnderWater())
				return false;
		}
		water = Water();
		water.on = true;
		water.x = mx;
		water.y = my;
		water.vy = std::clamp(vely, -5.0f, 20.0f); // (the water breaks its fall)
		water.vx = std::clamp(velx, -6.0f, 6.0f) * 0.3f;
		water.east = posedirection != 1;
		water.since = world.tickcount;
		water.tickX = mx, water.tickY = my;
		if (!breather && creature->getStage() == baby && creature->getAge() <= 50 && my > c.surface + 60)
			hatchedInWater = true;
		if (c.open && water.vy > 3) // (it fell in)
			swimSplash(mx, c.surface, (water.vy - 3) / 12);
		falling = false;
		fallTracking = false;
		velx = vely = 0;
		downfootroom.reset();
		if (s_watch)
			fmt::print("* WATCH SWIM t{} unid {} in at {:.0f},{:.0f} surface {:.0f} bed {:.0f}{}{}; skill {:.2f} {:.2f} {:.2f} {:.2f}, {} ways out known; foot at {:.0f} in room {}\n", world.tickcount, getUNID(), mx, my, c.surface, c.bed,
				c.open ? "" : " (under a ceiling)", oc && oc->mindIntoWater && !(lastCarriedTick && world.tickcount <= lastCarriedTick + 50) ? " (on purpose)" : "", swimSkill().stayUp, swimSkill().stroke, swimSkill().wayOut, swimSkill().under, swimSkill().exits.size(), x + (float)attachmentX(downfoot_left ? 11 : 12, 1), stands ? (int)stands->id : -1);
	}
	const bool awake = !creature->isAsleep() && !(oc && oc->isUnconscious());
	water.tickX = water.x, water.tickY = water.y; // (drawn gliding from here: swimGlide)

	// climbing out onto a ledge
	if (water.climb >= 0)
		return climbTick();

	WaterColumn c;
	if (!waterColumn(water.x, water.y, c) || !SwimPhysics::deepEnough(c.surface, c.bed)) {
		stopSwimming("shallow, or out of the water"); // (it stands, or falls back in)
		return true;
	}
	const SwimPhysics::Skill& k = swimSkill();
	if (!breather || water.afloat < 600) // (one that breathes water never tires: endurance)
		water.afloat++;
	const float floatLine = c.surface + SwimPhysics::ridesLow(k, water.afloat, world.tickcount);
	// under water: diving for something, making for air, or under a ceiling
	if (diveTick(c, awake, floatLine))
		return true;
	if (world.tickcount >= water.outLooked + 10 || water.outLooked == 0)
		lookForWayOut(c);

	// which way: toward something its mind is going for; across the water
	// to the far side of a crossing its mind knows and is making (mindSwimTo:
	// the way to it, not the way it faces, for the shore's edges turn a
	// walker round as it steps off, 2026-12-15); across the water the way
	// its mind walks, if it means to swim and sees a way out on that side;
	// else out of the water (not one that breathes water: it is at home in
	// it, and goes where its mind walks); else as its mind walks
	int way = 0;
	if (awake) {
		const bool knows = oc && oc->mindIntoWater && oc->mindSwimTo >= 0 && std::fabs(oc->mindSwimTo - water.x) > 40;
		const bool crossing = oc && oc->mindIntoWater && water.wish && (water.wish < 0 ? water.outWest : water.outEast);
		if (water.wishApproach && water.wish)
			way = water.wish;
		else if (knows)
			way = oc->mindSwimTo < water.x ? -1 : 1;
		else if (crossing)
			way = water.wish;
		else if (water.outWay && !breather)
			way = std::fabs(water.outX - water.x) < 2 ? 0 : (water.outX < water.x ? -1 : 1);
		else
			way = water.wish;
	}
	if (way)
		water.east = way > 0;

	// up and down, then across: a novice rides low and bobs, tires, pushes
	// up weakly and paddles slowly (SwimPhysics.h)
	SwimPhysics::Body b{water.y, water.vy, water.vx};
	const bool full = (bool)carrying; // (its hands full: legs only)
	SwimPhysics::stepUpDown(b, floatLine, c.bed, awake ? SwimPhysics::swimUpPush(k) * (full ? SwimPhysics::CARRY_UP : 1.0f) : 0.0f);
	SwimPhysics::stepAcross(b, way, stagePace(creature->getStage()) * SwimPhysics::paddlePace(k) * SwimPhysics::carryPace(full));
	water.y = b.y;
	water.vy = b.vy;
	water.vx = b.vx;
	const float effort = std::fabs(b.vx); // (paddling against a wall is practice too)
	const float probeY = std::max(water.y, c.surface + 4);
	if (water.vx != 0) {
		const float dir = water.vx > 0 ? 1.0f : -1.0f;
		const float front = water.x + dir * HALF_WIDTH, to = front + water.vx;
		WaterColumn ahead;
		// (water under a ceiling, as under a dock, stops a swimmer coming from
		// open water, who climbs onto the dock from its side; one already
		// under it swims on out: blocked there, its only way on was to climb
		// up through the planks onto the dock, where it did not hold, and it
		// bobbed up and down under the west sea's dock for good; Caitlin's
		// world, 2026-12-15). One that lives under water goes in, but under
		// the edge of the roof, not over it: at the height of the surface it
		// went into the rock on top and stuck there (the flooded volcano's
		// west end, x 6930; Plague Bunni's MerNorns, 2026-12-27).
		const bool roofed = c.open && waterColumn(to, probeY, ahead) && !ahead.open;
		const bool covered = roofed && !livesUnderWater();
		const bool ducks = roofed && !covered && water.y < ahead.surface + UNDER_ROOF;
		const bool passable = swimPassable(front, to, probeY, c.surface), ground = water.y - c.surface < 30 && groundAt(to, c.surface - c.gap - 6);
		if (s_watch && (!passable || covered || ground) && world.tickcount % 20 == 0)
			fmt::print("* WATCH SWIM t{} unid {} blocked going {} at {:.0f}:{}{}{}\n", world.tickcount, getUNID(), dir > 0 ? "east" : "west", to, passable ? "" : " not passable",
				covered ? " covered" : "", ground ? " ground" : "");
		if (!passable || covered || ground) {
			// a ledge in reach: climbing out, if it is at the surface
			// (not from under a ceiling: the floor over it is not a ledge, and
			// climbing "out" up through a dock's planks it fell back through;
			// and never one that breathes only water, an adult MerNorn)
			// (and one with a land form, only on its way to something there: the
			// sea is its home, and it does not wander out of it)
			const bool idle = oc && oc->hasLandForm() && livesUnderWater() && !oc->mindSurface && !water.wishApproach;
			float ledge = awake && !idle && c.open && !(oc && oc->breathesOnlyWater()) && water.y - c.surface < 12 + 12 * (1 - k.stayUp) ? ledgeAt(to + dir * 6, c, SwimPhysics::reach(k)) : -1;
			if (ledge >= 0 && world.tickcount >= water.climbAgain)
				startClimb(ledge, front, dir, c.surface);
			water.vx = 0;
		} else if (ducks) {
			water.y = std::min(ahead.surface + UNDER_ROOF, water.tickY + 4);
			water.vx = water.vy = 0;
		} else
			water.x += water.vx;
	}
	swimLearnTick(water.climb < 0 ? effort : 0.0f, false);

	// the pose: paddling at the surface; swimming up from deeper
	const bool deep = water.y - floatLine > SwimPhysics::SWIM_UP_DEPTH;
	if (deep && awake)
		setSwimPose(false, strokeFrame(world.tickcount), way ? -45.0f : -70.0f, water.east);
	else
		setSwimPose(true, awake ? paddleFrame(world.tickcount, way != 0) : 1, 0, water.east);
	// ripples spreading from it at the surface: paddling, treading water, or limp
	if (!deep && world.tickcount >= swimFx.lastRipple + (!awake ? 30u : way ? 6u : 12u)) {
		swimRipple(water.x, c.surface, !awake ? 0.35f : way ? 0.8f : 0.5f);
		// a stroke now and then is heard (every one would be a racket)
		if (awake && way && (world.tickcount + getUNID()) % 30 < 6)
			swimSound(((world.tickcount / 30) & 1) ? "lap1" : "lap2");
	}
	float mx, my;
	if (bodyMiddle(mx, my))
		moveTo(x + water.x - mx, y + water.y - my);
	if (s_watch && world.tickcount % 20 == 0) {
		auto* c2 = dynamic_cast<oldCreature*>(creature);
		fmt::print("* WATCH SWIM t{} unid {} at {:.0f},{:.0f} depth {:.0f} way {} out {} {:.0f} wish {}{}{}; mouth {:.0f} under, breath {:.2f}, afloat {}\n", world.tickcount, getUNID(), water.x, water.y,
			water.y - c.surface, way, water.outWay, water.outX, water.wish, water.wishApproach ? " approach" : "",
			oc && oc->mindSwimTo >= 0 ? fmt::format(" crossing to {:.0f}{}", oc->mindSwimTo, oc->mindIntoWater ? "" : " (not meaning to swim)") : std::string(), y + attachmentY(1, 1) - c.surface, c2 ? c2->breathLeft() : 1.0f, water.afloat);
	}
	return true;
}

// ---- phase 2: diving ----

namespace {
constexpr float PI = 3.14159265f;
constexpr float BREATH_TICKS = 800; // ticks a full breath lasts under water (oldCreature::breathTicks)
// developer aid: OPENC2E_SWIM_GO_FOR="family genus species" has every
// swimmer go for the nearest object of that kind as though its mind chose
// to (for trying diving where nothing calls for it)
struct GoFor {
	int f = -1, g = -1, s = -1;
	GoFor() {
		if (const char* e = devenv("OPENC2E_SWIM_GO_FOR"))
			if (sscanf(e, "%d %d %d", &f, &g, &s) != 3)
				f = -1;
	}
};
const GoFor s_goFor;

// Every water room, where the doorways between them are, and where each
// has air above it; made again when the rooms change. (Doors' perms are
// read as it goes: scripts open and shut them.)
struct WaterNet {
	unsigned int generation = ~0u;
	size_t roomCount = 0;
	const Room* first = nullptr;
	std::vector<std::shared_ptr<Room>> rooms;
	struct Link {
		int to;
		float x0, y0, x1, y1; // the doorway, end to end
	};
	std::vector<std::vector<Link>> links;
	struct Air {
		float x;
		std::shared_ptr<Room> above;
		std::shared_ptr<Room> over; // over a thin strip drawn as water (waterColumn), if any: shut, there is no air here (under a dock)
	};
	std::vector<std::vector<Air>> air;
	int indexOf(const std::shared_ptr<Room>& r) const {
		for (size_t i = 0; i < rooms.size(); i++)
			if (rooms[i] == r)
				return (int)i;
		return -1;
	}
};

// the doorway between two rooms, side by side or one on the other, end
// to end (less 14 px at each end: a swimmer passes through, not at its edge)
bool doorway(Room& a, Room& b, WaterNet::Link& l) {
	auto inset = [&] {
		const float len = std::hypot(l.x1 - l.x0, l.y1 - l.y0), in = std::min(14.0f, len / 2 - 0.5f);
		if (len > 0 && in > 0) {
			const float ux = (l.x1 - l.x0) / len, uy = (l.y1 - l.y0) / len;
			l.x0 += ux * in, l.y0 += uy * in, l.x1 -= ux * in, l.y1 -= uy * in;
		}
		return true;
	};
	for (int side = 0; side < 2; side++) {
		Room& w = side ? b : a;
		Room& e = side ? a : b;
		if (std::abs((int)w.x_right - (int)e.x_left) <= 2) {
			const float ex = (float)e.x_left;
			const float top = std::max(ceilingAt(w, ex), ceilingAt(e, ex)), bottom = std::min(w.floorYatX(ex), e.floorYatX(ex));
			if (bottom > top) {
				l.x0 = l.x1 = ex, l.y0 = top, l.y1 = bottom;
				return inset();
			}
		}
	}
	const float lo = (float)std::max(a.x_left, b.x_left), hi = (float)std::min(a.x_right, b.x_right);
	if (hi > lo) {
		const float m = (lo + hi) / 2;
		for (int side = 0; side < 2; side++) {
			Room& upper = side ? b : a;
			Room& lower = side ? a : b;
			if (std::fabs(upper.floorYatX(m) - ceilingAt(lower, m)) <= 4) {
				l.x0 = lo, l.y0 = ceilingAt(lower, lo), l.x1 = hi, l.y1 = ceilingAt(lower, hi);
				return inset();
			}
		}
	}
	return false;
}

// the point of a doorway nearest (x, y)
void nearestOn(const WaterNet::Link& l, float x, float y, float& px, float& py) {
	const float dx = l.x1 - l.x0, dy = l.y1 - l.y0, len2 = dx * dx + dy * dy;
	const float t = len2 > 0 ? std::clamp(((x - l.x0) * dx + (y - l.y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
	px = l.x0 + dx * t, py = l.y0 + dy * t;
}

WaterNet& waterNet() {
	static WaterNet n;
	const auto& all = world.map->getRooms();
	if (n.generation == Room::boundsGeneration && n.roomCount == all.size() && n.first == (all.empty() ? nullptr : all[0].get()))
		return n;
	n = WaterNet();
	n.generation = Room::boundsGeneration;
	n.roomCount = all.size();
	n.first = all.empty() ? nullptr : all[0].get();
	for (auto& r : all)
		if (r && r->type == 2)
			n.rooms.push_back(r);
	n.links.resize(n.rooms.size());
	n.air.resize(n.rooms.size());
	for (size_t i = 0; i < n.rooms.size(); i++) {
		Room& a = *n.rooms[i];
		for (size_t j = 0; j < n.rooms.size(); j++) {
			WaterNet::Link l{(int)j, 0, 0, 0, 0};
			if (i != j && world.map->hasDoor(n.rooms[i], n.rooms[j]) && doorway(a, *n.rooms[j], l))
				n.links[i].push_back(l);
		}
		for (float x = (float)a.x_left + 12; x <= (float)a.x_right - 12; x += 8) {
			const float top = ceilingAt(a, x);
			std::shared_ptr<Room> above = world.map->roomAt(x, top - 2);
			if (above && above->type != 2 && world.map->hasDoor(n.rooms[i], above) && above->floorYatX(x) >= top - 3) {
				std::shared_ptr<Room> over;
				if (const float roof = ceilingAt(*above, x); above->floorYatX(x) - roof < 45)
					if (over = world.map->roomAt(x, roof - 2); over == above)
						over.reset();
				n.air[i].push_back({x, above, over});
			}
		}
	}
	return n;
}
} // namespace

// The way through the water from (x, y) to air (gx < 0: the nearest place
// with air above it) or to (gx, gy), by doorways it fits through.
bool SkeletalCreature::swimRoute(float x, float y, float gx, float gy, std::vector<std::pair<float, float>>& points, float& length) const {
	WaterNet& n = waterNet();
	int s = -1;
	for (float dy = 0; dy <= 40 && s < 0; dy += 4) // (floating, the middle of its body may be just above the water)
		s = n.indexOf(world.map->roomAt(x, y + dy));
	if (s < 0)
		return false;
	int g = -1;
	if (gx >= 0 && (g = n.indexOf(world.map->roomAt(gx, gy))) < 0)
		return false;
	const int count = (int)n.rooms.size();
	std::vector<float> dist(count, 1e9f), px(count), py(count);
	std::vector<int> prev(count, -1);
	std::vector<bool> done(count, false);
	dist[s] = 0, px[s] = x, py[s] = y;
	float best = 1e9f, bx = 0, by = 0;
	int bestRoom = -1;
	for (;;) {
		int u = -1;
		for (int i = 0; i < count; i++)
			if (!done[i] && dist[i] < 1e9f && (u < 0 || dist[i] < dist[u]))
				u = i;
		if (u < 0 || dist[u] >= best)
			break;
		done[u] = true;
		float ex = gx, ey = gy;
		bool end = u == g;
		if (g < 0) { // (air: the nearest place along this room with air above)
			float bd = 1e9f;
			for (auto& a : n.air[u])
				if (std::fabs(a.x - px[u]) < bd && world.map->getDoorPerm(n.rooms[u], a.above) > 0 && (!a.over || open(a.above, a.over)))
					bd = std::fabs(a.x - px[u]), ex = a.x, end = true;
			ey = end ? ceilingAt(*n.rooms[u], ex) : 0;
		}
		if (end)
			if (float d = dist[u] + std::hypot(ex - px[u], ey - py[u]); d < best)
				best = d, bestRoom = u, bx = ex, by = ey;
		for (auto& l : n.links[u]) {
			if (done[l.to] || world.map->getDoorPerm(n.rooms[u], n.rooms[l.to]) < (int)size)
				continue;
			float lx, ly; // (through the doorway where it is nearest)
			nearestOn(l, px[u], py[u], lx, ly);
			if (float d = dist[u] + std::hypot(lx - px[u], ly - py[u]); d < dist[l.to])
				dist[l.to] = d, prev[l.to] = u, px[l.to] = lx, py[l.to] = ly;
		}
	}
	if (bestRoom < 0)
		return false;
	points.clear();
	points.push_back({bx, by});
	for (int v = bestRoom; prev[v] >= 0; v = prev[v])
		points.push_back({px[v], py[v]});
	std::reverse(points.begin(), points.end());
	length = best;
	return true;
}

// whether a swimmer in `here` can be at (x, y): water, in that room or
// one joined to it by a doorway it fits through, and over its floor: a sea
// room's bed is drawn well above the bottom of the room (75 px in the east
// sea), and a sleeper sank through it to there (owner's clip, 2026-12-31:
// "when asleep, this creature sank below the floor of the sea")
bool SkeletalCreature::swimmableFrom(const std::shared_ptr<Room>& here, float x, float y) const {
	std::shared_ptr<Room> r = world.map->roomAt(x, y);
	if (!r || r->type != 2 || y > r->floorYatX(x))
		return false;
	return r == here || (here && world.map->hasDoor(here, r) && world.map->getDoorPerm(here, r) >= (int)size);
}

bool SkeletalCreature::livesUnderWater() {
	static const bool off = devenv("OPENC2E_NO_DEEP_LIVING") != nullptr; // developer aid: as before (to compare)
	auto* oc = dynamic_cast<oldCreature*>(creature);
	return !off && engine.version == 2 && oc && oc->breathesWater() && !Lightning::waterBreather(this);
}

bool SkeletalCreature::leftInWater(Agent* vehicle) {
	// (one on its way out of the water, for food or anything else on land,
	// takes the boat: it was the way ashore from the west sea)
	auto* oc = dynamic_cast<oldCreature*>(creature);
	return livesUnderWater() && !(oc && oc->mindSurface) && approachtarget.get() != vehicle && (water.on || Drying::inWater(this));
}

// looked for every 40 ticks (the way to each is reckoned)
void SkeletalCreature::swimmableRooms(std::vector<WaterRoomNear>& out) {
	constexpr float FAR = 2500; // px through the water
	if (!waterRoomsLooked || world.tickcount >= waterRoomsLooked + 40) {
		waterRoomsLooked = world.tickcount;
		waterRoomsKnown.clear();
		for (auto& r : waterNet().rooms) {
			// (a place in it, clear of its walls, floor, and ceiling)
			const float width = (float)r->x_right - (float)r->x_left, room = std::max(0.0f, width / 2 - 40);
			const float rx = ((float)r->x_left + (float)r->x_right) / 2 + room * ((rand() % 201) - 100) / 100.0f;
			const float top = ceilingAt(*r, rx) + SwimPhysics::KEEP_OFF, bottom = r->floorYatX(rx) - SwimPhysics::KEEP_OFF;
			if (width < 60 || bottom < top || std::fabs(rx - water.x) > FAR)
				continue;
			const float ry = top + (bottom - top) * (rand() % 101) / 100.0f;
			std::vector<std::pair<float, float>> pts;
			float len;
			if (swimRoute(water.x, water.y, rx, ry, pts, len) && len <= FAR)
				waterRoomsKnown.push_back({(int)r->id, rx, ry, len});
		}
	}
	out = waterRoomsKnown;
}

// One tick under water. It goes under for what its mind is going for when
// that is under water (if its breath allows), makes for air when its
// breath says so (SwimPhysics::headsForAir), and in water under a ceiling
// is under throughout. One that breathes water lives there (livesUnderWater). False: it is at the surface (paddling, swimTick).
bool SkeletalCreature::diveTick(const WaterColumn& c, bool awake, float floatLine) {
	auto* oc = dynamic_cast<oldCreature*>(creature);
	SwimPhysics::Skill& k = swimSkill();
	const float breath = oc ? oc->breathLeft() : 1.0f;
	const float speed = SwimPhysics::UNDER_SPEED * stagePace(creature->getStage()) * SwimPhysics::divePace(k) * SwimPhysics::carryPace((bool)carrying);
	if (!water.under && breath >= 0.95f)
		water.toAir = false; // (it has breathed)

	// (up in the rock over a roofed stretch: down into the water again)
	if (!c.open && water.y < c.surface + UNDER_ROOF)
		water.y = std::min(c.surface + UNDER_ROOF, water.y + 4);
	// (down in the ground under the bed, as sleepers sank before 0.110.0: up
	// onto it again)
	if (water.y > c.bed - ON_BED && c.bed - c.surface > UNDER_ROOF + ON_BED)
		water.y = std::max(c.bed - ON_BED, water.y - 4);

	// what its mind is going for, if that is under water
	Agent* want = nullptr;
	float gx = -1, gy = 0;
	if (awake && !water.toAir && water.afloat < SwimPhysics::endurance(k)) {
		Agent* t = water.wishApproach && approachtarget ? approachtarget.get() : nullptr;
		if (s_goFor.f >= 0) {
			t = nullptr;
			float bd = 1200;
			for (auto& a : world.agents)
				if (a && (int)a->family == s_goFor.f && (int)a->genus == s_goFor.g && (int)a->species == s_goFor.s)
					if (float d = std::hypot(a->x + a->getWidth() / 2.0f - water.x, a->y + a->getHeight() / 2.0f - water.y); d < bd)
						bd = d, t = a.get();
		}
		// (what it went for a moment ago still counts: going for something,
		// the mind's wish is there one tick and not the next)
		if (t)
			water.wanted = AgentRef(t), water.wantedAt = world.tickcount;
		else if (water.wanted && world.tickcount < water.wantedAt + 15)
			t = water.wanted.get();
		if (t) {
			const float cx = t->x + t->getWidth() / 2.0f, cy = t->y + t->getHeight() / 2.0f;
			std::shared_ptr<Room> tr = world.map->roomAt(cx, cy);
			WaterColumn tc;
			if (tr && tr->type == 2 && waterColumn(cx, cy, tc) && cy > tc.surface + 20)
				want = t, gx = cx, gy = std::min(cy, tc.bed - ON_BED);
		}
	}

	// One at home under water (livesUnderWater), with nothing there to go
	// for: where its mind sends it; else at the depth it keeps to, along the
	// way it wanders; asleep, on the bed. Up at the surface when it is going
	// for something out of the water, or keeps to the surface for a while.
	const bool home = livesUnderWater(), stunned = oc && oc->isUnconscious();
	bool stay = false, sent = false;
	if (home && !want && !stunned) {
		if (!awake)
			stay = true;
		else if (oc->mindDive)
			stay = sent = true, gx = oc->mindDiveX, gy = oc->mindDiveY;
		// (and with no way up to air from here, whatever it would go to there:
		// it beat against the planks of the east dock for two minutes)
		// (and under a roof, on its way somewhere: on, not back for air it
		// does not need)
		else if ((!oc->mindSurface && !(water.wishApproach && approachtarget)) || (!c.open && (water.noAir || water.wish))) {
			const float down = std::clamp((water.y - c.surface - SwimPhysics::KEEP_OFF) / std::max(1.0f, c.bed - c.surface - 2 * SwimPhysics::KEEP_OFF), 0.0f, 1.0f);
			if (water.sent) // (there: it stays about where it went)
				water.keeps = std::max(0.1f, down), water.keepsX = water.x, water.keepsUntil = world.tickcount + 150 + rand() % 300;
			else if (water.keeps < 0 || world.tickcount >= water.keepsUntil) {
				water.keeps = SwimPhysics::depthKept((rand() % 1000) / 1000.0f, oc->breathesAir());
				water.keepsX = water.x + (float)(rand() % 601 - 300);
				water.keepsUntil = world.tickcount + 100 + rand() % 300;
				if (s_watch)
					fmt::print("* WATCH SWIM t{} unid {} keeps to {:.2f} of the way down, for {} ticks\n", world.tickcount, getUNID(), water.keeps, water.keepsUntil - world.tickcount);
			}
			stay = water.keeps > 0 || !c.open;
			if (water.wish)
				water.keepsX = water.x + water.wish * 120.0f;
			gx = water.keepsX, gy = SwimPhysics::depthY(water.keeps, c.surface, c.bed);
		}
	}
	water.sent = sent;
	if (home && world.tickcount % 10 == 0) {
		if (water.y < c.surface + 100)
			water.fromTop = true;
		else if (water.fromTop && water.y >= c.surface + 500)
			Achievements::note("full_fathom_five", world.history->findMoniker(creature->getGenome()));
		if (creature->isAsleep() && !stunned && c.bed - water.y < 45)
			Achievements::note("sleeps_with_the_fishes", world.history->findMoniker(creature->getGenome()));
	}

	// how far it is to air, reckoned every few ticks
	if (world.tickcount >= water.airLooked + 5 || !water.airLooked) {
		water.airLooked = world.tickcount;
		std::vector<std::pair<float, float>> pts;
		float len;
		if (swimRoute(water.x, water.y, -1, 0, pts, len))
			water.airWay = len, water.airStraight = std::hypot(pts.back().first - water.x, pts.back().second - water.y), water.noAir = false;
		else
			water.airWay = water.airStraight = std::max(0.0f, water.y - c.surface), water.noAir = true; // (none: the water above, it supposes)
	}
	if (want && SwimPhysics::headsForAir(k, breath, SwimPhysics::reckonToAir(k, water.airStraight, water.airWay) / std::max(0.1f, speed), BREATH_TICKS)) {
		if (water.under) {
			water.toAir = true;
			if (s_watch)
				fmt::print("* WATCH SWIM t{} unid {} turns for air at {:.0f},{:.0f}, breath {:.2f}, {:.0f} px to air (reckons {:.0f})\n", world.tickcount, getUNID(), water.x, water.y,
					breath, water.airWay, SwimPhysics::reckonToAir(k, water.airStraight, water.airWay));
		}
		want = nullptr; // (at the surface: it does not go under for it)
	}

	// back at the surface (or never under): paddling
	if (!want && !stay && c.open && (!water.under || water.y - floatLine < SwimPhysics::SWIM_UP_DEPTH + 6)) {
		if (water.under && water.underTicks > 5)
			swimSplash(water.x, c.surface, 0.2f); // (breaking the surface)
		if (water.under && s_watch)
			fmt::print("* WATCH SWIM t{} unid {} surfaces at {:.0f},{:.0f} after {} ticks under, breath {:.2f}\n", world.tickcount, getUNID(), water.x, water.y, water.underTicks, breath);
		water.under = false;
		return false;
	}
	if (!water.under) {
		water.under = true;
		water.underTicks = 0;
		water.pitch = 0;
		if (c.open && water.y - c.surface < 40)
			swimSplash(water.x, c.surface, 0.15f); // (going under)
	}
	water.underTicks++;
	// bubbles now and then (C2's own bubble sounds)
	if (water.underTicks % (home ? 250 : 50) == 25) { // (one at home there, seldom: it is under most of the time)
		static const char* bubbles[] = {"bub_", "bub3", "bub4", "bub5"};
		swimSound(bubbles[(world.tickcount / 50 + getUNID()) % 4]);
	}
	if (want && (int)want->getUNID() != water.diveFor) {
		water.diveFor = (int)want->getUNID();
		if (s_watch)
			fmt::print("* WATCH SWIM t{} unid {} dives for {} {} {} at {:.0f},{:.0f}, breath {:.2f}\n", world.tickcount, getUNID(), (int)want->family, (int)want->genus, want->species, gx, gy, breath);
	}

	// where to: the next doorway on the way to it, or to air; with no way
	// through the water, straight up
	std::vector<std::pair<float, float>> pts;
	float len = 0;
	bool route = want && swimRoute(water.x, water.y, gx, gy, pts, len);
	if (stay && awake) {
		if (!sent || !swimRoute(water.x, water.y, gx, gy, pts, len))
			pts.assign(1, {gx, gy}); // (wandering, or no way there: the way it lies, along what it meets)
		route = true;
	}
	if (!route)
		want = nullptr, route = swimRoute(water.x, water.y, -1, 0, pts, len);
	float tx = water.x, ty = c.surface;
	if (route) {
		size_t i = pts.size() > 1 && std::hypot(pts[0].first - water.x, pts[0].second - water.y) < 14 ? 1 : 0;
		tx = pts[i].first, ty = pts[i].second;
	}
	const float dx = tx - water.x, dy = ty - water.y;
	SwimPhysics::Body b{water.y, water.vy, water.vx};
	// (keeping its place: level, only shifting a little, with slow strokes)
	const float off = std::hypot(dx, dy);
	const bool hover = stay && awake && !sent && std::fabs(dx) < 20 && off < 40;
	const int cycle = swimCycleLength(false), frame = strokeFrame(hover ? world.tickcount / 3 : world.tickcount);
	if (awake) {
		if (dx > 6)
			water.east = true;
		else if (dx < -6)
			water.east = false;
		water.pitch = SwimPhysics::turnToward(water.pitch, hover ? 0.0f : std::atan2(dy, std::max(std::fabs(dx), 1.0f)) * 180 / PI);
		const float r = water.pitch * PI / 180;
		float sp = speed * strokeSurge(frame % cycle); // (it surges after the kick)
		if (want && pts.size() == 1)
			sp *= std::clamp(std::hypot(dx, dy) / 30, 0.2f, 1.0f); // (slowing as it gets there)
		if (stay && !sent)
			sp *= SwimPhysics::WANDER_PACE;
		if (stay && pts.size() == 1)
			sp *= std::clamp((std::hypot(dx, dy) - 4) / 30, 0.0f, 1.0f); // (and stopping there)
		if (hover)
			SwimPhysics::stepDive(b, off > 1 ? dx / off : 0.0f, off > 1 ? dy / off : 0.0f, sp);
		else
			SwimPhysics::stepDive(b, (water.east ? 1 : -1) * std::cos(r), std::sin(r), sp);
	} else if (stay) {
		water.pitch = SwimPhysics::turnToward(water.pitch, 0);
		SwimPhysics::stepSettle(b);
	} else
		SwimPhysics::stepLimp(b);

	// moved, sliding along what it meets: the middle of its body, its
	// front, top and bottom in water or (open water) the air just above it
	std::shared_ptr<Room> here = world.map->roomAt(water.x, water.y);
	const float fx = (water.east ? 1 : -1) * std::cos(water.pitch * PI / 180), fy = std::sin(water.pitch * PI / 180); // (the way it faces)
	// (or the air just over open water: for the middle of its body, a dry
	// room lying on the water there, as Home's west sea's strip of waves,
	// room 131; for its front and top, any air near the surface)
	auto clear = [&](const std::shared_ptr<Room>& mid, float px, float py, bool middle) {
		if (swimmableFrom(mid, px, py) || swimmableFrom(here, px, py))
			return true;
		std::shared_ptr<Room> r = world.map->roomAt(px, py);
		// (the thin dry strip drawn as water is swum in under a dock too, where
		// it is shut above: it stuck there, 2026-12-26)
		if (!c.open && r && r->type != 2) {
			const float floor = r->floorYatX(px);
			std::shared_ptr<Room> below = world.map->roomAt(px, floor + 2);
			return floor - ceilingAt(*r, px) < 45 && below && below->type == 2 && open(r, below);
		}
		if (!c.open || !r || r->type == 2 || py > c.surface + 45)
			return false;
		const float floor = r->floorYatX(px);
		if (floor <= py)
			return false; // (ground)
		std::shared_ptr<Room> below = world.map->roomAt(px, floor + 2);
		return !middle || (floor - py < 45 && below && below->type == 2);
	};
	// (its front: the way it moves, as it slides along a wall, not the way it faces)
	auto fits = [&](float mx, float my) {
		const float nx = water.x + mx, ny = water.y + my, d = std::hypot(mx, my);
		std::shared_ptr<Room> mid = world.map->roomAt(nx, ny);
		if (!clear(here, nx, ny, true))
			return false;
		const float ux = d > 0 ? mx / d : fx, uy = d > 0 ? my / d : fy;
		return clear(mid, nx + ux * 16, ny + uy * 16, false) && (clear(mid, nx, ny - 8, false) || (my >= 0 && !clear(here, water.x, water.y - 8, false))) && clear(mid, nx, ny + 8, false);
	};
	const float moved = std::hypot(b.vx, b.vy);
	// along a slope it meets, the least turned from its way (it stopped dead
	// against sloping rock, pushing at it for up to half a minute; 2026-12-26)
	auto slides = [&] {
		for (int deg : {25, -25, 50, -50, 75, -75}) {
			const float a = deg * PI / 180, sx = b.vx * std::cos(a) - b.vy * std::sin(a), sy = b.vx * std::sin(a) + b.vy * std::cos(a);
			if (fits(sx, sy)) {
				water.x += sx, water.y += sy;
				return true;
			}
		}
		return false;
	};
	if (fits(b.vx, b.vy))
		water.x += b.vx, water.y += b.vy;
	else if (std::fabs(b.vx) > moved * 0.6f && fits(b.vx, 0))
		water.x += b.vx, b.vy = 0;
	else if (awake && moved > 0.3f && slides())
		;
	else if (fits(b.vx, 0))
		water.x += b.vx, b.vy = 0;
	else if (fits(0, b.vy))
		water.y += b.vy, b.vx = 0;
	else
		b.vx = b.vy = 0;
	if (stay && !sent && !water.wish && std::fabs(dx) > 20 && std::fabs(b.vx) < 0.1f && water.vx != 0)
		water.keepsX = water.x; // (a wall that way: far enough)
	water.vx = b.vx;
	water.vy = b.vy;
	swimLearnTick(awake ? moved : 0.0f, awake);

	setSwimPose(false, awake ? frame : 0, water.pitch, water.east);
	float mx, my;
	if (bodyMiddle(mx, my))
		moveTo(x + water.x - mx, y + water.y - my);
	if (s_watch && want && agentsTouching(this, want) && world.tickcount % 5 == 0)
		fmt::print("* WATCH SWIM t{} unid {} touches {} {} {}\n", world.tickcount, getUNID(), (int)want->family, (int)want->genus, want->species);
	if (s_watch && world.tickcount % 20 == 0)
		fmt::print("* WATCH SWIM t{} unid {} under at {:.0f},{:.0f} pitch {:.0f} for {} breath {:.2f}{}{} to {:.0f},{:.0f}\n", world.tickcount, getUNID(), water.x, water.y, water.pitch,
			want ? fmt::format("{} {} {}", (int)want->family, (int)want->genus, want->species) : std::string(!stay ? "air" : !awake ? "sleep" : sent ? "a room" : "itself"), breath, c.open ? "" : " (under a ceiling)", awake ? "" : " (limp)", tx, ty);
	return true;
}

// ---- phase 3: looks ----
//
// Under water a creature's parts are drawn bluer and darker, more so the
// deeper they are, clipped at the surface (render, SkeletalCreature.cpp);
// a swimmer glides between ticks rather than jumping ten times a second; a
// swimmer at the surface spreads ripples, and one that falls in, breaks the
// surface from a dive or goes under splashes. Ripples and drops are drawn
// lines, not pictures, and are only drawn: nothing touches them.

namespace {
constexpr float RIPPLE_LIFE = 1.6f; // seconds
constexpr float RIPPLE_GROWS = 44.0f; // px across, each way, over its life, at size 1
constexpr float DROP_LIFE = 1.2f; // seconds at most
constexpr float DROP_FALL = 650.0f; // px a second each second
} // namespace

// game seconds, between ticks too (paused, they stand still; a fast-run
// recording sees them as a player would)
float SkeletalCreature::fxNow() {
	return ((float)world.tickcount + drawnTickFraction()) * (float)world.ticktime / 1000.0f;
}

void SkeletalCreature::updateWaterLine() {
	waterLine = -1;
	if (engine.version != 2 || !world.map || !calculated || carriedby || invehicle)
		return;
	float px = water.x, py = water.y;
	if (!water.on) {
		// wading, walking the seabed, or a frog norn: by the room its foot
		// stands in (the walking's own, downfootroom), from just above that
		// room's floor; or, for one in deeper than its middle, by that. (It
		// was a point 6 px above the bottom of its picture, which some
		// walking poses carry below the floor: a creature on the dry floor
		// round the submarine (room 146) had the sea under the floor (150)
		// tint its feet every other tick, and a seabed walker's point went
		// into the rock and lost its tint; 2026-12-17.)
		px = x + getWidth() / 2.0f;
		std::shared_ptr<Room> r = downfootroom;
		// (its walking foot over a wall's edge, in the room beyond, which
		// its middle is not over: owner, 2026-12-17, a seabed walker pressed
		// against the rock east of the west sea had its foot in the pool
		// beyond, room 110, whose floor read at its own x was inside the
		// rock, and lost its tint; or in the dry room over the pool, 111)
		const bool overEdge = r && (px < r->x_left || px > r->x_right);
		if (r && r->type == 2 && !overEdge)
			py = std::max((float)std::min(r->y_left_ceiling, r->y_right_ceiling), r->floorYatX(px) - 4.0f);
		else {
			// the water it stands in by its own middle, at its feet, if it
			// is well inside that room (its ceiling 10 px or more above
			// them; a creature on a dry floor over water dips its feet only
			// just under the water room's ceiling)
			const float feet = y + getHeight() - 6.0f;
			std::shared_ptr<Room> under = world.map->roomAt(px, feet);
			if (under && under->type == 2 && under != r && feet - std::max(under->y_left_ceiling, under->y_right_ceiling) >= 10.0f)
				r = under, py = std::max((float)std::min(under->y_left_ceiling, under->y_right_ceiling), under->floorYatX(px) - 4.0f);
			else {
				py = y + getHeight() / 2.0f;
				r = world.map->roomAt(px, py);
				if (!r || r->type != 2)
					return;
			}
		}
	}
	WaterColumn c;
	if (waterColumn(px, py, c))
		waterLine = c.surface;
}

// developer aid: OPENC2E_WATCH_TINT prints each creature's underwater tint
// going on or off (its water line found or lost), with where it was probed
void SkeletalCreature::watchWaterLine(float before) {
	static const bool on = devenv("OPENC2E_WATCH_TINT") != nullptr;
	if (!on || (before >= 0) == (waterLine >= 0))
		return;
	const float px = x + getWidth() / 2.0f, py = y + getHeight() - 6.0f;
	std::shared_ptr<Room> r = world.map ? world.map->roomAt(px, py) : nullptr;
	std::shared_ptr<Room> mid = world.map ? world.map->roomAt(px, y + getHeight() / 2.0f) : nullptr;
	fmt::print("* WATCH TINT t{} unid {} {} at {:.0f},{:.0f} size {:.0f}x{:.0f} swimming {} feet room {} (type {}) middle room {} (type {}) walking foot's room {} (type {}){}{}{}\n", world.tickcount, getUNID(),
		waterLine >= 0 ? "on" : "off", px, py, (float)getWidth(), (float)getHeight(), water.on ? 1 : 0, r ? (int)r->id : -1, r ? (int)r->type : -1, mid ? (int)mid->id : -1, mid ? (int)mid->type : -1,
		downfootroom ? (int)downfootroom->id : -1, downfootroom ? (int)downfootroom->type : -1, calculated ? "" : " (not placed)", carriedby ? " (carried)" : "", invehicle ? " (in a vehicle)" : "");
}

// how far back along this tick's move it is drawn (as World::drawWorld
// draws vehicles): a swimmer moves a few px a tick
bool SkeletalCreature::swimGlide(int& gx, int& gy) const {
	gx = gy = 0;
	if (!(water.on || air.on) || carriedby || invehicle || !smoothMovement())
		return false;
	const float dx = air.on ? air.x - air.tickX : water.x - water.tickX, dy = air.on ? air.y - air.tickY : water.y - water.tickY; // (or in the air: Flying.cpp)
	if (std::fabs(dx) > 64 || std::fabs(dy) > 64)
		return false;
	const float g = std::clamp(1.0f - drawnTickFraction(), 0.0f, 1.0f);
	gx = -(int)std::lround(dx * g);
	gy = -(int)std::lround(dy * g);
	return true;
}

void SkeletalCreature::swimRipple(float rx, float ry, float size) {
	const float now = fxNow();
	auto& v = swimFx.ripples;
	v.erase(std::remove_if(v.begin(), v.end(), [&](const SwimFx::Ripple& r) { return now - r.born > RIPPLE_LIFE; }), v.end());
	if (v.size() < 12)
		v.push_back({rx, ry, size, now});
	swimFx.lastRipple = world.tickcount;
}

// drops thrown up from (x, y), the surface, by something hitting the water
// (strength 0 to 1: a hard fall in)
void SkeletalCreature::swimSplash(float sx, float sy, float strength) {
	const float now = fxNow();
	auto& v = swimFx.drops;
	v.erase(std::remove_if(v.begin(), v.end(), [&](const SwimFx::Drop& d) { return now - d.born > DROP_LIFE; }), v.end());
	strength = std::clamp(strength, 0.0f, 1.0f);
	const int n = 6 + (int)(18 * strength);
	unsigned int seed = world.tickcount * 2654435761u + getUNID();
	auto rnd = [&] {
		seed = seed * 1664525u + 1013904223u;
		return (seed >> 8) / 16777216.0f;
	};
	for (int i = 0; i < n && v.size() < 40; i++) {
		const float side = rnd() < 0.5f ? -1.0f : 1.0f;
		v.push_back({sx + side * (2 + 18 * rnd()), sy, side * (25 + 110 * rnd()), -(120 + 260 * rnd()) * (0.5f + 0.5f * strength), now});
	}
	swimRipple(sx, sy, 0.8f + 0.8f * strength);
	swimSound(strength > 0.3f ? "bubf" : (seed & 0x100) ? "lap1" : "lap2");
}

// what is behind it (drops false: the far half of each ripple) or in front
// (the near half, and the drops), drawn with the world's point (X, Y) at
// (X + ox, Y + oy). (Lines two px thick, light: thinner ones were lost in
// the sea's own surface, 2026-12-15.)
void SkeletalCreature::renderSwimFx(RenderTarget* renderer, float ox, float oy, bool drops) {
	const float now = fxNow();
	for (const auto& r : swimFx.ripples) {
		const float t = (now - r.born) / RIPPLE_LIFE;
		if (t < 0 || t >= 1)
			continue;
		const float rx = 10 + RIPPLE_GROWS * r.size * std::sqrt(t), ry = rx * 0.22f;
		const Color c{225, 240, 255, (uint8_t)(200 * (1 - t))};
		const int segs = 16;
		const float from = drops ? 0.0f : 3.14159265f; // (the near half is the lower)
		float px = r.x + rx * std::cos(from) + ox, py = r.y + ry * std::sin(from) + oy;
		for (int k = 1; k <= segs; k++) {
			const float a = from + 3.14159265f * k / segs;
			const float nx = r.x + rx * std::cos(a) + ox, ny = r.y + ry * std::sin(a) + oy;
			renderer->renderLine(px, py, nx, ny, c);
			renderer->renderLine(px, py + 1, nx, ny + 1, c);
			px = nx, py = ny;
		}
	}
	if (!drops)
		return;
	for (const auto& d : swimFx.drops) {
		const float t = now - d.born;
		if (t < 0 || t > DROP_LIFE)
			continue;
		const float vy = d.vy + DROP_FALL * t, py = d.y + d.vy * t + 0.5f * DROP_FALL * t * t;
		if (py > d.y + 2 && vy > 0)
			continue; // (back in the water)
		const float px = d.x + d.vx * t;
		const float sp = std::max(1.0f, std::hypot(d.vx, vy));
		const float lx = 6 * d.vx / sp, ly = 6 * vy / sp;
		const Color c{235, 245, 255, (uint8_t)(250 * (1 - 0.6f * t / DROP_LIFE))};
		for (int k = 0; k < 2; k++) {
			renderer->renderLine(px + ox + k, py + oy, px + ox + k - lx, py + oy - ly, c);
			renderer->renderLine(px + ox + k, py + oy + 1, px + ox + k - lx, py + oy + 1 - ly, c);
		}
	}
}

// A sound of the water at it, from the player's own game (nothing of ours:
// C2's splash effect, lapping water and bubbles; quiet where the game has
// no such clip). Played apart from its own sounds, which it goes on making.
void SkeletalCreature::swimSound(const char* name) {
	if (engine.version != 2 || world.paused)
		return;
	Sound s = soundmanager.playSound(name, false);
	if (s)
		s.setPosition(x, y, getWidth(), getHeight());
	if (s_watch)
		fmt::print("* WATCH SWIM t{} unid {} sound {} ({})\n", world.tickcount, getUNID(), name, findSoundFile(std::string(name) + ".wav").empty() ? "the game has none" : "found");
}

// the colour a part under water is drawn with, `depth` (0 at the surface,
// 1 300 px down and more) below it
void SkeletalCreature::underWaterTint(float depth, RenderOptions& o, float amount) {
	depth = std::clamp(depth, 0.0f, 1.0f);
	amount = std::clamp(amount, 0.0f, 1.0f);
	auto mix = [amount](float tint) { return (uint8_t)std::lround(255.0f + (tint - 255.0f) * amount); };
	o.tintr = mix(165 - 85 * depth);
	o.tintg = mix(198 - 80 * depth);
	o.tintb = mix(232 - 62 * depth);
}

/* vim: set noet: */
