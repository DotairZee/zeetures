/*
 *  FlightMenu.cpp
 *  openc2e (Zeetures)
 *
 *  Flight in the kits: see FlightMenu.h.
 */

#include "FlightMenu.h"

#include "Agent.h"
#include "C2KitsInternal.h"
#include "EmbeddedFiles.h"
#include "ImGuiUtils.h"
#include "UiLanguage.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "common/io/SpanReader.h"
#include "creatures/BreedTraits.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Flight.h"
#include "creatures/FlightPhysics.h"
#include "creatures/FlightWeather.h"
#include "creatures/Hopping.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "fileformats/pngImage.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <map>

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

// The badges are three pictures, silhouettes of norns in flight that the
// owner chose (2026-12-23, "D, each its own way"; data/hatchery/flight-*.png).
// Each is made once for every size it is shown at, in the screen's own
// pixels, so it is sharp however small: every pixel is the mean of those of
// the picture it covers.
// (Hopping's four, hop-*.png, are made in the same style.)
static Texture badgePicture(const std::string& name, int size) {
	static std::map<std::string, Image> pictures;
	Image& big = pictures[name];
	if (!big) {
		const auto bytes = EmbeddedFile((name + ".png").c_str());
		if (bytes.empty())
			return {};
		try {
			SpanReader in(bytes);
			big = ReadPngFile(in).at(0);
		} catch (const std::exception& e) {
			fmt::print("* The badge {}: {}\n", name, e.what());
			return {};
		}
	}
	if (big.format != if_rgba32)
		return {};
	Image im;
	im.width = im.height = size;
	im.format = if_rgba32;
	im.data = shared_array<uint8_t>((size_t)size * size * 4);
	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++) {
			const int x0 = x * big.width / size, x1 = std::max(x0 + 1, (x + 1) * big.width / size);
			const int y0 = y * big.height / size, y1 = std::max(y0 + 1, (y + 1) * big.height / size);
			unsigned int sum[4] = {};
			for (int v = y0; v < y1; v++)
				for (int u = x0; u < x1; u++) {
					const uint8_t* p = big.data.data() + ((size_t)v * big.width + u) * 4;
					for (int c = 0; c < 3; c++)
						sum[c] += p[c] * p[3];
					sum[3] += p[3];
				}
			uint8_t* q = &im.data[((size_t)y * size + x) * 4];
			for (int c = 0; c < 3; c++)
				q[c] = (uint8_t)(sum[3] ? sum[c] / sum[3] : 0);
			q[3] = (uint8_t)(sum[3] / ((x1 - x0) * (y1 - y0)));
		}
	return get_backend()->createTextureFromImage(im);
}

static void drawBadge(ImDrawList* dl, ImVec2 c, float r, const std::string& name, bool dim) {
	static std::map<std::pair<std::string, int>, Texture> made;
	const float fb = std::max(0.01f, ImGui::GetIO().DisplayFramebufferScale.x);
	const int size = std::clamp((int)std::lround(2 * r * fb), 4, 256);
	auto it = made.find({name, size});
	if (it == made.end())
		it = made.emplace(std::make_pair(name, size), badgePicture(name, size)).first;
	if (!it->second)
		return;
	const ImVec2 at(std::round((c.x - r) * fb) / fb, std::round((c.y - r) * fb) / fb);
	dl->AddImage(it->second.as<ImTextureID>(), at, at + ImVec2(size / fb, size / fb), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, dim ? 110 : 255));
}

void DrawFlightBadge(ImDrawList* dl, ImVec2 c, float r, int style, bool dim) {
	if (style > NONE && style < STYLE_COUNT)
		drawBadge(dl, c, r, fmt::format("flight-{}", styleKey(style)), dim);
}

void DrawHopBadge(ImDrawList* dl, ImVec2 c, float r, int style, bool dim) {
	if (style > Hopping::NONE && style < Hopping::STYLE_COUNT)
		drawBadge(dl, c, r, fmt::format("hop-{}", Hopping::styleKey(style)), dim);
}

// Shown while flight (or hopping) is on in this world; and, faintly, while it
// is off, for a breed that was made with it (BreedTraits.h).
int BreedFlightBadge(int species, int slot) {
	if (species < 0 || slot < 0)
		return 0;
	const BreedTraits::Traits* made = on() ? nullptr : BreedTraits::of(species, slot);
	return on() || (made && made->flight > 0) ? std::max(0, breedStyle(species, slot)) : 0;
}

