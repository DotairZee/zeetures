#pragma once

// Whether the mouse is over the interface (a kit, the menus and toolbars,
// the status bar, any ImGui window), for the two things that must agree:
// the engine leaves the hand undrawn there (it would be behind the window),
// and the SDL backend shows the system pointer instead.
//
// ImGui's own answer (its hovered window, and WantCaptureMouse) is "no"
// while a mouse button pressed over the world is still held, so the
// interface does not take a drag that began in the world. Asked that way,
// a creature dragged by the hand over a kit, with the button held, had no
// pointer at all: the hand was drawn behind the kit and the system pointer
// was hidden (a player's stream, 2026-11-30). This asks where the mouse is,
// whoever owns the button.

#include <imgui.h>
#include <imgui_internal.h>

namespace UiPointer {

inline bool overInterface() {
	if (!ImGui::GetCurrentContext())
		return false;
	ImGuiContext& g = *GImGui;
	if (g.HoveredWindow)
		return true;
	if (!ImGui::IsMousePosValid(&g.IO.MousePos))
		return false;
	ImGuiWindow* window = nullptr;
	ImGuiWindow* underMoving = nullptr;
	ImGui::FindHoveredWindowEx(g.IO.MousePos, false, &window, &underMoving);
	return window != nullptr;
}

} // namespace UiPointer
