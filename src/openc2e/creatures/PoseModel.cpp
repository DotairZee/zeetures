// The Breed Builder's posed body. See PoseModel.h.

#include "PoseModel.h"

#include "Flight.h"
#include "FlightPhysics.h"
#include "FlyPoses.h"
#include "Hopping.h"
#include "Map.h"
#include "MetaRoom.h"
#include "SkeletalCreature.h"
#include "SwimPhysics.h"
#include "World.h"
#include "fileformats/ImageUtils.h"
#include "imageManager.h"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace FlyPoses;

// (family 0: nothing that looks for creatures could take it for one; it is
// never given to the world, so nothing does. Nor is it in the world's drawing
// and clicking lists, which every part joins as it is made: it stood in the
// world's upper left corner, and when the view came there while the Breed
// Builder was open, drawing it crashed the game. A playtester, 2027-01-02)
class PoseModel::Body : public SkeletalCreature {
  public:
	Body()
		: SkeletalCreature(0) {
		((CompoundPart*)skeleton)->zapZOrder();
		posedirection = 0;
		width = height = adjustx = adjusty = 0;
		oldfootx = oldfooty = lastgoodfootx = lastgoodfooty = 0;
		downfoot_left = true;
		std::fill(pose, pose + 17, 0u);
		std::fill(partx, partx + 17, 0);
		std::fill(party, party + 17, 0);
	}
	static attFile jointsOf(const std::vector<std::vector<std::pair<int, int>>>& lines, size_t from = 0) {
		attFile a;
		a.nolines = (unsigned int)std::min<size_t>(10, lines.size() - from);
		for (unsigned int l = 0; l < a.nolines; l++) {
			auto& line = lines[from + l];
			const size_t n = std::min<size_t>(6, line.size());
			a.noattachments[l] = (unsigned int)n * 2;
			for (size_t k = 0; k < n; k++) {
				a.attachments[l][k * 2] = (unsigned int)std::max(0, line[k].first);
				a.attachments[l][k * 2 + 1] = (unsigned int)std::max(0, line[k].second);
			}
		}
		return a;
	}
	void take(const std::array<Part, 14>& parts) {
		for (int i = 0; i < 14; i++) {
			images[i] = imageManager::fromFrames("posed", parts[i].frames);
			att[i] = jointsOf(parts[i].joints);
		}
		std::vector<BreedTraits::FlightPictures> open;
		for (size_t k = 0; k + 10 <= std::min(parts[0].flightFrames.size(), parts[0].flightJoints.size()); k += 10)
			open.push_back({imageManager::fromFrames("posed", std::vector<Image>(parts[0].flightFrames.begin() + (std::ptrdiff_t)k, parts[0].flightFrames.begin() + (std::ptrdiff_t)k + 10)), jointsOf(parts[0].flightJoints, k)});
		addFlightPictures(open, 1);
		air.style = flightAt ? Flight::BODY_WINGS : Flight::NONE;
		swimFramesMade = false;
		makeSwimFrames(); // (now, not at the first pose off the ground: it puts other pictures in place of these, and Drawn::image points at them)
		std::fill(pose, pose + 17, 0u);
		calculated = false;
	}
	void home() { // (each pose from the same place: it never wanders)
		x = y = 0;
		calculated = false;
	}
	void flyTo(int which) {
		home();
		air.poseKey = -1;
		setFlyPose(which, true, 0);
	}
	// the wings on its body: held in one position, or beating (film)
	int wingsHeld = 0;
	double beatTicks = 0;
	void beatAs(int beat) { wingsHeld = -1, beatSpeed = beat; }
	unsigned int wingsAt(int part, unsigned int row, int& dx, int& dy) const {
		if (wingsHeld < 0 || !flightRow(part, row) || !flightAt)
			return beatingFrame(part, row, beatTicks, dx, dy);
		const unsigned int k = row - FLIGHT_ROW + 10 * std::min((unsigned int)wingsHeld, wingPositions - 1);
		dx = wingShift[k][0], dy = wingShift[k][1];
		return flightAt + k;
	}
	std::vector<Drawn> show() {
		std::vector<Drawn> out;
		unsigned int buf[17];
		const unsigned int* order = drawOrder(buf);
		for (int j = 0; j < 17; j++) {
			const int i = (int)order[j];
			if (i >= 14 || !images[i])
				continue;
			int dx, dy;
			const unsigned int f = wingsAt(i, pose[i], dx, dy);
			if (f >= images[i]->numframes())
				continue;
			const int px = partx[i] + adjustx, py = party[i] + adjusty;
			out.push_back({i, f, 0, &images[i]->getImageForFrame(f), px + dx, py + dy, px + (int)att[i].attachments[pose[i]][0], py + (int)att[i].attachments[pose[i]][1]});
		}
		return out;
	}
	// put down on their feet, facing right (as the game leaves a creature that
	// has climbed out or landed)
	void stand() {
		swim.on = false;
		calculated = false;
		air.poseKey = -1, air.poseTicks = 0;
		setPose("2" + std::string(14, '1'));
	}
	// and as they stand of themselves, a moment later
	void rest(const std::string& how) {
		stand();
		if (how.size() == 15)
			setPose(how);
	}
	// from the middle of the body to the soles of the feet, as they are (put
	// down, as stopSwimming and stopFlying put them on a floor), and to the
	// foot they stand on, across
	float soles(float* across = nullptr) {
		float mx = 0, my = 0;
		bodyMiddle(mx, my);
		const int foot = attachmentY(11, 1) > attachmentY(12, 1) ? 11 : 12;
		if (across)
			*across = (float)attachmentX(foot, 1) + x - mx;
		return 1 + (float)attachmentY(foot, 1) + y - my;
	}
	void swimTo(bool surface, int frame, float pitch, int climb) {
		home();
		setSwimPose(surface, frame, pitch, true, climb);
	}
	// flying: to a pose, eased into over so many ticks, at tick t
	void flyOn(int which, int ticks, int t) {
		const int before = air.poseKey;
		setFlyPose(which, true, ticks);
		if (air.poseKey != before)
			posedAt = t;
	}
	// hopping: to a pose, over one tick (nextStepIn, setHopPose)
	void hopOn(int which, bool leftLeads, int t) {
		makeSwimFrames(); // (which way each picture points: flyingBetween)
		home();
		std::copy(pose, pose + 14, air.from);
		hop.east = true, hop.leftLeads = leftLeads;
		setHopPose(which);
		air.wingsSnap = false, air.poseKey = -1, air.poseTicks = 1;
		posedAt = t;
	}
	// the middle of the body over the floor when the lower foot is on it, and
	// how far ahead of the middle a foot is (0 left, 1 right)
	float standsAt(int which, bool leftLeads) {
		hop.east = true, hop.leftLeads = leftLeads;
		return 1 + hopHeight(which);
	}
	float ahead(int foot) {
		float mx = 0, my = 0;
		bodyMiddle(mx, my);
		return (float)attachmentX(11 + foot, 1) + x - mx;
	}
	int footDown() { return attachmentY(12, 1) < attachmentY(11, 1) ? 0 : 1; }
	float leg() const { // (as hopStart measures it)
		float sum = 0;
		for (int part : {2, 7, 11}) {
			auto& a = att[part].attachments[1];
			sum += std::hypot((float)(int)a[2] - (float)(int)a[0], (float)(int)a[3] - (float)(int)a[1]);
		}
		return sum;
	}
	// it as it is drawn `f` of the way (0-1) through tick t: `flying`,
	// between two poses
	Film::Moment drawnAt(int t, float f, bool flying, std::map<std::tuple<int, unsigned int, int>, std::pair<Image, int>>& turned) {
		Film::Moment m;
		beatTicks = t + f;
		const float share = !flying || air.poseTicks <= 0 ? 1.0f : std::clamp((t - posedAt + f) / air.poseTicks, 0.0f, 1.0f);
		if (share >= 1.0f) {
			m.parts = show();
			bodyMiddle(m.midX, m.midY);
			m.midX -= x, m.midY -= y;
			return m;
		}
		std::vector<PartBetween> parts;
		flyingBetween(share, 0, 0, parts);
		for (auto& p : parts) {
			int dx, dy;
			const unsigned int frame = wingsAt(p.part, p.row, dx, dy);
			if (frame >= images[p.part]->numframes())
				continue;
			const Image* image = &images[p.part]->getImageForFrame(frame);
			int cx = p.cx - dx, cy = p.cy - dy;
			if (p.step) {
				auto& [made, radius] = turned[{p.part, frame, p.step}];
				if (!made.width)
					made = ImageUtils::Turn(*image, cx, cy, p.step * TURN_STEP, radius);
				image = &made, cx = cy = radius;
			}
			m.parts.push_back({p.part, frame, p.step, image, p.sx - cx, p.sy - cy, p.sx, p.sy});
		}
		return m;
	}

