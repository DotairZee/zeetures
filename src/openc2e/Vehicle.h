/*
 *  Vehicle.h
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

#pragma once

#include "CompoundAgent.h"

class Vehicle : public CompoundAgent {
  protected:
	friend class SFCVehicle;

	unsigned int capacity;
	unsigned int bump;
	unsigned int creatureAboardFor = 0; // ticks (an incubator's)

  public:
	Vehicle(unsigned int family, unsigned int genus, unsigned int species, unsigned int plane,
		std::string spritefile, unsigned int firstimage, unsigned int imagecount);
	Vehicle(std::string spritefile, unsigned int firstimage, unsigned int imagecount); // C1/C2 constructor

	int xvec = 0, yvec = 0;
	int cabinleft, cabintop, cabinright, cabinbottom; // TODO: should be protected w/accessors?
	int cabinplane;

	void setCabinRect(int l, int t, int r, int b) {
		cabinleft = l;
		cabintop = t;
		cabinright = r;
		cabinbottom = b;
	}
	void setCapacity(unsigned int c) { capacity = c; }
	unsigned int getCapacity() { return capacity; }
	unsigned int getBump() { return bump; }
	void setBump(unsigned int b) { bump = b; }

	std::vector<AgentRef> passengers;

	// where it was at the start of this world tick: vehicles (and their
	// riders) are drawn gliding from there to where they are now, so a lift
	// moving many pixels a tick still looks smooth (see World::drawWorld)
	float tickstartx = 0, tickstarty = 0;

	virtual void carry(AgentRef);
	virtual void drop(AgentRef);
	virtual void adjustCarried(float xoffset, float yoffset);

	virtual void tick();
	void letOffStrays();
	void witherFruitAboard();
	bool isIncubator() const;
	bool incubatorFull() const;
	void letOutOfIncubator();
	void fitCreaturePassengers();
	virtual void kill();
};

/* vim: set noet: */
