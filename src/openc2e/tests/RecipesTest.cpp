// The scent-rule language (creatures/RuleText.h), the Cryolab's recipes
// (creatures/Recipes.h, additions/recipes.txt) and rule sets that belong to
// one creature (creatures/Pheromones.h).

#include "openc2e/Additions.h"
#include "openc2e/creatures/Pheromones.h"
#include "openc2e/creatures/Recipes.h"
#include "openc2e/creatures/RuleText.h"

#include <gtest/gtest.h>
#include <set>
#include <string>

namespace {

std::string builtin(const char* name) {
	auto d = EmbeddedAddition(name);
	return std::string(reinterpret_cast<const char*>(d.data()), d.size());
}

std::string errorsOf(const RuleText::Parsed& p) {
	std::string out;
	for (auto& e : p.errors)
		out += "line " + std::to_string(e.line) + ": " + e.why + " (" + e.text + ")\n";
	return out;
}

// the scents pheromones.txt names (a rule set may use them)
std::set<std::string> fileScents() {
	std::set<std::string> out;
	for (auto& s : RuleText::parse(builtin("pheromones.txt")).scents)
		out.insert(s.name);
	return out;
}

RuleText::Options ownerOptions() {
	static const std::set<std::string> known = fileScents();
	RuleText::Options o;
	o.ownerWords = true;
	o.scentKnown = [](const std::string& n) { return known.count(n) > 0; };
	return o;
}

} // namespace

TEST(RuleText, PheromonesFileReadsClean) {
	RuleText::Parsed p = RuleText::parse(builtin("pheromones.txt"));
	EXPECT_EQ(errorsOf(p), "");
	EXPECT_GE(p.scents.size(), 20u);
	EXPECT_GE(p.rules.size(), 60u);
	int personalities = 0;
	for (auto& r : p.rules)
		personalities += r.personality;
	EXPECT_GT(personalities, 10);
	// none of the file's rules is said of an owner
	for (auto& r : p.rules)
		EXPECT_EQ(r.who.relation, RuleText::Who::ANYONE) << r.line;
}

TEST(RuleText, OwnerWordsOnlyInRuleSets) {
	const std::string text = "scent x\nself emit x 1\n";
	RuleText::Parsed file = RuleText::parse(text);
	ASSERT_EQ(file.errors.size(), 1u);
	EXPECT_EQ(file.errors[0].why, "self is only for a creature's own rules");
	RuleText::Options o;
	o.ownerWords = true;
	RuleText::Parsed set = RuleText::parse(text, o);
	EXPECT_EQ(errorsOf(set), "");
	ASSERT_EQ(set.rules.size(), 1u);
	EXPECT_EQ(set.rules[0].who.relation, RuleText::Who::SELF);
}

TEST(RuleText, WhoWords) {
	RuleText::Options o;
	o.ownerWords = true;
	RuleText::Parsed p = RuleText::parse("scent x\n"
										 "others:female@adult smell x avoid 1\n"
										 "kin@baby-child smell x follow 1\n"
										 "strangers smell x chem 10 1\n"
										 "mon:K3BX smell x chem 10 1\n"
										 "mon:K3BX:male@adult-old emit x 1\n"
										 "grendel.boney:female smell x avoid 1\n",
		o);
	EXPECT_EQ(errorsOf(p), "");
	ASSERT_EQ(p.rules.size(), 6u);
	EXPECT_EQ(p.rules[0].who.relation, RuleText::Who::OTHERS);
	EXPECT_EQ(p.rules[0].who.sex, 1);
	EXPECT_EQ(p.rules[0].who.stageFrom, 4);
	EXPECT_EQ(p.rules[0].who.stageTo, 4);
	EXPECT_EQ(p.rules[1].who.relation, RuleText::Who::KIN);
	EXPECT_EQ(p.rules[1].who.stageTo, 1);
	EXPECT_EQ(p.rules[2].who.relation, RuleText::Who::STRANGERS);
	EXPECT_EQ(p.rules[3].who.relation, RuleText::Who::MONIKER);
	EXPECT_EQ(p.rules[3].who.moniker, "K3BX");
	EXPECT_EQ(p.rules[4].who.moniker, "K3BX");
	EXPECT_EQ(p.rules[4].who.sex, 0);
	EXPECT_EQ(p.rules[4].who.stageFrom, 4);
	EXPECT_EQ(p.rules[4].who.stageTo, 5);
	EXPECT_EQ(p.rules[5].who.creatureGenus, 2);
	EXPECT_EQ(p.rules[5].who.breed, 1);
}

