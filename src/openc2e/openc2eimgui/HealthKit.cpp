// The Health Kit (Creatures 2): Fitness, Drives and Doctor pages, in the
// kits' own style (owner, 2026-11-12: not C2's panel art). C2's "Brain"
// page has no tab here: what the mind is doing is the Mind Kit's, and the
// needs are on Drives (owner, 2026-12-01). Analyse is the Ecology Kit's.

#include "ImGuiUtils.h"
#include "C2EyeView.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "Cues.h"
#include "CobManager.h"
#include "PathResolver.h"
#include "common/Ascii.h"
#include "creatures/CoatEffects.h"
#include "creatures/Inbreeding.h"
#include "creatures/Collective.h"
#include "creatures/HiveQueen.h"
#include "creatures/CreatureMind.h"
#include "creatures/Nursing.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"
#include "creatures/Dancing.h"
#include "creatures/Disease.h"
#include "creatures/Lightning.h"
#include "creatures/Assimilation.h"
#include "creatures/Experiments.h"
#include "creatures/Recipes.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Kinds.h"
#include "creatures/Pigment.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Temperament.h"
#include "creatures/BrainOrgan.h"
#include "Weather.h"
#include "Breeds.h"
#include "creatures/Heredity.h"
#include "FlightMenu.h"
#include "creatures/BreedSlots.h"
#include "creatures/Quirks.h"
#include "Agent.h"
#include "World.h"
#include "Engine.h"
#include "AgentHelpers.h"
#include "Catalogue.h"
#include "PointerAgent.h"
#include "SpritePart.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/c2cobfile.h"
#include "common/backend/Backend.h"
#include "Climate.h"
#include "creatures/Warmth.h"
#include "UiLanguage.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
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

// ---- the illness card ------------------------------------------------------------

static std::string chemNamed(int chem) {
	const auto& names = KitChemicalNames();
	return chem >= 0 && chem < (int)names.size() ? names[chem] : fmt::format("chemical {}", chem);
}

static std::string listOf(const std::vector<std::string>& items) {
	std::string out;
	for (size_t i = 0; i < items.size(); i++)
		out += (i == 0 ? "" : i + 1 < items.size() ? ", " : items.size() > 2 ? ", and " : " and ") + items[i];
	return out;
}

// Under each illness (owner, 2026-12-02, from a player's stream: "Strain B"
// explained nothing, and the antibody's number was only in a hover): how it
// works, so the player can work out a medicine from the Doctor page and the
// Ecology Kit's Analyse readings. It never names a cure. What the body does
// is read from the creature's own genes (Disease::defenceAgainst), so the
// card is right for any breed; the symptom is what the germ itself makes.
static void IllnessCard(c2Creature* c, const Disease::Strain& s, const Disease::Illness& ill, float W) {
	const int antigen = 248 + s.antigen, antibody = 240 + s.antigen;
	Disease::Defence d;
	if (auto g = c->getGenome())
		d = Disease::defenceAgainst(*g, s.antigen);
	std::string longest = KitAgeText(Disease::longestIllnessTicks());
	// the chemicals it names, with where the Science Kit lists them
	std::vector<int> named = {s.toxin, antigen, antibody};
	for (int ch : d.alsoMakes)
		named.push_back(ch);
	for (int ch : d.quickens)
		named.push_back(ch);
	for (int ch : d.slows)
		named.push_back(ch);

	std::string symptom = Disease::symptomOf(s);
	symptom[0] = (char)std::toupper((unsigned char)symptom[0]);
	std::string body = fmt::format("{}, from {}, which the germs make.", symptom, chemNamed(s.toxin));
	std::vector<std::string> also;
	for (int ch : d.alsoMakes)
		if (ch != s.toxin)
			also.push_back(chemNamed(ch));
	if (!also.empty())
		body += fmt::format(" Fighting them makes {} as well{}.", listOf(also), std::find(d.alsoMakes.begin(), d.alsoMakes.end(), 235) != d.alsoMakes.end() && s.toxin != 235 ? ", so the creature may run warm" : "");

	std::string germ = d.antibody ? fmt::format("{}, fought by {}. It is over when {} reaches {}, the full bar above, or after {} at most.", chemNamed(antigen), chemNamed(antibody), chemNamed(antibody), Disease::antibodyToRecover(), longest)
								  : fmt::format("{}. This creature's genes make no {}, so only time ends it: {} at most.", chemNamed(antigen), chemNamed(antibody), longest);

	std::string recovery;
	if (d.antibody) {
		std::vector<std::string> fast, slow;
		for (int ch : d.quickens)
			fast.push_back(chemNamed(ch));
		for (int ch : d.slows)
			slow.push_back(chemNamed(ch));
		if (!fast.empty())
			recovery = fmt::format("Their body makes {} faster with {} in their blood. ", chemNamed(antibody), listOf(fast));
		if (!slow.empty())
			recovery += fmt::format("{} slow{} it. ", listOf(slow), slow.size() == 1 ? "s" : "");
		recovery += "None is made while they are out of energy, so keep them fed.";
	}

	ImGui::PushID(ill.strain);
	KitBeginCard("illness card", ImVec2(W, 0));
	if (ImGui::BeginTable("card", 2, ImGuiTableFlags_SizingFixedFit)) {
		const float whatW = UiLanguage::room(74, {"Symptom", "Germ", "Recovery"}, 2);
		ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthFixed, whatW);
		ImGui::TableSetupColumn("text", ImGuiTableColumnFlags_WidthFixed, W - whatW - 40);
		auto row = [](const char* label, const std::string& text) {
			if (text.empty())
				return;
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1), "%s", label);
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", text.c_str());
		};
		row("Symptom", body);
		row("Germ", germ);
		row("Recovery", recovery);
		ImGui::EndTable();
	}
	KitEndCard();
	if (ImGui::IsItemHovered()) {
		std::vector<std::string> where;
		std::vector<int> seen;
		for (int ch : named) {
			if (std::find(seen.begin(), seen.end(), ch) != seen.end())
				continue;
			seen.push_back(ch);
			std::string groups = KitChemicalGroupsOf(ch);
			where.push_back(groups.empty() ? chemNamed(ch) : fmt::format("{} (under {})", chemNamed(ch), groups));
		}
		ImGuiUtils::SetTooltip("In the Science Kit's Biochemistry and Syringe: %s.\nThe Doctor page and the Ecology Kit's Analyse page show what each thing gives.", listOf(where).c_str());
	}
	ImGui::PopID();
}

