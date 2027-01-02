// The Breed Builder's Description tab, the zip a breed is shared in, and the
// checklist of what is still to do.
//
// The zip (a Zeetures package: owner, 2026-12-23, "once you have created a
// breed in Zeetures, it is always a Zeetures breed") holds what the
// Hatchery's Breeds tab imports: the pictures (.s16) and body data (.att) of
// every part, age, and sex, the genome (.gen), breed.zeetures
// (BreedTraits.h), the egg's picture and the sounds it names, and a readme.

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "Breeds.h"
#include "C2KitsInternal.h"
#include "Cues.h"
#include "ImGuiUtils.h"
#include "PathResolver.h"
#include "creatures/Achievements.h"
#include "creatures/BreedSlots.h"
#include "creatures/Flight.h"
#include "creatures/Hopping.h"
#include "creatures/Heredity.h"
#include "creatures/Lightning.h"
#include "creatures/Recipes.h"
#include "creatures/Quirks.h"

#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fmt/format.h>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

std::string BreedName() {
	return s_proj.traits.name.empty() ? s_proj.name : s_proj.traits.name;
}

namespace {

std::string Lower(std::string s) {
	if (!s.empty())
		s[0] = (char)std::tolower((unsigned char)s[0]);
	return s;
}

std::string Wrapped(const std::string& text, size_t width, const std::string& indent) {
	std::string out;
	std::istringstream paragraphs(text);
	for (std::string para; std::getline(paragraphs, para);) {
		std::istringstream words(para);
		std::string line = indent;
		for (std::string w; words >> w;) {
			if (line.size() > indent.size() && line.size() + 1 + w.size() > width)
				out += line + "\n", line = indent;
			line += (line.size() > indent.size() ? " " : "") + w;
		}
		out += (line.size() > indent.size() ? line : "") + "\n";
	}
	return out;
}

// what the breed has of its own, each in a line
std::vector<std::string> OwnThings() {
	std::vector<std::string> out;
	const BreedTraits::Traits& t = s_proj.traits;
	auto named = [](const std::vector<std::string>& n) {
		std::string s;
		for (size_t i = 0; i < n.size(); i++)
			s += (i == 0 ? "" : i + 1 < n.size() ? ", " : n.size() > 2 ? ", and " : " and ") + n[i];
		return s;
	};
	if (t.flight)
		out.push_back(fmt::format("Flight ({}), where the player lets creatures fly", Lower(Flight::styleName(t.flight))));
	if (t.hops)
		out.push_back(fmt::format("Hopping ({}), where the player lets creatures hop", Lower(Hopping::styleName(t.hops))));
	if (auto it = s_proj.dials.find("breathes"); it != s_proj.dials.end() && it->second)
		out.push_back(it->second == 1 ? "Breathing air and water" : "Breathing only water");
	std::vector<std::string> gifts, recipes, morphs;
	for (auto& g : t.gifts)
		if (g.key.rfind("recipe:", 0) == 0) {
			if (auto* r = Recipes::find(g.key.substr(7)))
				recipes.push_back(r->name);
		} else if (auto* e = Lightning::findEffect(g.key))
			gifts.push_back(e->name);
	for (auto& [k, v] : t.founders)
		if (auto* l = Heredity::findLocus(k); l && v > l->founder && std::string(l->group) == "colour")
			morphs.push_back(l->name);
	if (!gifts.empty())
		out.push_back("Gifts: " + named(gifts));
	if (!recipes.empty())
		out.push_back("Ready-made rules: " + named(recipes));
	if (!t.ways.empty())
		out.push_back(HabitsNow() < 0 ? "Habits of their own" : HabitsNow() == 0 ? "None of their kind's habits" : "Another kind's habits");
	if (!t.quirks.empty()) {
		std::vector<std::string> all;
		for (auto& [k, v] : t.quirks)
			if (v == BreedTraits::QUIRK_ALWAYS)
				all.push_back(Quirks::name(Quirks::fromKey(k)));
		out.push_back(all.empty() || all.size() > 4 ? fmt::format("Quirks of their own ({})", t.quirks.size()) : "Quirks: " + named(all));
	}
	if (!t.rules.empty())
		out.push_back("Rules of their own");
	if (!morphs.empty())
		out.push_back("Colour morphs more common than usual: " + named(morphs));
	if (auto it = t.founders.find("plaincoat"); it != t.founders.end() && it->second > 0)
		out.push_back("Coats that are only colours");
	if (s_proj.milkOnly)
		out.push_back("Babies who live on milk alone");
	else if (auto it = t.founders.find("richmilk"); it != t.founders.end() && it->second > 0.4f)
		out.push_back("Rich milk");
	if (auto it = t.founders.find("milkseeking"); it != t.founders.end())
		out.push_back(it->second > 0 ? "Hungry babies look for milk" : "Hungry babies do not look for milk");
	if (t.egg.kind != BreedTraits::Egg::USUAL)
		out.push_back("An egg of their own");
	if (!t.voice.tongue.empty() || !t.voice.usualPitch() || !t.voice.sounds.empty())
		out.push_back("A voice of their own");
	return out;
}

// "Hebe, Kai, and Mer"
std::string Together(const std::vector<std::string>& v) {
	std::string s;
	for (size_t i = 0; i < v.size(); i++)
		s += (!i ? "" : v.size() == 2 ? " and " : i + 1 < v.size() ? ", " : ", and ") + v[i];
	return s;
}

// the installed breeds some parts are from, which whoever has the zip needs
std::vector<std::string> InstalledSources() {
	std::set<std::string> names;
	for (int i = 0; i < 14; i++)
		for (bool female : {false, true})
			if (const int from = PartOf(i, female).from; s_proj.sources.count(from))
				names.insert(TakenName(s_proj.species, from));
	return {names.begin(), names.end()};
}

std::string Readme() {
	const BreedTraits::Traits& t = s_proj.traits;
	std::string title = BreedName();
	std::transform(title.begin(), title.end(), title.begin(), ::toupper);
	std::string s = title + "  " + t.version + "\n";
	const std::string kind = Lower(SpeciesWord(s_proj.species));
	s += fmt::format("{} {} breed for Zeetures{}, made with the Breed Builder.\n\n", kind == "ettin" ? "An" : "A", kind, t.author.empty() ? "" : " by " + t.author);
	if (!t.about.empty())
		s += Wrapped(t.about, 72, "") + "\n";
	if (!t.care.empty())
		s += "Caring for them\n" + Wrapped(t.care, 72, "  ") + "\n";
	if (auto own = OwnThings(); !own.empty()) {
		s += "What they have of their own\n";
		for (auto& o : own)
			s += Wrapped(o, 72, "  ");
		s += "\n";
	}
	s += "Installing\n" + Wrapped("They need Zeetures. In the game: the Hatchery, Breeds, Import, then this zip. Their eggs then appear in the Hatchery. They do not work in the original Creatures 2.", 72, "  ") + "\n";
	const auto others = InstalledSources();
	if (std::any_of(std::begin(LIST), std::end(LIST), [](int i) { return PartOf(i, false).from >= 0 || PartOf(i, true).from >= 0; }))
		s += "Their pictures\n" + Wrapped("Some of their parts are those of other breeds, whose pictures are not in this zip: Zeetures takes the game's own from your copy of Creatures 2." + (others.empty() ? "" : fmt::format(" Others are from {}: install {} first, then this.", Together(others), others.size() == 1 ? "that breed" : "those breeds")), 72, "  ") + "\n";
	if (!t.credits.empty())
		s += "Credits\n" + Wrapped(t.credits, 72, "  ") + "\n";
	s += "Sharing\n" + Wrapped(std::string(BreedTraits::sharingChoices()[t.sharing]) + ".", 72, "  ");
	if (!t.email.empty() || !t.website.empty()) {
		s += "\nContact\n";
		for (auto& c : {t.email, t.website})
			if (!c.empty())
				s += "  " + c + "\n";
	}
	return s;
}

} // namespace

