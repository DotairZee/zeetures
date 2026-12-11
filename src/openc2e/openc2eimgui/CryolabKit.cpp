// The Cryolab (owner, 2026-12-11): the window for the creature frozen in the
// cryo cabinet (creatures/Experiments.h). One window, no tabs: what can be
// changed, chosen from lists grouped by what each change does (not by where
// it came from), how long each lasts and whether its young inherit it; a
// random zap, raising a body, mending organs; the changes waiting for the
// thaw, what it has in force (with undo), the strain, and the thaw itself.
// Every change waits for the thaw. It opens only while a creature is frozen
// (a click on the frozen cabinet, or the toolbar's snowflake).
//
// Player-visible text: British spelling.

#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "Engine.h"
#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Experiments.h"
#include "creatures/Lightning.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <fmt/format.h>
#include <imgui.h>
#include <set>
#include <string>
#include <vector>

namespace Openc2eImgui {

namespace {

// The changes, grouped by what they do. (Phase 4's recipes are to slot in
// here as groups of their own.) A catalogue key in no group is put under
// the body's.
struct Group {
	const char* name;
	std::vector<const char*> keys;
};
const std::vector<Group>& groups() {
	static const std::vector<Group> g = {
		{"Body", {"giant", "tiny", "fast", "slow", "featherweight", "waterbreather", "weatherproof", "ageless", "lucky", "heal", "fever", "ravenous", "thrown", "dancing"}},
		{"Looks", {"glowing", "scorched"}},
		{"Mind and feelings", {"fearless", "stormshy", "wired", "machines", "weatherwise", "foodfinder"}},
		{"Words and voice", {"polyglot", "insight", "backwards", "parrot", "squeaky", "croaky"}},
		{"Among others", {"leader", "lovestruck", "contrary", "healer", "beastfriend", "charged", "magnetic", "rod", "sparkhands", "greenthumb"}},
		{"Breeding", {"mutagen", "overdue"}},
	};
	return g;
}

// how long a change lasts: the six choices (owner, 2026-12-11)
struct Span {
	const char* name;
	long ticks;
};
const Span SPANS[] = {
	{"A few minutes", Lightning::A_FEW_MINUTES},
	{"An hour", Lightning::AN_HOUR},
	{"A game day", Lightning::A_GAME_DAY},
	{"A season", Lightning::A_SEASON},
	{"A lifetime", Lightning::LIFETIME},
	{"Forever", Lightning::FOREVER},
};
const int NUM_SPANS = (int)(sizeof(SPANS) / sizeof(SPANS[0]));

std::string s_chosen = "giant"; // the change shown on the right
int s_span = 1; // (an hour)
bool s_inherit = false; // "Pass down to its young": off unless ticked
std::string s_said; // the last answer (a zap's roll, a refusal), shown under the buttons
ImVec4 s_saidColor;

const ImVec4 GOOD(0.55f, 0.85f, 0.55f, 1), BAD(0.95f, 0.55f, 0.45f, 1), ICE(0.62f, 0.90f, 1.0f, 1);

void tell(const std::string& text, const ImVec4& color) {
	s_said = text;
	s_saidColor = color;
}

void add(const Experiments::Change& c, const std::string& done) {
	std::string why;
	if (Experiments::addChange(c, &why))
		tell(done, GOOD);
	else
		tell(Experiments::changeName(c) + ": not now (" + why + ").", BAD);
}

std::string spanWords(long ticks) {
	for (auto& s : SPANS)
		if (s.ticks == ticks)
			return s.name;
	return Lightning::durationName(ticks);
}

// how long it has been frozen, in play time
std::string frozenWords(unsigned int ticks) {
	unsigned int minutes = ticks / 600;
	if (minutes < 1)
		return "less than a minute";
	if (minutes < 120)
		return fmt::format("{} minute{}", minutes, minutes == 1 ? "" : "s");
	return fmt::format("{} hours", minutes / 60);
}

const char* kindWord(Lightning::Kind k) {
	switch (k) {
		case Lightning::Kind::INSTANT: return "Happens once";
		case Lightning::Kind::TIMED: return "Lasts a while";
		case Lightning::Kind::POWER: return "A gift";
		default: return "";
	}
}

void drawList(bool dead) {
	ImGui::BeginChild("changes", ImVec2(230, 330), ImGuiChildFlags_Borders);
	if (dead)
		ImGui::BeginDisabled();
	std::set<std::string> placed;
	auto item = [&](const Lightning::EffectInfo& e) {
		placed.insert(e.key);
		bool waiting = false;
		for (auto& c : Experiments::changes())
			waiting |= c.kind == Experiments::ChangeKind::LIGHTNING && c.key == e.key;
		std::string label = fmt::format("{}{}##{}", e.name, waiting ? "  (waiting)" : "", e.key);
		if (ImGui::Selectable(label.c_str(), s_chosen == e.key))
			s_chosen = e.key;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", e.description);
	};
	for (auto& g : groups()) {
		KitHeading(g.name);
		for (const char* k : g.keys)
			if (const Lightning::EffectInfo* e = Lightning::findEffect(k); e && e->kind != Lightning::Kind::RAISE)
				item(*e);
	}
	bool more = false;
	for (auto& e : Lightning::catalogue())
		if (e.kind != Lightning::Kind::RAISE && !placed.count(e.key)) {
			if (!more)
				KitHeading("More");
			more = true;
			item(e);
		}
	if (dead)
		ImGui::EndDisabled();
	ImGui::EndChild();
}

void drawChosen(bool dead, bool canChange) {
	const Lightning::EffectInfo* e = Lightning::findEffect(s_chosen);
	if (!e)
		return;
	KitHeading(e->name);
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330);
	ImGui::TextUnformatted(e->description);
	ImGui::TextDisabled("%s.", kindWord(e->kind));
	ImGui::PopTextWrapPos();
	const bool lasts = e->kind != Lightning::Kind::INSTANT;
	if (lasts) {
		ImGui::SetNextItemWidth(160);
		if (ImGui::BeginCombo("How long", SPANS[s_span].name)) {
			for (int i = 0; i < NUM_SPANS; i++)
				if (ImGui::Selectable(SPANS[i].name, i == s_span))
					s_span = i;
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("A lifetime ends when it dies. Forever stays even if it is raised from the dead.");
		ImGui::Checkbox("Pass down to its young", &s_inherit);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Its babies are born with it too, and theirs, every generation after: babies bred, spliced, or remade by the Metamorph.");
	}
	if (!canChange || dead)
		ImGui::BeginDisabled();
	if (ImGui::Button("Add to the changes")) {
		Experiments::Change c;
		c.kind = Experiments::ChangeKind::LIGHTNING;
		c.key = e->key;
		c.ticks = lasts ? SPANS[s_span].ticks : 0;
		c.inherit = lasts && s_inherit;
		add(c, fmt::format("{} will be made at the thaw{}.", e->name, c.inherit ? ", and passed down" : ""));
	}
	if (!canChange || dead)
		ImGui::EndDisabled();
}

void drawExtras(Agent* who, bool dead, bool canChange) {
	ImGui::Spacing();
	KitHeading("More changes");
	if (!canChange)
		ImGui::BeginDisabled();
	if (dead) {
		if (ImGui::Button("Raise from the dead"))
			add({Experiments::ChangeKind::RAISE, "", 0, false}, "It will be raised as Frankenstein's creature when it is let out.");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Raised once it is out of the cabinet: alive again, a new creature that does not die of old age, until it meets its match.");
	} else {
		if (ImGui::Button("Random zap")) {
			Experiments::Change c{Experiments::ChangeKind::ZAP, Lightning::rollBolt(who), 0, false};
			const Lightning::EffectInfo* z = c.key.empty() ? nullptr : Lightning::findEffect(c.key);
			add(c, z ? fmt::format("The zap came up: {}. {}", z->name, z->description) : std::string("The zap came up: only the jolt."));
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Lightning's own odds, rolled now: now and then a gift, sometimes something strange, most often only the jolt.");
		ImGui::SameLine();
		int damaged = Experiments::damagedOrgans(who);
		std::string mend = damaged ? fmt::format("Repair organs ({} damaged)", damaged) : std::string("Repair organs");
		if (ImGui::Button(mend.c_str()))
			add({Experiments::ChangeKind::REPAIR, "", 0, false}, "Its organs will be mended at the thaw.");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Every damaged organ made whole again: hard on a frozen body.");
	}
	if (!canChange)
		ImGui::EndDisabled();
	if (!s_said.empty()) {
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330);
		ImGui::TextColored(s_saidColor, "%s", s_said.c_str());
		ImGui::PopTextWrapPos();
	}
}

void drawQueue(bool canChange) {
	ImGui::Spacing();
	KitHeading("Waiting for the thaw");
	const auto& q = Experiments::changes();
	if (q.empty())
		ImGui::TextDisabled("Nothing yet.");
	for (size_t i = 0; i < q.size(); i++) {
		const auto& c = q[i];
		ImGui::PushID((int)i);
		if (!canChange)
			ImGui::BeginDisabled();
		if (ImGui::SmallButton("x")) {
			Experiments::removeChange(i);
			ImGui::PopID();
			if (!canChange)
				ImGui::EndDisabled();
			break;
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Take it off the list");
		if (!canChange)
			ImGui::EndDisabled();
		ImGui::SameLine();
		std::string line = Experiments::changeName(c);
		if (c.kind == Experiments::ChangeKind::LIGHTNING && c.ticks != 0)
			line += ", " + spanWords(c.ticks);
		if (c.inherit)
			line += ", passed down";
		ImGui::Text("%s", line.c_str());
		ImGui::SameLine();
		ImGui::TextDisabled("(strain %d)", Experiments::changeStrain(c));
		ImGui::PopID();
	}
}

void drawInForce(Agent* who, bool canChange) {
	ImGui::Spacing();
	KitHeading("In force now");
	auto in = Lightning::inForce(who);
	if (in.empty())
		ImGui::TextDisabled("Nothing.");
	for (auto& f : in) {
		ImGui::PushID(f.key.c_str());
		bool undoing = false;
		for (auto& c : Experiments::changes())
			undoing |= c.kind == Experiments::ChangeKind::UNDO && c.key == f.key;
		if (!canChange || undoing)
			ImGui::BeginDisabled();
		if (ImGui::SmallButton("Undo"))
			add({Experiments::ChangeKind::UNDO, f.key, 0, false}, f.name + " will be taken away at the thaw.");
		if (!canChange || undoing)
			ImGui::EndDisabled();
		ImGui::SameLine();
		std::string left = f.ticksLeft == Lightning::LIFETIME ? "for life" : f.ticksLeft == Lightning::FOREVER ? "forever" : frozenWords((unsigned int)std::max(0L, f.ticksLeft)) + " left";
		ImGui::Text("%s, %s%s", f.name.c_str(), left.c_str(), f.inherit ? ", passed down" : "");
		ImGui::PopID();
	}
}

} // namespace

void DrawCryolabKit() {
	std::shared_ptr<Agent> who = Experiments::podCreature();
	auto* ca = dynamic_cast<CreatureAgent*>(who.get());
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!who || !c) {
		ImGui::TextDisabled("Nothing is frozen in the cryo cabinet.");
		return;
	}
	const bool dead = !c->isAlive();
	const bool frozen = Experiments::pod() == Experiments::Pod::FROZEN;
	bool raising = false;
	for (auto& ch : Experiments::changes())
		raising |= ch.kind == Experiments::ChangeKind::RAISE;

