// The Breed Builder's tutorial (owner, 2026-12-27: "I think we need to build a
// tutorial for the Breed Builder"): the lessons of the Help's "Breed Builder
// Tutorial" (data/help/help-topics.md), one at a time in a pane beside the
// work, so that they can be followed without going between windows. A lesson is
// a heading of that topic, so one added there is here too.

#include "BreedBuilderInternal.h"
#include "HelpWindow.h"
#include "ImGuiUtils.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureSpeech.h"

#include <algorithm>
#include <cstdlib>
#include <fmt/format.h>

namespace Openc2eImgui::Builder {

namespace {

const char* const TOPIC = "Breed Builder Tutorial";
const int LESSONS = 8;
bool s_lessons = false; // open
int s_lesson = -1; // (-1: not read yet)
bool s_top = false;

int Lesson() {
	const int n = HelpSections(TOPIC);
	if (s_lesson < 0)
		s_lesson = std::atoi(readPlayerSetting("breed-tutorial").c_str());
	return s_lesson = std::clamp(s_lesson, 0, std::max(0, n - 1));
}
void GoToLesson(int k) {
	s_lesson = k, s_top = true;
	writePlayerSetting("breed-tutorial", fmt::format("{}", Lesson()));
}
// (each looked at for half a minute, on this day or another; what comes after
// the eight is no lesson)
void Read(int k) {
	static int at = -1;
	static double since = 0;
	if (at != k)
		at = k, since = ImGui::GetTime();
	if (k >= LESSONS || ImGui::GetTime() - since < 30)
		return;
	since = 1e18; // (once for each time it is opened)
	std::string read = readPlayerSetting("breed-tutorial-read"); // ("125": lessons 1, 2, and 5)
	const char c = char('1' + k);
	if (read.find(c) == std::string::npos)
		writePlayerSetting("breed-tutorial-read", read += c);
	if ((int)read.size() >= LESSONS)
		Achievements::note("star_pupil");
}

} // namespace

void OpenTutorial(int lesson) {
	s_lessons = true;
	if (lesson >= 0)
		GoToLesson(lesson);
}

void TutorialButton() {
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, ImGui::GetContentRegionAvail().x - ButtonWidth("Tutorial")));
	if (Choice("Tutorial", s_lessons))
		s_lessons = !s_lessons;
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip(s_lessons ? "Put the lessons away." : "Short lessons to follow as you work, from a first breed to one drawn by hand.");
}

ImVec2 TutorialRoom() {
	if (!s_lessons || HelpSections(TOPIC) == 0)
		return ImVec2(0, 0);
	const ImVec2 room = ImGui::GetContentRegionAvail();
	if (room.x >= 980)
		return ImVec2(std::clamp(std::floor(room.x * 0.25f), 320.f, 380.f), 0);
	if (room.y >= 560)
		return ImVec2(room.x, std::floor(room.y * 0.36f));
	// (no room for both: in the Help's own window)
	s_lessons = false;
	OpenHelpTopic(TOPIC);
	return ImVec2(0, 0);
}

void TutorialPane() {
	ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(20, 25, 34, 255));
	BeginPanel("tutorial", ImVec2(0, 0), ImGuiChildFlags_Borders);
	ImGui::PopStyleColor();
	const int n = HelpSections(TOPIC), now = Lesson();
	Read(now);
	int go = -1;
	// which one: any of them, by name
	const float close = ImGui::GetFrameHeight();
	ImGui::SetNextItemWidth(-close - ImGui::GetStyle().ItemSpacing.x);
	if (ImGui::BeginCombo("##lesson", HelpSectionTitle(TOPIC, now).c_str(), ImGuiComboFlags_HeightLargest)) {
		for (int i = 0; i < n; i++)
			if (ImGui::Selectable(HelpSectionTitle(TOPIC, i).c_str(), i == now))
				go = i;
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (ImGui::Button("x", ImVec2(close, 0)))
		s_lessons = false;
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Put the lessons away. Tutorial brings them back, at this one.");
	// its words, over the two buttons
	BeginPanel("lesson", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - 4));
	if (s_top)
		ImGui::SetScrollY(0), s_top = false;
	ImGui::Dummy(ImVec2(0, 2));
	DrawHelpSection(TOPIC, now);
	ImGui::EndChild();
	ImGui::Dummy(ImVec2(0, 0));
	ImGui::BeginDisabled(now == 0);
	if (ImGui::Button("Back"))
		go = now - 1;
	ImGui::EndDisabled();
	const char* const next = "Next Lesson";
	ImGui::SameLine();
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, ImGui::GetContentRegionAvail().x - ButtonWidth(next)));
	ImGui::BeginDisabled(now >= n - 1);
	if (Choice(next, true))
		go = now + 1;
	ImGui::EndDisabled();
	ImGui::EndChild();
	if (go >= 0)
		GoToLesson(go);
}

} // namespace Openc2eImgui::Builder

/* vim: set noet: */
