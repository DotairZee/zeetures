// The Breed Builder's Rules tab: what the breed does that others do not.
//   Ready-made  the Cryolab's recipes (Recipes.h), given to the breed's
//               founders as inherited traits (BreedTraits::Gift)
//   Their own   rules in the scent-rule language (RuleText.h), with "breed"
//               for one of them and "others" for anyone else, shown as
//               sentences over the text itself

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "C2KitsInternal.h"
#include "HelpWindow.h"
#include "ImGuiUtils.h"
#include "creatures/Pheromones.h"
#include "creatures/Recipes.h"
#include "creatures/RuleText.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fmt/format.h>
#include <set>
#include <sstream>

namespace Openc2eImgui::Builder {

namespace {

std::vector<std::string> KnownScents() {
	std::vector<std::string> out;
	for (int i = 0; i < Pheromones::channelCount(); i++)
		if (const std::string n = Pheromones::channelName(i); !n.empty())
			out.push_back(n);
	return out;
}

const RuleText::Parsed& ParsedRules() {
	static RuleText::Parsed p;
	static std::string of;
	static bool read = false;
	if (!read || of != s_proj.traits.rules) {
		read = true, of = s_proj.traits.rules;
		const auto known = KnownScents();
		RuleText::Options o;
		o.scentKnown = [&](const std::string& n) { return std::find(known.begin(), known.end(), n) != known.end(); };
		o.extraWho = RuleText::breedWords("0-aa"); // (any breed: only read here)
		p = RuleText::parse(of, o);
	}
	return p;
}

std::vector<std::string> Lines(const std::string& text) {
	std::vector<std::string> out;
	std::istringstream in(text);
	for (std::string l; std::getline(in, l);)
		out.push_back(l);
	return out;
}
void SetLines(const std::vector<std::string>& lines) {
	std::string s;
	for (auto& l : lines)
		s += l + "\n";
	s_proj.traits.rules = s;
}

std::string Chemical(int c) {
	auto& n = KitChemicalNames();
	std::string s = c > 0 && c < (int)n.size() && n[c].size() > 1 ? n[c] : fmt::format("chemical {}", c);
	if (c > 0 && c < 18)
		std::transform(s.begin(), s.end(), s.begin(), ::tolower);
	return s;
}

// ---- a rule as a sentence ----

std::string WhoWords(const RuleText::Who& w) {
	if (w.object)
		return fmt::format("Things of the kind {} {} {}", w.family, w.genus, w.species);
	std::string s;
	static const char* kinds[] = {"All creatures", "Norns", "Grendels", "Ettins"};
	if (!w.extra.empty())
		s = w.extra[0] == '!' ? "Others" : "All of them";
	else
		s = kinds[std::clamp(w.creatureGenus, 0, 3)];
	if (w.sex >= 0)
		s += w.sex ? " (females" : " (males";
	if (w.stageFrom > 0 || w.stageTo < 6) {
		auto age = [](int a) { std::string t = AGES[std::clamp(a, 0, 6)]; t[0] = (char)std::tolower(t[0]); return t; };
		s += (w.sex >= 0 ? ", " : " (") + (w.stageFrom == w.stageTo ? age(w.stageFrom) : age(w.stageFrom) + " to " + age(w.stageTo));
		return s + ")";
	}
	return w.sex >= 0 ? s + ")" : s;
}

std::string WhenWords(const RuleText::Condition& c) {
	using C = RuleText::Condition;
	static const char* seasons[] = {"spring", "summer", "autumn", "winter"};
	auto level = [](int l) { return l >= 180 ? "very strong" : l >= 100 ? "strong" : l >= 40 ? "felt" : "hardly there"; };
	switch (c.kind) {
		case C::ChemAbove: return fmt::format("{} is at least {}", Chemical(c.chem), level(c.level));
		case C::ChemBelow: return fmt::format("{} is no more than {}", Chemical(c.chem), level(c.level));
		case C::Carrying: return "they carry something";
		case C::Empty: return "their hands are empty";
		case C::Dead: return "they are dead";
		case C::Asleep: return "they are asleep";
		case C::Awake: return "they are awake";
		case C::HereAbove: return "it is strong here";
		case C::HereBelow: return "it is faint here";
		case C::Ill: return "they are ill";
		case C::Day: return "it is day";
		case C::Night: return "it is night";
		case C::Wary: return "they are wary of grendels";
		case C::Amphibious: return "they breathe water";
		case C::Season: return std::string("it is ") + seasons[c.level & 3];
		case C::OthersAbove: return fmt::format("more than {} others are near", c.level);
		case C::OthersBelow: return fmt::format("fewer than {} others are near", c.level);
		case C::ContentAbove: return "they are content";
		case C::ContentBelow: return "they are discontented";
		case C::Hurt: return "they have just been hurt";
	}
	return "";
}

// a chemical felt, in words: a drive raised or lowered (18-34 raise drives
// 1-17, 35-51 lower them), or the chemical by name
std::string Felt(int chem, float amount) {
	const bool lowers = chem >= 35 && chem <= 51, drive = chem >= 18 && chem <= 51;
	const std::string what = Chemical(lowers ? chem - 34 : drive ? chem - 17 : chem);
	return ((amount < 0) != lowers ? "less " : "more ") + what;
}

std::string Sentence(const RuleText::Rule& r) {
	using R = RuleText::Rule;
	const std::string& typed = r.scent;
	const std::string scent = r.ownTrail ? "their own trail" : "the scent \"" + typed + "\"";
	std::string s = WhoWords(r.who) + " ";
	switch (r.kind) {
		case R::Emit: s += fmt::format("{} {}", r.strength >= 0.7f ? "give off a lot of" : r.strength >= 0.35f ? "give off" : "give off a little of", scent); break;
		case R::Chem: s += fmt::format("who smell {} feel {}", scent, Felt(r.chem, r.strength)); break;
		case R::Follow: s += r.serve ? "who smell " + scent + " serve whoever gives it off" : "who smell " + scent + " go towards it"; break;
		case R::Avoid: s += "who smell " + scent + " keep away from it"; break;
		case R::Mark: s += "mark whoever does it to them with " + scent; break;
		case R::Feel: s += fmt::format("feel {}", Felt(r.chem, r.strength)); break;
		case R::Mask: s += "give off none of " + scent; break;
		case R::Seasonal: s += "are changed more by the seasons"; break;
		case R::Imprint: s += "bond to the first they see"; break;
		case R::Hive: s += "learn what the others of the hive \"" + r.hive + "\" learn"; break;
		case R::Germ: s += "carry a germ that turns others into their breed"; break;
		case R::Shield: s += "are hurt less by each blow from the same creature"; break;
	}
	if (r.tend)
		s += ", and tend the needy";
	if (r.defend)
		s += ", and go for whoever carries it";
	for (size_t i = 0; i < r.when.size(); i++)
		s += (i ? " and " : ", when ") + WhenWords(r.when[i]);
	return s + ".";
}

BreedTraits::Gift* RecipeOf(const std::string& key) {
	for (auto& g : s_proj.traits.gifts)
		if (g.key == "recipe:" + key)
			return &g;
	return nullptr;
}

std::string s_recipe; // the one looked at

// ---- the ready-made ones ----

void RecipeList() {
	Heading("Ready-made");
	Hint("The Cryolab's recipes. The breed's founders hatch with them, and pass them down.");
	std::vector<std::string> groups;
	for (auto& r : Recipes::all())
		if (!r.later && std::find(groups.begin(), groups.end(), r.group) == groups.end())
			groups.push_back(r.group);
	for (auto& g : groups) {
		ImGui::Spacing();
		ImGui::TextDisabled("%s", g.c_str());
		for (auto& r : Recipes::all()) {
			if (r.later || r.group != g)
				continue;
			bool has = RecipeOf(r.key) != nullptr;
			ImGui::PushID(r.key.c_str());
			if (ImGui::Checkbox("##has", &has)) {
				Change();
				if (has)
					s_proj.traits.gifts.push_back({"recipe:" + r.key, Recipes::writeChosen(Recipes::complete(r, {})), false, 2});
				else
					std::erase_if(s_proj.traits.gifts, [&](auto& x) { return x.key == "recipe:" + r.key; });
				s_recipe = r.key;
				ChangedText();
			}
			ImGui::SameLine();
			if (ImGui::Selectable(r.name.c_str(), s_recipe == r.key))
				s_recipe = r.key;
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", r.summary.c_str());
			ImGui::PopID();
		}
	}
}

// what the germ of Assimilation does, day by day
void Assimilated(const Recipes::Chosen& chosen) {
	auto is = [&](const char* k, const char* v) {
		auto it = chosen.find(k);
		return it != chosen.end() && it->second == v;
	};
	static const std::vector<int> TURN[5] = {{6, 13}, {4, 5, 9, 10}, {2, 3, 7, 8, 11, 12}, {0}, {1}}; // tail, arms, legs, body, head
	static const char* steps[6] = {"caught", "tail", "arms", "legs", "body", "head"};
	ImGui::Spacing();
	Heading("What happens to whoever catches it");
	static Pic pics[6];
	static int gen = 0, madeFor = -1;
	if (madeFor != s_gen) {
		madeFor = s_gen, gen++;
		std::set<int> turned;
		for (int step = 0; step < 6; step++) {
			if (step)
				turned.insert(TURN[step - 1].begin(), TURN[step - 1].end());
			// (those not turned yet, in grey: whoever they are)
			auto parts = PlaceParts(4, true, WalkPoses(4, true)[0]);
			std::vector<Pic> grey(parts.size());
			for (size_t i = 0; i < parts.size(); i++)
				if (parts[i].pic && !turned.count(parts[i].part)) {
					grey[i] = *parts[i].pic;
					for (size_t k = 0; k + 3 < grey[i].px.size(); k += 4) {
						const int l = (grey[i].px[k] * 3 + grey[i].px[k + 1] * 6 + grey[i].px[k + 2]) / 10;
						grey[i].px[k] = grey[i].px[k + 1] = grey[i].px[k + 2] = (uint8_t)(70 + l / 3);
					}
					parts[i].pic = &grey[i];
				}
			pics[step] = PaintParts(parts);
		}
	}
	const int across = ImGui::GetContentRegionAvail().x < 6 * 92 ? 3 : 6; // (room for the words under each)
	const float w = std::floor((ImGui::GetContentRegionAvail().x - (across - 1) * 4) / across), tall = 96 + 17 + 2 * ImGui::GetTextLineHeight() + 6;
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	for (int i = 0; i < 6; i++) {
		const std::string when = is("pace", "quick") ? "a few min on" : is("pace", "season") ? fmt::format("season {}", i) : fmt::format("day {}", i);
		const ImVec2 a = p + ImVec2(i % across * (w + 4), i / across * tall), b = a + ImVec2(w, 96);
		ImVec2 corner;
		Checker(dl, a, b);
		FitPic(dl, TexOf(fmt::format("rules/turn{}", i), pics[i], gen), a, b, 2, corner);
		dl->AddText(ImVec2(a.x + 2, b.y + 2), GOLD, steps[i]);
		if (i)
			PaintText(dl, ImVec2(a.x + 2, b.y + 17), IM_COL32(150, 150, 156, 255), when.c_str(), w - 2);
	}
	ImGui::Dummy(ImVec2(0, tall * (6 / across)));
	Hint(is("antibodies", "yes") ? "A healthy one can fight it off before it is done; one who has is safe from it." : "Nothing in their body can fight it off: only the Cryolab can.");
	Hint(is("passes", "self") ? "Only the breed's own pass it on." : "Those turned pass it on too: one of them can turn a whole world.");
}

void RecipePanel() {
	if (static std::string of; of != s_dir.string()) { // (a project opened: at its first one)
		of = s_dir.string(), s_recipe.clear();
		for (auto& gift : s_proj.traits.gifts)
			if (gift.key.rfind("recipe:", 0) == 0 && s_recipe.empty())
				s_recipe = gift.key.substr(7);
	}
	const Recipes::Recipe* r = Recipes::find(s_recipe);
	if (!r) {
		Heading("A ready-made rule");
		Hint("Tick one on the left to give it to the breed, or click its name to read about it.");
		return;
	}
	BreedTraits::Gift* g = RecipeOf(r->key);
	Heading(r->name.c_str());
	ImGui::PushTextWrapPos(0);
	ImGui::TextUnformatted((r->about.empty() ? r->summary : r->about).c_str());
	ImGui::PopTextWrapPos();
	Recipes::Chosen chosen = Recipes::complete(*r, g ? Recipes::readChosen(g->options) : Recipes::Chosen());
	ImGui::BeginDisabled(!g);
	for (auto& o : r->options) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(o.label.c_str());
		if (ImGui::GetContentRegionMax().x >= 130 + 150) // (or under its name)
			ImGui::SameLine(130);
		ImGui::SetNextItemWidth(-1);
		std::string now;
		for (auto& c : o.choices)
			if (c.key == chosen[o.key])
				now = c.label;
		if (ImGui::BeginCombo(("##" + o.key).c_str(), now.c_str())) {
			for (auto& c : o.choices)
				if (ImGui::Selectable(c.label.c_str(), c.key == chosen[o.key]) && g) {
					Change();
					chosen[o.key] = c.key;
					g->options = Recipes::writeChosen(chosen);
					ChangedText();
				}
			ImGui::EndCombo();
		}
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Passed down");
	if (ImGui::GetContentRegionMax().x >= 130 + 150)
		ImGui::SameLine(130);
	for (bool rec : {false, true}) {
		if (Choice(rec ? "Recessive" : "Dominant", g && g->recessive == rec) && g && g->recessive != rec) {
			Change();
			g->recessive = rec;
			ChangedText();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", rec ? "Young by another breed carry it unseen; it shows when two carriers' lines meet." : "One copy is enough: every one of their young has it.");
		ImGui::SameLine(0, 4);
	}
	ImGui::NewLine();
	ImGui::EndDisabled();
	if (r->key == "assimilation")
		Assimilated(chosen);
	else if (KitFoldNext("builder/rules", false), KitFoldKeep("builder/rules", false, ImGui::TreeNode("Its rules, as the game reads them"))) {
		ImGui::PushTextWrapPos(0);
		ImGui::TextDisabled("%s", Recipes::expand(*r, chosen).c_str());
		ImGui::PopTextWrapPos();
		ImGui::TreePop();
	}
}

// ---- one of the player's own ----

struct Pick {
	const char *word, *text;
};
const std::vector<Pick> WHOS = {{"breed", "one of the breed"}, {"others", "anyone else"}, {"any", "any creature"}, {"norn", "norns"}, {"grendel", "grendels"}, {"ettin", "ettins"}};
const std::vector<Pick> SEXES = {{"", "of either sex"}, {":female", "(females)"}, {":male", "(males)"}};
const std::vector<Pick> AGE = {{"", "of any age"}, {"@baby-child", "(the young)"}, {"@adolescent-youth", "(the half grown)"}, {"@adult-senile", "(the grown)"}, {"@old-senile", "(the old)"}};
const std::vector<Pick> DOES = {{"emit", "gives off a scent"}, {"chem", "feels something on smelling"}, {"follow", "goes towards"}, {"avoid", "keeps away from"}, {"feel", "feels something"}, {"shield", "learns to take blows"}};
const std::vector<Pick> FEELS = {{"27", "more fear"}, {"44", "less fear"}, {"25", "lonelier"}, {"42", "less lonely"}, {"29", "angrier"}, {"46", "calmer"}, {"28", "bored"}, {"45", "less bored"}, {"24", "sleepier"}, {"20", "hungrier"}, {"37", "less hungry"}, {"35", "less pain"}, {"34", "stressed"}, {"51", "less stressed"}, {"52", "rewarded"}, {"53", "punished"}};
const std::vector<Pick> HOW = {{"0", "a little"}, {"1", "somewhat"}, {"2", "a lot"}};
const std::vector<Pick> WHEN = {{"", "always"}, {"day", "by day"}, {"night", "by night"}, {"spring", "in spring"}, {"summer", "in summer"}, {"autumn", "in autumn"}, {"winter", "in winter"}, {"asleep", "while asleep"}, {"awake", "while awake"}, {"ill", "while ill"}, {"hurt", "just after being hurt"}, {"carrying", "while carrying something"},
	{"10>100", "while frightened"}, {"12>100", "while angry"}, {"3>140", "while hungry"}, {"others>4", "in a crowd"}, {"others<1", "while alone"}, {"content>0.7", "while content"}};

bool Chip(const char* id, const std::vector<Pick>& list, int& at) {
	at = std::clamp(at, 0, (int)list.size() - 1);
	const float room = ImGui::GetContentRegionMax().x - ImGui::GetCursorPosX(), w = ImGui::CalcTextSize(list[at].text).x + 34;
	if (room < w)
		ImGui::NewLine();
	ImGui::SetNextItemWidth(w);
	bool changed = false;
	if (ImGui::BeginCombo(id, list[at].text, ImGuiComboFlags_NoArrowButton)) {
		for (int i = 0; i < (int)list.size(); i++)
			if (ImGui::Selectable(list[i].text, i == at))
				at = i, changed = true;
		ImGui::EndCombo();
	}
	ImGui::SameLine(0, 5);
	return changed;
}

void NewRule() {
	static int who = 0, sex = 0, age = 0, does = 0, feels = 0, how = 1, when = 0;
	static char scent[32] = "";
	ImGui::AlignTextToFramePadding();
	Chip("##who", WHOS, who), Chip("##sex", SEXES, sex), Chip("##age", AGE, age), Chip("##does", DOES, does);
	const std::string verb = DOES[does].word;
	const bool smells = verb != "feel" && verb != "shield";
	if (smells) {
		if (ImGui::GetContentRegionMax().x - ImGui::GetCursorPosX() < 170)
			ImGui::NewLine();
		ImGui::SetNextItemWidth(130);
		ImGui::InputTextWithHint("##scent", "scent name", scent, sizeof(scent), ImGuiInputTextFlags_CharsNoBlank);
		ImGui::SameLine(0, 2);
		if (ImGui::ArrowButton("##known", ImGuiDir_Down))
			ImGui::OpenPopup("scents");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("The breed's own scents, and the game's.");
		ImGui::SameLine(0, 5);
		if (ImGui::BeginPopup("scents")) {
			for (auto& s : ParsedRules().scents)
				if (ImGui::Selectable((s.name + "  (the breed's)").c_str()))
					std::snprintf(scent, sizeof(scent), "%s", s.name.c_str());
			for (auto& n : KnownScents())
				if (n.find(':') == std::string::npos && ImGui::Selectable(n.c_str()))
					std::snprintf(scent, sizeof(scent), "%s", n.c_str());
			ImGui::EndPopup();
		}
	}
	if (verb == "chem" || verb == "feel")
		Chip("##feels", FEELS, feels);
	Chip("##how", HOW, how), Chip("##when", WHEN, when);
	std::string name;
	for (const char* c = scent; *c; c++)
		name += std::isalnum((unsigned char)*c) ? (char)std::tolower((unsigned char)*c) : '-';
	std::string line = std::string(WHOS[who].word) + SEXES[sex].word + AGE[age].word;
	static const char* emit[] = {"0.2", "0.5", "1.0"};
	static const char* chem[] = {"1", "3", "6"};
	static const char* pull[] = {"0.5", "1", "2"};
	static const char* shield[] = {"0.8", "0.6", "0.4"};
	if (verb == "emit")
		line += " emit " + name + " " + emit[how];
	else if (verb == "chem")
		line += " smell " + name + " chem " + FEELS[feels].word + " " + chem[how];
	else if (verb == "feel")
		line += std::string(" feel ") + FEELS[feels].word + " " + chem[how];
	else if (verb == "shield")
		line += std::string(" shield ") + shield[how];
	else
		line += " smell " + name + " " + verb + " " + pull[how];
	if (WHEN[when].word[0])
		line += std::string(" when ") + WHEN[when].word;
	ImGui::NewLine();
	ImGui::BeginDisabled(smells && name.empty());
	if (ImGui::Button("Add this rule")) {
		Change();
		auto lines = Lines(s_proj.traits.rules);
		if (smells) {
			bool known = false;
			for (auto& s : ParsedRules().scents)
				known |= s.name == name;
			for (auto& n : KnownScents())
				known |= n == name;
			if (!known) // (a scent of the breed's own, named before the rules)
				lines.insert(lines.begin(), "scent " + name + " spread 0.12 fade 0.03");
		}
		lines.push_back(line);
		SetLines(lines);
		ChangedText();
	}
	ImGui::EndDisabled();
	const std::string about = smells && name.empty() ? "name a scent first" : line;
	Along(std::min(200.f, TextWidth(about.c_str())));
	ImGui::TextDisabled("%s", about.c_str());
}

void OwnRules() {
	Heading("Their own rules");
	Hint("For the breed itself, as long as a creature has their head. A rule says who does what, and when.");
	const RuleText::Parsed& p = ParsedRules();
	const float low = std::max(150.f, ImGui::GetContentRegionAvail().y * 0.36f);
	BeginPanel("sentences", ImVec2(0, -low));
	int cut = -1;
	for (auto& r : p.rules) {
		ImGui::PushID(r.line);
		if (ImGui::SmallButton("x"))
			cut = r.line;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Take this rule out.");
		ImGui::SameLine();
		ImGui::PushTextWrapPos(0);
		ImGui::TextUnformatted(Sentence(r).c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopID();
	}
	if (p.rules.empty())
		Hint("None yet. Make one below: for example, one of the breed gives off a scent called lullaby, and anyone else who smells it grows calmer.");
	for (auto& e : p.errors) {
		ImGui::PushTextWrapPos(0);
		ImGui::TextColored(ImColor(RED), "Line %d is left out: %s.", e.line, e.why.c_str());
		ImGui::PopTextWrapPos();
	}
	if (cut > 0) {
		Change();
		auto lines = Lines(s_proj.traits.rules);
		if (cut <= (int)lines.size())
			lines.erase(lines.begin() + cut - 1);
		SetLines(lines);
		ChangedText();
	}
	ImGui::Separator();
	ImGui::TextColored(ImColor(GOLD), "+ A rule of your own");
	NewRule();
	ImGui::EndChild();
	ImGui::Separator();
	ImGui::TextDisabled("The rules as text. Their words:");
	Along(TextWidth("Pheromone Guide"), TextWidth(" "));
	if (ImGui::TextLink("Pheromone Guide"))
		OpenHelpTopic("Pheromone Guide"); // (data/help/help-topics.md)
	static char text[16384];
	static std::string shown;
	static bool editing = false, kept = false; // (kept: for Undo, at its first letter)
	if (!editing && shown != s_proj.traits.rules) {
		shown = s_proj.traits.rules;
		std::snprintf(text, sizeof(text), "%s", shown.c_str());
	}
	if (ImGui::InputTextMultiline("##text", text, sizeof(text), ImVec2(-1, -1), ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_WordWrap)) {
		if (!kept)
			Change(), kept = true;
		s_proj.traits.rules = shown = text;
		ChangedText(false);
	}
	if (ImGui::IsItemActivated())
		editing = true, kept = false;
	if (ImGui::IsItemDeactivated()) {
		editing = false;
		ChangedText();
	}
}

} // namespace

std::vector<std::string> RuleProblems() {
	std::vector<std::string> out;
	for (auto& e : ParsedRules().errors)
		out.push_back(fmt::format("Line {}: {}.", e.line, e.why));
	return out;
}

void RulesTab() {
	ImGui::Spacing();
	const float w = ImGui::GetContentRegionAvail().x;
	// (in a narrow window the rule chosen is under the list)
	const bool narrow = w < 800;
	ImGui::BeginGroup();
	BeginPanel("recipes", ImVec2(narrow ? 270 : 220, narrow ? std::floor(ImGui::GetContentRegionAvail().y * 0.5f) : 0), ImGuiChildFlags_Borders);
	RecipeList();
	ImGui::EndChild();
	if (!narrow)
		ImGui::SameLine();
	BeginPanel("recipe", ImVec2(narrow ? 270 : (w - 220) * 0.42f, 0), ImGuiChildFlags_Borders);
	RecipePanel();
	ImGui::EndChild();
	ImGui::EndGroup();
	ImGui::SameLine();
	BeginPanel("own", ImVec2(0, 0), ImGuiChildFlags_Borders);
	OwnRules();
	ImGui::EndChild();
}

} // namespace Openc2eImgui::Builder
