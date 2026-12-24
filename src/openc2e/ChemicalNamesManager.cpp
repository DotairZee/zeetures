#include "ChemicalNamesManager.h"

#include "Catalogue.h"
#include "Engine.h"
#include "PathResolver.h"
#include "World.h"
#include "common/Ranges.h"
#include "common/trim.h"
#include "fileformats/strFile.h"
#include "fileformats/verticalbarFile.h"

#include <algorithm>
#include <fmt/core.h>

ChemicalNamesManager::ChemicalNamesManager() = default;
ChemicalNamesManager::~ChemicalNamesManager() = default;

const std::vector<std::string>& ChemicalNamesManager::getChemicalNames() {
	if (!chemical_names_loaded) {
		if (engine.version < 3) {
			// c1/c2 are easy; c2e wants scary catalogue stuff.
			chemical_names = ReadStrFile(findMainDirectoryFile("allchemicals.str"));
		} else {
			if (catalogue.hasTag("chemical_names")) {
				// c2e has chemical names in a catalogue file
				// TODO: there's some really dumb issues here, like chem 90 being '90' instead of 'Wounded' in c3/ds
				// TODO: one possibility is that C3 has a short_chemical_names tag without this kind of stupidity..
				chemical_names = catalogue.getTag("chemical_names");
			}
		}
		chemical_names_loaded = true;
	}
	if (chemical_names.size() < 256) {
		chemical_names.resize(256);
	}
	// Zeetures (owner, 2026-11-29): names for the slots Creatures 2 leaves
	// blank, which its own creatures never use but some breed packs do: as
	// the packs name them (the Canny Norns' list: SeaASH and the drive
	// echoes; the Kai Norns': broodiness and milk), or as their use shows
	// (65 and 149, which no pack names); and Zeetures's medicines' own
	// (160-162). Help: "The unnamed chemicals".
	static const std::pair<int, const char*> unnamed[] = {
		{65, "Food Reserve"}, {132, "SeaASH"}, {149, "Stray Signal"},
		{192, "Broodiness Increase"}, {193, "Broodiness Decrease"}, {194, "Milk"}, {195, "Milk Byproducts"},
		{196, "Maternal Pheromone"}, {197, "Broodiness Echo"}, {198, "Oxytocin"}, {199, "Broodiness"},
		{200, "Pain Echo"}, {201, "Need for Pleasure Echo"}, {202, "Hunger Echo"}, {203, "Coldness Echo"},
		{204, "Hotness Echo"}, {205, "Tiredness Echo"}, {206, "Sleepiness Echo"}, {207, "Loneliness Echo"},
		{208, "Crowded Echo"}, {209, "Fear Echo"}, {210, "Boredom Echo"}, {211, "Anger Echo"},
		{212, "Sex Drive Echo"}, {213, "Injury Echo"}, {214, "Suffocation Echo"}, {215, "Thirst Echo"},
		{216, "Stress Echo"},
		// Zeetures's own medicines (creatures/Medicine.h; owner, 2026-12-02)
		{160, "Cough Suppressant"}, {161, "Fever Reducer"}, {162, "Pain Reliever"}};
	if (engine.version == 2)
		for (auto& [i, name] : unnamed)
			if (trim(chemical_names[i]).empty())
				chemical_names[i] = name;
	for (auto i : irange(256)) {
		chemical_names[i] = trim(chemical_names[i]);
		// Creatures 2's own list spells its smells "Pheramone" (Mating, Species,
		// Opposite Sex, Parent, Child, Sibling); shown spelled right (owner,
		// 2026-12-05: "it says \"mating pheramone\" as a typo for \"mating
		// pheromone\"--go find it and correct it!"). Only what is shown: the
		// game's file is left as it is.
		for (size_t at; (at = chemical_names[i].find("Pheramone")) != std::string::npos;)
			chemical_names[i].replace(at, 9, "Pheromone");
		if (chemical_names[i].empty()) {
			chemical_names[i] = fmt::format("<{}>", i);
		}
	}
	return chemical_names;
}

