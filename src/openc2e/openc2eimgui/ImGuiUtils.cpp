#include <cstdarg>
#include <cstdio>
#include "ImGuiUtils.h"
#include "TextWrap.h"

#include "Engine.h"
#include "PathResolver.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/peFile.h"

#include <fmt/format.h>
#include <cstring>
#include <imgui.h>
#include <imgui_internal.h>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_video.h>

namespace ImGuiUtils {

void Image(Texture texture) {
	ImGui::Image(texture.as<ImTextureID>(), ImVec2(texture.width, texture.height));
}

// Whether the pointer is over this window (or a part of it), and not over
// another in front of it. A drawing that looks for the pointer by its place
// alone answered through whatever lay over it: late, 2027-01-02, "tooltips
// register hidden windows behind the active window".
static bool inFront() {
	const ImGuiWindow* w = ImGui::GetCurrentWindowRead();
	if (!w || w->IsFallbackWindow || (w->Flags & ImGuiWindowFlags_NoMouseInputs))
		return true; // (said of the world, or by something the pointer goes through)
	return ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
}

ImVec2 PointerHere() {
	return inFront() ? ImGui::GetIO().MousePos : ImVec2(-1e6f, -1e6f);
}

bool PointerIn(ImVec2 a, ImVec2 b) {
	return inFront() && ImGui::IsMouseHoveringRect(a, b);
}

void SetTooltip(const char* fmt, ...) {
	if (!inFront())
		return;
	char buf[4096];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	ImGui::BeginTooltip();
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36.0f);
	ImGui::TextUnformatted(buf);
	ImGui::PopTextWrapPos();
	ImGui::EndTooltip();
}

Texture GetTextureFromExeFile(uint32_t resource) {
	return get_backend()->createTextureFromImage(engine.getExeFile()->getBitmap(resource));
}

Texture GetTextureFromExeFileWithTransparentTopLeft(uint32_t resource) {
	auto image = engine.getExeFile()->getBitmap(resource);
	// TODO: don't make all pixels of this color transparent, only pixels of this
	// color that are connected to the edges of the image
	image.colorkey = ImageUtils::GetPixelColor(image, 0, 0);
	return get_backend()->createTextureFromImage(image);
}

std::vector<Texture> LoadImageWithTransparentTopLeft(const std::string& name) {
	auto path = findMainDirectoryFile(name);
	if (path.empty()) {
		return {};
	}

	MultiImage images = ImageUtils::ReadImage(path);
	std::vector<Texture> textures(images.size());
	for (size_t i = 0; i < images.size(); ++i) {
		images[i].colorkey = ImageUtils::GetPixelColor(images[i], 0, 0);
		textures[i] = get_backend()->createTextureFromImage(images[i]);
	}
	return textures;
}

void DrawTexture(Texture texture, ImVec2 p, float transparency) {
	ImDrawList* drawlist = ImGui::GetWindowDrawList();
	drawlist->AddImage(
		texture.as<ImTextureID>(),
		p,
		p + ImVec2(texture.width, texture.height),
		ImVec2(0, 0),
		ImVec2(1, 1),
		IM_COL32(255, 255, 255, transparency * 255));
}

ImFont* NurseryFont(int size, std::string_view text) {
	char want[40];
	snprintf(want, sizeof(want), "nursery %d", size);
	for (ImFont* f : ImGui::GetIO().Fonts->Fonts)
		if (f->ConfigData && strcmp(f->ConfigData->Name, want) == 0) {
			for (const char *p = text.data(), *end = p + text.size(); p < end;) {
				unsigned int c = 0;
				p += ImTextCharFromUtf8(&c, p, end);
				if (c > ' ' && !f->FindGlyphNoFallback((ImWchar)c))
					return nullptr;
			}
			return f;
		}
	return nullptr;
}

void DisabledButton(const char* text) {
	ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
	ImGui::Button(text);
	ImGui::PopItemFlag();
	ImGui::PopStyleVar();
}

