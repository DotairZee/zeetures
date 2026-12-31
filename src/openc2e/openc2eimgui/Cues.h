#pragma once

#include <imgui.h>

// Color-blind mode (asked for by late, a playtester; owner, 2026-12-31, of
// four ways: "bring in option C", new colors and marks together). File >
// Preferences > Display, "Colour-blind colours and marks"; off unless ticked,
// and the same for every world, as the language is.
//
// Wherever two colors must be told apart, a kit asks here, giving the color it
// has always used: off, that color comes back unchanged; on, one from a
// single set that stays apart for every kind of color blindness (blue is
// good, pale gold in between, orange bad). A mark says the same again, for no
// color vision at all: + and -, arrows, stripes, broken rings, and a symbol
// for each member of a set. CuesTest.cpp measures the set.
namespace Openc2eImgui::Cues {

bool on();
void setOn(bool o); // (and saves it)
void use(bool o); // (without saving it: tests)

enum Level { Good, Warn, Bad };

// the color of a bar, or another filled shape
ImU32 fill(Level l, ImU32 plain);
ImVec4 fill(Level l, const ImVec4& plain);
// of a word, or a thin line, on the kits' dark ground
ImU32 word(Level l, ImU32 plain);
ImVec4 word(Level l, const ImVec4& plain);
// from worst (-1) to best (1), as the Learned page's dots
ImU32 dot(float value, ImU32 plain);
// one of a set with no better or worse: a graph's lines, kinds of need,
// pinned rooms. Always with its symbol, by the same number
const int SERIES = 7;
ImU32 series(int i, ImU32 plain);
// low (0) to high (1): dark blue to yellow, lighter all the way
ImU32 scale(float t, ImU32 plain);
// the rooms layer: 0 under the hand, 1 joined to it, 2 the rest
ImU32 room(int k, ImU32 plain);

// ---- marks. Each draws only what it is asked to: ask on() first ----

// a symbol of the series: circle, square, triangle, diamond, cross, plus, ring;
// r is about half its width, edge a dark rim to set it off (0: none)
void symbol(ImDrawList* dl, ImVec2 c, int i, float r, ImU32 col, ImU32 edge = IM_COL32(8, 14, 30, 255));
// the same in ink, dark or white, whichever shows on that color
void symbolOn(ImDrawList* dl, ImVec2 c, int i, float r, ImU32 ground);
// symbols riding on a graph's line, one every so often
void symbolsAlong(ImDrawList* dl, const ImVector<ImVec2>& pts, int i, float left, float right, ImU32 col);
// + or - within a dot of that radius
void sign(ImDrawList* dl, ImVec2 c, float r, bool plus);
// a small arrow before a word at that place; how much room it took
float arrow(ImDrawList* dl, ImVec2 at, bool up, ImU32 col);
// diagonal stripes over a bar
void stripes(ImDrawList* dl, ImVec2 a, ImVec2 b);
// a ring in six pieces
void brokenRing(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float thick, ImU32 edge = 0);
// ImGui::ProgressBar in a level's color, striped if bad
void levelBar(float fraction, ImVec2 size, const char* text, Level l, const ImVec4& plain);

} // namespace Openc2eImgui::Cues
