#include "UiTour.h"

#include "Engine.h"
#include "PixelText.h"
#include "UiLanguage.h"
#include "common/backend/Backend.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Experiments.h"
#include "World.h"
#include "PointerAgent.h"
#include "openc2eimgui/C2Kits.h"
#include "openc2eimgui/FilesPreferences.h"
#include "openc2eimgui/HelpWindow.h"
#include "openc2eimgui/ImGuiUtils.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <chrono>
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

// what can be pressed or hovered, too: a button with a picture has no text
struct Item {
	ImRect box;
	ImGuiWindow* window;
};
std::vector<Item> s_placing, s_placed;

void itemPlaced(const ImVec2& min, const ImVec2& max) {
	ImGuiWindow* w = ImGui::GetCurrentContext()->CurrentWindow;
	ImRect r(min, max);
	r.ClipWithFull(w->ClipRect);
	if (r.GetWidth() >= 4 && r.GetHeight() >= 4 && s_placing.size() < 20000)
		s_placing.push_back({r, w});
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
	int front = -1;
	std::vector<const Text*> there;
	for (auto& t : s_drawn) {
		std::string shown = UiLanguage::shown(english, UiLanguage::windowName(t.window));
		if (ImGui::g_Mirrored) // (Arabic is drawn with its letters joined)
			shown = PixelText::encode(PixelText::joined(PixelText::decode(shown)));
		if (t.text == shown || t.text == english || (begins && (t.text.starts_with(shown) || t.text.starts_with(english)))) {
			const int d = depthOf(t.window);
			if (d > front)
				front = d, there.clear();
			if (d == front)
				there.push_back(&t);
		}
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
		ImGui::g_ItemPlaced = itemPlaced;
		std::ifstream in(file);
		for (std::string line; std::getline(in, line);)
			if (!line.empty() && line[0] != '#')
				steps.push_back(line);
		fmt::print("* Tour: {} steps from {}\n", steps.size(), file);
	}
	s_drawn.swap(s_drawing);
	s_drawing.clear();
	s_placed.swap(s_placing);
	s_placing.clear();
	static auto last = std::chrono::steady_clock::now(); // (when the last step was done)
	if (next >= steps.size() || (wait > 0 && wait--))
		return;
	g_unseenFrames = true;
	std::istringstream l(steps[next]);
	std::string cmd, rest;
	l >> cmd;
	std::getline(l, rest);
	rest.erase(0, std::min(rest.size(), rest.find_first_not_of(' ')));
	ImGuiIO& io = ImGui::GetIO();
	auto done = [&](int frames) {
		next++, wait = frames, tried = stage = 0;
		last = std::chrono::steady_clock::now();
	};
	if (cmd == "kit") {
		const size_t sp = rest.find(' ');
		const std::string id = rest.substr(0, sp), page = sp == std::string::npos ? "" : rest.substr(sp + 1);
		Openc2eImgui::OpenC2KitAt(id.c_str(), page.empty() ? nullptr : page.c_str());
		done(8);
	} else if (cmd == "help") {
		Openc2eImgui::OpenHelpForTest(rest);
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
	} else if (cmd == "sweep") { // (all over the front window, for its tips; "sweep 60": at 60 places at most;
		// "sweep NAME": over that window)
		if (stage == 0) {
			// (the front window and its panes)
			ImGuiWindow* front = nullptr;
			int d = -1;
			for (auto& t : s_drawn)
				if (const int k = depthOf(t.window); k > d && !(t.window->Flags & ImGuiWindowFlags_Tooltip))
					d = k, front = t.window->RootWindow;
			if (!rest.empty() && !std::isdigit((unsigned char)rest[0]))
				if (ImGuiWindow* named = ImGui::FindWindowByName(rest.c_str()))
					front = named->RootWindow;
			places.clear();
			std::vector<ImRect> boxes;
			for (auto& i : s_placed)
				if (i.window->RootWindow == front)
					places.push_back(i.box.GetCenter()), boxes.push_back(i.box);
			for (auto& t : s_drawn) // (not the words on a button just listed)
				if (t.window->RootWindow == front && std::none_of(boxes.begin(), boxes.end(), [&](const ImRect& b) { return b.GetWidth() < 400 && b.Contains(t.at); }))
					places.push_back(t.at);
			// (a long table: some of its rows are enough)
			const size_t most = std::atoi(rest.c_str()) > 1 ? std::atoi(rest.c_str()) : 260, all = places.size();
			if (all > most) {
				std::vector<ImVec2> some(places.begin(), places.begin() + most / 2);
				for (size_t i = most / 2; i < most; i++)
					some.push_back(places[most / 2 + (i - most / 2) * (all - most / 2) / (most - most / 2)]);
				places.swap(some);
			}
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
	} else if (cmd == "x") { // the front window's own close button
		if (stage == 0) {
			ImGuiWindow* front = nullptr;
			int d = -1;
			for (auto& t : s_drawn)
				if (const int k = depthOf(t.window); k > d && !(t.window->Flags & ImGuiWindowFlags_Tooltip) && t.window->RootWindow->HasCloseButton)
					d = k, front = t.window->RootWindow;
			if (!front)
				return done(1);
			const float h = front->TitleBarHeight;
			io.AddMousePosEvent(front->Pos.x + front->Size.x - h / 2, front->Pos.y + h / 2);
			stage = 1, wait = 2;
		} else {
			io.AddMouseButtonEvent(0, stage == 1);
			if (stage == 1)
				stage = 2, wait = 1;
			else
				done(8);
		}
	} else if (cmd == "wheel") { // (down where the mouse is, "wheel 5": five notches)
		io.AddMouseWheelEvent(0, -(float)std::atoi(rest.c_str()));
		done(10);
	} else if (cmd == "point") {
		io.AddMousePosEvent((float)std::atof(rest.c_str()), rest.find(' ') == std::string::npos ? 0.0f : (float)std::atof(rest.c_str() + rest.find(' ')));
		done(40);
	} else if (cmd == "away") {
		io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		done(3);
	} else if (cmd == "key") {
		const ImGuiKey k = rest == "enter" ? ImGuiKey_Enter : rest == "tab" ? ImGuiKey_Tab : rest == "comma" ? ImGuiKey_Comma : ImGuiKey_Escape;
		io.AddKeyEvent(k, stage == 0);
		if (stage == 0)
			stage = 1, wait = 1;
		else
			done(5);
	} else if (cmd == "type") {
		io.AddInputCharactersUTF8(rest.c_str());
		done(5);
	} else if (cmd == "say") {
		if (std::shared_ptr<Agent> who = world.selectedcreature.lock(); who && world.hand())
			((Agent*)world.hand())->moveTo(who->x, who->y, true);
		handSays(rest);
		done(5);
	} else if (cmd == "slap" || cmd == "tickle") { // (as the hand's click on them does)
		if (std::shared_ptr<Agent> who = world.selectedcreature.lock(); who && world.hand())
			who->queueScript(cmd == "slap" ? 0 : 1, world.hand());
		done(5);
	} else if (cmd == "size") {
		int w = 0, h = 0;
		if (std::istringstream(rest) >> w >> h && w > 0 && h > 0)
			SDL_SetWindowSize(ImGuiUtils::DialogParent(), w, h);
		done(20);
	} else if (cmd == "freeze") { // (step by step, as the world gets round to each)
		namespace Ex = Experiments;
		float x, y;
		std::shared_ptr<Agent> who = world.selectedcreature.lock();
		const bool late = std::chrono::steady_clock::now() - last > std::chrono::seconds(45);
		if (Ex::pod() == Ex::Pod::FROZEN || late) {
			if (late)
				fmt::print("* Tour: the creature is not frozen: the cabinet is {} ({})\n", Ex::podWords(), Ex::statusLine());
			done(10);
			return;
		}
		if (!Ex::unlocked())
			Ex::unlock("test");
		else if (who && Ex::cabinetMiddle(x, y)) {
			if (Ex::pod() == Ex::Pod::EMPTY) {
				who->moveTo(x - who->getWidth() / 2.0f, y - who->getHeight() / 2.0f, true);
				Ex::handDropped(who.get(), (Agent*)world.hand());
			} else if (Ex::pod() == Ex::Pod::LOADED)
				Ex::handClick(x, y);
		}
		wait = 6;
	} else if (cmd == "folder") {
		Openc2eImgui::FilesTestChoose(false, rest);
		done(20);
	} else if (cmd == "wait") {
		done(std::max(1, std::atoi(rest.c_str())));
	} else if (cmd == "shot") {
		// (as they would be found: what the world's next ticks change is there)
		if (stage == 0) {
			if (std::chrono::steady_clock::now() - last > std::chrono::milliseconds(400))
				stage = 1, wait = 6;
		} else {
			g_unseenFrames = false;
			get_backend()->requestScreenshot(rest);
			// where in it the windows are, but for the bars around the game
			ImRect all(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
			for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows)
				if (w->WasActive && !w->Hidden && w == w->RootWindow && w->Size.x > 20 && w->Size.y > 20 && std::strncmp(w->Name, "##c2", 4) && std::strcmp(w->Name, "MainMenuBar") && std::strcmp(w->Name, "Statusbar"))
					all.Add(w->Rect());
			// (OPENC2E_UI_TOUR_TEXTS=1: and what was drawn, and where, beside
			// it, to compare two builds by)
			if (devenv("OPENC2E_UI_TOUR_TEXTS")) {
				std::ofstream out(rest + ".txt");
				for (auto& t : s_drawn)
					if (t.window && t.window->WasActive)
						out << fmt::format("{}\t{:.0f}\t{:.0f}\t{}\n", t.window->Name, t.at.x, t.at.y, t.text);
			}
			if (all.Min.x < all.Max.x)
				fmt::print("* Tour picture: {} {:.0f} {:.0f} {:.0f} {:.0f}\n", rest, ImGui::g_Mirrored ? io.DisplaySize.x - all.Max.x : all.Min.x, all.Min.y, all.GetWidth(), all.GetHeight());
			done(2);
		}
	} else if (cmd == "quit") {
		fmt::print("* Tour: done\n");
		engine.done = true;
		SDL_Event e{};
		e.type = SDL_EVENT_QUIT; // (a box before the world is open looks for this)
		SDL_PushEvent(&e);
		done(1000000);
	} else {
		fmt::print("* Tour: \"{}\" is no step\n", steps[next]);
		done(1);
	}
}

} // namespace UiTour
