// The Bag of Holding's window (Bag.h): what is in the bag, as pictures, and
// the sets packed from it.
//
// Put in by clicking in the window with something in the hand (or right-
// clicking the bag on the toolbar). A double click takes a thing out into
// the hand.
//
// The things can be shown as tiles, small tiles, or a list; sorted; put under
// headings (by pocket, kind, or add-on); and searched. Dragging one puts it
// beside another, or in a pocket (owner, 2027-01-01). How they are shown is
// the player's, for every world (settings.txt, bag-view, bag-sort, and
// bag-group); the order and the pockets are the world's (Bag.h).

#include "Agent.h"
#include "Bag.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "creatures/Breeding.h"
#include "creatures/CreatureSpeech.h"
#include "historyManager.h"
#include "Camera.h"
#include "Engine.h"
#include "ImGuiUtils.h"
#include "PointerAgent.h"
#include "UiLanguage.h"
#include "World.h"
#include "WorldChooser.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace Openc2eImgui {

namespace {

std::string s_message; // the last thing that could not be done, or was
std::vector<size_t> s_chosen; // the group chosen, by place in the bag
char s_setName[40] = "", s_pocketName[40] = "", s_rename[40] = "", s_find[60] = "";

enum View { TILES,
	SMALL,
	LIST };
enum Sort { OWN,
	NAME,
	NEWEST,
	MOST };
enum Group { NOTHING,
	POCKET,
	KIND,
	ADDON };
const char* const VIEW_NAMES[] = {"Tiles", "Small tiles", "List"};
const char* const SORT_NAMES[] = {"My own order", "Name", "Newest first", "Most of"};
const char* const GROUP_NAMES[] = {"Nothing", "Pocket", "Kind", "Add-on"};
const char* const VIEW_KEYS[] = {"tiles", "small", "list"};
const char* const SORT_KEYS[] = {"own", "name", "newest", "most"};
const char* const GROUP_KEYS[] = {"nothing", "pocket", "kind", "add-on"};
int s_view = TILES, s_sort = OWN, s_group = NOTHING;

int keyed(const char* const* keys, int n, const std::string& key) {
	for (int i = 0; i < n; i++)
		if (key == keys[i])
			return i;
	return 0;
}
void readShown() {
	static bool read = false;
	if (std::exchange(read, true))
		return;
	s_view = keyed(VIEW_KEYS, 3, readPlayerSetting("bag-view"));
	s_sort = keyed(SORT_KEYS, 4, readPlayerSetting("bag-sort"));
	s_group = keyed(GROUP_KEYS, 4, readPlayerSetting("bag-group"));
}
void setSort(int sort) {
	if (std::exchange(s_sort, sort) != sort)
		writePlayerSetting("bag-sort", SORT_KEYS[sort]);
}
void setGroup(int group) {
	if (std::exchange(s_group, group) != group)
		writePlayerSetting("bag-group", GROUP_KEYS[group]);
}

Agent* held() {
	return world.hand() ? world.hand()->carrying.get() : nullptr;
}

// the bag's things in groups of the same (an egg always by itself; where the
// pockets are shown, those of one pocket)
std::vector<std::vector<size_t>> groups(const std::vector<Bag::Item>& items, bool byPocket = false) {
	std::vector<std::vector<size_t>> out;
	for (size_t i = 0; i < items.size(); i++) {
		auto it = std::find_if(out.begin(), out.end(), [&](auto& g) { return Bag::alike(items[g.front()], items[i]) && (!byPocket || items[g.front()].pocket == items[i].pocket); });
		if (it == out.end())
			out.push_back({i});
		else
			it->push_back(i);
	}
	return out;
}

// an item's picture, put together from its parts, fitted into a box
void picture(ImDrawList* dl, const Bag::Item& item, ImVec2 mn, ImVec2 mx) {
	float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
	struct Part {
		Texture t;
		float x, y;
	};
	std::vector<Part> parts;
	for (auto& p : item.pics) {
		const auto& frames = KitSprites("Images/" + p.sprite + ".s16");
		if (p.frame >= frames.size() || !frames[p.frame])
			continue;
		const Texture& t = frames[p.frame];
		parts.push_back({t, (float)p.x, (float)p.y});
		x0 = std::min(x0, (float)p.x), y0 = std::min(y0, (float)p.y);
		x1 = std::max(x1, (float)(p.x + t.width)), y1 = std::max(y1, (float)(p.y + t.height));
	}
	if (parts.empty())
		return;
	const float s = std::min({1.0f, (mx.x - mn.x) / (x1 - x0), (mx.y - mn.y) / (y1 - y0)});
	const ImVec2 at(std::floor((mn.x + mx.x - (x1 - x0) * s) / 2), std::floor((mn.y + mx.y - (y1 - y0) * s) / 2));
	for (auto& p : parts) {
		const ImVec2 a(at.x + (p.x - x0) * s, at.y + (p.y - y0) * s);
		dl->AddImage(p.t.as<ImTextureID>(), a, a + ImVec2(p.t.width * s, p.t.height * s));
	}
}

const float TILE_W = 104, PIC_H = 64, SMALL_W = 52, ROW_PIC = 34;

// one of the things on the page, this big; 1 clicked, 2 double-clicked
int thing(ImVec2 size, bool chosen) {
	const ImVec2 p = ImGui::GetCursorScreenPos();
	int did = 0;
	if (ImGui::InvisibleButton("tile", size))
		did = 1;
	const bool hovered = ImGui::IsItemHovered();
	if (hovered && ImGui::IsMouseDoubleClicked(0))
		did = 2;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, p + size, ImGui::GetColorU32(chosen ? ImGuiCol_Header : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 4);
	if (chosen)
		dl->AddRect(p, p + size, ImGui::GetColorU32(ImGuiCol_HeaderActive), 4, 0, 2);
	return did;
}

void number(ImVec2 p, float w, size_t count) { // in the corner
	if (count < 2)
		return;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const std::string n = fmt::format("x{}", count);
	const ImVec2 t = ImGui::CalcTextSize(n.c_str());
	dl->AddRectFilled(p + ImVec2(w - t.x - 9, 3), p + ImVec2(w - 3, 5 + t.y), IM_COL32(0, 0, 0, 170), 3);
	dl->AddText(p + ImVec2(w - t.x - 6, 4), IM_COL32(255, 235, 150, 255), n.c_str());
}

// a tile: the picture, how many, and the name under it on as many lines as it
// needs
int tile(const Bag::Item& item, size_t count, bool chosen, float height) {
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const int did = thing(ImVec2(TILE_W, height), chosen);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	picture(dl, item, p + ImVec2(6, 6), p + ImVec2(TILE_W - 6, PIC_H));
	number(p, TILE_W, count);
	const float wrap = TILE_W - 10;
	const float w = ImGui::CalcTextSize(item.name.c_str(), nullptr, false, wrap).x;
	dl->AddText(nullptr, 0, p + ImVec2(std::floor((TILE_W - w) / 2), PIC_H + 4), ImGui::GetColorU32(ImGuiCol_Text), item.name.c_str(), nullptr, wrap);
	return did;
}

int smallTile(const Bag::Item& item, size_t count, bool chosen) {
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const int did = thing(ImVec2(SMALL_W, SMALL_W), chosen);
	picture(ImGui::GetWindowDrawList(), item, p + ImVec2(4, 4), p + ImVec2(SMALL_W - 4, SMALL_W - 4));
	number(p, SMALL_W, count);
	return did;
}

// a row of the list: the picture, name, how many, kind, and what it does,
// each wrapped in its column
int row(const Bag::Item& item, size_t count, const std::string& kind, const std::string& info, bool chosen) {
	const float all = ImGui::GetContentRegionAvail().x, numW = ImGui::CalcTextSize("x999").x, left = std::max(120.0f, all - ROW_PIC - numW - 36);
	const std::string n = count > 1 ? fmt::format("x{}", count) : "";
	struct Cell {
		const std::string& text;
		float w;
	};
	const Cell cells[] = {{item.name, left * 0.3f}, {n, numW}, {kind, left * 0.22f}, {info, left * 0.48f}};
	float h = ROW_PIC;
	for (auto& c : cells)
		h = std::max(h, ImGui::CalcTextSize(c.text.c_str(), nullptr, false, c.w).y);
	h += 6;
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const int did = thing(ImVec2(all, h), chosen);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	picture(dl, item, p + ImVec2(4, 3), p + ImVec2(4 + ROW_PIC, h - 3));
	float x = ROW_PIC + 12;
	for (auto& c : cells) {
		const float y = std::floor((h - ImGui::CalcTextSize(c.text.c_str(), nullptr, false, c.w).y) / 2);
		if (!c.text.empty())
			dl->AddText(nullptr, 0, p + ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text, &c == &cells[0] ? 1.0f : 0.75f), c.text.c_str(), nullptr, c.w);
		x += c.w + 8;
	}
	return did;
}

