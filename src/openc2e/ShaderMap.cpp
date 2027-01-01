#include "ShaderMap.h"

#include "Agent.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "SkyTint.h"
#include "Weather.h"
#include "World.h"
#include "SpritePart.h"
#include "common/Image.h"
#include "common/creaturesImage.h"
#include "common/backend/Backend.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"

#include <algorithm>
#include <fmt/format.h>
#include <stdio.h>
#include <string>
#include <vector>

namespace ShaderMap {

namespace {
const char* const EFFECTS[] = {"plain", "glow", "water", "crt", "sharp", "mist"};

// r water (255 at its surface, less the deeper, 0 where there is none), g open
// to falling snow, b how far outdoors
// (1 the painted sky itself, 2 and up all else), a leaves (OPENC2E_SHADER_LEAVES: a
// byte a pixel, worked out from the player's own background by the project
// folder's tools/shaders/leafmap.py; a release would do that as it loads)
Image make(MetaRoom* m) {
	const int W = (int)m->width(), H = (int)m->height();
	Image map;
	map.width = W;
	map.height = H;
	map.format = if_rgba32;
	map.data = shared_array<uint8_t>((size_t)W * H * 4);
	uint8_t* p = map.data.data();
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			uint8_t* q = p + ((size_t)y * W + x) * 4;
			q[0] = q[2] = 0;
			q[1] = Weather::snowFallsAt(m, x, y) ? 255 : 0;
			q[3] = 0;
		}
	if (const char* leaves = devenv("OPENC2E_SHADER_LEAVES"))
		if (FILE* f = fopen(leaves, "rb")) {
			std::vector<uint8_t> row(W);
			for (int y = 0; y < H && fread(row.data(), 1, W, f) == (size_t)W; y++)
				for (int x = 0; x < W; x++)
					p[((size_t)y * W + x) * 4 + 3] = row[x];
			fclose(f);
		}
	const int CELL = 8;
	for (int y = 0; y < H; y += CELL)
		for (int x = 0; x < W; x += CELL) {
			const float out = SkyTint::outdoors(m, (int)m->x() + x, (int)m->y() + y, (int)m->x() + x + CELL - 1, (int)m->y() + y + CELL - 1);
			const uint8_t v = (uint8_t)(255 * std::clamp(out, 0.0f, 1.0f));
			for (int yy = y; yy < std::min(H, y + CELL); yy++)
				for (int xx = x; xx < std::min(W, x + CELL); xx++)
					p[((size_t)yy * W + xx) * 4 + 2] = SkyTint::isSky(m, (int)m->x() + xx, (int)m->y() + yy) == 1 ? 1 : std::max<uint8_t>(2, v);
		}
	// (a sea is several rooms: its depth is from the highest of those that
	// touch, or a straight line shows where one ends)
	struct Sea {
		float l, r, t, b;
	};
	auto box = [](const Room& r) {
		return Sea{(float)r.x_left, (float)r.x_right, std::min((float)r.y_left_ceiling, (float)r.y_right_ceiling), std::max((float)r.y_left_floor, (float)r.y_right_floor)};
	};
	std::vector<float> surface(m->rooms.size(), 0.0f);
	for (size_t i = 0; i < m->rooms.size(); i++)
		if (m->rooms[i])
			surface[i] = box(*m->rooms[i]).t;
	for (bool again = true; again;) {
		again = false;
		for (size_t i = 0; i < m->rooms.size(); i++)
			for (size_t j = 0; j < m->rooms.size(); j++) {
				if (!m->rooms[i] || !m->rooms[j] || m->rooms[i]->type != 2 || m->rooms[j]->type != 2 || surface[j] >= surface[i])
					continue;
				const Sea a = box(*m->rooms[i]), b = box(*m->rooms[j]);
				if (a.l <= b.r + 3 && b.l <= a.r + 3 && a.t <= b.b + 3 && b.t <= a.b + 3) {
					surface[i] = surface[j];
					again = true;
				}
			}
	}
	for (size_t i = 0; i < m->rooms.size(); i++) {
		auto& r = m->rooms[i];
		if (!r || r->type != 2)
			continue;
		const float span = std::max(1.0f, (float)r->x_right - (float)r->x_left);
		for (int x = (int)r->x_left; x < (int)r->x_right; x++) {
			const float t = (x - (float)r->x_left) / span;
			const int top = (int)(r->y_left_ceiling + ((float)r->y_right_ceiling - (float)r->y_left_ceiling) * t);
			const int foot = (int)(r->y_left_floor + ((float)r->y_right_floor - (float)r->y_left_floor) * t);
			// (the room's top is not where the water is painted: in the east
			// sea it is 40 px under, so up from it to the sky, if that is near)
			int painted = top;
			while (painted > top - 60 && SkyTint::isSky(m, x, painted - 1) == 0)
				painted--;
			if (painted <= top - 60)
				painted = top;
			for (int y = painted; y < foot; y++) {
				const int bx = x - (int)m->x(), by = y - (int)m->y();
				if (bx < 0 || by < 0 || bx >= W || by >= H)
					continue;
				uint8_t* q = p + ((size_t)by * W + bx) * 4;
				q[0] = (uint8_t)(255 - std::clamp((int)((y - surface[i] + (top - painted)) * 0.5f), 0, 250));
			}
		}
	}
	return map;
}
} // namespace

