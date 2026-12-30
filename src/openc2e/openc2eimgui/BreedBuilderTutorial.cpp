// The Breed Builder's tutorial (owner, 2026-12-27: "I think we need to build a
// tutorial for the Breed Builder"): the lessons of the Help's "Breed Builder
// Tutorial" (data/help/help-topics.md), a step at a time in a strip below the
// work, with a gold ring round what to press (his choice of four layouts,
// 2026-12-28: a pane beside the work left too much of the window empty). A
// lesson is a heading of that topic, and a step one of its numbered lines or
// bullets, so one added there is here too. What a step has the player press is
// the line below it there: "@show Look > Head" is the places to go through,
// then the control, by the names given to PointTo() where they are drawn.

#include "BreedBuilderInternal.h"
#include "HelpWindow.h"
#include "ImGuiUtils.h"
#include "common/Ascii.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureSpeech.h"
#include "UiLanguage.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fmt/format.h>
#include <imgui_internal.h>

namespace Openc2eImgui::Builder {

namespace {

const char* const TOPIC = "Breed Builder Tutorial";
const int LESSONS = 8;
const ImU32 WHITE = IM_COL32(255, 255, 255, 255), DIM = IM_COL32(150, 154, 164, 255);
bool s_lessons = false; // open
bool s_all = false; // every step of the lesson, not only the one
int s_lesson = -1, s_step = 0; // (-1: not read yet)
bool s_top = false;

// ---- the ring ----

std::map<std::string, bool> s_seen; // what was drawn this frame, and whether it is chosen
std::set<std::string> s_ring; // what to press, as of the last frame
std::string s_before; // the place to go to first, if that is what is ringed

std::string NameOf(const std::string& label) {
	std::string s = to_ascii_lowercase(label.substr(0, label.find("##")));
	while (!s.empty() && s.back() == ' ')
		s.pop_back();
	return s;
}
std::vector<std::string> Split(const std::string& s, const std::string& by) {
	std::vector<std::string> out;
	for (size_t at = 0; at <= s.size();) {
		const size_t end = std::min(s.find(by, at), s.size());
		if (end > at)
			out.push_back(s.substr(at, end - at));
		at = end + by.size();
	}
	return out;
}

// ---- where they are ----

int Lesson() {
	const int n = HelpSections(TOPIC);
	if (s_lesson < 0)
		std::sscanf(readPlayerSetting("breed-tutorial").c_str(), "%d %d", &s_lesson, &s_step); // ("2 3": the third lesson's fourth step)
	s_lesson = std::clamp(s_lesson, 0, std::max(0, n - 1));
	s_step = std::clamp(s_step, 0, std::max(0, (int)HelpSteps(TOPIC, s_lesson).size() - 1));
	return s_lesson;
}
void GoToStep(int lesson, int step) {
	if (lesson != s_lesson)
		s_top = true;
	s_lesson = lesson, s_step = step;
	Lesson();
	writePlayerSetting("breed-tutorial", fmt::format("{} {}", s_lesson, s_step));
}
// a lesson's beginning; the first goes along with the seven steps
void GoToLesson(int k) {
	GoToStep(k, k == 0 && PageNow() > 0 ? PageNow() - 1 : 0);
}
void PressStep(int step) {
	if (s_lesson == 0 && PageNow() > 0 && !TurnTo(step + 1))
		return;
	GoToStep(s_lesson, step);
}
// (each to its last step, or all of it looked at, and for half a minute at
// least, on this day or another; what comes after the eight is no lesson)
void Read(int k, bool through) {
	static int at = -1;
	static double since = 0;
	if (at != k)
		at = k, since = ImGui::GetTime();
	if (k >= LESSONS || !through || ImGui::GetTime() - since < 30)
		return;
	since = 1e18; // (once for each time it is opened)
	std::string read = readPlayerSetting("breed-tutorial-read"); // ("125": lessons 1, 2, and 5)
	const char c = char('1' + k);
	if (read.find(c) == std::string::npos)
		writePlayerSetting("breed-tutorial-read", read += c);
	if ((int)read.size() >= LESSONS)
		Achievements::note("star_pupil");
}

// ---- the strip ----

const float PAD_X = 12, PAD_Y = 8, WORDS = 62; // (WORDS: past the number)
const float DOT = 21;
const char* const ALL = "All Steps";
const char* const ONE = "One Step";
float ButtonsWidth() {
	return ButtonWidth(ALL) + ButtonWidth("Back") + std::max({ButtonWidth("Next Lesson"), ButtonWidth("Next Step"), ButtonWidth("Done")}) + 2 * ImGui::GetStyle().ItemSpacing.x;
}
bool Wide(float width) { // the buttons at the right of the words, not below them
	return width >= 760;
}
float WordsWidth(float width) {
	return width - WORDS - PAD_X - (Wide(width) ? ButtonsWidth() + 24 : 0);
}
float Row() {
	return ImGui::GetFrameHeight() + 2;
}

void Badge(ImDrawList* dl, ImVec2 c, float r, const std::string& number, bool done, bool now) {
	dl->AddCircleFilled(c, r, done ? IM_COL32(47, 107, 58, 255) : now ? GOLD : IM_COL32(27, 34, 48, 255));
	if (done) {
		const ImVec2 tick[3] = {c + ImVec2(-r * 0.45f, 0), c + ImVec2(-r * 0.1f, r * 0.4f), c + ImVec2(r * 0.5f, -r * 0.4f)};
		dl->AddPolyline(tick, 3, WHITE, 0, 2);
		return;
	}
	const std::string s = number.empty() ? "+" : number;
	const ImVec2 n = ImGui::CalcTextSize(s.c_str());
	dl->AddText(ImVec2(std::floor(c.x - n.x / 2 + 0.5f), std::floor(c.y - n.y / 2)), now ? IM_COL32(20, 25, 34, 255) : WHITE, s.c_str());
}

} // namespace

void OpenTutorial(int lesson, int step, bool all) {
	s_lessons = true, s_all = all;
	if (lesson >= 0)
		GoToStep(lesson, step);
}

void TutorialFollow(int page) {
	if (s_lessons && page > 0 && Lesson() == 0)
		GoToStep(0, page - 1);
}

void TutorialButton() {
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, ImGui::GetContentRegionAvail().x - ButtonWidth("Tutorial")));
	if (Choice("Tutorial", s_lessons)) {
		s_lessons = !s_lessons;
		if (s_lessons && Lesson() == 0)
			GoToLesson(0);
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip(s_lessons ? "Put the lessons away." : "Short lessons to follow as you work, from a first breed to one drawn by hand.");
}

