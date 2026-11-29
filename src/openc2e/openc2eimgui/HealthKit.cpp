// The Health Kit (Creatures 2): Fitness, Mind, Drives and Doctor pages, in
// the kits' own style (owner, 2026-11-12: not C2's panel art).
// "Brain" in C2 showed lobe activity; our creatures run their own mind, so
// that page is "Mind" here.

#include "ImGuiUtils.h"
#include "C2EyeView.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "CobManager.h"
#include "PathResolver.h"
#include "common/Ascii.h"
#include "creatures/CreatureMind.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "creatures/Disease.h"
#include "creatures/Lightning.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Kinds.h"
#include "Agent.h"
#include "World.h"
#include "Engine.h"
#include "AgentHelpers.h"
#include "Catalogue.h"
#include "PointerAgent.h"
#include "SpritePart.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "fileformats/c2cobfile.h"
#include "common/backend/Backend.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <imgui.h>

using namespace ImGuiUtils;
namespace fs = std::filesystem;

namespace Openc2eImgui {

// ---- readings (our own; C2 showed a pulse and a body temperature) ----------

// beats a minute: resting 60, up with adrenaline (172) and exertion
// (Tiredness rising), down in sleep
static int pulseOf(c2Creature* c) {
	if (!c->isAlive())
		return 0;
	float bpm = 60 + c->getChemical(172) * 0.35f + c->getDrive(5) * 0.05f;
	if (c->isAsleep())
		bpm -= 12;
	return std::clamp((int)std::lround(bpm), 30, 199);
}

// degrees C: 37 normal, warmer with Hotness and fever toxin (235), cooler
// with Coldness
static float temperatureOf(c2Creature* c) {
	float t = 37.0f + (c->getDrive(4) - c->getDrive(3)) / 255.0f * 3.0f + c->getChemical(235) / 255.0f * 3.0f;
	return std::clamp(t, 30.0f, 43.0f);
}

// recent readings of the selected creature, sampled while the page shows
// (one every 3 s, the last 40: two minutes), for the tiles' trend lines
struct Trend {
	Agent* who = nullptr;
	double last = -1e9;
	std::vector<float> temp, pulse;
};
static Trend s_trend;

static void sampleTrend(Agent* a, float t, int bpm) {
	if (s_trend.who != a)
		s_trend = Trend{a};
	double now = ImGui::GetTime();
	if (now - s_trend.last < 3.0)
		return;
	s_trend.last = now;
	s_trend.temp.push_back(t);
	s_trend.pulse.push_back((float)bpm);
	for (auto* v : {&s_trend.temp, &s_trend.pulse})
		if (v->size() > 40)
			v->erase(v->begin());
}

static std::string organName(c2Creature* c, int i) {
	auto& organs = c->getOrgans();
	if (i < 0 || i >= (int)organs.size())
		return "an organ";
	if (const KitGeneNote* note = KitNoteFor(organs[i]->getGene()); note && !note->caption.empty())
		return note->caption;
	return fmt::format("Organ {}", i + 1);
}

static float organHealth(c2Creature* c, int i) {
	auto& o = c->getOrgans()[i];
	float start = o->getInitialLifeforce();
	return start > 0 ? std::clamp(o->getShortTermLifeforce() / start, 0.0f, 1.0f) : 1.0f;
}

static void FitnessPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	Agent* a = KitCreatureAgent();
	const float W = 540;
	if (!c->isAlive())
		KitNoteColored(ImVec4(1, 0.5f, 0.5f, 1), "This creature has died.");

	// overall: its weakest organ (what failing kills it; the status bar
	// shows the same)
	int damaged = 0, weakest = -1;
	float avg = 1;
	float h = KitOrganHealth(c, &damaged, &avg, &weakest);
	std::string weakName = organName(c, weakest);
	KitHeading("Overall health");
	KitBar(h, fmt::format("{:.0f}%", h * 100).c_str(), W);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%d organs, %.0f%% on average; %d under 75%%", (int)c->getOrgans().size(), avg * 100, damaged);
	std::string lower = weakName;
	for (auto& ch : lower)
		ch = (char)std::tolower((unsigned char)ch);
	if (h >= 0.9f)
		KitNote("Healthy. Its weakest organ, %s, is at %.0f%%.", weakName.c_str(), h * 100);
	else if (lower.find("arrow") != std::string::npos)
		KitNote("Held back by its weakest organ, %s: the ageing clock, which wears down with age in every creature. Nothing to treat.", weakName.c_str());
	else if (h < 0.4f)
		KitNoteColored(ImVec4(1, 0.6f, 0.5f, 1), "Held back by its weakest organ, %s, which is failing. The Doctor page's medicines may help.", weakName.c_str());
	else
		KitNote("Held back by its weakest organ, %s.", weakName.c_str());