bool ImageButton(Texture tex, bool enabled) {
	return ImageButton(TextureRect{tex, 0, 0, tex.width, tex.height}, enabled);
}

bool ImageButtonFit(TextureRect tex, bool enabled, float side) {
	const float pad = 1;
	float k = std::min(1.0f, (side - 2 * pad) / std::max(tex.w, tex.h));
	ImVec2 img(std::round(tex.w * k), std::round(tex.h * k));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2((side - img.x) / 2, (side - img.y) / 2));
	bool ret = ImageButton(TextureRect{tex.parent, tex.x, tex.y, tex.w, tex.h}, enabled, img);
	ImGui::PopStyleVar();
	return ret;
}

bool ImageButton(TextureRect tex, bool enabled, ImVec2 size) {
	ImVec4 tint(1, 1, 1, 1);
	if (!enabled) {
		ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
		tint = ImVec4(1, 1, 1, 0.8);
	}

	// ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
	// ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
	bool ret = ImGui::ImageButton(
		fmt::format("{}_{}_{}_{}_{}{}", tex.parent.as<uintptr_t>(), tex.x, tex.y, tex.w, tex.h, tex.flipped ? "_flipped" : "").c_str(),
		tex.parent.as<ImTextureID>(),
		size.x > 0 ? size : ImVec2(tex.w, tex.h),
		ImVec2((tex.x + (tex.flipped ? tex.w : 0)) * 1.0 / tex.parent.width, tex.y * 1.0 / tex.parent.height),
		ImVec2((tex.x + (tex.flipped ? 0 : tex.w)) * 1.0 / tex.parent.width, (tex.y + tex.h) * 1.0 / tex.parent.height),
		ImVec4(0, 0, 0, 0), // bgcolor
		tint);
	// ImGui::PopStyleColor();
	// ImGui::PopStyleColor();

	if (!enabled) {
		ImGui::PopItemFlag();
		ImGui::PopStyleVar();
	}

	return ret;
}

bool BeginWindow(const char* title, bool* is_open, ImGuiWindowFlags flags) {
	if (!*is_open) {
		return false;
	}
	return ImGui::Begin(title, is_open, flags | ImGuiWindowFlags_NoCollapse);
}

void EndWindow() {
	return ImGui::End();
}

std::vector<std::string> BreakableParts(const std::string& word) {
	std::vector<std::string> parts(1);
	unsigned int before = 0;
	const char* const end = word.data() + word.size();
	for (const char* p = word.data(); p < end;) {
		unsigned int c = 0;
		const int n = std::max(1, ImTextCharFromUtf8(&c, p, end));
		if (before && ImGui::MayBreakBetween(before, c))
			parts.emplace_back();
		parts.back().append(p, n);
		before = c, p += n;
	}
	return parts;
}

bool MayBreakBetween(const std::string& before, const std::string& after) {
	if (before.empty() || after.empty())
		return false;
	size_t at = before.size() - 1;
	while (at > 0 && (before[at] & 0xC0) == 0x80)
		at--;
	unsigned int a = 0, b = 0;
	ImTextCharFromUtf8(&a, before.data() + at, before.data() + before.size());
	ImTextCharFromUtf8(&b, after.data(), after.data() + after.size());
	return ImGui::MayBreakBetween(a, b);
}

void SameLineIfRoom(float width, float gap) {
	const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
	if (gap < 0)
		gap = ImGui::GetStyle().ItemSpacing.x;
	if (ImGui::GetItemRectMax().x + gap + width <= right + 0.5f)
		ImGui::SameLine(0, gap);
}

float CheckboxWidth(const char* label) {
	return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label, nullptr, true).x;
}

float WindowX(float x) {
	return ImGui::g_Mirrored ? ImGui::GetIO().DisplaySize.x - x : x;
}

ImVec2 GameWindowPos() {
	return ImGui::GetMainViewport()->Pos;
}

void KeepInGameWindow() {
	ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
}

