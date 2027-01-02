// The Mind Kit (openc2e addition, owner 2026-11-11), in place of C2's
// Neuroscience Kit: our creatures have no neurons to show, so this shows
// what the mind is doing in its own terms, for the selected creature:
//   Feelings    its 17 needs around a dial, and how content it is
//   Choosing    the options it weighed at its last choice and why, and
//               how its last few choices turned out
//   Learned     what it expects doing each thing to each kind of thing does
//   Memory map  the world as it remembers it: where it has been, food,
//               lift rides, where it is
//   Mood        how content it has been over the last 15 minutes
//               and its dreams: what it dreamt of last, and what waits
//               for its next sleep (Dreams.h)
//   Places      the rooms it remembers: what it saw and whom it met there,
//               how it felt there, and the ones it seeks out or keeps away from
// Things are named from the game's own word list (the player's copy).

#include "ImGuiUtils.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "Cues.h"
#include "KeptWidth.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "creatures/Believers.h"
#include "creatures/CoatEffects.h"
#include "creatures/CreatureMind.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Dreams.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Language.h"
#include "creatures/Quirks.h"
#include "creatures/oldCreature.h"
#include "fileformats/ImageUtils.h"
#include "historyManager.h"
#include "UiLanguage.h"

#include <algorithm>
#include <functional>
#include <cmath>
#include <fmt/format.h>
#include <imgui.h>
#include <iterator>
#include <map>
#include <set>

