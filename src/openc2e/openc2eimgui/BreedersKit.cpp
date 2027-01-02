// The Breeder's Kit (Creatures 2): Reproductive and Aphrodisiacs pages, as
// C2 had, plus Breeds (owner, 2026-11-09): the breeds installed for each
// species, a portrait of each, laying an egg of a breed, and importing C2
// breed packs (files, a folder, a zip or a COB) into the user data folder,
// moved to a free breed slot when theirs is taken. Slots run a-z, then aa,
// ab ... (creatures/BreedSlots.h). C2's own art from the player's Applet
// Data; our layout.

#include "FileDialogs.h"
#include "ImGuiUtils.h"
#include "common/PlainFileName.h"
#include "creatures/Inbreeding.h"
#include "creatures/Heredity.h"
#include "creatures/Achievements.h"
#include "Agent.h"
#include "common/devenv.h"
#include "BreedBuilder.h"
#include "BreedPictures.h"
#include "CreatureFacing.h"
#include "SlotBox.h"
#include "Breeds.h"
#include "creatures/BreedTraits.h"
#include "creatures/BrainProfiles.h"
#include "C2KitsInternal.h"
#include "Hatchery.h"
#include "PathResolver.h"
#include "common/case_insensitive_filesystem.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "imageManager.h"
#include "creatures/Breeding.h"
#include "common/Ascii.h"
#include "common/Random.h"
#include "creatures/BreedSlots.h"
#include "BreedImportRules.h"
#include "creatures/oldCreature.h"
#include "FlightMenu.h"
#include "creatures/BodyDataMatch.h"
#include "creatures/BorgNorns.h"
#include "creatures/HiveQueen.h"
#include "creatures/Collective.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Flight.h"
#include "creatures/Hopping.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Temperament.h"
#include "historyManager.h"
#include "common/io/SpanReader.h"
#include "common/io/FileReader.h"
#include "Engine.h"
#include "fileformats/c2cobfile.h"
#include "fileformats/genomeFile.h"
#include "fileformats/attFile.h"
#include "openc2e/creatures/Interbreeding.h"
#include "UiLanguage.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_misc.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <fmt/format.h>
#include <fstream>
#include <functional>
#include <imgui.h>
#include <map>
#include <mutex>
#include <set>
#include <zlib.h>

using namespace ImGuiUtils;
namespace fs = std::filesystem;

namespace Openc2eImgui {

// Who made the breed packs the owner imported (owner, 2026-11-11: credit
// third-party creators by name), matched on the pack's file name. From the
// packs' own files where they name their authors, else creatures.wiki
// (Kai Norn and Scorpio Norn pages, read 2026-11-12). The Boney Grendels
// were an official Creatures 2 release, later updated by Lis Morris (owner,
// 2026-11-12; the wiki files them with the official grendel breeds).
const char* PackCredit(const std::string& source) {
	static const std::pair<const char*, const char*> credits[] = {
		{"FrogNorn", "Alex (Norns of the Round Table): Frog Norn V3, an overhaul of Nornenmeister's V2 Frog Norns"},
		{"Midsummer", "Martina Hilsenbeck (Nimue) and Amanora; genome by Katira"},
		{"goatnorn", "Angela Allan"},
		{"Kai", "Wafuru (pictures, and the milk bottle); genome by Lis Morris"},
		{"Scorpio", "Wafuru (pictures and body data); genome by Mannkind"},
		{"mernorns", "Wafuru (pictures); genome by Lis Morris"},
		{"LopEar", "Alex (Norns of the Round Table), after Wafuru's image and with Wafuru's permission"},
		{"dorado", "Quetzal"},
		{"Boney", "Creature Labs, an official Creatures 2 release; updated by Lis Morris"},
		{"C1inC2Grendel", "RudeDog (pictures and body data, the female's mended here); genome by Zeetures, from the game's own grendel"},
	};
	std::string lower = source;
	for (auto& c : lower)
		c = (char)std::tolower((unsigned char)c);
	for (auto& [key, who] : credits) {
		std::string k = key;
		for (auto& c : k)
			c = (char)std::tolower((unsigned char)c);
		if (lower.find(k) != std::string::npos)
			return who;
	}
	return nullptr;
}

// ---- Reproductive --------------------------------------------------------------

static void ReproductivePage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	Agent* a = KitCreatureAgent();
	bool female = c->isFemale();
	int preg = c->getPregnant();
	int genus = c->getGenus() + 1; // the genome's genus: 0 norn, 1 grendel, 2 ettin

	// its photo, beside the readings
	const float W = 540, PW = 160, PH = 120, BW = W - PW - 20;
	KitCreaturePhoto(a, ImVec2(PW, PH));
	ImGui::SameLine(0, 20);
	ImGui::BeginGroup();
	// with its life stage (owner, 2026-11-13): creatures mate from
	// adolescence (the world's kiss script asks for CAGE 2 or more of both)
	static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
	int stage = (int)c->getStage();
	ImGui::TextColored(ImVec4(0.86f, 0.70f, 0.40f, 1), "%s %s, %s", female ? "Female" : "Male", genus == 2 ? "grendel" : genus == 3 ? "ettin" : "norn",
		stage >= 0 && stage < 7 ? stages[stage] : "?");
	if (stage < 2)
		ImGui::TextDisabled("Too young to breed: creatures mate from adolescence.");
	KitBar(c->getDrive(12) / 255.0f, "Sex drive", BW, true);
	KitBar(c->getFertile() / 255.0f, female ? "Fertility" : "Fertility (sperm)", BW);
	// the owner's fertility switch for this creature (owner, 2026-11-14:
	// under its fertility reading): ticked, it cannot conceive or father; it
	// overrides Preferences > World's fertility for its kind until set back
	{
		bool infertile = !fertileBySetting(c);
		if (ImGui::Checkbox("Infertile", &infertile))
			c->fertilityOverride = infertile ? 1 : 0;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Ticked, this creature cannot conceive or father young.\nUntick it to let their fertility cycle carry on.");
		ImGui::SameLine(0, 12);
		if (c->fertilityOverride >= 0) {
			if (ImGui::SmallButton("Follow their kind's setting"))
				c->fertilityOverride = -1;
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Their own setting is in use. Click to follow Preferences > World's fertility for their kind again.");
		} else
			ImGui::TextDisabled(world.kindFertile(c->getGenus()) ? "(as set for their kind)" : "(as set for their kind: not fertile)");
	}
	if (female)
		KitBar(c->getReceptive() / 255.0f, "Receptiveness", BW);
	ImGui::EndGroup();


	// pregnancy: how far along
	if (female && KitSection("Pregnancy")) {
		if (preg) {
			KitBar(preg / 255.0f, fmt::format("{:.0f}% of the way to laying", preg * 100.0f / 255).c_str(), W, false);
			KitNote("The egg grows until it is laid; the Breeder's Kit notice on the status bar follows it.");
		} else
			KitNote("Not pregnant.");
	}

	// the hormones, as the game groups them
	const auto& groups = KitChemicalGroups();
	const char* want = female ? "Female Hormones" : "Male Hormones";
	for (auto& g : groups) {
		if (g.first != want)
			continue;
		if (!KitSection(want))
			break;
		const auto& names = KitChemicalNames();
		for (int chem : g.second) {
			// (not Sex Drive Increase and Decrease, which come and go in a
			// moment, nor breed packs' chemicals at nothing: the group has
			// them for the Science Kit)
			if ((chem >= 18 && chem <= 51) || (chem >= 192 && chem <= 216 && c->getChemical(chem) == 0))
				continue;
			KitBar(c->getChemical(chem) / 255.0f, fmt::format("{} {}", chem < (int)names.size() ? names[chem] : std::string("?"), (int)c->getChemical(chem)).c_str(), W);
		}
	}
}

// ---- Insemination (owner, 2026-11-20) ----------------------------------------

// A female: choose any creature of her kind, male or female, living, departed
// (genes kept when it died) or a genome file, and she conceives from its
// genes (Breeding.h, inseminate). A male is the donor himself, and the mother
// is chosen among the living females of his kind (a playtester, 2026-12-29:
// "you can cycle through females and inseminate with the selected male").

// the creature's mother and father, by moniker, from the records
static std::pair<std::string, std::string> parentsOf(const std::string& m) {
	if (m.empty())
		return {};
	auto& all = world.history->all();
	auto it = all.find(m);
	if (it == all.end())
		return {};
	return {it->second.mother, it->second.father};
}

static std::string kinship(const std::string& a, const std::string& b, bool bFemale) {
	auto [am, af] = parentsOf(a);
	auto [bm, bf] = parentsOf(b);
	if (b == am || b == af)
		return bFemale ? "their mother" : "their father";
	if (a == bm || a == bf)
		return bFemale ? "their daughter" : "their son";
	std::set<std::string> ap, bp;
	for (auto& x : {am, af})
		if (!x.empty())
			ap.insert(x);
	for (auto& x : {bm, bf})
		if (!x.empty())
			bp.insert(x);
	int shared = 0;
	for (auto& x : ap)
		shared += (int)bp.count(x);
	if (shared == 2)
		return bFemale ? "their sister" : "their brother";
	if (shared == 1)
		return bFemale ? "their half-sister" : "their half-brother";
	std::set<std::string> ag, bg;
	for (auto& x : ap)
		for (auto& g : {parentsOf(x).first, parentsOf(x).second})
			if (!g.empty())
				ag.insert(g);
	for (auto& x : bp)
		for (auto& g : {parentsOf(x).first, parentsOf(x).second})
			if (!g.empty())
				bg.insert(g);
	for (auto& g : ag)
		if (bg.count(g) || bp.count(g))
			return "close kin (a shared grandparent)";
	for (auto& g : bg)
		if (ap.count(g))
			return "close kin (a shared grandparent)";
	return "";
}

struct InsemDonor {
	int source = 0; // 0 living, 1 departed, 2 genome file
	Agent* agent = nullptr;
	oldCreature* creature = nullptr;
	std::string name, moniker, file, photo, breed;
	bool female = false;
	int stage = -1;
};

// genome files of each kind (0 norn, 1 grendel, 2 ettin), by name, scanned
// once: the player's Genetics folder and the game's, without the generated
// "z" names (a conception's or the splicer's)
static std::map<int, std::vector<std::pair<std::string, fs::path>>> s_genomeFiles;
static bool s_genomeFilesScanned = false;
static void scanGenomeFiles() {
	s_genomeFilesScanned = true;
	s_genomeFiles.clear();
	std::set<std::string> seen;
	std::vector<fs::path> dirs = {getUserDataDir() / "Genetics"};
	for (auto& d : getMainDirectories())
		dirs.push_back(d / "Genetics");
	for (auto& dir : dirs) {
		std::error_code ec;
		for (auto& e : fs::directory_iterator(dir, ec)) {
			std::string fn = e.path().filename().string();
			if (fn.size() < 5 || to_ascii_lowercase(fn.substr(fn.size() - 4)) != ".gen")
				continue;
			std::string name = fn.substr(0, fn.size() - 4);
			std::string lower = to_ascii_lowercase(name);
			if (lower.size() == 4 && lower[0] == 'z')
				continue; // generated
			if (seen.count(lower))
				continue; // the player's copy first
			std::ifstream f(e.path(), std::ios::binary);
			std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
			int genus = -1;
			for (size_t i = 0; i + 12 < b.size(); i++)
				if (b[i] == 'g' && b[i + 1] == 'e' && b[i + 2] == 'n' && b[i + 3] == 'e' && b[i + 4] == 2 && b[i + 5] == 1) {
					genus = b[i + 11];
					break;
				}
			if (genus < 0)
				continue;
			seen.insert(lower);
			s_genomeFiles[genus].push_back({name, e.path()});
		}
	}
	for (auto& [g, v] : s_genomeFiles)
		std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return to_ascii_lowercase(a.first) < to_ascii_lowercase(b.first); });
}

static std::string s_insemMessage;
static bool s_insemOk = false;

// Arrows beside a list: the one before or after, round its ends. Returns the
// place in the list to go to.
static int stepArrows(const char* id, int at, int count) {
	ImGui::PushID(id);
	ImGui::BeginDisabled(count < 2);
	if (ImGui::ArrowButton("##before", ImGuiDir_Left))
		at = (at + count - 1) % count;
	ImGui::SameLine(0, 4);
	if (ImGui::ArrowButton("##after", ImGuiDir_Right))
		at = (at + 1) % count;
	ImGui::EndDisabled();
	ImGui::PopID();
	return at;
}

