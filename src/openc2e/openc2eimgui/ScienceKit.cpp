// The Science Kit (Creatures 2): Physical, dDNA, Biochemistry and Syringe
// pages. C2's own art from the player's Applet Data; our layout. In C2 the
// dDNA page and the syringe's advanced mode needed a power-up; here they are
// always available (owner, 2026-11-09).

#include "ImGuiUtils.h"
#include "creatures/Achievements.h"
#include "C2KitsInternal.h"
#include "Cues.h"
#include "common/devenv.h"
#include "creatures/BrainOrgan.h"
#include "creatures/BreedSlots.h"
#include "creatures/CreatureSpeech.h"
#include "PathResolver.h"
#include "UiLanguage.h"
#include "common/backend/Backend.h"
#include "World.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"
#include "fileformats/verticalbarFile.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <fmt/format.h>
#include <imgui.h>
#include <map>
#include <set>

using namespace ImGuiUtils;

namespace Openc2eImgui {

static std::string chemName(int i) {
	const auto& n = KitChemicalNames();
	return (i >= 0 && i < (int)n.size()) ? n[i] : fmt::format("<{}>", i);
}

// a word on the chemicals a player may wonder about, under the pointer in
// the lists (Caitlin, playtesting, 2026-12-13: "what is Reward Echo?"; owner:
// "sounds good"). Help: Chemicals.
static const char* chemNote(int i) {
	switch (i) {
	case 54:
	case 57:
	case 58:
		return "Made from Reward and Punishment, for the brain Creatures 2 came with.\nZeetures's mind learns from Reward and Punishment themselves, so it\ndoes not use this one. Help: Chemicals.";
	case 55:
	case 56:
	case 59:
		return "Made and read by parts of Creatures 2's own brain as they grow\nconnections. Zeetures's mind does not use it. Help: Chemicals.";
	case 132:
		return "A breed pack's (the Canny Norns'): another connection-growing signal\nfor Creatures 2's brain. Creatures 2's own creatures never make it.\nHelp: Chemicals, The unnamed chemicals.";
	case 197:
		return "A breed pack's (the Kai Norns'): tells the brain broodiness has eased.\nHelp: Chemicals, The unnamed chemicals.";
	default:
		if (i >= 200 && i <= 216)
			return "A drive's echo, a breed pack's (the Canny Norns', and the Kai and\nGoat Norns made from them): when that drive is eased, besides Reward,\nits echo tells the brain which one. Creatures 2's own creatures never\nmake it. Help: Chemicals, The unnamed chemicals.";
		return nullptr;
	}
}

static std::string lowerCase(std::string s) {
	for (auto& ch : s)
		ch = (char)std::tolower((unsigned char)ch);
	return s;
}

// A group's chemicals, in the group's own order (each drive with its Increase
// and Decrease) or by name (owner, 2026-12-01, from a player's stream: "not
// organized alphabetically"). The choice is shared by the Biochemistry and
// Syringe pages and kept with the world's settings ("chemical-sort name").
static bool& sortChemicalsByName() {
	// (OPENC2E_TEST_CHEM_SORT: by name, for snapshots)
	static bool byName = readPlayerSetting("chemical-sort") == "name" || devenv("OPENC2E_TEST_CHEM_SORT");
	return byName;
}

static void sortByNameCheckbox(const char* id) {
	bool& byName = sortChemicalsByName();
	ImGui::PushID(id);
	if (ImGui::Checkbox("A-Z", &byName))
		writePlayerSetting("chemical-sort", byName ? "name" : "group");
	ImGui::PopID();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Ticked: the list in alphabetical order. Unticked: by kind, each drive with its Increase and Decrease.");
}

// developer aid: OPENC2E_TEST_CHEM_GROUP=Drives opens that group on the
// Biochemistry and Syringe pages (the Syringe on One chemical), for snapshots
static void testChemGroup(int& group, int* mode = nullptr) {
	const char* want = devenv("OPENC2E_TEST_CHEM_GROUP");
	if (!want)
		return;
	static int framesB = 0, framesS = 0;
	int& frames = mode ? framesS : framesB;
	if (frames++ > 2)
		return;
	const auto& groups = KitChemicalGroups();
	for (size_t g = 0; g < groups.size(); g++)
		if (groups[g].first == want)
			group = (int)g;
	if (mode)
		*mode = 1;
}

static std::vector<int> groupChemicals(const std::vector<int>& members) {
	std::vector<int> out = members;
	if (sortChemicalsByName()) {
		// (unnamed chemicals, shown as <N>, after the named ones, by number)
		std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
			std::string na = chemName(a), nb = chemName(b);
			bool ua = !na.empty() && na[0] == '<', ub = !nb.empty() && nb[0] == '<';
			if (ua != ub)
				return ub;
			if (ua)
				return a < b;
			return lowerCase(na) < lowerCase(nb);
		});
	}
	return out;
}

// ---- Physical ------------------------------------------------------------------

