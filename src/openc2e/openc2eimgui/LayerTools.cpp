// The hand's layer tools (LayerTools.h, HandMovable.h).

#include "LayerTools.h"

#include "Agent.h"
#include "Camera.h"
#include "Cues.h"
#include "Engine.h"
#include "HandMovable.h"
#include "ImGuiUtils.h"
#include "Openc2eImGui.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <imgui.h>

namespace Openc2eImgui {

static const ImU32 kMutedRed = IM_COL32(150, 84, 78, 255);
static const ImU32 kMutedGreen = IM_COL32(92, 140, 98, 255);
static const ImU32 kBrightGreen = IM_COL32(64, 230, 110, 255);
static const ImU32 kBrightRed = IM_COL32(255, 64, 52, 255);

enum Tool { Up50, Up10, Up1, Lock, Gravity, Down1, Down10, Down50, ToolCount };
static const char* const kTips[ToolCount] = {"Raise 50 layers", "Raise 10 layers", "Raise 1 layer", "Lock position", "Gravity toggle",
	"Lower 1 layer", "Lower 10 layers", "Lower 50 layers"};

// n stacked arrow points, up or down, centred on c
static void chevrons(ImDrawList* d, ImVec2 c, int n, bool up, ImU32 col, float size) {
	const float w = size * 0.62f, h = size * 0.20f, step = size * 0.22f;
	const float top = c.y - (n - 1) * step / 2.0f;
	const float thick = std::max(2.0f, size * 0.11f);
	for (int k = 0; k < n; k++) {
		float y = top + k * step;
		ImVec2 p[3];
		if (up) {
			p[0] = ImVec2(c.x - w / 2, y + h / 2), p[1] = ImVec2(c.x, y - h / 2), p[2] = ImVec2(c.x + w / 2, y + h / 2);
		} else {
			p[0] = ImVec2(c.x - w / 2, y - h / 2), p[1] = ImVec2(c.x, y + h / 2), p[2] = ImVec2(c.x + w / 2, y - h / 2);
		}
		d->AddPolyline(p, 3, col, 0, thick);
	}
}

// a lamp: a filled circle with a dark rim and a glint
static void lamp(ImDrawList* d, ImVec2 c, ImU32 col, float cell) {
	const float r = cell * 0.30f;
	d->AddCircleFilled(c, r, col, 24);
	d->AddCircle(c, r, IM_COL32(15, 15, 18, 255), 24, std::max(1.0f, cell * 0.06f));
	d->AddCircleFilled(ImVec2(c.x - r * 0.45f, c.y - r * 0.45f), r * 0.175f, IM_COL32(255, 255, 255, 110), 12);
}

void DrawLayerTools() {
	Agent* a = HandMovable::toolsFor();
	static Agent* shownFor = nullptr;
	static double flashUntil[ToolCount] = {};
	if (!a || !engine.camera) {
		shownFor = nullptr;
		return;
	}
	ImGuiIO& io = ImGui::GetIO();
	const float fb = std::max(0.01f, io.DisplayFramebufferScale.x);
	const bool live = !HandMovable::holding();
	const float cell = std::round(ImGui::GetFontSize() * 1.3f);
	const float pad = std::round(cell * 0.13f);
	// (two world pixels in from the sprite's top left, as the mockup)
	// (ImGui works in the window's logical pixels, as the world view does)
	ImVec2 at(ImGuiUtils::WindowX((a->x + (ImGui::g_Mirrored ? (float)a->getWidth() - 2 : 2) - engine.camera->getX()) * engine.zoom), (a->y + 2 - engine.camera->getY()) * engine.zoom + Openc2eImGui::GetViewportOffsetTop());
	ImGui::SetNextWindowPos(at);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, cell * 0.27f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(24, 27, 34, 215));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(110, 116, 132, 255));
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
							 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBringToFrontOnFocus;
	if (!live)
		flags |= ImGuiWindowFlags_NoInputs; // (held: the clicks are the hand's)
	if (ImGui::Begin("##layertools", nullptr, flags)) {
		ImDrawList* d = ImGui::GetWindowDrawList();
		const double now = ImGui::GetTime();
		for (int t = 0; t < ToolCount; t++) {
			if (t == Down1)
				ImGui::Dummy(ImVec2(cell, std::round(cell * 0.13f))); // (a hair between the groups)
			ImGui::PushID(t);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			bool clicked = ImGui::InvisibleButton("tool", ImVec2(cell, cell));
			bool hovered = live && ImGui::IsItemHovered();
			if (hovered)
				d->AddRectFilled(p0, ImVec2(p0.x + cell, p0.y + cell), IM_COL32(70, 76, 92, 255), cell * 0.2f);
			if (clicked && live) {
				flashUntil[t] = now + 0.35;
				switch (t) {
					case Up50: HandMovable::raise(50); break;
					case Up10: HandMovable::raise(10); break;
					case Up1: HandMovable::raise(1); break;
					case Down1: HandMovable::raise(-1); break;
					case Down10: HandMovable::raise(-10); break;
					case Down50: HandMovable::raise(-50); break;
					case Lock: HandMovable::toggleLock(); break;
					case Gravity: HandMovable::toggleGravity(); break;
				}
			}
			const ImVec2 c(p0.x + cell / 2, p0.y + cell / 2);
			if (t == Lock)
				lamp(d, c, HandMovable::toolsLocked() ? Cues::fill(Cues::Bad, kBrightRed) : Cues::fill(Cues::Good, kMutedGreen), cell);
			else if (t == Gravity)
				lamp(d, c, HandMovable::toolsStay() ? Cues::fill(Cues::Bad, kBrightRed) : Cues::fill(Cues::Good, kBrightGreen), cell);
			else {
				int n = (t == Up50 || t == Down50) ? 3 : (t == Up10 || t == Down10) ? 2 : 1;
				chevrons(d, c, n, t < Lock, now < flashUntil[t] ? Cues::word(Cues::Good, kBrightGreen) : kMutedRed, cell * 0.95f);
			}
			// (color-blind mode: a bar across a lamp that holds the object, as a
			// "no entry" sign, and an arrow down on one that lets it fall)
			const bool held = t == Lock ? HandMovable::toolsLocked() : t == Gravity && HandMovable::toolsStay();
			if (Cues::on() && held)
				Cues::sign(d, c, cell * 0.30f, false);
			else if (Cues::on() && t == Gravity) {
				const float q = cell * 0.15f;
				d->AddTriangleFilled(ImVec2(c.x - q, c.y - q * 0.6f), ImVec2(c.x + q, c.y - q * 0.6f), ImVec2(c.x, c.y + q), IM_COL32(255, 255, 255, 255));
			}
			if (hovered)
				ImGuiUtils::SetTooltip("%s", !Cues::on() ? kTips[t] : t == Lock ? (held ? "Lock position (locked)" : "Lock position (free)") : t == Gravity ? (held ? "Gravity toggle (it stays where you let go)" : "Gravity toggle (it falls when you let go)") : kTips[t]);
			ImGui::PopID();
		}
		if (shownFor != a) {
			shownFor = a;
			fmt::print("* Layer tools for {} (plane {}{}{})\n", a->identify(), a->zorder, HandMovable::toolsLocked() ? ", locked" : "",
				HandMovable::toolsStay() ? ", stays where let go" : "");
		}
	}
	ImGui::End();
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(5);
}

} // namespace Openc2eImgui
