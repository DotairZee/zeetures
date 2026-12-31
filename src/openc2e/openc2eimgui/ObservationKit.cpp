// The Observation Kit (Creatures 2): Details (every creature in the world,
// one row each, in the columns the player picks: age, health, illness,
// pregnancy, where, family, needs and more; filtered by species),
// Popularity (who likes the hand most and least: RelationshipsPage.cpp) and
// Alarms (warn when a chemical in a creature goes above or below a level).
// Alarms are kept in kits.ini and checked whether or not the kit is open; a
// note pops up over the world when one goes off.

#include "C2EyeView.h"
#include "creatures/Achievements.h"
#include "ImGuiUtils.h"
#include "KeptWidth.h"
#include "PixelText.h"
#include "common/devenv.h"
#include "Agent.h"
#include "C2KitsInternal.h"
#include "Engine.h"
#include "World.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "creatures/CreatureMind.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Disease.h"
#include "creatures/Drying.h"
#include "UiLanguage.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <functional>
#include <sstream>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <map>

using namespace ImGuiUtils;

namespace Openc2eImgui {

// ---- Details ---------------------------------------------------------------------
//
// The list's columns are the player's choice (owner, 2026-12-01, from a
// player's stream): the Columns button (or a right-click on the headings)
// offers each column below, grouped, and the choice is kept with the world
// (its settings.txt: "observation-columns", the keys in order), as are the
// species shown ("observation-species"). Name and Go are always there.
// Order follows the picker (dragging headings is off: the order would not
// be kept). (developer aids, for this run only and not saved:
// OPENC2E_OBS_COLUMNS=keys, OPENC2E_OBS_SPECIES=bits (1 norns, 2 grendels,
// 4 ettins), OPENC2E_OBS_PICKER=1 opens the picker, OPENC2E_OBS_SORT=key
// sorts by that column, highest first)

namespace {

// TEXT: words, sorted by the number behind them (age, stage, count...);
// WORDS: words sorted alphabetically; BAR: a level, 0-1
enum ColKind { TEXT, WORDS, BAR };

struct ColDef {
	const char* key; // kept in settings.txt
	const char* head; // the list's heading
	const char* label; // the picker's words
	const char* tip; // on the heading and in the picker
	int group;
	bool usual; // shown until the player chooses
	ColKind kind = TEXT;
	int drive = -1; // a need's column: the drive it shows
};

const char* const GROUPS[] = {"About them", "Health", "Family and mind", "Needs"};

const ColDef COLS[] = {
	{"sex", "Sex", "Sex", "Female or male", 0, true},
	{"species", "Species", "Species", "Norn, grendel, or ettin", 0, true},
	{"stage", "Stage", "Life stage", "Baby, child, adolescent, youth, adult, old, or senile; sorts by stage", 0, true},
	{"age", "Age", "Age in days", "Their age in game time (5 parts to a day); sorts by age", 0, true},
	{"where", "Where", "Where", "The nearest of your places, or their part of the world", 0, true, WORDS},
	{"doing", "Doing", "Doing", "What they are doing this moment (changes often)", 0, false, WORDS},
	{"sleep", "Awake", "Awake or asleep", "Awake, asleep, or unconscious", 0, false},
	{"health", "Health", "Health", "Held back by their weakest organ: the one most likely to kill them if it fails. The Health Kit says which organ it is.", 1, true, BAR},
	{"ill", "Ailment", "Ailment", "What ails them, if anything: unconscious, an illness (a grendel: the germs they carry), starvation or dehydration (hunger or thirst at the full), or drowning (in the water, from a fifth of the way to suffocating, as it kills; out of it, short of breath)", 1, true},
	{"preg", "Pregnant", "Pregnant", "Carrying an egg, and for how long", 1, true},
	{"weakest", "Weakest organ", "Weakest organ", "The organ with the least strength left", 1, false, WORDS},
	{"immune", "Immune to", "Immune to", "Illnesses their antibodies keep off for now", 1, false, WORDS},
	{"gen", "Gen.", "Generation", "Generations back to the first creatures (0: no parents)", 2, false},
	{"parents", "Parents", "Parents", "Their mother and father", 2, false, WORDS},
	{"children", "Children", "Children", "How many children they have had", 2, false},
	{"words", "Words", "Words known", "How many words they know", 2, false},
	{"mood", "Mood", "Mood", "How content they are: how far their needs are from their worst", 2, false},
	{"need", "Strongest need", "Strongest need", "The need pressing on them most right now", 3, false},
	{"d0", "Pain", "Pain", "", 3, false, BAR, 0},
	{"d1", "Pleasure", "Need for pleasure", "", 3, false, BAR, 1},
	{"d2", "Hunger", "Hunger", "", 3, false, BAR, 2},
	{"d15", "Thirst", "Thirst", "", 3, false, BAR, 15},
	{"d3", "Cold", "Coldness", "", 3, false, BAR, 3},
	{"d4", "Hot", "Hotness", "", 3, false, BAR, 4},
	{"d5", "Tired", "Tiredness", "", 3, false, BAR, 5},
	{"d6", "Sleepy", "Sleepiness", "", 3, false, BAR, 6},
	{"d7", "Lonely", "Loneliness", "", 3, false, BAR, 7},
	{"d8", "Crowded", "Crowdedness", "", 3, false, BAR, 8},
	{"d9", "Fear", "Fear", "", 3, false, BAR, 9},
	{"d10", "Bored", "Boredom", "", 3, false, BAR, 10},
	{"d11", "Anger", "Anger", "", 3, false, BAR, 11},
	{"d12", "Sex drive", "Sex drive", "", 3, false, BAR, 12},
	{"d13", "Injury", "Injury", "", 3, false, BAR, 13},
	{"d14", "Suffocation", "Suffocation", "", 3, false, BAR, 14},
	{"d16", "Stress", "Stress", "", 3, false, BAR, 16},
};
constexpr int NCOLS = (int)(sizeof(COLS) / sizeof(COLS[0]));

const char* const NEED_WORDS[17] = {"pain", "need for pleasure", "hunger", "coldness", "hotness", "tiredness", "sleepiness", "loneliness",
	"crowdedness", "fear", "boredom", "anger", "sex drive", "injury", "suffocation", "thirst", "stress"};

int colIndex(const std::string& key) {
	for (int i = 0; i < NCOLS; i++)
		if (key == COLS[i].key)
			return i;
	return -1;
}

std::vector<int> usualColumns() {
	std::vector<int> v;
	for (int i = 0; i < NCOLS; i++)
		if (COLS[i].usual)
			v.push_back(i);
	return v;
}

// the columns shown, in order (read once per world: settings.txt is the world's)
std::vector<int>& shownColumns() {
	static std::vector<int> cols;
	static std::string readFor = "\x01";
	std::string dir = engine.currentworlddir.string();
	if (readFor != dir) {
		readFor = dir;
		const char* dev = devenv("OPENC2E_OBS_COLUMNS");
		std::string v = dev ? dev : readPlayerSetting("observation-columns");
		cols.clear();
		if (v.empty())
			cols = usualColumns();
		else {
			std::stringstream ss(v);
			std::string k;
			while (std::getline(ss, k, ','))
				if (int i = colIndex(k); i >= 0 && std::find(cols.begin(), cols.end(), i) == cols.end())
					cols.push_back(i);
		}
	}
	return cols;
}

void saveColumns() {
	if (devenv("OPENC2E_OBS_COLUMNS"))
		return;
	std::string v;
	for (int i : shownColumns())
		v += (v.empty() ? "" : ",") + std::string(COLS[i].key);
	writePlayerSetting("observation-columns", v.empty() ? "none" : v);
}

// species shown: bit 1 norns, 2 grendels, 4 ettins (all at first)
unsigned int& shownSpecies() {
	static unsigned int bits = 7;
	static std::string readFor = "\x01";
	std::string dir = engine.currentworlddir.string();
	if (readFor != dir) {
		readFor = dir;
		const char* dev = devenv("OPENC2E_OBS_SPECIES");
		std::string v = dev ? dev : readPlayerSetting("observation-species");
		bits = v.empty() ? 7 : (unsigned int)atoi(v.c_str()) & 7;
	}
	return bits;
}

void ColumnPicker() {
	auto& cols = shownColumns();
	ImGui::TextDisabled("Tick the columns to show. Kept with this world.");
	bool changed = false;
	if (ImGui::BeginTable("picker", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerV)) {
		for (int g = 0; g < 4; g++)
			ImGui::TableSetupColumn(GROUPS[g]);
		ImGui::TableNextRow();
		for (int g = 0; g < 4; g++) {
			ImGui::TableNextColumn();
			ImGui::SeparatorText(GROUPS[g]);
			if (g == 0) {
				bool on = true;
				ImGui::BeginDisabled();
				ImGui::Checkbox("Name (always)", &on);
				ImGui::EndDisabled();
			}
			for (int i = 0; i < NCOLS; i++) {
				if (COLS[i].group != g)
					continue;
				auto it = std::find(cols.begin(), cols.end(), i);
				bool on = it != cols.end();
				if (ImGui::Checkbox(COLS[i].label, &on)) {
					if (on)
						cols.push_back(i);
					else
						cols.erase(it);
					changed = true;
				}
				if (COLS[i].tip[0] && ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("%s", COLS[i].tip);
			}
		}
		ImGui::EndTable();
	}
	ImGui::Separator();
	if (ImGui::Button("The usual columns")) {
		cols = usualColumns();
		changed = true;
	}
	ImGui::SameLine();
	ImGui::TextDisabled("(or right-click a heading)");
	if (changed) {
		// in the picker's own order, so ticked columns land in their group's place
		std::sort(cols.begin(), cols.end());
		saveColumns();
	}
}

std::string strainWords(const Disease::Strain* s) {
	std::string n = s->name(); // "a sneezing cold (strain A)"
	if (n.rfind("a ", 0) == 0)
		n = n.substr(2);
	if (size_t p = n.find(" (strain "); p != std::string::npos)
		n = n.substr(0, p) + " (" + n.substr(p + 9);
	return n; // "sneezing cold (A)"
}

std::string organWords(c2Creature* c, int i) {
	auto& organs = c->getOrgans();
	if (i < 0 || i >= (int)organs.size())
		return {};
	if (const KitGeneNote* note = KitNoteFor(organs[i]->getGene()); note && !note->caption.empty())
		return note->caption;
	return fmt::format("Organ {}", i + 1);
}

std::string nameOfMoniker(const std::string& mon) {
	if (mon.empty() || !world.history->hasMoniker(mon))
		return "?";
	auto& m = world.history->getMoniker(mon);
	return m.name.empty() ? mon : m.name;
}

// how wide the longest word of a text is, as the player sees it: a column of
// such texts can be no narrower
float longestWord(const std::string& text) {
	static std::map<std::string, float> known;
	static std::string knownFor;
	static float knownSize = 0;
	if (knownFor != UiLanguage::current() || knownSize != ImGui::GetFontSize() || known.size() > 5000)
		known.clear(), knownFor = UiLanguage::current(), knownSize = ImGui::GetFontSize();
	if (auto it = known.find(text); it != known.end())
		return it->second;
	const ImGui::TextAsIs asIs;
	float widest = 0;
	std::istringstream words(UiLanguage::shown(text, UiLanguage::windowName(ImGui::GetCurrentWindow())));
	for (std::string word; words >> word;)
		for (const std::string& part : BreakableParts(word))
			widest = std::max(widest, ImGui::CalcTextSize(ImGui::g_Mirrored ? PixelText::encode(PixelText::joined(PixelText::decode(part))).c_str() : part.c_str()).x);
	return known[text] = std::ceil(widest) + 1;
}

// the room for a list inside this window, at the widest the kit can be
// (ImGui's own limit: the game window, or the screen for a kit in a window of
// its own), beside a scrollbar
float widestList() {
	const ImGuiWindow* kit = ImGui::GetCurrentWindow()->RootWindow;
	const ImGuiStyle& style = ImGui::GetStyle();
	const auto& monitors = ImGui::GetPlatformIO().Monitors;
	const int monitor = kit->ViewportAllowPlatformMonitorExtend;
	const float most = monitor >= 0 && monitor < monitors.Size ? monitors[monitor].WorkSize.x : ImGui::GetMainViewport()->WorkSize.x;
	return most - (style.DisplaySafeAreaPadding.x + kit->WindowPadding.x) * 2 - style.ScrollbarSize - 2;
}

struct Row {
	std::shared_ptr<Agent> a;
	std::string name;
	std::string text[NCOLS];
	float num[NCOLS] = {}; // sort keys (and bar levels, 0-1)
	ImVec4 color[NCOLS] = {};
};

} // namespace

static void DetailsPage() {
	auto all = KitLivingCreatures();
	if (all.empty()) {
		ImGui::Dummy(ImVec2(360, 20));
		KitNote("No creatures in this world.");
		ImGui::Dummy(ImVec2(360, 20));
		return;
	}
	auto& cols = shownColumns();
	unsigned int& species = shownSpecies();
	// the species tick boxes, each with how many there are
	int count[3] = {};
	for (auto& a : all)
		count[std::clamp((int)a->genus, 1, 3) - 1]++;
	static const char* const kinds[3] = {"Norns", "Grendels", "Ettins"};
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Show");
	for (int k = 0; k < 3; k++) {
		ImGui::SameLine();
		bool on = species & (1u << k);
		if (ImGui::Checkbox(fmt::format("{} ({})##sp{}", kinds[k], count[k], k).c_str(), &on)) {
			species = on ? species | (1u << k) : species & ~(1u << k);
			if (!devenv("OPENC2E_OBS_SPECIES"))
				writePlayerSetting("observation-species", std::to_string(species));
		}
	}
	ImGui::SameLine(0, 24);
	static bool s_openPicker = devenv("OPENC2E_OBS_PICKER") != nullptr;
	bool clicked = ImGui::Button("Columns...");
	ImVec2 below(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2);
	if (clicked || s_openPicker) {
		s_openPicker = false;
		ImGui::OpenPopup("##columns");
	}
	ImGui::SetNextWindowPos(below, ImGuiCond_Appearing);
	if (ImGui::BeginPopup("##columns")) {
		ColumnPicker();
		ImGui::EndPopup();
	}
	std::vector<std::shared_ptr<Agent>> creatures;
	for (auto& a : all)
		if (species & (1u << (std::clamp((int)a->genus, 1, 3) - 1)))
			creatures.push_back(a);
	ImGui::TextDisabled("%d of %d creature%s shown. Click a row to select its creature; Go to look at them.", (int)creatures.size(), (int)all.size(), all.size() == 1 ? "" : "s");

	static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
	ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Sortable | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;
	float rowh = ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2;
	float maxh = std::min(rowh * 21 + 4, ImGui::GetIO().DisplaySize.y * 0.6f);
	ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, maxh));
	if (!ImGui::BeginChild("##creaturelist", ImVec2(0, 0), ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY))
		return ImGui::EndChild();