TEST(RuleText, NewWords) {
	RuleText::Options o;
	o.ownerWords = true;
	RuleText::Parsed p = RuleText::parse("scent calm\n"
										 "others smell calm chem 10 -2\n"
										 "self feel 7 2 when winter and night\n"
										 "self mask norn-kind\n"
										 "self seasonal 2.5\n"
										 "self smell own-trail avoid 1.2 when awake\n"
										 "self smell calm follow for cold 1.5 even-own when winter\n"
										 "self emit calm 1 when others>0 and content>0.7 and hurt\n"
										 "scent norn-kind\n",
		o);
	EXPECT_EQ(errorsOf(p), "");
	ASSERT_EQ(p.rules.size(), 7u);
	EXPECT_EQ(p.rules[0].kind, RuleText::Rule::Chem);
	EXPECT_FLOAT_EQ(p.rules[0].strength, -2.0f);
	EXPECT_EQ(p.rules[1].kind, RuleText::Rule::Feel);
	EXPECT_EQ(p.rules[1].chem, 7);
	ASSERT_EQ(p.rules[1].when.size(), 2u);
	EXPECT_EQ(p.rules[1].when[0].kind, RuleText::Condition::Season);
	EXPECT_EQ(p.rules[1].when[0].level, 3);
	EXPECT_EQ(p.rules[1].when[1].kind, RuleText::Condition::Night);
	EXPECT_EQ(p.rules[2].kind, RuleText::Rule::Mask);
	EXPECT_EQ(p.rules[2].scent, "norn-kind");
	EXPECT_EQ(p.rules[3].kind, RuleText::Rule::Seasonal);
	EXPECT_FLOAT_EQ(p.rules[3].strength, 2.5f);
	EXPECT_EQ(p.rules[4].kind, RuleText::Rule::Avoid);
	EXPECT_TRUE(p.rules[4].ownTrail);
	EXPECT_FLOAT_EQ(p.rules[4].strength, 1.2f);
	EXPECT_EQ(p.rules[5].kind, RuleText::Rule::Follow);
	EXPECT_TRUE(p.rules[5].evenOwn);
	EXPECT_EQ(p.rules[5].drive, RuleText::driveIndex("cold"));
	ASSERT_EQ(p.rules[6].when.size(), 3u);
	EXPECT_EQ(p.rules[6].when[0].kind, RuleText::Condition::OthersAbove);
	EXPECT_EQ(p.rules[6].when[0].level, 0);
	EXPECT_EQ(p.rules[6].when[1].kind, RuleText::Condition::ContentAbove);
	EXPECT_FLOAT_EQ(p.rules[6].when[1].strength, 0.7f);
	EXPECT_EQ(p.rules[6].when[2].kind, RuleText::Condition::Hurt);
}

TEST(RuleText, MistakesAreCaught) {
	RuleText::Options o;
	o.ownerWords = true;
	RuleText::Parsed p = RuleText::parse("scent x\n"
										 "self smell own-trail chem 10 1\n" // own-trail: follow or avoid only
										 "self emit nowhere 1\n" // not a scent
										 "self feel 7\n" // no amount
										 "self smell x avoid 1 when blue\n" // no such condition
										 "self seasonal\n" // no strength
										 "scent own-trail\n", // not one to name
		o);
	EXPECT_EQ(p.errors.size(), 6u) << errorsOf(p);
	EXPECT_TRUE(p.rules.empty());
}

