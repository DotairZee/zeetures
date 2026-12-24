/*
 *  Flying.cpp
 *  openc2e (Zeetures)
 *
 *  C2 flight (owner, 2026-12-22): creatures with the flight gene (Flight.h)
 *  take off, travel and land. Body poses only: no wing pictures are made or
 *  moved apart from the breed's own. Every pose is made of the parts'
 *  pictures and joints, turned as swimming's are (Swimming.cpp,
 *  makeSwimFrames), so any breed can be drawn flying.
 *
 *  Three ways, all chosen by the owner from mock-ups:
 *  - Wings on the body: hung from the wings, the body a little more upright
 *    than level, arms and legs dangling slightly bent; steady climbs, then a
 *    glide from the top.
 *  - Wingless: up and hovering upright, then level, arms ahead and legs
 *    behind; upright again to come down.
 *  - Wings for arms: the same, but beating their arms: up and down upright,
 *    and from fully forward to fully back flying level. One quick pose only
 *    between the ends of a stroke (FlightPhysics::beats), never eased.
 *
 *  The wingless and those with wings for arms fly level only at some speed
 *  (owner, 2026-12-23: "when wingless and arm-winged creatures are flying
 *  around slowly, they do so upright"): slowly, the wingless drift along
 *  standing, their legs moving in turn, and the others lean into it with
 *  big, slow strokes.
 *
 *  They fly from where they stand to a floor, through open doorways, over
 *  whatever is between (flightField: the ways through the air from here).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 */

#include "Engine.h"
#include "FlightPhysics.h"
#include "FlightWeather.h"
#include "Map.h"
#include "Room.h"
#include "SkeletalCreature.h"
#include "SwimPhysics.h"
#include "Weather.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/Creature.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Flight.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <vector>

