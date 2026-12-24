#pragma once

// Weather and flight (owner, 2026-12-23, from "Weather and flight: options":
// all of it, but "I don't want storms to ground fliers--just make flying more
// difficult"). Nothing here stops anyone setting off. Weather changes what a
// flight costs, how fast and high it goes, and how steady it is, by the kind
// of flight:
// - storms: slower, lower, more tiring, and bumpy, under the open sky only;
// - wind: with it, faster and less tiring; against it, slower and more so.
//   Wings for arms ride it best, wings on the body are blown about most;
// - wet wings tire sooner and climb less (with no wings, only slower), and a
//   soaked flier shakes the water off before setting off;
// - cold: stiff wings, lower and shorter flights, and longer rests;
// - warm air rising (a heatwave, and a little on a clear summer's day):
//   wings on the body circle up on it for almost nothing. With no wings, the
//   heat only tires;
// - fog: low, and only to where they can see or have flown before;
// - lightning finds whoever is high up in a thunderstorm more often;
// - they learn it: how flights in each kind of weather went colors the
//   wish to fly in it again; they make for cover as a storm comes, the timid
//   land early and the bold play on;
// - rain just over, and a rainbow, draw them up, the more so together.
// Only with Zeetures' weather on (Weather.h); with it off every sum here is 1.

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

class Agent;

