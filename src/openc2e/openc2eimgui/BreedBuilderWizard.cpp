// The Breed Builder, step by step (owner, 2026-12-24; approved as a mock-up
// the same day): what it opens with, and a breed in seven short steps. All of
// it is the same project that Advanced (the tabs of BreedBuilder.cpp) works
// on, so a breed can go from one to the other at any step.

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "BreedPictures.h"
#include "common/devenv.h"
#include "BreedShelf.h"
#include "Breeds.h"
#include "ImGuiUtils.h"
#include "PixelText.h"
#include "UiLanguage.h"
#include "creatures/Achievements.h"
#include "creatures/BreedSlots.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Flight.h"
#include "creatures/Hopping.h"
#include "creatures/Recipes.h"
#include "creatures/Quirks.h"

#include <SDL3/SDL_filesystem.h>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fmt/format.h>
#include <fstream>
#include <imgui_internal.h>
#include <optional>
#include <random>
#include <sstream>
#include <tuple>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

namespace {

const char* const STEPS[7] = {"Start", "Look", "Colour", "Nature", "Abilities", "Egg and voice", "Finish"};
const char* const TABS[7] = {"Sprites", "Sprites", "Colour", "Genome", "Genome", "Egg", "Description"}; // (Advanced's)

const ImU32 PANEL = IM_COL32(23, 26, 32, 255), PANEL_EDGE = IM_COL32(52, 56, 66, 255), LIT = IM_COL32(34, 48, 74, 255), OVER = IM_COL32(31, 42, 61, 255), DIM = IM_COL32(150, 154, 164, 255), WHITE = IM_COL32(255, 255, 255, 255), COST = IM_COL32(227, 163, 107, 255);
const float PAD = 10, SPACE = 8;

int s_page = 0; // 0 the opening screen, 1-7 a step, -1 Advanced
bool s_fresh = false; // the project was made here, and nothing is done to it yet
bool s_toTop = false;
std::string s_name; // as typed
bool s_viewAdult = true, s_viewWalk = true;
bool s_viewTurn = false; // (not walking) turning round; else they stand as s_facing says
// the sheet worked on, and them turned the same way, to see it on
void WorkOn(int view) {
	s_drawView = view;
	s_viewWalk = !view, s_viewTurn = false, s_facing = view == 8 ? FACING_YOU : view == 9 ? FACING_AWAY : FACING_RIGHT;
}
// the way those beside the pages face, for all the previews to follow
int ViewFacing() {
	return s_viewWalk ? 0 : s_viewTurn ? FacingRound() : s_facing;
}
double s_said = 0; // when the message shown came up
std::string s_saying;

std::mt19937& Dice() {
	static std::mt19937 rng(std::random_device{}());
	return rng;
}
int Any(int n) {
	return (int)(Dice()() % (unsigned)std::max(1, n));
}

std::string Kinds() { // "norns"
	return Plural(s_proj.species);
}
std::string Kind(int s) { // "norn"
	std::string w = SpeciesWord(s);
	w[0] = (char)std::tolower((unsigned char)w[0]);
	return w;
}
std::string Lowered(std::string s) {
	if (!s.empty())
		s[0] = (char)std::tolower((unsigned char)s[0]);
	return s;
}
std::string Capital(std::string s) {
	if (!s.empty())
		s[0] = (char)std::toupper((unsigned char)s[0]);
	return s;
}

// ---- the room a page has to spare ----

// A page's own things are as large as they need to be; what is left of the
// window below them goes to larger pictures, and to a few that are there only
// when there is room (owner, 2026-12-28: "I really do not like how much empty
// I see"). What a page needs without any of that is known from the frame before.
float s_needs[8];
float s_spare = 0, s_spent = 0;
// up to `most` for each of so many (rows); nothing if that would be under `least`
float Spare(float most, float least = 0, int times = 1) {
	const float each = std::floor(std::min(most, s_spare / (float)std::max(1, times)));
	if (each <= 0 || each < least)
		return 0;
	s_spare -= each * times, s_spent += each * times;
	return each;
}

// ---- pieces of pages ----

struct Card {
	std::string title, text, cost; // (cost: the drawback, in amber)
	bool on = false;
	float room = 0; // for a picture above the words
	std::function<void(ImDrawList*, ImVec2, ImVec2)> picture;
	float extra = 0; // and for more below them
	std::function<void(ImDrawList*, ImVec2, ImVec2)> more;
	bool centred = false;
	std::string why; // why it can't be chosen, or ""
	const char* point = nullptr; // (what a lesson calls it, if not its title)
	bool named = false; // its title is a breed's name: the same in every language
};

float TextHeight(const std::string& s, float width) {
	return s.empty() ? 0 : ImGui::CalcTextSize(s.c_str(), nullptr, false, width).y;
}

float HeightOf(const Card& c, float w) {
	const float in = w - PAD * 2;
	float h = PAD * 2 + c.room + c.extra;
	if (c.room > 0)
		h += 5;
	ImGui::g_TextAsIs += c.named;
	h += TextHeight(c.title, in);
	ImGui::g_TextAsIs -= c.named;
	if (!c.text.empty())
		h += 3 + TextHeight(c.text, in);
	if (!c.cost.empty())
		h += TextHeight(c.cost, in);
	return h;
}

bool DrawCard(const Card& c, ImVec2 size) {
	const bool can = c.why.empty();
	const bool clicked = ImGui::InvisibleButton("card", size) && can;
	const bool over = ImGui::IsItemHovered();
	if (over && !can)
		ImGuiUtils::SetTooltip("%s", c.why.c_str());
	const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
	c.point ? PointTo(c.point) : PointTo(c.title.c_str(), c.on);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(a, b, c.on ? LIT : over && can ? OVER : PANEL);
	dl->AddRect(a, b, c.on ? GOLD : over && can ? IM_COL32(74, 110, 166, 255) : PANEL_EDGE);
	if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
		dl->AddRect(a + ImVec2(2, 2), b - ImVec2(2, 2), WHITE);
	const float in = size.x - PAD * 2;
	float y = a.y + PAD;
	if (c.room <= 0 && !c.more) // (higher than its words: they are in the middle)
		y += std::floor(std::max(0.f, size.y - HeightOf(c, size.x)) / 2);
	if (c.room > 0) {
		if (c.picture)
			c.picture(dl, ImVec2(a.x + 4, y), ImVec2(b.x - 4, y + c.room));
		y += c.room + 5;
	}
	auto write = [&](const std::string& s, ImU32 colour) {
		if (s.empty())
			return;
		const ImVec2 room = ImGui::CalcTextSize(s.c_str(), nullptr, false, in);
		PaintText(dl, ImVec2(c.centred ? std::floor(a.x + (size.x - room.x) / 2) : a.x + PAD, y), can ? colour : IM_COL32(110, 113, 122, 255), s.c_str(), in);
		y += room.y;
	};
	ImGui::g_TextAsIs += c.named;
	write(c.title, c.on ? GOLD : WHITE);
	ImGui::g_TextAsIs -= c.named;
	if (!c.text.empty())
		y += 3;
	write(c.text, DIM);
	write(c.cost, COST);
	if (c.more)
		c.more(dl, ImVec2(a.x + PAD, y), ImVec2(b.x - PAD, b.y - PAD));
	return clicked;
}

// cards in rows, each row as high as its highest; fewer to a row when they
// would be narrower than `least`. The one clicked, or -1. (grow: how much
// higher each row may be where the page has room to spare, for its pictures;
// those that have none otherwise show them from `from` up)
int Cards(const char* id, std::vector<Card> cards, int across, float least, float grow = 0, float from = 0) {
	const float room = ImGui::GetContentRegionAvail().x;
	for (auto& c : cards) { // (no word of a name is broken in two)
		std::istringstream words(c.named ? c.title : UiLanguage::shown(c.title));
		for (std::string word; words >> word;)
		{
			const ImGui::TextAsIs asIs;
			least = std::max(least, ImGui::CalcTextSize(word.c_str()).x + 2 * PAD + 1);
		}
	}
	while (across > 1 && (room - SPACE * (across - 1)) / across < least)
		across--;
	const float w = std::floor((room - SPACE * (across - 1)) / across);
	const float more = grow > 0 ? Spare(grow, from, ((int)cards.size() + across - 1) / across) : 0;
	for (auto& c : cards)
		if (c.picture && more > 0)
			c.room += c.room > 0 ? more : more - 5;
	int clicked = -1;
	ImGui::PushID(id);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(SPACE, SPACE));
	for (size_t row = 0; row < cards.size(); row += across) {
		const size_t end = std::min(cards.size(), row + across);
		float h = 0;
		for (size_t i = row; i < end; i++)
			h = std::max(h, HeightOf(cards[i], w) + (cards[i].picture ? 0 : more));
		for (size_t i = row; i < end; i++) {
			if (i > row)
				ImGui::SameLine();
			ImGui::PushID((int)i);
			if (DrawCard(cards[i], ImVec2(w, std::ceil(h))))
				clicked = (int)i;
			ImGui::PopID();
		}
	}
	ImGui::PopStyleVar();
	ImGui::PopID();
	return clicked;
}

// boxes side by side with controls in them, all as high as the highest
bool BeginBoxes(const char* id, int across, float least, float width = 0) {
	const float room = width > 0 ? width : ImGui::GetContentRegionAvail().x;
	while (across > 1 && room / across < least)
		across--;
	ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(PAD, SPACE));
	ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, PANEL_EDGE);
	ImGui::PushStyleColor(ImGuiCol_TableBorderLight, PANEL_EDGE);
	ImGui::PushStyleColor(ImGuiCol_TableRowBg, PANEL);
	ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, PANEL);
	if (ImGui::BeginTable(id, across, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame, ImVec2(width, 0)))
		return true;
	ImGui::PopStyleColor(4);
	ImGui::PopStyleVar();
	return false;
}
void Box() {
	ImGui::TableNextColumn();
	ImGui::PushTextWrapPos(0);
	ImGui::AlignTextToFramePadding(); // (or the first is higher than the rest)
}
void EndBox() {
	ImGui::PopTextWrapPos();
}
void EndBoxes() {
	ImGui::EndTable();
	ImGui::PopStyleColor(4);
	ImGui::PopStyleVar();
}

const float LABELS = 158;
// "Size  [Small] [Ordinary] [Large]  a word about it": the one clicked, or -1
int Pick(const char* label, const std::vector<const char*>& choices, int now, const std::string& about = "") {
	ImGui::PushID(label);
	int clicked = -1;
	ImGui::BeginGroup();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::SameLine(LABELS);
	ImGui::BeginGroup();
	for (size_t i = 0; i < choices.size(); i++) {
		if (i)
			Along(ButtonWidth(choices[i]));
		if (Choice(choices[i], (int)i == now) && (int)i != now)
			clicked = (int)i;
		PointTo(choices[i], (int)i == now);
	}
	if (!about.empty()) {
		Along(std::min(300.f, ImGui::CalcTextSize(about.c_str()).x), 14);
		ImGui::AlignTextToFramePadding();
		Hint(about.c_str());
	}
	ImGui::EndGroup();
	ImGui::EndGroup();
	ImGui::PopID();
	return clicked;
}

// a page's title and what it is about, with Surprise Me at the right: true
// when that is clicked
bool Intro(const char* title, const std::string& about, bool surprise) {
	const float w = ImGui::GetContentRegionAvail().x, button = ButtonWidth("Surprise Me"), at = ImGui::GetCursorPosX();
	const ImVec2 top = ImGui::GetCursorPos();
	bool clicked = false;
	if (surprise) {
		ImGui::SetCursorPos(ImVec2(at + w - button, top.y));
		clicked = ImGui::Button("Surprise Me");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Choose this step by chance. Click again for another.");
		ImGui::SetCursorPos(top);
	}
	ImGui::BeginGroup();
	ImGui::PushTextWrapPos(at + w - (surprise ? button + 14 : 0));
	ImGui::SetWindowFontScale(1.5f);
	ImGui::TextColored(ImColor(GOLD), "%s", title);
	ImGui::SetWindowFontScale(1);
	if (!about.empty())
		ImGui::TextDisabled("%s", about.c_str());
	ImGui::PopTextWrapPos();
	ImGui::EndGroup();
	ImGui::Dummy(ImVec2(0, 4));
	return clicked;
}

void Section(const char* title) {
	ImGui::Dummy(ImVec2(0, 6));
	Heading(title);
}

// ---- pictures of them ----

// (one is made a frame at most, so that a page of them opens at once)
struct Thumb {
	std::string of;
	Pic pic;
	int id = 0;
};
const Thumb* ThumbOf(const std::string& key, const std::string& of, const std::function<Pic()>& make) {
	static std::map<std::string, Thumb> kept;
	static int made = 0, frame = -1;
	Thumb& t = kept[key];
	if (t.of != of && frame != ImGui::GetFrameCount()) {
		frame = ImGui::GetFrameCount();
		t.pic = make(), t.of = of, t.id = ++made;
	}
	return t.id ? &t : nullptr;
}
void PaintThumb(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& key, const Thumb* t, float most) {
	if (!t || t->pic.empty())
		return;
	const Tex& tex = TexOf("thumb/" + key, t->pic, t->id);
	if (!tex.t)
		return;
	float z = std::min({(b.x - a.x - 4) / tex.w, (b.y - a.y) / tex.h, most});
	if (z >= 1)
		z = std::floor(z * 4) / 4;
	const ImVec2 size(tex.w * z, tex.h * z), at(std::floor((a.x + b.x - size.x) / 2), std::floor(b.y - size.y));
	dl->AddImage(tex.t.as<ImTextureID>(), at, at + size);
}

Project Whole(int species, int slot) { // (all of one breed)
	Project p;
	p.species = species, p.refSlot = slot;
	for (auto& part : p.parts)
		part.from = slot;
	return p;
}
std::string FilesNow() {
	return fmt::format("{}", breedFilesGenerationRef());
}
void PaintBreed(ImDrawList* dl, ImVec2 a, ImVec2 b, int species, int slot, bool female, float most) {
	const std::string key = fmt::format("breed/{}/{}/{}", species, slot, (int)female);
	PaintThumb(dl, a, b, key, ThumbOf(key, FilesNow(), [&] {
		Aside other(Whole(species, slot), {});
		return Compose(4, female, STANDING);
	}),
		most);
}

// what the parts not there yet are shown as
Pic Shade(Pic p) {
	for (size_t i = 0; i + 3 < p.px.size(); i += 4)
		p.px[i] = 70, p.px[i + 1] = 84, p.px[i + 2] = 92;
	return p;
}

bool NothingThere(const Project& p) {
	for (auto& part : p.parts)
		if (part.from != NOT_TAKEN || part.drawn())
			return false;
	for (auto& h : p.hers)
		if (h.any())
			return false;
	return true;
}

// ---- the pieces a breed is mixed from ----

struct Piece {
	const char* name;
	std::vector<int> parts;
};
const Piece PIECES[4] = {{"Head", {1}}, {"Body", {0}}, {"Arms and legs", {2, 3, 4, 5, 7, 8, 9, 10, 11, 12}}, {"Tail", {6, 13}}};
const std::vector<int> COAT = {0, 2, 3, 4, 5, 6, 7, 8, 9, 10}, ENDS = {11, 12, 13, FAR_HAND, NEAR_HAND}; // (body, arms, legs, and tail; hands, feet, and tail tip)
const int OTHERWISE = -3; // (neither one breed's, nor anything a step chooses)

int PieceNow(const Piece& p) {
	const int from = PartOf(p.parts[0], s_previewFemale).from;
	for (int i : p.parts)
		if (PartOf(i, s_previewFemale).from != from)
			return OTHERWISE;
	return from;
}
void TakePiece(const Piece& p, int from, bool both = true) { // (else for the toggle's sex)
	if (from >= 0 && p.parts[0] == 6 && !HasTail(s_proj.species, from))
		from = LEFT_OUT;
	for (int i : p.parts)
		both ? SetFromBoth(i, from) : SetFrom(i, s_previewFemale, from);
}
bool IsWhole(int slot) {
	for (auto& p : PIECES)
		if (const int now = PieceNow(p); now != slot && !(p.parts[0] == 6 && now == LEFT_OUT && !HasTail(s_proj.species, slot)))
			return false;
	return true;
}

// the breed a new one starts from: the species' standard one
int FirstBreed(int species) {
	const auto& breeds = GameBreeds(species);
	const int usual = DefaultReference(species);
	return FindGameBreed(species, usual) || breeds.empty() ? usual : breeds[0].slot;
}

std::map<std::string, std::array<int, 28>> s_mixes; // what a breed was mixed from, before the player chose to draw it

void SetWay(Way way) {
	if (WayNow() == way && s_proj.way == way)
		return;
	OneChange change;
	auto& kept = s_mixes[s_dir.string()];
	s_proj.way = way;
	if (way == DRAWN) {
		for (int i = 0; i < 14; i++) {
			kept[i] = s_proj.parts[i].from, kept[i + 14] = PartOf(i, true).from; // (the males', the females')
			SetFromBoth(i, NOT_TAKEN);
		}
		return;
	}
	const bool any = std::any_of(kept.begin(), kept.end(), [](int f) { return f > 0 || f == LEFT_OUT; });
	for (auto& p : PIECES)
		TakePiece(p, FirstBreed(s_proj.species));
	for (int i = 0; i < 28 && any; i++)
		if (kept[i] != NOT_TAKEN)
			i < 14 ? SetFromBoth(i, kept[i]) : SetFrom(i - 14, true, kept[i]);
}

// why their kind can't be changed any more, or ""
std::string KindSettled() {
	for (int i = 0; i < 14; i++)
		if (s_proj.parts[i].drawn() || s_proj.hers[i].drawn())
			return "They have drawings made for their kind already. Start another breed for a different kind.";
	if (s_proj.slot >= 0)
		return "They are in your game already. Start another breed for a different kind.";
	if (!s_proj.genomeFile.empty() || !s_proj.geneBytes.empty() || !s_proj.cutGenes.empty() || !s_proj.addedGenes.empty())
		return "Their genes were changed one by one for their kind, in Advanced. Start another breed for a different kind.";
	return "";
}

std::string FreeName(const std::string& want) {
	std::string name = want;
	for (int k = 2; ProjectExists(name); k++)
		name = fmt::format("{} {}", want, k);
	return name;
}