namespace {

constexpr int PARTS = 14;
enum { BODY, HEAD, LTHIGH, RTHIGH, LARM, RARM, TAIL, LSHIN, RSHIN, LHAND, RHAND, LFOOT, RFOOT, TAILTIP };

const bool s_watch = devenv("OPENC2E_WATCH_FLIGHT") != nullptr; // developer aid: what each flier does

constexpr int DOOR_PERM = 200; // a doorway must stand this far open to fly through
constexpr float ROOM_HIGH = 56, DOOR_WIDE = 52; // px: the least doorway up and across
constexpr float HEAD_ROOM = 34; // px: the middle of its body keeps this far under a ceiling
constexpr int SHAKE_TICKS = 14; // shaking the water off before setting off
constexpr int CROUCH_TICKS = 4, LAND_TICKS = 4, HOVER_TICKS = 6, STUCK_TICKS = 25;
constexpr float WATCH_X = 400, WATCH_Y = 300; // px: others this near learn by watching

// ---- the poses (screen degrees facing east: 0 ahead, 90 down, 180 behind;
// the far limbs differ by d) ----
struct FlyPose {
	float deg[PARTS];
};
FlyPose both(float body, float thigh, float shin, float foot, float arm, float hand, float tail, float d) {
	FlyPose p{};
	p.deg[BODY] = body;
	p.deg[HEAD] = -1;
	p.deg[LTHIGH] = thigh, p.deg[RTHIGH] = thigh - d;
	p.deg[LSHIN] = shin, p.deg[RSHIN] = shin - d;
	p.deg[LFOOT] = p.deg[RFOOT] = foot;
	p.deg[LARM] = arm, p.deg[RARM] = arm - d;
	p.deg[LHAND] = hand, p.deg[RHAND] = hand - d;
	p.deg[TAIL] = p.deg[TAILTIP] = tail;
	return p;
}

enum PoseName {
	CROUCH,
	HANG, HANG_FWD, HANG_BACK, FLARE, // wings on the body
	HOVER, HOVER2, LEAN, SUPER, BRAKE, // wingless
	BEAT_UP, BEAT_MID, BEAT_DOWN, // wings for arms: upright
	ROW_FWD, ROW_MID, ROW_BACK, ROW_UNDER, // and level
	DRIFT1, DRIFT2, DRIFT3, DRIFT4, // wingless, slowly along
	STROKE_UP, STROKE_MID, STROKE_DOWN, // wings for arms, slowly along
	POSES
};

const FlyPose& poseOf(int which) {
	static const std::vector<FlyPose> all = [] {
		std::vector<FlyPose> v(POSES);
		v[CROUCH] = both(300, 55, 125, 20, 110, 70, 200, 8);
		v[HANG] = both(317, 100, 130, 70, 95, 65, 190, 14);
		v[HANG_FWD] = both(317, 85, 115, 60, 80, 45, 200, 14);
		v[HANG_BACK] = both(317, 115, 145, 80, 110, 85, 180, 14);
		v[FLARE] = both(297, 80, 110, 40, 75, 40, 205, 14);
		v[HOVER] = both(275, 95, 105, 60, 80, 50, 195, 12);
		v[HOVER2] = both(275, 88, 112, 70, 95, 65, 185, 16);
		v[LEAN] = both(317, 135, 145, 110, 60, 30, 185, 10);
		v[SUPER] = both(345, 172, 176, 170, 40, 10, 180, 6);
		v[BRAKE] = both(275, 60, 80, 30, 30, 0, 200, 14);
		const FlyPose upright = both(275, 95, 110, 65, 80, 50, 195, 12), level = both(345, 172, 176, 170, 40, 10, 180, 6);
		// (the upper arm and the wing, the same both sides)
		auto wing = [&](const FlyPose& base, float arm, float hand) {
			FlyPose p = base;
			p.deg[LARM] = p.deg[RARM] = arm;
			p.deg[LHAND] = p.deg[RHAND] = hand;
			return p;
		};
		v[BEAT_UP] = wing(upright, 300, 284);
		v[BEAT_MID] = wing(upright, 68, 62);
		v[BEAT_DOWN] = wing(upright, 110, 104);
		v[ROW_FWD] = wing(level, 18, 14);
		v[ROW_MID] = wing(level, 107, 152);
		v[ROW_BACK] = wing(level, 180, 194);
		v[ROW_UNDER] = wing(level, 107, 104);
		// standing in the air, one leg before the other and then the other,
		// the arms swaying against them
		auto drift = [&](float left, float right, float arm, float hand) {
			FlyPose p = both(275, 96, 121, 80, arm, hand, 191, 10);
			p.deg[LTHIGH] = 96 + left, p.deg[RTHIGH] = 96 + right;
			p.deg[LSHIN] = 121 + left, p.deg[RSHIN] = 121 + right;
			p.deg[LFOOT] = 80 + left, p.deg[RFOOT] = 80 + right;
			return p;
		};
		v[DRIFT1] = drift(-22, 18, 92, 64);
		v[DRIFT2] = drift(-2, 0, 87, 58);
		v[DRIFT3] = drift(18, -22, 82, 52);
		v[DRIFT4] = drift(0, -2, 87, 58);
		const FlyPose leaning = both(297, 120, 138, 100, 80, 50, 190, 10);
		v[STROKE_UP] = wing(leaning, 300, 284);
		v[STROKE_MID] = wing(leaning, 20, 14);
		v[STROKE_DOWN] = wing(leaning, 110, 104);
		return v;
	}();
	return all[std::clamp(which, 0, POSES - 1)];
}
bool wingBeat(int which) {
	return (which >= BEAT_UP && which <= ROW_UNDER) || (which >= STROKE_UP && which <= STROKE_DOWN);
}

int otherSide(int i) {
	static const int other[PARTS] = {BODY, HEAD, RTHIGH, LTHIGH, RARM, LARM, TAIL, RSHIN, LSHIN, RHAND, LHAND, RFOOT, LFOOT, TAILTIP};
	return other[i];
}

float apart(float a, float b) {
	const float d = std::fmod(std::fabs(a - b), 360.0f);
	return d > 180 ? 360 - d : d;
}

float ceilingAt(const Room& r, float x) {
	const float w = std::max(1.0f, (float)r.x_right - (float)r.x_left);
	const float t = std::clamp((x - (float)r.x_left) / w, 0.0f, 1.0f);
	return (float)r.y_left_ceiling + ((float)r.y_right_ceiling - (float)r.y_left_ceiling) * t;
}

// ---- the ways through the air: every dry room and the doorways between
// them, made again when the rooms change (doors' perms are read as it goes:
// scripts open and shut them) ----
struct AirNet {
	unsigned int generation = ~0u;
	size_t roomCount = 0;
	const Room* first = nullptr;
	std::vector<std::shared_ptr<Room>> rooms;
	struct Link {
		int to;
		bool across; // side by side (else one over the other)
		float x0, y0, x1, y1; // where the middle of a flier's body can pass
	};
	std::vector<std::vector<Link>> links;
	int indexOf(const std::shared_ptr<Room>& r) const {
		for (size_t i = 0; i < rooms.size(); i++)
			if (rooms[i] == r)
				return (int)i;
		return -1;
	}
};

bool gap(Room& a, Room& b, AirNet::Link& l) {
	for (int side = 0; side < 2; side++) {
		Room& w = side ? b : a;
		Room& e = side ? a : b;
		if (std::abs((int)w.x_right - (int)e.x_left) <= 2) {
			const float ex = (float)e.x_left;
			const float top = std::max(ceilingAt(w, ex), ceilingAt(e, ex)), bottom = std::min(w.floorYatX(ex), e.floorYatX(ex));
			if (bottom - top < ROOM_HIGH)
				continue;
			const float in = std::min(HEAD_ROOM, (bottom - top) / 2 - 1);
			l.across = true;
			l.x0 = l.x1 = ex, l.y0 = top + in, l.y1 = bottom - in;
			return true;
		}
	}
	const float lo = (float)std::max(a.x_left, b.x_left), hi = (float)std::min(a.x_right, b.x_right);
	if (hi - lo < DOOR_WIDE)
		return false;
	const float m = (lo + hi) / 2, in = std::min(30.0f, (hi - lo) / 2 - 1);
	for (int side = 0; side < 2; side++) {
		Room& upper = side ? b : a;
		Room& lower = side ? a : b;
		if (std::fabs(upper.floorYatX(m) - ceilingAt(lower, m)) <= 4) {
			l.across = false;
			l.x0 = lo + in, l.x1 = hi - in;
			l.y0 = ceilingAt(lower, l.x0), l.y1 = ceilingAt(lower, l.x1);
			return true;
		}
	}
	return false;
}

AirNet& airNet() {
	static AirNet n;
	const auto& all = world.map->getRooms();
	if (n.generation == Room::boundsGeneration && n.roomCount == all.size() && n.first == (all.empty() ? nullptr : all[0].get()))
		return n;
	n = AirNet();
	n.generation = Room::boundsGeneration;
	n.roomCount = all.size();
	n.first = all.empty() ? nullptr : all[0].get();
	for (auto& r : all)
		if (r && r->type != 2)
			n.rooms.push_back(r);
	n.links.resize(n.rooms.size());
	for (size_t i = 0; i < n.rooms.size(); i++)
		for (size_t j = 0; j < n.rooms.size(); j++) {
			AirNet::Link l{(int)j, false, 0, 0, 0, 0};
			if (i != j && world.map->hasDoor(n.rooms[i], n.rooms[j]) && gap(*n.rooms[i], *n.rooms[j], l))
				n.links[i].push_back(l);
		}
	return n;
}

// the floor under (x, y), through open floors between rooms: false over
// water, or where there is no room to stand
bool floorUnder(float x, float y, int size, std::shared_ptr<Room>& room, float& floor) {
	std::shared_ptr<Room> r = world.map->roomAt(x, y);
	for (int k = 0; r && k < 12; k++) {
		if (r->type == 2)
			return false;
		const float f = r->floorYatX(x);
		std::shared_ptr<Room> below = world.map->roomAt(x, f + 3);
		if (!below || below == r || !world.map->hasDoor(r, below) || world.map->getDoorPerm(r, below) < size) {
			room = r;
			floor = f;
			return f - ceilingAt(*r, x) >= ROOM_HIGH;
		}
		r = below;
	}
	return false;
}

} // namespace

// ---- where it could fly from here ----

