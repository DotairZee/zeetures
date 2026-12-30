/*
 *  PointerAgent.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Tue Aug 30 2005.
 *  Copyright (c) 2005 Alyssa Milburn. All rights reserved.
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
 *
 */

#include "PointerAgent.h"
#include "creatures/Achievements.h"
#include "creatures/Experiments.h"
#include "common/devenv.h"
#include "openc2eimgui/WordPicker.h"

#include "Camera.h"
#include "ClipRecorder.h"
#include "DullPart.h"
#include "SpritePart.h"
#include "Engine.h"
#include "HandMovable.h"
#include "Yoyo.h"
#include "ObjectLocks.h"
#include "openc2eimgui/LockMenu.h"

#include <cmath>
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "World.h"
#include "historyManager.h"
#include "caosVM.h"
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "Scriptorium.h"
#include "creatures/SkeletalCreature.h"

#include <algorithm>
#include "creatures/HandWave.h"
#include "creatures/CreatureSpeech.h"

#include <cassert>
#include <climits>
#include <fmt/core.h>
#include <memory>

// TODO: change imagecount?
PointerAgent::PointerAgent(std::string spritefile)
	: SimpleAgent(2, 1, 1, INT_MAX, spritefile, 0, 0) {
	name = "hand";
	handle_events = true;
	holdingWire = 0;
	wireOriginID = 0;

	overlay = NULL;
	overlayTimer = 0;

	hotspotx = 0;
	hotspoty = 0;
}

// the push hand: a short hop sideways (dir 1 east, -1 west)
void shoveCreature(Agent* a, int dir) {
	if (auto* sc = dynamic_cast<SkeletalCreature*>(a))
		sc->shove(dir);
}

// The hand's shove, as real C2 plays it (watched 2026-11-11, poses read
// over DDE about six times a second while the owner pushed a grendel): a
// shove west, the hand pressing on the creature's right, is frames 8, 9, 8
// of the hand sprite, about half a second, then the usual pointer. A shove
// east has its own drawing: frames 10, 11, 12, the hand turning up to press
// on the creature's left (owner, 2026-11-13: C2's push hand has different
// animations for pushing right and left). (The DDE readings showed frames
// 1-2 for a shove east, the finger's click, and for a while a shove east
// here was the west shove mirrored; frames 10-12 are the hand sprite's
// pressing-east drawings, used nowhere else.)
std::function<void(Agent*)> PointerAgent::pickNext;

void PointerAgent::playShove(int dir) {
	auto* sp = dynamic_cast<SpritePart*>(part(0));
	if (engine.version != 2 || !sp)
		return;
	if (pushAnimAt >= pushAnim.size())
		prePushPose = sp->getPose();
	if (dir > 0)
		pushAnim = {10, 10, 11, 11, 12, 12, 11, 11};
	else
		pushAnim = {8, 8, 9, 9, 8, 8};
	draw_mirrored = false;
	pushAnimAt = 0;
	sp->setPose(pushAnim[0]);
}

void PointerAgent::finishInit() {
	Agent::finishInit();

	// float relative to main camera
	// TODO: this seems hard-coded in DS (pointer attr is 0)
	attr = attr & 32;
	floatSetup();
}

void PointerAgent::carry(AgentRef a) {
	// a fixed object the setting lets the hand move (HandMovable.h): held
	// by where it was grabbed (gripped at the click, rightClick), not by
	// its picture's corner, so a large machine does not jump to the hand
	if (a && HandMovable::movable(a.get()) && !HandMovable::gripped(a.get()))
		HandMovable::grip(this, a.get());
	Agent::carry(a);

	int eve;
	if (engine.version < 3)
		eve = 53;
	else
		eve = 104;
	firePointerScript(eve, a); // Pointer Pickup
}

// how far into the floor an object stands whose picture is meant to go a
// little into the ground (0: on the floor line)
float SinksInto(const Agent* a) {
	static const struct {
		int f, g, s;
		float depth;
	} sinks[] = {
		{2, 8, 480, 3}, // Baby's Milk (art/sprites/objects/Baby's Milk.cob: MVTO 4938 777, 3 px into the soil)
	};
	for (auto& k : sinks)
		if (a->family == k.f && a->genus == k.g && (int)a->species == k.s)
			return k.depth;
	return 0;
}