// what is wrong with the name as typed, or ""
std::string NameTrouble() {
	const std::string clean = FolderName(s_name);
	if (clean.empty())
		return "Give them a name first.";
	std::error_code ec;
	if (clean != s_dir.filename().string() && ProjectExists(clean) && !fs::equivalent(ProjectsRoot() / clean, s_dir, ec))
		return fmt::format("There is a breed called {} already.", clean);
	return "";
}
void NameThem(const std::string& name) {
	if (NameTrouble().empty() && name != BreedName()) {
		if (RenameProject(name))
			s_fresh = false;
		else
			s_message = "Couldn't change their name: is the breed's folder open somewhere else?";
	}
}

void SetSpecies(int k) {
	if (k == s_proj.species || !KindSettled().empty())
		return;
	const std::string was = Kinds();
	{
		OneChange change;
		s_proj.species = k;
		s_proj.refSlot = DefaultReference(k);
		s_mixes.erase(s_dir.string());
		if (s_proj.way == MIXED)
			for (auto& p : PIECES)
				TakePiece(p, FirstBreed(k));
	}
	// ("Sapphire Norns" are "Sapphire Grendels" now)
	std::string name = BreedName(), low = name;
	for (char& c : low)
		c = (char)std::tolower((unsigned char)c);
	size_t end = low.size();
	while (end && (std::isdigit((unsigned char)low[end - 1]) || low[end - 1] == ' ')) // ("My Norns 2")
		end--;
	if (end >= was.size() && low.compare(end - was.size(), was.size(), was) == 0) {
		const bool fresh = s_fresh;
		s_name = FreeName(name.substr(0, end - was.size()) + Capital(Kinds()));
		NameThem(s_name);
		s_fresh = fresh;
	}
}

// ---- colours ----

struct Swatch {
	const char* name;
	std::array<uint8_t, 3> rgb;
};
const Swatch SWATCHES[12] = {{"Sapphire", {58, 90, 190}}, {"Sky", {120, 170, 225}}, {"Teal", {40, 150, 150}}, {"Moss", {96, 140, 60}}, {"Gold", {226, 178, 50}}, {"Amber", {214, 120, 40}},
	{"Scarlet", {190, 50, 44}}, {"Rose", {226, 120, 150}}, {"Plum", {128, 66, 150}}, {"Chocolate", {110, 70, 44}}, {"Charcoal", {62, 62, 72}}, {"Snow", {226, 228, 236}}};
// ---- gifts ----

struct GiftCard {
	const char *key, *name, *text, *cost;
};
const GiftCard GIFTS[9] = {{"healer", "Healing touch", "Ill creatures close by are cured.", "Now and then they catch what they cure."},
	{"greenthumb", "Green thumb", "Plants close by grow and bear twice as fast.", "Bees gather round them, and now and then sting."},
	{"polyglot", "Polyglot", "Learns words three times as fast.", "All that learning makes them sleepier."},
	{"beastfriend", "Beast-friend", "Bees and other critters never sting or bite them.", ""},
	{"featherweight", "Featherweight", "Falls slowly, as light as a feather.", "The wind and blows knock them about."},
	{"foodfinder", "Food-finder", "Smells the nearest food, wherever it is.", "They take longer to make friends."},
	{"recipe:calming", "Calming presence", "Those near them grow less afraid and feel less pain.", "They take on some of the stress they soothe."},
	{"recipe:guardian", "Guardian", "Goes after whoever hurts a baby or a child.", "They tire and hunger sooner, and fights hurt more."},
	{"recipe:hive", "Hivemind", "What one of the hive learns, the others learn too.", "They feel a little of each other's pain."}};

bool HasGift(const char* key) {
	return std::any_of(s_proj.traits.gifts.begin(), s_proj.traits.gifts.end(), [&](auto& g) { return g.key == key; });
}
void Give(const char* key) {
	const std::string k = key;
	std::string options;
	if (k.rfind("recipe:", 0) == 0)
		for (auto& r : Recipes::all())
			if ("recipe:" + r.key == k)
				options = Recipes::writeChosen(Recipes::complete(r, {}));
	s_proj.traits.gifts.push_back({k, options, false, 2});
}

int Third(int dial) { // a dial set by three buttons; -1: elsewhere
	return dial == -50 ? 0 : dial == 0 ? 1 : dial == 50 ? 2 : -1;
}

int PitchNow() {
	const BreedTraits::Voice& v = s_proj.traits.voice;
	const BreedTraits::Voice usual;
	const float times[3] = {0.8f, 1, 1.25f};
	for (int k = 0; k < 3; k++) {
		bool is = std::fabs(v.male - 1) < 0.01f;
		for (int a = 0; a < 7; a++)
			is &= std::fabs(v.pitch[a] - usual.pitch[a] * times[k]) < 0.01f;
		if (is)
			return k;
	}
	return -1;
}
void SetPitch(int k) {
	Change();
	const BreedTraits::Voice usual;
	BreedTraits::Voice& v = s_proj.traits.voice;
	for (int a = 0; a < 7; a++)
		v.pitch[a] = usual.pitch[a] * (k == 0 ? 0.8f : k == 2 ? 1.25f : 1);
	v.male = 1;
	ChangedText();
}

// their nature was changed beyond what the steps can show
bool NatureByHand(const Project& p) {
	return !p.genomeFile.empty() || !p.geneBytes.empty() || !p.cutGenes.empty() || !p.addedGenes.empty();
}
bool AdvancedBits(const Project& p) {
	if (NatureByHand(p) || !p.traits.rules.empty() || p.traits.egg.kind == BreedTraits::Egg::STOCK || !p.traits.egg.picture.empty() || !p.traits.voice.sounds.empty() || BreedTraits::foundersSet(p.traits) || !p.traits.ageing.usual() || !p.traits.brainGrowth.usual() || !p.traits.brainResilience.usual() || p.traits.patches != BreedTraits::Traits().patches)
		return true;
	for (auto& t : p.tint)
		if (t.on)
			return true;
	return false;
}

// ---- the breeds there are, for the opening screen ----

struct Yours : BreedShelf::Entry { // (inGame: installed)
	std::string folder, state, stamp;
	std::string progress, changed; // the state in two or three words; and when
};
std::vector<Yours> s_yours;
double s_looked = -10;
std::string s_lookFor; // (the name of the one to scroll to, once it is there)
bool s_listTop = false; // (to the first of them)

// how they are shown, the player's choice for every world
const char* const SHELF = "breed-builder-list";
BreedShelf::Choice ShelfNow() {
	return BreedShelf::Read(readPlayerSetting(SHELF));
}
void SortYours() {
	const auto now = ShelfNow();
	std::stable_sort(s_yours.begin(), s_yours.end(), [&](auto& a, auto& b) { return BreedShelf::Before(a, b, now.by, now.backwards); });
}
void SetShelf(const BreedShelf::Choice& to) {
	const auto was = ShelfNow();
	if (to == was)
		return;
	writePlayerSetting(SHELF, BreedShelf::Write(to));
	if (to.by != was.by || to.backwards != was.backwards)
		SortYours();
	s_listTop = true;
}

// (the breed the Builder comes with is dated twenty years back: BreedBuilder.cpp, PutExample)
const double DAY = 24 * 3600, CAME_WITH = 15 * 365 * DAY;
std::string WhenWords(double age) {
	if (age >= CAME_WITH)
		return "Came with the Builder";
	const std::time_t now = std::time(nullptr), then = now - (std::time_t)age;
	std::tm a{}, b{};
	if (const std::tm* t = std::localtime(&now))
		a = *t;
	if (const std::tm* t = std::localtime(&then))
		b = *t;
	if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday)
		return "Today";
	a.tm_hour = 12, a.tm_min = a.tm_sec = 0, a.tm_isdst = -1; // (noon yesterday)
	a.tm_mday--;
	std::mktime(&a);
	if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday)
		return "Yesterday";
	static const char* const months[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
	return fmt::format("{} {} {}", b.tm_mday, months[std::clamp(b.tm_mon, 0, 11)], b.tm_year + 1900);
}
void FindYours() {
	if (ImGui::GetTime() - s_looked < 2)
		return;
	s_looked = ImGui::GetTime();
	std::vector<Yours> all;
	for (auto& folder : ProjectNames()) {
		std::error_code ec;
		const auto when = fs::last_write_time(ProjectsRoot() / folder / "project.txt", ec);
		Yours y;
		y.folder = folder, y.stamp = fmt::format("{}", (long long)when.time_since_epoch().count());
		auto was = std::find_if(s_yours.begin(), s_yours.end(), [&](auto& o) { return o.folder == folder && o.stamp == y.stamp; });
		if (was != s_yours.end())
			y = *was;
		else {
			Project p;
			if (!PeekProject(ProjectsRoot() / folder, p))
				continue;
			y.name = p.traits.name.empty() ? folder : p.traits.name, y.step = p.step, y.species = p.species;
			y.progress = !p.step ? "Made in Advanced" : p.step < 7 ? fmt::format("Step {} of 7", p.step) : "Finished";
			y.state = !p.step ? "Made in Advanced." : p.step < 7 ? fmt::format("Step {} of 7: {}{}", p.step, STEPS[p.step - 1], AdvancedBits(p) ? ", and partly set in Advanced" : "") : AdvancedBits(p) ? "Finished, and partly set in Advanced." : "Finished.";
			if ((y.inGame = p.slot >= 0 && !p.installed.empty()))
				y.state += p.step && p.step < 7 ? ". In your game." : " In your game.";
		}
		y.age = std::max(0.0, std::chrono::duration<double>(fs::file_time_type::clock::now() - when).count());
		y.changed = WhenWords(y.age);
		all.push_back(std::move(y));
	}
	s_yours = std::move(all);
	SortYours();
	if (std::count_if(s_yours.begin(), s_yours.end(), [](auto& o) { return o.age < CAME_WITH; }) >= 10)
		Achievements::note("quite_the_menagerie");
}

// ---- duplicating and deleting one (owner, 2026-12-25) ----

// "Evo", "Evo 2" ...: the next that is free
std::string NextName(std::string name) {
	const size_t space = name.find_last_of(' ');
	if (space != std::string::npos && space > 0 && space + 1 < name.size() && name.find_first_not_of("0123456789", space + 1) == std::string::npos)
		name.resize(space);
	return FreeName(name);
}

void Duplicate(const Yours& y) {
	const std::string name = NextName(y.name);
	if (DuplicateProject(y.folder, name)) {
		s_message = fmt::format("{} is a copy of {}. Changing one leaves the other as it is.", name, y.name);
		s_lookFor = name;
		Achievements::note("two_peas");
	} else
		s_message = fmt::format("Couldn't copy {}. Is there room on the disk?", y.name);
	s_looked = -10;
}