namespace Openc2eImgui {

namespace {

const float PI = 3.14159265f;

// the needs, in the mind's order (C2's drives), and which kind each is
const char* const NEED_NAMES[17] = {"Pain", "Pleasure", "Hunger", "Cold", "Hot", "Tired", "Sleepy", "Lonely",
	"Crowded", "Fear", "Bored", "Anger", "Sex", "Injury", "Suffocate", "Thirst", "Stress"};
enum Kind { BODY, REST, COMPANY, MIND };
const Kind NEED_KIND[17] = {BODY, MIND, BODY, BODY, BODY, REST, REST, COMPANY, COMPANY, MIND, MIND, MIND, COMPANY, BODY, BODY, BODY, MIND};
const ImU32 KIND_COLOR[4] = {IM_COL32(232, 104, 74, 255), IM_COL32(96, 150, 230, 255), IM_COL32(226, 118, 190, 255), IM_COL32(160, 128, 230, 255)};
const char* const KIND_NAME[4] = {"body", "rest", "company", "mind"};

const ImU32 TOLD_COLOR = IM_COL32(92, 190, 120, 255), CURIOUS_COLOR = IM_COL32(120, 124, 136, 255); // the hand's word, and curiosity
// your tickles and slaps, and needs that eased and grew
ImU32 better() { return Cues::word(Cues::Good, IM_COL32(120, 210, 130, 255)); }
ImU32 worse() { return Cues::word(Cues::Bad, IM_COL32(236, 112, 96, 255)); }
// a kind of need's color (4: curiosity; 5: the hand's word), and, in
// color-blind mode, the number of its symbol (Cues.h)
const int KIND_SYMBOL[6] = {0, 1, 4, 2, 5, 3};
ImU32 kindColor(int k) { return Cues::series(KIND_SYMBOL[k], k < 4 ? KIND_COLOR[k] : k == 4 ? CURIOUS_COLOR : TOLD_COLOR); }
// a stretch of a bar in a kind's color, with its symbol where there is room
void kindBar(ImDrawList* dl, ImVec2 a, ImVec2 b, int k) {
	dl->AddRectFilled(a, b, kindColor(k));
	if (!Cues::on())
		return;
	dl->AddRectFilled(ImVec2(b.x - 1, a.y), b, IM_COL32(12, 14, 20, 255)); // (set off from the next)
	if (b.x - a.x >= 11)
		Cues::symbolOn(dl, ImVec2((a.x + b.x - 1) / 2, (a.y + b.y) / 2), KIND_SYMBOL[k], std::min(4.0f, (b.y - a.y) / 2 - 2), kindColor(k));
}
// its mark in a key
void kindKey(ImDrawList* dl, ImVec2 a, float size, int k) {
	if (Cues::on())
		Cues::symbol(dl, ImVec2(a.x + size / 2, a.y + size / 2), KIND_SYMBOL[k], size / 2, kindColor(k), 0);
	else
		dl->AddRectFilled(a, ImVec2(a.x + size, a.y + size), kindColor(k));
}
const ImVec4 TOLD_TEXT(0.55f, 0.85f, 0.62f, 1);

const ImU32 TEXT = IM_COL32(225, 228, 235, 255), DIM = IM_COL32(150, 156, 170, 255), TRACK = IM_COL32(44, 48, 60, 255);

// what each decision does, in plain words (from the world's creature
// scripts, events 16 + decision); `object`: done to a thing
const char* verb(int decision, bool object = true) {
	switch (decision) {
		case 0: return object ? "watch" : "stay still";
		case 1: return "push";
		case 2: return "pull";
		case 3: return "stop";
		case 4: return "go to";
		case 5: return "back away from";
		case 6: return "pick up";
		case 7: case 23: return "drop";
		case 8: case 24: return object ? "ask for help with" : "say what they need";
		case 9: return "rest";
		case 10: case 26: return "walk west";
		case 11: case 27: return "walk east";
		case 12: return "eat";
		case 13: return "hit";
		case 16: return "fidget";
		case 25: return "sleep";
		default: return "do something";
	}
}

// a short word for a column heading
const char* shortVerb(int decision) {
	switch (decision) {
		case 0: return "watch";
		case 5: return "back off";
		case 6: return "pick up";
		case 8: case 24: return "ask";
		default: return verb(decision);
	}
}

// a category's noun from the game's word list (nouns are words 16-55)
std::string thing(int category) {
	// the mind's own kinds, past the game's 40 (they read as whatever words
	// follow the nouns in the list)
	if (category == MIND_HEALING_FRUIT)
		return "healing fruit";
	if (category == MIND_ROTTEN_FRUIT)
		return "rotten fruit";
	size_t w = (size_t)Language::wordOfKind(std::max(0, category));
	if (category >= 0 && w < engine.wordlist.size()) {
		std::string s = engine.wordlist[w];
		while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n'))
			s.pop_back();
		while (!s.empty() && s.front() == ' ')
			s.erase(s.begin());
		if (!s.empty()) {
			for (auto& ch : s)
				ch = (char)tolower((unsigned char)ch);
			return s;
		}
	}
	return fmt::format("thing {}", category);
}


// what a need is sought for, in a few words (a favourite place)
const char* needFor(const std::string& need) {
	if (need == "Cold")
		return "to warm up";
	if (need == "Hot")
		return "to cool down";
	if (need == "Tired")
		return "to rest";
	if (need == "Sleepy")
		return "to sleep";
	if (need == "Lonely")
		return "for company";
	return "for their needs";
}
const char* needForIndex(int need) {
	static const char* const names[17] = {"Pain", "Pleasure", "Hunger", "Cold", "Hot", "Tired", "Sleepy", "Lonely",
		"Crowded", "Fear", "Bored", "Anger", "Sex", "Injury", "Suffocate", "Thirst", "Stress"};
	return needFor(need >= 0 && need < 17 ? names[need] : "");
}

// a trip from the sense of place, in plain words
std::string nameOf(const std::string& moniker);
// whose own scent leads a trip ("mate:<moniker>:scent"), or ""
std::string scentOwner(const std::string& place) {
	const std::string end = ":scent";
	const size_t from = place.find(':');
	if (from == std::string::npos || place.size() <= from + 1 + end.size() || place.compare(place.size() - end.size(), end.size(), end) != 0)
		return "";
	return place.substr(from + 1, place.size() - end.size() - from - 1);
}
std::string placeTrip(const std::string& place) {
	// someone it goes to: "KIND:MONIKER", with ":scent" after it when it is
	// led there by that creature's own scent
	if (const std::string who = scentOwner(place); !who.empty())
		return fmt::format("look for {}", nameOf(who));
	if (place.rfind("mate:", 0) == 0)
		return fmt::format("go where they last met {}", nameOf(place.substr(5)));
	if (place.rfind("imprint:", 0) == 0 || place.rfind("serve:", 0) == 0) {
		const std::string who = place.substr(place.find(':') + 1);
		return who == "hand" ? "stay near your hand" : fmt::format("stay near {}", nameOf(who));
	}
	if (place.rfind("nurse:", 0) == 0)
		return fmt::format("go to nurse from {}", nameOf(place.substr(6)));
	if (place.rfind("wetnurse:", 0) == 0)
		return fmt::format("go to nurse {}", nameOf(place.substr(9)));
	if (place.rfind("quirk:", 0) == 0)
		return "go where a quirk leads them";
	if (place == "rite")
		return "go where a superstition leads them";
	if (place == "water")
		return "go back to the water";
	if (place == "cure")
		return "go to something that eases pain";
	if (place.rfind("favourite:", 0) == 0)
		return fmt::format("go to a favourite place {}", needFor(place.substr(10)));
	if (place.rfind("leave:", 0) == 0) {
		std::string need = place.substr(6);
		for (auto& ch : need)
			ch = (char)tolower((unsigned char)ch);
		return fmt::format("leave a room they dislike ({})", need == "suffocate" ? "breathless" : need);
	}
	if (place == "explore")
		return "explore a room they have not been in";
	if (place == "told")
		return "do as they were told";
	return place;
}
std::string nameOf(const std::string& moniker) {
	// following another ("toward <moniker>", the mind's own key)
	if (moniker.rfind("toward ", 0) == 0)
		return "towards " + nameOf(moniker.substr(7));
	for (const std::string from : {"away from ", "leaving ", "shy of "})
		if (moniker.rfind(from, 0) == 0)
			return "away from " + nameOf(moniker.substr(from.size()));
	if (world.history && world.history->hasMoniker(moniker)) {
		auto& m = world.history->getMoniker(moniker);
		if (!m.name.empty()) {
			UiLanguage::keep(m.name);
			return m.name;
		}
	}
	return moniker;
}

// A scent of pheromones.txt in plain words: "the scent of a female norn" (a
// playtester, 2026-12-30: "When a creature is following a scent, it would be
// nice if it said which one"). One with no words here (a breed's own, or one
// a player wrote) goes by its name. Each is a whole text, as other languages
// bend the words after "of".
std::string scentWords(const std::string& scent) {
	static const std::map<std::string, const char*> words = {
		{"norn-female", "the scent of a female norn"}, {"norn-male", "the scent of a male norn"},
		{"grendel-female", "the scent of a female grendel"}, {"grendel-male", "the scent of a male grendel"},
		{"ettin-female", "the scent of a female ettin"}, {"ettin-male", "the scent of a male ettin"},
		{"norn-care", "the scent of a norn in need"}, {"grendel-care", "the scent of a grendel in need"}, {"ettin-care", "the scent of an ettin in need"},
		{"norn-kind", "the scent of norns"}, {"grendel-kind", "the scent of grendels"}, {"ettin-kind", "the scent of ettins"},
		{"boney-kind", "the scent of Boney Grendels"}, {"grouchy-kind", "the scent of Grouchy Grendels"},
		{"grendel-lair", "the scent of the grendel lair"}, {"ettin-den", "the scent of the ettin den"}, {"ettin-hoard", "the scent of the ettin hoard"},
		{"incubator", "the scent of the incubator"}, {"hungry", "the scent of someone hungry"}, {"egg", "the scent of eggs"}, {"carrion", "the scent of the dead"},
		{"rain", "the scent of rain"}, {"water", "the scent of water"}, {"own-trail", "the scent of their own trail"}};
	if (auto it = words.find(scent); it != words.end())
		return it->second;
	// a Cryolab recipe's: "dread-<moniker>"
	if (const size_t dash = scent.find('-'); dash != std::string::npos)
		if (const std::string rest = scent.substr(dash + 1), typed = scent.substr(0, dash); world.history && world.history->hasMoniker(rest))
			return fmt::format("the scent of {} ({})", nameOf(rest), typed);
	const std::string& typed = scent; // (a name, the same in every language: scripts/languages.py)
	return fmt::format("the scent \"{}\"", typed);
}

// where a thing is taken up a scent: on the way, and once there
std::string bringWords(const std::string& scent, bool there) {
	if (scent == "grendel-lair")
		return there ? "bringing it to the grendel lair" : "to take it to the grendel lair";
	if (scent == "ettin-hoard")
		return there ? "bringing it to the ettin hoard" : "to take it to the ettin hoard";
	if (scent == "ettin-den")
		return there ? "bringing it to the ettin den" : "to take it to the ettin den";
	if (scent == "incubator")
		return there ? "bringing it to the incubator" : "to take it to the incubator";
	if (scent == "hungry")
		return there ? "bringing it to someone hungry" : "to take it to someone hungry";
	std::string to = scentWords(scent);
	if (const std::string smell = "the scent of "; to.rfind(smell, 0) == 0)
		to.erase(0, smell.size());
	return there ? fmt::format("bringing it to {}", to) : fmt::format("to take it to {}", to);
}

// what an urge is for, in a few words (the mind's own labels: see
// addScentUrges, addTend, addBring, addNursing, addQuirks, addDefend). All of
// them read "following a scent" until 2026-12-30, even one keeping away.
std::string urgeWords(const std::string& urge) {
	const size_t colon = urge.find(':');
	const std::string kind = urge.substr(0, colon);
	std::string of = colon == std::string::npos ? std::string() : urge.substr(colon + 1);
	auto without = [&](const std::string& end) {
		if (of.size() < end.size() || of.compare(of.size() - end.size(), end.size(), end) != 0)
			return false;
		of.erase(of.size() - end.size());
		return true;
	};
	if (kind == "follow") {
		without(":on"); // (keeping on along the trail)
		if (of == "bell")
			return "drawn by the sound of the bell";
		if (of == "kindred")
			return "drawn to another of their kind";
		return fmt::format("following {}", scentWords(of));
	}
	if (kind == "avoid")
		return of == "rain" ? "getting out of the rain" : fmt::format("avoiding {}", scentWords(of));
	if (kind == "bring") {
		// (to a creature, or up a scent)
		if (world.history && world.history->hasMoniker(of))
			return fmt::format("to bring to {}", nameOf(of));
		const bool there = without(":drop");
		return bringWords(of, there);
	}
	if (kind == "share")
		return fmt::format("sharing food with {}", nameOf(of));
	if (kind == "serve")
		return fmt::format("serving {}", nameOf(of));
	if (kind == "tend")
		return fmt::format("caring for {}", nameOf(of));
	if (kind == "defend")
		return of == "the young" ? "standing up for the young" : fmt::format("standing up for {}", nameOf(of));
	if (kind == "join")
		return fmt::format("joining in with {}", nameOf(of));
	if (kind == "nurse")
		return "to nurse";
	if (kind == "nursing")
		return "nursing";
	if (kind == "nursed")
		return fmt::format("nursing {}", nameOf(of));
	if (kind == "rite")
		return "a superstition of theirs";
	if (kind == "quirk" && of == "shade")
		return "shade from the sun";
	if (kind == "quirk")
		if (const int q = Quirks::fromKey(of); q >= 0)
			return fmt::format("a quirk of theirs: {}", Quirks::name(q));
	return "something they feel like doing";
}

std::string optionLabel(const MindView::Option& o) {
	if (!o.place.empty())
		return placeTrip(o.place);
	if (!o.who.empty())
		return fmt::format("{} {}", verb(o.decision), nameOf(o.who));
	if (o.category < 0)
		return verb(o.decision, false);
	return fmt::format("{} the {}", verb(o.decision), thing(o.category));
}

std::string secondsText(float s) {
	if (s < 90)
		return fmt::format("{:.0f} s", s);
	return fmt::format("{:.0f} min", s / 60);
}

// mind ticks to seconds (C1/C2: 2.5 a second)
float secondsOf(unsigned int ticks) {
	return ticks / 2.5f;
}

// text wrapped to a width, from the left
void wrappedText(const std::string& text, float width, ImU32 col) {
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
	ImGui::TextWrapped("%s", text.c_str());
	ImGui::PopStyleColor();
	ImGui::PopTextWrapPos();
}

void sector(ImDrawList* dl, ImVec2 c, float r0, float r1, float a0, float a1, ImU32 col) {
	const int steps = 8;
	for (int i = 0; i < steps; i++) {
		float t0 = a0 + (a1 - a0) * i / steps, t1 = a0 + (a1 - a0) * (i + 1) / steps;
		ImVec2 p0(c.x + r0 * std::cos(t0), c.y + r0 * std::sin(t0)), p1(c.x + r1 * std::cos(t0), c.y + r1 * std::sin(t0));
		ImVec2 p2(c.x + r1 * std::cos(t1), c.y + r1 * std::sin(t1)), p3(c.x + r0 * std::cos(t1), c.y + r0 * std::sin(t1));
		dl->AddQuadFilled(p0, p1, p2, p3, col);
	}
}

// Each need's pull on the mind: its level raised to the mind's power,
// times how much the need matters to this creature, as a share of the most
// any need could pull (the most-weighted need at its worst). A need that
// matters little stays short even when full; this is what drives choices,
// where the Health Kit's Drives show the body's levels as they are.
std::array<float, 17> pullsOf(const MindView& v, float* total = nullptr) {
	std::array<float, 17> p{};
	float most = 0.0001f, sum = 0;
	for (int i = 0; i < 17; i++)
		most = std::max(most, v.weight[i]);
	for (int i = 0; i < 17; i++) {
		p[i] = v.weight[i] * std::pow(std::clamp(v.drives[i], 0.0f, 1.0f), v.pullPower) / most;
		sum += p[i];
	}
	if (total)
		*total = sum;
	return p;
}

const char* mattersWord(float weight, float most) {
	float r = weight / std::max(0.0001f, most);
	return r > 0.75f ? "matters a great deal to them" : r > 0.4f ? "matters to them" : r > 0.2f ? "matters a little" : "hardly matters to them";
}

void FeelingsPage(const MindView& v) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	// the dial in the middle of the window, the words at the left; a quarter
	// smaller than it was (owner, 2026-12-05: "this tab is too tall and too
	// wide. maybe shrink the circular chart down a bit, and then make the
	// graph at the bottom less wide?"), and smaller again, with the
	// explanations in the dial's tips rather than lines of their own (owner,
	// 2026-12-06: the tab still looked the same size)
	const float W = 360, H = 238;
	const float left = ImGui::GetCursorPosX();
	KitCenterNext(W);
	ImVec2 o = ImGui::GetCursorScreenPos();
	ImVec2 c(o.x + W / 2, o.y + 119);
	const float r0 = 32, r1 = 96;
	float total = 0;
	std::array<float, 17> pull = pullsOf(v, &total);
	float most = 0.0001f;
	for (float w : v.weight)
		most = std::max(most, w);
	for (int i = 0; i < 17; i++) {
		float a0 = -PI / 2 + i * 2 * PI / 17 + 0.02f, a1 = a0 + 2 * PI / 17 - 0.04f;
		sector(dl, c, r0, r1, a0, a1, TRACK);
		// (the need's own level, faintly, behind its pull)
		float lv = std::clamp(v.drives[i], 0.0f, 1.0f);
		if (lv > 0.005f)
			sector(dl, c, r0, r0 + (r1 - r0) * lv, a0, a1, (kindColor(NEED_KIND[i]) & 0x00FFFFFF) | 0x38000000);
		float pv = std::clamp(pull[i], 0.0f, 1.0f);
		if (pv > 0.003f)
			sector(dl, c, r0, r0 + (r1 - r0) * std::sqrt(pv), a0, a1, kindColor(NEED_KIND[i]));
		float am = (a0 + a1) / 2;
		ImVec2 ts = ImGui::CalcTextSize(NEED_NAMES[i]);
		ImVec2 lp(c.x + (r1 + 18) * std::cos(am) - ts.x / 2, c.y + (r1 + 12) * std::sin(am) - ts.y / 2);
		// (words of any length: each begins, or at the left ends, at the dial;
		// those at the top and the bottom stand over it, apart)
		if (UiLanguage::current() != "en") {
			lp.x = c.x + (r1 + 8) * std::cos(am) + (std::clamp(3 * std::cos(am), -1.0f, 1.0f) - 1) * ts.x / 2;
			lp.x = std::max(lp.x, ImGui::GetWindowPos().x + 4);
			if (i == 8 && ts.x > 68) // (the lowest, between two others)
				lp.y += 7;
		}
		dl->AddText(lp, pv > 0.15f ? TEXT : DIM, NEED_NAMES[i]);
	}
	dl->AddCircleFilled(c, r0 - 4, IM_COL32(30, 33, 41, 255), 40);
	std::string pct = fmt::format("{:.0f}%", v.content * 100);
	ImU32 pc = v.content > 0.66f ? Cues::word(Cues::Good, IM_COL32(120, 210, 140, 255)) : v.content > 0.4f ? Cues::word(Cues::Warn, IM_COL32(230, 200, 100, 255)) : Cues::word(Cues::Bad, IM_COL32(232, 104, 74, 255));
	ImGui::SetWindowFontScale(1.5f);
	ImVec2 ps = ImGui::CalcTextSize(pct.c_str());
	dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(c.x - ps.x / 2, c.y - ps.y + 2), pc, pct.c_str());
	ImGui::SetWindowFontScale(1.0f);
	ImVec2 cs = ImGui::CalcTextSize("content");
	dl->AddText(ImVec2(c.x - cs.x / 2, c.y + 4), DIM, "content");
	ImVec2 m = ImGuiUtils::PointerHere();
	float dx = m.x - c.x, dy = m.y - c.y, dist = std::sqrt(dx * dx + dy * dy);
	if (dist <= r0)
		ImGuiUtils::SetTooltip("How content they are: how far their needs, as they push the creature, are from all at their worst.\n\n"
			"Around it, how hard each need is pushing them now: its level times how much it matters to this creature. "
			"Faint behind each: the need's level. The body's levels are in the Health Kit's Drives.");
	else if (dist < r1 + 30) {
		float a = std::atan2(dy, dx) + PI / 2;
		if (a < 0)
			a += 2 * PI;
		int i = std::clamp((int)(a / (2 * PI / 17)), 0, 16);
		ImGuiUtils::SetTooltip("%s: %.0f%% (%s); it %s\n%.0f%% of what is pushing them now\n(bright: how hard it pushes; faint: its level)",
			NEED_NAMES[i], v.drives[i] * 100, KIND_NAME[NEED_KIND[i]], mattersWord(v.weight[i], most), total > 0 ? pull[i] / total * 100 : 0.0f);
	}
	ImGui::Dummy(ImVec2(W, H));
	ImGui::SetCursorPosX(left);
	// the key, at the left
	ImVec2 kp = ImGui::GetCursorScreenPos() + ImVec2(0, 2);
	for (int k = 0; k < 4; k++) {
		kindKey(dl, kp, 12, k);
		dl->AddText(kp + ImVec2(18, -2), DIM, KIND_NAME[k]);
		kp.x += 18 + ImGui::CalcTextSize(KIND_NAME[k]).x + 22;
	}
	ImGui::Dummy(ImVec2(std::max(W, kp.x - 22 - ImGui::GetCursorScreenPos().x), 20)); // (longer words, in some languages)
	std::vector<std::pair<float, int>> order;
	for (int i = 0; i < 17; i++)
		order.push_back({pull[i], i});
	std::sort(order.rbegin(), order.rend());
	std::string strongest = "Pushing them most:";
	for (int k = 0; k < 3 && order[k].first > 0.01f && total > 0; k++)
		strongest += fmt::format("{} {} ({:.0f}%)", k ? "," : "", NEED_NAMES[order[k].second], order[k].first / total * 100);
	if (order[0].first <= 0.01f)
		strongest = "Nothing is pushing them: all is well.";
	wrappedText(strongest, W, TEXT);
}

