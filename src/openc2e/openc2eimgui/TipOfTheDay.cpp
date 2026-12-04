// A tip of the day (owner, 2026-12-03: "a 'Message of the Day' popup at
// launch (which can be turned off, both in the popup and in the
// Preferences) to give tips on game features"; the mockup chosen: centred
// near the top, with Previous and Next; the original game's secrets in too,
// as far as the help tells them).
//
// The tips are data/help/tips.txt (built in; its header describes the
// lines). A few seconds after a world opens, once a launch, one is shown:
// first any not yet seen that a recent version brought (its "new" field, this
// version or the one before), else the next not yet seen in the file's order;
// when every tip has been seen they start again. Which tips have been seen
// ("tips-seen", their ids) and whether to show one at launch
// ("tips-at-launch") belong to this computer, not a world
// (CreatureSpeech.cpp machineSetting). Help > Tip of the Day opens it any
// time; File > Preferences > Display has the setting too.

#include "TipOfTheDay.h"

#include "C2Kits.h"
#include "EmbeddedFiles.h"
#include "Engine.h"
#include "HelpWindow.h"
#include "ImGuiUtils.h"
#include "Weather.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Disease.h"
#include "creatures/Kinds.h"
#include "creatures/Language.h"
#include "creatures/Lightning.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <imgui.h>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace Openc2eImgui {

const char* ZeeturesVersion(); // (C2ToolBar.cpp)