std::string s_deleting; // (the folder of the one asked about)
void AskToDelete() {
	const char* const title = "Delete this breed?";
	if (!s_deleting.empty() && !ImGui::IsPopupOpen(title))
		ImGui::OpenPopup(title);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
		return;
	const auto y = std::find_if(s_yours.begin(), s_yours.end(), [](auto& o) { return o.folder == s_deleting; });
	if (y == s_yours.end()) { // (gone already)
		s_deleting.clear();
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(360.f, ImGui::GetMainViewport()->Size.x - 60));
#ifdef _WIN32
	const char* const trash = "Recycle Bin";
#else
	const char* const trash = "Trash";
#endif
	ImGui::TextUnformatted(fmt::format("Delete {}? Their pictures, genes, and everything else in the project go to your computer's {}.", y->name, trash).c_str());
	ImGui::Spacing();
	ImGui::TextDisabled("%s", y->inGame ? "The breed in your game stays, and so does any file you exported." : "Any file you exported stays.");
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	bool done = false;
	if (ImGui::Button("Delete")) {
		s_message = DeleteProject(y->folder) ? fmt::format("{} went to the {}.", y->name, trash) : fmt::format("Couldn't move {} to the {}, so they are still here.", y->name, trash);
		s_looked = -10;
		done = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
		done = true;
	if (done) {
		s_deleting.clear();
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

// ---- the pages ----

void Go(int page) {
	if (page != 2 && s_drawView)
		WorkOn(0);
	s_page = page, s_toTop = true;
	s_message.clear();
	if (page < 1)
		return;
	TutorialFollow(page);
	s_name = BreedName();
	if (page > s_proj.step) {
		s_proj.step = page;
		SaveProject();
	}
}

} // namespace
void NameAgain() {
	s_name = BreedName();
}
namespace {

// back to the opening screen; a breed that was only begun is not kept
void Leave() {
	const fs::path dir = s_dir;
	const bool drop = s_haveProject && s_fresh && Untouched() && s_proj.step < 2;
	if (s_haveProject)
		CloseProject();
	if (drop && !dir.empty()) { // (only what NewProject put there, and only if nothing else is)
		std::error_code ec;
		fs::remove(dir / "pictures", ec);
		if (std::distance(fs::directory_iterator(dir, ec), fs::directory_iterator()) == 1) {
			fs::remove(dir / "project.txt", ec);
			fs::remove(dir, ec);
		}
	}
	s_fresh = false, s_looked = -10;
	Go(0);
}

void Begin() {
	if (s_haveProject)
		Leave();
	if (!NewProject(FreeName("My Norns"), 0)) {
		s_message = "Couldn't make a folder for the new breed.";
		return;
	}
	for (auto& p : PIECES)
		TakePiece(p, FirstBreed(0));
	if (GameBreeds(0).empty()) { // (nothing to mix from)
		for (int i = 0; i < 14; i++)
			SetFromBoth(i, NOT_TAKEN);
		s_proj.way = DRAWN;
	}
	Changed();
	s_fresh = true;
	Go(1);
}

// ---- your own breeds, on the opening screen ----

struct Wanted { // what was clicked
	std::string open;
	int to = 0; // the step, or -1 Advanced
	const Yours* copy = nullptr;
};
void CarryOn(const Yours& y, Wanted& want) { // (where it was left off)
	want.open = y.folder, want.to = y.step ? std::clamp(y.step, 1, 7) : -1;
}

void PaintYours(ImDrawList* dl, ImVec2 a, ImVec2 b, const Yours& y, float most) {
	const std::string key = "yours/" + y.folder;
	PaintThumb(dl, a, b, key, ThumbOf(key, y.stamp + "/" + FilesNow(), [&] {
		const fs::path dir = ProjectsRoot() / y.folder;
		Project project;
		if (!PeekProject(dir, project))
			return Pic();
		const bool nothing = NothingThere(project);
		Aside other(std::move(project), dir);
		Pic pic = Compose(4, true, STANDING);
		return nothing ? Shade(std::move(pic)) : pic;
	}),
		most);
}

// what can be done with one, from its "..." button or a right click on it
void MoreMenu(const Yours& y, bool open, Wanted& want) {
	if (open)
		ImGui::OpenPopup("more");
	if (!ImGui::BeginPopup("more"))
		return;
	ImGui::TextColored(ImColor(GOLD), "%s", y.name.c_str());
	ImGui::Separator();
	if (ImGui::Selectable("Step by Step"))
		want.open = y.folder, want.to = std::clamp(y.step, 1, 7);
	if (ImGui::Selectable("Advanced"))
		want.open = y.folder, want.to = -1;
	ImGui::Separator();
	if (ImGui::Selectable("Duplicate"))
		want.copy = &y;
	if (ImGui::Selectable("Delete..."))
		s_deleting = y.folder;
	ImGui::EndPopup();
}
void AboutYours(const Yours& y) {
	ImGuiUtils::SetTooltip("%s\n%s\nLast changed: %s\nClick to carry on where you left off; right-click for more.", y.name.c_str(), y.state.c_str(), y.changed.c_str());
}
void LookForIt(const Yours& y) { // (after its place is drawn)
	if (s_lookFor != y.name)
		return;
	ImGui::SetScrollHereY(0.5f);
	s_lookFor.clear();
}

// the heading, and at its right (or below it) how they are sorted and shown
const char* const SHELF_TITLE = "Carry on with one of yours";
const float SORT_WIDE = 130, SHELF_GAP = 14;
float ShelfHeadNeeds() { // (the width of what is at its right)
	float need = TextWidth("Sort by") + TextWidth("View") + SORT_WIDE + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x * 3 + SHELF_GAP + 2 * (BreedShelf::VIEWS - 1);
	for (auto* n : BreedShelf::VIEW_NAMES)
		need += ButtonWidth(n);
	return need;
}
float ShelfHeadHeight(float width) {
	const int lines = TextWidth(SHELF_TITLE) + SHELF_GAP + ShelfHeadNeeds() <= width ? 1 : 2;
	return 6 + ImGui::GetStyle().ItemSpacing.y * (lines + 1) + ImGui::GetFrameHeight() * lines;
}
void ShelfHead() {
	using namespace BreedShelf;
	BreedShelf::Choice c = ShelfNow();
	ImGui::Dummy(ImVec2(0, 6));
	const ImGuiStyle& style = ImGui::GetStyle();
	const float combo = SORT_WIDE, gap = SHELF_GAP, need = ShelfHeadNeeds();
	const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
	ImGui::AlignTextToFramePadding();
	Heading(SHELF_TITLE);
	if (ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + gap + need <= right) {
		ImGui::SameLine();
		ImGui::SetCursorPosX(right - need);
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("Sort by");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(combo);
	if (ImGui::BeginCombo("##by", BY_NAMES[c.by])) {
		for (int i = 0; i < WAYS; i++)
			if (ImGui::Selectable(BY_NAMES[i], c.by == i) && c.by != i)
				c.by = (By)i, c.backwards = false;
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (ImGui::ArrowButton("##way", ArrowUp(c.by, c.backwards) ? ImGuiDir_Up : ImGuiDir_Down))
		c.backwards = !c.backwards;
	if (ImGui::IsItemHovered()) {
		static const char* const ways[WAYS][2] = {{"The newest first.", "The oldest first."}, {"A to Z.", "Z to A."}, {"Norns, grendels, then ettins.", "Ettins, grendels, then norns."}, {"The furthest along first.", "The least far along first."}, {"Those in your game first.", "Those not in your game first."}};
		ImGuiUtils::SetTooltip("%s Click to turn it round.", ways[c.by][c.backwards]);
	}
	Along(TextWidth("View") + ButtonWidth(VIEW_NAMES[0]) + style.ItemSpacing.x, gap);
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("View");
	ImGui::SameLine();
	for (int i = 0; i < VIEWS; i++) {
		if (i)
			Along(ButtonWidth(VIEW_NAMES[i]), 2);
		if (Builder::Choice(VIEW_NAMES[i], c.view == i))
			c.view = (BreedShelf::View)i;
	}
	SetShelf(c);
}

void BeginShelf(float room) {
	if (s_listTop)
		ImGui::SetNextWindowScroll(ImVec2(0, 0)), s_listTop = false;
	BeginPanel("shelf", ImVec2(0, room));
}

void LargeOnes(float room, Wanted& want) {
	BeginShelf(room);
	const float all = ImGui::GetContentRegionAvail().x;
	if (s_yours.size() > 1 ? BeginBoxes("yours", 2, 340) : BeginBoxes("one", 1, 0, all > 700 ? std::floor(all / 2) : 0)) {
		for (auto& y : s_yours) {
			Box();
			ImGui::PushID(y.folder.c_str());
			const ImVec2 p = ImGui::GetCursorScreenPos(), size(100, 104);
			ImGui::Dummy(size);
			LookForIt(y);
			if (ImGui::IsItemVisible())
				PaintYours(ImGui::GetWindowDrawList(), p, p + size, y, 1.25f);
			ImGui::SameLine(0, 12);
			ImGui::BeginGroup();
			ImGui::Dummy(ImVec2(0, 10));
			ImGui::TextUnformatted(y.name.c_str());
			Hint(y.state.c_str());
			if (Choice("Step by Step", true))
				want.open = y.folder, want.to = std::clamp(y.step, 1, 7);
			Along(ButtonWidth("Advanced"));
			if (Choice("Advanced", false))
				want.open = y.folder, want.to = -1;
			const float under[2] = {std::max(ButtonWidth("Step by Step"), UiLanguage::current() == "en" ? 0 : ButtonWidth("Duplicate")), std::max(ButtonWidth("Advanced"), UiLanguage::current() == "en" ? 0 : ButtonWidth("Delete"))}; // (as wide as those above them)
			if (ImGui::Button("Duplicate", ImVec2(under[0], 0)))
				want.copy = &y;
			Along(under[1]);
			if (ImGui::Button("Delete", ImVec2(under[1], 0)))
				s_deleting = y.folder;
			ImGui::EndGroup();
			ImGui::PopID();
			EndBox();
		}
		while (ImGui::TableGetColumnIndex() + 1 < ImGui::TableGetColumnCount() && s_yours.size() % 2) { // (an odd one out: nothing beside it)
			ImGui::TableNextColumn();
			ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, IM_COL32(12, 13, 16, 255));
		}
		EndBoxes();
	}
	ImGui::EndChild();
}

// pictures with their names below them, as many to a row as fit
void Tiles(float room, Wanted& want) {
	BeginShelf(room);
	const bool small = ShelfNow().view == BreedShelf::SMALL;
	const float picture = small ? 52 : 80, least = small ? 104 : 140, gap = 6, pad = 6, most = small ? 0.75f : 1;
	const float all = ImGui::GetContentRegionAvail().x;
	const int across = std::max(1, (int)((all + gap) / (least + gap))), n = (int)s_yours.size();
	const float w = std::floor((all - gap * (across - 1)) / across), in = w - pad * 2;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
	for (int row = 0; row < n; row += across) {
		const int end = std::min(n, row + across);
		float h = 0; // (the highest one's words)
		for (int i = row; i < end; i++)
			h = std::max(h, TextHeight(s_yours[i].name, in) + (small ? 0 : 2 + ImGui::GetTextLineHeight() * (s_yours[i].inGame ? 2 : 1)));
		const ImVec2 first = ImGui::GetCursorPos();
		h = std::ceil(h) + pad * 2 + picture + 4;
		for (int i = row; i < end; i++) {
			const Yours& y = s_yours[i];
			ImGui::PushID(y.folder.c_str());
			const ImVec2 at = first + ImVec2((w + gap) * (i - row), 0);
			ImGui::SetCursorPos(at);
			ImGui::SetNextItemAllowOverlap();
			if (ImGui::InvisibleButton("one", ImVec2(w, h)))
				CarryOn(y, want);
			LookForIt(y);
			const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
			const bool over = ImGui::IsItemHovered(), focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
			const bool right = over && ImGui::IsMouseReleased(ImGuiMouseButton_Right);
			if (over)
				AboutYours(y);
			if (ImGui::IsItemVisible()) {
				dl->AddRectFilled(a, b, over ? OVER : PANEL);
				dl->AddRect(a, b, focused ? WHITE : over ? IM_COL32(74, 110, 166, 255) : PANEL_EDGE);
				PaintYours(dl, a + ImVec2(pad, pad), ImVec2(b.x - pad, a.y + pad + picture), y, most);
				float down = a.y + pad + picture + 4;
				auto write = [&](const std::string& english, ImU32 colour) { // (each line in the middle)
					const ImGui::TextAsIs asIs;
					const std::string s = UiLanguage::shown(english);
					const char *from = s.c_str(), *const end = from + s.size();
					while (from < end) {
						const char* to = std::max(ImGui::GetFont()->CalcWordWrapPositionA(ImGui::GetFontSize() / ImGui::GetFont()->FontSize, from, end, in), from + 1);
						dl->AddText(ImVec2(std::floor(a.x + (w - ImGui::CalcTextSize(from, to).x) / 2), down), colour, from, to);
						down += ImGui::GetTextLineHeight();
						for (from = to; from < end && *from == ' ';)
							from++;
					}
				};
				write(y.name, WHITE);
				if (!small) {
					down += 2;
					write(y.progress, DIM);
					if (y.inGame)
						write("In your game", GREEN);
				}
			}
			const ImVec2 dots(small ? 18.f : 24.f, small ? 16.f : 20.f);
			ImGui::SetCursorPos(at + ImVec2(w - dots.x - 3, 3));
			const bool more = ImGui::InvisibleButton("dots", dots);
			const bool on = ImGui::IsItemHovered();
			const ImVec2 c = (ImGui::GetItemRectMin() + ImGui::GetItemRectMax()) / 2;
			if (on)
				dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(58, 104, 168, 255), 3);
			for (int k = -1; k <= 1; k++)
				dl->AddCircleFilled(c + ImVec2(k * 5.f, 0), 1.6f, on || over ? WHITE : DIM);
			if (on)
				ImGuiUtils::SetTooltip("Step by Step, Advanced, Duplicate, or Delete");
			MoreMenu(y, more || right, want);
			ImGui::PopID();
		}
		ImGui::SetCursorPos(first + ImVec2(0, h));
		ImGui::Dummy(ImVec2(w, 0)); // (and the gap below it)
	}
	ImGui::PopStyleVar();
	ImGui::EndChild();
}

// a line for each; a click on a column's name sorts by it, another turns it round
void ListOfThem(float room, Wanted& want) {
	using namespace BreedShelf;
	if (s_listTop)
		ImGui::SetNextWindowScroll(ImVec2(0, 0)), s_listTop = false;
	ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8, 3));
	ImGui::PushStyleColor(ImGuiCol_TableRowBg, PANEL);
	ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, IM_COL32(28, 32, 40, 255));
	if (ImGui::BeginTable("list", 7, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp, ImVec2(0, room))) {
		struct Column {
			const char* name;
			int by;
			float wide;
		};
		static const Column columns[7] = {{"##picture", -1, 0}, {"Name", NAME, 3}, {"Kind", KIND, 1}, {"Progress", PROGRESS, 1.7f}, {"In your game", IN_GAME, 1.4f}, {"Last changed", CHANGED, 2}, {"##more", -1, 0}};
		const float picture = 46;
		for (auto& c : columns)
			ImGui::TableSetupColumn(c.name, c.by < 0 ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch, c.by >= 0 ? c.wide : c.name[2] == 'p' ? picture : 26);
		ImGui::TableSetupScrollFreeze(0, 1);
		BreedShelf::Choice now = ShelfNow();
		ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
		for (int i = 0; i < 7; i++) {
			ImGui::TableSetColumnIndex(i);
			if (columns[i].by < 0)
				continue;
			const bool on = now.by == columns[i].by;
			ImGui::PushID(i);
			const ImVec2 at = ImGui::GetCursorScreenPos(), size(ImGui::GetContentRegionAvail().x, ImGui::GetTextLineHeight() + 4);
			if (ImGui::InvisibleButton("sort", size)) {
				if (on)
					now.backwards = !now.backwards;
				else
					now.by = (By)columns[i].by, now.backwards = false;
			}
			const bool over = ImGui::IsItemHovered();
			if (over)
				ImGuiUtils::SetTooltip(on ? "Click to turn the order round." : "Click to sort by this.");
			ImDrawList* dl = ImGui::GetWindowDrawList();
			dl->AddText(at + ImVec2(0, 2), on ? GOLD : over ? WHITE : IM_COL32(200, 204, 212, 255), columns[i].name);
			if (on)
				ImGui::RenderArrow(dl, at + ImVec2(ImGui::CalcTextSize(columns[i].name).x + 4, 3), GOLD, ArrowUp(now.by, now.backwards) ? ImGuiDir_Up : ImGuiDir_Down, 0.75f);
			ImGui::PopID();
		}
		const ImGuiTable* table = ImGui::GetCurrentTable();
		auto wide = [&](int column) { return std::max(20.f, table->Columns[column].WorkMaxX - table->Columns[column].WorkMinX); };
		for (auto& y : s_yours) {
			ImGui::PushID(y.folder.c_str());
			const std::string cells[7] = {"", y.name, SpeciesWord(y.species), y.progress, y.inGame ? "Yes" : "No", y.changed, ""};
			float h = 44;
			for (int i = 1; i < 6; i++)
				h = std::max(h, TextHeight(cells[i], wide(i)));
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			const ImVec2 at = ImGui::GetCursorScreenPos();
			if (ImGui::Selectable("##row", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, ImVec2(0, h)))
				CarryOn(y, want);
			LookForIt(y);
			const bool over = ImGui::IsItemHovered(), right = over && ImGui::IsMouseReleased(ImGuiMouseButton_Right);
			if (over)
				AboutYours(y);
			if (ImGui::IsRectVisible(at, at + ImVec2(picture, h))) {
				PaintYours(ImGui::GetWindowDrawList(), at, at + ImVec2(picture, h), y, 0.75f);
				for (int i = 1; i < 6; i++) {
					ImGui::TableSetColumnIndex(i);
					PaintText(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos() + ImVec2(0, std::floor((h - TextHeight(cells[i], wide(i))) / 2)), i == 1 ? WHITE : i == 4 && y.inGame ? GREEN : DIM, cells[i].c_str(), wide(i));
				}
			}
			ImGui::TableSetColumnIndex(6);
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::floor((h - ImGui::GetFrameHeight()) / 2));
			const bool more = ImGui::Button("...", ImVec2(26, 0));
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Step by Step, Advanced, Duplicate, or Delete");
			MoreMenu(y, more || right, want);
			ImGui::PopID();
		}
		ImGui::EndTable();
		SetShelf(now);
	}
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar();
}

// three that could be made in a minute, from the game's own breeds
void PaintExamples(ImDrawList* dl, ImVec2 a, ImVec2 b, int species) {
	const auto& breeds = GameBreeds(species);
	if (breeds.empty())
		return;
	struct Example {
		int head, body, tail, coat, ends;
		bool female;
	};
	static const Example examples[3] = {{0, 9, 7, 0, 1, true}, {6, 6, 6, 6, 4, false}, {8, 8, 8, 3, 9, true}};
	const float w = (b.x - a.x) / 3;
	for (int i = 0; i < 3; i++) {
		const std::string key = fmt::format("example/{}/{}", species, i);
		PaintThumb(dl, ImVec2(a.x + w * i, a.y), ImVec2(a.x + w * (i + 1), b.y), key, ThumbOf(key, FilesNow(), [&] {
			const Example& e = examples[i];
			auto slot = [&](int k) { return breeds[k % breeds.size()].slot; };
			Project p = Whole(species, slot(e.head));
			for (auto [piece, from] : {std::pair{&PIECES[1], slot(e.body)}, {&PIECES[3], slot(e.tail)}})
				for (int part : piece->parts)
					p.parts[part].from = from;
			for (int part : COAT)
				p.paint[BOTH][part] = Paint{SWATCHES[e.coat].rgb, 80};
			for (int part : ENDS)
				p.paint[BOTH][part] = Paint{SWATCHES[e.ends].rgb, 80};
			for (int part : {0, 2, 3, 4, 5}) { // (with spots, as they are, and with stars)
				Pattern q = UsualPattern(i == 0 ? Pattern::SPOTS : i == 2 ? Pattern::STARS : Pattern::NONE);
				if (q.kind)
					p.pattern[BOTH][part] = q;
			}
			Aside other(std::move(p), {});
			return Compose(4, e.female, STANDING);
		}),
			2);
	}
}

// a part of the breed whose size a drawing goes by, as a grey shape to draw
// on; null if it has none
const Pic* PartShape(int part, std::string& key, std::vector<Pt>& joints, int view = 0) {
	const PartSet& set = PartsOf(s_proj.refSlot, part, 4, true);
	const int f = SheetFrame(view);
	if (!set.ok() || (int)set.frames.size() <= f || set.frames[f].w <= 5)
		return nullptr;
	static std::map<std::string, Pic> shades;
	key = fmt::format("sheet/shape/{}/{}/{}/{}/{}", s_proj.species, s_proj.refSlot, part, view, FilesNow());
	auto it = shades.find(key);
	if (it == shades.end())
		it = shades.emplace(key, Shade(set.frames[f])).first;
	joints = set.joints[f];
	return &it->second;
}
void PaintDots(ImDrawList* dl, int part, const std::vector<Pt>& joints, ImVec2 corner, float z) {
	for (int j = std::min((int)joints.size(), JointCount(part)) - 1; j >= 0 && z > 0; j--)
		if (joints[j].set() && (j == 0 || (part != 1 && part != 13))) {
			const ImVec2 q = corner + ImVec2((joints[j].x + 0.5f) * z, (joints[j].y + 0.5f) * z);
			dl->AddCircleFilled(q, 4, IM_COL32(20, 20, 24, 255));
			dl->AddCircleFilled(q, 3, j == 0 && part != 0 ? GOLD : BLUE);
		}
}

// both sexes, grown and as babies: where there is room for it, or always
void SideBySide(float grow) {
	std::vector<Card> cards(4);
	static const char* const names[4] = {"Male", "Female", "Baby male", "Baby female"};
	for (int i = 0; i < 4; i++) {
		cards[i].title = names[i], cards[i].centred = true, cards[i].room = 124;
		cards[i].picture = [i](ImDrawList* dl, ImVec2 a, ImVec2 b) { DrawWalker(dl, a, b, b.y - 2, false, i < 2 ? 4 : 0, i % 2, 0, false, SameSize(b - a, {0, 4}, 2.5f), true, -1, nullptr, ViewFacing()); };
		cards[i].on = s_previewFemale == (i % 2 != 0) && s_viewAdult == (i < 2);
		cards[i].point = "";
	}
	Section("Side by side");
	Around ring("Side by side");
	if (const int k = Cards("sexes", cards, 4, 110, grow); k >= 0)
		s_previewFemale = k % 2, s_viewAdult = k < 2;
}

void Opening() {
	FindYours();
	{
		const ImVec2 top = ImGui::GetCursorPos();
		TutorialButton();
		ImGui::SetCursorPos(top);
	}
	Intro("Breed Builder", "Make a breed of your own: how they look, what they are like, and what they can do.", false);
	std::vector<Card> two(2);
	two[0].title = "Step by step", two[0].on = true;
	two[0].text = "A new breed in seven short steps. No drawing needed, and everything can be changed later.";
	two[0].point = "a new breed";
	two[1].title = "Advanced";
	two[1].text = "Every picture, slider, gene, and rule. For those who know what they want, or a breed that has outgrown the steps.";
	// (only the breeds below scroll, never the whole screen: owner, 2026-12-26.
	// The pictures on these two take what the breeds can spare, and go when
	// that is next to nothing)
	const ImVec2 all = ImGui::GetContentRegionAvail();
	const float words = std::max(HeightOf(two[0], (all.x - SPACE) / 2), HeightOf(two[1], (all.x - SPACE) / 2));
	const float below = s_yours.empty() ? 0 : ShelfHeadHeight(all.x) + std::max(250.f, all.y * 0.45f);
	two[0].room = two[1].room = std::floor(std::min(all.y - words - 5 - SPACE - below, 240.f));
	if (two[0].room < 50)
		two[0].room = two[1].room = 0;
	two[0].picture = [](ImDrawList* dl, ImVec2 a, ImVec2 b) { PaintExamples(dl, a, b, 0); };
	two[1].picture = [](ImDrawList* dl, ImVec2 a, ImVec2 b) {
		static const char* const names[8] = {"Sprites", "Genome", "Rules", "Colour", "Egg", "Voice", "Description", "Checklist"};
		const float w = (b.x - a.x - 20 - 15) / 4, h = std::min(66.f, (b.y - a.y - 5) / 2), top = (a.y + b.y) / 2 - h - 2;
		for (int i = 0; i < 8; i++) {
			const ImVec2 p(a.x + 10 + (i % 4) * (w + 5), top + (i / 4) * (h + 5));
			dl->AddRectFilled(p, p + ImVec2(w, h), IM_COL32(27, 38, 56, 255));
			dl->PushClipRect(p, p + ImVec2(w, h), true);
			// (on more lines where one is too short for it, in some languages)
			const ImGui::TextAsIs asIs;
			const std::string s = UiLanguage::shown(names[i]);
			std::vector<std::pair<const char*, const char*>> lines;
			for (const char *from = s.c_str(), *const end = from + s.size(); from < end;) {
				const char* to = std::max(ImGui::GetFont()->CalcWordWrapPositionA(ImGui::GetFontSize() / ImGui::GetFont()->FontSize, from, end, w - 4), from + 1);
				lines.push_back({from, to});
				for (from = to; from < end && *from == ' ';)
					from++;
			}
			float down = std::floor(p.y + (h - ImGui::GetTextLineHeight() * lines.size()) / 2);
			for (auto& [from, to] : lines) {
				dl->AddText(ImVec2(std::floor(p.x + std::max(2.f, (w - ImGui::CalcTextSize(from, to).x) / 2)), down), DIM, from, to);
				down += ImGui::GetTextLineHeight();
			}
			dl->PopClipRect();
		}
	};
	const int chosen = Cards("ways", two, 2, 240);
	if (chosen == 0)
		return Begin();
	if (chosen == 1)
		return OpenAdvanced();
	if (s_yours.empty())
		return;
	ShelfHead();
	Wanted want;
	const float room = std::max(ImGui::GetContentRegionAvail().y, 60.f); // (all that is left of the window)
	const ImVec2 shelf = ImGui::GetCursorScreenPos();
	switch (ShelfNow().view) {
		case BreedShelf::LARGE: LargeOnes(room, want); break;
		case BreedShelf::LISTED: ListOfThem(room, want); break;
		default: Tiles(room, want);
	}
	PointAt("your breeds", shelf, ImVec2(shelf.x + all.x, shelf.y + room));
	const auto& [open, to, copy] = want;
	if (copy)
		Duplicate(*copy);
	AskToDelete();
	if (open.empty())
		return;
	if (!OpenProject(ProjectsRoot() / open))
		s_message = fmt::format("Couldn't open {}.", open);
	else if (to < 0)
		OpenAdvanced("Sprites");
	else
		OpenWizard(to);
}

