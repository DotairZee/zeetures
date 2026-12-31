// Lock/Unlock and Disable/Enable (LockMenu.h).

#include "LockMenu.h"
#include "ImGuiUtils.h"

#include "AgentRef.h"
#include "Camera.h"
#include "Engine.h"
#include "ObjectLocks.h"
#include "Openc2eImGui.h"
#include "PointerAgent.h"
#include "World.h"

#include <fmt/core.h>
#include <imgui.h>

namespace Openc2eImgui {

static AgentRef s_thing;
static bool s_openNext = false, s_seenRelease = false;
static int s_quietFrames = 0;
static float s_atX = 0, s_atY = 0; // where the hand was, in the world

void OpenLockMenu(Agent* a) {
	if (ObjectLocks::kindOf(a) == ObjectLocks::Kind::NONE || !world.hand())
		return;
	s_thing = AgentRef(a);
	s_openNext = true;
	s_seenRelease = false;
	s_quietFrames = 0;
	s_atX = (float)world.hand()->pointerX();
	s_atY = (float)world.hand()->pointerY();
}

void DrawLockMenu() {
	// (opened once ImGui has seen the right click end, which would otherwise
	// close it again: DrawWordPicker)
	if (s_openNext) {
		const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
		if (ImGui::IsMouseReleased(ImGuiMouseButton_Right))
			s_seenRelease = true;
		if (!down && (s_seenRelease || ++s_quietFrames > 6)) {
			s_openNext = false;
			ImGui::OpenPopup("ObjectLockMenu");
		}
	}
	if (engine.camera)
		ImGui::SetNextWindowPos(ImVec2(ImGuiUtils::WindowX((s_atX - engine.camera->getX()) * engine.zoom) + 8, (s_atY - engine.camera->getY()) * engine.zoom + Openc2eImGui::GetViewportOffsetTop() + 8),
			ImGuiCond_Appearing);
	if (!ImGui::BeginPopup("ObjectLockMenu"))
		return;
	Agent* a = s_thing.get();
	const ObjectLocks::Kind kind = ObjectLocks::kindOf(a);
	if (kind == ObjectLocks::Kind::NONE)
		ImGui::CloseCurrentPopup();
	else {
		const bool locked = ObjectLocks::locked(a);
		const char* what = kind == ObjectLocks::Kind::DOOR ? (locked ? "Unlock" : "Lock") : (locked ? "Enable" : "Disable");
		if (ImGui::MenuItem(fmt::format("{} the {}", what, ObjectLocks::nameFor(a)).c_str()))
			ObjectLocks::setLocked(a, !locked);
	}
	ImGui::EndPopup();
}

} // namespace Openc2eImgui