std::string outcomeLabel(const MindView::Outcome& oc) {
	if (oc.travel)
		return fmt::format("go to find a {}", thing(oc.category));
	MindView::Option o;
	o.category = oc.category;
	o.decision = oc.decision;
	o.who = oc.who;
	return optionLabel(o);
}

std::string outcomeWhy(const MindView::Outcome& oc) {
	if (oc.why == "finished")
		return "finished";
	if (oc.why == "time")
		return "ran its time";
	if (oc.why == "stalled")
		return "got nowhere";
	if (oc.why == "object gone")
		return "it went away";
	// (the mind's other reasons, in words: "walled" read "stopped: walled
	// grew too strong" as if it were a need; owner, 2026-12-05: "no idea what
	// this means")
	if (oc.why == "walled")
		return "walked into a wall";
	if (oc.why == "dropped off")
		return "dozed off";
	if (oc.why == "called")
		return "was called";
	if (oc.why == "told")
		return "heard your word";
	if (oc.why == "looked")
		return "looked when called";
	if (oc.why == "arrived")
		return "got there";
	if (oc.why == "landed")
		return "landed";
	if (oc.why == "did not set off")
		return "did not take off";
	if (oc.why == "water ahead")
		return "stopped at the water";
	if (oc.why == "swam there")
		return "swam there";
	if (oc.why == "did not swim there")
		return "did not get there";
	return oc.why + " grew too strong"; // (a need)
}

// How its last few choices turned out (newest first): what it did, when and
// for how long, why it stopped, and a bar for how much its needs eased
// (green, to the right) or grew (red, to the left) on the whole, with the
// needs that changed most. This is what it learns from.
// when it was, how long it took, and why it ended
std::string outcomeWhen(const MindView& v, const MindView::Outcome& oc) {
	return fmt::format("{} ago, for {}; {}", secondsText(secondsOf(v.tick > oc.tick ? v.tick - oc.tick : 0)), secondsText(secondsOf(oc.ticks)), outcomeWhy(oc));
}

void OutcomesList(const MindView& v, float barX, float barW) {
	ImGui::Spacing();
	if (!KitSection("How their last choices turned out"))
		return;
	if (v.outcomes.empty()) {
		KitNote("Nothing has finished yet.");
		return;
	}
	// in a box that scrolls, six rows high (owner, 2026-12-05: "put scroll
	// bars on the two sections, then make the bars in each less wide")
	const float rowH = 36, half = barW / 2, full = 0.25f; // reward that fills half the bar
	size_t n = v.outcomes.size();
	ImGui::BeginChild("outcomes", ImVec2(barX + barW + 24, std::min((float)n * rowH + 30, 6 * rowH + 6)), ImGuiChildFlags_None);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 o = ImGui::GetCursorScreenPos();
	float mid = o.x + barX + half;
	for (size_t k = 0; k < n; k++) {
		const auto& oc = v.outcomes[n - 1 - k];
		float y = o.y + k * rowH + 4;
		const std::string when = outcomeWhen(v, oc);
		// (the words stop short of the bar; all of them are in the tooltip:
		// a long reason ran under the bar's own words, owner's screenshot)
		dl->PushClipRect(ImVec2(o.x, y - 2), ImVec2(mid - half - 8, y + rowH), true);
		dl->AddText(ImVec2(o.x + 6, y), TEXT, outcomeLabel(oc).c_str());
		dl->AddText(ImVec2(o.x + 26, y + 17), DIM, when.c_str());
		dl->PopClipRect();
		// the bar from the middle line
		dl->AddRectFilled(ImVec2(mid - half, y + 3), ImVec2(mid + half, y + 15), TRACK);
		float w = std::clamp(oc.reward / full, -1.0f, 1.0f) * half;
		if (std::fabs(w) >= 1.0f)
			dl->AddRectFilled(ImVec2(std::min(mid, mid + w), y + 3), ImVec2(std::max(mid, mid + w), y + 15),
				w > 0 ? Cues::fill(Cues::Good, IM_COL32(88, 196, 104, 255)) : Cues::fill(Cues::Bad, IM_COL32(220, 84, 70, 255)));
		dl->AddLine(ImVec2(mid, y), ImVec2(mid, y + 18), IM_COL32(110, 116, 130, 255));
		// the needs that changed most
		std::array<int, 17> idx;
		for (int i = 0; i < 17; i++)
			idx[i] = i;
		std::sort(idx.begin(), idx.end(), [&](int a, int b) { return std::fabs(oc.change[a]) > std::fabs(oc.change[b]); });
		// (each need's name in green where it eased, red where it grew, with no
		// "eased" or "grew": the words ran past the bar's end; owner,
		// 2026-12-05: "I don't like that the text below the bars at times
		// extends beyond the bars", of four ways, "Color-coded names")
		ImVec2 tp(mid - half, y + 17);
		int shown = 0;
		// (first of all, your own part in it)
		if (oc.slaps || oc.pats) {
			const char* touch = oc.slaps ? "slapped" : "tickled";
			dl->AddText(tp, oc.slaps ? worse() : better(), touch);
			tp.x += ImGui::CalcTextSize(touch).x;
			shown++;
		}
		for (int k2 = 0; k2 < 2 && shown < 2; k2++) {
			float c = oc.change[idx[k2]];
			if (std::fabs(c) < 0.02f)
				break;
			if (shown++) {
				dl->AddText(tp, DIM, ", ");
				tp.x += ImGui::CalcTextSize(", ").x;
			}
			const char* name = NEED_NAMES[idx[k2]];
			if (Cues::on())
				tp.x += Cues::arrow(dl, tp, c > 0, c < 0 ? better() : worse());
			dl->AddText(tp, c < 0 ? better() : worse(), name);
			tp.x += ImGui::CalcTextSize(name).x;
		}
		if (!shown)
			dl->AddText(tp, DIM, std::fabs(oc.reward) < 0.005f ? "no change" : oc.reward > 0 ? "a little better" : "a little worse");
		if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(o.x, y), ImVec2(mid + half + 40, y + rowH - 4))) {
			std::string tip = outcomeLabel(oc) + "\n  " + when + fmt::format("\n  overall: {:+.3f} ({})\n", oc.reward, oc.reward >= 0 ? "their needs eased" : "their needs grew");
			for (int i = 0; i < 17; i++)
				if (std::fabs(oc.change[i]) >= 0.005f)
					tip += fmt::format("  {} {} ({:+.2f})\n", NEED_NAMES[i], oc.change[i] < 0 ? "eased" : "grew", oc.change[i]);
			if (oc.slaps)
				tip += "  you slapped them while they did it\n";
			if (oc.pats)
				tip += "  you tickled them while they did it\n";
			tip += Cues::on() ? "  (under the bar: a blue arrow down, eased; an orange arrow up, grew)\n" : "  (under the bar: green eased, red grew)\n";
			tip.pop_back();
			ImGuiUtils::SetTooltip("%s", tip.c_str());
		}
	}
	ImGui::Dummy(ImVec2(barX + barW, n * rowH + 4));
	ImGui::EndChild();
	// the scale's ends, under the box
	ImDrawList* wl = ImGui::GetWindowDrawList();
	ImVec2 e = ImGui::GetCursorScreenPos();
	wl->AddText(ImVec2(e.x + barX, e.y), DIM, "worse");
	ImVec2 bt = ImGui::CalcTextSize("better");
	wl->AddText(ImVec2(e.x + barX + barW - bt.x, e.y), DIM, "better");
	ImGui::Dummy(ImVec2(barX + barW + 24, bt.y + 2));
}

// the hand's last order, and what came of it (a playtester, 2026-12-30:
// "Doesn't show up in their 'choosing' list at all as a consideration")
void ToldNote(const MindView& v, const oldCreature* c) {
	const unsigned int SHOWN = 300; // mind ticks, 2 minutes
	if (v.toldVerb < 0 || v.tick < v.toldAt || v.tick - v.toldAt > SHOWN)
		return;
	auto word = [](size_t w) {
		std::string s = w < engine.wordlist.size() ? engine.wordlist[w] : std::string();
		s.erase(0, std::min(s.size(), s.find_first_not_of(" \r\n")));
		while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n'))
			s.pop_back();
		for (auto& ch : s)
			ch = (char)tolower((unsigned char)ch);
		return s;
	};
	std::string typed = word((size_t)v.toldVerb); // (the creatures' own words: never translated)
	// the word as it was said, not the kind of thing it took the word to mean
	// (a playtester, 2027-01-01: "pull norn" to one who takes "norn" to mean
	// a flower read "pull flower")
	std::string said, meant;
	if (v.toldNoun >= 0) {
		meant = thing(v.toldNoun);
		if (c && c->spoken.noun == v.toldNoun)
			said = c->spoken.nounWord;
		typed += " " + (said.empty() ? meant : said);
	}
	const char* how = "They have not weighed it up yet.";
	switch (v.toldHow) {
		case MindView::TOLD_WAITING: break;
		case MindView::TOLD_NO_INSTINCT: how = "Nothing in their genes makes them heed that word."; break;
		case MindView::TOLD_CANNOT: how = v.toldNoun >= 0 ? "They can't: there is none here they can do that with." : "They can't do that here just now."; break;
		case MindView::TOLD_OUTWEIGHED: how = "They thought about it, but wanted something else more."; break;
		case MindView::TOLD_OBEYED: how = "They did as they were told."; break;
	}
	KitNoteColored(Cues::word(Cues::Good, TOLD_TEXT), "You told them \"%s\" %s ago. %s", typed.c_str(), secondsText(secondsOf(v.tick - v.toldAt)).c_str(), how);
	if (!said.empty() && said != meant && c->spoken.nounListed)
		KitNoteColored(Cues::word(Cues::Warn, ImVec4(0.9f, 0.78f, 0.4f, 1)), "They take \"%s\" to mean \"%s\". Say it while they look at the right thing, and they will learn.", said.c_str(), meant.c_str());
}

// why a choice was weighed as it was, in a few words
std::string optionWhy(const MindView::Option& op) {
	std::string why;
	int top = -1;
	float topv = 0;
	for (int i = 0; i < 17; i++)
		if (op.ease[i] > topv)
			topv = op.ease[i], top = i;
	if (op.toldTo)
		why = "you told them to";
	else if (!op.urge.empty())
		why = urgeWords(op.urge);
	else if (op.place.rfind("quirk:", 0) == 0 || op.place.rfind("serve:", 0) == 0)
		why = urgeWords(op.place);
	else if (const std::string who = scentOwner(op.place); !who.empty())
		why = fmt::format("following the scent of {}", nameOf(who));
	else if (op.escape)
		why = "to get out of the water";
	else if (op.food)
		why = "heading for food they remember";
	else if (op.forage)
		why = "looking for food";
	else if (op.scent)
		why = "following the smell of food";
	else if (op.route)
		why = "a step on their way somewhere";
	else if (!op.place.empty()) // (these read "going to where they last saw one")
		why = "a step on their way there";
	else if (op.travel)
		why = "going to where they last saw one";
	else if (op.words > 0.0f && op.words >= 0.5f * op.novelty && op.words >= 0.5f * std::max(0.0f, op.want))
		why = "still learning words there";
	else if (op.tried == 0)
		why = "never tried: curious what it does";
	else if (top >= 0)
		why = fmt::format("has eased {} before ({} time{})", NEED_NAMES[top], op.tried, op.tried == 1 ? "" : "s");
	else
		why = fmt::format("tried {} time{}; little to gain", op.tried, op.tried == 1 ? "" : "s");
	// (what you have thought of it, beside what they get from it)
	if (op.slaps && op.slaps >= op.pats)
		why = fmt::format("{}; slapped for it {} time{}", why, op.slaps, op.slaps == 1 ? "" : "s");
	else if (op.pats)
		why = fmt::format("{}; tickled for it {} time{}", why, op.pats, op.pats == 1 ? "" : "s");
	// (how the numbers are: HomeostatMind, sideOf)
	if (op.side == 0)
		why += op.wary ? "; they are outnumbered, and were hit back" : "; they are outnumbered";
	else if (op.side == 2)
		why += "; they have friends by them";
	return why;
}

