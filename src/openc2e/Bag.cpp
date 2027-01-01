/*
 *  Bag.cpp
 *  openc2e (Zeetures)
 *
 *  The Bag of Holding: see Bag.h.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include "Bag.h"

#include "Agent.h"
#include "CallButton.h"
#include "CobManager.h"
#include "CompoundAgent.h"
#include "Engine.h"
#include "HandMovable.h"
#include "Lift.h"
#include "ObjectLocks.h"
#include "PathResolver.h"
#include "PointerAgent.h"
#include "SimpleAgent.h"
#include "Vehicle.h"
#include "World.h"
#include "WorldSave.h"
#include "common/Random.h"
#include "creatures/Achievements.h"
#include "creatures/Breeding.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <fstream>
#include <set>
#include <typeinfo>

namespace fs = std::filesystem;

namespace Bag {

namespace {

std::vector<Item> s_items;
std::vector<Set> s_sets;
std::set<std::string> s_batches; // the deliveries already taken in
int s_delivered = 0;

std::string escaped(const std::string& t) {
	std::string o;
	for (char c : t)
		if (c == '\\')
			o += "\\\\";
		else if (c == '\n')
			o += "\\n";
		else if (c == '\t')
			o += "\\t";
		else if (c != '\r')
			o += c;
	return o;
}

std::string plain(const std::string& t) {
	std::string o;
	for (size_t i = 0; i < t.size(); i++)
		if (t[i] == '\\' && i + 1 < t.size()) {
			const char c = t[++i];
			o += c == 'n' ? '\n' : c == 't' ? '\t' : c;
		} else
			o += t[i];
	return o;
}

std::string rest(std::istringstream& l) {
	std::string r;
	std::getline(l, r);
	if (!r.empty() && r[0] == ' ')
		r.erase(0, 1);
	return r;
}

// "NAME<tab>RECORD", each escaped
std::string line(const Item& i) {
	return escaped(i.name) + "\t" + escaped(i.record);
}
bool fromLine(const std::string& t, Item& i) {
	const size_t tab = t.find('\t');
	if (tab == std::string::npos)
		return false;
	i = read(plain(t.substr(0, tab)), plain(t.substr(tab + 1)));
	return !i.pics.empty();
}

// the same again: an egg's genome, and what waits for its hatching, copied
// under a new name
bool copyOf(const Item& i, Item& copy, std::string& why) {
	copy = i;
	if (!i.egg || i.genome.empty())
		return true;
	const std::string name = copyGenome(i.genome);
	if (name.empty()) {
		why = "Its genes couldn't be copied.";
		return false;
	}
	copy = read(i.name, renamed(i.record, i.genome, name));
	return true;
}

// the add-on an object came from, its scripts in this world
bool addOnHere(const std::string& from, std::string& why) {
	if (from.empty() || std::find(world.injectedCobs.begin(), world.injectedCobs.end(), from) != world.injectedCobs.end())
		return true;
	std::string err;
	if (!CobManager::reinstallScripts(from, err)) {
		why = fmt::format("It needs the add-on \"{}\", which isn't here any more.", from);
		return false;
	}
	world.injectedCobs.push_back(from);
	return true;
}

Agent* make(const Item& i, float x, float y, std::string& why) {
	if (!addOnHere(i.from, why))
		return nullptr;
	Agent* a = WorldSave::objectFromRecord(i.record);
	if (!a) {
		why = "It couldn't be taken out.";
		return nullptr;
	}
	a->moveTo(x - a->getWidth() / 2.0f, y - a->getHeight());
	return a;
}

fs::path incoming(const fs::path& worlddir) {
	return worlddir / "bag-incoming.txt";
}

std::vector<size_t> orAll(std::vector<size_t> which) {
	if (which.empty())
		for (size_t i = 0; i < s_items.size(); i++)
			which.push_back(i);
	which.erase(std::remove_if(which.begin(), which.end(), [](size_t i) { return i >= s_items.size(); }), which.end());
	std::sort(which.begin(), which.end());
	which.erase(std::unique(which.begin(), which.end()), which.end());
	return which;
}

void drop(const std::vector<size_t>& which) { // (sorted)
	for (size_t k = which.size(); k-- > 0;)
		s_items.erase(s_items.begin() + (long)which[k]);
}

} // namespace

Item read(const std::string& name, const std::string& record) {
	Item i;
	i.name = name;
	i.record = record;
	std::istringstream in(record);
	for (std::string l; std::getline(in, l);) {
		std::istringstream w(l);
		std::string key;
		w >> key;
		if (key == "classifier")
			w >> i.family >> i.genus >> i.species;
		else if (key == "genome")
			w >> i.genome;
		else if (key == "from")
			i.from = plain(rest(w));
		else if (key == "part") {
			// (part ID SPRITE FIRST X Y Z BASE POSE ...: WorldSave.cpp, savePart)
			Pic p;
			int id, z;
			unsigned int first, base, pose;
			if (w >> id >> p.sprite >> first >> p.x >> p.y >> z >> base >> pose) {
				p.frame = first + base + pose;
				i.pics.push_back(p);
			}
		}
	}
	i.egg = i.family == 2 && i.genus == 5;
	return i;
}

std::string renamed(const std::string& record, const std::string& from, const std::string& to) {
	std::string out;
	std::istringstream in(record);
	const std::string was = fmt::format("var 0 i {}", genomeNameToInt(from));
	for (std::string l; std::getline(in, l);) {
		std::istringstream w(l);
		std::string key, kind, who;
		w >> key;
		if (key == "genome")
			l = "genome " + to;
		else if (l == was)
			l = fmt::format("var 0 i {}", genomeNameToInt(to));
		else if (key == "unborn" && (w >> kind >> who) && who == from)
			l = "unborn " + kind + " " + to + [&] { const std::string r = rest(w); return r.empty() ? r : " " + r; }();
		out += l + "\n";
	}
	return out;
}

bool alike(const Item& a, const Item& b) {
	return !a.egg && !b.egg && a.family == b.family && a.genus == b.genus && a.species == b.species && a.name == b.name && a.from == b.from;
}

const std::vector<Item>& items() {
	return s_items;
}

std::vector<Set>& sets() {
	return s_sets;
}

std::string refusal(Agent* a) {
	if (!a || a->isDying() || engine.version != 2)
		return "There is nothing in the hand to put in.";
	if (a->family == 4)
		return "Creatures can't go in the bag.";
	const std::type_info& t = typeid(*a);
	if (t == typeid(Vehicle) || t == typeid(Lift) || t == typeid(CallButton) || ObjectLocks::kindOf(a) != ObjectLocks::Kind::NONE)
		return "Lifts, doors, and vehicles can't go in the bag.";
	if (a->family == 1 || a->scenery || HandMovable::stationary(a))
		return "Scenery and fixed machines can't go in the bag.";
	if (t != typeid(SimpleAgent) && t != typeid(CompoundAgent))
		return "That can't go in the bag.";
	return "";
}

bool put(Agent* a, const std::string& name, std::string& why) {
	why = refusal(a);
	if (!why.empty())
		return false;
	Item i = read(name, WorldSave::objectRecord(a));
	if (i.pics.empty()) {
		why = "That can't go in the bag.";
		return false;
	}
	s_items.push_back(i);
	a->kill();
	if (s_items.size() >= 20)
		Achievements::note("bigger_on_the_inside");
	return true;
}

Agent* take(size_t i, std::string& why) {
	PointerAgent* hand = world.hand();
	if (i >= s_items.size() || !hand)
		return nullptr;
	if (hand->carrying) {
		why = "The hand is already holding something.";
		return nullptr;
	}
	Agent* a = make(s_items[i], hand->x, hand->y, why);
	if (!a)
		return nullptr;
	s_items.erase(s_items.begin() + (long)i);
	((Agent*)hand)->addCarried(AgentRef(a));
	return a;
}

Agent* takeTo(size_t i, float x, float y, std::string& why) {
	if (i >= s_items.size())
		return nullptr;
	Agent* a = make(s_items[i], x, y, why);
	if (!a)
		return nullptr;
	s_items.erase(s_items.begin() + (long)i);
	SettleWhereLetGo(a);
	a->velx = a->vely = 0;
	a->falling = true; // (to the floor below, if it falls at all)
	return a;
}

bool duplicate(size_t i, std::string& why) {
	if (i >= s_items.size())
		return false;
	Item copy;
	if (!copyOf(s_items[i], copy, why))
		return false;
	if (copy.egg)
		Achievements::note("seeing_double");
	s_items.insert(s_items.begin() + (long)i + 1, copy);
	return true;
}

bool sibling(size_t i, std::string& why) {
	if (i >= s_items.size() || !s_items[i].egg)
		return false;
	const Item& egg = s_items[i];
	const std::string name = egg.genome.empty() ? std::string() : siblingGenome(egg.genome, why);
	if (name.empty()) {
		if (why.empty())
			why = "Nobody knows who its parents are.";
		return false;
	}
	// (its own genes, and nothing of what waited for the other's hatching)
	std::string bare;
	std::istringstream in(egg.record);
	for (std::string l; std::getline(in, l);)
		if (l.rfind("unborn ", 0) != 0)
			bare += l + "\n";
	s_items.insert(s_items.begin() + (long)i + 1, read(egg.name, renamed(bare, egg.genome, name) + WorldSave::unbornLines(name)));
	return true;
}

void throwAway(size_t i) {
	if (i < s_items.size())
		s_items.erase(s_items.begin() + (long)i);
}

int pour(std::vector<size_t> which, float x, float y, std::string& why) {
	which = orAll(std::move(which));
	int out = 0;
	// side by side, the middle one at the place, no wider than a view
	const float step = which.size() > 1 ? std::min(34.0f, 640.0f / (float)which.size()) : 0.0f;
	const float from = x - step * (float)(which.size() - 1) / 2.0f;
	for (size_t k = which.size(); k-- > 0;) // (from the last, so the numbers before it stand)
		if (takeTo(which[k], from + step * (float)k, y, why))
			out++;
	return out;
}

bool pack(const std::string& name, const std::vector<size_t>& which, std::string& why) {
	Set s;
	s.name = name;
	for (size_t i : orAll(which)) {
		Item copy;
		if (!copyOf(s_items[i], copy, why))
			return false;
		s.items.push_back(copy);
	}
	if (s.items.empty()) {
		why = "There is nothing in the bag to pack.";
		return false;
	}
	s_sets.push_back(s);
	return true;
}

bool unpack(size_t set, std::string& why) {
	if (set >= s_sets.size())
		return false;
	std::vector<Item> copies;
	for (auto& i : s_sets[set].items) {
		Item copy;
		if (!copyOf(i, copy, why))
			return false;
		copies.push_back(copy);
	}
	s_items.insert(s_items.end(), copies.begin(), copies.end());
	return true;
}

// The file: "batch ID WORLD", "item NAME<tab>RECORD" lines, and "script
// ADD-ON<tab>SCRIPT" lines for the add-ons the items came from. Added to the
// end of one already waiting there; a batch is taken in once (bag-batch
// lines in the save it went into).
bool send(std::vector<size_t> which, const fs::path& worlddir, std::string& why) {
	which = orAll(std::move(which));
	std::error_code ec;
	if (which.empty() || !fs::is_directory(worlddir, ec) || fs::equivalent(worlddir, engine.currentworlddir, ec)) {
		why = "It couldn't be sent there.";
		return false;
	}
	std::ostringstream out;
	out << "batch " << rand_int32(1, 2000000000) << " " << engine.currentworlddir.filename().string() << "\n";
	std::set<std::string> addOns;
	for (size_t i : which) {
		out << "item " << line(s_items[i]) << "\n";
		if (!s_items[i].from.empty() && addOns.insert(s_items[i].from).second)
			if (auto sc = world.injectedScripts.find(s_items[i].from); sc != world.injectedScripts.end())
				for (auto& script : sc->second)
					out << "script " << escaped(s_items[i].from) << "\t" << escaped(script) << "\n";
	}
	std::ofstream f(incoming(worlddir), std::ios::binary | std::ios::app);
	f << out.str();
	f.close();
	if (!f) {
		why = "It couldn't be sent there.";
		return false;
	}
	drop(which);
	Achievements::note("forwarding_address");
	return true;
}

void takeDeliveries() {
	s_delivered = 0;
	if (engine.version != 2 || engine.currentworlddir.empty())
		return;
	const fs::path file = incoming(engine.currentworlddir);
	std::error_code ec;
	if (!fs::exists(file, ec))
		return;
	std::ifstream in(file, std::ios::binary);
	bool fresh = false, any = false;
	for (std::string l; std::getline(in, l);) {
		std::istringstream w(l);
		std::string key;
		w >> key;
		if (key == "batch") {
			std::string id;
			w >> id;
			fresh = !id.empty() && s_batches.insert(id).second;
			any = any || fresh;
		} else if (key == "item" && fresh) {
			Item i;
			if (fromLine(rest(w), i)) {
				s_items.push_back(i);
				s_delivered++;
			}
		} else if (key == "script" && fresh) {
			const std::string t = rest(w);
			if (const size_t tab = t.find('\t'); tab != std::string::npos) {
				const std::string from = plain(t.substr(0, tab));
				if (std::find(world.injectedCobs.begin(), world.injectedCobs.end(), from) == world.injectedCobs.end())
					world.injectedScripts[from].push_back(plain(t.substr(tab + 1)));
			}
		}
	}
	in.close();
	if (!any) // (all of it is in the save already: done with)
		fs::remove(file, ec);
	// (their add-ons' scripts, now, so the world's save keeps them)
	for (auto& i : s_items)
		if (std::string why; !addOnHere(i.from, why))
			fmt::print("* Bag: {}: {}\n", i.name, why);
	if (s_delivered)
		fmt::print("* Bag: {} thing(s) came from another world\n", s_delivered);
}

int delivered() {
	return std::exchange(s_delivered, 0);
}

void reset() {
	s_items.clear();
	s_sets.clear();
	s_batches.clear();
	s_delivered = 0;
}

// bag-item NAME<tab>RECORD; bag-set NAME, then bag-set-item lines for the
// things in it; bag-batch ID
void save(std::ostream& out) {
	for (auto& i : s_items)
		out << "bag-item " << line(i) << "\n";
	for (auto& s : s_sets) {
		out << "bag-set " << escaped(s.name) << "\n";
		for (auto& i : s.items)
			out << "bag-set-item " << line(i) << "\n";
	}
	for (auto& b : s_batches)
		out << "bag-batch " << b << "\n";
}

void readLine(const std::string& key, std::istringstream& l) {
	const std::string t = rest(l);
	Item i;
	if (key == "bag-item" && fromLine(t, i))
		s_items.push_back(i);
	else if (key == "bag-set")
		s_sets.push_back({plain(t), {}});
	else if (key == "bag-set-item" && !s_sets.empty() && fromLine(t, i))
		s_sets.back().items.push_back(i);
	else if (key == "bag-batch")
		s_batches.insert(t);
}

} // namespace Bag