	auto shown = [&](const char* key) {
		int i = colIndex(key);
		return std::find(cols.begin(), cols.end(), i) != cols.end();
	};
	// generations and children, worked out once a frame only when shown
	std::map<std::string, int> depthMemo, children;
	std::function<int(const std::string&, int)> depth = [&](const std::string& mon, int guard) -> int {
		if (mon.empty() || guard > 30 || !world.history->hasMoniker(mon))
			return 0;
		if (auto it = depthMemo.find(mon); it != depthMemo.end())
			return it->second;
		monikerData& m = world.history->getMoniker(mon);
		int d = 1 + std::max(depth(m.mother, guard + 1), depth(m.father, guard + 1));
		return depthMemo[mon] = d;
	};
	if (shown("children") && world.history)
		for (auto& [mon, m] : world.history->all()) {
			if (!m.mother.empty())
				children[m.mother]++;
			if (!m.father.empty() && m.father != m.mother)
				children[m.father]++;
		}
	const ImVec4 dim = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	const ImVec4 ill(1, 0.62f, 0.3f, 1);

	std::vector<Row> rows;
	for (auto& a : creatures) {
		Row r;
		r.a = a;
		r.name = KitCreatureName(a.get());
		for (auto& c : r.color)
			c = text;
		c2Creature* c = KitC2Of(a.get());
		monikerData* m = KitRecordsOf(a.get());
		std::string mon = m ? m->getMonikerName() : std::string();
		auto set = [&](const char* key, std::string t, float n, const ImVec4* col = nullptr) {
			int i = colIndex(key);
			r.text[i] = std::move(t);
			r.num[i] = n;
			if (col)
				r.color[i] = *col;
		};
		set("sex", c && c->isFemale() ? "female" : "male", c && c->isFemale() ? 0 : 1);
		set("species", KitSpeciesWord(a.get()), (float)a->genus);
		int st = c ? (int)c->getStage() : -1;
		set("stage", st >= 0 && st < 7 ? stages[st] : "?", (float)st);
		if (m) {
			unsigned int t = KitAgeTicks(*m);
			set("age", (m->bornknown ? "" : "over ") + KitAgeText(t, false), (float)t);
		}
		set("where", KitWhere(a.get()), 0);
		if (shown("doing"))
			set("doing", DescribeCreatureActivity(a.get()), 0);
		if (c) {
			bool unc = c->isUnconscious(), asleep = c->isAsleep();
			set("sleep", unc ? "unconscious" : asleep ? "asleep" : "awake", unc ? 2.0f : asleep ? 1.0f : 0.0f, unc ? &ill : asleep ? &dim : nullptr);
			int weakest = -1;
			float h = KitOrganHealth(c, nullptr, nullptr, &weakest);
			set("health", fmt::format("{:.0f}%", h * 100), h);
			set("weakest", organWords(c, weakest), (float)weakest);
			// ailments (Caitlin, 2026-12-04: "illness" became "ailment"):
			// starvation and dehydration with hunger or thirst at the full,
			// and drowning from a fifth of the way, as suffocating kills and
			// would not top the strongest-need column in time; then illness
			// (Disease.h)
			std::string now;
			float nowN = 0;
			auto ail = [&](bool on, const char* word, float weight) {
				if (on)
					now += (now.empty() ? "" : ", ") + std::string(word), nowN += weight;
			};
			// unconscious first (Plague Bunni, 2026-12-17: the notices say
			// so, but they fill up with the ill)
			ail(c->isUnconscious(), "unconscious", 5);
			// Drowning only in the water (Plague Bunni, 2026-12-17:
			// "drowning" for norns not drowning); out of it, short of breath.
			// An amphibian on land dries out instead (Drying.h), read from
			// its dryness: its Suffocation stays at nothing (2026-12-18)
			if (c->breathesWater())
				ail(c->dryness >= 0.2f, "drying out", 4);
			else
				ail(c->getDrive(14) >= 51, c->headUnderWater() || Drying::inWater(a.get()) ? "drowning" : "short of breath", 4);
			ail(c->getDrive(2) >= 254, "starvation", 3);
			ail(c->getDrive(15) >= 254, "dehydrated", 3);
			if (!mon.empty() && !Disease::strains().empty()) {
				std::string what = now;
				float n = nowN;
				if (a->genus == 2) {
					if (const Disease::Strain* s = Disease::strain(Disease::carriedBy(mon)))
						what += (what.empty() ? "" : ", ") + ("carries " + strainWords(s)), n += 0.5f;
				} else
					for (auto& i : Disease::illnessesOf(mon))
						if (const Disease::Strain* s = Disease::strain(i.strain))
							what += (what.empty() ? "" : ", ") + strainWords(s), n += 1;
				set("ill", what.empty() ? "well" : what, n, what.empty() || n < 1 ? &dim : &ill);
				std::string immune;
				if (a->genus != 2)
					for (auto& s : Disease::strains())
						if (c->getChemical((unsigned char)(240 + s.antigen)) >= 60)
							immune += (immune.empty() ? "" : ", ") + strainWords(&s);
				set("immune", immune, (float)immune.size());
			} else
				set("ill", now.empty() ? "well" : now, nowN, now.empty() ? &dim : &ill);
			// pregnant: since the story's last "pregnant" line
			if (c->getPregnant()) {
				unsigned int since = 0;
				if (m)
					for (auto& e : m->story)
						if (e.kind == storyEntry::pregnant)
							since = e.tick;
				unsigned int t = since && world.worldtickcount > since ? world.worldtickcount - since : 0;
				set("preg", !since ? "yes" : t < 3600 ? "yes, just now" : "yes, " + KitAgeText(t, false), 1 + t / 1e9f);
			}
			int words = 0;
			for (unsigned char v : c->vocab)
				if (v >= WORD_KNOWN)
					words++;
			set("words", std::to_string(words), (float)words);
			int strongest = 0;
			for (int d = 0; d < 17; d++) {
				float lv = c->getDrive(d) / 255.0f;
				set(fmt::format("d{}", d).c_str(), fmt::format("{:.0f}%", lv * 100), lv);
				if (c->getDrive(d) > c->getDrive(strongest))
					strongest = d;
			}
			float sl = c->getDrive(strongest) / 255.0f;
			set("need", sl < 0.1f ? "none" : fmt::format("{} {:.0f}%", NEED_WORDS[strongest], sl * 100), sl, sl < 0.1f ? &dim : nullptr);
			float content = -1;
			if (c->getMind())
				content = c->getMind()->contentment();
			if (content < 0) {
				std::array<int, 17> d;
				for (int i = 0; i < 17; i++)
					d[i] = c->getDrive(i);
				std::sort(d.begin(), d.end(), std::greater<int>());
				content = 1.0f - (d[0] + d[1] + d[2]) / (3 * 255.0f);
			}
			content = std::clamp(content, 0.0f, 1.0f);
			static const ImVec4 moodCol[4] = {ImVec4(0.45f, 0.8f, 0.45f, 1), ImVec4(0.85f, 0.85f, 0.85f, 1), ImVec4(0.95f, 0.75f, 0.3f, 1), ImVec4(0.95f, 0.4f, 0.3f, 1)};
			int mi = content > 0.75f ? 0 : content > 0.5f ? 1 : content > 0.3f ? 2 : 3;
			static const char* const moodWord[4] = {"content", "all right", "uneasy", "unhappy"};
			set("mood", moodWord[mi], content, &moodCol[mi]);
		}
		if (m) {
			if (shown("gen")) {
				int g = std::max(0, depth(mon, 0) - 1);
				set("gen", std::to_string(g), (float)g);
			}
			if (m->mother.empty() && m->father.empty())
				set("parents", "none", 0, &dim);
			else if (m->mother == m->father)
				set("parents", nameOfMoniker(m->mother), 0);
			else
				set("parents", nameOfMoniker(m->mother) + " and " + nameOfMoniker(m->father), 0);
			if (shown("children"))
				set("children", std::to_string(children[mon]), (float)children[mon]);
		}
		rows.push_back(std::move(r));
	}
	// The text columns keep the widest they have been lately: fitting each
	// frame's text made the whole kit jump wider and narrower whenever a
	// creature's "Doing" or "Where" changed (owner, 2026-11-29, a player's
	// recording on Windows). Kept for as long as the kit was open, the width
	// only ever grew, by whoever once had the most ailments (Bunni's report,
	// 2026-12-23); so a column whose widest text has been gone for
	// WIDTH_HELD seconds comes back to the widest it has had in that time.
	// (developer aid: OPENC2E_OBS_WIDTH prints a column's changes of width)
	const double WIDTH_HELD = 20.0;
	static KeptWidth s_nameW, s_width[NCOLS], s_least[NCOLS];
	static int s_lastFrame = -10;
	if (ImGui::GetFrameCount() > s_lastFrame + 1) { // (opened again: it fits afresh)
		s_nameW = KeptWidth();
		std::fill(std::begin(s_width), std::end(s_width), KeptWidth());
		std::fill(std::begin(s_least), std::end(s_least), KeptWidth());
	}
	s_lastFrame = ImGui::GetFrameCount();
	const float arrow = ImGui::GetFontSize() + ImGui::GetStyle().ItemInnerSpacing.x; // (room for the sort arrow)
	const double now = ImGui::GetTime();
	float nameNow = ImGui::CalcTextSize("Name").x + arrow, widthNow[NCOLS] = {};
	for (int i : cols)
		widthNow[i] = COLS[i].kind == BAR ? UiLanguage::room(56, {COLS[i].head}, arrow) : ImGui::CalcTextSize(COLS[i].head).x + arrow;
	for (auto& r : rows) {
		nameNow = std::max(nameNow, ImGui::CalcTextSize(r.name.c_str()).x);
		for (int i : cols)
			if (COLS[i].kind != BAR)
				widthNow[i] = std::max(widthNow[i], ImGui::CalcTextSize(r.text[i].c_str()).x);
	}
	s_nameW.fit(nameNow, now, WIDTH_HELD);
	for (int i : cols) {
		static const bool watch = devenv("OPENC2E_OBS_WIDTH") != nullptr;
		const float was = s_width[i].width;
		s_width[i].fit(widthNow[i], now, WIDTH_HELD);
		if (watch && s_width[i].width != was)
			fmt::print("* OBSERVATION width {} {:.0f} -> {:.0f}\n", COLS[i].key, was, s_width[i].width);
	}
	// When the list is wider than the kit can be, its last columns are past
	// the edge, out of sight. So its long texts wrap then, no more of them
	// than need to: in the other languages only, as the English is to stay
	// as it was.
	std::vector<float> width;
	for (int i : cols)
		width.push_back(s_width[i].width);
	std::vector<bool> wraps(cols.size(), false);
	if (UiLanguage::current() != "en") {
		const float around = ImGui::GetStyle().CellPadding.x * 2 + 1; // (each column's, and its line)
		const float room = widestList() - around * (2 + cols.size()) - s_nameW.width - ImGui::CalcTextSize("Go").x - ImGui::GetStyle().FramePadding.x * 2;
		float all = 0;
		for (float w : width)
			all += w;
		if (all > room) {
			std::vector<float> least;
			for (size_t n = 0; n < cols.size(); n++) {
				const int i = cols[n];
				float word = COLS[i].kind == BAR ? width[n] : ImGui::CalcTextSize(COLS[i].head).x + arrow;
				if (COLS[i].kind != BAR)
					for (auto& r : rows)
						word = std::max(word, longestWord(r.text[i]));
				s_least[i].fit(word, now, WIDTH_HELD);
				least.push_back(s_least[i].width);
			}
			narrowTo(room, width, least);
			for (size_t n = 0; n < cols.size(); n++) {
				wraps[n] = width[n] < s_width[cols[n]].width;
				width[n] = std::floor(width[n]);
			}
		}
	}
	if (!ImGui::BeginTable("creatures", 2 + (int)cols.size(), flags)) {
		ImGui::EndChild();
		return;
	}
	// Go first, where the eye starts along a row (owner, 2026-12-01)
	// (developer aid: OPENC2E_OBS_SORT=key sorts by that column first, highest first)
	static const char* devSort = devenv("OPENC2E_OBS_SORT");
	ImGui::TableSetupColumn("", ImGuiTableColumnFlags_NoSort, 0, 1000);
	ImGui::TableSetupColumn("Name", (devSort ? 0 : ImGuiTableColumnFlags_DefaultSort) | ImGuiTableColumnFlags_WidthFixed, s_nameW.width, 1001);
	for (size_t n = 0; n < cols.size(); n++) {
		const int i = cols[n];
		ImGui::TableSetupColumn(COLS[i].head, ImGuiTableColumnFlags_WidthFixed | (devSort && std::string(devSort) == COLS[i].key ? ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_PreferSortDescending : 0), width[n], (ImGuiID)i);
	}
	ImGui::TableSetupScrollFreeze(0, 1);
	// the headings, each with its hover; a right-click opens the picker
	ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
	for (int n = 0; n < 2 + (int)cols.size(); n++) {
		if (!ImGui::TableSetColumnIndex(n))
			continue;
		ImGui::TableHeader(ImGui::TableGetColumnName(n));
		if (n >= 2 && ImGui::IsItemHovered()) {
			const ColDef& d = COLS[cols[n - 2]];
			if (d.tip[0])
				ImGuiUtils::SetTooltip("%s", d.tip);
			else if (d.drive >= 0)
				ImGuiUtils::SetTooltip("Their %s", NEED_WORDS[d.drive]);
		}
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
			ImGui::OpenPopup("##columns2");
	}
	if (ImGui::BeginPopup("##columns2")) {
		ColumnPicker();
		ImGui::EndPopup();
	}
	if (ImGuiTableSortSpecs* sort = ImGui::TableGetSortSpecs()) {
		if (sort->SpecsCount > 0) {
			auto& sp = sort->Specs[0];
			bool asc = sp.SortDirection == ImGuiSortDirection_Ascending;
			int i = sp.ColumnUserID < (ImGuiID)NCOLS ? (int)sp.ColumnUserID : -1;
			bool byText = i >= 0 && COLS[i].kind == WORDS;
			std::stable_sort(rows.begin(), rows.end(), [&](const Row& x, const Row& y) {
				if (i < 0)
					return asc ? x.name < y.name : y.name < x.name;
				if (byText ? x.text[i] == y.text[i] : x.num[i] == y.num[i]) {
					// a stage ties by age, everything else by name
					if (i == colIndex("stage") && x.num[colIndex("age")] != y.num[colIndex("age")])
						return asc ? x.num[colIndex("age")] < y.num[colIndex("age")] : x.num[colIndex("age")] > y.num[colIndex("age")];
					return x.name < y.name;
				}
				bool less = byText ? x.text[i] < y.text[i] : x.num[i] < y.num[i];
				return asc ? less : !less;
			});
		}
	}
	for (auto& r : rows) {
		ImGui::PushID(r.a.get());
		ImGui::TableNextRow();
		// (the button comes before the row's Selectable, so it keeps its
		// clicks: the first item under the mouse takes them)
		ImGui::TableNextColumn();
		if (ImGui::SmallButton("Go"))
			KitGoTo(r.a);
		ImGui::TableNextColumn();
		bool selected = world.selectedcreature.get() == r.a.get();
		float high = 0; // (a row of more than one line is lit all the way down)
		for (size_t n = 0; n < cols.size(); n++)
			if (wraps[n])
				high = std::max(high, ImGui::CalcTextSize(r.text[cols[n]].c_str(), nullptr, false, width[n]).y);
		if (ImGui::Selectable(r.name.c_str(), selected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, ImVec2(0, high > ImGui::GetTextLineHeight() + 1 ? high : 0)))
			world.selectCreature(r.a);
		for (size_t n = 0; n < cols.size(); n++) {
			const int i = cols[n];
			ImGui::TableNextColumn();
			if (COLS[i].kind == BAR) {
				if (r.text[i].empty())
					continue;
				float lv = r.num[i];
				// health and mood: green when high; needs: red when high
				bool good = COLS[i].drive < 0;
				float bad = good ? 1 - lv : lv;
				ImVec4 col = bad < 0.25f ? ImVec4(0.3f, 0.8f, 0.3f, 1) : bad < 0.6f ? ImVec4(0.9f, 0.7f, 0.2f, 1) : ImVec4(0.9f, 0.3f, 0.2f, 1);
				ImGui::PushStyleColor(ImGuiCol_PlotHistogram, col);
				ImGui::ProgressBar(lv, ImVec2(56, 0), r.text[i].c_str());
				ImGui::PopStyleColor();
				if (ImGui::IsItemHovered() && COLS[i].key == std::string("mood"))
					ImGuiUtils::SetTooltip("%s (%.0f%%)", r.text[i].c_str(), lv * 100);
			} else {
				ImGui::PushStyleColor(ImGuiCol_Text, r.color[i]);
				if (wraps[n])
					ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width[n]);
				ImGui::TextUnformatted(r.text[i].c_str());
				if (wraps[n])
					ImGui::PopTextWrapPos();
				ImGui::PopStyleColor();
			}
		}
		ImGui::PopID();
	}
	ImGui::EndTable();
	// room for the list's scrollbar beside the table, when it has one (its
	// width is not counted when the list fits itself to the table; the last
	// column was cut off, owner 2026-11-13; kept always, it left a gap
	// beside a short list)
	if (ImGui::GetScrollMaxY() > 0) {
		ImGui::SameLine(0, 0);
		ImGui::Dummy(ImVec2(ImGui::GetStyle().ScrollbarSize + 2, 1));
	}
	ImGui::EndChild();
}

