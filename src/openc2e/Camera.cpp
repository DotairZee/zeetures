/*
 *  Camera.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Tue May 25 2004.
 *  Copyright (c) 2004 Alyssa Milburn. All rights reserved.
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

#include "Vehicle.h"
#include "Camera.h"

#include "Agent.h"
#include "CameraPart.h"
#include "Engine.h"

#include <cmath>
#include "Map.h"
#include "MetaRoom.h"
#include "PointerAgent.h"
#include "World.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/SkeletalCreature.h"
#include "common/NumericCast.h"
#include "common/backend/Backend.h"

#include <cassert>

Camera::Camera() {
	metaroom = 0;
	panning = false;
	x = 0;
	y = 0;
}

MetaRoom* Camera::getMetaRoom() const {
	return world.map->getMetaRoom(metaroom);
}

void Camera::goToMetaRoom(unsigned int m) {
	metaroom = m;
	moveTo(getMetaRoom()->x(), getMetaRoom()->y());
}

void Camera::goToMetaRoom(unsigned int m, int _x, int _y, cameratransition transition) {
	metaroom = m;
	moveTo(_x, _y);
	// TODO: transition
	(void)transition;

	checkBounds();
}

void Camera::moveTo(int _x, int _y, panstyle pan) {
	// TODO: we don't break tracking according to trackingstyle.. atm updateTracking() calls this, also

	// smooth scrolling (the main camera): glide there over a moment, eased
	// in and out, stepped once per frame drawn (stepPan); "if visible" only
	// when the place is within a screen of the view. Any plain move (keys,
	// scroll bars, following a creature) ends a glide.
	bool near = std::abs(_x - x) <= (int)getWidth() && std::abs(_y - y) <= (int)getHeight();
	if (canPan() && (pan == smoothscroll || (pan == smoothscrollifvisible && near)) && (_x != x || _y != y)) {
		panFromX = x;
		panFromY = y;
		panToX = _x;
		panToY = _y;
		panStart = engine.get_ticks_msec();
		float dist = std::hypot((float)(_x - x), (float)(_y - y));
		panTime = 300 + (unsigned int)(std::min(dist, 3000.0f) / 10.0f); // 0.3-0.6 s
		panning = true;
		return;
	}
	panning = false;
	x = _x;
	y = _y;

	checkBounds();
}

void Camera::stepPan() {
	// following a creature that is drawn moving between ticks, or a vehicle
	// (they glide between ticks: World::drawWorld)
	if (!panning && !world.paused && ((SkeletalCreature::smoothMovement() && dynamic_cast<SkeletalCreature*>(trackedagent.get())) || dynamic_cast<Vehicle*>(trackedagent.get())))
		updateTracking();
	if (!panning)
		return;
	float t = std::min(1.0f, (engine.get_ticks_msec() - panStart) / (float)std::max(panTime, 1u));
	float e = t * t * (3 - 2 * t); // eased in and out
	int nx = (int)std::lround(panFromX + (panToX - panFromX) * e);
	int ny = (int)std::lround(panFromY + (panToY - panFromY) * e);
	moveTo(nx, ny, jump); // (ends the glide)
	panning = t < 1.0f;
}

void Camera::moveToGlobal(int _x, int _y, panstyle pan) {
	MetaRoom* m = world.map->metaRoomAt(_x, _y);
	if (m) {
		if (m->id != metaroom)
			pan = jump; // inter-metaroom panning is always jump
		metaroom = m->id;
	}

	moveTo(_x, _y, pan);
}

void MainCamera::moveTo(int _x, int _y, panstyle pan) {
	// checkBounds clamps a move past the world's top or bottom (or wraps one
	// past a looping world's side) by calling moveTo again from inside this
	// one: only the outer call moves the floated agents, by the whole move.
	// (The inner call used to move them back by the overshoot too, so the
	// hand crept across the window while the view scrolled against the top
	// or bottom: owner, 2026-11-15.)
	static int depth = 0;
	if (depth > 0) {
		Camera::moveTo(_x, _y, pan);
		return;
	}
	int oldx = x, oldy = y;
	depth++;
	Camera::moveTo(_x, _y, pan);
	depth--;
	int xoffset = x - oldx; // (none yet when a glide starts)
	int yoffset = y - oldy;

	for (auto& i : floated) {
		assert(i);
		i->moveTo(i->x + xoffset, i->y + yoffset);
	}
}

void MainCamera::addFloated(AgentRef a) {
	assert(a);
	floated.push_back(a);
}

void MainCamera::delFloated(AgentRef a) {
	assert(a);
	std::vector<AgentRef>::iterator i = std::find(floated.begin(), floated.end(), a);
	if (i == floated.end())
		return;
	floated.erase(i);
}

void Camera::trackAgent(AgentRef a, int xp, int yp, trackstyle s, cameratransition transition) {
	// TODO: xp and yp
	(void)xp;
	(void)yp;
	// TODO: transition
	(void)transition;
	trackedagent = a;
	trackingstyle = s;
	updateTracking();
}

void Camera::checkBounds() {
	MetaRoom* m = getMetaRoom();
	if (!m)
		return;

	if (m->wraparound()) {
		// handle wrapping around, if necessary
		if (x < (int)m->x()) {
			moveTo(x + m->width(), y);
		} else if (x > (int)m->x() + (int)m->width()) {
			moveTo(x - m->width(), y);
		}
	} else {
		// refuse to move beyond the boundaries
		if (x < (int)m->x()) {
			moveTo(m->x(), y);
		} else if (x + getWidth() > m->x() + m->width()) {
			moveTo(m->x() + m->width() - getWidth(), y);
		}
	}

	// refuse to move beyond the boundaries
	if (y < (int)m->y()) {
		moveTo(x, m->y());
	} else if (y + getHeight() > m->y() + m->reachHeight()) {
		moveTo(x, m->y() + m->reachHeight() - getHeight());
	}
}

void Camera::tick() {
	updateTracking();
}

// The player's choice of how the view follows a creature. Edge (owner's
// stream feedback, 2026-11-30: a creature pinned to the middle of the view
// makes the rest of the world hard to use): the view stays put while the
// creature walks about in it and moves only as it nears an edge, as the
// first game did. Center: the view keeps the creature in its middle.
static int s_followStyle = -1; // -1: not read yet

followstyle Camera::followStyle() {
	if (s_followStyle < 0)
		s_followStyle = readPlayerSetting("follow-style") == "center" ? followcenter : followedge;
	return (followstyle)s_followStyle;
}

void Camera::setFollowStyle(followstyle s) {
	s_followStyle = s;
	writePlayerSetting("follow-style", s == followcenter ? "center" : "edge");
	engine.camera->updateTracking();
}

void Camera::updateTracking() {
	if (!trackedagent)
		return;

	// a creature carried by the hand goes where the hand goes, so the view
	// waits until it is put down, and follows it again from there (owner's
	// stream, 2026-11-30: the view chased the carried creature, and so the
	// hand, across the world)
	if (trackedagent->carriedby && trackedagent->carriedby.get() == world.hand())
		return;

	// the point followed: the agent's middle, or for a creature drawn
	// moving smoothly its neck as drawn (its corner shifts about with each
	// pose), a little lower
	int fx = (int)trackedagent->x + (int)trackedagent->getWidth() / 2;
	int fy = (int)trackedagent->y + (int)trackedagent->getHeight() / 2;
	float nx, ny;
	if (auto* sc = dynamic_cast<SkeletalCreature*>(trackedagent.get()); sc && sc->drawnNeck(nx, ny)) {
		fx = (int)std::lround(nx);
		fy = (int)std::lround(ny) + 20;
	} else if (auto* v = dynamic_cast<Vehicle*>(trackedagent.get())) {
		// a vehicle where it is drawn, back along this tick's move
		float glide = 1.0f - engine.tickFraction();
		fx = (int)std::lround(v->x - (v->x - v->tickstartx) * glide + v->getWidth() / 2.0f);
		fy = (int)std::lround(v->y - (v->y - v->tickstarty) * glide + v->getHeight() / 2.0f);
	}
	const int w = (int)getWidth(), h = (int)getHeight();

	MetaRoom* m = getMetaRoom();
	if (followStyle() == followedge && dynamic_cast<MainCamera*>(this) && m && world.map->metaRoomAt(fx, fy) == m) {
		// where it is in the view (in a world that wraps, the nearer way round)
		int dx = fx - x, dy = fy - y;
		if (m->wraparound()) {
			const int mw = (int)m->width();
			while (dx < -mw / 2)
				dx += mw;
			while (dx >= mw / 2)
				dx -= mw;
		}
		if (dx >= 0 && dx < w && dy >= 0 && dy < h) {
			// in view: move only enough to keep it this far from each edge
			// (room for its body and a step or two ahead)
			const int mx = std::min(w / 3, std::max(w / 6, 80));
			const int my = std::min(h / 3, std::max(h / 5, 90));
			int mvx = 0, mvy = 0;
			if (dx < mx)
				mvx = dx - mx;
			else if (dx > w - mx)
				mvx = dx - (w - mx);
			if (dy < my)
				mvy = dy - my;
			else if (dy > h - my)
				mvy = dy - (h - my);
			if (mvx || mvy)
				moveTo(x + mvx, y + mvy);
			return;
		}
		// out of view (just chosen, or gone off by lift or submarine): the
		// view goes to it, centered, and follows it from there
	}
	moveToGlobal(fx - w / 2, fy - h / 2);
}

unsigned int MainCamera::getWidth() const {
	auto target_width = numeric_cast<unsigned int>(std::ceil(get_backend()->getMainRenderTarget()->getWidth() / engine.zoom));
	if ((!getMetaRoom()) || (target_width < getMetaRoom()->width()))
		return target_width;
	else
		return getMetaRoom()->width();
}

unsigned int MainCamera::getHeight() const {
	auto target_height = numeric_cast<unsigned int>(std::ceil(get_backend()->getMainRenderTarget()->getHeight() / engine.zoom));
	if ((!getMetaRoom()) || (target_height < getMetaRoom()->reachHeight()))
		return target_height;
	else
		return getMetaRoom()->reachHeight();
}

unsigned int PartCamera::getWidth() const {
	// TODO: update from ZOOM values
	return part->cameraWidth();
}

unsigned int PartCamera::getHeight() const {
	// TODO: update from ZOOM values
	return part->cameraHeight();
}

/* vim: set noet: */