int BreedHopBadge(int species, int slot) {
	if (species < 0 || slot < 0)
		return 0;
	const BreedTraits::Traits* made = Hopping::on() ? nullptr : BreedTraits::of(species, slot);
	return Hopping::on() || (made && made->hops > 0) || Hopping::bornTo(species, slot) ? std::max(0, Hopping::breedStyle(species, slot)) : 0;
}

// Both side by side, hopping first (owner, 2026-12-25), their middle at `c`.
void DrawBreedBadges(ImDrawList* dl, ImVec2 c, float r, int species, int slot) {
	const int hops = BreedHopBadge(species, slot), flies = BreedFlightBadge(species, slot);
	const float apart = hops && flies ? r + std::max(1.0f, std::round(r / 8)) : 0;
	DrawHopBadge(dl, ImVec2(c.x - apart, c.y), r, hops, !Hopping::on());
	DrawFlightBadge(dl, ImVec2(c.x + apart, c.y), r, flies, !on());
}

// Where the choice cannot be made yet: a button that lets them, beside it
// (owner, 2026-12-25: both "possible wherever it can be selected").
constexpr const char* TURN_ON = "Turn on";

static float turnOnWidth() {
	return ImGui::CalcTextSize(TURN_ON).x + 2 * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
}

static bool turnOnButton(const char* what) {
	ImGui::SameLine();
	const bool pressed = ImGui::Button(TURN_ON);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Let creatures %s in this world.\nThe same as ticking \"Creatures can %s\" in File > Preferences > World.", what, what);
	return pressed;
}

// a breed's row: its name, then the list, lined up with the other's
static float rowLabel(const char* label) {
	const float x = ImGui::GetCursorPosX(), column = UiLanguage::room(ImGui::CalcTextSize("Hopping:").x, {"Flight:"}, 0) + ImGui::GetStyle().ItemSpacing.x;
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::SameLine();
	ImGui::SetCursorPosX(x + column);
	return column;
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
	const float list = width - rowLabel("Flight:") - (allowed ? 0 : turnOnWidth());
	if (!allowed)
		ImGui::BeginDisabled();
	const bool picked = flightCombo("##flight", style, true, list);
	if (!allowed) {
		ImGui::EndDisabled();
		if (turnOnButton("fly"))
			setOn(true);
	}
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
	if (!on() && !Hopping::on() && gene.source == NO_RECORD)
		return; // (nothing to show, nor to set)
	Openc2eImgui::KitHeading("Flight");
	const std::string mon = world.history->findMoniker(c->getGenome());
	int style = gene.style();
	ImGui::PushID("creatureflight");
	const bool allowed = on();
	if (!allowed)
		ImGui::BeginDisabled();
	if (flightCombo("##flight", style, false, 190))
		give(mon, (Style)style, BY_HAND);
	if (!allowed) {
		ImGui::EndDisabled();
		if (turnOnButton("fly"))
			setOn(true);
	}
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
		const std::string weather = FlightWeather::describe(a);
		ImGui::TextWrapped("In the air they %s. Flying skill %d%%, strength for flying %d%%. %s", FlightPhysics::stageName(c->flySkill, c->flights, (int)c->getStage()), skill, strength,
			(std::string(sk->flying() ? "In the air now." : can ? "They could set off now." : fmt::format("Not flying now: {}.", why)) + (weather.empty() ? "" : " " + weather)).c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Skill grows by flying, and by watching others who fly better. Strength is used up in the air,\n"
								   "faster climbing or carrying something, and comes back with rest.\n"
								   "Babies only flutter; they fly higher and longer as they grow, and lower and shorter again when old.\n"
								   "The young learn fastest. Nobody sets off from the water. Weather makes it easier or harder: see Help > Flying.");
	}
}

// ---- hopping ----

static const char* const HOP_OFF_TIP = "Tick \"Creatures can hop\" in File > Preferences > World first.";

static const char* hopTip(int style) {
	switch (style) {
		case Hopping::NONE: return "They walk, and pass on no hopping.";
		case Hopping::LITTLE: return "They go along in quick, low hops.";
		case Hopping::FROG: return "They crouch, then leap far and high.\nA breed like Frog Norns might hop this way.";
		case Hopping::KANGAROO: return "They spring on from one long bound to the next.";
		case Hopping::MIXED: return "They go along in little hops, and in long bounds when they are in a hurry.\nA breed like kangaroos might hop this way.";
		default: return "This breed is left as it is: its creatures hop only if they inherit it or are set to one by one.";
	}
}

