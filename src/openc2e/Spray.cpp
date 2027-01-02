/*
 *  Spray.cpp
 *  openc2e
 *
 *  Droplets from a sneeze, and snow off a drum (see Spray.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "Spray.h"

#include "Agent.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/Drying.h"
#include "creatures/HeadSigns.h"
#include "creatures/SkeletalCreature.h"
#include "imageManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace Spray {

namespace {

struct Burst {
	unsigned int began = 0;
	std::vector<Bit> bits;
	float longest = 0;
};
std::vector<Burst> s_bursts;
int s_on = -1;

// its own small dice: the world's must not fall differently for a picture
struct Dice {
	uint32_t s;
	float operator()(float from, float to) {
		s = s * 1664525u + 1013904223u;
		return from + (to - from) * (float)(s >> 8) / 16777216.0f;
	}
};

std::shared_ptr<creaturesImage> pictures() {
	static std::shared_ptr<creaturesImage> made;
	if (made)
		return made;
	struct Look {
		std::vector<const char*> rows;
		std::array<uint8_t, 3> lit, shade;
	};
	// (a droplet is a light and a dark pixel, to be seen on any background)
	const std::vector<Look> looks = {
		{{"+o", "oo"}, {240, 250, 255}, {150, 196, 226}}, {{".+.", "+oo", ".o."}, {240, 250, 255}, {150, 196, 226}},
		{{"+o", "oo"}, {255, 255, 255}, {206, 218, 236}}, {{".+.", "++o", ".o."}, {255, 255, 255}, {206, 218, 236}}, {{".++.", "+++o", "+ooo", ".oo."}, {255, 255, 255}, {200, 212, 232}}};
	std::vector<Image> frames;
	for (auto& k : looks) {
		Image im;
		im.height = (int)k.rows.size();
		im.width = (int)std::string(k.rows[0]).size();
		im.format = if_rgba32;
		im.data = shared_array<uint8_t>((size_t)im.width * im.height * 4);
		for (int y = 0; y < im.height; y++)
			for (int x = 0; x < im.width; x++) {
				uint8_t* q = &im.data[((size_t)y * im.width + x) * 4];
				const char c = k.rows[y][x];
				const auto& from = c == '+' ? k.lit : k.shade;
				std::copy(from.begin(), from.end(), q);
				q[3] = c == '.' ? 0 : 255;
			}
		frames.push_back(im);
	}
	made = imageManager::fromFrames("spray", std::move(frames));
	return made;
}

void begin(std::vector<Bit> bits) {
	Burst b;
	b.began = world.tickcount;
	for (auto& i : bits)
		b.longest = std::max(b.longest, i.waits + i.lasts);
	b.bits = std::move(bits);
	s_bursts.push_back(std::move(b));
	if (s_bursts.size() > 60)
		s_bursts.erase(s_bursts.begin());
}

} // namespace

bool at(const Bit& b, float age, float& x, float& y, float& left) {
	const float t = age - b.waits;
	if (t < 0 || t >= b.lasts)
		return false;
	// (how far its first speed has carried it by now)
	const float far = b.drag >= 0.999f ? t : (1 - std::pow(b.drag, t)) / (1 - b.drag);
	x = b.x + b.vx * far;
	y = b.y + b.vy * far + 0.5f * b.fall * t * t;
	left = 1 - t / b.lasts;
	return true;
}

std::vector<Bit> droplets(float x, float y, int way, unsigned int seed) {
	Dice dice{seed * 2654435761u + 12345u};
	std::vector<Bit> bits;
	for (int i = 0; i < 16; i++) {
		Bit b;
		const float speed = dice(2.0f, 6.5f);
		const float up = dice(-0.42f, 0.30f); // (a narrow fan, a little downward)
		b.x = x;
		b.y = y + dice(-1, 1);
		b.vx = way ? way * speed * std::cos(up) : dice(-2.4f, 2.4f);
		b.vy = way ? -speed * std::sin(up) * 0.9f : dice(0.3f, 2.2f);
		b.drag = 0.82f;
		b.fall = dice(0.10f, 0.20f);
		b.lasts = dice(7, 14);
		b.waits = dice(0, 2.5f);
		b.look = dice(0, 1) < 0.65f ? 0 : 1;
		bits.push_back(b);
	}
	return bits;
}

std::vector<Bit> flakes(float x0, float x1, float y, unsigned int seed) {
	Dice dice{seed * 2654435761u + 777u};
	std::vector<Bit> bits;
	const int n = std::clamp((int)((x1 - x0) / 2.2f), 10, 40);
	for (int i = 0; i < n; i++) {
		Bit b;
		const float k = dice(0, 1);
		b.x = x0 + (x1 - x0) * k;
		b.y = y + dice(-2, 3);
		b.vx = (k - 0.5f) * 5.0f + dice(-1, 1);
		b.vy = dice(-5.5f, -1.5f);
		b.drag = 0.86f;
		b.fall = dice(0.12f, 0.22f);
		b.lasts = dice(12, 24);
		b.look = 2 + (int)dice(0, 2.99f);
		bits.push_back(b);
	}
	return bits;
}

void sneezed(Agent* creature) {
	auto* sc = dynamic_cast<SkeletalCreature*>(creature);
	float x, y, dx, dy;
	int way;
	if (!sc || !on() || !HeadSigns::on() || Drying::inWater(creature) || !sc->mouthSpot(x, y, way))
		return;
	if (sc->drawnHeadShift(dx, dy)) // (as drawn: SmoothMovement.cpp)
		x += dx, y += dy;
	begin(droplets(x, y - sc->hopLift(), way, world.tickcount * 31 + (unsigned int)creature->getUNID()));
}

void snowOff(Agent* thing) {
	if (!thing)
		return;
	const float w = (float)thing->getWidth();
	begin(flakes(thing->x + w * 0.1f, thing->x + w * 0.9f, thing->y + 2, world.tickcount * 31 + (unsigned int)thing->getUNID()));
}

void draw(RenderTarget* surface, int adjustx, int adjusty, int worldWidth, float fraction) {
	s_bursts.erase(std::remove_if(s_bursts.begin(), s_bursts.end(), [](const Burst& b) { return world.tickcount < b.began || (float)(world.tickcount - b.began) > b.longest; }), s_bursts.end());
	if (s_bursts.empty())
		return;
	auto picture = pictures();
	for (auto& burst : s_bursts) {
		const float age = (float)(world.tickcount - burst.began) + fraction;
		for (auto& b : burst.bits) {
			float x, y, left;
			if (!at(b, age, x, y, left))
				continue;
			RenderOptions o;
			o.alpha = (uint8_t)std::lround(235 * std::min(1.0f, left * 2)); // (whole for half its time, then fading)
			for (int pass = 0; pass < (worldWidth > 0 ? 3 : 1); pass++) {
				const float sx = x - adjustx + (pass == 1 ? (float)worldWidth : pass == 2 ? -(float)worldWidth : 0.0f);
				if (sx > -8 && sx < surface->getWidth() + 8)
					surface->renderCreaturesImage(*picture, b.look, (int)std::lround(sx) - 1, (int)std::lround(y - adjusty) - 1, o);
			}
		}
	}
}

bool on() {
	if (s_on < 0)
		s_on = readPlayerSetting("sneeze-spray") == "0" ? 0 : 1;
	return s_on == 1;
}

void setOn(bool o) {
	s_on = o ? 1 : 0;
	writePlayerSetting("sneeze-spray", o ? "1" : "0");
}

void reset() {
	s_on = -1;
	s_bursts.clear();
}

} // namespace Spray

/* vim: set noet: */