TEST(RuleText, ExtraWhoForTheBuilder) {
	// the Breed Builder's breed selector, as a word of its own
	RuleText::Options o;
	o.extraWho = [](const std::string& w, RuleText::Who& who) {
		if (w.rfind("norn.slot:", 0) != 0)
			return false;
		who.creatureGenus = 1;
		who.extra = w.substr(10);
		return true;
	};
	RuleText::Parsed p = RuleText::parse("scent x\nnorn.slot:k emit x 1\n", o);
	EXPECT_EQ(errorsOf(p), "");
	ASSERT_EQ(p.rules.size(), 1u);
	EXPECT_EQ(p.rules[0].who.extra, "k");
}

TEST(RuleText, Bind) {
	EXPECT_EQ(RuleText::bind("scent dread-{self}\nself smell {kin}-kind follow 1\n", "K3BX", "ettin"), "scent dread-K3BX\nself smell ettin-kind follow 1\n");
	EXPECT_STREQ(RuleText::kinWord(2), "grendel");
}

TEST(Recipes, BuiltInRecipes) {
	std::vector<std::string> errors;
	auto all = Recipes::parse(builtin("recipes.txt"), &errors);
	EXPECT_TRUE(errors.empty()) << errors[0];
	ASSERT_EQ(all.size(), 12u);
	std::set<std::string> ready, later;
	for (auto& r : all) {
		(r.later ? later : ready).insert(r.key);
		EXPECT_FALSE(r.name.empty()) << r.key;
		EXPECT_FALSE(r.summary.empty()) << r.key;
		EXPECT_FALSE(r.about.empty()) << r.key;
		EXPECT_FALSE(r.group.empty()) << r.key;
		EXPECT_EQ(r.about.back(), '.') << r.key;
	}
	EXPECT_EQ(ready, (std::set<std::string>{"predator", "calming", "contagion", "mimicry", "seasonal", "wanderer"}));
	EXPECT_EQ(later.size(), 6u);
}

// every choice of every option of every ready recipe makes rules that read
// clean, for a creature of each kind
TEST(Recipes, EveryChoiceReadsClean) {
	auto all = Recipes::parse(builtin("recipes.txt"));
	for (auto& r : all) {
		if (r.later)
			continue;
		for (auto& o : r.options)
			for (auto& c : o.choices)
				for (const char* kin : {"norn", "grendel", "ettin"}) {
					Recipes::Chosen chosen{{o.key, c.key}};
					std::string text = RuleText::bind(Recipes::expand(r, chosen), "TEST", kin);
					RuleText::Parsed p = RuleText::parse(text, ownerOptions());
					EXPECT_EQ(errorsOf(p), "") << r.key << " " << o.key << "=" << c.key << " (" << kin << ")\n" << text;
					EXPECT_FALSE(p.rules.empty()) << r.key;
					// a recipe's scents are its own
					for (auto& s : p.scents)
						EXPECT_NE(s.name.find("TEST"), std::string::npos) << r.key << ": " << s.name;
				}
	}
}

