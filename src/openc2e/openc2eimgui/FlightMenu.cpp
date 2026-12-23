/*
 *  FlightMenu.cpp
 *  openc2e (Zeetures)
 *
 *  Flight in the kits: see FlightMenu.h.
 */

#include "FlightMenu.h"

#include "Agent.h"
#include "C2KitsInternal.h"
#include "ImGuiUtils.h"
#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Flight.h"
#include "creatures/FlightPhysics.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>

using namespace Flight;

static const char* const OFF_TIP = "Tick \"Creatures can fly\" in File > Preferences > World first.";

static const char* styleTip(int style) {
	switch (style) {
		case NONE: return "They stay on the ground, and pass on no flight.";
		case WINGLESS: return "They rise and hover upright, then fly level with their arms ahead and legs behind.\nFor creatures with no wings.";
		case BODY_WINGS: return "They climb and glide hung from their wings, arms and legs dangling.\nFor creatures whose wings are on their bodies.";
		case ARM_WINGS: return "They beat their arms to rise, and sweep them from front to back to fly level.\nFor creatures whose arms are wings.";
		default: return "This breed is left as it is: its creatures fly only if they inherit it or are set to one by one.";
	}
}

// Drawn, not a picture, so that it is sharp at any size. Wingless: a figure
// flying level, arms ahead. Wings on the body: a pair of wings spread about
// a body. Wings for arms: a figure upright, its arms two wings.
void DrawFlightBadge(ImDrawList* dl, ImVec2 c, float r, int style) {
	if (style <= NONE || style >= STYLE_COUNT)
		return;
	static const ImU32 back[STYLE_COUNT] = {0, IM_COL32(196, 78, 60, 255), IM_COL32(58, 118, 196, 255), IM_COL32(52, 140, 92, 255)};
	const ImU32 ink = IM_COL32(255, 252, 240, 255);
	dl->AddCircleFilled(c + ImVec2(0, r * 0.12f), r * 1.1f, IM_COL32(0, 0, 0, 90), 32);
	dl->AddCircleFilled(c, r * 1.08f, IM_COL32(250, 240, 214, 255), 32);
	dl->AddCircleFilled(c, r * 0.94f, back[style], 32);
	auto at = [&](float x, float y) { return ImVec2(c.x + x * r, c.y + y * r); };
	const float w = std::max(1.2f, r * 0.2f);
	// a wing, from its joint out to its tip, with three feathers below
	auto wing = [&](float side, float jx, float jy, float lift) {
		const ImVec2 tip = at(side * (jx + 0.62f), jy - lift);
		dl->AddTriangleFilled(at(side * jx, jy), tip, at(side * (jx + 0.46f), jy + 0.16f), ink);
		dl->AddTriangleFilled(at(side * jx, jy), at(side * (jx + 0.5f), jy - lift * 0.3f), at(side * (jx + 0.28f), jy + 0.3f), ink);
		dl->AddTriangleFilled(at(side * jx, jy), at(side * (jx + 0.3f), jy), at(side * (jx + 0.1f), jy + 0.38f), ink);
	};
	if (style == WINGLESS) {
		dl->AddCircleFilled(at(0.28f, -0.2f), r * 0.19f, ink, 16);
		dl->AddLine(at(0.12f, -0.02f), at(-0.34f, 0.12f), ink, w * 1.5f);
		dl->AddLine(at(0.1f, 0.0f), at(0.72f, 0.02f), ink, w * 0.8f);
		dl->AddLine(at(-0.3f, 0.1f), at(-0.7f, 0.24f), ink, w * 0.9f);
		dl->AddLine(at(-0.2f, -0.28f), at(-0.62f, -0.18f), IM_COL32(255, 252, 240, 170), w * 0.5f);
		dl->AddLine(at(-0.05f, 0.42f), at(-0.5f, 0.54f), IM_COL32(255, 252, 240, 170), w * 0.5f);
	} else if (style == BODY_WINGS) {
		for (float side : {-1.0f, 1.0f})
			wing(side, 0.13f, -0.06f, 0.5f);
		dl->AddCircleFilled(at(0, -0.16f), r * 0.14f, ink, 16);
		dl->AddTriangleFilled(at(-0.14f, -0.06f), at(0.14f, -0.06f), at(0, 0.52f), ink);
	} else {
		dl->AddCircleFilled(at(0, -0.46f), r * 0.2f, ink, 16);
		dl->AddLine(at(0, -0.24f), at(0, 0.26f), ink, w * 1.4f);
		dl->AddLine(at(-0.03f, 0.22f), at(-0.16f, 0.66f), ink, w * 0.8f);
		dl->AddLine(at(0.03f, 0.22f), at(0.16f, 0.66f), ink, w * 0.8f);
		for (float side : {-1.0f, 1.0f})
			wing(side, 0.08f, -0.14f, 0.12f);
	}
}

int BreedFlightBadge(int species, int slot) {
	return on() && species >= 0 && slot >= 0 ? std::max(0, breedStyle(species, slot)) : 0;
}

