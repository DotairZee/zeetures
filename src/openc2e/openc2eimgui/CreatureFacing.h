#pragma once

// Which way a creature on a kit's page faces, and the four small arrows that
// choose it: in the Breed Builder's previews and on the Hatchery's Breeds
// tab (suggested by Plague Bunni and Caitlin Koi, 2027-01-01: one who stands
// still however the player turns them, instead of going round by themselves).

#include "ImGuiUtils.h"

#include <imgui.h>

namespace Openc2eImgui {

enum Facing { FACING_RIGHT = 1, FACING_YOU, FACING_LEFT, FACING_AWAY };

// a part's picture, standing with its limbs straight (C2's ten: four facing
// right, four facing left, one toward you, one away)
inline int StandingPicture(int facing) {
	return facing == FACING_YOU ? 8 : facing == FACING_AWAY ? 9 : facing == FACING_LEFT ? 5 : 1;
}
// (a row of ZORDER below)
inline int DirectionOf(int facing) {
	return facing == FACING_YOU ? 2 : facing == FACING_AWAY ? 3 : facing == FACING_LEFT ? 1 : 0;
}
// the order the parts are drawn in, for each direction (right, left, toward
// you, away), as SkeletalCreature's: by the engine's order of the parts
// (body, head, thighs, upper arms, tail root, shins, lower arms, feet, tail tip)
inline const int ZORDER[4][14] = {{6, 13, 2, 7, 11, 4, 9, 0, 1, 5, 3, 8, 10, 12},
	{6, 13, 3, 8, 12, 5, 10, 0, 1, 2, 7, 11, 4, 9},
	{6, 13, 2, 4, 9, 5, 3, 7, 8, 10, 0, 11, 12, 1},
	{2, 4, 9, 1, 5, 3, 7, 8, 10, 11, 12, 0, 6, 13}};

inline float FacingArrowsWidth() {
	return 4 * ImGui::GetFrameHeight() + 3 * 2;
}
// the arrows, in a row; `facing` is the one lit (0: none), and is changed to
// the one pressed (true then)
inline bool FacingArrows(int& facing) {
	static const struct {
		ImGuiDir arrow;
		int facing;
		const char* says;
	} WAYS[4] = {{ImGuiDir_Left, FACING_LEFT, "Facing left"}, {ImGuiDir_Down, FACING_YOU, "Facing you"}, {ImGuiDir_Up, FACING_AWAY, "Facing away"}, {ImGuiDir_Right, FACING_RIGHT, "Facing right"}};
	const int was = facing;
	bool pressed = false;
	const char* over = nullptr;
	ImGui::PushID("facing");
	{
		const float x = ImGui::GetCursorScreenPos().x;
		const ImGui::KeepLeftToRight kept(x, x + FacingArrowsWidth()); // (left is left in every language, as the creature is)
		for (int i = 0; i < 4; i++) {
			if (i)
				ImGui::SameLine(0, 2);
			ImGui::PushID(i);
			ImGui::PushStyleColor(ImGuiCol_Button, WAYS[i].facing == was ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
			if (ImGui::ArrowButton("##turn", WAYS[i].arrow))
				facing = WAYS[i].facing, pressed = true;
			ImGui::PopStyleColor();
			if (ImGui::IsItemHovered())
				over = WAYS[i].says;
			ImGui::PopID();
		}
	}
	ImGui::PopID();
	if (over)
		ImGuiUtils::SetTooltip("%s", over);
	return pressed;
}

} // namespace Openc2eImgui
