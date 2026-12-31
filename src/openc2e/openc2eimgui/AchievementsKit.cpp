// The Achievements Kit (owner, 2026-12-14; creatures/Achievements.h): every
// achievement, by category, with what this world has earned (when, and by
// whom) on one page and what the player has earned in any world on the
// other. Secrets show only a hint until earned. Its button is the first in
// the toolbar's Special band; a click on an achievement's notice opens it
// there. Player text: British spelling.

#include "Agent.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "Engine.h"
#include "SoundManager.h"
#include "World.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "historyManager.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <vector>

namespace Openc2eImgui {

namespace {

int s_category = -1; // -1: all
bool s_showEarned = true, s_showNotYet = true, s_showSecrets = true;
std::string s_scrollTo; // an achievement to bring into view (its notice clicked)
double s_chimeAt = -1; // when the chime began (ImGui time), or -1

// the order they are listed in (late, 2026-12-29: "by newest/by time that
// you got it"), kept as "achievements-sort"
enum Order { BY_KIND, NEWEST, OLDEST };
const char* const ORDERS[] = {"By kind", "Newest first", "Oldest first"};
int order() {
	return std::clamp(atoi(readPlayerSetting("achievements-sort").c_str()), (int)BY_KIND, (int)OLDEST);
}

const ImU32 GOLD = IM_COL32(222, 178, 64, 255), GOLD_DARK = IM_COL32(120, 92, 30, 255);
const ImU32 GREY = IM_COL32(80, 80, 86, 255);
const ImVec4 GOLD_TEXT(0.90f, 0.72f, 0.28f, 1);
const ImVec4 LINK(0.47f, 0.67f, 0.90f, 1);

// its badge, a circle 18 px across at the cursor: gold with a star
// (earned), gold with a tick (found already true), grey with "?" (a secret),
// or an empty ring (not yet)
void badge(int kind) {
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float r = 8;
	ImVec2 c(p.x + r + 1, p.y + r + 2);
	if (kind == 0 || kind == 1) {
		dl->AddCircleFilled(c, r, GOLD, 20);
		dl->AddCircle(c, r, GOLD_DARK, 20, 1.5f);
		if (kind == 0) {
			ImVec2 pts[10];
			for (int k = 0; k < 10; k++) {
				float a = -1.5708f + 3.14159f * k / 5.0f, rr = k % 2 == 0 ? 5.5f : 2.3f;
				pts[k] = ImVec2(c.x + std::cos(a) * rr, c.y + std::sin(a) * rr + 0.5f);
			}
			dl->AddConcavePolyFilled(pts, 10, IM_COL32(255, 248, 210, 255));
		} else {
			dl->AddLine(ImVec2(c.x - 3.5f, c.y), ImVec2(c.x - 1, c.y + 3), IM_COL32(70, 50, 10, 255), 2);
			dl->AddLine(ImVec2(c.x - 1, c.y + 3), ImVec2(c.x + 4, c.y - 3.5f), IM_COL32(70, 50, 10, 255), 2);
		}
	} else if (kind == 2) {
		dl->AddCircleFilled(c, r, GREY, 24);
		ImVec2 ts = ImGui::CalcTextSize("?");
		dl->AddText(ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), IM_COL32(180, 180, 180, 255), "?");
	} else {
		dl->AddCircle(c, r - 1, GREY, 20, 1.5f);
	}
	ImGui::Dummy(ImVec2(2 * r + 2, 2 * r + 4));
}

std::shared_ptr<Agent> bodyOf(const std::string& mon) {
	if (mon.empty() || !world.history || !world.history->hasMoniker(mon))
		return nullptr;
	Agent* a = world.history->getMoniker(mon).owner.get();
	if (!a || a->isDying() || !dynamic_cast<CreatureAgent*>(a))
		return nullptr;
	return AgentRef(a).lock();
}

std::string nameOf(const std::string& mon) {
	if (!world.history || !world.history->hasMoniker(mon))
		return mon;
	auto& m = world.history->getMoniker(mon);
	if (!m.name.empty())
		return m.name;
	if (auto b = bodyOf(mon))
		return KitCreatureName(b.get());
	return mon;
}

// one line: the kind shown (a dropdown), and which to show
void filters() {
	ImGui::SetNextItemWidth(150);
	if (ImGui::BeginCombo("##kind", s_category < 0 ? "All kinds" : Achievements::categoryTitle(s_category))) {
		if (ImGui::Selectable("All kinds", s_category < 0))
			s_category = -1;
		for (int c = 0; c < Achievements::NUM_CATEGORIES; c++)
			if (ImGui::Selectable(Achievements::categoryTitle(c), s_category == c))
				s_category = c;
		ImGui::EndCombo();
	}
	ImGui::SameLine(0, 8);
	ImGui::SetNextItemWidth(120);
	const int now = order();
	if (ImGui::BeginCombo("##order", ORDERS[now])) {
		for (int k = BY_KIND; k <= OLDEST; k++)
			if (ImGui::Selectable(ORDERS[k], now == k))
				writePlayerSetting("achievements-sort", k == BY_KIND ? "" : std::to_string(k));
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Newest and oldest go by when each was earned. Those not earned yet come after.");
	ImGuiUtils::SameLineIfRoom(ImGuiUtils::CheckboxWidth("Earned"), 14);
	ImGui::Checkbox("Earned", &s_showEarned);
	ImGuiUtils::SameLineIfRoom(ImGuiUtils::CheckboxWidth("Not yet"), 10);
	ImGui::Checkbox("Not yet", &s_showNotYet);
	ImGuiUtils::SameLineIfRoom(ImGuiUtils::CheckboxWidth("Secrets"), 10);
	ImGui::Checkbox("Secrets", &s_showSecrets);
}

// the list: allWorlds false for this world's page
void list(bool allWorlds) {
	const auto& book = Achievements::book();
	// (it fills the window, which the player sizes)
	ImVec2 avail = ImGui::GetContentRegionAvail();
	if (!ImGui::BeginTable("achievements", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX, ImVec2(0, std::max(avail.y, 120.0f))))
		return;
	ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 20);
	ImGui::TableSetupColumn("Achievement", ImGuiTableColumnFlags_WidthStretch);
	ImGui::TableSetupColumn("Earned", ImGuiTableColumnFlags_WidthFixed, 150);
	std::string scrollTo = s_scrollTo;
	std::vector<const Achievements::Def*> rows;
	for (auto& d : Achievements::table())
		rows.push_back(&d);
	if (const int by = order(); by != BY_KIND) {
		// (when it was earned: this world's tick, or the day in the book; those
		// found already true came before all others; -1, not yet)
		auto when = [&](const Achievements::Def* d) -> long long {
			if (allWorlds) {
				auto it = book.find(d->key);
				return it == book.end() ? -1 : Achievements::dateOrder(it->second.date);
			}
			const Achievements::Earned* e = Achievements::earned(d->key);
			return !e ? -1 : e->alreadyTrue ? 0 : (long long)e->tick;
		};
		std::stable_sort(rows.begin(), rows.end(), [&](const Achievements::Def* l, const Achievements::Def* r) {
			const long long a = when(l), b = when(r);
			if ((a < 0) != (b < 0))
				return b < 0;
			return by == NEWEST ? a > b : a < b;
		});
	}
	for (const Achievements::Def* row : rows) {
		const Achievements::Def& d = *row;
		if (s_category >= 0 && d.category != s_category && scrollTo != d.key)
			continue;
		const Achievements::Earned* e = allWorlds ? nullptr : Achievements::earned(d.key);
		auto inBook = book.find(d.key);
		bool done = allWorlds ? inBook != book.end() : e != nullptr;
		bool known = done || inBook != book.end(); // (a secret earned in any world is no secret)
		bool hidden = d.secret && !known;
		if (scrollTo != d.key) {
			if (done && !s_showEarned)
				continue;
			if (!done && !hidden && !s_showNotYet)
				continue;
			if (hidden && !s_showSecrets)
				continue;
		}
		ImGui::TableNextRow();
		// (one a creature here earned: a click anywhere on it goes to them,
		// not only on the name; late, 2026-12-31)
		auto body = e && !e->moniker.empty() ? bodyOf(e->moniker) : nullptr;
		const bool over = body && ImGui::IsWindowHovered() && ImGui::TableGetHoveredRow() == ImGui::TableGetRowIndex();
		if (over)
			ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.45f));
		bool tipShown = false, nameClicked = false;
		ImGui::TableNextColumn();
		badge(done ? (e && e->alreadyTrue ? 1 : 0) : hidden ? 2 : 3);
		if (scrollTo == d.key) {
			ImGui::SetScrollHereY(0.3f);
			s_scrollTo.clear();
		}
		ImGui::TableNextColumn();
		if (hidden) {
			ImGui::TextDisabled("? ? ?");
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			ImGui::TextWrapped("A secret. %s", d.hint);
			ImGui::PopStyleColor();
		} else {
			if (done)
				ImGui::TextColored(GOLD_TEXT, "%s", d.name);
			else
				ImGui::TextUnformatted(d.name);
			ImGui::SameLine();
			ImGui::TextDisabled("%s", std::string(d.stars, '*').c_str());
			if ((tipShown = ImGui::IsItemHovered()))
				ImGuiUtils::SetTooltip("%s", d.stars == 1 ? "Easy" : d.stars == 2 ? "Takes a while" : d.stars == 3 ? "Takes days, or luck" : "Rare, or long-haul");
			if (!done)
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			ImGui::TextWrapped("%s", d.description);
			if (!done)
				ImGui::PopStyleColor();
		}
		ImGui::TableNextColumn();
		if (allWorlds) {
			if (inBook != book.end()) {
				ImGui::TextWrapped("%s", inBook->second.date.c_str());
				ImGui::TextColored(LINK, "%s", inBook->second.world.c_str());
			} else if (d.needs != Achievements::Needs::NONE && !Achievements::needsMet(d.needs)) {
				ImGui::TextDisabled("%s", Achievements::needsWords(d.needs));
			}
		} else if (e) {
			if (e->alreadyTrue) {
				ImGui::TextColored(ImVec4(0.75f, 0.63f, 0.35f, 1), "Already true");
				if (ImGui::IsItemHovered() && (tipShown = true))
					ImGuiUtils::SetTooltip("Found in this world's records when its achievements began");
			} else
				ImGui::TextWrapped("%s", KitDateText(e->tick).c_str());
			if (!e->moniker.empty()) {
				std::string who = nameOf(e->moniker) + (e->detail.empty() ? "" : " (" + e->detail + ")");
				ImGui::PushStyleColor(ImGuiCol_Text, body ? LINK : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
				ImGui::TextUnformatted(who.c_str());
				ImGui::PopStyleColor();
				// (the row under the pointer is known a frame late: a tap on a
				// touch screen would miss it, so the name takes its own)
				nameClicked = body && ImGui::IsItemClicked();
			} else if (!e->detail.empty() && e->detail != "a test")
				ImGui::TextDisabled("%s", e->detail.c_str());
		} else if (d.needs != Achievements::Needs::NONE && !Achievements::needsMet(d.needs)) {
			ImGui::TextDisabled("%s", Achievements::needsWords(d.needs));
		} else if (d.target > 1 && !hidden) {
			int n = Achievements::progress(d.key);
			ImGui::ProgressBar((float)n / d.target, ImVec2(-FLT_MIN, 0), fmt::format("{} / {}", n, d.target).c_str());
		} else if (inBook != book.end()) {
			ImGui::TextDisabled("Earned in %s", inBook->second.world.c_str());
		}
		if (over) {
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			if (!tipShown)
				ImGuiUtils::SetTooltip("Click to go to them");
		}
		if (nameClicked || (over && ImGui::IsMouseClicked(0)))
			KitGoTo(body);
	}
	ImGui::EndTable();
}

