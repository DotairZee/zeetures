/*
 * HiveQueen.cpp
 * openc2e (Zeetures)
 *
 * The Hive-Mind Ettins' queens and drones: see HiveQueen.h.
 */

#include "HiveQueen.h"

#include "Achievements.h"
#include "BreedSlots.h"
#include "CreatureAgent.h"
#include "Engine.h"
#include "PathResolver.h"
#include "Pheromones.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"
#include "imageManager.h"
#include "oldCreature.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fmt/format.h>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

namespace HiveQueen {

const char* const HIVE = "hivemind";

namespace {

constexpr unsigned STEP = 10; // ticks between looks
const char* const ORIGIN = "hivemind";
constexpr int NEED = 90; // a queen's need this strong goes out (of 255)
constexpr float NEAR_HER = 700, NEAR_HER_UP = 250; // px: a drone this near knows her need is met
constexpr uint64_t PACKS_HEAD = 0xbd681fc701a5c944ull; // the pack's a60h.s16, by its contents (FNV-1a)
constexpr float ROUND_HER = 260; // px: an intruder this near an angry queen

struct Genes {
	const genomeFile* g = nullptr;
	size_t count = 0;
	bool yes = false;
};
std::map<std::string, Genes> s_genes; // by moniker
struct Seen {
	std::string mon;
	bool female = false;
};
std::map<int, Seen> s_members; // by UNID, as last looked
std::map<int, std::array<int, 3>> s_needs; // each queen's hunger, desire, and anger at the last look
bool s_looked = false;

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_QUEEN") != nullptr;
	return w;
}
oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}
bool hasGenes(oldCreature* c, const std::string& mon) {
	auto g = c->getGenome();
	if (!g)
		return false;
	Genes& k = s_genes[mon];
	if (k.g != g.get() || k.count != g->genes.size())
		k = Genes{g.get(), g->genes.size(), genesOf(*g)};
	return k.yes;
}
float midX(Agent* a) { return a->x + a->getWidth() / 2.0f; }
float midY(Agent* a) { return a->y + a->getHeight() / 2.0f; }

void look() {
	s_looked = true;
	static const bool off = devenv("OPENC2E_NO_QUEEN") != nullptr;
	if (off)
		return;
	std::map<int, Seen> now;
	for (Agent* a : world.creaturesNow()) {
		oldCreature* c = a && !a->isDying() ? creatureOf(a) : nullptr;
		if (!c || !c->isAlive() || !c->getGenome())
			continue;
		const std::string mon = world.history->findMoniker(c->getGenome());
		if (mon.empty() || !hasGenes(c, mon))
			continue;
		now[a->getUNID()] = {mon, c->isFemale()};
		// (a world load clears every rule set, so asked each time)
		const auto sets = Pheromones::ruleSetsOf(mon);
		if (std::find(sets.begin(), sets.end(), ORIGIN) == sets.end()) {
			std::string errors;
			Pheromones::addRuleSet(mon, ORIGIN, rules(), &errors);
			if (watching() || !errors.empty())
				fmt::print("* QUEEN {} is of the hive ({}){}\n", mon, c->isFemale() ? "female" : "male", errors.empty() ? "" : ": rule mistakes: " + errors);
		}
	}
	for (auto& [id, m] : s_members)
		if (!now.count(id))
			Pheromones::removeRuleSet(m.mon, ORIGIN);
	s_members = std::move(now);
}

} // namespace

bool isPack(int species, int slot) {
	if (engine.version != 2 || species != 2 || slot <= 0)
		return false;
	static std::map<int, bool> known;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		known.clear();
	if (auto it = known.find(slot); it != known.end())
		return it->second;
	uint64_t h = 14695981039346656037ull; // (FNV-1a)
	if (const auto path = findImageFile("a60" + breedSlotName(slot) + ".s16"); !path.empty()) {
		std::ifstream in(path, std::ios::binary);
		for (std::istreambuf_iterator<char> it(in), end; it != end; ++it)
			h = (h ^ (uint8_t)*it) * 1099511628211ull;
	}
	return known[slot] = h == PACKS_HEAD;
}

int pictureSlot(char part, int species, bool female, int slot) {
	return part == 'a' && female && isPack(species, slot) ? 0 : slot;
}

