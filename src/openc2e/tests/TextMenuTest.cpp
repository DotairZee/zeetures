// The right-click menu of every text field (owner, 2026-12-26), our addition
// to the ImGui we carry (externals/imgui, marked [ZEETURES]): Copy, Paste,
// Undo, and Redo, with the field still the active one all the while.
#include <gtest/gtest.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <string>

namespace {

enum Row { COPY,
	PASTE,
	UNDO,
	REDO };

struct Fields {
	ImGuiContext* ctx;
	char line[256] = "", box[1024] = "one\ntwo", fixed[64] = "as it is", secret[64] = "hush";
	bool enter = false; // (the line only when Return is pressed)
	int left = 0, entered = 0; // times the line was left, and Return pressed in it
	ImVec2 lineAt{0, 0}, boxAt{0, 0}, fixedAt{0, 0}, secretAt{0, 0}, elsewhere{300, 500};
	Fields(const std::string& start) {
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
		std::snprintf(line, sizeof(line), "%s", start.c_str());
		ImGui::NewFrame();
		ImGui::SetClipboardText("");
		ImGui::Render();
		frame(), frame();
	}
	~Fields() { ImGui::DestroyContext(ctx); }
	void frame() {
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::SetNextWindowSize(ImVec2(400, 560));
		ImGui::Begin("w");
		const ImVec2 pad = ImGui::GetStyle().FramePadding + ImVec2(1, 5);
		lineAt = ImGui::GetCursorScreenPos() + pad;
		entered += ImGui::InputText("##line", line, sizeof(line), enter ? ImGuiInputTextFlags_EnterReturnsTrue : 0) && enter;
		left += ImGui::IsItemDeactivated();
		boxAt = ImGui::GetCursorScreenPos() + pad;
		ImGui::InputTextMultiline("##box", box, sizeof(box), ImVec2(300, 100), ImGuiInputTextFlags_WordWrap);
		fixedAt = ImGui::GetCursorScreenPos() + pad;
		ImGui::InputText("##fixed", fixed, sizeof(fixed), ImGuiInputTextFlags_ReadOnly);
		secretAt = ImGui::GetCursorScreenPos() + pad;
		ImGui::InputText("##secret", secret, sizeof(secret), ImGuiInputTextFlags_Password);
		ImGui::End();
		ImGui::Render();
	}
	void click(ImVec2 at, int button = 0) {
		ImGuiIO& io = ImGui::GetIO();
		io.AddMousePosEvent(at.x, at.y);
		frame();
		io.AddMouseButtonEvent(button, true);
		frame();
		io.AddMouseButtonEvent(button, false);
		for (int i = 0; i < 40; i++) // (no double clicks)
			frame();
	}
	ImGuiWindow* menu() {
		return ctx->OpenPopupStack.empty() ? nullptr : ctx->OpenPopupStack.back().Window;
	}
	void choose(Row row) {
		ImGuiWindow* w = menu();
		ASSERT_NE(w, nullptr);
		click(w->Pos + ImGui::GetStyle().WindowPadding + ImVec2(10, 3 + row * ImGui::GetTextLineHeightWithSpacing()));
	}
	void key(ImGuiKey k, ImGuiKey mod = ImGuiKey_None) {
		ImGuiIO& io = ImGui::GetIO();
		if (mod)
			io.AddKeyEvent(mod, true);
		io.AddKeyEvent(k, true);
		frame();
		io.AddKeyEvent(k, false);
		if (mod)
			io.AddKeyEvent(mod, false);
		frame();
	}
	void type(const char* s) {
		ImGui::GetIO().AddInputCharactersUTF8(s);
		frame();
	}
	std::string clipboard() { return ImGui::GetClipboardText(); }
};

} // namespace

TEST(TextMenu, UndoAndRedoWhatWasTyped) {
	Fields f("Moss");
	f.click(f.lineAt);
	f.key(ImGuiKey_End);
	f.type(" Ettin");
	EXPECT_STREQ(f.line, "Moss Ettin");
	f.click(f.lineAt, 1);
	ASSERT_NE(f.menu(), nullptr);
	EXPECT_EQ(f.left, 0);
	while (std::string(f.line) != "Moss") { // (a letter at a time, as Ctrl+Z)
		const std::string was = f.line;
		f.choose(UNDO);
		ASSERT_NE(f.line, was);
		EXPECT_EQ(f.menu(), nullptr);
		f.click(f.lineAt, 1);
	}
	f.choose(REDO);
	EXPECT_STREQ(f.line, "Moss ");
	EXPECT_EQ(f.left, 0); // (never left meanwhile)
	// nothing to undo: the row is grey, and the menu stays
	f.click(f.lineAt, 1);
	f.choose(UNDO);
	f.click(f.lineAt, 1);
	EXPECT_STREQ(f.line, "Moss");
	f.choose(UNDO);
	EXPECT_STREQ(f.line, "Moss");
	EXPECT_NE(f.menu(), nullptr);
}

