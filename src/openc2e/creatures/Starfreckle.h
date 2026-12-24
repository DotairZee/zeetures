/*
 * Starfreckle.h
 * openc2e (Zeetures)
 *
 * The starfreckle color gene's look (Heredity.h; owner, 2026-12-19: style C
 * of the bioluminescent mock-ups, "small clustered rosettes"): open rings of
 * tiny light dots, as on a firefly or a lanternfish, along set paths: from
 * the middle of the forehead over the head and down the neck and spine to
 * the tail tip, down the outside of each arm to the back of the hand, and
 * down the front of each leg to the top of the foot. They are densest on the
 * path and scatter out from it in rough pairs, the left and right limbs
 * alike.
 *
 * By day they show only as faint pale marks, drawn into the creature's
 * pictures. After dark they glow: a picture of the marks alone is added
 * over the night's darkness (SkyTint::draw calls drawAfterNight once the
 * night filter is down, so the light is never darkened by it), calm at
 * rest, dim asleep. A surge of strong feeling (adrenaline, or fear) brings
 * them to full brightness and casts a soft light round the creature (a
 * halo added over the view, not a change to the room's light), fading
 * back over a few seconds.
 *
 * Partly dominant: one copy glows softly; two glow brighter. Glowing eyes
 * in a full surge (two copies) are a separate piece, off unless chosen
 * (eyeGlow below): the owner has not decided on them yet.
 */

#pragma once

#include "common/Image.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

class creaturesImage;
class RenderTarget;

namespace Starfreckle {

// ---- the marks ---------------------------------------------------------------
// The rosettes on one picture of a part (C2's letters: a head ... n tail
// tip; others get none), (jx, jy) its joint to the body in this picture
// (-1 if none known): each pixel's share of a mark (0-1), and on the head
// which pixels are the eyes (irises, their whites and pupils; empty when
// the eyes are shut or not seen).
struct Marks {
	int W = 0, H = 0;
	std::vector<float> mark;
	std::vector<uint8_t> eye; // 1 eye (white or pupil), 2 iris
};
Marks marksOf(const Image& src, char part, int jx, int jy);
// the picture with its marks drawn in faintly, pale (by day); amount 0-1
Image dayLook(const Image& src, const Marks& m, float amount);
// the marks alone, glowing (an RGBA picture to add over the dark): a white
// core in a cyan-blue edge, a little bloom (1 x 1 see-through: none)
Image glowPicture(const Marks& m);
// the marks' color (the cast light's too)
constexpr int R = 150, G = 222, B = 255;

// A part's pictures for a starfreckled creature, from its picture as drawn
// (every frame; joints: each frame's joint to the body, or -1, -1): the
// picture with its marks by day (dayAmount 0-1), the glow over the dark,
// and on the head the eyes' glow (null if none). Cached by the picture.
struct PartPictures {
	std::shared_ptr<creaturesImage> day, glow, eyes;
};
PartPictures picturesFor(const std::shared_ptr<creaturesImage>& src, char part, const std::vector<std::array<int, 2>>& joints, float dayAmount);

// ---- the eyes (separate, to be kept or dropped as a whole) --------------------
enum EyeGlow {
	EYES_NORMAL = 0, // no glow
	EYES_WHITE = 1, // all white, no pupils (as in the mock-up)
	EYES_IRIS = 2, // the iris brightened in the marks' color, the pupil kept
	EYES_HALO = 3, // a faint glow round the eye, the eye itself unchanged (the owner's choice, the default)
};
EyeGlow eyeGlow(); // OPENC2E_STARFRECKLE_EYES=N (developer aid) or setEyeGlow
void setEyeGlow(int mode); // (the director's "freckleeyes" cue)
// the eyes' glow, an RGBA picture to add over the dark (1 x 1 see-through:
// none)
Image eyePicture(const Image& src, const Marks& m, EyeGlow how);

// ---- the surge ---------------------------------------------------------------
// How stirred up a creature is, 0-1, from its adrenaline (C2 chemical 172)
// and fear (10), each 0-255: the stronger of the two, fear counting a
// little less (its drive lingers longer than the feeling).
float arousal(int adrenaline, int fear);
// how full a surge that arousal brings: none below 0.3, full from 0.55
float surgeFor(float arousal);
// the surge after `seconds` more at that arousal: up within about half a
// second, back down over about four
float surgeStep(float surge, float arousal, float seconds);
// how bright the glow is at full night, 0-1, for its strength (0.5 one
// copy, 1 two), the surge, and asleep
float glowStrength(float strength, float surge, bool asleep);
// the soft light cast round them: a surge's, stronger with two copies
float haloStrength(float strength, float surge);
// the eyes' glow (two copies, a full surge only)
float eyeStrength(float strength, float surge);

// ---- drawing -----------------------------------------------------------------
// The world's drawing calls beginDraw before the objects; each starfreckled
// creature notes, as it is drawn, where its glow pictures go (screen
// pixels) and how bright; drawAfterNight draws them all over the night
// filter, `dark` (0 day - 1 night) scaling them.
void beginDraw();
void noteGlow(const std::shared_ptr<creaturesImage>& image, unsigned int frame, int x, int y, float alpha);
void noteHalo(float x, float y, float radius, float strength);
// Whatever is drawn in front of a glowing part covers its glow (owner,
// 2026-12-19: the lights were "layered over objects and scenery that is in
// front of the creature"): once a glow is noted, every picture drawn after
// it is noted too (where, and how big on the screen), and drawAfterNight
// leaves out the glow's pixels under any picture drawn after it.
bool noting();
void noteCover(const std::shared_ptr<creaturesImage>& image, unsigned int frame, int x, int y, bool mirror, int drawW, int drawH);
void drawAfterNight(RenderTarget* surface, float dark);

} // namespace Starfreckle