// A breed with parts of other breeds is shared without them: the zip says
// which breeds' they are, and in what colours and size, and the other
// player's own copy supplies the pictures (owner's ground rule: the game's
// files are never passed on; nor are another maker's)
const char* const MIX_FILE = "mix.zeetures";

namespace {
bool Taken(int part, bool female) {
	return PartOf(part, female).from != NOT_TAKEN;
}
int TakenParts() {
	int n = 0;
	for (int i = 0; i < 14; i++)
		n += Taken(i, false) || Taken(i, true);
	return n;
}
// ... in the zip's own list, which has nothing in it for what is drawn
bool Listed(int part, bool female) {
	const Hers& h = s_proj.hers[part];
	return (female && h.taken ? h.from : s_proj.parts[part].from) != NOT_TAKEN;
}
} // namespace

std::string MixText(int slot) {
	Project mix;
	mix.name = "mix";
	mix.species = s_proj.species, mix.slot = slot, mix.refSlot = s_proj.refSlot;
	mix.sources = s_proj.sources;
	mix.paint = s_proj.paint, mix.pattern = s_proj.pattern, mix.paintEyes = s_proj.paintEyes;
	for (int w = 0; w < 3; w++) // (the mouth may be one of the drawings, which this list has not got)
		for (auto& [part, c] : mix.paint[w])
			c.rgb = ColourOf(c, w == FEMALES);
	if (auto size = s_proj.dials.find("size"); size != s_proj.dials.end())
		mix.dials.insert(*size);
	for (int i = 0; i < 14; i++) {
		mix.parts[i].from = PartOf(i, false).from, mix.parts[i].drawEach = IsFoot(i);
		mix.hers[i].from = PartOf(i, true).from, mix.hers[i].taken = mix.hers[i].from != mix.parts[i].from;
	}
	return Serialize(mix);
}

