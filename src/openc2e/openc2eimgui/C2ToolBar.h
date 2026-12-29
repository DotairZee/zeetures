#pragma once

#include "Camera.h"

#include <string>

namespace Openc2eImgui {

int GetC2ToolBarHeight();
void DrawC2Toolbar();
// File > Save World (also Ctrl+S): saves the world now and says how it went
void SaveWorldNow();
// how the interface moves the view to a place or creature: a glide with
// Camera > Smooth Scrolling on, else a jump
panstyle UiPanStyle();

// The player's shortcuts (File > Preferences > Keys). RunShortcut does the
// action of a key pressed over the world (Ctrl and Shift as held) and says
// whether it was one; a letter or number alone is never one (speech), nor
// Space while the hand types a speech bubble.
bool RunShortcut(int key, bool ctrl, bool shift);
// whether a key may be a shortcut at all
bool ShortcutAllowed(int key, bool ctrl, bool shift);
// a key is being chosen in Preferences: keys and letters do nothing else
bool CapturingShortcut();
// W, A, S and D move the view, as the arrow keys do
bool WasdMovesView();
// the key that does an action ("save"), as shown in the menus, or ""
std::string ShortcutText(const char* action);

// What the mouse wheel does over the world (Preferences > Keys > Mouse wheel;
// Caitlin's request, 2026-12-11): on its own, and with Shift, Ctrl or Alt
// held. The usual: up and down; sideways with Shift or Alt; zoom with Ctrl.
enum WheelAction { WHEEL_UPDOWN, WHEEL_SIDEWAYS, WHEEL_ZOOM, WHEEL_NOTHING };
// mod: 0 none, 1 Shift, 2 Ctrl, 3 Alt
WheelAction WheelActionFor(int mod);

} // namespace Openc2eImgui