// the hand's last tickle or slap, and what they learn it was for (late,
// 2026-12-31: "i'm trying to teach this grendel to not hit norns but i'm not
// seeing anything about punishment in their choices here or the learned tab";
// owner: "let's make this more explicitly visible")
void TouchNote(const MindView& v) {
	const unsigned int SHOWN = 300; // mind ticks, 2 minutes
	if ((!v.touch.pat && !v.touch.slap) || v.tick < v.touch.tick || v.tick - v.touch.tick > SHOWN)
		return;
	const std::string ago = secondsText(secondsOf(v.tick - v.touch.tick));
	const ImVec4 col = ImGui::ColorConvertU32ToFloat4(v.touch.slap ? worse() : better());
	if (!v.touch.doing) {
		if (v.touch.slap)
			KitNoteColored(col, "You slapped them %s ago, but they were between two things, so it taught them nothing.", ago.c_str());
		else
			KitNoteColored(col, "You tickled them %s ago, but they were between two things, so it taught them nothing.", ago.c_str());
		return;
	}
	MindView::Outcome oc;
	oc.category = v.touch.category;
	oc.decision = v.touch.decision;
	oc.who = v.touch.who;
	oc.travel = v.touch.travel;
	const std::string what = outcomeLabel(oc);
	if (v.touch.slap)
		KitNoteColored(col, "You slapped them %s ago. They take it to be for this: %s.", ago.c_str(), what.c_str());
	else
		KitNoteColored(col, "You tickled them %s ago. They take it to be for this: %s.", ago.c_str(), what.c_str());
}

// how wide the words left of both lists' bars are to be: 320, more where a
// text would be cut off (other languages, long names), up to what makes the
// page as wide as the Places tab
float wordsWidth(const MindView& v) {
	static KeptWidth s_words;
	static std::string s_who, s_language;
	if (s_who != KitCreatureName(KitCreatureAgent()) || s_language != UiLanguage::current()) {
		s_who = KitCreatureName(KitCreatureAgent());
		s_language = UiLanguage::current();
		s_words = KeptWidth();
	}
	float most = 0;
	const float two = ImGui::CalcTextSize("> ").x;
	for (auto& op : v.options)
		most = std::max({most, 6 + two + ImGui::CalcTextSize(optionLabel(op).c_str()).x, 26 + ImGui::CalcTextSize(optionWhy(op).c_str()).x});
	for (auto& oc : v.outcomes)
		most = std::max({most, 6 + ImGui::CalcTextSize(outcomeLabel(oc).c_str()).x, 26 + ImGui::CalcTextSize(outcomeWhen(v, oc).c_str()).x});
	s_words.fit(most + 8, ImGui::GetTime(), 20);
	return std::clamp(std::ceil(s_words.width), 320.0f, 446.0f);
}

void ChoosingPage(const MindView& v) {
	if (v.options.empty()) {
		ImGui::TextWrapped("They have not chosen anything yet.");
		return;
	}
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ToldNote(v, KitCreature());
	TouchNote(v);
	ImVec2 o = ImGui::GetCursorScreenPos();
	KitNoteColored(ImVec4(0.6f, 0.62f, 0.68f, 1), "What they weighed at their last choice (%s ago), and how much each should ease their needs:",
		secondsText(secondsOf(v.tick - v.choseAt)).c_str());
	float most = 0.01f;
	for (auto& op : v.options)
		most = std::max(most, std::max(0.0f, op.want) + std::max(0.0f, op.novelty) + op.told);
	// (360 and 260 until 2026-12-05; a box that scrolls, five rows high:
	// owner, "put scroll bars on the two sections, then make the bars in each
	// less wide")
	const float barX = wordsWidth(v), barW = 150, rowH = 38; // no blank line between options (54 until 2026-12-01)
	ImGui::BeginChild("options", ImVec2(barX + barW + 64, std::min((float)v.options.size() * rowH + 10, 5 * rowH + 8)), ImGuiChildFlags_None);
	dl = ImGui::GetWindowDrawList();
	o = ImGui::GetCursorScreenPos();
	for (size_t k = 0; k < v.options.size(); k++) {
		const auto& op = v.options[k];
		float y = o.y + k * rowH + 6;
		std::string label = (op.chosen ? "> " : "  ") + UiLanguage::shown(optionLabel(op));
		ImGui::g_TextAsIs++;
		dl->PushClipRect(ImVec2(o.x, y - 2), ImVec2(o.x + barX - 8, y + rowH), true);
		dl->AddText(ImVec2(o.x + 6, y), op.chosen ? IM_COL32(255, 220, 120, 255) : TEXT, label.c_str());
		ImGui::g_TextAsIs--;
		const std::string why = optionWhy(op);
		dl->AddText(ImVec2(o.x + 26, y + 16), DIM, why.c_str());
		dl->PopClipRect();
		// the bar: the ease split by kind of need, then curiosity in gray
		float bx = o.x + barX;
		float kinds[4] = {0, 0, 0, 0};
		for (int i = 0; i < 17; i++)
			kinds[NEED_KIND[i]] += op.ease[i];
		for (int kk = 0; kk < 4; kk++) {
			float w = kinds[kk] / most * barW;
			if (w > 0.5f) {
				kindBar(dl, ImVec2(bx, y + 2), ImVec2(bx + w, y + 18), kk);
				bx += w;
			}
		}
		float nw = std::max(0.0f, op.novelty) / most * barW;
		if (nw > 0.5f) {
			kindBar(dl, ImVec2(bx, y + 2), ImVec2(bx + nw, y + 18), 4);
			bx += nw;
		}
		if (float tw = op.told / most * barW; tw > 0.5f) { // the hand's word
			kindBar(dl, ImVec2(bx, y + 2), ImVec2(bx + tw, y + 18), 5);
			bx += tw;
		}
		dl->AddText(ImVec2(bx + 6, y + 2), DIM, fmt::format("{:.2f}", std::max(0.0f, op.want) + std::max(0.0f, op.novelty) + op.told).c_str());
		if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(o.x, y), ImVec2(o.x + barX + barW + 60, y + rowH - 4))) {
			std::string tip = optionLabel(op) + "\n";
			for (int i = 0; i < 17; i++)
				if (op.ease[i] > 0.005f)
					tip += fmt::format("  eases {}: {:.2f}\n", NEED_NAMES[i], op.ease[i]);
			if (op.novelty > 0.005f)
				tip += fmt::format("  curiosity: {:.2f}\n", op.novelty);
			if (op.told > 0.005f)
				tip += fmt::format("  your word: {:.2f}\n", op.told);
			tip += fmt::format("  done {} time{} to this kind of thing\n  {}", op.tried, op.tried == 1 ? "" : "s", why);
			// (the scent's name, as the Ecology Kit's list has it)
			if (std::string typed = op.urge; typed.rfind("follow:", 0) == 0 || typed.rfind("avoid:", 0) == 0) {
				typed.erase(0, typed.find(':') + 1);
				typed.erase(std::min(typed.size(), typed.find(':')));
				if (typed != "own-trail" && typed != "kindred")
					tip += fmt::format("\n  (\"{}\" among the Ecology Kit's scents)", typed);
			}
			ImGuiUtils::SetTooltip("%s", tip.c_str());
		}
	}
	dl->AddLine(ImVec2(o.x + barX, o.y), ImVec2(o.x + barX, o.y + v.options.size() * rowH + 2), IM_COL32(60, 66, 80, 255));
	ImGui::Dummy(ImVec2(barX + barW + 40, v.options.size() * rowH + 6));
	ImGui::EndChild();
	// the key under the box, from the left (it no longer fits under the bars)
	dl = ImGui::GetWindowDrawList();
	ImVec2 kp = ImGui::GetCursorScreenPos() + ImVec2(6, 5);
	const float left = kp.x, right = kp.x + barX + barW + 50;
	int rows = 1;
	auto key = [&](int kind, const char* name) {
		const float w = 14 + ImGui::CalcTextSize(name).x;
		if (kp.x > left && kp.x + w > right) // (longer words, in some languages)
			kp = ImVec2(left, kp.y + 16), rows++;
		kindKey(dl, kp, 10, kind);
		dl->AddText(kp + ImVec2(14, -3), DIM, name);
		kp.x += w + 16;
	};
	for (int kk = 0; kk < 4; kk++)
		key(kk, KIND_NAME[kk]);
	key(4, "curiosity");
	key(5, "your word");
	ImGui::Dummy(ImVec2(barX + barW + 64, 4 + 16.0f * rows));
	ImGui::Text("Doing: %s%s", optionLabel(v.options[0]).c_str(), v.busy ? "" : " (done; about to choose again)");
	// (its bars reach almost to the box's scroll bar; owner, 2026-12-05: "the
	// last choices bars might as well extend closer to the scrollbar")
	OutcomesList(v, barX, barW + 40);
}

// what it believes brings things about (HomeostatMind, "Superstitions"), and how many others do
void BeliefsPart(const MindView& v, const Agent* self) {
	std::vector<std::pair<const MindView::Belief*, int>> held; // and how many others hold it
	for (auto& b : v.beliefs)
		if (b.strength >= 0.15f)
			held.push_back({&b, 0});
	if (held.empty())
		return;
	if (!KitSection("Superstitions"))
		return;
	// (three of them, its strongest; but one that it shares is not left out:
	// late, 2027-01-02)
	if (held.size() > 3) {
		for (auto& h : held)
			h.second = Believers::count(*h.first, self).n;
		auto shared = std::max_element(held.begin() + 2, held.end(), [](auto& a, auto& b) { return a.second < b.second; });
		if (shared->second > 0)
			std::swap(held[2], *shared);
		held.resize(3);
	}
	for (auto& [b, others] : held) {
		others = Believers::count(*b, self).n;
		static const char* const does[][2] = {{"stop the rain", "make it rain"}, {"end a storm", "bring a storm"}, {"end a heatwave", "bring a heatwave"}, {"stop the snow", "make it snow"},
			{"bring the morning", "bring the night"}, {"make the hand go away", "make the hand come"}, {"", "make food turn up"}, {"", "bring a friend"}, {"make an enemy leave", ""},
			{"get well", ""}, {"stop hurting", ""}, {"feel less afraid", ""}, {"feel less lonely", ""}};
		const char* what = does[std::clamp(b->happening, 0, (int)std::size(does) - 1)][b->comes];
		std::string s = b->category < 0 ? fmt::format("To {}: {}. ", what, verb(b->decision, false)) : fmt::format("To {}: {} the {}. ", what, verb(b->decision), thing(b->category));
		s += b->strength < 0.25f ? "They wonder if it works." : b->strength < 0.5f ? "They think it works." : b->strength < 0.8f ? "They believe in it." : "They are certain of it.";
		if (b->worked > 0)
			s += b->worked == 1 ? " It has seemed to work once." : b->worked == 2 ? " It has seemed to work twice." : fmt::format(" It has seemed to work {} times.", b->worked);
		else if (b->tries > 0)
			s += " It has not worked for them yet.";
		else if (b->seen > 0)
			s += " They have only seen others do it.";
		s += others == 0 ? " Nobody else thinks so." : fmt::format(" {} other{} think{} so too.", others, others == 1 ? "" : "s", others == 1 ? "s" : "");
		if (b->doubting)
			s += " This time they are leaving it out, to see.";
		ImGui::Bullet();
		ImGui::TextWrapped("%s", s.c_str());
	}
}

