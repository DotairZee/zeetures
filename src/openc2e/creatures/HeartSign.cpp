/*
 *  HeartSign.cpp
 *  openc2e (Zeetures)
 *
 *  The heart over two creatures that have just mated (see HeartSign.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "HeartSign.h"

#include "Agent.h"
#include "AgentRef.h"
#include "Engine.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/SkeletalCreature.h"
#include "imageManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace HeartSign {

namespace {

constexpr int SIDE = 53; // px: every picture's

struct Heart {
	unsigned int at = 0; // the tick they mated
	AgentRef mate;
};
std::map<int, Heart> s_hearts; // by UNID
int s_on = -1;

// # its rim, o the red, + the light on it
using Rows = std::vector<const char*>;
const Rows SPECK_ROWS = {"#.#", "###", ".#."};
const Rows BUD_ROWS = {".##.##.", "#oo#oo#", "#o+ooo#", ".#ooo#.", "..#o#..", "...#..."};
const Rows HALF_ROWS = {".###.###.", "#ooo#ooo#", "#o++oooo#", "#o+ooooo#", ".#ooooo#.", "..#ooo#..", "...#o#...", "....#...."};
const Rows WHOLE_ROWS = {"..###...###..", ".#ooo#.#ooo#.", "#oo++o#ooooo#", "#o++oooooooo#", "#o+ooooooooo#", "#ooooooooooo#", ".#ooooooooo#.", "..#ooooooo#..", "...#ooooo#...", "....#ooo#....",
	".....#o#.....", "......#......"};
const Rows BIG_ROWS = {"..####...####..", ".#oooo#.#oooo#.", "#oo++oo#oooooo#", "#o++oooooooooo#", "#o++oooooooooo#", "#o+ooooooooooo#", "#ooooooooooooo#", ".#ooooooooooo#.", "..#ooooooooo#..",
	"...#ooooooo#...", "....#ooooo#....", ".....#ooo#.....", "......#o#......", ".......#......."};

Image empty() {
	Image im;
	im.width = im.height = SIDE;
	im.format = if_rgba32;
	im.data = shared_array<uint8_t>((size_t)SIDE * SIDE * 4);
	std::fill(im.data.data(), im.data.data() + (size_t)SIDE * SIDE * 4, (uint8_t)0);
	return im;
}

// one heart onto the picture, its middle this far from the picture's
void put(Image& im, const Rows& rows, float dx, float dy, float alpha) {
	static constexpr std::array<uint8_t, 3> RIM = {255, 150, 175}, RED = {225, 30, 70}, SHINE = {255, 225, 232}, EDGE = {45, 12, 34};
	const int h = (int)rows.size(), w = (int)std::string(rows[0]).size();
	const int x0 = (int)std::lround((SIDE - w) / 2.0f + dx), y0 = (int)std::lround((SIDE - h) / 2.0f + dy);
	auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? '.' : rows[y][x]; };
	for (int y = -1; y <= h; y++)
		for (int x = -1; x <= w; x++) {
			const char ch = at(x, y);
			if (ch == '.' && at(x - 1, y) == '.' && at(x + 1, y) == '.' && at(x, y - 1) == '.' && at(x, y + 1) == '.')
				continue;
			if (x0 + x < 0 || y0 + y < 0 || x0 + x >= SIDE || y0 + y >= SIDE)
				continue;
			const auto& c = ch == '.' ? EDGE : ch == '#' ? RIM : ch == '+' ? SHINE : RED; // (a dark line round it, to stand out on any background)
			uint8_t* q = &im.data[((size_t)(y0 + y) * SIDE + (size_t)(x0 + x)) * 4];
			std::copy(c.begin(), c.end(), q);
			q[3] = (uint8_t)std::lround(255 * std::clamp(alpha, 0.0f, 1.0f));
		}
}

std::shared_ptr<creaturesImage> pictures() {
	static std::shared_ptr<creaturesImage> made;
	if (!made) {
		std::vector<Image> frames;
		for (auto* rows : {&SPECK_ROWS, &BUD_ROWS, &HALF_ROWS, &WHOLE_ROWS, &BIG_ROWS}) {
			frames.push_back(empty());
			put(frames.back(), *rows, 0, 0, 1);
		}
		for (int i = 0; i < BURST_FRAMES; i++) { // five little ones, flying apart, rising, and fading
			const float k = (float)i / BURST_FRAMES, far = 4 + 15 * (1 - (1 - k) * (1 - k));
			frames.push_back(empty());
			for (const float way : {-90.0f, -35.0f, 15.0f, 165.0f, 215.0f}) {
				const float r = way * 3.14159f / 180;
				put(frames.back(), k < 0.45f ? BUD_ROWS : SPECK_ROWS, far * std::cos(r), far * std::sin(r) * 0.8f - 3 * k, k < 0.6f ? 1 : (1 - k) / 0.4f);
			}
		}
		made = imageManager::fromFrames("heart sign", std::move(frames));
	}
	return made;
}

} // namespace

bool on() {
	if (s_on < 0)
		s_on = readPlayerSetting("mating-hearts") == "0" ? 0 : 1;
	return s_on == 1;
}

void setOn(bool o) {
	s_on = o ? 1 : 0;
	writePlayerSetting("mating-hearts", o ? "1" : "0");
}

int frameAt(float age) {
	if (age < 0 || age >= LASTS)
		return -1;
	if (age < 1.2f * GROWING)
		return (int)(age / 1.2f);
	if (age >= BURSTS)
		return BURST + std::min(BURST_FRAMES - 1, (int)((age - BURSTS) / (LASTS - BURSTS) * BURST_FRAMES));
	return age < 5 || age > BURSTS - 1.5f ? BIG : WHOLE;
}

void mated(Agent* one, Agent* other) {
	if (!one || !other || engine.version != 2)
		return;
	// (one kiss can mate them twice: the heart that is up goes on)
	for (Agent* a : {one, other})
		if (auto it = s_hearts.find(a->getUNID()); it != s_hearts.end() && (float)(world.tickcount - it->second.at) < LASTS && it->second.mate.get() == (a == one ? other : one))
			return;
	s_hearts[one->getUNID()] = {world.tickcount, AgentRef(other)};
	s_hearts[other->getUNID()] = {world.tickcount, AgentRef(one)};
}

Agent* mateOf(Agent* a) {
	auto it = s_hearts.find(a->getUNID());
	return it == s_hearts.end() ? nullptr : it->second.mate.get();
}

float apart(float dx, float dy, int side) {
	constexpr float ROOM = 18; // px, from middle to middle
	return (float)side * std::max(0.0f, ROOM - dx * (float)side) / 2 * std::clamp((ROOM - std::fabs(dy)) / 8, 0.0f, 1.0f);
}

void reset() {
	s_hearts.clear();
	s_on = -1;
}

bool shown(Agent* a, std::shared_ptr<creaturesImage>& picture, unsigned int& frame) {
	if (s_hearts.empty() || !on())
		return false;
	auto it = s_hearts.find(a->getUNID());
	if (it == s_hearts.end())
		return false;
	const int f = frameAt((float)(world.tickcount - it->second.at) + SkeletalCreature::drawnTickFraction());
	if (f < 0) {
		s_hearts.erase(it);
		return false;
	}
	picture = pictures();
	frame = (unsigned int)f;
	return true;
}

} // namespace HeartSign

/* vim: set noet: */
