// The Breed Builder's Egg and Voice tabs: what the breed hatches from, and
// how they sound (BreedTraits.h: Egg, Voice).

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "ImGuiUtils.h"
#include "PathResolver.h"
#include "SoundManager.h"
#include "VoiceData.h"
#include "common/audio/AudioBackend.h"
#include "creatures/BreedTraits.h"
#include "creatures/CreatureSpeech.h"
#include "UiLanguage.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <deque>
#include <fmt/format.h>
#include <fstream>
#include <random>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

using BreedTraits::Egg;
using BreedTraits::Voice;

namespace {

fs::path OwnFiles() {
	return s_dir / "files";
}

// a file of the player's own copied into the project, under a new name each
// time (so Undo finds the one before); "" if it can't be
std::string TakeIn(const fs::path& from, const char* what, const char* ext) {
	std::error_code ec;
	fs::create_directories(OwnFiles(), ec);
	for (int n = 1; n < 1000; n++) {
		const std::string name = fmt::format("{}-{}{}", what, n, ext);
		if (fs::exists(OwnFiles() / name, ec))
			continue;
		return fs::copy_file(from, OwnFiles() / name, ec) ? name : std::string();
	}
	return "";
}

// ---- the egg ----

struct EggPics {
	std::vector<Pic> frames;
	int gen = 0;
};

std::string EggKey(const Egg& e) {
	return fmt::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}", e.kind, e.stock, e.shell[0], e.shell[1], e.shell[2], e.marks[0], e.marks[1], e.marks[2], e.pattern, e.size, e.amount, e.gloss, e.seed, e.picture, e.x, e.y, e.zoom, e.clear);
}

const EggPics& PicsOf(const Egg& e, const std::string& slot) {
	static std::map<std::string, std::pair<std::string, EggPics>> kept;
	static int gen = 0;
	auto& [key, pics] = kept[slot];
	if (const std::string want = s_dir.string() + "|" + EggKey(e); key != want) {
		key = want;
		pics.gen = ++gen;
		BreedTraits::Rgba over;
		if (e.kind == Egg::DRAWN && !e.picture.empty()) {
			static std::string readAs;
			static Pic read;
			if (readAs != s_dir.string() + "|" + e.picture)
				readAs = s_dir.string() + "|" + e.picture, read = LoadPic(OwnFiles() / e.picture);
			over.w = read.w, over.h = read.h, over.px = read.px;
		}
		pics.frames.clear();
		for (auto& im : BreedTraits::eggPictures(e, over.w ? &over : nullptr))
			pics.frames.push_back(FromImage(BreedTraits::withClearBlack(im)));
	}
	return pics;
}

const std::vector<std::pair<const char*, Egg>>& Presets() {
	static const std::vector<std::pair<const char*, Egg>> p = [] {
		auto egg = [](std::array<uint8_t, 3> shell, std::array<uint8_t, 3> marks, int pattern, float size, float amount, float gloss, uint32_t seed) {
			Egg e;
			e.kind = Egg::DRAWN, e.shell = shell, e.marks = marks, e.pattern = pattern, e.size = size, e.amount = amount, e.gloss = gloss, e.seed = seed;
			return e;
		};
		return std::vector<std::pair<const char*, Egg>>{
			{"Robin", egg({112, 184, 190}, {84, 62, 48}, Egg::SPECKLED, 0.15f, 0.25f, 0.5f, 3)},
			{"Quail", egg({226, 212, 180}, {92, 60, 40}, Egg::SPOTTED, 0.45f, 0.6f, 0.3f, 7)},
			{"Jade", egg({96, 160, 112}, {196, 226, 190}, Egg::MARBLED, 0.5f, 0.35f, 0.7f, 2)},
			{"Ember", egg({72, 40, 40}, {236, 128, 48}, Egg::MARBLED, 0.45f, 0.3f, 0.6f, 5)},
			{"Harlequin", egg({232, 224, 206}, {150, 62, 80}, Egg::CHECKED, 0.5f, 0.5f, 0.5f, 1)},
			{"Humbug", egg({236, 230, 216}, {60, 56, 72}, Egg::BANDED, 0.55f, 0.45f, 0.7f, 4)},
			{"Pebble", egg({150, 148, 142}, {104, 102, 100}, Egg::SPECKLED, 0.3f, 0.6f, 0.15f, 9)},
			{"Pearl", egg({236, 232, 238}, {236, 232, 238}, Egg::PLAIN, 0.5f, 0.5f, 1.0f, 1)},
		};
	}();
	return p;
}

Egg WithDesign(Egg e, const Egg& design) { // (its picture and place kept)
	e.kind = Egg::DRAWN, e.shell = design.shell, e.marks = design.marks, e.pattern = design.pattern, e.size = design.size, e.amount = design.amount, e.gloss = design.gloss, e.seed = design.seed;
	return e;
}

