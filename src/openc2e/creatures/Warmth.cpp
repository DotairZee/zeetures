/*
 *  Warmth.cpp
 *  openc2e (Zeetures)
 *
 *  How warm creatures like it, and what comes of it: see Warmth.h.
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

#include "creatures/Warmth.h"

#include "Agent.h"
#include "Climate.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Experiments.h"
#include "creatures/Nature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <map>
#include <ostream>

namespace Warmth {

namespace {

const unsigned int STEP = 10;
const float HALF_LIFE = 9000; // ticks: half a day
std::map<std::string, float> s_lived; // by moniker

} // namespace

float suits(float z, float lived) {
	const float off = (lived - best(z)) / BREADTH;
	return std::max(LEAST, std::exp(-0.5f * off * off));
}

float settling(float lived, float here, float ticks) {
	return here + (lived - here) * std::exp2(-ticks / HALF_LIFE);
}

float scoreOf(oldCreature* c) {
	if (!c || !Climate::on())
		return 0;
	// (asked for every creature, every tick: kept for ten seconds)
	if (c->warmthRead == 0 || world.tickcount - (c->warmthRead - 1) >= 100) {
		const std::string mon = world.history ? world.history->findMoniker(c->getGenome()) : std::string();
		if (mon.empty())
			return 0; // (not in the world yet)
		c->warmth = std::clamp(Nature::geneScore(mon, Nature::WARMTH), -2.0f, 2.0f);
		c->warmthRead = world.tickcount + 1;
	}
	return c->warmth;
}

float livedIn(const std::string& moniker) {
	const auto it = s_lived.find(moniker);
	return it == s_lived.end() ? -1.0f : it->second;
}

float fertility(oldCreature* c, const std::string& moniker) {
	const float lived = livedIn(moniker);
	return !Climate::on() || lived < 0 ? 1.0f : suits(scoreOf(c), lived);
}

const char* likes(float z) {
	return z <= -1.2f ? "the cold" : z <= -0.4f ? "it cool" : z < 0.4f ? "it neither hot nor cold" : z < 1.2f ? "it warm" : "the heat";
}

std::string trouble(oldCreature* c, const std::string& moniker) {
	const float how = fertility(c, moniker);
	if (how > 0.85f)
		return "";
	const bool hot = livedIn(moniker) > best(scoreOf(c));
	if (how > 0.7f)
		return hot ? "It is a little too warm for them where they live, so a few more of their matings come to nothing." : "It is a little too cold for them where they live, so a few more of their matings come to nothing.";
	return hot ? "It is too hot for them where they live, so many of their matings come to nothing." : "It is too cold for them where they live, so many of their matings come to nothing.";
}

void tick() {
	if (!Climate::on() || !world.map || !world.history || world.tickcount % STEP != 4)
		return;
	static const bool watching = devenv("OPENC2E_WATCH_WARMTH") != nullptr;
	const bool tell = watching && world.tickcount % 3000 == 4;
	for (Agent* a : world.creaturesNow()) {
		auto* ca = a && !a->isDying() && !Experiments::frozen(a) ? dynamic_cast<CreatureAgent*>(a) : nullptr;
		auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!c || !c->isAlive())
			continue;
		const std::string mon = world.history->findMoniker(c->getGenome());
		if (mon.empty())
			continue;
		if (const std::shared_ptr<Room> r = world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f); r && r->type != 2) {
			auto [it, fresh] = s_lived.try_emplace(mon, (float)r->temp);
			if (!fresh)
				it->second = settling(it->second, (float)r->temp, STEP);
		}
		if (tell)
			fmt::print("* WARMTH {} climate {:+.2f}: {} genus {} stage {} gene {:+.2f} lived {:.0f} suits {:.2f}\n", world.worldtickcount, Climate::now(), mon, (int)a->genus, (int)c->getStage(), scoreOf(c), livedIn(mon), fertility(c, mon));
	}
}

void reset() {
	s_lived.clear();
}

// warmth-lived MONIKER TEMPERATURE
void save(std::ostream& out) {
	for (auto& [m, t] : s_lived)
		if (world.history && world.history->hasMoniker(m) && !world.history->getMoniker(m).died)
			out << fmt::format("warmth-lived {} {:.1f}\n", m, t);
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "warmth-lived")
		return false;
	std::string who;
	float t = 0;
	if (l >> who >> t && std::isfinite(t))
		s_lived[who] = std::clamp(t, 0.0f, 255.0f);
	return true;
}

} // namespace Warmth
