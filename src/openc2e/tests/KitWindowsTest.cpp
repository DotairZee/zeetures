// Kits in their own windows (Dear ImGui's multi-viewports, with stand-in OS
// windows): which OS window a kit is drawn in, after the layering fixes in
// externals/imgui/imgui.cpp (a player's video, 2026-12-02).

#include "imgui.h"
#include "imgui_internal.h"

#include <functional>
#include <gtest/gtest.h>
#include <map>

namespace {

std::map<ImGuiViewport*, ImVec2> s_pos, s_size;

struct Context {
	ImGuiContext* ctx;
	Context() {
		ctx = ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.IniFilename = nullptr;
		io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
		io.BackendFlags |= ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports;
		io.ConfigViewportsNoAutoMerge = false;
		io.DisplaySize = ImVec2(800, 600);
		io.DeltaTime = 1.0f / 60.0f;
		unsigned char* px;
		int w, h;
		io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
		ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
		pio.Platform_CreateWindow = [](ImGuiViewport*) {};
		pio.Platform_DestroyWindow = [](ImGuiViewport*) {};
		pio.Platform_ShowWindow = [](ImGuiViewport*) {};
		pio.Platform_SetWindowPos = [](ImGuiViewport* v, ImVec2 p) { s_pos[v] = p; };
		pio.Platform_GetWindowPos = [](ImGuiViewport* v) { return s_pos[v]; };
		pio.Platform_SetWindowSize = [](ImGuiViewport* v, ImVec2 s) { s_size[v] = s; };
		pio.Platform_GetWindowSize = [](ImGuiViewport* v) { return s_size[v]; };
		pio.Platform_SetWindowFocus = [](ImGuiViewport*) {};
		pio.Platform_GetWindowFocus = [](ImGuiViewport*) { return false; };
		pio.Platform_GetWindowMinimized = [](ImGuiViewport*) { return false; };
		pio.Platform_SetWindowTitle = [](ImGuiViewport*, const char*) {};
		ImGuiPlatformMonitor m;
		m.MainPos = m.WorkPos = ImVec2(0, 0);
		m.MainSize = m.WorkSize = ImVec2(2400, 1200);
		pio.Monitors.push_back(m);
		ImGui::GetMainViewport()->PlatformHandle = (void*)1;
	}
	~Context() {
		ImGui::DestroyPlatformWindows();
		ImGui::DestroyContext(ctx);
		s_pos.clear(), s_size.clear();
	}
};

ImVec2 s_floatPos(900, 100);

// a frame: "Floating" (300 x 300, past the game window's right edge, so an
// OS window of its own) and "Inside" (150 x 150, within the game window)
void frame(const std::function<void()>& before = nullptr) {
	ImGui::NewFrame();
	if (before)
		before();
	ImGui::SetNextWindowPos(s_floatPos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_Always);
	ImGui::Begin("Floating");
	ImGui::Text("a kit");
	ImGui::End();
	ImGui::SetNextWindowPos(ImVec2(600, 150), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(150, 150), ImGuiCond_Always);
	ImGui::Begin("Inside");
	ImGui::Text("a kit");
	ImGui::End();
	ImGui::Render();
	ImGui::UpdatePlatformWindows();
}

bool inGameWindow(const char* name) {
	ImGuiWindow* w = ImGui::FindWindowByName(name);
	return w && w->Viewport == ImGui::GetMainViewport();
}

} // namespace

TEST(KitWindows, CoveredKitComesOutOfTheGameWindow) {
	Context c;
	s_floatPos = ImVec2(900, 100);
	for (int i = 0; i < 4; i++)
		frame();
	EXPECT_FALSE(inGameWindow("Floating"));
	EXPECT_TRUE(inGameWindow("Inside"));
	// the floating kit moved over it, behind it in imgui's order: the OS
	// would draw it over the kit inside, so that kit gets its own window
	ImGui::FocusWindow(ImGui::FindWindowByName("Inside"));
	s_floatPos = ImVec2(700, 100);
	for (int i = 0; i < 4; i++)
		frame();
	EXPECT_FALSE(inGameWindow("Inside"));
	// the floating kit brought to the front: the other may go back in
	for (int i = 0; i < 4; i++)
		frame([] { ImGui::FocusWindow(ImGui::FindWindowByName("Floating")); });
	EXPECT_TRUE(inGameWindow("Inside"));
	// and out again when it is brought to the front in turn
	for (int i = 0; i < 4; i++)
		frame([] { ImGui::FocusWindow(ImGui::FindWindowByName("Inside")); });
	EXPECT_FALSE(inGameWindow("Inside"));
	// nothing over it any more: back in the game window
	s_floatPos = ImVec2(900, 100);
	for (int i = 0; i < 4; i++)
		frame();
	EXPECT_TRUE(inGameWindow("Inside"));
}