std::string kindOf(const Bag::Item& i, bool heading = false) {
	const int category = world.findCategory((unsigned char)i.family, (unsigned char)i.genus, (unsigned short)i.species);
	return heading ? KitKindHeading(category) : KitKindWord(category);
}

// what there is to say of a thing: an egg's parents, what an object does to
// creatures. Kept while the window is open: a genome's file is read for it.
std::map<std::string, std::string> s_parents;
std::map<std::tuple<int, int, int>, std::string> s_effects;
std::string infoOf(const Bag::Item& i) {
	if (!i.egg) {
		const auto key = std::make_tuple(i.family, i.genus, i.species);
		auto it = s_effects.find(key);
		if (it == s_effects.end())
			it = s_effects.emplace(key, KitObjectEffects(i.family, i.genus, i.species)).first;
		return it->second;
	}
	auto it = s_parents.find(i.genome);
	if (it == s_parents.end()) {
		std::string mon[2], who[2], t = "Its parents aren't known here.";
		if (!i.genome.empty() && genomeParents(i.genome, mon)) {
			for (int k = 0; k < 2; k++)
				if (!mon[k].empty() && world.history && world.history->hasMoniker(mon[k])) {
					who[k] = world.history->getMoniker(mon[k]).name;
					if (who[k].empty())
						who[k] = mon[k];
					UiLanguage::keep(who[k]);
				}
			if (!who[0].empty() && !who[1].empty())
				t = who[0] == who[1] ? fmt::format("The only parent is {}.", who[0]) : fmt::format("The parents are {} and {}.", who[0], who[1]);
		}
		it = s_parents.emplace(i.genome, t).first;
	}
	return it->second;
}