std::vector<std::pair<std::string, Bytes>> FilesOfMix(const std::string& text, std::string& note) {
	std::vector<std::pair<std::string, Bytes>> files;
	Project mix;
	if (!Deserialize(text, mix) || mix.slot < 0 || mix.slot >= BREED_SLOTS || mix.species > 2) {
		note = "Its list of the game's own parts can't be read, so those parts are missing.";
		return files;
	}
	const auto& breeds = GameBreeds(mix.species);
	std::set<std::string> lacking;
	SettleSources(mix); // (an installed breed: by its name, wherever this player has it)
	std::vector<int*> froms;
	for (auto& p : mix.parts)
		p.ages.clear(), p.flight.clear(), froms.push_back(&p.from); // (it has no drawings, whatever it says)
	for (auto& h : mix.hers)
		h.ages.clear(), h.flight.clear(), froms.push_back(&h.from);
	for (int* from : froms) {
		const auto known = mix.sources.find(*from);
		if (*from >= 0 && (known != mix.sources.end() ? SourceGone(mix, *from) : !FindGameBreed(mix.species, *from))) {
			lacking.insert(known != mix.sources.end() && !known->second.name.empty() ? known->second.name : "one of the breeds");
			*from = breeds.empty() ? NOT_TAKEN : FindGameBreed(mix.species, DefaultReference(mix.species)) ? DefaultReference(mix.species) : breeds[0].slot;
		}
	}
	if (!lacking.empty())
		note = breeds.empty() ? "Your copy of the game has none of the breeds they are mixed from, so those parts are missing." : fmt::format("Some of their parts are from {}, which you do not have: {}'s take their place. To have them as they were made, install {} first, then import this again.", Together({lacking.begin(), lacking.end()}), FindGameBreed(mix.species, DefaultReference(mix.species)) ? FindGameBreed(mix.species, DefaultReference(mix.species))->name : breeds[0].name, lacking.size() == 1 ? "that breed" : "those breeds");
	if (mix.refSlot < 0 || !FindBreed(mix.species, mix.refSlot))
		mix.refSlot = DefaultReference(mix.species);
	const int slot = mix.slot;
	const fs::path work = getUserDataDir() / "import-work";
	std::error_code ec;
	fs::remove_all(work, ec);
	std::vector<std::string> stems;
	{
		Aside only(std::move(mix), {});
		if (!WritePictures(work, work, slot, stems, Listed))
			note = "The parts from your own game couldn't be made ready.";
	}
	for (auto& s : stems)
		for (const char* ext : {".s16", ".att"})
			files.push_back({s + ext, ReadBytes(work / (s + ext))});
	fs::remove_all(work, ec);
	return files;
}

bool ExportZip(const fs::path& to, std::string& msg) {
	if (!ReadyForGame(msg))
		return false;
	// (a slot to be named by: the importer finds a free one of its own)
	const int slot = s_proj.slot >= 26 ? s_proj.slot : 26;
	const std::string stem = CleanName(BreedName());
	std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
	const fs::path work = s_dir / "export-work";
	std::error_code ec;
	fs::remove_all(work, ec);
	std::vector<std::string> stems;
	const bool wrote = WritePictures(work, work, slot, stems, [](int i, bool female) { return !Taken(i, female); });
	for (const char* ext : {".s16", ".att"})
		for (auto& s : stems)
			files.push_back({(std::strcmp(ext, ".s16") == 0 ? "Images/" : "Body Data/") + s + ext, ReadBytes(work / (s + ext))});
	fs::remove_all(work, ec);
	if (!wrote) {
		msg = "Couldn't write the breed's pictures into " + s_dir.string() + ".";
		return false;
	}
	files.push_back({"Genetics/" + stem + ".gen", ProjectGenome(s_proj.species, slot)});
	if (files.back().second.empty()) {
		msg = "The breed has no genome to start from (Genome tab).";
		return false;
	}
	BreedTraits::Traits t = TraitsForGame();
	for (auto& which : t.flightPictures)
		for (const char* ext : {".s16", ".att"})
			files.push_back({BreedTraits::flightFile(which) + ext, BreedFile(BreedTraits::flightFile(which) + ext)});
	auto own = [&](std::string& name) {
		if (name.empty())
			return;
		if (Bytes b = ProjectFile(name); !b.empty())
			files.push_back({name, std::move(b)});
		else
			name.clear();
	};
	if (t.egg.kind != BreedTraits::Egg::DRAWN)
		t.egg.picture.clear();
	own(t.egg.picture);
	for (auto& [k, name] : t.voice.sounds)
		own(name);
	const std::string traits = "# A breed made in Zeetures: what they have beside their pictures and genome\n" + BreedTraits::write(t), readme = Readme();
	files.push_back({"breed.zeetures", Bytes(traits.begin(), traits.end())});
	if (TakenParts()) {
		const std::string mix = MixText(slot);
		files.push_back({MIX_FILE, Bytes(mix.begin(), mix.end())});
	}
	files.push_back({"readme.txt", Bytes(readme.begin(), readme.end())});
	const auto zip = KitWriteZip(files);
	// (written beside, then renamed: a half written zip is never left)
	const fs::path part = to.string() + ".part";
	{
		std::ofstream out(part, std::ios::binary);
		out.write((const char*)zip.data(), (std::streamsize)zip.size());
		if (!out) {
			msg = "Couldn't write " + to.string() + ".";
			fs::remove(part, ec);
			return false;
		}
	}
	fs::rename(part, to, ec);
	if (ec) {
		msg = "Couldn't write " + to.string() + ": " + ec.message() + ".";
		fs::remove(part, ec);
		return false;
	}
	Achievements::note("out_into_the_world");
	msg = fmt::format("Exported {} ({:.1f} MB, {} files). Others import it in the Hatchery's Breeds tab.", to.string(), zip.size() / 1e6, files.size());
	return true;
}

// ---- the export window ---------------------------------------------------------------------

static bool s_exportOpen = false, s_checkOpen = false;

void OpenExport() {
	s_exportOpen = true;
}

void AskWhereToExport() {
	AskForFile("export", "Zip files", "zip", true, fmt::format("{}-{}.zip", CleanName(BreedName()), s_proj.traits.version.empty() ? "1.0" : CleanName(s_proj.traits.version) == "breed" ? "1.0" : fs::path(s_proj.traits.version).filename().string()));
}

