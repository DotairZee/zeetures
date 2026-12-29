/*
 *  Pheromones.cpp
 *  openc2e
 *
 *  Scents in the room system and what they do. See Pheromones.h and the
 *  format notes in pheromones.txt.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#include "Pheromones.h"
#include "BreedTraits.h"
#include "RuleText.h"
#include "common/devenv.h"
#include "Disease.h"

#include "Additions.h"

#include "Agent.h"
#include "Engine.h"
#include "Map.h"
#include "PathResolver.h"
#include "Room.h"
#include "World.h"
#include "common/Random.h"
#include "creatures/Collective.h"
#include "creatures/HiveQueen.h"
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "creatures/CreatureMind.h"
#include "historyManager.h"
#include "PointerAgent.h"
#include "creatures/Relationships.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include "creatures/Kinds.h"
#include "creatures/Nature.h"
#include "creatures/Experiments.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace Pheromones {

namespace {

const unsigned int STEP_TICKS = 5; // the scent field moves every 5 world ticks
const float DEPOSIT = 0.1f; // an emitter of strength 1 adds this much a step
const unsigned int HURT_TICKS = 50; // "hurt": harmed in the last five seconds
// a healer's touch ("tend ... heal", phase 5): the pain and stress it eases,
// the chance it cures an illness, and how soon the same one is soothed again
const int HEAL_PAIN = 40, HEAL_STRESS = 20;
const float HEAL_CURE = 0.25f;
const unsigned int HEAL_AGAIN = 100;
const float HEAL_REACH = 120; // (px between their middles: a touch, not a word)
// imprinting (phase 5): within NEAR px of whom it imprinted on, its
// loneliness eases; beyond APART px, or out of the world, it grows (the
// hand, half as much: the player is often elsewhere); amounts a step
const float IMPRINT_NEAR = 250, IMPRINT_APART = 400;
const float IMPRINT_EASE = 0.6f, IMPRINT_MISS = 0.25f;

struct Channel {
	std::string name; // ("" a free slot: a rule set's scent no longer used)
	float spread = 0.12f; // share of the difference exchanged through a fully open door a step
	float fade = 0.02f; // share lost a step
	// habituation (pheromones.txt "scent NAME habituate T"; owner's idea,
	// 2026-11-15): a creature in the scent gets used to it over about T
	// ticks and its responses weaken by as much; out of it, it unlearns at
	// the same pace. 0: none
	float habituate = 0;
};

using Condition = RuleText::Condition;
using Who = RuleText::Who;

// a rule as read (RuleText.h), its scent's channel, and the rule set it
// belongs to (-1: the file's)
struct Rule : RuleText::Rule {
	int channel = -1;
	int set = -1;
};

// an agent marked by a creature it harmed or helped: it gives off the scent,
// fading to nothing over the mark's time
struct MarkOn {
	AgentRef agent;
	int channel = 0;
	float strength = 0;
	unsigned int from = 0, until = 0; // world ticks
};

// signature scents: one per living creature, by moniker. Not clamped to 1
// (as the named scents are) so that the gradient toward the creature holds
// near it; spread and fade give a reach of about sqrt(spread/fade) rooms per
// e-fold (pheromones.txt: "signature spread S fade F strength X", or
// "signature off")
struct Signature {
	bool on = true;
	float spread = 0.2f, fade = 0.01f, strength = 1.0f;
} signature;

// rules that belong to one creature (the Cryolab's recipes; Pheromones.h)
struct RuleSet {
	std::string owner, origin, text;
	AgentRef ownerAgent;
	int ownerGenus = 0;
	std::vector<Rule> rules;
	std::vector<int> made; // channels its scent lines made
};

std::vector<Channel> channels;
std::vector<Rule> fileRules; // pheromones.txt's
std::vector<RuleSet> ruleSets;
std::vector<Rule> rules; // the file's and every rule set's, as run
bool anySeasonal = false, anyMask = false, anyImprint = false, anyHeal = false, anyHiveRule = false, anyGermRule = false, anyShieldRule = false;
std::vector<PlaceEmission> placeEmissions;
std::vector<PlaceEmission> weatherEmissions;
std::vector<PlaceEmission> waterEmissions;
std::vector<MarkOn> marks;
bool loaded = false;
// which channels each agent (by UNID) gave off in the last step
std::map<int, std::set<int>> emittedLast;
// when each creature (by UNID) was last harmed ("hurt"), and by whom
std::map<int, unsigned int> hurtAt;
std::map<int, AgentRef> hurtSource;
// when each creature (by UNID) was last soothed by a healer's touch
std::map<int, unsigned int> healedAt;

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_SCENTS") != nullptr;
	return w;
}

int channelIndex(const std::string& name) {
	if (name.empty())
		return -1;
	for (size_t i = 0; i < channels.size(); i++)
		if (channels[i].name == name)
			return (int)i;
	return -1;
}

void complain(const std::string& source, const RuleText::Error& e) {
	fmt::print("Warning: {} line {}: {} ({})\n", source, e.line, e.why, e.text);
}

oldCreature* creatureOf(Agent* a) {
	CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

std::string monikerOf(oldCreature* c) {
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

// the owner of a rule's set, or null (the file's rules, or its owner gone)
Agent* ownerOf(const Rule& r) {
	return r.set >= 0 && (size_t)r.set < ruleSets.size() ? ruleSets[(size_t)r.set].ownerAgent.get() : nullptr;
}

bool matches(const Rule& r, Agent* a, oldCreature* c) {
	const Who& w = r.who;
	if (r.personality && Kinds::off())
		return false;
	if (w.object)
		return !c && (w.family == 0 || a->family == w.family) && (w.genus == 0 || a->genus == w.genus) &&
			   (w.species == 0 || a->species == w.species);
	if (!c)
		return false;
	switch (w.relation) {
		case Who::ANYONE: break;
		case Who::SELF:
			if (!a || a != ownerOf(r))
				return false;
			break;
		case Who::OTHERS:
			if (a == ownerOf(r))
				return false;
			break;
		case Who::KIN:
		case Who::STRANGERS: {
			if (a == ownerOf(r) || r.set < 0)
				return false;
			const bool same = a->genus == ruleSets[(size_t)r.set].ownerGenus;
			if (same != (w.relation == Who::KIN))
				return false;
			break;
		}
		case Who::MONIKER:
			if (monikerOf(c) != w.moniker)
				return false;
			break;
	}
	// a breed's rules (BreedTraits.h): "0-aa" of the breed, "!0-aa" any other
	if (!w.extra.empty() && (w.extra[0] == '!' ? BreedTraits::keyOf(c) == w.extra.substr(1) : BreedTraits::keyOf(c) != w.extra))
		return false;
	if (w.way >= 0 && Nature::way(c, w.way) <= 0)
		return false;
	if (w.creatureGenus && a->genus != w.creatureGenus)
		return false;
	if ((w.breed == 1 && !Kinds::isBoney(c)) || (w.breed == 2 && !Kinds::isBulbous(c)) || (w.breed == 3 && !Kinds::isC1(c)))
		return false;
	if (w.sex >= 0 && (c->isFemale() ? 1 : 0) != w.sex)
		return false;
	int stage = (int)c->getStage();
	return stage >= w.stageFrom && stage <= w.stageTo;
}

// how strong a rule's way is in a creature it is for (Nature.h; 1 for a rule of no way)
float wayIn(const Rule& r, oldCreature* c) {
	return r.who.way < 0 ? 1.0f : Nature::way(c, r.who.way);
}

// living creatures within 200 px of this one, besides itself
int othersNear(Agent* a) {
	int n = 0;
	const float ax = a->x + a->getWidth() / 2.0f, ay = a->y + a->getHeight() / 2.0f;
	for (auto& b : world.agents) {
		if (!b || b.get() == a || b->family != 4 || b->isDying() || Experiments::frozen(b.get()))
			continue;
		oldCreature* bc = creatureOf(b.get());
		if (!bc || !bc->isAlive())
			continue;
		if (std::hypot(b->x + b->getWidth() / 2.0f - ax, b->y + b->getHeight() / 2.0f - ay) <= 200.0f)
			n++;
	}
	return n;
}

// (here: the rule's own scent where the creature is, for the dose
// conditions; -1 where that does not apply, and the dose conditions fail)
bool holds(const std::vector<Condition>& when, Agent* a, oldCreature* c, float here = -1) {
	for (auto& k : when) {
		switch (k.kind) {
			case Condition::HereAbove:
				if (here < 0 || here <= k.strength)
					return false;
				break;
			case Condition::HereBelow:
				if (here < 0 || here >= k.strength)
					return false;
				break;
			case Condition::ChemAbove:
				if (!c || c->getChemical((unsigned char)k.chem) <= k.level)
					return false;
				break;
			case Condition::ChemBelow:
				if (!c || c->getChemical((unsigned char)k.chem) >= k.level)
					return false;
				break;
			case Condition::Carrying:
				if (!a->carrying)
					return false;
				break;
			case Condition::Dead:
				if (!c || c->isAlive())
					return false;
				break;
			case Condition::Asleep:
				if (!c || !c->isAsleep())
					return false;
				break;
			case Condition::Ill:
				if (!c || !world.history || !Disease::isIll(world.history->findMoniker(c->getGenome())))
					return false;
				break;
			case Condition::Awake:
				if (!c || c->isAsleep())
					return false;
				break;
			case Condition::Day:
				if (world.timeofday >= 4)
					return false;
				break;
			case Condition::Night:
				if (world.timeofday < 4)
					return false;
				break;
			case Condition::Wary:
				if (!c || !Kinds::wary(c))
					return false;
				break;
			case Condition::Amphibious:
				if (!c || !c->breathesWater())
					return false;
				break;
			case Condition::Empty:
				if (a->carrying)
					return false;
				break;
			case Condition::Season:
				if ((int)world.season != k.level)
					return false;
				break;
			case Condition::OthersAbove:
			case Condition::OthersBelow: {
				int n = othersNear(a);
				if (k.kind == Condition::OthersAbove ? n <= k.level : n >= k.level)
					return false;
				break;
			}
			case Condition::ContentAbove:
			case Condition::ContentBelow: {
				CreatureMind* m = c ? c->getMind() : nullptr;
				float v = m ? m->contentment() : -1.0f;
				if (v < 0 || (k.kind == Condition::ContentAbove ? v <= k.strength : v >= k.strength))
					return false;
				break;
			}
			case Condition::Hurt: {
				auto it = hurtAt.find(a->getUNID());
				if (it == hurtAt.end() || world.tickcount - it->second > HURT_TICKS)
					return false;
				break;
			}
		}
	}
	return true;
}

// habituation by creature (UNID), a level per scent (see Channel::habituate)
std::map<int, std::vector<float>> habit;

// how strongly a scent at `level` is felt by a creature used to `h` of it
float felt(float level, float h) {
	return std::max(0.0f, level - h);
}

std::shared_ptr<Room> roomOf(Agent* a) {
	if (!world.map)
		return nullptr;
	return world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
}

// a parsed rule with its scent's channel (-1: none, or own-trail)
Rule compile(const RuleText::Rule& p, int set) {
	Rule r;
	static_cast<RuleText::Rule&>(r) = p;
	r.channel = p.scent.empty() || p.ownTrail ? -1 : channelIndex(p.scent);
	r.set = set;
	return r;
}

// the rules as run: the file's, then each rule set's (in order)
void rebuild() {
	rules = fileRules;
	for (size_t i = 0; i < ruleSets.size(); i++)
		for (Rule r : ruleSets[i].rules) {
			r.set = (int)i;
			rules.push_back(r);
		}
	anySeasonal = anyMask = anyImprint = anyHeal = anyHiveRule = anyGermRule = anyShieldRule = false;
	for (auto& r : rules) {
		anyHiveRule |= r.kind == Rule::Hive;
		anyGermRule |= r.kind == Rule::Germ;
		anyShieldRule |= r.kind == Rule::Shield;
		anySeasonal |= r.kind == Rule::Seasonal;
		anyMask |= r.kind == Rule::Mask;
		anyImprint |= r.kind == Rule::Imprint;
		anyHeal |= r.heal;
	}
}

// a scent a rule set names: the one of that name, or a new channel (a free
// slot first)
int channelFor(const RuleText::Scent& sc, bool& made) {
	made = false;
	int i = channelIndex(sc.name);
	if (i >= 0)
		return i;
	Channel ch;
	ch.name = sc.name;
	ch.spread = sc.spread;
	ch.fade = sc.fade;
	ch.habituate = sc.habituate;
	made = true;
	for (size_t k = 0; k < channels.size(); k++)
		if (channels[k].name.empty()) {
			channels[k] = ch;
			return (int)k;
		}
	channels.push_back(ch);
	return (int)channels.size() - 1;
}

// a channel no rule uses any more: emptied everywhere and its slot freed
void freeChannel(int ch) {
	if (ch < 0 || (size_t)ch >= channels.size())
		return;
	channels[(size_t)ch] = Channel();
	if (world.map)
		for (auto& room : world.map->getRooms()) {
			if ((size_t)ch < room->scent.size())
				room->scent[(size_t)ch] = 0;
			if ((size_t)ch < room->scentnext.size())
				room->scentnext[(size_t)ch] = 0;
		}
	marks.erase(std::remove_if(marks.begin(), marks.end(), [&](const MarkOn& m) { return m.channel == ch; }), marks.end());
	for (auto& [unid, h] : habit)
		if ((size_t)ch < h.size())
			h[(size_t)ch] = 0;
}

// the owner of each rule set found again (gone after a load, or remade)
void findOwners() {
	for (auto& rs : ruleSets) {
		if (rs.owner.empty() || (rs.ownerAgent && !rs.ownerAgent->isDying()))
			continue;
		rs.ownerAgent = AgentRef();
		if (world.history && world.history->hasMoniker(rs.owner))
			if (auto a = world.history->getMoniker(rs.owner).owner.lock(); a && !a->isDying()) {
				rs.ownerAgent = AgentRef(a);
				rs.ownerGenus = a->genus;
			}
	}
}

} // namespace

void load() {
	// (OPENC2E_PHEROMONES=FILE reads another file: for comparing rule sets in test copies)
	const char* other = devenv("OPENC2E_PHEROMONES");
	// the player's own pheromones.txt, else Zeetures's built-in one (Additions.h)
	std::string text;
	if (other) {
		std::ifstream fin(other);
		std::ostringstream ss;
		if (fin)
			ss << fin.rdbuf();
		text = ss.str();
	} else
		text = Additions::text("pheromones.txt");
	loadText(text);
}

void loadText(const std::string& text) {
	loaded = true;
	channels.clear();
	signature = Signature();
	fileRules.clear();
	ruleSets.clear();
	rules.clear();
	anySeasonal = anyMask = anyImprint = anyHeal = anyHiveRule = anyGermRule = anyShieldRule = false;
	marks.clear();
	habit.clear();
	emittedLast.clear();
	hurtAt.clear();
	hurtSource.clear();
	healedAt.clear();
	if (text.empty())
		return;
	RuleText::Parsed p = RuleText::parse(text);
	for (auto& e : p.errors)
		complain("pheromones.txt", e);
	if (p.signature.seen) {
		signature.on = p.signature.on;
		signature.spread = p.signature.spread;
		signature.fade = p.signature.fade;
		signature.strength = p.signature.strength;
	}
	for (auto& sc : p.scents) {
		Channel ch;
		ch.name = sc.name;
		ch.spread = sc.spread;
		ch.fade = sc.fade;
		ch.habituate = sc.habituate;
		channels.push_back(ch);
	}
	for (auto& r : p.rules)
		fileRules.push_back(compile(r, -1));
	rebuild();
	fmt::print("* Pheromones: {} scents, {} rules\n", channels.size(), rules.size());
}

namespace {
bool removeSet(const std::string& owner, const std::string& origin, bool endImprint);
}

bool addRuleSet(const std::string& owner, const std::string& origin, const std::string& text, std::string* errors) {
	if (!loaded)
		load();
	// (the same rules again keep what they began: an imprint stays)
	bool same = std::any_of(ruleSets.begin(), ruleSets.end(), [&](const RuleSet& r) { return r.owner == owner && r.origin == origin && r.text == text; });
	removeSet(owner, origin, !same);
	RuleSet rs;
	rs.owner = owner;
	rs.origin = origin;
	rs.text = text;
	if (!owner.empty() && world.history && world.history->hasMoniker(owner))
		if (auto a = world.history->getMoniker(owner).owner.lock()) {
			rs.ownerAgent = AgentRef(a);
			rs.ownerGenus = a->genus;
		}
	RuleText::Options o;
	o.ownerWords = !owner.empty();
	o.scentKnown = [](const std::string& name) { return channelIndex(name) >= 0; };
	if (owner.empty() && origin.rfind("breed ", 0) == 0)
		o.extraWho = RuleText::breedWords(origin.substr(6));
	RuleText::Parsed p = RuleText::parse(RuleText::bind(text, owner, RuleText::kinWord(rs.ownerGenus)), o);
	std::string said;
	for (auto& e : p.errors) {
		said += fmt::format("line {}: {} ({})\n", e.line, e.why, e.text);
		complain(origin + " for " + (owner.empty() ? std::string("every creature") : owner), e);
	}
	if (errors)
		*errors = said;
	for (auto& sc : p.scents) {
		bool made = false;
		int ch = channelFor(sc, made);
		if (made)
			rs.made.push_back(ch);
	}
	for (auto& r : p.rules)
		rs.rules.push_back(compile(r, (int)ruleSets.size()));
	ruleSets.push_back(rs);
	rebuild();
	if (watching())
		fmt::print("* SCENT RULES {} for {}: {} rules, {} new scents{}\n", origin, owner.empty() ? "every creature" : owner, rs.rules.size(), rs.made.size(),
			p.errors.empty() ? "" : fmt::format(", {} lines wrong", p.errors.size()));
	return p.errors.empty();
}

bool removeRuleSet(const std::string& owner, const std::string& origin) {
	return removeSet(owner, origin, true);
}

namespace {
bool removeSet(const std::string& owner, const std::string& origin, bool endImprint) {
	auto it = std::find_if(ruleSets.begin(), ruleSets.end(), [&](const RuleSet& r) { return r.owner == owner && r.origin == origin; });
	if (it == ruleSets.end())
		return false;
	// an imprint the set made ends with it (given again, it imprints afresh)
	if (endImprint && !owner.empty() && std::any_of(it->rules.begin(), it->rules.end(), [](const Rule& r) { return r.kind == Rule::Imprint; }))
		Experiments::clearImprint(owner);
	std::vector<int> made = it->made;
	ruleSets.erase(it);
	rebuild();
	// its scents, unless another rule set uses them too
	for (int ch : made) {
		RuleSet* user = nullptr;
		for (auto& rs : ruleSets)
			for (auto& r : rs.rules)
				if (r.channel == ch)
					user = &rs;
		if (user)
			user->made.push_back(ch);
		else
			freeChannel(ch);
	}
	if (watching())
		fmt::print("* SCENT RULES {} for {} taken away\n", origin, owner.empty() ? "every creature" : owner);
	return true;
}
} // namespace

std::vector<std::string> ruleSetsOf(const std::string& owner) {
	std::vector<std::string> out;
	for (auto& rs : ruleSets)
		if (rs.owner == owner)
			out.push_back(rs.origin);
	return out;
}

float seasonalZ(Agent* a, float own) {
	if (!anySeasonal || !a)
		return own;
	oldCreature* c = creatureOf(a);
	for (auto& r : rules)
		if (r.kind == Rule::Seasonal && matches(r, a, c) && holds(r.when, a, c))
			own = r.strength;
	return own;
}

int channelCount() {
	if (!loaded)
		load();
	return (int)channels.size();
}

std::string channelName(int channel) {
	return channel >= 0 && channel < (int)channels.size() ? channels[channel].name : "";
}

void felt(Agent* creature, oldCreature* c, Agent* source, const std::array<int, 4>& chems, const std::array<int, 4>& amounts) {
	if (!loaded)
		load();
	if (!creature || !c || !source || source == creature)
		return;
	// "hurt": pain or injury rising, or punishment, from another
	bool harmed = false;
	for (size_t k = 0; k < 4; k++)
		if (amounts[k] > 0 && (chems[k] == 18 || chems[k] == 31 || chems[k] == 53))
			harmed = true;
	if (harmed) {
		hurtAt[creature->getUNID()] = world.tickcount;
		hurtSource[creature->getUNID()] = AgentRef(source);
	}
	// a healer's touch ("tend ... heal"): a comforting touch (a reward or a
	// need eased, no harm, within reach: its tickle), from a creature whose
	// tending rule heals, eases pain and stress, and may cure an illness (not
	// more often than every HEAL_AGAIN ticks)
	bool comforted = false; // (reward, or a need eased: a tickle's)
	for (size_t k = 0; k < 4; k++)
		if (amounts[k] > 0 && chems[k] >= 35 && chems[k] <= 52)
			comforted = true;
	const float apart = std::hypot(source->x + source->getWidth() / 2.0f - creature->x - creature->getWidth() / 2.0f, source->y + source->getHeight() / 2.0f - creature->y - creature->getHeight() / 2.0f);
	if (anyHeal && !harmed && comforted && apart <= HEAL_REACH)
		if (oldCreature* hc = creatureOf(source); hc && hc->isAlive()) {
			bool heals = false;
			for (auto& r : rules)
				if (r.heal && matches(r, source, hc) && holds(r.when, source, hc)) {
					heals = true;
					break;
				}
			auto last = healedAt.find(creature->getUNID());
			if (heals && (last == healedAt.end() || world.tickcount - last->second >= HEAL_AGAIN)) {
				healedAt[creature->getUNID()] = world.tickcount;
				const int pain = c->getChemical(1);
				c->subChemical(1, (unsigned char)HEAL_PAIN);
				c->subChemical(17, (unsigned char)HEAL_STRESS);
				const std::string mon = monikerOf(c);
				bool cured = false;
				if (!mon.empty() && Disease::isIll(mon) && rand_float(0, 1) < HEAL_CURE) {
					Disease::cure(mon);
					cured = true;
				}
				static const bool watchTend = devenv("OPENC2E_WATCH_TEND") != nullptr;
				if (watchTend || watching())
					fmt::print("* HEALED t{} {} by {}: pain {} to {}{} (felt {}:{} {}:{} {}:{} {}:{}, {:.0f} px)\n", world.tickcount, mon, monikerOf(hc), pain, (int)c->getChemical(1), cured ? ", illness cured" : "",
						chems[0], amounts[0], chems[1], amounts[1], chems[2], amounts[2], chems[3], amounts[3], apart);
			}
		}
	for (auto& r : rules) {
		if (r.kind != Rule::Mark || !matches(r, creature, c) || !holds(r.when, creature, c))
			continue;
		bool set = false;
		for (size_t k = 0; k < 4 && !set; k++)
			set = amounts[k] > 0 && std::find(r.felt.begin(), r.felt.end(), chems[k]) != r.felt.end();
		if (!set)
			continue;
		// a fresh mark of the same scent on the same agent replaces the old
		marks.erase(std::remove_if(marks.begin(), marks.end(),
						[&](const MarkOn& m) { return m.agent == AgentRef(source) && m.channel == r.channel; }),
			marks.end());
		MarkOn m;
		m.agent = AgentRef(source);
		m.channel = r.channel;
		m.strength = r.strength;
		m.from = world.tickcount;
		m.until = world.tickcount + r.ticks;
		marks.push_back(m);
		if (watching())
			fmt::print("* SCENT MARK {} on {} {} {} by creature {}\n", channels[r.channel].name, (int)source->family,
				(int)source->genus, source->species, creature->getUNID());
	}
}


// The signature scents' step: fade, spread through open doorways, laid by
// each living creature where it is; traces below a millionth are dropped.
// Each creature has a slot, an index into every room's values, given up when
// its scent is gone everywhere: the same sums as when each room kept a table
// by name, which was 7% of all play time (2026-11-21).
std::map<std::string, int> sigSlots;
std::vector<std::string> slotNames; // slot -> creature ("" free)

int slotFor(const std::string& who) {
	auto it = sigSlots.find(who);
	if (it != sigSlots.end())
		return it->second;
	size_t slot = 0;
	while (slot < slotNames.size() && !slotNames[slot].empty())
		slot++;
	if (slot == slotNames.size())
		slotNames.push_back(who);
	else
		slotNames[slot] = who;
	sigSlots[who] = (int)slot;
	return (int)slot;
}

void tickSignatures() {
	const auto& rooms = world.map->getRooms();
	if (!signature.on) {
		for (auto& r : rooms)
			r->sig.clear();
		return;
	}
	// who lays a scent this step, and where (first, so every slot exists)
	std::vector<std::pair<std::shared_ptr<Room>, int>> laid;
	for (auto& a : world.agents) {
		if (!a || a->family != 4 || a->isDying() || Experiments::frozen(a.get())) // (sealed in the cryo cabinet: no trail)
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive())
			continue;
		std::shared_ptr<Room> room = roomOf(a.get());
		if (!room)
			continue;
		std::string who = world.history->findMoniker(c->getGenome());
		if (!who.empty())
			laid.push_back({room, slotFor(who)});
	}
	const size_t n = slotNames.size();
	const float keep = 1.0f - signature.fade;
	for (auto& r : rooms) {
		r->sig.resize(n, 0.0f);
		r->signext.resize(n);
		for (size_t k = 0; k < n; k++)
			r->signext[k] = r->sig[k] * keep;
	}
	for (auto& r : rooms)
		for (auto& [nb, door] : r->getDoors()) {
			if (door.perm <= 0 || !nb || nb->sig.size() != n)
				continue;
			const float share = signature.spread * Room::spreadLimit(*r, 0.85f, *nb, 0.85f, signature.spread) * (std::min(door.perm, 255) / 255.0f);
			float* out = r->signext.data();
			const float *here = r->sig.data(), *there = nb->sig.data();
			for (size_t k = 0; k < n; k++)
				out[k] += share * (there[k] - here[k]);
		}
	for (auto& [room, slot] : laid)
		if ((size_t)slot < room->signext.size())
			room->signext[(size_t)slot] += signature.strength * DEPOSIT;
	std::vector<char> used(n, 0);
	for (auto& r : rooms)
		for (size_t k = 0; k < n; k++) {
			float v = r->signext[k];
			v = v > 1e-6f ? std::min(v, 1000.0f) : 0.0f;
			r->sig[k] = v;
			used[k] |= (char)(v > 0.0f);
		}
	for (size_t k = 0; k < n; k++)
		if (!used[k] && !slotNames[k].empty()) {
			sigSlots.erase(slotNames[k]);
			slotNames[k].clear();
		}
}

void tick() {
	static unsigned int counter = 0;
	if (!loaded)
		load();
	if (!world.map || ++counter % STEP_TICKS != 0)
		return;
	tickSignatures();
	findOwners();
	if (channels.empty() && rules.empty())
		return;
	const size_t n = channels.size();
	const auto& rooms = world.map->getRooms();
	// fade
	for (auto& r : rooms) {
		r->scent.resize(n, 0.0f);
		r->scentnext.resize(n, 0.0f);
		for (size_t c = 0; c < n; c++)
			r->scentnext[c] = r->scent[c] * (1.0f - channels[c].fade);
	}
	// spread through doorways, as far as each is open
	for (auto& r : rooms)
		for (auto& [nb, door] : r->getDoors()) {
			if (door.perm <= 0 || nb->scent.size() < n)
				continue;
			float open = std::min(door.perm, 255) / 255.0f;
			const float total = r->openDoorTotal(), totalThere = nb->openDoorTotal(); // (Room::spreadLimit, per channel)
			for (size_t c = 0; c < n; c++) {
				const float rate = channels[c].spread, most = rate * std::max(total, totalThere);
				r->scentnext[c] += rate * (most > 0.85f ? 0.85f / most : 1.0f) * open * (nb->scent[c] - r->scent[c]);
			}
		}
	// laid by creatures and objects
	std::map<int, std::set<int>> emitted;
	auto lay = [&](Agent* a, int channel, float strength) {
		std::shared_ptr<Room> room = roomOf(a);
		if (!room || room->scentnext.size() < n)
			return;
		room->scentnext[channel] += strength * DEPOSIT;
		emitted[a->getUNID()].insert(channel);
	};
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a->carriedby || Experiments::frozen(a.get())) // (sealed in the cryo cabinet: no scent)
			continue;
		oldCreature* c = creatureOf(a.get());
		// "mask": scents it gives none of, whatever rules outside the mask's
		// own set say (mimicry hides its own kind's scent)
		std::vector<std::pair<int, int>> masked; // channel, the mask's set
		if (anyMask && c)
			for (auto& r : rules)
				if (r.kind == Rule::Mask && r.channel >= 0 && matches(r, a.get(), c) && holds(r.when, a.get(), c))
					masked.push_back({r.channel, r.set});
		for (auto& r : rules)
			if (r.kind == Rule::Emit && r.channel >= 0 && matches(r, a.get(), c) && holds(r.when, a.get(), c)) {
				if (std::any_of(masked.begin(), masked.end(), [&](const std::pair<int, int>& m) { return m.first == r.channel && m.second != r.set; }))
					continue;
				lay(a.get(), r.channel, r.strength * wayIn(r, c));
			}
	}
	// laid at places (Kinds.h: ettins' hoard spots), and by the weather
	std::vector<PlaceEmission*> lays;
	for (auto& pe : placeEmissions)
		lays.push_back(&pe);
	for (auto& pe : weatherEmissions)
		lays.push_back(&pe);
	for (auto& pe : waterEmissions)
		lays.push_back(&pe);
	for (PlaceEmission* ppe : lays) {
		PlaceEmission& pe = *ppe;
		int ch = channelIndex(pe.scent);
		std::shared_ptr<Room> room = ch >= 0 ? world.map->roomAt(pe.x, pe.y) : nullptr;
		if (room && room->scentnext.size() >= n)
			room->scentnext[ch] += pe.strength * DEPOSIT;
	}
	// laid by marked agents, fading over the mark's time
	marks.erase(std::remove_if(marks.begin(), marks.end(),
					[](const MarkOn& m) { return !m.agent || m.agent->isDying() || world.tickcount >= m.until; }),
		marks.end());
	for (auto& m : marks) {
		float left = (float)(m.until - world.tickcount) / (float)std::max(1u, m.until - m.from);
		lay(m.agent.get(), m.channel, m.strength * left);
	}
	for (auto& r : rooms)
		for (size_t c = 0; c < n; c++)
			r->scent[c] = std::clamp(r->scentnext[c], 0.0f, 1.0f);
	emittedLast.swap(emitted);
	// smelled by creatures: the chemical rules (a share of a unit added with
	// that chance, so small amounts add up right)
	for (auto& a : world.agents) {
		if (!a || a->isDying() || Experiments::frozen(a.get())) // (sealed in the cryo cabinet: smells nothing)
			continue;
		oldCreature* c = creatureOf(a.get());
		if (!c || !c->isAlive())
			continue;
		std::shared_ptr<Room> room = roomOf(a.get());
		if (!room || room->scent.size() < n)
			continue;
		auto own = emittedLast.find(a->getUNID());
		// habituation: each scent that has it, followed toward what is here
		// (its own scent: not smelled, so unlearnt)
		std::vector<float>& h = habit[a->getUNID()];
		h.resize(n, 0.0f);
		for (size_t ch = 0; ch < n; ch++)
			if (channels[ch].habituate > 0) {
				bool ownScent = own != emittedLast.end() && own->second.count((int)ch);
				float level = ownScent ? 0.0f : room->scent[ch];
				h[ch] += (level - h[ch]) * std::min(1.0f, STEP_TICKS / channels[ch].habituate);
			}
		// a share of a unit with that chance, so small amounts add up right;
		// a negative amount eases the chemical
		auto dose = [&](int chem, float amount) {
			float size = std::fabs(amount);
			int whole = (int)size;
			if (rand_float(0, 1) < size - whole)
				whole++;
			if (whole <= 0)
				return;
			if (amount > 0)
				c->addChemical((unsigned char)chem, (unsigned char)std::min(whole, 255));
			else
				c->subChemical((unsigned char)chem, (unsigned char)std::min(whole, 255));
		};
		for (auto& r : rules) {
			if (r.kind == Rule::Feel) { // (no scent: the body's own)
				if (matches(r, a.get(), c) && holds(r.when, a.get(), c))
					dose(r.chem, r.strength);
				continue;
			}
			if (r.kind != Rule::Chem || r.channel < 0 || !matches(r, a.get(), c) || !holds(r.when, a.get(), c, room->scent[r.channel]))
				continue;
			if (!r.evenOwn && own != emittedLast.end() && own->second.count(r.channel))
				continue; // its own scent
			float amount = r.strength * wayIn(r, c) * felt(room->scent[r.channel], h[r.channel]);
			if (amount != 0.0f)
				dose(r.chem, amount);
		}
		// imprinted (phase 5): the bond kept at the rule's strength, and
		// lonely away from whom it imprinted on, eased near it
		if (anyImprint)
			if (float w = imprintFor(a.get(), c); w > 0)
				if (std::string on = Experiments::imprintOf(monikerOf(c)); !on.empty()) {
					const float ax = a->x + a->getWidth() / 2.0f, ay = a->y + a->getHeight() / 2.0f;
					float dist = 1e9f;
					bool gone = false;
					if (on == "hand") {
						if (PointerAgent* hand = world.hand(); hand && !world.handInvisible)
							dist = std::hypot(hand->pointerX() - ax, hand->pointerY() - ay);
					} else {
						std::shared_ptr<Agent> b = world.history->hasMoniker(on) ? world.history->getMoniker(on).owner.lock() : nullptr;
						oldCreature* bc = b && !b->isDying() ? creatureOf(b.get()) : nullptr;
						if (!bc || !bc->isAlive())
							gone = true; // (dead or gone: nothing to miss here)
						else if (!Experiments::frozen(b.get()))
							dist = std::hypot(b->x + b->getWidth() / 2.0f - ax, b->y + b->getHeight() / 2.0f - ay);
						if (bc) {
							Bond& bond = c->bonds[on];
							bond.affinity = std::max(bond.affinity, w);
							bond.familiarity = std::max(bond.familiarity, 0.5f);
							bond.fear = std::min(bond.fear, 0.2f);
						}
					}
					const float share = on == "hand" ? 0.5f : 1.0f;
					if (!gone && dist <= IMPRINT_NEAR)
						dose(8, -IMPRINT_EASE * w);
					else if (!gone && dist > IMPRINT_APART)
						dose(8, IMPRINT_MISS * w * share);
				}
	}
	if (watching() && counter % (STEP_TICKS * 200) == 0) {
		for (size_t c = 0; c < n; c++) {
			if (channels[c].name.empty())
				continue; // (a free slot)
			int some = 0, full = 0, half = 0;
			float top = 0;
			for (auto& r : rooms) {
				some += r->scent[c] > 0.05f;
				half += r->scent[c] >= 0.5f;
				full += r->scent[c] >= 0.98f;
				top = std::max(top, r->scent[c]);
			}
			fmt::print("* WATCH SCENT {}: {} rooms, strongest {:.2f} ({} at half or more, {} at the cap)\n", channels[c].name, some, top, half, full);
		}
	}
}

std::vector<Urge> urgesFor(Agent* creature, oldCreature* c) {
	std::vector<Urge> out;
	if (!loaded)
		load();
	if (!creature || !c || rules.empty())
		return out;
	auto own = emittedLast.find(creature->getUNID());
	std::shared_ptr<Room> room = roomOf(creature);
	auto hit = habit.find(creature->getUNID());
	std::string self; // (its moniker, for its own trail)
	for (auto& r : rules) {
		if (r.kind != Rule::Follow && r.kind != Rule::Avoid)
			continue;
		if (r.ownTrail) {
			if (self.empty())
				self = monikerOf(c);
			float here = room && !self.empty() ? signatureIn(*room, self) : -1.0f;
			if (!matches(r, creature, c) || !holds(r.when, creature, c, here))
				continue;
		} else {
			if (r.channel < 0)
				continue;
			float here = room && (size_t)r.channel < room->scent.size() ? room->scent[r.channel] : -1.0f;
			if (!matches(r, creature, c) || !holds(r.when, creature, c, here))
				continue;
			if (!r.evenOwn && own != emittedLast.end() && own->second.count(r.channel))
				continue;
		}
		Urge u;
		u.channel = r.channel;
		u.ownTrail = r.ownTrail;
		u.avoid = r.kind == Rule::Avoid;
		u.drive = r.drive;
		u.weight = r.strength * wayIn(r, c);
		// (used to the scent: the urge weakens as much as it is felt less)
		float here = !r.ownTrail && room && (size_t)r.channel < room->scent.size() ? room->scent[r.channel] : -1.0f;
		if (here > 0 && hit != habit.end() && (size_t)r.channel < hit->second.size())
			u.weight *= felt(here, hit->second[r.channel]) / here;
		u.tend = r.tend;
		u.anyKind = r.anyKind;
		u.heal = r.heal;
		u.bring = r.bring;
		u.dropAt = r.dropAt;
		// "serve emitter": the nearest creature that gave the scent off in
		// the last step (a per-creature scent: its one owner)
		if (r.serve) {
			u.serve = true;
			u.serveFollow = r.serveFollow;
			u.serveBring = r.serveBring;
			u.serveGuard = r.serveGuard;
			const float x = creature->x + creature->getWidth() / 2.0f, y = creature->y + creature->getHeight() / 2.0f;
			float best = 1e18f;
			for (auto& b : world.agents) {
				if (!b || b.get() == creature || b->family != 4 || b->isDying())
					continue;
				auto e = emittedLast.find(b->getUNID());
				if (e == emittedLast.end() || !e->second.count(r.channel))
					continue;
				float d = std::hypot(b->x + b->getWidth() / 2.0f - x, b->y + b->getHeight() / 2.0f - y);
				if (d < best) {
					best = d;
					u.master = b.get();
				}
			}
		}
		// "defend": whoever carries the scent as a mark now
		if (r.defend) {
			u.defend = true;
			for (auto& m : marks)
				if (m.channel == r.channel && m.agent && !m.agent->isDying() && m.agent.get() != creature)
					u.marked.push_back(m.agent.get());
		}
		out.push_back(u);
	}
	return out;
}

Agent* hurtBy(Agent* creature, unsigned int within) {
	if (!creature)
		return nullptr;
	auto at = hurtAt.find(creature->getUNID());
	if (at == hurtAt.end() || world.tickcount - at->second > within)
		return nullptr;
	auto by = hurtSource.find(creature->getUNID());
	return by == hurtSource.end() || !by->second || by->second->isDying() ? nullptr : by->second.get();
}

float imprintFor(Agent* creature, oldCreature* c, int* on) {
	if (!loaded)
		load();
	if (!anyImprint || !creature || !c)
		return 0;
	for (auto& r : rules)
		if (r.kind == Rule::Imprint && matches(r, creature, c) && holds(r.when, creature, c)) {
			if (on)
				*on = (int)r.imprintOn;
			return r.strength;
		}
	return 0;
}

bool hiveFor(Agent* creature, oldCreature* c, HiveRule* out) {
	// (the collective: one hive the world wide, that no kiss brings in to)
	if (creature && Collective::linked(creature)) {
		if (out)
			*out = HiveRule{Collective::GERM, true, 2, 1.0f};
		return true;
	}
	if (!loaded)
		load();
	if (!creature || !c)
		return false;
	for (auto& r : rules)
		if (r.kind == Rule::Hive && matches(r, creature, c) && holds(r.when, creature, c)) {
			if (out) {
				out->name = r.hive;
				out->world = r.hiveWorld;
				out->join = (int)r.hiveJoin;
				out->weight = r.strength;
			}
			return true;
		}
	// (the Hive-Mind Ettins: born to it, near each other; HiveQueen.h)
	if (HiveQueen::member(creature)) {
		if (out)
			*out = HiveRule{HiveQueen::HIVE, false, 2, 1.0f};
		return true;
	}
	return false;
}

bool anyHive() {
	if (!loaded)
		load();
	return anyHiveRule || Collective::anyLinked() || HiveQueen::any();
}

float shieldFor(Agent* creature, oldCreature* c) {
	if (!loaded)
		load();
	if (!anyShieldRule || !creature || !c)
		return 1.0f;
	for (auto& r : rules)
		if (r.kind == Rule::Shield && matches(r, creature, c) && holds(r.when, creature, c))
			return r.strength;
	return 1.0f;
}

bool germFor(Agent* creature, oldCreature* c, GermRule* out) {
	if (!loaded)
		load();
	if (!anyGermRule || !creature || !c)
		return false;
	for (auto& r : rules)
		if (r.kind == Rule::Germ && matches(r, creature, c) && holds(r.when, creature, c)) {
			if (out) {
				out->name = r.germ;
				out->pace = r.germPace;
				out->touch = r.germTouch;
				out->sneeze = r.germSneeze;
				out->blow = r.germBlow;
				out->antibodies = r.germAntibodies;
				out->passesAll = r.germPassesAll;
				out->mind = r.germMind;
				out->parts = r.germParts;
			}
			return true;
		}
	return false;
}

bool anyGerm() {
	if (!loaded)
		load();
	return anyGermRule;
}

void setPlaceEmissions(const std::vector<PlaceEmission>& e) {
	placeEmissions = e;
}

void setWeatherEmissions(const std::vector<PlaceEmission>& e) {
	weatherEmissions = e;
}

void setWaterEmissions(const std::vector<PlaceEmission>& e) {
	waterEmissions = e;
}

void markFor(Agent* a, const std::string& scent, float strength, unsigned int ticks) {
	int ch = channelIndex(scent);
	if (!a || ch < 0 || !ticks)
		return;
	MarkOn m;
	m.agent = AgentRef(a);
	m.channel = ch;
	m.strength = strength;
	m.from = world.tickcount;
	m.until = world.tickcount + ticks;
	marks.push_back(m);
}

float levelAt(const std::string& scent, Agent* a) {
	if (!loaded)
		load();
	int ch = channelIndex(scent);
	std::shared_ptr<Room> room = ch >= 0 && a ? roomOf(a) : nullptr;
	return room && (size_t)ch < room->scent.size() ? room->scent[(size_t)ch] : 0.0f;
}

float signatureIn(const Room& room, const std::string& moniker) {
	auto it = sigSlots.find(moniker);
	return it == sigSlots.end() || (size_t)it->second >= room.sig.size() ? 0.0f : room.sig[(size_t)it->second];
}

} // namespace Pheromones