// Zeetures (owner, 2026-12-01, from a player's stream): Creatures 2's own
// groups leave out about half the named chemicals, every drive's Increase and
// Decrease among them, so a player who wanted to lower a sex drive found Sex
// Drive Decrease only under All, among 256. Now each drive in a group has its
// Increase and Decrease straight after it, and each named chemical is also in
// the group the Chemicals help topic puts it in, after the game's own (two new
// groups: Smells, and Life and movement). Breed packs' chemicals (help: "The
// unnamed chemicals") come last in theirs.
static void addZeeturesChemicalGroups(std::vector<std::pair<std::string, std::vector<int>>>& groups) {
	static const std::vector<std::pair<const char*, std::vector<int>>> more = {
		{"Digestive", {146, 152, 154, 153, 179, 180, 104, 113, 112, 173, 174, 155, 69, 68, 65, 194, 195}},
		{"Immune", {236, 237, 238, 239}},
		{"Medicinal", {159, 160, 161, 162}},
		{"Cardiovascular", {172, 156}},
		{"Respiration", {101, 102, 90, 93, 92, 69, 68}},
		{"Drives", {146, 175, 176, 199}},
		{"Learning", {168, 169, 132, 149, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 197}},
		{"Female Hormones", {109, 112, 113, 198, 199}},
		{"Male Hormones", {112, 113}},
		{"Smells", {116, 120, 117, 118, 119, 115, 121, 122, 123, 196}},
		{"Life and movement", {76, 172, 171, 177, 178}},
	};
	auto has = [](const std::vector<int>& v, int c) { return std::find(v.begin(), v.end(), c) != v.end(); };
	for (auto& [name, chems] : more) {
		auto g = std::find_if(groups.begin(), groups.end(), [&](auto& x) { return x.first == name; });
		if (g == groups.end()) {
			groups.emplace_back(name, std::vector<int>());
			g = groups.end() - 1;
		}
		for (int c : chems)
			if (!has(g->second, c))
				g->second.push_back(c);
	}
	// each drive's Increase and Decrease (18-34, 35-51; the Kai Norns'
	// Broodiness 199: 192, 193) straight after it, wherever it is
	for (size_t i = 1; i < groups.size(); i++) { // (not All)
		std::vector<int> out;
		auto& in = groups[i].second;
		for (int c : in) {
			if (!has(out, c))
				out.push_back(c);
			int up = 0, down = 0;
			if (c >= 1 && c <= 17)
				up = c + 17, down = c + 34;
			else if (c == 199)
				up = 192, down = 193;
			for (int pair : {up, down})
				if (pair && !has(out, pair))
					out.push_back(pair);
		}
		in = out;
	}
}

const std::vector<std::pair<std::string, std::vector<int>>>& ChemicalNamesManager::getChemicalGroups() {
	if (!chemical_groups_loaded) {
		chemical_groups.emplace_back("All", into_vector(irange(256)));

		if (engine.version == 2) {
			// c2 has a ChemGroups file with useful data.
			auto lines = ReadVerticalBarSeparatedValuesFile(findMainDirectoryFile("Applet Data/ChemGroups"));

			std::vector<std::pair<std::string, std::vector<int>>> chemgroups;
			for (auto l : lines) {
				std::string groupname = l[0];
				std::vector<int> chemids;
				for (auto i = l.begin() + 1; i != l.end(); ++i) {
					chemids.push_back(std::stoi(*i));
				}
				chemical_groups.emplace_back(groupname, chemids);
			}
			addZeeturesChemicalGroups(chemical_groups);

		} else if (catalogue.hasTag("chemical graphing groups")) {
			// Creatures 3 has groups in the catalogue file
			const auto& groupnames = catalogue.getTag("chemical graphing groups");
			for (auto it : enumerate(groupnames)) {
				std::vector<int> chemids;
				std::string tagname = fmt::format("chemical graphing group {}", it.first + 1);
				if (catalogue.hasTag(tagname)) {
					const auto& chemids_tag = catalogue.getTag(tagname);
					for (auto c : chemids_tag) {
						int chem = std::stoi(c);
						if (chem != 0) {
							chemids.push_back(chem);
						}
					}
				}
				chemical_groups.emplace_back(it.second, chemids);
			}
		}

		chemical_groups_loaded = true;
	}
	return chemical_groups;
}