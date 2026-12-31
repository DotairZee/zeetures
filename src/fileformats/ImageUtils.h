#pragma once

#include "common/Image.h"

#include <filesystem>
#include <stdint.h>

namespace ImageUtils {

MultiImage ReadImage(const std::filesystem::path& path);

bool IsBackground(const MultiImage& images);
Image StitchBackground(const MultiImage& images);

Image Tint(const Image& image, uint8_t r, uint8_t g, uint8_t b, uint8_t rotation, uint8_t swap);
// every other pixel made transparent, in a checkerboard: the see-through
// look of the C2 era, which had no alpha blending (the invisible hand)
Image Stipple(const Image& image);
// the image turned a quarter clockwise `quarters` times (1 a quarter
// clockwise, 2 a half, 3 a quarter anticlockwise): every pixel moved
// whole, nothing resampled, so nothing is lost
Image QuarterTurn(const Image& image, int quarters);
// the image scaled by k (each side rounded to whole pixels): area sampled,
// with on/off transparency kept (a pixel is opaque where at least half of
// what it covers was); 16-bit and RGBA sprites are averaged, others nearest
Image Scale(const Image& image, float k);
// the image turned clockwise by an angle (radians) about the middle of its
// pixel (cx, cy), in a square whose middle pixel that is (its side is
// 2 * radius + 1, radius returned): area sampled, as Scale
Image Turn(const Image& image, int cx, int cy, float angle, int& radius);
// the same turn for pixel art, nothing blended: the picture is enlarged
// eight times by Scale2x (each pixel split in four, corners taking a
// neighbour's colour where two edges meet, so diagonal lines stay
// smooth), turned, and each new pixel takes the colour at its middle (the
// RotSprite method). A pixel (x, y) moves to (radius + c(x-cx) - s(y-cy),
// radius + s(x-cx) + c(y-cy)), c and s the angle's cosine and sine.
Image PixelTurn(const Image& image, int cx, int cy, float angle, int& radius);
// Colours muted toward grey and lightened a little (C2: a senile creature's
// sprites, owner 2026-11-13): grey is the share of the way to each pixel's
// own grey, lift how far toward white. Transparent pixels stay so.
Image Mute(const Image& image, float grey, float lift);
// each opaque pixel moved `amount` (0-1) toward the colour r, g, b, kept as
// light or dark as it was (a tinge); see-through stays so
Image Tinge(const Image& image, int r, int g, int b, float amount);
// the picture with another laid over it: where `over` is opaque, its pixel;
// the picture as it is if the two differ in size or are of an odd format
Image Overlay(const Image& image, const Image& over);
// a creature's pigment genes (Pigment.h): each channel shifted by r, g, b in
// the middle tones and less toward black and white, then the colours turned
// into one another by turn, up to 128 (all the way): above 0 each takes the
// next one's amount (red green's, green blue's, blue red's), below 0 the one
// before's; and red and blue swapped, 0 to 128. See-through stays so
Image Pigment(const Image& image, int r, int g, int b, int turn, int swap);
void PigmentColour(float& r, float& g, float& b, int dr, int dg, int db, int turn, int swap);
// the speckled morph's jaguar print over the opaque parts (Heredity.h): dark
// rings round rust-brown middles, opacity 0-1, the same for the same seed
Image Rosettes(const Image& image, float opacity, uint32_t seed);
// the monochrome morph's coat (Heredity.h, Morphs::Mono): every opaque
// pixel the tone r, g, b at its own lightness against `mean` (the part's
// middle lightness, from AddMidLuminance over all its frames; 0: this
// picture's), times value, the lower rows up to 1 + belly lighter; near-black
// pixels, and with keepEyes irises and the whites by them, kept; with
// keepSkin pink bare skin mostly kept
Image Monochrome(const Image& image, int r, int g, int b, float value, float belly, bool keepSkin, bool keepEyes, float mean);
// The see-through specks inside a face, filled with near-black: groups of at
// most `most` see-through pixels, shut in on every side by opaque ones. The
// same picture when there are none.
Image FillSpecks(const Image& image, int most);
// A snow-white coat (owner, 2026-12-29: "with the white colors, I like
// snow"): every opaque pixel put on a ramp from a cool shadow to white by its
// own lightness (mean: the part's middle one), so the shading stays; on a
// head the irises, pupils, and the lines round the eyes keep their colors.
enum SnowEyes { NO_EYES, // (not a head)
	COOL_EYES, // blue or green: norns, ettins
	RED_EYES }; // grendels
// (eyeArea: EyeArea below, when the head has a picture with its eyes shut:
// then eyes of any color are kept, and nothing outside them)
Image Snow(const Image& image, SnowEyes eyes, float mean, const std::vector<uint8_t>* eyeArea = nullptr);
// where a head's eyes are: 1 for each pixel that differs from the same head
// with its eyes shut, laid over it where they match best; empty when the two
// are the same, or differ all over
std::vector<uint8_t> EyeArea(const Image& open, const Image& shut);
void SnowColour(float& r, float& g, float& b, float middle);
// the lightness of its mid-toned opaque pixels (50-230), added to sum, with
// their count in n
void AddMidLuminance(const Image& image, double& sum, double& n);
// Lichtenberg figures (branching lightning lines) over its opaque pixels:
// a core and an edge of the given colours (the glowing look); the same seed,
// the same figures
Image Lichtenberg(const Image& image, uint32_t seed, int coreR, int coreG, int coreB, int edgeR, int edgeG, int edgeB);
// the mean colour of its opaque pixels (added to the sums r, g, b, with
// their count in n), and each opaque pixel's channels multiplied by kr, kg,
// kb (a picture recoloured to another's mean colour, shading kept)
void AddColours(const Image& image, double& r, double& g, double& b, double& n);
Image ScaleChannels(const Image& image, float kr, float kg, float kb);
// the same, for one colour (0-255 each, not clamped)
void MuteColour(float& r, float& g, float& b, float grey, float lift);
void TingeColour(float& r, float& g, float& b, int tr, int tg, int tb, float amount);

Color GetPixelColor(const Image& image, unsigned int x, unsigned int y);

Image ToRGB24(const Image& image);

} // namespace ImageUtils