	// the readings
	float t = temperatureOf(c);
	int bpm = pulseOf(c);
	sampleTrend(a, t, bpm);
	ImGui::Spacing();
	const float tw = (W - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
	const char* feel = t >= 38.5f ? "fever" : t >= 37.8f ? "warm" : t <= 35.5f ? "chilled" : "normal";
	ImU32 good = IM_COL32(110, 210, 110, 255), warn = IM_COL32(240, 175, 70, 255);
	bool f = KitFahrenheit();
	KitStatTile("temp", "Body temperature", fmt::format("{:.1f}", f ? t * 9 / 5 + 32 : t), f ? "\xc2\xb0""F" : "\xc2\xb0""C", feel, std::string(feel) == "normal" ? good : warn, tw, &s_trend.temp);
	if (ImGui::IsItemClicked())
		KitToggleFahrenheit();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("37 \xc2\xb0""C is normal. Click for %s.\nThe line: the last two minutes with this page open.", f ? "Celsius" : "Fahrenheit");
	ImGui::SameLine();
	const char* beat = !c->isAlive() ? "none" : c->isAsleep() ? "asleep" : bpm > 100 ? "racing" : bpm > 75 ? "quickened" : "resting";
	KitStatTile("pulse", "Pulse", c->isAlive() ? fmt::format("{}", bpm) : "-", "bpm", beat, bpm > 100 ? warn : good, tw, &s_trend.pulse);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Beats a minute: about 60 at rest, faster with fright or effort, slower asleep.\nThe line: the last two minutes with this page open.");
	ImGui::SameLine();
	{
		static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
		int st = (int)c->getStage();
		monikerData* m = KitRecordsOf(a);
		std::string age = m ? KitAgeText(KitAgeTicks(*m), false) : std::string();
		KitStatTile("stage", "Life stage", st >= 0 && st < 7 ? stages[st] : "?", "", age.c_str(), IM_COL32(170, 200, 240, 255), tw);
	}

	// illness (Disease.h; owner, 2026-11-21): what it has, how far its
	// antibodies have come, what it is immune to, or what a grendel carries
	if (c->isAlive() && world.history && !Disease::strains().empty()) {
		std::string mon = world.history->findMoniker(c->getGenome());
		KitHeading("Illness");
		auto ill = Disease::illnessesOf(mon);
		if (a->genus == 2) {
			if (const Disease::Strain* s = Disease::strain(Disease::carriedBy(mon)))
				KitNote("Carries %s, which it spreads wherever it goes. Grendels do not fall ill from it.", s->name().c_str());
			else
				KitNote("Carries no germs.");
		} else if (ill.empty())
			KitNote("Not ill.");
		for (auto& i : ill) {
			const Disease::Strain* s = Disease::strain(i.strain);
			if (!s)
				continue;
			unsigned int ticks = world.worldtickcount >= i.since ? world.worldtickcount - i.since : 0;
			std::string howLong = KitAgeText(ticks, false);
			KitNoteColored(ImVec4(1, 0.75f, 0.45f, 1), "Ill with %s for %s.", s->name().c_str(), howLong.c_str());
			float ab = c->getChemical((unsigned char)(240 + s->antigen)) / 90.0f;
			KitBar(std::min(1.0f, ab), fmt::format("antibodies {:.0f}%", std::min(1.0f, ab) * 100).c_str(), W);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Its body makes antibody %d against the germs' antigen; at 100%% the illness is over.\nWarmth, food and vitamin C help it along.", s->antigen);
		}
		if (a->genus != 2) {
			std::string immune;
			for (auto& s : Disease::strains())
				if (c->getChemical((unsigned char)(240 + s.antigen)) >= 60)
					immune += (immune.empty() ? "" : ", ") + s.name();
			if (!immune.empty())
				KitNote("Immune for now to %s.", immune.c_str());
		}
	}

	// the weakest organs
	KitHeading("Weakest organs");
	auto& organs = c->getOrgans();
	std::vector<std::pair<float, int>> order;
	for (int i = 0; i < (int)organs.size(); i++)
		if (organs[i]->getInitialLifeforce() > 0)
			order.push_back({organHealth(c, i), i});
	std::sort(order.begin(), order.end());
	if (ImGui::BeginTable("weakest", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit, ImVec2(W, 0))) {
		ImGui::TableSetupColumn("Organ", ImGuiTableColumnFlags_WidthFixed, W - 250);
		ImGui::TableSetupColumn("Health", ImGuiTableColumnFlags_WidthFixed, 240);
		ImGui::TableHeadersRow();
		for (size_t k = 0; k < order.size() && k < 5; k++) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", organName(c, order[k].second).c_str());
			ImGui::TableNextColumn();
			KitBar(order[k].first, fmt::format("{:.0f}%", order[k].first * 100).c_str(), 236);
		}
		ImGui::EndTable();
	}
	ImGui::Spacing();
	if (ImGui::Button(fmt::format("All {} organs in the Science Kit", (int)organs.size()).c_str()))
		OpenC2KitAt("science", "Physical");
}