bool found(const Bag::Item& i, const std::string& what) {
	if (what.empty())
		return true;
	return (UiLanguage::searched(i.name) + " " + UiLanguage::searched(kindOf(i)) + " " + UiLanguage::searched(infoOf(i)) + " " + UiLanguage::forSearch(i.pocket + " " + i.from)).find(what) != std::string::npos;
}

// (beside the last button, or below it where there is no room)
void besideIfRoom(float width) {
	if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width < ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x)
		ImGui::SameLine();
}
const char* beside(const char* label) {
	besideIfRoom(ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2);
	return label;
}

bool combo(const char* label, const char* id, const char* const* names, int n, int& value) {
	const float w = UiLanguage::room(130, std::span<const char* const>(names, (size_t)n), 34);
	besideIfRoom(ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemSpacing.x + w);
	ImGui::BeginGroup();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::SameLine();
	ImGui::SetNextItemWidth(w);
	bool changed = false;
	if (ImGui::BeginCombo(id, names[value])) {
		for (int k = 0; k < n; k++)
			if (ImGui::Selectable(names[k], k == value))
				value = k, changed = true;
		ImGui::EndCombo();
	}
	ImGui::EndGroup();
	return changed;
}

// how the things are shown
void shownAs() {
	for (int v = 0; v < 3; v++) {
		const bool on = s_view == v;
		if (v)
			ImGui::SameLine(0, 2);
		if (on)
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
		if (ImGui::Button(VIEW_NAMES[v])) {
			s_view = v;
			writePlayerSetting("bag-view", VIEW_KEYS[v]);
		}
		if (on)
			ImGui::PopStyleColor();
	}
	if (int v = s_sort; combo("Sort:", "##sort", SORT_NAMES, 4, v))
		setSort(v);
	if (int v = s_group; combo("Group by:", "##group", GROUP_NAMES, 4, v))
		setGroup(v);
	besideIfRoom(150);
	ImGui::SetNextItemWidth(std::min(190.0f, ImGui::GetContentRegionAvail().x));
	ImGui::InputTextWithHint("##find", "Search the bag...", s_find, sizeof s_find);
}

