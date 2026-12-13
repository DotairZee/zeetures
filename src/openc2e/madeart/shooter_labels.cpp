// zgdl, zswl: art/shooter_labels.py. The dome plants' seed shooters
// (additions/seed-shooters.cos) are the game's cactus seed launchers, clau
// and slau, with their label's cactus painted out and the plant's own ripe
// fruit set on it instead (owner, 2026-12-13: "they should have a picture
// of the fruit that they are growing on them"). The fruit, our own art,
// come shrunk and placed in shooter_labels_data.inc.

#include "MadeArt.h"

namespace MadeArt {

namespace {

struct Label {
	const char* name;
	const char* launcher;
	int x, y, w, h;
	std::vector<uint8_t> rgba;
};

const std::vector<Label>& labels() {
	static const std::vector<Label> all = {
#include "shooter_labels_data.inc"
	};
	return all;
}

const int LX0 = 11, LX1 = 23, LY0 = 18, LY1 = 33; // the label, inclusive

bool isBlue(const uint8_t* p) {
	return p[3] && p[2] > p[0] + 40 && p[2] > p[1] + 15;
}

std::vector<Rgba> relabelled(const std::string& name) {
	const Label* l = nullptr;
	for (auto& c : labels())
		if (name == c.name)
			l = &c;
	if (!l)
		return {};
	std::vector<Rgba> frames = gameSprite(l->launcher);
	for (auto& f : frames) {
		if (f.w <= LX1 || f.h <= LY1)
			return {};
		// each row plain blue again, the mean of its own blue pixels (a row
		// with none takes the nearest row's)
		int mean[LY1 + 1][3] = {};
		bool has[LY1 + 1] = {};
		for (int y = LY0; y <= LY1; y++) {
			int n = 0, s[3] = {0, 0, 0};
			for (int x = LX0; x <= LX1; x++)
				if (const uint8_t* p = f.at(x, y); isBlue(p)) {
					for (int c = 0; c < 3; c++)
						s[c] += p[c];
					n++;
				}
			if (n) {
				has[y] = true;
				for (int c = 0; c < 3; c++)
					mean[y][c] = s[c] / n;
			}
		}
		for (int y = LY0; y <= LY1; y++) {
			int r = -1;
			for (int d = 0; d <= LY1 - LY0 && r < 0; d++)
				for (int yy : {y - d, y + d})
					if (r < 0 && yy >= LY0 && yy <= LY1 && has[yy])
						r = yy;
			if (r < 0)
				return {};
			for (int x = LX0; x <= LX1; x++) {
				uint8_t* p = f.at(x, y);
				p[0] = (uint8_t)mean[r][0], p[1] = (uint8_t)mean[r][1], p[2] = (uint8_t)mean[r][2], p[3] = 255;
			}
		}
		// the fruit over it (as PIL's alpha_composite onto an opaque picture)
		for (int y = 0; y < l->h; y++)
			for (int x = 0; x < l->w; x++) {
				const uint8_t* s = &l->rgba[(size_t(y) * l->w + x) * 4];
				uint8_t* p = f.at(l->x + x, l->y + y);
				const int a = s[3];
				for (int c = 0; c < 3; c++)
					p[c] = (uint8_t)((s[c] * a + p[c] * (255 - a) + 127) / 255);
			}
	}
	return frames;
}

} // namespace

static Register zgdl("zgdl", [] { return relabelled("zgdl"); });
static Register zswl("zswl", [] { return relabelled("zswl"); });

} // namespace MadeArt