// ---- Mind ------------------------------------------------------------------------

static void MindPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	const float W = 540;

	KitHeading("Doing now");
	KitBeginCard("doing", ImVec2(W, 0));
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 24);
	ImGui::TextUnformatted(DescribeCreatureActivity(KitCreatureAgent()).c_str());
	ImGui::PopTextWrapPos();
	KitEndCard();

	// what it wants most: the three strongest drives
	KitHeading("Strongest needs");
	const auto& names = KitChemicalNames();
	std::vector<std::pair<int, int>> d;
	for (int i = 0; i < 17; i++)
		d.push_back({c->getDrive(i), i});
	std::sort(d.rbegin(), d.rend());
	for (int k = 0; k < 3; k++) {
		std::string n = names.size() > (size_t)(d[k].second + 1) ? names[d[k].second + 1] : fmt::format("Drive {}", d[k].second);
		KitBar(d[k].first / 255.0f, n.c_str(), W, true);
	}
	KitNote("All its needs are on the Drives page.");
	ImGui::Spacing();

	if (c->getMind()) {
		if (ImGui::Button("Open the Mind Kit"))
			OpenC2Kit("mind");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Its feelings, choices, lessons, memories and mood");
	} else
		KitNote("This creature runs the original brain.");
}

// ---- Drives ----------------------------------------------------------------------

static void DrivesPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	const auto& names = KitChemicalNames();
	int top = 0;
	for (int i = 1; i < 17; i++)
		if (c->getDrive(i) > c->getDrive(top))
			top = i;
	if (ImGui::BeginTable("drives", 2, ImGuiTableFlags_SizingFixedFit)) {
		for (int i = 0; i < 17; i++) {
			ImGui::TableNextColumn();
			std::string n = names.size() > (size_t)(i + 1) ? names[i + 1] : fmt::format("Drive {}", i);
			if (i == top && c->getDrive(i) > 40)
				n += "  <";
			KitBar(c->getDrive(i) / 255.0f, n.c_str(), 192, true);
		}
		ImGui::EndTable();
	}
	KitNote("The longer and redder the bar, the stronger the need.");
}

// ---- Doctor ----------------------------------------------------------------------

static void DoctorPage() {
	KitCobShelf("Medicine", "Click a medicine to see what it is.", "{} added. Encourage your creature to take it.");
}

// ---- Analyse ---------------------------------------------------------------------

// Any object's effects on creatures, read from its own scripts: the
// chemicals each of its stimuli gives (owner, 2026-11-29: "a reading for
// anything in the world"). The object is chosen by clicking it in the
// world, or is the one the hand holds.
static AgentRef s_analysed;
static bool s_choosing = false;