// ---- Alarms -----------------------------------------------------------------------

struct Alarm {
	std::string who = "*"; // a creature's name, or * for any creature
	int chem = 99;
	bool above = false; // false: below
	int level = 50;
	bool on = true;
	std::map<Agent*, bool> tripped; // per creature: gone off, until it comes back
};

struct AlarmEvent {
	std::string text, when;
	AgentRef who;
	double shownAt = 0;
};

static std::vector<Alarm> s_alarms;
static std::deque<AlarmEvent> s_log;
static unsigned int s_lastCheck = 0;

void KitAlarmsReadLine(const char* line) {
	// who|chem|above|level|on (names cannot hold '|')
	std::string l = line;
	std::vector<std::string> f;
	size_t pos = 0;
	while (true) {
		size_t bar = l.find('|', pos);
		f.push_back(l.substr(pos, bar - pos));
		if (bar == std::string::npos)
			break;
		pos = bar + 1;
	}
	if (f.size() < 5)
		return;
	Alarm a;
	a.who = f[0].empty() ? "*" : f[0];
	a.chem = std::clamp(std::atoi(f[1].c_str()), 1, 255);
	a.above = std::atoi(f[2].c_str()) != 0;
	a.level = std::clamp(std::atoi(f[3].c_str()), 0, 255);
	a.on = std::atoi(f[4].c_str()) != 0;
	s_alarms.push_back(a);
}