bool wanted() {
	static const bool on = devenv("OPENC2E_SHADER") || devenv("OPENC2E_SHADER_SNOW") || devenv("OPENC2E_SHADER_AUTUMN");
	return on;
}

void frame(MetaRoom* m, int camx, int camy, float zoom) {
	if (!m || engine.version != 2)
		return;
	// (the light's trace and the weather's places are made as the world is
	// first drawn)
	static int frames = 0;
	if (++frames == 5) {
		if (const char* e = devenv("OPENC2E_SHADER")) {
			char name[32] = "";
			sscanf(e, "%31[a-z],%f,%f", name, &g_shaders.strength, &g_shaders.more);
			for (int i = 0; i < (int)std::size(EFFECTS); i++)
				if (std::string(EFFECTS[i]) == name)
					g_shaders.effect = i ? i : 99; // (plain: through the shader, changing nothing)
		}
		get_backend()->setShaderMap(make(m));
	}
	g_shaders.viewx = (float)(camx - (int)m->x());
	g_shaders.viewy = (float)(camy - (int)m->y());
	g_shaders.zoom = zoom;
	g_shaders.seconds = ((float)(world.worldtickcount % 100000) + engine.tickFraction()) * 0.1f;
	const auto c = SkyTint::currentLight();
	g_shaders.dark = std::clamp((3.0f - c[0] - c[1] - c[2]) / 3.0f / 0.55f, 0.0f, 1.0f);
	static const float from = g_shaders.seconds;
	auto amount = [&](const char* name) {
		const char* s = devenv(name);
		float a = 0, b = 0, secs = 1;
		if (s && sscanf(s, "%f-%f:%f", &a, &b, &secs) == 3)
			return a + (b - a) * std::clamp((g_shaders.seconds - from) / std::max(0.1f, secs), 0.0f, 1.0f);
		return s ? (float)atof(s) : 0.0f;
	};
	g_shaders.snow = amount("OPENC2E_SHADER_SNOW");
	g_shaders.autumn = amount("OPENC2E_SHADER_AUTUMN");
}

int coverOn(Agent* a) {
	if (!a || a->carriedby || a->invehicle || dynamic_cast<CreatureAgent*>(a))
		return 0;
	if (a->family == 2 && a->genus == 3 && a->species != 8) // waterfalls, waves (not the great tree's branch)
		return 4;
	if (a->family == 2 && a->genus >= 13 && a->genus <= 20) // what flies, crawls and swims
		return 0;
	if (auto* part = dynamic_cast<SpritePart*>(a->part(0)); part && part->getSprite() && part->getSprite()->getName() == "hall")
		return 0; // (the jungle's glass tube, scenery like the foliage)
	const float w = a->getWidth(), h = a->getHeight();
	if (w < 10) // (a lift's cables)
		return 0;
	int open = 0;
	for (float f : {0.25f, 0.5f, 0.75f})
		open += Weather::openSky(a->x + w * f, a->y + h * 0.3f) || Weather::openSky(a->x + w * f, a->y - 2);
	const bool leafy = a->family == 1 || (a->family == 2 && a->genus == 3) || a->category == 4 || a->category == 24;
	return open >= 2 ? (leafy ? 3 : 1) : leafy ? 4 : 0;
}

} // namespace ShaderMap
