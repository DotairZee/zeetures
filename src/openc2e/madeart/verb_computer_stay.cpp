// acmp: art/verb_computer_stay.py. The verb computer's pictures (the game's
// own acmp.s16) with four frames after them, 88 to 91, for its 18th word,
// "stay" (Caitlin, 2026-12-14: in the word list, but no machine taught it;
// additions/verb-computer-stay.cos and script-patches.txt). Made from the
// player's own copy: "yes"'s standing figure (frame 22), still, raised two
// pixels, with our red spot on the floor under its feet and a small tick
// above its head, pulsing in "stop"'s reds (medium, bright, medium, dim).
// The game's 88 frames are unchanged. After it, "fly" (92 to 95) and "swim"
// (96 to 99): art/verb_computer_fly_swim.py, all ours (owner, 2026-12-23;
// creatures/NewVerbs.h).

#include "MadeArt.h"

#include <array>
#include <stdexcept>
#include <utility>

namespace MadeArt {
namespace {

constexpr int GAME_FRAMES = 88, BASE_FRAME = 22, SHIFT_UP = 2, SCREEN_W = 34;
constexpr uint8_t BG[3] = {24, 64, 40};
using Colour = std::array<uint8_t, 3>;
// (main, dim) for each frame: "stop"'s own reds (frames 17-20)
constexpr std::pair<Colour, Colour> PULSE[4] = {
	{{168, 48, 40}, {144, 24, 32}},
	{{208, 40, 24}, {168, 48, 40}},
	{{168, 48, 40}, {144, 24, 32}},
	{{144, 24, 32}, {104, 24, 32}},
};

void put(Rgba& im, int x, int y, const Colour& c) {
	uint8_t* p = im.at(x, y);
	p[0] = c[0], p[1] = c[1], p[2] = c[2], p[3] = 255;
}

// (each frame's rows, 35 of 36 letters)
constexpr const char* FLY_SWIM[] = {
#include "verb_computer_fly_swim.inc"
};
constexpr int ROWS = 35, COLUMNS = 36;
static_assert(sizeof(FLY_SWIM) / sizeof(FLY_SWIM[0]) == 8 * ROWS);

Rgba ownFrame(int k) {
	Rgba im(COLUMNS, ROWS);
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLUMNS; x++)
			switch (FLY_SWIM[k * ROWS + y][x]) {
				case '.': put(im, x, y, {24, 64, 40}); break;
				case '#': put(im, x, y, {120, 160, 104}); break;
				case '+': put(im, x, y, {72, 104, 40}); break;
				case '-': put(im, x, y, {48, 72, 40}); break;
				case 'W': put(im, x, y, {72, 144, 176}); break;
				case 'w': put(im, x, y, {40, 96, 120}); break;
				default: break; // (clear)
			}
	return im;
}

std::vector<Rgba> withStay() {
	std::vector<Rgba> frames = gameSprite("acmp");
	if (frames.empty())
		return {};
	if (frames.size() != GAME_FRAMES || frames[BASE_FRAME].w != 36 || frames[BASE_FRAME].h != 35)
		throw std::runtime_error("acmp.s16: not the expected verb computer");
	const Rgba& src = frames[BASE_FRAME];
	// the screen, then the figure two pixels higher (the bottom rows screen)
	Rgba base(src.w, src.h);
	for (int y = 0; y < src.h; y++)
		for (int x = 0; x < SCREEN_W; x++)
			put(base, x, y, {BG[0], BG[1], BG[2]});
	for (int y = 0; y + SHIFT_UP < src.h; y++)
		for (int x = 0; x < src.w; x++) {
			const uint8_t* s = src.at(x, y + SHIFT_UP);
			uint8_t* d = base.at(x, y);
			for (int c = 0; c < 4; c++)
				d[c] = s[c];
		}
	for (auto& [main, dim] : PULSE) {
		Rgba im = base;
		// the spot's shaded back edge and rounded ends, and the tick's sides
		for (int x = 15; x < 18; x++)
			put(im, x, 30, dim);
		for (auto [x, y] : {std::pair{8, 31}, {24, 31}, {8, 32}, {24, 32}, {10, 33}, {22, 33}, {14, 2}, {18, 2}})
			put(im, x, y, dim);
		// the spot: between the soles, under them, its curved front edge
		for (int x = 15; x < 18; x++)
			put(im, x, 31, main);
		for (int x = 9; x < 24; x++)
			put(im, x, 32, main);
		for (int x = 11; x < 22; x++)
			put(im, x, 33, main);
		// the tick above the head
		for (int x = 15; x < 18; x++) {
			put(im, x, 2, main);
			put(im, x, 3, main);
		}
		put(im, 16, 4, main);
		frames.push_back(std::move(im));
	}
	for (int k = 0; k < 8; k++)
		frames.push_back(ownFrame(k));
	return frames;
}

} // namespace

static Register acmp("acmp", withStay, true);

} // namespace MadeArt