namespace {

struct Tip {
	std::string id, text, help, kit, page, needs, newIn;
};

std::string trim(const std::string& s) {
	size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

const std::vector<Tip>& tips() {
	static std::vector<Tip> all;
	static bool read = false;
	if (read)
		return all;
	read = true;
	auto bytes = EmbeddedFile("tips.txt");
	std::istringstream in(std::string(bytes.begin(), bytes.end()));
	for (std::string line; std::getline(in, line);) {
		if (line.empty() || line[0] == '*' || line[0] == '#')
			continue;
		std::vector<std::string> f;
		size_t at = 0;
		for (;;) {
			size_t bar = line.find('|', at);
			f.push_back(trim(line.substr(at, bar == std::string::npos ? std::string::npos : bar - at)));
			if (bar == std::string::npos)
				break;
			at = bar + 1;
		}
		if (f.size() < 2 || f[0].empty() || f[1].empty())
			continue;
		f.resize(6);
		Tip t{f[0], f[1], f[2], "", "", f[4], f[5]};
		if (size_t c = f[3].find(':'); c != std::string::npos)
			t.kit = trim(f[3].substr(0, c)), t.page = trim(f[3].substr(c + 1));
		all.push_back(t);
	}
	return all;
}

// a setting a tip depends on: whether it is on, its tick box, and where
struct Need {
	const char* key;
	const char* label;
	const char* tab;
};
const Need kNeeds[] = {
	{"baby-words", "Babies say their first words", "Creatures"},
	{"language", "Creatures learn to talk as children do", "Creatures"},
	{"weather", "Zeetures weather", "World"},
	{"personalities", "Grendel and ettin personalities", "World"},
	{"object-tooltips", "Tooltips for objects", "Display"},
	{"organ-harm", "Illness can damage organs, as in Creatures 2", "World"},
	{"strange-lightning", "Lightning has strange effects", "World"},
};

bool needOn(const std::string& key) {
	if (key == "baby-words")
		return babyWords();
	if (key == "language")
		return Language::experimental();
	if (key == "weather")
		return Weather::on();
	if (key == "personalities")
		return Kinds::personalities();
	if (key == "object-tooltips")
		return readPlayerSetting("object-tooltips") == "1";
	if (key == "organ-harm")
		return Disease::organHarm();
	if (key == "strange-lightning")
		return Lightning::strange();
	return true;
}

// "0.62.4" -> 62 (the minor version: what "new" is measured in)
int minorOf(const std::string& v) {
	int major = 0, minor = 0;
	return sscanf(v.c_str(), "%d.%d", &major, &minor) == 2 ? major * 1000 + minor : -1;
}

// new in this version or the one before
bool recent(const Tip& t) {
	const int now = minorOf(ZeeturesVersion()), was = minorOf(t.newIn);
	return was >= 0 && now >= 0 && now - was <= 1 && now >= was;
}

std::set<std::string> seen() {
	std::set<std::string> s;
	std::istringstream in(readPlayerSetting("tips-seen"));
	for (std::string id; std::getline(in, id, ',');)
		if (!id.empty())
			s.insert(id);
	return s;
}

void markSeen(const std::string& id) {
	std::set<std::string> s = seen();
	if (!s.insert(id).second)
		return;
	std::string out;
	for (auto& i : s)
		out += (out.empty() ? "" : ",") + i;
	writePlayerSetting("tips-seen", out);
}

// the tip to show at launch
int pick() {
	const auto& all = tips();
	std::set<std::string> s = seen();
	for (size_t i = 0; i < all.size(); i++)
		if (recent(all[i]) && !s.count(all[i].id))
			return (int)i;
	for (size_t i = 0; i < all.size(); i++)
		if (!s.count(all[i].id))
			return (int)i;
	// every one seen: round again
	writePlayerSetting("tips-seen", "");
	return 0;
}

bool s_open = false;
int s_tip = 0;

} // namespace

bool TipsAtLaunch() {
	return readPlayerSetting("tips-at-launch") != "0";
}

void SetTipsAtLaunch(bool on) {
	writePlayerSetting("tips-at-launch", on ? "1" : "0");
}

void OpenTipOfTheDay() {
	if (tips().empty())
		return;
	if (!s_open)
		s_tip = pick();
	s_open = true;
	markSeen(tips()[s_tip].id);
}

void DrawTipOfTheDay() {
	const auto& all = tips();
	if (all.empty())
		return;
	// at launch: once, a few seconds after a world opens (not in headless
	// test runs; developer aid: OPENC2E_TIP_SHOW="id" shows that tip at once)
	static bool launched = false;
	static int framesInWorld = 0;
	if (!launched) {
		if (const char* id = devenv("OPENC2E_TIP_SHOW")) {
			launched = true;
			for (size_t i = 0; i < all.size(); i++)
				if (all[i].id == id)
					s_tip = (int)i, s_open = true;
		} else if (devenv("OPENC2E_TEST_QUIT_AFTER_TICKS") || devenv("OPENC2E_SNAPSHOTS") || devenv("OPENC2E_OPEN_KITS")) {
			launched = true;
		} else if (world.map && !engine.currentworlddir.empty() && ++framesInWorld > 180) {
			launched = true;
			if (TipsAtLaunch())
				OpenTipOfTheDay();
		}
	}
	if (!s_open)
		return;
	s_tip = std::clamp(s_tip, 0, (int)all.size() - 1);
	const Tip& t = all[s_tip];
	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->WorkPos + ImVec2(vp->WorkSize.x * 0.5f, 110), ImGuiCond_Appearing, ImVec2(0.5f, 0));
	ImGui::SetNextWindowSizeConstraints(ImVec2(460, 0), ImVec2(460, FLT_MAX));
	if (!ImGui::Begin("Tip of the Day", &s_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return;
	}
	const ImVec4 gold(1.0f, 0.88f, 0.55f, 1);
	ImGui::TextColored(gold, "Did you know?");
	ImGui::SameLine();
	ImGui::TextDisabled("Tip %d of %d", s_tip + 1, (int)all.size());
	if (recent(t)) {
		ImGui::SameLine();
		const ImVec4 badge(0.45f, 0.33f, 0.10f, 1);
		ImGui::PushStyleColor(ImGuiCol_Button, badge);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, badge);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, badge);
		ImGui::SmallButton(("New in " + t.newIn).c_str());
		ImGui::PopStyleColor(3);
	}
	ImGui::Spacing();
	ImGui::PushTextWrapPos(0.0f); // (to the window's right edge, where Next ends: owner, 2026-12-04, no gap above the buttons)
	ImGui::TextUnformatted(t.text.c_str());
	if (!t.needs.empty() && !needOn(t.needs))
		for (const Need& n : kNeeds)
			if (t.needs == n.key)
				ImGui::TextDisabled("Turned off now: tick \"%s\" in File > Preferences > %s.", n.label, n.tab);
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	if (!t.kit.empty()) {
		if (ImGui::Button("Show me"))
			OpenC2KitAt(t.kit.c_str(), t.page.c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Opens it");
		ImGui::SameLine();
	}
	if (!t.help.empty() && ImGui::Button("Tell me more"))
		OpenHelpTopic(t.help);
	const float navW = ImGui::CalcTextSize("Previous").x + ImGui::CalcTextSize("Next").x + ImGui::GetStyle().FramePadding.x * 4 + ImGui::GetStyle().ItemSpacing.x;
	ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - navW);
	if (ImGui::Button("Previous"))
		s_tip = (s_tip + (int)all.size() - 1) % (int)all.size();
	ImGui::SameLine();
	if (ImGui::Button("Next")) {
		s_tip = (s_tip + 1) % (int)all.size();
		markSeen(all[s_tip].id);
	}
	ImGui::Separator();
	bool atLaunch = TipsAtLaunch();
	if (ImGui::Checkbox("Show a tip when Zeetures starts", &atLaunch))
		SetTipsAtLaunch(atLaunch);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Also in File > Preferences > Display. Help > Tip of the Day shows one any time.");
	ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize("Close").x - ImGui::GetStyle().FramePadding.x * 2);
	if (ImGui::Button("Close"))
		s_open = false;
	ImGui::End();
}

} // namespace Openc2eImgui