// C2: something the hand lets go of is settled where it fits: below a room's
// floor, on the floor (unless the room takes things as they are, drop status
// 2); not fitting there (in rock, or partly outside the rooms), at the
// nearest place around that fits; and far from any room, in the nearest room,
// on its floor. So nothing the hand lets go of is lost outside the rooms.
void SettleWhereLetGo(Agent* held) {
	// (a fixed object the hand moves, HandMovable.h, settles too, though it
	// may not collide: with its gravity on, the layer tools' default, it
	// falls when let go; owner, 2026-12-06)
	const bool fixed = HandMovable::stationary(held);
	if ((!held->suffercollisions() && !fixed) || !world.map)
		return;
	// (let go in a lift or a boat, it is aboard, and stays in the cabin: set
	// down on the ground by it, it went on riding from there; Vehicle.cpp,
	// letOffStrays)
	if (held->invehicle)
		return;
	// (and it stays where it is set down: one with physics, the cheese
	// machine or the doghouse, was left to fall by itself, after its pieces
	// had been put by it in the air, so the hopper or the post hung there;
	// a playtester, 2026-12-10)
	struct AtRest {
		Agent* a;
		bool fixed;
		~AtRest() {
			if (fixed) {
				a->velx = a->vely = 0;
				a->falling = false;
			}
		}
	} atRest{held, fixed};
	float w = held->getWidth(), h = held->getHeight();
	const float x0 = held->x, y0 = held->y;
	auto report = [&](const char* how) {
		if (held->x != x0 || held->y != y0)
			fmt::print("* The hand let go of {} at {:.0f},{:.0f}: set down {} at {:.0f},{:.0f}\n", held->identify(), x0, y0, how, held->x, held->y);
	};
	// a fixed object let go close to where it stood before the hand first
	// moved it goes back exactly there (HandMovable::nearHome): Old Albia's
	// computer, incubator and projector could not be put back (a
	// playtester, 2026-12-10), the computer dropping from its counter to the
	// floor below, the projector and incubator lifted far up out of rooms
	// that do not take their whole box
	if (float hx, hy; fixed && HandMovable::nearHome(held, hx, hy)) {
		held->moveTo(hx, hy);
		report("back where it stood");
		return;
	}
	float bx = held->x + w / 2.0f;
	// (over the seam of a wrapping world, its middle is at the other end)
	if (MetaRoom* m = world.map->metaRoomAt((unsigned int)std::max(0.0f, held->x), (unsigned int)std::max(0.0f, held->y)); m && m->wraparound() && bx >= m->x() + (float)m->width())
		bx -= (float)m->width();
	std::shared_ptr<Room> r = world.map->roomAt(bx, held->y + h - 1);
	if (!r)
		r = world.map->roomAt(bx, held->y + h / 2.0f);
	// (a fixed object over a room that takes things as they are is set down
	// on its floor too: kept at rest wherever it was let go, the electric
	// gate hung in the air over the treehouses' swamp; Caitlin, 2026-12-11)
	// In rock (the walls round the gene splicer's room and the ground under it
	// and under the glass tube's mouth, among others: a playtester's
	// pictures, 2026-12-29, of toys left hanging there) nothing is left: it
	// goes to the nearest place in a real room. C2's own hand would not let go
	// there at all.
	struct OutOfRock {
		OutOfRock() { Agent::placesOutOfRock = true; }
		~OutOfRock() { Agent::placesOutOfRock = false; }
	} outOfRock;
	const bool inRock = r && !fixed && r->solidRock();
	if (r && !inRock && (r->dropstatus != 2 || fixed)) {
		float floory = r->floorYatX(bx);
		// (a fixed object the hand moves is set down on the floor below it at
		// once, with physics or not, so its pieces go with it)
		if (floory < held->y + h || fixed) {
			held->moveTo(held->x, floory - h);
			// (pushed up a little if it does not yet fit; not a fixed object
			// that does not collide, which stands anywhere, as it did at home)
			// (by at most 50 px: it was held->y - floory + h, which only fell as
			// it rose, so an object that never fit went up and up, through the
			// room's ceiling into the one above: Old Albia's projector, 164 px)
			while ((!fixed || held->suffercollisions()) && !held->validInRoomSystem() && floory - (held->y + h) < 50)
				held->moveTo(held->x, held->y - 1);
			// A fixed object stays on the floor it was let go over: where the
			// room map does not take its whole box even a little higher (as
			// at home, for many of them), on the line, and not at the nearest
			// place that takes it, which for Old Albia's incubator was 340 px
			// up, out of its room (a playtester, 2026-12-10). On the line, it
			// goes as far into the floor as it stood at home, so it does not
			// seem to hover there (HandMovable::restDepth; the playtester, of
			// the incubator and the medicine cabinet).
			if (fixed) {
				if (!held->validInRoomSystem())
					held->moveTo(held->x, floory - h);
				if (held->y == floory - h)
					held->moveTo(held->x, held->y + HandMovable::restDepth(held));
				report("on the floor");
				return;
			}
			// An object whose picture stands a little into the ground, set
			// down on the line, goes that far in, as it stood where it was
			// put (owner, 2026-12-19, of Baby's Milk: it is "to sit lower on
			// the ground by default ... so if it is picked up and dropped, it
			// rests lower than it does now"). One let go above the line
			// falls onto it, and goes in when it lies still
			// (Agent::physicsTickC2).
			if (const float sink = SinksInto(held); sink > 0 && held->y == floory - h && held->validInRoomSystem()) {
				held->moveTo(held->x, std::ceil(floory + sink) - h);
				report("on the floor");
				return;
			}
		}
	}
	if (!inRock && held->validInRoomSystem()) {
		report("on the floor");
		return;
	}
	if (held->tryMoveToPlaceAround(held->x, held->y)) {
		// (not in the earth under that room's floor line: a pot let go under
		// the willow garden stayed there, 2026-12-29)
		const float mx = held->x + w / 2.0f;
		if (auto in = world.map->roomAt(mx, held->y + h - 1); in && !fixed && in->type != 2 && in->floorvalue == 0 && !in->floorpoints.empty())
			if (const float line = in->floorYatX(mx); held->y + h > line + 1 && held->validInRoomSystem(Point(held->x, line - h), w, h, held->perm))
				held->moveTo(held->x, line - h);
		report("at the nearest place it fits");
		return;
	}
	// far from any room: the nearest one (by its box), on its floor
	std::shared_ptr<Room> best;
	float bestd = 0, bestx = 0;
	float cy = held->y + h / 2.0f;
	for (auto& rm : world.map->getRooms()) {
		if (!rm || rm->x_right - rm->x_left < w || rm->solidRock())
			continue;
		float x = std::clamp(bx, (float)rm->x_left + w / 2.0f, (float)rm->x_right - w / 2.0f);
		float top = std::min(rm->y_left_ceiling, rm->y_right_ceiling), bottom = std::max(rm->y_left_floor, rm->y_right_floor);
		float y = std::clamp(cy, top, bottom);
		float d = (x - bx) * (x - bx) + (y - cy) * (y - cy);
		if (!best || d < bestd) {
			best = rm;
			bestd = d;
			bestx = x;
		}
	}
	if (!best)
		return;
	float fx = bestx - w / 2.0f, fy = best->floorYatX(bestx) - h;
	if (held->validInRoomSystem(Point(fx, fy), w, h, held->perm))
		held->moveTo(fx, fy);
	else
		held->tryMoveToPlaceAround(fx, fy);
	report(fmt::format("in the nearest room, {},", best->id).c_str());
}

