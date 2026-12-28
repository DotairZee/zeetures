#include "SlotBox.h"

#include "ImGuiUtils.h"
#include "creatures/BreedSlots.h"

#include <algorithm>
#include <cstdio>
#include <fmt/format.h>
#include <imgui.h>
#include <map>

namespace {
struct Field {
	char text[5] = ""; // (four letters)
	int shown = -2; // the slot it was last filled in from
	int frame = -2;
	void set(int slot) {
		std::snprintf(text, sizeof(text), "%s", slot < 0 ? "" : breedSlotName(slot).c_str());
		shown = slot;
	}
};

int LettersOnly(ImGuiInputTextCallbackData* d) {
	if (d->EventChar >= 'A' && d->EventChar <= 'Z')
		d->EventChar += 'a' - 'A';
	return d->EventChar < 'a' || d->EventChar > 'z';
}
} // namespace

bool SlotBox(const char* id, int& slot, const std::set<int>& used, const std::function<std::string(int)>& why, std::string* problem) {
	static std::map<ImGuiID, Field> fields;
	ImGui::PushID(id);
	Field& f = fields[ImGui::GetID("field")];
	const int frame = ImGui::GetFrameCount();
	// (anew, or the slot was changed from outside)
	if (f.shown != slot || frame > f.frame + 1 || frame < f.frame)
		f.set(slot);
	f.frame = frame;

	auto inTheWay = [&](int s) { return s < 0 || s == slot ? std::string() : why(s); };
	const ImGuiStyle& style = ImGui::GetStyle();
	const ImVec2 at = ImGui::GetCursorScreenPos();
	const float wide = ImGui::CalcTextSize("wwww").x + style.FramePadding.x * 2 + 4;
	const bool red = !inTheWay(breedSlotFromName(f.text)).empty();
	if (red)
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.45f, 0.4f, 1));
	ImGui::SetNextItemWidth(wide);
	ImGui::InputTextWithHint("##text", "slot", f.text, sizeof(f.text), ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_AutoSelectAll, LettersOnly);
	if (red)
		ImGui::PopStyleColor();
	const bool typing = ImGui::IsItemActive();
	if (ImGui::IsItemHovered() && !typing)
		ImGuiUtils::SetTooltip("Type a slot, one to four letters, or choose one from the list.");
	if (!typing && !f.text[0])
		f.set(slot); // (emptied and left)
	int now = breedSlotFromName(f.text);
	std::string trouble = inTheWay(now);
	if (!typing && now >= 0 && trouble.empty())
		slot = f.shown = now;

	ImGui::SameLine(0, 0);
	if (ImGui::ArrowButton("##open", ImGuiDir_Down))
		ImGui::OpenPopup("##list");
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("The slots that are free.");
	if (ImGui::IsPopupOpen("##list")) {
		// under the field, or over it where there is no room
		const float row = ImGui::GetTextLineHeightWithSpacing(), high = row * 10;
		const ImGuiViewport* screen = ImGui::GetMainViewport();
		const float under = at.y + ImGui::GetFrameHeight();
		const bool over = under + high + style.WindowPadding.y * 2 > screen->WorkPos.y + screen->WorkSize.y;
		ImGui::SetNextWindowPos(ImVec2(at.x, over ? at.y : under), ImGuiCond_Always, ImVec2(0, over ? 1.f : 0.f));
		if (ImGui::BeginPopup("##list")) {
			std::set<int> taken;
			for (int s : used)
				if (s >= 0 && s < BREED_SLOTS && !inTheWay(s).empty())
					taken.insert(s);
			// (its length is said beforehand: unknown in the first frame, it could
			// not be scrolled in it)
			ImGui::SetNextWindowContentSize(ImVec2(0, (BREED_SLOTS - (int)taken.size()) * row));
			if (ImGui::IsWindowAppearing()) // (at the one chosen)
				ImGui::SetNextWindowScroll(ImVec2(0, slot < 0 ? 0 : std::max(0.f, (float)(slot - (int)std::distance(taken.begin(), taken.lower_bound(slot)) - 3) * row)));
			bool chosen = false;
			if (ImGui::BeginChild("##rows", ImVec2(wide + style.ScrollbarSize, high))) {
				ImGuiListClipper rows;
				rows.Begin(BREED_SLOTS - (int)taken.size(), row);
				while (rows.Step())
					for (int r = rows.DisplayStart; r < rows.DisplayEnd; r++) {
						int s = r; // (the r-th that is free)
						for (int t : taken)
							if (t <= s)
								s++;
						if (ImGui::Selectable(breedSlotName(s).c_str(), s == slot))
							f.set(now = slot = s), trouble.clear(), chosen = true;
					}
			}
			ImGui::EndChild();
			if (chosen)
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
	}
	ImGui::PopID();
	if (problem)
		*problem = typing ? "" : trouble;
	return now >= 0 && trouble.empty();
}