void KitAlarmsWrite(ImGuiTextBuffer* buf) {
	for (auto& a : s_alarms)
		buf->appendf("Alarm=%s|%d|%d|%d|%d\n", a.who.c_str(), a.chem, a.above ? 1 : 0, a.level, a.on ? 1 : 0);
}

static std::string chemName(int i) {
	const auto& n = KitChemicalNames();
	return (i >= 0 && i < (int)n.size()) ? n[i] : fmt::format("<{}>", i);
}

void KitAlarmsTick() {
	// developer aid: OPENC2E_TEST_ALARM="who|chem|above|level|on" adds one
	static bool testAlarm = true;
	if (testAlarm) {
		testAlarm = false;
		if (const char* t = devenv("OPENC2E_TEST_ALARM"))
			KitAlarmsReadLine(t);
	}
	if (s_alarms.empty() || world.tickcount - s_lastCheck < 10)
		return;
	s_lastCheck = world.tickcount;
	auto creatures = KitLivingCreatures();
	for (auto& al : s_alarms) {
		if (!al.on)
			continue;
		for (auto& a : creatures) {
			std::string name = KitCreatureName(a.get());
			if (al.who != "*" && al.who != name)
				continue;
			c2Creature* c = KitC2Of(a.get());
			if (!c)
				continue;
			int v = c->getChemical((unsigned char)al.chem);
			bool cond = al.above ? v > al.level : v < al.level;
			bool& tripped = al.tripped[a.get()];
			if (cond && !tripped) {
				tripped = true;
				Achievements::note("keeping_watch", world.history->findMoniker(AgentRef(a.get())));
				AlarmEvent e;
				e.text = fmt::format("{}: {} {} {} ({})", name, chemName(al.chem), al.above ? "above" : "below", al.level, v);
				e.when = KitDateText(world.worldtickcount);
				e.who = AgentRef(a);
				e.shownAt = ImGui::GetTime();
				s_log.push_front(e);
				if (s_log.size() > 50)
					s_log.pop_back();
			} else if (!cond) {
				tripped = false;
			}
		}
	}
	// a note over the world for each new alarm (10 seconds)
	double now = ImGui::GetTime();
	int shown = 0;
	for (auto& e : s_log) {
		if (now - e.shownAt > 10 || shown >= 3)
			continue;
		ImGuiIO& io = ImGui::GetIO();
		ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(io.DisplaySize.x - 16, io.DisplaySize.y - 60 - shown * 64), ImGuiCond_Always, ImVec2(1, 1));
		ImGui::SetNextWindowBgAlpha(0.92f);
		ImGuiUtils::KeepInGameWindow();
		std::string id = fmt::format("##alarm{}", (const void*)&e);
		if (ImGui::Begin(id.c_str(), nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
			ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), "Alarm");
			ImGui::SameLine();
			ImGui::TextUnformatted(e.text.c_str());
			if (auto sp = e.who.lock()) {
				if (ImGui::SmallButton("Go to them"))
					KitGoTo(sp);
				ImGui::SameLine();
			}
			if (ImGui::SmallButton("Dismiss"))
				e.shownAt = -100;
		}
		ImGui::End();
		shown++;
	}
}