static const char* analyseEventName(int event) {
	switch (event) {
		case 12: return "When eaten";
		case 1: return "When pushed";
		case 2: return "When pulled";
		case 3: return "When hit";
		case 4: return "When picked up";
		case 5: return "When dropped";
		case 9: return "As time passes";
		case -1: return "When added to the world";
		case 0: return "When it stops";
		case 6: return "When it bumps into something";
		default: return "At other times";
	}
}

static std::string analyseWho(char how, int event) {
	switch (how) {
		case 's': return "every creature that hears it";
		case 'g': return "every creature that sees it";
		case 't': return "every creature touching it";
		default:
			return event == 12 ? "the creature that eats it" : event == 1 ? "the creature that pushes it" : event == 2 ? "the creature that pulls it" : event == 3 ? "the creature that hits it" : "one creature";
	}
}

enum class ChemKind { Food, Poison, Medicine, Drive, Other };

static std::string chemName(int chem);

static ChemKind chemKind(int chem) {
	// (the "... Decrease" chemicals ease a drive at once: Hunger Decrease)
	if (chemName(chem).find("Decrease") != std::string::npos)
		return ChemKind::Drive;
	if (chem == 140 || chem == 141 || chem == 143 || chem == 144 || chem == 145 || (chem >= 234 && chem <= 239))
		return ChemKind::Poison;
	for (auto& [group, members] : KitChemicalGroups())
		if (std::find(members.begin(), members.end(), chem) != members.end()) {
			if (group == "Digestive")
				return ChemKind::Food;
			if (group == "Medicinal" || group == "Immune")
				return ChemKind::Medicine;
			if (group == "Drives")
				return ChemKind::Drive;
		}
	return ChemKind::Other;
}

static ImU32 chemColor(ChemKind k) {
	switch (k) {
		case ChemKind::Food: return IM_COL32(110, 200, 90, 255);
		case ChemKind::Poison: return IM_COL32(230, 80, 60, 255);
		case ChemKind::Medicine: return IM_COL32(90, 170, 240, 255);
		case ChemKind::Drive: return IM_COL32(240, 190, 70, 255);
		default: return IM_COL32(160, 160, 175, 255);
	}
}

static const char* chemKindWord(ChemKind k) {
	switch (k) {
		case ChemKind::Food: return "nourishment";
		case ChemKind::Poison: return "poison";
		case ChemKind::Medicine: return "medicine or immune system";
		case ChemKind::Drive: return "a need (eased or raised)";
		default: return "body chemistry";
	}
}

static std::string chemName(int chem) {
	auto& names = KitChemicalNames();
	if (chem >= 0 && (size_t)chem < names.size() && !names[chem].empty())
		return names[chem];
	return fmt::format("Chemical {}", chem);
}

static std::string analyseName(Agent* a) {
	std::string name = catalogue.getAgentName(a->family, a->genus, a->species);
	if (name.empty() && a->category >= 0)
		name = KitCategoryNoun(a->category);
	if (name.empty())
		name = "Something";
	if (!name.empty())
		name[0] = (char)toupper((unsigned char)name[0]);
	return name;
}

// the object's picture as it looks now
static void analysePicture(Agent* a, float box) {
	static std::map<std::pair<const creaturesImage*, unsigned int>, Texture> cache;
	auto* sp = dynamic_cast<SpritePart*>(a->part(0));
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(box, box), IM_COL32(20, 22, 28, 255), 4);
	if (sp && sp->getSprite()) {
		auto key = std::make_pair(sp->getSprite().get(), sp->getCurrentSprite());
		Texture& t = cache[key];
		if (!t && key.second < sp->getSprite()->numframes())
			t = get_backend()->createTextureFromImage(sp->getSprite()->getImageForFrame(key.second));
		if (t) {
			float sc = std::min({(box - 8) / t.width, (box - 8) / t.height, 4.0f}); // (small things, a seed, shown larger)
			ImVec2 sz(t.width * sc, t.height * sc);
			ImVec2 at = p + ImVec2((box - sz.x) / 2, (box - sz.y) / 2);
			ImGui::GetWindowDrawList()->AddImage(t.as<ImTextureID>(), at, at + sz);
		}
	}
	ImGui::Dummy(ImVec2(box, box));
}

