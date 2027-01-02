// The Owner's Kit Relationships page (openc2e addition, owner 2026-11-11):
// what the selected creature feels about every other living creature, and
// what each feels back (creatures/Relationships.h). A map with the creature
// in the middle (the better it likes someone, the nearer they sit; the
// unmet wait on the rim) and a list. The hand is among them (a playtester,
// 2026-12-29), at the foot of the map and first in the list, drawn as the
// toolbar's hand: what the creature feels about it (oldCreature::handBond).
// The Observation Kit's Popularity page is here too: everyone, by how they
// feel about the hand.

#include "Agent.h"
#include "common/devenv.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "Cues.h"
#include "ImGuiUtils.h"
#include "UiLanguage.h"
#include "World.h"
#include "creatures/Breeding.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Relationships.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "common/UiPinch.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <imgui.h>

namespace Openc2eImgui {

namespace {

oldCreature* oldOf(Agent* a) {
	CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// blue for liking, orange for disliking (readable for red-green color
// blindness), gray for neither; stronger feeling, stronger color
ImU32 feelingColor(const Bond* b, float alpha = 1.0f) {
	if (!b)
		return IM_COL32(150, 150, 150, (int)(110 * alpha));
	float a = std::clamp(b->affinity, -1.0f, 1.0f);
	float s = std::min(1.0f, std::fabs(a) * 1.4f + 0.15f);
	ImVec4 gray(0.6f, 0.6f, 0.6f, alpha), like(0.25f, 0.55f, 0.95f, alpha), dislike(0.95f, 0.55f, 0.15f, alpha);
	ImVec4 to = a >= 0 ? like : dislike;
	ImVec4 c(gray.x + (to.x - gray.x) * s, gray.y + (to.y - gray.y) * s, gray.z + (to.z - gray.z) * s, alpha);
	return ImGui::ColorConvertFloat4ToU32(c);
}

std::string tags(const Bond* mine, const Bond* theirs, bool kin, bool distant) {
	std::string t;
	auto add = [&](const std::string& s) { t += (t.empty() ? "" : ", ") + s; };
	if (mine && mine->mate)
		add("mate");
	if (mine && mine->mate && Relationships::childhoodFriend(*mine))
		add("childhood friend");
	if (kin)
		add("kin");
	else if (distant)
		add("distant kin");
	if (mine) {
		std::string l = Relationships::label(*mine);
		if (!l.empty() && l != "mate")
			add(l);
	}
	if (theirs && theirs->fear > 0.5f)
		add("fears us");
	return t;
}

std::string eventsText(const Bond* b) {
	if (!b || b->events.empty())
		return "  nothing yet";
	std::vector<std::pair<int, std::string>> ev;
	for (auto& [what, n] : b->events)
		ev.push_back({n, what});
	std::sort(ev.rbegin(), ev.rend());
	std::string s;
	for (auto& [n, what] : ev)
		s += fmt::format("  {} x{}\n", what, n);
	return s;
}

// How far along its half a feeling's bar reaches (-1 to 1): the square root,
// since most feelings are small (in a full world 98 of 100 are between -0.31
// and +0.43) and would hardly show
float reach(float liking) {
	liking = std::clamp(liking, -1.0f, 1.0f);
	return liking < 0 ? -std::sqrt(-liking) : std::sqrt(liking);
}

// one feeling's bar: from the middle, red to the left for dislike, green to
// the right for liking. The small ticks: where "wary" and "fond" begin
void feelingBar(ImVec2 at, float wide, float high, float liking) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float y = at.y, middle = std::floor(at.x + wide / 2), end = std::floor(middle + reach(liking) * wide / 2);
	dl->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + wide, y + high), IM_COL32(60, 60, 66, 255));
	if (end != middle)
		dl->AddRectFilled(ImVec2(std::min(middle, end), y), ImVec2(std::max(middle, end), y + high), liking < 0 ? Cues::fill(Cues::Bad, IM_COL32(214, 69, 58, 255)) : Cues::fill(Cues::Good, IM_COL32(76, 175, 80, 255)));
	for (float begins : {-0.2f, 0.2f}) {
		const float x = std::floor(middle + reach(begins) * wide / 2);
		dl->AddRectFilled(ImVec2(x, y + high - 3), ImVec2(x + 1, y + high), IM_COL32(150, 150, 156, 255));
	}
	dl->AddRectFilled(ImVec2(middle, y - 2), ImVec2(middle + 1, y + high + 2), IM_COL32(225, 225, 225, 255));
}