void StartPage() {
	static const char* const NAMES[] = {"Sapphire", "Bramble", "Copper", "Thistle", "Marigold", "Juniper", "Pebble", "Saffron", "Willow", "Comet", "Clover", "Ember", "Hazel", "Misty", "Russet", "Tansy"};
	if (Intro("What will you make?", "You can change any of this later.", true)) {
		if (KindSettled().empty())
			SetSpecies(Any(3));
		s_name = FreeName(std::string(NAMES[Any((int)std::size(NAMES))]) + " " + Capital(Kinds()));
		NameThem(s_name);
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Their name");
	ImGui::SameLine(LABELS);
	ImGui::SetNextItemWidth(std::min(340.f, ImGui::GetContentRegionAvail().x));
	char text[41];
	std::snprintf(text, sizeof(text), "%s", s_name.c_str());
	if (ImGui::InputTextWithHint("##name", "Sapphire Norns", text, sizeof(text)))
		s_name = text;
	PointTo("Their name", BreedName().rfind("My ", 0) != 0);
	if (ImGui::IsItemDeactivatedAfterEdit())
		NameThem(s_name);

	const float pictured = Spare(170, 70);
	Section("They are");
	std::vector<Card> kinds(3);
	const std::string settled = KindSettled();
	for (int k = 0; k < 3; k++) {
		static const char* const about[3] = {"Curious and friendly.", "Green, grumpy, and strong.", "Busy collectors of machines."};
		const int n = (int)StartBreeds(k).size();
		static const char* const count[11] = {"No breeds", "One breed", "Two breeds", "Three breeds", "Four breeds", "Five breeds", "Six breeds", "Seven breeds", "Eight breeds", "Nine breeds", "Ten breeds"};
		kinds[k].title = Capital(Plural(k)), kinds[k].on = s_proj.species == k, kinds[k].centred = true;
		kinds[k].text = fmt::format("{} {} to start from.", about[k], n < 11 ? count[n] : fmt::format("{} breeds", n));
		kinds[k].room = 126;
		kinds[k].why = k == s_proj.species ? "" : settled;
		kinds[k].picture = [k](ImDrawList* dl, ImVec2 a, ImVec2 b) { PaintBreed(dl, a, b, k, FirstBreed(k), false, std::max(1.25f, (b.y - a.y) / 100)); };
	}
	if (const int k = Cards("kinds", kinds, 3, 180, 420); k >= 0)
		SetSpecies(k);

	Section("Their pictures");
	const auto breeds = StartBreeds(s_proj.species);
	std::vector<Card> ways(2);
	ways[0].title = "Mix and colour", ways[0].on = WayNow() == MIXED;
	ways[0].text = breeds.size() > 1 ? "Choose a head, body, limbs, and tail from any breeds you have, and colour them. No drawing." : fmt::format("Start from the game's own {} and colour them. No drawing.", Kind(s_proj.species));
	ways[0].why = breeds.empty() ? "This copy of the game has no breeds of that kind to start from." : "";
	ways[1].title = "Draw them yourself", ways[1].on = WayNow() == DRAWN;
	ways[1].text = "One sheet with a place for each of 14 parts. The Builder turns them to every angle and makes every age.";
	if (pictured > 0) {
		ways[0].room = ways[1].room = pictured - 5;
		ways[0].picture = [](ImDrawList* dl, ImVec2 a, ImVec2 b) { PaintExamples(dl, a, b, s_proj.species); };
		ways[1].picture = [](ImDrawList* dl, ImVec2 a, ImVec2 b) {
			static const int some[5] = {1, 0, 5, 3, 13}; // (head, body, arm, thigh, tail)
			const float w = (b.x - a.x) / 5;
			for (int i = 0; i < 5; i++) {
				std::string key;
				std::vector<Pt> joints;
				if (const Pic* pic = PartShape(some[i], key, joints)) {
					ImVec2 corner;
					const ImGui::KeepLeftToRight kept(dl, a.x + w * i, a.x + w * (i + 1), false);
					const float z = FitPic(dl, TexOf(key, *pic, 0), ImVec2(a.x + w * i + 4, a.y), ImVec2(a.x + w * (i + 1) - 4, b.y), 2, corner);
					PaintDots(dl, some[i], joints, corner, z);
				}
			}
		};
	}
	if (const int w = Cards("ways", ways, 2, 240, 120); w >= 0)
		SetWay(w ? DRAWN : MIXED);
}

void SwapPieces();
const float SIDES = 215; // (what SideBySide takes, at its least)

void MixPage() {
	const auto all = PartBreeds(s_proj.species);
	const bool many = all.size() > 1;
	static const char* const stay[3] = {"Start from a whole breed, then swap any piece for another's. They stay norns, whoever's pieces they wear.", "Start from a whole breed, then swap any piece for another's. They stay grendels, whoever's pieces they wear.", "Start from a whole breed, then swap any piece for another's. They stay ettins, whoever's pieces they wear."};
	if (Intro("Put them together", many ? stay[s_proj.species] : fmt::format("The game has one breed of {}. The next step makes yours different.", Kind(s_proj.species)), many)) {
		OneChange change;
		for (auto& p : PIECES)
			TakePiece(p, all[Any((int)all.size())].slot, false);
	}
	const bool sides = Spare(SIDES, SIDES) > 0;
	// (the game's own, then those the player has installed: owner, 2026-12-29;
	// of any kind, a button for each: owner, 2027-01-02)
	Heading("Start from");
	static int shown = 0, shownFor = -1;
	static std::string shownOf;
	if (shownFor != s_proj.species || shownOf != s_dir.string()) { // (the kind they are, or that they are wholly one of)
		shownFor = shown = s_proj.species, shownOf = s_dir.string();
		if (const int now = PieceNow(PIECES[0]); now >= 0 && IsWhole(now))
			shown = KindOf(now, s_proj.species);
	}
	static const char* const kinds[3] = {"Norns", "Grendels", "Ettins"};
	for (int i = 0; i < 3; i++) {
		const int k = !i ? s_proj.species : i - (i <= s_proj.species); // (their own first)
		const auto n = std::count_if(all.begin(), all.end(), [&](auto& b) { return KindOf(b.slot, s_proj.species) == k; });
		if (!n)
			continue;
		const std::string label = fmt::format("{} ({})##kind{}", UiLanguage::shown(kinds[k]), n, k);
		Along(ButtonWidth(label.c_str()), i ? -1 : 14);
		if (Choice(label.c_str(), shown == k))
			shown = k;
		PointTo(kinds[k], shown == k);
	}
	std::vector<GameBreed> breeds;
	std::copy_if(all.begin(), all.end(), std::back_inserter(breeds), [&](auto& b) { return KindOf(b.slot, s_proj.species) == shown; });
	std::vector<Card> cards;
	for (auto& b : breeds) {
		Card c;
		c.title = b.name, c.named = true, c.on = IsWhole(b.slot), c.centred = true, c.room = 92;
		c.picture = [slot = b.slot](ImDrawList* dl, ImVec2 a, ImVec2 to) { PaintBreed(dl, a, to, KindOf(slot, s_proj.species), slot % OTHER_KIND, s_previewFemale, std::max(1.f, (to.y - a.y) / 92)); };
		cards.push_back(std::move(c));
	}
	if (const int k = Cards("breeds", cards, breeds.size() > 10 ? 7 : 5, 110, many ? 130 : 480); k >= 0) {
		OneChange change;
		for (auto& p : PIECES)
			TakePiece(p, breeds[k].slot, false);
	}
	if (many)
		SwapPieces();
	if (sides)
		SideBySide(320);
}

void SwapPieces() {
	const auto breeds = PartBreeds(s_proj.species);
	Section("Swap a piece");
	if (!BeginBoxes("pieces", 4, 190))
		return;
	for (auto& p : PIECES) {
		Box();
		ImGui::PushID(p.name);
		ImGui::TextUnformatted(p.name);
		std::vector<int> from;
		const bool tail = p.parts[0] == 6;
		if (tail)
			from.push_back(LEFT_OUT);
		for (auto& b : breeds)
			if (!tail || b.tail)
				from.push_back(b.slot);
		const int now = PieceNow(p), n = (int)from.size();
		const int at = (int)(std::find(from.begin(), from.end(), now) - from.begin());
		int go = 0;
		const float w = ImGui::GetContentRegionAvail().x, button = ImGui::GetFrameHeight();
		if (now >= 0) { // (whose kind it is)
			static const ImU32 colours[3] = {IM_COL32(236, 150, 72, 255), IM_COL32(96, 190, 96, 255), IM_COL32(120, 168, 232, 255)};
			const std::string kind = UiLanguage::shown(KindWord(now));
			const ImVec2 size = ImGui::CalcTextSize(kind.c_str()), b(ImGui::GetCursorScreenPos().x + w, ImGui::GetItemRectMax().y + 1), a(b.x - size.x - 8, b.y - size.y - 3);
			const ImU32 c = colours[KindOf(now, s_proj.species)];
			ImGui::GetWindowDrawList()->AddRect(a, b, c);
			ImGui::GetWindowDrawList()->AddText(ImVec2(a.x + 4, a.y + 2), c, kind.c_str());
		}
		const ImVec2 corner = ImGui::GetCursorScreenPos();
		if (ImGui::ArrowButton("back", ImGuiDir_Left))
			go = -1;
		ImGui::SameLine();
		const std::string name = now == LEFT_OUT ? "No tail" : now == OTHERWISE ? "Mixed in Advanced" : now == NOT_TAKEN ? "Your drawing" : TakenName(s_proj.species, now);
		const float room = w - button * 2 - ImGui::GetStyle().ItemSpacing.x * 2;
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(29, 42, 64, 255));
		{
			const bool named = now != LEFT_OUT && now != OTHERWISE && now != NOT_TAKEN;
			ImGui::g_TextAsIs += named;
			if (ImGui::Button((name + "##which").c_str(), ImVec2(room, 0)))
				ImGui::OpenPopup("which");
			ImGui::g_TextAsIs -= named;
		}
		ImGui::PopStyleColor();
		ImGui::SameLine();
		if (ImGui::ArrowButton("on", ImGuiDir_Right))
			go = 1;
		PointAt(p.name, corner, ImGui::GetItemRectMax());
		int take = OTHERWISE;
		if (go)
			take = from[at >= n ? 0 : (at + go + n) % n];
		if (ImGui::BeginPopup("which")) {
			int kind = s_proj.species;
			for (int f : from) {
				if (const int k = KindOf(f, s_proj.species); k != kind)
					ImGui::SeparatorText(Plural(kind = k).c_str());
				ImGui::g_TextAsIs += f != LEFT_OUT;
				if (ImGui::Selectable(fmt::format("{}##{}", f == LEFT_OUT ? "No tail" : TakenName(s_proj.species, f), f).c_str(), f == now))
					take = f;
				ImGui::g_TextAsIs -= f != LEFT_OUT;
			}
			ImGui::EndPopup();
		}
		if (take != OTHERWISE && take != now) {
			OneChange change;
			TakePiece(p, take, false);
		}
		ImGui::PopID();
		EndBox();
	}
	EndBoxes();
}

// the drawing of a part a sheet's place shows: the adult's, or another age's
const View* DrawnFor(const Part&& pt, int part, int view) = delete; // (it points into it)
const View* DrawnFor(const Part& pt, int part, int view) {
	if (pt.from != NOT_TAKEN)
		return nullptr;
	if (const View* v = FindView(pt, 4, view); ViewReady(part, v))
		return v;
	for (auto& [age, views] : pt.ages)
		if (const View* v = FindView(pt, age, view); ViewReady(part, v))
			return v;
	return nullptr;
}
int DrawnParts(int view = 0) {
	int n = 0;
	for (int i = 0; i < 14; i++)
		if (const Part pt = PartOf(i, s_previewFemale); view ? DrawnFor(pt, i, view) != nullptr : UsesDrawing(i, s_previewFemale))
			n++;
	return n;
}

// which of the three sheets is worked on, and what the two others are for
void SheetToggle() {
	static const char* const names[3] = {"Side", "Front", "Back"};
	for (int i = 0; i < 3; i++) {
		if (i)
			ImGui::SameLine(0, 2);
		// (the view from behind, not the way back: two words in most languages)
		if (Choice(i == 2 && UiLanguage::current() != "en" ? "Back view" : names[i], s_drawView == SHEET_VIEWS[i]))
			WorkOn(SHEET_VIEWS[i]);
		PointTo(names[i], s_drawView == SHEET_VIEWS[i]);
	}
	ImGui::SameLine(0, 10);
	const float left = ImGui::GetCursorPosX(), end = left + ImGui::GetContentRegionAvail().x;
	ImGui::BeginGroup();
	ImGui::AlignTextToFramePadding();
	ImGui::PushTextWrapPos(end);
	const int front = DrawnParts(8), back = DrawnParts(9);
	ImGui::TextDisabled("%s", s_drawView == 8 ? "If you like: without it, they show you their side when they face you." : s_drawView == 9 ? "If you like: without it, they show you their side when they face away." : front && back ? "They have a front and a back as well." : front ? "They have a front as well. A back is there if you like." : back ? "They have a back as well. A front is there if you like." : "All they need. A front and a back are there if you like, each on a sheet of its own.");
	ImGui::PopTextWrapPos();
	ImGui::EndGroup();
}

int s_sheetAsked = 0; // which a file is being chosen for
SheetMark s_tracedAsked; // ... and whose pictures are to be on it

