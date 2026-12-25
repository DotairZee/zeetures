#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Gray hair for the old C1 norns (madeart/c1_faces.cpp).
namespace MadeArt::C1 {

// every frame is laid on this canvas, the game's own frame at (P, P)
constexpr int P = 26, W = 160, H = 124, N = W * H;

using Canvas = std::vector<uint16_t>; // N pixels as the file stores them (565, 0 clear)
using Bits = std::vector<uint8_t>; // N zeros and ones

Bits grown(const Bits& m); // by one pixel, corners too
Bits turned(const Bits& m); // turned round, as a creature looking the other way
Canvas turned(const Canvas& c);
Bits shifted(const Bits& m, int down, int right);
Canvas shifted(const Canvas& c, int down, int right);

// the eye of a head at rest: what differs between it and its shut self
// (already laid on it), and one pixel around
Bits eyeOf(const Canvas& open, const Canvas& shut);

// the hair of a head ("e4": the slot, then 4 for female or 0 for male) by its color; view 0-3
// looking right, 8 toward the camera, 9 away
Bits hairByColor(const std::string& head, int view, const Canvas& c, const Bits& eye);

// of what was outlined by hand (or, drooping, uncovered: sad), the hair
Bits hairInOutline(const std::string& head, const Canvas& c, const Bits& eye, const Bits* outline, const Bits* sad);

// the canvas with that hair gray; dark and light: the hair's own range
Canvas grayed(const std::string& head, int view, const Canvas& c, const Bits& hair, double dark, double light);

} // namespace MadeArt::C1