static bool hopCombo(const char* id, int& style, bool notSet, float width) {
	bool picked = false;
	const float h = ImGui::GetFrameHeight();
	ImGui::SetNextItemWidth(width);
	if (ImGui::BeginCombo(id, Hopping::styleName(style))) {
		for (int s = notSet ? -1 : 0; s < Hopping::STYLE_COUNT; s++) {
			ImGui::PushID(s);
			const ImVec2 p = ImGui::GetCursorScreenPos();
			if (ImGui::Selectable("##style", s == style, 0, ImVec2(0, h)) && s != style)
				style = s, picked = true;
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", hopTip(s));
			ImDrawList* dl = ImGui::GetWindowDrawList();
			DrawHopBadge(dl, p + ImVec2(h / 2 + 1, h / 2), h * 0.38f, s);
			dl->AddText(p + ImVec2(h + 6, (h - ImGui::GetFontSize()) / 2), ImGui::GetColorU32(ImGuiCol_Text), Hopping::styleName(s));
			ImGui::PopID();
		}
		ImGui::EndCombo();
	} else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("%s", Hopping::on() ? hopTip(style) : HOP_OFF_TIP);
	return picked;
}

void BreedHopSetting(int species, int slot, const std::string& name, float width) {
	static int askSpecies = -1, askSlot = -1, askStyle = -1;
	static size_t askCount = 0;
	const bool allowed = Hopping::on();
	int style = Hopping::breedStyle(species, slot);
	ImGui::PushID("breedhops");
	const float list = width - rowLabel("Hopping:") - (allowed ? 0 : turnOnWidth());
	if (!allowed)
		ImGui::BeginDisabled();
	const bool picked = hopCombo("##hops", style, true, list);
	if (!allowed) {
		ImGui::EndDisabled();
		if (turnOnButton("hop"))
			Hopping::setOn(true);
	}
	if (picked) {
		Hopping::setBreedStyle(species, slot, style);
		if (style >= 0 && (askCount = Hopping::livingOfBreed(species, slot).size()) > 0) {
			askSpecies = species, askSlot = slot, askStyle = style;
			ImGui::OpenPopup("living");
		}
	}
	if (ImGui::BeginPopup("living")) {
		if (askSpecies != species || askSlot != slot)
			ImGui::CloseCurrentPopup();
		ImGui::Text("Every %s from now on: %s.", name.c_str(), Hopping::styleName(askStyle));
		ImGui::Text("Set the %d already living in this world too?", (int)askCount);
		ImGui::TextDisabled("(Those you set by hand, or who inherited it, are left as they are.)");
		if (ImGui::Button("Yes, them too")) {
			Hopping::giveToLiving(askSpecies, askSlot, askStyle);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Only new ones"))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::PopID();
}

void CreatureHopSection(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c || !world.history)
		return;
	const Hopping::Gene gene = Hopping::geneOf(a);
	if (!Hopping::on() && !on() && gene.source == Hopping::NO_RECORD)
		return; // (nothing to show, nor to set)
	Openc2eImgui::KitHeading("Hopping");
	int style = gene.style();
	ImGui::PushID("creaturehops");
	const bool allowed = Hopping::on();
	if (!allowed)
		ImGui::BeginDisabled();
	if (hopCombo("##hops", style, false, 190))
		Hopping::give(world.history->findMoniker(c->getGenome()), (Hopping::Style)style, Hopping::BY_HAND);
	if (!allowed) {
		ImGui::EndDisabled();
		if (turnOnButton("hop"))
			Hopping::setOn(true);
	}
	ImGui::PopID();
	if (gene.power() > 0) {
		ImGui::SameLine();
		const float h = ImGui::GetFrameHeight();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		DrawHopBadge(ImGui::GetWindowDrawList(), p + ImVec2(h / 2, h / 2), h * 0.42f, gene.style());
		ImGui::Dummy(ImVec2(h, h));
	}
	ImGui::TextWrapped("%s", Hopping::describe(gene).c_str());
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("They have two copies of the gene, one from each parent, and pass one of them on to each of their young.\n"
							   "One copy makes for lower, shorter hops, two for full ones.\n"
							   "Chosen here, both copies become the same.\n"
							   "Young they have afterwards inherit it; those already born, or conceived, do not change.");
}

/* vim: set noet: */