float TutorialHeight(ImVec2 room) {
	if (!s_lessons || HelpSections(TOPIC) == 0)
		return 0;
	if (s_all)
		return std::floor(std::clamp(room.y * 0.42f, std::min(150.f, room.y / 2), 330.f));
	const int k = Lesson();
	const float words = HelpStepWords(TOPIC, k, s_step, WordsWidth(room.x), false);
	return std::ceil(std::max(PAD_Y * 2 + Row() + ImGui::GetTextLineHeight() + 5 + words, 78.f) + (Wide(room.x) ? 0 : Row() + 4));
}

void TutorialStrip(ImVec2 room) {
	const float high = TutorialHeight(room);
	if (high <= 0)
		return;
	const int now = Lesson(), lessons = HelpSections(TOPIC);
	const std::vector<HelpStep> steps = HelpSteps(TOPIC, now);
	const int n = (int)steps.size();
	const bool last = s_step >= n - 1, wide = Wide(room.x);
	Read(now, s_all || last);
	ImGui::PushStyleColor(ImGuiCol_ChildBg, s_all ? IM_COL32(20, 25, 34, 255) : IM_COL32(35, 50, 80, 255));
	ImGui::PushStyleColor(ImGuiCol_Border, GOLD);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(PAD_X, PAD_Y));
	BeginPanel("tutorial", ImVec2(0, high), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(2);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 corner = ImGui::GetWindowPos();
	const float width = ImGui::GetWindowWidth(), right = width - PAD_X, left = s_all ? PAD_X : WORDS;

	// which lesson: any of them, by name
	const std::string title = HelpSectionTitle(TOPIC, now);
	ImGui::SetCursorPos(ImVec2(left, PAD_Y));
	// (the lessons are the Help's: in the player's language already)
	const float titleW = (ImGui::g_TextAsIs++, ImGui::CalcTextSize(title.c_str()).x);
	ImGui::g_TextAsIs--;
	const ImVec2 menu(titleW + 24, ImGui::GetFrameHeight());
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 36, 58, 255));
	if (ImGui::Button("##lesson", menu))
		ImGui::OpenPopup("lessons");
	ImGui::PopStyleColor();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Another lesson");
	const ImVec2 m = ImGui::GetItemRectMin();
	{
		const ImGui::TextAsIs asIs;
		dl->AddText(m + ImVec2(4, ImGui::GetStyle().FramePadding.y), WHITE, title.c_str());
	}
	ImGui::RenderArrow(dl, ImVec2(m.x + menu.x - 17, m.y + 4), WHITE, ImGuiDir_Down, 0.75f);
	int go = -1;
	if (ImGui::BeginPopup("lessons")) {
		const ImGui::TextAsIs asIs;
		for (int i = 0; i < lessons; i++)
			if (ImGui::Selectable(HelpSectionTitle(TOPIC, i).c_str(), i == now))
				go = i;
		ImGui::EndPopup();
	}

	// how far along they are, and the way out
	const float close = ImGui::GetFrameHeight(), dots = right - close - 10 - n * DOT;
	int press = -1;
	if (dots > left + menu.x + 10)
		for (int i = 0; i < n; i++) {
			ImGui::PushID(i);
			ImGui::SetCursorPos(ImVec2(dots + i * DOT, PAD_Y));
			if (ImGui::InvisibleButton("dot", ImVec2(DOT, close)))
				press = i;
			if (ImGui::IsItemHovered() && !steps[i].name.empty())
				UiLanguage::keep(steps[i].name), ImGuiUtils::SetTooltip("%s", steps[i].name.c_str());
			Badge(dl, ImVec2(corner.x + dots + i * DOT + DOT / 2, corner.y + PAD_Y + close / 2), 8.5f, steps[i].number, i < s_step, i == s_step);
			ImGui::PopID();
		}
	ImGui::SetCursorPos(ImVec2(right - close, PAD_Y));
	if (ImGui::Button("x", ImVec2(close, 0)))
		s_lessons = false;
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Put the lessons away. Tutorial brings them back, at this step.");
	if (const std::string intro = HelpSectionIntro(TOPIC, now); !s_all) {
		const ImGui::TextAsIs asIs;
		if (left + menu.x + 14 + ImGui::CalcTextSize(intro.c_str()).x < dots - 10)
			dl->AddText(corner + ImVec2(left + menu.x + 14, PAD_Y + ImGui::GetStyle().FramePadding.y), DIM, intro.c_str());
	}

	const float foot = high - PAD_Y - ImGui::GetFrameHeight();
	if (s_all) {
		ImGui::SetCursorPos(ImVec2(PAD_X, PAD_Y + Row() + 2));
		BeginPanel("lesson", ImVec2(right - PAD_X, foot - 6 - (PAD_Y + Row() + 2)));
		if (s_top)
			ImGui::SetScrollY(0), s_top = false;
		DrawHelpSection(TOPIC, now);
		ImGui::EndChild();
	} else if (s_step < n) {
		const HelpStep& s = steps[s_step];
		Badge(dl, corner + ImVec2(31, wide ? high / 2 : PAD_Y + 26), 18, s.number, false, true);
		const float line = PAD_Y + Row() + 1;
		{
			const ImGui::TextAsIs asIs;
			dl->AddText(corner + ImVec2(left, line), GOLD, s.name.c_str());
		}
		if (!s_before.empty()) {
			const float at = left + (ImGui::g_TextAsIs++, ImGui::CalcTextSize(s.name.c_str()).x) + 14;
			ImGui::g_TextAsIs--;
			static const std::map<std::string, const char*> places = {{"your breeds", "(First, open your breed.)"}, {"to the steps", "(First, press Step by Step.)"}, {"a new breed", "(First, press Step by step.)"}, {"a drawing", "(First, choose a picture.)"}, {"a breed to draw", "(First, press Start, and choose Draw them yourself.)"}};
			const auto it = places.find(NameOf(s_before));
			const std::string first = it != places.end() ? it->second : fmt::format("(First, press {}.)", s_before);
			if (at + ImGui::CalcTextSize(first.c_str()).x < right - (wide ? ButtonsWidth() + 12 : 0))
				dl->AddText(corner + ImVec2(at, line), DIM, first.c_str());
		}
		ImGui::SetCursorPos(ImVec2(left, line + ImGui::GetTextLineHeight() + 4));
		HelpStepWords(TOPIC, now, s_step, WordsWidth(room.x), true);
	}

	// on, or back
	ImGui::SetCursorPos(ImVec2(right - ButtonsWidth(), foot));
	if (ImGui::Button(s_all ? ONE : ALL, ImVec2(ButtonWidth(ALL), 0)))
		s_all = !s_all, s_top = true;
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip(s_all ? "Only the step you are at." : "All of this lesson, to read through.");
	ImGui::SameLine();
	const bool atFirst = s_all ? now == 0 : s_step == 0;
	ImGui::BeginDisabled(atFirst);
	if (ImGui::Button("Back"))
		s_all ? go = now - 1 : press = s_step - 1;
	ImGui::EndDisabled();
	ImGui::SameLine();
	const bool on = s_all || last, end = on && now >= lessons - 1;
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.26f, 0.43f, 0.67f, 1));
	if (ImGui::Button(end ? "Done###next" : on ? "Next Lesson###next" : "Next Step###next", ImVec2(std::max({ButtonWidth("Next Lesson"), ButtonWidth("Next Step"), ButtonWidth("Done")}), 0))) {
		if (end)
			s_lessons = false;
		else if (on)
			go = now + 1;
		else
			press = s_step + 1;
	}
	ImGui::PopStyleColor();
	ImGui::EndChild();
	if (go >= 0)
		GoToLesson(go);
	else if (press >= 0)
		s_all = false, PressStep(press);
}