void PointerAgent::adjustCarried(float xoffset, float yoffset) {
	if (carrying && HandMovable::gripped(carrying.get())) {
		HandMovable::follow(this, carrying.get());
		return;
	}
	if (carrying && Yoyo::is(carrying.get()))
		return; // (it hangs on its string: Yoyo.h)
	Agent::adjustCarried(xoffset, yoffset);
}

void PointerAgent::drop(AgentRef a) {
	Agent::drop(a);
	// (unless its gravity is off with the layer tools: then it stays exactly
	// where it is let go)
	if (engine.version == 2 && a && !HandMovable::staysPut(a.get()))
		SettleWhereLetGo(a.get());
	if (a)
		HandMovable::letGo(a.get()); // (its pieces join it where it settled; the move kept for the save)

	// Hand-feeding (C2; owner, 2026-11-11): food dropped on an unconscious
	// creature is eaten for it: the food's own eat script (event 12) runs
	// as if the creature had eaten it, so a starving creature can be brought
	// round
	if (engine.version == 2 && a) {
		Agent* food = a.get();
		bool edible = world.scriptorium->getScript(food->family, food->genus, food->species, 12) != nullptr;
		if (edible)
			for (auto& other : world.agents) {
				auto* ca = other ? dynamic_cast<CreatureAgent*>(other.get()) : nullptr;
				auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
				if (!oc || !oc->isUnconscious() || !oc->isAlive())
					continue;
				bool overlap = food->x < other->x + other->getWidth() && food->x + food->getWidth() > other->x &&
							   food->y < other->y + other->getHeight() && food->y + food->getHeight() > other->y;
				if (overlap) {
					food->queueScript(12, AgentRef(other));
					fmt::print("* Hand-fed {} to an unconscious creature\n", food->identify());
					Achievements::note("hand_to_mouth", world.history->findMoniker(AgentRef(other)));
					break;
				}
			}
	}

	int eve;
	if (engine.version < 3)
		eve = 54;
	else
		eve = 105;
	firePointerScript(eve, a); // Pointer Drop
}