	// who is in it, and for how long
	ImGui::TextColored(ICE, "%s", KitCreatureName(who.get()).c_str());
	ImGui::SameLine();
	ImGui::TextDisabled("%s%s, frozen for %s", dead ? "the body of a " : "a ", KitSpeciesWord(who.get()), frozenWords(Experiments::frozenFor()).c_str());
	ImGui::SameLine();
	KitHelpSign("Cryolab");

	// the strain, and the thaw
	const int strain = Experiments::strain();
	char label[64];
	snprintf(label, sizeof label, "Strain %d", strain);
	KitBar(strain / (float)(Experiments::STRAIN_KNOCKOUT + 20), label, 240, true);
	if (ImGui::IsItemHovered() || ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()))
		ImGuiUtils::SetTooltip("Every change strains a frozen body. At %d or more it is knocked out when it thaws (a quick thaw adds %d).", Experiments::STRAIN_KNOCKOUT,
			Experiments::QUICK_THAW_STRAIN);
	ImGui::SameLine();
	if (!frozen)
		ImGui::BeginDisabled();
	if (ImGui::Button("Thaw slowly"))
		Experiments::thaw(false);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("Safe, but it takes longer.");
	ImGui::SameLine();
	if (ImGui::Button("Thaw quickly"))
		Experiments::thaw(true);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("Fast, but hard on the heart: a pain, perhaps a faint, and an ache for a while after. A sauna eases it.");
	if (!frozen)
		ImGui::EndDisabled();
	if (!frozen)
		ImGui::TextColored(ICE, "%s...", Experiments::podWords()[0] == 't' ? "Thawing" : "Opening");
	else if (strain >= Experiments::STRAIN_KNOCKOUT)
		ImGui::TextColored(BAD, "Strained: it will be knocked out when it thaws.");
	else if (strain + Experiments::QUICK_THAW_STRAIN >= Experiments::STRAIN_KNOCKOUT)
		ImGui::TextColored(ImVec4(0.95f, 0.8f, 0.4f, 1), "A quick thaw now would knock it out.");
	else
		ImGui::TextDisabled("Every change waits for the thaw.");
	if (dead && !raising)
		ImGui::TextColored(ICE, "A body: raise it from the dead first, then choose what else to change.");

	ImGui::Separator();
	if (ImGui::BeginTable("cryolab", 2, ImGuiTableFlags_SizingFixedFit)) {
		ImGui::TableNextColumn();
		drawList(dead && !raising);
		ImGui::TableNextColumn();
		ImGui::BeginGroup();
		drawChosen(dead && !raising, frozen);
		drawExtras(who.get(), dead, frozen);
		drawQueue(frozen);
		if (!dead)
			drawInForce(who.get(), frozen);
		ImGui::EndGroup();
		ImGui::EndTable();
	}
}

} // namespace Openc2eImgui