TEST(KitWindows, PopupsStayOnTop) {
	Context c;
	s_floatPos = ImVec2(900, 100);
	ImGuiViewport* popupViewport = nullptr;
	for (int i = 0; i < 6; i++) {
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(s_floatPos, ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(300, 120), ImGuiCond_Always);
		ImGui::Begin("Floating");
		if (i == 1)
			ImGui::OpenPopup("list");
		// a list taller than its kit: an OS window of its own
		ImGui::SetNextWindowPos(ImVec2(920, 180));
		if (ImGui::BeginPopup("list")) {
			for (int k = 0; k < 20; k++)
				ImGui::Text("creature %d", k);
			popupViewport = ImGui::GetWindowViewport();
			ImGui::EndPopup();
		}
		ImGui::End();
		ImGui::Render();
		ImGui::UpdatePlatformWindows();
	}
	ASSERT_NE(popupViewport, nullptr);
	EXPECT_NE(popupViewport, ImGui::FindWindowByName("Floating")->Viewport);
	EXPECT_TRUE(popupViewport->Flags & ImGuiViewportFlags_TopMost);
}

// a yes-or-no box opened from a kit (Agent Injector's "Build into every
// world?"), with a place of its own left over from an earlier time (kits.ini)
// far off the screen: it opens in the middle of the game window, not there
// (a player's video, 2026-12-13: the game dimmed for a box she never saw,
// and she had to close it)
TEST(KitWindows, ConfirmBoxOpensInTheGameWindow) {
	Context c;
	auto frameWith = [](bool open, bool farAway) {
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(900, 100), ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_Always);
		ImGui::Begin("Floating");
		if (open && !ImGui::IsPopupOpen("Sure?"))
			ImGui::OpenPopup("Sure?");
		if (farAway)
			ImGui::SetNextWindowPos(ImVec2(5000, 3000));
		if (ImGui::BeginPopupModal("Sure?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("Build it into every world?");
			if (!open)
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		ImGui::End();
		ImGui::Render();
		ImGui::UpdatePlatformWindows();
	};
	for (int i = 0; i < 4; i++)
		frameWith(true, true);
	for (int i = 0; i < 2; i++)
		frameWith(false, false);
	for (int i = 0; i < 4; i++)
		frameWith(true, false);
	ImGuiWindow* box = ImGui::FindWindowByName("Sure?");
	ASSERT_NE(box, nullptr);
	const ImVec2 middle(box->Pos.x + box->Size.x * 0.5f, box->Pos.y + box->Size.y * 0.5f);
	EXPECT_NEAR(middle.x, 400, 2);
	EXPECT_NEAR(middle.y, 300, 2);
}

// the box opened in the game window under a kit in its own window: the box
// gets an OS window of its own, on top, as the lists do (the OS would
// otherwise draw the kit over it)
TEST(KitWindows, ConfirmBoxStaysOnTopOfKits) {
	Context c;
	ImGuiViewport* boxViewport = nullptr;
	for (int i = 0; i < 6; i++) {
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(300, 150), ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(600, 300), ImGuiCond_Always);
		ImGui::Begin("Floating");
		if (i == 1)
			ImGui::OpenPopup("Sure?");
		if (ImGui::BeginPopupModal("Sure?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("Build it into every world?");
			boxViewport = ImGui::GetWindowViewport();
			ImGui::EndPopup();
		}
		ImGui::End();
		ImGui::Render();
		ImGui::UpdatePlatformWindows();
	}
	ASSERT_NE(boxViewport, nullptr);
	EXPECT_NE(ImGui::FindWindowByName("Floating")->Viewport, ImGui::GetMainViewport());
	EXPECT_NE(boxViewport, ImGui::GetMainViewport());
	EXPECT_TRUE(boxViewport->Flags & ImGuiViewportFlags_TopMost);
}