// The shortest way through the air from (x, y) to every room (once a tick
// for each flier that asks).
const SkeletalCreature::FlightField& SkeletalCreature::flightField(float fx, float fy) const {
	FlightField& f = flightWays;
	AirNet& n = airNet();
	if (f.tick == world.tickcount && f.made && f.generation == n.generation && std::fabs(f.x - fx) < 8 && std::fabs(f.y - fy) < 8)
		return f;
	const int count = (int)n.rooms.size();
	f.made = true;
	f.tick = world.tickcount;
	f.generation = n.generation;
	f.x = fx, f.y = fy;
	f.dist.assign(count, 1e9f);
	f.px.assign(count, 0), f.py.assign(count, 0);
	f.up.assign(count, 0);
	f.prev.assign(count, -1);
	std::vector<bool> done(count, false);
	const int s = n.indexOf(world.map->roomAt(fx, fy));
	if (s < 0)
		return f;
	f.dist[s] = 0, f.px[s] = fx, f.py[s] = fy;
	const int perm = std::max(DOOR_PERM, (int)size);
	for (;;) {
		int u = -1;
		for (int i = 0; i < count; i++)
			if (!done[i] && f.dist[i] < 1e9f && (u < 0 || f.dist[i] < f.dist[u]))
				u = i;
		if (u < 0 || f.dist[u] > 4000)
			break;
		done[u] = true;
		for (auto& l : n.links[u]) {
			if (done[l.to] || world.map->getDoorPerm(n.rooms[u], n.rooms[l.to]) < perm)
				continue;
			const float dx = l.x1 - l.x0, dy = l.y1 - l.y0, len2 = dx * dx + dy * dy;
			const float t = len2 > 0 ? std::clamp(((f.px[u] - l.x0) * dx + (f.py[u] - l.y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
			const float lx = l.x0 + dx * t, ly = l.y0 + dy * t;
			if (const float d = f.dist[u] + std::hypot(lx - f.px[u], ly - f.py[u]); d < f.dist[l.to]) {
				f.dist[l.to] = d, f.prev[l.to] = u, f.px[l.to] = lx, f.py[l.to] = ly;
				f.up[l.to] = f.up[u] + std::max(0.0f, f.py[u] - ly);
			}
		}
	}
	return f;
}

// Whether it can fly from where it stands to the floor under (gx, gy): the
// doorways to pass, where it would stand, how far it is and the share of
// all its strength it takes.
bool SkeletalCreature::flightWay(float gx, float gy, FlightWay& way) const {
	auto* oc = dynamic_cast<oldCreature*>(creature);
	float mx, my;
	if (!oc || !world.map || !calculated || !(air.on ? (mx = air.x, my = air.y, true) : bodyMiddle(mx, my)))
		return false;
	std::shared_ptr<Room> room;
	float floor;
	if (!floorUnder(gx, gy, size, room, floor))
		return false;
	AirNet& n = airNet();
	const int g = n.indexOf(room);
	const FlightField& f = flightField(mx, my);
	if (g < 0 || f.dist[g] >= 1e9f)
		return false;
	const float stand = air.stand > 0 ? air.stand : std::max(10.0f, y + const_cast<SkeletalCreature*>(this)->getHeight() - my);
	way = FlightWay();
	way.floorX = gx, way.floorY = floor;
	const float ey = floor - stand;
	for (int v = g; f.prev[v] >= 0; v = f.prev[v])
		way.points.push_back({f.px[v], f.py[v]});
	std::reverse(way.points.begin(), way.points.end());
	way.length = f.dist[g] + std::hypot(gx - f.px[g], ey - f.py[g]);
	way.up = f.up[g] + std::max(0.0f, f.py[g] - ey);
	const Flight::Gene gene = Flight::geneOf(const_cast<SkeletalCreature*>(this));
	const float down = std::max(0.0f, ey - my + way.up);
	const FlightPhysics::Flier flier = FlightPhysics::flier(gene.power(), oc->flySkill, creature->getStage(), stagePace(creature->getStage()));
	FlightPhysics::Load load = FlightPhysics::load(gene.style(), (bool)carrying);
	// what the weather makes of it, here and where it is going
	Agent* self = const_cast<SkeletalCreature*>(this);
	const int dir = std::fabs(gx - mx) < 30 ? 0 : gx > mx ? 1 : -1;
	const FlightWeather::Toll toll = FlightWeather::toll(FlightWeather::between(FlightWeather::at(self, mx, my), FlightWeather::at(self, gx, ey)), gene.style(), oc->flySkill, dir);
	const float level = FlightPhysics::LEVEL_SPEED * FlightPhysics::pace(flier, 1.0f) * load.level * toll.level;
	load.level *= toll.level * std::max(0.4f, 1 + FlightWeather::pushed(toll.push, level, dir) * (float)dir / std::max(0.5f, level));
	load.climb *= toll.climb;
	load.cost *= toll.cost;
	way.effort = FlightPhysics::effort(way.up + 40 * FlightPhysics::hop(flier), std::max(0.0f, way.length - way.up), down, gene.style() == Flight::BODY_WINGS, flier, load);
	return way.up <= FlightPhysics::mostRise(flier) * toll.rise;
}

// Whether it could set off now (why not, for the watch and the kits).
bool SkeletalCreature::canFly(const char** why) const {
	auto no = [&](const char* w) {
		if (why)
			*why = w;
		return false;
	};
	if (engine.version != 2 || !creature || !world.map)
		return no("not a Creatures 2 creature");
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (!Flight::on())
		return no("flight is off in Preferences");
	if (!oc || Flight::geneOf(const_cast<SkeletalCreature*>(this)).style() == Flight::NONE)
		return no("no flight in their genes");
	if (creature->getStage() < child && Flight::geneOf(const_cast<SkeletalCreature*>(this)).power() < 1)
		return no("too young"); // (a baby with one copy: not strong enough to leave the ground)
	if (!creature->isAlive() || creature->isAsleep() || oc->isUnconscious() || creature->isZombie())
		return no("not awake");
	if (carriedby || invehicle || heldByScript() || paused)
		return no("held");
	if (water.on)
		return no("in the water");
	if (oc->flyEnergy < FlightPhysics::LEAST_ENERGY)
		return no("tired");
	return true;
}

// ---- drawing it ----

// One of the poses above, eased into over `ticks`. Its middle stays where
// it is. Carrying something: wings for arms hold it in the near one and
// beat the far one; wings on the body leave both arms for it; with no
// wings, both hold it out ahead.
void SkeletalCreature::setFlyPose(int which, bool east, int ticks) {
	makeSwimFrames();
	const int key = which * 4 + (east ? 1 : 0) + (carrying ? 2 : 0);
	if (key == air.poseKey && swim.on && std::equal(pose, pose + PARTS, air.posed))
		return; // (posed otherwise by a script: posed again)
	const bool turned = !swim.on || (posedirection == 0) != east;
	FlyPose p = poseOf(which);
	if (carrying) {
		const bool oneWing = wingBeat(which);
		if (which != SUPER) {
			p.deg[RARM] = 65, p.deg[RHAND] = 15;
			if (!oneWing)
				p.deg[LARM] = 70, p.deg[LHAND] = 20;
		}
	}
	float mx = 0, my = 0;
	const bool keep = calculated && bodyMiddle(mx, my);
	std::copy(pose, pose + PARTS, air.from);
	swim.on = true;
	swim.surface = false;
	swim.frame = 0;
	swim.pitch = 0;
	posedirection = east ? 0 : 1;
	for (int i = 0; i < PARTS; i++) {
		const float deg = p.deg[east ? i : otherSide(i)];
		if (i == HEAD) {
			pose[i] = 2 + (east ? 0 : 4);
			continue;
		}
		if (i == BODY) { // (as drawn only: its wings go with it)
			const float want = east ? deg : std::fmod(540.0f - deg, 360.0f);
			const SwimChoice* best = nullptr;
			for (auto& s : swimChoices[BODY])
				if (s.native && (s.src < 4) == east && (!best || apart(s.axis, want) < apart(best->axis, want)))
					best = &s;
			pose[i] = best ? best->row : (east ? 1 : 5);
			continue;
		}
		float elbow = -1; // (a forearm bends forward; a wing as it will)
		if ((i == LHAND || i == RHAND) && !wingBeat(which))
			for (auto& s : swimChoices[i == LHAND ? LARM : RARM])
				if (s.row == pose[i == LHAND ? LARM : RARM])
					elbow = s.axis;
		const bool foot = i == LFOOT || i == RFOOT;
		pose[i] = swimPick(i, deg, east, foot ? 0 : -1, 0, elbow, 10, foot);
	}
	std::copy(pose, pose + PARTS, air.posed);
	recalculateSkeleton();
	float nx, ny;
	if (keep && bodyMiddle(nx, ny))
		moveTo(x + mx - nx, y + my - ny);
	if (turned)
		std::copy(pose, pose + PARTS, air.from);
	air.wingsSnap = wingBeat(which);
	air.poseKey = key;
	air.posedAt = world.tickcount;
	air.poseTicks = turned ? 0 : ticks;
}

// ---- the flight ----

bool SkeletalCreature::takeOff(float gx, float gy, const char* why, bool homeward) {
	const char* cannot = "";
	if (air.on || (!homeward && !canFly(&cannot)))
		return false;
	auto* oc = dynamic_cast<oldCreature*>(creature);
	float mx, my;
	FlightWay way;
	if (!oc || falling || !bodyMiddle(mx, my) || !flightWay(gx, gy, way) || (!homeward && way.effort > oc->flyEnergy)) {
		if (s_watch)
			fmt::print("* WATCH FLIGHT t{} unid {} does not set off for {:.0f},{:.0f} ({}; effort {:.2f} of {:.2f})\n", world.tickcount, getUNID(), gx, gy, why, way.effort, oc ? oc->flyEnergy : 0.0f);
		return false;
	}
	const float feet = y + getHeight();
	// the way home, should flight be turned off: where the first flight of
	// a run of them began (a run: each set off from about where the last
	// landed)
	if (!(oc->flyHome.set && std::fabs(oc->flyHome.landX - mx) < 250 && std::fabs(oc->flyHome.landY - feet) < 60))
		oc->flyHome = {true, mx, feet, mx, feet};
	air = Air();
	air.on = true;
	air.x = air.tickX = mx;
	air.y = air.tickY = my;
	air.fromX = mx, air.fromY = feet;
	air.stand = std::max(10.0f, feet - my);
	air.goalX = way.floorX, air.goalY = way.floorY;
	air.points = way.points;
	air.homeward = homeward;
	air.style = Flight::geneOf(this).style();
	air.power = Flight::geneOf(this).power();
	if (air.style == Flight::NONE)
		air.style = Flight::WINGLESS;
	air.east = std::fabs(way.floorX - mx) > 12 ? way.floorX > mx : posedirection != 1;
	air.since = world.tickcount;
	// how high to climb first: enough for a glide there, or a hover's height
	const float across = std::fabs(way.floorX - mx);
	const bool glides = air.style == Flight::BODY_WINGS;
	const float firstY = air.points.empty() ? way.floorY - air.stand : air.points[0].second;
	std::shared_ptr<Room> here = world.map->roomAt(mx, my);
	const float top = here ? ceilingAt(*here, mx) + HEAD_ROOM : my;
	float rise = glides ? 50 + 0.3f * across : 45 + 0.08f * across;
	const FlightPhysics::Flier flier = FlightPhysics::flier(air.power, oc->flySkill, creature->getStage(), stagePace(creature->getStage()));
	rise = std::min(rise, (glides ? 220.0f : 110.0f) * (air.power >= 1 ? 1.0f : 0.6f)) * FlightPhysics::hop(flier);
	// the weather: lower in a storm, cold, wet or fog; on warm air, wings on
	// the body circle up before a glide of any length
	const FlightWeather::Sky sky = FlightWeather::at(this, mx, my - 30);
	rise = std::max(20.0f, rise * std::min(1.0f, FlightWeather::toll(sky, air.style, oc->flySkill, 0).rise));
	if (glides && sky.lift > 0.25f && across > 150 && !homeward) {
		air.circling = true;
		air.circleX = mx, air.circleFrom = my;
		rise += 180 * sky.lift * FlightPhysics::hop(flier);
	}
	air.strengthAt = oc->flyEnergy;
	air.stormBehind = !homeward && FlightWeather::stormNear() > 0 && Weather::mixNow() < 0.75f && !FlightWeather::covered(mx, my);
	// soaked wings are shaken out first
	if (air.style != Flight::WINGLESS && sky.wet > 0.6f)
		air.shaking = SHAKE_TICKS;
	// in thick fog a beginner comes down a little off
	if (sky.fog > 0.3f && oc->flySkill < 0.6f) {
		const float off = air.goalX + ((world.tickcount + getUNID()) % 2 ? 1.0f : -1.0f) * (25 + 60 * (1 - oc->flySkill)) * sky.fog;
		std::shared_ptr<Room> there;
		float floor;
		if (floorUnder(off, way.floorY - air.stand, size, there, floor) && std::fabs(floor - way.floorY) < 12)
			air.goalX = off;
	}
	air.topY = std::min(my - 8, std::max(top, std::min(my - rise, firstY)));
	air.phase = Air::CROUCHING;
	air.best = 1e9f;
	falling = false;
	fallTracking = false;
	velx = vely = 0;
	downfootroom.reset();
	oc->flights++;
	if (s_watch)
		fmt::print("* WATCH FLIGHT t{} unid {} sets off from {:.0f},{:.0f} for {:.0f},{:.0f} ({}; {}, power {:.1f}, skill {:.2f}, {:.0f} px, up {:.0f}, effort {:.2f} of {:.2f}{})\n", world.tickcount, getUNID(), mx, feet,
			air.goalX, air.goalY, why, Flight::styleKey(air.style), air.power, oc->flySkill, way.length, way.up, way.effort, oc->flyEnergy, carrying ? ", carrying" : "");
	if (world.history) {
		const std::string mon = world.history->findMoniker(creature->getGenome());
		Achievements::note("first_flight", mon);
		Achievements::noteItem("every_which_way", Flight::styleKey(air.style), mon);
		if (carrying)
			Achievements::note("air_mail", mon);
	}
	return true;
}

void SkeletalCreature::stopFlying(const char* why, bool landed) {
	const float mx = air.x, my = air.y, floorY = air.floorY;
	const bool east = air.east;
	auto* oc = dynamic_cast<oldCreature*>(creature);
	const float rose = air.fromY - floorY;
	const Air was = air;
	const unsigned int ticks = world.tickcount - air.since;
	const bool there = landed && std::fabs(mx - air.goalX) < 60 && std::fabs(floorY - air.goalY) < 40;
	const bool homeward = air.homeward;
	if (landed && there)
		showFlight(air.fromX, air.fromY, mx, floorY);
	air = Air();
	swimEnd();
	calculated = false;
	setPose(std::string(1, east ? '2' : '3') + std::string(14, '1'));
	float nx, ny;
	if (landed) {
		const float feet = (float)std::max(attachmentY(11, 1), attachmentY(12, 1));
		if (bodyMiddle(nx, ny))
			moveTo(x + mx - nx, floorY - 1 - feet);
	} else if (bodyMiddle(nx, ny))
		moveTo(x + mx - nx, y + my - ny);
	velx = vely = 0;
	if (!carriedby && !invehicle)
		falling = true; // (its feet find the floor)
	if (oc && landed) {
		if (homeward)
			oc->flyHome.set = false;
		else
			oc->flyHome.landX = mx, oc->flyHome.landY = floorY;
		if (world.history) {
			const std::string mon = world.history->findMoniker(creature->getGenome());
			if (rose >= 400)
				Achievements::note("high_flier", mon);
			if (there && was.stormBehind && FlightWeather::covered(mx, my))
				Achievements::note("outran_the_storm", mon);
			if (there && was.upwind >= 300)
				Achievements::note("into_the_wind", mon);
			if (there && was.underRainbow)
				Achievements::note("under_the_rainbow", mon);
			if (was.struck)
				Achievements::note("lightning_rod", mon);
		}
		// how it went, in the weather it met
		const float used = was.strengthAt - oc->flyEnergy;
		const float went = was.struck ? -1.0f : was.cautious ? 0.0f : !there ? -0.5f : 0.7f - 1.2f * std::max(0.0f, used - 0.25f);
		FlightWeather::learn(oc->flyWeather, was.met, went, oc->temperament.z[REACTIVITY]);
	}
	if (s_watch)
		fmt::print("* WATCH FLIGHT t{} unid {} {} at {:.0f},{:.0f} after {} ticks ({}{}); strength {:.2f}, skill {:.2f}\n", world.tickcount, getUNID(), landed ? "lands" : "stops flying", mx, landed ? floorY : my, ticks, why,
			landed ? there ? ", there" : ", not there" : "", oc ? oc->flyEnergy : 0.0f, oc ? oc->flySkill : 0.0f);
}

// whether the middle of its body can go from where it is to (nx, ny): dry
// air, in this room or through an open doorway, with room about it
bool SkeletalCreature::airFits(float nx, float ny) const {
	std::shared_ptr<Room> here = world.map->roomAt(air.x, air.y);
	const int perm = std::max(DOOR_PERM, (int)size);
	auto open = [&](const std::shared_ptr<Room>& a, const std::shared_ptr<Room>& b) {
		return b && (a == b || (a && world.map->hasDoor(a, b) && world.map->getDoorPerm(a, b) >= perm));
	};
	std::shared_ptr<Room> mid = world.map->roomAt(nx, ny);
	if (!mid || !here || !open(here, mid) || mid->type == 2)
		return false;
	const float d = std::hypot(nx - air.x, ny - air.y);
	const float ux = d > 0 ? (nx - air.x) / d : 0, uy = d > 0 ? (ny - air.y) / d : 0;
	for (auto [ox, oy] : {std::pair<float, float>{ux * 14, uy * 14}, {0.0f, -12.0f}, {0.0f, 12.0f}}) {
		std::shared_ptr<Room> r = world.map->roomAt(nx + ox, ny + oy);
		if (!(open(mid, r) || open(here, r)))
			return false;
	}
	return true;
}

// practice, and what creatures near enough to watch learn from it
void SkeletalCreature::flyLearnTick() {
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (!oc)
		return;
	oc->flySkill = FlightPhysics::learned(oc->flySkill, 1.0f, SwimPhysics::learnRate(0, (int)creature->getStage()), 1);
	if ((world.tickcount + getUNID()) % 10 != 0)
		return;
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* other = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!other || a.get() == this || !other->isAlive() || other->isAsleep() || other->isUnconscious() || other->flySkill >= oc->flySkill)
			continue;
		if (std::fabs(a->x + a->getWidth() / 2.0f - air.x) > WATCH_X || std::fabs(a->y + a->getHeight() / 2.0f - air.y) > WATCH_Y)
			continue;
		if (Flight::geneOf(a.get()).style() == Flight::NONE)
			continue; // (only one who could fly learns to)
		other->flySkill = FlightPhysics::learned(other->flySkill, oc->flySkill, SwimPhysics::learnRate(0, (int)other->getStage()), 10 / 6.0f);
	}
}

// A flight landed where it was meant to: those who saw it, and could fly it
// themselves, learn the way (their next mind tick: seenFlights).
void SkeletalCreature::showFlight(float fromX, float fromY, float toX, float toY) {
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* other = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!other || a.get() == this || !other->isAlive() || other->isAsleep() || other->isUnconscious())
			continue;
		const float ox = a->x + a->getWidth() / 2.0f, oy = a->y + a->getHeight();
		if (std::min(std::hypot(ox - fromX, oy - fromY), std::hypot(ox - toX, oy - toY)) > WATCH_X || Flight::geneOf(a.get()).style() == Flight::NONE)
			continue;
		other->seenFlights.push_back({fromX, fromY - 40, toX, toY - 40});
	}
}

