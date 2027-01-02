// The Breed Builder's Colour tab: colour in three places.
//   Paint         in the pictures themselves (every one of the breed has it)
//   Tint          in the pigment genes, so it is inherited and crossed; a
//                 sex can have its own, as imported genomes' do
//   Age           whether the game's own changes to babies' and ancients'
//                 colours are made (BreedTraits.h)
//   Colour morphs how often the breed's founders carry the ten colour genes
//                 (Heredity.h), and the genes that set their tone and print

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "ImGuiUtils.h"
#include "creatures/CoatEffects.h"
#include "creatures/Heredity.h"
#include "creatures/Nature.h"
#include "creatures/Pigment.h"
#include "creatures/SkeletalCreature.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/genomeFile.h"
#include "UiLanguage.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <random>

namespace Openc2eImgui::Builder {

namespace {

bool s_eachPart = false;

// ---- the pictures of the breed in its colours ----

// one of them as the game would draw them: their tint, then these copies of
// the colour genes
Pic Coloured(int age, bool female, const std::map<std::string, int>& copies, const std::string& seed) {
	std::vector<Placed> parts = PlaceParts(age, female, WalkPoses(age, female)[0]);
	std::vector<Pic> made(parts.size());
	const Pigment::Tint tint = ProjectGenomeRead() ? Pigment::tintOf(*ProjectGenomeRead(), female) : Pigment::Tint();
	for (size_t i = 0; i < parts.size(); i++) {
		if (!parts[i].pic || parts[i].pic->empty())
			continue;
		::Image im = ToImage(*parts[i].pic);
		if (!tint.none())
			im = ImageUtils::Pigment(im, tint.r, tint.g, tint.b, tint.turn, tint.swap);
		const char letter = PARTS[parts[i].part].letter;
		const auto look = Heredity::Morphs::lookForCopies(copies, seed, letter);
		if (const auto& m = look.mono; m.on)
			im = ImageUtils::Monochrome(im, m.r, m.g, m.b, m.value, m.belly, m.keepSkin, m.keepEyes, 0);
		if (look.snow) {
			double sum = 0, n = 0;
			ImageUtils::AddMidLuminance(im, sum, n);
			std::vector<uint8_t> area; // (its eyes, from the same head with them shut)
			const std::vector<Pic>* all = nullptr;
			const std::vector<std::vector<Pt>>* joints = nullptr;
			if (letter == 'a' && parts[i].frame / 10 % 2 == 0 && ShownPart(parts[i].part, age, female, all, joints) && all && parts[i].frame + 10 < (int)all->size() && !(*all)[parts[i].frame + 10].empty())
				area = ImageUtils::EyeArea(ToImage(*parts[i].pic), ToImage((*all)[parts[i].frame + 10]));
			im = ImageUtils::Snow(im, letter != 'a' ? ImageUtils::NO_EYES : s_proj.species == 1 ? ImageUtils::RED_EYES : ImageUtils::COOL_EYES, n > 0 ? (float)(sum / n) : 128.0f, area.empty() ? nullptr : &area);
		}
		for (auto& st : look.steps)
			im = st.tinge ? ImageUtils::Tinge(im, st.r, st.g, st.bl, st.a) : ImageUtils::Mute(im, st.a, st.b);
		if (look.rosettes > 0)
			im = ImageUtils::Rosettes(im, look.rosettes, look.seed + (uint32_t)letter);
		if (float grey, lift; AgeTint(age, &s_proj.traits, grey, lift))
			im = ImageUtils::Mute(im, grey, lift);
		made[i] = FromImage(im);
		parts[i].pic = &made[i];
	}
	return PaintParts(parts);
}

float FounderShare(const Heredity::Locus& l) {
	auto it = s_proj.traits.founders.find(l.key);
	return it == s_proj.traits.founders.end() ? l.founder : it->second;
}
float ShowsShare(const Heredity::Locus& l, float p) {
	return l.dominance == Heredity::RECESSIVE ? p * p : 1 - (1 - p) * (1 - p);
}
std::string InHundred(float share) {
	const float n = share * 100;
	return n < 0.05f ? "none" : n < 0.95f ? "under 1" : fmt::format("{:.0f}", n);
}

void SetFounder(const char* key, float usual, float v, bool save) {
	if (std::fabs(v - usual) < 0.0005f)
		s_proj.traits.founders.erase(key);
	else
		s_proj.traits.founders[key] = v;
	ChangedText(save);
}

// ---- Paint ----

void PaintRow(const char* name, const std::vector<int>& parts) {
	ImGui::PushID(name);
	const bool female = s_previewFemale, own = female && s_proj.paint[FEMALES].count(parts[0]);
	const Paint* shown = PaintFor(parts[0], female);
	Paint now = shown ? *shown : Paint();
	bool drawn = false;
	for (int p : parts)
		drawn |= Mine(ArmOf(p), female);
	ImGui::BeginDisabled(!drawn);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(name);
	static float column[2] = {124, 92}; // (each part's, each area's)
	float& at = column[!s_eachPart];
	at = UiLanguage::room(at, {name}, 16);
	ImGui::SameLine(at);
	now.rgb = ColourOf(now, female); // (the mouth's, as it is)
	float c[3] = {now.rgb[0] / 255.f, now.rgb[1] / 255.f, now.rgb[2] / 255.f};
	auto put = [&](bool save) {
		now.mouth = false;
		GiveColour(parts, female, now);
		if (save)
			Changed();
		else
			s_gen++, ChangedText(false);
	};
	static bool open = false;
	if (ImGui::ColorEdit3("##c", c, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
		if (!open)
			Change(), open = true;
		for (int k = 0; k < 3; k++)
			now.rgb[k] = (uint8_t)std::lround(c[k] * 255);
		if (!now.percent)
			now.percent = 80;
		put(false);
	}
	if (open && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
		open = false, Changed();
	ImGui::SameLine();
	ImGui::SetNextItemWidth(std::min(118.f, ImGui::GetContentRegionAvail().x - (own ? TextWidth("as males") + 16 : 0)));
	ImGui::SliderInt("##p", &now.percent, 0, 100, now.percent ? "%d%%" : "none");
	if (ImGui::IsItemActivated())
		Change();
	if (ImGui::IsItemEdited())
		put(false);
	if (ImGui::IsItemDeactivatedAfterEdit())
		put(true);
	if (own) {
		ImGui::SameLine();
		if (ImGui::SmallButton("as males")) {
			Change();
			for (int p : parts)
				ClearPaint(p, true);
			Changed();
		}
	}
	ImGui::EndDisabled();
	if (!drawn && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("Draw this part first, or take one of the game's (Sprites tab).");
	ImGui::PopID();
}

struct Colourway {
	const char* name;
	std::array<std::array<uint8_t, 3>, 8> rgb; // by COLOURED
	int percent;
};
const int COLOURED[10] = {0, 1, 2, 2, 3, 4, 4, 5, 6, 7}; // (Areas(): head, body, arms, hands, legs, feet, tail, tail tip)
const std::vector<Colourway>& Colourways() {
	static const std::vector<Colourway> c = {
		{"Emerald", {{{70, 150, 96}, {58, 140, 86}, {58, 140, 86}, {222, 196, 140}, {52, 128, 80}, {222, 196, 140}, {52, 128, 80}, {210, 176, 90}}}, 80},
		{"Sapphire", {{{92, 126, 196}, {78, 112, 186}, {78, 112, 186}, {214, 210, 226}, {66, 98, 170}, {214, 210, 226}, {66, 98, 170}, {196, 206, 236}}}, 80},
		{"Ember", {{{206, 112, 64}, {190, 92, 52}, {190, 92, 52}, {70, 48, 44}, {166, 76, 46}, {70, 48, 44}, {166, 76, 46}, {240, 184, 84}}}, 80},
		{"Snow", {{{222, 224, 230}, {230, 232, 236}, {230, 232, 236}, {170, 176, 190}, {216, 220, 228}, {170, 176, 190}, {216, 220, 228}, {150, 158, 176}}}, 85},
		{"Night", {{{74, 70, 96}, {60, 58, 84}, {60, 58, 84}, {42, 40, 58}, {54, 52, 76}, {42, 40, 58}, {54, 52, 76}, {150, 120, 190}}}, 85},
		{"Fawn", {{{200, 164, 120}, {188, 148, 102}, {188, 148, 102}, {110, 78, 56}, {176, 136, 92}, {110, 78, 56}, {176, 136, 92}, {240, 228, 206}}}, 75},
	};
	return c;
}

// a pattern for one of them at a time
void PatternRows() {
	static int which = 1;
	which = std::clamp(which, 0, (int)Areas().size());
	static const char* const label = "Pattern on";
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::SameLine();
	ImGui::SetNextItemWidth(std::max(90.f, ImGui::GetContentRegionAvail().x - 110));
	if (ImGui::BeginCombo("##on", which ? Areas()[which - 1].name : "Every part", ImGuiComboFlags_HeightLarge)) {
		for (int i = 0; i <= (int)Areas().size(); i++)
			if (ImGui::Selectable(i ? Areas()[i - 1].name : "Every part", i == which))
				which = i;
		ImGui::EndCombo();
	}
	std::vector<int> parts = which ? Areas()[which - 1].parts : std::vector<int>();
	for (int i = 0; !which && i < PAINTED_PARTS; i++)
		parts.push_back(i);
	const bool female = s_previewFemale;
	const Pattern* shown = PatternFor(parts[0], female);
	Pattern now = shown ? *shown : Pattern();
	auto put = [&](bool save) {
		for (int p : parts)
			SetPattern(p, female, now);
		if (save)
			Changed();
		else
			s_gen++, ChangedText(false);
	};
	ImGui::SameLine();
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
	if (ImGui::BeginCombo("##kind", PATTERNS[now.kind])) {
		for (int k = 0; k < 5; k++)
			if (ImGui::Selectable(PATTERNS[k], k == now.kind) && k != now.kind) {
				Change();
				const Pattern usual = UsualPattern(k);
				now.kind == Pattern::NONE || !k ? now = usual : (now.kind = k, now);
				put(true);
			}
		ImGui::EndCombo();
	}
	if (now.kind == Pattern::NONE)
		return;
	float c[3] = {now.rgb[0] / 255.f, now.rgb[1] / 255.f, now.rgb[2] / 255.f};
	static bool open = false;
	if (ImGui::ColorEdit3("##patterncolour", c, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
		if (!open)
			Change(), open = true;
		for (int k = 0; k < 3; k++)
			now.rgb[k] = (uint8_t)std::lround(c[k] * 255);
		put(false);
	}
	if (open && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
		open = false, Changed();
	const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - 2 * ImGui::GetStyle().ItemSpacing.x) / 2;
	auto slide = [&](const char* id, int& v, int least, const char* shownAs) {
		ImGui::SameLine();
		ImGui::SetNextItemWidth(half);
		ImGui::SliderInt(id, &v, least, 100, shownAs);
		if (ImGui::IsItemActivated())
			Change();
		if (ImGui::IsItemEdited())
			put(false);
		if (ImGui::IsItemDeactivatedAfterEdit())
			put(true);
	};
	slide("##opacity", now.percent, 5, "opacity %d%%");
	slide("##size", now.size, 0, "size %d%%");
}

void PaintPanel() {
	Heading("1  Paint: in the pictures");
	Hint("Every one of the breed has this. It colours their pictures and keeps the shading.");
	if (s_eachPart)
		for (int i : LIST) {
			PaintRow(PARTS[i].name, {i});
			if (HandOn(i) >= 0)
				PaintRow(HandOn(i) == NEAR_HAND ? "Hand, near" : "Hand, far", {HandOn(i)});
		}
	else
		for (auto& a : Areas())
			PaintRow(a.name, a.parts);
	if (ImGui::Checkbox("Each of the 14 parts", &s_eachPart) && !s_eachPart)
		s_eachPart = false;
	Along(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + TextWidth("Eyes too"));
	bool eyes = s_proj.paintEyes;
	if (ImGui::Checkbox("Eyes too", &eyes)) {
		Change();
		s_proj.paintEyes = eyes;
		Changed();
	}
	if (ImGui::Button("Colourways v"))
		ImGui::OpenPopup("colourways");
	ImGui::SameLine();
	bool any = false;
	for (int i = 0; i < PAINTED_PARTS; i++)
		any |= PaintFor(i, s_previewFemale) != nullptr;
	ImGui::BeginDisabled(!any);
	if (ImGui::Button("No paint")) {
		Change();
		for (int i = 0; i < PAINTED_PARTS; i++)
			if (s_previewFemale)
				SetPaint(i, true, Paint());
			else
				ClearPaint(i, false);
		Changed();
	}
	ImGui::EndDisabled();
	if (ImGui::BeginPopup("colourways")) {
		for (auto& c : Colourways()) {
			ImDrawList* dl = ImGui::GetWindowDrawList();
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const bool picked = ImGui::Selectable(fmt::format("##{}", c.name).c_str(), false, 0, ImVec2(230, 20));
			for (int i = 0; i < 8; i++)
				dl->AddRectFilled(ImVec2(p.x + i * 16, p.y + 2), ImVec2(p.x + i * 16 + 14, p.y + 18), IM_COL32(c.rgb[i][0], c.rgb[i][1], c.rgb[i][2], 255));
			dl->AddText(ImVec2(p.x + 138, p.y + 2), ImGui::GetColorU32(ImGuiCol_Text), c.name);
			if (picked) {
				Change();
				for (size_t i = 0; i < Areas().size(); i++)
					for (int part : Areas()[i].parts)
						SetPaint(part, s_previewFemale, Paint{c.rgb[COLOURED[i]], c.percent});
				Changed();
			}
		}
		ImGui::EndPopup();
	}
	PatternRows();
}

// ---- Tint ----

void TintPanel() {
	Heading("2  Tint: in the pigment genes");
	Hint("Inherited, and mixed with the other parent's. The blue mark is how they came.");
	auto base = BaseGenomeRead();
	if (!base) {
		Hint("No genome to tint (Genome tab).");
		return;
	}
	const bool female = s_previewFemale;
	const auto marks = TintAmounts(*base, female), hers = TintAmounts(*base, true);
	std::array<int, 5> now = TintWanted(*base, female);
	static const char* names[5] = {"Red", "Green", "Blue", "Hue turn", "Red-blue swap"};
	static const char* about[5] = {"More red, or less.", "More green, or less.", "More blue, or less.", "How far the colours turn into one another: red to green, green to blue, blue to red.", "How far red and blue change places."};
	const float labels = UiLanguage::room(100, names, 16);
	for (int i = 0; i < 5; i++) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(names[i]);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", about[i]);
		ImGui::SameLine(labels);
		float v = (float)now[i];
		const float dial = std::max(60.f, std::min(150.f, ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x - TextWidth("255"))); // (its number beside it, whatever the name's length)
		if (Dial(names[i], dial, v, 0, 255, (float)marks[i])) {
			now[i] = (int)std::lround(v);
			if (female || s_proj.tint[MALES].on)
				s_proj.tint[female ? FEMALES : MALES] = TintGenes{true, now};
			else {
				// (the males', and the females move as far from what they had)
				TintGenes& t = s_proj.tint[BOTH];
				if (!t.on)
					t.v = hers;
				t.v[i] = hers[i] + now[i] - marks[i];
				t.on = t.v != hers;
			}
			ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
		}
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		ImGui::Text("%d", now[i]);
	}
	for (bool f : {true, false})
		if (auto g = ProjectGenomeRead()) {
			const std::string w = Pigment::words(Pigment::tintOf(*g, f));
			ImGui::TextDisabled("%s look: %s", f ? "Females" : "Males", w.empty() ? "as drawn" : w.c_str());
		}
	if (female ? s_proj.tint[FEMALES].on : s_proj.tint[BOTH].on || s_proj.tint[MALES].on) {
		if (ImGui::SmallButton(female ? "As the males" : "As they came")) {
			Change();
			if (female)
				s_proj.tint[FEMALES] = TintGenes();
			else
				s_proj.tint[BOTH] = s_proj.tint[MALES] = TintGenes();
			ChangedText();
		}
	}
	if (!s_proj.tint[BOTH].on && !s_proj.tint[MALES].on && !s_proj.tint[FEMALES].on) {
		const auto m = TintAmounts(*base, false), f = TintAmounts(*base, true);
		if (m[0] != f[0] || m[1] != f[1] || m[2] != f[2])
			Hint("Their genome came with a tint of its own for each sex: the toggle at the top shows one or the other.");
	}
}

// ---- Age ----

void AgePanel() {
	Heading("4  Age: babies and ancients");
	Hint("The game makes every newborn's colours more vivid, and greys the very old. This breed can keep the colours it was drawn in.");
	for (bool baby : {true, false}) {
		bool& is = baby ? s_proj.traits.babiesAsDrawn : s_proj.traits.ancientsAsDrawn;
		bool on = is;
		if (ImGui::Checkbox(baby ? "Babies as drawn" : "Ancients as drawn", &on)) {
			Change();
			is = on;
			Changed(); // (the steps' pictures of them too)
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", baby ? "Newborns are not made more vivid. Choose Baby above their picture to see it." : "The very old (Senile) are not greyed. Choose Senile above their picture to see it.");
	}
}

// ---- Morphs ----

void MorphPanel(bool alone) { // (or below others, as tall as it is)
	Heading("3  Colour morphs: who carries them");
	Hint("Ten colour genes every creature can carry, two copies each. Set how common each is among the breed's founders; most need two copies to show. The blue mark is the game's own chance for newcomers.");
	BeginPanel("morphs", ImVec2(0, 0), alone ? 0 : ImGuiChildFlags_AutoResizeY);
	if (ImGui::BeginTable("m", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
		const float w = ImGui::GetContentRegionAvail().x;
		const float seeW = UiLanguage::room(56, {"Show it", "Unseen"}, 2), other = 2 * seeW + 16;
		ImGui::TableSetupColumn("Gene", ImGuiTableColumnFlags_WidthFixed, 96);
		ImGui::TableSetupColumn(w < 96 + other + 40 + 130 ? "In 100" : "Each copy, in 100", ImGuiTableColumnFlags_WidthFixed, std::max(80.f, w - 96 - other - 40));
		ImGui::TableSetupColumn("Show it", ImGuiTableColumnFlags_WidthFixed, seeW);
		ImGui::TableSetupColumn("Unseen", ImGuiTableColumnFlags_WidthFixed, seeW);
		ImGui::TableHeadersRow();
		for (auto& l : Heredity::loci()) {
			if (std::string(l.group) != "colour")
				continue;
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(l.name);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s%s%s%s", l.description, l.dominance == Heredity::RECESSIVE ? "\nNeeds two copies to show." : "\nShows with one copy.", *CoatEffects::says(l.key) ? "\n" : "", CoatEffects::says(l.key));
			ImGui::TableNextColumn();
			// (the square root, so that the rare end has room)
			float p = std::sqrt(FounderShare(l));
			const float usual = std::sqrt(l.founder);
			if (Dial(l.key, ImGui::GetContentRegionAvail().x, p, 0, 1, usual))
				SetFounder(l.key, l.founder, std::fabs(p - usual) < 1e-4f ? l.founder : p * p, !ImGui::IsMouseDown(ImGuiMouseButton_Left));
			const float share = FounderShare(l), shows = ShowsShare(l, share), any = 1 - (1 - share) * (1 - share);
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			if (shows > 0.005f)
				ImGui::TextColored(ImColor(GREEN), "%s", InHundred(shows).c_str());
			else
				ImGui::TextDisabled("%s", InHundred(shows).c_str());
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("%s", l.dominance == Heredity::RECESSIVE ? InHundred(any - shows).c_str() : "-");
		}
		ImGui::EndTable();
	}
	ImGui::Spacing();
	Heading("Their details");
	auto pick = [&](const char* label, const char* about, const std::vector<std::pair<const char*, std::map<std::string, float>>>& ways) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(label);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", about);
		ImGui::SameLine(UiLanguage::room(100, {"Tone genes", "Print depth", "Coat effects"}, 16));
		int now = -1;
		for (size_t i = 0; i < ways.size(); i++) {
			bool is = true;
			for (auto& [k, v] : ways.back().second) {
				auto it = s_proj.traits.founders.find(k);
				auto want = ways[i].second.find(k);
				is &= want == ways[i].second.end() ? it == s_proj.traits.founders.end() : it != s_proj.traits.founders.end() && std::fabs(it->second - want->second) < 0.01f;
			}
			if (is)
				now = (int)i;
		}
		ImGui::SetNextItemWidth(-1);
		if (ImGui::BeginCombo(fmt::format("##{}", label).c_str(), now < 0 ? "their own" : ways[now].first)) {
			for (size_t i = 0; i < ways.size(); i++)
				if (ImGui::Selectable(ways[i].first, (int)i == now)) {
					Change();
					for (auto& [k, v] : ways.back().second)
						s_proj.traits.founders.erase(k);
					for (auto& [k, v] : ways[i].second)
						s_proj.traits.founders[k] = v;
					ChangedText();
				}
			ImGui::EndCombo();
		}
	};
	std::vector<std::pair<const char*, std::map<std::string, float>>> tones{{"any, as in the game", {}}};
	static const char* toneNames[8] = {"all black", "all chocolate", "all slate", "all ash", "all rust", "all fawn", "all cream", "all sandy"};
	for (int i = 0; i < 8; i++)
		tones.push_back({toneNames[i], {{"tonebrown", (float)(i & 1)}, {"tonedilute", (float)((i >> 1) & 1)}, {"tonered", (float)((i >> 2) & 1)}}});
	pick("Tone genes", "The colour of a monochrome coat. Unseen without one.", tones);
	pick("Print depth", "How bold a speckled creature's print is. Unseen without it.", {{"any, as in the game", {}}, {"faint", {{"printdepth", 0.f}}}, {"in between", {{"printdepth", 0.5f}}}, {"bold", {{"printdepth", 1.f}}}});
	pick("Coat effects", "Coats bring mild gifts and drawbacks: point at a gene above to read them. With the Plain coat gene, this breed's coats are only colours, and so are those of any young who inherit it.", {{"any, as in the game", {}}, {"none, only colours", {{"plaincoat", 1.f}}}});
	ImGui::Spacing();
	Heading("White patches");
	Hint("Where a piebald creature is white, a gene for each place. Unseen without two copies of Piebald, above.");
	static const char* const places[8] = {"Feet", "Shins", "Face", "Tail tip", "Tail", "Hands", "Upper arms", "Body"};
	static const char* const needs[8] = {"", "Only with white feet.", "", "", "Only with a white tail tip.", "", "Only with white hands.", ""};
	for (int i = 0; i < 8; i++) {
		int& patch = s_proj.traits.patches[i];
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(places[i]);
		if (*needs[i] && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", needs[i]);
		ImGui::SameLine(UiLanguage::room(100, places, 16));
		for (int k = -1; k <= 1; k++) {
			if (k > -1)
				ImGui::SameLine(0, 4);
			if (Choice(fmt::format("{}##patch{}", k < 0 ? "By chance" : k ? "White" : "Coloured", i).c_str(), patch == k) && patch != k) {
				Change();
				patch = k;
				ChangedText();
			}
		}
	}
	ImGui::Spacing();
	ImGui::Separator();
	AgePanel();
	ImGui::EndChild();
}

// ---- what comes of it ----

struct Egg {
	bool female = false;
	std::map<std::string, int> copies;
	std::string shows; // "" as drawn
};
Egg Hatch(std::mt19937& rng) {
	std::uniform_real_distribution<float> u(0, 1);
	Egg e;
	e.female = u(rng) < 0.5f;
	for (auto& l : Heredity::loci()) {
		const float p = FounderShare(l);
		const int n = (u(rng) < p) + (u(rng) < p);
		e.copies[l.key] = n;
		if (std::string(l.group) == "colour" && (l.dominance == Heredity::RECESSIVE ? n == 2 : n > 0) && (e.shows.empty() || std::string(l.key) == "albino"))
			e.shows = l.name;
	}
	return e;
}

void PreviewPanel() {
	static int age = 4;
	static std::string shown; // a morph to look at ("" none)
	Heading("What they look like");
	Along(100, 20);
	ImGui::SetNextItemWidth(UiLanguage::room(100, AGES, 34));
	ImGui::Combo("##age", &age, AGES, 7);
	const float morphW = UiLanguage::room(150, {"no colour morph"}, 34);
	Along(morphW);
	ImGui::SetNextItemWidth(morphW);
	const Heredity::Locus* look = Heredity::findLocus(shown);
	if (ImGui::BeginCombo("##morph", look ? look->name : "no colour morph")) {
		if (ImGui::Selectable("no colour morph", !look))
			shown.clear();
		for (auto& l : Heredity::loci())
			if (std::string(l.group) == "colour" && std::string(l.key) != "starfreckle" && ImGui::Selectable(l.name, shown == l.key))
				shown = l.key;
		ImGui::EndCombo();
	}
	std::map<std::string, int> copies;
	if (!shown.empty()) {
		copies[shown] = 2;
		for (const char* k : {"tonebrown", "tonedilute", "tonered", "printdepth"})
			copies[k] = (int)std::lround(2 * FounderShare(*Heredity::findLocus(k)));
	}
	// (made again when anything that colours them has changed)
	static int gen = 0;
	static std::string madeFor;
	static Pic pair[2], litter[6];
	static std::vector<Egg> hundred;
	static uint32_t clutch = 1;
	const std::string want = fmt::format("{}|{}|{}|{}|{}|{}", s_dir.string(), s_gen, s_textGen, age, shown, clutch);
	if (want != madeFor && !(ImGui::IsMouseDown(ImGuiMouseButton_Left) && gen && ImGui::GetFrameCount() % 8)) {
		madeFor = want, gen++;
		::Nature::tryingPatches(s_proj.traits.patches);
		for (int f = 0; f < 2; f++)
			pair[f] = Coloured(age, f == 0, copies, "pair");
		std::mt19937 rng(clutch);
		hundred.clear();
		for (int i = 0; i < 100; i++)
			hundred.push_back(Hatch(rng));
		for (int i = 0; i < 6; i++)
			litter[i] = Coloured(age, hundred[i].female, hundred[i].copies, fmt::format("sib{}{}", clutch, i));
	}
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float w = ImGui::GetContentRegionAvail().x, half = (w - 8) / 2;
	const float tall = std::min(std::clamp(ImGui::GetContentRegionAvail().y - 270, 130.f, 520.f), std::max(130.f, half * 1.4f));
	ImVec2 p = ImGui::GetCursorScreenPos(), corner;
	for (int f = 0; f < 2; f++) {
		const ImVec2 a = p + ImVec2(f * (half + 8), 0), b = a + ImVec2(half, tall);
		Checker(dl, a, b);
		FitPic(dl, TexOf(fmt::format("colour/pair{}", f), pair[f], gen), a + ImVec2(6, 6), b - ImVec2(6, 6), 6, corner);
		dl->AddText(a + ImVec2(6, 4), GOLD, f == 0 ? "Female" : "Male");
	}
	ImGui::Dummy(ImVec2(w, tall));
	ImGui::Spacing();
	Heading("Six of them, as they might hatch");
	Along(ButtonWidth("Another six"));
	if (ImGui::SmallButton("Another six"))
		clutch++;
	p = ImGui::GetCursorScreenPos();
	float least = 70; // (what each needs, for the longest of the names that may be under it)
	for (auto& h : hundred)
		least = std::max(least, ImGui::CalcTextSize(h.shows.empty() ? "as drawn" : h.shows.c_str()).x - 6);
	const int across = (w - 5 * 6) / 6 < least ? 3 : 6;
	const float each = std::floor((w - (across - 1) * 6) / across);
	for (int i = 0; i < 6 && i < (int)hundred.size(); i++) {
		const ImVec2 a = p + ImVec2(i % across * (each + 6), i / across * 126), b = a + ImVec2(each, 104);
		Checker(dl, a, b);
		FitPic(dl, TexOf(fmt::format("colour/sib{}", i), litter[i], gen), a + ImVec2(3, 3), b - ImVec2(3, 3), 2, corner);
		const std::string word = hundred[i].shows.empty() ? "as drawn" : hundred[i].shows;
		dl->PushClipRect(a, b + ImVec2(6, 20), true);
		dl->AddText(ImVec2(a.x + std::max(0.f, (each - ImGui::CalcTextSize(word.c_str()).x) / 2), b.y + 2), hundred[i].shows.empty() ? IM_COL32(150, 150, 156, 255) : GOLD, word.c_str());
		dl->PopClipRect();
	}
	ImGui::Dummy(ImVec2(w, across == 6 ? 124 : 250));
	Heading("Among a hundred of their eggs");
	std::string list;
	float plain = 1;
	for (auto& l : Heredity::loci())
		if (std::string(l.group) == "colour") {
			const float s = ShowsShare(l, FounderShare(l));
			plain *= 1 - s;
			if (s >= 0.005f)
				list += fmt::format("{}{} {}", list.empty() ? "" : ", ", InHundred(s), l.name);
		}
	ImGui::PushTextWrapPos(0);
	ImGui::Text("%s as drawn%s%s.", InHundred(plain) == "none" ? "None" : ("About " + InHundred(plain)).c_str(), list.empty() ? "" : "; ", list.c_str());
	ImGui::TextDisabled("Starfreckle's lights show only in the game, after dark.");
	ImGui::PopTextWrapPos();
}

} // namespace

void ColourTab() {
	ImGui::Spacing();
	const float w = ImGui::GetContentRegionAvail().x;
	auto paintAndTint = [] {
		PaintPanel();
		ImGui::Spacing();
		ImGui::Separator();
		TintPanel();
	};
	auto looksAndMorphs = [] {
		PreviewPanel();
		ImGui::Spacing();
		ImGui::Separator();
		MorphPanel(false);
	};
	// three columns; two; or one, as wide as there is
	if (w < 660) {
		BeginPanel("colour-all", ImVec2(0, 0), ImGuiChildFlags_Borders);
		paintAndTint();
		ImGui::Spacing();
		ImGui::Separator();
		looksAndMorphs();
		ImGui::EndChild();
		return;
	}
	BeginPanel("colour-left", ImVec2(310, 0), ImGuiChildFlags_Borders);
	paintAndTint();
	ImGui::EndChild();
	ImGui::SameLine();
	if (w < 1060) {
		BeginPanel("colour-both", ImVec2(0, 0), ImGuiChildFlags_Borders);
		looksAndMorphs();
		ImGui::EndChild();
		return;
	}
	BeginPanel("colour-middle", ImVec2(std::max(380.f, (w - 310) * 0.46f), 0), ImGuiChildFlags_Borders);
	MorphPanel(true);
	ImGui::EndChild();
	ImGui::SameLine();
	BeginPanel("colour-right", ImVec2(0, 0), ImGuiChildFlags_Borders);
	PreviewPanel();
	ImGui::EndChild();
}

} // namespace Openc2eImgui::Builder