std::shared_ptr<creaturesImage> greenEyed(const std::shared_ptr<creaturesImage>& head) {
	const auto eyes = head ? world.gallery->getImage("zqey", true) : nullptr;
	if (!eyes || eyes->numframes() != head->numframes())
		return head;
	// (kept while a creature wears it, by the picture itself: as
	// imageManager's muted)
	struct Entry {
		std::weak_ptr<creaturesImage> head, result;
	};
	static std::map<const creaturesImage*, Entry> cache;
	if (auto it = cache.find(head.get()); it != cache.end() && it->second.head.lock() == head)
		if (auto hit = it->second.result.lock())
			return hit;
	for (auto it = cache.begin(); it != cache.end();)
		it = it->second.result.expired() ? cache.erase(it) : std::next(it);
	std::vector<Image> frames;
	for (unsigned int f = 0; f < head->numframes(); f++)
		frames.push_back(ImageUtils::Overlay(head->getImageForFrame(f), eyes->getImageForFrame(f)));
	auto made = imageManager::fromFrames(head->getName(), std::move(frames));
	cache[head.get()] = Entry{head, made};
	return made;
}

bool genesOf(const genomeFile& g) {
	bool sign = false, felt = false;
	std::set<int> made;
	for (auto& gp : g.genes) {
		if (auto* e = dynamic_cast<const bioEmitterGene*>(gp.get()))
			sign |= e->chemical == QUEEN;
		else if (auto* r = dynamic_cast<const bioReactionGene*>(gp.get())) {
			made.insert(r->reactant[2]), made.insert(r->reactant[3]);
			for (int k : {0, 1})
				felt |= r->reactant[k] >= FOOD_SIGN && r->reactant[k] <= ANGER_SIGN;
		} else if (auto* p = dynamic_cast<const bioReceptorGene*>(gp.get()))
			felt |= p->chemical >= FOOD_SIGN && p->chemical <= ANGER_SIGN;
	}
	return sign && felt && made.count(NEEDS_FOOD) && made.count(NEEDS_MATE) && made.count(ANGRY);
}

std::string rules() {
	// (3 hunger, 13 desire, 12 anger. Her body makes 65-67 as soon as there is
	// any need at all, so how strong it is is asked as well)
	return fmt::format(
		"scent hive-queen fade 0.03\nscent hive-hunger fade 0.06\nscent hive-desire fade 0.06\nscent hive-anger fade 0.06\n"
		"self:female emit hive-queen 1 when {0}>0\n"
		"self:female emit hive-hunger 1 when {1}>0 and 3>{4}\n"
		"self:female emit hive-desire 1 when {2}>0 and 13>{4}\n"
		"self:female emit hive-anger 1 when {3}>0 and 12>{4}\n"
		"self smell hive-hunger chem {5} 24\n"
		"self@2-6 smell hive-desire chem {6} 6 when 13<150\n"
		"self smell hive-anger chem {7} 6 when 12<150\n"
		// (a hungry or worn-out drone sees to itself first)
		"self:male@1-6 smell hive-queen serve emitter follow bring-food guard 0.25 when here>0.05 and 3<170 and 6<200\n"
		"self:male@1-6 smell hive-hunger serve emitter follow bring-food 0.8 when here>0.05 and 3<170 and 6<200\n",
		QUEEN, NEEDS_FOOD, NEEDS_MATE, ANGRY, NEED, FOOD_SIGN, MATE_SIGN, ANGER_SIGN);
}

bool any() {
	return !s_members.empty();
}

bool member(Agent* creature) {
	return creature && !s_members.empty() && !creature->isDying() && s_members.count(creature->getUNID());
}

bool queen(Agent* creature) {
	oldCreature* c = member(creature) ? creatureOf(creature) : nullptr;
	return c && c->isFemale() && c->getChemical(QUEEN) > 0;
}

Agent* intruder(Agent* drone, Agent* her) {
	oldCreature* c = queen(her) ? creatureOf(her) : nullptr;
	if (!c || !member(drone) || c->getChemical(12) <= NEED)
		return nullptr;
	Agent* best = nullptr;
	float near = ROUND_HER;
	for (Agent* a : world.creaturesNow()) {
		if (!a || a->isDying() || a->genus == her->genus || member(a))
			continue;
		oldCreature* o = creatureOf(a);
		// (never the young)
		if (!o || !o->isAlive() || o->getStage() < 2 || std::fabs(midY(a) - midY(her)) > 90)
			continue;
		if (const float d = std::fabs(midX(a) - midX(her)); d < near)
			near = d, best = a;
	}
	return best;
}