void LearnedPage(const MindView& v) {
	if (v.lessons.empty()) {
		ImGui::TextWrapped("They have not learned anything from experience yet.");
		return;
	}
	// rows: kinds of things (most experienced first), then individuals;
	// columns: the actions it has learned about
	struct Row {
		int category = -1, count = 0;
		std::string who, label;
	};
	std::map<std::pair<int, std::string>, Row> found; // by kind, or by creature
	std::vector<std::string> cols; // headings: decisions with the same word share one
	for (auto& l : v.lessons) {
		if (l.decision == 10 || l.decision == 11 || l.decision == 26 || l.decision == 27 || l.decision == 0)
			continue; // walking and staying still: not about the thing
		Row& r = found[{l.who.empty() ? l.category : -2, l.who}];
		r.category = l.category;
		r.who = l.who;
		r.count += l.count;
		if (std::find(cols.begin(), cols.end(), shortVerb(l.decision)) == cols.end())
			cols.push_back(shortVerb(l.decision));
	}
	// (all of them: only the 13 most tried were listed until 2026-12-29, and
	// food was past the cut for 72 of the 73 creatures of a test world who
	// knew it: late, "should food be on this list?")
	std::vector<Row> rows;
	for (auto& [key, r] : found) {
		r.label = r.who.empty() ? (r.category < 0 ? std::string("(by themselves)") : thing(r.category)) : nameOf(r.who);
		rows.push_back(r);
	}
	// food, fruit, and drink on top, what people look for (owner, 2026-12-29);
	// then the other kinds, those most dealt with first; then creatures by name
	auto place = [](const Row& r) {
		return !r.who.empty() ? 4 : r.category == 6 ? 0 : r.category == 25 ? 1 : r.category == 7 ? 2 : 3;
	};
	std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
		const int pa = place(a), pb = place(b);
		return pa != pb ? pa < pb : a.count > b.count;
	});
	// Needs rise on their own while it does anything, so nearly everything
	// raises some need: each lesson is judged against its usual result
	// (the median), green better, red worse, scaled to the widest spread
	std::vector<float> values;
	for (auto& l : v.lessons)
		values.push_back(l.value);
	std::sort(values.begin(), values.end());
	float usual = values[values.size() / 2], spread = 0.001f;
	for (float x : values)
		spread = std::max(spread, std::fabs(x - usual));
	// in the decisions' order
	std::sort(cols.begin(), cols.end(), [](const std::string& a, const std::string& b) {
		auto order = [](const std::string& w) { for (int d = 0; d < 64; d++) if (w == shortVerb(d)) return d; return 99; };
		return order(a) < order(b);
	});
	KitNoteColored(ImVec4(0.6f, 0.62f, 0.68f, 1), Cues::on() ? "What they expect from each, against their usual result: blue + better, orange - worse. Dot size: how often." : "What they expect from each, against their usual result: green better, red worse. Dot size: how often.");
	if (std::any_of(v.lessons.begin(), v.lessons.end(), [](const MindView::Lesson& l) { return l.pats || l.slaps; }))
		KitNoteColored(ImVec4(0.6f, 0.62f, 0.68f, 1), Cues::on() ? "A ring: you have tickled (blue, whole) or slapped (orange, broken) them for it." : "A ring: you have tickled (green) or slapped (red) them for it.");
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 o = ImGui::GetCursorScreenPos();
	const float labelW = 120, ch = 26;
	float cw = 58;
	for (auto& c : cols)
		cw = UiLanguage::room(cw, {c.c_str()}, 6);
	// (no wider than the game's window: then every other heading stands lower,
	// so that each has the room of two)
	const float widest = cw, across = ImGui::GetIO().DisplaySize.x - 60 - labelW - ImGui::GetStyle().ScrollbarSize;
	if (cw > 58)
		cw = std::max(58.f, std::min(cw, std::floor(across / cols.size())));
	const float lower = cw < widest ? 14 : 0;
	for (size_t j = 0; j < cols.size(); j++) {
		const char* t = cols[j].c_str();
		ImVec2 ts = ImGui::CalcTextSize(t);
		dl->AddText(ImVec2(std::min(o.x + labelW + j * cw + cw / 2 - ts.x / 2, o.x + labelW + cols.size() * cw + ImGui::GetStyle().ScrollbarSize - ts.x), o.y + (j % 2 ? lower : 0)), DIM, t);
	}
	// the rows scroll beneath the headings, which stay
	ImGui::Dummy(ImVec2(labelW + cols.size() * cw, 16 + lower));
	bool anyone = false;
	for (auto& r : rows)
		anyone |= !r.who.empty();
	const float foot = anyone ? ImGui::GetTextLineHeightWithSpacing() * 2 : 0;
	const float tall = rows.size() * ch + 4, seen = std::min(tall, std::max(13 * ch + 4, ImGui::GetContentRegionAvail().y - foot));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::BeginChild("learned", ImVec2(labelW + cols.size() * cw + ImGui::GetStyle().ScrollbarSize + 2, seen));
	ImGui::PopStyleVar();
	dl = ImGui::GetWindowDrawList();
	const float y0 = ImGui::GetCursorScreenPos().y;
	for (size_t i = 0; i < rows.size(); i++) {
		const std::string &label = rows[i].label, &who = rows[i].who;
		const int cat = rows[i].category;
		dl->AddText(ImVec2(o.x + 4, y0 + i * ch + 5), who.empty() ? TEXT : IM_COL32(226, 170, 210, 255), label.c_str());
		for (size_t j = 0; j < cols.size(); j++) {
			ImVec2 a(o.x + labelW + j * cw + 2, y0 + i * ch + 2), b(a.x + cw - 4, a.y + ch - 4);
			dl->AddRectFilled(a, b, IM_COL32(40, 44, 55, 255));
			const MindView::Lesson* l = nullptr;
			for (auto& x : v.lessons)
				if (cols[j] == shortVerb(x.decision) && x.who == who && (who.empty() ? x.category == cat : true) && (!l || x.count > l->count))
					l = &x;
			if (!l)
				continue;
			float val = std::clamp((l->value - usual) / spread, -1.0f, 1.0f);
			ImU32 col = val >= 0 ? IM_COL32((int)(70 + 60 * (1 - val)), (int)(150 + 90 * val), 110, 255) : IM_COL32((int)(190 - 60 * val), 80, 80, 255);
			const bool touched = l->slaps || l->pats;
			float r = 4 + std::min(9.0f, l->count * 0.7f);
			if (touched) // (room for the ring)
				r = std::min(r, 7.0f);
			ImVec2 cc((a.x + b.x) / 2, (a.y + b.y) / 2);
			dl->AddCircleFilled(cc, r, Cues::dot(val, col), 20);
			if (Cues::on())
				Cues::sign(dl, cc, r, val >= 0);
			const bool slapped = l->slaps >= l->pats;
			if (touched && slapped && Cues::on()) // (your own part in it)
				Cues::brokenRing(dl, cc, r + 3.0f, worse(), 2.0f);
			else if (touched)
				dl->AddCircle(cc, r + 3.0f, slapped ? worse() : better(), 24, 2.0f);
			if (ImGuiUtils::PointerIn(a, b)) {
				std::string tip = fmt::format("{} {}: done {} time{}\n", verb(l->decision), label, l->count, l->count == 1 ? "" : "s");
				if (l->slaps)
					tip += fmt::format("  you slapped them for it {} time{}\n", l->slaps, l->slaps == 1 ? "" : "s");
				if (l->pats)
					tip += fmt::format("  you tickled them for it {} time{}\n", l->pats, l->pats == 1 ? "" : "s");
				std::vector<std::pair<float, int>> ch2;
				for (int k = 0; k < 17; k++)
					if (std::fabs(l->delta[k]) > 0.01f)
						ch2.push_back({std::fabs(l->delta[k]), k});
				std::sort(ch2.rbegin(), ch2.rend());
				for (size_t k = 0; k < ch2.size() && k < 5; k++) {
					int d = ch2[k].second;
					tip += fmt::format("  {} {} by {:.0f}%\n", l->delta[d] < 0 ? "eases" : "raises", NEED_NAMES[d], std::fabs(l->delta[d]) * 100);
				}
				if (ch2.empty())
					tip += "  changes nothing they can tell";
				// and how it goes by the numbers there
				for (int side = 0; who.empty() && side < 3; side++)
					for (auto& sd : v.sided) {
						if (sd.side != side || sd.category != cat || sd.decision != l->decision || (sd.count == 0 && sd.seen <= 0))
							continue;
						static const char* const WHEN[] = {"When outnumbered", "When even", "With friends near"};
						std::vector<std::pair<float, int>> most;
						for (int k = 0; k < 17; k++)
							if (std::fabs(sd.delta[k]) > 0.01f)
								most.push_back({std::fabs(sd.delta[k]), k});
						std::sort(most.rbegin(), most.rend());
						if (tip.back() != '\n')
							tip += "\n";
						tip += sd.count == 0 ? fmt::format("{} (only seen in others):\n", WHEN[side]) : fmt::format("{} ({} time{}):\n", WHEN[side], sd.count, sd.count == 1 ? "" : "s");
						for (size_t k = 0; k < most.size() && k < 3; k++)
							tip += fmt::format("  {} {} by {:.0f}%\n", sd.delta[most[k].second] < 0 ? "eases" : "raises", NEED_NAMES[most[k].second], most[k].first * 100);
						if (most.empty())
							tip += "  changes nothing they can tell\n";
					}
				ImGuiUtils::SetTooltip("%s", tip.c_str());
			}
		}
	}
	ImGui::Dummy(ImVec2(labelW + cols.size() * cw, rows.size() * ch));
	ImGui::EndChild();
	if (anyone)
		ImGui::TextDisabled("Names in pink are creatures this creature knows one by one.");
}

