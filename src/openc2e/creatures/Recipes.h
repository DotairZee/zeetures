#pragma once

// The Cryolab's recipes (owner, 2026-12-10/11; plan: experiment-chamber-
// plan.md, section 5): ready-made rule sets for one creature, as templates
// in recipes.txt (built into the program, like pheromones.txt; a copy in
// the player's Additions folder wins). Each has a name, a line on what it
// does, a few options, and its rule lines (RuleText.h) with {self} for its
// owner, {kin} for its kind, and {OPTION} for an option's chosen value. A
// line starting [OPTION=CHOICE,CHOICE] is kept only when that option is one
// of those. Parsing only: Experiments.h gives and takes them away, and
// Pheromones.h runs their rules. The Breed Builder (private) reads the same
// file and binds {self} to a breed.
//
// recipes.txt:
//   recipe KEY
//   name NAME                  (player-visible: British spelling)
//   summary LINE
//   about TEXT                 (more than one line: joined)
//   group GROUP                (the Cryolab's heading it goes under)
//   strain N                   (what it adds to a frozen heart's strain)
//   later                      (not built yet: shown, not offered)
//   option KEY LABEL
//   choice KEY VALUE LABEL     (VALUE "-": nothing; the first is the default)
//   rules
//   ...rule lines...
//   end

#include <map>
#include <string>
#include <vector>

namespace Recipes {

struct Choice {
	std::string key, value, label;
};
struct Option {
	std::string key, label;
	std::vector<Choice> choices; // (the first is the default)
};
struct Recipe {
	std::string key, name, summary, about, group;
	int strain = 15;
	bool later = false; // not built yet
	std::vector<Option> options;
	std::vector<std::string> rules; // the template's lines
};

// reads recipes.txt; mistakes in *errors ("line N: why")
std::vector<Recipe> parse(const std::string& text, std::vector<std::string>* errors = nullptr);

// the chosen options, "who=kin,strength=faint" (unknown or missing keys:
// the default)
using Chosen = std::map<std::string, std::string>;
Chosen readChosen(const std::string& text);
std::string writeChosen(const Chosen& chosen); // ("-" when empty)
// each option's choice, the default where none is chosen or it is unknown
Chosen complete(const Recipe& r, const Chosen& chosen);
// the rule lines with the options put in ({self} and {kin} left for
// RuleText::bind)
std::string expand(const Recipe& r, const Chosen& chosen);
// the chosen options for the player: "every creature, faint"
std::string describe(const Recipe& r, const Chosen& chosen);

// the game's recipes (recipes.txt: the player's copy, else the built-in
// one), read once and kept; reload() reads them again
const std::vector<Recipe>& all();
const Recipe* find(const std::string& key);
void reload();

} // namespace Recipes