TEST(TextMenu, CopyAndPaste) {
	Fields f("Moss Ettin");
	// a field not yet clicked in, and nothing selected: all of it
	f.click(f.lineAt, 1);
	EXPECT_NE(f.menu(), nullptr);
	f.choose(COPY);
	EXPECT_EQ(f.clipboard(), "Moss Ettin");
	EXPECT_STREQ(f.line, "Moss Ettin");
	// what is selected stays so under a right click, and is what is copied
	f.key(ImGuiKey_Home);
	for (int i = 0; i < 4; i++)
		f.key(ImGuiKey_RightArrow, ImGuiMod_Shift);
	f.click(f.lineAt + ImVec2(60, 0), 1);
	f.choose(COPY);
	EXPECT_EQ(f.clipboard(), "Moss");
	// pasted where the field is clicked, in a box of several lines too
	f.click(f.boxAt, 1);
	f.choose(PASTE);
	EXPECT_STREQ(f.box, "Mossone\ntwo");
	EXPECT_EQ(f.left, 1); // (the line, once, for the box)
	f.click(f.boxAt, 1);
	f.choose(UNDO);
	EXPECT_STREQ(f.box, "one\ntwo");
	f.click(f.boxAt, 1);
	f.choose(COPY); // (all its lines)
	EXPECT_EQ(f.clipboard(), "one\ntwo");
}

TEST(TextMenu, FieldsThatOnlyShow) {
	Fields f("");
	f.click(f.fixedAt, 1);
	f.choose(PASTE);
	EXPECT_STREQ(f.fixed, "as it is");
	EXPECT_NE(f.menu(), nullptr);
	f.choose(COPY);
	EXPECT_EQ(f.clipboard(), "as it is");
	// a password is never copied
	f.click(f.secretAt, 1);
	f.choose(COPY);
	EXPECT_EQ(f.clipboard(), "as it is");
	f.choose(PASTE);
	EXPECT_NE(std::string(f.secret).find("as it is"), std::string::npos);
}

TEST(TextMenu, ClosesWithNothingDone) {
	Fields f("Moss");
	f.enter = true;
	f.click(f.lineAt);
	f.key(ImGuiKey_End);
	f.type("y");
	f.click(f.lineAt, 1);
	// Escape closes the menu, and not the typing
	f.key(ImGuiKey_Escape);
	EXPECT_EQ(f.menu(), nullptr);
	EXPECT_STREQ(f.line, "Mossy");
	EXPECT_EQ(f.left, 0);
	f.key(ImGuiKey_End); // (a right click puts the cursor where it is)
	f.type("!");
	EXPECT_STREQ(f.line, "Mossy!");
	// typing on closes it too
	f.click(f.lineAt, 1);
	f.key(ImGuiKey_End);
	f.type("?");
	EXPECT_STREQ(f.line, "Mossy!?");
	EXPECT_EQ(f.menu(), nullptr);
	// and a click elsewhere, which leaves the field as ever
	f.click(f.lineAt, 1);
	EXPECT_NE(f.menu(), nullptr);
	f.click(f.elsewhere);
	EXPECT_EQ(f.menu(), nullptr);
	EXPECT_EQ(f.left, 1);
	EXPECT_EQ(f.entered, 0);
	EXPECT_STREQ(f.line, "Mossy!?");
}

TEST(TextMenu, WorksThoughTheFocusWent) { // (a menu in a window of its own can take it)
	Fields f("");
	f.click(f.lineAt);
	f.type("Moss");
	f.click(f.lineAt, 1);
	ImGui::ClearActiveID();
	f.frame();
	f.choose(UNDO);
	EXPECT_STREQ(f.line, "Mos");
	EXPECT_NE(f.ctx->ActiveId, 0u);
}