// TODO: this should have a queueScript equiv too
void PointerAgent::firePointerScript(unsigned short event, Agent* src) {
	assert(src); // TODO: I /think/ this should only be called by the engine..
	std::shared_ptr<script> s = src->findScript(event);
	if (!s && engine.version < 3) { // TODO: are we sure this doesn't apply to c2e?
		s = findScript(event); // TODO: we should make sure this actually belongs to the pointer agent and isn't a fallback, maybe
	}
	if (!s)
		return;
	if (!vm)
		vm = world.getVM(this);
	if (vm->fireScript(s, false, src)) { // TODO: should FROM be src?
		vm->setTarg(this);
		zotstack();
	}
}

void PointerAgent::physicsTick() {
	// TODO: this is a hack, which does nothing, because we set a velocity in main() but also move the cursor manually
}

void PointerAgent::tick() {
	// the Pointer toolbar's invisible hand (C1/C2): drawn see-through, as C2
	// draws it, while creatures can't see it
	if (engine.version <= 2)
		if (auto* sp = dynamic_cast<SpritePart*>(part(0)))
			sp->setStippled(world.handInvisible);
	if (!paused) {
		int x = pointerX(), y = pointerY();
		CompoundPart* a = world.partAt(x, y);
		Agent* parent = 0;

		// work out what the old part was, if it hasn't disappeared from under us
		// TODO: what if the old part was replaced by a new part with identical id? :(
		CompoundPart* oldpart = 0;
		if (agent_under_pointer)
			oldpart = agent_under_pointer->part(part_under_pointer);

		// handle mouse in/out events
		if (oldpart != a) {
			if (oldpart)
				oldpart->mouseOut();
			if (a)
				a->mouseIn();
		}

		// update our memory of what part we're over
		if (a) {
			part_under_pointer = a->id;
			parent = a->getParent();
		}
		agent_under_pointer = parent;

		// The push hand (C2; owner, 2026-11-11). As watched in real C2:
		// while the Pointer toolbar's push is on, the hand stays the usual
		// pointer, and over a creature it shows which way a click would
		// shove it, with the sprite's arrows (frame 14, east, to the hand's
		// right; frame 13, west, to its left), as C2 shows the angel and
		// devil. Overlay codes -4 (east) and -3 (west). A click plays the
		// shove (playShove).
		bool pushing = engine.version == 2 && world.handPush && !carrying;
		if (pushAnimAt < pushAnim.size()) {
			if (auto* sp = dynamic_cast<SpritePart*>(part(0)))
				sp->setPose(++pushAnimAt < pushAnim.size() ? pushAnim[pushAnimAt] : prePushPose);
			if (pushAnimAt >= pushAnim.size())
				draw_mirrored = false;
		}
		if (pushing) {
			int want = 0;
			// (on the body and legs only: owner, 2026-11-15)
			auto* sk = dynamic_cast<SkeletalCreature*>(parent);
			if (a && parent && dynamic_cast<CreatureAgent*>(parent) && !parent->carriedby && !parent->invehicle && (!sk || SkeletalCreature::bodyOrLeg(sk->partUnder(x, y))))
				want = x < parent->x + parent->getWidth() / 2.0f ? -4 : -3;
			// (the arrows are drawn mirrored with the hand during a mirrored
			// shove, so they take the other arrow then)
			if (want != overlayTimer || (want && !overlay) || overlayMirrored != draw_mirrored) {
				if (overlay)
					delete overlay;
				overlay = NULL;
				overlayTimer = 0;
				overlayMirrored = draw_mirrored;
				if (want) {
					overlay = new DullPart(this, 0, "syst", (want == -4) != draw_mirrored ? 14 : 13, want == -4 ? 50 : -28, 14, 1);
					overlayTimer = want;
				}
			}
			SimpleAgent::tick();
			return;
		}

		// overlay magic for c1/c2 - angel, devil, generic overlay
		// (C2: not over a creature that is not selected while the hand only
		// selects one with a click, HandTouchesSelectedOnly: the click
		// would neither praise nor punish it; owner, 2026-12-17)
		const bool signs = !(engine.version == 2 && parent && HandTouchesSelectedOnly() && world.selectedcreature.get() != parent);
		if (a && parent && dynamic_cast<SkeletalCreature*>(parent) && signs) {
			// the part under the cursor belongs to a SkeletalCreature
			int scriptid = a->handleClick(x - a->x - parent->x, y - a->y - parent->y);
			if (devenv("OPENC2E_WATCH_HAND_SIGN"))
				fmt::print("* HAND SIGN t{} at {},{}: script {} timer {}\n", world.tickcount, x, y, scriptid, overlayTimer);
			if (scriptid == 0) {
				// devil
				if (engine.version == 2) {
					if (overlayTimer != -1) { // dodgy hax. -1 is devil, -2 is angel.
						overlayTimer = -1;
						if (overlay)
							delete overlay;
						overlay = new DullPart(this, 0, "syst", 16, 32, 32, 1);
					}
				} else if (engine.version == 3) {
					if (overlayTimer != 1) {
						queueScript(117, 0, 1);
						overlayTimer = 1;
					}
				}
			} else if (scriptid == 1) {
				// angel
				if (engine.version == 2) {
					if (overlayTimer != -2) {
						overlayTimer = -2;
						if (overlay)
							delete overlay;
						overlay = new DullPart(this, 0, "syst", 15, 32, 32, 1);
					}
				} else if (engine.version == 3) {
					if (overlayTimer != 2) {
						queueScript(117, 0, 2);
						overlayTimer = 2;
					}
				}
			} else {
				// if we're over a creature and not angel/devil, and we had one before,
				// destroy the overlay. Not sure if this case ever gets hit.
				if (engine.version == 2) {
					if (overlayTimer < 0 && overlay) {
						delete overlay;
						overlay = NULL; // (it was left pointing at the deleted part)
						overlayTimer = 0;
					}
				} else if (engine.version == 3) {
					if (overlayTimer != 0) {
						queueScript(117, 0, 0);
						overlayTimer = 0;
					}
				}
			}
		} else {
			if (devenv("OPENC2E_WATCH_HAND_SIGN"))
				fmt::print("* HAND SIGN t{} at {},{}: not over a creature (part {})\n", world.tickcount, x, y, a ? a->getParent()->identify() : std::string("none"));
			if (engine.version == 2) {
				if (overlayTimer > 0) {
					overlayTimer--;
				} else if (overlay) {
					delete overlay;
					overlay = NULL;
					overlayTimer = 0;
				}
			} else if (engine.version == 3) {
				if (overlayTimer != 0) {
					queueScript(117, 0, 0);
					overlayTimer = 0;
				}
			}
		}
	}
	SimpleAgent::tick();
}

