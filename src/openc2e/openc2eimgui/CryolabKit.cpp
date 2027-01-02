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
#include "UiLanguage.h"
#include "C2KitsInternal.h"
#include "Engine.h"
#include "World.h"
#include "creatures/Assimilation.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Experiments.h"
#include "creatures/Lightning.h"
#include "creatures/Quirks.h"
#include "creatures/Recipes.h"
#include "creatures/RuleText.h"
#include "creatures/oldCreature.h"
#include "common/devenv.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <fmt/format.h>
#include <imgui.h>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Openc2eImgui {

namespace {

// The changes, grouped by what they do. The recipes (Recipes.h) come in
// groups of their own, named in recipes.txt, before Breeding. A catalogue
// key in no group is put under "More".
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

std::string s_chosen = "giant"; // the change shown on the right (a recipe: "recipe:KEY"; a quirk: "quirk:KEY")
char s_find[48] = ""; // the list's Find box
std::map<std::string, Recipes::Chosen> s_options; // each recipe's options as last chosen
bool s_scrollToChosen = false;
int s_span = 1; // (an hour)
bool s_inherit = false; // "Pass down to their young": off unless ticked
bool s_recessive = false; // passed down as a recessive gene, else dominant (owner, 2026-12-17)
std::string s_said; // the last answer (a zap's roll, a refusal), shown under the buttons
ImVec4 s_saidColor;

const ImVec4 GOOD(0.55f, 0.85f, 0.55f, 1), BAD(0.95f, 0.55f, 0.45f, 1), ICE(0.62f, 0.90f, 1.0f, 1);
// The right-hand pane is PANE_MIN wide, or as wide as the widest thing in it
// that cannot wrap if that is wider, and all its text wraps at that width
// (owner, 2026-12-11: "just make it shrink to fit horizontally, but
// prioritize word wrap wherever possible"; it was 560 px wide on every page).
// Fitted to the widest piece alone (about 276 px), the recipes' pages grew
// into long columns, Assimilation's window 755 px tall (owner, 2026-12-12:
// "find a height and width for the Cryolab window that is a happy medium
// between the before and after--as there are several of the options that
// now take up way too much space vertically"). Measured on all 20 pages,
// 420 px is the middle way: the window 674 px wide (560: 814, fitted: 530),
// Assimilation 650 px tall (535, 755), the other recipes 480-552 (437-473,
// 546-634); the pages that are not recipes are held at 430 by the list.
// The widest pieces that cannot wrap are the row of More changes' buttons,
// How long with "Pass down to their young" beside it, or the button under
// them, counted on every page, so moving through the list does not make the
// window jump; a recipe's own choices widen it only if one is wider still.
// Each choice has a row of its own: its label, then its box (owner,
// 2026-12-12: "the correct order is the text and then the dropdown"), the
// boxes lined up after the longest label of them all, each as wide as its
// longest choice so none is cut short. The list on the left is as tall as the
// pane was last frame, so neither leaves an empty space below it, and the
// pane takes in the width of the lines above them, so none is left beside
// it either (2026-12-11: "too much empty space").
const float PANE_MIN = 420.0f;
float s_pane = 300.0f; // the pane's width this frame
float s_paneLeft = 0.0f; // its left edge (screen x)
float s_paneHeight = 0.0f;

// where the pane's text wraps (as PushTextWrapPos takes it: from the window's left)
float wrapAt() {
	return s_paneLeft + s_pane - ImGui::GetWindowPos().x;
}

float buttonWidth(const char* label) {
	return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2;
}

// a choice's words as its box shows them: a capital first (owner,
// 2026-12-12); the words are kept lower-case for the lines that run on
// ("Calming presence (strong, seek them out)")
std::string capitalised(std::string s) {
	if (!s.empty())
		s[0] = (char)std::toupper((unsigned char)s[0]);
	return s;
}

// the choices' labels' column: as wide as the widest label of every
// recipe's choices and How long, the same on every page
float labelColumn() {
	float w = ImGui::CalcTextSize("How long").x;
	for (auto& r : Recipes::all())
		for (auto& o : r.options)
			w = std::max(w, ImGui::CalcTextSize(o.label.c_str()).x);
	return std::ceil(w + ImGui::GetStyle().ItemInnerSpacing.x * 2);
}

// a choice's box: as wide as its longest choice, arrow and all
float boxWidth(const std::vector<std::string>& words) {
	float w = 0;
	for (auto& s : words)
		w = std::max(w, ImGui::CalcTextSize(capitalised(s).c_str()).x);
	return std::ceil(w + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetFrameHeight());
}

float spanBoxWidth() {
	std::vector<std::string> words;
	for (auto& sp : SPANS)
		words.push_back(sp.name);
	return boxWidth(words);
}

float optionBoxWidth(const Recipes::Option& o) {
	std::vector<std::string> words;
	for (auto& c : o.choices)
		words.push_back(c.label);
	return boxWidth(words);
}

// a choice: its label, then its box, at the labels' column's edge; ID is the
// box's hidden ImGui id ("##...")
bool beginChoice(const char* label, const char* id, const std::string& now, float box) {
	const float x = ImGui::GetCursorScreenPos().x;
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::SameLine();
	ImGui::SetCursorScreenPos(ImVec2(x + labelColumn(), ImGui::GetCursorScreenPos().y));
	ImGui::SetNextItemWidth(box);
	return ImGui::BeginCombo(id, capitalised(now).c_str());
}

float checkWidth(const char* label) {
	return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label, nullptr, true).x;
}