void ExportWindow() {
	fs::path got;
	if (TakeFile("export", got)) {
		if (got.extension() != ".zip")
			got += ".zip";
		if (ExportZip(got, s_message))
			s_exportOpen = false;
	}
	if (!s_exportOpen || !s_haveProject)
		return;
	// (as tall as what is in it; a new name, so that the tall one it was isn't
	// remembered: owner, 2026-12-25)
	FitInGame("###exportzip", ImVec2(600, 0));
	if (!ImGuiUtils::BeginWindow(fmt::format("Export Zip: {}###exportzip", s_proj.name).c_str(), &s_exportOpen)) {
		if (s_exportOpen)
			ImGuiUtils::EndWindow();
		return;
	}
	ImGui::PushTextWrapPos(0);

	ImGui::TextWrapped("One zip, for Zeetures. Whoever has it imports it in the Hatchery's Breeds tab, and it finds a free slot there by itself. If they have an earlier version, this one takes its place, so give it a new version number each time.");
	ImGui::Spacing();
	const BreedTraits::Traits& t = s_proj.traits;
	if (ImGui::BeginTable("what", 2, ImGuiTableFlags_RowBg)) {
		ImGui::TableSetupColumn("What you made", ImGuiTableColumnFlags_WidthFixed, 20 + TextWidth("Colour morphs and milk") + 16); // (the longest)
		ImGui::TableSetupColumn("In the zip");
		ImGui::TableHeadersRow();
		auto row = [&](const char* what, bool on, const std::string& how) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImDrawList* dl = ImGui::GetWindowDrawList();
			const ImVec2 p = ImGui::GetCursorScreenPos();
			dl->AddCircleFilled(p + ImVec2(7, ImGui::GetTextLineHeight() / 2), 4.5f, on ? Cues::dot(1, GREEN) : IM_COL32(110, 112, 120, 255));
			if (on && Cues::on())
				Cues::sign(dl, p + ImVec2(7, ImGui::GetTextLineHeight() / 2), 4.5f, true);
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 20);
			ImGui::TextUnformatted(what);
			ImGui::TableNextColumn();
			ImGui::PushTextWrapPos(0);
			if (on)
				ImGui::TextUnformatted(how.c_str());
			else
				ImGui::TextDisabled("%s", how.c_str());
			ImGui::PopTextWrapPos();
		};
		bool paint = false;
		for (auto& w : s_proj.paint)
			for (auto& [part, c] : w)
				paint |= c.percent > 0;
		for (auto& w : s_proj.pattern)
			for (auto& [part, c] : w)
				paint |= c.kind != Pattern::NONE;
		int gifts = 0, recipes = 0;
		for (auto& g : t.gifts)
			(g.key.rfind("recipe:", 0) == 0 ? recipes : gifts)++;
		const auto changes = ChangesInWords();
		const int own = 14 - TakenParts();
		const auto others = InstalledSources();
		row("Pictures and body data", true, own == 14 ? std::string("392 files: 14 parts at 7 ages, for both sexes") : fmt::format("{}which breeds {} part{} from, not their pictures: other players' own copies supply those{}", own ? fmt::format("{} files for the {} you drew, and ", own * 28, own) : "", 14 - own, own == 13 ? " is" : "s are", others.empty() ? "" : fmt::format(". They need {} installed first", Together(others))));
		if (t.flight == Flight::BODY_WINGS) {
			const size_t open = TraitsForGame().flightPictures.size();
			row("Wings open in flight", open > 0, open ? fmt::format("{} files: their body at 7 ages, for both sexes{}", open * 2, open > 14 ? fmt::format(", in {} positions of the wings", open / 14) : "") : FlightDrawn() ? "left out: their joints are not all placed" : "none: they fly in their usual pictures");
		}
		row("Paint", paint, !paint ? "none" : TakenParts() ? "painted on again as they are imported" : "in the pictures");
		row("Genome", true, changes.empty() ? "as it came" : fmt::format("{} change{}", changes.size(), changes.size() == 1 ? "" : "s"));
		row("Tint", s_proj.tint[0].on || s_proj.tint[1].on || s_proj.tint[2].on, s_proj.tint[0].on || s_proj.tint[1].on || s_proj.tint[2].on ? "in the genome's pigment genes" : "as it came");
		row("Flight", t.flight > 0, t.flight ? std::string(Flight::styleName(t.flight)) + ", where creatures may fly" : "none");
		row("Hopping", t.hops > 0, t.hops ? std::string(Hopping::styleName(t.hops)) + ", where creatures may hop" : "none");
		row("Gifts", gifts > 0, gifts ? fmt::format("{}, inherited", gifts) : "none");
		row("Quirks", !t.quirks.empty(), t.quirks.empty() ? "as any creature comes by them" : fmt::format("{} set, inherited", t.quirks.size()));
		row("Colour morphs and milk", BreedTraits::foundersSet(t), t.founders.empty() ? "by the game's own chances" : !BreedTraits::foundersSet(t) ? "colours by the game's own chances, and no Rich milk" : "how many of the founders carry them");
		row("Rules", recipes || !t.rules.empty(), recipes && !t.rules.empty() ? fmt::format("{} ready-made, and their own", recipes) : recipes ? fmt::format("{} ready-made", recipes) : t.rules.empty() ? "none" : "their own");
		row("Egg", t.egg.kind != BreedTraits::Egg::USUAL, t.egg.kind == BreedTraits::Egg::USUAL ? "any of the game's" : t.egg.kind == BreedTraits::Egg::STOCK ? "always the same one of the game's" : t.egg.picture.empty() ? "their own design" : "their own design and picture");
		const bool voice = !t.voice.tongue.empty() || !t.voice.usualPitch() || !t.voice.sounds.empty();
		row("Voice", voice, voice ? fmt::format("their own{}", t.voice.sounds.empty() ? "" : fmt::format(", with {} sound{}", t.voice.sounds.size(), t.voice.sounds.size() == 1 ? "" : "s")) : "as any of their kind");
		row("Readme and credits", true, "readme.txt, from the Description tab");
		ImGui::EndTable();
	}
	ImGui::Spacing();
	if (t.author.empty())
		ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.3f, 1), "No maker is named yet (Description tab).");
	if (auto wrong = RuleProblems(); !wrong.empty())
		ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.3f, 1), "%d of their rules can't be read, and will do nothing (Rules tab).", (int)wrong.size());
	if (s_proj.tried.empty())
		ImGui::TextDisabled("Not tried in the game yet: Test in Game shows them alive first.");
	if (!s_message.empty()) {
		ImGui::PushTextWrapPos(0);
		ImGui::TextColored(ImColor(GOLD), "%s", s_message.c_str());
		ImGui::PopTextWrapPos();
	}
	if (ImGui::Button("Export..."))
		AskWhereToExport();
	ImGui::SameLine();
	if (ImGui::Button("Cancel"))
		s_exportOpen = false;
	ImGuiUtils::EndWindow();
}