// (what follows a slider that keeps the project's state for Undo as it is
// taken, and saves as it is let go)
void Follow(bool edited) {
	if (ImGui::IsItemActivated())
		Change();
	if (edited)
		ChangedText(false);
	if (ImGui::IsItemDeactivated())
		ChangedText();
}

bool ColourBox(const char* label, std::array<uint8_t, 3>& rgb) {
	float c[3] = {rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f};
	static bool open = false;
	bool changed = false;
	if (ImGui::ColorEdit3(label, c, ImGuiColorEditFlags_NoInputs)) {
		if (!open)
			Change(), open = true;
		for (int k = 0; k < 3; k++)
			rgb[k] = (uint8_t)std::lround(c[k] * 255);
		ChangedText(false);
		changed = true;
	}
	if (open && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
		open = false, ChangedText();
	return changed;
}

void EggDesign(Egg& e) {
	ColourBox("Shell", e.shell);
	ImGui::SameLine(140);
	ImGui::BeginDisabled(e.pattern == Egg::PLAIN);
	ColourBox("Pattern", e.marks);
	ImGui::EndDisabled();
	static const char* patterns[] = {"Plain", "Speckled", "Spotted", "Marbled", "Checked", "Banded"};
	for (int p = 0; p < Egg::PATTERNS; p++) {
		if (Choice(patterns[p], e.pattern == p) && e.pattern != p) {
			Change();
			e.pattern = p;
			ChangedText();
		}
		if (p % 3 != 2)
			ImGui::SameLine(0, 4);
	}
	auto slider = [&](const char* name, float& v, const char* lo, const char* hi) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(name);
		ImGui::SameLine(100);
		ImGui::SetNextItemWidth(-1);
		Follow(ImGui::SliderFloat(fmt::format("##{}", name).c_str(), &v, 0, 1, v < 0.33f ? lo : v > 0.67f ? hi : "in between"));
	};
	ImGui::BeginDisabled(e.pattern == Egg::PLAIN);
	slider("Pattern size", e.size, "fine", "bold");
	slider("How much", e.amount, "sparse", "dense");
	if (ImGui::Button("Another arrangement")) {
		Change();
		e.seed++;
		ChangedText();
	}
	ImGui::EndDisabled();
	slider("Gloss", e.gloss, "matt", "shiny");
	ImGui::Spacing();
	Heading("Layer a PNG over it");
	if (ImGui::Button("Choose..."))
		AskForFile("egg", "PNG pictures", "png");
	ImGui::SameLine();
	ImGui::BeginDisabled(e.picture.empty());
	if (ImGui::Button("Remove")) {
		Change();
		e.picture.clear();
		ChangedText();
	}
	ImGui::EndDisabled();
	if (e.picture.empty()) {
		Hint("A picture of your own, wrapped to the shell. It is cut off at the egg's edge, and broken with the shell as they hatch.");
		return;
	}
	auto percent = [&](const char* name, float& v, float lo, float hi, ImGuiSliderFlags flags = 0) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(name);
		ImGui::SameLine(100);
		ImGui::SetNextItemWidth(-1);
		float p = v * 100;
		const bool edited = ImGui::SliderFloat(fmt::format("##{}", name).c_str(), &p, lo * 100, hi * 100, "%.0f%%", flags);
		if (ImGui::IsItemActivated())
			Change();
		if (edited)
			v = p / 100, ChangedText(false);
		if (ImGui::IsItemDeactivated())
			ChangedText();
	};
	percent("Transparency", e.clear, 0, 1);
	percent("Zoom", e.zoom, 0.1f, 8, ImGuiSliderFlags_Logarithmic);
	percent("Across", e.x, -1.5f, 1.5f);
	percent("Up and down", e.y, -1.5f, 1.5f);
	if (ImGui::Button("Centre it")) {
		Change();
		e.x = e.y = 0;
		ChangedText();
	}
	Hint("Or drag it on the big egg, and zoom with the mouse wheel. The gold frame is the whole picture.");
}