static void PhysicalPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	auto& organs = c->getOrgans();
	const bool brainOrgan = !BrainOrgan::off();
	ImGui::Text("%d organs. Hover a row for more.", (int)organs.size() + (brainOrgan ? 1 : 0));
	ImGui::SameLine();
	ImGui::TextDisabled("(names from the species' gene notes)");
	if (ImGui::BeginTable("organs", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit, ImVec2(460 + UiLanguage::room(35, {"Clock"}, 0) + UiLanguage::room(42, {"Energy"}, 0) + UiLanguage::room(63, {"Reactions"}, 0) + UiLanguage::room(60, {"Rec / Emit"}, 10), 300))) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Organ", ImGuiTableColumnFlags_WidthFixed, 250);
		ImGui::TableSetupColumn("Health", ImGuiTableColumnFlags_WidthFixed, 130);
		ImGui::TableSetupColumn("Clock");
		ImGui::TableSetupColumn("Energy");
		ImGui::TableSetupColumn("Reactions");
		ImGui::TableSetupColumn("Rec / Emit");
		ImGui::TableHeadersRow();
		for (size_t i = 0; i < organs.size(); i++) {
			auto& o = organs[i];
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			bool brain = o->getGene() && o->getGene()->isBrain();
			const KitGeneNote* note = KitNoteFor(o->getGene());
			if (note && !note->caption.empty())
				ImGui::TextWrapped("%s", note->caption.c_str()); // long names take a second line
			else
				ImGui::Text("%s %d", brain ? "Brain organ" : "Organ", (int)i + 1);
			bool hov = ImGui::IsItemHovered();
			ImGui::TableNextColumn();
			float start = o->getInitialLifeforce();
			float st = start > 0 ? std::clamp(o->getShortTermLifeforce() / start, 0.0f, 1.0f) : 0;
			float lt = start > 0 ? std::clamp(o->getLongTermLifeforce() / start, 0.0f, 1.0f) : 0;
			ImVec4 col = st > 0.75f ? ImVec4(0.3f, 0.8f, 0.3f, 1) : st > 0.4f ? ImVec4(0.9f, 0.7f, 0.2f, 1) : ImVec4(0.9f, 0.3f, 0.2f, 1);
			Cues::levelBar(st, ImVec2(124, 0), fmt::format("{:.0f}%", st * 100).c_str(), st > 0.75f ? Cues::Good : st > 0.4f ? Cues::Warn : Cues::Bad, col);
			hov |= ImGui::IsItemHovered();
			ImGui::TableNextColumn();
			ImGui::Text("%d", o->getClockRate());
			ImGui::TableNextColumn();
			ImGui::Text("%d", o->getEnergyCost());
			ImGui::TableNextColumn();
			ImGui::Text("%d", (int)o->getReactionCount());
			ImGui::TableNextColumn();
			ImGui::Text("%d / %d", (int)o->getReceptorCount(), (int)o->getEmitterCount());
			if (hov || ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%sLife force now %.0f%%, long-term %.0f%%\nRepair rate %d, damage rate %d, injury to apply %d\nATP damage coefficient %d",
					(note && !note->comment.empty()) ? (note->comment + "\n\n").c_str() : "",
					st * 100, lt * 100, o->getRepairRate(), o->getDamageRate(), o->getInjuryToApply(), o->getATPDamageCoefficient());
		}
		// the brain organ (BrainOrgan.h): its health column shows how clear
		// the brain is
		if (brainOrgan) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::Text("Brain organ");
			bool hov = ImGui::IsItemHovered();
			ImGui::TableNextColumn();
			float clear = 1.0f - BrainOrgan::daze(c);
			ImVec4 col = clear > 0.75f ? ImVec4(0.3f, 0.8f, 0.3f, 1) : clear > 0.4f ? ImVec4(0.9f, 0.7f, 0.2f, 1) : ImVec4(0.9f, 0.3f, 0.2f, 1);
			Cues::levelBar(clear, ImVec2(124, 0), clear > 0.995f ? "clear" : fmt::format("dazed {:.0f}%", (1.0f - clear) * 100).c_str(),
				clear > 0.75f ? Cues::Good : clear > 0.4f ? Cues::Warn : Cues::Bad, col);
			hov |= ImGui::IsItemHovered();
			ImGui::TableNextColumn();
			ImGui::Text("%d", BrainOrgan::clockRate);
			ImGui::TableNextColumn();
			ImGui::Text("%d", BrainOrgan::energyCost);
			ImGui::TableNextColumn();
			ImGui::TextDisabled("-");
			ImGui::TableNextColumn();
			ImGui::TextDisabled("-");
			if (hov || ImGui::IsItemHovered()) {
				std::string life;
				if (!BrainOrgan::lifeOff() && c->brainLife.set) {
					const auto& L = c->brainLife;
					life = fmt::format("\n\nGrowth {:.0f} (more to keep in sleep: {:.1f})   Reserve {:.0f}   Damage {:.0f}\n"
									   "Resilience {:.0f}   Stress {:.0f}%   Exercise {:.0f}%\n"
									   "Learns at {:.0f}% of a newborn's rate for their age; signs of age {:.0f}%",
						L.growth, L.pending, L.reserve, L.damage, L.resilience, L.stress * 100, std::min(100.0f, L.trophin / 25.0f),
						BrainOrgan::learning(c) * 100, BrainOrgan::symptoms(c) * 100);
				}
				ImGuiUtils::SetTooltip("The brain. It runs half as often as the other organs, and costs a quarter less asleep.\n"
								  "It is paid last, and only while ATP is 60 or more, so it never empties the store.\n"
								  "Short of energy or glucose, a creature grows dazed: they learn more slowly, choose\n"
								  "less surely, and walk slowly. The young are hit hardest. Once fed, it clears in minutes.%s",
					life.c_str());
			}
		}
		ImGui::EndTable();
	}
}

// ---- dDNA ------------------------------------------------------------------------

std::string KitGeneSummary(gene* g) {
	if (auto* r = dynamic_cast<bioReactionGene*>(g)) {
		std::string s;
		auto side = [&](int a, int b) {
			std::string t;
			for (int k = a; k < b; k++) {
				if (r->reactant[k] == 0 || r->quantity[k] == 0)
					continue;
				if (!t.empty())
					t += " + ";
				t += fmt::format("{} {}", (int)r->quantity[k], chemName(r->reactant[k]));
			}
			return t.empty() ? std::string("nothing") : t;
		};
		return fmt::format("{} -> {}  (rate {})", side(0, 2), side(2, 4), (int)r->rate);
	}
	if (auto* r = dynamic_cast<bioReceptorGene*>(g))
		return fmt::format("{} at organ {} tissue {} locus {}  (threshold {}, gain {})", chemName(r->chemical), (int)r->organ, (int)r->tissue, (int)r->locus, (int)r->threshold, (int)r->gain);
	if (auto* e = dynamic_cast<bioEmitterGene*>(g))
		return fmt::format("{} from organ {} tissue {} locus {}  (threshold {}, rate {}, gain {})", chemName(e->chemical), (int)e->organ, (int)e->tissue, (int)e->locus, (int)e->threshold, (int)e->rate, (int)e->gain);
	if (auto* ic = dynamic_cast<bioInitialConcentrationGene*>(g))
		return fmt::format("{} {}", (int)ic->quantity, chemName(ic->chemical));
	if (auto* a = dynamic_cast<creatureAppearanceGene*>(g)) {
		// (whose part it is in a word, not its number: owner, 2027-01-01, for
		// late, who met an ettin with a norn's legs)
		static const char* const kinds[] = {"norn", "grendel", "ettin", "geat"};
		return fmt::format("body part {} breed {}  ({})", (int)a->part, breedSlotName(geneBreedSlot(a->species, a->variant)), kinds[geneBreedSpecies(a->species)]);
	}
	if (auto* s = dynamic_cast<creatureStimulusGene*>(g))
		return fmt::format("stimulus {}  (significance {}, intensity {})", (int)s->stim, (int)s->significance, (int)s->intensity);
	if (auto* in = dynamic_cast<creatureInstinctGene*>(g))
		return fmt::format("action {}, drive {}, level {}", (int)in->action, (int)in->drive, (int)in->level);
	if (auto* o = dynamic_cast<organGene*>(g))
		return fmt::format("clock rate {}, life force {}, damage rate {}", (int)o->clockrate, (int)o->lifeforce, (int)o->damagerate);
	return {};
}