// The mother for a male's genes, chosen on the page: null if there is none.
static CreatureAgent* chooseMother(Agent* male, int genus) {
	static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
	struct One {
		CreatureAgent* agent;
		std::string label, moniker;
	};
	std::vector<One> all;
	for (auto& ag : world.agents) {
		auto* ca = dynamic_cast<CreatureAgent*>(ag.get());
		auto* oc = ca && ag.get() != male ? dynamic_cast<c2Creature*>(ca->getCreature()) : nullptr;
		if (!oc || !oc->isAlive() || !oc->isFemale() || !Interbreeding::mayPair(genus, (int)oc->getGenus()) || (int)oc->getStage() < 2)
			continue;
		const std::string mon = world.history->findMoniker(AgentRef(ag.get()));
		all.push_back({ca, fmt::format("{}  ({}), {}{}", KitCreatureName(ag.get()), mon, stages[std::clamp((int)oc->getStage(), 0, 6)], oc->getPregnant() || ag->babymoniker ? ", pregnant" : ""), mon});
	}
	std::sort(all.begin(), all.end(), [](auto& x, auto& y) { return x.label < y.label; });
	if (all.empty())
		return nullptr;
	static std::string pickKey;
	// (developer aid: OPENC2E_TEST_INSEM_MOTHER, a name or moniker)
	static const char* test = devenv("OPENC2E_TEST_INSEM_MOTHER");
	int pick = 0;
	for (int i = 0; i < (int)all.size(); i++)
		if (all[i].moniker == pickKey || (test && pickKey.empty() && (all[i].moniker == test || KitCreatureName(dynamic_cast<Agent*>(all[i].agent)) == test)))
			pick = i;
	ImGui::TextColored(ImVec4(0.86f, 0.70f, 0.40f, 1), "Mother");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(300);
	if (ImGui::BeginCombo("##mother", all[pick].label.c_str(), ImGuiComboFlags_HeightLarge)) {
		for (int i = 0; i < (int)all.size(); i++)
			if (ImGui::Selectable(fmt::format("{}##{}", all[i].label, i).c_str(), i == pick))
				pick = i;
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	pick = stepArrows("mothers", pick, (int)all.size());
	pickKey = all[pick].moniker;
	return all[pick].agent;
}

static void InseminationPage() {
	if (!KitNeedsCreature())
		return;
	c2Creature* c = KitCreature();
	Agent* a = KitCreatureAgent();
	// (a male gives his genes; from here on `a` and `c` are the mother)
	Agent* const male = c->isFemale() ? nullptr : a;
	if (male) {
		ImGui::Dummy(ImVec2(2 * 270.0f + 24, 0));
		static const char* names[] = {"norn", "grendel", "ettin"};
		const char* own = names[std::clamp((int)c->getGenus(), 0, 2)];
		if (!c->isAlive() || (int)c->getStage() < 2) {
			KitNote("%s is too young to give their genes: they must be adolescent or older.", KitCreatureName(male).c_str());
			return;
		}
		CreatureAgent* mother = chooseMother(male, (int)c->getGenus());
		if (!mother) {
			KitNote("No female %s old enough to carry an egg (adolescent or older).", own);
			return;
		}
		a = dynamic_cast<Agent*>(mother);
		c = dynamic_cast<c2Creature*>(mother->getCreature());
	}
	auto* mumAgent = dynamic_cast<CreatureAgent*>(a);
	static const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
	static const char* kinds[] = {"norn", "grendel", "ettin"};
	const ImVec4 gold(0.86f, 0.70f, 0.40f, 1), green(0.35f, 0.77f, 0.41f, 1), amber(0.89f, 0.67f, 0.27f, 1), red(0.84f, 0.38f, 0.34f, 1);
	int genus = c->getGenus(); // 0 norn, 1 grendel, 2 ettin
	const char* kind = genus >= 0 && genus <= 2 ? kinds[genus] : "creature";
	std::string mumMon = world.history->findMoniker(AgentRef(a));
	// the genome files are looked for again each time the page is opened
	// (the kit opened, or the tab chosen; owner, 2026-11-20: no Rescan button)
	{
		static int lastFrame = -10;
		int frame = ImGui::GetFrameCount();
		if (frame - lastFrame > 2)
			s_genomeFilesScanned = false;
		lastFrame = frame;
	}
	// the page's width, whatever is shown (colW twice and the gap between)
	ImGui::Dummy(ImVec2(2 * 270.0f + 24, 0));

	static int from = 0;
	// developer aid: OPENC2E_TEST_INSEM="SOURCE[:NAME]" (0 living, 1 departed,
	// 2 genome files; NAME a donor's name, moniker or file name) picks that
	// donor and presses Inseminate once, when the page has been drawn a few
	// times (headless tests, with OPENC2E_OPEN_KITS and OPENC2E_KIT_PAGE)
	static const char* testInsem = devenv("OPENC2E_TEST_INSEM");
	static int testFrames = 0;
	static std::string testName;
	if (testInsem && testFrames == 0) {
		from = std::clamp(atoi(testInsem), 0, 2);
		const char* colon = std::strchr(testInsem, ':');
		testName = colon ? std::string(colon + 1) : std::string();
	}
	std::vector<InsemDonor> donors;
	if (male) {
		auto* oc = dynamic_cast<oldCreature*>(dynamic_cast<CreatureAgent*>(male)->getCreature());
		InsemDonor d;
		d.agent = male;
		d.creature = oc;
		d.name = KitCreatureName(male);
		d.moniker = world.history->findMoniker(AgentRef(male));
		d.stage = (int)oc->getStage();
		donors.push_back(d);
	} else if (from == 0) {
		// every other living creature of her kind, or of one they may breed
		// with (Interbreeding.h), adolescent or older
		for (auto& ag : world.agents) {
			auto* ca = dynamic_cast<CreatureAgent*>(ag.get());
			if (!ca || ag.get() == a)
				continue;
			auto* oc = dynamic_cast<oldCreature*>(ca->getCreature());
			if (!oc || !oc->isAlive() || !Interbreeding::mayPair((int)oc->getGenus(), genus) || (int)oc->getStage() < 2)
				continue;
			InsemDonor d;
			d.agent = ag.get();
			d.creature = oc;
			d.name = KitCreatureName(ag.get());
			d.moniker = world.history->findMoniker(AgentRef(ag.get()));
			d.female = oc->isFemale();
			d.stage = (int)oc->getStage();
			donors.push_back(d);
		}
		std::sort(donors.begin(), donors.end(), [](auto& x, auto& y) { return x.name < y.name; });
	} else if (from == 1) {
		// the departed whose genes were kept (from 2026-11-20 on)
		for (auto& [mon, r] : world.history->all()) {
			if (!r.died || !Interbreeding::mayPair((int)r.genus - 1, genus) || !departedGenesKept(mon))
				continue;
			InsemDonor d;
			d.source = 1;
			d.name = r.name.empty() ? mon : r.name;
			d.moniker = mon;
			d.female = departedSex(mon) == 1;
			d.stage = r.diedstage;
			if (!r.photos.empty())
				d.photo = r.photos.back();
			donors.push_back(d);
		}
		std::sort(donors.begin(), donors.end(), [](auto& x, auto& y) { return x.name < y.name; });
	} else {
		if (!s_genomeFilesScanned)
			scanGenomeFiles();
		for (int g = 0; g < 3; g++) {
			if (!Interbreeding::mayPair(g, genus))
				continue;
			for (auto& [name, path] : s_genomeFiles[g]) {
				InsemDonor d;
				d.source = 2;
				d.name = name;
				d.file = path.string();
				donors.push_back(d);
			}
		}
	}

	// the donor picked, kept by who it is while the list changes
	static std::string pickKey;
	static int pickFrom = -1;
	auto keyOf = [](const InsemDonor& d) { return d.source == 2 ? d.file : d.moniker; };
	int pick = male ? 0 : -1;
	for (int i = 0; !male && i < (int)donors.size(); i++)
		if (pickFrom == from && keyOf(donors[i]) == pickKey)
			pick = i;
	if (pick < 0 && !donors.empty()) {
		pick = 0;
		pickKey = keyOf(donors[0]);
		pickFrom = from;
	}

	static const int testAt = devenv("OPENC2E_TEST_INSEM_FRAMES") ? std::max(5, atoi(devenv("OPENC2E_TEST_INSEM_FRAMES"))) : 5;
	if (testInsem && !male && testFrames < testAt && !testName.empty())
		for (int i = 0; i < (int)donors.size(); i++)
			if (donors[i].name == testName || donors[i].moniker == testName) {
				pick = i;
				pickKey = keyOf(donors[i]);
				pickFrom = from;
			}
	auto label = [&](const InsemDonor& d) {
		if (d.source == 2)
			return d.name + ".gen";
		std::string st = d.stage >= 0 && d.stage < 7 ? stages[d.stage] : "";
		return fmt::format("{}  ({}), {}{}{}", d.name, d.moniker, d.female ? "female" : "male", st.empty() ? "" : " ", st);
	};
	static const char* froms[] = {"Living creatures", "Departed creatures", "Genetics files"};
	if (!male) {
		ImGui::TextColored(gold, "Donor");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(270);
		if (ImGui::BeginCombo("##donor", donors.empty() ? "(none)" : label(donors[pick]).c_str(), ImGuiComboFlags_HeightLarge)) {
			for (int i = 0; i < (int)donors.size(); i++)
				if (ImGui::Selectable(label(donors[i]).c_str(), i == pick)) {
					pick = i;
					pickKey = keyOf(donors[i]);
					pickFrom = from;
				}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (int to = stepArrows("donors", std::max(pick, 0), (int)donors.size()); to != pick && !donors.empty()) {
			pick = to;
			pickKey = keyOf(donors[pick]);
			pickFrom = from;
		}
		ImGui::SameLine();
		ImGui::TextDisabled("from");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(150);
		if (ImGui::Combo("##from", &from, froms, 3))
			s_insemMessage.clear();
	}
	if (donors.empty()) {
		if (from == 0)
			KitNote("No other %s old enough to give their genes (adolescent or older).", kind);
		else if (from == 1)
			KitNote("No departed %s's genes are kept yet: they are kept for creatures that die from now on.", kind);
		else
			KitNote("No %s genome files in the Genetics folders.", kind);
		return;
	}
	InsemDonor& d = donors[pick];
	// (what became of the last press is about those two)
	static std::string lastPair;
	if (const std::string pair = mumMon + " " + keyOf(d); pair != lastPair) {
		lastPair = pair;
		s_insemMessage.clear();
	}

	// the donor's genes and traits
	std::shared_ptr<genomeFile> dg;
	Temperament dt;
	bool hasT = false;
	float dz = 0;
	if (d.source == 0) {
		dg = d.creature->getGenome();
		dt = d.creature->temperamentBorn;
		dz = d.creature->seasonalZ;
		hasT = true;
	} else if (d.source == 1) {
		loadDepartedGenes(d.moniker, dg, dt, hasT, dz);
	} else {
		try {
			dg = std::make_shared<genomeFile>();
			FileReader f(d.file);
			f >> *dg;
		} catch (std::exception&) {
			dg.reset();
		}
		hasT = Temperaments::load(d.name, dt);
		float z;
		if (SeasonalRhythm::load(d.name, z))
			dz = z;
		else
			hasT = false;
	}

	// the two, side by side
	const float PW = 120, PH = 90;
	const std::string herKind = fmt::format("Female {}, {}", kind, stages[std::clamp((int)c->getStage(), 0, 6)]);
	const float colW = UiLanguage::room(270 - PW - 8, {herKind.c_str()}, 0) + PW + 8;
	auto photoBox = [&](const std::string& photo) {
		ImDrawList* dl = ImGui::GetWindowDrawList();
		ImVec2 p0 = ImGui::GetCursorScreenPos();
		Texture t = photo.empty() ? Texture() : KitPhotoTexture(engine.currentworlddir / photo);
		if (t)
			dl->AddImage(t.as<ImTextureID>(), p0, p0 + ImVec2(PW, PH));
		else {
			dl->AddRectFilled(p0, p0 + ImVec2(PW, PH), IM_COL32(18, 18, 20, 255));
			const char* none = d.source == 2 ? "genome file" : "no photo";
			ImVec2 ns = ImGui::CalcTextSize(none);
			dl->AddText(p0 + ImVec2((PW - ns.x) / 2, (PH - ns.y) / 2), IM_COL32(110, 110, 110, 255), none);
		}
		dl->AddRect(p0 - ImVec2(1, 1), p0 + ImVec2(PW + 1, PH + 1), IM_COL32(205, 170, 95, 255));
		ImGui::Dummy(ImVec2(PW, PH));
	};
	ImGui::Spacing();
	ImGui::BeginGroup();
	KitCreaturePhoto(a, ImVec2(PW, PH));
	ImGui::SameLine();
	ImGui::BeginGroup();
	ImGui::TextUnformatted(KitCreatureName(a).c_str());
	ImGui::TextDisabled("%s", mumMon.c_str());
	ImGui::TextUnformatted(herKind.c_str());
	ImGui::TextColored(gold, "mother");
	ImGui::EndGroup();
	ImGui::EndGroup();
	ImGui::SameLine(colW + 24);
	ImGui::BeginGroup();
	if (d.source == 0)
		KitCreaturePhoto(d.agent, ImVec2(PW, PH));
	else
		photoBox(d.photo);
	ImGui::SameLine();
	ImGui::BeginGroup();
	ImGui::TextUnformatted(d.source == 2 ? (d.name + ".gen").c_str() : d.name.c_str());
	if (d.source == 2)
		ImGui::TextDisabled("a genome file");
	else
		ImGui::TextDisabled("%s%s", d.moniker.c_str(), d.source == 1 ? ", departed" : "");
	if (d.source != 2)
		ImGui::Text("%s %s%s%s", d.female ? "Female" : "Male", d.creature ? kinds[std::clamp((int)d.creature->getGenus(), 0, 2)] : kind, d.stage >= 0 && d.stage < 7 ? ", " : "", d.stage >= 0 && d.stage < 7 ? stages[d.stage] : "");
	ImGui::TextColored(gold, "%s", d.source == 2 ? "donor (its genes)" : "donor (their genes)");
	ImGui::EndGroup();
	ImGui::EndGroup();

	if (KitSection("Temperament, side by side")) {
		for (int i = 0; i < NUM_TRAITS; i++) {
			std::string trait = Temperaments::traitName(i);
			trait[0] = (char)std::toupper((unsigned char)trait[0]);
			int p1 = c->temperament.percent(i);
			TraitBar(i, p1, fmt::format("{} {}%", trait, p1).c_str(), colW);
			if (hasT) {
				int p2 = dt.percent(i);
				ImGui::SameLine(colW + 24);
				TraitBar(i, p2, fmt::format("{} {}%", trait, p2).c_str(), colW);
			} else if (i == 0) {
				ImGui::SameLine(colW + 24);
				ImGui::TextDisabled("No temperament on record:");
			} else if (i == 1) {
				ImGui::SameLine(colW + 24);
				ImGui::TextDisabled("the donor's half is drawn at random.");
			}
		}
		KitNote("The child gets one copy of each gene from either parent. Under half of temperament is genes; the rest is chance, and what life has taught them is not passed on.");
	}

	if (KitSection("Kinship")) {
		std::string kin = d.source == 2 ? std::string() : kinship(mumMon, d.moniker, d.female);
		// how inbred their young would be, from both parents' genes
		// (Inbreeding.h), reckoned when the pair
		// or the family records change
		Inbreeding::Young young;
		if (d.source != 2 && !mumMon.empty() && !d.moniker.empty()) {
			static std::pair<std::string, std::string> pair;
			static unsigned int generation = ~0u;
			static Inbreeding::Young reckoned;
			if (pair != std::make_pair(mumMon, d.moniker) || generation != historyManager::lineageGeneration) {
				pair = {mumMon, d.moniker};
				generation = historyManager::lineageGeneration;
				reckoned = Inbreeding::ofYoung(mumMon, d.moniker);
			}
			young = reckoned;
		}
		if (d.source == 2)
			ImGui::TextDisabled("A genome file: no family records.");
		else if (kin.empty() && young.inbred >= 0.02f)
			ImGui::TextColored(amber, "%s", closeKin(mumMon, d.moniker) ? "Kin: one descends from the other." : "Kin, further back in the family.");
		else if (kin.empty())
			ImGui::TextColored(green, "Not kin: no shared parents or grandparents on record.");
		else
			ImGui::TextColored(amber, "%s is %s.", d.name.c_str(), kin.c_str());
		if (const std::string say = Inbreeding::prospects(young); !say.empty()) {
			ImGui::PushStyleColor(ImGuiCol_Text, Inbreeding::fade(young.inbred) > 0.05f ? red : amber);
			ImGui::TextWrapped("About %.0f of their young's %d vigour genes would have matching copies (%.0f%% inbred). %s", young.inbred * Inbreeding::VIGOUR, Inbreeding::VIGOUR, young.inbred * 100, say.c_str());
			ImGui::PopStyleColor();
		}
	}

	KitHeading("Insemination");
	std::string block = inseminationBlock(mumAgent);
	bool old = (int)c->getStage() >= 2, notPreg = c->getPregnant() == 0 && a->babymoniker == 0, fertile = fertileBySetting(c);
	auto check = [&](bool ok, const char* t) {
		ImGui::TextColored(ok ? green : red, "%s %s", ok ? "ok" : "--", t);
		ImGui::SameLine(0, 18);
	};
	check(old, "old enough");
	check(notPreg, "not pregnant");
	check(fertile, "fertile");
	check(dg != nullptr, "genes readable");
	ImGui::NewLine();
	ImGui::BeginDisabled(!block.empty() || !dg);
	bool testPress = testInsem && ++testFrames == testAt;
	if (testPress)
		fmt::print("* TEST INSEMINATE: {} ({}) with {} [{}]\n", KitCreatureName(a), mumMon, d.name, froms[from]);
	if (ImGui::Button("Inseminate", ImVec2(160, 0)) || (testPress && block.empty() && dg)) {
		InseminationDonor donor;
		donor.genome = dg;
		donor.moniker = d.source == 2 ? std::string() : d.moniker;
		donor.label = d.source == 2 ? d.name + ".gen" : d.name;
		donor.temperament = hasT ? &dt : nullptr;
		donor.seasonal = hasT ? &dz : nullptr;
		std::string why;
		s_insemOk = inseminate(mumAgent, donor, why);
		if (s_insemOk)
			Achievements::note("helping_hand", mumMon);
		s_insemMessage = s_insemOk ? fmt::format("{0} is pregnant with {1}'s genes. {0} lays their egg as usual.", KitCreatureName(a), donor.label)
								   : fmt::format("Not done: {}.", why);
	}
	ImGui::EndDisabled();
	// (notes wrap at the page's width and do not widen it: the window kept
	// its size whichever donor or source is picked; owner, 2026-11-20)
	if (!block.empty())
		KitNoteColored(amber, "Not now: %s.", block.c_str());
	else if (d.source != 2 && d.female)
		KitNote("Two mothers: their egg crosses the two genomes as a mating does.");
	else
		KitNote("Their egg crosses the two genomes as a mating does.");
	if (testPress && (!block.empty() || !dg))
		fmt::print("* TEST INSEMINATE: not pressed ({})\n", block.empty() ? "genes unreadable" : block);
	if (!s_insemMessage.empty())
		KitNoteColored(s_insemOk ? green : red, "%s", s_insemMessage.c_str());
	KitNote("The donor is not touched: only a copy of their genes is used. The mother carries the egg and lays it as usual; the child's sex is chance.");
}

// ---- Aphrodisiacs ----------------------------------------------------------------

static void AphrodisiacsPage() {
	KitCobShelf("Aphrodisiacs", "Click an aphrodisiac to see what it is.", "{} added. It may put your creatures in the mood.");
}

// ---- Breeds ----------------------------------------------------------------------

// pictures of body-part files, by file name (first frame or a given frame)
static Texture breedPicture(const std::string& file, int frame) {
	auto& frames = KitPartSprites("Images/" + file);
	if (frames.empty())
		return {};
	return frames[std::min<size_t>(frame, frames.size() - 1)];
}

// where a breed's picture for a sex and stage is looked for, in order, as the
// engine does (SkeletalCreature::skeletonInit): that stage or the nearest
// below, then the other sex's, then older ones
static std::vector<std::pair<bool, int>> stagesToTry(bool female, int stage) {
	std::vector<std::pair<bool, int>> order;
	for (bool fem : {female, !female})
		for (int st = stage; st >= 0; st--)
			order.push_back({fem, st});
	for (bool fem : {female, !female})
		for (int st = stage + 1; st <= 6; st++)
			order.push_back({fem, st});
	return order;
}

// the file name of a breed's part picture for a sex and stage, if any
static std::string partFile(const BreedInfo& b, char part, bool female, int stage) {
	for (auto [fem, st] : stagesToTry(female, stage)) {
		std::string stem = fmt::format("{}{}{}{}", part, b.species + (fem ? 4 : 0), st, breedSlotName(HiveQueen::pictureSlot(part, b.species, fem, b.slot)));
		for (const char* ext : {".png", ".s16", ".c16"})
			if (!findImageFile(stem + ext).empty())
				return stem + ext;
	}
	return {};
}

// ---- the whole body, standing, facing any of the four ways (owner, 2026-11-21:
// "full-body breed preview", option B from a sheet of poses) ------------------------
// Drawn as the engine draws a creature (SkeletalCreature): each part's
// picture for that side, hung from its parent's joint by the body data's ATT
// points, in the engine's order for that direction (CreatureFacing.h). A part the breed lacks comes from its younger stages, then the
// standard breed (norns Hebe, h; grendels and ettins a), as creatures do.

namespace {
struct FullPart {
	char letter;
	int parent, attorder;
};
// the engine's table (SkeletalCreature.cpp cee_bodyparts, without Creatures
// Village's ears and hair)
const FullPart FULL_PARTS[14] = {{'b', -1, -1}, {'a', 0, 0}, {'c', 0, 1}, {'f', 0, 2}, {'i', 0, 3}, {'k', 0, 4}, {'m', 0, 5},
	{'d', 2, 1}, {'g', 3, 1}, {'j', 4, 1}, {'l', 5, 1}, {'e', 7, 1}, {'h', 8, 1}, {'n', 6, 1}};

// a part's picture file stem and its body data, the given breed's or a fallback's
bool fullPartFiles(int species, int slot, char letter, bool female, int stage, std::string& image, attFile& att, int& foundStage) {
	static std::map<std::string, attFile> attCache;
	static unsigned seen = 0; // (by file name: read again when breed files change, BreedSlots.h)
	if (breedFilesChangedSince(seen))
		attCache.clear();
	int standard = species == 0 ? breedSlotFromName("h") : 0;
	for (int sl : {slot, standard})
		for (auto [fem, st] : stagesToTry(female, stage)) {
			if (BorgNorns::leftOut(letter, species, fem, st, sl))
				continue;
			const int from = HiveQueen::pictureSlot(letter, species, fem, sl);
			std::string stem = fmt::format("{}{}{}{}", letter, species + (fem ? 4 : 0), st, breedSlotName(from));
			std::string img;
			for (const char* ext : {".png", ".s16", ".c16"})
				if (img.empty() && !findImageFile(stem + ext).empty())
					img = stem + ext;
			if (img.empty())
				continue;
			if (const attFile* mended = BorgNorns::joints(letter, species, fem, st, sl)) {
				image = img;
				att = *mended;
				foundStage = st;
				return true;
			}
			auto it = attCache.find(stem);
			if (it == attCache.end()) {
				auto path = findBodyDataFile(stem + ".att");
				try {
					if (path.empty())
						throw Exception("no body data");
					FileReader f(path);
					it = attCache.emplace(stem, ReadAttFile(f)).first;
					if (const attFile* better = BodyDataMatch::better(letter, species, fem, st, from))
						it->second = *better;
				} catch (...) {
					const attFile* like = BodyDataMatch::joints(letter, species, fem, st, from);
					if (!like)
						continue;
					it = attCache.emplace(stem, *like).first;
				}
			}
			image = img;
			att = it->second;
			foundStage = st;
			return true;
		}
	return false;
}
} // namespace

// the Borg Norns' limbs kept from childhood, gray as the engine draws them
static Texture grayLimb(const std::string& limb, const std::string& body, int frame) {
	static std::map<std::tuple<std::string, std::string, int>, Texture> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	auto it = made.find({limb, body, frame});
	if (it == made.end()) {
		auto picture = [](const std::string& f) { return world.gallery->getImage(f.substr(0, f.find('.')), true); };
		auto gray = BorgNorns::machineGray(picture(limb), picture(body));
		it = made.emplace(std::make_tuple(limb, body, frame), Texture()).first;
		if (gray && gray->numframes() > (unsigned int)frame)
			it->second = get_backend()->createTextureFromImage(gray->getImageForFrame(frame));
	}
	return it->second;
}

// the Hivemind Ettins' females' head, with the green eyes they have in the world
static Texture queensHead(const std::string& head, int frame) {
	static std::map<std::pair<std::string, int>, Texture> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	auto it = made.find({head, frame});
	if (it == made.end()) {
		it = made.emplace(std::make_pair(head, frame), Texture()).first;
		auto green = HiveQueen::greenEyed(world.gallery->getImage(head.substr(0, head.find('.')), true));
		if (green && green->numframes() > (unsigned int)frame)
			it->second = get_backend()->createTextureFromImage(green->getImageForFrame(frame));
	}
	return it->second;
}

// Draws the breed's whole body, facing that way, at `at`, `scale` times its
// size; returns the size drawn (0, 0 if the body or head cannot be made)
static ImVec2 drawFullBody(const BreedInfo& b, bool female, int stage, int facing, ImVec2 at, float scale) {
	const int frame = StandingPicture(facing);
	Texture tex[14];
	attFile att[14];
	bool have[14] = {};
	std::string bodyImage;
	for (int i = 0; i < 14; i++) {
		std::string img;
		int foundStage = stage;
		if (fullPartFiles(b.species, b.slot, FULL_PARTS[i].letter, female, stage, img, att[i], foundStage)) {
			if (i == 0)
				bodyImage = img;
			if (BorgNorns::childsLimb(FULL_PARTS[i].letter, foundStage, stage) && BorgNorns::isPack(b.species, b.slot))
				tex[i] = grayLimb(img, bodyImage, frame);
			else if (HiveQueen::pictureSlot(FULL_PARTS[i].letter, b.species, female, b.slot) != b.slot)
				tex[i] = queensHead(img, frame);
			else
				tex[i] = breedPicture(img, frame);
			have[i] = (bool)tex[i];
		}
	}
	if (!have[0] || !have[1])
		return ImVec2(0, 0);
	int px[14] = {}, py[14] = {};
	for (int i = 1; i < 14; i++) {
		const FullPart& part = FULL_PARTS[i];
		if (!have[i] || !have[part.parent]) {
			have[i] = false;
			continue;
		}
		int ax = (int)att[i].attachments[frame][0], ay = (int)att[i].attachments[frame][1];
		const attFile& pa = att[part.parent];
		int jx = px[part.parent] + (int)pa.attachments[frame][part.attorder * 2];
		int jy = py[part.parent] + (int)pa.attachments[frame][part.attorder * 2 + 1];
		px[i] = jx - ax;
		py[i] = jy - ay;
	}
	int lx = 1 << 20, ly = 1 << 20, hx = -(1 << 20), hy = -(1 << 20);
	for (int i = 0; i < 14; i++)
		if (have[i]) {
			lx = std::min(lx, px[i]);
			ly = std::min(ly, py[i]);
			hx = std::max(hx, px[i] + (int)tex[i].width);
			hy = std::max(hy, py[i] + (int)tex[i].height);
		}
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImGui::KeepLeftToRight kept(at.x, at.x + (hx - lx) * scale);
	for (int i : ZORDER[DirectionOf(facing)])
		if (have[i]) {
			ImVec2 p0 = at + ImVec2((px[i] - lx) * scale, (py[i] - ly) * scale);
			dl->AddImage(tex[i].as<ImTextureID>(), p0, p0 + ImVec2(tex[i].width * scale, tex[i].height * scale));
		}
	return ImVec2((hx - lx) * scale, (hy - ly) * scale);
}

static const char* partName(char p) {
	switch (p) {
		case 'a': return "head";
		case 'b': return "body";
		case 'c': case 'd': case 'e': case 'f': case 'g': case 'h': return "legs";
		case 'i': case 'j': case 'k': case 'l': return "arms";
		case 'm': case 'n': return "tail";
		default: return "head extras";
	}
}

// ---- importing ---------------------------------------------------------------------

struct ImportFile {
	std::string name; // file name only
	std::vector<uint8_t> data;
};

struct ImportGroup {
	int species = 0, slot = 0, target = 0;
	// the set the pack filed it in, when a norn breed filed in another set
	// is installed in the norn set instead (species is then 0)
	int fromSpecies = -1;
	int srcSpecies() const { return fromSpecies >= 0 ? fromSpecies : species; }
	std::vector<size_t> files;
	bool install = true;
	// checks made when the pack is read: its own slot is taken (clash); a
	// breed already installed has the same files (sameAs: its slot; sameFiles
	// of them identical, all of them for a duplicate); asked once the owner
	// has answered the question about it
	bool clash = false, asked = false;
	int sameAs = -1, sameFiles = 0;
	// installed in the Overrides folder in its own slot, in place of the
	// game's own breed there (the Frog Norns V3 pack in C2's frog norn slot
	// l; BreedPacks.cpp)
	bool inPlaceOfGame = false;
	// a stray file or two from another slot, not a breed (BreedImportRules.h):
	// left out unless the player ticks it; strayParts says what it holds
	bool stray = false;
	std::string strayParts;
	// pictures for a breed already here (its slot), not a breed (breedToPatch)
	int patches = -1;
	bool duplicate() const { return sameAs >= 0 && sameFiles == (int)files.size(); }
};

// a genome in the pack that uses a slot a breed imported earlier was moved
// out of: it may mean that breed (by its old letter)
struct SlotQuestion {
	int species = 0, slot = 0, movedTo = 0;
	std::string breed, genomes;
	bool remap = false;
};

struct ImportPlan {
	std::string source; // what was picked, for the registry
	char name[64] = {};
	std::vector<ImportFile> files;
	std::vector<ImportGroup> groups;
	std::vector<size_t> genomes, notes, eggs, cobs, skipped;
	std::vector<std::string> problems;
	std::vector<std::string> brain; // its genome's brain add-ons and the roles they get (BrainProfiles.h)
	std::vector<SlotQuestion> slotQuestions;
	int asking = -1; // the group the slot dialog is asking about
	// an earlier release of the Borg Norns than the latest (BorgNorns.h):
	// its version, as far as it says; asked about first
	bool oldBorg = false;
	std::string borgVersion;
	// the set and slot of an earlier version, which it takes: of the Borg
	// Norns, or of a breed made in Zeetures (and what that one's version was)
	int replaces = -1, replacesSpecies = 0;
	std::string replacesVersion;
	bool takesPlace(const ImportGroup& g) const { return replaces >= 0 && g.target == replaces && g.species == replacesSpecies; }
	// a breed made in Zeetures: the file (breed.zeetures) with its rules,
	// egg, voice and the rest (BreedTraits.h), and what it says
	int traitsFile = -1;
	BreedTraits::Traits traits;
};

static std::unique_ptr<ImportPlan> s_plan;
static std::string s_breed_message;
// picks still to be looked at, one import each (BreedImportTurns), and
// whether the open one is one of several
static std::vector<std::vector<std::string>> s_turns;
static bool s_several = false;

static std::mutex s_pick_mutex;
static std::vector<std::string> s_picked;

static void SDLCALL BreedFilesChosen(void*, const char* const* files, int) {
	if (!files)
		return;
	std::lock_guard<std::mutex> lock(s_pick_mutex);
	for (const char* const* f = files; *f; f++)
		s_picked.push_back(*f);
}

static std::vector<uint8_t> readAll(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static uint32_t le32(const std::vector<uint8_t>& d, size_t p) {
	return d[p] | (d[p + 1] << 8) | (d[p + 2] << 16) | ((uint32_t)d[p + 3] << 24);
}
static uint16_t le16(const std::vector<uint8_t>& d, size_t p) {
	return (uint16_t)(d[p] | (d[p + 1] << 8));
}

// the most a zip or an installer may unpack to, for one file and in all: a
// few hundred bytes can claim to be, or unpack to, gigabytes
static constexpr size_t MOST_IN_ONE = 256u << 20, MOST_IN_ALL = 1024u << 20;

// the files in a zip (stored or deflated), names without folders
static bool readZip(const std::vector<uint8_t>& z, std::vector<ImportFile>& out, std::string& err) {
	if (z.size() < 22) {
		err = "too small to be a zip";
		return false;
	}
	size_t eocd = std::string::npos;
	for (size_t i = z.size() - 22 + 1; i-- > 0 && z.size() - i < 70000;)
		if (le32(z, i) == 0x06054b50) {
			eocd = i;
			break;
		}
	if (eocd == std::string::npos) {
		err = "no zip directory found";
		return false;
	}
	size_t count = le16(z, eocd + 10), total = 0;
	size_t p = le32(z, eocd + 16);
	for (size_t n = 0; n < count; n++) {
		if (p + 46 > z.size() || le32(z, p) != 0x02014b50) {
			err = "damaged zip directory";
			return false;
		}
		int method = le16(z, p + 10);
		uint32_t csize = le32(z, p + 20), usize = le32(z, p + 24);
		size_t nlen = le16(z, p + 28), elen = le16(z, p + 30), clen = le16(z, p + 32);
		const size_t local = le32(z, p + 42);
		if (p + 46 + nlen > z.size()) {
			err = "damaged zip directory";
			return false;
		}
		std::string name(z.begin() + p + 46, z.begin() + p + 46 + nlen);
		p += 46 + nlen + elen + clen;
		if (name.empty() || name.back() == '/')
			continue;
		if (local + 30 > z.size() || le32(z, local) != 0x04034b50)
			continue;
		size_t data = local + 30 + le16(z, local + 26) + le16(z, local + 28);
		if (data + csize > z.size())
			continue;
		// (a size no deflated data of this length can have, or more than any
		// breed needs: not made room for)
		if (usize > MOST_IN_ONE || (method == 8 && usize / 1032 > (size_t)csize + 64) || (total += method == 0 ? csize : usize) > MOST_IN_ALL) {
			err = "too large, or damaged";
			return false;
		}
		ImportFile f;
		f.name = plainFileName(name);
		if (f.name.empty())
			continue;
		if (method == 0) {
			f.data.assign(z.begin() + data, z.begin() + data + csize);
		} else if (method == 8) {
			f.data.resize(usize);
			z_stream zs{};
			if (inflateInit2(&zs, -15) != Z_OK)
				continue;
			zs.next_in = const_cast<Bytef*>(z.data() + data);
			zs.avail_in = csize;
			zs.next_out = f.data.data();
			zs.avail_out = usize;
			int r = inflate(&zs, Z_FINISH);
			inflateEnd(&zs);
			if (r != Z_STREAM_END)
				continue;
		} else {
			continue;
		}
		out.push_back(std::move(f));
	}
	return true;
}

std::vector<uint8_t> KitWriteZip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
	std::vector<uint8_t> out, directory;
	auto put16 = [](std::vector<uint8_t>& o, uint32_t v) { o.push_back(v & 255), o.push_back((v >> 8) & 255); };
	auto put32 = [&](std::vector<uint8_t>& o, uint32_t v) { put16(o, v & 0xffff), put16(o, v >> 16); };
	const std::time_t now = std::time(nullptr);
	const std::tm* t = std::localtime(&now);
	const uint32_t time = t ? (t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2) : 0;
	const uint32_t date = t && t->tm_year >= 80 ? ((t->tm_year - 80) << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday : 33;
	for (auto& [name, data] : files) {
		std::vector<uint8_t> packed(compressBound((uLong)data.size()) + 16);
		z_stream zs{};
		bool deflated = false;
		if (deflateInit2(&zs, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
			zs.next_in = const_cast<Bytef*>(data.data());
			zs.avail_in = (uInt)data.size();
			zs.next_out = packed.data();
			zs.avail_out = (uInt)packed.size();
			deflated = deflate(&zs, Z_FINISH) == Z_STREAM_END && zs.total_out < data.size();
			packed.resize(zs.total_out);
			deflateEnd(&zs);
		}
		const std::vector<uint8_t>& body = deflated ? packed : data;
		const uint32_t crc = (uint32_t)crc32(crc32(0, nullptr, 0), data.data(), (uInt)data.size()), at = (uint32_t)out.size();
		auto shared = [&](std::vector<uint8_t>& o) { // (the same in both headers)
			put16(o, 20), put16(o, 0x800), put16(o, deflated ? 8 : 0), put16(o, time), put16(o, date);
			put32(o, crc), put32(o, (uint32_t)body.size()), put32(o, (uint32_t)data.size());
			put16(o, (uint32_t)name.size()), put16(o, 0);
		};
		put32(out, 0x04034b50), shared(out);
		out.insert(out.end(), name.begin(), name.end());
		out.insert(out.end(), body.begin(), body.end());
		put32(directory, 0x02014b50), put16(directory, 20), shared(directory);
		put16(directory, 0), put16(directory, 0), put16(directory, 0), put32(directory, 0), put32(directory, at);
		directory.insert(directory.end(), name.begin(), name.end());
	}
	const uint32_t at = (uint32_t)out.size();
	out.insert(out.end(), directory.begin(), directory.end());
	put32(out, 0x06054b50), put16(out, 0), put16(out, 0), put16(out, (uint32_t)files.size()), put16(out, (uint32_t)files.size());
	put32(out, (uint32_t)directory.size()), put32(out, at), put16(out, 0);
	return out;
}

bool KitReadZip(const std::vector<uint8_t>& zip, std::vector<std::pair<std::string, std::vector<uint8_t>>>& out, std::string& err) {
	std::vector<ImportFile> files;
	if (!readZip(zip, files, err))
		return false;
	for (auto& f : files)
		out.push_back({f.name, std::move(f.data)});
	return true;
}

// The self-extracting installers some C2 add-ons came as (Windows
// programs, never run here): after the program's own sections comes a zlib
// stream and an 8-byte trailer (the stream's offset, then "dbrf"). The stream
// holds three length-prefixed strings (title, credits, description), a file
// count, then each file as a length-prefixed name, a 32-bit size and its
// bytes. Found in "Boney Grendels.exe" (owner, 2026-11-09).
static bool readInstaller(const std::vector<uint8_t>& exe, std::vector<ImportFile>& out, std::string& err) {
	if (exe.size() < 64 || exe[0] != 'M' || exe[1] != 'Z') {
		err = "not a Windows program";
		return false;
	}
	if (std::memcmp(&exe[exe.size() - 4], "dbrf", 4) != 0) {
		err = "not an installer this can read";
		return false;
	}
	uint32_t start = le32(exe, exe.size() - 8);
	if (start >= exe.size() - 8) {
		err = "damaged installer";
		return false;
	}
	std::vector<uint8_t> raw;
	z_stream zs{};
	if (inflateInit(&zs) != Z_OK) {
		err = "zlib";
		return false;
	}
	zs.next_in = const_cast<uint8_t*>(&exe[start]);
	zs.avail_in = (uInt)(exe.size() - 8 - start);
	uint8_t buf[65536];
	int r;
	do {
		zs.next_out = buf;
		zs.avail_out = sizeof(buf);
		r = inflate(&zs, Z_NO_FLUSH);
		if (r != Z_OK && r != Z_STREAM_END)
			break;
		raw.insert(raw.end(), buf, buf + (sizeof(buf) - zs.avail_out));
		if (raw.size() > MOST_IN_ALL) {
			inflateEnd(&zs);
			err = "too large, or damaged";
			return false;
		}
	} while (r != Z_STREAM_END);
	inflateEnd(&zs);
	if (r != Z_STREAM_END) {
		err = "damaged installer data";
		return false;
	}
	size_t p = 0;
	auto u32 = [&](uint32_t& v) {
		if (p + 4 > raw.size())
			return false;
		v = le32(raw, p);
		p += 4;
		return true;
	};
	auto str = [&](std::string& s) {
		uint32_t n;
		if (!u32(n) || n > raw.size() - p)
			return false;
		s.assign((const char*)&raw[p], n);
		p += n;
		return true;
	};
	std::string title, credits, about;
	uint32_t count;
	if (!str(title) || !str(credits) || !str(about) || !u32(count)) {
		err = "damaged installer contents";
		return false;
	}
	for (uint32_t i = 0; i < count; i++) {
		ImportFile f;
		uint32_t size;
		if (!str(f.name) || !u32(size) || size > raw.size() - p) {
			err = "damaged installer contents";
			return false;
		}
		f.data.assign(raw.begin() + p, raw.begin() + p + size);
		p += size;
		// (a plain file name, whatever folder it gives: it goes where a file
		// of its kind belongs, never elsewhere)
		f.name = plainFileName(f.name);
		if (!f.name.empty())
			out.push_back(std::move(f));
	}
	return true;
}

bool KitReadInstaller(const std::vector<uint8_t>& exe, std::vector<std::pair<std::string, std::vector<uint8_t>>>& out, std::string& err) {
	std::vector<ImportFile> files;
	if (!readInstaller(exe, files, err))
		return false;
	for (auto& f : files)
		out.push_back({f.name, std::move(f.data)});
	return true;
}

// An exported creature (.exp) carries its genome as a CGenome record: the
// genes, without the genome file's "dna2" header, ending in "gend". Breeds
// that come without a genome file (goat norns, Kai norns) still have their
// sample creatures' genomes here; this makes a genome file of the first.

static void gather(const fs::path& path, ImportPlan& plan) {
	std::error_code ec;
	if (fs::is_directory(path, ec)) {
		for (auto& e : fs::recursive_directory_iterator(path, ec))
			if (e.is_regular_file())
				gather(e.path(), plan);
		return;
	}
	std::string ext = to_ascii_lowercase(path.extension().string());
	if (ext == ".zip") {
		std::string err;
		size_t first = plan.files.size();
		if (!readZip(readAll(path), plan.files, err))
			plan.problems.push_back(fmt::format("{}: {}", path.filename().string(), err));
		// an installer or zip inside it is opened too (the MerNorns' zip
		// holds only mernorns.exe, an old add-on installer)
		for (size_t i = first; i < plan.files.size();) {
			std::string inner = to_ascii_lowercase(fs::path(plan.files[i].name).extension().string());
			if (inner != ".exe" && inner != ".zip") {
				i++;
				continue;
			}
			std::vector<uint8_t> data = std::move(plan.files[i].data);
			std::string name = plan.files[i].name;
			plan.files.erase(plan.files.begin() + i);
			std::vector<ImportFile> got;
			std::string ierr, zerr;
			if ((inner == ".exe" && readInstaller(data, got, ierr)) || readZip(data, got, zerr)) {
				for (auto& f : got)
					plan.files.push_back(std::move(f));
			} else
				plan.problems.push_back(fmt::format("{}: {}", fs::path(name).filename().string(), inner == ".exe" ? ierr : zerr));
		}
		return;
	}
	if (ext == ".exe") { // a self-extracting zip, or an old add-on installer (read, never run)
		std::string err, zerr;
		auto data = readAll(path);
		if (!readInstaller(data, plan.files, err) && !readZip(data, plan.files, zerr))
			plan.problems.push_back(fmt::format("{}: {}", path.filename().string(), err));
		return;
	}
	if (ext == ".cob") {
		try {
			c2cobfile cob(path);
			int n = 0;
			for (auto b : cob.blocks) {
				if (b->type != "file")
					continue;
				cobFileBlock f(b);
				if (f.filetype != 0)
					continue; // sounds: not part of a breed
				const std::string name = plainFileName(f.filename);
				if (name.empty())
					continue;
				unsigned char* d = f.getFileContents();
				plan.files.push_back({name, std::vector<uint8_t>(d, d + f.filesize)});
				n++;
			}
			if (n == 0)
				plan.problems.push_back(fmt::format("{} holds no pictures (an object, not a breed?)", path.filename().string()));
		} catch (std::exception& e) {
			plan.problems.push_back(fmt::format("{}: {}", path.filename().string(), e.what()));
		}
		return;
	}
	plan.files.push_back({path.filename().string(), readAll(path)});
}

static bool slotFree(int species, int slot, const ImportPlan* plan, const ImportGroup* self) {
	if (const BreedInfo* b = FindBreed(species, slot))
		if (b->inGame || b->inUser)
			return false;
	if (plan)
		for (auto& g : plan->groups)
			if (&g != self && g.install && g.species == species && g.target == slot)
				return false;
	return true;
}

static int firstFreeSlot(int species, const ImportPlan* plan, const ImportGroup* self) {
	for (int s = 0; s < BREED_SLOTS; s++)
		if (slotFree(species, s, plan, self))
			return s;
	return -1;
}

// a slot for a breed of a pack: typed, or chosen from those that are free
static bool importSlotBox(const char* id, int& target, const ImportPlan& plan, const ImportGroup& g, std::string& problem) {
	std::set<int> used;
	for (auto& b : KnownBreeds())
		if (b.species == g.species)
			used.insert(b.slot);
	for (auto& o : plan.groups)
		if (o.species == g.species)
			used.insert(o.target);
	ImGui::PushID(plan.source.c_str()); // (another pack: nothing left in the field of the one before)
	const bool usable = SlotBox(id, target, used, [&](int s) -> std::string {
		if (slotFree(g.species, s, &plan, &g))
			return "";
		const BreedInfo* b = FindBreed(g.species, s);
		return fmt::format("{} is taken by {}.", breedSlotName(s), b && (b->inGame || b->inUser) ? BreedLabel(*b) : "another breed here"); }, &problem);
	ImGui::PopID();
	return usable;
}

// ... and for one that is installed, to move it to (in any set)
static bool moveSlotBox(const char* id, int& to, int species, std::string& problem) {
	std::set<int> used;
	for (auto& b : KnownBreeds())
		if (b.species == species)
			used.insert(b.slot);
	return SlotBox(id, to, used, [&](int s) -> std::string {
		const BreedInfo* b = FindBreed(species, s);
		return b ? fmt::format("{} is taken by {}.", breedSlotName(s), BreedLabel(*b)) : ""; }, &problem);
}

static std::string renamed(const std::string& name, int target, int species = -1);

// an installed breed file (the game's folders or the user's), by name;
// empty if there is none
static std::vector<uint8_t> installedBreedFile(const std::string& name) {
	bool att = to_ascii_lowercase(fs::path(name).extension().string()) == ".att";
	{
		std::error_code ec;
		fs::path p = case_insensitive_filesystem::canonical(BreedDataSubdir(getUserDataDir() / "Overrides", att ? "Body Data" : "Images") / name, ec);
		if (!ec && fs::is_regular_file(p, ec))
			return readAll(p);
	}
	for (auto& d : data_directories) {
		std::error_code ec;
		fs::path p = case_insensitive_filesystem::canonical(BreedDataSubdir(d.main, att ? "Body Data" : "Images") / name, ec);
		if (!ec && fs::is_regular_file(p, ec))
			return readAll(p);
	}
	return {};
}

// Is this breed already installed? Each installed breed of the species is
// compared file by file with the pack's (under that breed's letter): the
// one with the most identical files is noted. Only breeds whose first
// file matches are compared in full.
static void findSameBreed(const ImportPlan& plan, ImportGroup& g) {
	if (g.files.empty())
		return;
	for (auto& b : KnownBreeds()) {
		if (b.species != g.species)
			continue;
		auto& first = plan.files[g.files[0]];
		// (by the set it goes in: a norn breed filed as ettins was never
		// known for one already here)
		if (installedBreedFile(renamed(first.name, b.slot, g.species)) != first.data)
			continue;
		int same = 0;
		for (size_t i : g.files)
			if (installedBreedFile(renamed(plan.files[i].name, b.slot, g.species)) == plan.files[i].data)
				same++;
		if (same > g.sameFiles) {
			g.sameFiles = same;
			g.sameAs = b.slot;
		}
	}
}

// genomes and eggs in the pack that use a slot no breed in the pack fills,
// where an earlier import was moved out of that slot
static void findSlotQuestions(ImportPlan& plan) {
	std::map<std::pair<int, int>, std::string> uses;
	auto note = [&](const std::vector<uint8_t>& genome, const std::string& file) {
		for (auto& k : GenomeAppearanceSlots(genome)) {
			auto& u = uses[k];
			if (u.find(file) == std::string::npos)
				u += (u.empty() ? "" : ", ") + file;
		}
	};
	for (size_t i : plan.genomes)
		note(plan.files[i].data, plan.files[i].name);
	for (size_t i : plan.eggs)
		C2EggWithGenomes(plan.files[i].data, [&](const std::vector<uint8_t>& g) {
			note(g, plan.files[i].name);
			return g;
		});
	for (auto& [k, files] : uses) {
		bool inPack = false;
		for (auto& g : plan.groups)
			inPack |= g.species == k.first && g.slot == k.second;
		if (inPack)
			continue;
		for (auto& b : KnownBreeds()) {
			if (!b.imported || b.species != k.first || b.origSlot != k.second || b.slot == k.second)
				continue;
			SlotQuestion q;
			q.species = k.first;
			q.slot = k.second;
			q.movedTo = b.slot;
			q.breed = BreedLabel(b);
			q.genomes = files;
			// if nothing is in the old slot here, the moved breed is surely meant
			const BreedInfo* there = FindBreed(k.first, k.second);
			q.remap = !there || !(there->inGame || there->inUser);
			plan.slotQuestions.push_back(q);
		}
	}
}

// the sizes of an .s16 or .c16 file's first ten pictures; empty if it is neither
static std::vector<std::pair<int, int>> pictureSizes(const ImportFile& f) {
	std::vector<std::pair<int, int>> sizes;
	const bool c16 = to_ascii_lowercase(fs::path(f.name).extension().string()) == ".c16";
	if (f.data.size() < 6 || to_ascii_lowercase(fs::path(f.name).extension().string()) == ".png")
		return sizes;
	const int n = std::min(10, (int)le16(f.data, 4));
	for (size_t p = 6; (int)sizes.size() < n && p + 8 <= f.data.size();) {
		const int w = le16(f.data, p + 4), h = le16(f.data, p + 6);
		sizes.push_back({w, h});
		p += 8 + (c16 && h > 0 ? 4 * (size_t)(h - 1) : 0);
	}
	return sizes;
}

// how unlike in size two parts' pictures are: 0 the same, 0.1 about a tenth
static float sizesApart(const std::vector<std::pair<int, int>>& a, const std::vector<std::pair<int, int>>& b) {
	const size_t n = std::min(a.size(), b.size());
	if (n == 0)
		return 99;
	float sum = 0;
	for (size_t i = 0; i < n; i++)
		sum += std::fabs(std::log(std::max(1, a[i].first) / (float)std::max(1, b[i].first))) + std::fabs(std::log(std::max(1, a[i].second) / (float)std::max(1, b[i].second)));
	return sum / (2 * n);
}

// Files under another set or slot that the pack's breed lacks, put in their
// place (BreedImportRules.h). A picture must also be about the size of the
// same limb on the other side.
static void placeMisfiled(ImportPlan& plan) {
	if (plan.groups.size() < 2)
		return;
	size_t mainAt = 0;
	for (size_t i = 1; i < plan.groups.size(); i++)
		if (plan.groups[i].files.size() > plan.groups[mainAt].files.size())
			mainAt = i;
	auto facts = [&](size_t file) {
		BreedPartFile p;
		int species, slot;
		ParseBreedFileName(plan.files[file].name, p.part, species, p.female, p.stage, slot);
		p.bodyData = to_ascii_lowercase(fs::path(plan.files[file].name).extension().string()) == ".att";
		return p;
	};
	std::map<BreedPartFile, size_t> have;
	std::set<BreedPartFile> breed;
	for (size_t i : plan.groups[mainAt].files)
		if (auto p = facts(i); breed.insert(p).second)
			have[p] = i;
	auto partner = [](char c) {
		static const std::string left = "cdeij", right = "fghkl";
		if (size_t k = left.find(c); k != std::string::npos)
			return right[k];
		if (size_t k = right.find(c); k != std::string::npos)
			return left[k];
		return c;
	};
	std::vector<size_t> order; // (the same set's first)
	for (bool same : {true, false})
		for (size_t gi = 0; gi < plan.groups.size(); gi++)
			if (gi != mainAt && (plan.groups[gi].srcSpecies() == plan.groups[mainAt].srcSpecies()) == same && plan.groups[gi].files.size() * 2 < plan.groups[mainAt].files.size())
				order.push_back(gi);
	for (size_t gi : order) {
		auto& g = plan.groups[gi];
		for (auto it = g.files.begin(); it != g.files.end();) {
			const BreedPartFile p = facts(*it);
			bool fits = MisfiledPartFits(breed, p);
			if (fits && !p.bodyData) {
				BreedPartFile other = p;
				other.part = partner(p.part);
				fits = other.part != p.part && have.count(other) && sizesApart(pictureSizes(plan.files[*it]), pictureSizes(plan.files[have[other]])) < 0.12f;
			}
			if (!fits) {
				++it;
				continue;
			}
			auto& f = plan.files[*it];
			const std::string was = f.name;
			f.name = renamed(f.name, plan.groups[mainAt].slot, plan.groups[mainAt].srcSpecies());
			fmt::print("* Breed import: {} is the breed's missing {}\n", was, f.name);
			breed.insert(p);
			have[p] = *it;
			plan.groups[mainAt].files.push_back(*it);
			it = g.files.erase(it);
		}
	}
	plan.groups.erase(std::remove_if(plan.groups.begin(), plan.groups.end(), [](const ImportGroup& g) { return g.files.empty(); }), plan.groups.end());
}

// A few pictures for a breed already here (the Ivy Norns' patch: seven, in
// the slot the breed had in its own pack), not a breed: with no body to
// show, they were put in a slot of their own and shown on another breed's
// body. The breed is the one that came from that set and slot whose
// pictures are of the same sizes; -1 if there is none.
static int breedToPatch(const ImportPlan& plan, const ImportGroup& g) {
	int pictures = 0;
	for (size_t i : g.files) {
		const std::string name = to_ascii_lowercase(plan.files[i].name);
		if (name.size() > 4 && name.substr(name.size() - 4) == ".att")
			continue;
		if (name[0] == 'b')
			return -1;
		pictures++;
	}
	if (pictures == 0 || pictures > 40)
		return -1;
	for (auto& b : KnownBreeds()) {
		if (!b.imported || b.species != g.species || (b.origSlot >= 0 ? b.origSlot : b.slot) != g.slot || (b.origSpecies >= 0 ? b.origSpecies : b.species) != g.srcSpecies())
			continue;
		int alike = 0;
		for (size_t i : g.files) {
			const ImportFile there{plan.files[i].name, installedBreedFile(renamed(plan.files[i].name, b.slot, b.species))};
			alike += sizesApart(pictureSizes(plan.files[i]), pictureSizes(there)) < 0.12f;
		}
		if (alike * 2 >= pictures)
			return b.slot;
	}
	return -1;
}

static const BreedInfo* oldBorgInstalled();

// The version already here of a breed made in Zeetures (SameZeeturesBreed),
// or null: the one in the slot the pack asks for, if there are several
static const BreedInfo* earlierVersionOf(const ImportPlan& plan, const ImportGroup& g) {
	const BreedInfo* found = nullptr;
	for (auto& b : KnownBreeds()) {
		if (!b.imported || b.inGame || b.species != g.species)
			continue;
		const BreedTraits::Traits* t = BreedTraits::of(b.species, b.slot);
		if (!t || BreedNameKey(t->name) != BreedNameKey(plan.traits.name))
			continue;
		const bool common = std::any_of(g.files.begin(), g.files.end(), [&](size_t i) { return installedBreedFile(renamed(plan.files[i].name, b.slot)) == plan.files[i].data; });
		if (SameZeeturesBreed(plan.traits.name, plan.traits.author, t->name, t->author, common) && (!found || b.slot == g.slot))
			found = &b;
	}
	return found;
}

// It takes that one's place, unless it lacks pictures that one has. An
// earlier version than the one here is left out unless the player ticks it.
static void takeEarliersPlace(ImportPlan& plan) {
	for (auto& g : plan.groups) {
		if (g.stray)
			continue;
		const BreedInfo* was = plan.traitsFile >= 0 ? earlierVersionOf(plan, g) : nullptr;
		if (!was)
			return;
		std::string version = BreedTraits::of(was->species, was->slot)->version;
		if (version.empty())
			version = "1.0";
		std::set<std::string> have;
		for (size_t i : g.files)
			have.insert(to_ascii_lowercase(fs::path(renamed(plan.files[i].name, was->slot)).filename().string()));
		g.asked = true;
		for (auto& f : was->files) {
			char part;
			int species, stage, slot;
			bool female;
			const std::string name = fs::path(f).filename().string();
			if (ParseBreedFileName(name, part, species, female, stage, slot) && !have.count(to_ascii_lowercase(name))) {
				g.install = false;
				plan.problems.push_back(fmt::format("Some of its pictures are missing, so your version {} stays as it is.", version));
				return;
			}
		}
		g.target = plan.replaces = was->slot;
		plan.replacesSpecies = was->species;
		plan.replacesVersion = version;
		g.install = !EarlierVersion(plan.traits.version, version);
		return; // (one breed to a package)
	}
}

// a breed made in Zeetures has this file
static bool isTraitsFile(const std::string& name) {
	return name != Builder::MIX_FILE && to_ascii_lowercase(fs::path(name).extension().string()) == ".zeetures";
}

// what was picked, as imports to look at one after another
static void takePicks(const std::vector<std::string>& picked) {
	std::vector<std::pair<std::string, bool>> packs;
	auto add = [&](const fs::path& p) {
		bool zeetures = false;
		if (to_ascii_lowercase(p.extension().string()) == ".zip") {
			ImportPlan in;
			gather(p, in);
			for (auto& f : in.files)
				zeetures |= isTraitsFile(f.name);
		}
		packs.push_back({p.string(), zeetures});
	};
	for (auto& p : picked) {
		std::error_code ec;
		if (!fs::is_directory(p, ec)) {
			add(p);
			continue;
		}
		std::vector<fs::path> in;
		for (auto& e : fs::recursive_directory_iterator(p, ec))
			if (e.is_regular_file())
				in.push_back(e.path());
		std::sort(in.begin(), in.end());
		size_t was = packs.size();
		for (auto& f : in)
			add(f);
		// (nothing of ours in it: the folder, by its own name)
		if (std::none_of(packs.begin() + was, packs.end(), [](auto& k) { return k.second; })) {
			packs.resize(was);
			packs.push_back({p, false});
		}
	}
	s_plan.reset();
	s_turns = BreedImportTurns(packs);
	s_several = s_turns.size() > 1;
	if (s_several)
		s_breed_message.clear();
}

static void planImport(const std::vector<std::string>& picked) {
	auto plan = std::make_unique<ImportPlan>();
	for (auto& p : picked) {
		gather(p, *plan);
		if (!plan->source.empty())
			plan->source += ", ";
		plan->source += fs::path(p).filename().string();
	}
	// (several breeds of ours in one zip or folder, which would be mixed up)
	if (std::count_if(plan->files.begin(), plan->files.end(), [](auto& f) { return isTraitsFile(f.name); }) > 1) {
		plan->files.clear();
		plan->problems.push_back("There is more than one breed made in Zeetures in it. Import each breed's own zip.");
		s_plan = std::move(plan);
		return;
	}
	std::string base = picked.empty() ? "Imported breed" : fs::path(picked[0]).stem().string();
	std::snprintf(plan->name, sizeof(plan->name), "%s", base.c_str());
	// (a breed mixed from the game's own: those parts, from this copy of it)
	for (size_t i = 0, n = plan->files.size(); i < n; i++)
		if (plan->files[i].name == Builder::MIX_FILE) {
			std::string note;
			for (auto& [name, data] : Builder::FilesOfMix(std::string(plan->files[i].data.begin(), plan->files[i].data.end()), note))
				plan->files.push_back({name, std::move(data)});
			if (!note.empty())
				plan->problems.push_back(note);
		}
	std::map<std::pair<int, int>, size_t> groupOf;
	std::vector<ImportFile> exportGenomes;
	for (size_t i = 0; i < plan->files.size(); i++) {
		auto& f = plan->files[i];
		std::string ext = to_ascii_lowercase(fs::path(f.name).extension().string());
		char part;
		int species, stage, slot;
		bool female;
		if ((ext == ".s16" || ext == ".c16" || ext == ".png" || ext == ".att") && ParseBreedFileName(f.name, part, species, female, stage, slot)) {
			auto key = std::make_pair(species, slot);
			if (!groupOf.count(key)) {
				groupOf[key] = plan->groups.size();
				ImportGroup g;
				g.species = species;
				g.slot = g.target = slot;
				plan->groups.push_back(g);
			}
			// (a picture there twice, for 15-bit and for 16-bit colour: the
			// 16-bit one, as the game's own are)
			auto& files = plan->groups[groupOf[key]].files;
			const std::string name = to_ascii_lowercase(f.name);
			auto twin = std::find_if(files.begin(), files.end(), [&](size_t k) { return to_ascii_lowercase(plan->files[k].name) == name; });
			auto is555 = [&](size_t k) { return ext == ".s16" && plan->files[k].data.size() >= 4 && le32(plan->files[k].data, 0) == 0; };
			if (twin == files.end())
				files.push_back(i);
			else if (is555(*twin) && !is555(i) && plan->files[i].data.size() == plan->files[*twin].data.size())
				*twin = i;
		} else if (f.name == Builder::MIX_FILE) {
			continue; // (used above)
		} else if (ext == ".zeetures" && plan->traitsFile < 0) {
			plan->traitsFile = (int)i;
			plan->traits = BreedTraits::read(std::string(f.data.begin(), f.data.end()));
			if (!plan->traits.name.empty())
				std::snprintf(plan->name, sizeof(plan->name), "%s", plan->traits.name.c_str());
			if (plan->traits.version.empty())
				plan->traits.version = "1.0";
		} else if (ext == ".gen") {
			plan->genomes.push_back(i);
		} else if (ext == ".gno") {
			plan->notes.push_back(i);
		} else if (ext == ".egg") {
			plan->eggs.push_back(i);
		} else if (ext == ".cob") {
			plan->cobs.push_back(i); // an object that comes with the breed (an update, a toy)
		} else if (ext == ".exp") {
			// a sample creature: its genome, for the breed's eggs
			auto g = GenomeFromExport(f.data);
			if (g.empty()) {
				plan->skipped.push_back(i);
				continue;
			}
			exportGenomes.push_back({fs::path(f.name).stem().string() + ".gen", g});
			plan->skipped.push_back(i);
		} else {
			plan->skipped.push_back(i);
		}
	}
	if (plan->traitsFile >= 0) // (its egg's picture and its sounds, and its readme, are not strays)
		std::erase_if(plan->skipped, [&](size_t i) {
			bool own = plan->files[i].name == plan->traits.egg.picture || plan->files[i].name == "readme.txt";
			for (auto& [k, n] : plan->traits.voice.sounds)
				own |= n == plan->files[i].name;
			for (auto& which : plan->traits.flightPictures) // (their body with its wings open)
				for (const char* ext : {".s16", ".att"})
					own |= plan->files[i].name == BreedTraits::flightFile(which) + ext;
			return own;
		});
	// genomes from the sample creatures come after any genome files (the
	// first genome is the breed's)
	for (auto& g : exportGenomes) {
		plan->files.push_back(std::move(g));
		plan->genomes.push_back(plan->files.size() - 1);
	}
	// a norn breed (by its first genome) filed in another picture set goes
	// to the norn set (owner, 2026-11-11); a clash there asks for a letter
	// (a pack with no genome file: the first genome in its eggs; 2026-12-23)
	int genus = plan->genomes.empty() ? -1 : GenomeGenus(plan->files[plan->genomes[0]].data);
	if (plan->genomes.empty())
		for (size_t i : plan->eggs)
			C2EggWithGenomes(plan->files[i].data, [&](const std::vector<uint8_t>& g) {
				if (genus < 0)
					genus = GenomeGenus(g);
				return g;
			});
	// (and one filed in the geat set with nothing to say what it is, the
	// SkeleNorns: the game has no geats, and its authors used the set for norns)
	for (auto& g : plan->groups)
		if (genus < 0 && g.species == 3)
			genus = 0;
	if (genus == 0)
		for (auto& g : plan->groups)
			if (g.species != 0) {
				g.fromSpecies = g.species;
				g.species = 0;
			}
	placeMisfiled(*plan);
	// stray files from another slot, not a breed of their own: left out
	// (BreedImportRules.h), before slots are chosen, so they take none
	{
		std::set<std::pair<int, int>> used; // (the pack's own sets and slots)
		for (size_t i : plan->genomes)
			for (auto& k : GenomeAppearanceSlots(plan->files[i].data))
				used.insert(k);
		for (size_t i : plan->eggs)
			C2EggWithGenomes(plan->files[i].data, [&](const std::vector<uint8_t>& g) {
				for (auto& k : GenomeAppearanceSlots(g))
					used.insert(k);
				return g;
			});
		std::vector<PackSlotGroup> facts;
		for (auto& g : plan->groups) {
			PackSlotGroup f;
			f.usedByGenome = used.count({g.srcSpecies(), g.slot}) > 0;
			for (size_t i : g.files) {
				f.files++;
				if (to_ascii_lowercase(fs::path(plan->files[i].name).extension().string()) == ".att")
					f.bodyData++;
				else
					f.parts.insert((char)(plan->files[i].name[0] | 0x20));
			}
			facts.push_back(f);
		}
		// (an object's picture whose name only looks like a body part's, not a
		// breed's nor new pictures for one here: BreedSlots.h)
		for (size_t gi = plan->groups.size(); gi-- > 0;) {
			const ImportGroup& g = plan->groups[gi];
			auto here = [&](const BreedInfo& b) { return b.imported && (b.origSlot >= 0 ? b.origSlot : b.slot) == g.slot; };
			if (!slotMayBeAWord(g.slot) || facts[gi].bodyData > 0 || facts[gi].usedByGenome || std::any_of(KnownBreeds().begin(), KnownBreeds().end(), here))
				continue;
			plan->skipped.insert(plan->skipped.end(), g.files.begin(), g.files.end());
			plan->groups.erase(plan->groups.begin() + (long)gi);
			facts.erase(facts.begin() + (long)gi);
		}
		auto stray = StrayBreedGroups(facts);
		for (size_t gi = 0; gi < plan->groups.size(); gi++) {
			if (!stray[gi])
				continue;
			auto& g = plan->groups[gi];
			g.stray = true;
			g.install = false;
			g.asked = true; // (no question about its slot)
			std::set<std::string> regions;
			for (char c : facts[gi].parts)
				regions.insert(partName(c));
			for (auto& r : regions)
				g.strayParts += (g.strayParts.empty() ? "" : ", ") + r;
			if (facts[gi].parts.empty())
				g.strayParts = "joints only";
			fmt::print("* Breed import: left out {} set slot {} ({} file{}: {})\n", BreedSpeciesName(g.srcSpecies()),
				breedSlotName(g.slot), g.files.size(), g.files.size() == 1 ? "" : "s", g.strayParts);
		}
		// listed after the breeds, so if the player ticks one, the breeds keep
		// their slots (settleTargets: the first in the list keeps its choice)
		std::stable_partition(plan->groups.begin(), plan->groups.end(), [](const ImportGroup& g) { return !g.stray; });
	}
	for (auto& g : plan->groups) {
		findSameBreed(*plan, g);
		if (g.patches = breedToPatch(*plan, g); g.patches >= 0) {
			g.target = g.patches;
			g.asked = true;
			if (g.duplicate())
				g.install = false;
			continue;
		}
		if (!slotFree(g.species, g.target, plan.get(), &g)) {
			g.clash = true;
			g.target = firstFreeSlot(g.species, plan.get(), &g);
		}
		if (g.duplicate())
			g.install = false; // already here: not installed again unless asked
	}
	findSlotQuestions(*plan);
	// the brain add-ons of its first genome (or its first egg's), and the
	// roles Zeetures's mind gives them
	{
		std::vector<uint8_t> g;
		if (!plan->genomes.empty())
			g = plan->files[plan->genomes[0]].data;
		else if (!plan->eggs.empty()) {
			C2EggFile e;
			if (ReadC2Egg(plan->files[plan->eggs[0]].data, e))
				g = e.genomes[0];
		}
		if (g.size() > 4) {
			try {
				genomeFile gf;
				SpanReader r(std::span<const uint8_t>(g.data(), g.size()));
				r >> gf;
				plan->brain = BrainProfiles::describe(BrainProfiles::read(gf));
			} catch (...) {
			}
		}
	}
	{
		std::vector<std::pair<std::string, std::vector<uint8_t>>> all;
		for (auto& f : plan->files)
			all.push_back({f.name, f.data});
		const BorgNorns::Release borg = BorgNorns::releaseOf(all, plan->source);
		plan->oldBorg = borg.borg && !borg.latest;
		plan->borgVersion = borg.versionName();
		if (plan->oldBorg)
			for (auto& g : plan->groups)
				g.install = false;
		// the latest takes the place of an earlier one, slot and all
		if (const BreedInfo* was = borg.borg && borg.latest ? oldBorgInstalled() : nullptr)
			for (auto& g : plan->groups)
				if (g.species == 0 && !g.stray) {
					g.target = plan->replaces = was->slot;
					g.install = g.asked = true;
					break;
				}
	}
	takeEarliersPlace(*plan);
	if (plan->groups.empty())
		plan->problems.push_back(plan->genomes.empty() && plan->eggs.empty() && plan->cobs.empty()
				? "No body-part pictures (like a04k.s16) were found, so there is no breed to install."
				: "No body-part pictures (like a04k.s16): only its genomes, eggs, and objects are installed. Its eggs go on the Hatchery's shelf.");
	s_plan = std::move(plan);
}

static std::string renamed(const std::string& name, int target, int species) {
	fs::path p(name);
	std::string stem = to_ascii_lowercase(p.stem().string());
	if (species >= 0 && stem.size() >= 3 && stem[1] >= '0' && stem[1] <= '7')
		stem[1] = (char)('0' + species + (stem[1] >= '4' ? 4 : 0)); // into another set, the same sex
	return stem.substr(0, 3) + breedSlotName(target) + to_ascii_lowercase(p.extension().string());
}


// Known faults in breed packs' body data, mended as they are installed
// (owner, 2026-11-26 and 11-27). The C1-in-C2 Grendel (RudeDog; eem.foo 68a3),
// female only (the male's body data is right throughout, and is what these
// were checked against, picture by picture):
// - left foot (e50b.att): the two points the wrong way round in pictures 0,
//   3, 4 and 7, so the foot hung from its toes with its claw at the ankle;
// - right shin (g50b.att): the four facing-left pictures (4-7) have their
//   lines in reverse order, and the first and last also the wrong way round,
//   so the near leg facing left bent at the wrong places;
// - left upper arm (i50b.att): the two points the wrong way round in
//   picture 6.
// Each file is mended only if every listed line matches exactly, so a
// corrected copy of the pack, or any other file, is left as it is.
struct BodyDataMend {
	const char* file;
	const char* what;
	std::map<int, std::pair<std::vector<int>, std::vector<int>>> lines; // line: as shipped, mended
};
static const std::vector<BodyDataMend> s_bodyDataMends = {
	{"e50b.att", "the C1-in-C2 Grendel's left foot, pictures 0, 3, 4 and 7",
		{{0, {{21, 17, 5, 3}, {5, 3, 21, 17}}},
			{3, {{23, 1, 3, 14}, {3, 14, 23, 1}}},
			{4, {{1, 18, 17, 4}, {17, 4, 1, 18}}},
			{7, {{2, 0, 22, 13}, {22, 13, 2, 0}}}}},
	{"g50b.att", "the C1-in-C2 Grendel's right shin, pictures 4-7",
		{{4, {{4, 14, 8, 2}, {5, 7, 17, 3}}},
			{5, {{3, 2, 6, 13}, {4, 3, 13, 12}}},
			{6, {{4, 3, 13, 12}, {3, 2, 6, 13}}},
			{7, {{17, 3, 5, 7}, {8, 2, 4, 14}}}}},
	{"i50b.att", "the C1-in-C2 Grendel's left upper arm, picture 6",
		{{6, {{2, 16, 10, 2}, {10, 2, 2, 16}}}}},
};

static std::vector<uint8_t> mendBodyData(const std::string& name, const std::vector<uint8_t>& data) {
	const BodyDataMend* m = nullptr;
	for (auto& c : s_bodyDataMends)
		if (to_ascii_lowercase(name) == c.file)
			m = &c;
	if (!m)
		return data;
	std::string text(data.begin(), data.end());
	std::vector<std::string> lines;
	size_t at = 0;
	while (at < text.size()) {
		size_t end = text.find('\n', at);
		lines.push_back(text.substr(at, end == std::string::npos ? std::string::npos : end + 1 - at));
		if (end == std::string::npos)
			break;
		at = end + 1;
	}
	auto numbers = [](const std::string& l) {
		std::vector<int> v;
		std::istringstream in(l);
		int n;
		while (in >> n)
			v.push_back(n);
		return v;
	};
	for (auto& [i, fix] : m->lines)
		if ((int)lines.size() <= i || numbers(lines[i]) != fix.first)
			return data;
	for (auto& [i, fix] : m->lines) {
		std::string eol = lines[i].size() >= 2 && lines[i][lines[i].size() - 2] == '\r' ? "\r\n" : (lines[i].back() == '\n' ? "\n" : "");
		std::string l;
		for (int n : fix.second)
			l += fmt::format("{:2d} ", n);
		lines[i] = l + eol;
	}
	std::string out;
	for (auto& l : lines)
		out += l;
	fmt::print("* Breed import: mended {} ({})\n", name, m->what);
	return std::vector<uint8_t>(out.begin(), out.end());
}

static void removeBreed(const BreedInfo& b);

// what has been done about an earlier Borg Norns on this computer, for every
// world (settings.txt is each world's own): old-borgs.txt, "key value" lines
static std::string oldBorgNote(const std::string& key) {
	std::ifstream in(getUserDataDir() / "old-borgs.txt");
	std::string line;
	while (std::getline(in, line))
		if (line.compare(0, key.size() + 1, key + " ") == 0)
			return line.substr(key.size() + 1);
	return {};
}

static void setOldBorgNote(const std::string& key, const std::string& value) {
	std::string keep;
	{
		std::ifstream in(getUserDataDir() / "old-borgs.txt");
		std::string line;
		while (std::getline(in, line))
			if (line.compare(0, key.size() + 1, key + " ") != 0)
				keep += line + "\n";
	}
	std::ofstream(getUserDataDir() / "old-borgs.txt", std::ios::binary) << keep << key << " " << value << "\n";
}

static bool collectiveGenome(const std::vector<uint8_t>& data) {
	try {
		genomeFile g;
		SpanReader r(std::span<const uint8_t>(data.data(), data.size()));
		r >> g;
		return Collective::genesOf(g, false) || Collective::genesOf(g, true);
	} catch (...) {
		return false;
	}
}

// Borg Norns of an earlier version already living, once the latest is
// installed in their slot (owner, 2026-12-23: "let their current older
// version borgs get updated, as well; I don't want anyone to lose their
// creatures"): once in each world, they are drawn afresh, and given the
// collective's genes if their version had none. A child of one of them and
// another breed has its own mixed look, and is left as it is.
static void UpdateOldBorgs() {
	static std::string looked; // the world last looked at
	static unsigned files = 0; // (and the breeds as they were then)
	const bool changed = breedFilesChangedSince(files);
	if (!world.map || engine.currentworld.empty() || !world.history || (looked == engine.currentworld && !changed))
		return;
	looked = engine.currentworld;
	const std::string was = oldBorgNote("updated");
	if (was.empty())
		return;
	const BreedInfo* b = FindBreed(0, breedSlotFromName(was.substr(0, was.find(':'))));
	if (!b || !BorgNorns::isPack(0, b->slot))
		return;
	const std::string mark = "|" + engine.currentworld + "|";
	const std::string worlds = oldBorgNote("worlds");
	if (worlds.find(mark) != std::string::npos)
		return;
	genomeFile latest;
	const auto data = readAll(BreedDataSubdir(getUserDataDir(), "Genetics") / b->genome);
	const bool genes = was.find(":genes") != std::string::npos && collectiveGenome(data);
	if (genes) {
		SpanReader r(std::span<const uint8_t>(data.data(), data.size()));
		r >> latest;
	}
	int drawn = 0, given = 0;
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		auto* sk = a && !a->isDying() ? dynamic_cast<SkeletalCreature*>(a) : nullptr;
		auto* c = sk ? dynamic_cast<c2Creature*>(sk->getCreature()) : nullptr;
		if (!c || !c->getGenome())
			continue;
		int parts = 0, borg = 0;
		for (auto& gp : c->getGenome()->genes)
			if (auto* g = dynamic_cast<creatureAppearanceGene*>(gp.get()); g && !g->header.flags.notexpressed)
				parts++, borg += geneBreedSpecies(g->species) == 0 && geneBreedSlot(g->species, g->variant) == b->slot;
		if (!borg)
			continue;
		if (genes && borg == parts && !Collective::genesOf(*c->getGenome(), c->isFemale())) {
			const size_t first = c->getGenome()->genes.size();
			if (Collective::graft(*c->getGenome(), latest).any()) {
				c->takeGenes(first);
				given++;
			}
		}
		sk->skeletonInit();
		drawn++;
	}
	fmt::print("* Breeds: {} Borg Norns of an earlier version brought up to 8.3 in {} ({} given genes)\n", drawn, engine.currentworld, given);
	setOldBorgNote("worlds", worlds + mark);
}

// Those living in this world who wear any of the breed are drawn afresh, with
// its voice; how many there are. (In other worlds they are as they load.)
static int redrawBreed(int species, int slot) {
	int n = 0;
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		auto* sk = a && !a->isDying() ? dynamic_cast<SkeletalCreature*>(a) : nullptr;
		auto* c = sk ? dynamic_cast<c2Creature*>(sk->getCreature()) : nullptr;
		if (!c || !c->getGenome())
			continue;
		const auto& genes = c->getGenome()->genes;
		if (std::none_of(genes.begin(), genes.end(), [&](auto& gp) {
				auto* g = dynamic_cast<creatureAppearanceGene*>(gp.get());
				return g && !g->header.flags.notexpressed && geneBreedSpecies(g->species) == species && geneBreedSlot(g->species, g->variant) == slot;
			}))
			continue;
		sk->skeletonInit();
		BreedTraits::setVoice(a);
		n++;
	}
	return n;
}

static void installPlan(ImportPlan& plan) {
	if (plan.oldBorg) { // (never installed, however it was asked for)
		s_breed_message = "An earlier version of the Borg Norns was not installed: version 8.3 is needed.";
		return;
	}
	if (const BreedInfo* was = plan.replaces >= 0 ? FindBreed(0, plan.replaces) : nullptr; was && was->disabled)
		for (auto& g : plan.groups)
			if (g.install && g.species == 0 && g.target == plan.replaces) {
				// those already living wear this slot, so they change over with
				// it; if the earlier version's genes were not yet the
				// collective's, they are given them (UpdateOldBorgs)
				const bool lacked = !collectiveGenome(readAll(BreedDataSubdir(getUserDataDir(), "Genetics") / was->genome));
				setOldBorgNote("updated", fmt::format("{}:{}", breedSlotName(was->slot), lacked ? "genes" : "looks"));
				setOldBorgNote("worlds", "");
				removeBreed(BreedInfo(*was));
				break;
			}
	// (an earlier version made in Zeetures goes first, so there must be room
	// for this one)
	bool replaced = false;
	if (const BreedInfo* was = plan.traitsFile >= 0 && plan.replaces >= 0 ? FindBreed(plan.replacesSpecies, plan.replaces) : nullptr)
		if (std::any_of(plan.groups.begin(), plan.groups.end(), [&](auto& g) { return g.install && plan.takesPlace(g); })) {
			uintmax_t need = 16u << 20;
			for (auto& f : plan.files)
				need += f.data.size();
			std::error_code none;
			if (const auto room = fs::space(getUserDataDir(), none); !none && room.available < need) {
				s_breed_message = fmt::format("There is not enough room on the disk for {}. Your version {} stays as it is.", plan.name, plan.replacesVersion);
				return;
			}
			removeBreed(BreedInfo(*was));
			replaced = true;
		}
	fs::path main = getUserDataDir();
	fs::path images = BreedDataSubdir(main, "Images"), bodyData = BreedDataSubdir(main, "Body Data");
	fs::path genetics = BreedDataSubdir(main, "Genetics"), eggsDir = BreedDataSubdir(main, "Eggs");
	std::error_code ec;
	for (auto& d : {images, bodyData, genetics})
		fs::create_directories(d, ec);
	// every move at once, so a gene moved to a slot another breed of the
	// pack is leaving is not moved again
	std::map<std::pair<int, int>, std::pair<int, int>> moves;
	for (auto& grp : plan.groups)
		if ((grp.install || grp.patches >= 0) && grp.target >= 0 && (grp.target != grp.slot || grp.srcSpecies() != grp.species))
			moves[{grp.srcSpecies(), grp.slot}] = {grp.species, grp.target};
	for (auto& q : plan.slotQuestions)
		if (q.remap)
			moves[{q.species, q.slot}] = {q.species, q.movedTo};
	auto moveSlots = [&](const std::vector<uint8_t>& g) {
		return GenomeWithBreedsMoved(g, moves);
	};
	auto write = [&](const fs::path& dir, std::string name, const std::vector<uint8_t>& data, std::vector<std::string>& files) {
		if (!isPlainFileName(name)) // (never out of its folder)
			return std::string();
		fs::path dest = dir / name;
		// never overwrite: genomes and eggs of the same name get a number;
		// an identical file already there is used as it is (and stays the
		// earlier breed's, so removing this one leaves it)
		for (int k = 2; fs::exists(dest) && k < 100; k++) {
			if (readAll(dest) == data)
				return dest.filename().string();
			dest = dir / fmt::format("{}_{}{}", fs::path(name).stem().string(), k, fs::path(name).extension().string());
		}
		std::ofstream out(dest, std::ios::binary);
		out.write((const char*)data.data(), data.size());
		files.push_back(fs::relative(dest, main, ec).string());
		return dest.filename().string();
	};
	std::vector<std::string> shared; // genomes, notes, eggs: listed with every breed of the pack
	std::string genomeName;
	for (size_t i : plan.genomes) {
		std::string n = write(genetics, to_ascii_lowercase(plan.files[i].name), moveSlots(plan.files[i].data), shared);
		if (genomeName.empty())
			genomeName = n;
	}
	for (size_t i : plan.notes)
		write(genetics, to_ascii_lowercase(plan.files[i].name), plan.files[i].data, shared);
	for (size_t i : plan.eggs) {
		fs::create_directories(eggsDir, ec);
		write(eggsDir, plan.files[i].name, C2EggWithGenomes(plan.files[i].data, moveSlots), shared);
	}
	// objects that came with the breed go where the Agent Injector finds them
	for (size_t i : plan.cobs) {
		fs::path objects = getUserDataDir() / "Objects";
		fs::create_directories(objects, ec);
		write(objects, plan.files[i].name, plan.files[i].data, shared);
	}
	int installed = 0;
	std::string patched;
	std::vector<BreedInfo> added;
	for (auto& g : plan.groups) {
		if (!g.install || g.target < 0)
			continue;
		if (const BreedInfo* mended = g.patches >= 0 ? FindBreed(g.species, g.patches) : nullptr) {
			// (in place of the breed's own, and removed with it)
			BreedInfo b = *mended;
			for (size_t i : g.files) {
				const auto& f = plan.files[i];
				const bool att = to_ascii_lowercase(fs::path(f.name).extension().string()) == ".att";
				const fs::path dest = (att ? bodyData : images) / renamed(f.name, g.patches, g.species);
				std::ofstream(dest, std::ios::binary).write((const char*)f.data.data(), f.data.size());
				const std::string listed = fs::relative(dest, main, ec).string();
				if (std::find(b.files.begin(), b.files.end(), listed) == b.files.end())
					b.files.push_back(listed);
			}
			b.files.insert(b.files.end(), shared.begin(), shared.end());
			added.push_back(b);
			patched = BreedLabel(b);
			continue;
		}
		BreedInfo b;
		b.species = g.species;
		b.slot = g.target;
		b.imported = true;
		b.name = plan.name;
		b.source = plan.source;
		b.genome = genomeName;
		b.origSlot = g.target != g.slot || g.fromSpecies >= 0 ? g.slot : -1;
		b.origSpecies = g.fromSpecies;
		fs::path imagesHere = images, bodyDataHere = bodyData;
		if (g.inPlaceOfGame) {
			imagesHere = BreedDataSubdir(main / "Overrides", "Images");
			bodyDataHere = BreedDataSubdir(main / "Overrides", "Body Data");
			fs::create_directories(imagesHere, ec);
			fs::create_directories(bodyDataHere, ec);
		}
		for (size_t i : g.files) {
			auto& f = plan.files[i];
			bool att = to_ascii_lowercase(fs::path(f.name).extension().string()) == ".att";
			write(att ? bodyDataHere : imagesHere, renamed(f.name, g.target, g.fromSpecies >= 0 ? g.species : -1), att ? mendBodyData(f.name, f.data) : f.data, b.files);
		}
		b.files.insert(b.files.end(), shared.begin(), shared.end());
		if (plan.traitsFile >= 0 && installed == 0) { // (one breed to a package)
			BreedTraits::install(
				plan.traits, g.species, g.target, main, [&](const std::string& name) {
					for (auto& f : plan.files)
						if (f.name == name)
							return f.data;
					return std::vector<uint8_t>();
				},
				&b.files);
			// it hops and flies as it was made to, in every world
			// (Hopping::breedStyle); a later version keeps what was chosen
			if (!plan.takesPlace(g)) {
				Hopping::forgetBreed(g.species, g.target);
				Flight::forgetBreed(g.species, g.target);
			}
		}
		added.push_back(b);
		installed++;
	}
	KnownBreeds(true);
	for (auto& b : added) {
		bool merged = false;
		for (auto& k : KnownBreeds())
			if (k.species == b.species && k.slot == b.slot) {
				k.imported = true;
				k.name = b.name;
				k.source = b.source;
				k.genome = b.genome;
				k.files = b.files;
				k.origSlot = b.origSlot;
				k.origSpecies = b.origSpecies;
				merged = true;
			}
		if (!merged)
			KnownBreeds().push_back(b);
	}
	SaveBreedRegistry();
	KnownBreeds(true);
	s_breed_message = !patched.empty() && !installed
		? fmt::format("Updated {} from {}.", patched, plan.source)
		: installed || shared.empty()
		? fmt::format("Installed {} breed{} from {}.", installed, installed == 1 ? "" : "s", plan.source)
		: fmt::format("Installed {} file{} (genomes, eggs, objects) from {}.", shared.size(), shared.size() == 1 ? "" : "s", plan.source);
	if (replaced) {
		if (EarlierVersion(plan.replacesVersion, plan.traits.version))
			Achievements::note("new_and_improved");
		const int living = redrawBreed(plan.replacesSpecies, plan.replaces);
		s_breed_message = plan.traits.version == plan.replacesVersion ? fmt::format("Installed {} {} again, in place of the one you had.", plan.name, plan.traits.version)
																	  : fmt::format("{} {} took the place of your version {}.", plan.name, plan.traits.version, plan.replacesVersion);
		if (living)
			s_breed_message += living == 1 ? " The one living in this world has changed to match." : fmt::format(" The {} living in this world have changed to match.", living);
	}
}

// a pack imported without the review (Zeetures's recommended packs,
// BreedPacks.cpp): its breeds named name, in their own slots in place of the
// game's when inPlaceOfGame, else where the review would put them. A plan
// the player has open in the kit is kept.
// (clashSlot: a slot name for a breed whose own slot is taken, "go"; owner,
// 2026-11-27: "go with the first two letters of their breed name"; if it is
// taken too, the first free slot, as before)
bool ImportBreedPackQuietly(const std::string& path, const std::string& name, bool inPlaceOfGame, std::string& message, const std::string& clashSlot) {
	auto open = std::move(s_plan);
	std::string openMessage = s_breed_message;
	planImport({path});
	auto plan = std::move(s_plan);
	s_plan = std::move(open);
	bool ok = plan && !plan->groups.empty();
	if (ok) {
		std::snprintf(plan->name, sizeof(plan->name), "%s", name.c_str());
		// only the breed: not the objects that come with a pack (owner,
		// 2026-12-16: "I don't want you to install anything other than the
		// breed, even though there is a COB in the package"; the Kai Norns'
		// milk vendor, the MerNorns' emergency kit)
		plan->cobs.clear();
		for (auto& g : plan->groups) {
			g.install = !g.stray && !(g.patches >= 0 && g.duplicate());
			if (!g.install || g.patches >= 0)
				continue;
			if (plan->takesPlace(g))
				continue;
			if (inPlaceOfGame) {
				g.target = g.slot;
				g.inPlaceOfGame = true;
			} else if (!clashSlot.empty() && g.target != g.slot) {
				int s = breedSlotFromName(clashSlot);
				if (s >= 0 && slotFree(g.species, s, plan.get(), &g))
					g.target = s;
			}
		}
		installPlan(*plan);
		message = s_breed_message;
	} else {
		message = plan && !plan->problems.empty() ? plan->problems[0] : "no breed found in it";
	}
	s_breed_message = openMessage;
	return ok;
}

// The files a breed installed that no other imported breed lists: a pack's
// genomes, eggs and objects are listed with every breed of the pack, and
// removing one of them deleted the others' genomes and eggs too (the Duck
// Norns' stray second breed took the pack's three genomes and two eggs with
// it; a player's report, 2026-12-18)
static std::vector<std::string> filesOnlyOf(const BreedInfo& b) {
	std::vector<std::string> out;
	for (auto& f : b.files) {
		bool shared = false;
		for (auto& k : KnownBreeds())
			if (k.imported && !(k.species == b.species && k.slot == b.slot))
				shared |= std::find(k.files.begin(), k.files.end(), f) != k.files.end();
		if (!shared)
			out.push_back(f);
	}
	return out;
}

static void removeBreed(const BreedInfo& b) {
	fs::path main = getUserDataDir();
	int n = 0;
	for (auto& f : filesOnlyOf(b)) {
		std::error_code ec;
		if (f.find("..") != std::string::npos || fs::path(f).is_absolute())
			continue; // only ever files inside the user data folder
		if (fs::remove(main / f, ec))
			n++;
	}
	for (auto& k : KnownBreeds())
		if (k.species == b.species && k.slot == b.slot)
			k.imported = false;
	Flight::forgetBreed(b.species, b.slot); // (whatever is put there next starts afresh)
	Hopping::forgetBreed(b.species, b.slot);
	SaveBreedRegistry();
	s_breed_message = fmt::format("Removed {} ({} files).", BreedLabel(b), n);
	KnownBreeds(true);
}

// The question about one breed of the pack, as a dialog: its slot is taken
// (put it in the next free one? yes, no, or another slot), or the same breed
// is already installed (skip it, or install a copy).
// breeds being installed keep distinct free slots (the first in the list
// keeps its choice when two want the same one)
static void settleTargets(ImportPlan& plan) {
	for (size_t i = 0; i < plan.groups.size(); i++) {
		auto& g = plan.groups[i];
		// (an earlier version's slot is not free, and is the one it takes)
		if (!g.install || g.patches >= 0 || plan.takesPlace(g))
			continue;
		bool taken = g.target < 0;
		if (const BreedInfo* b = g.target >= 0 ? FindBreed(g.species, g.target) : nullptr)
			taken |= b->inGame || b->inUser;
		for (size_t j = 0; j < i; j++)
			taken |= plan.groups[j].install && plan.groups[j].species == g.species && plan.groups[j].target == g.target;
		if (taken)
			g.target = firstFreeSlot(g.species, &plan, &g);
	}
}

// Where the latest Borg Norns are, as a link
static void LatestBorgLink() {
	ImGui::TextWrapped("Get version 8.3 from Eem Foo's Archive:");
	if (ImGui::TextLink(BorgNorns::LATEST_PAGE))
		SDL_OpenURL(BorgNorns::LATEST_PAGE);
}

// An earlier release of the Borg Norns is not installed (owner, 2026-12-23:
// "do not allow players to install older versions of the borg norns"): the
// player is sent to the latest. True while it says so; `done` when read.
static bool OldBorgDialog(ImportPlan& plan, bool& done) {
	if (!plan.oldBorg)
		return false;
	const char* title = "An earlier version of the Borg Norns";
	if (!ImGui::IsPopupOpen(title))
		ImGui::OpenPopup(title);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return true;
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
	if (plan.borgVersion.empty())
		ImGui::TextWrapped("%s holds an earlier version of the Borg Norns, which Zeetures does not install.", plan.source.c_str());
	else
		ImGui::TextWrapped("%s holds version %s of the Borg Norns, which Zeetures does not install.", plan.source.c_str(), plan.borgVersion.c_str());
	ImGui::Spacing();
	ImGui::TextWrapped("Zeetures needs the latest, version 8.3, for the Borg Norns to look and live as they should.");
	ImGui::Spacing();
	LatestBorgLink();
	ImGui::TextWrapped("Then import that file here.");
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	if (ImGui::Button("OK", ImVec2(90, 0))) {
		done = true;
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	return true;
}

static const BreedInfo* oldBorgInstalled() {
	for (auto& b : KnownBreeds())
		if (b.disabled)
			return &b;
	return nullptr;
}

// Those installed before that rule are switched off, and the player told
// once (owner, 2026-12-23: "a pop-up that says they have been disabled and
// send them to go get the latest version in a clickable link")
void DrawOldBorgNotice() {
	UpdateOldBorgs();
	static int state = -1; // -1 not looked, 0 nothing to say, 1 saying it
	if (state == 0 || engine.version != 2 || !world.map)
		return;
	const char* title = "Borg Norns switched off";
	static std::string label, key;
	if (state < 0) {
		const BreedInfo* b = oldBorgInstalled();
		state = 0;
		if (!b)
			return;
		label = BreedLabel(*b);
		key = breedSlotName(b->slot) + ":" + b->source;
		fmt::print("* Breeds: {} is an earlier version of the Borg Norns: switched off\n", label);
		if (oldBorgNote("told") == key)
			return;
		state = 1;
	}
	if (!ImGui::IsPopupOpen(title))
		ImGui::OpenPopup(title);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
	ImGui::TextWrapped("%s, installed here, are an earlier version of the Borg Norns. They have been disabled: the Hatchery has no eggs of them. Any already living in your worlds are safe.", label.c_str());
	ImGui::Spacing();
	ImGui::TextWrapped("Zeetures needs the latest, version 8.3, for the Borg Norns to look and live as they should.");
	ImGui::Spacing();
	LatestBorgLink();
	ImGui::TextWrapped("Then import it in the Hatchery, on the Breeds page. It takes the place of the earlier version, and your living Borg Norns are updated with it.");
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	if (ImGui::Button("OK", ImVec2(90, 0))) {
		setOldBorgNote("told", key);
		state = 0;
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

static void SlotDialog(ImportPlan& plan) {
	settleTargets(plan);
	if (plan.asking < 0) {
		for (size_t gi = 0; gi < plan.groups.size(); gi++) {
			auto& g = plan.groups[gi];
			if (!g.asked && (g.clash || g.sameAs >= 0)) {
				plan.asking = (int)gi;
				ImGui::OpenPopup("Breed slot");
				break;
			}
		}
	}
	if (plan.asking < 0)
		return;
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Breed slot", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;
	auto& g = plan.groups[plan.asking];
	const char* sp = BreedSpeciesName(g.species);
	auto done = [&] {
		g.asked = true;
		plan.asking = -1;
		ImGui::CloseCurrentPopup();
	};
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
	ImGui::Text("%s: %s breed %s (%d files)", plan.source.c_str(), sp, breedSlotName(g.slot).c_str(), (int)g.files.size());
	ImGui::Spacing();
	const BreedInfo* same = g.sameAs >= 0 ? FindBreed(g.species, g.sameAs) : nullptr;
	if (g.duplicate() && same) {
		ImGui::TextWrapped("This breed is already installed as %s: all its files are the same.", BreedLabel(*same).c_str());
		ImGui::Spacing();
		if (ImGui::Button("Skip it")) {
			g.install = false;
			done();
		}
		ImGui::SameLine();
		if (ImGui::Button(g.target >= 0 ? fmt::format("Install another copy in slot {}", breedSlotName(g.target)).c_str() : "Install another copy")) {
			g.install = g.target >= 0;
			done();
		}
	} else {
		// (it is asked of a breed that is very like one here too, and then its
		// slot may well be free)
		const bool taken = !slotFree(g.species, g.slot, &plan, &g);
		const BreedInfo* there = taken ? FindBreed(g.species, g.slot) : nullptr;
		if (taken)
			ImGui::TextWrapped("Its slot, %s, is already taken by %s%s.", breedSlotName(g.slot).c_str(), there ? BreedLabel(*there).c_str() : "another breed",
				there && there->inGame && !there->inOverrides ? " (in the game's folders)" : "");
		if (same)
			ImGui::TextWrapped("%d of its %d files are the same as %s's: it may be another version of that breed.", g.sameFiles, (int)g.files.size(),
				BreedLabel(*same).c_str());
		ImGui::Spacing();
		static int other = -1;
		if (g.target < 0) {
			ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "There is no free %s slot left.", sp);
			if (ImGui::Button("OK")) {
				g.install = false;
				done();
			}
		} else {
			if (taken)
				ImGui::Text("Put it in the next free slot, %s?", breedSlotName(g.target).c_str());
			else if (g.target == g.slot)
				ImGui::Text("Its slot, %s, is free. Install it there?", breedSlotName(g.slot).c_str());
			else
				ImGui::Text("Install it in slot %s?", breedSlotName(g.target).c_str());
			if (g.target != g.slot)
				KitNote("Its files are renamed to the new slot, and the pack's genomes and eggs are changed to match.");
			ImGui::Spacing();
			if (ImGui::Button(fmt::format("Yes, slot {}", breedSlotName(g.target)).c_str())) {
				g.install = true;
				done();
			}
			ImGui::SameLine();
			if (ImGui::Button("No, don't install it")) {
				g.install = false;
				done();
			}
			ImGui::SameLine();
			ImGui::TextUnformatted("Other:");
			ImGui::SameLine();
			if (other < 0 || !slotFree(g.species, other, &plan, &g))
				other = g.target;
			std::string problem;
			ImGui::PushID(plan.asking);
			const bool usable = importSlotBox("other", other, plan, g, problem);
			ImGui::PopID();
			ImGui::SameLine();
			ImGui::BeginDisabled(!usable);
			if (ImGui::Button("Use it")) {
				g.target = other;
				g.install = true;
				other = -1;
				done();
			}
			ImGui::EndDisabled();
			if (!problem.empty())
				ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", problem.c_str());
		}
	}
	ImGui::PopTextWrapPos();
	ImGui::EndPopup();
}

// (one of several: what was said of the others stays)
static void installThis(ImportPlan& plan) {
	const std::string before = s_several && !s_breed_message.empty() ? s_breed_message + "\n" : "";
	installPlan(plan);
	s_breed_message = before + s_breed_message;
}

constexpr float PAGE_TEXT = 520; // px: how wide the Breeds page's own text is
constexpr float PAGE_BODY = 522; // and how tall its list and the chosen breed's side

static void ImportReview() {
	ImportPlan& plan = *s_plan;
	ImGui::SeparatorText("Import");
	if (!s_turns.empty())
		ImGui::TextDisabled("%s", s_turns.size() == 1 ? "One more after this." : fmt::format("{} more after this.", s_turns.size()).c_str());
	ImGui::Text("From: %s", plan.source.c_str());
	ImGui::SetNextItemWidth(260);
	ImGui::InputText("Name", plan.name, sizeof(plan.name));
	// all there is to say of it, in a box that scrolls: always the same size,
	// however long its maker's description (owner, 2026-12-25)
	ImGui::BeginChild("about", ImVec2(PAGE_TEXT, 6 * ImGui::GetTextLineHeightWithSpacing() + 2 * ImGui::GetStyle().WindowPadding.y), ImGuiChildFlags_Borders);
	ImGui::PushTextWrapPos(0);
	for (auto& p : plan.problems)
		ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", p.c_str());
	if (plan.traitsFile >= 0) {
		const auto& t = plan.traits;
		std::string has;
		auto add = [&](bool on, const char* what) { has += !on ? "" : (has.empty() ? "" : ", ") + std::string(what); };
		add(!t.gifts.empty(), "gifts"), add(BreedTraits::morphsSet(t), "colour morphs"), add(!t.rules.empty(), "rules"), add(t.hops > 0, "hopping"), add(t.flight > 0, "flight");
		add(t.egg.kind != BreedTraits::Egg::USUAL, "an egg"), add(!t.voice.tongue.empty() || !t.voice.usualPitch() || !t.voice.sounds.empty(), "a voice");
		ImGui::TextWrapped("Made in Zeetures%s%s.%s%s%s", t.author.empty() ? "" : " by ", t.author.c_str(), has.empty() ? "" : " They have their own: ", has.c_str(), has.empty() ? "" : ".");
		if (!t.about.empty())
			ImGui::TextDisabled("%s", t.about.c_str());
	}
	if (!plan.brain.empty()) {
		ImGui::TextUnformatted("Its brain, in Zeetures:");
		for (auto& b : plan.brain) {
			ImGui::Bullet();
			ImGui::TextWrapped("%s", b.c_str());
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("The original brain is not run: each added lobe gets a role in Zeetures's mind (brain-profiles.txt).");
	}
	if (!plan.genomes.empty() || !plan.eggs.empty() || !plan.notes.empty())
		ImGui::TextDisabled("Also: %d genome%s, %d note file%s, %d egg%s (breed slots in them follow any move).",
			(int)plan.genomes.size(), plan.genomes.size() == 1 ? "" : "s", (int)plan.notes.size(), plan.notes.size() == 1 ? "" : "s",
			(int)plan.eggs.size(), plan.eggs.size() == 1 ? "" : "s");
	if (!plan.cobs.empty())
		ImGui::TextDisabled("And %d object%s for the Agent Injector.", (int)plan.cobs.size(), plan.cobs.size() == 1 ? "" : "s");
	if (!plan.skipped.empty()) {
		std::string names;
		for (size_t i : plan.skipped)
			names += (names.empty() ? "" : ", ") + plan.files[i].name;
		ImGui::TextDisabled("Not used: %s", names.c_str());
	}
	ImGui::TextDisabled("Files go to your openC2e data folder, never the game's.");
	if (!s_breed_message.empty()) // (of the one before, when there are several)
		ImGui::TextUnformatted(s_breed_message.c_str());
	ImGui::PopTextWrapPos();
	ImGui::EndChild();
	if (bool done = false; OldBorgDialog(plan, done)) {
		if (done)
			s_plan.reset();
		return;
	}
	SlotDialog(plan);
	bool usable = true; // (every slot typed in)
	for (size_t gi = 0; gi < plan.groups.size(); gi++) {
		auto& g = plan.groups[gi];
		ImGui::PushID((int)gi);
		ImGui::Checkbox("##install", &g.install);
		ImGui::SameLine();
		ImGui::Text("%s breed %s, %d file%s ->", BreedSpeciesName(g.species), breedSlotName(g.slot).c_str(), (int)g.files.size(), g.files.size() == 1 ? "" : "s");
		ImGui::SameLine();
		const bool fixed = plan.takesPlace(g) || g.patches >= 0; // (where the living ones are)
		if (fixed)
			ImGui::BeginDisabled();
		std::string problem;
		usable &= importSlotBox("slot", g.target, plan, g, problem) || fixed || !g.install;
		if (fixed)
			ImGui::EndDisabled();
		ImGui::SameLine();
		const BreedInfo* same = g.sameAs >= 0 ? FindBreed(g.species, g.sameAs) : nullptr;
		if (g.stray && !g.install) {
			ImGui::TextDisabled("(left out: stray files, not a breed)");
			if (ImGui::IsItemHovered()) {
				if (g.strayParts == "joints only")
					ImGuiUtils::SetTooltip("%d file%s of body data (where the parts join) with no pictures, so there is nothing to show: "
										   "copies left under another breed's letter.",
						(int)g.files.size(), g.files.size() == 1 ? "" : "s");
				else
					ImGuiUtils::SetTooltip("Only %d file%s (%s), no body data, and none of the pack's genomes use this slot: most likely left over from "
										   "another breed, so it is not installed as a breed of its own. Tick it to install it anyway.",
						(int)g.files.size(), g.files.size() == 1 ? "" : "s", g.strayParts.c_str());
			}
		} else if (const BreedInfo* mends = g.patches >= 0 ? FindBreed(g.species, g.patches) : nullptr)
			ImGui::TextColored(ImVec4(0.6f, 0.85f, 1, 1), g.duplicate() ? "(%s already has these pictures)" : "(new pictures for %s)", BreedLabel(*mends).c_str());
		else if (fixed) {
			ImGui::NewLine();
			ImGui::PushTextWrapPos(0);
			if (plan.replacesVersion.empty())
				ImGui::TextDisabled("In place of your earlier version. Those living are updated.");
			else if (EarlierVersion(plan.traits.version, plan.replacesVersion))
				ImGui::TextColored(ImVec4(1, 0.85f, 0.4f, 1), "You have a later version, %s. Tick this to go back to %s.", plan.replacesVersion.c_str(), plan.traits.version.c_str());
			else
				ImGui::TextDisabled("Version %s, in place of your %s. Those living are updated.", plan.traits.version.c_str(), plan.replacesVersion.c_str());
			ImGui::PopTextWrapPos();
		} else if (!problem.empty() && g.install) {
			ImGui::PushTextWrapPos(0);
			ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", problem.c_str());
			ImGui::PopTextWrapPos();
		} else if (g.duplicate() && same)
			ImGui::TextColored(ImVec4(0.6f, 0.85f, 1, 1), "(already installed as %s)", BreedLabel(*same).c_str());
		else if (g.target == g.slot)
			ImGui::TextDisabled("(its own slot is free)");
		else if (slotFree(g.species, g.slot, &plan, &g))
			ImGui::TextDisabled("(moved from %s)", breedSlotName(g.slot).c_str());
		else
			ImGui::TextColored(ImVec4(1, 0.85f, 0.4f, 1), "(%s is taken: moved)", breedSlotName(g.slot).c_str());
		ImGui::PopID();
	}
	for (size_t qi = 0; qi < plan.slotQuestions.size(); qi++) {
		auto& q = plan.slotQuestions[qi];
		ImGui::PushID(1000 + (int)qi);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 520);
		ImGui::TextWrapped("%s uses %s slot %s, which %s was moved out of when it was imported.", q.genomes.c_str(), BreedSpeciesName(q.species),
			breedSlotName(q.slot).c_str(), q.breed.c_str());
		ImGui::PopTextWrapPos();
		ImGui::Checkbox(fmt::format("Point it at {} (slot {})", q.breed, breedSlotName(q.movedTo)).c_str(), &q.remap);
		ImGui::PopID();
	}
	bool any = plan.groups.empty() && (!plan.genomes.empty() || !plan.eggs.empty() || !plan.cobs.empty());
	for (auto& g : plan.groups)
		any |= g.install && g.target >= 0;
	any &= usable;
	if (!any)
		ImGui::BeginDisabled();
	if (ImGui::Button("Install")) {
		installThis(plan);
		s_plan.reset();
	}
	if (!any)
		ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button(s_turns.empty() ? "Cancel" : "Skip This One"))
		s_plan.reset();
}

// (the Hatchery's Breeds tab since 2026-12-01: every breed you have is about
// starting a life, not about the selected creature; owner's kit audit)
void BreedsPage() {
	{
		std::vector<std::string> picked;
		{
			std::lock_guard<std::mutex> lock(s_pick_mutex);
			picked.swap(s_picked);
		}
		// developer aid: OPENC2E_TEST_BREED_PICK="zip;zip" picks them as the
		// file window would; with OPENC2E_TEST_BREED_PICK_INSTALL each is
		// installed as its turn comes; OPENC2E_TEST_BREED_PICK_AFTER=SECONDS
		// waits (for creatures of an earlier version to be living)
		static const double after = devenv("OPENC2E_TEST_BREED_PICK_AFTER") ? std::atof(devenv("OPENC2E_TEST_BREED_PICK_AFTER")) : 0;
		if (static bool done = false; !done && ImGui::GetTime() >= after) {
			done = true;
			if (const char* t = devenv("OPENC2E_TEST_BREED_PICK")) {
				std::istringstream in(t);
				for (std::string p; std::getline(in, p, ';');)
					picked.push_back(p);
			}
		}
		if (!picked.empty())
			takePicks(picked);
		if (!s_plan && !s_turns.empty()) {
			const std::vector<std::string> next = std::move(s_turns.front());
			s_turns.erase(s_turns.begin());
			planImport(next);
			if (devenv("OPENC2E_TEST_BREED_PICK_INSTALL")) {
				settleTargets(*s_plan); // (as the review does)
				if (s_plan->groups.empty() || std::any_of(s_plan->groups.begin(), s_plan->groups.end(), [](auto& g) { return g.install; }))
					installThis(*s_plan);
				else
					s_breed_message = "left out: " + s_plan->source;
				for (auto& g : s_plan->groups)
					fmt::print("* Breed pick: {} -> {} {} slot {}\n", s_plan->source, s_plan->name, BreedSpeciesName(g.species), breedSlotName(g.target));
				for (auto& pr : s_plan->problems)
					fmt::print("* Breed pick: {}: {}\n", s_plan->source, pr);
				s_plan.reset();
				fmt::print("* Breed pick: {}\n", s_breed_message);
			}
		}
	}
	BreedPictures::news(s_breed_message);
	static int sel_species = -1, sel_slot = -1;
	auto& breeds = KnownBreeds();
	// breed files changed since the last frame (installed, removed, moved,
	// rescanned): what the fields below remember of a breed by its slot is
	// set afresh, or a breed put in a slot another left showed that one's
	// name to rename (BreedSlots.h)
	static unsigned s_breedsSeen = 0;
	const bool breedsChanged = breedFilesChangedSince(s_breedsSeen);
	// developer aid: OPENC2E_TEST_BREED_SELECT="species,slot letter" (e.g.
	// "0,l") shows that breed on the Breeds page
	if (const char* t = devenv("OPENC2E_TEST_BREED_SELECT")) {
		static bool picked = false;
		char letter[8] = {};
		int sp;
		if (!picked && sscanf(t, "%d,%7s", &sp, letter) == 2) {
			picked = true;
			sel_species = sp;
			sel_slot = breedSlotFromName(letter);
		}
	}
	// developer aid: OPENC2E_TEST_BREED_PLAN="pack;pack" reads the packs as if
	// picked, leaving the review (and its questions) open, and prints what it
	// found about each breed
	if (const char* t = devenv("OPENC2E_TEST_BREED_PLAN")) {
		static bool done = false;
		if (!done) {
			done = true;
			std::vector<std::string> packs;
			std::string list = t;
			for (size_t a = 0, b; a < list.size(); a = b + 1) {
				b = list.find(';', a);
				if (b == std::string::npos)
					b = list.size();
				packs.push_back(list.substr(a, b - a));
			}
			planImport(packs);
			for (auto& g : s_plan->groups)
				fmt::print("* Breed plan: species {} slot {} -> {} ({} files) clash {} same as {} ({} files) install {} stray {}\n", g.species, breedSlotName(g.slot),
					g.target < 0 ? "-" : breedSlotName(g.target), g.files.size(), g.clash, g.sameAs < 0 ? "-" : breedSlotName(g.sameAs), g.sameFiles, g.install, g.stray);
			for (auto& q : s_plan->slotQuestions)
				fmt::print("* Breed plan: {} use species {} slot {}: {} moved to {} (remap {})\n", q.genomes, q.species, breedSlotName(q.slot), q.breed,
					breedSlotName(q.movedTo), q.remap);
		}
	}
	// developer aid: OPENC2E_TEST_BREED_IMPORT=pack imports it at once and
	// shows the breed it became, printing a genome rewritten to wear it
	if (const char* t = devenv("OPENC2E_TEST_BREED_IMPORT")) {
		static bool done = false;
		if (!done) {
			done = true;
			planImport({t});
			for (auto& pr : s_plan->problems)
				fmt::print("* Breed import problem: {}\n", pr);
			for (auto& b : s_plan->brain)
				fmt::print("* Breed import brain: {}\n", b);
			for (auto& g : s_plan->groups)
				fmt::print("* Breed import: species {} slot {} -> {} ({} files){}\n", g.species, breedSlotName(g.slot), breedSlotName(g.target), g.files.size(),
					g.install ? "" : " (left out)");
			for (auto& g : s_plan->groups)
				if (g.install) {
					sel_species = g.species;
					sel_slot = g.target;
					break;
				}
			installPlan(*s_plan);
			s_plan.reset();
			fmt::print("* {}\n", s_breed_message);
			if (const BreedInfo* b = FindBreed(sel_species, sel_slot)) {
				auto g = GenomeWithBreed(BreedBaseGenome(*b), *b);
				genomeFile gf;
				SpanReader r(std::span<const uint8_t>(g.data(), g.size()));
				r >> gf;
				for (auto& gp : gf.genes)
					if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()))
						fmt::print("* rewritten genome ({} bytes): appearance part {} species {} slot {}\n", g.size(), (int)a->part, geneBreedSpecies(a->species), breedSlotName(geneBreedSlot(a->species, a->variant)));
			}
		}
	}
	// developer aid: OPENC2E_TEST_BREED_SWAP="pack;other pack" imports the
	// first pack and shows it, then 60 frames later removes it and puts the
	// second pack's breed in the same slot, printing a fingerprint of the
	// slot's head picture as the gallery has it each time (what a creature
	// hatched then would wear). The Breeds page should then show the second
	// (a player's report, 2026-12-18: it showed the removed breed's).
	if (const char* t = devenv("OPENC2E_TEST_BREED_SWAP")) {
		static int step = 0, frames = 0, swapSpecies = -1, swapSlot = -1;
		static std::vector<std::shared_ptr<creaturesImage>> held; // (as a living creature of the first breed holds its pictures)
		const std::string list = t;
		const size_t semi = list.find(';');
		auto fingerprint = [&](const char* when) {
			const BreedInfo* b = FindBreed(swapSpecies, swapSlot);
			if (!b || b->stages.empty())
				return;
			for (bool female : {false, true}) {
				std::string stem = fmt::format("a{}{}{}", swapSpecies + (female ? 4 : 0), *b->stages.begin(), breedSlotName(swapSlot));
				auto img = world.gallery ? world.gallery->getImage(stem, true) : nullptr;
				if (!img || !img->numframes())
					continue;
				held.push_back(img);
				const ::Image& im = img->getImageForFrame(0);
				const size_t bytes = (size_t)im.width * im.height * (im.format == if_rgba32 ? 4 : 2);
				unsigned long sum = 0;
				for (size_t k = 0; k < bytes; k++)
					sum = sum * 31 + im.data.data()[k];
				fmt::print("* Breed swap {}: {} ({}) picture {} {}x{} fingerprint {:x}\n", when, BreedLabel(*b), b->source, stem, im.width, im.height, sum);
			}
		};
		auto install = [&](const std::string& pack, int slot) {
			planImport({pack});
			bool first = true;
			for (auto& g : s_plan->groups) {
				if (!g.install)
					continue;
				if (first && slot >= 0)
					g.target = slot;
				if (first) {
					swapSpecies = g.species;
					swapSlot = g.target;
				}
				g.install = first;
				first = false;
			}
			installPlan(*s_plan);
			s_plan.reset();
			sel_species = swapSpecies;
			sel_slot = swapSlot;
		};
		if (step == 0 && semi != std::string::npos) {
			step = 1;
			install(list.substr(0, semi), -1);
			fingerprint("first");
		} else if (step == 1 && ++frames == 60) {
			step = 2;
			fingerprint("first, still");
			if (const BreedInfo* b = FindBreed(swapSpecies, swapSlot))
				removeBreed(BreedInfo(*b));
			install(list.substr(semi + 1), swapSlot);
			fingerprint("second");
		}
	}
	if (sel_species < 0 && !breeds.empty()) {
		sel_species = breeds[0].species;
		sel_slot = breeds[0].slot;
	}

	// developer aid: OPENC2E_MOVE_BREED="species,slot,toSpecies,toSlot" (slot
	// letters, e.g. "0,ak,0,ka") moves one imported breed once
	static bool movedOne = false;
	if (!movedOne && devenv("OPENC2E_MOVE_BREED")) {
		movedOne = true;
		int sp = -1, tsp = -1;
		char from[8] = "", to[8] = "";
		if (sscanf(devenv("OPENC2E_MOVE_BREED"), "%d,%7[a-z],%d,%7[a-z]", &sp, from, &tsp, to) == 4) {
			std::string err;
			const BreedInfo* b = FindBreed(sp, breedSlotFromName(from));
			bool ok = b && MoveBreedTo(BreedInfo(*b), tsp, breedSlotFromName(to), err);
			fmt::print("* MOVE BREED {} {} -> {} {}: {}\n", sp, from, tsp, to, ok ? "done" : b ? err : "no such breed");
		}
	}

	// the list, by species
	// The page keeps one size whatever is chosen, imported, or said of it
	// (owner, 2026-12-25: importing made its bottom expand): the list and the
	// chosen breed's side are this tall and scroll, and an import being
	// reviewed takes its room from them (measured the frame before).
	static float s_reviewExtra = 180.0f, s_detailWidth = 300.0f;
	const bool reviewing = s_plan != nullptr;
	const float bodyHeight = std::max(200.0f, PAGE_BODY - (reviewing ? s_reviewExtra : 0.0f));
	ImGui::BeginChild("list", ImVec2(230, bodyHeight), ImGuiChildFlags_Borders);
	for (int sp = 0; sp < 4; sp++) {
		int n = 0;
		for (auto& b : breeds)
			n += b.group() == sp;
		if (n == 0)
			continue;
		const std::string fold = fmt::format("Breeds/{}", BreedSpeciesName(sp));
		KitFoldNext(fold, true);
		if (!KitFoldKeep(fold, true, ImGui::TreeNodeEx(BreedSpeciesName(sp), ImGuiTreeNodeFlags_DefaultOpen, "%s", fmt::format("{} ({} breed{})", BreedSpeciesName(sp), (int)n, n == 1 ? "" : "s").c_str())))
			continue;
		// in order of slot letter (breeds filed in other picture sets among
		// them; two may share a letter from different sets)
		std::vector<const BreedInfo*> inGroup;
		for (auto& b : breeds)
			if (b.group() == sp)
				inGroup.push_back(&b);
		std::stable_sort(inGroup.begin(), inGroup.end(), [](const BreedInfo* x, const BreedInfo* y) {
			return x->slot != y->slot ? x->slot < y->slot : x->species < y->species;
		});
		for (const BreedInfo* bp : inGroup) {
			const BreedInfo& b = *bp;
			std::string label = b.name.empty() ? fmt::format("Breed {}", breedSlotName(b.slot)) : fmt::format("{}  ({})", b.name, breedSlotName(b.slot));
			if (b.inUser && (!b.inGame || b.inOverrides))
				label += "  *";
			ImGui::g_TextAsIs += !b.name.empty(); // (the breed's own)
			const bool picked = ImGui::Selectable(fmt::format("{}##{}_{}", label, b.species, b.slot).c_str(), sel_species == b.species && sel_slot == b.slot);
			ImGui::g_TextAsIs -= !b.name.empty();
			if (picked) {
				sel_species = b.species; // its picture set and slot identify it
				sel_slot = b.slot;
			}
		}
		ImGui::TreePop();
	}
	ImGui::EndChild();
	ImGui::SameLine();

	// the chosen breed
	ImGui::BeginChild("chosen", ImVec2(s_detailWidth + ImGui::GetStyle().ScrollbarSize, bodyHeight));
	const BreedInfo* b = FindBreed(sel_species, sel_slot);
	if (!b) {
		ImGui::TextDisabled("Pick a breed to see it.");
		ImGui::TextDisabled("* marks breeds in your own data folder.");
	} else {
		// the whole adult (or the oldest there is), each sex, facing the
		// camera, or as the arrows below turned them; just the face when the
		// body cannot be put together
		static int s_turned = FACING_YOU;
		int stage = b->stages.empty() ? 0 : std::min(4, *b->stages.rbegin());
		ImDrawList* dl = ImGui::GetWindowDrawList();
		// measure both at their own size first (drawn clipped away), then
		// draw them as large as fits beside each other, up to twice their
		// size: room for the widest of the four sides, so that neither they
		// nor the page change size as they are turned
		auto measure = [&](bool female, int facing, float scale) {
			dl->PushClipRect(ImVec2(-10000, -10000), ImVec2(-9000, -9000));
			const ImVec2 size = drawFullBody(*b, female, stage, facing, ImVec2(-10000, -10000), scale);
			dl->PopClipRect();
			return size;
		};
		static std::map<std::tuple<int, int, int>, std::array<ImVec2, 2>> s_own;
		static unsigned s_ownFiles = 0;
		if (breedFilesChangedSince(s_ownFiles))
			s_own.clear();
		auto measured = s_own.find({b->species, b->slot, stage});
		if (measured == s_own.end()) {
			std::array<ImVec2, 2> most{};
			for (int k = 0; k < 2; k++)
				for (int facing = FACING_RIGHT; facing <= FACING_AWAY; facing++) {
					const ImVec2 size = measure(k == 1, facing, 1.0f);
					most[k] = ImVec2(std::max(most[k].x, size.x), std::max(most[k].y, size.y));
				}
			measured = s_own.emplace(std::make_tuple(b->species, b->slot, stage), most).first;
		}
		const std::array<ImVec2, 2>& own = measured->second;
		float scale = std::clamp(256.0f / std::max(1.0f, own[0].x + own[1].x), 1.0f, 2.0f);
		// this side is as wide as the two pictures and a little more, and its
		// text wraps to that (owner, 2026-11-21: one long line widened the
		// kit, leaving it empty beside the pictures); wide enough at least
		// for the buttons below
		float pictures = 0;
		for (int k = 0; k < 2; k++) {
			float w = 0;
			if (own[k].x > 0)
				w = std::max((float)(scale * own[k].x), 60.0f * scale);
			else {
				std::string f = partFile(*b, 'a', k == 1, stage);
				if (Texture t = f.empty() ? Texture() : breedPicture(f, 8); t)
					w = t.width * 2.0f;
			}
			if (w > 0)
				pictures += w + 16;
		}
		const float paneW = std::max(pictures + 8.0f, 274.0f);
		s_detailWidth = std::max(300.0f, paneW);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + paneW);
		ImGui::TextUnformatted(BreedLabel(*b).c_str());
		ImGui::TextDisabled("%s", b->inOverrides ? (b->inGame ? "Installed in your data folder, in place of the game's" : "Installed in your data folder")
														 : b->inGame ? (b->jointsAdjusted ? "In the game's folders (joints corrected in your data folder)" : "In the game's folders")
																	 : "Installed in your data folder");
		ImGui::PopTextWrapPos();
		ImVec2 p = ImGui::GetCursorScreenPos();
		float x = 0, tallest = 0;
		float boxH = 95.0f * scale; // room for the tallest adult
		bool whole = false;
		for (bool female : {false, true}) {
			ImVec2 size = (double)scale * own[female ? 1 : 0];
			float w, h;
			if (size.x > 0) {
				w = std::max(size.x, 60.0f * scale);
				h = std::max(boxH, size.y);
				dl->AddRectFilled(p + ImVec2(x, 0), p + ImVec2(x + w + 8, h + 8), IM_COL32(60, 70, 90, 255), 4);
				size = measure(female, s_turned, scale); // (turned this way)
				drawFullBody(*b, female, stage, s_turned, p + ImVec2(x + 4 + (w - size.x) / 2, 4 + h - size.y), scale);
				whole = true;
			} else {
				std::string f = partFile(*b, 'a', female, stage);
				Texture t = f.empty() ? Texture() : breedPicture(f, 8);
				if (!t)
					continue;
				w = t.width * 2.0f;
				h = t.height * 2.0f;
				dl->AddRectFilled(p + ImVec2(x, 0), p + ImVec2(x + w + 8, h + 8), IM_COL32(60, 70, 90, 255), 4);
				dl->AddImage(t.as<ImTextureID>(), p + ImVec2(x + 4, 4), p + ImVec2(x + 4 + w, 4 + h));
			}
			dl->AddText(p + ImVec2(x + 4, h + 10), IM_COL32(200, 200, 210, 255), female ? "female" : "male");
			x += w + 16;
			tallest = std::max(tallest, h + 8);
		}
		if (x > 0)
			ImGui::Dummy(ImVec2(paneW, tallest + 22));
		if (whole)
			FacingArrows(s_turned); // (Caitlin Koi, 2027-01-01: every angle, before choosing one to hatch)
		std::set<std::string> parts;
		for (char c : b->parts)
			parts.insert(partName(c));
		std::string ps, ss;
		for (auto& s : parts)
			ps += (ps.empty() ? "" : ", ") + s;
		const char* stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
		for (int s : b->stages)
			ss += fmt::format("{}{}", ss.empty() ? "" : ", ", s >= 0 && s < 7 ? stages[s] : "?");
		// what is said of it scrolls, in the room between the pictures and the
		// buttons (owner, 2026-12-25), measured the frame before
		static float s_buttons = 175.0f;
		const float saidHeight = std::max(4 * ImGui::GetTextLineHeightWithSpacing(), PAGE_BODY - ImGui::GetCursorPosY() - s_buttons);
		ImGui::BeginChild(fmt::format("said{}-{}", b->species, b->slot).c_str(), ImVec2(paneW, saidHeight));
		ImGui::PushTextWrapPos(0);
		ImGui::Text("Parts: %s", ps.c_str());
		ImGui::Text("Ages: %s", ss.c_str());
		ImGui::TextUnformatted(b->male && b->female ? "male and female" : b->male ? "male" : b->female ? "female" : "");
		if (!b->bodyData)
			KitNoteColored(ImVec4(1, 0.7f, 0.4f, 1), "No body data (.att) in this slot: creatures fall back to another breed's.");
		if (b->imported && !b->source.empty())
			ImGui::TextDisabled("From %s", b->source.c_str());
		if (b->disabled) {
			KitNoteColored(ImVec4(1, 0.7f, 0.4f, 1), "Disabled: an earlier version of the Borg Norns. It has no eggs.");
			LatestBorgLink();
		}
		const BreedTraits::Traits* made = b->imported ? BreedTraits::of(b->species, b->slot) : nullptr;
		if (const char* by = made && !made->author.empty() ? made->author.c_str() : b->imported ? PackCredit(b->source) : nullptr)
			ImGui::TextWrapped("By %s", by);
		// amphibians dry out on land (Drying.h; Caitlin's idea, 2026-12-15)
		if (b->imported && to_ascii_lowercase(b->source).find("frog") != std::string::npos)
			KitNote("Amphibious: they breathe water, and dry out on land. Every three days they must get back to the water (a pond, the sea, a flood or the rain), or they faint and then die. A drink from a fountain and rain puddles help a little.");
		if (b->imported && to_ascii_lowercase(b->name).rfind("kai", 0) == 0)
			KitNote("Their babies live on milk: they cannot digest solid food until they are children. Their mother nurses them. For one hatched without a mother, put a Baby's Milk vendor nearby (Agent Injector).");
		if (b->kind >= 0 && b->kind != b->species)
			KitNote("Its pictures are filed in the %s set (slot %s): the pack's authors put them there.", BreedSpeciesName(b->species),
				breedSlotName(b->slot).c_str());
		if (b->origSpecies >= 0)
			KitNote("Moved from the %s set, slot %s; the old files are kept for creatures hatched before.", BreedSpeciesName(b->origSpecies),
				breedSlotName(b->origSlot >= 0 ? b->origSlot : b->slot).c_str());
		if (b->imported && b->origSlot >= 0 && b->origSlot != b->slot)
			KitNote("Moved from slot %s; its files and genomes were changed to match.", breedSlotName(b->origSlot).c_str());
		if (made && !made->about.empty())
			ImGui::TextDisabled("%s", made->about.c_str());
		ImGui::PopTextWrapPos();
		ImGui::EndChild();
		const float buttonsFrom = ImGui::GetCursorPosY();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + paneW);
		// a norn breed filed in another set: move it into the norn set
		// (owner, 2026-11-11)
		if (b->imported && b->kind == 0 && b->species != 0) {
			static int slot = -1;
			static const BreedInfo* forBreed = nullptr;
			if (forBreed != b || breedsChanged) {
				forBreed = b;
				slot = DefaultNornSlotFor(*b);
			}
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("Move to the norn set as");
			ImGui::SameLine();
			std::string problem;
			ImGui::PushID(b->slot);
			const bool usable = moveSlotBox("nornslot", slot, 0, problem);
			ImGui::PopID();
			ImGui::SameLine();
			ImGui::BeginDisabled(!usable);
			const bool move = ImGui::Button("Move");
			ImGui::EndDisabled();
			if (!problem.empty())
				ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", problem.c_str());
			if (move) {
				std::string err;
				if (MoveBreedToNornSet(*b, slot, err)) {
					s_breed_message = fmt::format("Moved to norn slot {}.", breedSlotName(slot));
					sel_species = 0;
					sel_slot = slot;
					forBreed = nullptr;
				} else
					s_breed_message = "Couldn't move it: " + err;
			}
		}
		// an imported breed to another slot in its own set (owner, 2026-11-12:
		// the Kai norns to ka, past the old iv limit)
		if (b->imported && !(b->kind == 0 && b->species != 0)) {
			static int slot = -1;
			static const BreedInfo* forMove = nullptr;
			if (forMove != b || breedsChanged) {
				forMove = b;
				slot = -1;
			}
			ImGui::AlignTextToFramePadding();
			ImGui::Text("Move to %s slot", BreedSpeciesName(b->species));
			ImGui::SameLine();
			std::string problem;
			ImGui::PushID(b->slot);
			const bool usable = moveSlotBox("moveslot", slot, b->species, problem);
			ImGui::PopID();
			ImGui::SameLine();
			ImGui::BeginDisabled(!usable);
			const bool move = ImGui::Button("Move##toslot");
			ImGui::EndDisabled();
			if (!problem.empty())
				ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", problem.c_str());
			if (move) {
				std::string err;
				if (MoveBreedTo(BreedInfo(*b), b->species, slot, err)) {
					s_breed_message = fmt::format("Moved to slot {}.", breedSlotName(slot));
					sel_slot = slot;
					forMove = nullptr;
				} else
					s_breed_message = "Couldn't move it: " + err;
			}
		}
		ImGui::PopTextWrapPos();

		BreedHopSetting(b->species, b->slot, BreedLabel(*b), 274);
		BreedFlightSetting(b->species, b->slot, BreedLabel(*b), 274);
		bool canLay = b->parts.count('a') && b->parts.count('b');
		// the egg's sex (owner, 2026-11-11): either at random, or the one
		// chosen, among the sexes the breed has parts for
		static int s_eggSex = 0; // 0 either, 1 male, 2 female (as the egg carries it), 3 one of each (late, 2026-12-29)
		const bool bothSexes = b->male && b->female;
		if (s_eggSex == 3 && !bothSexes)
			s_eggSex = 0;
		if (s_eggSex == 1 && !b->male)
			s_eggSex = 0;
		if (s_eggSex == 2 && !b->female)
			s_eggSex = 0;
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Egg:");
		ImGui::SameLine();
		ImGui::RadioButton("Either##eggsex", &s_eggSex, 0);
		ImGui::SameLine();
		if (!b->female)
			ImGui::BeginDisabled();
		ImGui::RadioButton("Female##eggsex", &s_eggSex, 2);
		if (!b->female)
			ImGui::EndDisabled();
		ImGui::SameLine();
		if (!b->male)
			ImGui::BeginDisabled();
		ImGui::RadioButton("Male##eggsex", &s_eggSex, 1);
		if (!b->male)
			ImGui::EndDisabled();
		if (UiLanguage::current() == "en" || ImGui::GetItemRectMax().x + 40 + ImGui::CalcTextSize("Pair").x < ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x)
			ImGui::SameLine();
		else // (on a line of its own, below the others)
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::CalcTextSize("Egg:").x + ImGui::GetStyle().ItemSpacing.x);
		ImGui::BeginDisabled(!bothSexes);
		ImGui::RadioButton("Pair##eggsex", &s_eggSex, 3);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip(bothSexes ? "Two eggs at once, a female and a male" : "This breed has pictures for one sex only.");
		if (!canLay)
			ImGui::BeginDisabled();
		// developer aid: OPENC2E_TEST_BREED_LAY=1 lays one egg of the breed shown
		static bool testLay = devenv("OPENC2E_TEST_BREED_LAY") != nullptr;
		bool layNow = ImGui::Button(s_eggSex == 3 ? "Lay two eggs of this breed###lay" : "Lay an egg of this breed###lay") || (testLay && canLay);
		if (layNow && testLay)
			testLay = false;
		if (layNow) {
			auto genome = BreedBaseGenome(*b);
			if (genome.empty()) {
				s_breed_message = "No genome to start from (norn.gen, gren.gen, or ettn.gen).";
			} else {
				std::string err;
				static int s_laid = 0;
				genome = GenomeWithBreed(genome, *b);
				if (s_eggSex == 3) {
					// (side by side, neither hiding the other)
					const int x = rand_int32(5000, 5150);
					int laid = 0;
					for (int s : {2, 1})
						if (err.empty() && LayC2Egg({genome}, s, rand_int32(0, 10), fmt::format("b{:02d}", s_laid++ % 100), err, x + 44 * laid))
							laid++;
					if (laid > 0 && b->imported)
						Achievements::note("new_blood");
					if (laid == 2)
						Achievements::note("two_by_two");
					s_breed_message = laid == 2 ? fmt::format("Laid two eggs of {} by the incubator, a female and a male.", BreedLabel(*b)) : laid == 1 ? "Laid the female egg, but couldn't lay the male: " + err : "Couldn't lay the eggs: " + err;
					fmt::print("* {}\n", s_breed_message);
				}
				int sex = s_eggSex;
				if (sex == 0) // either: at random among the sexes it has
					sex = b->male && b->female ? rand_int32(1, 2) : b->female ? 2 : b->male ? 1 : rand_int32(1, 2);
				if (sex == 3)
					; // (laid above)
				else if (LayC2Egg({genome}, sex, rand_int32(0, 10), fmt::format("b{:02d}", s_laid++ % 100), err)) {
					if (b->imported)
						Achievements::note("new_blood");
					s_breed_message = fmt::format("Laid a {} egg of {} by the incubator.", sex == 2 ? "female" : "male", BreedLabel(*b));
					fmt::print("* {}\n", s_breed_message);
				}
				else
					s_breed_message = "Couldn't lay the egg: " + err;
			}
		}
		if (!canLay)
			ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip(!canLay ? "This breed has no head or no body." : s_eggSex == 3 ? "Two new eggs near the incubator from %s, wearing this breed's parts." : "A new egg near the incubator from %s, wearing this breed's parts.",
				b->genome.empty() ? "the species' standard genome" : b->genome.c_str());
		// (Caitlin, 2026-12-27: for artists to trace or draw over)
		ImGui::BeginDisabled(BreedPictures::busy());
		if (ImGui::Button("Save pictures as PNGs..."))
			BreedPictures::ask(*b);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Every picture of its body parts as a file of its own, by sex, age, and part, to trace or draw over in a paint program. You choose where they go.");
		if (b->imported) {
			static char rename[64];
			static int renaming = -1;
			if (renaming != b->species * 1000 + b->slot || breedsChanged) {
				renaming = b->species * 1000 + b->slot;
				std::snprintf(rename, sizeof(rename), "%s", b->name.c_str());
			}
			ImGui::SetNextItemWidth(180);
			if (ImGui::InputText("##rename", rename, sizeof(rename), ImGuiInputTextFlags_EnterReturnsTrue)) {
				for (auto& k : KnownBreeds())
					if (k.species == b->species && k.slot == b->slot)
						k.name = rename;
				SaveBreedRegistry();
			}
			ImGui::SameLine();
			ImGui::TextDisabled("name (Enter)");
			if (ImGui::Button("Remove..."))
				ImGui::OpenPopup("remove");
			if (ImGui::BeginPopup("remove")) {
				const int own = (int)filesOnlyOf(*b).size();
				ImGui::Text("Delete the %d file%s this breed installed in your data folder?", own, own == 1 ? "" : "s");
				if (own < (int)b->files.size())
					ImGui::TextDisabled("(The %d its pack's other breeds use too are kept.)", (int)b->files.size() - own);
				ImGui::TextDisabled("Creatures wearing it will use another breed's parts.");
				if (ImGui::Button("Delete them")) {
					removeBreed(*b);
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button("Keep"))
					ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
		s_buttons = ImGui::GetCursorPosY() - buttonsFrom + ImGui::GetStyle().ItemSpacing.y;
	}
	ImGui::EndChild();

	// what was last done, or else about slots: two lines, the rest by scrolling
	const float messageHeight = 2 * ImGui::GetTextLineHeightWithSpacing();
	if (s_plan) {
		ImGui::BeginGroup();
		ImportReview();
		ImGui::EndGroup();
		s_reviewExtra = ImGui::GetItemRectSize().y - (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y + messageHeight);
		return;
	}
	if (ImGui::Button("Import files...")) {
		static const SDL_DialogFileFilter filters[] = {{"Breed packs (zip, installer exe, COB, sprites, body data, genomes, eggs, exported creatures)", "zip;exe;cob;s16;c16;png;att;gen;gno;egg;exp"}, {"All files", "*"}};
		FileDialogs::open("breeds", BreedFilesChosen, nullptr, filters, 2, true);
	}
	ImGui::SameLine();
	if (ImGui::Button("Import a folder..."))
		FileDialogs::openFolder("breeds", BreedFilesChosen, nullptr);
	ImGui::SameLine();
	if (ImGui::Button("Rescan"))
		KnownBreeds(true);
	ImGui::BeginChild("message", ImVec2(PAGE_TEXT, messageHeight));
	if (!s_breed_message.empty())
		ImGui::TextWrapped("%s", s_breed_message.c_str());
	else
		KitNote("Slots: a-z, aa-zz, aaa-zzz, and aaaa-zzzz (475,254 for each species).\nA creature in a slot past iv cannot go back to the original game.");
	ImGui::EndChild();
}

void DrawBreedersKit() {
	KitCreatureHeader();
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Reproductive")) {
			ReproductivePage();
			KitTabEnd();
		}
		if (KitCreature() && KitTab("Insemination", KIT_PAGE_LINES)) {
			InseminationPage();
			KitTabEnd();
		}
		if (KitTab("Aphrodisiacs")) {
			AphrodisiacsPage();
			KitTabEnd();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
