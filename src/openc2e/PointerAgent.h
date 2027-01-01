/*
 *  PointerAgent.h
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

#pragma once

#include <vector>

#include "SimpleAgent.h"
#include "common/backend/BackendEvent.h"

class DullPart;

void shoveCreature(class Agent* a, int dir);

#include <functional>

class Agent;
// C2: something the hand lets go of settled where it fits (on the floor
// below it, or the nearest place it fits; PointerAgent.cpp)
void SettleWhereLetGo(Agent* held);
// how far into the floor an object is meant to stand (Baby's Milk: 3 px)
float SinksInto(const Agent* a);

// C1/C2, Preferences > Creatures (a playtester, 2026-12-10): the hand
// tickles or slaps only the creature already selected; a click on another
// selects it and nothing more ("when switching between norns by clicking
// on them I don't want to accidentally praise or punish what they're
// doing"). On unless unticked (the owner, 2026-12-10); unticked, as in
// Creatures 2.
bool HandTouchesSelectedOnly();
void SetHandTouchesSelectedOnly(bool on);

// sets what the hand let go of down where it fits (PointerAgent.cpp)
void SettleWhereLetGo(Agent* held);

class PointerAgent : public SimpleAgent {
  private:
	DullPart* overlay;
	int overlayTimer;
	// C2 push hand: the shove animation playing (poses, one per tick), and
	// the pose to go back to after it
	std::vector<unsigned int> pushAnim;
	size_t pushAnimAt = 0;
	unsigned int prePushPose = 0;
	bool overlayMirrored = false;

  public:
	// a kit choosing an object in the world (the Ecology Kit's Analyse page):
	// set, the next left click picks what is under the pointer instead of
	// acting on it (a right click gives nullptr: chose nothing)
	static std::function<void(Agent*)> pickNext;
	void playShove(int dir); // dir 1 east, -1 west
	DullPart* overlayPart() const { return overlay; } // the angel, devil or push arrows shown with the hand, or null

  private:

  protected:
	int hotspotx, hotspoty;

	AgentRef agent_under_pointer;
	unsigned int part_under_pointer;

	void carry(AgentRef);
	void drop(AgentRef);
	void adjustCarried(float xoffset, float yoffset);

  public:
	std::string name;
	bool handle_events;

	int holdingWire; // 0 for no, 1 for from output port, 2 for from input port
	AgentRef wireOriginAgent;
	unsigned int wireOriginID;

	AgentRef editAgent;

	PointerAgent(std::string spritefile);
	void finishInit();
	void firePointerScript(unsigned short event, Agent* src);
	void physicsTick();
	void tick();
	void kill();
	void handleEvent(BackendEvent& event);
	void setHotspot(int, int);

	int pointerX() { return x + hotspotx; }
	int pointerY() { return y + hotspoty; }
};

/* vim: set noet: */
