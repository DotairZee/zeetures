#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// Writes animated GIFs (Help > Record a Clip, ClipRecorder.h). Pixels come as
// RGB555 (0rrrrrgggggbbbbb), which is all a 255-color palette can tell apart,
// and small enough to look every color up in a table.

// How often each of the 32768 colors is seen in the frames looked at.
class GifHistogram {
  public:
	GifHistogram()
		: counts(32768) {}
	void add(std::span<const uint16_t> pixels);
	std::vector<uint32_t> counts;
};

// One palette for a whole animation, by median cut, and which of its colors
// stand for each RGB555 color: two of them mixed in an ordered (Bayer)
// pattern that depends only on the pixel's place, so a pixel that does not
// change keeps its index from frame to frame.
class GifPalette {
  public:
	// (colors: 2 to 255; dither false: always the one nearest color, which
	// makes a smaller file)
	GifPalette(const GifHistogram& seen, int colors = 255, bool dither = true);
	// the index for a color at a place on the canvas
	uint8_t at(uint16_t color, int x, int y);
	const std::vector<std::array<uint8_t, 3>>& entries() const { return colors; }

  private:
	struct Mix {
		uint8_t a = 0, b = 0;
		uint8_t level = 0; // how many of each 64 places are b
		bool known = false;
	};
	Mix find(uint16_t color) const;
	std::vector<std::array<uint8_t, 3>> colors;
	std::vector<Mix> mixes;
	bool dither;
};

// The file itself: a looping GIF89a. After the first frame only the rectangle
// that changed is written, with the pixels in it that did not change
// transparent; a frame the same as the last one only lengthens it.
class GifEncoder {
  public:
	static constexpr uint8_t kTransparent = 255;

	GifEncoder(int width, int height, GifPalette palette);
	// (delay: how long it shows, in hundredths of a second)
	void addFrame(std::span<const uint16_t> pixels, int delay);
	size_t size() const { return out.size(); } // so far
	int frames() const { return written; } // pictures in the file (fewer than were added, if some were the same)
	std::vector<uint8_t> finish(); // (the encoder is used up)

  private:
	void put16(int v);
	void writePicture(int x0, int y0, int w, int h, int delay, bool transparent);
	void lzw(const std::vector<uint8_t>& indices);

	int width, height;
	GifPalette palette;
	std::vector<uint8_t> out;
	std::vector<uint8_t> canvas, next, crop; // palette indices
	std::vector<int32_t> hashKeys;
	std::vector<uint16_t> hashCodes;
	size_t delayAt = 0; // where the last picture's delay is in the file
	int lastDelay = 0;
	int written = 0;
};