void MapPage(const MindView& v) {
	MetaRoom* m = world.map ? world.map->metaRoomAt(v.x, v.y) : nullptr;
	int w = 0, h = 0;
	const bool below = KitMapShowsBelow();
	Texture pic = KitMapPicture(m, w, h, below);
	if (!m || !pic) {
		ImGui::TextWrapped("No map to show here.");
		return;
	}
	ImGui::TextColored(ImVec4(0.6f, 0.62f, 0.68f, 1), "The world as they remember it:");
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 o = ImGui::GetCursorScreenPos();
	ImGui::KeepLeftToRight kept(o.x, o.x + w); // (a map, with its marks and the mouse on it)
	ImGui::Image(pic.as<ImTextureID>(), ImVec2((float)w, (float)h));
	float sx = (float)w / m->width(), sy = (float)h / KitMapHeight(m, below); // (Old Albia too, if shown)
	// (marks in Old Albia, while it is not shown, are kept, only not drawn:
	// owner, 2026-12-07, its creatures remember it either way)
	dl->PushClipRect(o - ImVec2(12, 12), o + ImVec2((float)w + 12, (float)h), true);
	auto at = [&](float x, float y) { return ImVec2(o.x + (x - m->x()) * sx, o.y + (y - m->y()) * sy); };
	// where it has been: brighter, more recently
	for (auto& s : v.visited) {
		float age = s.last ? secondsOf(v.tick - s.last) / 600.0f : 1.0f; // fades over 10 minutes
		age = std::clamp(age, 0.0f, 1.0f);
		ImU32 col = IM_COL32((int)(60 + 150 * (1 - age)), (int)(90 + 140 * (1 - age)), (int)(150 + 100 * (1 - age)), 200);
		ImVec2 a = at(s.x, s.y), b = at(s.x + s.w, s.y + s.h);
		ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2);
		dl->AddRectFilled(c - ImVec2(2, 2), c + ImVec2(2, 2), col);
	}
	for (auto& r : v.rides)
		dl->AddLine(at(r.x, r.fromY), at(r.x, r.toY), IM_COL32(255, 200, 90, 255), 2.0f);
	ImVec2 mouse = ImGuiUtils::PointerHere();
	std::string tip;
	for (auto& f : v.food) {
		ImVec2 c = at(f.x, f.y);
		float r = 3 + 4 * std::clamp(f.confidence, 0.0f, 1.0f);
		dl->AddCircleFilled(c, r, IM_COL32(120, 220, 110, 255), 16);
		dl->AddCircle(c, r, IM_COL32(20, 60, 20, 255), 16);
		float dx = mouse.x - c.x, dy = mouse.y - c.y;
		if (dx * dx + dy * dy < 49)
			tip = fmt::format("Food here: last seen or eaten {} ago, {} meal{}, {} sure", secondsText(secondsOf(v.tick - f.last)),
				f.meals, f.meals == 1 ? "" : "s", f.confidence > 0.7f ? "quite" : f.confidence > 0.4f ? "fairly" : "not very");
	}
	for (auto& r : v.rides) {
		ImVec2 a = at(r.x, std::min(r.fromY, r.toY)), b = at(r.x, std::max(r.fromY, r.toY));
		if (mouse.x > a.x - 4 && mouse.x < a.x + 4 && mouse.y > a.y && mouse.y < b.y)
			tip = fmt::format("A ride they know: {} {} time{}", r.toY < r.fromY ? "up" : "down", r.uses, r.uses == 1 ? "" : "s");
	}
	for (auto& pm : v.places) {
		if (pm.visits == 0 || (pm.goodFor.empty() && !pm.avoided))
			continue;
		ImVec2 c = at(pm.x, pm.floor - 20);
		if (pm.avoided) {
			dl->AddLine(c - ImVec2(4, 4), c + ImVec2(4, 4), Cues::word(Cues::Bad, IM_COL32(235, 90, 80, 255)), 2.0f);
			dl->AddLine(c + ImVec2(-4, 4), c + ImVec2(4, -4), Cues::word(Cues::Bad, IM_COL32(235, 90, 80, 255)), 2.0f);
		} else if (Cues::on()) { // (a diamond, not another dot beside the food's)
			Cues::symbol(dl, c, 3, 4.5f, IM_COL32(250, 215, 100, 255));
		} else {
			dl->AddCircleFilled(c, 4, IM_COL32(250, 215, 100, 255), 12);
			dl->AddCircle(c, 4, IM_COL32(90, 70, 20, 255), 12);
		}
		float mdx = mouse.x - c.x, mdy = mouse.y - c.y;
		if (mdx * mdx + mdy * mdy < 36) {
			std::string good;
			for (size_t i = 0; i < pm.goodFor.size(); i++)
				good += (i == 0 ? "" : i + 1 < pm.goodFor.size() ? ", " : pm.goodFor.size() > 2 ? ", and " : " and ") + std::string(needForIndex(pm.goodFor[i]));
			tip = pm.avoided ? fmt::format("Room {}: a room they keep away from", pm.room) : fmt::format("Room {}: a favourite place {}", pm.room, good);
		}
	}
	ImVec2 here = at(v.x, v.y);
	dl->AddTriangleFilled(here + ImVec2(0, -9), here + ImVec2(-6, 3), here + ImVec2(6, 3), IM_COL32(255, 255, 255, 255));
	dl->PopClipRect();
	if (here.y > o.y + h + 3) // (in Old Albia, not shown: no tooltip for an unseen mark)
		here = ImVec2(-1000, -1000);
	if (mouse.y > o.y + h)
		tip.clear();
	if (!tip.empty())
		ImGuiUtils::SetTooltip("%s", tip.c_str());
	if (ImGuiUtils::PointerIn(here - ImVec2(8, 10), here + ImVec2(8, 5)))
		ImGuiUtils::SetTooltip("Where they are now");
	kept.End();
	// key, each mark drawn as it is on the map
	ImVec2 k = ImGui::GetCursorScreenPos() + ImVec2(4, 4);
	const char* labels[6] = {"been there (brighter: lately)", "food they remember", "lift rides they know", "where they are now", "a favourite place", "a room they keep away from"};
	for (int i = 0; i < 6; i++) {
		ImVec2 p = k + ImVec2((i % 2) * 300.0f, (i / 2) * 18.0f);
		ImVec2 c = p + ImVec2(5, 5);
		switch (i) {
			case 0: // dim to bright, as the dots fade
				dl->AddRectFilled(c - ImVec2(5, 2), c - ImVec2(1, -2), IM_COL32(60, 90, 150, 255));
				dl->AddRectFilled(c + ImVec2(1, -2), c + ImVec2(5, 2), IM_COL32(210, 230, 250, 255));
				break;
			case 1:
				dl->AddCircleFilled(c, 5, IM_COL32(120, 220, 110, 255), 16);
				dl->AddCircle(c, 5, IM_COL32(20, 60, 20, 255), 16);
				break;
			case 2:
				dl->AddLine(c - ImVec2(0, 6), c + ImVec2(0, 6), IM_COL32(255, 200, 90, 255), 2.0f);
				break;
			case 3:
				dl->AddTriangleFilled(c + ImVec2(0, -7), c + ImVec2(-5, 4), c + ImVec2(5, 4), IM_COL32(255, 255, 255, 255));
				break;
			case 4:
				if (Cues::on()) {
					Cues::symbol(dl, c, 3, 4.5f, IM_COL32(250, 215, 100, 255));
					break;
				}
				dl->AddCircleFilled(c, 4, IM_COL32(250, 215, 100, 255), 12);
				dl->AddCircle(c, 4, IM_COL32(90, 70, 20, 255), 12);
				break;
			case 5:
				dl->AddLine(c - ImVec2(4, 4), c + ImVec2(4, 4), Cues::word(Cues::Bad, IM_COL32(235, 90, 80, 255)), 2.0f);
				dl->AddLine(c + ImVec2(-4, 4), c + ImVec2(4, -4), Cues::word(Cues::Bad, IM_COL32(235, 90, 80, 255)), 2.0f);
				break;
		}
		dl->AddText(p + ImVec2(16, -3), DIM, labels[i]);
	}
	ImGui::Dummy(ImVec2((float)w, 60));
	KitMapBelowCheckbox(m);
	ImGui::TextDisabled("%zu places, %zu food places, %zu rides remembered", v.visited.size(), v.food.size(), v.rides.size());
}


void PlacesPage(const MindView& v) {
	std::vector<const MindView::PlaceMemory*> been;
	int heardOf = 0;
	for (auto& pm : v.places) {
		if (pm.visits > 0)
			been.push_back(&pm);
		else
			heardOf++;
	}
	if (been.empty()) {
		ImGui::TextWrapped("They do not remember any rooms yet.");
		return;
	}
	std::sort(been.begin(), been.end(), [](auto* a, auto* b) { return a->here != b->here ? a->here : a->ticks > b->ticks; });
	// the page's own width, its text wrapped to it (owner, 2026-11-21: the
	// list of who it longs for, on one line, made the kit as wide as the
	// screen)
	const float pageW = 660;
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + pageW);
	ImGui::TextColored(ImVec4(0.6f, 0.62f, 0.68f, 1), "The rooms they remember, where they spent most time first. How they felt there is against how they feel anywhere.");
	if (!v.longing.empty()) {
		auto longing = v.longing;
		std::sort(longing.begin(), longing.end(), [](auto& a, auto& b) { return a.second > b.second; });
		// the strongest by name, the rest counted (all of them on hover)
		const size_t shown = 8;
		std::string who, all;
		for (size_t k = 0; k < longing.size(); k++) {
			auto& [m, L] = longing[k];
			std::string one = fmt::format("{} ({})", nameOf(m), L > 0.6f ? "strongly" : L > 0.15f ? "enough to look" : "a little");
			if (k < shown)
				who += (who.empty() ? "" : ", ") + one;
			all += (all.empty() ? "" : ", ") + one;
		}
		if (longing.size() > shown)
			who += fmt::format(", and {} more", longing.size() - shown);
		ImGui::TextColored(ImVec4(0.89f, 0.67f, 0.82f, 1), "Longs to find again: %s", who.c_str());
		if (longing.size() > shown && ImGui::BeginItemTooltip()) {
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 45);
			ImGui::TextUnformatted(all.c_str());
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}
	ImGui::PopTextWrapPos();
	// (beneath the memory map since 2026-12-01: shorter, so the kit fits)
	// (260 high until 2026-12-05, then 150; owner: "shorten the bottom
	// section, where there is already a scroll bar", then "regardless of
	// including the Old Albia map, let's reduce the height of the remembered
	// places section")
	ImGui::BeginChild("places", ImVec2(pageW, 96), false);
	const ImVec4 green = Cues::word(Cues::Good, ImVec4(0.55f, 0.85f, 0.55f, 1)), red = Cues::word(Cues::Bad, ImVec4(0.92f, 0.5f, 0.45f, 1)), pink(0.89f, 0.67f, 0.82f, 1);
	ImGui::PushTextWrapPos(0);
	for (auto* pm : been) {
		float dx = pm->x - v.x, dy = pm->floor - v.y;
		std::string where = pm->here ? "here"
							: std::fabs(dx) < 400 ? "near by"
							: fmt::format("{} {}", std::fabs(dx) > 2500 ? "far" : "a way", dx < 0 ? "west" : "east");
		if (!pm->here && std::fabs(dy) >= 150)
			where += dy < 0 ? ", higher up" : ", lower down";
		ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.55f, 1), "Room %d", pm->room);
		ImGui::SameLine();
		ImGui::TextDisabled("(%s): %d visit%s, %s there, last %s", where.c_str(), pm->visits, pm->visits == 1 ? "" : "s",
			secondsText(secondsOf((unsigned int)pm->ticks)).c_str(), pm->here ? "now" : (secondsText(secondsOf(v.tick > pm->last ? v.tick - pm->last : 0)) + " ago").c_str());
		ImGui::Indent(14);
		if (!pm->goodFor.empty()) {
			std::string good;
			for (size_t i = 0; i < pm->goodFor.size(); i++)
				good += (i == 0 ? "" : i + 1 < pm->goodFor.size() ? ", " : pm->goodFor.size() > 2 ? ", and " : " and ") + std::string(needForIndex(pm->goodFor[i]));
			ImGui::TextColored(green, "Favourite place %s", good.c_str());
		}
		if (pm->avoided) {
			std::vector<std::pair<float, int>> worse;
			for (int need : {0, 3, 4, 9, 13, 14})
				if (pm->feel[need] > 0.005f)
					worse.push_back({pm->feel[need], need});
			std::sort(worse.rbegin(), worse.rend());
			std::string why;
			for (size_t k = 0; k < worse.size() && k < 2; k++) {
				std::string n = NEED_NAMES[worse[k].second];
				for (auto& ch : n)
					ch = (char)tolower((unsigned char)ch);
				why += (why.empty() ? "" : " and ") + (n == "suffocate" ? std::string("breathless") : n);
			}
			ImGui::TextColored(red, "Keeps away: they felt %s there", why.empty() ? "worse" : why.c_str());
		}
		if (pm->felt && pm->goodFor.empty() && !pm->avoided) {
			// its needs' biggest differences there, either way
			std::vector<std::pair<float, int>> diff;
			for (int k = 0; k < 17; k++)
				if (std::fabs(pm->feel[k]) > 0.02f)
					diff.push_back({std::fabs(pm->feel[k]), k});
			std::sort(diff.rbegin(), diff.rend());
			std::string felt;
			for (size_t k = 0; k < diff.size() && k < 3; k++)
				felt += fmt::format("{}{} {}", felt.empty() ? "" : ", ", NEED_NAMES[diff[k].second], pm->feel[diff[k].second] < 0 ? "eased" : "rose");
			if (!felt.empty())
				ImGui::TextDisabled("Felt there: %s", felt.c_str());
		}
		if (!pm->things.empty()) {
			auto things = pm->things;
			std::sort(things.begin(), things.end(), [](auto& a, auto& b) { return a.second > b.second; });
			std::string seen;
			for (size_t k = 0; k < things.size() && k < 6; k++)
				seen += fmt::format("{}{}{}", seen.empty() ? "" : ", ", thing(things[k].first), things[k].second > 1 ? fmt::format(" ({})", things[k].second) : "");
			ImGui::TextWrapped("Saw: %s%s", seen.c_str(), things.size() > 6 ? ", ..." : "");
		}
		if (!pm->met.empty()) {
			std::string met;
			for (size_t k = 0; k < pm->met.size() && k < 5; k++)
				met += (met.empty() ? "" : ", ") + nameOf(pm->met[k].first);
			ImGui::PushStyleColor(ImGuiCol_Text, pink);
			ImGui::TextWrapped("Met: %s%s", met.c_str(), pm->met.size() > 5 ? ", ..." : "");
			ImGui::PopStyleColor();
		}
		ImGui::Unindent(14);
		ImGui::Spacing();
	}
	ImGui::PopTextWrapPos();
	ImGui::EndChild();
	ImGui::TextDisabled("%zu room%s been in; %d more seen next door", been.size(), been.size() == 1 ? "" : "s", heardOf);
}