  private:
	int posedAt = 0;
};

PoseModel::PoseModel() = default;
PoseModel::~PoseModel() = default;

bool PoseModel::setParts(const std::array<Part, 14>& parts) {
	body.reset();
	turned.clear();
	if (!world.map || !world.map->getFallbackMetaroom())
		return false;
	for (auto& p : parts)
		if (p.frames.size() < 10 || p.joints.size() < 10)
			return false;
	body = std::make_unique<Body>();
	body->take(parts);
	return true;
}

std::vector<PoseModel::Drawn> PoseModel::drawn() {
	return body ? body->show() : std::vector<Drawn>();
}

std::vector<PoseModel::Drawn> PoseModel::swim(bool surface, int frame, float pitch, int climb) {
	if (body) {
		body->home();
		body->setSwimPose(surface, frame, pitch, true, climb);
	}
	return drawn();
}

std::vector<PoseModel::Drawn> PoseModel::fly(int pose, int wings) {
	if (body)
		body->wingsHeld = wings, body->flyTo(pose);
	return drawn();
}

std::vector<PoseModel::Drawn> PoseModel::hop(int pose, bool leftLeads) {
	if (body)
		body->hopOn(pose, leftLeads, 0);
	return drawn();
}

int PoseModel::cycleLength(bool surface) {
	return SkeletalCreature::swimCycleLength(surface);
}