static void FitnessPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	Agent* a = KitCreatureAgent();
	const float W = 540;
	if (!c->isAlive())
		KitNoteColored(ImVec4(1, 0.5f, 0.5f, 1), "This creature has died.");

	// overall: all its organs together, and what ails it now (the status bar
	// and the Observation Kit show the same), then the weakest organ, as one
	// that fails kills it
	const KitHealth h = KitHealthOf(c);
	std::string weakName = organName(c, h.weakest);
	const bool why = KitSection("Overall health"); // (folded: the bar alone)
	KitBar(h.overall, fmt::format("{:.0f}%", h.overall * 100).c_str(), W);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("The average of all %d of their organs (%d of them under 75%%), less what ails them now:\nup to 15%% for each illness, the less the more antibodies they have, and 10%% for each need at the full.\nSex drive does not count.", (int)c->getOrgans().size(), h.damaged);
	if (why && c->isAlive()) {
		std::string sum = fmt::format("Organs: {:.0f}% on average.", h.organs * 100);
		if (h.illness >= 0.005f)
			sum += " " + fmt::format("Illness takes off {:.0f}%.", h.illness * 100);
		if (!h.full.empty()) {
			const auto& names = KitChemicalNames();
			std::vector<std::string> needs;
			for (int d : h.full)
				needs.push_back(names.size() > (size_t)(d + 1) ? names[d + 1] : fmt::format("Drive {}", d));
			sum += " " + fmt::format("Needs at the full (taking off {}%): {}.", (int)needs.size() * 10, listOf(needs));
		}
		KitNote("%s", sum.c_str());
	}
	std::string lower = weakName;
	for (auto& ch : lower)
		ch = (char)std::tolower((unsigned char)ch);
	// worn with age: old or senile, with nothing else to blame (not ill, no
	// heavy metals felt). Every organ wears with age; with the organs named
	// right (2026-12-01) the weakest in the old is the skin, which the kits
	// had called Time's arrow.
	bool aged = (int)c->getStage() >= 5 && c->getChemical(140) <= 16 &&
				!(world.history && Disease::isIll(world.history->findMoniker(c->getGenome())));
	// (or by what has worn that organ, in one not yet old)
	if (!aged && h.weakest >= 0)
		aged = c->getOrgans()[h.weakest]->mainHarm() == c2Organ::HARM_AGE;
	if (h.worst < 0.4f && h.worst < h.mends * 0.9f)
		KitNoteColored(ImVec4(1, 0.6f, 0.5f, 1), "Their weakest organ, %s, is failing, at %.0f%%; if it gives out, they die. Keep them fed and calm so it can mend, to %.0f%% at most (Help: Illness and medicine, Organs).", weakName.c_str(), h.worst * 100, h.mends * 100);
	else if (!why)
		; // (a failing organ is said all the same)
	else if (lower.find("arrow") != std::string::npos && h.worst < 0.9f)
		KitNote("Their weakest organ, %s, is at %.0f%%: the ageing clock, which wears down with age in every creature. Nothing to treat.", weakName.c_str(), h.worst * 100);
	else if (aged && h.worst < 0.9f && h.worst >= 0.1f)
		KitNote("Worn with age: their weakest organ, %s, is at %.0f%%. Every organ wears with age; that is not an illness, and nothing to treat.", weakName.c_str(), h.worst * 100);
	else if (h.worst < 0.4f) // (what it lost for good: it mends no further)
		KitNoteColored(ImVec4(1, 0.8f, 0.5f, 1), "Their weakest organ, %s, is at %.0f%%, and the harm is lasting: what is lost will not grow back. They can live with it, but if it gives out, they die, so keep them fed and well.", weakName.c_str(), h.worst * 100);
	else
		KitNote("Their weakest organ, %s, is at %.0f%%.", weakName.c_str(), h.worst * 100);

	// inherited weaknesses while they do harm (Inbreeding.h; owner,
	// 2026-12-29: "noted somewhere in the Health Kit when they are causing
	// issues"): nothing here for a creature they do not trouble
	if (c->isAlive() && KitRecordsOf(a)) {
		const std::string mon = KitRecordsOf(a)->getMonikerName();
		if (const auto all = Inbreeding::troubles(mon); !all.empty() && KitSection("Inherited trouble", "Breeding and eggs")) {
			for (auto& i : all) {
				std::string when;
				if (!i.now) {
					const unsigned int ago = world.worldtickcount - std::min(world.worldtickcount, i.tick);
					when = ago < 600 ? " (just now" : fmt::format(" ({} ago", KitAgeText(ago, false));
					when += i.times > 1 ? fmt::format(", {} times in all)", i.times) : ")";
				}
				KitNoteColored(i.now ? ImVec4(1, 0.6f, 0.5f, 1) : ImVec4(1, 0.8f, 0.5f, 1), "%s: %s%s", i.name.c_str(), i.what.c_str(), when.c_str());
			}
			KitNote("Passed down by their parents. The Body page lists the genes.");
		}
		// (CoatEffects.h; owner, 2026-12-31: only while it troubles them)
		if (const auto all = CoatEffects::troubles(mon); !all.empty() && KitSection("Coat trouble", "Breeding and eggs")) {
			for (auto& t : all)
				KitNoteColored(ImVec4(1, 0.8f, 0.5f, 1), "%s: %s", t.coat.c_str(), t.what.c_str());
			KitNote("Their coat does this to them. It passes, and never kills. The Body page says what each coat does.");
		}
		// (Warmth.h: only while it does)
		if (const std::string say = (int)c->getStage() >= 2 && (int)c->getStage() <= 4 ? Warmth::trouble(c, mon) : std::string(); !say.empty() && KitSection("The climate and their genes", "The climate")) {
			KitNoteColored(ImVec4(1, 0.8f, 0.5f, 1), "%s", say.c_str());
			KitNote("How warm they like it is in their genes. It does them no other harm, and it passes if they move somewhere that suits them.");
		}
	}

	// the readings
	float t = temperatureOf(c);
	int bpm = pulseOf(c);
	sampleTrend(a, t, bpm);
	ImGui::Spacing();
	const float tw = (W - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
	const char* feel = t >= 38.5f ? "fever" : t >= 37.8f ? "warm" : t <= 35.5f ? "chilled" : "normal";
	ImU32 good = Cues::word(Cues::Good, IM_COL32(110, 210, 110, 255)), warn = Cues::word(Cues::Bad, IM_COL32(240, 175, 70, 255));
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
		std::string age = m ? KitAgeText(KitAgeTicks(*m), true) : std::string();
		KitStatTile("stage", "Life stage", st >= 0 && st < 7 ? stages[st] : "?", "", age.c_str(), IM_COL32(170, 200, 240, 255), tw);
		if (m && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Their age in the world's days, then the time it took in play.\nA day in the world is 30 minutes of play at normal speed.");
	}

	// illness (Disease.h; owner, 2026-11-21): what it has, how far its
	// antibodies have come, what it is immune to, or what a grendel carries;
	// under each illness, its card (owner, 2026-12-02)
	if (c->isAlive() && world.history && !Disease::strains().empty() && KitSection("Illness", "Illness and medicine")) {
		std::string mon = world.history->findMoniker(c->getGenome());
		auto ill = Disease::illnessesOf(mon);
		if (a->genus == 2) {
			if (const Disease::Strain* s = Disease::strain(Disease::carriedBy(mon)))
				KitNote("Carries %s, which they spread wherever they go. Grendels do not fall ill from it.", s->name().c_str());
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
			float ab = c->getChemical((unsigned char)(240 + s->antigen)) / (float)Disease::antibodyToRecover();
			KitBar(std::min(1.0f, ab), fmt::format("antibodies {:.0f}%", std::min(1.0f, ab) * 100).c_str(), W);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Antibody %d against the germs' Antigen %d: %d of the %d the creature needs. At 100%% the illness is over.", s->antigen, s->antigen, (int)c->getChemical((unsigned char)(240 + s->antigen)), Disease::antibodyToRecover());
			IllnessCard(c, *s, i, W);
		}
		if (a->genus != 2) {
			std::vector<std::string> immune;
			for (auto& s : Disease::strains())
				if (c->getChemical((unsigned char)(240 + s.antigen)) >= 60)
					immune.push_back(s.name());
			if (!immune.empty())
				KitNote("Immune for now to %s.", listOf(immune).c_str());
		}
	}

	// the weakest organs
	if (!KitSection("Weakest organs"))
		return;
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
		// an amphibian's dryness, in the free place after the drives
		// (Drying.h; its Suffocation stays at nothing while it breathes:
		// Caitlin took a want of air that rose with it for a fault, and the
		// owner asked for a "Separate Dryness bar", 2026-12-18)
		if (c->breathesWater()) {
			ImGui::TableNextColumn();
			KitBar(c->dryness, "Dryness", 192, true);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("They breathe water and air, but dry out on land: fully dry after three days, when they faint.\nA pond, the sea, a flood or the rain wets them again at once; a drink or a rain puddle helps a little.");
		}
		ImGui::EndTable();
	}
	KitNote(Cues::on() ? "The longer, the stronger the need. Striped: urgent." : "The longer and redder the bar, the stronger the need.");
}