void KeepRightEdge(const char* name) {
	struct Was {
		float left = 0, width = 0;
	};
	static std::map<ImGuiID, Was> s_was;
	ImGuiContext& g = *ImGui::GetCurrentContext();
	ImGuiWindow* w = ImGui::FindWindowByName(name);
	if (!w)
		return;
	Was& was = s_was[w->ID];
	const Was now{w->Pos.x, w->Size.x};
	// (in a window of its own the window system keeps it in reach; while
	// it is dragged, the player is placing it)
	if (was.width > 0 && now.width != was.width && w->Viewport && !w->ViewportOwned && g.MovingWindow != w && was.left < w->Viewport->Pos.x) {
		const float left = was.left + was.width - now.width;
		ImGui::SetNextWindowPos(ImVec2(left, w->Pos.y), ImGuiCond_Always);
		s_was[w->ID] = Was{left, now.width};
		return;
	}
	was = now;
}

void KeepFirstPlaceInView(const char* name) {
	static std::map<ImGuiID, bool> s_first; // (still where it opened by itself)
	const ImGuiContext& g = *ImGui::GetCurrentContext();
	const ImGuiWindow* w = ImGui::FindWindowByName(name);
	if (!w) {
		const ImGuiID id = ImHashStr(name);
		s_first[id] = !ImGui::FindWindowSettingsByID(id);
		return;
	}
	bool& first = s_first[w->ID];
	if (g.MovingWindow && g.MovingWindow->RootWindow == w)
		first = false;
	if (!first || !w->Viewport || w->ViewportOwned)
		return;
	const float left = w->Viewport->Pos.x, right = left + w->Viewport->Size.x;
	if (w->Pos.x + w->Size.x > right && w->Pos.x > left)
		ImGui::SetNextWindowPos(ImVec2(std::max(left, right - w->Size.x), w->Pos.y), ImGuiCond_Always);
}

void ForgetOutsidePlaces() {
	ImGuiContext& g = *ImGui::GetCurrentContext();
	short next = 120;
	for (ImGuiWindowSettings* s = g.SettingsWindows.begin(); s != nullptr; s = g.SettingsWindows.next_chunk(s)) {
		if (s->ViewportId == 0)
			continue; // (in the game window: its place is kept)
		s->ViewportId = 0;
		s->ViewportPos = ImVec2ih(0, 0);
		s->Pos = ImVec2ih(120, next);
		next = (short)std::min(next + 40, 400);
	}
}

} // namespace ImGuiUtils

SDL_Window* ImGuiUtils::DialogParent() {
	if (SDL_Window* w = SDL_GetKeyboardFocus())
		return w;
	int n = 0;
	SDL_Window** all = SDL_GetWindows(&n);
	SDL_Window* first = all && n > 0 ? all[0] : nullptr;
	SDL_free(all);
	return first;
}