static void DnaPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	auto genome = c->getGenome();
	if (!genome) {
		ImGui::TextDisabled("No genome.");
		return;
	}
	// grouped by type, then kind, in genome order
	std::map<std::string, std::map<std::string, std::vector<std::pair<int, gene*>>>> groups;
	for (size_t i = 0; i < genome->genes.size(); i++) {
		gene* g = genome->genes[i].get();
		groups[g->typeName()][g->name()].push_back({(int)i, g});
	}
	ImGui::Text("%d genes.", (int)genome->genes.size());
	ImGui::BeginChild("genes", ImVec2(520, 320), ImGuiChildFlags_Borders);
	for (auto& [type, kinds] : groups) {
		int n = 0;
		for (auto& k : kinds)
			n += (int)k.second.size();
		// a creature with its own mind (--mind) never reads its brain lobe
		// genes: they are kept and passed on, but do nothing
		bool inert = type == "Brain" && c->getMind();
		KitFoldNext("science/genes/" + type, false);
		bool open = KitFoldKeep("science/genes/" + type, false, ImGui::TreeNode(type.c_str(), "%s (%d)%s", type.c_str(), n, inert ? ": inert" : ""));
		if (inert && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Inert: this creature's mind does not use their brain genes.\nThey are still passed on to the creature's young, and would matter to a creature\nrunning the original brain.");
		if (!open)
			continue;
		if (inert)
			ImGui::TextDisabled("Inert: this creature's mind does not use these genes.");
		for (auto& [kind, list] : kinds) {
			const std::string fold = "science/genes/" + type + "/" + kind;
			KitFoldNext(fold, false);
			if (!KitFoldKeep(fold, false, ImGui::TreeNode(kind.c_str(), "%s (%d)", kind.c_str(), (int)list.size())))
				continue;
			for (auto& [idx, g] : list) {
				std::string flags;
				if (g->header.flags.maleonly)
					flags += " male-only";
				if (g->header.flags.femaleonly)
					flags += " female-only";
				if (!g->header.flags._mutable)
					flags += " fixed";
				if (g->header.flags.notexpressed)
					flags += " silent";
				const KitGeneNote* note = KitNoteFor(g);
				std::string summary = KitGeneSummary(g);
				if (note && !note->caption.empty())
					ImGui::BulletText("#%d  %s%s%s", idx, note->caption.c_str(), summary.empty() ? "" : ":  ", summary.c_str());
				else
					ImGui::BulletText("#%d  %s", idx, summary.c_str());
				if (ImGui::IsItemHovered()) {
					ImGui::BeginTooltip();
					ImGui::Text("Gene %d: %s %s", idx, type.c_str(), kind.c_str());
					ImGui::Text("Switches on: %s", fmt::format("{}", g->header.switchontime).c_str());
					ImGui::Text("Generation %d, mutation weight %d%s", (int)g->header.generation, (int)g->header.mutweighting, flags.c_str());
					if (note && !note->comment.empty()) {
						ImGui::Separator();
						ImGui::PushTextWrapPos(380);
						ImGui::TextUnformatted(note->comment.c_str());
						ImGui::PopTextWrapPos();
					}
					ImGui::EndTooltip();
				}
			}
			ImGui::TreePop();
		}
		ImGui::TreePop();
	}
	ImGui::EndChild();
}

// ---- Biochemistry ------------------------------------------------------------

static constexpr int HISTORY = 240; // samples, one every 5 world ticks (2 minutes)
static constexpr int MAX_SHOWN = 6;
static const ImU32 s_lineColors[MAX_SHOWN] = {
	IM_COL32(255, 90, 90, 255), IM_COL32(90, 220, 90, 255), IM_COL32(110, 160, 255, 255),
	IM_COL32(255, 220, 70, 255), IM_COL32(230, 110, 255, 255), IM_COL32(90, 230, 230, 255)};

struct ChemHistory {
	Agent* creature = nullptr;
	std::vector<std::array<uint8_t, 256>> samples;
	size_t next = 0;
	unsigned int lastTick = 0;
};

static ChemHistory s_history;

// keeps sampling while the Science Kit is drawn (open, on any page)
static void sampleChemistry() {
	Agent* a = KitCreatureAgent();
	c2Creature* c = KitCreature();
	if (!c) {
		s_history = {};
		return;
	}
	if (a != s_history.creature) {
		s_history = {};
		s_history.creature = a;
	}
	if (world.tickcount - s_history.lastTick < 5 && !s_history.samples.empty())
		return;
	s_history.lastTick = world.tickcount;
	std::array<uint8_t, 256> s;
	for (int i = 0; i < 256; i++)
		s[i] = c->getChemical(i);
	if (s_history.samples.size() < HISTORY)
		s_history.samples.push_back(s);
	else
		s_history.samples[s_history.next] = s;
	s_history.next = (s_history.next + 1) % HISTORY;
}