void BigEgg(Egg& e, float zoom) {
	const EggPics& pics = PicsOf(e, "big");
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float w = ImGui::GetContentRegionAvail().x, h = 68 * zoom + 24;
	const ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2(w, h);
	const ImGui::KeepLeftToRight kept(a.x, b.x);
	ImGui::InvisibleButton("bigegg", ImVec2(w, h));
	const bool over = ImGui::IsItemHovered(), layered = e.kind == Egg::DRAWN && !e.picture.empty();
	Checker(dl, a, b);
	if (pics.frames.size() < 8) {
		PaintText(dl, a + ImVec2(10, 10), IM_COL32(200, 200, 200, 255), "The game's egg pictures can't be read.", w - 20);
		return;
	}
	const Pic& egg = pics.frames[3];
	const ImVec2 corner(std::floor(a.x + (w - egg.w * zoom) / 2), std::floor(a.y + (h - egg.h * zoom) / 2));
	const Tex& t = TexOf("egg/big", egg, pics.gen);
	if (t.t)
		dl->AddImage(t.t.as<ImTextureID>(), corner, corner + ImVec2(egg.w * zoom, egg.h * zoom));
	if (!layered) {
		if (over && e.kind == Egg::DRAWN)
			ImGuiUtils::SetTooltip("A picture laid over the egg can be dragged about here.");
		return;
	}
	int lx = egg.w, ly = egg.h, hx = 0, hy = 0;
	for (int y = 0; y < egg.h; y++)
		for (int x = 0; x < egg.w; x++)
			if (egg.at(x, y)[3])
				lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x + 1), hy = std::max(hy, y + 1);
	const float ew = (float)(hx - lx), eh = (float)(hy - ly);
	if (ew <= 0 || eh <= 0)
		return;
	if (ImGui::IsItemActivated())
		Change();
	if (ImGui::IsItemActive() && (ImGui::GetIO().MouseDelta.x != 0 || ImGui::GetIO().MouseDelta.y != 0)) {
		e.x = std::clamp(e.x + ImGui::GetIO().MouseDelta.x / (ew * zoom), -2.f, 2.f);
		e.y = std::clamp(e.y + ImGui::GetIO().MouseDelta.y / (eh * zoom), -2.f, 2.f);
		ChangedText(false);
	}
	if (ImGui::IsItemDeactivated())
		ChangedText();
	if (over && ImGui::GetIO().MouseWheel != 0) {
		static double last = -10;
		if (ImGui::GetTime() - last > 1) // (one step of Undo for a run of the wheel)
			Change();
		last = ImGui::GetTime();
		e.zoom = std::clamp(e.zoom * std::pow(1.1f, ImGui::GetIO().MouseWheel), 0.1f, 8.f);
		ChangedText();
	}
	if (over)
		ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
	if (over || ImGui::IsItemActive()) {
		static Pic pic; // (only its shape)
		static std::string of;
		if (const std::string want = (OwnFiles() / e.picture).string(); of != want)
			of = want, pic = LoadPic(want);
		if (pic.h > 0) {
			const float ph = eh * e.zoom * zoom, pw = ph * pic.w / pic.h;
			const ImVec2 m(corner.x + ((lx + hx) / 2.f + e.x * ew) * zoom, corner.y + ((ly + hy) / 2.f + e.y * eh) * zoom);
			dl->PushClipRect(a, b, true);
			dl->AddRect(m - ImVec2(pw / 2, ph / 2), m + ImVec2(pw / 2, ph / 2), GOLD);
			dl->PopClipRect();
		}
	}
}

} // namespace