namespace ImGuiUtils {

namespace {
struct WrapBox {
	std::string shown; // as on screen (our line breaks in it)
	std::vector<char> kind; // what each byte of it is (TextWrap)
	std::string value; // the text (our line breaks taken out)
	size_t maxLen = 0;
	float width = -1;
	bool laidOut = false;
	std::vector<char> buf;
};
std::unordered_map<ImGuiID, WrapBox> s_wrapBoxes;

TextWrap::Layout layOut(const WrapBox& box) {
	return TextWrap::Wrap(box.value, box.width, [](const char* b, const char* e) { return ImGui::CalcTextSize(b, e).x; });
}

int wrapBoxCallback(ImGuiInputTextCallbackData* data) {
	auto* box = (WrapBox*)data->UserData;
	const std::string now(data->Buf, (size_t)data->BufTextLen);
	// the cursor and selection in the writer's text
	size_t cursor, selStart, selEnd;
	if (now != box->shown) {
		// an edit: the part that changed lies between the parts before and
		// after it that did not; our breaks keep to those parts (a line break
		// in what was typed or pasted is the writer's own)
		const std::vector<char> kind = TextWrap::KindsAfterEdit(box->shown, box->kind, now);
		std::string value = TextWrap::Unwrap(now, kind);
		cursor = TextWrap::ShownToValue(kind, (size_t)data->CursorPos);
		if (TextWrap::RemovedOnlyWordBreaks(box->shown, box->kind, now)) {
			// Backspace or Delete at the start of a line we broke inside a
			// word: the letter beside it goes, as in any other text box
			if (ImGui::IsKeyDown(ImGuiKey_Delete)) {
				value.erase(cursor, TextWrap::CharAt(value, cursor));
			} else {
				const size_t n = TextWrap::CharBefore(value, cursor);
				value.erase(cursor - n, n);
				cursor -= n;
			}
		}
		if (value.size() > box->maxLen) {
			// too long (the box holds more than maxLen for our breaks): what
			// was just typed or pasted, before the cursor, is cut back
			size_t cut = value.size() - box->maxLen;
			size_t from = cursor >= cut ? cursor - cut : 0;
			while (from > 0 && (((unsigned char)value[from]) & 0xC0) == 0x80)
				from--, cut++;
			value.erase(from, cut);
			cursor = from;
		}
		box->value = value;
		selStart = selEnd = cursor;
	} else {
		cursor = TextWrap::ShownToValue(box->kind, (size_t)data->CursorPos);
		selStart = TextWrap::ShownToValue(box->kind, (size_t)data->SelectionStart);
		selEnd = TextWrap::ShownToValue(box->kind, (size_t)data->SelectionEnd);
	}
	// laid out again (after an edit, or the box's width changed)
	TextWrap::Layout l = layOut(*box);
	if (l.shown != now && l.shown.size() < (size_t)data->BufSize) {
		std::memcpy(data->Buf, l.shown.c_str(), l.shown.size() + 1);
		data->BufTextLen = (int)l.shown.size();
		data->BufDirty = true;
		const bool collapsed = data->SelectionStart == data->SelectionEnd;
		data->CursorPos = (int)TextWrap::ValueToShown(l.kind, cursor);
		data->SelectionStart = collapsed ? data->CursorPos : (int)TextWrap::ValueToShown(l.kind, selStart);
		data->SelectionEnd = collapsed ? data->CursorPos : (int)TextWrap::ValueToShown(l.kind, selEnd);
	}
	box->shown = std::move(l.shown);
	box->kind = std::move(l.kind);
	return 0;
}
} // namespace

bool InputTextWrapped(const char* label, std::string& value, size_t maxLen, const ImVec2& size) {
	const ImGuiID id = ImGui::GetID(label);
	WrapBox& box = s_wrapBoxes[id];
	const ImGuiStyle& style = ImGui::GetStyle();
	const float boxWidth = size.x > 0 ? size.x : ImGui::GetContentRegionAvail().x + size.x;
	// (inside the frame, less room for the scroll bar)
	const float width = std::max(20.0f, boxWidth - style.FramePadding.x * 2 - style.ScrollbarSize - 2);
	const bool active = ImGui::GetActiveID() == id;
	// room for the text and a line break of ours after every letter at most
	if (box.buf.size() != maxLen * 2 + 1)
		box.buf.assign(maxLen * 2 + 1, 0), box.laidOut = false;
	box.maxLen = maxLen;
	// not being typed in: laid out afresh from the text, when it or the
	// width changed (a creature chosen, the window resized)
	if (!active && (!box.laidOut || value != box.value || width != box.width)) {
		box.value = value.substr(0, maxLen);
		box.width = width;
		TextWrap::Layout l = layOut(box);
		box.shown = std::move(l.shown);
		box.kind = std::move(l.kind);
		std::memcpy(box.buf.data(), box.shown.c_str(), box.shown.size() + 1);
		box.laidOut = true;
	}
	box.width = width;
	ImGui::InputTextMultiline(label, box.buf.data(), box.buf.size(), ImVec2(boxWidth, size.y), ImGuiInputTextFlags_CallbackAlways, wrapBoxCallback, &box);
	if (box.value != value) {
		value = box.value;
		return true;
	}
	return false;
}

} // namespace ImGuiUtils