// a bar for each of the two
void feelingBars(const std::vector<std::pair<std::string, const Bond*>>& sides, const char* unmet) {
	const float em = ImGui::GetFontSize(), left = ImGui::GetCursorPosX(), wide = std::floor(em * 20), high = std::floor(em * 0.6f), gap = std::floor(em * 0.8f);
	float names = 0;
	for (auto& [who, b] : sides)
		names = std::max(names, ImGui::CalcTextSize((who + " feels").c_str()).x);
	const float bar = left + names + gap;
	if (std::any_of(sides.begin(), sides.end(), [](auto& s) { return s.second != nullptr; })) {
		ImGui::SetCursorPosX(bar);
		ImGui::TextDisabled("dislikes");
		ImGui::SameLine(bar + wide - ImGui::CalcTextSize("likes").x);
		ImGui::TextDisabled("likes");
	}
	for (auto& [who, b] : sides) {
		if (!b) {
			ImGui::Text("%s %s", who.c_str(), unmet);
			continue;
		}
		ImGui::Text("%s feels", who.c_str());
		ImGui::SameLine(bar);
		const ImVec2 at = ImGui::GetCursorScreenPos();
		feelingBar(ImVec2(at.x, std::floor(at.y + (ImGui::GetTextLineHeight() - high) / 2)), wide, high, b->affinity);
		ImGui::SetCursorPosX(bar + wide + gap);
		ImGui::Text("%+.2f %s", b->affinity, Relationships::label(*b).c_str());
	}
	ImGui::Spacing();
}

} // namespace

