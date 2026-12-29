/*
 *  RuleText.cpp
 *  openc2e
 *
 *  The scent-rule language, read into plain data (see RuleText.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "RuleText.h"

#include "Nature.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>

namespace RuleText {

namespace {

int stageIndex(const std::string& s) {
	static const char* names[7] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};
	for (int i = 0; i < 7; i++)
		if (s == names[i])
			return i;
	return std::clamp(atoi(s.c_str()), 0, 6);
}

// "norn", "grendel:female", "any@2-5", "norn:male@adolescent-old",
// "mon:K3BX", "others:female@adult", "self"
bool parseWho(const std::string& tok, Who& w, const Options& o, std::string& why) {
	if (o.extraWho && o.extraWho(tok, w))
		return true;
	std::string s = tok;
	// one creature by moniker (its own colon first, before the sex's)
	if (s.rfind("mon:", 0) == 0) {
		size_t end = s.find_first_of(":@", 4);
		w.relation = Who::MONIKER;
		w.moniker = s.substr(4, end == std::string::npos ? std::string::npos : end - 4);
		if (w.moniker.empty()) {
			why = "mon: needs a moniker";
			return false;
		}
		s = "any" + (end == std::string::npos ? std::string() : s.substr(end));
	}
	size_t at = s.find('@');
	if (at != std::string::npos) {
		std::string range = s.substr(at + 1);
		s = s.substr(0, at);
		size_t dash = range.find('-');
		w.stageFrom = stageIndex(range.substr(0, dash));
		w.stageTo = dash == std::string::npos ? w.stageFrom : stageIndex(range.substr(dash + 1));
	}
	size_t colon = s.find(':');
	if (colon != std::string::npos) {
		std::string sex = s.substr(colon + 1);
		s = s.substr(0, colon);
		if (sex == "female")
			w.sex = 1;
		else if (sex == "male")
			w.sex = 0;
		else
			return false;
	}
	size_t dot = s.find('.');
	if (dot != std::string::npos) {
		std::string breed = s.substr(dot + 1);
		s = s.substr(0, dot);
		if (s == "any") {
			w.way = Nature::wayFromKey(breed);
			if (w.way < 0)
				return false;
		} else if (s != "grendel")
			return false;
		else if (breed == "boney")
			w.breed = 1;
		else if (breed == "bulbous")
			w.breed = 2;
		else if (breed == "c1" || breed == "grouchy")
			w.breed = 3;
		else
			return false;
	}
	if (s == "self" || s == "others" || s == "kin" || s == "strangers") {
		if (!o.ownerWords) {
			why = s + " is only for a creature's own rules";
			return false;
		}
		w.relation = s == "self" ? Who::SELF : s == "others" ? Who::OTHERS : s == "kin" ? Who::KIN : Who::STRANGERS;
		return true;
	}
	if (s == "any" || s == "creature")
		w.creatureGenus = 0;
	else if (s == "norn")
		w.creatureGenus = 1;
	else if (s == "grendel")
		w.creatureGenus = 2;
	else if (s == "ettin")
		w.creatureGenus = 3;
	else
		return false;
	return true;
}

// "13>64", "105<20", "carrying", "winter", "others>2", "content>0.7" ...
bool parseCondition(const std::string& t, Condition& c) {
	static const char* const SEASONS[4] = {"spring", "summer", "autumn", "winter"};
	for (int s = 0; s < 4; s++)
		if (t == SEASONS[s]) {
			c.kind = Condition::Season;
			c.level = s;
			return true;
		}
	if (t == "carrying")
		c.kind = Condition::Carrying;
	else if (t == "dead")
		c.kind = Condition::Dead;
	else if (t == "asleep")
		c.kind = Condition::Asleep;
	else if (t == "ill") // has an illness (Disease.h)
		c.kind = Condition::Ill;
	else if (t == "awake")
		c.kind = Condition::Awake;
	else if (t == "day") // the world's time of day (dawn to dusk) or night
		c.kind = Condition::Day;
	else if (t == "night")
		c.kind = Condition::Night;
	else if (t == "wary") // has learned to link grendels with falling ill (Kinds.h)
		c.kind = Condition::Wary;
	else if (t == "amphibious") // breathes water: an amphibian (Drying.h)
		c.kind = Condition::Amphibious;
	else if (t == "empty") // carrying nothing
		c.kind = Condition::Empty;
	else if (t == "hurt") // harmed in the last few seconds
		c.kind = Condition::Hurt;
	else if (t.rfind("here>", 0) == 0 || t.rfind("here<", 0) == 0) {
		// dose bands (owner's idea, 2026-11-15): one scent, different
		// responses at different strengths
		c.kind = t[4] == '>' ? Condition::HereAbove : Condition::HereBelow;
		c.strength = (float)atof(t.substr(5).c_str());
	} else if (t.rfind("content>", 0) == 0 || t.rfind("content<", 0) == 0) {
		c.kind = t[7] == '>' ? Condition::ContentAbove : Condition::ContentBelow;
		c.strength = (float)atof(t.substr(8).c_str());
	} else if (t.rfind("others>", 0) == 0 || t.rfind("others<", 0) == 0) {
		c.kind = t[6] == '>' ? Condition::OthersAbove : Condition::OthersBelow;
		c.level = atoi(t.substr(7).c_str());
	} else {
		size_t op = t.find_first_of("<>");
		if (op == std::string::npos || op == 0)
			return false;
		std::string chem = t.substr(0, op);
		if (!std::all_of(chem.begin(), chem.end(), [](char ch) { return ch >= '0' && ch <= '9'; }))
			return false;
		c.kind = t[op] == '>' ? Condition::ChemAbove : Condition::ChemBelow;
		c.chem = atoi(chem.c_str());
		c.level = atoi(t.substr(op + 1).c_str());
	}
	return true;
}

// a mark's trigger: harm (felt pain or injury rising, or punishment), help
// (reward, or any drive eased), or "felt:18,31" (those chemicals)
bool parseTrigger(const std::string& t, std::vector<int>& chems) {
	if (t == "harm") {
		chems = {18, 31, 53}; // C2: Pain up, Injury up, Punishment
		return true;
	}
	if (t == "help") {
		chems = {52}; // Reward
		for (int c = 35; c <= 51; c++) // C2: each drive eased
			chems.push_back(c);
		return true;
	}
	if (t.rfind("felt:", 0) == 0) {
		std::stringstream ss(t.substr(5));
		std::string n;
		while (std::getline(ss, n, ','))
			if (!n.empty())
				chems.push_back(atoi(n.c_str()));
		return !chems.empty();
	}
	return false;
}

// one rule line (not a scent line); false and why if it is wrong
bool parseRule(const std::string& t, Rule& r, const Options& o, const std::function<bool(const std::string&)>& known, std::string& why) {
	std::istringstream l(t);
	std::vector<std::string> tok;
	std::string s;
	while (l >> s)
		tok.push_back(s);
	auto fail = [&](const std::string& w) {
		why = w;
		return false;
	};
	size_t i = 0;
	if (tok[0] == "object") {
		if (tok.size() < 4)
			return fail("object needs family genus species");
		r.who.object = true;
		r.who.family = atoi(tok[1].c_str());
		r.who.genus = atoi(tok[2].c_str());
		r.who.species = atoi(tok[3].c_str());
		i = 4;
	} else {
		std::string w;
		if (!parseWho(tok[0], r.who, o, w))
			return fail(w.empty() ? "unknown creature (any, norn, grendel, ettin, with :female/:male and @stages)" : w);
		i = 1;
	}
	auto next = [&](std::string& out) {
		if (i >= tok.size())
			return false;
		out = tok[i++];
		return true;
	};
	std::string verb, w;
	if (!next(verb))
		return fail("too short");
	// "even-own" (smell rules): taken out wherever it is before "when"
	if (verb == "smell")
		for (size_t k = i; k < tok.size() && tok[k] != "when"; k++)
			if (tok[k] == "even-own") {
				r.evenOwn = true;
				tok.erase(tok.begin() + (long)k);
				k--;
			}
	auto scent = [&](bool trailToo) {
		std::string name;
		if (!next(name))
			return fail("scent not named in a 'scent' line");
		if (name == "own-trail") {
			if (!trailToo)
				return fail("own-trail is only to follow or avoid");
			r.ownTrail = true;
			r.scent = name;
			return true;
		}
		if (!known(name))
			return fail("scent not named in a 'scent' line");
		r.scent = name;
		return true;
	};
	auto number = [&](const std::string& x) {
		char* end = nullptr;
		strtod(x.c_str(), &end);
		return !x.empty() && end && *end == 0;
	};
	if (verb == "emit") {
		r.kind = Rule::Emit;
		if (!scent(false))
			return false;
		if (!next(w))
			return fail("emit needs a strength");
		r.strength = (float)atof(w.c_str());
	} else if (verb == "mark") {
		r.kind = Rule::Mark;
		if (r.who.object)
			return fail("objects do not mark");
		if (!next(w) || !parseTrigger(w, r.felt))
			return fail("mark needs harm, help or felt:N,N");
		if (!scent(false))
			return false;
		std::string st, tk;
		if (!next(st) || !next(tk))
			return fail("mark needs a strength and a time in ticks");
		r.strength = (float)atof(st.c_str());
		r.ticks = (unsigned int)std::max(1, atoi(tk.c_str()));
	} else if (verb == "feel") {
		r.kind = Rule::Feel;
		if (r.who.object)
			return fail("objects do not feel");
		std::string ch, am;
		if (!next(ch) || !next(am) || !number(ch) || !number(am))
			return fail("feel needs a chemical and an amount");
		r.chem = atoi(ch.c_str());
		r.strength = (float)atof(am.c_str());
	} else if (verb == "mask") {
		r.kind = Rule::Mask;
		if (!scent(false))
			return false;
	} else if (verb == "seasonal") {
		r.kind = Rule::Seasonal;
		if (r.who.object)
			return fail("objects have no seasons");
		if (!next(w) || !number(w))
			return fail("seasonal needs a strength (Z, about -2 to 2.5)");
		r.strength = std::clamp((float)atof(w.c_str()), -3.0f, 3.0f);
	} else if (verb == "imprint") {
		// "imprint [first-seen|creature|hand] [WEIGHT]" (phase 5, 2026-12-11)
		r.kind = Rule::Imprint;
		if (r.who.object)
			return fail("objects do not imprint");
		r.strength = 0.9f;
		for (; i < tok.size() && tok[i] != "when"; i++) {
			const std::string& f = tok[i];
			if (f == "first-seen")
				r.imprintOn = Rule::EITHER;
			else if (f == "creature")
				r.imprintOn = Rule::CREATURE;
			else if (f == "hand")
				r.imprintOn = Rule::HAND;
			else if (number(f))
				r.strength = std::clamp((float)atof(f.c_str()), 0.0f, 1.0f);
			else
				return fail("imprint takes first-seen, creature or hand and a strength, not " + f);
		}
	} else if (verb == "hive") {
		// "hive NAME [near|world] [join kin|any|none] [WEIGHT]" (phase 6,
		// 2026-12-11)
		r.kind = Rule::Hive;
		if (r.who.object)
			return fail("objects have no minds to share");
		if (!next(r.hive) || r.hive == "when" || number(r.hive) || r.hive == "near" || r.hive == "world" || r.hive == "join")
			return fail("hive needs a name");
		r.strength = 1.0f;
		for (; i < tok.size() && tok[i] != "when"; i++) {
			const std::string& f = tok[i];
			if (f == "near" || f == "world")
				r.hiveWorld = f == "world";
			else if (f == "join") {
				const std::string j = i + 1 < tok.size() ? tok[++i] : std::string();
				if (j != "kin" && j != "any" && j != "none")
					return fail("join takes kin, any or none");
				r.hiveJoin = j == "kin" ? Rule::JOIN_KIN : j == "any" ? Rule::JOIN_ANY : Rule::JOIN_NONE;
			} else if (number(f))
				r.strength = std::clamp((float)atof(f.c_str()), 0.0f, 2.0f);
			else
				return fail("hive takes near or world, join and a weight, not " + f);
		}
	} else if (verb == "shield") {
		r.kind = Rule::Shield;
		if (r.who.object)
			return fail("objects feel no blows");
		if (!next(w) || !number(w))
			return fail("shield needs a share, 0 to 1");
		r.strength = std::clamp((float)atof(w.c_str()), 0.0f, 1.0f);
	} else if (verb == "carry-germ") {
		// "carry-germ NAME [pace ...] [spread ...] [parts ...] [antibodies
		// on|off] [passes all|self] [mind serve|free]" (phase 7, 2026-12-11)
		r.kind = Rule::Germ;
		if (r.who.object)
			return fail("objects carry no germs");
		if (!next(r.germ) || r.germ == "when" || number(r.germ) || r.germ == "pace" || r.germ == "spread" || r.germ == "parts")
			return fail("carry-germ needs a name");
		for (; i < tok.size() && tok[i] != "when"; i++) {
			const std::string& f = tok[i];
			if (i + 1 >= tok.size() || tok[i + 1] == "when")
				return fail(f + " needs a value");
			const std::string v = tok[++i];
			if (f == "pace") {
				// (Lightning's durations: a few minutes, an hour, a game day, a season)
				if (v == "minutes")
					r.germPace = 3000;
				else if (v == "hour")
					r.germPace = 36000;
				else if (v == "day")
					r.germPace = 18000;
				else if (v == "season")
					r.germPace = 72000;
				else if (number(v) && atoi(v.c_str()) >= 50)
					r.germPace = (unsigned int)atoi(v.c_str());
				else
					return fail("pace takes minutes, hour, day, season or 50 ticks or more");
			} else if (f == "spread") {
				r.germTouch = r.germSneeze = r.germBlow = false;
				std::istringstream ws(v);
				std::string way;
				while (std::getline(ws, way, ','))
					if (way == "touch")
						r.germTouch = true;
					else if (way == "sneeze")
						r.germSneeze = true;
					else if (way == "blow")
						r.germBlow = true;
					else
						return fail("spread takes touch, sneeze and blow, not " + way);
			} else if (f == "parts") {
				r.germParts.clear();
				std::istringstream ws(v);
				std::string part;
				while (std::getline(ws, part, ',')) {
					static const char* const NAMES[] = {"head", "body", "legs", "arms", "tail"};
					int k = -1;
					for (int n = 0; n < 5; n++)
						if (part == NAMES[n])
							k = n;
					if (k < 0)
						return fail("parts are tail, arms, legs, body and head, not " + part);
					if (std::find(r.germParts.begin(), r.germParts.end(), k) != r.germParts.end())
						return fail("a part named twice: " + part);
					r.germParts.push_back(k);
				}
				if (r.germParts.empty())
					return fail("parts needs at least one part");
			} else if (f == "antibodies" && (v == "on" || v == "off"))
				r.germAntibodies = v == "on";
			else if (f == "passes" && (v == "all" || v == "self"))
				r.germPassesAll = v == "all";
			else if (f == "mind" && (v == "serve" || v == "free"))
				r.germMind = v == "serve";
			else
				return fail("carry-germ takes pace, spread, parts, antibodies on|off, passes all|self and mind serve|free, not " + f + " " + v);
		}
	} else if (verb == "smell") {
		if (r.who.object)
			return fail("objects do not smell");
		if (!scent(true))
			return false;
		std::string what;
		if (!next(what))
			return fail("smell needs chem, follow, avoid or bring");
		if (what == "chem") {
			if (r.ownTrail)
				return fail("own-trail is only to follow or avoid");
			r.kind = Rule::Chem;
			std::string ch, am;
			if (!next(ch) || !next(am))
				return fail("chem needs a chemical and an amount");
			r.chem = atoi(ch.c_str());
			r.strength = (float)atof(am.c_str());
		} else if (what == "follow" || what == "avoid" || what == "bring") {
			r.kind = what == "avoid" ? Rule::Avoid : Rule::Follow;
			r.strength = 1.0f;
			if (what == "bring")
				i--; // (read below as "bring CATEGORY[,CATEGORY]")
			if (i < tok.size() && tok[i] == "for") {
				i++;
				std::string d;
				if (!next(d) || (r.drive = driveIndex(d)) < 0)
					return fail("unknown drive");
			}
			if (i < tok.size() && number(tok[i]))
				r.strength = (float)atof(tok[i++].c_str());
			// "bring CATEGORY[,CATEGORY]" and "drop D": things of those kinds
			// are carried up the scent and put down where it is at least D
			if (i < tok.size() && tok[i] == "bring") {
				if (r.kind != Rule::Follow || r.ownTrail)
					return fail("only a follow can bring");
				i++;
				std::string cats;
				if (!next(cats))
					return fail("bring needs categories");
				std::stringstream cs(cats);
				std::string n;
				while (std::getline(cs, n, ','))
					if (!n.empty())
						r.bring.push_back(atoi(n.c_str()));
				if (i < tok.size() && tok[i] != "when" && tok[i] != "drop")
					r.strength = (float)atof(tok[i++].c_str());
				if (i + 1 < tok.size() && tok[i] == "drop") {
					r.dropAt = (float)atof(tok[i + 1].c_str());
					i += 2;
				}
			}
			// "tend": on reaching the scent's source, tickle it and bring it
			// food or a toy ("any-kind": whatever its kind; "heal": its touch
			// soothes; with either, the hurt too); "defend": the one marked
			// with the scent, in sight, is gone after (phase 5, 2026-12-11)
			for (; i < tok.size() && tok[i] != "when"; i++) {
				const std::string& f = tok[i];
				if (f == "tend" || f == "defend") {
					if (r.kind != Rule::Follow || r.ownTrail)
						return fail("only a follow can " + f);
					(f == "tend" ? r.tend : r.defend) = true;
				} else if (f == "any-kind" || f == "heal") {
					if (!r.tend)
						return fail(f + " comes after tend");
					(f == "heal" ? r.heal : r.anyKind) = true;
				} else
					return fail("unexpected " + f);
			}
		} else if (what == "serve") {
			// "serve emitter [follow] [bring-food] [guard] [WEIGHT]": the
			// creature giving the scent off is served (phase 5, 2026-12-11)
			if (r.ownTrail)
				return fail("own-trail is only to follow or avoid");
			std::string whom;
			if (!next(whom) || whom != "emitter")
				return fail("serve needs whom: emitter");
			r.kind = Rule::Follow;
			r.serve = true;
			r.strength = 1.0f;
			for (; i < tok.size() && tok[i] != "when"; i++) {
				const std::string& f = tok[i];
				if (f == "follow")
					r.serveFollow = true;
				else if (f == "bring-food")
					r.serveBring = true;
				else if (f == "guard")
					r.serveGuard = true;
				else if (number(f))
					r.strength = (float)atof(f.c_str());
				else
					return fail("serve takes follow, bring-food, guard and a weight, not " + f);
			}
		} else
			return fail("smell needs chem, follow, avoid, bring or serve");
	} else
		return fail("expected emit, mark, smell, feel, mask, seasonal, imprint, hive or carry-germ");
	if (i < tok.size() && tok[i] == "when") {
		for (i++; i < tok.size(); i++) {
			if (tok[i] == "and")
				continue;
			Condition c;
			if (!parseCondition(tok[i], c))
				return fail("unknown condition " + tok[i]);
			r.when.push_back(c);
		}
	} else if (i < tok.size())
		return fail("unexpected " + tok[i]);
	return true;
}

} // namespace

int driveIndex(const std::string& name) {
	static const char* names[17] = {"pain", "pleasure", "hunger", "cold", "hot", "tired", "sleepy", "lonely", "crowded",
		"fear", "bored", "anger", "sex", "injury", "suffocate", "thirst", "stress"};
	for (int i = 0; i < 17; i++)
		if (name == names[i])
			return i;
	return -1;
}

std::function<bool(const std::string&, Who&)> breedWords(const std::string& key) {
	return [key](const std::string& tok, Who& w) {
		const std::string word = tok.substr(0, tok.find_first_of(":@"));
		if (word != "breed" && word != "others")
			return false;
		std::string why;
		if (!parseWho("any" + tok.substr(word.size()), w, Options(), why))
			return false;
		w.extra = (word == "others" ? "!" : "") + key;
		return true;
	};
}

Parsed parse(const std::string& textIn, const Options& o) {
	Parsed out;
	std::istringstream in(textIn);
	std::string text;
	int line = 0;
	struct Pending {
		int line;
		std::string text;
		bool personality;
	};
	std::vector<Pending> pending; // rules, read after every scent is named
	bool personalities = false;
	std::set<std::string> named;
	while (std::getline(in, text)) {
		line++;
		size_t hash = text.find('#');
		if (hash != std::string::npos)
			text = text.substr(0, hash);
		while (!text.empty() && (text.back() == '\r' || text.back() == ' ' || text.back() == '\t'))
			text.pop_back();
		std::istringstream l(text);
		std::string first;
		if (!(l >> first))
			continue;
		if (first == "personalities") {
			personalities = true;
			continue;
		}
		if (first == "end") {
			personalities = false;
			continue;
		}
		if (first == "signature") {
			out.signature.seen = true;
			std::string key;
			float v;
			while (l >> key) {
				if (key == "off")
					out.signature.on = false;
				else if (key == "on")
					out.signature.on = true;
				else if (l >> v) {
					if (key == "spread")
						out.signature.spread = std::clamp(v, 0.0f, 0.24f);
					else if (key == "fade")
						out.signature.fade = std::clamp(v, 0.0f, 1.0f);
					else if (key == "strength")
						out.signature.strength = std::max(0.0f, v);
				}
			}
			continue;
		}
		if (first == "scent") {
			Scent ch;
			ch.line = line;
			if (!(l >> ch.name)) {
				out.errors.push_back({line, text, "a scent needs a name"});
				continue;
			}
			if (ch.name == "own-trail") {
				out.errors.push_back({line, text, "own-trail is every creature's own scent, not one to name"});
				continue;
			}
			std::string key;
			float v;
			while (l >> key >> v) {
				if (key == "spread")
					ch.spread = std::clamp(v, 0.0f, 0.24f); // more would overshoot between rooms
				else if (key == "fade")
					ch.fade = std::clamp(v, 0.0f, 1.0f);
				else if (key == "habituate")
					ch.habituate = std::max(0.0f, v);
			}
			if (named.insert(ch.name).second)
				out.scents.push_back(ch);
		} else
			pending.push_back({line, text, personalities});
	}
	auto known = [&](const std::string& name) { return named.count(name) || (o.scentKnown && o.scentKnown(name)); };
	for (auto& p : pending) {
		Rule r;
		r.line = p.line;
		std::string why;
		if (parseRule(p.text, r, o, known, why)) {
			r.personality = p.personality;
			out.rules.push_back(r);
		} else
			out.errors.push_back({p.line, p.text, why});
	}
	return out;
}

std::string bind(const std::string& text, const std::string& self, const std::string& kin) {
	std::string out;
	out.reserve(text.size());
	for (size_t i = 0; i < text.size();) {
		if (text.compare(i, 6, "{self}") == 0) {
			out += self;
			i += 6;
		} else if (text.compare(i, 5, "{kin}") == 0) {
			out += kin;
			i += 5;
		} else
			out += text[i++];
	}
	return out;
}

const char* kinWord(int genus) {
	switch (genus) {
		case 1: return "norn";
		case 2: return "grendel";
		case 3: return "ettin";
		default: return "creature";
	}
}

} // namespace RuleText