void thisWorldPage() {
	if (!Achievements::tracking()) {
		KitNote("Achievements are kept for each world: open one to see its own.");
		return;
	}
	int found = Achievements::alreadyTrueCount();
	KitNote("%d of %d earned here%s; %d in all your worlds.", Achievements::earnedCount(), (int)Achievements::table().size(),
		found > 0 ? fmt::format(" ({} already true)", found).c_str() : "", (int)Achievements::book().size());
	if (ImGui::IsItemHovered()) {
		std::string since = Achievements::since() > 0 ? KitDateText(Achievements::since()) : std::string("the start");
		ImGuiUtils::SetTooltip("%s: achievements kept since %s. \"Already true\": found in the world's records then. Secrets still hidden: %d.",
			Achievements::worldName().c_str(), since.c_str(), Achievements::secretsHidden());
	}
	filters();
	list(false);
}

void allWorldsPage() {
	KitNote("%d of %d earned in any of your worlds (each the first time).", (int)Achievements::book().size(), (int)Achievements::table().size());
	if (!Achievements::bookWritable())
		KitNoteColored(ImVec4(0.9f, 0.6f, 0.3f, 1), "A developer switch is set: nothing earned now is written here.");
	filters();
	list(true);
}

void chime() {
	s_chimeAt = ImGui::GetTime();
}

void openAt(const std::string& key) {
	s_scrollTo = key;
	s_category = -1;
	OpenC2KitAt("achievements", "This world");
}

} // namespace

void SetUpAchievements() {
	Achievements::setKitOpener(openAt);
	Achievements::setChime(chime);
}

// the chime: three rising notes of the project's own bell (zbl2-zbl4), each
// a moment after the last
void TickAchievementChime() {
	if (s_chimeAt < 0)
		return;
	static int played = 0;
	double t = ImGui::GetTime() - s_chimeAt;
	while (played < 3 && t >= played * 0.16) {
		soundmanager.playSound(fmt::format("zbl{}", 2 + played));
		played++;
	}
	if (played >= 3) {
		played = 0;
		s_chimeAt = -1;
	}
}

void DrawAchievementsKit() {
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("This world")) {
			thisWorldPage();
			ImGui::EndTabItem();
		}
		if (KitTab("All worlds")) {
			allWorldsPage();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