// The Observation Kit's Popularity page: everyone by how they feel about the
// hand, those who like it most and those who like it least side by side, each
// list with every creature in it (late, a playtester, 2026-12-30: "to see
// somewhere at a glance how all norns rank you, the ones that like you most
// and least (and that we can click to centre on them)"; the owner chose the
// page, "scrollable with all creatures")
void PopularityPage() {
	struct Row {
		std::shared_ptr<Agent> agent;
		oldCreature* c;
		std::string name;
		const Bond* b; // null: has not met the hand
	};
	std::vector<Row> rows;
	int like = 0, dislike = 0, unmet = 0;
	for (auto& a : KitLivingCreatures()) {
		oldCreature* c = oldOf(a.get());
		if (!c)
			continue;
		const Bond* b = Relationships::metHand(c) ? &c->handBond : nullptr;
		// (a feeling that reads 0.00 is neither)
		like += b && b->affinity >= 0.005f;
		dislike += b && b->affinity <= -0.005f;
		unmet += !b;
		rows.push_back({a, c, KitCreatureName(a.get()), b});
	}
	if (rows.empty()) {
		ImGui::Dummy(ImVec2(360, 20));
		KitNote("No creatures in this world.");
		ImGui::Dummy(ImVec2(360, 20));
		return;
	}
	const float em = ImGui::GetFontSize(), rowH = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2;
	const float listH = std::min(rowH * (float)std::min((int)rows.size() + 1, 21) + 4, ImGui::GetIO().DisplaySize.y * 0.6f);
	const Agent* selected = KitCreatureAgent();
	std::shared_ptr<Agent> go;
	auto list = [&](const char* id, const char* head, bool least) {
		// (those who have not met the hand last in both)
		std::sort(rows.begin(), rows.end(), [&](const Row& x, const Row& y) {
			if (!x.b != !y.b)
				return x.b != nullptr;
			if (x.b && x.b->affinity != y.b->affinity)
				return least ? x.b->affinity < y.b->affinity : x.b->affinity > y.b->affinity;
			return x.name != y.name ? x.name < y.name : x.agent->getUNID() < y.agent->getUNID();
		});
		const float name = UiLanguage::room(em * 11, {"Like you most", "Like you least"}, 4);
		const float wide = name + em * 10 + ImGui::GetStyle().CellPadding.x * 6 + ImGui::GetStyle().ScrollbarSize;
		if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY, ImVec2(wide, listH)))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn(head, ImGuiTableColumnFlags_WidthFixed, name);
		ImGui::TableSetupColumn("##bar", ImGuiTableColumnFlags_WidthFixed, em * 7);
		ImGui::TableSetupColumn("##number", ImGuiTableColumnFlags_WidthFixed, em * 3);
		ImGui::TableHeadersRow();
		ImGuiListClipper clip;
		clip.Begin((int)rows.size());
		while (clip.Step())
			for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) {
				const Row& r = rows[i];
				ImGui::PushID(r.agent.get());
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				if (ImGui::Selectable(r.name.c_str(), r.agent.get() == selected, ImGuiSelectableFlags_SpanAllColumns))
					go = r.agent;
				if (ImGui::IsItemHovered()) {
					ImGui::BeginTooltip();
					if (r.b) {
						const std::string is = Relationships::label(*r.b);
						ImGui::Text("%s%s", r.name.c_str(), is.empty() ? "" : is == "feared" ? ": fears you" : (": " + is).c_str());
						ImGui::Text("Recently %+.2f, familiar %.0f%%, fear %.0f%%", r.b->recent, r.b->familiarity * 100, r.b->fear * 100);
						std::string events = eventsText(r.b);
						if (events.ends_with('\n'))
							events.pop_back();
						ImGui::TextUnformatted(events.c_str());
					} else
						ImGui::Text("%s has not met you yet", r.name.c_str());
					if (r.c->imprintedOnHand)
						ImGui::TextUnformatted("Imprinted on you as a baby: this never fades.");
					ImGui::TextDisabled("Click to go to %s", r.name.c_str());
					ImGui::EndTooltip();
				}
				ImGui::TableNextColumn();
				if (r.b) {
					const ImVec2 at = ImGui::GetCursorScreenPos();
					const float high = std::floor(em * 0.6f);
					feelingBar(ImVec2(at.x, std::floor(at.y + (ImGui::GetTextLineHeight() - high) / 2)), std::floor(em * 7), high, r.b->affinity);
					ImGui::TableNextColumn();
					ImGui::Text("%+.2f", r.b->affinity);
				} else
					ImGui::TextDisabled("not met");
				ImGui::PopID();
			}
		ImGui::EndTable();
	};
	ImGui::Text("Of %d creature%s, %d like you, %d dislike you, and %d have not met you yet.", (int)rows.size(), rows.size() == 1 ? "" : "s", like, dislike, unmet);
	ImGui::Spacing();
	list("most", "Like you most", false);
	ImGui::SameLine(0, em * 1.5f);
	list("least", "Like you least", true);
	ImGui::TextDisabled("Everyone is in both lists. Click a creature to select them and go to them.");
	if (go)
		KitGoTo(go);
}