// the chemicals each event's stimuli give, as headed sections of bars (the
// Analyse page; the Doctor's and Breeder's shelves, from a COB's scripts)
void KitChemicalReadings(const std::vector<std::pair<int, ScriptStimulus>>& readings) {
	struct Line {
		int event;
		ScriptStimulus st;
	};
	std::vector<Line> lines;
	for (auto& [event, st] : readings) {
		if (st.n == 0 && !st.varies)
			continue;
		// (the same gift twice, say at two stages of a fruit, shown once)
		bool same = false;
		for (auto& l : lines)
			same = same || (l.event == event && l.st.how == st.how && (l.st.pose >= 0) == (st.pose >= 0) && l.st.conditional == st.conditional &&
							   l.st.n == st.n && l.st.varies == st.varies && std::equal(st.chem, st.chem + st.n, l.st.chem) && std::equal(st.amount, st.amount + st.n, l.st.amount));
		if (!same)
			lines.push_back({event, st});
	}
	// by event, in the order of what is done to it
	auto rank = [](int e) { static const int order[] = {-1, 12, 1, 2, 3, 4, 5, 9}; for (int i = 0; i < 8; i++) if (order[i] == e) return i; return 8 + e; };
	std::stable_sort(lines.begin(), lines.end(), [&](const Line& x, const Line& y) { return rank(x.event) < rank(y.event); });
	const float barW = 150, nameW = 170;
	int shownEvent = -1;
	for (auto& l : lines) {
		if (l.event != shownEvent) {
			shownEvent = l.event;
			KitHeading(analyseEventName(l.event));
		}
		// (the heading says what was done; a line only when the stimulus
		// reaches others, or is given only sometimes; owner, 2026-11-29)
		std::string note;
		if (l.st.how != 'w')
			note = "To " + analyseWho(l.st.how, l.event);
		const char* when = l.st.pose >= 0 ? "only at some stages" : l.st.conditional ? "sometimes" : nullptr;
		if (when)
			note += note.empty() ? std::string(when) : std::string(", ") + when;
		if (!note.empty()) {
			note[0] = (char)toupper((unsigned char)note[0]);
			ImGui::TextDisabled("%s", note.c_str());
			if (ImGui::IsItemHovered() && when)
				ImGuiUtils::SetTooltip(l.st.pose >= 0 ? "Given only while it looks a certain way (fresh, ripe or full, for example)" : "Given only when something else is true (its script decides)");
		}
		for (int k = 0; k < l.st.n; k++) {
			int chem = l.st.chem[k], amount = l.st.amount[k];
			ChemKind kind = chemKind(chem);
			ImGui::Dummy(ImVec2(8, 1));
			ImGui::SameLine(0, 0);
			ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::TextUnformatted(chemName(chem).c_str());
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s (chemical %d)", chemKindWord(kind), chem);
			ImGui::SameLine(8 + nameW);
			ImVec2 b = ImGui::GetCursorScreenPos();
			float h = ImGui::GetTextLineHeight();
			ImDrawList* dl = ImGui::GetWindowDrawList();
			dl->AddRectFilled(b + ImVec2(0, 2), b + ImVec2(barW, h - 1), ImGui::GetColorU32(ImGuiCol_FrameBg), 2);
			dl->AddRectFilled(b + ImVec2(0, 2), b + ImVec2(std::max(2.0f, barW * std::min(255, amount) / 255.0f), h - 1), chemColor(kind), 2);
			ImGui::Dummy(ImVec2(barW, h));
			ImGui::SameLine();
			ImGui::Text("+%d", amount);
			(void)p;
		}
		if (l.st.varies)
			ImGui::TextDisabled("  and more, which varies");
	}
}

