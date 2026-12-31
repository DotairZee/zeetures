/*
 *  Quirks.cpp
 *  openc2e
 *
 *  Quirks as genes, and what teaches them: see Quirks.h. (What a creature
 *  does about them: QuirkWishes.cpp.)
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

#include "creatures/Quirks.h"

#include "Engine.h"
#include "World.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/BreedTraits.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fmt/core.h>
#include <map>
#include <ostream>
#include <set>

namespace Quirks {

namespace {

struct Info {
	const char *key, *name, *says;
	Origin origin;
	bool fear;
	int kinds; // a bit for each that can show it: norns 1, grendels 2, ettins 4
	const char* since; // what taught it, for the Health Kit
};
const Info INFO[QUIRKS] = {
	{"ball-mad", "Ball-mad", "Seeks out tennis balls and bouncy balls, and plays with them most.", PARTLY, false, 7, ""},
	{"true-toy", "One true toy", "Has a favourite toy, and keeps going back to it.", LEARNED, false, 7, "Since they played with it so much as a child"},
	{"fetches", "Fetches", "Carries a ball to the hand, and drops it there.", CHANCE, false, 7, ""},
	{"musical", "Musical", "Plays instruments more than anything.", FAMILY, false, 7, ""},
	{"audience", "Good audience", "Goes to listen when someone else plays.", CHANCE, false, 7, ""},
	{"dog-walker", "Dog walker", "Attached to the toy dog, and follows it about.", CHANCE, false, 7, ""},
	{"spinner", "Spinner", "Sets a spinning top going, then watches it.", PARTLY, false, 7, ""},
	{"boxer", "Boxer", "Takes their anger out on the punch bag.", LEARNED, false, 7, "Since the punch bag calmed them down, time after time"},
	{"toy-jealous", "Jealous of toys", "Cross when another takes the toy they were using.", PARTLY, false, 7, ""},
	{"generous", "Generous", "Picks up what they like best, and gives it to someone else.", PARTLY, false, 7, ""},
	{"sweet-tooth", "Sweet tooth", "Honey first, always.", FAMILY, false, 7, ""},
	{"cheese-fiend", "Cheese fiend", "Will cross a room for cheese.", FAMILY, false, 7, ""},
	{"picky", "Picky", "Has one food they will not touch until they are very hungry.", FAMILY, false, 7, ""},
	{"adventurous", "Adventurous eater", "Tries whatever food they have eaten least.", FAMILY, false, 7, ""},
	{"picnicker", "Picnicker", "Carries food outdoors before eating it.", CHANCE, false, 7, ""},
	{"midnight-snacker", "Midnight snacker", "Gets up in the night for a bite.", FAMILY, false, 7, ""},
	{"sun-seeker", "Sun-seeker", "Basks outdoors on sunny days.", FAMILY, false, 7, ""},
	{"rain-lover", "Rain-lover", "Goes out into the rain when others go in.", CHANCE, false, 7, ""},
	{"storm-watcher", "Storm-watcher", "Finds a high place outdoors when a storm comes.", CHANCE, false, 7, ""},
	{"water-baby", "Water baby", "Drawn to the water, to paddle at its edge.", FAMILY, false, 7, ""},
	{"hates-wet", "Hates wet feet", "Keeps well away from water.", LEARNED, true, 7, "Since they nearly drowned"},
	{"homebody", "Homebody", "Goes back to the same spot every night.", LEARNED, false, 7, "Since a safe, well-fed childhood there"},
	{"wanderer", "Wanderer", "Never stays long in the same place.", PARTLY, false, 7, ""},
	{"heights", "Loves heights", "Likes the highest ground they can reach.", PARTLY, false, 7, ""},
	{"burrower", "Burrower", "Likes caves and the dark.", FAMILY, false, 7, ""},
	{"lift-rider", "Lift rider", "Works lifts for the fun of it.", CHANCE, false, 7, ""},
	{"sailor", "Sailor", "Loves boats, balloons, and submarines.", LEARNED, false, 7, "Since several good trips"},
	{"stargazer", "Stargazer", "Sits outside on clear nights.", PARTLY, false, 7, ""},
	{"shadow", "Shadow", "Follows one friend about.", LEARNED, false, 7, "Since that friend comforted them, again and again"},
	{"matchmaker", "Matchmaker", "Takes one lonely creature by the hand to meet another.", LEARNED, false, 7, "Since they were lonely for so long, and then were not"},
	{"greeter", "Greeter", "Goes to meet each new hatchling, and says hello.", PARTLY, false, 7, ""},
	{"gossip", "Gossip", "Seeks out company to talk to, about anything.", PARTLY, false, 7, ""},
	{"copycat", "Copycat", "Does whatever the nearest creature is doing.", CHANCE, false, 7, ""},
	{"prankster", "Prankster", "Tickles the sleeping, then runs away.", PARTLY, false, 7, ""},
	{"peacemaker", "Peacemaker", "Steps between two who are fighting.", LEARNED, false, 7, "Since they grew up around fights"},
	{"hand-holder", "Hand-holder", "Takes a friend by the hand far more often than most.", PARTLY, false, 7, ""},
	{"hands-pet", "Pet of the hand", "Comes to the hand whenever it is near and still.", LEARNED, false, 7, "Since the hand tickled them so often when small"},
	{"mourner", "Mourner", "Goes back to the place where someone they loved died.", LEARNED, false, 7, "Since someone they loved died there"},
	{"chatterbox", "Chatterbox", "Talks to themself all day.", PARTLY, false, 7, ""},
	{"quiet-one", "Quiet one", "Hardly speaks, even when they know the words.", PARTLY, false, 7, ""},
	{"early-riser", "Early riser", "Up at first light.", FAMILY, false, 7, ""},
	{"sleepyhead", "Sleepyhead", "Naps in the middle of the day.", FAMILY, false, 7, ""},
	{"tidy", "Tidy", "Carries stray things back to where they came from.", CHANCE, false, 7, ""},
	{"collector", "Collector", "Gathers one kind of thing in one place.", PARTLY, false, 7, ""},
	{"button-pusher", "Button-pusher", "Cannot pass a button without pressing it.", PARTLY, false, 7, ""},
	{"night-light", "Night light", "Goes to where there is light before the night.", CHANCE, false, 7, ""},
	{"dancer", "Dancer", "Dances to music, and when happy.", PARTLY, false, 7, ""},
	{"sleepwalker", "Sleepwalker", "Now and then walks in their sleep.", FAMILY, false, 7, ""},
	{"gardener", "Gardener", "Carries seeds to open ground.", LEARNED, false, 7, "Since many good meals from plants"},
	{"bug-watcher", "Bug-watcher", "Follows butterflies and other small flying things.", CHANCE, false, 7, ""},
	{"fish-watcher", "Fish-watcher", "Sits by the water and looks in at the fish.", CHANCE, false, 7, ""},
	{"flower-sniffer", "Flower-sniffer", "Stops at flowers, and is happier for it.", PARTLY, false, 7, ""},
	{"fears-thunder", "Afraid of thunder", "Hides under cover when there is a thunderstorm.", LEARNED, true, 7, "Since lightning struck, close by"},
	{"fears-dark", "Afraid of the dark", "Wants light and company at night.", LEARNED, true, 7, "Since they were hurt or frightened in the night"},
	{"fears-heights", "Afraid of heights", "Keeps back from ledges, and off high places.", LEARNED, true, 7, "Since a bad fall"},
	{"bee-shy", "Bee-shy", "Runs from bees and anything else that stings.", LEARNED, true, 7, "Since they were stung"},
	{"show-off", "Show-off", "Carries a prize to where others can see it.", PARTLY, false, 2, ""},
	{"gentle", "Gentle giant", "Never hits a norn, and keeps near one they like.", LEARNED, false, 2, "Since a norn was kind to them when they were young"},
	{"tinkerer", "Tinkerer", "Takes every machine as a personal challenge.", FAMILY, false, 4, ""},
	{"decorator", "Decorator", "Sets toys and gadgets out in a row.", FAMILY, false, 4, ""},
	{"racer", "Racer", "Loves the toy car.", FAMILY, false, 7, ""},
	{"easily-bored", "Easily bored", "Soon tired of anything they have done before.", PARTLY, false, 7, ""},
	{"root-lover", "Root-lover", "Carrots and potatoes over anything else.", FAMILY, false, 7, ""},
	{"nut-cracker", "Nut-cracker", "Goes after nuts and acorns.", PARTLY, false, 7, ""},
	{"big-appetite", "Big appetite", "Eats sooner than most, and more.", FAMILY, false, 7, ""},
	{"light-eater", "Light eater", "Waits longer than most before eating.", FAMILY, false, 7, ""},
	{"comfort-eater", "Comfort eater", "Eats when lonely, bored, or frightened.", LEARNED, false, 7, "Since food made hard times easier"},
	{"snow-lover", "Snow-lover", "Goes out to play in the snow.", CHANCE, false, 7, ""},
	{"wind-chaser", "Wind-chaser", "Goes out when it blows hard.", CHANCE, false, 7, ""},
	{"night-owl", "Night owl", "Wide awake long after dark.", FAMILY, false, 7, ""},
	{"cosy", "Cosy", "Finds the warmest spot about.", FAMILY, false, 7, ""},
	{"cool-seeker", "Cool-seeker", "Finds the coolest spot about.", FAMILY, false, 7, ""},
	{"machine-gazer", "Machine-gazer", "Stands and watches machines.", CHANCE, false, 7, ""},
	{"garden-lover", "Garden-lover", "Happiest among plants.", PARTLY, false, 7, ""},
	{"beachcomber", "Beachcomber", "Wanders the shores.", CHANCE, false, 7, ""},
	{"gatekeeper", "Gatekeeper", "Waits about by lifts, as if to see who comes.", CHANCE, false, 7, ""},
	{"baby-lover", "Baby-lover", "Fusses over babies and small children, whoever they belong to.", PARTLY, false, 7, ""},
	{"elders-friend", "Elder's friend", "Keeps the old company.", PARTLY, false, 7, ""},
	{"cuddler", "Cuddler", "Tickles their friends, often.", PARTLY, false, 7, ""},
	{"grudge", "Holds a grudge", "Never forgives the one who hurt them, and keeps away.", LEARNED, false, 7, "Since one creature hurt them more than once"},
	{"loyal", "Loyal", "Their friendships hardly fade, however long apart.", FAMILY, false, 7, ""},
	{"fickle", "Fickle", "Soon forgets friends who are away.", FAMILY, false, 7, ""},
	{"teacher", "Teacher", "Says words to the young.", PARTLY, false, 7, ""},
	{"caretaker", "Caretaker", "Looks after the young, the old, the ill, the hurt, and the pregnant, and brings them what they need.", FAMILY, false, 7, ""},
	{"bodyguard", "Bodyguard", "Stays near a friend, and stands up for them.", LEARNED, false, 7, "Since they saw a friend hurt"},
	{"romantic", "Romantic", "Seeks out their mate, just to be near.", PARTLY, false, 7, ""},
	{"bashful", "Bashful", "Backs away from strangers.", PARTLY, false, 7, ""},
	{"goodnight", "Says goodnight", "Goes to someone before bed, to say so.", CHANCE, false, 7, ""},
	{"grumbler", "Grumbler", "Grumbles about nothing much.", PARTLY, false, 7, ""},
	{"cheerful", "Cheerful", "Bright and glad, and says so.", PARTLY, false, 7, ""},
	{"fidget", "Fidget", "Cannot keep still.", FAMILY, false, 7, ""},
	{"daydreamer", "Daydreamer", "Stops, and stares at nothing for a while.", FAMILY, false, 7, ""},
	{"heavy-sleeper", "Heavy sleeper", "Sleeps longer than most.", FAMILY, false, 7, ""},
	{"light-sleeper", "Light sleeper", "Wakes if anyone comes near.", FAMILY, false, 7, ""},
	{"bookworm", "Bookworm", "Loves the learning machines.", PARTLY, false, 7, ""},
	{"superstitious", "Superstitious", "Keeps doing what they did just before something good happened.", LEARNED, false, 7, "Since the day it seemed to bring them luck"},
	{"pet-keeper", "Pet-keeper", "Has one small animal they look after.", LEARNED, false, 7, "Since it kept them company"},
	{"hand-shy", "Hand-shy", "Keeps away from the hand.", LEARNED, true, 7, "Since the hand slapped them too often"},
	{"fears-lifts", "Afraid of lifts", "Will not work a lift if they can help it.", LEARNED, true, 7, "Since they were hurt or frightened in one"},
	{"clingy", "Clingy", "Never wants to be alone.", LEARNED, false, 7, "Since a lonely childhood"},
};
const std::pair<int, int> OPPOSITES[] = {{WATER_BABY, HATES_WET}, {HOMEBODY, WANDERER}, {HEIGHTS, FEARS_HEIGHTS}, {CHATTERBOX, QUIET_ONE}, {EARLY_RISER, SLEEPYHEAD}, {EARLY_RISER, NIGHT_OWL}, {TOY_JEALOUS, GENEROUS}, {BIG_APPETITE, LIGHT_EATER}, {COSY, COOL_SEEKER}, {LOYAL, FICKLE}, {HEAVY_SLEEPER, LIGHT_SLEEPER}, {GRUMBLER, CHEERFUL}, {HANDS_PET, HAND_SHY}, {LIFT_RIDER, FEARS_LIFTS}, {RAIN_LOVER, FEARS_THUNDER}};

using Copies = std::array<uint8_t, 2>; // the mother's, the father's
constexpr int LOCI = 3; // genes to a PARTLY quirk
using Loci = std::array<std::array<float, 2>, LOCI>; // each copy N(0, 1) among all creatures

// (a liability with a threshold, as the inheritance of conditions of many
// genes is modelled: these two give two such parents 37% of their young with
// it, one 12%, neither 2.5%; simulated 2026-12-30)
constexpr float PARTLY_H2 = 0.7f;
constexpr float PARTLY_OVER = 1.88f; // the threshold: 1 in 33 of founders
constexpr float FAMILY_COPY = 0.0085f; // of a founder's copies: about 1 in 60 has each
constexpr float ANY_CHANCE = 0.35f; // of having one of the CHANCE kind
constexpr float FAMILY_MUTATION = 0.0005f; // a copy
constexpr float FEAR_PASSED = 0.1f; // to a baby, from a parent
constexpr float SHOWS_FROM = 0.25f; // a strength below this does not show (an eased fear)
constexpr float HALF_FORGOTTEN = 18000; // ticks (half an hour) in which half of what has not yet taught it a quirk fades

enum Cause { INBORN, ECHO, LIFE, CRYOLAB, BREED };
const char* const CAUSES[] = {"inborn", "echo", "life", "cryolab", "breed"};
struct Written {
	float strength = 1;
	Cause cause = INBORN;
	std::string who; // INBORN: "m", "d", "md": which parents showed it; ECHO: "m" or "d"
	std::string tie; // the toy, the friend, the place
	unsigned int tick = 0; // when
};
struct Progress {
	float v = 0;
	unsigned int tick = 0;
	std::string tie;
};
struct Genes {
	std::array<Copies, QUIRKS> copies{}; // a gene for it outright
	std::map<int, Loci> loci; // the PARTLY ones
	std::map<int, Written> written; // what has come of its genes, chance, and life
	std::map<int, Progress> progress; // what is still being learned
	bool founder = true;
};
std::map<std::string, Genes> s_genes; // by moniker
std::map<std::string, Genes> s_unborn; // by the child's genome name

uint32_t hashOf(const std::string& s) { // (as Nature.cpp's: the same on every system)
	uint32_t h = 2166136261u;
	for (unsigned char c : s)
		h = (h ^ c) * 16777619u;
	h ^= h >> 16, h *= 0x7feb352du;
	h ^= h >> 15, h *= 0x846ca68bu;
	return h ^ h >> 16;
}
struct Chance {
	uint32_t s;
	explicit Chance(const std::string& words)
		: s(hashOf(words) | 1u) {}
	float even() {
		s ^= s << 13, s ^= s >> 17, s ^= s << 5;
		return (float)((s >> 8) / 16777216.0);
	}
	float normal() {
		const float u = std::max(1e-7f, even()), v = even();
		return std::sqrt(-2.0f * std::log(u)) * std::cos(6.2831853f * v);
	}
};

oldCreature* livingOne(const std::string& moniker) {
	if (moniker.empty() || !world.history || !world.history->hasMoniker(moniker))
		return nullptr;
	auto* a = dynamic_cast<CreatureAgent*>(world.history->getMoniker(moniker).owner.lock().get());
	return a ? dynamic_cast<oldCreature*>(a->getCreature()) : nullptr;
}
// its kind, 1-3 as an agent's genus (a norn's if it is not known)
int genusOf(const std::string& moniker) {
	if (oldCreature* c = livingOne(moniker))
		if (Agent* a = c->getAgent())
			return (int)a->genus;
	if (world.history && world.history->hasMoniker(moniker))
		if (const int g = (int)world.history->getMoniker(moniker).genus; g >= 1 && g <= 4)
			return g;
	return 1;
}
std::string monikerOf(oldCreature* c) {
	return c && world.history ? world.history->findMoniker(c->getGenome()) : std::string();
}

bool never(const Genes& g, int q) {
	return g.copies[q][0] == NEVER && g.copies[q][1] == NEVER;
}

// what a creature's genes and its luck give it
void grow(Genes& g, const std::string& words, const std::map<int, std::string>& parents) {
	Chance luck(words + "/quirk-luck");
	for (int q = 0; q < QUIRKS; q++)
		if (INFO[q].origin == PARTLY) {
			const float l = luck.normal(), s = 0.6f + 0.4f * luck.even();
			float sum = 0;
			for (auto& p : g.loci[q])
				sum += p[0] + p[1];
			const float z = std::sqrt(PARTLY_H2) * sum / std::sqrt(2.0f * LOCI) + std::sqrt(1.0f - PARTLY_H2) * l;
			if (z > PARTLY_OVER && !never(g, q)) {
				const auto it = parents.find(q);
				g.written[q] = {s, INBORN, it == parents.end() ? std::string() : it->second, "", 0};
			}
		}
	std::vector<int> kinds;
	for (int q = 0; q < QUIRKS; q++)
		if (INFO[q].origin == CHANCE)
			kinds.push_back(q);
	const float any = luck.even(), which = luck.even(), strong = luck.even();
	if (any < ANY_CHANCE)
		if (const int q = kinds[std::min(kinds.size() - 1, (size_t)(which * kinds.size()))]; !never(g, q))
			g.written[q] = {0.6f + 0.4f * strong, INBORN, "", "", 0};
}

Genes founderGenes(const std::string& moniker, const BreedTraits::Traits* breed) {
	Genes g;
	Chance chance(moniker + "/quirks");
	for (int q = 0; q < QUIRKS; q++) {
		if (INFO[q].origin == PARTLY)
			for (auto& p : g.loci[q])
				p[0] = chance.normal(), p[1] = chance.normal();
		else if (INFO[q].origin == FAMILY)
			for (auto& c : g.copies[q])
				c = chance.even() < FAMILY_COPY ? SHOWS : NONE;
	}
	if (breed) {
		Chance of(moniker + "/breed-quirks");
		for (auto& [k, how] : breed->quirks) {
			const int q = fromKey(k);
			if (q < 0)
				continue;
			// (half such founders have it: a copy each, 0.293 likely)
			const bool some[2] = {of.even() < 0.293f, of.even() < 0.293f};
			for (int i = 0; i < 2; i++)
				g.copies[q][i] = how == BreedTraits::QUIRK_ALWAYS ? SHOWS : how == BreedTraits::QUIRK_NEVER ? NEVER : how == BreedTraits::QUIRK_EASILY ? EASILY : some[i] ? SHOWS : NONE;
			if (how != BreedTraits::QUIRK_ALWAYS)
				for (auto& p : g.loci[q]) // (what is the breed's is as the author set it, not by the many genes too)
					p = {-1, -1};
			if (INFO[q].origin != PARTLY)
				g.loci.erase(q);
		}
	}
	grow(g, moniker, {});
	if (breed)
		for (auto& [k, how] : breed->quirks)
			if (const int q = fromKey(k); q >= 0 && how != BreedTraits::QUIRK_EASILY)
				g.written.erase(q);
	return g;
}

Genes& genesOf(const std::string& moniker) {
	auto it = s_genes.find(moniker);
	if (it != s_genes.end())
		return it->second;
	oldCreature* c = livingOne(moniker);
	return s_genes[moniker] = founderGenes(moniker, c ? BreedTraits::of(c) : nullptr);
}

// what a gene outright gives, 0-1
float byCopies(const Copies& c) {
	const bool a = c[0] == SHOWS, b = c[1] == SHOWS;
	if (a || b)
		return a && b ? 1.0f : 0.75f;
	return c[0] == HIDDEN && c[1] == HIDDEN ? 0.9f : 0.0f;
}
float strengthOf(const Genes& g, int q) {
	float s = byCopies(g.copies[q]);
	if (auto it = g.written.find(q); it != g.written.end())
		s = std::max(s, it->second.strength);
	return s;
}
bool learnedNow(const Genes& g, int q) {
	auto it = g.written.find(q);
	return it != g.written.end() && it->second.cause == LIFE;
}

unsigned int givenAt(const Genes& g, int q) {
	auto it = g.written.find(q);
	return it != g.written.end() && it->second.cause == CRYOLAB ? it->second.tick + 1 : 0;
}

// what shows, strongest first; the rest that is written in `rest`
std::vector<std::pair<int, float>> pick(const Genes& g, int genus, std::vector<int>* rest = nullptr) {
	std::vector<std::pair<int, float>> all, out;
	for (int q = 0; q < QUIRKS; q++) {
		const float s = strengthOf(g, q);
		if (s >= SHOWS_FROM && fits(q, genus))
			all.push_back({q, s});
		else if (rest && (s > 0 || g.copies[q][0] == SHOWS || g.copies[q][1] == SHOWS || g.copies[q][0] == HIDDEN || g.copies[q][1] == HIDDEN))
			rest->push_back(q);
	}
	std::stable_sort(all.begin(), all.end(), [&](auto& a, auto& b) {
		// (what the Cryolab gave first, the last given before the others; then
		// what life taught)
		const unsigned int ga = givenAt(g, a.first), gb = givenAt(g, b.first);
		const bool la = learnedNow(g, a.first), lb = learnedNow(g, b.first);
		return ga != gb ? ga > gb : la != lb ? la : a.second > b.second;
	});
	for (auto& a : all)
		if ((int)out.size() < MOST_SHOWN && std::none_of(out.begin(), out.end(), [&](auto& o) { return opposites(o.first, a.first); }))
			out.push_back(a);
		else if (rest)
			rest->push_back(a.first);
	return out;
}

std::string fromWhere(const Genes& g, int q) {
	auto it = g.written.find(q);
	const Copies& c = g.copies[q];
	const bool m = c[0] == SHOWS || c[0] == HIDDEN, d = c[1] == SHOWS || c[1] == HIDDEN;
	if (it != g.written.end() && it->second.cause == LIFE)
		return INFO[q].since;
	if (it != g.written.end() && it->second.cause == CRYOLAB)
		return "Given in the Cryolab";
	if (it != g.written.end() && it->second.cause == ECHO)
		return it->second.who == "d" ? "An echo of their father's" : "An echo of their mother's";
	if (g.founder)
		return "Born with it";
	if (m || d)
		return m && d ? "From both parents" : m ? "From their mother" : "From their father";
	if (it != g.written.end() && !it->second.who.empty())
		return it->second.who == "md" ? "Runs in both their parents" : it->second.who == "m" ? "Takes after their mother" : "Takes after their father";
	return "Born with it";
}

const char* const LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string lettersOf(const Loci& l) { // (-4 to 4 in 64 steps, a letter each)
	std::string s;
	for (auto& p : l)
		for (float v : p)
			s += LETTERS[std::clamp((int)std::lround((v + 4.0f) * 8.0f), 0, 63)];
	return s;
}
bool lociOf(const std::string& s, Loci& l) {
	if (s.size() != 2 * LOCI)
		return false;
	for (size_t i = 0; i < s.size(); i++) {
		const char* a = std::strchr(LETTERS, s[i]);
		if (!a || !*a)
			return false;
		l[i / 2][i % 2] = (float)(a - LETTERS) / 8.0f - 4.0f;
	}
	return true;
}
std::string dash(const std::string& s) {
	return s.empty() ? "-" : s;
}
std::string undash(const std::string& s) {
	return s == "-" ? "" : s;
}

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_QUIRKS") != nullptr;
	return w;
}

void forget(const std::string& moniker) { // (what it shows is worked out again)
	if (oldCreature* c = livingOne(moniker))
		c->quirksRead = 0;
}

int s_on = -1; // (-1: not read yet)

} // namespace

const char* key(int q) { return q >= 0 && q < QUIRKS ? INFO[q].key : ""; }
const char* name(int q) { return q >= 0 && q < QUIRKS ? INFO[q].name : ""; }
const char* says(int q) { return q >= 0 && q < QUIRKS ? INFO[q].says : ""; }
Origin origin(int q) { return q >= 0 && q < QUIRKS ? INFO[q].origin : CHANCE; }
bool isFear(int q) { return q >= 0 && q < QUIRKS && INFO[q].fear; }
bool fits(int q, int genus) { return q >= 0 && q < QUIRKS && (genus < 1 || genus > 3 || (INFO[q].kinds >> (genus - 1) & 1)); }
const char* originName(Origin o) {
	return o == FAMILY ? "Runs in the family" : o == PARTLY ? "Partly inherited" : o == CHANCE ? "Pure chance" : "Learned from life";
}
int fromKey(const std::string& k) {
	static const std::map<std::string, int> all = [] {
		std::map<std::string, int> m;
		for (int q = 0; q < QUIRKS; q++)
			m[INFO[q].key] = q;
		return m;
	}();
	auto it = all.find(k);
	return it == all.end() ? -1 : it->second;
}
bool opposites(int a, int b) {
	for (auto& o : OPPOSITES)
		if ((o.first == a && o.second == b) || (o.first == b && o.second == a))
			return true;
	return false;
}

bool on() {
	static const bool off = devenv("OPENC2E_NO_QUIRKS") != nullptr; // (to compare)
	if (s_on < 0)
		s_on = readPlayerSetting("quirks") != "0"; // (on unless unticked)
	return !off && engine.version == 2 && s_on;
}
void setOn(bool o) {
	writePlayerSetting("quirks", o ? "1" : "0");
	s_on = o;
	for (auto& [m, g] : s_genes)
		forget(m);
}

float strength(oldCreature* c, int q) {
	if (!c || q < 0 || q >= QUIRKS || engine.version != 2)
		return 0;
	static_assert(QUIRKS <= std::tuple_size_v<decltype(c->quirks)>);
	if (c->quirksRead == 0 || world.tickcount - (c->quirksRead - 1) >= 100) {
		const std::string mon = monikerOf(c);
		c->quirks.fill(0);
		c->quirksShown.clear();
		if (mon.empty())
			return 0;
		c->quirksRead = world.tickcount + 1;
		if (on())
			for (auto& [w, s] : pick(genesOf(mon), c->getAgent() ? (int)c->getAgent()->genus : 1)) {
				c->quirks[w] = (uint8_t)std::clamp((int)std::lround(s * 255), 1, 255);
				c->quirksShown.push_back((uint8_t)w);
			}
	}
	return c->quirks[q] / 255.0f;
}

std::vector<Shown> shown(const std::string& moniker) {
	std::vector<Shown> out;
	if (moniker.empty())
		return out;
	const Genes& g = genesOf(moniker);
	for (auto& [q, s] : pick(g, genusOf(moniker)))
		out.push_back({q, s, fromWhere(g, q)});
	return out;
}

std::vector<Shown> unseen(const std::string& moniker) {
	std::vector<Shown> out;
	if (moniker.empty())
		return out;
	const Genes& g = genesOf(moniker);
	std::vector<int> rest;
	pick(g, genusOf(moniker), &rest);
	for (int q : rest)
		out.push_back({q, strengthOf(g, q), fromWhere(g, q)});
	return out;
}

std::string about(const std::string& moniker, int q) {
	auto it = s_genes.find(moniker);
	if (it == s_genes.end())
		return "";
	auto w = it->second.written.find(q);
	return w == it->second.written.end() ? "" : w->second.tie;
}

void setAbout(const std::string& moniker, int q, const std::string& tie) {
	Genes& g = genesOf(moniker);
	auto it = g.written.find(q);
	if (it == g.written.end()) // (from a gene outright: noted beside it)
		it = g.written.insert({q, Written{byCopies(g.copies[q]), INBORN, "", "", 0}}).first;
	it->second.tie = tie;
}

std::string learning(const std::string& moniker, int q) {
	const Genes& g = genesOf(moniker);
	auto it = g.progress.find(q);
	return it == g.progress.end() ? "" : it->second.tie;
}

bool written(const std::string& moniker, int q) {
	return q >= 0 && q < QUIRKS && !moniker.empty() && strengthOf(genesOf(moniker), q) > 0;
}

void founder(const std::string& moniker, const BreedTraits::Traits* breed) {
	s_genes[moniker] = founderGenes(moniker, breed);
}

void inherit(const std::string& child, const std::string& mum, const std::string& dad, bool remade) {
	if (child.empty())
		return;
	if (remade && !mum.empty()) { // (the same creature, all it was)
		const Genes g = genesOf(mum);
		s_unborn[child] = g;
		return;
	}
	const Genes m = mum.empty() ? founderGenes(child + "/mum", nullptr) : genesOf(mum),
				d = dad.empty() ? founderGenes(child + "/dad", nullptr) : genesOf(dad);
	Genes g;
	g.founder = false;
	std::map<int, std::string> parents;
	for (int q = 0; q < QUIRKS; q++) {
		g.copies[q] = {m.copies[q][rand_bool() ? 1 : 0], d.copies[q][rand_bool() ? 1 : 0]};
		if (INFO[q].origin == FAMILY)
			for (auto& c : g.copies[q])
				if (rand_float(0, 1) < FAMILY_MUTATION)
					c = c == NONE ? SHOWS : NONE;
		if (INFO[q].origin == PARTLY) {
			Loci& l = g.loci[q];
			const Loci none{};
			const auto ml = m.loci.find(q), dl = d.loci.find(q);
			for (int k = 0; k < LOCI; k++)
				l[k] = {(ml == m.loci.end() ? none : ml->second)[k][rand_bool() ? 1 : 0], (dl == d.loci.end() ? none : dl->second)[k][rand_bool() ? 1 : 0]};
			std::string who;
			if (strengthOf(m, q) > 0)
				who += "m";
			if (strengthOf(d, q) > 0)
				who += "d";
			if (!who.empty())
				parents[q] = who;
		}
	}
	grow(g, child, parents);
	// a parent's fear, now and then: fainter, and no further than this one
	for (int q = 0; q < QUIRKS; q++)
		if (INFO[q].fear && !never(g, q))
			for (const Genes* p : {&m, &d})
				if (learnedNow(*p, q) && !g.written.count(q) && rand_float(0, 1) < FEAR_PASSED)
					g.written[q] = {0.5f, ECHO, p == &m ? "m" : "d", p->written.at(q).tie, 0};
	s_unborn[child] = g;
}

void hatched(const std::string& genome, const std::string& moniker) {
	auto it = s_unborn.find(genome);
	if (it == s_unborn.end())
		return;
	if (!moniker.empty())
		s_genes[moniker] = it->second;
	s_unborn.erase(it);
}

void settle(oldCreature* c, const std::string& moniker) {
	if (!c || moniker.empty())
		return;
	c->quirksRead = 0;
	genesOf(moniker); // (a founder's, by its breed)
	if (on() && world.history && world.history->hasMoniker(moniker) && !Achievements::earned("in_the_blood")) {
		auto shows = [](const std::string& m) {
			std::set<int> s;
			if (!m.empty() && s_genes.count(m))
				for (auto& q : shown(m))
					s.insert(q.quirk);
			return s;
		};
		const auto mine = shows(moniker);
		const monikerData& me = world.history->getMoniker(moniker);
		for (const std::string& p : {me.mother, me.father})
			if (!mine.empty() && !p.empty() && world.history->hasMoniker(p)) {
				const auto theirs = shows(p);
				const monikerData& up = world.history->getMoniker(p);
				for (const std::string& gp : {up.mother, up.father})
					for (int q : shows(gp))
						if (mine.count(q) && theirs.count(q))
							Achievements::note("in_the_blood", moniker, name(q));
			}
	}
	if (watching()) {
		std::string all;
		for (auto& s : shown(moniker))
			all += fmt::format(" {} {:.2f} ({});", key(s.quirk), s.strength, s.from);
		fmt::print("* QUIRKS {}:{}\n", moniker, all.empty() ? " none" : all);
	}
}

void risen(const std::string& moniker, const std::string& was) {
	if (!moniker.empty() && !was.empty() && moniker != was) {
		const Genes g = genesOf(was);
		s_genes[moniker] = g;
	}
}

void livedAs(const std::string& moniker, int q, float amount, const std::string& tie, float reactivity) {
	if (moniker.empty() || q < 0 || q >= QUIRKS || amount <= 0)
		return;
	Genes& g = genesOf(moniker);
	const Copies& c = g.copies[q];
	if (never(g, q))
		return;
	const unsigned int now = world.worldtickcount;
	if (auto it = g.written.find(q); it != g.written.end() && it->second.cause != INBORN) {
		// (what it is about stays; a fear comes back with a new fright)
		if (INFO[q].fear && it->second.strength < 1) {
			it->second.strength = std::min(1.0f, it->second.strength + amount);
			if (it->second.strength >= 0.99f)
				it->second.cause = LIFE;
			forget(moniker);
		}
		return;
	}
	if (INFO[q].fear)
		amount *= std::clamp(1.0f + 0.35f * reactivity, 0.4f, 2.0f);
	const int easy = (c[0] == EASILY) + (c[1] == EASILY);
	amount *= 1.0f + 0.75f * easy;
	Progress& p = g.progress[q];
	if (p.tick && now > p.tick)
		p.v *= std::exp2(-(float)(now - p.tick) / HALF_FORGOTTEN);
	if (!tie.empty() && p.tie != tie) { // (about another: that one's own count)
		if (p.v > amount) {
			p.v -= amount, p.tick = now;
			return;
		}
		p.v = 0, p.tie = tie;
	}
	p.v += amount, p.tick = now;
	if (p.v < 1)
		return;
	g.written[q] = {1, LIFE, "", p.tie, now};
	g.progress.erase(q);
	forget(moniker);
	if (watching())
		fmt::print("* QUIRKS {} t{} LEARNED {} ({}) {}\n", moniker, world.tickcount, key(q), INFO[q].since, tie);
	if (livingOne(moniker)) {
		Achievements::note("school_of_life", moniker, name(q));
		if (q == GENTLE)
			Achievements::note("soft_spot", moniker);
		Achievements::noteItem("lessons_learned", key(q), moniker);
		if (INFO[q].fear)
			Achievements::note("once_bitten", moniker);
	}
}

void lived(oldCreature* c, int q, float amount, const std::string& tie) {
	if (c && on())
		livedAs(monikerOf(c), q, amount, tie, c->temperament.z[REACTIVITY]);
}

void ease(const std::string& moniker, int q, float amount) {
	auto it = s_genes.find(moniker);
	if (it == s_genes.end())
		return;
	auto w = it->second.written.find(q);
	if (w == it->second.written.end() || !INFO[q].fear || (w->second.cause != LIFE && w->second.cause != ECHO))
		return;
	const float was = w->second.strength;
	w->second.strength = std::max(0.1f, was - amount);
	if (was >= SHOWS_FROM && w->second.strength < SHOWS_FROM) {
		forget(moniker);
		if (watching())
			fmt::print("* QUIRKS {} t{} EASED {}\n", moniker, world.tickcount, key(q));
		Achievements::note("facing_the_music", moniker);
	}
}

void give(const std::string& moniker, int q, bool pass, bool recessive) {
	if (moniker.empty() || q < 0 || q >= QUIRKS)
		return;
	Genes& g = genesOf(moniker);
	for (auto& c : g.copies[q])
		if (c == NEVER)
			c = NONE;
	g.written[q] = {1, CRYOLAB, "", about(moniker, q), world.worldtickcount};
	if (pass) {
		if (recessive)
			g.copies[q] = {HIDDEN, HIDDEN};
		else if (g.copies[q][0] != SHOWS && g.copies[q][1] != SHOWS)
			g.copies[q][rand_bool() ? 1 : 0] = SHOWS;
	}
	forget(moniker);
}

void giveUnborn(const std::string& genome, int q, bool recessive) {
	auto it = s_unborn.find(genome);
	if (it == s_unborn.end() || q < 0 || q >= QUIRKS)
		return;
	it->second.copies[q][0] = recessive ? HIDDEN : SHOWS;
}

void takeAway(const std::string& moniker, int q) {
	if (moniker.empty() || q < 0 || q >= QUIRKS)
		return;
	Genes& g = genesOf(moniker);
	g.written.erase(q);
	g.progress.erase(q);
	for (auto& c : g.copies[q])
		if (c == SHOWS || c == HIDDEN)
			c = NONE;
	if (auto it = g.loci.find(q); it != g.loci.end()) // (or half its young would have it back)
		for (auto& p : it->second)
			for (float& v : p)
				v = std::min(v, 0.0f);
	forget(moniker);
}

void reset() {
	s_genes.clear();
	s_unborn.clear();
	s_on = -1;
	lookedFor();
}

// quirk MONIKER f|c LOCI [g KEY AB] [w KEY STRENGTH CAUSE WHO TIE TICK] [n KEY V TICK TIE]
// (LOCI: the PARTLY ones, "KEY=letters" with commas between)
void save(std::ostream& out) {
	auto line = [&](const char* word, const std::string& who, const Genes& g) {
		out << word << " " << who << " " << (g.founder ? "f" : "c") << " ";
		bool first = true;
		for (auto& [q, l] : g.loci)
			out << (first ? "" : ",") << INFO[q].key << "=" << lettersOf(l), first = false;
		if (first)
			out << "-";
		for (int q = 0; q < QUIRKS; q++)
			if (g.copies[q][0] || g.copies[q][1])
				out << " g " << INFO[q].key << " " << (int)g.copies[q][0] << (int)g.copies[q][1];
		for (auto& [q, w] : g.written)
			out << " w " << INFO[q].key << " " << fmt::format("{:.3f}", w.strength) << " " << CAUSES[w.cause] << " " << dash(w.who) << " " << dash(w.tie) << " " << w.tick;
		for (auto& [q, p] : g.progress)
			if (p.v > 0.01f)
				out << " n " << INFO[q].key << " " << fmt::format("{:.3f}", p.v) << " " << p.tick << " " << dash(p.tie);
		out << "\n";
	};
	for (auto& [m, g] : s_genes)
		line("quirk", m, g);
	for (auto& [n, g] : s_unborn)
		line("quirk-unborn", n, g);
}

bool readLine(const std::string& word, std::istringstream& l) {
	if (word != "quirk" && word != "quirk-unborn")
		return false;
	std::string who, kind, loci;
	if (!(l >> who >> kind >> loci))
		return true; // (a broken line: left out, and rolled again)
	Genes g;
	g.founder = kind != "c";
	Chance chance(who + "/quirks-added");
	for (int q = 0; q < QUIRKS; q++) // (one newer than the save: by chance)
		if (INFO[q].origin == PARTLY)
			for (auto& p : g.loci[q])
				p[0] = chance.normal(), p[1] = chance.normal();
	std::istringstream all(loci);
	for (std::string one; std::getline(all, one, ',');)
		if (const size_t eq = one.find('='); eq != std::string::npos)
			if (const int q = fromKey(one.substr(0, eq)); q >= 0)
				lociOf(one.substr(eq + 1), g.loci[q]);
	for (std::string what, k; l >> what >> k;) {
		const int q = fromKey(k);
		if (what == "g") {
			std::string ab;
			if (l >> ab && ab.size() == 2 && q >= 0)
				for (int i = 0; i < 2; i++)
					g.copies[q][i] = (uint8_t)std::clamp(ab[i] - '0', 0, (int)EASILY);
		} else if (what == "w") {
			Written w;
			std::string cause, whose, tie;
			if (!(l >> w.strength >> cause >> whose >> tie >> w.tick))
				break;
			for (int i = 0; i < 5; i++)
				if (cause == CAUSES[i])
					w.cause = (Cause)i;
			w.strength = std::clamp(w.strength, 0.0f, 1.0f);
			w.who = undash(whose), w.tie = undash(tie);
			if (q >= 0)
				g.written[q] = w;
		} else if (what == "n") {
			Progress p;
			std::string tie;
			if (!(l >> p.v >> p.tick >> tie))
				break;
			p.tie = undash(tie);
			if (q >= 0)
				g.progress[q] = p;
		} else
			break;
	}
	(word == "quirk" ? s_genes : s_unborn)[who] = g;
	return true;
}

} // namespace Quirks
