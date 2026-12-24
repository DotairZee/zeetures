// ImGuiInputTextFlags_WordWrap, our addition to the ImGui we carry
// (externals/imgui, marked [ZEETURES]): long lines go on below in the box, and
// the text itself never changes.
#include <gtest/gtest.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <string>

namespace {

struct Box {
	ImGuiContext* ctx;
	char text[4096] = "";
	ImGuiInputTextFlags flags = ImGuiInputTextFlags_WordWrap;
	ImVec2 at{0, 0};
	std::string* grows = nullptr; // (a text that gets longer as it is typed in)
	Box(const std::string& start) {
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
		std::snprintf(text, sizeof(text), "%s", start.c_str());
		frame(), frame();
	}
	~Box() { ImGui::DestroyContext(ctx); }
	void frame() {
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::SetNextWindowSize(ImVec2(400, 400));
		ImGui::Begin("w");
		at = ImGui::GetCursorScreenPos() + ImGui::GetStyle().FramePadding;
		// twenty letters wide (the font has one width), with the scrollbar's room
		const float letter = ImGui::CalcTextSize("m").x;
		const ImVec2 size(letter * 20 + 1 + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ScrollbarSize, 200);
		auto grow = [](ImGuiInputTextCallbackData* d) {
			if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
				auto* str = (std::string*)d->UserData;
				str->resize(d->BufTextLen);
				d->Buf = str->data();
			}
			return 0;
		};
		if (grows)
			ImGui::InputTextMultiline("##g", grows->data(), grows->capacity() + 1, size, flags | ImGuiInputTextFlags_CallbackResize, grow, grows);
		else
			ImGui::InputTextMultiline("##t", text, sizeof(text), size, flags);
		ImGui::End();
		ImGui::Render();
	}
	void click(int col, int row) {
		ImGuiIO& io = ImGui::GetIO();
		io.AddMousePosEvent(at.x + ImGui::GetFont()->GetCharAdvance('m') * (col + 0.1f), at.y + ImGui::GetFontSize() * (row + 0.5f));
		frame();
		io.AddMouseButtonEvent(0, true);
		frame();
		io.AddMouseButtonEvent(0, false);
		frame();
		for (int i = 0; i < 40; i++) // (no double clicks)
			frame();
	}
	void key(ImGuiKey k, bool shift = false) {
		ImGuiIO& io = ImGui::GetIO();
		io.AddKeyEvent(ImGuiMod_Shift, shift);
		io.AddKeyEvent(k, true);
		frame();
		io.AddKeyEvent(k, false);
		io.AddKeyEvent(ImGuiMod_Shift, false);
		frame();
	}
	void type(const char* s) {
		ImGui::GetIO().AddInputCharactersUTF8(s);
		frame();
	}
	int cursor() { return ctx->InputTextState.GetCursorPos(); }
};

//                         0         1         2         3         4
//                         0123456789012345678901234567890123456789012345678
const char* const LONG = "the quick brown fox jumps over the lazy dog again";
// rows of twenty: "the quick brown fox " (0), "jumps over the lazy " (20), "dog again" (40)

} // namespace

TEST(WordWrap, ClicksLandOnTheRowShown) {
	Box b(LONG);
	b.click(2, 0);
	EXPECT_EQ(b.cursor(), 2);
	b.click(3, 1);
	EXPECT_EQ(b.cursor(), 23);
	b.click(4, 2);
	EXPECT_EQ(b.cursor(), 44);
	// past the end of a row that goes on: on that row still
	b.click(20, 0);
	EXPECT_EQ(b.cursor(), 19);
	EXPECT_STREQ(b.text, LONG);
}

TEST(WordWrap, UpDownHomeAndEndGoByRows) {
	Box b(LONG);
	b.click(3, 0);
	b.key(ImGuiKey_DownArrow);
	EXPECT_EQ(b.cursor(), 23);
	b.key(ImGuiKey_DownArrow);
	EXPECT_EQ(b.cursor(), 43);
	b.key(ImGuiKey_DownArrow); // (the last row)
	EXPECT_EQ(b.cursor(), 43);
	b.key(ImGuiKey_UpArrow);
	EXPECT_EQ(b.cursor(), 23);
	b.key(ImGuiKey_End);
	EXPECT_EQ(b.cursor(), 39);
	b.key(ImGuiKey_End);
	EXPECT_EQ(b.cursor(), 39);
	b.key(ImGuiKey_Home);
	EXPECT_EQ(b.cursor(), 20);
	b.key(ImGuiKey_UpArrow);
	EXPECT_EQ(b.cursor(), 0);
	EXPECT_STREQ(b.text, LONG);
}