static void AlarmsPage() {
	KitNoteColored(ImGui::GetStyle().Colors[ImGuiCol_Text], "An alarm goes off when a chemical in a creature passes a level, and again after it has come back. Alarms are checked while the kit is closed, too.");
	const auto& groups = KitChemicalGroups();
	int remove = -1;
	if (ImGui::BeginTable("alarms", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
		ImGui::TableSetupColumn("On");
		const float arrow = ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2 + 2; // (a drop-down's, beside its words)
		ImGui::TableSetupColumn("Creature", 0, UiLanguage::room(140, {"any creature"}, arrow));
		ImGui::TableSetupColumn("Chemical", 0, 170);
		ImGui::TableSetupColumn("", 0, UiLanguage::room(80, {"below", "above"}, arrow));
		ImGui::TableSetupColumn("Level", 0, 140);
		ImGui::TableSetupColumn("");
		ImGui::TableHeadersRow();
		auto creatures = KitLivingCreatures();
		for (size_t i = 0; i < s_alarms.size(); i++) {
			auto& al = s_alarms[i];
			bool changed = false;
			ImGui::PushID((int)i);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			changed |= ImGui::Checkbox("##on", &al.on);
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-1);
			if (ImGui::BeginCombo("##who", al.who == "*" ? "any creature" : al.who.c_str())) {
				if (ImGui::Selectable("any creature", al.who == "*"))
					al.who = "*", changed = true;
				for (auto& a : creatures) {
					std::string n = KitCreatureName(a.get());
					if (n.find('|') != std::string::npos)
						continue;
					if (ImGui::Selectable(n.c_str(), al.who == n))
						al.who = n, changed = true;
				}
				ImGui::EndCombo();
			}
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-1);
			if (ImGui::BeginCombo("##chem", fmt::format("{} {}", al.chem, chemName(al.chem)).c_str(), ImGuiComboFlags_HeightLarge)) {
				for (auto& g : groups) {
					if (g.first == "All")
						continue;
					ImGui::SeparatorText(g.first.c_str());
					for (int ch : g.second)
						if (ImGui::Selectable(fmt::format("{} {}##{}{}", ch, chemName(ch), g.first, ch).c_str(), ch == al.chem))
							al.chem = ch, changed = true;
				}
				ImGui::SeparatorText("All");
				for (int ch = 1; ch < 256; ch++)
					if (ImGui::Selectable(fmt::format("{} {}##all{}", ch, chemName(ch), ch).c_str(), ch == al.chem))
						al.chem = ch, changed = true;
				ImGui::EndCombo();
			}
			ImGui::TableNextColumn();
			int dir = al.above ? 1 : 0;
			ImGui::SetNextItemWidth(-1);
			if (ImGui::Combo("##dir", &dir, "below\0above\0"))
				al.above = dir == 1, changed = true;
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-1);
			changed |= ImGui::SliderInt("##level", &al.level, 0, 255);
			ImGui::TableNextColumn();
			if (ImGui::SmallButton("Remove"))
				remove = (int)i;
			if (changed) {
				al.tripped.clear();
				ImGui::MarkIniSettingsDirty();
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (remove >= 0) {
		s_alarms.erase(s_alarms.begin() + remove);
		ImGui::MarkIniSettingsDirty();
	}
	if (ImGui::Button("Add an alarm")) {
		Alarm a; // any creature, ATP below 50
		s_alarms.push_back(a);
		ImGui::MarkIniSettingsDirty();
	}
	ImGui::SeparatorText("Gone off");
	if (s_log.empty())
		ImGui::TextDisabled("Nothing yet.");
	for (size_t i = 0; i < s_log.size() && i < 20; i++) {
		auto& e = s_log[i];
		ImGui::PushID((int)i);
		ImGui::TextDisabled("%s", e.when.c_str());
		ImGui::SameLine();
		ImGui::TextUnformatted(e.text.c_str());
		if (auto sp = e.who.lock()) {
			ImGui::SameLine();
			if (ImGui::SmallButton("Go"))
				KitGoTo(sp);
		}
		ImGui::PopID();
	}
}

void DrawObservationKit() {
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Details")) {
			DetailsPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Popularity")) {
			PopularityPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Alarms")) {
			AlarmsPage();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