static void AnalysePage() {
	// (developer aid: OPENC2E_ANALYSE="F G S" analyses the first object of
	// that kind; "choose" starts choosing, for pictures of it)
	static bool choosingAsked = false;
	if (const char* want = devenv("OPENC2E_ANALYSE"); want && std::string(want) == "choose" && !choosingAsked) {
		choosingAsked = true;
		s_choosing = true;
		PointerAgent::pickNext = [](Agent* a) {
			s_choosing = false;
			if (a && !dynamic_cast<CreatureAgent*>(a))
				s_analysed = a->shared_from_this();
		};
	}
	if (const char* want = devenv("OPENC2E_ANALYSE"); want && !s_analysed) {
		int f = 0, g = 0, sp = 0;
		if (sscanf(want, "%d %d %d", &f, &g, &sp) == 3)
			for (auto& a : world.agents)
				if (a && a->family == f && a->genus == g && a->species == sp) {
					s_analysed = a;
					break;
				}
	}
	// what the hand holds is analysed at once
	if (Agent* hand = world.hand(); hand && hand->carrying && !dynamic_cast<CreatureAgent*>(hand->carrying.get()))
		s_analysed = hand->carrying;
	if (s_choosing) {
		// the object under the pointer, outlined, with its name beside the
		// pointer (the hand's place in the world, and the mouse's on screen,
		// tie the two together)
		auto* hand = dynamic_cast<PointerAgent*>(world.hand());
		if (hand && !ImGui::GetIO().WantCaptureMouse) {
			int px = hand->pointerX(), py = hand->pointerY();
			Agent* under = world.agentAt(px, py, true);
			if (under && under != hand && !dynamic_cast<CreatureAgent*>(under)) {
				ImVec2 m = ImGui::GetMousePos();
				float sc = engine.zoom / std::max(0.01f, ImGui::GetIO().DisplayFramebufferScale.x);
				ImVec2 a0(m.x + (under->x - px) * sc, m.y + (under->y - py) * sc);
				ImVec2 a1(a0.x + under->getWidth() * sc, a0.y + under->getHeight() * sc);
				ImDrawList* fg = ImGui::GetForegroundDrawList();
				fg->AddRect(a0 - ImVec2(3, 3), a1 + ImVec2(3, 3), IM_COL32(0, 0, 0, 160), 4, 0, 4);
				fg->AddRect(a0 - ImVec2(3, 3), a1 + ImVec2(3, 3), IM_COL32(255, 214, 102, 255), 4, 0, 2);
				ImGui::BeginTooltip();
				ImGui::TextUnformatted(analyseName(under).c_str());
				ImGui::TextDisabled("Click to analyse it");
				ImGui::EndTooltip();
			}
		}
	}
	// one button, lit while choosing (a second click stops); owner, 2026-11-29
	const bool wasChoosing = s_choosing;
	if (wasChoosing)
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
	if (ImGui::Button("Choose an object")) {
		if (s_choosing) {
			s_choosing = false;
			PointerAgent::pickNext = nullptr;
		} else {
			s_choosing = true;
			PointerAgent::pickNext = [](Agent* a) {
				s_choosing = false;
				if (a && !dynamic_cast<CreatureAgent*>(a))
					s_analysed = a->shared_from_this();
			};
		}
	}
	if (wasChoosing)
		ImGui::PopStyleColor();
	ImGui::SameLine();
	if (wasChoosing)
		ImGui::TextColored(ImVec4(1, 0.85f, 0.4f, 1), "click an object in the world");
	else
		ImGui::TextDisabled("or pick one up with the hand.");
	ImGui::Spacing();
	Agent* a = s_analysed.get();
	if (!a) {
		ImGui::Dummy(ImVec2(420, 20));
		KitNote("Choose any object to see what it does to creatures: what eating it gives them, and what pushing, pulling or hitting it does.");
		ImGui::Dummy(ImVec2(420, 20));
		return;
	}

	// the object, and a one-line verdict
	struct Line {
		int event;
		ScriptStimulus st;
	};
	std::vector<Line> lines;
	for (int event : {12, 1, 2, 3, 4, 5, 9})
		for (auto& st : scriptStimuli(a, (unsigned short)event))
			if (st.n > 0 || st.varies)
				lines.push_back({event, st});
	int food = 0, poison = 0, medicine = 0;
	std::vector<std::string> poisons;
	for (auto& l : lines)
		for (int k = 0; k < l.st.n; k++) {
			ChemKind kind = chemKind(l.st.chem[k]);
			if (kind == ChemKind::Food && l.event == 12)
				food = std::max(food, l.st.amount[k]);
			if (kind == ChemKind::Poison) {
				poison += l.st.amount[k];
				std::string n = chemName(l.st.chem[k]);
				if (std::find(poisons.begin(), poisons.end(), n) == poisons.end())
					poisons.push_back(n);
			}
			if (kind == ChemKind::Medicine)
				medicine += l.st.amount[k];
		}

	analysePicture(a, 72);
	ImGui::SameLine();
	ImGui::BeginGroup();
	ImGui::TextUnformatted(analyseName(a).c_str());
	{
		std::string kind = a->category >= 0 ? KitCategoryNoun(a->category) : std::string();
		if (!kind.empty() && to_ascii_lowercase(kind) != to_ascii_lowercase(analyseName(a)))
			ImGui::TextDisabled("%s", kind.c_str());
	}
	ImGui::Spacing();
	auto chip = [](const char* text, ImU32 col) {
		ImVec2 ts = ImGui::CalcTextSize(text);
		ImVec2 p = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(ts.x + 12, ts.y + 4), col, 3);
		ImGui::GetWindowDrawList()->AddText(p + ImVec2(6, 2), IM_COL32(15, 15, 20, 255), text);
		ImGui::Dummy(ImVec2(ts.x + 12, ts.y + 4));
		ImGui::SameLine(0, 6);
	};
	if (poison > 0)
		chip("Poisonous", chemColor(ChemKind::Poison));
	if (food > 0)
		chip(food >= 120 ? "Very filling" : food >= 50 ? "Food" : "A little food", chemColor(ChemKind::Food));
	if (medicine > 0)
		chip("Medicine", chemColor(ChemKind::Medicine));
	if (lines.empty())
		chip("No effect on creatures", IM_COL32(150, 150, 160, 255));
	ImGui::NewLine();
	ImGui::EndGroup();
	if (!poisons.empty()) {
		std::string list;
		for (size_t i = 0; i < poisons.size(); i++)
			list += (i ? (i + 1 == poisons.size() ? " and " : ", ") : "") + poisons[i];
		KitNoteColored(ImVec4(1, 0.55f, 0.45f, 1), "Gives %s.", list.c_str());
	}

	// each script's stimuli, by what is done to it
	std::vector<std::pair<int, ScriptStimulus>> readings;
	for (auto& l : lines)
		readings.push_back({l.event, l.st});
	KitChemicalReadings(readings);
}

