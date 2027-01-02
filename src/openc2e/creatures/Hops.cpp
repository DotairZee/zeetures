/*
 *  Hops.cpp
 *  openc2e (Zeetures)
 *
 *  C2 creatures that hop instead of walking (Hopping.h; Plague Bunni's idea,
 *  owner, 2026-12-24). A hop takes the place of a walk's steps: a pose or two
 *  on the ground with the feet still, then a few in the air, the body going
 *  forward at an even speed and up and down on an arc.
 *
 *  Only the drawing leaves the ground. The creature itself goes along the
 *  floor under its hop, a tick's move at a time, its foot set on each floor
 *  as a walker's is (snapDownFoot), so that walls, shut doors, steps, slopes
 *  and drops stop it or let it by just as they do in a walk, and it reaches
 *  what it is making for at the same place. hopLift() is how far above that
 *  it is drawn, and is asked by all that goes with it (what it carries, the
 *  halo, the hand's touch).
 *
 *  It looks before it leaps: a hop is cut to the room there is before a wall
 *  or a drop and to how far off its goal is, down to little hops; and where
 *  there is no room for one, it takes a walk's step instead, which bumps
 *  into the wall as its mind expects.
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
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "SkeletalCreature.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/BrainOrgan.h"
#include "creatures/Creature.h"
#include "creatures/Hopping.h"
#include "creatures/TestCreatures.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>

namespace {

constexpr int PARTS = 14, HEAD = 1;
constexpr float FRONT = 30; // px: how far ahead of the middle of its body its front foot reaches (an adult's)
constexpr float NEAR_DROP = 40; // px: this close to a drop it goes by little hops only (its mind looks where it is going a stride at a time)
constexpr float FAR_OFF = 220; // px: making for something further off than this, it hurries
constexpr float LEAST = 7; // px: a shorter hop than this is a step instead (an adult's)
constexpr float STEP = 24; // px: what a hop costs is counted in a walk's steps of this
constexpr float SETTLE = 14; // px a tick: a hop broken off in the air comes down

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_HOPS") != nullptr;
	return w;
}

float ceilingAt(const Room& r, float x) {
	const float w = std::max(1.0f, (float)r.x_right - (float)r.x_left);
	const float t = std::clamp((x - (float)r.x_left) / w, 0.0f, 1.0f);
	return (float)r.y_left_ceiling + ((float)r.y_right_ceiling - (float)r.y_left_ceiling) * t;
}

} // namespace

// how far above where it is it is drawn now
float SkeletalCreature::hopLift() const {
	if (dance.leap > 0 && dance.air > 0) { // (a leap in a dance: Dancing.h)
		const float t = ((float)(world.tickcount - dance.leapAt) - 1.0f + (smoothMovement() ? drawnTickFraction() : 1.0f)) / (float)dance.air;
		if (t > 0 && t < 1)
			return 4 * dance.leap * t * (1 - t);
	}
	if (hop.liftFrom == 0 && hop.liftTo == 0)
		return 0;
	// (a change in tick n is drawn over tick n + 1, as a pose's is: glideShare)
	const float t = smoothMovement() ? std::clamp((float)(world.tickcount - hop.liftAt) - 1.0f + drawnTickFraction(), 0.0f, 1.0f) : 1.0f;
	return std::max(0.0f, hop.liftFrom + (hop.liftTo - hop.liftFrom) * t + hop.liftBend * t * (1 - t));
}

// The way it hops now, looked up now and then: none unless hopping is on and
// it has the gene.
int SkeletalCreature::hopStyle() {
	if (!hop.styleKnown || world.tickcount - hop.styleAt >= 10 || world.tickcount < hop.styleAt) {
		hop.styleKnown = true;
		hop.styleAt = world.tickcount;
		hop.style = Hopping::NONE;
		if (Hopping::on() || TestCreatures::is(creature)) { // (a breed tried out does all it can)
			const Hopping::Gene g = Hopping::geneOf(this);
			hop.style = g.style();
			hop.power = g.power();
		}
	}
	return hop.style;
}

// How far its body can go one way before what is ahead: `clear` px of floor
// (up to `want`), and whether what ends it is a drop. The rules are
// snapDownFoot's: a doorway wide enough, no way from dry ground into deep
// water, no step up of more than 40 px.
void SkeletalCreature::hopAhead(bool east, float want, float& clear, bool& drop) const {
	clear = 0;
	drop = false;
	float mx, my;
	std::shared_ptr<Room> r = downfootroom;
	if (!r || !bodyMiddle(mx, my))
		return;
	const float dir = east ? 1.0f : -1.0f;
	float shift = 0; // (over the seam of a world that goes round)
	MetaRoom* m = world.map->metaRoomAt((int)x, (int)y);
	if (m && m->wraparound())
		shift = mx >= (float)m->x() + (float)m->width() ? -(float)m->width() : mx < (float)m->x() ? (float)m->width() : 0.0f;
	// (from the end of its room, should its middle be past it)
	float floor = r->floorYatX(std::clamp(mx + shift, (float)r->x_left, (float)r->x_right));
	for (float d = 0; d <= want; d += 4.0f) {
		float px = mx + dir * d + shift;
		if ((east ? px > (float)r->x_right : px < (float)r->x_left)) {
			std::shared_ptr<Room> next;
			float best = 1e9f, nextShift = shift;
			bool below = false;
			for (auto& [n, door] : r->getDoors()) {
				if (door.perm < size || (n->deepWater() && r->type != 2))
					continue;
				float s = shift;
				if (m && m->wraparound()) {
					if (px >= (float)m->x() + (float)m->width() && (float)n->x_left < (float)m->x() + (float)m->width() / 2)
						s -= (float)m->width();
					else if (px < (float)m->x() && (float)n->x_right > (float)m->x() + (float)m->width() / 2)
						s += (float)m->width();
				}
				const float nx = mx + dir * d + s;
				if (nx < (float)n->x_left || nx > (float)n->x_right)
					continue;
				const float f = n->floorYatX(nx);
				if (f < floor - 40)
					continue;
				if (const float off = std::fabs(f - floor); off < best)
					best = off, next = n, nextShift = s, below = f > floor + 20;
			}
			if (!next)
				return;
			if (below) {
				drop = true;
				return;
			}
			r = next;
			shift = nextShift;
			px = mx + dir * d + shift;
		}
		const float f = r->floorYatX(std::clamp(px, (float)r->x_left, (float)r->x_right));
		if (d > 0 && f < floor - 40)
			return;
		if (d > 0 && f > floor + 20) {
			drop = true;
			return;
		}
		floor = f;
		clear = d;
	}
}

// One of a hop's poses. The foot on the ground is kept where it is, as for
// any pose (recalculateSkeleton).
void SkeletalCreature::setHopPose(int which) {
	posedirection = hop.east ? 0 : 1;
	const auto p = Hopping::pictures(which, hop.leftLeads);
	for (int i = 0; i < PARTS; i++)
		pose[i] = p[i] + posedirection * 4;
	poseHead = pose[HEAD];
	headOnHand = false;
	nextStepIn = 1; // (drawn there in a tick: the next is due then)
	recalculateSkeleton();
	nextStepIn = 0;
	std::copy(pose, pose + PARTS, hop.posed);
	lookAtHand();
}

// How far the middle of its body stands over its lower foot in one of a hop's
// poses, by its joints.
float SkeletalCreature::hopHeight(int which) const {
	const auto p = Hopping::pictures(which, hop.leftLeads);
	const unsigned int side = hop.east ? 0 : 4;
	auto& body = att[0].attachments[p[0] + side];
	float low = 0;
	for (int leg = 0; leg < 2; leg++) {
		float fy = (float)(int)body[3 + leg * 2];
		for (int part : {leg ? 3 : 2, leg ? 8 : 7, leg ? 12 : 11}) {
			auto& a = att[part].attachments[p[part] + side];
			fy += (float)(int)a[3] - (float)(int)a[1];
		}
		low = std::max(low, fy);
	}
	return low - ((float)(int)body[1] + ((float)(int)body[3] + (float)(int)body[5]) / 2) / 2;
}

// Whether a hop can take the place of a walk's step now, begun if so. Called
// where a step would be taken: it means to walk, and may.
bool SkeletalCreature::hopStart() {
	if (engine.version != 2 || hop.on || !calculated || hopStyle() == Hopping::NONE)
		return false;
	auto* oc = dynamic_cast<oldCreature*>(creature);
	if (!oc || falling || carriedby || invehicle || heldByScript() || water.on || air.on || swim.on || suckling || led.on || led.leading || creature->isZombie())
		return false;
	if (!downfootroom || downfootroom->type == 2) // (on the bed of the water it walks)
		return false;
	bool east;
	if (direction == 2 || direction == 3)
		east = direction == 2;
	else if (posedirection < 2)
		east = posedirection == 0;
	else
		return false;

	// its size, its age, and what it carries
	auto length = [&](int part) {
		auto& a = att[part].attachments[1];
		return std::hypot((float)(int)a[2] - (float)(int)a[0], (float)(int)a[3] - (float)(int)a[1]);
	};
	const float scale = Hopping::sizeOf(length(2) + length(7) + length(11));
	const float vigor = Hopping::vigor(hop.power, (int)creature->getStage()) * (carrying ? 0.85f : 1.0f);

	// in a hurry: afraid, angry, crowded or hurt, or with far to go
	const float mid = x + getWidth() / 2.0f;
	float goal = 1e9f;
	if (approaching && approachtarget)
		goal = std::fabs(approachtarget->x + approachtarget->getWidth() / 2.0f - mid);
	bool hurry = goal < 1e8f && goal > FAR_OFF;
	for (int drive : {0, 8, 9, 11}) // pain, crowdedness, fear, anger
		hurry |= oc->getDrive(drive) > 150;
	const bool tired = oc->getDrive(5) > 170;
	int kind = Hopping::kindFor(hop.style, hurry && !tired);

	// the room there is
	const float front = FRONT * scale, most = 1.16f * Hopping::shape(kind).length * scale;
	float clear;
	bool drop;
	hopAhead(east, most + front + NEAR_DROP, clear, drop);
	float room = std::max(0.0f, clear - front);
	if (drop) // (up to it, then over it by little hops, as a walker would step off)
		room = clear > front + NEAR_DROP ? clear - front - NEAR_DROP + 10 : 12 * scale;
	room = std::min(room, std::max(goal - 4, 10 * scale));
	if (kind != Hopping::SMALL && room < 0.45f * Hopping::shape(kind).length * scale * vigor)
		kind = Hopping::SMALL;
	const Hopping::Shape& s = Hopping::shape(kind);
	const float vary = rand_float(0.84f, 1.16f);
	const float whole = s.length * scale * vigor * vary * (tired ? 0.8f : 1.0f);
	const float across = std::min(whole, room);
	if (across < LEAST * scale)
		return false;

	hop.on = true;
	hop.inAir = false;
	hop.east = east;
	hop.kind = kind;
	hop.at = 0;
	hop.stage = 0;
	hop.ticks = 0;
	hop.idle = 0;
	hop.length = across;
	// (a hop cut short is lower too, and none goes through the ceiling)
	hop.high = s.high * scale * vigor * vary * std::max(0.5f, std::sqrt(across / std::max(1.0f, whole))) * (tired ? 0.8f : 1.0f);
	if (std::shared_ptr<Room> r = world.map->roomAt(mid, y + getHeight() - 4))
		hop.high = std::clamp(hop.high, 2.0f, std::max(2.0f, y - ceilingAt(*r, mid) - 2));
	hop.airTicks = 0;
	for (auto& a : s.air)
		hop.airTicks += a.second;
	// (a frog's crouch is not always as long)
	hop.wait = kind == Hopping::LEAP ? rand_int32(0, 2) * 2 - 2 : 0;
	hop.credit = 0;
	hop.bumps = walledCount;
	setHopPose(s.ground[0].first);
	if (watching())
		fmt::print("* WATCH HOPS t{} unid {} kind {} {} from {:.0f}: {:.0f} px far of {:.0f}, {:.0f} high (clear {:.0f}{}, goal {:.0f}, scale {:.2f}, pace {:.4f}{}{})\n", world.tickcount, getUNID(), kind, east ? "east" : "west", mid, across, whole,
			hop.high, clear, drop ? " to a drop" : "", goal, scale, paceNow().total(), hurry ? ", hurrying" : "", tired ? ", tired" : "");
	return true;
}

// A hop over, or broken off (`why`): the drawing comes down to where it is.
void SkeletalCreature::hopEnd(const char* why) {
	if (why && watching())
		fmt::print("* WATCH HOPS t{} unid {} stops: {} (lift {:.0f})\n", world.tickcount, getUNID(), why, hop.liftTo);
	hop.on = hop.inAir = false;
}

// One tick of the hop it is making; false when it makes none (over, or
// broken off): it may then walk, or begin another.
bool SkeletalCreature::hopTick() {
	auto liftTo = [&](float to, float bend) {
		hop.liftFrom = hop.liftTo;
		hop.liftTo = std::max(0.0f, to);
		hop.liftBend = bend;
		hop.liftAt = world.tickcount;
	};
	const char* stop = nullptr;
	if (hop.on) {
		if (falling)
			stop = "falling";
		else if (carriedby || invehicle || heldByScript() || water.on || air.on || swim.on)
			stop = "held, or in the water or the air";
		else if (eyesclosed || creature->isZombie())
			stop = "not awake";
		else if (walledCount != hop.bumps)
			stop = "walled";
		else {
			// (posed otherwise by a script; the head may look about)
			bool same = posedirection == (hop.east ? 0u : 1u);
			for (int i = 0; i < PARTS; i++)
				same = same && (i == HEAD || pose[i] == hop.posed[i]);
			if (!same)
				stop = "posed otherwise";
		}
	}
	if (stop)
		hopEnd(stop);
	if (!hop.on) {
		if (hop.liftTo > 0 || hop.liftFrom > 0)
			liftTo(carriedby || invehicle ? 0 : hop.liftTo - SETTLE, 0);
		return false;
	}

	const Hopping::Shape& s = Hopping::shape(hop.kind);
	if (!hop.inAir) {
		// still wanted? (what it means to do is said anew every tick or two)
		hop.idle = walking || approaching ? 0 : hop.idle + 1;
		if (hop.idle >= 2 || !hop.go) {
			hopEnd(nullptr);
			hopStand();
			return false;
		}
		// on the ground at its walking pace (age, energy, health, weather)
		hop.credit += std::clamp(paceNow().total(), 0.2f, 2.0f);
		if (hop.credit < 1)
			return true;
		hop.credit = std::min(hop.credit - 1, 1.0f);
		const auto& [now, lasts] = s.ground[hop.stage];
		if (++hop.ticks < lasts + (now == Hopping::DEEP ? hop.wait : 0))
			return true;
		hop.ticks = 0;
		if (++hop.stage < (int)s.ground.size()) {
			setHopPose(s.ground[hop.stage].first);
			snapDownFoot();
			return true;
		}
		// off the ground
		hop.inAir = true;
		hop.stage = 0;
		hop.at = 0;
	}

	// in the air: this tick's pose, and its share of the way
	hop.at++;
	const float u = (float)hop.at / (float)hop.airTicks, dir = hop.east ? 1.0f : -1.0f;
	float bx = 0, by = 0, mx = 0, my = 0;
	bodyMiddle(bx, by);
	const int now = s.air[hop.stage].first;
	setHopPose(now);
	if (++hop.ticks >= s.air[hop.stage].second && hop.stage + 1 < (int)s.air.size())
		hop.stage++, hop.ticks = 0;
	bodyMiddle(mx, my);
	// (whole pixels, as a walk's: a fall begun between them ran foul of the
	// rooms' edges)
	moveTo(std::round(x - (mx - bx)) + dir * (std::round(hop.length * u) - std::round(hop.length * (float)(hop.at - 1) / (float)hop.airTicks)), y);
	if (!falling)
		snapDownFoot();
	if (!bodyMiddle(mx, my) || falling || !downfootroom || walledCount != hop.bumps) {
		liftTo(hop.liftTo - SETTLE, 0);
		const bool wall = !falling;
		hopEnd(wall ? "walled" : "over a drop");
		if (wall)
			hopStand();
		return true;
	}
	// Its body goes evenly from as high as the last pose on the ground has it
	// to as high as it lands, over the floor under it, with the arc on top.
	// Its feet are on the floor (snapDownFoot), so it is drawn lifted by
	// whatever this pose's legs, and a slope between its foot and its body,
	// leave out of that.
	if (hop.at < hop.airTicks) {
		const float stands = hopHeight(s.ground.back().first) * (1 - u) + hopHeight(s.air.back().first) * u;
		const float foot = x + attachmentX(downfoot_left ? 11 : 12, 1);
		auto floorAt = [&](float px) { return downfootroom->floorYatX(std::clamp(px, (float)downfootroom->x_left, (float)downfootroom->x_right)); };
		const float slope = downfootroom->floorvalue > 0 ? 0.0f : std::clamp(floorAt(foot) - floorAt(mx), -30.0f, 30.0f) * (1 - u);
		liftTo(stands + Hopping::arc(hop.high, u) - hopHeight(now) + slope, 4 * hop.high / (float)(hop.airTicks * hop.airTicks));
	} else
		liftTo(0, 4 * hop.high / (float)(hop.airTicks * hop.airTicks));
	if (hop.at < hop.airTicks)
		return true;

	// landed
	if (rand_float(0, 1) < s.swap)
		hop.leftLeads = !hop.leftLeads;
	for (int n = std::max(1, (int)std::lround(hop.length / STEP)); n > 0; n--) {
		stepTiredness();
		BrainOrgan::stepped(creature); // (exercise: BrainOrgan.h)
	}
	if (world.history) {
		const std::string mon = world.history->findMoniker(creature->getGenome());
		Achievements::note("hop_to_it", mon);
		Achievements::noteItem("hop_skip_and_jump", Hopping::styleKey(hop.style), mon);
	}
	hopEnd(nullptr); // (the next one begins with the next tick)
	return true;
}

// Standing up again after its last hop, unless a script has posed it.
void SkeletalCreature::hopStand() {
	if (carriedby || invehicle || swim.on)
		return;
	setPose(std::string(1, hop.east ? '2' : '3') + std::string(14, '1'));
	if (!falling)
		snapDownFoot();
}

/* vim: set noet: */
