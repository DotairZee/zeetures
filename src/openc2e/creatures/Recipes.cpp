/*
 *  Recipes.cpp
 *  openc2e
 *
 *  The Cryolab's recipes, read from recipes.txt (see Recipes.h).
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "Recipes.h"

#include "Additions.h"

#include <algorithm>
#include <fmt/core.h>
#include <sstream>

namespace Recipes {

namespace {

std::string trim(const std::string& s) {
	size_t a = s.find_first_not_of(" \t\r");
	if (a == std::string::npos)
		return "";
	size_t b = s.find_last_not_of(" \t\r");
	return s.substr(a, b - a + 1);
}

std::vector<Recipe> s_all;
bool s_read = false;

} // namespace

std::vector<Recipe> parse(const std::string& file, std::vector<std::string>* errors) {
	std::vector<Recipe> out;
	std::istringstream in(file);
	std::string raw;
	int line = 0;
	bool inRules = false;
	auto complain = [&](const std::string& why) {
		if (errors)
			errors->push_back(fmt::format("line {}: {}", line, why));
	};
	while (std::getline(in, raw)) {
		line++;
		std::string text = raw;
		if (!inRules || trim(text).rfind('#', 0) == 0) {
			size_t hash = text.find('#');
			if (hash != std::string::npos)
				text = text.substr(0, hash);
		}
		text = trim(text);
		if (text.empty())
			continue;
		std::istringstream l(text);
		std::string word;
		l >> word;
		std::string rest = trim(text.substr(word.size()));
		if (inRules) {
			if (text == "end")
				inRules = false;
			else
				out.back().rules.push_back(text);
			continue;
		}
		if (word == "recipe") {
			if (rest.empty() || rest.find(' ') != std::string::npos) {
				complain("recipe needs one key");
				continue;
			}
			if (std::any_of(out.begin(), out.end(), [&](const Recipe& r) { return r.key == rest; })) {
				complain("recipe " + rest + " twice");
				continue;
			}
			Recipe r;
			r.key = rest;
			out.push_back(r);
			continue;
		}
		if (out.empty()) {
			complain("'" + word + "' before any recipe");
			continue;
		}
		Recipe& r = out.back();
		if (word == "name")
			r.name = rest;
		else if (word == "summary")
			r.summary = rest;
		else if (word == "about")
			r.about += (r.about.empty() ? "" : " ") + rest;
		else if (word == "group")
			r.group = rest;
		else if (word == "strain")
			r.strain = std::max(0, atoi(rest.c_str()));
		else if (word == "later")
			r.later = true;
		else if (word == "option") {
			Option o;
			std::istringstream ol(rest);
			ol >> o.key;
			std::getline(ol, o.label);
			o.label = trim(o.label);
			if (o.key.empty())
				complain("option needs a key");
			else
				r.options.push_back(o);
		} else if (word == "choice") {
			Choice c;
			std::istringstream cl(rest);
			cl >> c.key >> c.value;
			std::getline(cl, c.label);
			c.label = trim(c.label);
			if (c.value == "-")
				c.value.clear();
			if (r.options.empty())
				complain("choice before any option");
			else if (c.key.empty() || c.label.empty())
				complain("choice needs a key, a value and a label");
			else
				r.options.back().choices.push_back(c);
		} else if (word == "rules")
			inRules = true;
		else
			complain("unknown word " + word);
	}
	if (inRules)
		complain("rules not ended with 'end'");
	for (auto& r : out) {
		if (r.name.empty())
			r.name = r.key;
		for (auto& o : r.options)
			if (o.choices.empty())
				complain("recipe " + r.key + ": option " + o.key + " has no choices");
		if (!r.later && r.rules.empty())
			complain("recipe " + r.key + " has no rules");
	}
	return out;
}

Chosen readChosen(const std::string& text) {
	Chosen out;
	if (text.empty() || text == "-")
		return out;
	std::stringstream ss(text);
	std::string pair;
	while (std::getline(ss, pair, ',')) {
		size_t eq = pair.find('=');
		if (eq != std::string::npos && eq > 0)
			out[pair.substr(0, eq)] = pair.substr(eq + 1);
	}
	return out;
}

std::string writeChosen(const Chosen& chosen) {
	std::string out;
	for (auto& [k, v] : chosen)
		out += (out.empty() ? "" : ",") + k + "=" + v;
	return out.empty() ? "-" : out;
}

Chosen complete(const Recipe& r, const Chosen& chosen) {
	Chosen out;
	for (auto& o : r.options) {
		if (o.choices.empty())
			continue;
		auto it = chosen.find(o.key);
		bool known = it != chosen.end() && std::any_of(o.choices.begin(), o.choices.end(), [&](const Choice& c) { return c.key == it->second; });
		out[o.key] = known ? it->second : o.choices.front().key;
	}
	return out;
}

std::string expand(const Recipe& r, const Chosen& chosenIn) {
	Chosen chosen = complete(r, chosenIn);
	auto valueOf = [&](const std::string& opt, std::string& v) {
		auto it = chosen.find(opt);
		if (it == chosen.end())
			return false;
		for (auto& o : r.options)
			if (o.key == opt)
				for (auto& c : o.choices)
					if (c.key == it->second) {
						v = c.value;
						return true;
					}
		return false;
	};
	std::string out;
	for (std::string line : r.rules) {
		// [OPTION=CHOICE,CHOICE] kept only for those choices
		if (!line.empty() && line[0] == '[') {
			size_t close = line.find(']');
			if (close == std::string::npos)
				continue;
			std::string cond = line.substr(1, close - 1);
			line = trim(line.substr(close + 1));
			size_t eq = cond.find('=');
			auto it = eq == std::string::npos ? chosen.end() : chosen.find(cond.substr(0, eq));
			bool keep = false;
			if (it != chosen.end()) {
				std::stringstream cs(cond.substr(eq + 1));
				std::string c;
				while (std::getline(cs, c, ','))
					keep |= c == it->second;
			}
			if (!keep)
				continue;
		}
		// {OPTION} replaced by its value ({self} and {kin} kept)
		std::string done;
		for (size_t i = 0; i < line.size();) {
			if (line[i] == '{') {
				size_t close = line.find('}', i);
				std::string v;
				if (close != std::string::npos && valueOf(line.substr(i + 1, close - i - 1), v)) {
					done += v;
					i = close + 1;
					continue;
				}
			}
			done += line[i++];
		}
		out += done + "\n";
	}
	return out;
}

std::string describe(const Recipe& r, const Chosen& chosenIn) {
	Chosen chosen = complete(r, chosenIn);
	std::string out;
	for (auto& o : r.options) {
		auto it = chosen.find(o.key);
		for (auto& c : o.choices)
			if (it != chosen.end() && c.key == it->second)
				out += (out.empty() ? "" : ", ") + c.label;
	}
	return out;
}

const std::vector<Recipe>& all() {
	if (!s_read) {
		s_read = true;
		std::vector<std::string> errors;
		s_all = parse(Additions::text("recipes.txt"), &errors);
		for (auto& e : errors)
			fmt::print("Warning: recipes.txt {}\n", e);
	}
	return s_all;
}

const Recipe* find(const std::string& key) {
	for (auto& r : all())
		if (r.key == key)
			return &r;
	return nullptr;
}

void reload() {
	s_read = false;
	s_all.clear();
}

} // namespace Recipes