// ---- Doctor ----------------------------------------------------------------------

static void DoctorPage() {
	ImGui::TextDisabled("How illness works, and how medicines help:");
	KitHelpSign("Illness and medicine");
	KitCobShelf("Medicine", "Click a medicine to see what it is.", "{} added. Encourage your creature to take it.", true);
}

// how long a trait has left (minutes under an hour and a half, then hours:
// as the Cryolab's In force list words it)
static std::string timeLeftWords(long ticks) {
	if (ticks == Lightning::LIFETIME)
		return "for life";
	if (ticks == Lightning::FOREVER)
		return "forever";
	long minutes = std::max(0L, ticks) / 600; // (ten ticks a second)
	return minutes < 1	  ? std::string("under a minute left")
		   : minutes < 90 ? fmt::format("{} minute{} left", minutes, minutes == 1 ? "" : "s")
						  : fmt::format("{} hours left", (minutes + 30) / 60);
}

// ---- Body --------------------------------------------------------------------------
// (owner, 2026-12-17, from a playtester's question: where it shows that a
// creature is bigger or faster, from the Cryolab or naturally.) Its walking
// pace and what changes it (SkeletalCreature::paceNow, as it walks), its
// drawn size against the others of its kind and age, and the breeds its
// parts are drawn from, named, without their pictures (owner: the sprite
// set information, not pictures of the sprites).