void PointAt(const char* label, ImVec2 a, ImVec2 b, bool on) {
	if (!s_lessons || !label)
		return;
	ImGuiWindow* w = ImGui::GetCurrentWindow();
	if (w->SkipItems)
		return;
	const std::string name = NameOf(label);
	if (!s_seen.emplace(name, on).second || !s_ring.count(name)) // (the first of that name only)
		return;
	// (it may stand out of its panel, whose own clipping would cut it)
	const ImRect in = w->InnerClipRect;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->PushClipRect(in.Min - ImVec2(5, 5), in.Max + ImVec2(5, 5));
	dl->AddRect(a - ImVec2(4, 4), b + ImVec2(4, 4), GOLD, 2, 0, 3);
	// scrolled out of sight: an arrow to it
	const float x = std::clamp((a.x + b.x) / 2, in.Min.x + 14, std::max(in.Min.x + 14, in.Max.x - 14));
	if (a.y >= in.Max.y - 4)
		dl->AddTriangleFilled(ImVec2(x - 11, in.Max.y - 15), ImVec2(x + 11, in.Max.y - 15), ImVec2(x, in.Max.y - 2), GOLD);
	else if (b.y <= in.Min.y + 4)
		dl->AddTriangleFilled(ImVec2(x - 11, in.Min.y + 15), ImVec2(x, in.Min.y + 2), ImVec2(x + 11, in.Min.y + 15), GOLD);
	dl->PopClipRect();
}
void PointTo(const char* name, bool on) {
	PointAt(name, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), on);
}