void PointerAgent::kill() {
	// pointer agent isn't killable
}

void PointerAgent::setHotspot(int x, int y) {
	hotspotx = x;
	hotspoty = y;
}

void PointerAgent::handleEvent(BackendEvent& event) {
	int x = pointerX(), y = pointerY();

	if (event.type == eventmousemove) {
		// the window shows the world at engine.zoom
		moveTo((int)std::floor(event.x / engine.zoom) + engine.camera->getX() - hotspotx, (int)std::floor(event.y / engine.zoom) + engine.camera->getY() - hotspoty);
		velx = (int)event.xrel * 4;
		vely = (int)event.yrel * 4;

		if (editAgent)
			editAgent->moveTo(pointerX(), pointerY());
		// (waved in front of creatures: creatures/HandWave.h)
		HandWave::sample((float)pointerX(), (float)pointerY());

		// middle mouse button scrolling
		if (event.button & buttonmiddle) {
			// (C1/C2: which stops following, as the wheel does)
			if (engine.version <= 2 && (event.xrel != 0 || event.yrel != 0))
				engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			engine.camera->moveTo(engine.camera->getX() - (int)std::lround(event.xrel / engine.zoom), engine.camera->getY() - (int)std::lround(event.yrel / engine.zoom), jump);
		}
	} else if (!handle_events) {
		/* mouse move events are (apparently - see eg C3 agent help) still handled with handle_events disabled, but nothing else */
		return;
	} else if (event.type == eventmousebuttondown) {
		ClipRecorder::noteWorldPress(event.button, x, y); // (Help > Record a Clip)
		if (pickNext && (event.button == buttonleft || event.button == buttonright)) {
			Agent* picked = event.button == buttonleft ? world.agentAt(x, y, true) : nullptr;
			auto f = std::move(pickNext);
			pickNext = nullptr;
			f(picked);
			return;
		}
		// the layer tools (HandMovable.h) go away at a left click outside
		// their object, or a right click on another object (the owner,
		// 2026-12-06); a right click on theirs picks it up, and they stay
		if (Agent* t = HandMovable::toolsFor(); t && !carrying) {
			bool onIt = x >= t->x && y >= t->y && x < t->x + t->getWidth() && y < t->y + t->getHeight();
			if (event.button == buttonleft ? !onIt : (event.button == buttonright && !onIt && world.agentAt(x, y, false, false)))
				HandMovable::hideTools();
		}
		// do our custom handling
		if (event.button == buttonleft) {
			// the cryo cabinet, once the Cryolab is unlocked: shuts and
			// freezes, or opens the Cryolab (Experiments.h)
			if (engine.version == 2 && !carrying && Experiments::handClick((float)x, (float)y))
				return;
			CompoundPart* a = world.partAt(x, y, true, false, true);
			// the yo-yo in the hand: a click on nothing else lets its string
			// out, or winds it in
			if ((!a || a->getParent() == carrying.get()) && Yoyo::click())
				return;
			// C1/C2: clicking a creature selects it, also where something is
			// drawn over it (its speech bubble, what it carries, the hand's
			// typing bubble when teaching it a word; owner, 2026-11-10: a
			// click with the teach hand should select)
			if (engine.version < 3 && !(a && dynamic_cast<CreatureAgent*>(a->getParent())))
				if (Agent* c = world.creatureAt(x, y))
					world.selectCreature(AgentRef(c).lock());
			if (a) {
				Agent* parent = a->getParent();

				// C1/C2: clicking a creature selects it (the click still goes
				// on to tickle/slap as usual, unless HandTouchesSelectedOnly
				// and it was not selected). C3/DS selection is script-driven.
				bool onlySelects = false;
				if (engine.version < 3 && dynamic_cast<CreatureAgent*>(parent)) {
					onlySelects = world.selectedcreature.get() != parent && HandTouchesSelectedOnly();
					world.selectCreature(AgentRef(parent).lock());
				}

				int eve = -1;

				bool foundport = false;
				if (engine.version > 2) {
					for (std::map<unsigned int, std::shared_ptr<OutputPort> >::iterator i = parent->outports.begin();
						 i != parent->outports.end(); i++) {
						// TODO: 4 is a magic number i pulled out of nooooowhere
						if (abs(i->second->x + parent->x - x) < 4 && abs(i->second->y + parent->y - y) < 4) {
							foundport = true;
							if (holdingWire == 2) {
								parent->join(i->first, wireOriginAgent, wireOriginID);
								holdingWire = 0;
								eve = 111;
							} else if (holdingWire == 0) {
								eve = 110;
								holdingWire = 1;
								wireOriginAgent = parent;
								wireOriginID = i->first;
							}
							break;
						}
					}
					if (!foundport) {
						for (std::map<unsigned int, std::shared_ptr<InputPort> >::iterator i = parent->inports.begin();
							 i != parent->inports.end(); i++) {
							// TODO: 4 is a magic number i pulled out of nooooowhere
							if (abs(i->second->x + parent->x - x) < 4 && abs(i->second->y + parent->y - y) < 4) {
								foundport = true;
								if (holdingWire == 1) {
									if (i->second->source) {
										eve = 114;
									} else {
										wireOriginAgent->join(wireOriginID, parent, i->first);
										holdingWire = 0;
										eve = 111;
									}
								} else if (holdingWire == 0) {
									if (i->second->source) {
										eve = 112;
										holdingWire = 1;
										wireOriginAgent = i->second->source;
										wireOriginID = i->second->sourceid;
										i->second->source->outports[i->second->sourceid]->dests.remove(std::pair<AgentRef, unsigned int>(parent, i->first));
										i->second->source.clear();
									} else {
										eve = 110;
										holdingWire = 2;
										wireOriginAgent = parent;
										wireOriginID = i->first;
									}
								}
								break;
							}
						}
					}
				}

				if (!foundport) {
					if (holdingWire) {
						holdingWire = 0;
						eve = 113;
					} else {
						// the Pointer toolbar's push hand (C1/C2): a click on a
						// creature shoves it away from where the hand pressed, a
						// short hop sideways, instead of tickling or slapping it
						if (engine.version < 3 && world.handPush && dynamic_cast<CreatureAgent*>(parent) && !parent->carriedby && !parent->invehicle) {
							// on the body and legs only (owner, 2026-11-15)
							if (auto* sk = dynamic_cast<SkeletalCreature*>(parent); sk && !SkeletalCreature::bodyOrLeg(sk->partUnder(x, y)))
								return;
							int dir = x < parent->x + parent->getWidth() / 2.0f ? 1 : -1;
							shoveCreature(parent, dir);
							playShove(dir);
							return;
						}
						// if the agent isn't paused, tell it to handle a click
						// (a creature only being selected: none, so the hand
						// presses, below)
						int scriptid = onlySelects ? -1 : a->handleClick(x - a->x - parent->x, y - a->y - parent->y);
						if (scriptid != -1) {
							// fire the script
							// _p1_ is id of part for button clicks, according to Edynn code
							// TODO: should _p1_ always be set? :)
							if (!parent->paused)
								parent->queueScript(scriptid, world.hand(), (int)a->id);

							// annoyingly queueScript doesn't reliably tell us if it did anything useful.
							// TODO: work out the mess which is queueScript's return values etc
							if (!parent->findScript(scriptid))
								return;

							// fire the associated pointer script too, if necessary
							// TODO: fuzzie has no idea if this code is remotely correct
							if (engine.version < 3) {
								eve = 50;
							} else {
								eve = 101; // Pointer Activate 1
							}
							switch (scriptid) {
								case 0: eve += 2; break; // deactivate
								case 1: break; // activate 1
								case 2: eve += 1; break; // activate 2
								default: return;
							}
						}
					}
				}

				if (eve != -1)
					firePointerScript(eve, a->getParent());
				// C1/C2: a click that only selects a creature (away from its
				// head and bottom, so no pet or spank) presses, as the hand
				// does on a button, so the selection shows (owner, 2026-12-10):
				// the hand's own press (2 1 1 50), not the creature's 50,
				// which is the tickle (its pat and giggle)
				else if (engine.version < 3 && dynamic_cast<CreatureAgent*>(parent))
					firePointerScript(50, this);
			} else if (engine.version > 2) {
				if (holdingWire) {
					holdingWire = 0;
					queueScript(113, 0);
				} else {
					queueScript(116, 0); // Pointer Clicked Background
				}
			}
		} else if (event.button == buttonright) {
			if (editAgent) {
				editAgent.clear();
				return;
			}

			// (C2, paused: the hand still picks up and drops, at once, as
			// the world's script queue waits for play; the object's own
			// pickup or drop script runs when play goes on. A playtester,
			// 2026-12-04: "allow picking up of creatures and movable
			// objects while the game is paused")
			if (world.paused && engine.version != 2)
				return;
			auto send = [&](Agent* to, unsigned short event) {
				if (world.paused)
					to->fireScript(event, this, {}, {});
				else
					to->queueScript(event, this);
			};

			// picking up and dropping are implictly handled by the scripts (well,
			// messages) 4 and 5	TODO: check if this is correct behaviour, one issue
			// is that this isn't instant, another is the messages might only be
			// fired in c2e when you use MESG WRIT, in which case we'll need to
			// manually set carrying to NULL and a here, respectively - fuzzie
			if (carrying) {
				if (engine.version == 1) {
					// ensure there's a room to drop into, in C1
					MetaRoom* m = world.map->metaRoomAt(x, y);
					if (!m)
						return;
					std::shared_ptr<Room> r = m->nextFloorFromPoint(x, y);
					if (!r)
						return;

					carrying->queueScript(5, this); // drop

					return;
				}

				// C2: the hand puts anything down anywhere (owner, 2026-12-05:
				// "literally the hand should be able to drop anything
				// anywhere"); where it is let go, it is settled where it fits
				// (settleWhereLetGo, in drop). Before, the hand refused (the
				// red sign and a bleep) in rooms that allowed nothing to be
				// put down (drop status 0: the lift shafts, and all of the
				// world below the swamp, whose rooms had none), over rock, and
				// where the object's top left corner was outside the rooms.
				bool allowdrop = true;

				/* deny drops which result in agents lying outside the room system */
				if (engine.version != 2 && allowdrop && carrying->suffercollisions()) {
					allowdrop = carrying->validInRoomSystem();
				}

				if (allowdrop) {
					// (held on to: dropped at once while paused)
					std::shared_ptr<Agent> held = carrying.lock();
					send(held.get(), 5); // drop

					// TODO: is this the correct check?
					if (held->sufferphysics() && held->suffercollisions() && !HandMovable::staysPut(held.get())) {
						// TODO: do this in the pointer agent?
						held->velx = velx;
						held->vely = vely;
					}
				} else {
					if (engine.version == 2) {
						if (overlay)
							delete overlay;
						overlay = new DullPart(this, 0, "syst", 17, 0, 0, 1);
						overlayTimer = 8;

						// play 'deny drop' sound
						playAudio("excl", true, false); // TODO: should this be controlled?
					} else {
						// TODO: drop deny animation/etc for c2e
					}
				}
			} else {
				Agent* a = world.agentAt(x, y, false, true);
				// a locked object (the layer tools' Lock position) is not
				// picked up: its tools show, to unlock it
				if (Agent* lk = engine.version == 2 ? HandMovable::lockedAt(x, y) : nullptr; lk && (!a || lk->getZOrder() >= a->getZOrder())) {
					HandMovable::showTools(lk);
					return;
				}
				// (frozen in the cryo cabinet: not taken out, Experiments.h)
				if (a && Experiments::refusesPickup(a)) {
					playAudio("excl", true, false);
					return;
				}
				if (a) {
					// (a fixed object the setting frees: gripped where the
					// pointer is now, HandMovable.h)
					if (HandMovable::movable(a))
						HandMovable::grip(this, a);
					send(a, 4); // pickup
				} else if (engine.version == 2) {
					// a teaching computer, which cannot be picked up: a list of
					// its words to choose from (openc2eimgui/WordPicker.h).
					// With Preferences > "Make all stationary objects movable"
					// ticked, the hand picks the computer up instead, and the
					// list does not open (owner, 2026-12-05: "it should only
					// reappear when the preference is unchecked")
					if (Agent* m = world.agentAt(x, y, true); m && !HandMovable::movable(m) && Openc2eImgui::WordPickerFits(m))
						Openc2eImgui::OpenWordPicker(m);
					// a door, lift, vehicle or teleporter: lock or disable it
					// (ObjectLocks.h)
					else if (Agent* t = ObjectLocks::at(x, y))
						Openc2eImgui::OpenLockMenu(t);
				}
			}
		} else if (event.button == buttonmiddle) {
			std::vector<std::shared_ptr<Room> > rooms = world.map->roomsAt(x, y);
			if (rooms.size() > 0)
				fmt::print("Room at cursor is {}\n", rooms[0]->id);
			Agent* a = world.agentAt(x, y, true);
			if (a)
				fmt::print("Agent under mouse is {}\n", a->identify());
			else
				fmt::print("No agent under cursor\n");
		}
	}
}

/* vim: set noet: */

bool HandTouchesSelectedOnly() {
	return readPlayerSetting("hand-touches-selected-only") != "0"; // (on unless unticked)
}

void SetHandTouchesSelectedOnly(bool on) {
	writePlayerSetting("hand-touches-selected-only", on ? "1" : "0");
}