// Floors to fly to for the fun of it, or to get away: one in each room it
// could fly to near here, the nearest three and a few others.
void SkeletalCreature::flightPerches(std::vector<FlightPerch>& out) const {
	float mx, my;
	if (!world.map || !bodyMiddle(mx, my))
		return;
	AirNet& n = airNet();
	const FlightField& f = flightField(mx, my);
	std::vector<FlightPerch> all;
	for (size_t i = 0; i < n.rooms.size(); i++) {
		if (f.dist[i] > 1500)
			continue;
		const Room& r = *n.rooms[i];
		const float x = std::clamp(mx, (float)r.x_left + 40, std::max((float)r.x_left + 40, (float)r.x_right - 40));
		const float at = std::fabs(x - mx) > 40 ? ((float)r.x_left + (float)r.x_right) / 2 : x;
		std::shared_ptr<Room> room;
		float floor;
		if (!floorUnder(at, ceilingAt(r, at) + 10, size, room, floor) || room != n.rooms[i])
			continue; // (its floor is another room's: that one has it)
		if (std::fabs(at - mx) < 300 && std::fabs(floor - (y + const_cast<SkeletalCreature*>(this)->getHeight())) < 60)
			continue; // (here)
		all.push_back({(int)room->id, at, floor, f.dist[i], false, FlightWeather::covered(at, floor - 20)});
	}
	// a baby, or a beginner, practises where it is: a little way along its own floor
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (oc && (creature->getStage() < child || oc->flySkill < 0.3f)) {
		const float feet = y + const_cast<SkeletalCreature*>(this)->getHeight();
		const float side = (world.tickcount / 100 + getUNID()) % 2 ? 1.0f : -1.0f;
		std::shared_ptr<Room> room;
		float floor;
		for (float way : {side, -side})
			if (const float at = mx + way * (creature->getStage() < child ? 70.0f : 130.0f); floorUnder(at, my, size, room, floor) && std::fabs(floor - feet) < 30) {
				out.push_back({(int)room->id, at, floor, std::fabs(at - mx), true, FlightWeather::covered(at, floor - 20)});
				break;
			}
	}
	std::sort(all.begin(), all.end(), [](const FlightPerch& a, const FlightPerch& b) { return a.distance < b.distance; });
	// (and, as a storm comes, the nearest with a roof over it)
	if (FlightWeather::stormNear() > 0)
		if (auto c = std::find_if(all.begin(), all.end(), [](const FlightPerch& q) { return q.covered; }); c != all.end())
			std::rotate(all.begin(), c, c + 1);
	for (size_t i = 0; i < all.size(); i++)
		if (i < 3 || (i * 7 + world.tickcount / 100 + getUNID()) % 5 == 0)
			if (out.size() < 8)
				out.push_back(all[i]);
}

