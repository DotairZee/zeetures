// Color-blind mode (Cues.h).

#include "Cues.h"

#include "common/devenv.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting

#include <algorithm>
#include <cmath>
#include <string>

namespace Openc2eImgui::Cues {

static const char* const SETTING = "colour-marks";
static int s_on = -1; // (-1: not read yet)

bool on() {
	if (s_on < 0) {
		if (const char* e = devenv("OPENC2E_COLOUR_MARKS")) // developer aid: 1 on, 0 off
			s_on = std::string(e) == "1" ? 1 : 0;
		else
			s_on = readPlayerSetting(SETTING) == "1" ? 1 : 0;
	}
	return s_on == 1;
}

void use(bool o) {
	s_on = o ? 1 : 0;
}

void setOn(bool o) {
	use(o);
	writePlayerSetting(SETTING, o ? "1" : "0");
}

// ---- the colors (chosen by a search for the largest least distance under
// each kind of color blindness: see CuesTest.cpp) ----

static const ImU32 FILLS[3] = {IM_COL32(52, 98, 240, 255), IM_COL32(230, 196, 130, 255), IM_COL32(226, 108, 42, 255)};
static const ImU32 WORDS[3] = {IM_COL32(150, 200, 255, 255), IM_COL32(235, 215, 160, 255), IM_COL32(240, 125, 45, 255)};
static const ImU32 SET[SERIES] = {IM_COL32(239, 71, 50, 255), IM_COL32(115, 201, 145, 255), IM_COL32(161, 13, 253, 255), IM_COL32(185, 255, 162, 255),
	IM_COL32(209, 128, 210, 255), IM_COL32(246, 195, 219, 255), IM_COL32(255, 255, 255, 255)};
static const ImU32 ROOMS[3] = {IM_COL32(255, 255, 255, 255), IM_COL32(90, 160, 255, 255), IM_COL32(176, 84, 10, 255)};
static const ImU32 SCALE[5] = {IM_COL32(0, 34, 78, 255), IM_COL32(66, 78, 108, 255), IM_COL32(124, 123, 120, 255), IM_COL32(188, 174, 108, 255), IM_COL32(254, 232, 56, 255)};
static const ImU32 INK = IM_COL32(12, 14, 20, 255);

static int part(ImU32 c, int shift) {
	return (int)((c >> shift) & 0xff);
}

static ImU32 mix(ImU32 a, ImU32 b, float t) {
	auto one = [&](int shift) { return (int)std::lround(part(a, shift) + (part(b, shift) - part(a, shift)) * t); };
	return IM_COL32(one(IM_COL32_R_SHIFT), one(IM_COL32_G_SHIFT), one(IM_COL32_B_SHIFT), 255);
}

// (as see-through as the color it stands in for)
static ImU32 like(ImU32 col, ImU32 plain) {
	return (col & ~IM_COL32_A_MASK) | (plain & IM_COL32_A_MASK);
}

ImU32 fill(Level l, ImU32 plain) {
	return on() ? like(FILLS[l], plain) : plain;
}

ImVec4 fill(Level l, const ImVec4& plain) {
	return on() ? ImGui::ColorConvertU32ToFloat4(FILLS[l]) : plain;
}

ImU32 word(Level l, ImU32 plain) {
	return on() ? like(WORDS[l], plain) : plain;
}

ImVec4 word(Level l, const ImVec4& plain) {
	return on() ? ImGui::ColorConvertU32ToFloat4(WORDS[l]) : plain;
}

ImU32 dot(float value, ImU32 plain) {
	if (!on())
		return plain;
	const float v = std::clamp(std::fabs(value), 0.0f, 1.0f);
	return like(mix(IM_COL32(112, 118, 134, 255), value >= 0 ? IM_COL32(70, 145, 255, 255) : IM_COL32(252, 142, 40, 255), 0.38f + 0.62f * v), plain);
}

ImU32 series(int i, ImU32 plain) {
	return on() ? like(SET[i % SERIES], plain) : plain;
}

ImU32 scale(float t, ImU32 plain) {
	if (!on())
		return plain;
	const float at = std::clamp(t, 0.0f, 1.0f) * 4;
	const int k = std::min(3, (int)at);
	return like(mix(SCALE[k], SCALE[k + 1], at - k), plain);
}

ImU32 room(int k, ImU32 plain) {
	return on() ? like(ROOMS[k], plain) : plain;
}

// ---- the marks ----

void symbol(ImDrawList* dl, ImVec2 c, int i, float r, ImU32 col, ImU32 edge) {
	const bool rim = (edge & IM_COL32_A_MASK) != 0;
	const float x = c.x, y = c.y, thick = std::max(1.5f, r * 0.5f);
	// (twice where it is lines: the rim beneath, wider)
	auto line = [&](ImVec2 a, ImVec2 b) {
		if (rim)
			dl->AddLine(a, b, edge, thick + 2);
	};
	auto over = [&](ImVec2 a, ImVec2 b) { dl->AddLine(a, b, col, thick); };
	switch (i % SERIES) {
		case 0:
			if (rim)
				dl->AddCircleFilled(c, r + 1, edge, 16);
			dl->AddCircleFilled(c, r, col, 16);
			break;
		case 1: {
			const float q = r * 0.88f;
			if (rim)
				dl->AddRectFilled(ImVec2(x - q - 1, y - q - 1), ImVec2(x + q + 1, y + q + 1), edge);
			dl->AddRectFilled(ImVec2(x - q, y - q), ImVec2(x + q, y + q), col);
			break;
		}
		case 2: {
			auto tri = [&](float q, ImU32 k) { dl->AddTriangleFilled(ImVec2(x, y - q * 1.1f), ImVec2(x + q * 1.1f, y + q * 0.85f), ImVec2(x - q * 1.1f, y + q * 0.85f), k); };
			if (rim)
				tri(r + 1.6f, edge);
			tri(r, col);
			break;
		}
		case 3: {
			auto dia = [&](float q, ImU32 k) { dl->AddQuadFilled(ImVec2(x, y - q), ImVec2(x + q, y), ImVec2(x, y + q), ImVec2(x - q, y), k); };
			if (rim)
				dia(r * 1.2f + 1.4f, edge);
			dia(r * 1.2f, col);
			break;
		}
		case 4: {
			const float q = r * 0.85f;
			const ImVec2 a(x - q, y - q), b(x + q, y + q), d(x - q, y + q), e(x + q, y - q);
			line(a, b), line(d, e), over(a, b), over(d, e);
			break;
		}
		case 5: {
			const float q = r * 1.1f;
			const ImVec2 a(x - q, y), b(x + q, y), d(x, y - q), e(x, y + q);
			line(a, b), line(d, e), over(a, b), over(d, e);
			break;
		}
		default:
			if (rim)
				dl->AddCircle(c, r - thick / 2, edge, 16, thick + 2);
			dl->AddCircle(c, r - thick / 2, col, 16, thick);
	}
}

void symbolOn(ImDrawList* dl, ImVec2 c, int i, float r, ImU32 ground) {
	const float light = 0.2126f * part(ground, IM_COL32_R_SHIFT) + 0.7152f * part(ground, IM_COL32_G_SHIFT) + 0.0722f * part(ground, IM_COL32_B_SHIFT);
	symbol(dl, c, i, r, light < 90 ? IM_COL32(255, 255, 255, 255) : INK, 0);
}

void symbolsAlong(ImDrawList* dl, const ImVector<ImVec2>& pts, int i, float left, float right, ImU32 col) {
	// (each set's symbols a little further along than the last's, so that lines
	// lying together do not hide each other's)
	const float apart = 78, margin = 8;
	bool any = false;
	for (float x = right - margin - i * apart / SERIES; x > left + margin; x -= apart) {
		const ImVec2* best = nullptr;
		for (auto& p : pts)
			if (!best || std::fabs(p.x - x) < std::fabs(best->x - x))
				best = &p;
		if (best && std::fabs(best->x - x) < 4)
			symbol(dl, *best, i, 4.5f, col), any = true;
	}
	if (!any && pts.Size > 1) // (a line that has only begun: one all the same)
		symbol(dl, pts[std::min(pts.Size - 1, pts.Size * (i + 1) / (SERIES + 1))], i, 4.5f, col);
}

void sign(ImDrawList* dl, ImVec2 c, float r, bool plus) {
	const float arm = std::max(2.6f, r * 0.55f), half = std::max(0.75f, r * 0.13f);
	dl->AddRectFilled(ImVec2(c.x - arm, c.y - half), ImVec2(c.x + arm, c.y + half), INK);
	if (plus)
		dl->AddRectFilled(ImVec2(c.x - half, c.y - arm), ImVec2(c.x + half, c.y + arm), INK);
}

float arrow(ImDrawList* dl, ImVec2 at, bool up, ImU32 col) {
	const float w = 8, h = 7, y = at.y + (ImGui::GetTextLineHeight() - h) / 2;
	if (up)
		dl->AddTriangleFilled(ImVec2(at.x + w / 2, y), ImVec2(at.x + w, y + h), ImVec2(at.x, y + h), col);
	else
		dl->AddTriangleFilled(ImVec2(at.x, y), ImVec2(at.x + w, y), ImVec2(at.x + w / 2, y + h), col);
	return w + 2;
}

void stripes(ImDrawList* dl, ImVec2 a, ImVec2 b) {
	if (b.x - a.x < 1 || b.y - a.y < 1)
		return;
	const float h = b.y - a.y;
	dl->PushClipRect(a, b, true);
	for (float x = a.x; x < b.x + h; x += 7)
		dl->AddLine(ImVec2(x, a.y - 1), ImVec2(x - h - 2, b.y + 1), IM_COL32(0, 0, 0, 90), 2.0f);
	dl->PopClipRect();
}

void brokenRing(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float thick, ImU32 edge) {
	const float turn = 2 * 3.14159265f / 6, past = 1.2f / std::max(1.0f, r);
	for (int k = 0; k < 6; k++) {
		if (edge & IM_COL32_A_MASK) { // (a rim beneath, for a bright ground)
			dl->PathArcTo(c, r, k * turn - past, k * turn + turn * 0.57f + past, 6);
			dl->PathStroke(edge, 0, thick + 2.4f);
		}
		dl->PathArcTo(c, r, k * turn, k * turn + turn * 0.57f, 6);
		dl->PathStroke(col, 0, thick);
	}
}

void levelBar(float fraction, ImVec2 size, const char* text, Level l, const ImVec4& plain) {
	ImGui::PushStyleColor(ImGuiCol_PlotHistogram, fill(l, plain));
	if (!on() || l != Bad) {
		ImGui::ProgressBar(fraction, size, text);
	} else { // (the stripes go under the words)
		ImGui::ProgressBar(fraction, size, "");
		const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), ts = ImGui::CalcTextSize(text);
		const float end = a.x + (b.x - a.x) * std::clamp(fraction, 0.0f, 1.0f);
		const ImGuiStyle& st = ImGui::GetStyle();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		stripes(dl, a, ImVec2(end, b.y));
		dl->AddText(ImVec2(std::clamp(end + st.ItemSpacing.x, a.x, std::max(a.x, b.x - ts.x - st.ItemInnerSpacing.x)), a.y + (b.y - a.y - ts.y) / 2), ImGui::GetColorU32(ImGuiCol_Text), text);
	}
	ImGui::PopStyleColor();
}

} // namespace Openc2eImgui::Cues
