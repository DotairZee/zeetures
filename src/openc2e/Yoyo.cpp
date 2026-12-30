#include "Yoyo.h"

#include "Agent.h"
#include "AgentRef.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PointerAgent.h"
#include "Room.h"
#include "SpritePart.h"
#include "World.h"
#include "Engine.h"
#include "caosValue.h"
#include "common/backend/Backend.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <fmt/printf.h>

namespace Yoyo {

namespace {

constexpr float GRAVITY = 4.0f, AIR = 0.94f, WATER = 0.75f, FASTEST = 44.0f;
constexpr float LET_OUT = 18.0f, WIND_IN = 24.0f; // px of string a tick
constexpr int STEP = 20; // px it moves at a time, however far it goes in a tick

struct Held {
	AgentRef agent;
	float length = SHORT_STRING, wanted = SHORT_STRING;
	Vec v; // px a tick
	float fromx = 0, fromy = 0; // where it was a tick ago (the glide)
	float turn = 0; // of its picture
	bool resting = false;
	bool stopped = false; // floors and walls stop it now
} s_held;

// where the string leaves the hand: under its fingertips (the carrying hand)
Vec fingertip() {
	PointerAgent* hand = world.hand();
	return {hand->x + 23.0f, hand->y + (float)(hand->getHeight() / 2)};
}

// from the hand to the yo-yo's middle, the short way round a world whose
// ends join
Vec fromHand(Agent* a) {
	const Vec f = fingertip();
	Vec rel{a->x + a->getWidth() / 2.0f - f.x, a->y + a->getHeight() / 2.0f - f.y};
	if (MetaRoom* m = world.map ? world.map->getFallbackMetaroom() : nullptr; m && m->wraparound()) {
		const float w = (float)m->width();
		if (rel.x > w / 2)
			rel.x -= w;
		else if (rel.x < -w / 2)
			rel.x += w;
	}
	return rel;
}

// on a floor that rises where it was drawn along, it is lifted onto it, as a
// moving object is (Agent::physicsTickC2, the same rooms left out: water,
// floors open beneath their line, and boardwalks over water)
bool liftOntoFloor(Agent* a) {
	const float cx = a->x + a->getWidth() / 2.0f, bottom = a->y + a->getHeight();
	std::shared_ptr<Room> r = world.map->roomAt(cx, bottom - 1);
	if (!r || r->type == 2 || r->floorpoints.empty() || r->floorvalue != 0)
		return false;
	const float line = r->floorYatX(cx);
	if (bottom <= line + 1 || line <= r->y_left_ceiling)
		return false;
	const float span = std::max(1.0f, (float)r->x_right - (float)r->x_left);
	const float foot = r->y_left_floor + ((float)r->y_right_floor - (float)r->y_left_floor) * (cx - r->x_left) / span;
	std::shared_ptr<Room> under = world.map->roomAt(cx, foot + 1);
	if (under && under != r && under->type == 2)
		return false;
	a->moveTo(a->x, std::floor(line) - a->getHeight(), true);
	return true;
}

// one step, across and then down, stopped as a falling object is
// (Agent::physicsTickC2); which of the two was stopped
void step(Agent* a, int dx, int dy, bool& across, bool& down) {
	across = down = false;
	for (int part = 0; part < 2; part++) {
		int mx = part == 0 ? dx : 0, my = part == 0 ? 0 : dy;
		if (mx == 0 && my == 0)
			continue;
		MetaRoom* m = world.map->metaRoomAt(a->x, a->y);
		if (!m)
			return;
		Point delta(0, 0);
		double nearest = 1000000000;
		bool hit = false;
		for (unsigned int i = 0; i < 4; i++)
			a->findCollisionInDirection(i, m, a->boundingBoxPoint(i), mx, my, delta, nearest, hit, true);
		if ((int)delta.x != 0 || (int)delta.y != 0)
			a->moveTo(a->x + (int)delta.x, a->y + (int)delta.y, true);
		(part == 0 ? across : down) = hit;
	}
}

// somewhere it can be: in the rooms, not in rock, not in the ground under a
// room's floor line
bool fits(Agent* a, float x, float y) {
	const float w = (float)a->getWidth(), h = (float)a->getHeight();
	if (!a->validInRoomSystem(Point(x, y), w, h, a->perm))
		return false;
	std::shared_ptr<Room> r = world.map->roomAt(x + w / 2, y + h - 1);
	if (!r || r->solidRock())
		return false;
	return r->type == 2 || r->floorvalue != 0 || r->floorpoints.empty() || y + h <= r->floorYatX(x + w / 2) + 1;
}

void takeUp(Agent* a) {
	s_held = Held();
	s_held.agent = AgentRef(a);
	s_held.fromx = a->x;
	s_held.fromy = a->y;
}

} // namespace

Vec swing(Vec rel, Vec v, float length) {
	Vec to{rel.x + v.x, rel.y + v.y};
	const float d = std::hypot(to.x, to.y);
	if (d > length && d > 0) {
		to.x *= length / d;
		to.y *= length / d;
	}
	return to;
}

float sag(float length, float distance) {
	const float slack = length - distance;
	// (a string drawn up to two thirds of the way hangs about as far as half
	// its slack; never a long loop)
	return slack <= 2 ? 0 : std::min(36.0f, slack * 0.5f);
}

bool is(const Agent* a) {
	return a && engine.version == 2 && a->family == 2 && a->genus == 13 && a->species == 460;
}

bool dangling(const Agent* a) {
	return is(a) && a->carriedby && a->carriedby.get() == (Agent*)world.hand();
}

float stringLength() {
	return s_held.agent && dangling(s_held.agent.get()) ? s_held.length : 0;
}

void tick(Agent* a) {
	if (!world.map)
		return;
	if (!s_held.agent || s_held.agent.get() != a)
		takeUp(a);
	// developer aid: OPENC2E_WATCH_YOYO=1 prints where it is each tick
	static const bool watch = devenv("OPENC2E_WATCH_YOYO") != nullptr;
	Held& h = s_held;
	if (h.length != h.wanted) {
		const bool out = h.wanted > h.length;
		h.length = out ? std::min(h.wanted, h.length + LET_OUT) : std::max(h.wanted, h.length - WIND_IN);
		if (out && h.length == LONG_STRING)
			Achievements::note("walk_the_dog");
	}
	h.fromx = a->x;
	h.fromy = a->y;
	Vec rel = fromHand(a);

	// Wound in, or on its way, it goes where the hand does, as anything
	// carried does, through whatever is there: only let out is it stopped
	// (owner, 2026-12-29: "it should only struggle against barriers if it is
	// released--not if it is retracted"). Let out from inside rock, it falls
	// through that until it is somewhere it can be.
	if (h.wanted == SHORT_STRING)
		h.stopped = false;
	else if (!h.stopped)
		h.stopped = fits(a, a->x, a->y);
	if (!h.stopped) {
		h.v.x *= AIR;
		h.v.y = h.v.y * AIR + GRAVITY;
		const Vec to = swing(rel, h.v, h.length), f = fingertip();
		h.v = {std::clamp(to.x - rel.x, -FASTEST, FASTEST), std::clamp(to.y - rel.y, -FASTEST, FASTEST)};
		a->moveTo(std::round(f.x + to.x - a->getWidth() / 2.0f), std::round(f.y + to.y - a->getHeight() / 2.0f), true);
		h.resting = false;
		h.turn += h.length != h.wanted ? 2.5f : 0;
		if (auto* p = dynamic_cast<SpritePart*>(a->part(0)))
			p->setPose((unsigned int)(((int)std::floor(h.turn) % 8 + 8) % 8));
		if (watch)
			fmt::print("* YOYO t{} at {:.0f},{:.0f} from the hand {:.0f},{:.0f} string {:.0f} free\n", world.tickcount, a->x, a->y, to.x, to.y, h.length);
		return;
	}

	// caught on something, and the hand gone on without it (or come from far
	// off, just made or fetched): back to the hand, once there is room there
	if (std::hypot(rel.x, rel.y) > h.length + REEL) {
		const Vec f = fingertip();
		const float hx = f.x - a->getWidth() / 2.0f, hy = f.y - a->getHeight() / 2.0f;
		for (int down : {24, 0, -24, 48})
			if (fits(a, hx, hy + down)) {
				a->moveTo(hx, hy + down, true);
				h.v = Vec();
				h.fromx = a->x;
				h.fromy = a->y;
				h.resting = false;
				return;
			}
		h.v = Vec();
		if (watch)
			fmt::print("* YOYO t{} at {:.0f},{:.0f} waits: the hand at {:.0f},{:.0f} is far off, with no room there\n", world.tickcount, a->x, a->y, f.x, f.y);
		return; // (it waits where it is)
	}

	std::shared_ptr<Room> in = world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
	const float drag = in && in->type == 2 ? WATER : AIR;
	h.v.x *= drag;
	// (and a little more: it goes by whole pixels, so that a slow one, rounded
	// up again each tick, rolled along a floor for ever)
	h.v.x -= std::copysign(std::min(std::fabs(h.v.x), h.resting ? 1.5f : 0.5f), h.v.x);
	h.v.y = h.v.y * drag + GRAVITY;
	const float fallen = h.v.y;
	const Vec to = swing(rel, h.v, h.length);
	// (the way there in short steps: the hand may have gone far in a tick)
	const int dx = (int)std::lround(to.x - rel.x), dy = (int)std::lround(to.y - rel.y);
	const int steps = std::max(1, (std::max(std::abs(dx), std::abs(dy)) + STEP - 1) / STEP);
	int gonex = 0, goney = 0;
	bool wall = false, floor = false;
	for (int i = 1; i <= steps; i++) {
		const int sx = dx * i / steps - gonex, sy = dy * i / steps - goney;
		bool hitx, hity;
		step(a, sx, sy, hitx, hity);
		gonex += sx;
		goney += sy;
		wall = wall || hitx;
		const bool lifted = liftOntoFloor(a);
		floor = floor || (hity && dy > 0) || lifted;
	}
	const Vec now = fromHand(a);
	h.v = {std::clamp(now.x - rel.x, -FASTEST, FASTEST), std::clamp(now.y - rel.y, -FASTEST, FASTEST)};
	if (std::fabs(h.v.x) < 1.5f && dx == 0)
		h.v.x = 0;

	// held up by one side only on another room's edge, it slips off, as a
	// dropped object does (Agent::c2SlideOffEdge): only what would hold one up
	// holds this up. (OPENC2E_NO_EDGE_SLIDE to compare)
	static const bool noSlide = devenv("OPENC2E_NO_EDGE_SLIDE") != nullptr;
	if (floor && !noSlide)
		if (const int way = a->c2HungByEdge()) {
			bool hx, hy;
			step(a, 2 * way, 0, hx, hy);
		}

	// a knock as it lands
	const bool rests = floor && std::fabs(now.y - rel.y) < 2;
	if (floor && !h.resting && fallen >= 10)
		a->queueScript(6, nullptr, caosValue(3)); // (3: a floor)
	h.resting = rests;

	// it turns as the string runs, and as it rolls
	h.turn += (floor ? (now.x - rel.x) / 8.0f : 0) + (h.length != h.wanted ? 2.5f : 0);
	if (auto* p = dynamic_cast<SpritePart*>(a->part(0)))
		p->setPose((unsigned int)(((int)std::floor(h.turn) % 8 + 8) % 8));

	if (watch)
		fmt::print("* YOYO t{} at {:.0f},{:.0f} from the hand {:.0f},{:.0f} string {:.0f}{}{}\n", world.tickcount, a->x, a->y, now.x, now.y, h.length,
			rests ? " RESTS" : "", wall ? " wall" : "");
}

bool click() {
	PointerAgent* hand = world.hand();
	Agent* a = hand && hand->carrying ? hand->carrying.get() : nullptr;
	if (!dangling(a))
		return false;
	if (!s_held.agent || s_held.agent.get() != a)
		takeUp(a);
	s_held.wanted = s_held.wanted == LONG_STRING ? SHORT_STRING : LONG_STRING;
	return true;
}

void glide(const Agent* a, float g, int& gx, int& gy) {
	gx = gy = 0;
	if (g <= 0 || !s_held.agent || s_held.agent.get() != a)
		return;
	const float dx = a->x - s_held.fromx, dy = a->y - s_held.fromy;
	if (std::fabs(dx) > 400 || std::fabs(dy) > 400)
		return;
	gx = -(int)std::lround(dx * g);
	gy = -(int)std::lround(dy * g);
}

namespace {

// the string from the hand to the yo-yo's middle, end away from it, both in
// the pixels it is drawn in, of which zoom go to one of the world's
void drawFrom(RenderTarget* surface, Vec from, Vec end, float zoom) {
	// (tied at the middle, and lost behind its rim: drawn to the edge nearest
	// the hand)
	const float d = std::hypot(end.x, end.y), rim = (s_held.agent->getWidth() / 2.0f - 1) * zoom;
	if (d <= rim)
		return;
	const Vec tip{end.x * (d - rim) / d, end.y * (d - rim) / d};
	if (from.x + std::max(0.0f, tip.x) < -40 || from.x + std::min(0.0f, tip.x) > (float)surface->getWidth() + 40)
		return;
	const float hang = sag(s_held.length, d / zoom) * zoom;
	const int parts = hang > 0 ? 12 : 1;
	auto at = [&](int i) {
		const float t = (float)i / parts;
		// (it hangs below a line across, and curls about one straight down)
		const float across = std::fabs(tip.x) / d;
		return Vec{from.x + tip.x * t + hang * 0.35f * (1 - across) * std::sin(6.2832f * t), from.y + tip.y * t + hang * across * 4 * t * (1 - t)};
	};
	for (int i = 0; i < parts; i++) {
		const Vec p = at(i), q = at(i + 1);
		surface->renderLine((int)p.x + 1, (int)p.y, (int)q.x + 1, (int)q.y, Color{40, 32, 26, 0xff});
		surface->renderLine((int)p.x, (int)p.y, (int)q.x, (int)q.y, Color{236, 226, 198, 0xff});
	}
}

// from the hand to where the yo-yo is drawn now; false if there is none to draw
bool drawnEnd(float g, Vec& end) {
	Agent* a = s_held.agent ? s_held.agent.get() : nullptr;
	if (!a || !dangling(a) || !a->visible)
		return false;
	int gx, gy;
	glide(a, g, gx, gy);
	end = fromHand(a);
	end.x += (float)gx;
	end.y += (float)gy;
	return true;
}

} // namespace

void drawString(RenderTarget* surface, int adjustx, int adjusty, int worldwidth, float g) {
	Vec end;
	if (!drawnEnd(g, end))
		return;
	const Vec f = fingertip();
	for (int pass = -1; pass <= 1; pass++)
		if (pass == 0 || worldwidth != 0)
			drawFrom(surface, {f.x - adjustx + pass * worldwidth, f.y - adjusty}, end, 1);
}

void drawStringZoomed(RenderTarget* surface, float handx, float handy, float zoom, float g) {
	Vec end;
	if (!drawnEnd(g, end))
		return;
	// (the hand is drawn at its usual size about its pointing finger, so the
	// fingertip the string hangs from is not where the zoom would have it)
	PointerAgent* hand = world.hand();
	const Vec f = fingertip(), off{f.x - hand->pointerX(), f.y - hand->pointerY()};
	const Vec from{handx * zoom + off.x, handy * zoom + off.y};
	const Vec to{(handx + off.x + end.x) * zoom, (handy + off.y + end.y) * zoom};
	drawFrom(surface, from, {to.x - from.x, to.y - from.y}, zoom);
}

} // namespace Yoyo
