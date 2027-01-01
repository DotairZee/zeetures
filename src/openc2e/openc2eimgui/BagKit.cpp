// The Bag of Holding's window (Bag.h): what is in the bag, as pictures, and
// the sets packed from it.
//
// Put in by clicking in the window with something in the hand (or right-
// clicking the bag on the toolbar). A double click takes a thing out into
// the hand.

#include "Agent.h"
#include "Bag.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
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
#include <string>
#include <vector>

namespace Openc2eImgui {

namespace {

std::string s_message; // the last thing that could not be done, or was
std::vector<size_t> s_chosen; // the group chosen, by place in the bag
char s_setName[40] = "";

Agent* held() {
	return world.hand() ? world.hand()->carrying.get() : nullptr;
}

// the bag's things in groups of the same (an egg always by itself)
std::vector<std::vector<size_t>> groups(const std::vector<Bag::Item>& items) {
	std::vector<std::vector<size_t>> out;
	for (size_t i = 0; i < items.size(); i++) {
		auto it = std::find_if(out.begin(), out.end(), [&](auto& g) { return Bag::alike(items[g.front()], items[i]); });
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

const float TILE_W = 104, PIC_H = 64;

// a tile: the picture, how many, and the name under it on as many lines as it
// needs; 1 clicked, 2 double-clicked
int tile(const Bag::Item& item, size_t count, bool chosen, float height) {
	const ImVec2 p = ImGui::GetCursorScreenPos(), size(TILE_W, height);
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
	picture(dl, item, p + ImVec2(6, 6), p + ImVec2(TILE_W - 6, PIC_H));
	if (count > 1) {
		const std::string n = fmt::format("x{}", count);
		const ImVec2 w = ImGui::CalcTextSize(n.c_str());
		dl->AddRectFilled(p + ImVec2(TILE_W - w.x - 9, 3), p + ImVec2(TILE_W - 3, 5 + w.y), IM_COL32(0, 0, 0, 170), 3);
		dl->AddText(p + ImVec2(TILE_W - w.x - 6, 4), IM_COL32(255, 235, 150, 255), n.c_str());
	}
	const float wrap = TILE_W - 10;
	const float w = ImGui::CalcTextSize(item.name.c_str(), nullptr, false, wrap).x;
	dl->AddText(nullptr, 0, p + ImVec2(std::floor((TILE_W - w) / 2), PIC_H + 4), ImGui::GetColorU32(ImGuiCol_Text), item.name.c_str(), nullptr, wrap);
	return did;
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

void thingsPage() {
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
		KitNote("Double-click a thing to take it out into the hand. Nothing rots or grows in the bag.");

	const float below = ImGui::GetFrameHeightWithSpacing() * 2 + ImGui::GetTextLineHeightWithSpacing() * 2 + 6;
	const auto all = groups(items);
	// (numbers that are out of date: the bag changed)
	if (!s_chosen.empty() && std::find(all.begin(), all.end(), s_chosen) == all.end())
		s_chosen.clear();
	size_t takeOut = items.size();
	ImGui::BeginChild("things", ImVec2(0, std::max(120.0f, ImGui::GetContentRegionAvail().y - below)), ImGuiChildFlags_Borders);
	const bool put = hand && refusal.empty() && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && (ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1));
	const float room = ImGui::GetContentRegionAvail().x, height = tileHeight(items), gap = ImGui::GetStyle().ItemSpacing.x;
	const int across = std::max(1, (int)((room + gap) / (TILE_W + gap)));
	for (size_t g = 0; g < all.size(); g++) {
		if (g % (size_t)across)
			ImGui::SameLine();
		ImGui::PushID((int)g);
		const int did = tile(items[all[g].front()], all[g].size(), s_chosen == all[g], height);
		if (!hand && did)
			s_chosen = all[g];
		if (!hand && did == 2)
			takeOut = all[g].back();
		ImGui::PopID();
	}
	ImGui::EndChild();

	std::string why;
	if (put) {
		const std::string name = KitObjectName(hand);
		const bool ok = Bag::put(hand, name, why);
		say(ok, fmt::format("{} is in the bag.", name), why);
		s_chosen.clear();
		return;
	}
	if (takeOut < items.size()) {
		say(Bag::take(takeOut, why) != nullptr, "", why);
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
	ImGui::SameLine();
	ImGui::BeginDisabled(!one);
	if (ImGui::Button(egg ? "Twin" : "Duplicate")) {
		say(Bag::duplicate(i, why), egg ? "A twin's egg: the same genes, but a creature of their own." : "", why);
		s_chosen.clear();
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip(egg ? "Another egg with the same genes: an identical twin, with their own name and life" : "Another just like it");
	ImGui::EndDisabled();
	if (egg) {
		ImGui::SameLine();
		if (ImGui::Button("Sibling")) {
			say(Bag::sibling(i, why), "A brother's or sister's egg, from the same parents.", why);
			s_chosen.clear();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Another egg of the same parents, with their genes mixed afresh");
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!one);
	if (ImGui::Button("Throw away"))
		ImGui::OpenPopup("throwaway");
	ImGui::EndDisabled();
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

	// (the chosen ones, or all of them if none is chosen)
	ImGui::BeginDisabled(items.empty());
	// (beside the last button, or below it where there is no room)
	auto beside = [](const char* label) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float right = ImGui::GetItemRectMax().x + style.ItemSpacing.x + ImGui::CalcTextSize(label).x + style.FramePadding.x * 2;
		if (right < ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x)
			ImGui::SameLine();
		return label;
	};
	if (ImGui::Button(one ? "Pour out these..." : "Pour out all..."))
		ImGui::OpenPopup("pour");
	if (ImGui::Button(beside(one ? "Send these to a world..." : "Send all to a world...")))
		ImGui::OpenPopup("send");
	if (ImGui::Button(beside(one ? "Pack these as a set..." : "Pack all as a set...")))
		ImGui::OpenPopup("pack");
	ImGui::EndDisabled();
	if (ImGui::BeginPopup("pour")) {
		pourMenu(s_chosen);
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("send")) {
		sendMenu(s_chosen);
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("pack")) {
		ImGui::TextUnformatted("What is the set called?");
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		const bool entered = ImGui::InputText("##setname", s_setName, sizeof s_setName, ImGuiInputTextFlags_EnterReturnsTrue);
		std::string name = s_setName;
		name.erase(0, name.find_first_not_of(' '));
		ImGui::BeginDisabled(name.empty());
		if ((ImGui::Button("Pack") || entered) && !name.empty()) {
			say(Bag::pack(name, s_chosen, why), "Packed: see the Sets page. What is in the bag stays there.", why);
			s_setName[0] = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndDisabled();
		ImGui::EndPopup();
	}
	if (!s_message.empty())
		KitNote("%s", s_message.c_str());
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