void EggTab() {
	Egg& e = s_proj.traits.egg;
	fs::path got;
	if (TakeFile("egg", got)) {
		if (const Bytes b = ReadBytes(got); !BreedTraits::isPng(b) || LoadPic(got).empty())
			s_message = got.filename().string() + " is not a PNG picture (or is larger than 8 MB).";
		else if (const std::string name = TakeIn(got, "egg", ".png"); !name.empty()) {
			Change();
			e.kind = Egg::DRAWN, e.picture = name, e.x = e.y = 0, e.zoom = 1, e.clear = 0;
			ChangedText();
		} else
			s_message = "Couldn't copy " + got.string() + " into the project.";
	}
	ImGui::Spacing();
	// the nineteen ready eggs wrap to a second row where the window is too narrow
	// for one: shown whole where it is tall enough, else scrolled down to
	const bool rows = ImGui::GetContentRegionAvail().x < 19 * 68 + 30;
	const float strip = rows && ImGui::GetContentRegionAvail().y > 720 ? 210 : 118;
	BeginPanel("egg-left", ImVec2(300, -strip), ImGuiChildFlags_Borders);
	static const char* kinds[] = {"Any of the game's", "One of the game's", "Design it here"};
	for (int k : {Egg::DRAWN, Egg::STOCK, Egg::USUAL}) {
		if (Choice(kinds[k], e.kind == k) && e.kind != k) {
			Change();
			e.kind = k;
			ChangedText();
		}
		if (k == Egg::DRAWN)
			Along(ButtonWidth(kinds[Egg::STOCK]), 4);
	}
	ImGui::Spacing();
	if (e.kind == Egg::DRAWN)
		EggDesign(e);
	else if (e.kind == Egg::STOCK)
		Hint("Choose one of the game's eleven eggs in the strip below.");
	else
		Hint("Their eggs look like any others: each is one of the game's eleven, by chance. Design one here, or choose one below.");
	ImGui::EndChild();
	ImGui::SameLine();
	BeginPanel("egg-right", ImVec2(0, -strip), ImGuiChildFlags_Borders);
	const float zoom = std::clamp(std::floor((ImGui::GetContentRegionAvail().y - 24 - 200) / 68), 3.f, 6.f);
	Heading("Their egg");
	BigEgg(e, zoom);
	ImGui::Spacing();
	Heading("As they hatch");
	const EggPics& pics = PicsOf(e, "big");
	const float each = std::min(112.f, (ImGui::GetContentRegionAvail().x - 7 * 4) / 8);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	for (int f = 0; f < 8 && f < (int)pics.frames.size(); f++) {
		const ImVec2 a = p + ImVec2(f * (each + 4), 0), b = a + ImVec2(each, 146);
		ImVec2 corner;
		Checker(dl, a, b);
		FitPic(dl, TexOf(fmt::format("egg/f{}", f), pics.frames[f], pics.gen), a, b, 2, corner);
	}
	ImGui::Dummy(ImVec2(0, 146));
	ImGui::EndChild();
	BeginPanel("egg-strip", ImVec2(0, 0), ImGuiChildFlags_Borders);
	dl = ImGui::GetWindowDrawList();
	auto offer = [&](const std::string& id, const Egg& egg, const char* name, bool chosen) {
		const EggPics& pic = PicsOf(egg, id);
		// (wider for a name that needs it, in some languages)
		const float tw = name ? ImGui::CalcTextSize(name).x : 0, wide = tw > 63 ? tw + 2 : 64;
		if (ImGui::GetContentRegionAvail().x < wide)
			ImGui::NewLine();
		const ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2(wide, 88);
		const bool clicked = ImGui::InvisibleButton(id.c_str(), ImVec2(wide, 88));
		Checker(dl, a, b);
		ImVec2 corner;
		if (pic.frames.size() == 8)
			FitPic(dl, TexOf("egg/" + id, pic.frames[3], pic.gen), a, b - ImVec2(0, 14), 1, corner);
		if (chosen || ImGui::IsItemHovered())
			dl->AddRect(a, b, chosen ? GOLD : IM_COL32(180, 180, 190, 255), 0, 0, 2);
		if (name) {
			dl->PushClipRect(a, b, true);
			dl->AddText(ImVec2(a.x + std::max(1.f, (wide - tw) / 2), b.y - 15), IM_COL32(220, 220, 224, 255), name);
			dl->PopClipRect();
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s: start from this design.", name);
		}
		ImGui::SameLine(0, 4);
		return clicked;
	};
	for (auto& [name, egg] : Presets()) {
		const Egg own = WithDesign(e, egg);
		if (offer(std::string("preset") + name, egg, name, e.kind == Egg::DRAWN && EggKey(own) == EggKey(e))) {
			Change();
			e = own;
			ChangedText();
		}
	}
	ImGui::Dummy(ImVec2(14, 0));
	ImGui::SameLine(0, 0);
	for (int k = 0; k < 11; k++) {
		Egg stock;
		stock.kind = Egg::STOCK, stock.stock = k;
		if (offer(fmt::format("stock{}", k), stock, nullptr, e.kind == Egg::STOCK && e.stock == k)) {
			Change();
			e.kind = Egg::STOCK, e.stock = k;
			ChangedText();
		}
	}
	ImGui::EndChild();
}

std::vector<EggOffer> EggOffers() {
	auto pic = [](const EggPics& p) { return p.frames.size() == 8 ? &p.frames[3] : nullptr; };
	Egg any;
	any.kind = Egg::STOCK;
	const EggPics& first = PicsOf(any, "offer-any");
	std::vector<EggOffer> out = {{"Any egg", pic(first), first.gen}};
	for (auto& [name, egg] : Presets()) {
		const EggPics& p = PicsOf(egg, std::string("offer-") + name);
		out.push_back({name, pic(p), p.gen});
	}
	return out;
}
int EggNow() {
	const Egg& e = s_proj.traits.egg;
	if (e.kind == Egg::USUAL)
		return 0;
	for (size_t i = 0; i < Presets().size() && e.kind == Egg::DRAWN; i++)
		if (EggKey(WithDesign(e, Presets()[i].second)) == EggKey(e))
			return (int)i + 1;
	return -1;
}
void ChooseEgg(int which) {
	Change();
	Egg& e = s_proj.traits.egg;
	if (which)
		e = WithDesign(e, Presets()[which - 1].second);
	else
		e.kind = Egg::USUAL;
	ChangedText();
}

// ---- the voice ----

namespace {

// syllables waiting to be heard, each after the one before
struct Heard {
	std::string name;
	float wait, pitch;
};
std::deque<Heard> s_say;
double s_sayAt = 0;
std::vector<std::pair<std::string, float>> s_said; // the last thing heard: its syllables, and how long each is

int Genus() {
	return s_proj.species + 1;
}

} // namespace

