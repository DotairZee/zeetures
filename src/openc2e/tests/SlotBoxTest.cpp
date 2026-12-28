// The field for a breed slot: typed into, or chosen from its list.
#include "openc2eimgui/SlotBox.h"

#include "creatures/BreedSlots.h"

#include <cmath>
#include <gtest/gtest.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <string>

namespace {

struct Window {
	ImGuiContext* ctx;
	int slot = 12; // m
	std::set<int> used{0, 5, 12}; // a, f, and m, the one it has
	float y = 20;
	bool usable = false, pressed = false;
	std::string problem;
	ImVec2 field, arrow, button;

	Window() {
		ctx = ImGui::CreateContext();
		ImGui::SetCurrentContext(ctx);
		ImGuiIO& io = ImGui::GetIO();
		io.IniFilename = nullptr;
		io.DisplaySize = ImVec2(800, 600);
		io.DeltaTime = 1.0f / 60.0f;
		io.ConfigInputTrickleEventQueue = false;
		unsigned char* px;
		int w, h;
		io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
		frame(), frame();
	}
	~Window() { ImGui::DestroyContext(ctx); }
	void frame() {
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::SetNextWindowSize(ImVec2(400, 600));
		ImGui::Begin("w");
		ImGui::SetCursorPosY(y);
		field = ImGui::GetCursorScreenPos() + ImVec2(8, 8);
		usable = SlotBox("s", slot, used, [&](int s) { return used.count(s) ? breedSlotName(s) + " is taken." : std::string(); }, &problem);
		arrow = (ImGui::GetItemRectMin() + ImGui::GetItemRectMax()) / 2;
		ImGui::SameLine();
		ImGui::BeginDisabled(!usable);
		pressed |= ImGui::Button("Use it");
		button = (ImGui::GetItemRectMin() + ImGui::GetItemRectMax()) / 2;
		ImGui::EndDisabled();
		ImGui::End();
		ImGui::Render();
	}
	void click(ImVec2 at) {
		ImGuiIO& io = ImGui::GetIO();
		io.AddMousePosEvent(at.x, at.y);
		frame();
		io.AddMouseButtonEvent(0, true);
		frame();
		io.AddMouseButtonEvent(0, false);
		for (int i = 0; i < 40; i++) // (no double clicks)
			frame();
	}
	void type(const char* s) {
		click(field);
		ImGui::GetIO().AddInputCharactersUTF8(s);
		frame(), frame();
	}
	void key(ImGuiKey k) {
		ImGui::GetIO().AddKeyEvent(k, true);
		frame();
		ImGui::GetIO().AddKeyEvent(k, false);
		frame(), frame();
	}
	std::string name() { return breedSlotName(slot); }
	ImGuiWindow* list() {
		for (ImGuiWindow* w : ctx->Windows)
			if (w->WasActive && std::string(w->Name).find("##rows") != std::string::npos)
				return w;
		return nullptr;
	}
};

} // namespace

TEST(SlotBox, ASlotIsTyped) {
	Window w;
	EXPECT_TRUE(w.usable);
	w.type("fern"); // (over the one that was there)
	EXPECT_EQ(w.name(), "m"); // not halfway through
	w.key(ImGuiKey_Enter);
	EXPECT_EQ(w.name(), "fern");
	w.type("MO7-ss"); // capitals as any others, and nothing but letters
	w.key(ImGuiKey_Enter);
	EXPECT_EQ(w.name(), "moss");
	w.type("abcdef"); // no more than four
	w.key(ImGuiKey_Enter);
	EXPECT_EQ(w.name(), "abcd");
	w.type("zz");
	w.key(ImGuiKey_Escape); // as it was
	EXPECT_EQ(w.name(), "abcd");
	EXPECT_TRUE(w.usable);
}

TEST(SlotBox, TypingAndThenTheButtonIsEnough) {
	Window w;
	w.type("goat");
	w.click(w.button);
	EXPECT_TRUE(w.pressed);
	EXPECT_EQ(w.name(), "goat");
}

TEST(SlotBox, ATakenSlotIsNotUsed) {
	Window w;
	w.type("f");
	EXPECT_FALSE(w.usable);
	EXPECT_EQ(w.problem, ""); // (not while it is typed: it may go on to be "fern")
	w.click(w.button);
	EXPECT_FALSE(w.pressed);
	EXPECT_FALSE(w.usable);
	EXPECT_EQ(w.problem, "f is taken.");
	EXPECT_EQ(w.name(), "m");
	w.type("fern"); // and put right
	w.click(w.button);
	EXPECT_TRUE(w.pressed);
	EXPECT_EQ(w.problem, "");
	EXPECT_EQ(w.name(), "fern");
}

TEST(SlotBox, EmptiedItIsAsItWas) {
	Window w;
	w.click(w.field);
	w.key(ImGuiKey_Delete);
	EXPECT_FALSE(w.usable);
	w.key(ImGuiKey_Enter);
	EXPECT_TRUE(w.usable);
	EXPECT_EQ(w.name(), "m");
	// none yet: nothing to use
	w.slot = -1;
	w.frame(), w.frame();
	EXPECT_FALSE(w.usable);
	EXPECT_EQ(w.problem, "");
}

TEST(SlotBox, ASlotIsChosenFromTheList) {
	for (float y : {20.f, 560.f}) { // (under the field, and over it at the foot of the screen)
		Window w;
		w.y = y;
		w.frame();
		EXPECT_EQ(w.list(), nullptr);
		w.click(w.arrow);
		ImGuiWindow* list = w.list();
		ASSERT_NE(list, nullptr);
		EXPECT_GE(list->Pos.y, 0);
		EXPECT_LE(list->Pos.y + list->Size.y, 600);
		// b, c, d, e, g ... (a and f are taken), opened a little above m
		const float row = ImGui::GetTextLineHeightWithSpacing();
		const int first = (int)std::lround(list->Scroll.y / row);
		EXPECT_EQ(first, 12 - 2 - 3);
		w.click(list->Pos + ImVec2(8, row * 4.5f - (list->Scroll.y - first * row))); // the fifth in view
		EXPECT_EQ(w.name(), "n");
		EXPECT_TRUE(w.usable);
		EXPECT_EQ(w.list(), nullptr); // closed
	}
}

TEST(SlotBox, TheListGoesToTheLast) {
	Window w;
	w.slot = BREED_SLOTS - 1;
	w.frame(), w.frame();
	w.click(w.arrow);
	ImGuiWindow* list = w.list();
	ASSERT_NE(list, nullptr);
	w.click(ImVec2(list->Pos.x + 8, list->Pos.y + list->Size.y - ImGui::GetTextLineHeightWithSpacing() * 1.5f));
	EXPECT_EQ(w.name(), "zzzy");
}