std::string tidy(const std::string& t) {
	const size_t a = t.find_first_not_of(' ');
	return a == std::string::npos ? "" : t.substr(a, t.find_last_not_of(' ') - a + 1);
}

// a name typed for a pocket or a set; true once it is given
bool nameBox(const char* id, char* name, size_t size, const char* button) {
	if (ImGui::IsWindowAppearing())
		ImGui::SetKeyboardFocusHere();
	const bool entered = ImGui::InputText(id, name, size, ImGuiInputTextFlags_EnterReturnsTrue);
	const bool empty = std::string(name).find_first_not_of(' ') == std::string::npos;
	ImGui::BeginDisabled(empty);
	const bool pressed = ImGui::Button(button);
	ImGui::EndDisabled();
	return (pressed || entered) && !empty;
}

float tileHeight(const std::vector<Bag::Item>& items) {
	float h = ImGui::GetTextLineHeight();
	for (auto& i : items)
		h = std::max(h, ImGui::CalcTextSize(i.name.c_str(), nullptr, false, TILE_W - 10).y);
	return PIC_H + h + 10;
}

void say(bool ok, const std::string& done, const std::string& why) {
	s_message = ok ? done : why;
}

// where to pour: the middle of the view, or one of the world's Places
void pourMenu(const std::vector<size_t>& which) {
	auto to = [&](float x, float y) {
		std::string why;
		const int n = Bag::pour(which, x, y, why);
		say(why.empty(), n == 1 ? "One thing poured out." : fmt::format("{} things poured out.", n), why);
		s_chosen.clear();
	};
	if (ImGui::MenuItem("Here, in the middle of the view"))
		to((float)engine.camera->getXCentre(), (float)engine.camera->getYCentre());
	bool first = true;
	for (size_t i = 0; i < world.favoriteplaces.size(); i++) {
		auto& f = world.favoriteplaces[i];
		if (f.name.empty())
			continue;
		if (first)
			ImGui::SeparatorText("At a place of yours");
		first = false;
		UiLanguage::keep(f.name);
		// (a place is the view's top left; its middle is about 400 x 250 in)
		if (ImGui::MenuItem(fmt::format("{}##place{}", f.name, i).c_str()))
			to((float)f.x + 400, (float)f.y + 250);
	}
}

void sendMenu(const std::vector<size_t>& which) {
	bool any = false;
	for (auto& w : ListWorlds()) {
		std::error_code ec;
		if (std::filesystem::equivalent(w.dir, engine.currentworlddir, ec))
			continue;
		any = true;
		if (ImGui::MenuItem(w.name.c_str())) {
			std::string why;
			const bool ok = Bag::send(which, w.dir, why);
			say(ok, fmt::format("Sent. It will be in the bag in {} when you next open that world.", w.name), why);
			s_chosen.clear();
		}
	}
	if (!any)
		ImGui::TextDisabled("You have no other world yet.");
}

std::vector<size_t> s_dragged; // the things being dragged

bool dropped() { // the dragged let go over the last item
	bool now = false;
	if (ImGui::BeginDragDropTarget()) {
		now = ImGui::AcceptDragDropPayload("BAG THING") != nullptr;
		ImGui::EndDragDropTarget();
	}
	return now;
}