void SayAloud(const std::string& text, int age, bool female) {
	const Voice& v = s_proj.traits.voice;
	auto voice = BreedTraits::voiceFor(v, Genus(), female);
	s_say.clear(), s_said.clear();
	if (!voice || !*voice) {
		s_message = "The game's voice files can't be read.";
		return;
	}
	const float pitch = v.pitch[age] * (female ? 1 : v.male), pace = std::max(0.2f, v.pace[age]);
	for (auto& s : voice->GetSyllablesFor(text)) {
		// (as Agent::speak: a tick is a tenth of a second)
		const float wait = std::max(1.0f, std::round(s.delay_ticks / pace)) / 10;
		s_say.push_back({s.name, wait, pitch});
		s_said.push_back({s.name.substr(0, 3), wait});
	}
	s_sayAt = ImGui::GetTime();
}

void TickVoice() {
	while (!s_say.empty() && ImGui::GetTime() >= s_sayAt) {
		const Heard h = s_say.front();
		s_say.pop_front();
		try {
			soundmanager.playVoiceAsked(h.name, h.pitch);
		} catch (std::exception&) { // (a syllable missing from this copy)
		}
		s_sayAt = std::max(s_sayAt, ImGui::GetTime() - 0.2) + h.wait;
	}
}

void SetTongue(const std::string& tongue) {
	Voice& v = s_proj.traits.voice;
	Change();
	v.tongue = tongue;
	if (tongue == "own" && v.syllables == Voice().syllables) {
		// (somewhere to start: seven of each at random)
		std::mt19937 rng(v.seed);
		for (int i = 0; i < 21; i++)
			if (auto& all = BreedTraits::syllables(i / 7); !all.empty())
				v.syllables[i] = all[rng() % all.size()];
	}
	ChangedText();
}

