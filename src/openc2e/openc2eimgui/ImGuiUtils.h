#pragma once

#include "common/backend/BackendTexture.h"

#include <imgui.h>
#include <stdint.h>
#include <string>
#include <vector>

static inline ImVec2 operator+(const ImVec2& lhs, const ImVec2& rhs) {
	return ImVec2(lhs.x + rhs.x, lhs.y + rhs.y);
}
static inline ImVec2 operator+(const ImVec2& lhs, double rhs) {
	return ImVec2(lhs.x + rhs, lhs.y + rhs);
}
static inline ImVec2 operator-(const ImVec2& lhs, const ImVec2& rhs) {
	return ImVec2(lhs.x - rhs.x, lhs.y - rhs.y);
}
static inline ImVec2 operator-(const ImVec2& lhs, double rhs) {
	return ImVec2(lhs.x - rhs, lhs.y - rhs);
}
static inline ImVec2 operator*(double lhs, const ImVec2& rhs) {
	return ImVec2(lhs * rhs.x, lhs * rhs.y);
}
static inline ImVec2 operator/(const ImVec2& lhs, double rhs) {
	return ImVec2(lhs.x / rhs, lhs.y / rhs);
}

struct SDL_Window;

namespace ImGuiUtils {

// The window a file dialog belongs to (SDL_Show*FileDialog's window): the
// one with the keyboard, else the game's first window. Without one, Windows
// can open the dialog behind the game (Caitlin, playtesting, 2026-12-14:
// Load from a file "opens behind the game .exe").
SDL_Window* DialogParent();

void Image(Texture texture);

Texture GetTextureFromExeFile(uint32_t resource);
Texture GetTextureFromExeFileWithTransparentTopLeft(uint32_t resource);
std::vector<Texture> LoadImageWithTransparentTopLeft(const std::string& name);

bool BeginWindow(const char* title, bool* is_open, ImGuiWindowFlags flags = ImGuiWindowFlags_None);

// ImGui::SameLine, but only where there is room for one more of that width (a
// text; a checkbox, with its box); else it goes on the next line
void SameLineIfRoom(float width, float gap = -1);
float CheckboxWidth(const char* label);

// a place across the game window (the world is never turned round) as the
// windows have it: the same, but from the other side in a right-to-left
// language (ImGui::g_Mirrored)
float WindowX(float x);

// a word cut where a line may break inside it: Chinese, Japanese, and Thai
// have no spaces between words. Any other word is one piece.
std::vector<std::string> BreakableParts(const std::string& word);
// whether a line may break between two texts with no space between them
bool MayBreakBetween(const std::string& before, const std::string& after);

// Kits in their own windows (experimental): with ImGui's multi-viewports on,
// window places are the desktop's, so a place in the game window is offset
// by the game window's corner (0,0 otherwise)
ImVec2 GameWindowPos();
// the next window stays in the game window (the menus and toolbars, the
// status bar, scroll bars and notices): no window of its own, and with
// ImGuiWindowFlags_NoDocking in its flags nothing docks to it
// a tooltip that wraps its words at a comfortable width (about 36 letters'
// widths; owner, 2026-11-27: a long one ran off the side of the screen);
// its own line breaks are kept. Use it in place of ImGui::SetTooltip.
void SetTooltip(const char* fmt, ...) IM_FMTARGS(1);
// where the pointer is, or far away while another window is in front of this one
// there; and whether it is in that box, and nothing in front of it
ImVec2 PointerHere();
bool PointerIn(ImVec2 a, ImVec2 b);

void KeepInGameWindow();
// Before Begin(name) of a window that sizes itself to what it holds: if it
// hangs off the game window's left edge and its width changed, its right
// edge (the part in view) goes back where it was. Without this, a kit
// dragged mostly past the left edge that narrowed (the Mind Kit's Words
// page when a baby first heard a name) kept its left edge, and ImGui left
// only a sliver of it in view, as if it had closed (Caitlin, 0.63.3).
void KeepRightEdge(const char* name);
// before Begin, for a window that sizes itself: until the player has moved
// it, it is moved left as it needs, so that none of it is past the right edge
// of a small game window (owner, 2026-12-31: the Hatchery's last buttons)
void KeepFirstPlaceInView(const char* name);
// the places saved for windows outside the game window are forgotten: they
// open in the game window, one below another from near its top-left corner
void ForgetOutsidePlaces();
void EndWindow();

void DrawTexture(Texture texture, ImVec2 p, float transparency = 1.0);

// the bold sans loaded at start-up at an exact size (8, 9, 10, 11, 15 or
// 17: the Hatchery's labels, headings and card), or null if there is none
// (none, too, where it lacks a letter of the text: Greek, Russian, Japanese...)
ImFont* NurseryFont(int size, std::string_view text = {});

void DisabledButton(const char* text);
bool ImageButton(Texture texture, bool enabled = true);

class TextureRect {
  public:
	Texture parent;
	int32_t x;
	int32_t y;
	int32_t w;
	int32_t h;
	bool flipped = false; // drawn with its left to the right
};
// (drawn at size, when given; else at the picture's own)
bool ImageButton(TextureRect texture, bool enabled = true, ImVec2 size = ImVec2(0, 0));
// the picture fitted, at its own shape, into a square button `side` pixels
// tall (as tall as the lists beside it)
bool ImageButtonFit(TextureRect tex, bool enabled, float side);

// A text box of several lines whose lines wrap at the box's width, with a
// scroll bar once they pass its height (ImGui 1.91's InputTextMultiline
// keeps each line on one line: the Owner's Kit's Notes ran out of the box;
// Caitlin, 2026-12-16). Lines break at spaces: a space turned into a line
// break on screen, a space again in `value`; a line break typed is kept. A
// word wider than the box breaks between two letters, with a line break of
// ours that `value` never has (Caitlin, 2026-12-18: a note typed without
// spaces still ran out of the box). At most maxLen bytes. True when `value`
// changed.
bool InputTextWrapped(const char* label, std::string& value, size_t maxLen, const ImVec2& size);

} // namespace ImGuiUtils