void RelationshipsPage() {
	if (!KitNeedsCreature())
		return;
	Agent* self = KitCreatureAgent();
	oldCreature* me = oldOf(self);
	if (!me)
		return;
	std::string myMon = world.history->findMoniker(me->getGenome());
	std::string myName = KitCreatureName(self);

	struct Row {
		std::shared_ptr<Agent> agent;
		std::string mon, name;
		const Bond* mine; // what this creature feels for them
		const Bond* theirs; // what they feel for it
		bool kin;
		bool hand = false; // the player's hand (no agent to go to)
		bool distant = false; // related, but not close kin: an aunt, a cousin ...
	};
	std::vector<Row> rows;
	for (auto& a : KitLivingCreatures()) {
		if (a.get() == self)
			continue;
		oldCreature* c = oldOf(a.get());
		if (!c)
			continue;
		std::string mon = world.history->findMoniker(c->getGenome());
		rows.push_back({a, mon, KitCreatureName(a.get()), Relationships::bondOf(me, mon), Relationships::bondOf(c, myMon), closeKin(myMon, mon), false, relatedness(myMon, mon) > 0.03f});
	}
	std::sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) {
		float ax = x.mine ? x.mine->affinity : -2.0f, ay = y.mine ? y.mine->affinity : -2.0f;
		return ax != ay ? ax > ay : x.name < y.name;
	});

	Row handRow{nullptr, "hand", "The hand", Relationships::metHand(me) ? &me->handBond : nullptr, nullptr, false, true};
	rows.insert(rows.begin(), handRow);

	// ---- the map ----
	// It zooms (mouse wheel, or pinch on a touchpad) about the pointer and
	// is dragged to move about (owner, 2026-11-16: with 150 creatures it
	// needs zooming in); a click without a drag still selects a creature.
	// The view is kept while the kit is open, for every creature.
	static float zoom = 1.0f;
	static ImVec2 pan(0, 0);
	// developer aid: OPENC2E_TEST_RELMAP="zoom,dx,dy" starts the view zoomed
	// and moved, for a snapshot
	static bool testView = [] {
		if (const char* t = devenv("OPENC2E_TEST_RELMAP"))
			sscanf(t, "%f,%f,%f", &zoom, &pan.x, &pan.y);
		return true;
	}();
	(void)testView;
	// a quarter smaller than it was (owner, 2026-12-05: "this tab is too
	// tall. maybe shrink the chart down a bit?")
	const float size = 270, R = 112, rIn = 34, rRim = 126;
	const float left = ImGui::GetCursorPosX(); // the words below start at the left
	KitCenterNext(size + 40); // the map in the middle of the window
	ImGui::BeginChild("relmapview", ImVec2(size + 40, size + 20), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImVec2 origin = ImGui::GetCursorScreenPos();
	ImGui::SetNextItemAllowOverlap(); // (the Reset view button sits on it)
	ImGui::InvisibleButton("relmap", ImVec2(size + 40, size + 20));
	const bool overMap = ImGui::IsItemHovered();
	const ImGuiIO& io = ImGui::GetIO();
	ImVec2 base(origin.x + size / 2 + 20, origin.y + size / 2 + 10); // the centre at zoom 1, no pan
	// zoom about the pointer: wheel steps of 15%, pinches as they come
	float pinch = UiPinch::Take();
	float zf = 1.0f;
	if (overMap) {
		if (io.MouseWheel != 0)
			zf *= std::pow(1.15f, io.MouseWheel);
		zf *= pinch;
	}
	if (zf != 1.0f) {
		float nz = std::clamp(zoom * zf, 1.0f, 8.0f);
		ImVec2 m = io.MousePos;
		// the map point under the pointer stays under it
		ImVec2 mp((m.x - base.x - pan.x) / zoom, (m.y - base.y - pan.y) / zoom);
		zoom = nz;
		pan = ImVec2(m.x - base.x - mp.x * zoom, m.y - base.y - mp.y * zoom);
	}
	// drag to move about (a press on the map that moves more than a few px)
	static bool dragging = false;
	if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 4.0f)) {
		dragging = true;
		pan.x += io.MouseDelta.x;
		pan.y += io.MouseDelta.y;
	}
	bool clicked = ImGui::IsItemDeactivated() && !dragging;
	if (!ImGui::IsItemActive())
		dragging = dragging && ImGui::IsMouseDown(0);
	if (zoom <= 1.0001f)
		pan = ImVec2(0, 0); // (at full view, nothing to move)
	auto at = [&](ImVec2 p) { return ImVec2(base.x + pan.x + (p.x - base.x) * zoom, base.y + pan.y + (p.y - base.y) * zoom); };
	const ImVec2 center = at(base);
	const float dot = 6.0f * std::min(zoom, 2.0f);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddCircle(center, R * zoom, IM_COL32(120, 120, 120, 60), 64, 1.0f);
	dl->AddCircle(center, rRim * zoom, IM_COL32(120, 120, 120, 40), 64, 1.0f);
	int hovered = -1;
	const float step = 2.0f * 3.14159265f / (float)rows.size();
	static Texture s_hands; // the toolbar's hands (C2ToolBar.cpp), 22 px each: the pointing one
	if (!s_hands)
		s_hands = ImGuiUtils::GetTextureFromExeFileWithTransparentTopLeft(0xe4);
	std::vector<ImVec2> spots(rows.size());
	for (size_t i = 0; i < rows.size(); i++) {
		const Row& r = rows[i];
		// the better liked, the nearer; enemies out by the ring; not yet met: the rim
		float rad = r.mine ? rIn + (1.0f - std::clamp(r.mine->affinity, -1.0f, 1.0f)) / 2.0f * (R - rIn) : rRim;
		float ang = 3.14159265f / 2 + step * (float)i; // (the hand, the first, at the foot)
		ImVec2 p = at(ImVec2(base.x + std::cos(ang) * rad, base.y + std::sin(ang) * rad));
		spots[i] = p;
		// the line in two halves: the near half is how the selected creature
		// feels, the far half how they feel back; thicker for more familiar
		ImVec2 mid((center.x + p.x) / 2, (center.y + p.y) / 2);
		float wMine = 1.0f + 4.0f * (r.mine ? r.mine->familiarity : 0.0f);
		float wTheirs = 1.0f + 4.0f * (r.theirs ? r.theirs->familiarity : 0.0f);
		dl->AddLine(center, mid, feelingColor(r.mine), wMine);
		if (r.hand) // (no feelings of its own to show: one line, all the creature's)
			dl->AddLine(mid, p, feelingColor(r.mine), wMine);
		else
			dl->AddLine(mid, p, feelingColor(r.theirs), wTheirs);
	}
	// names for mates, the feared and the best liked (more as the map is
	// zoomed in), each only where it doesn't cover a name already placed
	// (with 150 creatures every name overlapped into a smear: owner's
	// screenshot, 2026-11-16); pointing at any dot still names it
	std::vector<bool> named(rows.size(), false);
	{
		const ImVec2 clipMin = origin, clipMax(origin.x + size + 40, origin.y + size + 20);
		std::vector<size_t> order;
		for (size_t i = 0; i < rows.size(); i++)
			if (rows[i].hand || (rows[i].mine && (rows[i].mine->mate || rows[i].mine->fear > 0.5f)))
				order.push_back(i);
		int cap = (int)std::lround(8.0f * zoom * zoom), liked = 0;
		for (size_t i = 0; i < rows.size(); i++)
			if (rows.size() <= 16 || (rows[i].mine && liked++ < cap))
				order.push_back(i);
		std::vector<ImVec4> placed; // x0 y0 x1 y1
		for (size_t i : order) {
			if (named[i])
				continue;
			ImVec2 p = spots[i];
			if (p.x < clipMin.x || p.x > clipMax.x || p.y < clipMin.y || p.y > clipMax.y)
				continue;
			ImVec2 ts = ImGui::CalcTextSize(rows[i].name.c_str());
			bool right = p.x >= center.x || p.x - 12 - ts.x < origin.x + 2;
			const float gap = rows[i].hand ? 2.2f * dot : dot;
			ImVec4 box(right ? p.x + gap + 4 : p.x - gap - 4 - ts.x, p.y - ts.y / 2, 0, 0);
			box.z = box.x + ts.x;
			box.w = box.y + ts.y;
			bool clear = true;
			for (auto& b : placed)
				clear &= box.z < b.x - 2 || box.x > b.z + 2 || box.w < b.y || box.y > b.w;
			if (clear) {
				named[i] = true;
				placed.push_back(box);
			}
		}
	}
	for (size_t i = 0; i < rows.size(); i++) {
		const Row& r = rows[i];
		ImVec2 p = spots[i];
		bool feared = r.mine && r.mine->fear > 0.5f;
		if (overMap && !dragging && std::hypot(io.MousePos.x - p.x, io.MousePos.y - p.y) < (r.hand ? 2 * dot : dot) + 3)
			hovered = (int)i;
		if (r.hand) {
			const float h = 2.0f * dot;
			dl->AddCircleFilled(p, h, IM_COL32(40, 44, 58, 255));
			if (feared && Cues::on())
				Cues::brokenRing(dl, p, h, Cues::word(Cues::Bad, IM_COL32(170, 60, 200, 255)), 3);
			else
				dl->AddCircle(p, h, feared ? IM_COL32(170, 60, 200, 255) : feelingColor(r.mine), 24, feared ? 3.0f : 2.0f);
			const float tw = (float)s_hands.width, th = (float)s_hands.height;
			if (s_hands && tw >= 44 && th >= 21) {
				const float s = 1.6f * h / 22.0f, x = std::round(p.x - 11 * s), y = std::round(p.y - 10.5f * s);
				dl->AddImage(s_hands.as<ImTextureID>(), ImVec2(x, y), ImVec2(x + 22 * s, y + 21 * s), ImVec2(22 / tw, 0), ImVec2(44 / tw, 21 / th));
			}
			continue;
		}
		dl->AddCircleFilled(p, dot, IM_COL32(235, 235, 225, 255));
		if (feared && Cues::on())
			Cues::brokenRing(dl, p, dot + 1, Cues::word(Cues::Bad, IM_COL32(170, 60, 200, 255)), 3);
		else
			dl->AddCircle(p, dot, feared ? IM_COL32(170, 60, 200, 255) : feelingColor(r.mine), 16, feared ? 3.0f : 2.0f);
		if (r.mine && r.mine->mate)
			dl->AddCircle(p, dot + (Cues::on() ? 5 : 3), Cues::series(5, IM_COL32(240, 90, 150, 255)), 16, 2.0f);
	}
	// the names last, over every dot, on a dark backing so they read
	for (size_t i = 0; i < rows.size(); i++) {
		if (!named[i])
			continue;
		ImVec2 p = spots[i];
		const std::string& t = rows[i].name;
		ImVec2 ts = ImGui::CalcTextSize(t.c_str());
		bool right = p.x >= center.x || p.x - 12 - ts.x < origin.x + 2; // no room on the left: the right
		const float gap = rows[i].hand ? 2.2f * dot : dot;
		ImVec2 tp(right ? p.x + gap + 4 : p.x - gap - 4 - ts.x, p.y - ts.y / 2);
		dl->AddRectFilled(ImVec2(tp.x - 2, tp.y), ImVec2(tp.x + ts.x + 2, tp.y + ts.y), IM_COL32(20, 22, 30, 200), 3.0f);
		dl->AddText(tp, IM_COL32(230, 230, 230, 255), t.c_str());
	}
	dl->AddCircleFilled(center, 10 * std::min(zoom, 2.0f), IM_COL32(250, 220, 120, 255));
	ImVec2 ns = ImGui::CalcTextSize(myName.c_str());
	dl->AddText(ImVec2(center.x - ns.x / 2, center.y + 12 * std::min(zoom, 2.0f)), IM_COL32(255, 230, 150, 255), myName.c_str());
	// back to the whole map
	if (zoom > 1.0001f) {
		ImGui::SetCursorScreenPos(ImVec2(origin.x + 4, origin.y + 4));
		if (ImGui::SmallButton("Reset view")) {
			zoom = 1.0f;
			pan = ImVec2(0, 0);
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%.1fx", zoom);
	}
	ImGui::EndChild();
	ImGui::SetCursorPosX(left);
	if (hovered >= 0) {
		const Row& r = rows[hovered];
		ImGui::BeginTooltip();
		ImGui::Text("%s and %s%s", myName.c_str(), r.hand ? "the hand" : r.name.c_str(), r.kin ? " (close kin)" : r.distant ? " (distant kin)" : "");
		ImGui::Separator();
		// how strongly each feels, side by side (owner, 2026-12-29, of three
		// mock-ups), then the rest
		std::vector<std::pair<std::string, const Bond*>> sides{{myName, r.mine}};
		if (!r.hand)
			sides.push_back({r.name, r.theirs});
		feelingBars(sides, r.hand ? "has not met it" : "has not met them");
		for (auto& [who, b] : sides)
			if (b) {
				ImGui::Text("%s: recently %+.2f, familiar %.0f%%, fear %.0f%%", who.c_str(), b->recent, b->familiarity * 100, b->fear * 100);
				if (b->childhood >= 1)
					ImGui::TextUnformatted("  friends since childhood");
				else if (b->childhood > 0.005f)
					ImGui::Text("  childhood friendship %.0f%%", b->childhood * 100);
				std::string events = eventsText(b);
				if (events.ends_with('\n'))
					events.pop_back();
				ImGui::TextUnformatted(events.c_str());
			}
		if (r.hand) {
			if (me->imprintedOnHand)
				ImGui::TextUnformatted("Imprinted on it as a baby: this never fades.");
			ImGui::TextDisabled("The hand is you: how you feel about %s is up to you.", myName.c_str());
		} else {
			ImGui::TextDisabled("Click to select %s", r.name.c_str());
		}
		ImGui::EndTooltip();
		if (clicked && r.agent)
			KitGoTo(r.agent);
	}
	KitNote(Cues::on() ? "Nearer: better liked; on the rim: not met. Line: near half %s's feeling, far half theirs; blue liking, orange dislike, thicker more familiar. Whole outer ring: mate; broken ring: feared. Names shown for mates, the feared, and the best liked; point at any other to see who they are. The hand at the foot is you. Wheel or pinch to zoom, drag to move about." : "Nearer: better liked; on the rim: not met. Line: near half %s's feeling, far half theirs; blue liking, orange dislike, thicker more familiar. Pink ring: mate; purple: feared. Names shown for mates, the feared, and the best liked; point at any other to see who they are. The hand at the foot is you. Wheel or pinch to zoom, drag to move about.",
		myName.c_str());

	// ---- the list ----
	// seven rows under its header, scrolling (owner, 2026-11-20: the kit was
	// too tall; before, 2026-11-16, about fifteen rows)
	float rowH = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2;
	float listH = rowH * 8 + 2;
	if (ImGui::BeginTable("rels", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY,
			ImVec2(0, listH))) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Creature");
		ImGui::TableSetupColumn(fmt::format("{} feels", myName).c_str());
		ImGui::TableSetupColumn("They feel");
		ImGui::TableSetupColumn("Familiar");
		ImGui::TableSetupColumn("Fear");
		ImGui::TableSetupColumn("Status");
		ImGui::TableHeadersRow();
		for (auto& r : rows) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			if (ImGui::Selectable(fmt::format("{}##{}", r.name, r.mon).c_str(), false, ImGuiSelectableFlags_SpanAllColumns) && r.agent)
				KitGoTo(r.agent);
			ImGui::TableNextColumn();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(feelingColor(r.mine)), "%s", r.mine ? fmt::format("{:+.2f}", r.mine->affinity).c_str() : "-");
			ImGui::TableNextColumn();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(feelingColor(r.theirs)), "%s", r.theirs ? fmt::format("{:+.2f}", r.theirs->affinity).c_str() : "-");
			ImGui::TableNextColumn();
			ImGui::Text("%s", r.mine ? fmt::format("{:.0f}%", r.mine->familiarity * 100).c_str() : "-");
			ImGui::TableNextColumn();
			ImGui::Text("%s", r.mine && r.mine->fear > 0.05f ? fmt::format("{:.0f}%", r.mine->fear * 100).c_str() : "");
			ImGui::TableNextColumn();
			std::string status = tags(r.mine, r.theirs, r.kin, r.distant);
			if (r.hand && me->imprintedOnHand)
				status += status.empty() ? "imprinted" : ", imprinted";
			ImGui::TextUnformatted(status.c_str());
		}
		ImGui::EndTable();
	}
}

} // namespace Openc2eImgui