// Something to trace (owner, 2026-12-28, of four mock-ups): any breed there is,
// with a look at it the way the sheet faces, and its pictures saved as PNGs,
// or on a drawing sheet to paint over and bring back.
// The one whose size the sheet is, until another is chosen
void Tracing() {
	static std::pair<int, int> chosen{-1, -1};
	std::vector<const BreedInfo*> all; // (their own kind first)
	for (bool own : {true, false})
		for (auto& b : KnownBreeds())
			if ((b.species == s_proj.species) == own && !b.disabled && b.parts.count('a') && b.parts.count('b'))
				all.push_back(&b);
	const BreedInfo* now = nullptr;
	for (auto& want : {chosen, std::pair<int, int>{s_proj.species, s_proj.refSlot}})
		for (auto* b : all)
			if (!now && b->species == want.first && b->slot == want.second)
				now = b;
	if (!now && !all.empty())
		now = all[0];
	if (!now)
		return;
	ImGui::Dummy(ImVec2(0, 2));
	if (!BeginBoxes("trace", 1, 0))
		return;
	Box();
	Heading("Something to trace?");
	ImGui::SetNextItemWidth(-1);
	if (ImGui::BeginCombo("##trace", BreedLabel(*now).c_str(), ImGuiComboFlags_HeightLarge)) {
		for (auto* b : all)
			if (ImGui::Selectable(fmt::format("{}##{}-{}", BreedLabel(*b), b->species, b->slot).c_str(), b == now))
				chosen = {b->species, b->slot}, now = b;
		ImGui::EndCombo();
	}
	const int some[4] = {1, 0, 5, 3}, f = SheetFrame(s_drawView); // (head, body, arm, thigh)
	const float gap = 4, w = std::floor((ImGui::GetContentRegionAvail().x - gap * 3) / 4), h = 52;
	const ImVec2 at = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	for (int i = 0; i < 4; i++) {
		const ImVec2 a(at.x + i * (w + gap), at.y), b = a + ImVec2(w, h);
		dl->AddRectFilled(a, b, IM_COL32(45, 49, 58, 255));
		const PartSet& set = PartsOf(now->species, now->slot, some[i], 4, s_previewFemale);
		ImVec2 corner;
		if (set.ok() && (int)set.frames.size() > f && !set.frames[f].empty())
			FitPic(dl, TexOf(fmt::format("trace/{}/{}/{}/{}/{}/{}", now->species, now->slot, some[i], f, (int)s_previewFemale, FilesNow()), set.frames[f], 0), a, b, 2, corner);
	}
	ImGui::Dummy(ImVec2(w * 4 + gap * 3, h));
	ImGui::BeginDisabled(BreedPictures::busy());
	if (ImGui::Button("Save Pictures as PNGs..."))
		BreedPictures::ask(*now, BreedPictures::BUILDER);
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("Every picture of its body parts as a file of its own, by sex, age, and part, to trace or draw over. You choose where they go. They belong to whoever drew them: ask before you share a breed made from them.");
	PointTo("Save Pictures as PNGs...");
	if (ImGui::Button("Save as Sheet...")) {
		s_tracedAsked = {now->species, now->slot, s_drawView, s_previewFemale};
		AskForFile("sheet-traced", "PNG pictures", "png", true, CleanName(BreedLabel(*now)) + (s_drawView == 8 ? "-front.png" : s_drawView == 9 ? "-back.png" : "-sheet.png"));
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", fmt::format("The drawing sheet with their own pictures on it, {}, to paint over. Bring it back as you would the grey one: they need no lining up.", s_drawView == 8 ? "from the front" : s_drawView == 9 ? "from the back" : "from the side").c_str());
	PointTo("Save as Sheet...");
	EndBox();
	EndBoxes();
}

// how wide a text is wrapped in a part's cell of the sheet, `w` wide: from 5 px
// in, or the whole cell where a word is too long for that
float CellRoom(const char* text, float w) {
	float longest = 0;
	std::string words = UiLanguage::shown(text);
	if (ImGui::g_Mirrored) // (Arabic letters are as wide as they are where they join)
		words = PixelText::encode(PixelText::joined(PixelText::decode(words)));
	const ImGui::TextAsIs asIs;
	for (size_t i = 0; i < words.size();) {
		const size_t end = std::min(words.find(' ', i), words.size());
		for (auto& part : ImGuiUtils::BreakableParts(words.substr(i, end - i)))
			longest = std::max(longest, ImGui::CalcTextSize(part.c_str()).x);
		i = end + 1;
	}
	return std::min(std::max(w - 8, longest), w);
}

void CellText(ImDrawList* dl, ImVec2 at, ImU32 colour, const char* text, float w) {
	const float in = CellRoom(text, w);
	PaintText(dl, at + ImVec2(std::floor(std::min(5.f, w - in)), 0), colour, text, in);
}

void DrawPage() {
	Intro("Draw them", fmt::format("One picture with a place for each of the 14 parts, seen from the {}.", s_drawView == 8 ? "front" : s_drawView == 9 ? "back" : "side").c_str(), false);
	SheetToggle();
	const int view = s_drawView, drawn = DrawnParts(view), sides = view ? DrawnParts() : drawn;
	const char* const facing = view == 8 ? "facing you" : view == 9 ? "facing away" : "facing right";
	const auto& breeds = GameBreeds(s_proj.species);
	const float side = std::min(250.f, ImGui::GetContentRegionAvail().x);
	const bool wide = ImGui::GetContentRegionAvail().x > 560;
	ImGui::BeginGroup();
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + side);
	if (ImGui::BeginChild("steps", ImVec2(side, 0), ImGuiChildFlags_AutoResizeY)) {
		if (BeginBoxes("steps", 1, 0)) {
			Box();
			Heading("1. Save the sheet");
			Hint("The grey shapes are a guide to size, from your own copy of the game.");
			if (breeds.size() > 1) {
				ImGui::SetNextItemWidth(-1);
				if (ImGui::BeginCombo("##guide", fmt::format("{}'s size", TakenName(s_proj.species, s_proj.refSlot)).c_str())) {
					for (auto& b : breeds)
						if (ImGui::Selectable(fmt::format("{}'s size##{}", b.name, b.slot).c_str(), b.slot == s_proj.refSlot) && b.slot != s_proj.refSlot) {
							Change();
							s_proj.refSlot = b.slot;
							Changed();
						}
					ImGui::EndCombo();
				}
			}
			if (ImGui::Button("Save the Sheet...")) {
				s_sheetAsked = view;
				AskForFile("sheet-out", "PNG pictures", "png", true, CleanName(BreedName()) + (view == 8 ? "-front.png" : view == 9 ? "-back.png" : "-sheet.png"));
			}
			PointTo("Save the Sheet...");
			EndBox();
			Box();
			Heading("2. Draw on it");
			Hint(fmt::format("In any paint program. Draw over the grey, {}, dots and all. The dots are where parts join: gold the one before, blue the next.", facing).c_str());
			EndBox();
			Box();
			Heading("3. Bring it back");
			Hint(view && !sides ? "The side comes first: this one is made to match it." : "The Builder cuts it up, and knows the joints from the dots.");
			if (Choice(drawn ? "Bring in Another..." : "Bring in the Sheet...", !drawn && (!view || sides))) {
				s_sheetAsked = view;
				AskForFile("sheet-in", "Pictures", "png;bmp");
			}
			PointTo("Bring in the Sheet...");
			// (the females have only what is theirs to clear, which the toggle's Same as Males does)
			if (drawn && !s_previewFemale) {
				Along(ButtonWidth("Clear"));
				if (ImGui::Button("Clear")) {
					OneChange change;
					for (int i = 0; i < 14 && view; i++)
						for (auto* ages : {&s_proj.parts[i].ages, &s_proj.hers[i].ages})
							for (auto a = ages->begin(); a != ages->end();) {
								std::erase_if(a->second, [&](auto& one) { return one.first % 10 == view; }); // (a head's in every feeling)
								a = a->second.empty() ? ages->erase(a) : std::next(a);
							}
					for (int i = 0; i < 14 && !view; i++)
						s_proj.parts[i].ages.clear(), s_proj.parts[i].flight.clear(), s_proj.parts[i].from = NOT_TAKEN, s_proj.hers[i] = Hers();
				}
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("%s", view == 8 ? "Take every drawing from the front off them, the females' own too. The rest stay." : view == 9 ? "Take every drawing from the back off them, the females' own too. The rest stay." : "Take every drawing off them, the front, the back, and the females' own too, to start again.");
			}
			EndBox();
			EndBoxes();
		}
		Tracing();
	}
	ImGui::EndChild();
	ImGui::PopTextWrapPos();
	ImGui::EndGroup();
	if (wide)
		ImGui::SameLine(0, 12);
	ImGui::BeginGroup();
	const bool none = PartOf(6, s_previewFemale).from == LEFT_OUT && PartOf(13, s_previewFemale).from == LEFT_OUT;
	const std::string from = view == 8 ? ", from the front" : view == 9 ? ", from the back" : "";
	Heading(((!drawn ? "The sheet" : s_previewFemale ? "The females' sheet" : "Your sheet") + from).c_str());
	if (drawn) {
		const std::string count = fmt::format("{} of {} parts", drawn, none ? 12 : 14);
		ImGui::SameLine();
		ImGui::TextColored(ImColor(drawn >= (none ? 12 : 14) ? GREEN : GOLD), "%s", count.c_str());
	}
	const float room = ImGui::GetContentRegionAvail().x, w = std::floor((room - 4 * 4) / 5), line = ImGui::GetTextLineHeight();
	int lines = 2; // (of a part's name)
	for (int part : CELLS) {
		const std::string name = SheetPartName(part, view);
		lines = std::max(lines, (int)std::lround(ImGui::CalcTextSize(name.c_str(), nullptr, false, CellRoom(name.c_str(), w)).y / line));
	}
	const float high = std::clamp((ImGui::GetContentRegionAvail().y - 8) / 3 - line * lines - 10, 70.f, 260.f);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 at = ImGui::GetCursorScreenPos();
	const float cell = high + line * lines + 6;
	for (int i = 0; i < 15; i++) {
		const ImVec2 a(at.x + (i % 5) * (w + 4), at.y + (i / 5) * (cell + 4)), b = a + ImVec2(w, cell);
		if (i == 14) {
			CellText(dl, a + ImVec2(0, 8), DIM, view ? "Do as many as you like: any part left as it is shows its side view." : "One face is enough. Advanced takes six feelings and shut eyes.", w);
			break;
		}
		const int part = CELLS[i];
		dl->AddRectFilled(a, b, IM_COL32(45, 49, 58, 255));
		const Pic* pic = nullptr;
		std::vector<Pt> joints;
		std::string key;
		int gen = 0;
		const Part pt = PartOf(part, s_previewFemale);
		const View* const turned = view ? DrawnFor(pt, part, view) : nullptr;
		const bool mine = view ? turned != nullptr : UsesDrawing(part, s_previewFemale);
		if (turned) {
			pic = &ViewPic(*turned);
			key = fmt::format("sheet/mine/{}/{}/{}", part, (int)s_previewFemale, view), gen = s_gen;
		} else if (mine) {
			const auto& ages = pt.ages;
			const auto age = ages.count(4) && !ages.at(4).empty() ? ages.find(4) : std::find_if(ages.begin(), ages.end(), [](auto& v) { return !v.second.empty(); });
			const auto side = age->second.count(0) ? age->second.find(0) : age->second.begin();
			pic = &ViewPic(side->second);
			key = fmt::format("sheet/mine/{}/{}", part, (int)s_previewFemale), gen = s_gen;
		} else if (pt.from != LEFT_OUT) {
			pic = PartShape(part, key, joints, view);
		}
		const float under = a.y + high + 3;
		if (pic && !pic->empty()) {
			const Tex& t = TexOf(key, *pic, gen);
			ImVec2 corner;
			const ImGui::KeepLeftToRight kept(dl, a.x, b.x, false);
			const float z = FitPic(dl, t, a, ImVec2(b.x, under), 2, corner);
			PaintDots(dl, part, joints, corner, z);
		} else
			CellText(dl, ImVec2(a.x, a.y + high / 2 - line), DIM, "No tail", w);
		const bool missing = !view && drawn && !mine && pt.from == NOT_TAKEN;
		const bool own = mine && s_previewFemale && (view ? std::any_of(s_proj.hers[part].ages.begin(), s_proj.hers[part].ages.end(), [&](auto& a) { return a.second.count(view) != 0; }) : s_proj.hers[part].drawn()); // (the females')
		CellText(dl, ImVec2(a.x, under), missing ? RED : own ? GOLD : DIM, SheetPartName(part, view).c_str(), w);
	}
	ImGui::Dummy(ImVec2(room, (cell + 4) * 3));
	ImGui::EndGroup();
}

void TakeSheets() { // (whatever step it is by the time the player has chosen a file)
	BreedPictures::news(s_message, BreedPictures::BUILDER);
	fs::path got;
	if (TakeFile("sheet-out", got)) {
		if (got.extension() != ".png")
			got += ".png";
		s_message = SaveSheet(got, s_sheetAsked) ? fmt::format("Saved the sheet as {}.", got.filename().string()) : fmt::format("Couldn't save {}.", got.string());
	}
	if (TakeFile("sheet-traced", got)) {
		if (got.extension() != ".png")
			got += ".png";
		s_message = SaveSheet(got, s_tracedAsked) ? fmt::format("Saved the sheet as {}.", got.filename().string()) : fmt::format("Couldn't save {}.", got.string());
	}
	if (TakeFile("sheet-in", got)) {
		int view = s_sheetAsked;
		if (TakeSheet(LoadPic(got), view, s_message) && s_drawView != view) // (it was another of the three)
			WorkOn(view);
	}
}

// ---- their colours, a part at a time (owner, 2027-01-02: "A for both") ----

int s_area = 0; // the one worked on: 0 all of them, else by Areas(), from 1

std::vector<int> PartsIn(int area) {
	if (area > 0)
		return Areas()[area - 1].parts;
	std::vector<int> all;
	for (int i = 0; i < PAINTED_PARTS; i++)
		all.push_back(i);
	return all;
}
ImU32 Solid(const std::array<uint8_t, 3>& c) {
	return IM_COL32(c[0], c[1], c[2], 255);
}
// what a part has most of, as it is now: kept until something is changed
const std::array<uint8_t, 3>* Shows(int part, bool female) {
	static std::map<std::pair<int, bool>, std::array<uint8_t, 3>> kept;
	static std::map<std::pair<int, bool>, bool> has;
	static int gen = -1;
	static fs::path of;
	if (gen != s_gen || of != s_dir)
		gen = s_gen, of = s_dir, kept.clear(), has.clear();
	const std::pair<int, bool> key{part, female};
	if (!has.count(key))
		has[key] = ColourShown(part, female, kept[key]);
	return has[key] ? &kept[key] : nullptr;
}

// a slider on a strip of the colours it would give: true while it is moved.
// Undo has each move as one change
bool Strip(const char* name, float& v, const std::function<ImU32(float)>& colour, const std::string& number) {
	ImGui::PushID(name);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(name);
	ImGui::SameLine(LABELS);
	const float h = ImGui::GetFrameHeight(), w = std::max(80.f, std::min(460.f, ImGui::GetContentRegionAvail().x - 56));
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("strip", ImVec2(w, h));
	PointTo(name);
	const float pad = 4, room = w - 2 * pad;
	bool moved = false;
	if (ImGui::IsItemActivated())
		Change();
	if (ImGui::IsItemActive()) {
		const float to = std::clamp((ImGui::GetIO().MousePos.x - p.x - pad) / room, 0.f, 1.f);
		moved = std::fabs(to - v) > 0.0005f;
		v = to;
	}
	if (ImGui::IsItemDeactivated())
		Changed(); // (let go: saved)
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float top = p.y + 4, foot = p.y + h - 4;
	const int n = 24;
	for (int i = 0; i < n; i++) {
		const ImU32 a = colour((float)i / n), b = colour((float)(i + 1) / n);
		dl->AddRectFilledMultiColor(ImVec2(p.x + pad + room * i / n, top), ImVec2(p.x + pad + room * (i + 1) / n, foot), a, b, b, a);
	}
	dl->AddRect(ImVec2(p.x + pad - 1, top - 1), ImVec2(p.x + pad + room + 1, foot + 1), PANEL_EDGE);
	const float at = std::floor(p.x + pad + room * std::clamp(v, 0.f, 1.f));
	const bool lit = ImGui::IsItemHovered() || ImGui::IsItemActive();
	dl->AddRectFilled(ImVec2(at - 3, p.y + 1), ImVec2(at + 4, p.y + h - 1), IM_COL32(20, 22, 28, 255));
	dl->AddRect(ImVec2(at - 3, p.y + 1), ImVec2(at + 4, p.y + h - 1), lit ? GOLD : WHITE, 0, 0, 2);
	ImGui::SameLine();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(number.c_str());
	ImGui::PopID();
	return moved;
}

// hue, saturation, and brightness for a colour: true while one is moved. (A
// grey has no hue: the one it was given is kept while the page is open.)
bool HueStrips(const char* id, std::array<uint8_t, 3>& rgb) {
	struct Kept {
		std::array<uint8_t, 3> rgb{};
		float h = 0, s = 0, v = -1;
	};
	static std::map<std::string, Kept> kept;
	auto back = [](float h, float s, float v) {
		float r, g, b;
		ImGui::ColorConvertHSVtoRGB(std::min(h, 0.9999f), s, v, r, g, b);
		return std::array<uint8_t, 3>{(uint8_t)std::lround(r * 255), (uint8_t)std::lround(g * 255), (uint8_t)std::lround(b * 255)};
	};
	Kept& k = kept[id];
	if (k.v < 0 || k.rgb != rgb) {
		const float h = k.h, s = k.s;
		ImGui::ColorConvertRGBtoHSV(rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f, k.h, k.s, k.v);
		if (k.s < 0.004f)
			k.h = h;
		if (k.v < 0.004f)
			k.h = h, k.s = s;
		k.rgb = rgb;
	}
	ImGui::PushID(id);
	bool moved = Strip("Hue", k.h, [&](float t) { return Solid(back(t, std::max(0.45f, k.s), std::max(0.55f, k.v))); }, fmt::format("{:.0f}", k.h * 360));
	moved |= Strip("Saturation", k.s, [&](float t) { return Solid(back(k.h, t, std::max(0.35f, k.v))); }, fmt::format("{:.0f}%", k.s * 100));
	moved |= Strip("Brightness", k.v, [&](float t) { return Solid(back(k.h, k.s, t)); }, fmt::format("{:.0f}%", k.v * 100));
	ImGui::PopID();
	if (moved)
		rgb = k.rgb = back(k.h, k.s, k.v);
	return moved;
}

void AreaChips() {
	const bool female = s_previewFemale;
	const float box = ImGui::GetTextLineHeight() - 3, dot = 8;
	for (int i = 0; i <= (int)Areas().size(); i++) {
		const char* const name = i ? Areas()[i - 1].name : "Every part";
		const auto parts = PartsIn(i);
		const bool pattern = std::any_of(parts.begin(), parts.end(), [&](int p) { return PatternFor(p, female) && Mine(ArmOf(p), female); });
		const ImVec2 pad = ImGui::GetStyle().FramePadding, size(ImGui::CalcTextSize(name).x + box + 6 + (pattern && i ? dot + 3 : 0) + pad.x * 2 + 2, ImGui::GetFrameHeight());
		if (i)
			Along(size.x);
		ImGui::PushID(i);
		if (ImGui::InvisibleButton("chip", size))
			s_area = i;
		PointTo(name, s_area == i);
		const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(a, b, s_area == i ? IM_COL32(66, 110, 171, 255) : ImGui::IsItemHovered() ? OVER : IM_COL32(33, 46, 69, 255));
		if (s_area == i)
			dl->AddRect(a - ImVec2(1, 1), b + ImVec2(1, 1), GOLD, 0, 0, 2);
		const ImVec2 c(a.x + pad.x, std::floor((a.y + b.y - box) / 2));
		if (const auto* rgb = Shows(i ? parts.back() : 0, female))
			dl->AddRectFilled(c, c + ImVec2(box, box), Solid(*rgb));
		dl->AddRect(c, c + ImVec2(box, box), IM_COL32(12, 14, 18, 255));
		dl->AddText(ImVec2(c.x + box + 6, a.y + pad.y), WHITE, name);
		if (pattern && i)
			dl->AddCircleFilled(ImVec2(b.x - pad.x - dot / 2, (a.y + b.y) / 2), 2.5f, GOLD);
		ImGui::PopID();
	}
}

void SurpriseColours() {
	OneChange change;
	const bool female = s_previewFemale;
	const auto all = PartsIn(0);
	for (int i : all)
		ClearPaint(i, female), ClearPattern(i, female);
	const Paint coat{SWATCHES[Any(12)].rgb, 80};
	GiveColour(COAT, female, coat);
	if (Any(2))
		GiveColour({1}, female, coat);
	for (const std::vector<int>& ends : {std::vector<int>{FAR_HAND, NEAR_HAND, 11, 12}, {13}})
		switch (Any(3)) {
			case 0: GiveColour(ends, female, Paint{SWATCHES[Any(12)].rgb, 80}); break;
			case 1: {
				Paint p{{200, 150, 120}, 90, true};
				p.rgb = ColourOf(p, female);
				GiveColour(ends, female, p);
				break;
			}
			default: break; // (as they are)
		}
	if (!Any(3))
		return;
	Pattern p = UsualPattern(1 + Any(4));
	for (int tries = 0; tries < 12; tries++) { // (one that shows on the coat)
		int apart = 0;
		for (int k = 0; k < 3; k++)
			apart += std::abs(p.rgb[k] - coat.rgb[k]);
		if (tries && apart > 190)
			break;
		if (tries || apart <= 190 || Any(2))
			p.rgb = SWATCHES[Any(12)].rgb;
	}
	p.size = 20 + Any(50);
	std::vector<int> on = {0};
	for (const std::vector<int>& more : {std::vector<int>{2, 3}, {4, 5}, {7, 8}, {6}, {9, 10}})
		if (Any(2))
			on.insert(on.end(), more.begin(), more.end());
	for (int i : on)
		SetPattern(i, female, p);
}