// Its dreams (Dreams.h): what it dreamt of in its last sleep, whether it
// had nightmares, and the day's moments waiting for its next sleep,
// strongest first
void DreamsPage(oldCreature* c) {
	if (!c || Dreams::off()) {
		KitNote("Dreams are switched off.");
		return;
	}
	const Dreams::State& s = c->dreams;
	if (c->isAsleep() && s.frames > 0)
		KitNote("Asleep and dreaming%s.", s.troubled ? " (a troubled night)" : s.night == 's' ? " (soothed)" : "");
	else if (c->isAsleep())
		KitNote("Asleep; their dreams come after a minute or so of deep sleep%s.", s.troubled ? " (a troubled night)" : "");
	if (s.lastDreams.empty())
		KitNote("They have not dreamt yet.");
	else {
		const unsigned int ago = world.worldtickcount > s.lastSleepTick ? world.worldtickcount - s.lastSleepTick : 0;
		const char* night = s.lastNightmare == 'w' ? "; a nightmare woke them" : s.lastNightmare == 's' ? "; a nightmare was soothed" : s.lastNightmare == 'y' ? "; they had nightmares" : "";
		KitNote("Last time they slept (woke %s ago%s), they dreamt of:", secondsText(ago / 10.0f).c_str(), night);
		for (auto& d : s.lastDreams)
			ImGui::BulletText("%s", d.c_str());
	}
	auto reel = Dreams::reelWords(c);
	ImGui::Spacing();
	if (reel.empty())
		KitNote("Nothing from today is waiting to be dreamt.");
	else {
		KitNote("Waiting for their next sleep, strongest first:");
		for (auto& d : reel)
			ImGui::BulletText("%s", d.c_str());
	}
}

void MoodPage(const MindView& v) {
	if (v.mood.size() < 2) {
		ImGui::TextWrapped("Not enough time has passed to show their mood.");
		return;
	}
	// (what it shows is in its tip: a line of its own until 2026-12-06, when
	// the owner asked again for a smaller Feelings tab)
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float axisW = 44; // room for the y axis's labels
	ImVec2 o = ImGui::GetCursorScreenPos() + ImVec2(axisW, 6);
	const float W = 316, H = 76; // half the height it was (owner, 2026-12-01); 600 wide until 2026-12-05 (owner: "make the graph at the bottom less wide"); 420 x 110 until 2026-12-06
	// the y axis: how content, 0-100% (labelled every 50%, so the labels fit)
	for (int g = 0; g <= 4; g += 2) {
		std::string t = fmt::format("{}%", g * 25);
		ImVec2 ts = ImGui::CalcTextSize(t.c_str());
		dl->AddText(ImVec2(o.x - ts.x - 6, o.y + H * (1 - g / 4.0f) - ts.y / 2), DIM, t.c_str());
	}
	dl->AddRectFilled(o, o + ImVec2(W, H), IM_COL32(30, 33, 41, 255));
	for (int g = 1; g < 4; g++)
		dl->AddLine(o + ImVec2(0, H * g / 4), o + ImVec2(W, H * g / 4), IM_COL32(48, 52, 64, 255));
	unsigned int t0 = v.mood.front().tick, t1 = std::max(v.mood.back().tick, t0 + 1);
	auto px = [&](unsigned int t) { return o.x + W * (t - t0) / (float)(t1 - t0); };
	float stretch = o.x; // (where the strongest need's color below began)
	auto kindAt = [&](size_t i) { return v.mood[i].strongest >= 0 && v.mood[i].strength > 0.3f ? (int)NEED_KIND[v.mood[i].strongest] : -1; };
	for (size_t i = 1; i < v.mood.size(); i++) {
		auto &a = v.mood[i - 1], &b = v.mood[i];
		ImVec2 pa(px(a.tick), o.y + H * (1 - a.content)), pb(px(b.tick), o.y + H * (1 - b.content));
		dl->AddLine(pa, pb, IM_COL32(120, 210, 140, 255), 2.0f);
		if (b.strongest >= 0 && b.strength > 0.3f)
			dl->AddRectFilled(ImVec2(pa.x, o.y + H + 4), ImVec2(pb.x + 1, o.y + H + 16), kindColor(NEED_KIND[b.strongest]));
		if (Cues::on()) { // (each stretch of one kind with its symbol)
			if (const int k = kindAt(i); i + 1 == v.mood.size() || kindAt(i + 1) != k) {
				if (k >= 0 && pb.x - stretch >= 11)
					Cues::symbolOn(dl, ImVec2((stretch + pb.x) / 2, o.y + H + 10), KIND_SYMBOL[k], 4, kindColor(k));
				stretch = pb.x;
			}
		}
	}
	ImVec2 mouse = ImGuiUtils::PointerHere();
	if (mouse.x >= o.x && mouse.x <= o.x + W && mouse.y >= o.y && mouse.y <= o.y + H + 16) {
		const MindView::Moment* best = &v.mood.front();
		for (auto& mm : v.mood)
			if (std::fabs(px(mm.tick) - mouse.x) < std::fabs(px(best->tick) - mouse.x))
				best = &mm;
		dl->AddLine(ImVec2(px(best->tick), o.y), ImVec2(px(best->tick), o.y + H), IM_COL32(255, 255, 255, 90));
		ImGuiUtils::SetTooltip("%s ago: %.0f%% content%s%s\n(the line: how content they have been; the colour below: their strongest need at the time)",
			secondsText(secondsOf(v.tick - best->tick)).c_str(), best->content * 100,
			best->strongest >= 0 && best->strength > 0.3f ? ", most of all " : "",
			best->strongest >= 0 && best->strength > 0.3f ? fmt::format("{} ({:.0f}%)", NEED_NAMES[best->strongest], best->strength * 100).c_str() : "");
	}
	std::string span = fmt::format("{} ago", secondsText(secondsOf(t1 - t0)));
	dl->AddText(o + ImVec2(0, H + 20), DIM, span.c_str());
	ImVec2 ns = ImGui::CalcTextSize("now");
	dl->AddText(o + ImVec2(W - ns.x, H + 20), DIM, "now");
	ImGui::Dummy(ImVec2(axisW + W, H + 40));
}

// a bulleted list in columns, read down each one (the Words tab's lists,
// so the tab is not so tall: owner, 2026-12-01)
// how wide ColumnList(items, cols) draws: each column as wide as its widest
// bullet line, with the table's cell padding
float ColumnListWidth(const std::vector<std::string>& items, int cols, float extra = 0) {
	if (items.empty())
		return 0;
	cols = std::max(1, std::min(cols, (int)items.size()));
	size_t rows = (items.size() + cols - 1) / cols;
	const ImGuiStyle& st = ImGui::GetStyle();
	float w = 0;
	for (int k = 0; k < cols; k++) {
		float widest = 0;
		for (size_t r = 0; r < rows; r++)
			if (size_t i = k * rows + r; i < items.size())
				widest = std::max(widest, ImGui::CalcTextSize(items[i].c_str()).x);
		w += widest + extra + ImGui::GetTreeNodeToLabelSpacing() + st.CellPadding.x * 2;
	}
	return w;
}

// (after: drawn after each item, given its number)
void ColumnList(const char* id, const std::vector<std::string>& items, int cols, const std::function<void(size_t)>& after = {}) {
	if (items.empty())
		return;
	cols = std::max(1, std::min(cols, (int)items.size()));
	size_t rows = (items.size() + cols - 1) / cols;
	if (!ImGui::BeginTable(id, cols, ImGuiTableFlags_SizingFixedFit))
		return;
	for (size_t r = 0; r < rows; r++) {
		ImGui::TableNextRow();
		for (int k = 0; k < cols; k++) {
			ImGui::TableNextColumn();
			if (size_t i = k * rows + r; i < items.size()) {
				ImGui::BulletText("%s", items[i].c_str());
				if (after)
					after(i);
			}
		}
	}
	ImGui::EndTable();
}

// a small button after a name, to forget it (Caitlin, 2027-01-01: "the
// ability to unlearn words")
bool ForgetButton(int id) {
	ImGui::SameLine();
	ImGui::PushID(id);
	const bool pressed = ImGui::SmallButton("Forget");
	ImGui::PopID();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("They forget this name at once. They may learn it again from others who say it,\nunless it was made up and they know the game's word for the thing.");
	return pressed;
}

float ForgetButtonWidth() {
	return ImGui::CalcTextSize("Forget").x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x;
}