// The first of the places on the way that is there and is not where they are;
// at the end of it, whatever is not chosen yet
void TutorialEnd() {
	std::map<std::string, bool> seen;
	seen.swap(s_seen);
	s_ring.clear();
	s_before.clear();
	if (!s_lessons || s_all)
		return;
	const int lesson = Lesson();
	const auto steps = HelpSteps(TOPIC, lesson);
	if (s_step >= (int)steps.size() || steps[s_step].show.empty())
		return;
	std::vector<std::string> way = Split(steps[s_step].show, " > ");
	if (NameOf(way[0]) == "start" || lesson == 0)
		way.insert(way.begin(), "a new breed");
	else
		way.insert(way.begin(), "your breeds");
	if (NameOf(way[1]) != "advanced...")
		way.insert(way.begin() + 1, "to the steps");
	for (size_t i = 0; i < way.size(); i++) {
		bool there = false, chosen = false;
		std::set<std::string> open;
		for (auto& one : Split(way[i], " + "))
			if (const auto it = seen.find(NameOf(one)); it != seen.end()) {
				there = true, chosen |= it->second;
				if (!it->second)
					open.insert(it->first);
			}
		if (i + 1 == way.size())
			s_ring = open;
		else if (there && !chosen) {
			s_ring = open, s_before = way[i];
			return;
		}
	}
}

} // namespace Openc2eImgui::Builder

/* vim: set noet: */