namespace {

std::string s_text = "hello, I am hungry";

void AgesPanel() {
	Voice& v = s_proj.traits.voice;
	Heading("Pitch and pace, by age");
	Hint("The blue mark is an ordinary creature's.");
	const Voice usual;
	const float labels = UiLanguage::room(84, AGES, 16);
	for (int a = 0; a < 7; a++) {
		ImGui::PushID(a);
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(AGES[a]);
		ImGui::SameLine(labels);
		float p = std::log2(v.pitch[a]);
		if (Dial("pitch", 150, p, -1.2f, 1.2f, std::log2(usual.pitch[a])))
			v.pitch[a] = std::fabs(p - std::log2(usual.pitch[a])) < 1e-4f ? usual.pitch[a] : std::pow(2.0f, p), ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Pitch: deeper to the left, higher to the right. Right-click for the usual.");
		ImGui::SameLine(0, 4);
		float t = std::log2(v.pace[a]);
		if (Dial("pace", 110, t, -1, 1, std::log2(usual.pace[a])))
			v.pace[a] = std::fabs(t - std::log2(usual.pace[a])) < 1e-4f ? usual.pace[a] : std::pow(2.0f, t), ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Pace: slower to the left, faster to the right.");
		ImGui::SameLine(0, 4);
		if (ImGui::SmallButton("Play"))
			SayAloud(s_text, a, s_previewFemale);
		ImGui::PopID();
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Males");
	ImGui::SameLine(labels);
	float m = std::log2(v.male);
	if (Dial("male", 150, m, -1, 0.6f, 0))
		v.male = std::fabs(m) < 1e-4f ? 1 : std::pow(2.0f, m), ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("How much deeper (or higher) than the females the males speak, at every age.");
	ImGui::SameLine(0, 118);
	if (ImGui::SmallButton("Play##male"))
		SayAloud(s_text, 4, false);
	if (!v.usualPitch() && ImGui::Button("As an ordinary creature")) {
		Change();
		v.pitch = usual.pitch, v.pace = usual.pace, v.male = 1;
		ChangedText();
	}
	ImGui::Spacing();
	Heading("Pitch over a life");
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const float w = ImGui::GetContentRegionAvail().x, h = std::max(ImGui::GetContentRegionAvail().y - 26, 116.f);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, p + ImVec2(w, h), IM_COL32(30, 32, 40, 255));
	auto at = [&](int a, float pitch) { return p + ImVec2(20 + (w - 40) * a / 6, 12 + (h - 36) * (1 - (std::clamp(std::log2(pitch), -1.2f, 1.2f) + 1.2f) / 2.4f)); };
	for (int who = 0; who < 3; who++) {
		if (who == 2 && v.male == 1)
			break;
		const ImU32 col = who == 0 ? BLUE : who == 1 ? GOLD : IM_COL32(190, 150, 90, 255);
		auto pitch = [&](int a) { return who == 0 ? usual.pitch[a] : v.pitch[a] * (who == 2 ? v.male : 1); };
		for (int a = 0; a < 7; a++) {
			if (a)
				dl->AddLine(at(a - 1, pitch(a - 1)), at(a, pitch(a)), col, 2);
			dl->AddCircleFilled(at(a, pitch(a)), 3, col);
		}
	}
	for (int a = 0; a < 7; a += 2) {
		const float tw = ImGui::CalcTextSize(AGES[a]).x; // (a long one at either end stays in the panel)
		dl->AddText(ImVec2(std::min(std::max(at(a, 1).x - tw / 2, p.x - 4), p.x + w + 4 - tw), p.y + h - 18), IM_COL32(150, 150, 156, 255), AGES[a]);
	}
	ImGui::Dummy(ImVec2(w, h));
	ImGui::TextColored(ImColor(GOLD), "the breed%s", v.male == 1 ? "" : " (males darker)");
	Along(TextWidth("an ordinary creature"));
	ImGui::TextColored(ImColor(BLUE), "an ordinary creature");
}

void HearPanel() {
	static int age = 4;
	Heading("Hear them");
	static char text[120] = "";
	if (!text[0])
		std::snprintf(text, sizeof(text), "%s", s_text.c_str());
	ImGui::SetNextItemWidth(-1);
	const bool enter = ImGui::InputText("##say", text, sizeof(text), ImGuiInputTextFlags_EnterReturnsTrue);
	if (text[0])
		s_text = text;
	ImGui::SetNextItemWidth(UiLanguage::room(110, AGES, 34));
	ImGui::Combo("##age", &age, AGES, 7);
	ImGui::SameLine();
	if (ImGui::Button("Say it") || enter)
		SayAloud(s_text, age, s_previewFemale);
	// what they say, a bar for each syllable
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const float w = ImGui::GetContentRegionAvail().x, h = 48;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, p + ImVec2(w, h), IM_COL32(30, 32, 40, 255));
	float total = 0;
	for (auto& [n, t] : s_said)
		total += t;
	float x = 0;
	const size_t spoken = s_said.size() - std::min(s_said.size(), s_say.size());
	for (size_t i = 0; i < s_said.size() && total > 0; i++) {
		const float x0 = p.x + 4 + (w - 8) * x / total, x1 = p.x + 4 + (w - 8) * (x + s_said[i].second) / total;
		x += s_said[i].second;
		const bool now = !s_say.empty() && i + 1 == spoken;
		dl->AddRectFilled(ImVec2(x0, p.y + 8), ImVec2(x1 - 2, p.y + 26), now ? GOLD : i < spoken ? IM_COL32(120, 110, 70, 255) : IM_COL32(66, 70, 86, 255));
		if (x1 - x0 > ImGui::CalcTextSize(s_said[i].first.c_str()).x) {
			const ImGui::TextAsIs asIs; // (their own tongue)
			dl->AddText(ImVec2(x0 + 1, p.y + 28), IM_COL32(190, 190, 196, 255), s_said[i].first.c_str());
		}
	}
	if (s_said.empty())
		PaintText(dl, p + ImVec2(8, w < 280 ? 8 : 16), IM_COL32(140, 140, 146, 255), "Press Say it to hear their syllables.", w - 16);
	ImGui::Dummy(ImVec2(w, h));
	TickVoice();
}

// a word in their own tongue, spelled as a bubble spells it
std::string InTheirTongue(VoiceData& voice, const std::string& word) {
	std::string w;
	for (auto& s : voice.GetSyllablesFor(word)) {
		std::string part = s.shown.empty() ? s.name.substr(0, 3) : s.shown;
		std::erase(part, '_');
		w += (w.empty() ? "" : "-") + part;
	}
	return w;
}