TEST(Recipes, OptionsAndExpansion) {
	auto all = Recipes::parse("recipe a\n"
							  "name A thing\n"
							  "summary Does it.\n"
							  "about It does it.\n"
							  "option who Who\n"
							  "choice all others everyone\n"
							  "choice kin kin its kind\n"
							  "option loud How loud\n"
							  "choice soft 0.5 softly\n"
							  "choice hard 2 hard\n"
							  "rules\n"
							  "scent s-{self}\n"
							  "self emit s-{self} {loud}\n"
							  "[who=kin] {who} smell s-{self} avoid 1\n"
							  "[who=all,none] {who} smell s-{self} follow 1\n"
							  "end\n");
	ASSERT_EQ(all.size(), 1u);
	const Recipes::Recipe& r = all[0];
	EXPECT_EQ(Recipes::complete(r, {}), (Recipes::Chosen{{"who", "all"}, {"loud", "soft"}}));
	EXPECT_EQ(Recipes::complete(r, {{"who", "nonsense"}}).at("who"), "all");
	EXPECT_EQ(Recipes::expand(r, {}), "scent s-{self}\nself emit s-{self} 0.5\nothers smell s-{self} follow 1\n");
	EXPECT_EQ(Recipes::expand(r, {{"who", "kin"}, {"loud", "hard"}}), "scent s-{self}\nself emit s-{self} 2\nkin smell s-{self} avoid 1\n");
	EXPECT_EQ(Recipes::describe(r, {{"who", "kin"}}), "its kind, softly");
	Recipes::Chosen c{{"who", "kin"}, {"loud", "hard"}};
	EXPECT_EQ(Recipes::readChosen(Recipes::writeChosen(c)), c);
	EXPECT_EQ(Recipes::writeChosen({}), "-");
	EXPECT_TRUE(Recipes::readChosen("-").empty());
}

TEST(Recipes, Mistakes) {
	std::vector<std::string> errors;
	Recipes::parse("name before\nrecipe x\nchoice a b c\nrules\nself emit nothing 1\n", &errors);
	EXPECT_EQ(errors.size(), 3u); // a word before any recipe, a choice before an option, rules not ended
}

// a creature's rule set makes its own scents, and frees them when taken away
TEST(Pheromones, RuleSetsMakeAndFreeScents) {
	Pheromones::loadText(""); // (no file: no scents)
	const int before = Pheromones::channelCount();
	auto predator = Recipes::parse(builtin("recipes.txt"))[0];
	ASSERT_EQ(predator.key, "predator");
	std::string errors;
	EXPECT_TRUE(Pheromones::addRuleSet("AAAA", "recipe:predator", Recipes::expand(predator, {}), &errors)) << errors;
	EXPECT_EQ(Pheromones::channelCount(), before + 1);
	EXPECT_EQ(Pheromones::channelName(before), "dread-AAAA");
	EXPECT_TRUE(Pheromones::addRuleSet("BBBB", "recipe:predator", Recipes::expand(predator, {}), &errors)) << errors;
	EXPECT_EQ(Pheromones::channelName(before + 1), "dread-BBBB");
	EXPECT_EQ(Pheromones::ruleSetsOf("AAAA"), std::vector<std::string>{"recipe:predator"});
	// added again: replaced, not doubled
	EXPECT_TRUE(Pheromones::addRuleSet("AAAA", "recipe:predator", Recipes::expand(predator, {{"strength", "faint"}}), &errors));
	EXPECT_EQ(Pheromones::ruleSetsOf("AAAA").size(), 1u);
	EXPECT_TRUE(Pheromones::removeRuleSet("AAAA", "recipe:predator"));
	EXPECT_FALSE(Pheromones::removeRuleSet("AAAA", "recipe:predator"));
	EXPECT_TRUE(Pheromones::ruleSetsOf("AAAA").empty());
	// its slot is free, and the next new scent takes it
	const int count = Pheromones::channelCount();
	EXPECT_TRUE(Pheromones::addRuleSet("CCCC", "recipe:predator", Recipes::expand(predator, {}), &errors));
	EXPECT_EQ(Pheromones::channelCount(), count);
	bool found = false;
	for (int i = 0; i < count; i++)
		found |= Pheromones::channelName(i) == "dread-CCCC";
	EXPECT_TRUE(found);
	// a wrong line is reported, the rest still run
	EXPECT_FALSE(Pheromones::addRuleSet("DDDD", "test", "scent q\nself emit q 1\nself emit nowhere 1\n", &errors));
	EXPECT_NE(errors.find("nowhere"), std::string::npos);
	EXPECT_EQ(Pheromones::ruleSetsOf("DDDD").size(), 1u);
	Pheromones::loadText(""); // (cleared again)
	EXPECT_TRUE(Pheromones::ruleSetsOf("BBBB").empty());
}
