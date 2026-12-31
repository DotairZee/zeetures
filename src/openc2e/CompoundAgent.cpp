/*
 *  CompoundAgent.cpp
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

#include "CompoundAgent.h"

#include "DullPart.h"
#include "Engine.h" // version
#include "World.h"
#include "caosVM.h" // calculateScriptId
#include "common/throw_ifnot.h"

#include <algorithm> // sort
#include <cassert>
#include <fmt/core.h>

void CompoundAgent::addPart(CompoundPart* p) {
	assert(p);
	if (part(p->id)) {
		// todo: handle better
		throw Exception(fmt::format("Added part with already-taken id {}\n", p->id));
	}

	// TODO: we should prbly insert at the right place, not call sort
	parts.push_back(p);
	// the list of parts is a list of pointers to CompoundPart, so we need a custom sort
	std::sort(parts.begin(), parts.end(), [](auto* x, auto* y) { return *x < *y; });
}

void CompoundAgent::delPart(unsigned int id) {
	THROW_IFNOT(id != 0);

	for (std::vector<CompoundPart*>::iterator x = parts.begin(); x != parts.end(); x++) {
		if ((*x)->id == id) {
			delete *x;
			parts.erase(x);
			return;
		}
	}

	throw caosException("delPart got a bad id"); // TODO: handle this exception properly
}

unsigned int CompoundAgent::nextPartSequenceNumber() {
	return next_part_sequence_number++;
}

CompoundPart* CompoundAgent::part(unsigned int id) {
	for (auto& part : parts) {
		if (part->id == id)
			return part;
	}
	return 0;
}

CompoundAgent::CompoundAgent(unsigned char _family, unsigned char _genus, unsigned short _species, unsigned int plane,
	std::string spritefile, unsigned int firstimage, unsigned int imagecount)
	: Agent(_family, _genus, _species, plane) {
	// TODO: we ignore image count acos it sucks
	(void)imagecount;
	CompoundPart* p = new DullPart(this, 0, spritefile, firstimage, 0, 0, 0);
	THROW_IFNOT(p);
	addPart(p);

	for (unsigned int i = 0; i < 6; i++) {
		hotspots[i].left = -1;
		hotspots[i].right = -1;
		hotspots[i].top = -1;
		hotspots[i].bottom = -1;
		hotspotfunctions[i].hotspot = -1;
	}
}

CompoundAgent::CompoundAgent(std::string _spritefile, unsigned int _firstimage, unsigned int _imagecount)
	: Agent(0, 0, 0, 0) {
	// TODO: think about plane

	spritefile = _spritefile;
	firstimage = _firstimage;
	imagecount = _imagecount;

	for (unsigned int i = 0; i < 6; i++) {
		hotspots[i].left = -1;
		hotspots[i].right = -1;
		hotspots[i].top = -1;
		hotspots[i].bottom = -1;
		hotspotfunctions[i].hotspot = -1;
	}
}

CompoundAgent::~CompoundAgent() {
	for (auto& part : parts) {
		delete part;
	}
}

void CompoundAgent::setZOrder(unsigned int plane) {
	Agent::setZOrder(plane);
	for (auto& part : parts)
		part->zapZOrder();
	for (auto& part : parts)
		part->addZOrder();
}

void CompoundAgent::tick() {
	if (!paused) {
		for (auto& part : parts) {
			part->tick();
		}
	}

	Agent::tick();
}

int CompoundAgent::handleClick(float clickx, float clicky) {
	if (!activateable())
		return -1;

	if (engine.version > 2) {
		return Agent::handleClick(clickx, clicky);
	}

	// the hotspots are relative to us
	clickx -= x;
	clicky -= y;

	// TODO: this whole thing needs more thought/work

	// KNOB's functions 0-2 are a creature's activate 1, activate 2 and
	// deactivate, 3-5 the hand's. C2 lets the hand use either, but its own
	// come first: the Cage Swing's creature knob is the whole cage, and its
	// hand knobs, the panel's start and stop buttons, lie inside it, so every
	// click started the swing and none could stop it (a playtester's video,
	// 0.77.1: "stop it, stop"). An object with no hand knob under the
	// pointer still answers to its creature ones, as before.
	static const unsigned int c2order[6] = {3, 4, 5, 0, 1, 2};
	unsigned int n = 0;
	if (engine.version == 1)
		n = 3; // skip C1 creature-only points
	for (; n < 6; n++) {
		const unsigned int i = engine.version == 2 ? c2order[n] : n;
		if (hotspotfunctions[i].hotspot < 0)
			continue;
		if (hotspotfunctions[i].hotspot >= 6)
			continue;
		unsigned short func;
		if (engine.version == 1) {
			// C1: we only check 3/4/5
			func = calculateScriptId(i - 3);
		} else {
			if (hotspotfunctions[i].mask == 1)
				continue; // creature only
			func = calculateScriptId(hotspotfunctions[i].message);
		}

		int j = hotspotfunctions[i].hotspot;

		if (hotspots[j].left == -1)
			continue;
		// TODO: check other items for being -1?

		if ((clickx >= hotspots[j].left && clickx <= hotspots[j].right) &&
			(clicky >= hotspots[j].top && clicky <= hotspots[j].bottom)) {
			return func;
		}
	}

	return -1;
}

bool CompoundAgent::fireScript(unsigned short event, Agent* from, caosValue one, caosValue two) {
	// TODO: this is a hack to deal with ACTV on compound agents in c1/c2
	if (engine.version < 3 && actv == event)
		return false;

	return Agent::fireScript(event, from, one, two);
}

void CompoundAgent::setHotspotLoc(unsigned int id, int l, int t, int r, int b) {
	if (id >= 6) // (a script's own number: there are six)
		return;

	hotspots[id].left = l;
	hotspots[id].top = t;
	hotspots[id].right = r;
	hotspots[id].bottom = b;
}

void CompoundAgent::setHotspotFunc(unsigned int id, unsigned int f) {
	if (id >= 6) // (a script's own number: there are six)
		return;

	hotspotfunctions[id].hotspot = f;

	// TODO: this tries to make c2 work nicely, necessary?
	hotspotfunctions[id].mask = 3;
	// the message number (0 activate 1, 1 activate 2, 2 deactivate), as
	// KMSG and the world file give it: handleClick turns it into a script
	// number. (It was turned into one here too, so a click on a hotspot
	// set by KNOB ran the wrong script: activate 1 became activate 2, and
	// activate 2 deactivate; 2026-11-19, found with the Metamorph Device.)
	hotspotfunctions[id].message = (id < 3) ? id : id - 3;
}

void CompoundAgent::setHotspotFuncDetails(unsigned int id, uint16_t m, uint8_t f) {
	if (id >= 6) // (a script's own number: there are six)
		return;

	hotspotfunctions[id].message = m;
	hotspotfunctions[id].mask = f;
}

/* vim: set noet: */
