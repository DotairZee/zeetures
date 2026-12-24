// zscl: art/sea_collar.py. The collar at the east end of the sandy tunnel
// under the west sea's east shore, copied from the background (its band and
// two knobs only) so it is drawn in front of creatures; the game's front
// piece for the tunnel ends just short of it (sea-collar.cos places it at
// 1145, 995).

#include "MadeArt.h"

#include <algorithm>
#include <cmath>

namespace MadeArt {

static Register zscl("zscl", [] {
	const int X0 = 1145, Y0 = 995, W = 47, H = 105;
	Rgba im = backgroundRegion(X0, Y0, X0 + W, Y0 + H);
	if (!im.w)
		return std::vector<Rgba>();
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const int X = X0 + x, Y = Y0 + y;
			const bool band = X >= 1156 && X <= 1182 && Y >= 998 && Y <= 1097;
			const bool knobs = (X - 1151) * (X - 1151) + (Y - 1007) * (Y - 1007) <= 20 || (X - 1185) * (X - 1185) + (Y - 1007) * (Y - 1007) <= 20;
			uint8_t* p = im.at(x, y);
			if (band || knobs)
				p[3] = 255;
			else
				p[0] = p[1] = p[2] = p[3] = 0;
		}
	return std::vector<Rgba>{im};
});

// ztlp: the rock and stone lip over the sandy tube's east end (x 1150-1204,
// from y 956 down to the lip's lower edge), copied from the background so a
// creature standing in the tube's end is drawn behind it, its head no longer
// over the rock (owner, 2026-12-06). The game's front piece over the tube's
// east half drew it, but bridges.cos takes that piece away (its glass sheen
// showed as a mesh on the sand ramp); the ramp's own picture starts at
// x 1205, and the alcove's floor above y 956 stays clear, so a creature on
// the ledge keeps its feet. sea-collar.cos places it at 1150, 956.
static Register ztlp("ztlp", [] {
	const int X0 = 1150, Y0 = 956, W = 55, H = 48;
	Rgba im = backgroundRegion(X0, Y0, X0 + W, Y0 + H);
	if (!im.w)
		return std::vector<Rgba>();
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const int X = X0 + x, Y = Y0 + y;
			// the lip's lower edge: the rock's rounded foot, then the lit stones
			const int bottom = X < 1166 ? 996 : X < 1186 ? 998 : 1003;
			uint8_t* p = im.at(x, y);
			if (Y <= bottom)
				p[3] = 255;
			else
				p[0] = p[1] = p[2] = p[3] = 0;
		}
	return std::vector<Rgba>{im};
});

// zgfh: a hole through the mushroom alcove's floor, over the tube, at the
// Gelsemium's pot's west foot, for its flowers to fall through (owner,
// 2026-12-13; bridges.cos places it at 1074, 934, plane 2, behind the pot,
// and drops what lies on it into the tube). Drawn here, not cut from the
// game's pictures. The floor there is in deep shadow, nearly black, so the
// mouth in it (its middle at 1092, 941) is a black opening with a rim: the
// far side's moss caught by the light (as the lit moss east of the pot),
// the near side's earth edge a little lighter, each fading into the dark
// floor's color at its outer edge. Under the rock, in the tube's top
// (1092, 997), the opening's dark underside. Every pixel is either drawn
// or not (a game picture has no part-see-through pixels: those would be
// dithered).
static Register zgfh("zgfh", [] {
	const int X0 = 1074, Y0 = 934, W = 38, H = 70;
	Rgba im(W, H);
	auto ramp = [](float v, float a, float b) { return std::clamp((v - a) / (b - a), 0.0f, 1.0f); };
	const float dark[3] = {5, 4, 3}, moss[3] = {46, 74, 34}, earth[3] = {58, 46, 28};
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const float X = X0 + x + 0.5f, Y = Y0 + y + 0.5f;
			float c[3] = {0, 0, 0};
			bool on = false;
			// the mouth in the floor
			const float dx = (X - 1092) / 12.0f, dy = (Y - 941) / 4.0f;
			const float d = std::sqrt(dx * dx + dy * dy);
			if (d < 1.0f) {
				c[0] = c[1] = c[2] = 2;
				on = true;
			} else if (d < 1.4f) {
				// the rim: brightest at the mouth's edge
				const float k = 1 - ramp(d, 1.0f, 1.4f);
				const float* lit = Y < 941 ? moss : earth;
				for (int j = 0; j < 3; j++)
					c[j] = dark[j] + (lit[j] - dark[j]) * k;
				on = true;
			}
			// its underside in the tube's top
			if (!on && Y >= 996) {
				const float ux = (X - 1092) / 11, uy = (Y - 997) / 5;
				if (ux * ux + uy * uy < 1) {
					for (int j = 0; j < 3; j++)
						c[j] = dark[j];
					on = true;
				}
			}
			uint8_t* p = im.at(x, y);
			for (int j = 0; j < 3; j++)
				p[j] = (uint8_t)std::lround(c[j]);
			p[3] = on ? 255 : 0;
		}
	return std::vector<Rgba>{im};
});

} // namespace MadeArt