// what each word sounds like before they learn ours, in as many columns as
// fit, the rows spread over the height there is
void WordsPanel() {
	static const char* words[] = {"hello", "yes", "no", "mother", "father", "friend", "norn", "grendel", "ettin", "hand", "food", "fruit", "seed", "carrot", "cheese", "honey", "water", "hungry", "thirsty", "eat", "drink", "sleep", "tired", "cold", "hot", "hurt", "happy", "sad", "angry", "scared", "lonely", "bored", "play", "toy", "ball", "music", "flower", "plant", "bee", "fish", "egg", "machine", "lift", "door", "home", "come", "go", "left", "right", "run", "stop", "look", "get", "drop", "push", "pull", "hit", "kiss", "good", "bad"};
	const int count = (int)std::size(words);
	static std::vector<std::string> said;
	static std::string saidFor;
	if (const std::string want = fmt::format("{}|{}|{}", s_textGen, (int)s_previewFemale, s_dir.string()); want != saidFor) {
		saidFor = want;
		said.assign(count, "");
		if (auto voice = BreedTraits::voiceFor(s_proj.traits.voice, Genus(), s_previewFemale); voice && *voice)
			for (int i = 0; i < count; i++)
				said[i] = InTheirTongue(*voice, words[i]);
	}
	Heading("Their words for things");
	Along(TextWidth("Click one to hear an adult say it."), 12);
	ImGui::TextDisabled("Click one to hear an adult say it.");
	const float least = ImGui::GetTextLineHeight() + 4;
	auto columns = [] { return std::clamp((int)(ImGui::GetContentRegionAvail().x / 220), 1, 5); };
	// (below other panels it is as tall as its words, and scrolls with them)
	BeginPanel("words", ImVec2(0, ImGui::GetContentRegionAvail().y < 160 ? std::ceil(count / (float)columns()) * least + 2 : 0));
	const float w = ImGui::GetContentRegionAvail().x;
	const int cols = columns(), rows = (count + cols - 1) / cols;
	const float each = std::floor(std::clamp(ImGui::GetContentRegionAvail().y / rows, least, 40.f)), wide = std::floor(w / cols), first = UiLanguage::room(70, words, 14);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	for (int i = 0; i < count; i++) {
		const int c = i / rows, r = i % rows;
		const ImVec2 a = p + ImVec2(c * wide, r * each), b = a + ImVec2(wide - 8, each - 1);
		ImGui::SetCursorScreenPos(a);
		if (ImGui::InvisibleButton(words[i], b - a))
			SayAloud(words[i], 4, s_previewFemale);
		dl->AddRectFilled(a, b, ImGui::IsItemHovered() ? IM_COL32(58, 74, 110, 255) : r % 2 ? IM_COL32(30, 32, 40, 200) : IM_COL32(38, 40, 50, 200));
		const float y = a.y + (each - 1 - ImGui::GetFontSize()) / 2;
		dl->PushClipRect(a, b, true);
		dl->AddText(ImVec2(a.x + 6, y), IM_COL32(160, 160, 166, 255), words[i]);
		const ImGui::TextAsIs asIs; // (in their own tongue)
		dl->AddText(ImVec2(a.x + first, y), IM_COL32(206, 217, 242, 255), said[i].c_str());
		dl->PopClipRect();
	}
	ImGui::SetCursorScreenPos(p);
	ImGui::Dummy(ImVec2(w, rows * each));
	ImGui::EndChild();
}