TEST(WordWrap, TypingPutsNoLineBreaksIn) {
	Box b("");
	b.click(0, 0);
	for (const char* w : {"the ", "quick ", "brown ", "fox ", "jumps ", "over ", "the ", "lazy ", "dog ", "again"})
		b.type(w);
	EXPECT_STREQ(b.text, LONG);
	EXPECT_EQ(b.cursor(), 49);
	// a letter at a time taken out across the fold, and put back
	b.click(0, 1);
	b.key(ImGuiKey_Backspace);
	EXPECT_EQ(std::string(b.text), "the quick brown foxjumps over the lazy dog again");
	b.type(" ");
	EXPECT_STREQ(b.text, LONG);
	// a line break of the writer's own stays one
	b.key(ImGuiKey_Enter);
	EXPECT_EQ(std::string(b.text), "the quick brown fox \njumps over the lazy dog again");
}

TEST(WordWrap, ATextThatGrowsAsItIsTypedIn) {
	Box b("");
	std::string text;
	b.grows = &text;
	b.frame(), b.frame();
	b.click(0, 0);
	std::string want;
	for (int i = 0; i < 40; i++) {
		b.type("Zeetures ");
		want += "Zeetures ";
	}
	EXPECT_EQ(text, want);
	b.key(ImGuiKey_UpArrow);
	b.key(ImGuiKey_Home);
	EXPECT_EQ(b.cursor() % 18, 0); // (two words to a row)
	EXPECT_EQ(text, want);
}

TEST(WordWrap, LongWordsAndOtherAlphabets) {
	const std::string word(50, 'x'), accents = "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 \xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 \xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 \xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9";
	{
		Box b(word);
		b.click(5, 1); // (a word longer than a row is cut where the row ends)
		EXPECT_EQ(b.cursor(), 25);
		b.key(ImGuiKey_DownArrow);
		EXPECT_EQ(b.cursor(), 45);
		EXPECT_EQ(b.text, word);
	}
	{
		// the cursor is never left inside a letter of two bytes
		Box b(accents);
		b.click(1, 0);
		for (ImGuiKey k : {ImGuiKey_DownArrow, ImGuiKey_End, ImGuiKey_UpArrow, ImGuiKey_End, ImGuiKey_DownArrow, ImGuiKey_Home}) {
			b.key(k);
			EXPECT_NE(b.text[b.cursor()] & 0xc0, 0x80) << b.cursor();
		}
		EXPECT_EQ(b.text, accents);
	}
}

TEST(WordWrap, SelectionAcrossRowsIsTheTextBetween) {
	Box b(LONG);
	b.click(16, 0);
	b.key(ImGuiKey_DownArrow, true);
	EXPECT_EQ(b.ctx->InputTextState.GetSelectionStart(), 16);
	EXPECT_EQ(b.ctx->InputTextState.GetSelectionEnd(), 36);
	b.key(ImGuiKey_Delete);
	EXPECT_EQ(std::string(b.text), "the quick brown azy dog again");
}

TEST(WordWrap, WithoutItRowsAreLinesAsBefore) {
	Box b(std::string(LONG) + "\nsecond\n\nlast");
	b.flags = 0;
	b.click(3, 0);
	b.key(ImGuiKey_End);
	EXPECT_EQ(b.cursor(), 49);
	b.key(ImGuiKey_Home);
	b.key(ImGuiKey_DownArrow);
	EXPECT_EQ(b.cursor(), 50);
	b.key(ImGuiKey_DownArrow);
	EXPECT_EQ(b.cursor(), 57);
	b.key(ImGuiKey_DownArrow);
	EXPECT_EQ(b.cursor(), 58);
	b.key(ImGuiKey_DownArrow);
	EXPECT_EQ(b.cursor(), 58);
	b.key(ImGuiKey_UpArrow);
	b.key(ImGuiKey_UpArrow);
	b.key(ImGuiKey_UpArrow);
	EXPECT_EQ(b.cursor(), 0);
}