// what can be done with a whole pocket; true if the bag changed
bool pocketMenu(const std::string& pocket, const std::vector<size_t>& in) {
	std::string why;
	bool changed = false;
	if (ImGui::IsWindowAppearing())
		std::snprintf(s_rename, sizeof s_rename, "%s", pocket.c_str());
	if (ImGui::BeginMenu("Pour it out", !in.empty())) {
		pourMenu(in);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Send it to a world", !in.empty())) {
		sendMenu(in);
		ImGui::EndMenu();
	}
	if (ImGui::MenuItem("Pack it as a set", nullptr, false, !in.empty()))
		say(Bag::pack(pocket, in, why), "Packed: see the Sets page. What is in the bag stays there.", why);
	ImGui::Separator();
	if (ImGui::BeginMenu("Rename")) {
		if (nameBox("##rename", s_rename, sizeof s_rename, "Rename it")) {
			say(Bag::renamePocket(pocket, s_rename, why), "", why);
			changed = true;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndMenu();
	}
	const auto& all = Bag::pockets();
	if (ImGui::MenuItem("Move up", nullptr, false, all.front() != pocket))
		Bag::movePocket(pocket, -1), changed = true;
	if (ImGui::MenuItem("Move down", nullptr, false, all.back() != pocket))
		Bag::movePocket(pocket, 1), changed = true;
	if (ImGui::MenuItem("Remove the pocket"))
		Bag::removePocket(pocket), changed = true;
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("What is in it stays, loose in the bag");
	return changed;
}

void thingsPage() {
	readShown();
	if (ImGui::IsWindowAppearing())
		s_parents.clear(), s_effects.clear();
	const auto& items = Bag::items();
	if (const int came = Bag::delivered())
		s_message = came == 1 ? "Something came from another world." : fmt::format("{} things came from another world.", came);
	Agent* hand = held();
	const std::string refusal = hand ? Bag::refusal(hand) : std::string();
	if (hand && refusal.empty())
		KitNoteColored(ImVec4(1, 0.9f, 0.5f, 1), "Click in the bag to put in what the hand holds.");
	else if (hand)
		KitNoteColored(ImVec4(1, 0.7f, 0.5f, 1), "%s", refusal.c_str());
	else if (items.empty())
		KitNote("Nothing in the bag. Pick an object or an egg up with the hand, then click in here to put it in. Nothing rots or grows in the bag.");
	else
		KitNote("Double-click a thing to take it out into the hand, or drag it to where you want it in the bag. Nothing rots or grows in here.");
	if (!items.empty() || !Bag::pockets().empty())
		shownAs();

	const bool byPocket = s_group == POCKET;
	const std::string what = UiLanguage::forSearch(s_find);
	auto all = groups(items, byPocket);
	all.erase(std::remove_if(all.begin(), all.end(), [&](auto& g) { return !found(items[g.front()], what); }), all.end());
	std::vector<size_t> shown;
	for (auto& g : all)
		shown.insert(shown.end(), g.begin(), g.end());
	std::stable_sort(all.begin(), all.end(), [&](auto& a, auto& b) {
		const Bag::Item &x = items[a.front()], &y = items[b.front()];
		if (s_sort == NAME)
			return UiLanguage::forSearch(UiLanguage::shown(x.name)) < UiLanguage::forSearch(UiLanguage::shown(y.name));
		if (s_sort == MOST)
			return a.size() > b.size();
		auto came = [&](auto& g) {
			unsigned int n = 0;
			for (size_t i : g)
				n = std::max(n, items[i].came);
			return n;
		};
		return s_sort == NEWEST && came(a) > came(b);
	});
	// (numbers that are out of date, or a thing no longer shown)
	if (!s_chosen.empty() && std::find(all.begin(), all.end(), s_chosen) == all.end())
		s_chosen.clear();

	// under headings
	struct Section {
		std::string title, key;
		std::vector<std::vector<size_t>> things;
	};
	std::vector<Section> sections;
	if (s_group == NOTHING)
		sections.push_back({"", "", all});
	else {
		if (byPocket)
			for (auto& p : Bag::pockets())
				sections.push_back({p, p, {}});
		for (auto& g : all) {
			const Bag::Item& i = items[g.front()];
			const std::string key = byPocket ? i.pocket : s_group == KIND ? kindOf(i, true) : i.from;
			auto it = std::find_if(sections.begin(), sections.end(), [&](auto& s) { return s.key == key; });
			if (it == sections.end())
				it = sections.insert(it, {!key.empty() ? key : byPocket ? "Loose in the bag" : "Creatures 2 and Zeetures", key, {}});
			it->things.push_back(g);
		}
		if (!byPocket)
			std::sort(sections.begin(), sections.end(), [](auto& a, auto& b) { return UiLanguage::shown(a.title) < UiLanguage::shown(b.title); });
		else // (what is loose comes last)
			std::stable_partition(sections.begin(), sections.end(), [](auto& s) { return !s.key.empty(); });
		if (!what.empty())
			sections.erase(std::remove_if(sections.begin(), sections.end(), [](auto& s) { return s.things.empty(); }), sections.end());
	}

	static float below = 90; // (what stands under the things, as last drawn)
	size_t takeOut = items.size(), beforeOrAfter = items.size(), pile = 1;
	std::string intoPocket, overPocket;
	bool pocketDrop = false, changed = false, put = false;
	ImGui::BeginChild("things", ImVec2(0, std::max(120.0f, ImGui::GetContentRegionAvail().y - below)), ImGuiChildFlags_Borders);
	put = hand && refusal.empty() && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && (ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1));
	const float height = tileHeight(items), gap = ImGui::GetStyle().ItemSpacing.x;
	for (auto& s : sections) {
		ImGui::PushID(s.key.c_str());
		const float top = ImGui::GetCursorScreenPos().y;
		bool open = true;
		if (s_group != NOTHING) {
			std::vector<size_t> in;
			for (auto& g : s.things)
				in.insert(in.end(), g.begin(), g.end());
			if (s_group != KIND && !s.key.empty())
				UiLanguage::keep(s.key);
			open = ImGui::CollapsingHeader(fmt::format("{} ({})###heading", s.title, in.size()).c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
			if (byPocket && dropped())
				pocketDrop = true, intoPocket = s.key;
			if (byPocket && !s.key.empty()) {
				if (ImGui::IsItemClicked(1))
					ImGui::OpenPopup("pocket");
				ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("...").x - ImGui::GetStyle().FramePadding.x * 2);
				if (ImGui::Button("..."))
					ImGui::OpenPopup("pocket");
				if (ImGui::BeginPopup("pocket")) {
					changed = pocketMenu(s.key, in) || changed;
					ImGui::EndPopup();
				}
			}
			if (open && s.things.empty())
				ImGui::TextDisabled("Empty. Drag things onto its name.");
		}
		const float tileW = s_view == SMALL ? SMALL_W : TILE_W;
		const int across = s_view == LIST ? 1 : std::max(1, (int)((ImGui::GetContentRegionAvail().x + gap) / (tileW + gap)));
		for (size_t g = 0; open && g < s.things.size(); g++) {
			const auto& these = s.things[g];
			const Bag::Item& item = items[these.front()];
			if (g % (size_t)across)
				ImGui::SameLine();
			ImGui::PushID((int)g);
			const bool on = s_chosen == these;
			const int did = s_view == LIST ? row(item, these.size(), kindOf(item), infoOf(item), on) : s_view == SMALL ? smallTile(item, these.size(), on) : tile(item, these.size(), on, height);
			if (!hand && ImGui::BeginDragDropSource()) {
				s_dragged = these;
				ImGui::SetDragDropPayload("BAG THING", "", 1);
				ImGui::TextUnformatted(item.name.c_str());
				ImGui::EndDragDropSource();
			} else if (!hand && did)
				s_chosen = these;
			if (dropped())
				beforeOrAfter = these.front(), pile = these.size();
			if (!hand && did == 2)
				takeOut = these.back();
			if (!hand && s_view != LIST && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
				const std::string info = infoOf(item);
				if (s_view == SMALL || !info.empty())
					ImGuiUtils::SetTooltip("%s%s%s", s_view == SMALL ? item.name.c_str() : "", s_view == SMALL && !info.empty() ? "\n" : "", info.c_str());
			}
			ImGui::PopID();
		}
		if (const float y = ImGui::GetMousePos().y; y >= top && y < ImGui::GetCursorScreenPos().y)
			overPocket = s.key;
		ImGui::PopID();
	}
	if (all.empty() && !items.empty() && !what.empty())
		ImGui::TextDisabled("Nothing in the bag is like that.");
	ImGui::EndChild();
	const float under = ImGui::GetCursorScreenPos().y;

	std::string why;
	if (put) {
		const std::string name = KitObjectName(hand);
		const bool ok = Bag::put(hand, name, why, byPocket ? overPocket : "");
		say(ok, fmt::format("{} is in the bag.", name), why);
		s_chosen.clear();
		return;
	}
	if (takeOut < items.size()) {
		say(Bag::take(takeOut, why) != nullptr, "", why);
		s_chosen.clear();
		return;
	}
	if (pocketDrop || beforeOrAfter < items.size()) {
		if (pocketDrop)
			Bag::toPocket(s_dragged, intoPocket);
		else if (!s_dragged.empty() && std::find(s_dragged.begin(), s_dragged.end(), beforeOrAfter) == s_dragged.end()) {
			// (the order now shown becomes the player's, with the dragged moved)
			std::vector<size_t> order;
			for (auto& s : sections)
				for (auto& g : s.things)
					order.insert(order.end(), g.begin(), g.end());
			const auto from = std::find(order.begin(), order.end(), s_dragged.front()), to = std::find(order.begin(), order.end(), beforeOrAfter);
			const bool after = from < to && (!byPocket || items[s_dragged.front()].pocket == items[beforeOrAfter].pocket);
			Bag::arrange(order, s_dragged, beforeOrAfter);
			// (the same things stand together now: after the last of them)
			Bag::place(s_dragged, after ? beforeOrAfter + pile - 1 : beforeOrAfter, after, byPocket);
			setSort(OWN);
		}
		s_chosen.clear();
		return;
	}
	if (changed) {
		s_chosen.clear();
		return;
	}

	const bool one = !s_chosen.empty();
	const size_t i = one ? s_chosen.back() : 0;
	const bool egg = one && items[i].egg;
	ImGui::BeginDisabled(!one || hand);
	if (ImGui::Button("Take out")) {
		say(Bag::take(i, why) != nullptr, "", why);
		s_chosen.clear();
		ImGui::EndDisabled();
		return;
	}
	ImGui::EndDisabled();
	ImGui::BeginDisabled(!one);
	if (ImGui::Button(beside(egg ? "Twin" : "Duplicate"))) {
		say(Bag::duplicate(i, why), egg ? "A twin's egg: the same genes, but a creature of their own." : "", why);
		s_chosen.clear();
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip(egg ? "Another egg with the same genes: an identical twin, with their own name and life" : "Another just like it");
	ImGui::EndDisabled();
	if (egg) {
		if (ImGui::Button(beside("Sibling"))) {
			say(Bag::sibling(i, why), "A brother's or sister's egg, from the same parents.", why);
			s_chosen.clear();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Another egg of the same parents, with their genes mixed afresh");
	}
	if (ImGui::Button(beside(one ? "Put in a pocket..." : "New pocket...")))
		ImGui::OpenPopup("into");
	ImGui::BeginDisabled(!one);
	if (ImGui::Button(beside("Throw away")))
		ImGui::OpenPopup("throwaway");
	ImGui::EndDisabled();
	if (ImGui::BeginPopup("into")) {
		if (one) {
			const std::string now = items[i].pocket;
			for (size_t k = 0; k <= Bag::pockets().size(); k++) {
				const std::string p = k ? Bag::pockets()[k - 1] : "";
				if (k)
					UiLanguage::keep(p);
				ImGui::PushID((int)k);
				if (ImGui::MenuItem(k ? p.c_str() : "Loose in the bag", nullptr, now == p)) {
					Bag::toPocket(s_chosen, p);
					s_chosen.clear();
				}
				ImGui::PopID();
			}
			ImGui::SeparatorText("A new pocket");
		} else
			ImGui::TextUnformatted("What is the pocket called?");
		if (nameBox("##pocketname", s_pocketName, sizeof s_pocketName, "Make it")) {
			const std::string p = Bag::addPocket(s_pocketName, why);
			say(!p.empty(), "", why);
			if (!p.empty()) {
				Bag::toPocket(s_chosen, p);
				s_chosen.clear();
				s_pocketName[0] = 0;
				setGroup(POCKET);
			}
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("throwaway")) {
		ImGui::TextUnformatted(s_chosen.size() > 1 ? "Throw one of these away for good?" : "Throw it away for good?");
		if (ImGui::Button("Throw it away")) {
			Bag::throwAway(i);
			s_chosen.clear();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Keep it"))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}

	// (the chosen ones; if none is, those the search found; else all of them)
	const bool some = one || !what.empty();
	const std::vector<size_t> these = one ? s_chosen : some ? shown : std::vector<size_t>();
	ImGui::BeginDisabled(items.empty() || (some && these.empty()));
	if (ImGui::Button(some ? "Pour out these..." : "Pour out all..."))
		ImGui::OpenPopup("pour");
	if (ImGui::Button(beside(some ? "Send these to a world..." : "Send all to a world...")))
		ImGui::OpenPopup("send");
	if (ImGui::Button(beside(some ? "Pack these as a set..." : "Pack all as a set...")))
		ImGui::OpenPopup("pack");
	ImGui::EndDisabled();
	if (ImGui::BeginPopup("pour")) {
		pourMenu(these);
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("send")) {
		sendMenu(these);
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("pack")) {
		ImGui::TextUnformatted("What is the set called?");
		if (nameBox("##setname", s_setName, sizeof s_setName, "Pack")) {
			say(Bag::pack(tidy(s_setName), these, why), "Packed: see the Sets page. What is in the bag stays there.", why);
			s_setName[0] = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (!s_message.empty())
		KitNote("%s", s_message.c_str());
	below = ImGui::GetCursorScreenPos().y - under;
}

void setsPage() {
	auto& sets = Bag::sets();
	if (sets.empty()) {
		KitNote("No sets yet. Pack some things as a set on the Things page (a picnic, a nursery, a music corner), and take the whole set out as often as you like.");
		return;
	}
	KitNote("Taking a set out puts a copy of each of its things in the bag; the set stays packed.");
	size_t gone = sets.size();
	ImGui::BeginChild("sets", ImVec2(0, std::max(120.0f, ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 2)));
	for (size_t s = 0; s < sets.size(); s++) {
		ImGui::PushID((int)s);
		{
			UiLanguage::keep(sets[s].name);
			ImGui::SeparatorText(sets[s].name.c_str());
		}
		const auto all = groups(sets[s].items);
		const float gap = ImGui::GetStyle().ItemSpacing.x, height = tileHeight(sets[s].items);
		const int across = std::max(1, (int)((ImGui::GetContentRegionAvail().x + gap) / (TILE_W + gap)));
		for (size_t g = 0; g < all.size(); g++) {
			if (g % (size_t)across)
				ImGui::SameLine();
			ImGui::PushID((int)g);
			tile(sets[s].items[all[g].front()], all[g].size(), false, height);
			ImGui::PopID();
		}
		std::string why;
		if (ImGui::Button("Put a copy in the bag"))
			say(Bag::unpack(s, why), "It's in the bag.", why);
		ImGui::SameLine();
		if (ImGui::Button("Forget this set"))
			ImGui::OpenPopup("forget");
		if (ImGui::BeginPopup("forget")) {
			ImGui::TextUnformatted("Forget this set for good?");
			if (ImGui::Button("Forget it")) {
				gone = s;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Keep it"))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		ImGui::PopID();
	}
	ImGui::EndChild();
	if (gone < sets.size())
		sets.erase(sets.begin() + (long)gone);
	if (!s_message.empty())
		KitNote("%s", s_message.c_str());
}

} // namespace

// the toolbar's bag right-clicked with something in the hand: in it goes
bool BagPutHeld() {
	Agent* hand = held();
	if (!hand)
		return false;
	std::string why;
	const std::string name = KitObjectName(hand);
	const bool ok = Bag::put(hand, name, why);
	say(ok, fmt::format("{} is in the bag.", name), why);
	if (!ok)
		OpenC2Kit("bag"); // (to say why)
	return ok;
}

void BagShow(const std::string& view, const std::string& sort, const std::string& group, const std::string& find) {
	readShown();
	s_view = keyed(VIEW_KEYS, 3, view);
	s_sort = keyed(SORT_KEYS, 4, sort);
	s_group = keyed(GROUP_KEYS, 4, group);
	std::snprintf(s_find, sizeof s_find, "%s", find.c_str());
}

void DrawBagKit() {
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Things")) {
			thingsPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Sets")) {
			setsPage();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