static void BodyPage() {
	Agent* a = KitCreatureAgent();
	auto* sk = dynamic_cast<SkeletalCreature*>(a);
	c2Creature* c = KitCreature();
	if (!sk || !c) {
		ImGui::TextDisabled("Choose a creature to see their body.");
		return;
	}
	static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
	static const char* kinds[] = {"norn", "grendel", "ettin", "geat"};
	const int stage = std::clamp((int)c->getStage(), 0, 6);
	const char* kind = kinds[std::clamp((int)c->getGenus(), 0, 3)]; // (the genus gene: 0 norn, 1 grendel, 2 ettin, 3 geat)
	// (kept compact: owner, 2026-12-17, "be economical with space use in
	// the tab"; the traits themselves are in the kit's yellow line above)
	auto signedPc = [](float f) { return (int)std::lround((f - 1.0f) * 100); };

	// walking pace: a bar of its own (not KitBar's: pace is not a level that
	// is good full), one colour, a mark at the usual pace, up to 300%; then
	// only what changes it, on one line
	if (KitSection("Walking pace")) {
		const SkeletalCreature::Pace pace = sk->paceNow();
		{
			const float width = 300, h = ImGui::GetFrameHeight(), most = 3.0f;
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImDrawList* dl = ImGui::GetWindowDrawList();
			dl->AddRectFilled(p, p + ImVec2(width, h), ImGui::GetColorU32(ImGuiCol_FrameBg), 2);
			dl->AddRectFilled(p, p + ImVec2(std::max(2.0f, width * std::clamp(pace.total() / most, 0.0f, 1.0f)), h), IM_COL32(70, 140, 220, 255), 2);
			const float mark = p.x + width / most;
			dl->AddLine(ImVec2(mark, p.y - 2), ImVec2(mark, p.y + h + 2), IM_COL32(255, 255, 255, 200), 2);
			const std::string label = fmt::format("{}% of the usual pace", (int)std::lround(pace.total() * 100));
			const ImVec2 tp = p + ImVec2(6, (h - ImGui::CalcTextSize(label.c_str()).y) / 2);
			dl->AddText(tp + ImVec2(1, 1), IM_COL32(0, 0, 0, 170), label.c_str());
			dl->AddText(tp, IM_COL32(255, 255, 255, 255), label.c_str());
			ImGui::Dummy(ImVec2(width, h));
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("The white mark is the usual pace: a healthy adult's of average Energy, on a calm day.\nAge: babies and the old walk slower, youths briskest. Energy: inborn, and shaped while young\n(the Owner's Kit's Temperament page).");
		}
		{
			std::vector<std::string> why;
			auto add = [&](const std::string& what, float f) {
				if (signedPc(f) != 0)
					why.push_back(fmt::format("{} {:+d}%", what, signedPc(f)));
			};
			add(std::string("Age (") + stages[stage] + ")", pace.age);
			add("Energy", pace.energy);
			std::string traits;
			for (auto& f : Lightning::inForce(a))
				if (f.key == "fast" || f.key == "slow" || f.key == "giant") // (a giant: a little slower)
					traits += (traits.empty() ? "" : ", ") + f.name;
			add(traits.empty() ? "Traits" : traits, pace.traits);
			add("Inherited weakness", pace.inherited); // (Inbreeding.h)
			add("Albino, out of the daylight", pace.coat); // (CoatEffects.h)
			add(BrainOrgan::daze(c) > 0 ? "Dazed" : "Brain's age", pace.health);
			add(Weather::spell() == Weather::HEATWAVE ? "Heatwave" : pace.weather > 1.0f ? "Wind at their back" : "Into the wind", pace.weather);
			std::string line;
			for (auto& w : why)
				line += (line.empty() ? "" : ", ") + w;
			ImGui::TextWrapped("%s", line.empty() ? "Nothing changes it now." : line.c_str());
		}
	}

	// size: against the others of its kind at its life stage in this world,
	// by the size they are drawn (their breeds' pictures, scaled to the
	// stage; pose apart), those grown or shrunk by a trait left out
	if (KitSection("Size")) {
		float sum = 0;
		int n = 0;
		for (auto& o : world.agents) {
			auto* osk = dynamic_cast<SkeletalCreature*>(o.get());
			Creature* oc = osk ? osk->getCreature() : nullptr;
			if (oc && osk != sk && (int)oc->getStage() == stage && oc->getGenus() == c->getGenus() && Lightning::sizeFactor(o.get()) == 1.0f && osk->drawnSize() > 0) {
				sum += osk->drawnSize();
				n++;
			}
		}
		const float own = sk->drawnSize(), size = Lightning::sizeFactor(a);
		std::string line;
		if (n == 0 || own <= 0)
			line = fmt::format("No other {} {}s to compare with.", stages[stage], kind);
		else {
			const int pc = signedPc(own / (sum / n));
			line = pc == 0 ? fmt::format("Average for {} {}s ({} others).", stages[stage], kind, n)
						   : fmt::format("{}% {} than the average {} {} ({} others).", std::abs(pc), pc > 0 ? "bigger" : "smaller", stages[stage], kind, n);
		}
		if (size != 1.0f)
			line += fmt::format(" ({} {:+d}% of it.)", size > 1.0f ? "Giant:" : "Tiny:", signedPc(size));
		ImGui::TextWrapped("%s", line.c_str());
	}

	// the breeds its parts are drawn from (by its appearance genes), each
	// with the parts it gives, on a line
	if (KitSection("Breeds")) {
		static const char* partNames[] = {"head", "body", "legs", "arms", "tail"};
		std::vector<std::pair<std::string, std::string>> breeds; // (breed, its parts)
		for (int i = 0; i < 5; i++) {
			auto* g = sk->appearanceGene(i);
			if (!g)
				continue;
			const int species = geneBreedSpecies(g->species), slot = geneBreedSlot(g->species, g->variant);
			const BreedInfo* b = FindBreed(species, slot);
			const std::string label = b ? BreedLabel(*b) : fmt::format("{} breed {}", BreedSpeciesName(species), breedSlotName(slot));
			auto it = std::find_if(breeds.begin(), breeds.end(), [&](auto& x) { return x.first == label; });
			if (it == breeds.end())
				breeds.push_back({label, partNames[i]});
			else
				it->second += std::string(", ") + partNames[i];
		}
		for (auto& [breed, parts] : breeds)
			ImGui::TextWrapped("%s: %s", breed.c_str(), parts.c_str());
		if (breeds.size() > 1 && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Each part's look comes from its own gene, from one parent or the other,\nand each breed is drawn at its own size.");
	}

	// colour morphs (Heredity.h; owner, 2026-12-17): what shows, and what
	// they carry unseen, on one line each; the genes' story in the tooltip
	if (KitSection("Colour")) {
		const std::string mon = KitRecordsOf(a) ? KitRecordsOf(a)->getMonikerName() : std::string();
		auto list = [](const std::vector<std::string>& v) {
			std::string s;
			for (auto& x : v)
				s += (s.empty() ? "" : ", ") + x;
			return s;
		};
		const std::vector<std::string> shown = Heredity::shownNames(mon, "colour"), carried = Heredity::carriedNames(mon, "colour");
		ImGui::TextWrapped("%s", shown.empty() ? "Their genes: the usual coats of their breeds." : ("Their genes: " + list(shown) + ".").c_str());
		std::string tip;
		for (auto& l : Heredity::loci()) {
			if (std::string(l.group) != "colour" || Heredity::copies(mon, l.key) == 0)
				continue;
			const int n = Heredity::copies(mon, l.key);
			tip += fmt::format("{}{}: {} cop{}. {}", tip.empty() ? "" : "\n", l.name, n, n == 1 ? "y" : "ies", l.description);
			if (std::string(l.key) == "speckled") { // (its boldness, from print depth too)
				const int d = Heredity::copies(mon, "printdepth");
				const char* const look = Heredity::Morphs::printIs(Heredity::Morphs::printStrength(mon));
				tip += fmt::format("\nPrint depth: {} cop{}, {}.", d, d == 1 ? "y" : "ies", look);
			}
			if (std::string(l.key) == "monochrome") // (its tone, from the tone genes)
				tip += fmt::format("\nTone genes (two copies of one show): brown {}, dilute {}, red {}, so the tone is {}.", Heredity::copies(mon, "tonebrown"),
					Heredity::copies(mon, "tonedilute"), Heredity::copies(mon, "tonered"), Heredity::Morphs::toneOf(mon).key);
		}
		if (!tip.empty() && ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s\nA creature has two copies of each colour gene, one from each parent.", tip.c_str());
		if (!carried.empty()) {
			ImGui::TextWrapped("Carries recessive %s: unseen, but their young may show %s.", list(carried).c_str(), carried.size() == 1 ? "it" : "them");
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("One copy of a recessive gene does not show. Two carriers have about one baby in four that shows it,\nand one carrier with a creature that shows it, about one in two.");
		}
		// what their coat does for them and against them (CoatEffects.h)
		if (CoatEffects::on()) {
			const CoatEffects::Coat coat = CoatEffects::inGenes(mon);
			const bool albino = Heredity::strength(mon, "albino") > 0, slate = Heredity::strength(mon, "axanthic") > 0;
			for (auto& l : Heredity::loci()) {
				const std::string key = l.key;
				if (!coat.any() || std::string(l.group) != "colour" || Heredity::strength(mon, key) <= 0 || !*CoatEffects::says(key))
					continue;
				if ((albino && key != "albino" && key != "starfreckle") || (slate && (key == "erythristic" || key == "xanthic")))
					continue; // (hidden: it does nothing)
				ImGui::Bullet();
				ImGui::TextWrapped("%s: %s", l.name, CoatEffects::says(key));
			}
			if (coat.hardOfHearing)
				ImGui::TextWrapped("They are hard of hearing.");
			if (const float knows = CoatEffects::shadeLearnt(mon); knows > 0 && coat.burns() > 0)
				ImGui::TextWrapped("%s", knows > 0.9f ? "They have learned to keep out of strong sun." : "They are learning to keep out of strong sun.");
			if (Heredity::strength(mon, "plaincoat") > 0)
				ImGui::TextWrapped("%s", "Plain coat: a gene of theirs makes their coat only a colour, without gifts or drawbacks.");
		}
		// the tint of their pigment genes (Pigment.h; owner, 2026-12-23: "make
		// sure the Body tab addresses tint"): in words, with a plain fur
		// colour before and after, and the parents' that are in the world
		if (auto* sc = dynamic_cast<SkeletalCreature*>(a); sc && c->getGenome()) {
			// (turned off in Preferences: what their genes would show)
			const bool on = CreaturesTinted();
			const Pigment::Tint t = on ? sc->tintDrawn() : Pigment::tintOf(*c->getGenome(), c->isFemale());
			const std::string w = Pigment::words(t);
			const float h = ImGui::GetTextLineHeight();
			ImVec2 p = ImGui::GetCursorScreenPos();
			float r = 200, g = 140, b = 80; // (a norn's orange-brown)
			ImDrawList* dl = ImGui::GetWindowDrawList();
			dl->AddRectFilled(p, p + ImVec2(h, h), IM_COL32((int)r, (int)g, (int)b, 255), 2);
			ImageUtils::PigmentColour(r, g, b, t.r, t.g, t.b, t.turn, t.swap);
			dl->AddRectFilled(p + ImVec2(h + 3, 0), p + ImVec2(2 * h + 3, h), IM_COL32((int)r, (int)g, (int)b, 255), 2);
			ImGui::Dummy(ImVec2(2 * h + 3, h));
			bool hovered = ImGui::IsItemHovered();
			ImGui::SameLine();
			ImGui::TextWrapped("%s", w.empty() ? (t.none() ? "Tint: none, the usual colour genes." : "Tint: too slight to see.") : fmt::format("Tint: {} than a plain {}.", w, kind).c_str());
			if (!on)
				ImGui::TextWrapped("(Tints are turned off in File > Preferences > Creatures, so this does not show. Their young inherit it all the same.)");
			hovered = hovered || ImGui::IsItemHovered();
			if (hovered) {
				const Pigment::Amounts am = Pigment::amountsOf(*c->getGenome(), c->isFemale());
				ImGuiUtils::SetTooltip("%s", fmt::format("Their pigment genes: red {:.0f}, green {:.0f}, blue {:.0f} (a plain {} has 134, 78, and 166).\nColours turned into one another: {}%{}. Red and blue swapped: {}%.\nTint is inherited gene by gene from both parents, and can mutate.\nThe squares show a plain orange-brown fur without and with it.",
					am.colour[0], am.colour[1], am.colour[2], kind, std::abs(t.turn) * 100 / 128, t.turn > 0 ? " (red to blue to green)" : t.turn < 0 ? " (red to green to blue)" : "", t.swap * 100 / 128).c_str());
			}
			if (KitRecordsOf(a)) {
				std::string of;
				for (const std::string& pm : {KitRecordsOf(a)->mother, KitRecordsOf(a)->father}) {
					if (pm.empty() || !world.history || !world.history->hasMoniker(pm))
						continue;
					auto pa = world.history->getMoniker(pm).owner.lock();
					auto* ps = dynamic_cast<SkeletalCreature*>(pa.get());
					if (!ps || !ps->getCreature())
						continue;
					const std::string pw = Pigment::words(on ? ps->tintDrawn() : ps->getCreature()->getGenome() ? Pigment::tintOf(*ps->getCreature()->getGenome(), ps->getCreature()->isFemale()) : Pigment::Tint()), name = world.history->getMoniker(pm).name;
					of += fmt::format("{}{}{}: {}", of.empty() ? "" : "; ", ps->getCreature()->isFemale() ? "mother" : "father", name.empty() ? "" : " " + name, pw.empty() ? "no tint to see" : pw);
				}
				if (!of.empty())
					ImGui::TextWrapped("Their parents' tint: %s.", of.c_str());
			}
		}
		// everything else that changes how they look, as they were last
		// drawn (owner, 2026-12-18: "the Colour section should include
		// anything that changes the appearance of the creature")
		if (auto* sc = dynamic_cast<SkeletalCreature*>(a)) {
			std::vector<std::string> looks = sc->looksDrawn();
			if (sc->tintedAllOver())
				looks.push_back("Blue-green from swimming, fading as they dry");
			if (!looks.empty()) {
				ImGui::TextWrapped("Also changing how they look:");
				for (auto& l : looks)
					ImGui::BulletText("%s", l.c_str());
			}
		}
	}

	// hidden weaknesses, and how inbred they are (Inbreeding.h; owner, 2026-12-29)
	if (KitSection("Inherited health")) {
		const std::string mon = KitRecordsOf(a) ? KitRecordsOf(a)->getMonikerName() : std::string();
		auto list = [](const std::vector<std::string>& v) {
			std::string s;
			for (auto& x : v)
				s += (s.empty() ? "" : ", ") + x;
			return s;
		};
		const std::vector<std::string> weak = Heredity::shownNames(mon, "health"), carried = Heredity::carriedNames(mon, "health");
		const float inbred = Inbreeding::of(mon);
		const int match = Inbreeding::matching(mon);
		if (Inbreeding::doomedFor(mon) >= 0)
			ImGui::TextWrapped("Born too inbred to live: they will not wake.");
		ImGui::TextWrapped("%s", weak.empty() ? "No inherited weaknesses." : ("Inherited weaknesses: " + list(weak) + ".").c_str());
		if (!weak.empty() && ImGui::IsItemHovered()) {
			std::string tip;
			for (auto& l : Heredity::loci())
				if (std::string(l.group) == "health" && Heredity::strength(mon, l.key) > 0)
					tip += fmt::format("{}: {}\n", l.name, l.description);
			ImGuiUtils::SetTooltip("%sThe more of their vigour genes match, the worse it is.", tip.c_str());
		}
		ImGui::TextWrapped("Vigour genes: %d of %d have matching copies%s.", match, Inbreeding::VIGOUR,
			match < 4				  ? ""
			: Inbreeding::before(mon) ? ", which does them no harm, as they hatched before 0.106.0"
			: Inbreeding::fade(inbred) > 0.05f ? ", so they are weaker, less fertile, and shorter-lived"
											   : ", from parents who were kin");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%d genes, each with a copy from either parent. Two different copies keep a creature strong.\nKin share copies, so more of their young's match: about a quarter for a brother and sister's.\nThe more that match, the weaker they are; from %d, a baby is born dying.", Inbreeding::VIGOUR, (int)std::ceil(Inbreeding::LETHAL * Inbreeding::VIGOUR));
		if (!carried.empty()) {
			ImGui::TextWrapped("Carries unseen: %s.", list(carried).c_str());
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("One copy of a weakness does no harm. A baby with a copy from both parents has it.\nRelatives often carry the same ones; unrelated creatures seldom do.");
		}
	}

	// how warm they like it (Warmth.h)
	if (Climate::on() && KitRecordsOf(a) && KitSection("Warmth", "The climate")) {
		const std::string mon = KitRecordsOf(a)->getMonikerName();
		const float z = Warmth::scoreOf(c), lived = Warmth::livedIn(mon);
		ImGui::TextWrapped("They like %s: air at about %s suits them best.", Warmth::likes(z), RoomDegrees(Warmth::best(z)).c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("In their genes, from both parents. They are comfortable from %s to %s.\nOne who likes the heat feels the cold sooner, and the other way round.", RoomDegrees(50 + Warmth::RANGE_EACH * z).c_str(), RoomDegrees(140 + Warmth::RANGE_EACH * z).c_str());
		if (lived >= 0) {
			ImGui::TextWrapped("Lately they have lived in air at about %s.", RoomDegrees(lived).c_str());
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("The nearer that is to what suits them, the more of their matings give an egg: %d in 10 of what they would at best.\nTime under water does not count.", (int)std::lround(10 * Warmth::suits(z, lived)));
		}
	}

	CreatureQuirkSection(a); // (Quirks.h; 2026-12-30)

	// Rich milk (Heredity.h; Nursing.h, owner 2026-12-19): how much milk they
	// give a baby they nurse, on one line; the gene's story in the tooltip
	if (KitSection("Nursing")) {
		const std::string mon = KitRecordsOf(a) ? KitRecordsOf(a)->getMonikerName() : std::string();
		const int n = Heredity::copies(mon, "richmilk");
		ImGui::TextWrapped("%s", n == 0 ? "Their genes: no Rich milk, so a modest top-up when they nurse." : n == 1 ? "Their genes: Rich milk (one copy), so more milk when they nurse." : "Their genes: Rich milk (two copies), so milk a baby can live on.");
		if (ImGui::IsItemHovered()) {
			const Heredity::Locus* l = Heredity::findLocus("richmilk");
			ImGuiUtils::SetTooltip("%s\nMothers nurse their own babies; fathers nurse babies whose mother is not around.\nA creature has two copies of each gene, one from each parent.", l ? l->description : "");
		}
		// Milk-seeking (owner, 2026-12-30), and a baby who needs milk without it
		auto* ca = dynamic_cast<CreatureAgent*>(a);
		oldCreature* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		const int seek = Heredity::copies(mon, "milkseeking");
		const bool baby = c && (int)c->getStage() == 0;
		if (seek > 0) {
			ImGui::TextWrapped("Their genes: Milk-seeking (%s), so %s.", seek == 1 ? "one copy" : "two copies", baby ? "when hungry they look for milk" : "as a baby they looked for milk when hungry");
			if (const Heredity::Locus* l = Heredity::findLocus("milkseeking"); l && ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", l->description);
		} else if (baby && c->getGenome() && Nursing::milkOnly(*c->getGenome(), c->isFemale(), 0))
			ImGui::TextWrapped("Their genes: no Milk-seeking, though they live on milk, so they need it brought to them.");
	}
	CreatureHopSection(a); // (Hopping.h; owner, 2026-12-24)
	CreatureFlightSection(a); // (Flight.h; owner, 2026-12-22)
}

// Their quirks, and where each came from; what it says on the pointer
void CreatureQuirkSection(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	oldCreature* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c || !Quirks::on() || !world.history)
		return;
	const std::string mon = world.history->findMoniker(c->getGenome());
	if (!KitSection("Quirks", "Quirks"))
		return;
	const auto shown = Quirks::shown(mon);
	if (shown.empty())
		ImGui::TextWrapped("None. Not every creature has one, but life may give them one yet.");
	for (auto& s : shown) {
		ImGui::TextWrapped("%s%s: %s %s.", Quirks::name(s.quirk), Quirks::isFear(s.quirk) && s.strength < 0.7f ? " (wearing off)" : "", Quirks::says(s.quirk), s.from.c_str());
		if (ImGui::IsItemHovered()) {
			static const char* const how[] = {"It runs in families: about half their young will have it too.", "Partly inherited: their young are likelier to have it than most.", "It came by pure chance, and is not passed on.", "Life taught them this, and it is not passed on."};
			ImGuiUtils::SetTooltip("%s", Quirks::isFear(s.quirk) ? "Life taught them this. It wears off if nothing frightens them again. About one in ten of their young may have a faint echo of it."
										 : s.from == "Given in the Cryolab" ? "Written into their genes in the Cryolab, and passed down only if that was chosen."
																			: how[Quirks::origin(s.quirk)]);
		}
	}
	if (const auto unseen = Quirks::unseen(mon); !unseen.empty()) {
		std::string list;
		for (auto& s : unseen)
			list += (list.empty() ? "" : ", ") + std::string(Quirks::name(s.quirk));
		ImGui::TextWrapped("In their genes, unseen: %s.", list.c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Hidden behind an opposite, worn off, a kind of quirk theirs never shows,\nor beyond the four a creature shows at once. They may still pass it on.");
	}
}

void DrawHealthKit() {
	KitCreatureHeader();
	// what lightning has done to it, by name, and nothing at all until it has
	// (owner, 2026-11-26: "I want it to be a surprise"; Lightning.h); resting
	// the pointer on a name says what it does (owner, 2026-11-26)
	if (Agent* a = KitCreatureAgent()) {
		auto leftWords = timeLeftWords;
		// lightning's effects and gifts with the time each has left, at the
		// creature's own pace (owner, 2026-12-11); Frankenstein's creature
		// and Strange blood run on no clock, so they stand alone
		std::vector<std::string> names, about;
		for (auto& f : Lightning::inForce(a)) {
			bool clock = f.key != "frankenstein" && f.key != "mutagen";
			names.push_back(clock ? f.name + " (" + leftWords(f.ticksLeft) + ")" : f.name);
			about.push_back(Lightning::describe(f.name) + (f.inherit ? " Passed down to their young." : ""));
		}
		// and the Cryolab's recipes it has, named the same way with the time
		// each has left (Experiments.h; at the creature's own pace: a tenth
		// while it is frozen), and its options and what it does on the pointer
		for (auto& r : Experiments::recipesOf(a)) {
			std::string left = leftWords(r.ticksLeft);
			names.push_back(r.name + " (" + left + ")");
			const Recipes::Recipe* rec = Recipes::find(r.key);
			std::string title = Experiments::recipeTitle(r.key, r.options);
			about.push_back("A Cryolab recipe: " + title + (r.inherit ? ", passed down" : "") + ". " + (rec ? rec->about : std::string()));
		}
		// what it carries unseen, passed down by chance (Experiments.h),
		// called a recessive trait (owner, 2026-12-17: "Carries recessive
		// Giant trait.")
		for (auto& c : Experiments::carriedBy(a)) {
			names.push_back("Carries recessive " + c.name + " trait");
			about.push_back("A recessive trait passed down from their line: it does nothing to them. Each of their babies has a one-in-three chance to show it, and a one-in-six chance to carry it as a recessive trait in turn.");
		}
		// one of the collective (Collective.h)
		if (std::string name, line = Collective::describe(a, &name); !line.empty()) {
			names.push_back(name);
			about.push_back(line);
		}
		// a queen or a drone of the Hivemind Ettins (HiveQueen.h)
		if (std::string name, line = HiveQueen::describe(a, &name); !line.empty()) {
			names.push_back(name);
			about.push_back(line);
		}
		// being turned by another's Assimilation (Assimilation.h)
		if (auto* ca = dynamic_cast<CreatureAgent*>(a); ca && ca->getCreature()) {
			std::string mon = world.history->findMoniker(ca->getCreature()->getGenome());
			Assimilation::Info info;
			if (Assimilation::infoOf(mon, &info)) {
				names.push_back(info.turned ? "Assimilated" : info.stopped ? "Fought off assimilation" : fmt::format("Being assimilated ({} of {})", info.done, info.order.size()));
				about.push_back(Assimilation::describe(mon) + ". The Cryolab's undo cures it.");
			}
		}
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
					const std::string& what = about[i];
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
			name = traits.size() == 1 && Kinds::wary(oc) ? "Wary of grendels" : "Ways from another kind";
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
		if (oc && world.history)
			if (const std::string dance = Dancing::about(world.history->findMoniker(oc->getGenome())); !dance.empty())
				ImGui::TextDisabled("%s", dance.c_str());
	}
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Fitness", KIT_PAGE_LINES)) {
			FitnessPage();
			KitTabEnd();
		}
		if (KitTab("Drives")) {
			DrivesPage();
			KitTabEnd();
		}
		if (KitTab("Body", KIT_PAGE_LINES)) {
			BodyPage();
			KitTabEnd();
		}
		if (KitTab("Doctor")) {
			DoctorPage();
			KitTabEnd();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