void TonguePanel() {
	Voice& v = s_proj.traits.voice;
	Heading("Their own tongue");
	std::string kind = SpeciesWord(s_proj.species);
	kind[0] = (char)std::tolower(kind[0]);
	const std::vector<std::pair<std::string, std::string>> tongues = {{"", "As any " + kind}, {"norn", "Nornish"}, {"grendel", "Grendel"}, {"ettin", "Ettin"}, {"dialect", "A dialect of their own"}, {"own", "A new tongue"}};
	std::string now;
	for (auto& [k, n] : tongues)
		if (k == v.tongue)
			now = n;
	ImGui::SetNextItemWidth(220);
	if (ImGui::BeginCombo("##tongue", now.c_str())) {
		for (auto& [k, n] : tongues)
			if (ImGui::Selectable(n.c_str(), k == v.tongue) && k != v.tongue)
				SetTongue(k);
		ImGui::EndCombo();
	}
	ImGui::PushTextWrapPos(0);
	ImGui::TextDisabled("%s", v.tongue == "dialect" ? "The kind's own sounds, in another order: the same words, said differently." : v.tongue == "own" ? "Choose the sounds their words are made of." : "What they speak before they learn words.");
	ImGui::PopTextWrapPos();
	if (v.tongue == "dialect" || v.tongue == "own") {
		if (ImGui::Button(v.tongue == "dialect" ? "Another dialect" : "All at random")) {
			Change();
			v.seed++;
			if (v.tongue == "own") {
				std::mt19937 rng(v.seed * 7919);
				for (int i = 0; i < 21; i++)
					if (auto& all = BreedTraits::syllables(i / 7); !all.empty())
						v.syllables[i] = all[rng() % all.size()];
			}
			ChangedText();
		}
	}
	if (v.tongue == "own") {
		static const char* rows[3] = {"Words start with", "Words end with", "In the middle"};
		for (int r = 0; r < 3; r++) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("%s", rows[r]);
			if (ImGui::GetContentRegionMax().x >= 130 + 7 * 47) // (or under them)
				ImGui::SameLine(130);
			for (int i = 0; i < 7; i++) {
				std::string& s = v.syllables[r * 7 + i];
				ImGui::PushID(r * 7 + i);
				if (i)
					Along(44, 3);
				if (ImGui::Button(s.empty() ? "---" : s.substr(0, 3).c_str(), ImVec2(44, 0)))
					ImGui::OpenPopup("syllable");
				if (ImGui::BeginPopup("syllable")) {
					int n = 0;
					for (auto& c : BreedTraits::syllables(r)) {
						if (n++ % 8)
							ImGui::SameLine(0, 3);
						if (ImGui::Button(fmt::format("{}##{}", c.substr(0, 3), n).c_str(), ImVec2(44, 0))) {
							Change();
							s = c;
							ChangedText();
							try {
								soundmanager.playVoiceAsked(c, v.pitch[4]);
							} catch (std::exception&) {
							}
						}
					}
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
		}
	}
	ImGui::Spacing();
	WordsPanel();
}

void SoundsPanel() {
	Voice& v = s_proj.traits.voice;
	Heading("Other sounds");
	Hint("A WAV of your own in place of the game's, or as the game has it.");
	const float half = std::floor(ImGui::GetContentRegionAvail().x / 2), x = ImGui::GetCursorPosX();
	int n = 0;
	float names = 52;
	for (auto& [key, name] : BreedTraits::soundKinds())
		names = UiLanguage::room(names, {name});
	const int across = half < (UiLanguage::current() == "en" ? 205 : names + 8 + ButtonWidth("Choose...") + UiLanguage::room(0, {"the game's"})) ? 1 : 2;
	for (auto& [key, name] : BreedTraits::soundKinds()) {
		// (two to a row, where there is room for their buttons)
		const float from = x + (n % across) * half;
		if (n++ % across)
			ImGui::SameLine(from);
		ImGui::PushID(key);
		fs::path got;
		if (TakeFile(std::string("sound-") + key, got)) {
			if (!BreedTraits::isWav(ReadBytes(got)))
				s_message = got.filename().string() + " is not a WAV sound (or is larger than 8 MB).";
			else if (const std::string f = TakeIn(got, key, ".wav"); !f.empty()) {
				Change();
				v.sounds[key] = f;
				ChangedText();
			}
		}
		const auto it = v.sounds.find(key);
		const bool own = it != v.sounds.end() && !it->second.empty();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(name);
		ImGui::SameLine(from + names);
		if (ImGui::SmallButton("Choose..."))
			AskForFile(std::string("sound-") + key, "WAV sounds", "wav");
		ImGui::SameLine();
		if (own) {
			if (ImGui::SmallButton("Play"))
				get_audio_backend()->play_clip(OwnFiles() / it->second);
			ImGui::SameLine();
			if (ImGui::SmallButton("x")) {
				Change();
				v.sounds.erase(key);
				ChangedText();
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Take it away: the game's again.");
		} else
			ImGui::TextDisabled("the game's");
		ImGui::PopID();
	}
}

} // namespace

void VoiceTab() {
	ImGui::Spacing();
	const float w = ImGui::GetContentRegionAvail().x;
	auto hearSoundsTongue = [] {
		HearPanel();
		ImGui::Spacing();
		ImGui::Separator();
		SoundsPanel();
		ImGui::Spacing();
		ImGui::Separator();
		TonguePanel();
	};
	if (w < 720) { // (one column)
		BeginPanel("voice-all", ImVec2(0, 0), ImGuiChildFlags_Borders);
		hearSoundsTongue();
		ImGui::Spacing();
		ImGui::Separator();
		AgesPanel();
		ImGui::EndChild();
		return;
	}
	const float ages = UiLanguage::current() == "en" ? 410.f : UiLanguage::room(84, AGES, 16) + 150 + 110 + 8 + ButtonWidth("Play") + 40;
	BeginPanel("voice-left", ImVec2(std::max(ages, w * 0.34f), 0), ImGuiChildFlags_Borders);
	AgesPanel();
	ImGui::EndChild();
	ImGui::SameLine();
	if (w < 1130) { // (two)
		BeginPanel("voice-right", ImVec2(0, 0), ImGuiChildFlags_Borders);
		hearSoundsTongue();
		ImGui::EndChild();
		return;
	}
	ImGui::BeginGroup();
	const float rest = ImGui::GetContentRegionAvail().x, top = ImGui::GetTextLineHeightWithSpacing() * 3 + ImGui::GetFrameHeightWithSpacing() * 4 + 18;
	BeginPanel("voice-hear", ImVec2(std::min(rest * 0.48f, rest - 490), top), ImGuiChildFlags_Borders);
	HearPanel();
	ImGui::EndChild();
	ImGui::SameLine();
	BeginPanel("voice-sounds", ImVec2(0, top), ImGuiChildFlags_Borders);
	SoundsPanel();
	ImGui::EndChild();
	BeginPanel("voice-tongue", ImVec2(0, 0), ImGuiChildFlags_Borders);
	TonguePanel();
	ImGui::EndChild();
	ImGui::EndGroup();
}

Bytes ProjectFile(const std::string& name) {
	const std::string plain = fs::path(name).filename().string();
	return plain.empty() ? Bytes() : ReadBytes(OwnFiles() / plain);
}

} // namespace Openc2eImgui::Builder