// The list itself; true when another was picked. notSet: "Not set" (-1) too.
static bool flightCombo(const char* id, int& style, bool notSet, float width) {
	bool picked = false;
	const float h = ImGui::GetFrameHeight();
	ImGui::SetNextItemWidth(width);
	if (ImGui::BeginCombo(id, styleName(style))) {
		for (int s = notSet ? -1 : 0; s < STYLE_COUNT; s++) {
			ImGui::PushID(s);
			const ImVec2 p = ImGui::GetCursorScreenPos();
			if (ImGui::Selectable("##style", s == style, 0, ImVec2(0, h)) && s != style)
				style = s, picked = true;
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", styleTip(s));
			ImDrawList* dl = ImGui::GetWindowDrawList();
			DrawFlightBadge(dl, p + ImVec2(h / 2 + 1, h / 2), h * 0.38f, s);
			dl->AddText(p + ImVec2(h + 6, (h - ImGui::GetFontSize()) / 2), ImGui::GetColorU32(ImGuiCol_Text), styleName(s));
			ImGui::PopID();
		}
		ImGui::EndCombo();
	} else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("%s", on() ? styleTip(style) : OFF_TIP);
	return picked;
}

void BreedFlightSetting(int species, int slot, const std::string& name, float width) {
	static int askSpecies = -1, askSlot = -1, askStyle = -1;
	static size_t askCount = 0;
	const bool allowed = on();
	int style = breedStyle(species, slot);
	ImGui::PushID("breedflight");
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Flight:");
	ImGui::SameLine();
	if (!allowed)
		ImGui::BeginDisabled();
	const bool picked = flightCombo("##flight", style, true, width);
	if (!allowed)
		ImGui::EndDisabled();
	if (picked) {
		setBreedStyle(species, slot, style);
		if (style >= 0 && (askCount = livingOfBreed(species, slot, style).size()) > 0) {
			askSpecies = species, askSlot = slot, askStyle = style;
			ImGui::OpenPopup("living");
		}
	}
	if (ImGui::BeginPopup("living")) {
		if (askSpecies != species || askSlot != slot)
			ImGui::CloseCurrentPopup();
		ImGui::Text("Every %s from now on: %s.", name.c_str(), styleName(askStyle));
		ImGui::Text("Set the %d already living in this world too?", (int)askCount);
		ImGui::TextDisabled("(Those you set by hand, or who inherited it, are left as they are.)");
		if (ImGui::Button("Yes, them too")) {
			giveToLiving(askSpecies, askSlot, askStyle);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Only new ones"))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::PopID();
}

void CreatureFlightSection(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c || !world.history)
		return;
	const Gene gene = geneOf(a);
	if (!on() && gene.source == NO_RECORD)
		return; // (nothing to show, nor to set)
	Openc2eImgui::KitHeading("Flight");
	const std::string mon = world.history->findMoniker(c->getGenome());
	int style = gene.style();
	ImGui::PushID("creatureflight");
	if (!on())
		ImGui::BeginDisabled();
	if (flightCombo("##flight", style, false, 190))
		give(mon, (Style)style, BY_HAND);
	if (!on())
		ImGui::EndDisabled();
	ImGui::PopID();
	if (gene.power() > 0) {
		ImGui::SameLine();
		const float h = ImGui::GetFrameHeight();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		DrawFlightBadge(ImGui::GetWindowDrawList(), p + ImVec2(h / 2, h / 2), h * 0.42f, gene.style());
		ImGui::Dummy(ImVec2(h, h));
	}
	ImGui::TextWrapped("%s", describe(gene).c_str());
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("They have two copies of the gene, one from each parent, and pass one of them on to each of their young,\n"
							   "with the wings, or lack of them, that goes with it. One copy makes a weak flier, two a strong one.\n"
							   "Chosen here, both copies become the same, with the look they have now.\n"
							   "Young they have afterwards inherit it; those already born, or conceived, do not change.");
	if (gene.power() <= 0)
		return;
	const int skill = (int)std::lround(100 * c->flySkill), strength = (int)std::lround(100 * c->flyEnergy);
	if (auto* sk = dynamic_cast<SkeletalCreature*>(a)) {
		const char* why = "";
		const bool can = sk->flying() || sk->canFly(&why);
		ImGui::TextWrapped("In the air they %s. Flying skill %d%%, strength for flying %d%%. %s", FlightPhysics::stageName(c->flySkill, c->flights, (int)c->getStage()), skill, strength,
			sk->flying() ? "In the air now." : can ? "They could set off now." : fmt::format("Not flying now: {}.", why).c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Skill grows by flying, and by watching others who fly better. Strength is used up in the air,\n"
								   "faster climbing or carrying something, and comes back with rest.\n"
								   "Babies only flutter; they fly higher and longer as they grow, and lower and shorter again when old.\n"
								   "The young learn fastest. Nobody sets off in a storm or from the water.");
	}
}

/* vim: set noet: */