// ---- the checklist ---------------------------------------------------------------------------

namespace {

enum Need { NEEDED, SHOULD, COULD };
struct Item {
	const char* group;
	Need need;
	bool done, problem;
	std::string text; // (as it stands: what is missing, or what is done)
	std::string tab; // where to go
	int part = -1;
	bool flight = false; // (the body, with its wings open)
	const char* fix = nullptr; // a button that does it, by its name
	Gap gap;
};

std::vector<Item> MakeList() {
	std::vector<Item> out;
	auto add = [&](const char* group, Need need, bool done, const std::string& todo, const std::string& did, const char* tab, bool problem = false) -> Item& {
		out.push_back({group, need, done, problem && !done, done ? did : todo, tab});
		return out.back();
	};
	const BreedTraits::Traits& t = s_proj.traits;
	const auto missing = MissingParts();
	std::vector<std::pair<int, bool>> theirs; // (the females' apart only where whose part it is differs: else they have all the males do)
	for (int i : LIST) {
		theirs.push_back({i, false});
		if (Taken(i, false) != Taken(i, true) || (Taken(i, false) && PartOf(i, false).from != PartOf(i, true).from))
			theirs.push_back({i, true});
	}
	for (auto [i, female] : theirs) {
		const Part pt = PartOf(i, female);
		const std::string name = std::string(PARTS[i].name) + (female ? " (females)" : "");
		const bool ok = std::none_of(missing.begin(), missing.end(), [&](auto& m) { return m.rfind(PARTS[i].name, 0) == 0 && (m.size() == std::strlen(PARTS[i].name) || m[std::strlen(PARTS[i].name)] == ' ') && (!female || m.find("(males)") == std::string::npos); });
		if (pt.from != NOT_TAKEN) {
			const std::string whose = TakenName(s_proj.species, pt.from);
			add("Pictures", NEEDED, !SourceGone(s_proj, pt.from), name + ": from " + whose + ", which is not installed any more", name + (pt.from == LEFT_OUT ? ": they have no tail" : s_proj.sources.count(pt.from) ? ": from " + whose : ": the game's own, " + whose), "Sprites").part = i;
			continue;
		}
		add("Pictures", NEEDED, ok, name + (pt.drawn() ? ": a side view's joints are not placed" : ": not drawn"), name + ": drawn, with its joints", "Sprites").part = i;
		if (!pt.drawn())
			continue;
		// the views beyond the side one: toward you and away (frames 8 and 9)
		bool toward = false, away = false;
		int ages = 0;
		for (auto& [age, views] : pt.ages) {
			ages += !views.empty();
			for (auto& [k, v] : views)
				toward |= k % 10 == 8, away |= k % 10 == 9;
		}
		add("Pictures", SHOULD, toward && away, name + ": " + (toward ? "facing away" : away ? "facing you" : "facing you, and away,") + " not drawn (the side view stands in)", name + ": facing you and away", "Sprites").part = i;
		add("Pictures", COULD, ages > 1, name + ": one age drawn, the rest scaled from it", fmt::format("{}: {} ages drawn", name, ages), "Sprites").part = i;
		if (i == 1 && !female) {
			std::array<bool, 6> face{};
			bool shut = false;
			for (auto& [age, views] : pt.ages)
				for (auto& [k, v] : views)
					face[std::clamp(k / 20, 0, 5)] = true, shut |= (k / 10) % 2 == 1;
			for (int e = 1; e < 6; e++)
				add("Pictures", e <= 3 ? SHOULD : COULD, face[e], std::string("Head: no ") + Lower(EXPRESSIONS[e]) + " face (the neutral one stands in)", std::string("Head: a ") + Lower(EXPRESSIONS[e]) + " face", "Sprites").part = 1;
			add("Pictures", SHOULD, shut, "Head: eyes shut not drawn (they never blink)", "Head: eyes shut", "Sprites").part = 1;
		}
	}
	if (t.flight == Flight::BODY_WINGS) {
		const bool drawn = FlightDrawn(), ready = !WingPositions(4, false).empty();
		Item& open = add("Pictures", drawn ? SHOULD : COULD, ready, drawn ? "Body: with the wings open, a side view's joints are not placed" : "Body: none with the wings open (they fly in their usual pictures)", "Body: with the wings open, for flight", "Sprites", drawn);
		open.part = 0, open.flight = true;
		if (ready) {
			Item& beats = add("Pictures", COULD, WingPositions(4, false).size() > 1, "Body: the wings open in one position (they are held still in flight)", "Body: the wings beat in flight", "Sprites");
			beats.part = 0, beats.flight = true;
		}
	}
	if (missing.empty()) {
		static std::vector<Gap> gaps;
		static float checked = 0;
		checked = JointCheck(gaps);
		if (gaps.empty())
			add("Joints", SHOULD, checked >= 1, fmt::format("Looking for gaps between the parts: {:.0f}%", checked * 100), "No gaps between the parts, in any pose", "Sprites");
		for (auto& g : gaps) {
			Item& it = add("Joints", SHOULD, false, fmt::format("{}: {} pixels loose, at the {} of {}{}", PARTS[g.part].name, g.px, PARTS[g.fixPart].joints[std::clamp(g.fixJoint, 0, 5)] ? PARTS[g.fixPart].joints[std::clamp(g.fixJoint, 0, 5)] : "joint", Lower(PARTS[g.fixPart].name), g.flight ? ", wings open" : ""), "", "whole", true);
			it.gap = g, it.fix = "Move the joint in";
		}
	}
	add("Genome", NEEDED, ProjectGenomeRead() != nullptr, "No genome to start from", "A genome the game can read", "Genome", true);
	add("Genome", COULD, HasGenomeChanges() || !s_proj.genomeFile.empty(), "Their nature is an ordinary one's", "A nature of their own", "Genome");
	bool ageless = false, colours = false;
	for (auto& g : t.gifts)
		ageless |= g.key == "ageless";
	if (ageless)
		add("Genome", SHOULD, false, "They are ageless, so they can have no young", "", "Genome", true);
	if (auto it = s_proj.dials.find("breathes"); it != s_proj.dials.end() && it->second == 2)
		add("Genome", COULD, false, "They breathe only water: say so in \"Caring for them\"", "", "Description").done = !t.care.empty();
	Item& tried = add("Genome", SHOULD, !s_proj.tried.empty(), "Not tried in the game yet", "Tried in the game", "Sprites");
	tried.fix = "Test in Game";
	for (auto& w : RuleProblems())
		add("Rules", SHOULD, false, w, "", "Rules", true);
	bool rules = !t.rules.empty();
	for (auto& g : t.gifts)
		rules |= g.key.rfind("recipe:", 0) == 0;
	add("Rules", COULD, rules, "No rules of their own", "Rules of their own", "Rules");
	for (auto& w : s_proj.paint)
		colours |= !w.empty();
	for (auto& w : s_proj.pattern)
		colours |= !w.empty();
	for (auto& w : s_proj.tint)
		colours |= w.on;
	add("Colour", COULD, colours || BreedTraits::morphsSet(t), "Coloured as drawn", "Colours chosen", "Colour");
	add("Egg", COULD, t.egg.kind != BreedTraits::Egg::USUAL, "Their egg is any of the game's", "An egg of their own", "Egg");
	if (t.egg.kind == BreedTraits::Egg::DRAWN && !t.egg.picture.empty() && ProjectFile(t.egg.picture).empty())
		add("Egg", SHOULD, false, "The egg's picture is missing from the project", "", "Egg", true);
	add("Voice", COULD, !t.voice.tongue.empty() || !t.voice.usualPitch() || !t.voice.sounds.empty(), "They sound like any of their kind", "A voice of their own", "Voice");
	for (auto& [k, f] : t.voice.sounds)
		if (ProjectFile(f).empty())
			add("Voice", SHOULD, false, fmt::format("The sound for \"{}\" is missing from the project", k), "", "Voice", true);
	add("Description", SHOULD, !t.author.empty(), "No maker named", "Made by " + t.author, "Description");
	add("Description", SHOULD, !t.about.empty(), "No description", "A description", "Description");
	add("Description", COULD, !t.care.empty(), "Nothing on caring for them", "How to care for them", "Description");
	add("Description", COULD, !t.credits.empty(), "No credits", "Credits", "Description");
	add("Description", COULD, !t.email.empty() || !t.website.empty(), "No way to reach you (you need not give one)", "A way to reach you", "Description");
	return out;
}

const std::vector<Item>& List() {
	static std::vector<Item> list;
	static int genFor = -1, frame = -1;
	static std::string dir;
	// (again after a change, and now and then: the joint check goes on by itself)
	if (genFor != s_textGen * 31 + s_gen || dir != s_dir.string() || ImGui::GetFrameCount() - frame > (s_checkOpen ? 2 : 120)) {
		genFor = s_textGen * 31 + s_gen, dir = s_dir.string(), frame = ImGui::GetFrameCount();
		list = MakeList();
	}
	return list;
}

} // namespace