void SkeletalCreature::struckInFlight() {
	if (air.on)
		air.struck = true;
}

// Straight down from here: the nearest floor under it, or a little to
// either side; over water with none near, into the water (it swims).
void SkeletalCreature::comeDown(const char* why) {
	std::shared_ptr<Room> room;
	float floor = 0, at = air.x;
	bool found = false;
	for (int k = 0; k <= 24 && !found; k++)
		for (float side : {1.0f, -1.0f})
			if (!found && world.map->roomAt(air.x + side * k * 20, air.y) && floorUnder(air.x + side * k * 20, air.y, size, room, floor))
				found = true, at = air.x + side * k * 20;
	if (s_watch)
		fmt::print("* WATCH FLIGHT t{} unid {} comes down at {:.0f},{:.0f} ({}{})\n", world.tickcount, getUNID(), air.x, air.y, why, found ? fmt::format("; floor {:.0f} at {:.0f}", floor, at) : "; no floor under it");
	if (!found) {
		stopFlying(why, false);
		return;
	}
	air.tired = true;
	air.points.clear();
	air.at = 0;
	air.goalX = at, air.goalY = floor;
	air.phase = std::fabs(at - air.x) > 30 ? Air::TRAVELLING : Air::DESCENDING;
	air.best = 1e9f;
	air.stuck = 0;
}