// ---- moving ----

static FlightPhysics::Flier flierOf(const PoseModel::Mover& who) {
	return FlightPhysics::flier(who.power, 1, who.stage, SkeletalCreature::stagePace(who.stage));
}

bool PoseModel::fliesFast(const Mover& who) {
	return who.style == Flight::BODY_WINGS || !FlightPhysics::slowly(FlightPhysics::LEVEL_SPEED * FlightPhysics::pace(flierOf(who), 1), true);
}

namespace {
// One hop, tick by tick, as hopStart and hopTick go through it (Hops.cpp):
// posed, then its ticks on the ground at the walking pace, then in the air.
struct OneHop {
	const Hopping::Shape* shape;
	float pace;
	int airTicks = 0;
	int stage = -1, ticks = 0, at = 0, pose = 0;
	bool inAir = false;
	float credit = 0;
	OneHop(int kind, float pace)
		: shape(&Hopping::shape(kind)), pace(std::clamp(pace, 0.2f, 2.0f)) {
		for (auto& a : shape->air)
			airTicks += a.second;
	}
	bool over() const { return inAir && at == airTicks; }
	void next() {
		if (stage < 0) {
			stage = 0, pose = shape->ground[0].first;
			return;
		}
		if (!inAir) {
			credit += pace;
			if (credit < 1)
				return;
			credit = std::min(credit - 1, 1.0f);
			if (++ticks < shape->ground[stage].second)
				return;
			ticks = 0;
			if (++stage < (int)shape->ground.size()) {
				pose = shape->ground[stage].first;
				return;
			}
			inAir = true, stage = 0;
		}
		at++;
		pose = shape->air[stage].first;
		if (++ticks >= shape->air[stage].second && stage + 1 < (int)shape->air.size())
			stage++, ticks = 0;
	}
};
} // namespace

