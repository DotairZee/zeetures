// The steam sauna's pictures cut from the game's own background (owner,
// 2026-12-06; additions/sauna.cos; the pictures drawn from scratch are
// art/sauna.py's, in art/sprites). The old riveted iron sphere west of the
// incubator room becomes a steam sauna:
//
//   zsvw  the bottom valve's red wheel (the sauna's switch), turning: 8
//         frames over a quarter turn (it has four spokes)
//   zsrw  the walkway's red valve wheel, turning, the same way
//   zsgw  the walkway's green valve wheel, turning
//   zsrl  the walkway railing's top bar, posts and knobs in front of those
//         two wheels
//   zsso  the sphere's shell above the opening in its underside, with the
//         opening's upper rim: drawn over the lift and a creature rising into
//         the sphere, so it goes up behind the rim
//   zspo  the sphere round the porthole, the glass left open: drawn over a
//         creature inside, so only what is behind the glass shows
//
// Each wheel is its own pixels (keyed by colour: red or green) turned about
// its middle as seen at a slant (its width foreshortened, ASPECT), over the
// hub art/sauna.py paints behind it. Places are the background's (world
// pixels), measured.

#include "MadeArt.h"

#include <cmath>

namespace MadeArt {

namespace {

constexpr double kPi = 3.14159265358979323846; // (M_PI is not standard C++: MSVC lacks it)

struct Wheel {
	float cx, cy, r, aspect;
	bool green;
};
const Wheel BOTTOM{827.5f, 1775.0f, 16.0f, 0.84f, false};
const Wheel WALK_RED{835.0f, 1625.0f, 16.5f, 0.95f, false};
const Wheel WALK_GREEN{861.5f, 1620.5f, 15.5f, 0.82f, true};

// the walkway railing in front of the two wheels: its top bar, two posts
// and the knobs on them
bool railing(float x, float y) {
	if (y >= 1639 && y < 1642 && x >= 816 && x < 877)
		return true;
	if (y >= 1633 && y < 1645 && ((x >= 822 && x < 824) || (x >= 862 && x < 865)))
		return true;
	auto ball = [&](float bx, float by) { return (x + 0.5f - bx) * (x + 0.5f - bx) + (y + 0.5f - by) * (y + 0.5f - by) <= 4.2f * 4.2f; };
	return ball(822.75f, 1629.25f) || ball(863.25f, 1629.0f);
}

bool keyed(const uint8_t* p, bool green) {
	const int r = p[0], g = p[1], b = p[2];
	if (green)
		return g > 70 && g > r * 1.25f && g > b * 1.15f;
	return r > 90 && r > g * 1.5f && r > b * 1.5f;
}

std::vector<Rgba> wheel(const Wheel& w) {
	const int x0 = (int)std::floor(w.cx - w.r) - 1, y0 = (int)std::floor(w.cy - w.r) - 1;
	const int x1 = (int)std::ceil(w.cx + w.r) + 1, y1 = (int)std::ceil(w.cy + w.r) + 1;
	Rgba bg = backgroundRegion(x0, y0, x1, y1);
	if (!bg.w)
		return {};
	std::vector<Rgba> frames;
	for (int k = 0; k < 8; k++) {
		const float a = (float)(k * (kPi / 2) / 8); // (a quarter turn: four spokes)
		const float c = std::cos(a), s = std::sin(a);
		Rgba im(x1 - x0, y1 - y0);
		for (int y = y0; y < y1; y++)
			for (int x = x0; x < x1; x++) {
				// where this pixel was before the turn, in the wheel's own
				// round shape (unforeshortened)
				const float u = (x + 0.5f - w.cx) / w.aspect, v = y + 0.5f - w.cy;
				if (u * u + v * v > w.r * w.r)
					continue;
				const float su = u * c + v * s, sv = -u * s + v * c;
				const int sx = (int)std::floor(w.cx + su * w.aspect), sy = (int)std::floor(w.cy + sv);
				if (sx < x0 || sx >= x1 || sy < y0 || sy >= y1 || railing((float)sx, (float)sy))
					continue;
				const uint8_t* p = bg.at(sx - x0, sy - y0);
				if (!keyed(p, w.green))
					continue;
				uint8_t* q = im.at(x - x0, y - y0);
				q[0] = p[0], q[1] = p[1], q[2] = p[2], q[3] = 255;
			}
		frames.push_back(im);
	}
	return frames;
}

// the background over a box, only where keep(x, y) (world pixels)
template <typename F>
std::vector<Rgba> cut(int x0, int y0, int x1, int y1, F keep) {
	Rgba bg = backgroundRegion(x0, y0, x1, y1);
	if (!bg.w)
		return {};
	Rgba im(x1 - x0, y1 - y0);
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++)
			if (keep((float)x, (float)y)) {
				const uint8_t* p = bg.at(x - x0, y - y0);
				uint8_t* q = im.at(x - x0, y - y0);
				q[0] = p[0], q[1] = p[1], q[2] = p[2], q[3] = 255;
			}
	return std::vector<Rgba>{im};
}

// the opening in the sphere's underside (the iris hatch's ring)
const float OPEN_CX = 769.25f, OPEN_CY = 1742.5f, OPEN_RX = 53.5f, OPEN_RY = 13.75f;
const float FLANGE_X0 = 696.5f, FLANGE_X1 = 842.0f; // the ring's riveted flanges

// the porthole's glass (a slanting ellipse), a pixel larger all round than
// the glass, as the glow behind it (zspg) is
const float GLASS_CX = 685.75f, GLASS_CY = 1591.0f, GLASS_RX = 19.75f + 1, GLASS_RY = 28.25f + 1, GLASS_ANGLE = 17.0f;

// inside the porthole's glass (as above, a pixel larger)
bool inGlass(float x, float y) {
	const float a = GLASS_ANGLE * (float)kPi / 180.0f, c = std::cos(a), s = std::sin(a);
	const float dx = x + 0.5f - GLASS_CX, dy = y + 0.5f - GLASS_CY;
	const float u = dx * c + dy * s, v = -dx * s + dy * c;
	return (u / GLASS_RX) * (u / GLASS_RX) + (v / GLASS_RY) * (v / GLASS_RY) <= 1;
}

} // namespace

static Register zsvw("zsvw", [] { return wheel(BOTTOM); });
static Register zsrw("zsrw", [] { return wheel(WALK_RED); });
static Register zsgw("zsgw", [] { return wheel(WALK_GREEN); });

static Register zsrl("zsrl", [] {
	return cut(816, 1624, 877, 1645, [](float x, float y) { return railing(x, y); });
});

// (placed at 690, 1520 by additions/sauna.cos: high enough to hide a
// tall creature's ears on the raised lift)
static Register zsso("zsso", [] {
	return cut(690, 1520, 850, 1746, [](float x, float y) {
		if (inGlass(x, y))
			return false; // (the porthole's glass is the glow's and the pane's: its box reaches into it)
		const float px = x + 0.5f, py = y + 0.5f;
		const float dx = (px - OPEN_CX) / OPEN_RX;
		if (dx > -1 && dx < 1)
			return py < OPEN_CY - OPEN_RY * std::sqrt(1 - dx * dx); // above the opening's upper rim
		if (px >= FLANGE_X0 && px < FLANGE_X1)
			return py < OPEN_CY; // the flanges either side
		return py < OPEN_CY - 6; // (the shell beyond)
	});
});

// (placed at 628, 1548 by additions/sauna.cos)
static Register zspo("zspo", [] {
	return cut(628, 1548, 748, 1700, [](float x, float y) { return !inGlass(x, y); });
});

} // namespace MadeArt