std::string mendLabel(Agent* who) {
	int damaged = Experiments::damagedOrgans(who);
	return damaged ? fmt::format("Repair organs ({} damaged)", damaged) : std::string("Repair organs");
}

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

void drawList(bool dead, int genus) {
	ImGui::BeginChild("changes", ImVec2(230, std::max(330.0f, s_paneHeight)), ImGuiChildFlags_Borders);
	if (dead)
		ImGui::BeginDisabled();
	std::set<std::string> placed;
	// Find: only what has those letters in its name or what it says (since
	// the hundred quirks, 2026-12-30)
	ImGui::SetNextItemWidth(-1);
	ImGui::InputTextWithHint("##find", "Find", s_find, sizeof s_find);
	const std::string want = UiLanguage::forSearch(s_find);
	auto found = [&](const std::string& name, const std::string& says) {
		if (want.empty())
			return true;
		return (UiLanguage::searched(name) + "\n" + UiLanguage::searched(says)).find(want) != std::string::npos;
	};
	auto item = [&](const Lightning::EffectInfo& e) {
		placed.insert(e.key);
		bool waiting = false;
		for (auto& c : Experiments::changes())
			waiting |= c.kind == Experiments::ChangeKind::LIGHTNING && c.key == e.key;
		std::string label = fmt::format("{}{}##{}", e.name, waiting ? "  (waiting)" : "", e.key);
		if (ImGui::Selectable(label.c_str(), s_chosen == e.key))
			s_chosen = e.key;
		if (s_scrollToChosen && s_chosen == e.key) {
			ImGui::SetScrollHereY(0.3f);
			s_scrollToChosen = false;
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", e.description);
	};
	// a recipe: shown grayed "not yet" until it is built
	auto recipe = [&](const Recipes::Recipe& r) {
		std::string id = "recipe:" + r.key;
		bool waiting = false;
		for (auto& c : Experiments::changes())
			waiting |= c.kind == Experiments::ChangeKind::RECIPE && c.key == r.key;
		std::string label = fmt::format("{}{}##{}", r.name, r.later ? "  (not yet)" : waiting ? "  (waiting)" : "", id);
		if (r.later)
			ImGui::BeginDisabled();
		if (ImGui::Selectable(label.c_str(), s_chosen == id))
			s_chosen = id;
		if (r.later)
			ImGui::EndDisabled();
		if (s_scrollToChosen && s_chosen == id) {
			ImGui::SetScrollHereY(0.3f);
			s_scrollToChosen = false;
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("%s%s", r.summary.c_str(), r.later ? " Not ready yet." : "");
	};
	const bool openAll = !want.empty() || s_scrollToChosen; // (a search, or one sent for, is never folded away)
	auto recipeGroups = [&]() {
		std::vector<std::string> seen;
		for (auto& r : Recipes::all())
			if (std::find(seen.begin(), seen.end(), r.group) == seen.end())
				seen.push_back(r.group);
		for (auto& g : seen) {
			if (std::none_of(Recipes::all().begin(), Recipes::all().end(), [&](const Recipes::Recipe& r) { return r.group == g && found(r.name, r.summary); }))
				continue;
			if (!KitSection(g.empty() ? "Recipes" : g.c_str(), nullptr, openAll))
				continue;
			for (auto& r : Recipes::all())
				if (r.group == g && found(r.name, r.summary))
					recipe(r);
		}
	};
	bool recipesDrawn = false;
	for (auto& g : groups()) {
		if (std::string(g.name) == "Breeding" && !recipesDrawn) {
			recipeGroups();
			recipesDrawn = true;
		}
		bool headed = false, open = true;
		for (const char* k : g.keys)
			if (const Lightning::EffectInfo* e = Lightning::findEffect(k); e && e->kind != Lightning::Kind::RAISE) {
				placed.insert(k);
				if (!found(e->name, e->description))
					continue;
				if (!headed)
					open = KitSection(g.name, nullptr, openAll);
				headed = true;
				if (open)
					item(*e);
			}
	}
	if (!recipesDrawn)
		recipeGroups();
	bool more = false, moreOpen = true;
	for (auto& e : Lightning::catalogue())
		if (e.kind != Lightning::Kind::RAISE && !placed.count(e.key) && found(e.name, e.description)) {
			if (!more)
				moreOpen = KitSection("More", nullptr, openAll);
			more = true;
			if (moreOpen)
				item(e);
		}
	// the quirks (Quirks.h), folded away by how creatures otherwise come by them
	bool headed = false, quirksOpen = true;
	for (int o = 0; o < 4; o++) {
		std::vector<int> of;
		for (int q = 0; q < Quirks::QUIRKS; q++)
			if (Quirks::origin(q) == o && Quirks::fits(q, genus) && found(Quirks::name(q), Quirks::says(q)))
				of.push_back(q);
		if (of.empty())
			continue;
		std::sort(of.begin(), of.end(), [](int a, int b) { return std::string(Quirks::name(a)) < Quirks::name(b); });
		if (!headed)
			quirksOpen = KitSection("Quirks", nullptr, openAll);
		headed = true;
		if (!quirksOpen)
			break;
		const bool here = s_scrollToChosen && s_chosen.rfind("quirk:", 0) == 0 && std::any_of(of.begin(), of.end(), [](int q) { return s_chosen.substr(6) == Quirks::key(q); });
		const std::string fold = fmt::format("cryolab/quirks/{}", o);
		if (!want.empty() || here)
			ImGui::SetNextItemOpen(true);
		else
			KitFoldNext(fold, false);
		if (!KitFoldKeep(fold, false, ImGui::TreeNode(fmt::format("{} ({})##quirks{}", Quirks::originName((Quirks::Origin)o), of.size(), o).c_str())))
			continue;
		for (int q : of) {
			const std::string id = std::string("quirk:") + Quirks::key(q);
			bool waiting = false;
			for (auto& c : Experiments::changes())
				waiting |= c.kind == Experiments::ChangeKind::QUIRK && c.key == Quirks::key(q);
			if (ImGui::Selectable(fmt::format("{}{}##{}", Quirks::name(q), waiting ? "  (waiting)" : "", id).c_str(), s_chosen == id))
				s_chosen = id;
			if (s_scrollToChosen && s_chosen == id) {
				ImGui::SetScrollHereY(0.3f);
				s_scrollToChosen = false;
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", Quirks::says(q));
		}
		ImGui::TreePop();
	}
	if (dead)
		ImGui::EndDisabled();
	ImGui::EndChild();
}

void drawPassDown();

// How long, and "Pass down to their young" beside it (owner, 2026-12-12)
void drawHowLong() {
	if (beginChoice("How long", "##howlong", SPANS[s_span].name, spanBoxWidth())) {
		for (int i = 0; i < NUM_SPANS; i++)
			if (ImGui::Selectable(SPANS[i].name, i == s_span))
				s_span = i;
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("A lifetime ends when they die. Forever stays even if they are raised from the dead.");
	ImGui::SameLine();
	drawPassDown();
}

void drawPassDown() {
	ImGui::Checkbox("Pass down to their young", &s_inherit);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Written into their genes, so their young can inherit it, as dominant or recessive (chosen beside this).\nA creature has two copies of each gene, one from each parent. Babies bred, spliced, or laid alone;\none remade by the Metamorph keeps what they had.");
	// how it is inherited (Heredity.h; owner, 2026-12-17: the player chooses)
	if (s_inherit) {
		ImGui::SameLine();
		int which = s_recessive ? 1 : 0;
		ImGui::SetNextItemWidth(110);
		static const char* kinds[] = {"Dominant", "Recessive"};
		if (ImGui::BeginCombo("##passkind", kinds[which])) {
			for (int i = 0; i < 2; i++)
				if (ImGui::Selectable(kinds[i], i == which))
					s_recessive = i == 1;
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Dominant: they get one copy, and one copy shows it. About half their young show it;\nthose without it cannot pass it on.\n\nRecessive: they get two copies, and it shows only with two. Their young with an ordinary\nmate all carry it unseen (it does nothing to them), and it shows again when two carriers\nbreed: about one baby in four. It can skip generations.");
	}
}

// a recipe: what it does, its options, how long, and its rules
void drawRecipe(const Recipes::Recipe& r, Agent* who, bool dead, bool canChange) {
	KitHeading(r.name.c_str());
	ImGui::PushTextWrapPos(wrapAt());
	ImGui::TextUnformatted(r.about.c_str());
	// (and what it adds to the strain, as the list waiting shows it)
	ImGui::TextDisabled("A recipe: rules of its own. Strain %d.", r.strain);
	ImGui::PopTextWrapPos();
	if (r.later) {
		ImGui::TextColored(ICE, "Not ready yet.");
		return;
	}
	Recipes::Chosen& chosen = s_options[r.key];
	chosen = Recipes::complete(r, chosen);
	for (auto& o : r.options) {
		std::string now;
		for (auto& c : o.choices)
			if (c.key == chosen[o.key])
				now = c.label;
		std::string id = "##option-" + o.key;
		if (beginChoice(o.label.c_str(), id.c_str(), now, optionBoxWidth(o))) {
			for (auto& c : o.choices)
				if (ImGui::Selectable((capitalised(c.label) + "##" + c.key).c_str(), c.key == chosen[o.key]))
					chosen[o.key] = c.key;
			ImGui::EndCombo();
		}
	}
	drawHowLong();
	// its rules as they will be written into it (read-only here)
	KitFoldNext("cryolab/rules", false);
	if (KitFoldKeep("cryolab/rules", false, ImGui::TreeNode("Show the rules"))) {
		auto* ca = dynamic_cast<CreatureAgent*>(who);
		auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		std::string mon = oc ? world.history->findMoniker(oc->getGenome()) : std::string("{self}");
		std::string text = RuleText::bind(Experiments::recipeRules(r.key, Recipes::writeChosen(chosen), mon), mon, RuleText::kinWord(who ? who->genus : 1));
		ImGui::PushTextWrapPos(wrapAt());
		ImGui::TextDisabled("%s", text.c_str());
		ImGui::PopTextWrapPos();
		ImGui::TreePop();
	}
	if (!canChange || dead)
		ImGui::BeginDisabled();
	if (ImGui::Button("Add to the changes")) {
		Experiments::Change c;
		c.kind = Experiments::ChangeKind::RECIPE;
		c.key = r.key;
		c.options = Recipes::writeChosen(chosen);
		c.ticks = SPANS[s_span].ticks;
		c.inherit = s_inherit;
		c.recessive = s_inherit && s_recessive;
		add(c, fmt::format("{} will be written in at the thaw{}.", Experiments::recipeTitle(r.key, c.options), c.inherit ? c.recessive ? ", and passed down as a recessive gene" : ", and passed down as a dominant gene" : ""));
	}
	if (!canChange || dead)
		ImGui::EndDisabled();
}

// a quirk: what it is, how else they might have had it, and passed down or not
void drawQuirk(int q, Agent* who, const std::string& mon, bool dead, bool canChange) {
	KitHeading(Quirks::name(q));
	const auto shown = Quirks::shown(mon);
	const bool has = std::any_of(shown.begin(), shown.end(), [&](const Quirks::Shown& s) { return s.quirk == q; });
	Experiments::Change c;
	c.kind = Experiments::ChangeKind::QUIRK;
	c.key = Quirks::key(q);
	ImGui::PushTextWrapPos(wrapAt());
	ImGui::TextUnformatted(Quirks::says(q));
	ImGui::TextDisabled("A quirk, written into their genes for good. Strain %d.", Experiments::changeStrain(c));
	for (auto& s : shown) {
		if (s.quirk == q)
			ImGui::TextColored(ICE, "They have it already. (%s.)", s.from.c_str());
		else if (Quirks::opposites(s.quirk, q))
			ImGui::TextColored(ICE, "Its opposite, %s, will be hidden.", Quirks::name(s.quirk));
	}
	if (!has && (int)shown.size() >= Quirks::MOST_SHOWN)
		ImGui::TextColored(ICE, "They show %d already, the most one creature can: the faintest of those will be hidden.", Quirks::MOST_SHOWN);
	ImGui::PopTextWrapPos();
	drawPassDown();
	if (!canChange || dead)
		ImGui::BeginDisabled();
	if (ImGui::Button("Add to the changes")) {
		c.inherit = s_inherit;
		c.recessive = s_inherit && s_recessive;
		add(c, fmt::format("{} will be written in at the thaw{}.", Quirks::name(q), c.inherit ? c.recessive ? ", and passed down as a recessive gene" : ", and passed down as a dominant gene" : ""));
	}
	if (!canChange || dead)
		ImGui::EndDisabled();
}

std::string monikerIn(Agent* who) {
	auto* a = dynamic_cast<CreatureAgent*>(who);
	auto* c = a ? dynamic_cast<oldCreature*>(a->getCreature()) : nullptr;
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

void drawChosen(Agent* who, bool dead, bool canChange) {
	if (s_chosen.rfind("quirk:", 0) == 0) {
		if (const int q = Quirks::fromKey(s_chosen.substr(6)); q >= 0 && who)
			drawQuirk(q, who, monikerIn(who), dead, canChange);
		return;
	}
	if (s_chosen.rfind("recipe:", 0) == 0) {
		if (const Recipes::Recipe* r = Recipes::find(s_chosen.substr(7)))
			drawRecipe(*r, who, dead, canChange);
		return;
	}
	const Lightning::EffectInfo* e = Lightning::findEffect(s_chosen);
	if (!e)
		return;
	KitHeading(e->name);
	ImGui::PushTextWrapPos(wrapAt());
	ImGui::TextUnformatted(e->description);
	{
		Experiments::Change c;
		c.key = e->key;
		ImGui::TextDisabled("%s. Strain %d.", kindWord(e->kind), Experiments::changeStrain(c));
	}
	ImGui::PopTextWrapPos();
	const bool lasts = e->kind != Lightning::Kind::INSTANT;
	if (lasts)
		drawHowLong();
	if (!canChange || dead)
		ImGui::BeginDisabled();
	if (ImGui::Button("Add to the changes")) {
		Experiments::Change c;
		c.kind = Experiments::ChangeKind::LIGHTNING;
		c.key = e->key;
		c.ticks = lasts ? SPANS[s_span].ticks : 0;
		c.inherit = lasts && s_inherit;
		c.recessive = c.inherit && s_recessive;
		add(c, fmt::format("{} will be made at the thaw{}.", e->name, c.inherit ? c.recessive ? ", and passed down as a recessive gene" : ", and passed down as a dominant gene" : ""));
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
			add({Experiments::ChangeKind::RAISE, "", 0, false, ""}, "They will be raised as Frankenstein's creature when they are let out.");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Raised once they are out of the cabinet: alive again, a new creature who does not die of old age, until they meet their match.");
	} else {
		if (ImGui::Button("Random zap")) {
			Experiments::Change c{Experiments::ChangeKind::ZAP, Lightning::rollBolt(who), 0, false, ""};
			const Lightning::EffectInfo* z = c.key.empty() ? nullptr : Lightning::findEffect(c.key);
			add(c, z ? fmt::format("The zap came up: {}. {}", z->name, z->description) : std::string("The zap came up: only the jolt."));
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Lightning's own odds, rolled now: now and then a gift, sometimes something strange, most often only the jolt.");
		ImGui::SameLine();
		std::string mend = mendLabel(who);
		if (ImGui::Button(mend.c_str()))
			add({Experiments::ChangeKind::REPAIR, "", 0, false, ""}, "Their organs will be mended at the thaw.");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Every damaged organ made whole again: hard on a frozen body.");
	}
	if (!canChange)
		ImGui::EndDisabled();
	if (!s_said.empty()) {
		ImGui::PushTextWrapPos(wrapAt());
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
		if ((c.kind == Experiments::ChangeKind::LIGHTNING || c.kind == Experiments::ChangeKind::RECIPE) && c.ticks != 0) {
			std::string span = spanWords(c.ticks);
			if (!span.empty())
				span[0] = (char)std::tolower((unsigned char)span[0]); // (mid-line: "an hour")
			line += ", " + span;
		}
		if (c.inherit)
			line += c.recessive ? ", passed down (recessive)" : ", passed down (dominant)";
		// (a line too long for the pane wraps, its strain beneath it)
		std::string strain = fmt::format("(strain {})", Experiments::changeStrain(c));
		const float x = ImGui::GetCursorPosX();
		if (x + ImGui::CalcTextSize((line + " " + strain).c_str()).x <= wrapAt()) {
			ImGui::TextUnformatted(line.c_str());
			ImGui::SameLine();
			ImGui::TextDisabled("%s", strain.c_str());
		} else {
			ImGui::PushTextWrapPos(wrapAt());
			ImGui::TextUnformatted(line.c_str());
			ImGui::PopTextWrapPos();
			ImGui::SetCursorPosX(x);
			ImGui::TextDisabled("%s", strain.c_str());
		}
		ImGui::PopID();
	}
}

void drawInForce(Agent* who, bool canChange) {
	ImGui::Spacing();
	KitHeading("In force now");
	auto in = Lightning::inForce(who);
	auto recipes = Experiments::recipesOf(who);
	auto* wa = dynamic_cast<CreatureAgent*>(who);
	auto* wc = wa ? dynamic_cast<oldCreature*>(wa->getCreature()) : nullptr;
	const std::string mon = wc ? world.history->findMoniker(wc->getGenome()) : std::string();
	const bool turning = Assimilation::infoOf(mon);
	auto carried = Experiments::carriedBy(mon);
	const auto quirks = Quirks::on() ? Quirks::shown(mon) : std::vector<Quirks::Shown>();
	if (in.empty() && recipes.empty() && !turning && quirks.empty())
		ImGui::TextDisabled("Nothing.");
	// being turned by another's Assimilation (Assimilation.h): the undo cures it
	if (turning) {
		ImGui::PushID("assimilation");
		bool curing = false;
		for (auto& c : Experiments::changes())
			curing |= c.kind == Experiments::ChangeKind::CURE;
		if (!canChange || curing)
			ImGui::BeginDisabled();
		if (ImGui::SmallButton("Undo"))
			add({Experiments::ChangeKind::CURE, "assimilation", 0, false, ""}, "They will be cured of their assimilation at the thaw: their own looks and genes back, their mind their own.");
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Cure them: their own looks and genes come back (their young from then on are their own breed), their mind is their own again, and they cannot catch that germ again.");
		if (!canChange || curing)
			ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::PushTextWrapPos(wrapAt());
		ImGui::TextUnformatted(Assimilation::describe(mon).c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopID();
	}
	// (as the Health Kit words it: minutes under an hour and a half, then hours)
	auto leftWords = [](long ticks) {
		if (ticks == Lightning::LIFETIME)
			return std::string("for life");
		if (ticks == Lightning::FOREVER)
			return std::string("forever");
		long minutes = std::max(0L, ticks) / 600;
		return minutes < 1 ? std::string("under a minute left")
			   : minutes < 90 ? fmt::format("{} minute{} left", minutes, minutes == 1 ? "" : "s")
							  : fmt::format("{} hours left", (minutes + 30) / 60);
	};
	for (auto& r : recipes) {
		ImGui::PushID(("recipe:" + r.key).c_str());
		bool undoing = false;
		for (auto& c : Experiments::changes())
			undoing |= c.kind == Experiments::ChangeKind::UNDO_RECIPE && c.key == r.key;
		if (!canChange || undoing)
			ImGui::BeginDisabled();
		if (ImGui::SmallButton("Undo"))
			add({Experiments::ChangeKind::UNDO_RECIPE, r.key, 0, false, ""}, r.name + " will be taken away at the thaw.");
		if (!canChange || undoing)
			ImGui::EndDisabled();
		ImGui::SameLine();
		// (Assimilation: how many it is turning, and has turned)
		std::string turned;
		int nTurning = 0, nTurned = 0;
		Assimilation::countOf(mon, &nTurning, &nTurned);
		if (r.key == "assimilation" && (nTurning || nTurned))
			turned = fmt::format("; {} turning, {} turned", nTurning, nTurned);
		ImGui::PushTextWrapPos(wrapAt());
		ImGui::Text("%s, %s%s%s", Experiments::recipeTitle(r.key, r.options).c_str(), leftWords(r.ticksLeft).c_str(), r.inherit ? ", passed down" : "", turned.c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopID();
	}
	for (auto& f : in) {
		ImGui::PushID(f.key.c_str());
		bool undoing = false;
		for (auto& c : Experiments::changes())
			undoing |= c.kind == Experiments::ChangeKind::UNDO && c.key == f.key;
		if (!canChange || undoing)
			ImGui::BeginDisabled();
		if (ImGui::SmallButton("Undo"))
			add({Experiments::ChangeKind::UNDO, f.key, 0, false, ""}, f.name + " will be taken away at the thaw.");
		if (!canChange || undoing)
			ImGui::EndDisabled();
		ImGui::SameLine();
		std::string left = leftWords(f.ticksLeft);
		ImGui::PushTextWrapPos(wrapAt());
		ImGui::Text("%s, %s%s", f.name.c_str(), left.c_str(), f.inherit ? ", passed down" : "");
		ImGui::PopTextWrapPos();
		ImGui::PopID();
	}
	// their quirks, born with, learned, or given
	for (auto& s : quirks) {
		ImGui::PushID(Quirks::key(s.quirk));
		bool undoing = false;
		for (auto& c : Experiments::changes())
			undoing |= c.kind == Experiments::ChangeKind::UNDO_QUIRK && c.key == Quirks::key(s.quirk);
		if (!canChange || undoing)
			ImGui::BeginDisabled();
		if (ImGui::SmallButton("Remove"))
			add({Experiments::ChangeKind::UNDO_QUIRK, Quirks::key(s.quirk), 0, false, ""}, std::string(Quirks::name(s.quirk)) + " will be taken out of their genes at the thaw.");
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Taken out of their genes, so they no longer pass it on either. Life could teach a learned one again.");
		if (!canChange || undoing)
			ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::PushTextWrapPos(wrapAt());
		ImGui::Text("Quirk: %s. %s.", Quirks::name(s.quirk), s.from.c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopID();
	}
	if (const auto unseen = Quirks::on() ? Quirks::unseen(mon) : std::vector<Quirks::Shown>(); !unseen.empty()) {
		std::string list;
		for (auto& s : unseen)
			list += (list.empty() ? "" : ", ") + std::string(Quirks::name(s.quirk));
		ImGui::PushTextWrapPos(wrapAt());
		ImGui::TextDisabled("Quirks they have unseen: %s.", list.c_str());
		ImGui::PopTextWrapPos();
	}
	// carried unseen (one copy of a recessive gene, Heredity.h): it does nothing
	// to them, so no undo; their young may have it
	if (!carried.empty()) {
		ImGui::Spacing();
		ImGui::PushTextWrapPos(wrapAt());
		std::string list;
		for (auto& c : carried)
			list += (list.empty() ? "" : ", ") + c.name + " (" + leftWords(c.ticksLeft) + ")";
		ImGui::TextDisabled("Carries recessive traits: %s. They do nothing to them, but their young may have them.", list.c_str());
		ImGui::PopTextWrapPos();
	}
}

// the pane's width for the page shown: its widest piece that cannot wrap
float fitPane(Agent* who, bool dead) {
	const ImGuiStyle& st = ImGui::GetStyle();
	// More changes' row
	float w = dead ? buttonWidth("Raise from the dead") : buttonWidth("Random zap") + st.ItemSpacing.x + buttonWidth(mendLabel(who).c_str());
	// how long, "Pass down to their young" and the button under them (counted
	// on every page, shown or not: the window keeps its width through the list)
	w = std::max({w, labelColumn() + spanBoxWidth() + st.ItemSpacing.x + checkWidth("Pass down to their young"), buttonWidth("Add to the changes")});
	// the page's heading, and a recipe's own choices and its rules' fold
	if (s_chosen.rfind("recipe:", 0) == 0) {
		if (const Recipes::Recipe* r = Recipes::find(s_chosen.substr(7))) {
			w = std::max(w, ImGui::CalcTextSize(r->name.c_str()).x);
			for (auto& o : r->options)
				w = std::max(w, labelColumn() + optionBoxWidth(o));
			w = std::max(w, ImGui::GetTreeNodeToLabelSpacing() + ImGui::CalcTextSize("Show the rules").x);
		}
	} else if (s_chosen.rfind("quirk:", 0) == 0) {
		w = std::max(w, ImGui::CalcTextSize(Quirks::name(Quirks::fromKey(s_chosen.substr(6)))).x);
	} else if (const Lightning::EffectInfo* e = Lightning::findEffect(s_chosen)) {
		w = std::max(w, ImGui::CalcTextSize(e->name).x);
	}
	return std::ceil(w);
}

} // namespace

void DrawCryolabKit() {
	// developer aid: OPENC2E_TEST_CRYOLAB=KEY (or recipe:KEY[:OPTION=CHOICE,...]) shown
	// on the right at first, scrolled to in the list
	static bool tested = false;
	if (const char* t = devenv("OPENC2E_TEST_CRYOLAB"); t && !tested) {
		tested = true;
		std::string k = t;
		if (k.rfind("recipe:", 0) == 0) {
			size_t colon = k.find(':', 7);
			if (colon != std::string::npos) {
				s_options[k.substr(7, colon - 7)] = Recipes::readChosen(k.substr(colon + 1));
				k = k.substr(0, colon);
			}
		}
		s_chosen = k;
		s_scrollToChosen = true;
	}
	// (and the director's "kit cryolab KEY", or "kit cryolab recipe:KEY")
	if (std::string page = TakeKitPage("cryolab"); !page.empty()) {
		s_chosen = page;
		s_scrollToChosen = true;
	}
	std::shared_ptr<Agent> who = Experiments::podCreature();
	auto* ca = dynamic_cast<CreatureAgent*>(who.get());
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!who || !c) {
		ImGui::TextDisabled("Nothing is frozen in the cryo cabinet.");
		return;
	}
	// a creature newly in the cabinet (or a world loaded): the window starts
	// afresh. The last answer was about the one before (owner, 2026-12-11:
	// "Giant will be made at the thaw, and passed down" stayed under the
	// buttons for the next creature, as if planned for it), and "Pass down
	// to their young" and how long go back to off and an hour.
	static unsigned int stay = 0;
	if (stay != Experiments::stayNumber()) {
		stay = Experiments::stayNumber();
		s_said.clear();
		s_inherit = false;
		s_recessive = false;
		s_span = 1;
	}
	const bool dead = !c->isAlive();
	const bool frozen = Experiments::pod() == Experiments::Pod::FROZEN;
	bool raising = false;
	for (auto& ch : Experiments::changes())
		raising |= ch.kind == Experiments::ChangeKind::RAISE;

	// the lines above the list and the pane: where the longest ends (screen x)
	float aboveRight = 0;
	auto above = [&] { aboveRight = std::max(aboveRight, ImGui::GetItemRectMax().x); };

	// who is in it, and for how long
	ImGui::TextColored(ICE, "%s", KitCreatureName(who.get()).c_str());
	ImGui::SameLine();
	ImGui::TextDisabled("%s%s, frozen for %s", dead ? "the body of a " : "a ", KitSpeciesWord(who.get()), frozenWords(Experiments::frozenFor()).c_str());
	ImGui::SameLine();
	KitHelpSign("Cryolab");
	above();

	// the strain, and the thaw
	const int strain = Experiments::strain();
	char label[64];
	snprintf(label, sizeof label, "Strain %d", strain);
	KitBar(strain / (float)(Experiments::STRAIN_KNOCKOUT + 20), label, 240, true);
	if (ImGui::IsItemHovered() || ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()))
		ImGuiUtils::SetTooltip("Every change strains a frozen body. At %d or more they are knocked out when they thaw (a quick thaw adds %d).", Experiments::STRAIN_KNOCKOUT,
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
	above();
	if (!frozen)
		ImGui::EndDisabled();
	if (!frozen)
		ImGui::TextColored(ICE, "%s...", Experiments::podWords()[0] == 't' ? "Thawing" : "Opening");
	else if (strain >= Experiments::STRAIN_KNOCKOUT)
		ImGui::TextColored(BAD, "Strained: they will be knocked out when they thaw.");
	else if (strain + Experiments::QUICK_THAW_STRAIN >= Experiments::STRAIN_KNOCKOUT)
		ImGui::TextColored(ImVec4(0.95f, 0.8f, 0.4f, 1), "A quick thaw now would knock them out.");
	else
		ImGui::TextDisabled("Every change waits for the thaw.");
	above();
	if (dead && !raising) {
		ImGui::TextColored(ICE, "A body: raise it from the dead first, then choose what else to change.");
		above();
	}

	ImGui::Separator();
	if (ImGui::BeginTable("cryolab", 2, ImGuiTableFlags_SizingFixedFit)) {
		ImGui::TableNextColumn();
		drawList(dead && !raising, who->genus);
		ImGui::TableNextColumn();
		s_paneLeft = ImGui::GetCursorScreenPos().x;
		s_pane = std::max({PANE_MIN, fitPane(who.get(), dead), std::ceil(aboveRight - s_paneLeft)});
		ImGui::BeginGroup();
		ImGui::Dummy(ImVec2(s_pane, 0)); // (the pane's width, whatever it holds)
		drawChosen(who.get(), dead && !raising, frozen);
		drawExtras(who.get(), dead, frozen);
		drawQueue(frozen);
		if (!dead)
			drawInForce(who.get(), frozen);
		ImGui::EndGroup();
		s_paneHeight = ImGui::GetItemRectSize().y;
		ImGui::EndTable();
	}
}

} // namespace Openc2eImgui