// Each move is a step taken every tick, as the game takes it (swimTick,
// diveTick, climbTick, flyTick), first run in until it goes steadily if it
// goes round and round. It is drawn gliding from where it was at the tick
// before, as swimGlide draws it.
PoseModel::Film PoseModel::film(Move move, const Mover& who, int rate) {
	using namespace FlightPhysics;
	Film film;
	if (!body)
		return film;
	body->beatAs(who.wingBeat);
	const bool smooth = rate > 5;
	const float perTick = smooth ? std::clamp(rate / 10.0f, 1.0f, 6.0f) : 1.0f;
	const float agePace = SkeletalCreature::stagePace(who.stage);
	const bool glides = who.style == Flight::BODY_WINGS, beats = who.style == Flight::ARM_WINGS;
	const float pace = FlightPhysics::pace(flierOf(who), 1);
	constexpr float PI = 3.14159265f, TICK = 0.1f; // (C2: ten a second)
	constexpr float DIVING = 45; // degrees

	int ticks = 0, runIn = 0;
	bool flying = false;
	float x = 0, y = 0, vx = 0, vy = 0;
	float bend = 0; // (a hop's arc within a tick: Hops.cpp's liftBend)
	std::function<void(int)> step; // tick t (from -runIn on)

	SwimPhysics::Climb climb;
	// put down, and a moment later at rest on that same foot
	constexpr int PUT_DOWN = 2;
	float putAcross, restAcross;
	body->home(), body->stand();
	const float soles = body->soles(&putAcross);
	body->home(), body->rest(who.rest);
	const float restSoles = body->soles(&restAcross), restBy = putAcross - restAcross;

	if (move == PADDLE) {
		// (eight ticks round, and a ripple every six)
		ticks = 24, runIn = 48;
		film.hasSurface = true;
		step = [&](int t) {
			SwimPhysics::Body b{y, 0, vx};
			SwimPhysics::stepAcross(b, 1, agePace);
			vx = b.vx, x += vx;
			if (t >= 0 && t % 6 == 0)
				film.ripples.push_back({t * TICK, x, 0.8f});
			body->swimTo(true, SwimPhysics::paddleFrame((unsigned int)(t + runIn), true), 0, 0);
		};
	} else if (move == STROKE || move == DIVE) {
		ticks = 10, runIn = 40;
		const float pitch = move == DIVE ? DIVING : 0;
		step = [&, pitch](int t) {
			const int frame = SwimPhysics::strokeFrame((unsigned int)(t + runIn));
			// (it floats up a little as it goes, and steers against it: left out)
			vx += (SwimPhysics::UNDER_SPEED * agePace * SwimPhysics::strokeSurge(frame % 5) - vx) * SwimPhysics::DIVE_EASE;
			x += vx * std::cos(pitch * PI / 180), y += vx * std::sin(pitch * PI / 180);
			body->swimTo(false, frame, pitch, 0);
		};
	} else if (move == HAUL_OUT || move == HOP_OUT) {
		// paddling up to a ledge, out, and standing on it a while
		constexpr int COMING = 12, STANDING = 14;
		const bool hop = move == HOP_OUT;
		const int out = hop ? SwimPhysics::HOP_CROUCH_TICKS + SwimPhysics::HOP_ARC_TICKS : SwimPhysics::GRAB_TICKS + SwimPhysics::PULL_TICKS + SwimPhysics::KNEE_TICKS;
		ticks = COMING + out + STANDING, ticks += ticks % 2;
		film.cut = true;
		film.hasSurface = film.hasGround = true;
		climb = SwimPhysics::climbOnto(0, 0, SwimPhysics::HALF_WIDTH, 1, -26);
		film.ground = climb.floorY, film.edge = SwimPhysics::HALF_WIDTH + 2;
		film.ripples = {{0, -COMING * SwimPhysics::PADDLE_SPEED * agePace, 0.8f}, {6 * TICK, -(COMING - 6) * SwimPhysics::PADDLE_SPEED * agePace, 0.8f}, {COMING * TICK, 0, 0.9f}};
		x = -COMING * SwimPhysics::PADDLE_SPEED * agePace;
		step = [&, hop, out](int t) {
			if (t < COMING) {
				x = -(COMING - 1 - t) * SwimPhysics::PADDLE_SPEED * agePace;
				body->swimTo(true, SwimPhysics::paddleFrame((unsigned int)t, true), 0, 0);
			} else if (t < COMING + out - 1) {
				const auto s = hop ? SwimPhysics::hopOut(climb, t - COMING + 1) : SwimPhysics::haulOut(climb, t - COMING + 1);
				body->swimTo(true, 0, s.tip, s.pose);
				x = s.x, y = s.y;
			} else { // (its last tick: standing)
				const bool resting = t >= COMING + out - 1 + PUT_DOWN;
				body->home();
				resting ? body->rest(who.rest) : body->stand();
				x = climb.standX + (resting ? restBy : 0), y = climb.floorY - (resting ? restSoles : soles);
			}
		};
	} else if (move == LITTLE_HOPS || move == FROG_LEAPS || move == BOUNDS) {
		// Two with one leg ahead, two with the other (the game changes them
		// now and then), none cut short, along a level floor at y 0
		flying = true; // (drawn between two poses as in the air)
		const int kind = move - LITTLE_HOPS;
		constexpr int HOPS = 4;
		OneHop count(kind, agePace);
		int each = 0; // (ticks a hop)
		while (!count.over())
			count.next(), each++;
		ticks = runIn = HOPS * each;
		film.hasGround = true;
		const Hopping::Shape& s = Hopping::shape(kind);
		const float by = Hopping::sizeOf(body->leg()) * Hopping::vigor(who.spring, who.stage);
		const float length = s.length * by, high = s.high * by;
		int foot = -1;
		float was = 0; // (the foot that is down, and how far ahead of the middle it was)
		step = [&, h = count, n = 0, kind, length, high, foot, was](int t) mutable {
			if (h.over())
				h = OneHop(kind, agePace), n++;
			const bool left = n / 2 % 2 == 0;
			h.next();
			body->hopOn(h.pose, left, t);
			bend = 0;
			if (!h.inAir) { // (the foot on the ground stays where it is)
				if (foot >= 0)
					x += was - body->ahead(foot);
				y = -body->standsAt(h.pose, left);
			} else {
				const float u = (float)h.at / h.airTicks;
				const float stands = body->standsAt(h.shape->ground.back().first, left) * (1 - u) + body->standsAt(h.shape->air.back().first, left) * u;
				x += length / h.airTicks;
				y = -stands - Hopping::arc(high, u);
				bend = 4 * high / (float)(h.airTicks * h.airTicks);
			}
			foot = body->footDown(), was = body->ahead(foot);
		};
	} else {
		flying = true;
		Aloft doing;
		doing.glides = glides, doing.beats = beats;
		auto pose = [&, doing](Aloft a, int t) {
			a.glides = doing.glides, a.beats = doing.beats;
			float surge;
			const int p = FlyPoses::poseFor(a, surge);
			body->flyOn(p, FlyPoses::easeTicks(p, glides), t);
			return surge;
		};
		if (move == UP_AND_DOWN) {
			// standing, crouching, climbing to a hover (not on wings on the
			// body, which would glide on), coming down, landing, standing
			struct {
				int phase = 0, count = 0, beatFrom = 0, since = 0;
			} f;
			const float rise = std::max(20.0f, (glides ? 50.0f : 45.0f) * (who.power >= 1 ? 1.0f : 0.8f) * FlightPhysics::hop(flierOf(who)));
			const float floor = 0, standY = floor - soles, topY = standY - rise;
			film.hasGround = true;
			film.ground = floor;
			x = 0, y = floor - restSoles;
			step = [&, f, standY, topY, floor, pose](int t) mutable {
				auto sail = [&](float ty, bool descending, bool hovering) {
					Aloft a;
					const float dy = ty - y, d = std::fabs(dy);
					a.t = (unsigned int)(t - f.since), a.beat = (unsigned int)(t - f.beatFrom);
					a.sinking = dy > 0, a.climbing = dy < -4, a.hovering = hovering, a.descending = descending, a.left = d;
					const float surge = pose(a, t);
					const float speed = (dy < 0 ? CLIMB_SPEED : SINK_SPEED) * pace * std::clamp(d / 22.0f, 0.35f, 1.0f);
					vy += ((d > 0.5f && !hovering ? (dy < 0 ? -speed : speed) : 0) - vy) * EASE;
					y += vy * surge + (hovering ? 0.7f * std::sin(a.t * 0.35f) : 0);
				};
				switch (f.phase) {
					case 0:
						if (++f.count > 8)
							f = {1, 0, t, t}, y = standY;
						else
							break;
						[[fallthrough]];
					case 1:
						body->flyOn(CROUCH, 2, t);
						if (++f.count >= CROUCH_TICKS)
							f.phase = 2, f.count = 0, f.beatFrom = t;
						break;
					case 2:
						if (y > topY + 3) {
							sail(topY, false, false);
							break;
						}
						f.phase = 3, f.count = 0;
						[[fallthrough]];
					case 3:
						if (!glides && ++f.count < HOVER_TICKS) {
							sail(topY, false, true);
							break;
						}
						f.phase = 4, f.beatFrom = t;
						[[fallthrough]];
					case 4:
						sail(standY, true, false);
						if (y >= standY - 5)
							f.phase = 5, f.count = 0;
						break;
					case 5:
						body->flyOn(CROUCH, 2, t);
						y += (floor - soles + 4 - y) * 0.5f;
						if (++f.count < LAND_TICKS)
							break;
						f.phase = 6, f.count = 0;
						[[fallthrough]];
					default:
						if (++f.count == 1)
							body->home(), body->stand(), y = standY, vy = 0;
						else if (f.count == 1 + PUT_DOWN)
							body->home(), body->rest(who.rest), x = restBy, y = floor - restSoles;
						if (f.count >= 6)
							ticks = std::min(ticks, t + 1 + (t + 1) % 2);
				}
			};
			ticks = 400; // (at most: it says when it is done)
		} else {
			// round and round: the ticks its poses (and a hover's bob) take
			ticks = move == HOVER ? (beats ? 90 : 18) : move == RISE ? 26 : move == SLOWLY ? (beats ? 14 : 20) : glides ? 40 : beats ? 8 : 10;
			runIn = 2 * ticks;
			const float up = move == RISE ? 1.0f : move == CLIMB ? 0.5f : 0.0f; // (the way it goes: a slope of 30 degrees)
			const float along = move == RISE || move == HOVER ? 0.0f : move == CLIMB ? 0.866f : move == ALONG && glides ? 0.97f : 1.0f;
			const float down = move == ALONG && glides ? 0.24f : 0.0f;
			const float speed = move == HOVER ? 0 : move == RISE ? CLIMB_SPEED * pace : move == SLOWLY ? std::min(LEVEL_SPEED * pace, SLOW_BELOW) : (glides ? GLIDE_SPEED : LEVEL_SPEED) * pace;
			step = [&, up, along, down, speed, pose](int t) {
				Aloft a;
				a.t = a.beat = (unsigned int)(t + runIn);
				a.upright = move == HOVER || move == RISE, a.hovering = move == HOVER;
				a.drifting = move == SLOWLY, a.climbing = move == RISE || move == CLIMB;
				a.onWing = move == ALONG && glides;
				const float surge = pose(a, t);
				x += speed * along * surge, y += speed * (down - up) * surge;
				if (move == HOVER)
					y += 0.7f * (std::sin(a.t * 2 * PI / 18)); // (a gentle bob, about 0.35 a tick: here just so, to come round)
			};
		}
	}

	int drawnTo = 0; // moments so far
	float beganX = 0, beganY = 0, wasX = x, wasY = y;
	for (int t = -runIn; t < ticks; t++) {
		wasX = x, wasY = y;
		if (t == 0)
			beganX = x, beganY = y;
		step(t);
		if (t == 0 && film.cut)
			wasX = x, wasY = y;
		for (; t >= 0 && drawnTo < (t + 1) * perTick - 1e-4f; drawnTo++) {
			const float f = smooth ? std::clamp(drawnTo / perTick - t, 0.0f, 1.0f) : 1.0f;
			film.moments.push_back(body->drawnAt(t, smooth ? f : 1.0f, flying && smooth, turned));
			auto& m = film.moments.back();
			m.x = wasX + (x - wasX) * f, m.y = wasY + (y - wasY) * f - bend * f * (1 - f);
		}
	}
	film.seconds = ticks * TICK;
	if (!film.cut && (!film.hasGround || move >= LITTLE_HOPS))
		film.goneX = x - beganX, film.goneY = move == HOVER || move >= LITTLE_HOPS ? 0 : y - beganY;
	return film;
}