void ColourPage() {
	if (Intro("Colour them", "Press a part on the creature, or choose it here. A gold dot: it has a pattern.", true))
		SurpriseColours();
	const bool female = s_previewFemale;
	s_area = std::clamp(s_area, 0, (int)Areas().size());
	AreaChips();
	const auto parts = PartsIn(s_area);
	const std::string name = s_area ? Areas()[s_area - 1].name : "Every part";
	const bool mine = std::any_of(parts.begin(), parts.end(), [&](int i) { return Mine(ArmOf(i), female); });

	// ---- the colour ----
	auto asMales = [&](int i) { return female && !s_proj.paint[FEMALES].count(i) && !s_proj.pattern[FEMALES].count(i); };
	const bool males = female && std::all_of(parts.begin(), parts.end(), asMales);
	const int first = parts.size() > 2 ? 0 : parts.back(); // (of all: the body's)
	std::optional<Paint> had; // (copies: what they are in changes as things are chosen)
	if (const Paint* p = PaintFor(first, female))
		had = *p;
	Paint now = had ? *had : Paint();
	// (are they all the same? If not, no choice is lit, and the sliders begin at the first's)
	const bool even = std::all_of(parts.begin(), parts.end(), [&](int i) {
		const Paint* p = PaintFor(i, female);
		return !Mine(ArmOf(i), female) || (p ? had && *p == *had : !had);
	});
	const bool alike = std::all_of(parts.begin(), parts.end(), [&](int i) {
		const Pattern *p = PatternFor(i, female), *q = PatternFor(first, female);
		return !Mine(ArmOf(i), female) || (p ? q && *p == *q : !q);
	});
	const bool none = even && !had && !males, own = even && had && !had->mouth && !males, mouthed = even && had && had->mouth && !males;
	std::optional<std::array<uint8_t, 3>> shown;
	if (const auto* rgb = Shows(first, female))
		shown = *rgb;
	now.rgb = had ? ColourOf(*had, female) : shown ? *shown : now.rgb;
	auto give = [&](const Paint& p, bool whole) {
		GiveColour(parts, female, p);
		if (whole)
			Changed();
		else
			s_gen++, ChangedText(false);
	};
	auto choose = [&](const Paint& p) {
		Change();
		give(p, true);
	};
	Section(name.c_str());
	if (!mine)
		Hint("Draw this part first, or take one of a breed's: the page before.");
	ImGui::BeginDisabled(!mine);
	if (Choice("As they are", none) && !none)
		choose(Paint());
	PointTo("As they are", none);
	Along(ButtonWidth("A colour"));
	if (Choice("A colour", own) && !own)
		choose(Paint{now.rgb, had ? now.percent : 90});
	PointTo("A colour", own);
	if (s_area != 1 && s_area) { // (the mouth is on the head)
		Along(ButtonWidth("Same as the mouth"));
		std::array<uint8_t, 3> mouth;
		ImGui::BeginDisabled(!MouthColour(female, mouth));
		if (Choice("Same as the mouth", mouthed) && !mouthed)
			choose(Paint{mouth, 90, true});
		ImGui::EndDisabled();
		PointTo("Same as the mouth", mouthed);
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("The skin about their mouth, whatever head or colour you give them later.");
	}
	Along(ButtonWidth("Take from..."));
	if (ImGui::Button("Take from..."))
		ImGui::OpenPopup("take");
	if (ImGui::BeginPopup("take")) {
		const float box = ImGui::GetTextLineHeight();
		auto offer = [&](const char* what, const std::array<uint8_t, 3>& rgb, int id) {
			ImGui::PushID(id);
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddRectFilled(at, at + ImVec2(box, box), Solid(rgb));
			ImGui::Dummy(ImVec2(box, box));
			ImGui::SameLine();
			if (ImGui::Selectable(what))
				choose(Paint{rgb, had ? std::max(now.percent, 30) : 90});
			ImGui::PopID();
		};
		for (int i = 1; i <= (int)Areas().size(); i++)
			if (const int p = PartsIn(i).back(); i != s_area && Mine(ArmOf(p), female))
				if (const auto* rgb = Shows(p, female))
					offer(Areas()[i - 1].name, *rgb, i);
		ImGui::Separator();
		for (int i = 0; i < 12; i++)
			offer(SWATCHES[i].name, SWATCHES[i].rgb, 100 + i);
		ImGui::EndPopup();
	}
	if (female) {
		Along(ButtonWidth("As the males"));
		if (Choice("As the males", males) && !males) {
			OneChange change;
			for (int i : parts)
				ClearPaint(i, true), ClearPattern(i, true);
		}
		PointTo("As the males", males);
	}
	if (HueStrips("colour", now.rgb)) {
		now.mouth = false;
		if (!had)
			now.percent = 90;
		give(now, false);
	}
	float strong = now.percent / 100.f;
	if (Strip("Strength", strong, [&](float t) {
			const std::array<uint8_t, 3> dark = {46, 48, 54};
			std::array<uint8_t, 3> c;
			for (int k = 0; k < 3; k++)
				c[k] = (uint8_t)std::lround(dark[k] + (now.rgb[k] - dark[k]) * t);
			return Solid(c);
		},
			now.percent ? fmt::format("{}%", now.percent) : "none")) {
		now.percent = (int)std::lround(strong * 100);
		give(now, false);
	}

	// ---- the pattern ----
	const bool laid = PatternFor(first, female);
	Pattern pattern = laid ? *PatternFor(first, female) : Pattern();
	static const char* const on[11] = {"A pattern on every part", "A pattern on the head", "A pattern on the body", "A pattern on the upper arms", "A pattern on the lower arms", "A pattern on the hands", "A pattern on the thighs", "A pattern on the shins", "A pattern on the feet", "A pattern on the tail", "A pattern on the tail tip"};
	Section(on[s_area]);
	auto lay = [&](const Pattern& p, bool whole) {
		for (int i : parts)
			SetPattern(i, female, p);
		if (whole)
			Changed();
		else
			s_gen++, ChangedText(false);
	};
	// (one in colours the player chose keeps them as another kind; else each has its own)
	auto as = [&](int k) {
		Pattern p = laid && pattern != UsualPattern(pattern.kind) ? pattern : UsualPattern(k);
		p.kind = k;
		return p;
	};
	std::vector<Card> cards(5);
	const std::array<uint8_t, 3> ground = shown && !laid ? *shown : had ? now.rgb : shown ? *shown : now.rgb;
	for (int k = 0; k < 5; k++) {
		const Pattern p = as(k);
		cards[k].title = PATTERNS[k], cards[k].centred = true, cards[k].room = 44, cards[k].on = alike && pattern.kind == k;
		cards[k].picture = [k, p, ground](ImDrawList* dl, ImVec2 a, ImVec2 b) {
			const std::string key = fmt::format("pattern/{}", k), of = fmt::format("{},{},{},{},{},{},{},{}", p.rgb[0], p.rgb[1], p.rgb[2], p.percent, p.size, ground[0], ground[1], ground[2]);
			PaintThumb(dl, a, b, key, ThumbOf(key, of, [&] { return PatternSample(ground, p); }), 1);
		};
	}
	if (const int k = Cards("patterns", cards, 5, 74); k >= 0 && (k != pattern.kind || !alike) && mine) {
		Change();
		pattern = k ? as(k) : Pattern();
		lay(pattern, true);
	}
	if (pattern.kind != Pattern::NONE) {
		if (HueStrips("pattern", pattern.rgb))
			lay(pattern, false);
		float opaque = pattern.percent / 100.f, size = pattern.size / 100.f;
		if (Strip("Opacity", opaque, [&](float t) {
				std::array<uint8_t, 3> c;
				for (int k = 0; k < 3; k++)
					c[k] = (uint8_t)std::lround(ground[k] + (pattern.rgb[k] - ground[k]) * t);
				return Solid(c);
			},
				fmt::format("{}%", pattern.percent))) {
			pattern.percent = std::max(5, (int)std::lround(opaque * 100)); // (none at all is None)
			lay(pattern, false);
		}
		if (Strip("Size", size, [](float t) { return IM_COL32(60 + 70 * t, 70 + 74 * t, 84 + 78 * t, 255); }, fmt::format("{}%", pattern.size))) {
			pattern.size = (int)std::lround(size * 100);
			lay(pattern, false);
		}
	}
	ImGui::EndDisabled();
	ImGui::Dummy(ImVec2(0, 4));
	// (the game's own changes with age, which a breed can go without)
	auto aged = [](const char* label, const char* usual, bool& asDrawn) {
		if (const int k = Pick(label, {usual, "As drawn"}, asDrawn); k >= 0 && (k == 1) != asDrawn) {
			OneChange change;
			asDrawn = k == 1;
		}
	};
	aged("Newborns", "Extra vivid", s_proj.traits.babiesAsDrawn);
	aged("The very old", "Greyed", s_proj.traits.ancientsAsDrawn);
	SideBySide(320);
}

void NaturePage() {
	const bool byHand = NatureByHand(s_proj);
	const int now = NatureNow();
	if (Intro("What are they like?", now < 0 || byHand ? "" : fmt::format("Each one still turns out a little different, as all {} do.", Kinds()), true)) {
		OneChange change;
		BeNature(Any((int)Natures().size()));
		for (auto& key : {"size", "lifespan", "fertility"})
			SetDial(key, (Any(3) - 1) * 50, true);
		BeHabits(Any(3) ? HabitsOfKind() : Any(5));
	}
	if (now < 0 || byHand) {
		ImGui::TextColored(ImColor(GOLD), "Set in Advanced.");
		Along(300);
		Hint(byHand ? "Some of their genes were changed one by one: those stay as they are, whatever is chosen here." : "Nothing here changes that, unless you choose a character below.");
	}
	static const char* const TRAITS[5] = {"Boldness", "Energy", "Company", "Temper", "Learning"};
	std::vector<Card> cards;
	for (size_t i = 0; i < Natures().size(); i++) {
		const Nature& n = Natures()[i];
		Card c;
		c.title = n.name, c.text = n.about, c.on = now == (int)i;
		c.extra = 5 * 14 + 6;
		// (themselves, looking it, where there is room to spare)
		c.picture = [name = std::string(n.name)](ImDrawList* dl, ImVec2 a, ImVec2 b) {
			const int face = name == "Gentle carer" || name == "Explorer" ? 1 : name == "Warrior" ? 3 : 0; // (EXPRESSIONS)
			dl->AddRectFilled(a, b, IM_COL32(38, 52, 44, 255));
			DrawPortrait(dl, a, b, s_viewAdult ? 4 : 0, s_previewFemale, face);
		};
		c.more = [&n, bars = UiLanguage::room(74, TRAITS, 10)](ImDrawList* dl, ImVec2 a, ImVec2 b) {
			// (along the bottom, so that a row's bars are level)
			const float top = b.y - 5 * 14 + 2;
			for (int t = 0; t < 5; t++) {
				const float y = top + t * 14, x0 = a.x + bars, x1 = b.x - 4;
				dl->AddText(ImVec2(a.x, y), DIM, TRAITS[t]);
				dl->AddRectFilled(ImVec2(x0, y + 5), ImVec2(x1, y + 9), IM_COL32(66, 73, 90, 255));
				dl->AddCircleFilled(ImVec2(x0 + (x1 - x0) * std::clamp(n.bars[t], 0.f, 1.f), y + 7), 4, GOLD);
			}
		};
		cards.push_back(std::move(c));
	}
	if (const int k = Cards("natures", cards, 3, 210, 320, 74); k >= 0) {
		OneChange change;
		BeNature(k);
	}
	Section("Their bodies");
	const std::vector<std::tuple<const char*, const char*, std::vector<const char*>>> dials = {{"Size", "size", {"Small", "Ordinary", "Large"}}, {"Life", "lifespan", {"Short", "Ordinary", "Long"}}, {"Eggs", "fertility", {"Few", "Ordinary", "Many"}}};
	for (auto& [label, key, choices] : dials) {
		const int k = Third(DialNow(key));
		std::string about = std::string(key) == "lifespan" ? LifeWords() : "";
		if (k < 0)
			about = about.empty() ? "Set in Advanced." : "Set in Advanced. " + about;
		if (const int to = Pick(label, choices, k, about); to >= 0)
			SetDial(key, (to - 1) * 50, std::string(key) == "size");
	}
	Section("Their habits, and their family");
	static const char* const does[5] = {"None of a grendel's or an ettin's: they do as they please.", "They lie up by day, and prowl after norns by night; they steal eggs, and carry germs.", "They run in a pack, hunt the weak, and steal food; they learn words fast, and are easily won over.", "Loners and thieves, deaf to the hand, who hardly breed. Not for a breed you mean to teach.", "They hoard, mind machines and eggs, and carry food to the hungry."};
	const int habits = HabitsNow();
	if (const int to = Pick("Habits", {"None", "Bulbous grendel", "Boney grendel", "Grouchy grendel", "Ettin"}, habits, habits < 0 ? "A mixture, set in Advanced." : std::string(habits == HabitsOfKind() ? "As their kind. " : "") + does[habits]); to >= 0 && to != habits)
		BeHabits(to);
	int& stock = s_proj.traits.stock;
	if (const int to = Pick("Founders", {"Unrelated", "Small herd", "One family"}, stock == 0 ? 0 : stock > 4 ? 1 : 2, stock == 0 ? "The first of them are no kin." : stock > 4 ? "All are kin, as cousins are: a rare breed." : "All are as brother and sister: their line soon weakens."); to >= 0) {
		OneChange change;
		stock = to == 0 ? 0 : to == 1 ? 8 : 4;
		ChangedText();
	}
	// quirks they are all to have (Quirks.h; never, or half of them: Advanced)
	Section("Their quirks");
	Hint("Every creature comes by a few of their own. You can give the whole breed one or two more, to be known by.");
	ImGui::SetNextItemWidth(260);
	if (ImGui::BeginCombo("##addquirk", "Give them all a quirk", ImGuiComboFlags_HeightLarge)) {
		std::vector<int> all;
		for (int q = 0; q < Quirks::QUIRKS; q++)
			if (Quirks::fits(q, s_proj.species + 1))
				all.push_back(q);
		std::sort(all.begin(), all.end(), [](int a, int b) { return std::string(Quirks::name(a)) < Quirks::name(b); });
		for (int q : all) {
			auto it = s_proj.traits.quirks.find(Quirks::key(q));
			if (ImGui::Selectable(Quirks::name(q), it != s_proj.traits.quirks.end() && it->second == BreedTraits::QUIRK_ALWAYS))
				SetQuirk(q, BreedTraits::QUIRK_ALWAYS);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", Quirks::says(q));
		}
		ImGui::EndCombo();
	}
	int gone = -1, n = 0;
	for (auto& [k, v] : s_proj.traits.quirks) {
		if (v != BreedTraits::QUIRK_ALWAYS)
			continue;
		const int q = Quirks::fromKey(k);
		const std::string label = fmt::format("{}  x##{}", Quirks::name(q), k);
		Along(ButtonWidth(label.c_str()));
		if (ImGui::Button(label.c_str()))
			gone = q;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s\nClick to take it off.", Quirks::says(q));
		n++;
	}
	if (gone >= 0)
		SetQuirk(gone, -1);
	if (n > Quirks::MOST_SHOWN)
		Hint(fmt::format("A creature shows {} at most: the rest will be carried unseen.", Quirks::MOST_SHOWN).c_str());
}

