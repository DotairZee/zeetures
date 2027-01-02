/*
 *  HeadSigns.cpp
 *  openc2e
 *
 *  The list of small signs over creatures' heads (see HeadSigns.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "HeadSigns.h"

#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/HeartSign.h"
#include "creatures/HiveSign.h"
#include "Spray.h"

#include <string>

namespace HeadSigns {

static int s_on = -1;

const std::vector<Kind>& kinds() {
	static const std::vector<Kind> all = {
		{"Mating hearts",
			"A heart over each of two creatures who have just mated. It bursts into little hearts, and is gone after three seconds.",
			HeartSign::on, HeartSign::setOn, nullptr, true,
			[](Agent* a, std::shared_ptr<creaturesImage>& picture, unsigned int& frame, float&) { return HeartSign::shown(a, picture, frame); }},
		{"Hiveminds",
			"A honeycomb cell over the head of every creature who shares a hivemind, a colour for each hive.\nIt grows in when they join, and brightens when a lesson passes between them.",
			HiveSign::on, HiveSign::setOn, HiveSign::offered, false, HiveSign::shown},
		// (no picture of its own here: Spray.h draws it, from the mouth)
		{"Sneezes",
			"A small spray of droplets when a creature sneezes, so that you can tell who it was.",
			Spray::on, Spray::setOn, nullptr, false,
			[](Agent*, std::shared_ptr<creaturesImage>&, unsigned int&, float&) { return false; }},
	};
	return all;
}

bool on() {
	if (s_on < 0)
		s_on = readPlayerSetting("creature-signs") == "0" ? 0 : 1;
	return s_on == 1;
}

void setOn(bool o) {
	s_on = o ? 1 : 0;
	writePlayerSetting("creature-signs", o ? "1" : "0");
}

void reset() {
	s_on = -1;
	Spray::reset();
}

const Kind* over(Agent* creature, std::shared_ptr<creaturesImage>& picture, unsigned int& frame, float& up) {
	for (auto& k : kinds())
		if (k.shown(creature, picture, frame, up))
			return &k;
	return nullptr;
}

} // namespace HeadSigns

/* vim: set noet: */