bool fromTheirObject(Agent* creature, Agent* source, int chem) {
	return source && chem >= 60 && chem <= ANGER_SIGN && source->family == 2 && source->genus == 2 && source->species == 300 && member(creature);
}

std::string describe(Agent* creature, std::string* name) {
	if (!member(creature))
		return "";
	auto* c = creatureOf(creature);
	auto set = [&](const char* n) {
		if (name)
			*name = n;
	};
	// (player-visible: British)
	if (queen(creature)) {
		set("Hive queen");
		return "A queen of the hive mind, by her own scent. When she is hungry, wants a mate, or is angry, the drones near her feel it, and see to it. What one of the hive learns, the others near them learn.";
	}
	if (c && c->isFemale()) {
		set("Young queen of a hive");
		return "One of the hive mind: what one learns, the others near them learn. She becomes a queen as an adolescent.";
	}
	set("Hive drone");
	return "One of the hive mind: what one learns, the others near them learn. Drones keep near their queen, bring her food, and stand up for her. Her needs become theirs.";
}

void tick() {
	if (engine.version != 2 || !world.history)
		return;
	if (s_looked && world.tickcount % STEP != 0)
		return;
	look();
	static const int every = devenv("OPENC2E_QUEEN_REPORT") ? std::max(10, atoi(devenv("OPENC2E_QUEEN_REPORT"))) : 0;
	if (every && world.tickcount % every < STEP)
		for (Agent* a : world.creaturesNow()) {
			oldCreature* c = a && !a->isDying() ? creatureOf(a) : nullptr;
			const std::string mon = c && c->isAlive() && c->getGenome() ? world.history->findMoniker(c->getGenome()) : "";
			if (!mon.empty() && hasGenes(c, mon))
				fmt::print("* QUEEN REPORT t{} {} {} stage {} at {:.0f},{:.0f}: queen {} needs {}/{}/{} smells {}/{}/{} hunger {} desire {} anger {}\n", world.tickcount, mon,
					c->isFemale() ? "female" : "male", (int)c->getStage(), midX(a), midY(a), c->getChemical(QUEEN), c->getChemical(NEEDS_FOOD), c->getChemical(NEEDS_MATE), c->getChemical(ANGRY),
					c->getChemical(FOOD_SIGN), c->getChemical(MATE_SIGN), c->getChemical(ANGER_SIGN), c->getChemical(3), c->getChemical(13), c->getChemical(12));
		}
	std::set<int> queens;
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		if (!member(a))
			continue;
		oldCreature* c = creatureOf(a);
		if (!queen(a))
			continue;
		queens.insert(a->getUNID());
		const std::array<int, 3> now{c->getChemical(3), c->getChemical(13), c->getChemical(12)};
		const auto before = s_needs.emplace(a->getUNID(), now).first->second;
		for (int k = 0; k < 3; k++) {
			// (fed, mated, or quite over it: not anger wearing off bit by bit,
			// which paid the drones over and over for standing there)
			if (before[k] <= NEED || before[k] - now[k] < 12 || (before[k] - now[k] < 40 && now[k] > NEED))
				continue;
			// eased: the drones near her are glad of it
			int glad = 0;
			for (Agent* d : world.creaturesNow())
				if (oldCreature* dc = member(d) ? creatureOf(d) : nullptr; dc && !dc->isFemale() && !dc->isAsleep())
					if (std::fabs(midX(d) - midX(a)) < NEAR_HER && std::fabs(midY(d) - midY(a)) < NEAR_HER_UP) {
						dc->addChemical(52, 24); // (Reward)
						Achievements::note("long_live_the_queen", s_members[d->getUNID()].mon);
						glad++;
					}
			if (watching())
				fmt::print("* QUEEN t{} {}: {} eased, {} to {}; {} drones glad\n", world.tickcount, s_members[a->getUNID()].mon, k == 0 ? "hunger" : k == 1 ? "desire" : "anger", before[k], now[k], glad);
		}
		s_needs[a->getUNID()] = now;
	}
	for (auto it = s_needs.begin(); it != s_needs.end();)
		it = queens.count(it->first) ? std::next(it) : s_needs.erase(it);
	if (!queens.empty() && !Achievements::earned("a_queen_rises"))
		Achievements::note("a_queen_rises", s_members[*queens.begin()].mon);
}

void reset() {
	s_genes.clear();
	s_members.clear();
	s_needs.clear();
	s_looked = false;
}

} // namespace HiveQueen
