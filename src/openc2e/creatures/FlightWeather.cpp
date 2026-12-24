/*
 * FlightWeather.cpp
 * openc2e (Zeetures)
 *
 * Where the weather meets a flier: see FlightWeather.h.
 */

#include "FlightWeather.h"

#include "CreatureAgent.h"
#include "Engine.h"
#include "Flight.h"
#include "Map.h"
#include "Room.h"
#include "SkeletalCreature.h"
#include "Weather.h"
#include "World.h"
#include "common/Random.h"
#include "oldCreature.h"

#include <vector>

namespace FlightWeather {

namespace {

bool here() {
	return engine.version == 2 && world.map && Weather::on();
}
float stormOf(int spell) {
	return spell == Weather::THUNDERSTORM ? 0.8f : spell == Weather::TORRENTIAL ? 1.0f : spell == Weather::WINDSTORM ? 0.7f : 0.0f;
}
float rainOf(int spell) {
	return spell == Weather::LIGHT_SHOWERS ? 0.3f : spell == Weather::SHOWERS ? 0.6f : spell == Weather::THUNDERSTORM ? 0.85f : spell == Weather::TORRENTIAL ? 1.0f : 0.0f;
}
constexpr float HIGH = 110; // px over the ground: high enough to draw lightning

} // namespace

bool covered(float x, float y) {
	return !Weather::openSky(x, y);
}

Sky at(Agent* flier, float x, float y) {
	Sky s;
	if (!here())
		return s;
	s.wet = Weather::wetness(flier);
	if (covered(x, y))
		return s;
	const float mix = Weather::mixNow();
	const int spell = (int)Weather::spell();
	s.storm = stormOf(spell) * mix;
	const float t = (float)world.tickcount;
	const float blow = 0.7f + 0.3f * std::sin(t * 0.07f) * std::sin(t * 0.023f + 1.0f); // (as it blows light things along: Weather.cpp)
	switch (spell) {
		case Weather::WINDSTORM: s.wind = 2.4f * mix * blow, s.gust = mix; break;
		case Weather::THUNDERSTORM: s.wind = 0.8f * mix * blow, s.gust = 0.6f * mix; break;
		case Weather::TORRENTIAL: s.wind = 0.4f * mix * blow, s.gust = 0.4f * mix; break;
		case Weather::SNOW: s.cold = mix; break;
		case Weather::FOG: s.fog = mix; break;
		case Weather::HEATWAVE:
			s.heat = mix;
			s.lift = world.timeofday != 4 ? mix : 0.0f;
			break;
		case Weather::CLEAR:
			if (world.season == 1 && world.timeofday != 4)
				s.lift = 0.35f * mix;
			break;
		default: break;
	}
	return s;
}

float rainAt(float x, float y) {
	return here() && !covered(x, y) ? rainOf((int)Weather::spell()) * Weather::mixNow() : 0.0f;
}

float stormNear() {
	if (!here() || stormOf((int)Weather::spell()) <= 0)
		return 0;
	// (the sky darkens before it breaks: felt from its first quarter)
	return std::min(1.0f, 0.3f + 1.5f * Weather::mixNow());
}

float afterRain() {
	if (!here() || rainOf((int)Weather::spell()) > 0 || stormOf((int)Weather::spell()) > 0)
		return 0;
	const unsigned int since = Weather::sinceRain();
	return since < 1800 ? 1.0f - 0.5f * (float)since / 1800.0f : 0.0f;
}

float rainbowAt(float x, float y) {
	return here() && Weather::rainbowSeenFrom(x, y) ? 1.0f : 0.0f;
}

int othersUp(const Agent* but, float x, float y) {
	int n = 0;
	for (auto& a : world.agents)
		if (auto* sk = a && a.get() != but ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr)
			if (sk->flying() && std::fabs(sk->x - x) < 600 && std::fabs(sk->y - y) < 400)
				n++;
	return n;
}

Agent* lightningsMark() {
	if (!here())
		return nullptr;
	std::vector<Agent*> high;
	for (auto& a : world.agents) {
		auto* sk = a && !a->isDying() ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr;
		if (!sk || !sk->flying())
			continue;
		const float cx = sk->x + sk->getWidth() / 2.0f, feet = sk->y + sk->getHeight();
		if (covered(cx, sk->y + 6.0f))
			continue;
		std::shared_ptr<Room> r = world.map->roomAt(cx, feet);
		if (r && r->floorYatX(cx) - feet >= HIGH)
			high.push_back(sk);
	}
	// (one bolt in four, more with more of them up, never more than half)
	const float odds = std::min(0.5f, 1.0f - std::pow(0.75f, (float)high.size()));
	return high.empty() || rand_float(0, 1) >= odds ? nullptr : high[rand_uint32(0, (unsigned int)high.size() - 1)];
}

std::string describe(Agent* flier) {
	auto* sk = dynamic_cast<SkeletalCreature*>(flier);
	if (!sk || !here())
		return {};
	const int style = Flight::geneOf(flier).style();
	const Sky s = at(flier, sk->x + sk->getWidth() / 2.0f, sk->y + 6.0f);
	if (s.storm > 0.3f)
		return s.wind > 1.2f ? "The wind storm makes flying hard." : "The storm makes flying hard.";
	if (s.cold > 0.3f && style != Flight::WINGLESS)
		return "The cold stiffens their wings.";
	if (s.fog > 0.3f)
		return "In the fog they fly low, and only where they can see or have flown before.";
	if (s.heat > 0.3f && style == Flight::WINGLESS)
		return "The heat tires them in the air.";
	if (s.lift > 0.2f && style == Flight::BODY_WINGS)
		return "Warm air is rising for them to soar on.";
	if (s.wet > 0.2f)
		return style == Flight::WINGLESS ? "Being wet slows them in the air." : "Their wet wings tire them sooner.";
	return {};
}

} // namespace FlightWeather
