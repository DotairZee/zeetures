/*
 *  Noise.cpp
 *  openc2e (Zeetures)
 *
 *  Loud toys wake sleepers: see Noise.h.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "creatures/Noise.h"

#include "Agent.h"
#include "Engine.h"
#include "PointerAgent.h"
#include "World.h"
#include "creatures/Achievements.h"
#include "creatures/CoatEffects.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Dancing.h"
#include "creatures/Reasons.h"
#include "creatures/Relationships.h"
#include "creatures/Temperament.h"
#include "creatures/oldCreature.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PictureEffects.h"
#include "Room.h"
#include "common/devenv.h"
#include "historyManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fmt/core.h>
#include <map>

namespace Noise {

namespace {

const float EAR_X = 450, EAR_Y = 180; // px: how far a sleeper hears it
const float FADE = 0.985f; // a tick: a stirring is half gone in about 4.5 s
const unsigned char FEAR_UP = 27, ANGER_UP = 29, SLEEPINESS = 7;
const int NEED_FEAR = 9, NEED_ANGER = 11;

struct Stir {
	float level = 0;
	unsigned int tick = 0;
};
std::map<unsigned int, Stir> s_stir; // by creature UNID

bool off() {
	static const bool no = devenv("OPENC2E_NO_NOISE") != nullptr;
	return no || engine.version != 2;
}

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_NOISE") != nullptr;
	return w;
}

} // namespace

float loudness(const std::string& sound) {
	// (sounds by name, so an object of any pack that plays one counts; any
	// case, as files are found)
	static const std::map<std::string, float> loud = {
		{"dru1", 1.0f}, {"dru2", 1.0f}, {"dru3", 1.0f}, {"drm1", 1.0f}, // drums (drm1: Creatures 1's)
		{"gon3", 1.2f}, // a gong
		{"gui1", 0.9f}, {"gui2", 0.9f}, {"gui3", 0.9f}, {"gui4", 0.9f}, {"gui5", 0.9f}, {"gui6", 0.9f}, {"gui7", 0.9f}, // the guitar
		{"sax1", 0.9f}, {"sax2", 0.9f}, {"trm1", 1.0f}, {"trm2", 1.0f}, // wind and brass
		{"hrn1", 1.2f}, {"hrn2", 1.2f}, {"blar", 1.1f}, // horns
		{"dj_g", 0.9f}, {"zbel", 0.9f}, {"whis", 0.8f}, {"pgun", 0.8f}, {"bom2", 1.2f},
		{"vib1", 0.5f}, {"vib2", 0.5f}, {"vib3", 0.5f}, {"vib4", 0.5f}, {"vib5", 0.5f}, {"vib6", 0.5f}, // softer ones
		{"tri_", 0.5f}, {"pian", 0.6f}, {"hrpd", 0.4f}, {"hrpu", 0.4f}, {"dog1", 0.5f}, {"yap1", 0.6f}, {"car1", 0.5f}};
	std::string s = sound;
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	auto it = loud.find(s);
	return it == loud.end() ? 0.0f : it->second;
}

float heard(float dx, float dy) {
	const float x = std::fabs(dx) / EAR_X, y = std::fabs(dy) / EAR_Y;
	if (x >= 1 || y >= 1)
		return 0;
	return 1.0f - 0.7f * std::max(x, y);
}

float wakesAt(int sleepy, const Temperament& t) {
	const float s = std::clamp(sleepy, 0, 255) / 255.0f;
	return (0.6f + 2.6f * s) * t.factor(REACTIVITY, -0.2f);
}

Upset upset(int sleepy, const Temperament& t) {
	const float s = std::clamp(sleepy, 0, 255) / 255.0f;
	Upset u;
	u.fear = std::min(1.0f, 0.22f * t.factor(BOLDNESS, -0.35f) * t.factor(REACTIVITY, 0.25f));
	u.anger = std::min(1.0f, (0.1f + 0.35f * s) * t.factor(TEMPER, 0.35f));
	u.harm = std::min(1.0f, (0.06f + 0.24f * s) * t.factor(TEMPER, 0.25f));
	return u;
}

void made(Agent* from, Agent* by, const std::string& sound, bool loop) {
	Dancing::heard(from, by, sound); // (creatures may dance to it)
	PictureEffects::struck(from, sound); // (the snow on a drum)
	if (off() || !from || !world.hand())
		return;
	// (set going by another object, or by its own timer: nobody's doing. A
	// toy pushed while it is held, or by one riding with it, still has the
	// one who did it as FROM)
	Agent* hand = (Agent*)world.hand();
	if (!by || by->isDying() || (by != hand && !dynamic_cast<CreatureAgent*>(by)))
		return;
	stir(from, by, loudness(sound) * (loop ? 1.5f : 1.0f), sound.c_str());
}

void stir(Agent* from, Agent* by, float loud, const char* what) {
	if (off() || !from || loud <= 0)
		return;
	Agent* hand = (Agent*)world.hand();
	const float fx = from->x + from->getWidth() / 2.0f, fy = from->y + from->getHeight() / 2.0f;
	const float width = world.map && world.map->getFallbackMetaroom() && world.map->getFallbackMetaroom()->wraparound() ? (float)world.map->getFallbackMetaroom()->width() : 0.0f;
	const unsigned int now = world.tickcount;
	for (Agent* a : world.creaturesNow()) {
		auto* ca = a && a != by && !a->isDying() ? dynamic_cast<CreatureAgent*>(a) : nullptr;
		auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!c || !c->isAlive() || !c->isAsleep() || c->isUnconscious())
			continue;
		float dx = a->x + a->getWidth() / 2.0f - fx;
		if (width > 0) // (the short way round, across the world's seam)
			dx -= std::round(dx / width) * width;
		const float ear = heard(dx, a->y + a->getHeight() / 2.0f - fy);
		if (ear <= 0 || CoatEffects::missed(c))
			continue;
		Stir& s = s_stir[a->getUNID()];
		s.level = s.level * std::pow(FADE, (float)(now - std::min(now, s.tick))) + loud * ear;
		s.tick = now;
		const int sleepy = (int)c->getChemical(SLEEPINESS);
		const float need = wakesAt(sleepy, c->temperament);
		if (watching())
			fmt::print("* NOISE {} by {} near sleeper {}: stirred {:.2f} of {:.2f} (Sleepiness {})\n", what, by == hand ? std::string("the hand") : std::to_string(by->getUNID()), a->getUNID(), s.level, need, sleepy);
		if (s.level < need)
			continue;
		s_stir.erase(a->getUNID());
		c->setAsleep(false);
		if (const int script = a->getLastScript(); !a->vmStopped() && (script == 41 || script == 69))
			a->stopScript(); // (its sleep script, which would lie on)
		const Upset u = upset(sleepy, c->temperament);
		c->addChemical(FEAR_UP, (unsigned char)std::lround(u.fear * 255));
		c->addChemical(ANGER_UP, (unsigned char)std::lround(u.anger * 255));
		Relationships::annoyed(c, by, u.harm, 0.3f * u.fear);
		Reasons::Cause cause;
		cause.noise = true;
		cause.kind = from->category;
		if (by == hand)
			cause.who = "hand";
		else if (auto* bc = dynamic_cast<CreatureAgent*>(by); bc && world.history)
			cause.who = world.history->findMoniker(bc->getCreature()->getGenome());
		cause.tick = std::max(1u, world.tickcount);
		cause.weight = std::max(0.3f, u.fear);
		Reasons::note(c, NEED_FEAR, cause);
		cause.weight = std::max(0.3f, u.anger);
		Reasons::note(c, NEED_ANGER, cause);
		const std::string mon = world.history ? world.history->findMoniker(c->getGenome()) : std::string();
		Achievements::note("wake_up_call", mon);
		if (watching())
			fmt::print("* NOISE woke {} ({}): fear {:.2f} anger {:.2f} harm {:.2f}\n", a->getUNID(), mon, u.fear, u.anger, u.harm);
	}
	// (those gone or long quiet)
	if (s_stir.size() > 64)
		for (auto it = s_stir.begin(); it != s_stir.end();)
			it = now - std::min(now, it->second.tick) > 600 ? s_stir.erase(it) : std::next(it);
}

} // namespace Noise
