#include "UiTour.h"

#include "Engine.h"
#include "UiLanguage.h"
#include "common/backend/Backend.h"
#include "common/devenv.h"
#include "openc2eimgui/C2Kits.h"
#include "openc2eimgui/ImGuiUtils.h"

#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cfloat>
#include <fmt/core.h>
#include <fstream>
#include <imgui.h>
#include <imgui_internal.h>
#include <sstream>
#include <string>
#include <vector>

namespace UiTour {

namespace {

// what was drawn in the last frame, and where
struct Text {
	std::string text;
	ImVec2 at;
	ImGuiWindow* window;
};
std::vector<Text> s_drawing, s_drawn;

void textDrawn(const char* text, const char* end, const ImVec2& pos, const ImVec4& clip) {
	ImGuiContext* g = ImGui::GetCurrentContext();
	if (!g || !g->CurrentWindow || s_drawing.size() > 20000)
		return;
	const ImVec2 middle(pos.x + 4, pos.y + 6);
	if (middle.x < clip.x || middle.y < clip.y || middle.x > clip.z || middle.y > clip.w)
		return;
	s_drawing.push_back({std::string(text, end), middle, g->CurrentWindow});
}

int depthOf(const ImGuiWindow* w) { // (the larger, the nearer the front)
	auto& all = ImGui::GetCurrentContext()->Windows;
	for (int i = 0; i < all.Size; i++)
		if (all[i] == w)
			return i;
	return -1;
}

// where that English text is shown
bool find(std::string english, ImVec2& at) {
	int nth = 1;
	if (auto h = english.rfind(" #"); h != std::string::npos && h + 2 < english.size() && std::isdigit((unsigned char)english[h + 2])) {
		nth = std::atoi(english.c_str() + h + 2);
		english.resize(h);
	}
	// ("TEXT*": what begins with it)
	const bool begins = !english.empty() && english.back() == '*';
	if (begins)
		english.pop_back();
	const std::string shown = UiLanguage::shown(english);
	int front = -1;
	std::vector<const Text*> there;
	for (auto& t : s_drawn)
		if (t.text == shown || t.text == english || (begins && (t.text.starts_with(shown) || t.text.starts_with(english)))) {
			const int d = depthOf(t.window);
			if (d > front)
				front = d, there.clear();
			if (d == front)
				there.push_back(&t);
		}
	if ((int)there.size() < nth)
		return false;
	at = there[nth - 1]->at;
	return true;
}

} // namespace

void tick() {
	static const char* file = devenv("OPENC2E_UI_TOUR");
	if (!file)
		return;
	static std::vector<std::string> steps;
	static size_t next = 0;
	static int wait = 30, tried = 0, stage = 0;
	static std::vector<ImVec2> places;
	static bool begun = false;
	if (!begun) {
		begun = true;
		ImGui::g_TextDrawn = textDrawn;
		std::ifstream in(file);
		for (std::string line; std::getline(in, line);)
			if (!line.empty() && line[0] != '#')
				steps.push_back(line);
		fmt::print("* Tour: {} steps from {}\n", steps.size(), file);
	}
	s_drawn.swap(s_drawing);
	s_drawing.clear();
	if (next >= steps.size() || (wait > 0 && wait--))
		return;
	std::istringstream l(steps[next]);
	std::string cmd, rest;
	l >> cmd;
	std::getline(l, rest);
	rest.erase(0, std::min(rest.size(), rest.find_first_not_of(' ')));
	ImGuiIO& io = ImGui::GetIO();
	auto done = [&](int frames) {
		next++, wait = frames, tried = stage = 0;
	};
	if (cmd == "kit") {
		const size_t sp = rest.find(' ');
		const std::string id = rest.substr(0, sp), page = sp == std::string::npos ? "" : rest.substr(sp + 1);
		Openc2eImgui::OpenC2KitAt(id.c_str(), page.empty() ? nullptr : page.c_str());
		done(8);
	} else if (cmd == "kits") {
		Openc2eImgui::CloseC2Kits();
		done(3);
	} else if (cmd == "press" || cmd == "rpress" || cmd == "hover") {
		ImVec2 at;
		if (stage == 0) {
			if (!find(rest, at)) {
				if (++tried > 120) {
					fmt::print("* Tour: \"{}\" is not on screen\n", rest);
					done(1);
				}
				return;
			}
			io.AddMousePosEvent(at.x, at.y);
			if (cmd == "hover")
				done(40);
			else
				stage = 1, wait = 2;
		} else if (stage == 1) {
			io.AddMouseButtonEvent(cmd == "rpress" ? 1 : 0, true);
			stage = 2, wait = 1;
		} else {
			io.AddMouseButtonEvent(cmd == "rpress" ? 1 : 0, false);
			done(8);
		}
	} else if (cmd == "sweep") {
		if (stage == 0) {
			// (the front window and its panes)
			ImGuiWindow* front = nullptr;
			int d = -1;
			for (auto& t : s_drawn)
				if (const int k = depthOf(t.window); k > d && !(t.window->Flags & ImGuiWindowFlags_Tooltip))
					d = k, front = t.window->RootWindow;
			places.clear();
			for (auto& t : s_drawn)
				if (t.window->RootWindow == front)
					places.push_back(t.at);
			stage = 1;
		}
		if (places.empty())
			done(2);
		else {
			io.AddMousePosEvent(places.back().x, places.back().y);
			places.pop_back();
			wait = 2;
		}
	} else if (cmd == "close") {
		ImGuiContext* g = ImGui::GetCurrentContext();
		if (g->OpenPopupStack.Size > 0)
			ImGui::ClosePopupToLevel(0, true);
		io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		done(5);
	} else if (cmd == "away") {
		io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		done(3);
	} else if (cmd == "key") {
		const ImGuiKey k = rest == "enter" ? ImGuiKey_Enter : rest == "tab" ? ImGuiKey_Tab : ImGuiKey_Escape;
		io.AddKeyEvent(k, stage == 0);
		if (stage == 0)
			stage = 1, wait = 1;
		else
			done(5);
	} else if (cmd == "type") {
		io.AddInputCharactersUTF8(rest.c_str());
		done(5);
	} else if (cmd == "size") {
		int w = 0, h = 0;
		if (std::istringstream(rest) >> w >> h && w > 0 && h > 0)
			SDL_SetWindowSize(ImGuiUtils::DialogParent(), w, h);
		done(20);
	} else if (cmd == "wait") {
		done(std::max(1, std::atoi(rest.c_str())));
	} else if (cmd == "shot") {
		if (stage == 0)
			stage = 1, wait = 6;
		else {
			get_backend()->requestScreenshot(rest);
			done(2);
		}
	} else if (cmd == "quit") {
		fmt::print("* Tour: done\n");
		engine.done = true;
		done(1000000);
	} else {
		fmt::print("* Tour: \"{}\" is no step\n", steps[next]);
		done(1);
	}
}

} // namespace UiTour