void DrawHealthKit() {
	KitCreatureHeader();
	// what lightning has done to it, by name, and nothing at all until it has
	// (owner, 2026-11-26: "I want it to be a surprise"; Lightning.h); resting
	// the pointer on a name says what it does (owner, 2026-11-26)
	if (Agent* a = KitCreatureAgent()) {
		std::vector<std::string> names = Lightning::statusOf(a);
		if (!names.empty()) {
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 214, 102, 255));
			float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			for (size_t i = 0; i < names.size(); i++) {
				std::string label = names[i] + (i + 1 < names.size() ? "," : "");
				if (i > 0) {
					ImGui::SameLine();
					// (to the next line when it would not fit)
					if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(label.c_str()).x > right)
						ImGui::NewLine();
				}
				ImGui::TextUnformatted(label.c_str());
				if (ImGui::IsItemHovered()) {
					std::string what = Lightning::describe(names[i]);
					if (!what.empty()) {
						ImGui::PopStyleColor();
						ImGui::BeginTooltip();
						ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
						ImGui::TextUnformatted(what.c_str());
						ImGui::PopTextWrapPos();
						ImGui::EndTooltip();
						ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 214, 102, 255));
					}
				}
			}
			ImGui::PopStyleColor();
		}
	}
	// what its kind is and means (Kinds.h; owner, 2026-11-26): grendels and
	// ettins by name, the details on the pointer; and a norn that has learned
	// to be wary of grendels
	if (Agent* a = KitCreatureAgent()) {
		CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a);
		oldCreature* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		std::vector<std::string> traits = Kinds::traits(oc);
		std::string name = Kinds::kindName(oc);
		if (name.empty() && !traits.empty())
			name = "Wary of grendels";
		if (!name.empty()) {
			ImGui::TextDisabled("%s", name.c_str());
			if (ImGui::IsItemHovered() && !traits.empty()) {
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
				for (auto& t : traits)
					ImGui::BulletText("%s", t.c_str());
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
		}
	}
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Fitness")) {
			FitnessPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Mind")) {
			MindPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Drives")) {
			DrivesPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Doctor")) {
			DoctorPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Analyse")) {
			AnalysePage();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