void AbilitiesPage() {
	BreedTraits::Traits& t = s_proj.traits;
	if (Intro("What can they do?", "Ordinary creatures need none of this. Leave it, and they walk, climb, swim, and breathe air.", true)) {
		OneChange change;
		t.flight = Any(3) ? Flight::NONE : Flight::WINGLESS;
		t.hops = Any(4) ? (int)Hopping::NONE : 1 + Any(Hopping::STYLE_COUNT - 1);
		static const int air[4] = {0, 0, 1, 2};
		SetDial("breathes", air[Any(4)]);
		for (auto& g : GIFTS)
			std::erase_if(t.gifts, [&](auto& x) { return x.key == g.key; });
		Give(GIFTS[Any(9)].key);
	}
	const float moving = Spare(640, 130);
	// (three across, or one: never a gap)
	if (BeginBoxes("air", ImGui::GetContentRegionAvail().x >= 3 * 215 ? 3 : 1, 0)) {
		Box();
		Heading("Flight");
		const bool flies = t.flight != Flight::NONE;
		for (int k = 0; k < 2; k++) {
			if (k)
				Along(ButtonWidth("Can fly"));
			if (Choice(k ? "Can fly" : "Cannot fly", flies == (k == 1)) && flies != (k == 1)) {
				Change();
				t.flight = k ? Flight::WINGLESS : Flight::NONE;
				ChangedText();
			}
		}
		Hint(!flies ? t.hops ? "They hop, climb, and swim." : "They walk, climb, and swim." : t.flight == Flight::WINGLESS ? "They hover, then fly arms ahead. They need \"Creatures can fly\" in the player's world." : "They fly on wings, as set in Advanced. They need \"Creatures can fly\" in the player's world.");
		EndBox();
		Box();
		Heading("Hopping");
		ImGui::SetNextItemWidth(std::min(200.f, ImGui::GetContentRegionAvail().x));
		if (ImGui::BeginCombo("##hopping", Hopping::styleName(t.hops))) {
			for (int k = 0; k < Hopping::STYLE_COUNT; k++)
				if (ImGui::Selectable(Hopping::styleName(k), k == t.hops) && k != t.hops) {
					Change();
					t.hops = k;
					Changed();
					s_viewWalk = true;
				}
			ImGui::EndCombo();
		}
		Hint(t.hops ? fmt::format("{} They need \"Creatures can hop\" in the player's world.", HopWords(t.hops)).c_str() : "They walk.");
		EndBox();
		Box();
		Heading("Breathing");
		const int air = std::clamp(DialNow("breathes"), 0, 2);
		static const char* const names[3] = {"Air only", "Air and water", "Water only"};
		for (int k = 0; k < 3; k++) {
			if (k)
				Along(ButtonWidth(names[k]));
			if (Choice(names[k], air == k) && air != k)
				SetDial("breathes", k);
		}
		static const char* const about[3] = {"They drown if they stay under.", "They never drown, and must go back to the water before they dry out.", "They suffocate out of the water: hatch them there."};
		Hint(about[air]);
		EndBox();
		EndBoxes();
	}
	int have = 0, others = 0;
	for (auto& g : t.gifts) {
		const bool here = std::any_of(std::begin(GIFTS), std::end(GIFTS), [&](auto& c) { return g.key == c.key; });
		(here ? have : others)++;
	}
	Section("A gift, or two");
	const std::string count = (have ? fmt::format("({} of 2 chosen", have) : std::string("(none chosen")) + (others ? fmt::format(", and {} more from Advanced)", others) : ")");
	Along(ImGui::CalcTextSize(count.c_str()).x);
	Hint(count.c_str());
	std::vector<Card> cards(9);
	for (int i = 0; i < 9; i++)
		cards[i].title = GIFTS[i].name, cards[i].text = GIFTS[i].text, cards[i].cost = GIFTS[i].cost, cards[i].on = HasGift(GIFTS[i].key);
	if (const int k = Cards("gifts", cards, 3, 210, 26); k >= 0) {
		if (!HasGift(GIFTS[k].key) && have >= 2)
			s_message = "Two gifts at most here. Advanced has no limit.";
		else {
			Change();
			if (HasGift(GIFTS[k].key))
				std::erase_if(t.gifts, [&](auto& x) { return x.key == GIFTS[k].key; });
			else
				Give(GIFTS[k].key);
			ChangedText();
		}
	}
	if (moving > 0) {
		Section("How they get about");
		HowTheyMove(ImVec2(ImGui::GetContentRegionAvail().x, moving - 6 - ImGui::GetTextLineHeight() - ImGui::GetStyle().ItemSpacing.y * 3), s_viewAdult ? 4 : 0, s_previewFemale);
	}
}

void EggPage() {
	TickVoice();
	const auto offers = EggOffers();
	if (Intro("Their egg and their voice", "The last touches. An ordinary egg and voice will do very well.", true)) {
		OneChange change;
		ChooseEgg(Any((int)offers.size()));
		SetPitch(Any(3));
		static const char* const tongues[3] = {"", "dialect", "own"};
		SetTongue(tongues[Any(3)]);
	}
	const float heard = Spare(560, 120); // (for pictures of who is heard)
	Heading("Their egg");
	const int now = EggNow();
	std::vector<Card> cards;
	for (size_t i = 0; i < offers.size(); i++) {
		Card c;
		c.title = offers[i].name, c.on = now == (int)i, c.centred = true, c.room = 70;
		c.picture = [&offers, i](ImDrawList* dl, ImVec2 a, ImVec2 b) {
			if (!offers[i].pic)
				return;
			ImVec2 corner;
			FitPic(dl, TexOf(fmt::format("wizard-egg/{}", i), *offers[i].pic, offers[i].gen), a, b, 3, corner);
		};
		cards.push_back(std::move(c));
	}
	{
		Around ring("Their egg");
		if (const int k = Cards("eggs", cards, 9, 78, 110); k >= 0)
			ChooseEgg(k);
	}
	Hint(now == 0 ? "Each egg is one of the game's eleven, by chance." : now > 0 ? "All of their eggs look like this one." : "Their egg was designed in Advanced. Choosing one here takes its place.");
	Section("Their voice");
	if (const int k = Pick("Pitch", {"Deep", "Ordinary", "High"}, PitchNow(), PitchNow() < 0 ? "Set in Advanced." : ""); k >= 0)
		SetPitch(k);
	static const char* const own[3] = {"Nornish", "Grendel", "Ettin"};
	const std::string& tongue = s_proj.traits.voice.tongue;
	const int t = tongue.empty() ? 0 : tongue == "dialect" ? 1 : tongue == "own" ? 2 : -1;
	if (const int k = Pick("Tongue", {own[std::clamp(s_proj.species, 0, 2)], "A dialect of their own", "A new tongue"}, t); k >= 0)
		SetTongue(k == 0 ? "" : k == 1 ? "dialect" : "own");
	static const char* const about[4] = {"Another kind's, as set in Advanced.", "What they speak before they learn words.", "The same words, said differently.", "Sounds of their own, made up for you."};
	ImGui::Dummy(ImVec2(0, 0));
	ImGui::SameLine(LABELS);
	Hint(about[t + 1]);
	// (a row of its own: these play the voice, they choose nothing)
	if (heard > 0) {
		std::vector<Card> two(2);
		for (int i = 0; i < 2; i++) {
			two[i].title = i ? "Hear an Adult" : "Hear a Baby", two[i].centred = true, two[i].room = heard - 40;
			two[i].picture = [i](ImDrawList* dl, ImVec2 a, ImVec2 b) { DrawWalker(dl, a, b, b.y - 2, false, i ? 4 : 0, s_previewFemale, 0, false, SameSize(b - a, {0, 4}, 3), true); };
		}
		Section("Listen to them");
		if (const int k = Cards("listen", two, 2, 150); k >= 0)
			SayAloud("hello, I am hungry", k ? 4 : 0, s_previewFemale);
		Hint("The same sentence at two ages, in the pitch and tongue chosen above.");
		return;
	}
	ImGui::Dummy(ImVec2(0, 6));
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Listen");
	ImGui::SameLine(LABELS);
	ImGui::BeginGroup();
	if (ImGui::Button("Hear a Baby"))
		SayAloud("hello, I am hungry", 0, s_previewFemale);
	PointTo("Hear a Baby");
	Along(ButtonWidth("Hear an Adult"));
	if (ImGui::Button("Hear an Adult"))
		SayAloud("hello, I am hungry", 4, s_previewFemale);
	ImGui::EndGroup();
	ImGui::Dummy(ImVec2(0, 0));
	ImGui::SameLine(LABELS);
	Hint("The same sentence at two ages, in the pitch and tongue chosen above.");
}

std::string ListOf(const std::vector<std::string>& v) {
	std::string s;
	for (auto& one : v)
		if (!one.empty())
			s += (s.empty() ? "" : ", ") + one;
	return s;
}

void FinishPage() {
	const auto missing = MissingParts();
	const bool ready = missing.empty();
	Intro(ready ? "They are ready" : "Nearly there", ready ? "Try them, keep them, or share them, in any order." : WayNow() == DRAWN && !DrawnParts() ? "Their drawings are still to come. Everything else is done." : MissingText(missing), false);
	const std::string why = ready ? "" : MissingText(missing);
	const bool installed = s_proj.slot >= 0 && FindBreed(s_proj.species, s_proj.slot);
	auto button = [&](const char* label, bool main = true) {
		ImGui::BeginDisabled(!ready);
		const bool clicked = Choice(label, main && ready);
		ImGui::EndDisabled();
		PointTo(label);
		if (!ready && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("%s", why.c_str());
		return clicked;
	};
	bool test = false;
	const float growing = Spare(740, 130);
	if (BeginBoxes("ways", 3, 230)) {
		Box();
		Heading("Try them");
		Hint("One of them goes in your hand, to put down anywhere. They are gone when the game closes.");
		ImGui::PushStyleColor(ImGuiCol_Button, ready ? ImVec4(0.26f, 0.43f, 0.67f, 1) : ImVec4(0.18f, 0.26f, 0.39f, 1));
		test = TestButton(why);
		ImGui::PopStyleColor();
		EndBox();
		Box();
		Heading("Keep them");
		Hint(installed ? "They are in your game for good, and in the Hatchery with the other breeds." : "Adds the breed to your game for good. The Hatchery then has their eggs.");
		if (installed) {
			if (button("Lay an Egg"))
				LayEgg(s_message);
			Along(ButtonWidth("Install Again"));
			if (button("Install Again", false))
				Install(s_message);
			if (ready && ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("After you change them here, this puts the changes in your game.");
		} else if (button("Install in Game")) {
			if (Install(s_message)) {
				s_message = fmt::format("{} are in your game. The Hatchery has their eggs.", BreedName());
				Achievements::note("step_by_step");
				if (WayNow() == DRAWN)
					Achievements::note("own_hand");
				if (WayNow() == DRAWN && DrawnParts(8) && DrawnParts(9))
					Achievements::note("all_round");
				std::set<int> from;
				for (int i = 0; i < 14; i++)
					for (bool f : {false, true})
						if (const int slot = PartOf(i, f).from; slot >= 0)
							from.insert(slot);
				if (from.size() >= 3)
					Achievements::note("mix_and_match");
			}
		}
		EndBox();
		Box();
		Heading("Share them");
		Hint(WayNow() == MIXED ? "One file for other players. It holds your choices, not the game's pictures: their own game supplies those." : "One file for other players, with your drawings in it.");
		if (button("Export Zip..."))
			AskWhereToExport();
		EndBox();
		EndBoxes();
	}
	ImGui::Dummy(ImVec2(0, 8));
	const float room = ImGui::GetContentRegionAvail().x;
	const bool wide = room > 620;
	const float left = wide ? std::floor(room * 0.55f) : room;
	int change = 0;
	ImGui::BeginGroup();
	Heading(BreedName().c_str());
	if (ImGui::BeginTable("summary", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit, ImVec2(left - (wide ? 14 : 0), 0))) {
		ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthFixed, 104);
		ImGui::TableSetupColumn("how", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("change", ImGuiTableColumnFlags_WidthFixed, ButtonWidth("Change"));
		auto row = [&](const char* what, const std::string& how, int page, bool bad = false) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("%s", what);
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::PushTextWrapPos(0);
			ImGui::TextColored(bad ? ImVec4(ImColor(RED)) : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", how.c_str());
			ImGui::PopTextWrapPos();
			ImGui::TableNextColumn();
			ImGui::PushID(page);
			if (ImGui::Button("Change"))
				change = page;
			ImGui::PopID();
		};
		// look
		std::vector<std::string> look;
		for (int i = 0; i < 28; i++) {
			const Part p = PartOf(i % 14, i >= 14);
			const std::string one = p.from >= 0 ? TakenName(s_proj.species, p.from) : p.from == NOT_TAKEN && p.drawn() ? "your own drawings" : "";
			if (!one.empty() && std::find(look.begin(), look.end(), one) == look.end())
				look.push_back(one);
		}
		row("Look", look.empty() ? "Your drawings are not in yet" : Capital(ListOf(look)), 2, look.empty());
		std::vector<std::string> colours;
		auto add = [&](const std::string& name) {
			if (std::find(colours.begin(), colours.end(), name) == colours.end())
				colours.push_back(name);
		};
		for (bool f : {false, true})
			for (int i = 0; i < PAINTED_PARTS; i++)
				if (const Paint* p = PaintFor(i, f)) {
					const auto named = std::find_if(std::begin(SWATCHES), std::end(SWATCHES), [&](auto& w) { return w.rgb == p->rgb; });
					add(p->mouth ? "the colour of their mouth" : named != std::end(SWATCHES) ? named->name : "colours of your own");
				}
		for (bool f : {false, true})
			for (int i = 0; i < PAINTED_PARTS; i++)
				if (const Pattern* p = PatternFor(i, f))
					add(Lowered(PATTERNS[p->kind]));
		row("Colour", colours.empty() ? "As they are" : Capital(ListOf(colours)), 3);
		const int nature = NatureNow(), size = Third(DialNow("size")), life = Third(DialNow("lifespan")), eggs = Third(DialNow("fertility"));
		row("Nature", ListOf({nature < 0 || NatureByHand(s_proj) ? "Set in Advanced" : Natures()[nature].name, size == 0 ? "small" : size == 2 ? "large" : "", life == 0 ? "short lives" : life == 2 ? "long lives" : "", eggs == 0 ? "few eggs" : eggs == 2 ? "many eggs" : "", HabitsNow() < 0 ? "habits of their own" : HabitsNow() != HabitsOfKind() ? std::array<const char*, 5>{"no grendel's or ettin's habits", "a bulbous grendel's habits", "a Boney grendel's habits", "a Grouchy grendel's habits", "an ettin's habits"}[HabitsNow()] : "", s_proj.traits.stock > 4 ? "from a small herd" : s_proj.traits.stock ? "from one family" : ""}), 4);
		static const char* const air[3] = {"air only", "air and water", "water only"};
		std::vector<std::string> can = {s_proj.traits.flight ? "can fly" : "", s_proj.traits.hops ? Lowered(Hopping::styleName(s_proj.traits.hops)) : "", air[std::clamp(DialNow("breathes"), 0, 2)]};
		size_t known = 0;
		for (auto& g : GIFTS)
			if (HasGift(g.key)) {
				std::string name = g.name;
				name[0] = (char)std::tolower((unsigned char)name[0]);
				can.push_back(name), known++;
			}
		if (s_proj.traits.gifts.size() > known)
			can.push_back(fmt::format("and {} more from Advanced", s_proj.traits.gifts.size() - known));
		row("Abilities", Capital(ListOf(can)), 5);
		const int egg = EggNow(), pitch = PitchNow();
		const std::string& tongue = s_proj.traits.voice.tongue;
		row("Egg and voice", ListOf({egg == 0 ? "Any egg" : egg < 0 ? "An egg of your design" : EggOffers()[egg].name, pitch == 0 ? "a deep voice" : pitch == 1 ? "an ordinary voice" : pitch == 2 ? "a high voice" : "a voice set in Advanced", tongue == "dialect" ? "a dialect of their own" : tongue == "own" ? "a new tongue" : ""}), 6);
		ImGui::EndTable();
	}
	ImGui::EndGroup();
	if (wide)
		ImGui::SameLine(0, 14);
	ImGui::BeginGroup();
	Heading("For anyone you share them with");
	Field("##author", s_proj.traits.author, 60, ImVec2(0, 0), "Your name (if you like)");
	PointTo("Your name", !s_proj.traits.author.empty());
	const ImVec2 at = ImGui::GetCursorScreenPos();
	Field("##about", s_proj.traits.about, 2000, ImVec2(-1, ImGui::GetTextLineHeight() * 6 + 8));
	if (s_proj.traits.about.empty() && !ImGui::IsItemActive())
		PaintText(ImGui::GetWindowDrawList(), at + ImGui::GetStyle().FramePadding, DIM, "Anything they should know about the breed", ImGui::GetItemRectSize().x - 12);
	ImGui::EndGroup();
	if (growing > 0) {
		Section("As they grow");
		const ImVec2 size(room, growing - 6 - ImGui::GetTextLineHeight() - ImGui::GetStyle().ItemSpacing.y * 3);
		ImGui::Dummy(size);
		const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(a, b, PANEL);
		dl->AddRect(a, b, PANEL_EDGE);
		const float w = room / 7, words = ImGui::GetTextLineHeight() + 12;
		// (the one sex, or, in a tall window, both)
		const int rows = size.y >= 440 ? 2 : 1;
		const float row = std::floor(size.y / rows);
		// (all at one size, so that they are seen to grow; a walk needs more
		// room across than they do standing)
		const float over = w * 0.2f, z = SameSize(ImVec2(w + 2 * over, row - words - 4), {0, 1, 2, 3, 4, 5, 6}, 3);
		for (int i = 0; i < 7 * rows; i++) {
			const int age = i % 7;
			const float ground = a.y + row * (i / 7 + 1) - words;
			const ImVec2 p(a.x + w * age, a.y + row * (i / 7) + 4), q(a.x + w * (age + 1), ground + 2);
			DrawWalker(dl, p - ImVec2(over, 0), q + ImVec2(over, 0), ground, false, age, rows == 2 ? i >= 7 : s_previewFemale, 0, false, z, true, -1, nullptr, ViewFacing());
			dl->AddText(ImVec2(std::floor((p.x + q.x - ImGui::CalcTextSize(AGES[age]).x) / 2), ground + 5), DIM, AGES[age]);
		}
	}
	if (change)
		Go(change);
	if (test) {
		s_testGenome = 0, s_testAge = s_viewAdult ? 4 : 0;
		if (TestInGame(s_message)) {
			Achievements::note("step_by_step");
			CloseWindow(); // out of the way of the world (the toolbar opens it again, as it was)
		}
	}
}

// ---- beside the pages ----

std::string InWords() {
	static const std::map<std::string, const char*> NATURES = {{"Gentle carer", "gentle, patient, and fond of company"}, {"Explorer", "bold, curious, and always on the move"}, {"Scholar", "steady, quiet, and quick to learn"}, {"Warrior", "bold, hot-tempered, and hard to hurt"}, {"Loner", "happiest on their own"}};
	const int now = NatureNow();
	std::string nature = "as ordinary as any " + Kinds();
	if (now < 0 || NatureByHand(s_proj))
		nature = "as you set them in Advanced";
	else if (auto it = NATURES.find(Natures()[now].name); it != NATURES.end())
		nature = it->second;
	std::string name = s_page == 1 && !FolderName(s_name).empty() ? s_name : BreedName();
	std::string s = fmt::format("{} are {}.", name, nature);
	std::vector<std::string> bodies;
	if (const int size = DialNow("size"))
		bodies.push_back(size < 0 ? "small" : "large");
	if (const int life = DialNow("lifespan"))
		bodies.push_back(life < 0 ? "short-lived" : "long-lived");
	if (!bodies.empty())
		s += " They are " + bodies[0] + (bodies.size() > 1 ? " and " + bodies[1] : "") + ".";
	static const char* const air[3] = {"air", "air and water", "water"};
	s += fmt::format(" They {}, climb, {}, and breathe {}.", s_proj.traits.hops ? "hop" : "walk", s_proj.traits.flight ? "swim, and fly" : "and swim", air[std::clamp(DialNow("breathes"), 0, 2)]);
	std::vector<std::string> gifts;
	for (auto& g : GIFTS)
		if (HasGift(g.key)) {
			gifts.push_back(g.name);
			gifts.back()[0] = (char)std::tolower((unsigned char)gifts.back()[0]);
		}
	if (!gifts.empty()) {
		s += gifts.size() > 1 ? " Their gifts: " : " Their gift: ";
		for (size_t i = 0; i < gifts.size(); i++)
			s += (!i ? "" : gifts.size() == 2 ? " and " : i + 1 == gifts.size() ? ", and " : ", ") + gifts[i];
		s += ".";
	}
	return s;
}

// the part worked on outlined on them, and another chosen by a press on it
void PressParts(ImDrawList* dl, ImVec2 a, ImVec2 b, const WalkerMap& map, bool over) {
	if (!map.w)
		return;
	dl->PushClipRect(a, b, true);
	auto outline = [&](int area, ImU32 colour) {
		const auto parts = PartsIn(area);
		std::array<bool, PAINTED_PARTS + 1> in{};
		for (int p : parts)
			in[p + 1] = true;
		auto has = [&](int x, int y) { return x >= 0 && y >= 0 && x < map.w && y < map.h && in[std::min<int>(map.parts[(size_t)y * map.w + x], PAINTED_PARTS)]; };
		const float thick = std::max(1.f, std::floor(map.z / 2));
		for (int y = 0; y < map.h; y++)
			for (int x = 0; x < map.w; x++) {
				if (!has(x, y))
					continue;
				const ImVec2 p = map.at + ImVec2(x * map.z, y * map.z), q = p + ImVec2(map.z, map.z);
				if (!has(x - 1, y))
					dl->AddRectFilled(ImVec2(p.x - thick, p.y), ImVec2(p.x, q.y), colour);
				if (!has(x + 1, y))
					dl->AddRectFilled(ImVec2(q.x, p.y), ImVec2(q.x + thick, q.y), colour);
				if (!has(x, y - 1))
					dl->AddRectFilled(ImVec2(p.x, p.y - thick), ImVec2(q.x, p.y), colour);
				if (!has(x, y + 1))
					dl->AddRectFilled(ImVec2(p.x, q.y), ImVec2(q.x, q.y + thick), colour);
			}
	};
	if (s_area)
		outline(s_area, GOLD);
	const ImVec2 mouse = ImGui::GetIO().MousePos;
	if (const int x = (int)std::floor((mouse.x - map.at.x) / map.z), y = (int)std::floor((mouse.y - map.at.y) / map.z); over && x >= 0 && y >= 0 && x < map.w && y < map.h && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y)
		if (const int part = map.parts[(size_t)y * map.w + x]; part)
			for (int i = 1; i <= (int)Areas().size(); i++)
				if (const auto& parts = Areas()[i - 1].parts; std::find(parts.begin(), parts.end(), part - 1) != parts.end()) {
					if (i != s_area)
						outline(i, IM_COL32(255, 255, 255, 130));
					ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
					ImGuiUtils::SetTooltip("%s", Areas()[i - 1].name);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
						s_area = i;
				}
	dl->PopClipRect();
}

void SoFar() {
	Heading("So far");
	const ImVec2 room = ImGui::GetContentRegionAvail();
	const std::string words = InWords();
	const bool grey = WayNow() == DRAWN && !MissingParts().empty();
	// (the buttons in up to three rows: the age, what they do, and the way they face)
	const float apart = ImGui::GetStyle().ItemSpacing.x;
	int rows = 1;
	float across = ButtonWidth("Baby") + ButtonWidth("Adult") + apart;
	for (const float w : {ButtonWidth("Walk") + ButtonWidth("Stand") + ButtonWidth("Turn") + 2 * apart, FacingArrowsWidth()})
		if (across += 18 + w; across > room.x)
			rows++, across = w;
	const float below = ImGui::GetFrameHeightWithSpacing() * rows + TextHeight(words, room.x) + ImGui::GetStyle().ItemSpacing.y * 3 + (grey ? ImGui::GetTextLineHeightWithSpacing() * 2 : 0);
	const ImVec2 size(room.x, std::max(room.y - below, 150.f));
	ImGui::Dummy(size);
	const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const int hops = s_proj.traits.hops;
	const bool hurry = std::fmod(ImGui::GetTime(), 10.0) >= 5; // (those who do both, by turns)
	const bool pressed = s_page == 3 && ImGui::IsItemHovered(); // (at Colour, a part of them can be)
	auto show = [&](ImVec2 a, ImVec2 b, bool female) {
		const float ground = std::floor(b.y - (b.y - a.y) * 0.13f);
		dl->AddRectFilledMultiColor(a, ImVec2(b.x, ground), IM_COL32(38, 51, 45, 255), IM_COL32(38, 51, 45, 255), IM_COL32(50, 64, 54, 255), IM_COL32(50, 64, 54, 255));
		dl->AddRectFilled(ImVec2(a.x, ground), b, IM_COL32(84, 69, 47, 255));
		// (developer aid: OPENC2E_TEST_BREED_FACING=2 stands them toward you, -1 turns them)
		static const char* const aid = devenv("OPENC2E_TEST_BREED_FACING");
		if (aid)
			s_viewWalk = false, s_viewTurn = atoi(aid) < 0, s_facing = std::max(atoi(aid), 1);
		WalkerMap map;
		if (!(hops && s_viewWalk && DrawHopper(dl, a, b, ground, Hopping::kindFor(hops, hurry), s_viewAdult ? 4 : 0, female, s_viewAdult ? 2.5f : 3)))
			DrawWalker(dl, a, b, ground, s_viewWalk, s_viewAdult ? 4 : 0, female, 0, std::fmod(ImGui::GetTime(), 4.7) < 0.18, s_viewAdult ? 2.5f : 3, true, -1, nullptr, ViewFacing(), &map);
		if (s_page == 3)
			PressParts(dl, a, b, map, pressed);
	};
	if (size.y < 700)
		show(a, b, s_previewFemale);
	else { // (a tall window: both)
		const float half = std::floor(a.y + size.y / 2);
		show(a, ImVec2(b.x, half - 2), false);
		show(ImVec2(a.x, half + 2), b, true);
	}
	if (Choice("Baby", !s_viewAdult))
		s_viewAdult = false;
	Along(ButtonWidth("Adult"));
	if (Choice("Adult", s_viewAdult))
		s_viewAdult = true;
	Along(ButtonWidth("Walk") + ButtonWidth("Stand") + ButtonWidth("Turn") + 2 * ImGui::GetStyle().ItemSpacing.x, 18);
	if (Choice(hops ? "Hop###walk" : "Walk###walk", s_viewWalk))
		s_viewWalk = true;
	Along(ButtonWidth("Stand"));
	if (Choice("Stand", !s_viewWalk && !s_viewTurn))
		s_viewWalk = s_viewTurn = false;
	Along(ButtonWidth("Turn"));
	if (Choice("Turn", !s_viewWalk && s_viewTurn))
		s_viewWalk = false, s_viewTurn = true;
	PointTo("Turn", !s_viewWalk && s_viewTurn);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Round on the spot: right, toward you, left, and away.");
	Along(FacingArrowsWidth(), 18);
	if (int facing = s_viewWalk || s_viewTurn ? 0 : s_facing; FacingArrows(facing))
		s_viewWalk = s_viewTurn = false, s_facing = facing;
	ImGui::TextUnformatted(words.c_str());
	if (grey)
		Hint("Grey until your drawings are in.");
}

void Rail() {
	const float w = ImGui::GetContentRegionAvail().x, last = ButtonWidth("Advanced...") + 12, home = ButtonWidth("Main Screen") + 30, gap = 3;
	const float each = std::floor((w - home - last - gap * 8 - 5) / 7), h = ImGui::GetFrameHeight() + 10;
	// (all as wide as one another, or, where the longest name would not fit, as
	// wide as their names want; only numbers where even that is too much)
	float names = 0;
	for (auto* s : STEPS)
		names += ImGui::CalcTextSize(s).x + 36;
	const bool even = each >= ImGui::CalcTextSize("Egg and voice").x + 36, named = even || each * 7 >= names;
	auto width = [&](int i) { return even || !named ? each : std::floor(ImGui::CalcTextSize(STEPS[i]).x + 36 + (each * 7 - names) / 7); };
	int go = 0;
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, 4));
	if (MainScreenButton(home, h)) {
		ImGui::PopStyleVar();
		return;
	}
	for (int i = 0; i < 7; i++) {
		ImGui::SameLine(0, i ? gap : gap + 5);
		ImGui::PushID(i);
		const bool on = s_page == i + 1, done = s_page > i + 1;
		const bool blocked = s_page == 1 && i > 0 && !NameTrouble().empty();
		if (ImGui::InvisibleButton("step", ImVec2(width(i), h)) && !on && !blocked)
			go = i + 1;
		PointTo(STEPS[i], on);
		if (i == 0 && !on && WayNow() != DRAWN) // (the lesson on drawing begins there)
			PointTo("a breed to draw");
		const bool over = ImGui::IsItemHovered() && !blocked;
		if (over && !named)
			ImGuiUtils::SetTooltip("%s", STEPS[i]);
		const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(a, b, on ? IM_COL32(58, 104, 168, 255) : over ? IM_COL32(44, 74, 120, 255) : IM_COL32(27, 38, 56, 255));
		if (on)
			dl->AddRectFilled(ImVec2(a.x, b.y - 2), b, GOLD);
		const ImVec2 c(named ? a.x + 17 : (a.x + b.x) / 2, (a.y + b.y) / 2 - 1);
		dl->AddCircleFilled(c, 9.5f, done ? IM_COL32(47, 107, 58, 255) : IM_COL32(15, 16, 19, 255));
		const std::string number = fmt::format("{}", i + 1);
		const ImVec2 n = ImGui::CalcTextSize(number.c_str());
		dl->AddText(ImVec2(std::floor(c.x - n.x / 2 + 0.5f), std::floor(c.y - n.y / 2)), done ? IM_COL32(223, 245, 226, 255) : on ? GOLD : DIM, number.c_str());
		if (named)
			dl->AddText(ImVec2(a.x + 33, std::floor(c.y - n.y / 2)), on || over ? WHITE : IM_COL32(159, 166, 178, 255), STEPS[i]);
		ImGui::PopID();
	}
	ImGui::SameLine();
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(27, 38, 56, 255));
	const bool advanced = ImGui::Button("Advanced...", ImVec2(std::max(last, ImGui::GetContentRegionAvail().x), h)); // (to the edge, as all below it)
	ImGui::PopStyleColor();
	PointTo("Advanced...");
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("This same breed with every picture, slider, gene, and rule. A button there brings you back.");
	ImGui::PopStyleVar();
	if (go)
		Go(go);
	if (advanced && NameTrouble().empty()) {
		s_goPage = s_page == 5 ? "Body and gifts" : "";
		OpenAdvanced(TABS[s_page - 1]);
	}
}