std::pair<int, int> ChecklistCount() {
	int done = 0;
	auto& l = List();
	for (auto& i : l)
		done += i.done;
	return {done, (int)l.size()};
}

void OpenChecklist() {
	s_checkOpen = !s_checkOpen;
}

void ChecklistWindow() {
	if (!s_checkOpen || !s_haveProject)
		return;
	FitInGame("###breedchecklist", ImVec2(720, 620));
	if (!ImGuiUtils::BeginWindow(fmt::format("Checklist: {}###breedchecklist", s_proj.name).c_str(), &s_checkOpen)) {
		if (s_checkOpen)
			ImGuiUtils::EndWindow();
		return;
	}
	ImGui::PushTextWrapPos(0);

	const std::vector<Item> list = List(); // (a copy: a button can change it)
	const auto [done, of] = ChecklistCount();
	static int show = 1;
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "%d of %d done", done, of);
	Along(160);
	ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImGui::ColorConvertU32ToFloat4(Cues::fill(Cues::Good, GREEN)));
	ImGui::ProgressBar(of ? (float)done / of : 0, ImVec2(std::min(260.f, ImGui::GetContentRegionAvail().x), 0), "");
	ImGui::PopStyleColor();
	static const char* shows[] = {"All", "To do", "Problems"};
	for (int k = 0; k < 3; k++) {
		Along(ButtonWidth(shows[k]), k ? 4 : 16);
		if (Choice(shows[k], show == k))
			show = k;
	}
	const ImU32 cols[] = {Cues::word(Cues::Bad, RED), Cues::word(Cues::Warn, IM_COL32(240, 180, 80, 255)), IM_COL32(146, 148, 156, 255), Cues::dot(1, GREEN)};
	// (color-blind mode: a triangle, a diamond, a square, and + for done)
	static const int symbols[] = {2, 3, 1};
	ImDrawList* dl = ImGui::GetWindowDrawList();
	auto dot = [&](int k) { // (3: done)
		const ImVec2 p = ImGui::GetCursorScreenPos() + ImVec2(7, ImGui::GetFrameHeight() / 2);
		if (Cues::on() && k < 3)
			Cues::symbol(ImGui::GetWindowDrawList(), p, symbols[k], 5, cols[k], 0);
		else
			ImGui::GetWindowDrawList()->AddCircleFilled(p, 5, cols[k]);
		if (Cues::on() && k == 3)
			Cues::sign(ImGui::GetWindowDrawList(), p, 5, true);
		ImGui::Dummy(ImVec2(14, ImGui::GetFrameHeight()));
		ImGui::SameLine(0, 4);
		ImGui::AlignTextToFramePadding();
	};
	(void)dl;
	static const char* needs[] = {"needed for the game", "should", "could"};
	for (int k = 0; k < 3; k++) {
		if (k)
			Along(18 + TextWidth(needs[k]), 16);
		dot(k);
		ImGui::TextDisabled("%s", needs[k]);
	}
	BeginPanel("items", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - 4));
	std::vector<std::string> groups;
	for (auto& i : list)
		if (std::find(groups.begin(), groups.end(), i.group) == groups.end())
			groups.push_back(i.group);
	int id = 0, shown = 0;
	bool test = false;
	for (auto& g : groups) {
		int in = 0, ok = 0, here = 0;
		for (auto& i : list)
			if (g == i.group)
				in++, ok += i.done, here += show == 0 || (show == 1 && !i.done) || (show == 2 && i.problem);
		if (!here)
			continue;
		ImGui::SeparatorText(fmt::format("{}   {} of {} done", g, ok, in).c_str());
		for (int need = 0; need < 3; need++)
			for (auto& i : list) {
				if (g != i.group || i.need != need || (show == 1 && i.done) || (show == 2 && !i.problem))
					continue;
				shown++;
				ImGui::PushID(id++);
				dot(i.done ? 3 : i.need);
				ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 160); // (its button is beyond)
				if (i.done)
					ImGui::TextDisabled("%s", i.text.c_str());
				else
					ImGui::TextUnformatted(i.text.c_str());
				ImGui::PopTextWrapPos();
				ImGui::SameLine(ImGui::GetContentRegionMax().x - 150);
				if (ImGui::Button(i.fix && !i.done ? i.fix : "Go there", ImVec2(146, 0))) {
					if (i.fix && !i.done && i.gap.px > 0)
						NudgeJoint(i.gap);
					else if (i.fix && !i.done)
						test = true;
					else {
						s_whole = i.tab == "whole", s_spriteSheet = false;
						s_goTab = s_whole ? "Sprites" : i.tab;
						if (i.part >= 0)
							s_part = i.part, s_inFlight = i.flight;
					}
				}
				ImGui::PopID();
			}
	}
	if (!shown)
		Hint(show == 2 ? "No problems found." : "Everything is done.");
	ImGui::EndChild();
	const auto missing = MissingParts();
	if (TestButton(missing.empty() ? "" : MissingText(missing)) || (test && missing.empty())) {
		if (TestInGame(s_message))
			SetBreedBuilderOpen(false);
	} else if (test)
		s_message = MissingText(missing);
	ImGui::SameLine();
	if (ImGui::Button("Close"))
		s_checkOpen = false;
	ImGuiUtils::EndWindow();
}