namespace FlightWeather {

// what the air is like at one place, each 0-1 (0: none of it)
struct Sky {
	float storm = 0; // thunderstorm, torrential rain, or wind storm
	float wind = 0; // px a tick it carries a flier along (+ east)
	float gust = 0;
	float wet = 0; // how wet the flier is
	float cold = 0; // snow
	float lift = 0; // warm air rising
	float heat = 0; // a heatwave
	float fog = 0;
};
inline Sky between(const Sky& a, const Sky& b) {
	auto m = [](float x, float y) { return (x + y) / 2; };
	return {m(a.storm, b.storm), m(a.wind, b.wind), m(a.gust, b.gust), a.wet, m(a.cold, b.cold), m(a.lift, b.lift), m(a.heat, b.heat), m(a.fog, b.fog)};
}

// what it does to a flier: shares of level speed, climbing speed, height and
// cost, and of the strength that comes back with rest; the push of the wind
// (px a tick) and how far it is tossed up and down (px a tick)
struct Toll {
	float level = 1, climb = 1, rise = 1, cost = 1, rest = 1;
	float push = 0, bob = 0;
};
// style: Flight::Style (1 wingless, 2 wings on the body, 3 wings for arms);
// dir: the way it is going (-1 west, 1 east, 0 up or down)
inline Toll toll(const Sky& s, int style, float skill, int dir) {
	const bool body = style == 2, arms = style == 3, winged = body || arms;
	Toll t;
	t.level *= 1 - 0.2f * s.storm;
	t.climb *= 1 - 0.3f * s.storm;
	t.rise *= 1 - 0.4f * s.storm;
	t.cost *= 1 + (body ? 0.55f : arms ? 0.4f : 0.35f) * s.storm;
	// (against it, wings for arms still pull; with it, they make the most of it)
	const float along = s.wind * (float)dir;
	t.cost *= std::clamp(1 - (arms && along > 0 ? 0.14f : arms ? 0.05f : 0.1f) * along, 0.7f, 1.4f);
	t.push = s.wind * (body ? 1.1f : arms ? (along < 0 ? 0.5f : 1.0f) : 0.7f);
	if (arms)
		t.climb *= 1 + 0.08f * std::min(2.5f, std::fabs(s.wind));
	t.bob = s.gust * (body ? 2.0f : 1.5f) * (1 - 0.6f * std::clamp(skill, 0.0f, 1.0f));
	// wet
	t.cost *= 1 + (winged ? 0.5f : 0.0f) * s.wet;
	t.rise *= 1 - (winged ? 0.4f : 0.0f) * s.wet;
	t.climb *= 1 - (winged ? 0.3f : 0.15f) * s.wet;
	t.level *= 1 - (winged ? 0.1f : 0.15f) * s.wet;
	// cold
	const float stiff = s.cold * (winged ? 1.0f : 0.3f);
	t.cost *= 1 + 0.4f * stiff;
	t.rise *= 1 - 0.4f * stiff;
	t.climb *= 1 - 0.15f * stiff;
	t.rest *= 1 - 0.5f * stiff;
	// warm air
	if (body) {
		t.cost *= 1 - 0.5f * s.lift;
		t.climb *= 1 + 0.4f * s.lift;
		t.rise *= 1 + 0.5f * s.lift;
	} else if (arms) {
		t.cost *= 1 - 0.15f * s.lift;
		t.climb *= 1 + 0.1f * s.lift;
	} else
		t.cost *= 1 + 0.35f * s.heat;
	// fog
	t.rise *= 1 - 0.5f * s.fog;
	// never so hard that a rested grown-up cannot make a short flight
	t.cost = std::clamp(t.cost, 0.35f, 2.2f);
	return t;
}
// the wind's push on one flying at `speed`: never so much that it cannot
// get where it is going
inline float pushed(float push, float speed, int dir) {
	return push * (float)dir < 0 ? std::copysign(std::min(std::fabs(push), 0.45f * speed), push) : std::copysign(std::min(std::fabs(push), 0.6f * speed + 0.4f), push);
}

// ---- learning the weather ----
// How flights in each kind of it have gone, -1 (badly) to 1 (well).
enum Kind { STORM, WIND, COLD, FOG, WARM, KINDS };
using Feelings = std::array<float, KINDS>;
// how much of each kind there is
inline Feelings kindsOf(const Sky& s) {
	return {s.storm, std::min(1.0f, std::fabs(s.wind) / 2.0f), s.cold, s.fog, std::max(s.lift, s.heat)};
}
// a flight over: `met`, the most of each kind it met; `went`, -1 to 1; the
// reactive learn faster from a bad one (reactivity: a z-score, Temperament.h)
inline void learn(Feelings& f, const Feelings& met, float went, float reactivity) {
	const float rate = 0.3f * (went < 0 ? std::exp(0.3f * reactivity) : 1.0f);
	for (int k = 0; k < KINDS; k++)
		f[k] += std::min(0.6f, rate * std::clamp(met[k], 0.0f, 1.0f)) * (std::clamp(went, -1.0f, 1.0f) - f[k]);
}
// what it makes of the weather now, by what it has known of it
inline float mood(const Feelings& f, const Sky& s) {
	const Feelings now = kindsOf(s);
	float m = 0;
	for (int k = 0; k < KINDS; k++)
		m += f[k] * now[k];
	return std::clamp(m, -1.0f, 1.0f);
}

// How drawn it is to fly for the fun of it (1: as on any day). afterRain,
// rainbow: 0-1; others: how many are up nearby; bold: a z-score
inline float urge(const Sky& s, int style, float mood, float bold, float rain, float afterRain, float rainbow, int others) {
	float u = 1;
	u += (style == 2 ? 1.2f : style == 3 ? 0.4f : 0.0f) * s.lift;
	u += (style == 3 ? 0.4f : style == 2 ? 0.1f : 0.15f) * std::min(1.0f, std::fabs(s.wind) / 2.0f);
	u += 0.8f * afterRain + 1.2f * rainbow;
	u += std::min(others, 3) * (0.15f + 0.35f * std::max(afterRain, rainbow));
	// wait out the rain and the storm: the bold least
	const float off = std::max({s.storm, 0.7f * rain, 0.5f * s.cold, 0.4f * s.fog, style == 1 ? 0.4f * s.heat : 0.0f});
	u *= 1 - std::clamp(0.75f * off * std::exp(-0.35f * bold), 0.0f, 0.9f);
	return std::clamp(u * (1 + 0.6f * mood), 0.1f, 4.0f);
}
// how much it wants a roof over it, 0-1: from the storm's first sign
inline float wantsCover(float stormNear, float bold) {
	return std::clamp(stormNear * std::exp(-0.4f * bold), 0.0f, 1.0f);
}
// how far it will fly to somewhere it does not know (px)
inline float reach(float fog, float skill) {
	return fog < 0.2f ? 1e9f : 700.0f - 450.0f * fog + 200.0f * skill;
}

// ---- in the world (FlightWeather.cpp) ----
Sky at(Agent* flier, float x, float y);
float rainAt(float x, float y); // 0-1
float stormNear(); // 0-1: a storm come or coming (known as it gathers)
float afterRain(); // 0-1: rain over within the last few minutes, and no more yet
float rainbowAt(float x, float y); // 0-1
bool covered(float x, float y); // no open sky over it
int othersUp(const Agent* but, float x, float y); // creatures in the air nearby
// one in the air who makes a likely mark for the next bolt, if any
Agent* lightningsMark();
// for the kits: what the weather is doing to their flying, or empty
std::string describe(Agent* flier);

} // namespace FlightWeather
