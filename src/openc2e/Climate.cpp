/*
 *  Climate.cpp
 *  openc2e (Zeetures)
 *
 *  Albia's warm and cold ages: see Climate.h.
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

#include "Climate.h"

#include "Engine.h"
#include "Weather.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureSpeech.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fmt/core.h>
#include <ostream>
#include <string>

namespace Climate {

namespace {

int s_on = -1;
Age s_age = MILD;
float s_now = 0, s_aim = 0;
unsigned int s_until = 0; // world tick the age ends (0: none begun)
int s_lived = 0; // ages come to their height here: 1 a warm one, 2 a cold one

unsigned int lengthOf(Age a) {
	return a == MILD ? rand_uint32(YEAR, 2 * YEAR) : rand_uint32(3 * YEAR, 5 * YEAR);
}

const float* held() {
	static const char* const e = devenv("OPENC2E_CLIMATE");
	static const float v = e ? std::clamp((float)std::atof(e), -1.0f, 1.0f) : 0.0f;
	return e ? &v : nullptr;
}

} // namespace

float nearer(float now, float aim) {
	const float step = 1.0f / (float)YEAR;
	return aim > now ? std::min(aim, now + step) : std::max(aim, now - step);
}

std::array<float, 9> lean(const int (&odds)[9], int season, float climate) {
	std::array<float, 9> p{};
	for (int i = 0; i < 9; i++)
		p[i] = (float)odds[i];
	const float warm = std::max(0.0f, climate), cold = std::max(0.0f, -climate);
	float& snow = p[Weather::SNOW];
	float& heat = p[Weather::HEATWAVE];
	// (summer 1, winter 3)
	snow = snow * (1 + cold) * (1 - 0.7f * warm) + (season == 0 || season == 2 ? 12 * cold : 0);
	heat = heat * (1 + cold * -0.8f + warm) + (season == 0 || season == 2 ? 10 * warm : 0);
	return p;
}

bool on() {
	static const bool off = devenv("OPENC2E_NO_CLIMATE") != nullptr; // (to compare)
	if (off || engine.version != 2)
		return false;
	if (s_on < 0)
		s_on = readPlayerSetting("slow-climate") != "0"; // (on unless unticked)
	return s_on;
}

void setOn(bool o) {
	writePlayerSetting("slow-climate", o ? "1" : "0");
	s_on = o;
}

float now() {
	return !on() ? 0.0f : held() ? *held() : s_now;
}

float degrees() {
	return DEGREES * now();
}

Age age() {
	return s_age;
}

const char* ageName(int a) {
	static const char* const NAMES[AGES] = {"Mild times", "A warm age", "A cold age"};
	return a >= 0 && a < AGES ? NAMES[a] : "";
}

const char* ageSays() {
	if (s_age == WARM)
		return s_now >= s_aim - 0.02f ? "A warm age, at its height." : s_now < 0 ? "The cold is easing: a warm age is on its way." : "A warm age is coming on.";
	if (s_age == COLD)
		return s_now <= s_aim + 0.02f ? "A cold age, at its height." : s_now > 0 ? "The heat is easing: a cold age is on its way." : "A cold age is coming on.";
	return s_now > 0.02f ? "A warm age is passing." : s_now < -0.02f ? "A cold age is passing." : "Mild times.";
}

void begin(Age a) {
	s_age = a;
	s_aim = a == MILD ? 0.0f : (a == WARM ? 1.0f : -1.0f) * rand_float(0.75f, 1.0f);
	s_until = world.worldtickcount + lengthOf(a);
	fmt::print("* CLIMATE: {} to {:.2f}, until tick {}\n", ageName(a), s_aim, s_until);
}

void tick() {
	if (!on())
		return;
	if (!s_until) // (a new world, or one from before the climate changed)
		begin(MILD);
	else if (world.worldtickcount >= s_until)
		begin(s_age != MILD ? MILD : s_lived == 1 || (s_lived != 2 && rand_bool()) ? COLD : WARM);
	s_now = nearer(s_now, s_aim);
	if (s_age != MILD && std::fabs(s_now - s_aim) < 0.001f && s_lived != (int)s_age) {
		if (s_lived)
			Achievements::note("fire_and_ice", "");
		s_lived = (int)s_age; // (the other comes next)
	}
}

void reset() {
	s_on = -1;
	s_age = MILD;
	s_now = s_aim = 0;
	s_until = 0;
	s_lived = 0;
}

void save(std::ostream& out) {
	if (s_until)
		out << fmt::format("climate-age {} {:.6f} {:.3f} {} {}\n", (int)s_age, s_now, s_aim, s_until > world.worldtickcount ? s_until - world.worldtickcount : 1, s_lived);
}

bool readLine(const std::string& key, std::istringstream& l) {
	if (key != "climate-age")
		return false;
	int a = 0, lived = 0;
	float n = 0, aim = 0;
	unsigned int left = 0;
	if (l >> a >> n >> aim >> left) {
		l >> lived;
		s_age = (Age)std::clamp(a, 0, AGES - 1);
		s_now = std::isfinite(n) ? std::clamp(n, -1.0f, 1.0f) : 0.0f;
		s_aim = std::isfinite(aim) ? std::clamp(aim, -1.0f, 1.0f) : 0.0f;
		s_until = world.worldtickcount + std::clamp(left, 1u, 5 * YEAR);
		s_lived = std::clamp(lived, 0, 2);
	}
	return true;
}

} // namespace Climate