// ---- the Description tab ------------------------------------------------------------------------

namespace {

} // namespace

bool Field(const char* id, std::string& v, size_t most, ImVec2 box, const char* hint) {
	std::vector<char> text(most + 1, 0);
	std::snprintf(text.data(), text.size(), "%s", v.c_str());
	bool edited;
	if (box.y > 0)
		edited = ImGui::InputTextMultiline(id, text.data(), text.size(), box, ImGuiInputTextFlags_WordWrap);
	else {
		ImGui::SetNextItemWidth(-1);
		edited = ImGui::InputTextWithHint(id, hint, text.data(), text.size());
	}
	// (kept for Undo at its first letter: only clicking in it is no change)
	static bool kept = false;
	if (ImGui::IsItemActivated())
		kept = false;
	if (edited) {
		if (!kept)
			Change(), kept = true;
		v = text.data(), ChangedText(false);
	}
	if (ImGui::IsItemDeactivated())
		ChangedText();
	return edited;
}

void DescriptionTab() {
	BreedTraits::Traits& t = s_proj.traits;
	ImGui::Spacing();
	const float w = ImGui::GetContentRegionAvail().x;
	BeginPanel("about", ImVec2(w * 0.5f, 0), ImGuiChildFlags_Borders);
	Heading("About the breed");
	auto row = [&](const char* label, std::string& v, const char* hint, size_t most = 100) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(label);
		if (ImGui::GetContentRegionMax().x >= 150 + 200) // (or under its name)
			ImGui::SameLine(150);
		Field(fmt::format("##{}", label).c_str(), v, most, ImVec2(0, 0), hint);
	};
	row("Name", t.name, s_proj.name.c_str(), 60);
	row("Made by", t.author, "you, as you would like to be known", 60);
	row("Version", t.version, "1.0", 12);
	row("Email (optional)", t.email, "shown to everyone who has the zip");
	row("Website (optional)", t.website, "");
	// (what is left for the three boxes: below them are the tags and two rows of
	// choices, and there are four headings)
	const float left = ImGui::GetContentRegionAvail().y - 3 * ImGui::GetFrameHeightWithSpacing() - 4 * ImGui::GetTextLineHeightWithSpacing() - 3 * ImGui::GetStyle().ItemSpacing.y;
	const float unit = std::max(50.f, std::floor(left / 4.7f));
	Heading("Description");
	Field("##describe", t.about, 4000, ImVec2(-1, unit * 2));
	Heading("Caring for them");
	Field("##care", t.care, 4000, ImVec2(-1, unit * 1.5f));
	Heading("Credits: who made what, and what it began from");
	Field("##credits", t.credits, 2000, ImVec2(-1, unit * 1.2f));
	row("Tags", t.tags, "social, cold-hardy, flying ...", 120);
	ImGui::TextColored(ImColor(GOLD), "Sharing");
	auto& ways = BreedTraits::sharingChoices();
	for (int i = 0; i < (int)ways.size(); i++) {
		if (i % 2 && w * 0.25f >= CheckWidth(ways[i - 1]) + 12 && w * 0.25f + CheckWidth(ways[i]) <= ImGui::GetContentRegionMax().x)
			ImGui::SameLine(w * 0.25f);
		if (ImGui::RadioButton(ways[i], t.sharing == i) && t.sharing != i) {
			Change();
			t.sharing = i;
			ChangedText();
		}
	}
	ImGui::EndChild();
	ImGui::SameLine();
	BeginPanel("readmeside", ImVec2(0, 0));
	BeginPanel("readme", ImVec2(0, -190), ImGuiChildFlags_Borders);
	Heading("The readme, as the export will write it");
	ImGui::PushTextWrapPos(0);
	ImGui::g_TextAsIs++; // (as the file has it)
	ImGui::TextUnformatted(Readme().c_str());
	ImGui::g_TextAsIs--;
	ImGui::PopTextWrapPos();
	ImGui::EndChild();
	BeginPanel("exportside", ImVec2(0, 0), ImGuiChildFlags_Borders);
	Heading("Export");
	const auto missing = MissingParts();
	auto line = [&](bool ok, const std::string& good, const std::string& bad) {
		ImGui::PushTextWrapPos(0);
		ImGui::TextColored(ImColor(ok ? GREEN : IM_COL32(240, 180, 80, 255)), "%s %s", ok ? "+" : "o", (ok ? good : bad).c_str());
		ImGui::PopTextWrapPos();
	};
	line(missing.empty(), "every part is there", fmt::format("{} of 14 parts still to do", missing.size()));
	line(!s_proj.tried.empty(), "tried in the game", "not tried in the game yet");
	line(RuleProblems().empty(), "their rules can all be read", "some of their rules can't be read");
	line(s_proj.genomeFile.empty() || !t.credits.empty(), "credits are in order", fmt::format("credit whoever made the genome they began from ({})", s_proj.genomeLabel));
	ImGui::Spacing();
	ImGui::BeginDisabled(!missing.empty());
	if (ImGui::Button("Export Zip..."))
		OpenExport();
	Along(ButtonWidth("Install in Game"));
	if (ImGui::Button("Install in Game"))
		Install(s_message);
	ImGui::EndDisabled();
	ImGui::EndChild();
	ImGui::EndChild();
}

} // namespace Openc2eImgui::Builder