static void BiochemistryPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	static std::vector<int> shown = {99, 72, 172}; // ATP, glycogen, adrenaline
	static int group = 0;
	testChemGroup(group);

	// the graph
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImVec2 size(480, 170);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, p + size, IM_COL32(8, 14, 30, 255));
	for (int k = 1; k < 4; k++) {
		float y = p.y + size.y * k / 4;
		dl->AddLine(ImVec2(p.x, y), ImVec2(p.x + size.x, y), IM_COL32(40, 60, 90, 255));
	}
	size_t n = s_history.samples.size();
	std::vector<ImVector<ImVec2>> lines(shown.size());
	for (size_t s = 0; s < shown.size(); s++) {
		int chem = shown[s];
		auto& pts = lines[s];
		for (size_t k = 0; k < n; k++) {
			size_t idx = (n < HISTORY) ? k : (s_history.next + k) % HISTORY;
			float x = p.x + size.x * (float)(HISTORY - n + k) / (HISTORY - 1);
			float y = p.y + size.y - 2 - (size.y - 4) * s_history.samples[idx][chem] / 255.0f;
			pts.push_back(ImVec2(x, y));
		}
		if (pts.size() > 1)
			dl->AddPolyline(pts.Data, pts.Size, Cues::series((int)s, s_lineColors[s]), 0, 1.8f);
	}
	if (Cues::on()) // (over every line)
		for (size_t s = 0; s < shown.size(); s++)
			Cues::symbolsAlong(dl, lines[s], (int)s, p.x, p.x + size.x, Cues::series((int)s, s_lineColors[s]));
	dl->AddRect(p, p + size, IM_COL32(90, 110, 150, 255));
	dl->AddText(p + ImVec2(4, 2), IM_COL32(150, 170, 200, 255), "255");
	dl->AddText(p + ImVec2(4, size.y - 16), IM_COL32(150, 170, 200, 255), "0");
	dl->AddText(p + ImVec2(size.x - UiLanguage::room(92, {"last 2 minutes"}, 6), size.y - 16), IM_COL32(150, 170, 200, 255), "last 2 minutes");
	ImGui::Dummy(size);

	// the legend: click to take one off
	for (size_t s = 0; s < shown.size(); s++) {
		if (s % 3)
			ImGui::SameLine(16 + 160 * (float)(s % 3));
		ImVec4 col = ImGui::ColorConvertU32ToFloat4(s_lineColors[s]);
		std::string label = fmt::format("{} {}###shown{}", chemName(shown[s]), (int)c->getChemical(shown[s]), s);
		float wide = 150;
		if (Cues::on()) { // (its symbol says which; the words are plain)
			const ImVec2 at = ImGui::GetCursorScreenPos();
			Cues::symbol(ImGui::GetWindowDrawList(), ImVec2(at.x + 6, at.y + ImGui::GetTextLineHeight() / 2), (int)s, 5, Cues::series((int)s, s_lineColors[s]));
			ImGui::Dummy(ImVec2(12, ImGui::GetTextLineHeight()));
			ImGui::SameLine(0, 4);
			col = ImGui::GetStyleColorVec4(ImGuiCol_Text);
			wide -= 16;
		}
		ImGui::PushStyleColor(ImGuiCol_Text, col);
		bool remove = ImGui::Selectable(label.c_str(), false, 0, ImVec2(wide, 0));
		ImGui::PopStyleColor();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Click to take it off the graph");
		if (remove) {
			shown.erase(shown.begin() + s);
			break;
		}
	}

	// choosing: group, then chemical, or a search across every group
	// (Caitlin, playtesting, 2026-12-12: "a search box that filters the
	// chemical list", as the Syringe's has): while the box has text the list
	// is every chemical whose name or number has it in it, and the group is
	// set aside; cleared, the group's list is back. Enter adds the first.
	const auto& groups = KitChemicalGroups();
	static std::array<char, 48> search{};
	std::string q = UiLanguage::forSearch(search.data());
	q.erase(0, q.find_first_not_of(' '));
	q.erase(q.find_last_not_of(' ') + 1);
	ImGui::Separator();
	ImGui::SetNextItemWidth(160);
	const char* shownGroup = !q.empty() ? "All groups" : groups.empty() ? "" : groups[std::min<size_t>(group, groups.size() - 1)].first.c_str();
	if (ImGui::BeginCombo("##group", shownGroup)) {
		for (size_t g = 0; g < groups.size(); g++)
			if (ImGui::Selectable(groups[g].first.c_str(), q.empty() && (int)g == group))
				group = (int)g, search[0] = 0, q.clear(); // (a group chosen: the search is done)
		ImGui::EndCombo();
	}
	KitHelpSign("Chemicals");
	ImGui::SameLine();
	sortByNameCheckbox("bsort");
	// the search box, as wide as the list, and its clear button
	const float listWidth = 480;
	const float clearWidth = ImGui::CalcTextSize("x").x + ImGui::GetStyle().FramePadding.x * 2;
	ImGui::SetNextItemWidth(listWidth - clearWidth - ImGui::GetStyle().ItemSpacing.x);
	const bool entered = ImGui::InputTextWithHint("##bsearch", "Search chemicals", search.data(), search.size(), ImGuiInputTextFlags_EnterReturnsTrue);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Type part of a chemical's name or its number to list the chemicals that match, from every group.\nEnter adds the first one to the graph.");
	ImGui::SameLine();
	ImGui::BeginDisabled(search[0] == 0);
	if (ImGui::SmallButton("x##bclear"))
		search[0] = 0;
	ImGui::EndDisabled();
	if (search[0] != 0 && ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Clear the search: back to the group's list");
	std::vector<int> listed;
	if (q.empty()) {
		if (!groups.empty())
			listed = groupChemicals(groups[std::min<size_t>(group, groups.size() - 1)].second);
	} else {
		std::set<int> every;
		for (auto& [name, members] : groups)
			every.insert(members.begin(), members.end());
		std::vector<int> found;
		for (int ch : every)
			if (ch != 0 && (UiLanguage::searched(chemName(ch)).find(q) != std::string::npos || std::to_string(ch).find(q) != std::string::npos))
				found.push_back(ch);
		listed = groupChemicals(found);
	}
	auto add = [&](int chem) {
		if (std::find(shown.begin(), shown.end(), chem) == shown.end() && shown.size() < MAX_SHOWN)
			shown.push_back(chem);
	};
	if (entered && !q.empty() && !listed.empty() && listed[0] != 0)
		add(listed[0]);
	// (until 2026-12-12 "Click a chemical to graph it (up to 6)" and "Six
	// shown: click one above to make room", which Caitlin read as "Sex
	// shown")
	ImGui::TextDisabled(shown.size() < MAX_SHOWN ? "Click a chemical in the list to add it to the graph (six at most)."
												 : "The graph is full. Click a name under the graph to take it off.");
	if (!groups.empty() && ImGui::BeginListBox("##chems", ImVec2(listWidth, 120))) {
		if (!q.empty() && listed.empty())
			ImGui::TextDisabled("No chemical has \"%s\" in its name or number.", q.c_str());
		for (int chem : listed) {
			if (chem == 0)
				continue; // not a chemical: 0 stands for none in the genes
			bool on = std::find(shown.begin(), shown.end(), chem) != shown.end();
			std::string label = fmt::format("{:3d}  {}  ({})", chem, chemName(chem), (int)c->getChemical(chem));
			if (ImGui::Selectable(label.c_str(), on) && !on)
				add(chem);
			if (const char* n = chemNote(chem); n && ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", n);
		}
		ImGui::EndListBox();
	}
}

// ---- Syringe ---------------------------------------------------------------------

// Each chemical's color (owner, 2026-12-03: "make them associated with
// colors that make sense wherever possible (e.g., hotness should be red,
// coldness blue)"): a drive's own; its Increase the same, its Decrease paler;
// the rest by what they are (water blue, oxygen cyan, energy yellow, toxins
// a sickly green...); unnamed ones gray. A Custom mixture's liquid is tinted
// by its chemicals' colors (mixtureTint).
static ImU32 chemColor(int ch) {
	struct C {
		int ch;
		uint8_t r, g, b;
	};
	static const C drives[] = {{1, 200, 30, 40}, {2, 240, 130, 190}, {3, 200, 120, 50}, {4, 70, 130, 240}, {5, 235, 50, 30}, {6, 110, 110, 150},
		{7, 80, 70, 170}, {8, 120, 140, 175}, {9, 160, 150, 80}, {10, 110, 40, 140}, {11, 150, 150, 150}, {12, 230, 80, 20}, {13, 220, 60, 160},
		{14, 150, 20, 30}, {15, 90, 150, 170}, {16, 110, 190, 240}, {17, 230, 170, 40}};
	static const C others[] = {{52, 250, 210, 60}, {53, 140, 30, 60}, {54, 90, 200, 90}, {55, 60, 170, 160}, {56, 60, 150, 150}, {57, 240, 220, 130},
		{58, 170, 80, 100}, {59, 60, 140, 140}, {68, 230, 220, 190}, {69, 220, 200, 150}, {70, 240, 190, 70}, {71, 230, 210, 120}, {72, 220, 170, 80},
		{73, 235, 225, 200}, {74, 240, 220, 90}, {75, 245, 230, 150}, {76, 60, 200, 90}, {77, 200, 90, 90}, {78, 230, 210, 110}, {79, 200, 160, 120},
		{80, 190, 150, 110}, {90, 140, 140, 150}, {92, 230, 220, 80}, {93, 200, 220, 120}, {95, 90, 200, 240}, {96, 200, 230, 250}, {97, 60, 150, 230},
		{98, 255, 230, 60}, {99, 210, 240, 60}, {100, 170, 180, 90}, {101, 150, 40, 50}, {102, 210, 60, 60}, {104, 190, 200, 60}, {105, 240, 150, 180},
		{106, 100, 110, 220}, {107, 200, 130, 200}, {108, 230, 170, 200}, {109, 170, 140, 170}, {110, 210, 140, 210}, {111, 190, 120, 200},
		{112, 180, 160, 120}, {113, 240, 230, 160}, {114, 230, 90, 150}, {115, 190, 160, 230}, {116, 180, 150, 220}, {117, 200, 170, 230},
		{118, 210, 180, 240}, {119, 190, 170, 220}, {120, 220, 150, 230}, {121, 150, 170, 90}, {122, 130, 150, 70}, {123, 160, 150, 100},
		{140, 100, 100, 110}, {141, 100, 200, 60}, {143, 90, 40, 110}, {144, 130, 180, 60}, {145, 150, 200, 50}, {146, 210, 180, 130},
		{150, 240, 170, 40}, {151, 250, 150, 30}, {152, 170, 190, 50}, {153, 210, 230, 240}, {154, 220, 180, 110}, {155, 190, 170, 220},
		{156, 230, 140, 120}, {157, 200, 220, 230}, {158, 230, 240, 200}, {159, 250, 210, 40}, {168, 200, 180, 150}, {169, 180, 160, 200},
		{170, 220, 180, 100}, {171, 250, 120, 200}, {172, 255, 120, 40}, {173, 180, 180, 140}, {174, 170, 190, 140}, {175, 180, 170, 150},
		{176, 160, 160, 150}, {177, 150, 170, 210}, {178, 210, 190, 150}, {179, 180, 200, 120}, {180, 200, 160, 140}, {232, 230, 110, 110},
		{233, 220, 100, 120}, {234, 130, 90, 190}, {235, 240, 90, 40}};
	if (ch >= 1 && ch <= 51) {
		const C& d = drives[(ch - 1) % 17];
		if (ch <= 34)
			return IM_COL32(d.r, d.g, d.b, 255);
		// a Decrease: paler
		return IM_COL32(d.r + (255 - d.r) * 45 / 100, d.g + (255 - d.g) * 45 / 100, d.b + (255 - d.b) * 45 / 100, 255);
	}
	for (auto& c : others)
		if (c.ch == ch)
			return IM_COL32(c.r, c.g, c.b, 255);
	if (ch >= 236 && ch <= 239)
		return IM_COL32(130, 170, 60, 255); // unknown toxins
	if (ch >= 240 && ch <= 247)
		return IM_COL32(230, 240, 255, 255); // antibodies
	if (ch >= 248 && ch <= 255)
		return IM_COL32(150, 220, 80, 255); // antigens
	return IM_COL32(170, 170, 180, 255);
}

// a liquid's color from what is in it: a pale, clear base, tinted toward
// the amount-weighted mix of its chemicals' colors, the more so the more
// there is (full tint from 150 units)
static ImU32 mixtureTint(const std::vector<std::pair<int, int>>& chems) {
	float r = 0, g = 0, b = 0, total = 0;
	for (auto& [ch, amt] : chems) {
		ImU32 c = chemColor(ch);
		float w = (float)std::max(0, amt);
		r += w * (c & 0xFF), g += w * ((c >> 8) & 0xFF), b += w * ((c >> 16) & 0xFF);
		total += w;
	}
	const float base[3] = {205, 218, 235};
	if (total <= 0)
		return IM_COL32((int)base[0], (int)base[1], (int)base[2], 255);
	r /= total, g /= total, b /= total;
	float t = 0.25f + 0.65f * std::min(1.0f, total / 150.0f);
	return IM_COL32((int)(base[0] + (r - base[0]) * t), (int)(base[1] + (g - base[1]) * t), (int)(base[2] + (b - base[2]) * t), 255);
}

// a small swatch of a chemical's color before the next item
static void chemSwatch(int ch) {
	ImVec2 p = ImGui::GetCursorScreenPos();
	float h = ImGui::GetTextLineHeight();
	ImGui::GetWindowDrawList()->AddRectFilled(p + ImVec2(0, 2), p + ImVec2(h - 4, h - 2), chemColor(ch), 2);
	ImGui::Dummy(ImVec2(h - 2, h));
	ImGui::SameLine(0, 2);
}

struct Mixture {
	std::string name, description;
	ImU32 color;
	std::vector<std::pair<int, int>> chems; // chemical, amount
};

static bool parseMixture(const std::vector<std::string>& l, Mixture& m) {
	if (l.size() < 5)
		return false;
	try {
		m.name = l[0];
		m.description = l[1];
		m.color = IM_COL32(std::stoi(l[2]), std::stoi(l[3]), std::stoi(l[4]), 255);
		m.chems.clear();
		for (size_t k = 5; k + 1 < l.size(); k += 2)
			m.chems.push_back({std::stoi(l[k]), std::stoi(l[k + 1])});
	} catch (...) {
		return false;
	}
	return true;
}

static const std::vector<Mixture>& mixtures() {
	static std::vector<Mixture> list;
	static bool loaded = false;
	if (loaded)
		return list;
	loaded = true;
	auto path = findMainDirectoryFile("Applet Data/ChemMixtures");
	if (path.empty())
		return list;
	for (auto& l : ReadVerticalBarSeparatedValuesFile(path)) {
		Mixture m;
		if (parseMixture(l, m))
			list.push_back(m);
	}
	return list;
}

// The player's own mixtures (owner, 2026-12-03: "whatever chemical mixture
// we want", and savable): made on the Syringe's "Custom" page, listed
// under "Yours" with the game's, kept in the user data folder's
// my-mixtures.txt in the game's own ChemMixtures layout (name|description|
// red|green|blue|chemical|amount|...), for every world.
static std::filesystem::path myMixturesFile() {
	return getUserDataDir() / "my-mixtures.txt";
}

static std::vector<Mixture>& myMixtures() {
	static std::vector<Mixture> list;
	static bool loaded = false;
	if (!loaded) {
		loaded = true;
		std::error_code ec;
		if (std::filesystem::exists(myMixturesFile(), ec))
			for (auto& l : ReadVerticalBarSeparatedValuesFile(myMixturesFile())) {
				Mixture m;
				if (parseMixture(l, m))
					list.push_back(m);
			}
	}
	return list;
}

static bool saveMyMixtures() {
	std::ofstream f(myMixturesFile(), std::ios::binary);
	if (!f)
		return false;
	for (auto& m : myMixtures()) {
		std::string name = m.name, desc = m.description;
		for (std::string* t : {&name, &desc})
			std::replace(t->begin(), t->end(), '|', '/');
		f << name << "|" << desc << "|" << (int)(m.color & 0xFF) << "|" << (int)((m.color >> 8) & 0xFF) << "|" << (int)((m.color >> 16) & 0xFF);
		for (auto& [ch, amt] : m.chems)
			f << "|" << ch << "|" << amt;
		f << "\r\n";
	}
	return (bool)f;
}

// A Custom mixture holds 255 cc in all, however many chemicals are in it (a
// playtester, 2026-12-04: "only allow a total combination of 255cc ... the
// more they add, the less of each can be mixed"; the owner: the cap one
// chemical always had, with a Preferences tick to lift it). Your saved ones
// that hold more are scaled down in proportion when used, and kept as made,
// so lifting the cap gives them back whole. The game's own mixtures are as
// they always were.
static constexpr int MIXTURE_CAP = 255;

bool MixturesCapped() {
	return readPlayerSetting("mixture-cap") != "0";
}

void SetMixturesCapped(bool on) {
	writePlayerSetting("mixture-cap", on ? "1" : "0");
}

static int mixtureTotal(const Mixture& m) {
	int total = 0;
	for (auto& [ch, amt] : m.chems)
		total += amt;
	return total;
}

// the mixture scaled down in proportion to fit the cap (each chemical keeps
// at least 1 cc); as it is when it fits, or with the cap lifted
static Mixture fitted(const Mixture& m) {
	const int total = mixtureTotal(m);
	if (!MixturesCapped() || total <= MIXTURE_CAP)
		return m;
	Mixture f = m;
	int sum = 0;
	for (auto& [ch, amt] : f.chems) {
		amt = std::max(1, amt * MIXTURE_CAP / total);
		sum += amt;
	}
	// (the 1 cc each keeps can overshoot: taken from the largest)
	while (sum > MIXTURE_CAP) {
		auto most = std::max_element(f.chems.begin(), f.chems.end(), [](auto& a, auto& b) { return a.second < b.second; });
		if (most == f.chems.end() || most->second <= 1)
			break;
		most->second--, sum--;
	}
	return f;
}

static std::string mixtureContents(const Mixture& m) {
	std::string what;
	for (auto& [ch, amt] : m.chems)
		what += fmt::format("{}{} {}", what.empty() ? "" : ", ", amt, chemName(ch));
	return what;
}

static void SyringePage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	static int mode = 0; // 0 a mixture, 1 one chemical, 2 custom
	static int mix = 0, group = 0, chem = 99, amount = 50;
	static std::string message;
	// custom: the mixture being made
	static Mixture draft{"", "", IM_COL32(150, 210, 255, 255), {}};
	static char draftName[64] = "";
	testChemGroup(group, &mode);
	auto& mixes = mixtures();
	auto& mine = myMixtures();
	// developer aid: OPENC2E_MIX_DEMO=own|list|pick shows the page with an
	// example mixture made (and saved, for list; its chemical chooser open,
	// for pick), and OPENC2E_MIX_SHOT=file takes a picture 40 frames on
	static const char* demo = devenv("OPENC2E_MIX_DEMO");
	static int demoFrames = 0;
	static bool demoPick = false;
	if (demo && demoFrames++ == 3) {
		draft.chems = {{70, 80}, {72, 40}, {95, 60}, {98, 30}};
		draft.color = mixtureTint(draft.chems);
		snprintf(draftName, sizeof(draftName), "%s", "Pick-me-up");
		mode = std::string(demo) == "list" ? 0 : 2;
		if (std::string(demo) == "list") {
			Mixture m = draft;
			m.name = draftName;
			m.description = "Made by you";
			mine = {m};
			mix = (int)mixes.size();
		}
		demoPick = std::string(demo) == "pick";
	}
	if (const char* shot = devenv("OPENC2E_MIX_SHOT"); shot && demoFrames == 40)
		get_backend()->requestScreenshot(shot);
	const Mixture* current = mix < (int)mixes.size() ? &mixes[mix] : mix - (int)mixes.size() < (int)mine.size() ? &mine[mix - (int)mixes.size()] : nullptr;
	// (your own, fitted to the cap: shown and injected so; asMade is it as
	// saved, kept here because a click in the list below changes mix during
	// the frame, and mix then no longer names it)
	static Mixture usedMine;
	const Mixture* asMade = current;
	if (current && mix >= (int)mixes.size() && MixturesCapped() && mixtureTotal(*current) > MIXTURE_CAP) {
		usedMine = fitted(*current);
		current = &usedMine;
	}

	// the syringe, filled to the dose in the mixture's color
	ImVec2 p = ImGui::GetCursorScreenPos();
	float fill;
	ImU32 tint;
	draft.color = mixtureTint(draft.chems); // (its liquid: its chemicals' colors)
	const Mixture* filled = mode == 0 ? current : mode == 2 ? &draft : nullptr;
	if (filled) {
		int total = 0;
		for (auto& [ch, amt] : filled->chems)
			total += amt;
		fill = filled->chems.empty() ? 0.0f : mode == 2 && MixturesCapped() ? std::min(1.0f, total / (float)MIXTURE_CAP) : std::min(1.0f, total / 1000.0f + 0.15f);
		tint = filled->color == IM_COL32(0, 0, 0, 255) ? IM_COL32(120, 120, 130, 255) : filled->color;
	} else {
		fill = amount / 255.0f;
		tint = mixtureTint({{chem, amount}});
	}
	// Inject animates as in C2: the plunger presses down and the fluid goes
	// down with it, then, after a moment, the syringe draws up the next dose
	// (owner, 2026-11-09): pressing 0.9 s, empty 0.4 s, refilling 0.6 s
	static double pressed = -10;
	float since = (float)(ImGui::GetTime() - pressed);
	// developer aid: OPENC2E_TEST_SYRINGE=0.45 holds the animation at that time
	static const char* holdAt = devenv("OPENC2E_TEST_SYRINGE");
	if (holdAt)
		since = (float)atof(holdAt);
	auto ease = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
	float shown = fill;
	if (since < 0.9f)
		shown = fill * (1 - ease(since / 0.9f));
	else if (since < 1.3f)
		shown = 0;
	else if (since < 1.9f)
		shown = fill * ease((since - 1.3f) / 0.6f);
	// our own syringe, drawn: barrel, fluid, plunger, needle
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float bx0 = 16, bx1 = 48, by0 = 44, by1 = 204; // the barrel's inside
	const float maxFluid = by1 - by0 - 10;
	float h = maxFluid * shown;
	// the plunger: its head resting on the fluid, the rod up through the flange
	float head = by1 - h - 8;
	dl->AddRectFilled(p + ImVec2(29, 0), p + ImVec2(35, head), IM_COL32(150, 156, 168, 255));
	dl->AddRectFilled(p + ImVec2(20, 0), p + ImVec2(44, 6), IM_COL32(170, 176, 188, 255), 2);
	// the barrel's glass
	dl->AddRectFilled(p + ImVec2(bx0, by0), p + ImVec2(bx1, by1), IM_COL32(40, 46, 60, 170), 4);
	if (h > 0)
		dl->AddRectFilled(p + ImVec2(bx0 + 2, by1 - h), p + ImVec2(bx1 - 2, by1 - 2), (tint & 0x00FFFFFF) | IM_COL32(0, 0, 0, 220), 3);
	dl->AddRectFilled(p + ImVec2(bx0 + 2, head), p + ImVec2(bx1 - 2, head + 8), IM_COL32(60, 62, 70, 255), 2);
	// a highlight down the glass, and the dose marks
	dl->AddRectFilled(p + ImVec2(bx0 + 4, by0 + 6), p + ImVec2(bx0 + 7, by1 - 6), IM_COL32(255, 255, 255, 40), 1);
	for (int k = 1; k < 10; k++) {
		float y = by1 - 4 - k * (maxFluid / 10);
		dl->AddLine(p + ImVec2(bx1 - (k % 5 ? 7 : 12), y), p + ImVec2(bx1 - 1, y), IM_COL32(200, 215, 235, 150));
	}
	dl->AddRect(p + ImVec2(bx0, by0), p + ImVec2(bx1, by1), IM_COL32(150, 170, 200, 255), 4, 0, 1.5f);
	// the finger flange, the hub and the needle
	dl->AddRectFilled(p + ImVec2(6, by0 - 6), p + ImVec2(58, by0), IM_COL32(150, 170, 200, 255), 2);
	dl->AddRectFilled(p + ImVec2(26, by1), p + ImVec2(38, by1 + 12), IM_COL32(150, 170, 200, 255), 2);
	dl->AddLine(p + ImVec2(32, by1 + 12), p + ImVec2(32, 252), IM_COL32(205, 212, 222, 255), 2);
	ImGui::Dummy(ImVec2(64, 256));
	ImGui::SameLine();

	ImGui::BeginGroup();
	ImGui::RadioButton("A mixture", &mode, 0);
	ImGui::SameLine();
	ImGui::RadioButton("One chemical", &mode, 1);
	ImGui::SameLine();
	ImGui::RadioButton("Custom", &mode, 2);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Make a mixture of any chemicals, in any amounts, and save it to use again");
	// (the "?" to the Chemicals help: here for a mixture, beside the group
	// chooser for one chemical)
	if (mode != 1)
		KitHelpSign("Chemicals");
	const auto& groups = KitChemicalGroups();
	// a chemical list to choose from, by group (one chemical, and your own),
	// or by a search across every group (Caitlin, 2026-12-10: "a search
	// feature to find specific chemicals"): while the search box has text,
	// the list is every chemical whose name or number has it in it, and the
	// group is set aside; cleared, the group's list is back. Each chooser
	// keeps its own search. A chemical's own list (inPopup) starts with an
	// empty search, ready to type in.
	auto chemicalChooser = [&](const char* id, int& chosen, float height, float width, bool inPopup) {
		static std::map<std::string, std::array<char, 48>> searches;
		auto& search = searches[id];
		if (inPopup && ImGui::IsWindowAppearing())
			search[0] = 0;
		auto query = [&] {
			std::string q = UiLanguage::forSearch(search.data());
			q.erase(0, q.find_first_not_of(' '));
			q.erase(q.find_last_not_of(' ') + 1);
			return q;
		};
		ImGui::SetNextItemWidth(std::min(160.0f, width - 80));
		const char* shownGroup = !query().empty() ? "All groups" : groups.empty() ? "" : groups[std::min<size_t>(group, groups.size() - 1)].first.c_str();
		if (!groups.empty() && ImGui::BeginCombo(fmt::format("##group{}", id).c_str(), shownGroup)) {
			for (size_t g = 0; g < groups.size(); g++)
				if (ImGui::Selectable(groups[g].first.c_str(), query().empty() && (int)g == group))
					group = (int)g, search[0] = 0; // (a group chosen: the search is done)
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		sortByNameCheckbox(fmt::format("sort{}", id).c_str());
		// the search box, as wide as the list, and its clear button
		const float clearWidth = ImGui::CalcTextSize("x").x + ImGui::GetStyle().FramePadding.x * 2;
		ImGui::SetNextItemWidth(width - clearWidth - ImGui::GetStyle().ItemSpacing.x);
		if (inPopup && ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere(); // (once, as the list opens)
		const bool entered = ImGui::InputTextWithHint(fmt::format("##search{}", id).c_str(), "Search chemicals", search.data(), search.size(), ImGuiInputTextFlags_EnterReturnsTrue);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Type part of a chemical's name or its number to list the chemicals that match, from every group.\nEnter picks the first one.");
		ImGui::SameLine();
		ImGui::BeginDisabled(search[0] == 0);
		if (ImGui::SmallButton(fmt::format("x##clear{}", id).c_str()))
			search[0] = 0;
		ImGui::EndDisabled();
		if (search[0] != 0 && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Clear the search: back to the group's list");
		const std::string q = query();
		std::vector<int> listed;
		if (q.empty()) {
			if (!groups.empty())
				listed = groupChemicals(groups[std::min<size_t>(group, groups.size() - 1)].second);
		} else {
			std::set<int> every;
			for (auto& [name, members] : groups)
				every.insert(members.begin(), members.end());
			std::vector<int> found;
			for (int ch : every)
				if (ch != 0 && (UiLanguage::searched(chemName(ch)).find(q) != std::string::npos || std::to_string(ch).find(q) != std::string::npos))
					found.push_back(ch);
			listed = groupChemicals(found);
		}
		bool picked = false;
		if (entered && !q.empty() && !listed.empty())
			chosen = listed[0], picked = true;
		if (!groups.empty() && ImGui::BeginListBox(fmt::format("##list{}", id).c_str(), ImVec2(width, height))) {
			if (!q.empty() && listed.empty())
				ImGui::TextDisabled("No chemical has \"%s\" in its name or number.", q.c_str());
			for (int ch : listed) {
				if (ch == 0)
					continue;
				std::string label = fmt::format("{:3d}  {}  ({})", ch, chemName(ch), (int)c->getChemical(ch));
				chemSwatch(ch);
				if (ImGui::Selectable(label.c_str(), ch == chosen))
					chosen = ch, picked = true;
				if (const char* n = chemNote(ch); n && ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("%s", n);
			}
			ImGui::EndListBox();
		}
		return picked;
	};
	if (mode == 0) {
		if (ImGui::BeginListBox("##mixes", ImVec2(330, 110))) {
			for (size_t i = 0; i < mixes.size(); i++)
				if (ImGui::Selectable(mixes[i].name.c_str(), (int)i == mix))
					mix = (int)i;
			if (!mine.empty()) {
				ImGui::SeparatorText("Yours");
				for (size_t i = 0; i < mine.size(); i++) {
					ImGui::PushID((int)i);
					ImVec2 sw = ImGui::GetCursorScreenPos();
					ImGui::GetWindowDrawList()->AddRectFilled(sw + ImVec2(0, 3), sw + ImVec2(10, 13), mine[i].color, 2);
					ImGui::SetCursorScreenPos(sw + ImVec2(16, 0));
					if (ImGui::Selectable(mine[i].name.c_str(), mix == (int)(mixes.size() + i)))
						mix = (int)(mixes.size() + i);
					ImGui::PopID();
				}
			}
			ImGui::EndListBox();
		}
		if (current) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330);
			if (!current->description.empty())
				ImGui::TextDisabled("%s", current->description.c_str());
			ImGui::TextWrapped("%s", mixtureContents(*current).c_str());
			if (current == &usedMine)
				ImGui::TextDisabled("Scaled down to fit the syringe's %d cc (made with %d cc).", MIXTURE_CAP, mixtureTotal(*asMade));
			ImGui::PopTextWrapPos();
			if (mix >= (int)mixes.size()) {
				if (ImGui::SmallButton("Change it")) {
					draft = *current;
					snprintf(draftName, sizeof(draftName), "%s", current->name.c_str());
					mode = 2;
				}
				ImGui::SameLine();
				if (ImGui::SmallButton("Delete")) {
					message = fmt::format("Deleted {}.", current->name);
					mine.erase(mine.begin() + (mix - (int)mixes.size()));
					saveMyMixtures();
					mix = 0;
					current = nullptr;
				}
			}
		}
	} else if (mode == 1) {
		chemicalChooser("one", chem, 120, 330, false);
		ImGui::SetNextItemWidth(250);
		ImGui::SliderInt("Amount", &amount, 1, 255);
	} else {
		// each chemical with its amount; the chemical's button opens a list
		static int choosing = -1, openFor = -1;
		int remove = -1;
		const bool capped = MixturesCapped();
		if (capped)
			draft.chems = fitted(draft).chems; // (the cap ticked again on a bigger one)
		int total = mixtureTotal(draft);
		if (demoPick && demoFrames == 5)
			openFor = 1;
		if (ImGui::BeginChild("draft", ImVec2(330, ImGui::GetFrameHeightWithSpacing() * 5.2f), ImGuiChildFlags_Borders)) {
			if (draft.chems.empty())
				ImGui::TextDisabled("No chemicals yet: add one below.");
			for (size_t i = 0; i < draft.chems.size(); i++) {
				auto& [ch, amt] = draft.chems[i];
				ImGui::PushID((int)i);
				chemSwatch(ch);
				if (ImGui::Button(fmt::format("{}##ch", chemName(ch)).c_str(), ImVec2(140, 0))) {
					choosing = (int)i;
					ImGui::OpenPopup("pick");
				}
				if (openFor == (int)i) {
					choosing = openFor, openFor = -1;
					ImGui::OpenPopup("pick");
				}
				// (the list opens under the chemical it changes)
				ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y), ImGuiCond_Appearing);
				ImGui::SameLine();
				ImGui::SetNextItemWidth(120);
				// (as much as the syringe has room for: what the others leave)
				const int room = capped ? std::clamp(MIXTURE_CAP - (total - amt), 1, 255) : 255;
				const int was = amt;
				ImGui::SliderInt("##amt", &amt, 1, room, "%d", ImGuiSliderFlags_AlwaysClamp);
				total += amt - was;
				ImGui::SameLine();
				if (ImGui::SmallButton("x"))
					remove = (int)i;
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Take this chemical out");
				if (choosing == (int)i && ImGui::BeginPopup("pick")) {
					// (only as wide as the names need: owner, 2026-12-03)
					if (chemicalChooser("pick", ch, ImGui::GetTextLineHeightWithSpacing() * 8.5f, 240, true))
						ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
		if (remove >= 0) {
			total -= draft.chems[remove].second;
			draft.chems.erase(draft.chems.begin() + remove);
		}
		const bool full = capped && total >= MIXTURE_CAP;
		ImGui::BeginDisabled(full);
		if (ImGui::SmallButton("Add a chemical")) {
			draft.chems.push_back({chem, capped ? std::min(50, MIXTURE_CAP - total) : 50});
			openFor = (int)draft.chems.size() - 1; // (its list opens at once)
		}
		ImGui::EndDisabled();
		if (full && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("The syringe is full: lower an amount to make room");
		ImGui::SameLine();
		if (capped) {
			if (full)
				ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.4f, 1), "%d of %d cc: full", total, MIXTURE_CAP);
			else
				ImGui::TextDisabled("%d of %d cc", total, MIXTURE_CAP);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("A mixture holds %d cc in all, so the more chemicals in it, the less of each.\nFile > Preferences > Creatures can lift the limit.", MIXTURE_CAP);
		} else
			ImGui::TextDisabled("%d cc", total);
		ImGui::SetNextItemWidth(220);
		ImGui::InputTextWithHint("##mixname", "Name it to save it", draftName, sizeof(draftName));
		ImGui::SameLine();
		std::string name = draftName;
		bool canSave = !name.empty() && !draft.chems.empty();
		ImGui::BeginDisabled(!canSave);
		if (ImGui::Button("Save")) {
			Mixture m = draft;
			m.name = name;
			m.description = "Made by you";
			auto it = std::find_if(mine.begin(), mine.end(), [&](const Mixture& o) { return o.name == name; });
			if (it != mine.end())
				*it = m;
			else
				mine.push_back(m);
			message = saveMyMixtures() ? fmt::format("Saved {}: it is under Yours in A mixture.", name) : fmt::format("Couldn't save {}.", name);
		}
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip(canSave ? "Keep it under Yours in A mixture (the same name replaces it)" : "Give it a name and at least one chemical to save it");
	}
	auto injectMixture = [&](const Mixture& m, const std::string& label) {
		for (auto& [ch, amt] : m.chems)
			c->addChemical((unsigned char)ch, (unsigned char)std::clamp(amt, 0, 255));
		message = fmt::format("Injected {}.", label);
		if (!c->isAlive()) {
			int energy = 0, atp = 0;
			for (auto& [ch, amt] : m.chems) {
				if (ch == 98)
					energy += amt;
				if (ch == 99)
					atp += amt;
			}
			switch (c->kickstart(energy, atp)) {
				case c2Creature::revived:
					message += " Their heart is beating! Keep their strength up until they come round.";
					break;
				case c2Creature::primed:
					message += " Their body is ready.";
					break;
				case c2Creature::stillDead:
					message += " Nothing happens.";
					break;
				case c2Creature::tooLate:
					message += " It is too late.";
					break;
				case c2Creature::notDead:
					break;
			}
		}
	};
	bool can = (c->isAlive() || mode != 1) && !(mode == 2 && draft.chems.empty()); // the kick-start mixtures are for the dead
	if (!can)
		ImGui::BeginDisabled();
	if (ImGui::Button("Inject", ImVec2(120, 0)) && since >= 1.9f) {
		pressed = ImGui::GetTime();
		Achievements::note("sharp_scratch");
		if (mode == 0 && current)
			injectMixture(*current, current->name);
		else if (mode == 2)
			injectMixture(draft, draftName[0] ? std::string(draftName) : std::string("your mixture"));
		else if (mode == 1) {
			c->addChemical((unsigned char)chem, (unsigned char)amount);
			message = fmt::format("Injected {} {}.", amount, chemName(chem));
		}
	}
	if (!can)
		ImGui::EndDisabled();
	if (!message.empty())
		ImGui::TextUnformatted(message.c_str());
	// the newly dead can be brought back (c2Creature::kickstart)
	if (!c->isAlive()) {
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330);
		// (the mixtures by their names in the player's language: the first
		// rich in Energy, the first rich in ATP)
		std::string fuel = "a mixture rich in Energy", spark = "one rich in ATP";
		for (auto it = mixes.rbegin(); it != mixes.rend(); ++it)
			for (auto& [ch, amt] : it->chems) {
				if (ch == 98 && amt >= 200)
					fuel = "the " + it->name;
				if (ch == 99 && amt >= 200)
					spark = "the " + it->name;
			}
		switch (c->kickstartState()) {
			case c2Creature::stillDead:
				ImGui::TextColored(ImVec4(1, 0.75f, 0.45f, 1), "They have only just died. While their body still lies there, %s and then %s may bring them back.", fuel.c_str(), spark.c_str());
				break;
			case c2Creature::primed:
				ImGui::TextColored(ImVec4(1, 0.75f, 0.45f, 1), "Their body has fuel again. Now %s, quickly.", spark.c_str());
				break;
			default:
				ImGui::TextDisabled("They cannot be brought back.");
		}
		ImGui::PopTextWrapPos();
	}
	ImGui::EndGroup();
}

void DrawScienceKit() {
	sampleChemistry();
	KitCreatureHeader();
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Physical")) {
			PhysicalPage();
			KitTabEnd();
		}
		if (KitTab("dDNA")) {
			DnaPage();
			KitTabEnd();
		}
		if (KitTab("Biochemistry")) {
			BiochemistryPage();
			KitTabEnd();
		}
		if (KitTab("Syringe")) {
			SyringePage();
			KitTabEnd();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
