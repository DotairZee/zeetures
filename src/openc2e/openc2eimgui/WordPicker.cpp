// The teaching computers' word list (WordPicker.h).

#include "WordPicker.h"
#include "ImGuiUtils.h"

#include "Blackboard.h"
#include "Camera.h"
#include "C2KitsInternal.h"
#include "Engine.h"
#include "Openc2eImGui.h"
#include "PointerAgent.h"
#include "World.h"
#include "caosValue.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/oldCreature.h"

#include <fmt/core.h>
#include <imgui.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

namespace Openc2eImgui {

static AgentRef s_machine;
static bool s_open_next = false;
static bool s_seen_release = false; // (see DrawWordPicker)
static int s_quiet_frames = 0;
static float s_wx = 0, s_wy = 0; // where the hand was, in the world
static bool s_has_at = false;

// the verb computer and the feelings computer: their activate script steps
// one word on for a press by anything but the hand, wrapping after the last
static bool isTeachingComputer(Agent* a) {
	return a && a->family == 3 && a->genus == 3 && (a->species == 1 || a->species == 2);
}

bool WordPickerFits(Agent* a) {
	auto* b = dynamic_cast<Blackboard*>(a);
	return engine.version == 2 && b && isTeachingComputer(a) && b->wordCount() >= 2 && b->var[0].hasInt();
}

void OpenWordPicker(Agent* a) {
	if (!WordPickerFits(a))
		return;
	s_machine = AgentRef(a);
	s_open_next = true;
	s_seen_release = false;
	s_quiet_frames = 0;
	// by the hand (where the pointer is, for a mouse; where it was touched),
	// and kept there in the world as the view moves
	s_has_at = world.hand() != nullptr;
	if (s_has_at) {
		s_wx = world.hand()->pointerX();
		s_wy = world.hand()->pointerY();
	}
}

// the selected creature, if it is one that learns words
static oldCreature* learner(Agent*& agent) {
	agent = world.selectedcreature.get();
	auto* ca = agent ? dynamic_cast<CreatureAgent*>(agent) : nullptr;
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// a little tick (knows it) or dot (learning it) before a word, drawn rather
// than typed: the interface font has neither
static void progressMark(int familiarity) {
	ImVec2 p = ImGui::GetCursorScreenPos();
	const float h = ImGui::GetTextLineHeight();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	if (familiarity >= WORD_KNOWN) {
		const ImU32 green = IM_COL32(150, 220, 150, 255);
		dl->AddLine(ImVec2(p.x + 2, p.y + h * 0.55f), ImVec2(p.x + 5, p.y + h * 0.8f), green, 2.0f);
		dl->AddLine(ImVec2(p.x + 5, p.y + h * 0.8f), ImVec2(p.x + 10, p.y + h * 0.25f), green, 2.0f);
	} else if (familiarity > 0)
		dl->AddCircleFilled(ImVec2(p.x + 6, p.y + h * 0.55f), 2.5f, IM_COL32(255, 205, 110, 255));
	ImGui::Dummy(ImVec2(14, h));
	ImGui::SameLine(0, 2);
}

// developer aid: OPENC2E_TEST_WORD_PICKER="I[,F]" chooses the I'th word once
// the list has been open F frames (10) (open it with OPENC2E_TEST_CLICK's right
// click on a computer), and 40 ticks later prints the word the computer shows
static int s_test_frames = 0;
static unsigned int s_test_check = 0;

void DrawWordPicker() {
	if (engine.version != 2)
		return;
	if (s_test_check && world.tickcount >= s_test_check) {
		s_test_check = 0;
		if (auto* b = dynamic_cast<Blackboard*>(s_machine.get()))
			fmt::print("* WORD PICKER computer {} now at word {} \"{}\"\n", b->species, b->var[0].hasInt() ? b->var[0].getInt() : -99,
				b->var[0].hasInt() ? b->wordTextAt((size_t)std::max(0, b->var[0].getInt())) : std::string());
	}
	// ImGui closes popups on a right click outside them, and the right click
	// that asks for the list reaches ImGui a frame or two after the game: the
	// list opened at once closed again (a flash). So wait until ImGui has seen
	// that click end (or, if it never sees it, a few quiet frames)
	if (s_open_next) {
		const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
		if (ImGui::IsMouseReleased(ImGuiMouseButton_Right))
			s_seen_release = true;
		if (!down && (s_seen_release || ++s_quiet_frames > 6)) {
			s_open_next = false;
			ImGui::OpenPopup("TeachingComputerWords");
		}
	}
	if (s_has_at && engine.camera)
		ImGui::SetNextWindowPos(ImVec2(ImGuiUtils::WindowX((s_wx - engine.camera->getX()) * engine.zoom) + 8, (s_wy - engine.camera->getY()) * engine.zoom + Openc2eImGui::GetViewportOffsetTop() + 8));
	if (!ImGui::BeginPopup("TeachingComputerWords"))
		return;
	auto* b = dynamic_cast<Blackboard*>(s_machine.get());
	if (!b || !WordPickerFits(b)) {
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}
	ImGui::TextUnformatted(b->species == 1 ? "Verb computer: choose a word" : "Feelings computer: choose a word");
	Agent* who = nullptr;
	oldCreature* c = learner(who);
	if (c) {
		static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
		const int st = (int)c->getStage();
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.43f, 1.0f), "For %s (%s)", KitCreatureName(who).c_str(), st >= 0 && st < 7 ? stages[st] : "creature");
		ImGui::SameLine();
		ImGui::TextDisabled("   ticked: knows it; dotted: learning it");
	}
	ImGui::Separator();
	const int n = (int)b->wordCount(), current = b->var[0].getInt();
	const int rows = (n + 2) / 3;
	int chosen = -1;
	if (ImGui::BeginTable("words", 3, ImGuiTableFlags_SizingStretchSame)) {
		for (int r = 0; r < rows; r++) {
			ImGui::TableNextRow();
			for (int col = 0; col < 3; col++) {
				ImGui::TableSetColumnIndex(col);
				const int i = col * rows + r; // down the columns, in the computer's order
				if (i >= n)
					continue;
				const int id = (int)b->wordIdAt((size_t)i);
				const int familiarity = c && id >= 0 && (size_t)id < c->vocab.size() ? c->vocab[id] : 0;
				ImGui::PushID(i);
				if (c)
					progressMark(familiarity);
				const bool known = familiarity >= WORD_KNOWN;
				if (known)
					ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
				if (ImGui::Selectable(b->wordTextAt((size_t)i).c_str(), i == current, ImGuiSelectableFlags_DontClosePopups))
					chosen = i;
				if (known)
					ImGui::PopStyleColor();
				ImGui::PopID();
			}
		}
		ImGui::EndTable();
	}
	ImGui::Separator();
	ImGui::TextDisabled("Click a word: the computer turns to it, shows it, and says it.");
	const char* t = devenv("OPENC2E_TEST_WORD_PICKER");
	const char* wait = t ? strchr(t, ',') : nullptr;
	if (t && chosen < 0 && ++s_test_frames == (wait ? std::max(1, atoi(wait + 1)) : 10)) {
		chosen = std::min(n - 1, std::max(0, atoi(t)));
		s_test_check = world.tickcount + 40;
	}
	if (chosen >= 0) {
		// one word before it, then a press from the computer itself: its own
		// script steps on to the word and does the rest; the presser's reward
		// goes nowhere (not a creature). Before the first word is the last
		// (the scripts wrap after it), not -1: should anything else start a
		// script on the computer before that press runs (a creature's pull,
		// activate 2, the tick after a pick), the press is lost, and with -1
		// in OBV0 its scripts drew its word display at base -3, which wraps
		// to the computer's whole picture: a copy of it flashed down and
		// right of it, every fourth frame, until a press stepped it on (a
		// playtester, 2026-12-10)
		b->var[0] = caosValue((chosen + n - 1) % n);
		// (the press starts now, not from the queue at the end of the next
		// tick, so its step runs first, before a pull in that tick takes its
		// place: then the word the player chose was lost)
		if (!b->fireScript(1, b, {}, {}))
			b->queueScript(1, AgentRef(b));
		if (devenv("OPENC2E_TEST_WORD_PICKER"))
			fmt::print("* WORD PICKER chose {} \"{}\" on computer {}\n", chosen, b->wordTextAt((size_t)chosen), b->species);
	}
	ImGui::EndPopup();
}

} // namespace Openc2eImgui
