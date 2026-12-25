#pragma once

// What a breed's pictures were drawn over (owner, 2026-12-24: "do the
// scaling as a percentage ... compare them to breeds which appear to have
// been built from similar sprites (e.g., wingie grendels are clearly made
// from golden desert sprites)"). Most breed packs recolor or redraw the
// game's own norns, grendels and ettins part by part, so the outlines are
// still theirs, whatever size they were made. A breed's source is the game's
// breed most of its parts have the outlines of; it then grows by the same
// percentages (SkeletalCreature's sourceScale) and hangs by the same joints
// (BodyDataMatch::better).
//
// Worked out from the player's own files while the game runs: nothing of the
// game's is shipped.

#include <array>
#include <string>
#include <vector>

namespace DrawnOver {

constexpr int VIEWS = 10; // (a body part's pictures; a head's first ten)
constexpr int GRID = 20;

struct Outline {
	struct View {
		int x = 0, y = 0, w = 0, h = 0; // the drawn part of the picture
		std::array<unsigned char, GRID * GRID> on{}; // it, resized to a square (0-255 covered)
	};
	std::array<View, VIEWS> views;
	int drawn = 0; // the views with anything in them
	// the mean of width and height of what is drawn, without the blank edges
	// (which differ from picture to picture: the game's left and right
	// thighs, the same leg, are in frames that grow 1.36 and 1.18 times from
	// child to youth where the legs themselves grow 1.19)
	float size() const;
};

// one of the game's own
bool gameBreed(int species, int slot);

// a picture file's outlines, or null
const Outline* outlineOf(const std::string& stem);
// the same from a picture's pixels: `on` says whether (x, y) is drawn
template <typename F>
Outline::View viewOf(int width, int height, F on) {
	int x0 = width, y0 = height, x1 = -1, y1 = -1;
	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++)
			if (on(x, y)) {
				x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1;
				y0 = y < y0 ? y : y0, y1 = y > y1 ? y : y1;
			}
	Outline::View v;
	if (x1 < 0)
		return v;
	v.x = x0, v.y = y0, v.w = x1 - x0 + 1, v.h = y1 - y0 + 1;
	constexpr int FINE = 3;
	for (int gy = 0; gy < GRID * FINE; gy++)
		for (int gx = 0; gx < GRID * FINE; gx++)
			if (on(v.x + (2 * gx + 1) * v.w / (2 * GRID * FINE), v.y + (2 * gy + 1) * v.h / (2 * GRID * FINE)))
				v.on[(size_t)(gy / FINE) * GRID + gx / FINE] += 255 / (FINE * FINE);
	return v;
}
// how alike two parts' outlines are whatever their sizes, 0 to 1 (0.92 and
// up: one was drawn over the other)
float alike(const Outline& a, const Outline& b);
constexpr float SAME = 0.92f;
// the same for one view of them, its shape alone
float viewAlike(const Outline::View& a, const Outline::View& b);

struct Match {
	std::string stem; // the game's picture
	int species = 0, stage = 0, slot = 0;
	bool female = false;
	float alike = 0;
};
// the game's pictures a breed's part has the outline of, the likest first;
// none for the game's own breeds
const std::vector<Match>& matches(char part, int species, bool female, int stage, int slot);

struct Source {
	int species = -1, slot = -1;
	int drawnAge = 3; // the age most of the pictures were drawn from
};
// the game's breed a breed was drawn over; species -1 if none
const Source& sourceOf(int species, int slot);
// whether a part's picture is drawn over the source's
bool fromSource(char part, int species, bool female, int stage, int slot);

} // namespace DrawnOver