// what is at the foot: what a click has just done, or where they are
std::string FootText(ImU32& colour) {
	if (s_message != s_saying)
		s_saying = s_message, s_said = ImGui::GetTime();
	if (s_page == 1)
		if (const std::string trouble = NameTrouble(); !trouble.empty()) {
			colour = RED;
			return trouble;
		}
	if (!s_message.empty() && ImGui::GetTime() - s_said < 12) {
		colour = GOLD;
		return s_message;
	}
	colour = DIM;
	return fmt::format("Step {} of 7. Saved as you go.", s_page);
}

} // namespace

Way WayNow() {
	bool drawn = false;
	for (int i = 0; i < 28; i++) {
		const Part p = PartOf(i % 14, i >= 14);
		if (p.from >= 0)
			return MIXED;
		drawn |= p.drawn();
	}
	return drawn ? DRAWN : s_proj.way;
}

int PageNow() {
	return s_page;
}
bool TurnTo(int page) {
	if (s_page == 1 && page > 1 && !NameTrouble().empty())
		return false;
	if (page != s_page)
		Go(page);
	return true;
}

bool WizardShown() {
	return s_page >= 0;
}

std::string WizardTitle() {
	return s_page > 0 && s_haveProject ? fmt::format("Breed Builder   -   {}, step by step", BreedName()) : "Breed Builder";
}

void OpenWizard(int page, bool fresh) {
	if (page <= 0)
		return Leave();
	if (fresh || !s_haveProject)
		Begin();
	if (!s_haveProject)
		return Go(0);
	// (made in Advanced, with no pictures yet: something to begin with)
	if (NothingThere(s_proj) && s_proj.way == MIXED && !GameBreeds(s_proj.species).empty()) {
		for (auto& p : PIECES)
			TakePiece(p, FirstBreed(s_proj.species));
		Changed();
	}
	s_whole = s_spriteSheet = false;
	Go(std::clamp(page, 1, 7));
}

// (owner, 2026-12-26: "a clear button somewhere regardless of tab that brings
// the player back to the main screen")
bool MainScreenButton(float width, float height) {
	const float w = width > 0 ? width : ButtonWidth("Main Screen") + 20, h = height > 0 ? height : ImGui::GetFrameHeight();
	const bool clicked = ImGui::Button("##mainscreen", ImVec2(w, h));
	const ImVec2 a = ImGui::GetItemRectMin(), t = ImGui::CalcTextSize("Main Screen");
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Back to all your breeds.%s", s_haveProject ? " This one is saved." : "");
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float left = std::floor(a.x + (w - t.x - 20) / 2), y = std::floor(a.y + h / 2);
	// (a little house)
	dl->AddTriangleFilled(ImVec2(left + 7, y - 7), ImVec2(left + 15, y + 0.5f), ImVec2(left - 1, y + 0.5f), GOLD);
	dl->AddRectFilled(ImVec2(left + 2, y), ImVec2(left + 6, y + 6), GOLD);
	dl->AddRectFilled(ImVec2(left + 8, y), ImVec2(left + 12, y + 6), GOLD);
	dl->AddRectFilled(ImVec2(left + 2, y), ImVec2(left + 12, y + 2), GOLD);
	dl->AddText(ImVec2(left + 20, std::floor(y - t.y / 2)), WHITE, "Main Screen");
	if (clicked)
		Leave();
	return clicked;
}

void OpenAdvanced(const std::string& tab) {
	s_page = -1;
	s_message.clear();
	s_goTab = tab;
	s_projectMenu = !s_haveProject;
}

void Wizard() {
	if (s_page > 0 && !s_haveProject)
		Go(0);
	if (s_page == 0) {
		BeginPanel("opening", ImVec2(0, 0), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		if (!s_message.empty())
			ImGui::PushTextWrapPos(0), ImGui::TextColored(ImColor(GOLD), "%s", s_message.c_str()), ImGui::PopTextWrapPos();
		Opening();
		ImGui::EndChild();
		return;
	}
	TakeSheets();
	Rail();
	if (s_page < 1)
		return;
	SexToggle(s_page == 2 ? LOOKS : s_page == 3 ? COLOURS : ALIKE);
	const ImGuiStyle& style = ImGui::GetStyle();
	const ImVec2 all = ImGui::GetContentRegionAvail();
	const float lesson = TutorialHeight(all); // (between the page and what is at the foot)
	const ImVec2 room(all.x, all.y - (lesson > 0 ? lesson + style.ItemSpacing.y : 0));
	ImU32 colour;
	const std::string foot = FootText(colour);
	const float button = std::max(ButtonWidth("Next: Egg and voice"), ButtonWidth("Done: Main Screen")) + 16, high = ImGui::GetFrameHeight() + 8;
	const float middle = std::max(120.f, room.x - button * 2 - 24), said = TextHeight(foot, middle);
	const float footer = std::max(high, said) + style.ItemSpacing.y * 2 + 2;
	const float side = room.x >= 820 ? 330 : room.x >= 600 ? 240 : 0;
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
	const int page = s_page;
	BeginPanel("page", ImVec2(side ? room.x - side - 10 : 0, room.y - footer));
	if (s_toTop)
		ImGui::SetScrollY(0), s_toTop = false;
	const float begun = ImGui::GetCursorPosY();
	s_spent = 0, s_spare = s_needs[page] > 0 ? std::max(0.f, room.y - footer - s_needs[page]) : 0;
	switch (page) {
		case 1: StartPage(); break;
		case 2: WayNow() == DRAWN ? DrawPage() : MixPage(); break;
		case 3: ColourPage(); break;
		case 4: NaturePage(); break;
		case 5: AbilitiesPage(); break;
		case 6: EggPage(); break;
		default: FinishPage();
	}
	s_needs[page] = ImGui::GetCursorPosY() - begun - style.ItemSpacing.y - s_spent + 2;
	ImGui::EndChild();
	if (side) {
		ImGui::SameLine(0, 10);
		BeginPanel("sofar", ImVec2(0, room.y - footer), ImGuiChildFlags_Borders);
		SoFar();
		ImGui::EndChild();
	}
	ImGui::PopStyleColor();
	TutorialStrip(all);
	ImGui::Separator();
	const bool named = page != 1 || NameTrouble().empty();
	const float left = ImGui::GetCursorPosX(), top = ImGui::GetCursorPosY();
	int go = -1;
	if (page > 1 && Choice("Back", true)) // (from the first, the button at the top)
		go = page - 1;
	ImGui::SetCursorPos(ImVec2(left + button + 12, top + style.FramePadding.y));
	const ImVec2 size = ImGui::CalcTextSize(foot.c_str(), nullptr, false, middle);
	PaintText(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos() + ImVec2(std::floor((middle - size.x) / 2), 0), colour, foot.c_str(), middle);
	const std::string next = page < 7 ? fmt::format("Next: {}", STEPS[page]) : "Done: Main Screen";
	ImGui::SetCursorPos(ImVec2(left + room.x - ButtonWidth(next.c_str()), top));
	ImGui::BeginDisabled(!named);
	if (Choice(next.c_str(), named))
		go = page < 7 ? page + 1 : 0;
	ImGui::EndDisabled();
	if (go == 0) {
		if (page == 7 && MissingParts().empty())
			Achievements::note("step_by_step");
		Leave();
	} else if (go > 0)
		Go(go);
}

} // namespace Openc2eImgui::Builder
