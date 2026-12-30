#pragma once

/*
 *  Zeetures's yo-yo (2 13 460, additions/yoyo.cos, art/yoyo.py; owner,
 *  2026-12-29, for late, a playtester going over the whole world for floors
 *  that are not there by letting a seed launcher fall every half inch: "if
 *  there was something like a yoyo perhaps, an object with gravity on a
 *  string, but which was attached to the hand when picked up and dangled ...
 *  the dangling object would collide with floors").
 *
 *  Held by the hand, it is not carried at the fingertips as other things
 *  are: it hangs from them on a string and swings. Wound in, it goes where
 *  the hand goes; let out, it falls, and is stopped by the very floors, ceilings and walls that stop a dropped object
 *  (Agent::findCollisionInDirection, one step across and one down, as
 *  Agent::physicsTickC2). Whatever holds it up leaves the string slack.
 *  A left click on nothing lets the string out, or winds it in; a right
 *  click lets go of the yo-yo where it hangs.
 */

#include <cstddef>

class Agent;
class RenderTarget;

namespace Yoyo {

constexpr float SHORT_STRING = 70.0f, LONG_STRING = 260.0f; // px, hand to yo-yo
constexpr float REEL = 160.0f; // caught, and the hand this much further off: it flies back to the hand

// ---- the string's arithmetic (tests/YoyoTest.cpp)
struct Vec {
	float x = 0, y = 0;
};
// where the yo-yo at rel (from the hand), moving by v, would be a tick later
// on a string of that length: never further from the hand than it reaches
Vec swing(Vec rel, Vec v, float length);
// how far the middle of a slack string hangs below the line between its ends
float sag(float length, float distance);

bool is(const Agent* a);
bool dangling(const Agent* a); // held by the hand, on its string
void tick(Agent* a); // (Agent::physicsTick, every world tick it dangles)
// a left click on nothing with it in the hand: true if it was a yo-yo's
bool click();
// the drawing's shift for it, gliding between ticks (g: 1 at a tick, to 0)
void glide(const Agent* a, float g, int& gx, int& gy);
void drawString(RenderTarget* surface, int adjustx, int adjusty, int worldwidth, float g);
// ... at a zoom, where the hand is drawn over the world at its usual size:
// handx, handy are its pointing finger's place in the view, in world pixels
void drawStringZoomed(RenderTarget* surface, float handx, float handy, float zoom, float g);
float stringLength(); // (now; 0 with none in the hand)

} // namespace Yoyo