// One tick of flight; on the ground, its strength coming back. True when it
// is moved by this and not by its feet.
bool SkeletalCreature::flyTick() {
	if (engine.version != 2 || !creature || !world.map)
		return false;
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (!oc)
		return false;
	if (!air.on) {
		if (oc->flyEnergy < 1.0f) {
			const float cx = x + getWidth() / 2.0f;
			const float rest = Flight::on() ? FlightWeather::toll(FlightWeather::at(this, cx, y + 6.0f), Flight::geneOf(this).style(), oc->flySkill, 0).rest : 1.0f;
			oc->flyEnergy = std::min(1.0f, oc->flyEnergy + rest * (creature->isAsleep() ? 2.0f : 1.0f) / FlightPhysics::REST_TICKS);
		}
		// flight turned off with it where it flew to: one flight back
		if (oc->flyHome.set && !Flight::on() && world.tickcount % 10 == 0 && creature->isAlive() && !creature->isAsleep() && !oc->isUnconscious() && !carriedby && !invehicle && !heldByScript() && !water.on && !falling) {
			const FlyHome h = oc->flyHome;
			float mx, my;
			if (bodyMiddle(mx, my) && std::fabs(h.landX - mx) < 250 && std::fabs(h.landY - (y + getHeight())) < 60 && std::fabs(h.x - mx) + std::fabs(h.y - h.landY) > 100)
				takeOff(h.x, h.y - 20, "home: flight is off", true);
			oc->flyHome.set = false;
		}
		// where its mind would have it fly
		if (oc->mindFly && !falling) {
			oc->mindFly = false;
			takeOff(oc->mindFlyX, oc->mindFlyY, "its choice");
		}
		return false;
	}
	if (carriedby || invehicle || heldByScript() || !creature->isAlive() || oc->isUnconscious() || creature->isZombie()) {
		stopFlying(carriedby ? "carried" : invehicle ? "in a vehicle" : heldByScript() ? "held by a script" : !creature->isAlive() ? "died" : "fainted", false);
		return false;
	}
	// the water come up round it (an airlock filling): it swims
	if (std::shared_ptr<Room> r = world.map->roomAt(air.x, air.y); r && r->type == 2) {
		stopFlying("in the water", false);
		return false;
	}
	air.tickX = air.x, air.tickY = air.y;
	const unsigned int t = world.tickcount - air.since;
	const bool glides = air.style == Flight::BODY_WINGS, beats = air.style == Flight::ARM_WINGS;
	const FlightPhysics::Load load = FlightPhysics::load(air.style, (bool)carrying);
	const FlightPhysics::Flier flier = FlightPhysics::flier(air.power, oc->flySkill, creature->getStage(), stagePace(creature->getStage()));
	const float pace = FlightPhysics::pace(flier, oc->flyEnergy);

	if (air.phase == Air::CROUCHING && air.shaking > 0) { // (side to side, quickly, the water flying off)
		setFlyPose(CROUCH, air.east, 2);
		if (--air.shaking == 0)
			Weather::shakeDry(this, 0.4f);
		const float keep = air.x;
		air.x += air.shaking % 2 ? 2.0f : -2.0f;
		placeFlier();
		air.x = keep;
		return true;
	}
	if (air.phase == Air::CROUCHING) {
		setFlyPose(CROUCH, air.east, 2);
		if (++air.count >= CROUCH_TICKS)
			air.phase = Air::CLIMBING, air.count = 0, air.beatFrom = world.tickcount;
		placeFlier();
		return true;
	}
	if (air.phase == Air::LANDING) {
		setFlyPose(CROUCH, air.east, 2);
		air.y += (air.floorY - air.stand + 4 - air.y) * 0.5f;
		if (++air.count >= LAND_TICKS)
			stopFlying(air.tired ? "came down" : "arrived", true);
		else
			placeFlier();
		return true;
	}
	// the weather it is in
	const FlightWeather::Sky sky = FlightWeather::at(this, air.x, air.y);
	{
		const FlightWeather::Feelings now = FlightWeather::kindsOf(sky);
		for (size_t k = 0; k < air.met.size(); k++)
			air.met[k] = std::max(air.met[k], now[k]);
		if (t % 10 == 0 && !air.underRainbow)
			air.underRainbow = FlightWeather::rainbowAt(air.x, air.y) > 0;
	}
	// asleep or worn out: down. A storm brings nobody down (owner,
	// 2026-12-23), but the timid do not care to stay up in one
	if (!air.tired && !air.homeward) {
		if (creature->isAsleep())
			comeDown("asleep");
		else if (oc->flyEnergy <= 0.02f)
			comeDown("worn out");
		else if (air.struck)
			comeDown("struck by lightning");
		else if (sky.storm > 0.4f && air.phase == Air::TRAVELLING && oc->temperament.z[BOLDNESS] < -0.7f && !FlightWeather::covered(air.goalX, air.goalY - air.stand)) {
			air.cautious = true;
			comeDown("timid, in a storm");
		}
		if (!air.on)
			return false;
	}

	// where to now, and how (worked out after coming down has chosen its
	// floor: measured to the old one for a tick, a flier high over the new one
	// never seemed to get nearer, gave up and dropped)
	const float standY = air.goalY - air.stand;
	float tx = air.x, ty = air.topY, speed = 0;
	bool upright = true, hovering = false;
	// (up: the way from here, at this height, not from the floor)
	auto setOff = [&] {
		air.phase = Air::TRAVELLING;
		air.beatFrom = world.tickcount;
		air.best = 1e9f, air.stuck = 0;
		FlightWay way;
		if (flightWay(air.goalX, air.goalY - 10, way))
			air.points = way.points, air.at = 0;
	};
	if (air.phase == Air::CLIMBING && air.y <= air.topY + 3) {
		if (air.circling && air.circleFrom - air.y >= 150 && world.history)
			Achievements::note("warm_air", world.history->findMoniker(creature->getGenome()));
		air.count = 0;
		if (glides)
			setOff();
		else
			air.phase = Air::HOVERING;
	}
	if (air.phase == Air::HOVERING) {
		hovering = true;
		ty = air.topY;
		if (++air.count >= HOVER_TICKS)
			setOff();
	}
	const float overY = [&] { // (over the landing: a body's height, less under a low ceiling)
		std::shared_ptr<Room> r = world.map->roomAt(air.goalX, standY);
		const float top = r ? ceilingAt(*r, air.goalX) + HEAD_ROOM : standY;
		return std::min(standY, std::max(top, standY - (glides ? 22.0f : 40.0f)));
	}();
	if (air.phase == Air::TRAVELLING) {
		while (air.at < air.points.size() && std::hypot(air.points[air.at].first - air.x, air.points[air.at].second - air.y) < 14)
			air.at++, air.best = 1e9f;
		if (air.at < air.points.size())
			tx = air.points[air.at].first, ty = air.points[air.at].second;
		else {
			tx = air.goalX, ty = overY;
			if (std::fabs(tx - air.x) < 10 && std::fabs(ty - air.y) < 24)
				air.phase = Air::DESCENDING, air.beatFrom = world.tickcount, air.best = 1e9f, air.stuck = 0;
		}
	}
	if (air.phase == Air::DESCENDING)
		tx = air.goalX, ty = standY;
	const bool circling = air.circling && air.phase == Air::CLIMBING;
	if (circling) // (round and round on the warm air)
		tx = air.circleX + 48 * std::sin(t * 0.11f), ty = std::min(air.y - 12, ty);
	const float dx = tx - air.x, dy = ty - air.y, d = std::hypot(dx, dy);
	upright = air.phase != Air::TRAVELLING || std::fabs(dy) > 1.6f * std::fabs(dx);
	// (slowly along: upright, unless it glides)
	if (air.phase != Air::TRAVELLING || upright || glides)
		air.slow = !glides;
	else if (const bool slow = FlightPhysics::slowly(std::hypot(air.vx, air.vy), air.slow); slow != air.slow)
		air.slow = slow, air.beatFrom = world.tickcount;
	const bool drifting = air.slow && !upright;
	const bool climbing = !hovering && dy < -4 && (upright || -dy > 0.3f * std::fabs(dx));
	const bool gliding = glides && !climbing && !hovering;
	const int dir = upright && !circling ? 0 : dx > 0 ? 1 : -1;
	const FlightWeather::Toll toll = FlightWeather::toll(sky, air.style, oc->flySkill, dir);
	if (std::fabs(dx) > 8)
		air.east = dx > 0;

	// its speed: slower off the mark and arriving, by its stroke
	if (upright)
		speed = (circling ? FlightPhysics::LEVEL_SPEED * 0.8f : dy < 0 ? FlightPhysics::CLIMB_SPEED * load.climb * toll.climb : FlightPhysics::SINK_SPEED) * pace;
	else
		speed = (gliding && dy > 0 ? FlightPhysics::GLIDE_SPEED : climbing && glides ? 3.8f : FlightPhysics::LEVEL_SPEED) * load.level * toll.level * pace;
	const bool last = air.phase != Air::TRAVELLING || air.at >= air.points.size();
	const float nearing = last && !circling ? std::clamp(d / (upright ? 22.0f : 45.0f), 0.35f, 1.0f) : 1.0f;
	speed *= nearing;
	float surge = 1;
	int pose = HOVER;
	const unsigned int beat = world.tickcount - air.beatFrom;
	if (beats) {
		const int b = FlightPhysics::beatAt(drifting ? FlightPhysics::SLOW : upright ? FlightPhysics::RISING : FlightPhysics::LEVEL, beat, surge);
		pose = drifting ? STROKE_UP + b : upright ? BEAT_UP + b : ROW_FWD + b;
		if (hovering)
			surge = 1;
		else if (upright && dy > 0) // (sinking, each downstroke checks it)
			surge = b == 0 ? 1.5f : 0.6f;
	} else if (glides) {
		static const int sway[] = {HANG_FWD, HANG, HANG_BACK, HANG};
		pose = air.phase == Air::DESCENDING ? FLARE : gliding || circling ? ((t / 20) % 2 ? HANG_BACK : HANG) : sway[(t * 10 / 65) % 4];
	} else
		pose = air.phase == Air::DESCENDING ? (d < 30 ? BRAKE : HOVER) : upright ? ((t / 9) % 2 ? HOVER2 : HOVER) : drifting ? DRIFT1 + (int)((t / 5) % 4) : climbing ? LEAN : SUPER;
	const float want = hovering || d < 0.5f ? 0 : speed;
	air.vx += ((d > 0 ? dx / d : 0) * want - air.vx) * FlightPhysics::EASE;
	air.vy += ((d > 0 ? dy / d : 0) * want - air.vy) * FlightPhysics::EASE;
	float mvx = air.vx * surge, mvy = air.vy * surge;
	if (hovering) // (a gentle bob)
		mvy += 0.7f * std::sin(t * 0.35f);
	// a novice wavers; the wind pushes
	mvy += (1 - oc->flySkill) * 0.9f * std::sin(t * 0.8f);
	if (std::shared_ptr<Room> r = world.map->roomAt(air.x, air.y); r && air.phase == Air::TRAVELLING)
		mvx += std::clamp(r->windx * 0.012f, -1.0f, 1.0f);
	// the weather's wind, and its gusts
	if (air.phase == Air::TRAVELLING && toll.push != 0) {
		const float push = FlightWeather::pushed(toll.push, FlightPhysics::LEVEL_SPEED * load.level * toll.level * pace, dir) * nearing;
		mvx += push;
		if (std::fabs(sky.wind) > 1.0f && push * (float)dir < 0)
			air.upwind += std::fabs(mvx);
	}
	if (toll.bob > 0 && air.phase != Air::DESCENDING)
		mvy += toll.bob * (0.6f * std::sin(t * 0.45f + (float)(getUNID() % 7)) + 0.4f * std::sin(t * 0.17f));

	// moved, sliding along what it meets
	if (air.phase == Air::DESCENDING && mvy > 0) // (its landing is under it: down, whatever its feet are near)
		air.y += mvy, air.x += airFits(air.x + mvx, air.y) ? mvx : 0;
	else if (airFits(air.x + mvx, air.y + mvy))
		air.x += mvx, air.y += mvy;
	else if (std::fabs(mvx) > 0.05f && airFits(air.x + mvx, air.y))
		air.x += mvx, air.vy *= 0.5f;
	else if (std::fabs(mvy) > 0.05f && airFits(air.x, air.y + mvy))
		air.y += mvy, air.vx *= 0.5f;
	else
		air.vx *= 0.5f, air.vy *= 0.5f;

	// its strength, and what it feels like: tiring, and fun
	const float cost = (gliding || circling ? FlightPhysics::GLIDE_COST : hovering ? FlightPhysics::HOVER_COST : upright && dy > 0 ? (glides ? FlightPhysics::GLIDE_COST : FlightPhysics::HOVER_COST)
																						   : climbing ? FlightPhysics::CLIMB_COST : 1.0f) * load.cost * toll.cost;
	oc->flyEnergy = std::max(0.0f, oc->flyEnergy - cost / FlightPhysics::ticksAloft(flier));
	if (t % 10 == 0) {
		if (cost >= 1.0f || t % 20 == 0)
			oc->addChemical(6, 1); // (Tiredness)
		oc->addChemical(45, 2); // (Boredom decrease)
		oc->addChemical(36, 1); // (Need for pleasure decrease)
		if (air.style == Flight::WINGLESS && sky.heat > 0.3f)
			oc->addChemical(22, (unsigned char)std::lround(3 * sky.heat)); // (Hotness Increase)
	}
	flyLearnTick();

	// no nearer for a while: another way there, once, else down here
	const float left = air.phase == Air::HOVERING ? 0 : d;
	if (left < air.best - 1 || air.phase == Air::HOVERING)
		air.best = left, air.stuck = 0;
	else if (++air.stuck > STUCK_TICKS) {
		air.stuck = 0, air.best = 1e9f;
		FlightWay way;
		if (air.phase == Air::DESCENDING || air.phase == Air::CLIMBING) {
			if (air.phase == Air::DESCENDING)
				stopFlying("no way down to the floor", false);
			else
				air.topY = air.y, air.phase = Air::TRAVELLING, air.circling = false;
		} else if (!air.replanned && flightWay(air.goalX, air.goalY - 10, way))
			air.replanned = true, air.points = way.points, air.at = 0;
		else if (air.tired) // (coming down already, and no way there either)
			stopFlying("no way on", false);
		else
			comeDown("no way on");
		if (!air.on)
			return false;
	}
	if (air.phase == Air::DESCENDING && air.y >= standY - 5) {
		air.phase = Air::LANDING;
		air.count = 0;
		air.floorY = air.goalY;
	}
	setFlyPose(pose, air.east, wingBeat(pose) ? 2 : glides ? 6 : 4);
	placeFlier();
	if (s_watch && t % 20 == 0)
		fmt::print("* WATCH FLIGHT t{} unid {} at {:.0f},{:.0f} going {:.1f},{:.1f} {}{} point {} of {}, strength {:.2f}\n", world.tickcount, getUNID(), air.x, air.y, mvx, mvy,
			air.phase == Air::CLIMBING ? "climbing" : air.phase == Air::HOVERING ? "hovering" : air.phase == Air::DESCENDING ? "coming down" : "travelling", drifting ? " upright" : "", air.at, air.points.size(), oc->flyEnergy);
	return true;
}

// the picture put where the middle of its body is
void SkeletalCreature::placeFlier() {
	float mx, my;
	if (bodyMiddle(mx, my))
		moveTo(x + air.x - mx, y + air.y - my);
}

/* vim: set noet: */