// the language system (creatures/Language.h): what it takes
// words to mean, how settled they are, and the colony's own words
void LanguagePart(oldCreature* c, const std::function<std::string(size_t)>& word) {
	if (!KitSection("Learning to talk"))
		return;
	std::string mixed, unsure, settled, fading, sound;
	// (the creature's words are its own: the same in every language)
	auto ownWords = [](const std::string& words) {
		const ImGui::TextAsIs asIs;
		ImGui::TextDisabled("%s", words.c_str());
	};
	int nSettled = 0;
	for (size_t i = 0; i < c->vocab.size() && i < engine.wordlist.size(); i++) {
		if (word(i).empty() || c->vocab[i] == 0)
			continue;
		WordMemory& m = Language::memoryOf(c, (int)i);
		bool known = c->vocab[i] >= WORD_KNOWN;
		if (known && i > 16 && i < 56) {
			if (m.guess < 0)
				sound += (sound.empty() ? "" : ", ") + word(i);
			else if (m.guess != Language::kindOfWord((int)i))
				mixed += fmt::format("{}\"{}\" ({} {})", mixed.empty() ? "" : ", ", word(i), UiLanguage::shown("takes it for"), word(Language::wordOfKind(m.guess)));
			else if (m.sure < 120)
				unsure += (unsure.empty() ? "" : ", ") + word(i);
		}
		if (known && Language::settled(m.stability))
			nSettled++, settled += (settled.empty() ? "" : ", ") + word(i);
		else if (!known && m.best >= WORD_KNOWN)
			fading += (fading.empty() ? "" : ", ") + word(i);
	}
	ImGui::Text("Phrases of up to %d word%s", Language::phraseLimit((int)c->getStage(), wordsKnown(c)), Language::phraseLimit((int)c->getStage(), wordsKnown(c)) == 1 ? "" : "s");
	if (!mixed.empty()) {
		ImGui::TextUnformatted("Mixed up");
		ownWords(mixed);
	}
	if (!unsure.empty()) {
		ImGui::TextUnformatted("Not sure yet (they say these with a \"?\")");
		ownWords(unsure);
	}
	if (!sound.empty()) {
		ImGui::TextUnformatted("Knows the sound, not what it means");
		ownWords(sound);
	}
	ImGui::Text("Kept for life (%d)", nSettled);
	if (settled.empty() || nSettled == wordsKnown(c))
		ImGui::TextDisabled("%s", settled.empty() ? "None yet: words settle when heard again after a while, and over sleep." : "Every word they know.");
	else
		ownWords(settled);
	if (!fading.empty()) {
		ImGui::TextUnformatted("Forgotten, but quick to come back");
		ownWords(fading);
	}

	// the colony's own names for things, and where each is said most
	// (counted at most once a second)
	struct Name {
		std::string word, thing, where;
		int users = 0;
	};
	static std::vector<Name> names;
	static unsigned int counted = 0;
	if (counted == 0 || world.tickcount < counted || world.tickcount - counted >= 10) {
		counted = std::max(1u, world.tickcount);
		std::map<std::pair<std::string, int>, std::map<std::string, int>> uses; // (word, kind) -> place -> creatures
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (!oc || !oc->isAlive())
				continue;
			std::string where = KitWhere(a.get());
			for (auto& [w, for_] : oc->ownNames)
				if (int kind = ownNameMeans(oc, w); kind >= 0)
					uses[std::make_pair(std::string(w), kind)][where]++;
		}
		names.clear();
		for (auto& [key, places] : uses) {
			Name n;
			n.word = key.first;
			n.thing = (size_t)Language::wordOfKind(key.second) < engine.wordlist.size() ? word(Language::wordOfKind(key.second)) : "something";
			int most = 0;
			for (auto& [place, k] : places) {
				n.users += k;
				if (k > most)
					most = k, n.where = place;
			}
			names.push_back(n);
		}
		std::sort(names.begin(), names.end(), [](const Name& a, const Name& b) { return a.users > b.users; });
	}
	ImGui::Spacing();
	ImGui::TextUnformatted("The colony's own names for things");
	if (names.empty())
		ImGui::TextDisabled("None yet. Creatures with no word for a thing may make one up, and the others take it up.");
	std::vector<std::string> said;
	for (size_t i = 0; i < names.size() && i < 16; i++)
		said.push_back(fmt::format("\"{}\" for {}: {}, most {}", names[i].word, names[i].thing, names[i].users, names[i].where));
	if (!said.empty()) {
		KitNote("How many creatures use each name, and where it is said most.");
		// one column, in a box that scrolls, seven rows high (two columns
		// until 2026-12-05; owner: "make The colony's own names for things a
		// single column that is scrollable")
		const float line = ImGui::GetTextLineHeightWithSpacing();
		ImGui::BeginChild("colonynames", ImVec2(0, std::min((float)said.size(), 7.0f) * line + 6), ImGuiChildFlags_None);
		for (auto& t : said)
			ImGui::BulletText("%s", t.c_str());
		ImGui::EndChild();
	}
}

// the words it knows, those it is learning, and its own names for things
// (CreatureSpeech.h; owner, 2026-11-22: "build the made-up names part, too")
void WordsPage(oldCreature* c) {
	auto word = [](size_t i) {
		std::string w = engine.wordlist[i];
		while (!w.empty() && w.back() == ' ')
			w.pop_back();
		return w;
	};
	// the words it knows in two lists (Caitlin, playtesting, 2026-12-12:
	// split them "into nouns and verbs/everything else"): C2's word list has
	// its 40 nouns, one for each kind of thing, at 16-55 ("me" first); the
	// rest are its verbs (0-15) and its words for feelings, "yes," "no,"
	// "look," "what" and "very" (56 on)
	auto isNoun = [](size_t i) { return i >= 16 && i < 16 + 40; };
	std::string nouns, others;
	int nNouns = 0, nOthers = 0;
	std::vector<std::pair<int, std::string>> learning;
	for (size_t i = 0; i < c->vocab.size() && i < engine.wordlist.size(); i++) {
		std::string w = word(i);
		if (w.empty() || c->vocab[i] == 0)
			continue;
		if (c->vocab[i] >= WORD_KNOWN) {
			if (isNoun(i))
				nouns += (nNouns++ ? ", " : "") + w;
			else
				others += (nOthers++ ? ", " : "") + w;
		} else
			learning.push_back({c->vocab[i], w});
	}
	// ("me" is known from birth: CreatureSpeech knowsWord)
	if ((c->vocab.size() <= 16 || c->vocab[16] < WORD_KNOWN) && !word(16).empty()) {
		nouns = word(16) + (nouns.empty() ? "" : ", " + nouns);
		nNouns++;
	}
	const int n = nNouns + nOthers;
	// its own names for things, in three columns below: the widest thing on
	// the page when it has many
	std::vector<std::string> own;
	std::vector<std::pair<std::string, int>> ownKeys; // (the name and kind of each)
	for (auto& [name, for_] : c->ownNames)
		for (auto& [category, v] : for_) {
			if (v < 24)
				continue;
			std::string thing = (size_t)Language::wordOfKind(category) < engine.wordlist.size() ? word(Language::wordOfKind(category)) : std::string();
			bool knows = ownNameMeans(c, name) == category;
			ownKeys.push_back({name, category});
			own.push_back(fmt::format("\"{}\": {}{}", name, thing.empty() ? "something" : thing, knows ? "" : fmt::format(" (learning, {:.0f}%)", std::min(99.0f, 100.0f * v / WORD_KNOWN))));
		}
	// the words wrap at 500, or as wide as that table where it is wider, so
	// they fill the page instead of leaving its right side empty (560 until
	// 2026-12-01, then 700, then 500; owner, 2026-12-06: the words should
	// reach the right of the page, which makes the tab shorter)
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(500.0f, ColumnListWidth(own, 3, ForgetButtonWidth()) - 8));
	const bool known = KitSection(fmt::format("Words they know ({})", n).c_str());
	if (c->imprintedOnHand) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1.0f), "Imprinted on the hand");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("As a baby they learned a word for your hand, so they heed what the hand says more than others do, all their life.");
	}
	if (known && n == 0)
		ImGui::TextDisabled("None yet: they speak their own tongue.");
	else if (known) {
		ImGui::Indent();
		ImGui::Text("Nouns (%d)", nNouns);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Words for kinds of things: food, toys, the hand, other creatures, and \"me.\"");
		if (nouns.empty())
			ImGui::TextDisabled("None yet.");
		else {
			const ImGui::TextAsIs asIs; // (the creatures' words, not the program's)
			ImGui::TextDisabled("%s", nouns.c_str());
		}
		ImGui::Text("Verbs and other words (%d)", nOthers);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Words for doing things, such as \"push,\" \"eat,\" and \"come,\" and the rest: feelings, \"yes,\" \"no,\" and questions.");
		if (others.empty())
			ImGui::TextDisabled("None yet.");
		else {
			const ImGui::TextAsIs asIs;
			ImGui::TextDisabled("%s", others.c_str());
		}
		ImGui::Unindent();
	}
	if (KitSection("Words they are learning")) {
		std::sort(learning.rbegin(), learning.rend());
		std::string some;
		for (size_t i = 0; i < learning.size() && i < 12; i++)
			some += fmt::format("{}{} ({:.0f}%)", i ? ", " : "", learning[i].second, 100.0f * learning[i].first / WORD_KNOWN);
		if (some.empty())
			ImGui::TextDisabled("None.");
		else {
			const ImGui::TextAsIs asIs;
			ImGui::TextDisabled("%s", some.c_str());
		}
	}
	if (KitSection("Names of their own for things")) {
		ImGui::PushID("ownnames");
		ColumnList("ownnames", own, 3, [&](size_t i) {
			if (ForgetButton((int)i))
				if (auto it = c->ownNames.find(ownKeys[i].first); it != c->ownNames.end()) {
					it->second.erase(ownKeys[i].second);
					if (it->second.empty())
						c->ownNames.erase(it);
				}
		});
		ImGui::PopID();
		if (own.empty())
			ImGui::TextDisabled("None yet. Tickle them and type a name for your hand, or point the hand at a thing (or hold it) and type a name for that.");
	}
	// (names for particular things, as "mushroom", a kind of fruit:
	// Language.h; owner, 2026-11-27)
	if (KitSection("Names for particular things")) {
		bool anyItem = false;
		std::pair<std::string, unsigned int> forget;
		int row = 0;
		ImGui::PushID("itemnames");
		for (auto& [name, for_] : c->itemNames)
			for (auto& [type, v] : for_) {
				if (v < 24)
					continue;
				anyItem = true;
				int kind = Language::kindOfType(type);
				std::string thing = kind >= 0 && (size_t)Language::wordOfKind(kind) < engine.wordlist.size() ? word(Language::wordOfKind(kind)) : std::string();
				bool knows = Language::itemNameMeans(c, name) == type;
				ImGui::BulletText("%s", fmt::format("\"{},\" a kind of {}{}", name, thing.empty() ? "thing" : thing,
											 knows ? "" : fmt::format(" (learning, {:.0f}%)", std::min(99.0f, 100.0f * v / WORD_KNOWN))).c_str());
				if (ForgetButton(row++))
					forget = {name, type};
			}
		ImGui::PopID();
		if (auto it = c->itemNames.find(forget.first); forget.second && it != c->itemNames.end()) {
			it->second.erase(forget.second);
			if (it->second.empty())
				c->itemNames.erase(it);
		}
		if (!anyItem)
			ImGui::TextDisabled("None yet. Point the hand at a thing (or hold it) while they look, and type a name for it, such as \"cheese\": they learn that name for that kind of thing, and still know what it is. The young learn these first.");
	}
	LanguagePart(c, word);
	ImGui::PopTextWrapPos();
}

} // namespace

void DrawMindKit() {
	KitCreatureHeader();
	if (!KitNeedsCreature())
		return;
	Agent* a = KitCreatureAgent();
	c2Creature* c = KitCreature();
	CreatureMind* mind = c ? c->getMind() : nullptr;
	MindView v;
	if (!mind || !mind->view(v)) {
		ImGui::TextWrapped("%s runs the original brain, which this kit cannot show (start with --mind homeostat).", KitCreatureName(a).c_str());
		return;
	}
	if (ImGui::BeginTabBar("mindtabs")) {
		if (KitTab("Feelings", KIT_PAGE_LINES)) {
			FeelingsPage(v);
			// how content it has been, beneath how it feels now (its own Mood
			// tab until 2026-12-01: the owner's kit audit)
			if (KitSection("Over time"))
				MoodPage(v);
			if (KitSection("Dreams"))
				DreamsPage(c);
			KitTabEnd();
		}
		if (KitTab("Choosing")) {
			ChoosingPage(v);
			KitTabEnd();
		}
		if (KitTab("Learned")) {
			BeliefsPart(v, a);
			LearnedPage(v);
			KitTabEnd();
		}
		if (KitTab("Genes")) {
			// its mind's inherited settings (on the Owner's Kit's Temperament
			// page until 2026-12-01: the owner's kit audit)
			MindGenesPage();
			KitTabEnd();
		}
		if (KitTab("Places")) {
			// the memory map and the places list in one tab (two until
			// 2026-12-01: the owner's kit audit)
			MapPage(v);
			if (KitSection("The places they remember"))
				PlacesPage(v);
			KitTabEnd();
		}
		if (KitTab("Words", KIT_PAGE_LINES)) {
			WordsPage(c);
			KitTabEnd();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
