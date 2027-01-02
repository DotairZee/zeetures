// The Breed Builder's Genome tab, and the breed's genome.
//
// A breed's genome is one to start from (the species' ordinary one, another
// breed's, or a file of the player's own, copied into the project), and
// three layers of changes, each kept in the project and worked out afresh
// every time: the tint's pigment genes (Colour tab), the sliders ("dials"),
// and changes made gene by gene. So every slider can be put back, and
// nothing is lost by turning one down again.
//
// What each slider does is a change to genes the engine reads:
//   a drive      the stimuli that raise it, its emitters, and how long it
//                lingers, until GenomeTraits' measure of the drive (the one
//                that shifts a creature's temperament) has moved as asked
//   lifespan     how fast the Life chemical fades, and where on the way
//                down each life stage begins
//   metabolism   the organs' clock rates
//   immunity     how fast an antigen is turned into its antibody
//   fertility    how fertile and receptive her hormones make her, and how long
//                she rests between (a mating's chance: Breeding.cpp)
//   breathing    what the Air emitter reads (oldCreature::readBreathing)
// Temperament, mind, and seasons are not in a C2 genome: they are drawn as
// a creature hatches, and the breed gives its founders their own draw
// (BreedTraits.h).

#include "BreedBuilder.h"
#include "BreedBuilderInternal.h"
#include "Breeds.h"
#include "C2KitsInternal.h"
#include "ImGuiUtils.h"
#include "PathResolver.h"
#include "UiLanguage.h"
#include "World.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/TestCreatures.h"
#include "historyManager.h"
#include "common/io/SpanReader.h"
#include "creatures/BreedSlots.h"
#include "creatures/Flight.h"
#include "creatures/Hopping.h"
#include "creatures/GenomeTraits.h"
#include "creatures/Heredity.h"
#include "creatures/Nature.h"
#include "creatures/Lightning.h"
#include "creatures/MindGenes.h"
#include "creatures/Nursing.h"
#include "creatures/Pigment.h"
#include "creatures/Temperament.h"
#include "creatures/oldCreature.h"
#include "creatures/Quirks.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#include <sstream>
#include <fmt/format.h>
#include <fstream>
#include <random>
#include <set>
#include <span>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

// ---- genomes as bytes ------------------------------------------------------------------

Bytes ReadBytes(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::shared_ptr<genomeFile> ReadGenome(const Bytes& bytes) {
	try {
		auto g = std::make_shared<genomeFile>();
		SpanReader r(std::span<const uint8_t>(bytes.data(), bytes.size()));
		r >> *g;
		return g;
	} catch (std::exception&) {
		return {};
	}
}

int GenusOf(const Bytes& bytes) {
	if (bytes.size() > 8)
		if (auto g = ReadGenome(bytes))
			for (auto& gp : g->genes)
				if (auto* genus = dynamic_cast<creatureGenusGene*>(gp.get()))
					return genus->genus;
	return -1;
}

namespace {

// a C2 genome's genes, each from its type on
std::vector<Bytes> SplitGenes(const Bytes& d) {
	std::vector<Bytes> out;
	if (d.size() < 12 || std::memcmp(d.data(), "dna2", 4) != 0)
		return out;
	auto mark = [&](size_t i) { return i + 4 <= d.size() && d[i] == 'g' && d[i + 1] == 'e' && d[i + 2] == 'n' && (d[i + 3] == 'e' || d[i + 3] == 'd') ? d[i + 3] : 0; };
	size_t i = 4;
	while (i + 4 <= d.size() && mark(i) != 'e')
		if (mark(i) == 'd')
			return out;
		else
			i++;
	while (mark(i) == 'e') {
		size_t j = i + 4;
		while (j + 4 <= d.size() && !mark(j))
			j++;
		if (j + 4 > d.size())
			j = d.size();
		if (j - i - 4 >= 7)
			out.emplace_back(d.begin() + i + 4, d.begin() + j);
		i = j;
	}
	return out;
}

Bytes JoinGenes(const std::vector<RawGene>& genes) {
	Bytes out{'d', 'n', 'a', '2'};
	for (auto& g : genes)
		if (!g.cut) {
			out.insert(out.end(), {'g', 'e', 'n', 'e'});
			out.insert(out.end(), g.b.begin(), g.b.end());
		}
	out.insert(out.end(), {'g', 'e', 'n', 'd'});
	if (out.size() < C2_GENOME_BLOCK)
		out.resize(C2_GENOME_BLOCK, 0);
	return out;
}

const int DATA = 7; // a gene's bytes: type, subtype, id, generation, switch-on, flags, mutability, then its own
bool Is(const RawGene& g, int type, int subtype, size_t data) {
	return !g.cut && g.b[0] == type && g.b[1] == subtype && g.b.size() >= DATA + data && !(g.b[5] & 32);
}
// (the data of each kind used below)
bool IsReceptor(const RawGene& g) { return Is(g, 1, 0, 8); } // organ tissue locus chemical threshold nominal gain flags
bool IsEmitter(const RawGene& g) { return Is(g, 1, 1, 8); } // organ tissue locus chemical threshold rate gain flags
bool IsReaction(const RawGene& g) { return Is(g, 1, 2, 9); } // four of amount, chemical; rate
bool IsHalfLives(const RawGene& g) { return Is(g, 1, 3, 256); }
bool IsStimulus(const RawGene& g) { return Is(g, 2, 0, 13); } // stimulus significance neuron intensity flags, four of chemical, amount
bool IsPigment(const RawGene& g) { return !g.cut && g.b[0] == 2 && (g.b[1] == 6 || g.b[1] == 7); }
bool IsOrgan(const RawGene& g) { return Is(g, 3, 0, 5); } // clock rate ...

void Put(RawGene& g, int data, int value, const char* why) {
	value = std::clamp(value, 0, 255);
	if (g.b[DATA + data] != value)
		g.b[DATA + data] = (uint8_t)value, g.why = why;
}

const int NUM_DRIVES = 17;
struct DriveWords {
	const char *key, *name, *low, *high, *less, *more, *about;
};
// (in the chemicals' order: drive d is chemical d + 1)
const DriveWords DRIVES[NUM_DRIVES] = {
	{"pain", "Pain", "Stoic", "Tender", "Shrugs off knocks.", "Every knock hurts.", "How much knocks, slaps, and falls hurt them."},
	{"pleasure", "Pleasure", "Austere", "Hedonist", "Needs little fun.", "Lives for a tickle.", "How much they need play and tickling to be content."},
	{"hunger", "Hunger", "Small eater", "Glutton", "Seldom thinks of food.", "Always after a meal.", "How strongly they feel hungry. High: they eat more often."},
	{"cold", "Cold", "Hardy", "Chilly", "Barely feels the cold.", "Shivers easily.", "How strongly they feel the cold."},
	{"heat", "Heat", "Heat-proof", "Wilts", "Barely feels the heat.", "Wilts in the sun.", "How strongly they feel the heat."},
	{"tiredness", "Tiredness", "Tireless", "Weary", "Seldom tires.", "Tires easily.", "How soon they want to rest. It also makes them more or less energetic."},
	{"sleepiness", "Sleepiness", "Wakeful", "Sleepy", "Needs little sleep.", "Always nodding off.", "How soon they want to sleep."},
	{"loneliness", "Loneliness", "Solitary", "Clingy", "Content alone.", "Pines when alone.", "How much they miss company. High makes them more sociable."},
	{"crowdedness", "Crowdedness", "Likes crowds", "Needs room", "Happy in a crowd.", "Hates a crowd.", "How soon others are too many."},
	{"fear", "Fear", "Fearless", "Fearful", "Hard to frighten.", "Startles easily.", "How strongly danger and strangers frighten them. High makes them shy."},
	{"boredom", "Boredom", "Content", "Restless", "Easily content.", "Bored in a moment.", "How soon they want something new. High makes them curious."},
	{"anger", "Anger", "Timid", "Furious", "Almost never angry.", "Quick to anger.", "How strongly frustration and being hurt make them angry. Low: a pushover. High: quick to fight."},
	{"sexdrive", "Sex drive", "Cool", "Ardent", "Seldom in the mood.", "Often in the mood.", "How strongly grown ones want a mate."},
	{"injury", "Injury", "Tough", "Fragile", "Makes light of wounds.", "Feels every wound.", "How strongly they feel their wounds."},
	{"air", "Need for air", "Calm", "Gasps", "Slow to feel short of breath.", "Soon gasping.", "How soon being short of breath troubles them."},
	{"thirst", "Thirst", "Dry-bred", "Thirsty", "Seldom drinks.", "Always thirsty.", "How strongly they feel thirsty."},
	{"stress", "Stress", "Unruffled", "Anxious", "Rarely stressed.", "Easily stressed.", "How strongly troubles pile up. High makes their moods swing."},
};
const float DRIVE_SPAN = 1.6f; // a drive slider's reach either way, in GenomeTraits' log gain (five times as strong)

// what GenomeTraits' measure of a drive would be with the drive's genes
// moved by `s`, less what it is now; and the same change made
float DriveMoved(const std::vector<RawGene>& genes, int d, float s, std::vector<RawGene>* change = nullptr) {
	const int chem = d + 1, raise = d + 18;
	float was[2] = {0, 0}, now[2] = {0, 0}, linger = 0;
	std::string why = DRIVES[d].name;
	auto amount = [&](int v, float k) { return v == 0 ? 0 : std::clamp((int)std::lround(v * std::exp(k)), 1, 255); };
	for (size_t i = 0; i < genes.size(); i++) {
		const RawGene& g = genes[i];
		if (IsStimulus(g)) {
			for (int k = 0; k < 4; k++)
				if (g.b[DATA + 5 + 2 * k] == raise) {
					const int v = g.b[DATA + 6 + 2 * k], to = amount(v, s * 0.6f);
					was[0] += v, now[0] += to;
					if (change)
						Put((*change)[i], 6 + 2 * k, to, why.c_str());
				}
		} else if (IsEmitter(g) && (g.b[DATA + 3] == chem || g.b[DATA + 3] == raise)) {
			const int v = g.b[DATA + 6], to = amount(v, s * 0.4f);
			was[1] += v, now[1] += to;
			if (change)
				Put((*change)[i], 6, to, why.c_str());
		} else if (IsHalfLives(g)) {
			// (one that hardly fades at all is left so: it would change the
			// measure and nothing the creature feels)
			const int v = g.b[DATA + chem], to = v < 24 || v >= 200 ? v : std::clamp(v + 8 * (int)std::lround(s * 0.5f), 16, 199);
			linger = (to - v) * std::log(2.0f) / 8.0f;
			if (change)
				Put((*change)[i], chem, to, why.c_str());
		}
	}
	return std::log((now[0] + 1) / (was[0] + 1)) + std::log((now[1] + 1) / (was[1] + 1)) + linger;
}

void TurnDrive(std::vector<RawGene>& genes, int d, float wanted) {
	float lo = -4, hi = 4;
	for (int i = 0; i < 14; i++) {
		const float mid = (lo + hi) / 2;
		(DriveMoved(genes, d, mid) < wanted ? lo : hi) = mid;
	}
	// (a gene goes in steps: the nearer of the two either side)
	const bool under = wanted - DriveMoved(genes, d, lo) <= DriveMoved(genes, d, hi) - wanted;
	auto changed = genes;
	DriveMoved(genes, d, under ? lo : hi, &changed);
	genes = std::move(changed);
}

// a life `times` as long: the Life chemical's half-life goes in steps that
// double it, and the levels each stage begins at do the rest
void TurnLifespan(std::vector<RawGene>& genes, float times) {
	const int steps = (int)std::ceil(std::log2(times) - 0.001f);
	const float rest = times / std::pow(2.0f, (float)steps); // (over a half, up to 1)
	for (auto& g : genes) {
		if (IsHalfLives(g))
			Put(g, 76, std::clamp(g.b[DATA + 76] + 8 * steps, 64, 239), "Lifespan");
		else if (IsReceptor(g) && g.b[DATA] == 1 && g.b[DATA + 1] == 0 && g.b[DATA + 3] == 76)
			Put(g, 4, (int)std::lround(255 * std::pow(g.b[DATA + 4] / 255.0f, rest)), "Lifespan");
	}
}

void TurnReactions(std::vector<RawGene>& genes, int steps, const char* why, const std::function<bool(const uint8_t* d)>& which) {
	for (auto& g : genes)
		if (IsReaction(g) && which(&g.b[DATA]))
			Put(g, 8, std::clamp(g.b[DATA + 8] - 8 * steps, 0, 239), why);
}

float DialValue(const char* key) {
	auto it = s_proj.dials.find(key);
	return it == s_proj.dials.end() ? 0 : it->second / 100.0f;
}

// 0 air alone, 1 air and water, 2 water alone, whatever the genome they start
// from breathes (a Frog Norn's both, a MerNorn's by age). An ordinary norn's
// is as 0 has it already.
void Breathing(std::vector<RawGene>& genes, int kind) {
	for (auto& g : genes)
		if (IsEmitter(g) && g.b[DATA] == 1 && g.b[DATA + 1] == 4 && (g.b[DATA + 2] == 9 || g.b[DATA + 2] == 0) && (g.b[DATA + 3] == 95 || g.b[DATA + 3] == 96)) {
			Put(g, 2, kind == 1 ? 0 : 9, "Breathes"); // (the sense that is always on, or that of air)
			Put(g, 7, kind == 2 ? g.b[DATA + 7] | 4 : g.b[DATA + 7] & ~4, "Breathes"); // (inverted: full where there is none)
		}
}

RawGene NewGene(std::initializer_list<int> bytes, const char* why) {
	RawGene g;
	for (int v : bytes)
		g.b.push_back((uint8_t)v);
	g.why = why;
	return g;
}

// babies that live on milk alone, as Kai norns' do (Nursing.h: milkOnly):
// milk is broken down at any age, solid food only from childhood
void TurnFertility(std::vector<RawGene>& genes, float v) {
	// the receptors of organ 1, tissue 2: locus 0 fertile, 1 receptive. Of
	// hers (his only says whether he can), the one that reads her Oestrogen
	// (105) gives less, or begins sooner; the inverted one, Progesterone
	// (108) switching her off, switches later; she is receptive besides
	for (auto& g : genes) {
		const uint8_t* d = g.b.data() + DATA;
		if (g.b[0] != 1 || g.b[1] != 0 || g.b.size() < DATA + 8 || d[0] != 1 || d[1] != 2 || d[2] > 1 || d[3] == 106)
			continue;
		const bool off = d[7] & 1;
		if (d[2] == 0 && !off)
			v < 0 ? Put(g, 6, (int)std::lround(d[6] * (1 + 0.85f * v)), "Fertility") : Put(g, 4, (int)std::lround(d[4] * (1 - 0.9f * v)), "Fertility");
		else if (d[2] == 0 && v > 0)
			Put(g, 4, (int)std::lround(d[4] + (235 - d[4]) * v), "Fertility");
		else if (d[2] == 1 && !off && v > 0)
			Put(g, 5, (int)std::lround(d[5] + (255 - d[5]) * v), "Fertility");
	}
}

void MilkOnly(std::vector<RawGene>& genes) {
	const char* why = "Babies' food";
	for (auto& g : genes) {
		if (IsHalfLives(g) && g.b[DATA + 194] == 0)
			Put(g, 194, 96, why);
		if (IsReaction(g))
			for (int k = 0; k < 2; k++)
				if (const int c = g.b[DATA + 1 + 2 * k]; (c == 73 || c == 74 || c == 79) && g.b[4] == 0) {
					g.b[4] = 1, g.why = why;
					break;
				}
	}
	genes.push_back(NewGene({1, 2, 200, 0, 0, 7, 128, 1, 194, 1, 0, 6, 70, 3, 80, 40}, why)); // Milk: Glucose and Amino Acid
	genes.push_back(NewGene({1, 2, 201, 0, 0, 7, 128, 1, 194, 1, 0, 4, 71, 2, 97, 48}, why)); // and Fatty Acid and Water
}

// ---- the tint's pigment genes ----

// bleed genes whose running average from 128 comes to `want`
std::vector<int> BleedFor(int want) {
	std::vector<int> out;
	float at = 128;
	for (int i = 0; i < 6; i++) {
		const float need = 2.0f * want - at;
		if (need >= 0 && need <= 255) {
			out.push_back((int)std::lround(need));
			return out;
		}
		out.push_back(need < 0 ? 0 : 255);
		at = (at + out.back()) / 2;
	}
	return out;
}

} // namespace

std::array<int, 5> TintAmounts(const genomeFile& g, bool female) {
	const auto a = Pigment::amountsOf(g, female);
	return {(int)std::lround(a.colour[0]), (int)std::lround(a.colour[1]), (int)std::lround(a.colour[2]), a.rotation, a.swap};
}

std::array<int, 5> TintWanted(const genomeFile& base, bool female) {
	const TintGenes& own = s_proj.tint[female ? FEMALES : MALES];
	std::array<int, 5> want = own.on ? own.v : TintAmounts(base, female);
	// (one for both is measured on the females: the males move as far
	// from what they had, as the game's own males and females differ)
	if (!own.on && s_proj.tint[BOTH].on) {
		const auto was = TintAmounts(base, true);
		for (int i = 0; i < 5; i++)
			want[i] += s_proj.tint[BOTH].v[i] - was[i];
	}
	for (int& w : want)
		w = std::clamp(w, 0, 255);
	return want;
}

namespace {

void TintGenesIn(std::vector<RawGene>& genes, const genomeFile& base) {
	if (!s_proj.tint[BOTH].on && !s_proj.tint[MALES].on && !s_proj.tint[FEMALES].on)
		return;
	const std::array<std::array<int, 5>, 2> want = {TintWanted(base, false), TintWanted(base, true)}; // male, female
	for (auto& g : genes)
		if (IsPigment(g))
			g.cut = true, g.why = "Colour tab";
	auto add = [&](const std::array<int, 5>& v, int flags, int id) {
		for (int c = 0; c < 3; c++)
			genes.push_back(NewGene({2, 6, id + c, 0, 0, flags, 128, c, v[c]}, "Colour tab"));
		auto turn = BleedFor(v[3]), swap = BleedFor(v[4]);
		// (one gene carries both: the shorter list starts with genes that leave it at 128)
		while (turn.size() < swap.size())
			turn.insert(turn.begin(), 128);
		while (swap.size() < turn.size())
			swap.insert(swap.begin(), 128);
		for (size_t i = 0; i < turn.size(); i++)
			genes.push_back(NewGene({2, 7, id + (int)i, 0, 0, flags, 128, turn[i], swap[i]}, "Colour tab"));
	};
	if (want[0] == want[1])
		add(want[0], 7, 0);
	else
		add(want[0], 7 | 8, 0), add(want[1], 7 | 16, 20);
}

Bytes s_base;
std::vector<RawGene> s_genes;
std::shared_ptr<genomeFile> s_read, s_baseRead;
int s_genesFor = -1;
// the hour of play each life stage ends (the last: death), by the genes
std::array<float, 7> LifeHours(const std::vector<RawGene>& genes);
std::string s_genesProject;
std::array<float, NUM_DRIVES> s_gains{}, s_baseGains{};
std::array<std::array<float, 2>, NUM_DRIVES> s_reach{}; // how far each drive's slider can take the genome it starts from

Bytes OrdinaryGenome(int species) {
	BreedInfo plain;
	plain.species = species;
	return BreedBaseGenome(plain);
}

void MakeGenes() {
	const std::string project = s_dir.string();
	if (s_genesFor == s_textGen && s_genesProject == project)
		return;
	static std::string baseFor, s_reachFor;
	const std::string wantBase = project + "|" + s_proj.genomeFile + "|" + std::to_string(s_proj.species);
	if (baseFor != wantBase || s_base.empty()) {
		s_base = s_proj.genomeFile.empty() ? Bytes() : ReadBytes(s_dir / s_proj.genomeFile);
		if (SplitGenes(s_base).empty())
			s_base = OrdinaryGenome(s_proj.species);
		baseFor = wantBase;
		s_baseRead = ReadGenome(s_base);
		s_baseGains = s_baseRead ? GenomeTraits::driveGains(*s_baseRead) : std::array<float, NUM_DRIVES>{};
	}
	s_genesFor = s_textGen, s_genesProject = project;
	s_genes.clear();
	int n = 0;
	for (auto& b : SplitGenes(s_base)) {
		RawGene g;
		g.b = std::move(b);
		g.from = n++;
		s_genes.push_back(std::move(g));
	}
	if (s_reachFor != baseFor) {
		s_reachFor = baseFor;
		for (int d = 0; d < NUM_DRIVES; d++)
			for (int end = 0; end < 2; end++) {
				const float most = end ? 2 * DRIVE_SPAN : -2 * DRIVE_SPAN;
				// (as far as a full turn of the slider gets; one within a step of the end is not worth a stop)
				const float moved = DriveMoved(s_genes, d, end ? 4.0f : -4.0f), to = s_baseGains[d] + (end ? std::min(moved, most) : std::max(moved, most));
				s_reach[d][end] = std::fabs(to) > std::fabs(most) - 0.3f ? most : to;
			}
	}
	for (int d = 0; d < NUM_DRIVES; d++)
		if (const float v = DialValue(DRIVES[d].key))
			TurnDrive(s_genes, d, v * 2 * DRIVE_SPAN);
	if (const float v = DialValue("lifespan"))
		TurnLifespan(s_genes, std::pow(4.0f, v));
	if (const float v = DialValue("metabolism"))
		for (auto& g : s_genes)
			if (IsOrgan(g))
				Put(g, 0, (int)std::lround(g.b[DATA] * (1 + 0.4f * v)), "Metabolism");
	if (const float v = DialValue("immunity")) // (an antigen, 248-255, into its antibody, 240-247)
		TurnReactions(s_genes, (int)std::lround(v * 3), "Immunity", [](const uint8_t* r) {
			for (int k = 0; k < 2; k++)
				for (int o = 2; o < 4; o++)
					if (r[1 + 2 * k] >= 248 && r[1 + 2 * o] == r[1 + 2 * k] - 8)
						return true;
			return false;
		});
	if (const float v = DialValue("fertility"))
		TurnFertility(s_genes, v);
	Breathing(s_genes, s_proj.dials.count("breathes") ? s_proj.dials.at("breathes") : 0);
	if (s_proj.milkOnly)
		MilkOnly(s_genes);
	if (s_baseRead)
		TintGenesIn(s_genes, *s_baseRead);
	// then by hand
	for (int at : s_proj.cutGenes)
		if (at >= 0 && at < n)
			s_genes[at].cut = s_genes[at].byHand = true, s_genes[at].why = "";
	for (auto& [at, v] : s_proj.geneBytes)
		if (at.first < n && at.second < (int)s_genes[at.first].b.size())
			s_genes[at.first].b[at.second] = (uint8_t)v, s_genes[at.first].byHand = true;
	for (size_t i = 0; i < s_proj.addedGenes.size(); i++) {
		RawGene g;
		g.b = s_proj.addedGenes[i];
		g.added = (int)i, g.byHand = true;
		s_genes.push_back(std::move(g));
	}
	s_read = ReadGenome(JoinGenes(s_genes));
	s_gains = s_read ? GenomeTraits::driveGains(*s_read) : s_baseGains;
}

} // namespace

const std::vector<RawGene>& ProjectGenes() {
	MakeGenes();
	return s_genes;
}
const Bytes& BaseGenome() {
	MakeGenes();
	return s_base;
}
std::shared_ptr<genomeFile> BaseGenomeRead() {
	MakeGenes();
	return s_baseRead;
}
std::shared_ptr<genomeFile> ProjectGenomeRead() {
	MakeGenes();
	return s_read;
}

Bytes ProjectGenome(int species, int slot) {
	MakeGenes();
	if (s_genes.empty())
		return {};
	Bytes g = JoinGenes(s_genes);
	if (slot < 0)
		return g;
	BreedInfo look;
	look.species = species;
	look.slot = slot;
	for (auto& p : PARTS)
		look.parts.insert(p.letter);
	return GenomeWithBreed(g, look);
}

std::string CleanName(const std::string& name) {
	std::string out;
	for (unsigned char c : name)
		if (std::isalnum(c))
			out += (char)std::tolower(c);
		else if ((c == ' ' || c == '-' || c == '_') && !out.empty() && out.back() != '-')
			out += '-';
	while (!out.empty() && out.back() == '-')
		out.pop_back();
	return out.empty() ? "breed" : out.substr(0, 40);
}

// developer aid ("dials" among the Builder's steps): what each slider comes to
// at each end, against what it was asked for
void PrintDials() {
	const auto kept = s_proj.dials;
	auto now = [&](const char* key, int v) {
		s_proj.dials.clear();
		if (v)
			s_proj.dials[key] = v;
		s_textGen++;
		MakeGenes();
	};
	for (int d = 0; d < NUM_DRIVES; d++) {
		std::string s;
		for (int v : {-100, -50, 50, 100}) {
			now(DRIVES[d].key, v);
			float others = 0;
			for (int o = 0; o < NUM_DRIVES; o++)
				if (o != d)
					others = std::max(others, std::fabs(s_gains[o] - s_baseGains[o]));
			s += fmt::format("  {:+.2f} asked, {:+.2f}{}", v / 100.0f * 2 * DRIVE_SPAN, s_gains[d] - s_baseGains[d], others > 0.05f ? fmt::format(" (another moved {:.2f})", others) : "");
		}
		fmt::print("* DIAL {}: from {:+.2f};{}\n", DRIVES[d].key, s_baseGains[d], s);
	}
	for (int v : {-100, -50, -20, 0, 20, 50, 100}) {
		now("lifespan", v);
		std::string s;
		for (float h : LifeHours(s_genes))
			s += fmt::format(" {:.2f}", h);
		fmt::print("* DIAL lifespan {:+}: x{:.2f}, stages end at{} h\n", v, std::pow(4.0f, v / 100.0f), s);
	}
	for (const char* key : {"metabolism", "immunity", "fertility"})
		for (int v : {-100, 100}) {
			now(key, v);
			int n = 0;
			for (auto& g : s_genes)
				n += !g.why.empty();
			fmt::print("* DIAL {} {:+}: {} genes changed\n", key, v, n);
		}
	s_proj.dials = kept;
	s_textGen++;
	auto g = ProjectGenomeRead();
	if (g)
		for (bool f : {false, true}) {
			const auto a = TintAmounts(*g, f), b = TintAmounts(*s_baseRead, f);
			fmt::print("* TINT {}: {} {} {} {} {} (came {} {} {} {} {})\n", f ? "female" : "male", a[0], a[1], a[2], a[3], a[4], b[0], b[1], b[2], b[3], b[4]);
		}
}

// developer aid ("bodies" among the Builder's steps): whole lives lived by
// the body's chemistry alone, two for the genome as it came and for each risky
// slider at its ends, fed whenever they are hungry; how long each stage took,
// what they ate, and what they died of. OPENC2E_TEST_BODIES=N/M: every Mth
// trial, from the Nth (to share them among several games).
void TryBodies() {
	struct Body : c2Creature {
		using c2Creature::c2Creature;
		// (what c2Creature::tick does for the body, standing in a mild,
		// half lit room, or in the water for one that breathes only that)
		void live(bool water) {
			senses[0] = 255, senses[4] = 128, senses[9] = water ? 0 : 255, underwaterTicks = 0;
			if (ticks % 8 == 0)
				tickBrain(); // (the brain's activity feeds an enzyme the body makes energy with)
			tickSlowly();
			chemicals[15] = (unsigned char)std::max(0, (int)chemicals[15] - 5);
			if (alive && ticks % 50 == 0)
				watchHealth();
		}
		std::string end() const { return diedofoldage ? "of old age" : diedof; }
	};
	struct Trial {
		const char* name;
		std::map<std::string, int> dials;
		bool milk = false;
	};
	const std::vector<Trial> trials = {{"as it came", {}}, {"metabolism -100", {{"metabolism", -100}}}, {"metabolism +100", {{"metabolism", 100}}}, {"immunity -100", {{"immunity", -100}}}, {"immunity +100", {{"immunity", 100}}}, {"fertility -100", {{"fertility", -100}}}, {"fertility +100", {{"fertility", 100}}}, {"lifespan -100", {{"lifespan", -100}}}, {"lifespan +100", {{"lifespan", 100}}}, {"breathes both", {{"breathes", 1}}}, {"breathes water", {{"breathes", 2}}}, {"hunger -100", {{"hunger", -100}}}, {"hunger +100", {{"hunger", 100}}}, {"air -100", {{"air", -100}}}, {"every drive +100", {{"pain", 100}, {"cold", 100}, {"heat", 100}, {"tiredness", 100}, {"sleepiness", 100}, {"fear", 100}, {"anger", 100}, {"stress", 100}}}, {"every drive -100", {{"pain", -100}, {"cold", -100}, {"heat", -100}, {"tiredness", -100}, {"sleepiness", -100}, {"fear", -100}, {"anger", -100}, {"stress", -100}}}, {"all of the body +100", {{"metabolism", 100}, {"immunity", 100}, {"fertility", 100}, {"lifespan", 100}}}, {"all of the body -100", {{"metabolism", -100}, {"immunity", -100}, {"fertility", -100}}}, {"milk only (no milk given)", {}, true}};
	int from = 0, every = 1;
	// (a meal as food gives it: starch, fat, water, and hunger eased; or
	// OPENC2E_TEST_MEAL="73=80,74=50")
	std::vector<std::pair<int, int>> meal = {{73, 120}, {74, 60}, {97, 60}, {37, 120}};
	if (const char* e = devenv("OPENC2E_TEST_MEAL")) {
		meal.clear();
		std::stringstream ss(e);
		int chem = 0, much = 0;
		for (std::string part; std::getline(ss, part, ',');)
			if (std::sscanf(part.c_str(), "%d=%d", &chem, &much) == 2)
				meal.push_back({chem & 255, much & 255});
	}
	if (const char* e = devenv("OPENC2E_TEST_BODIES"))
		std::sscanf(e, "%d/%d", &from, &every);
	// (OPENC2E_TEST_GERMS=N: N of a germ's antigen each half hour, all life long)
	const int germs = devenv("OPENC2E_TEST_GERMS") ? std::atoi(devenv("OPENC2E_TEST_GERMS")) : 0;
	const auto kept = s_proj.dials;
	const bool milk = s_proj.milkOnly, wasQuiet = world.history->quiet;
	world.history->quiet = true;
	for (int i = from; i < (int)trials.size(); i += std::max(1, every)) {
		s_proj.dials = trials[i].dials, s_proj.milkOnly = trials[i].milk;
		s_textGen++;
		const bool water = trials[i].dials.count("breathes") && trials[i].dials.at("breathes") == 2;
		for (const bool female : {true, false}) {
			auto genome = ReadGenome(ProjectGenome(s_proj.species, 0));
			auto* a = new SkeletalCreature(4);
			auto* c = new Body(genome, female, 0, a);
			a->setCreature(c);
			a->finishInit();
			a->genome_slots[0] = genome;
			world.newMoniker(genome, "test", a);
			const std::string mon = world.history->findMoniker(genome);
			TestCreatures::add(mon);
			world.history->getMoniker(mon).moveToCreature(a);
			c->born();
			std::string stages;
			long t = 0, lastMeal = -1000, meals = 0, hungry = 0, sick = 0, adultFor = 0, hormone = 0, fertile = 0, babyFor = 0, starch = 0;
			int stage = c->getStage(), leastFuel = 255;
			for (; t < 80 * 36000L && c->isAlive(); t++) {
				c->live(water);
				if (c->isAlive() && c->getStage() != stage)
					stage = c->getStage(), stages += fmt::format(" {:.2f}", t / 36000.0);
				hungry += c->getChemical(3) > 100;
				if (c->getStage() == adult)
					adultFor++, hormone += c->getChemical(105) + c->getChemical(106), fertile += (long)std::lround(100.0 * c->getFertile() / 255 * (0.5 + 0.5 * c->getReceptive() / 255.0));
				if (c->getStage() == baby)
					babyFor++, starch += c->getChemical(73);
				if (germs && t % 18000 == 9000)
					c->addChemical((unsigned char)(248 + (t / 18000) % 8), (unsigned char)germs);
				if (germs)
					for (int k = 248; k < 256; k++)
						sick += c->getChemical((unsigned char)k);
				if (static const bool trace = devenv("OPENC2E_TEST_BODY_TRACE") != nullptr; trace && t < 72000 && (t < 600 ? t % 60 == 0 : t % 3000 == 0)) {
					std::string all;
					for (int k = 1; k < 200; k++)
						if (c->getChemical(k))
							all += fmt::format(" {}:{}", KitChemicalNames()[k], c->getChemical(k));
					fmt::print("* TRACE {} {}:{}\n", trials[i].name, t, all);
				}
				if (t > 3000)
					leastFuel = std::min(leastFuel, (int)c->getChemical(99));
				if (c->getChemical(3) > 50 && t - lastMeal >= 600) {
					lastMeal = t, meals++;
					for (const auto& [chem, much] : meal)
						c->addChemical((unsigned char)chem, (unsigned char)much);
				}
			}
			fmt::print("* BODY {} {}: {} after {:.2f} h at stage {} ({}); stages began at{}; {:.1f} meals an hour, hungry {:.0f}% of the time, least ATP {}, antigens {:.1f} on average; an adult's sex hormones {:.0f}, a mating's chance {:.0f} in 100; a baby's undigested starch {:.0f}\n", trials[i].name, female ? "female" : "male", c->isAlive() ? "ALIVE" : "died", t / 36000.0, (int)c->getStage(), c->isAlive() ? "" : c->end(), stages, meals / (t / 36000.0), 100.0 * hungry / t, leastFuel, (double)sick / t, (double)hormone / std::max(1L, adultFor), (double)fertile / std::max(1L, adultFor), (double)starch / std::max(1L, babyFor));
			a->kill();
		}
	}
	world.history->quiet = wasQuiet;
	s_proj.dials = kept, s_proj.milkOnly = milk;
	s_textGen++;
}

std::string GenomeFileName(int slot) {
	return fmt::format("{}-{}{}.gen", CleanName(s_proj.name), s_proj.species, breedSlotName(slot));
}

std::vector<GenomeChoice> GenomesToStartFrom() {
	std::vector<GenomeChoice> out;
	auto offer = [&](const std::string& label, Bytes bytes) {
		if (bytes.empty() || GenusOf(bytes) != s_proj.species)
			return;
		for (auto& g : out)
			if (g.bytes == bytes)
				return;
		out.push_back({label, std::move(bytes)});
	};
	std::string word = SpeciesWord(s_proj.species);
	word[0] = (char)std::tolower(word[0]);
	offer("An ordinary " + word, OrdinaryGenome(s_proj.species));
	for (auto& b : KnownBreeds())
		if (!b.genome.empty() && b.group() == s_proj.species && b.source != "Breed Builder: " + s_proj.name)
			offer(b.name.empty() ? BreedLabel(b) : b.name, BreedBaseGenome(b));
	if (!data_directories.empty()) {
		std::vector<fs::path> files;
		std::error_code ec;
		for (auto& e : fs::directory_iterator(BreedDataSubdir(data_directories.front().main, "Genetics"), ec))
			if (auto ext = e.path().extension().string(); ext == ".gen" || ext == ".GEN")
				files.push_back(e.path());
		std::sort(files.begin(), files.end());
		for (auto& f : files)
			offer("The game's " + f.filename().string(), ReadBytes(f));
	}
	return out;
}

void SetGenome(const std::string& label, const Bytes& bytes) {
	Change();
	s_proj.genomeFile.clear();
	s_proj.genomeLabel.clear();
	if (!bytes.empty()) {
		// (each its own file, so Undo finds the one before)
		s_proj.genomeFile = fmt::format("genome-{}.gen", (long long)std::time(nullptr));
		s_proj.genomeLabel = label;
		std::ofstream out(s_dir / s_proj.genomeFile, std::ios::binary);
		out.write((const char*)bytes.data(), (std::streamsize)bytes.size());
		// (a Kai norn's babies live on milk: with less of it than two copies
		// give, none of them could be raised)
		if (auto milk = s_proj.traits.founders.find("richmilk"); milk != s_proj.traits.founders.end())
			if (auto g = ReadGenome(bytes); g && (Nursing::kaiType(*g, true) || Nursing::kaiType(*g, false)))
				milk->second = 1;
	}
	// changes gene by gene belong to the genes they were made to
	s_proj.cutGenes.clear();
	s_proj.geneBytes.clear();
	ChangedText();
}

bool HasGenomeChanges() {
	const BreedTraits::Traits& t = s_proj.traits;
	for (auto& [k, v] : s_proj.dials)
		if (v)
			return true;
	for (auto& d : t.temperament)
		if (!d.usual())
			return true;
	for (auto& d : t.mind)
		if (!d.usual())
			return true;
	return !t.season.usual() || !t.warmth.usual() || !s_proj.cutGenes.empty() || !s_proj.geneBytes.empty() || !s_proj.addedGenes.empty() || s_proj.milkOnly;
}

// ---- the page's own pieces ----------------------------------------------------------------

// a slider with a knob, a mark (the creature compared with), and a green
// band, how widely the breed's creatures vary, whose ends can be dragged
// (reach: how far it can go, where that is short of lo and hi)
bool Dial(const char* id, float width, float& v, float lo, float hi, float mark, float* spread, const float* reach) {
	ImGui::PushID(id);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const float h = ImGui::GetFrameHeight(), mid = p.y + h / 2, pad = 7;
	ImGui::InvisibleButton("dial", ImVec2(width, h));
	auto at = [&](float x) { return p.x + pad + (width - 2 * pad) * (std::clamp(x, lo, hi) - lo) / (hi - lo); };
	const float per = (hi - lo) / (width - 2 * pad), mouse = ImGui::GetIO().MousePos.x;
	const float bandHalf = spread ? *spread * 0.67f : 0; // (half of the creatures fall inside)
	static ImGuiID ending = 0; // (the band's end is held, not the knob)
	const ImGuiID me = ImGui::GetItemID();
	bool changed = false;
	if (ImGui::IsItemActivated()) {
		Change();
		const float d = std::fabs(std::fabs(mouse - at(v)) - bandHalf / per);
		ending = spread && std::fabs(mouse - at(v)) > 7 && d < 6 ? me : 0;
	}
	if (ImGui::IsItemActive()) {
		const float x = lo + (mouse - p.x - pad) * per;
		float& what = ending == me ? *spread : v;
		const float to = ending == me ? std::clamp(std::fabs(x - v) / 0.67f, 0.0f, 1.0f) : std::clamp(std::fabs(x - mark) < 4 * per ? mark : x, reach ? reach[0] : lo, reach ? reach[1] : hi);
		if (to != what)
			what = to, changed = true;
	}
	if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && v != mark) {
		Change();
		v = mark;
		if (spread)
			*spread = 1;
		ChangedText();
		changed = true;
	}
	if (ImGui::IsItemDeactivated()) {
		ending = 0;
		ChangedText();
	} else if (changed)
		ChangedText(false);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(ImVec2(p.x + pad, mid - 2), ImVec2(p.x + width - pad, mid + 2), IM_COL32(52, 55, 68, 255));
	for (int i = 0; i <= 4; i++)
		dl->AddLine(ImVec2(p.x + pad + (width - 2 * pad) * i / 4, mid - 5), ImVec2(p.x + pad + (width - 2 * pad) * i / 4, mid + 5), IM_COL32(86, 90, 106, 255));
	if (reach) {
		// what is past the genes' reach, struck out, with a stop where it begins
		auto past = [&](float x0, float x1, float stop) {
			dl->AddRectFilled(ImVec2(x0, mid - 6), ImVec2(x1, mid + 6), IM_COL32(20, 20, 24, 255));
			for (float x = x0; x < x1 - 2; x += 6)
				dl->AddLine(ImVec2(x, mid + 3), ImVec2(std::min(x + 6, x1), mid - 3), IM_COL32(74, 60, 62, 255));
			dl->AddRectFilled(ImVec2(stop - 1, mid - 7), ImVec2(stop + 1, mid + 7), IM_COL32(170, 104, 96, 255));
		};
		if (reach[0] > lo)
			past(p.x + pad - 1, at(reach[0]) - 1, at(reach[0]));
		if (reach[1] < hi)
			past(at(reach[1]) + 1, p.x + width - pad + 1, at(reach[1]));
	}
	if (spread)
		dl->AddRectFilled(ImVec2(at(v - bandHalf), mid - 4), ImVec2(at(v + bandHalf), mid + 4), IM_COL32(92, 138, 96, 255));
	const float m = at(mark);
	dl->AddTriangleFilled(ImVec2(m - 5, mid - 11), ImVec2(m + 5, mid - 11), ImVec2(m, mid - 4), IM_COL32(150, 160, 214, 255));
	dl->AddCircleFilled(ImVec2(at(v), mid), 6, GOLD);
	dl->AddCircle(ImVec2(at(v), mid), 6, IM_COL32(60, 50, 24, 255));
	ImGui::PopID();
	return changed;
}

namespace {

struct Words {
	std::string text;
	bool strong = false;
};
Words HowMuch(float z, const std::string& low, const std::string& high, float usual = 0.35f) {
	const float a = std::fabs(z);
	if (a < usual)
		return {"Ordinary.", false};
	std::string w = z < 0 ? low : high;
	if (a < 0.8f)
		w = "A little " + w;
	else if (a >= 1.5f)
		w = "Very " + w;
	w[0] = (char)std::toupper(w[0]);
	return {w + ".", a >= 1.5f};
}

float s_dialWide = 176; // the Nature page's sliders (longer in one wide column)

// one row: its name, the word at each end, the slider, and what it comes to
bool Row(const char* name, const char* low, const char* high, float& v, float lo, float hi, float mark, float* spread, const Words& words, const std::string& about, float wordsWidth, const float* reach = nullptr) {
	const float x = ImGui::GetCursorPosX();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(name);
	const bool over = ImGui::IsItemHovered();
	ImGui::SameLine(x + 104);
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("%s", low);
	ImGui::SameLine(x + 190);
	const bool changed = Dial(name, s_dialWide, v, lo, hi, mark, spread, reach);
	if ((over || ImGui::IsItemHovered()) && !ImGui::IsItemActive() && !about.empty())
		ImGuiUtils::SetTooltip("%s%s%s", about.c_str(), reach && (reach[0] > lo || reach[1] < hi) ? "\nThe struck-out part is further than their genes can go." : "", spread ? "\nDrag the end of the green band to make them vary less. Right-click to put it back." : "\nRight-click to put it back.");
	ImGui::SameLine(x + 196 + s_dialWide);
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("%s", high);
	ImGui::SameLine(x + 286 + s_dialWide);
	ImGui::AlignTextToFramePadding();
	ImGui::PushTextWrapPos(x + 286 + s_dialWide + wordsWidth);
	if (words.strong)
		ImGui::TextColored(ImColor(GOLD), "%s", words.text.c_str());
	else
		ImGui::TextUnformatted(words.text.c_str());
	ImGui::PopTextWrapPos();
	return changed;
}

struct Compared { // the creature compared with
	std::string label;
	std::array<float, NUM_DRIVES> gains{};
	std::array<float, 7> stages{};
	Bytes bytes;
};
std::vector<GenomeChoice> s_choices;
std::string s_choicesFor;
Compared s_compare;

std::array<float, 7> LifeHours(const std::vector<RawGene>& genes) {
	std::array<float, 7> out{};
	int half = -1;
	std::array<int, 7> level;
	level.fill(-1);
	for (auto& g : genes) {
		if (IsHalfLives(g))
			half = g.b[DATA + 76];
		else if (IsReceptor(g) && g.b[DATA] == 1 && g.b[DATA + 1] == 0 && g.b[DATA + 2] < 7 && g.b[DATA + 3] == 76)
			level[g.b[DATA + 2]] = g.b[DATA + 4];
	}
	for (int i = 0; i < 7 && half >= 0; i++)
		if (level[i] >= 0)
			if (const int steps = stepsToFade(255, std::max(0, level[i] - 1), (uint8_t)half); steps >= 0)
				out[i] = steps * 0.2f / 3600; // (the body's chemistry runs five times a second)
	return out;
}

void Choices() {
	const std::string want = fmt::format("{}|{}|{}", s_dir.string(), s_proj.species, breedFilesGenerationRef());
	if (s_choicesFor == want)
		return;
	s_choicesFor = want;
	s_choices = GenomesToStartFrom();
	s_compare = {};
	if (!s_choices.empty()) {
		s_compare.label = s_choices[0].label;
		s_compare.bytes = s_choices[0].bytes;
	}
}

void Compare(const GenomeChoice& c) {
	s_compare.label = c.label;
	s_compare.bytes = c.bytes;
	s_compare.gains = {};
	if (auto g = ReadGenome(c.bytes))
		s_compare.gains = GenomeTraits::driveGains(*g);
}

struct Character {
	const char *name, *about;
	std::array<float, NUM_TRAITS> temperament; // boldness curiosity energy sociability temper reactivity steadiness
	std::array<float, NUM_MIND_GENES> mind; // learning decisiveness patience wanderlust danger food water company swimming
	std::map<std::string, int> drives;
};
const std::vector<Character>& Characters() {
	static const std::vector<Character> c = {
		{"Gentle carer", "Calm, patient, and fond of company.", {0, 0, -0.4f, 1.2f, -1.2f, -0.6f, 0.8f}, {0, 0, 0.8f, -0.8f, 0, 0, 0, 1.0f, 0}, {{"anger", -50}, {"loneliness", 30}, {"crowdedness", -30}}},
		{"Explorer", "Bold, curious, and never long in one place.", {1.2f, 1.4f, 1.0f, 0, 0, -0.4f, -0.6f}, {0.4f, 0.4f, 0, 1.6f, 0, 0, 0.6f, 0, 0.8f}, {{"fear", -40}, {"boredom", 40}, {"tiredness", -30}}},
		{"Scholar", "Quick to learn, steady, and quiet.", {-0.2f, 1.2f, -0.6f, 0, -0.6f, -0.2f, 1.2f}, {1.6f, 0, 1.2f, -0.6f, 0.4f, 0.4f, 0.4f, 0.4f, 0}, {{"boredom", 20}}},
		{"Warrior", "Bold, hot-tempered, and hard to hurt.", {1.6f, 0, 1.0f, -0.4f, 1.4f, 0.4f, 0.4f}, {0, 1.4f, -0.6f, 0.4f, 1.0f, 0, 0, 0, 0}, {{"fear", -60}, {"anger", 50}, {"pain", -40}, {"injury", -30}}},
		{"Loner", "Keeps to themself, and likes it.", {-0.6f, 0.2f, 0, -1.6f, 0, 0, 0.6f}, {0, 0, 0.6f, -0.8f, 0, 0, 0, -0.4f, 0}, {{"loneliness", -70}, {"crowdedness", 60}}},
	};
	return c;
}

const Character NO_CHARACTER{"None", "", {}, {}, {}};

// the sliders are as this character sets them
bool IsNow(const Character& c) {
	for (int i = 0; i < NUM_TRAITS; i++)
		if (std::fabs(s_proj.traits.temperament[i].middle - c.temperament[i]) > 0.02f)
			return false;
	for (int i = 0; i < NUM_MIND_GENES; i++)
		if (std::fabs(s_proj.traits.mind[i].middle - c.mind[i]) > 0.02f)
			return false;
	for (auto& d : DRIVES) {
		int want = 0;
		for (auto& [k, v] : c.drives)
			if (std::string(k) == d.key)
				want = v / 2;
		if ((s_proj.dials.count(d.key) ? s_proj.dials.at(d.key) : 0) != want)
			return false;
	}
	return true;
}

// what the menu shows: the character they are, or the one they began as
std::string CharacterNow() {
	for (auto& c : Characters())
		if (IsNow(c))
			return c.name;
	if (IsNow(NO_CHARACTER))
		return "None";
	return s_proj.character.empty() ? "Your own" : s_proj.character + ", changed";
}

void BeA(const Character& c, bool none = false) {
	Change();
	s_proj.character = none ? "" : c.name;
	for (int i = 0; i < NUM_TRAITS; i++)
		s_proj.traits.temperament[i].middle = c.temperament[i];
	for (int i = 0; i < NUM_MIND_GENES; i++)
		s_proj.traits.mind[i].middle = c.mind[i];
	for (auto& d : DRIVES)
		s_proj.dials.erase(d.key);
	for (auto& [k, v] : c.drives)
		s_proj.dials[k] = v / 2;
	ChangedText();
}

std::string HoursText(float h) {
	return h < 1.5f ? fmt::format("{:.0f} minutes", h * 60) : h < 10 ? fmt::format("{:.1f} hours", h) : fmt::format("{:.0f} hours", h);
}

// a genome's drives' part in the temperament sliders is felt as they hatch:
// GenomeTraits' shift, added to the draw
std::string Portrait() {
	auto shift = s_read ? GenomeTraits::shift(*s_read) : std::array<float, 7>{};
	std::vector<std::pair<float, std::string>> most;
	for (int i = 0; i < NUM_TRAITS; i++) {
		const float z = s_proj.traits.temperament[i].middle + shift[i];
		if (std::fabs(z) >= 0.35f)
			most.push_back({std::fabs(z), (std::fabs(z) >= 1.5f ? "very " : std::fabs(z) < 0.8f ? "a little " : "") + std::string(z < 0 ? Temperaments::lowWord(i) : Temperaments::highWord(i))});
	}
	std::sort(most.begin(), most.end(), [](auto& a, auto& b) { return a.first > b.first; });
	std::string word = SpeciesWord(s_proj.species), t;
	word[0] = (char)std::tolower(word[0]);
	auto list = [](const std::vector<std::string>& w) {
		std::string s;
		for (size_t i = 0; i < w.size(); i++)
			s += (i == 0 ? "" : i + 1 < w.size() ? ", " : w.size() > 2 ? ", and " : " and ") + w[i];
		return s;
	};
	std::vector<std::string> w;
	for (size_t i = 0; i < most.size() && i < 4; i++)
		w.push_back(most[i].second);
	t = w.empty() ? "As even-tempered as any " + word + "." : "Their " + word + "s tend to be " + list(w) + ".";
	w.clear();
	for (int i = 0; i < NUM_MIND_GENES; i++)
		if (const float z = s_proj.traits.mind[i].middle; std::fabs(z) >= 0.7f)
			w.push_back(z < 0 ? MindGeneSet::lowWord(i) : MindGeneSet::highWord(i));
	if (!w.empty())
		t += " " + list(w) + ".", t[t.find(list(w))] = (char)std::toupper(w[0][0]);
	for (int d = 0; d < NUM_DRIVES; d++)
		if (std::fabs(s_gains[d]) >= 0.8f)
			t += std::string(" ") + (s_gains[d] < 0 ? DRIVES[d].less : DRIVES[d].more);
	const float life = LifeHours(s_genes)[6];
	if (life > 0)
		t += " They live about " + HoursText(life) + " of play";
	const int b = s_proj.dials.count("breathes") ? s_proj.dials.at("breathes") : 0;
	t += b == 0 ? ", and can drown." : b == 1 ? ", and breathe air and water." : ", and breathe only water.";
	return t;
}

} // namespace

const std::vector<Nature>& Natures() {
	static const std::vector<Nature> all = [] {
		auto bars = [](const Character& c) {
			std::array<float, 5> b{c.temperament[BOLDNESS], c.temperament[ENERGY], c.temperament[SOCIABILITY], c.temperament[TEMPER], c.mind[MG_LEARNING]};
			for (float& v : b)
				v = 0.5f + 0.26f * v;
			return b;
		};
		std::vector<Nature> n = {{"Ordinary", "As the game's own: each a little different.", bars(NO_CHARACTER)}};
		for (auto& c : Characters())
			n.push_back({c.name, c.about, bars(c)});
		return n;
	}();
	return all;
}
int NatureNow() {
	if (IsNow(NO_CHARACTER))
		return 0;
	for (size_t i = 0; i < Characters().size(); i++)
		if (IsNow(Characters()[i]))
			return (int)i + 1;
	return -1;
}
void BeNature(int which) {
	if (which)
		BeA(Characters()[which - 1]);
	else
		BeA(NO_CHARACTER, true);
}
float HabitNow(int way) {
	auto it = s_proj.traits.ways.find(::Nature::wayKey(way));
	return it != s_proj.traits.ways.end() ? it->second : ::Nature::usual((::Nature::Kind)HabitsOfKind(), way);
}
void SetHabit(int way, float strength) {
	if (std::fabs(strength - ::Nature::usual((::Nature::Kind)HabitsOfKind(), way)) < 0.03f)
		s_proj.traits.ways.erase(::Nature::wayKey(way));
	else
		s_proj.traits.ways[::Nature::wayKey(way)] = strength;
}
int HabitsOfKind() {
	MakeGenes();
	return s_read ? (int)::Nature::kindOf(s_read.get()) : s_proj.species == 1 ? ::Nature::BULBOUS : s_proj.species == 2 ? ::Nature::ETTIN : ::Nature::NORN;
}
int HabitsNow() {
	for (int k = ::Nature::NORN; k <= ::Nature::ETTIN; k++) {
		bool is = true;
		for (int w = 0; w < ::Nature::WAYS && is; w++)
			is = std::fabs(HabitNow(w) - ::Nature::usual((::Nature::Kind)k, w)) < 0.03f;
		if (is)
			return k;
	}
	return -1;
}
void BeHabits(int whose) {
	Change();
	for (int w = 0; w < ::Nature::WAYS; w++)
		SetHabit(w, ::Nature::usual((::Nature::Kind)whose, w));
	ChangedText();
}
void SetQuirk(int q, int setting) {
	Change();
	auto& set = s_proj.traits.quirks;
	if (setting < 0)
		set.erase(Quirks::key(q));
	else {
		set[Quirks::key(q)] = setting;
		if (setting == BreedTraits::QUIRK_ALWAYS) // (two opposites cannot both be in all of them)
			std::erase_if(set, [&](auto& x) { return x.second == BreedTraits::QUIRK_ALWAYS && Quirks::opposites(q, Quirks::fromKey(x.first)); });
	}
	ChangedText();
}
int DialNow(const std::string& key) {
	auto it = s_proj.dials.find(key);
	return it == s_proj.dials.end() ? 0 : it->second;
}
void SetDial(const std::string& key, int value, bool pictures) {
	Change();
	if (value)
		s_proj.dials[key] = value;
	else
		s_proj.dials.erase(key);
	pictures ? Changed() : ChangedText();
}
std::string LifeWords() {
	MakeGenes();
	const float life = LifeHours(s_genes)[6];
	return life > 0 ? "About " + HoursText(life) + " of play." : "They do not age.";
}

std::vector<std::string> ChangesInWords() {
	MakeGenes();
	std::vector<std::string> out;
	auto draws = [&](const char* name, const BreedTraits::Draw& d, const char* low, const char* high) {
		if (d.usual())
			return;
		std::string s = name;
		if (std::fabs(d.middle) >= 0.05f)
			s += fmt::format(": {}{}", std::fabs(d.middle) < 0.8f ? "a little " : std::fabs(d.middle) >= 1.5f ? "very " : "", d.middle < 0 ? low : high);
		if (d.spread < 0.95f)
			s += d.spread < 0.1f ? ", all alike" : ", varying less";
		out.push_back(s);
	};
	for (int i = 0; i < NUM_TRAITS; i++) {
		std::string n = Temperaments::traitName(i);
		n[0] = (char)std::toupper(n[0]);
		draws(n.c_str(), s_proj.traits.temperament[i], Temperaments::lowWord(i), Temperaments::highWord(i));
	}
	for (int i = 0; i < NUM_MIND_GENES; i++)
		draws(MindGeneSet::label(i), s_proj.traits.mind[i], MindGeneSet::lowWord(i), MindGeneSet::highWord(i));
	auto dial = [&](const char* key, const std::string& name) {
		auto it = s_proj.dials.find(key);
		if (it != s_proj.dials.end() && it->second)
			out.push_back(name + (std::abs(it->second) >= 50 ? (it->second < 0 ? ": much lower" : ": much higher") : it->second < 0 ? ": lower" : ": higher"));
	};
	for (auto& d : DRIVES)
		dial(d.key, d.name);
	if (const float v = DialValue("lifespan"))
		out.push_back(fmt::format("Lifespan: {} times as long", std::round(std::pow(4.0f, v) * 100) / 100));
	dial("size", "Size"), dial("metabolism", "Metabolism"), dial("immunity", "Immunity"), dial("fertility", "Fertility");
	draws("Seasons", s_proj.traits.season, "little changed by the seasons", "much changed by the seasons");
	draws("Warmth", s_proj.traits.warmth, "fond of the cold", "fond of the heat");
	draws("Ageing", s_proj.traits.ageing, "early", "late");
	draws("Brain at birth", s_proj.traits.brainGrowth, "less grown", "more grown");
	draws("Brain's resilience", s_proj.traits.brainResilience, "fragile", "hardy");
	for (int w = 0; w < ::Nature::WAYS; w++)
		if (auto it = s_proj.traits.ways.find(::Nature::wayKey(w)); it != s_proj.traits.ways.end())
			out.push_back(fmt::format("{}: {}", ::Nature::wayName(w), it->second < 0.1f ? "never" : it->second < 0.7f ? "a little" : it->second > 1.3f ? "strongly" : "yes"));
	for (auto& [k, v] : s_proj.traits.quirks) {
		const int q = Quirks::fromKey(k);
		const bool learned = Quirks::origin(q) == Quirks::LEARNED;
		out.push_back(fmt::format("{}: {}", Quirks::name(q), v == BreedTraits::QUIRK_NEVER ? "never" : v == BreedTraits::QUIRK_EASILY ? "easily learned" : v == BreedTraits::QUIRK_SOMETIMES ? "half of them" : learned ? "from birth" : "all of them"));
	}
	if (s_proj.traits.stock)
		out.push_back(s_proj.traits.stock > 4 ? "Founders from a small herd" : "Founders all of one family");
	if (const int b = s_proj.dials.count("breathes") ? s_proj.dials.at("breathes") : 0)
		out.push_back(b == 1 ? "Breathes air and water" : "Breathes only water");
	if (s_proj.milkOnly)
		out.push_back("Babies live on milk alone");
	if (!s_proj.cutGenes.empty())
		out.push_back(fmt::format("{} gene{} taken out", s_proj.cutGenes.size(), s_proj.cutGenes.size() == 1 ? "" : "s"));
	std::set<int> edited;
	for (auto& [at, v] : s_proj.geneBytes)
		edited.insert(at.first);
	if (!edited.empty())
		out.push_back(fmt::format("{} gene{} changed by hand", edited.size(), edited.size() == 1 ? "" : "s"));
	if (!s_proj.addedGenes.empty())
		out.push_back(fmt::format("{} gene{} added", s_proj.addedGenes.size(), s_proj.addedGenes.size() == 1 ? "" : "s"));
	return out;
}

namespace {

bool HealthGene(const std::string& key) {
	const Heredity::Locus* l = Heredity::findLocus(key);
	return l && std::string(l->group) == "health";
}

void NaturePage() {
	Choices();
	fs::path got;
	if (TakeFile("genome", got)) {
		Bytes b = ReadBytes(got);
		if (const int genus = GenusOf(b); SplitGenes(b).empty() || genus < 0)
			s_message = got.filename().string() + " is not a Creatures 2 genome.";
		else if (genus != s_proj.species)
			s_message = fmt::format("{} is a {}'s genome; this breed is a {}.", got.filename().string(), SpeciesWord(genus), SpeciesWord(s_proj.species));
		else {
			SetGenome(got.filename().string(), b);
			s_message = fmt::format("The breed starts from {}.", got.filename().string());
		}
	}
	if (TakeFile("genome-save", got)) {
		if (got.extension().empty())
			got += ".gen";
		const Bytes b = ProjectGenome();
		std::ofstream out(got, std::ios::binary);
		out.write((const char*)b.data(), (std::streamsize)b.size());
		s_message = out ? "Saved the genome as " + got.string() + "." : "Couldn't write " + got.string() + ".";
	}
	MakeGenes();
	const std::string ordinary = s_choices.empty() ? "none found" : s_choices[0].label;
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "Starts from");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(230);
	if (ImGui::BeginCombo("##from", s_proj.genomeFile.empty() ? ordinary.c_str() : s_proj.genomeLabel.c_str())) {
		for (size_t i = 0; i < s_choices.size(); i++)
			if (ImGui::Selectable(fmt::format("{}##{}", s_choices[i].label, i).c_str(), i == 0 ? s_proj.genomeFile.empty() : s_choices[i].label == s_proj.genomeLabel))
				SetGenome(s_choices[i].label, i == 0 ? Bytes() : s_choices[i].bytes);
		ImGui::EndCombo();
	}
	Along(ButtonWidth("Import Genome..."));
	if (ImGui::Button("Import Genome..."))
		AskForFile("genome", "Creatures 2 genomes", "gen");
	Along(ButtonWidth("Save Genome As..."));
	if (ImGui::Button("Save Genome As..."))
		AskForFile("genome-save", "Creatures 2 genomes", "gen", true, CleanName(s_proj.name) + ".gen");
	Along(TextWidth("Compare with") + 8 + 190, 24);
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "Compare with");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(190);
	if (ImGui::BeginCombo("##with", s_compare.label.c_str())) {
		for (size_t i = 0; i < s_choices.size(); i++)
			if (ImGui::Selectable(fmt::format("{}##{}", s_choices[i].label, i).c_str(), s_choices[i].label == s_compare.label))
				Compare(s_choices[i]);
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("The blue mark on each slider is this creature's setting.");
	const std::string character = CharacterNow();
	Along(TextWidth("A character") + 8 + ButtonWidth(character.c_str()) + ImGui::GetFrameHeight(), 24);
	ImGui::AlignTextToFramePadding();
	ImGui::TextColored(ImColor(GOLD), "A character");
	ImGui::SameLine();
	if (ImGui::BeginCombo("##character", character.c_str(), ImGuiComboFlags_WidthFitPreview)) {
		if (ImGui::Selectable("None", character == "None"))
			BeA(NO_CHARACTER, true);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("The temperament, mind, and drive sliders back in the middle.");
		for (auto& c : Characters()) {
			if (ImGui::Selectable(c.name, character == c.name))
				BeA(c);
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s Sets the temperament, mind, and drive sliders; change them from there.", c.about);
		}
		ImGui::EndCombo();
	}
	ImGui::Separator();
	// (side by side; in a narrow window, one under the other)
	const bool stacked = ImGui::GetContentRegionAvail().x < 1140;
	const float full = ImGui::GetContentRegionAvail().x, left = stacked ? full - ImGui::GetStyle().ScrollbarSize : std::floor(full * 0.5f);
	const float top = ImGui::GetCursorPosY();
	BreedTraits::Traits& t = s_proj.traits;
	// (the rows spread out to fill a taller window: 24 of them on the right, 3
	// headings, the life bar, and some lines of what has changed)
	const float needs = 24 * ImGui::GetFrameHeightWithSpacing() + 10 * ImGui::GetTextLineHeightWithSpacing() + 28;
	const float apart = stacked ? 0 : std::floor(std::clamp((ImGui::GetContentRegionAvail().y - needs) / 24, 0.f, 9.f));
	const ImVec2 usual = ImGui::GetStyle().ItemSpacing;
	auto spread = [&] { ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(usual.x, usual.y + apart)); };
	BeginPanel("nature-left", ImVec2(stacked ? 0 : left - 8, 0));
	s_dialWide = stacked ? std::clamp(left - 8 - 286 - 24 - 190, 176.f, 420.f) : 176;
	const float words = left - 8 - 286 - s_dialWide - 24;
	spread();
	Heading("Temperament");
	for (int i = 0; i < NUM_TRAITS; i++) {
		static const char* lows[] = {"Shy", "Incurious", "Placid", "Aloof", "Easygoing", "Composed", "Flighty"};
		static const char* highs[] = {"Bold", "Curious", "Energetic", "Sociable", "Hot-tempered", "Reactive", "Steady"};
		static const char* about[] = {"Less fear, and more drawn to the new and to strangers.", "The new is worth more to them, and boredom bites harder.", "Walks faster, and grows restless sooner.",
			"Loneliness bites harder, and their bonds grow faster.", "Anger bites harder, and harm sours their bonds more.", "Moods swing, and they learn faster from what goes badly.", "Sticks with what they are doing."};
		std::string n = Temperaments::traitName(i);
		n[0] = (char)std::toupper(n[0]);
		Row(n.c_str(), lows[i], highs[i], t.temperament[i].middle, -2, 2, 0, &t.temperament[i].spread, HowMuch(t.temperament[i].middle, Temperaments::lowWord(i), Temperaments::highWord(i)), about[i], words);
	}
	Heading("Mind");
	for (int i = 0; i < NUM_MIND_GENES; i++) {
		static const char* lows[] = {"Slow", "Wavering", "Impatient", "Homebody", "Slowly", "Slowly", "Slowly", "Slowly", "Slowly"};
		static const char* highs[] = {"Quick", "Decisive", "Patient", "Wanderer", "Readily", "Readily", "Readily", "Readily", "Readily"};
		const char* names[] = {"Learning", "Decisiveness", "Patience", "Wanderlust", "Learns hurt", "Learns food", "Learns water", "Learns others", "Swimming"};
		const char* about = MindGeneSet::about(i);
		Row(names[i], lows[i], highs[i], t.mind[i].middle, -2, 2, 0, &t.mind[i].spread, i < 4 ? HowMuch(t.mind[i].middle, MindGeneSet::lowWord(i), MindGeneSet::highWord(i)) : HowMuch(t.mind[i].middle, "slow to learn it", "quick to learn it"),
			about ? about : "How their mind works, as in the Mind Kit.", words);
	}
	ImGui::PopStyleVar();
	ImGui::Spacing();
	Heading("The creature you are making");
	const float width = ImGui::GetContentRegionAvail().x, high = stacked ? 190 : std::max(150.f, ImGui::GetContentRegionAvail().y - 4);
	const ImVec2 at = ImGui::GetCursorScreenPos(), box(std::clamp(std::floor(high * 0.8f), 104.f, std::floor(width * 0.34f)), high);
	Pic pic = Compose(4, s_previewFemale, WalkPoses(4, s_previewFemale)[0]);
	static int picGen = 0, picKey = -1;
	if (const int key = s_gen * 2 + s_previewFemale; key != picKey)
		picKey = key, picGen++;
	ImVec2 corner;
	const Tex& tex = TexOf("genome/portrait", pic, picGen);
	Checker(ImGui::GetWindowDrawList(), at, at + box);
	FitPic(ImGui::GetWindowDrawList(), tex, at, at + box, 3, corner);
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + box.x + 10);
	ImGui::BeginGroup();
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - box.x - 14);
	ImGui::TextUnformatted(Portrait().c_str());
	ImGui::PopTextWrapPos();
	ImGui::TextColored(ImColor(GOLD), "Six siblings, as they might hatch");
	{
		// a column for each of the six, a row for each trait
		static const int bars[] = {BOLDNESS, SOCIABILITY, TEMPER, ENERGY, -1};
		static const char* names[] = {"Boldness", "Sociability", "Temper", "Energy", "Learning"};
		static uint32_t litter = 1;
		std::mt19937 rng(litter);
		std::normal_distribution<float> n(0, 1);
		auto shift = s_read ? GenomeTraits::shift(*s_read) : std::array<float, 7>{};
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float label = ImGui::CalcTextSize("Sociability").x + 8, all = width - box.x - 14;
		const float w = std::floor((all - label) / 6) - 5, h = std::max(at.y + box.y - p.y, 60.f), row = std::floor((h - 6) / 5);
		if (ImGui::InvisibleButton("siblings", ImVec2(all, h)))
			litter++;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("How far these six would differ. Click for another six.");
		for (int b = 0; b < 5; b++)
			dl->AddText(p + ImVec2(0, 3 + b * row + (row - ImGui::GetFontSize()) / 2), IM_COL32(150, 150, 156, 255), names[b]);
		for (int k = 0; k < 6; k++) {
			const ImVec2 q = p + ImVec2(label + k * (w + 5), 0);
			dl->AddRectFilled(q, q + ImVec2(w, h), IM_COL32(34, 36, 44, 255));
			for (int b = 0; b < 5; b++) {
				const BreedTraits::Draw& d = bars[b] >= 0 ? t.temperament[bars[b]] : t.mind[MG_LEARNING];
				const float z = std::clamp(d.middle + d.spread * n(rng) + (bars[b] >= 0 ? shift[bars[b]] : 0), -2.0f, 2.0f);
				const float thick = std::clamp(row * 0.5f, 5.f, 12.f), y = 3 + b * row + (row - thick) / 2;
				dl->AddRectFilled(q + ImVec2(3, y), q + ImVec2(3 + (w - 6) * (z + 2.2f) / 4.2f, y + thick), IM_COL32(180, 160, 80, 255));
			}
		}
	}
	ImGui::EndGroup();
	if (stacked)
		ImGui::Spacing();
	else {
		ImGui::EndChild();
		ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + left, top));
		BeginPanel("nature-right", ImVec2(0, 0));
	}
	spread();
	Heading("Drives: how strongly each need is felt");
	for (int d = 0; d < NUM_DRIVES; d++) {
		float shown = std::clamp(s_gains[d], -2 * DRIVE_SPAN, 2 * DRIVE_SPAN);
		const float was = shown;
		if (Row(DRIVES[d].name, DRIVES[d].low, DRIVES[d].high, shown, -2 * DRIVE_SPAN, 2 * DRIVE_SPAN, std::clamp(s_compare.gains[d], -2 * DRIVE_SPAN, 2 * DRIVE_SPAN), nullptr,
				std::fabs(was) < 0.25f ? Words{"Ordinary.", false} : Words{was < 0 ? DRIVES[d].less : DRIVES[d].more, std::fabs(was) >= 1.6f}, DRIVES[d].about, words, s_reach[d].data())) {
			const int v = std::clamp((int)std::lround((shown - s_baseGains[d]) / (2 * DRIVE_SPAN) * 100), -100, 100);
			if (v)
				s_proj.dials[DRIVES[d].key] = v;
			else
				s_proj.dials.erase(DRIVES[d].key);
			// (already told: this is what the change comes to)
			ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
		}
	}
	Heading("Body");
	const auto life = LifeHours(s_genes);
	auto body = [&](const char* key, const char* name, const char* low, const char* high, const Words& w, const char* about, bool pictures = false) {
		float v = DialValue(key);
		if (Row(name, low, high, v, -1, 1, 0, nullptr, w, about, words)) {
			if (const int n = (int)std::lround(v * 100))
				s_proj.dials[key] = n;
			else
				s_proj.dials.erase(key);
			ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
		}
		if (pictures && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
			static float drawnAt = 0;
			if (v != drawnAt)
				drawnAt = v, s_gen++;
		}
	};
	auto by = [&](const char* key, const char* less, const char* more) {
		const float v = DialValue(key);
		return std::fabs(v) < 0.1f ? Words{"Ordinary.", false} : Words{v < 0 ? less : more, std::fabs(v) > 0.7f};
	};
	body("lifespan", "Lifespan", "Short", "Long", {life[6] > 0 ? "About " + HoursText(life[6]) + " of play." : "They do not age.", false}, "How long they live, and how long each stage of life lasts.");
	body("size", "Size", "Small", "Large", {fmt::format("{:.0f}% of the usual.", 100 * (DialValue("size") > 0 ? 1 + 0.3f * DialValue("size") : 1 + 0.25f * DialValue("size"))), false}, "How large their pictures are made. It is in the pictures, so it comes with their parts, not their other genes.", true);
	body("metabolism", "Metabolism", "Slow", "Fast", by("metabolism", "Slow and thrifty.", "Burns food fast; heals sooner."), "How fast their organs run. Fast: they eat more, and heal and recover sooner.");
	body("immunity", "Immunity", "Sickly", "Robust", by("immunity", "Slow to get well.", "Soon shakes off illness."), "How fast they make antibodies when they are ill.");
	body("fertility", "Fertility", "Rarely", "Often", by("fertility", "Slow to have young.", "Quick to have young."), "How likely a mating is to give an egg: how fertile the females are, and how soon they are again.");
	Row("Seasons", "Even", "Strong", t.season.middle, -2, 2, 0, &t.season.spread, HowMuch(t.season.middle, "even through the year", "changed by the seasons"), "How much the seasons change them: eating more before winter, sleeping more in it.", words);
	Row("Warmth", "The cold", "The heat", t.warmth.middle, -2, 2, 0, &t.warmth.spread, HowMuch(t.warmth.middle, "fond of the cold", "fond of the heat"), "How warm they like it. They feel the heat later and the cold sooner, or the other way round, and have most young where it suits them.", words);
	ImGui::PopStyleVar();
	ImGui::Spacing();
	Heading("Their life, in hours of play");
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float w = ImGui::GetContentRegionAvail().x - 8, total = std::max(0.01f, life[6]);
		static const ImU32 cols[7] = {IM_COL32(110, 150, 214, 255), IM_COL32(104, 178, 150, 255), IM_COL32(166, 190, 110, 255), IM_COL32(212, 180, 92, 255), IM_COL32(218, 142, 82, 255), IM_COL32(178, 108, 92, 255), IM_COL32(138, 110, 124, 255)};
		float from = 0;
		for (int i = 0; i < 7; i++) {
			const float x0 = p.x + w * from / total, x1 = p.x + w * std::min(1.f, life[i] / total);
			from = std::max(from, life[i]);
			if (x1 <= x0)
				continue;
			dl->AddRectFilled(ImVec2(x0, p.y), ImVec2(x1 - 1, p.y + 20), cols[i]);
			if (ImGui::CalcTextSize(AGES[i]).x + 6 < x1 - x0)
				dl->AddText(ImVec2(x0 + 4, p.y + 3), IM_COL32(24, 24, 28, 255), AGES[i]);
		}
		ImGui::Dummy(ImVec2(w, 20));
	}
	ImGui::Spacing();
	auto changes = ChangesInWords();
	Heading(fmt::format("Changed from {}", s_proj.genomeFile.empty() ? "an ordinary one" : s_proj.genomeLabel).c_str());
	if (changes.empty())
		Hint("Nothing yet: as they come. The breed's founders have all this; their young inherit it as any creature does.");
	else {
		Along(ButtonWidth("Undo all changes"), 20);
		if (ImGui::SmallButton("Undo all changes")) {
			Change();
			s_proj.dials.clear();
			s_proj.cutGenes.clear(), s_proj.geneBytes.clear(), s_proj.addedGenes.clear();
			s_proj.milkOnly = false;
			t.temperament = {}, t.mind = {}, t.season = {}, t.warmth = {};
			t.ageing = {}, t.brainGrowth = {}, t.brainResilience = {}, t.ways.clear(), t.quirks.clear(), t.stock = 0;
			std::erase_if(t.founders, [](auto& f) { return HealthGene(f.first); });
			Changed();
		}
		std::string all;
		for (auto& c : changes)
			all += (all.empty() ? "" : "; ") + c;
		ImGui::PushTextWrapPos(0);
		ImGui::TextUnformatted((all + ".").c_str());
		ImGui::PopTextWrapPos();
	}
	ImGui::EndChild();
}

// ---- Body and gifts ----------------------------------------------------------------------

BreedTraits::Gift* GiftOf(const std::string& key) {
	for (auto& g : s_proj.traits.gifts)
		if (g.key == key)
			return &g;
	return nullptr;
}

void Bar(const char* name, float times, const char* less, const char* more, bool lessIsGood = true) {
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(name);
	ImGui::SameLine(130);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const float w = std::clamp(ImGui::GetContentRegionAvail().x - TextWidth("a little more") - 12, 60.f, 190.f), mid = p.x + w / 2, h = ImGui::GetFrameHeight();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p + ImVec2(0, 5), p + ImVec2(w, h - 5), IM_COL32(44, 46, 54, 255));
	const float x = std::clamp(std::log(times) / std::log(3.f), -1.f, 1.f) * w / 2;
	const bool good = (x < 0) == lessIsGood;
	dl->AddRectFilled(ImVec2(std::min(mid, mid + x), p.y + 5), ImVec2(std::max(mid, mid + x), p.y + h - 5), good ? GREEN : IM_COL32(210, 130, 90, 255));
	dl->AddLine(ImVec2(mid, p.y + 2), ImVec2(mid, p.y + h - 2), IM_COL32(230, 230, 230, 255));
	ImGui::Dummy(ImVec2(w, h));
	ImGui::SameLine();
	ImGui::AlignTextToFramePadding();
	const float a = std::fabs(times - 1);
	ImGui::TextDisabled("%s", a < 0.03f ? "as usual" : fmt::format("{}{}", a < 0.2f ? "a little " : a > 0.6f ? "much " : "", times < 1 ? less : more).c_str());
}

void Odds(const char* name, float share, const std::string& note) {
	ImGui::TextUnformatted(name);
	ImGui::SameLine(110);
	const std::string s = share >= 0.999f ? "every one" : share <= 0.001f ? "none" : std::fabs(share - 0.5f) < 0.02f ? "about half" : fmt::format("{:.0f} in 100", share * 100);
	if (share > 0.001f)
		ImGui::TextColored(ImColor(GREEN), "%s", s.c_str());
	else
		ImGui::TextDisabled("%s", s.c_str());
	ImGui::SameLine(200);
	ImGui::PushTextWrapPos(0);
	ImGui::TextDisabled("%s", note.c_str());
	ImGui::PopTextWrapPos();
}

int Breathes() { // (0 air, 1 both, 2 water)
	return s_proj.dials.count("breathes") ? s_proj.dials.at("breathes") : 0;
}

void AbilitiesPanel() {
	BreedTraits::Traits& t = s_proj.traits;
	const float indent = 100;
	auto label = [&](const char* text) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(text);
		ImGui::SameLine(indent);
	};
	auto note = [&](const char* text) {
		ImGui::SetCursorPosX(indent);
		Hint(text);
	};
	Heading("Getting about");
	label("Flight");
	ImGui::SetNextItemWidth(std::min(170.f, ImGui::GetContentRegionAvail().x));
	if (ImGui::BeginCombo("##flight", Flight::styleName(t.flight))) {
		for (int s = 0; s < Flight::STYLE_COUNT; s++)
			if (ImGui::Selectable(Flight::styleName(s), s == t.flight) && s != t.flight) {
				Change();
				t.flight = s;
				Changed();
			}
		ImGui::EndCombo();
	}
	if (t.flight) {
		ImGui::SetCursorPosX(indent);
		for (int n = 1; n <= 2; n++) {
			if (Choice(n == 1 ? "One copy" : "Two copies", t.flightCopies == n) && t.flightCopies != n) {
				Change();
				t.flightCopies = n;
				ChangedText();
			}
			ImGui::SameLine(0, 4);
		}
		ImGui::NewLine();
		note(t.flightCopies == 1 ? "Weak fliers; half of their young by others can fly." : "Strong fliers. They need \"Creatures can fly\" in the player's world.");
	} else
		note(t.hops ? "They hop, climb, and swim." : "They walk, climb, and swim.");
	label("Hopping");
	ImGui::SetNextItemWidth(std::min(200.f, ImGui::GetContentRegionAvail().x));
	if (ImGui::BeginCombo("##hopping", Hopping::styleName(t.hops))) {
		for (int s = 0; s < Hopping::STYLE_COUNT; s++)
			if (ImGui::Selectable(Hopping::styleName(s), s == t.hops) && s != t.hops) {
				Change();
				t.hops = s;
				Changed();
			}
		ImGui::EndCombo();
	}
	if (t.hops) {
		ImGui::SetCursorPosX(indent);
		for (int n = 1; n <= 2; n++) {
			if (Choice(fmt::format("{}##hops", n == 1 ? "One copy" : "Two copies").c_str(), t.hopCopies == n) && t.hopCopies != n) {
				Change();
				t.hopCopies = n;
				ChangedText();
			}
			ImGui::SameLine(0, 4);
		}
		ImGui::NewLine();
		note(fmt::format("{} {} \"Creatures can hop\" must be ticked in the player's world.", HopWords(t.hops), t.hopCopies == 1 ? "Lower and shorter hops; half of their young by others can hop." : "Full hops.").c_str());
	} else
		note("They get about on foot.");
	label("Breathes");
	const int breathes = Breathes();
	static const char* kinds[] = {"Air only", "Air and water", "Water only"};
	ImGui::SetNextItemWidth(std::min(170.f, ImGui::GetContentRegionAvail().x));
	if (ImGui::BeginCombo("##breathes", kinds[std::clamp(breathes, 0, 2)])) {
		for (int k = 0; k < 3; k++)
			if (ImGui::Selectable(kinds[k], k == breathes) && k != breathes) {
				Change();
				if (k)
					s_proj.dials["breathes"] = k;
				else
					s_proj.dials.erase("breathes");
				ChangedText();
			}
		ImGui::EndCombo();
	}
	note(breathes == 0 ? "They drown if they stay under." : breathes == 1 ? "Amphibians: they never drown, and must go back to the water before they dry out." : "They live in the water, and suffocate out of it: hatch them there.");
	label("In the water");
	note("Legs swim, and walk the sea bed if they breathe water. Draw a fish's tail as the legs and feet, and the game sees it: they always swim, and grow legs on land.");
	ImGui::Spacing();
	Heading("Raising young");
	label("Rich milk");
	const int milk = t.founders.count("richmilk") ? (int)std::lround(t.founders.at("richmilk") * 2) : -1;
	static const char* copies[] = {"By chance", "None", "One copy", "Two copies"};
	ImGui::SetNextItemWidth(std::min(170.f, ImGui::GetContentRegionAvail().x));
	if (ImGui::BeginCombo("##milk", copies[milk + 1])) {
		for (int k = -1; k <= 2; k++)
			if (ImGui::Selectable(copies[k + 1], k == milk) && k != milk) {
				Change();
				if (k < 0)
					t.founders.erase("richmilk");
				else
					t.founders["richmilk"] = k / 2.0f;
				ChangedText();
			}
		ImGui::EndCombo();
	}
	note(milk == 2 ? "Their milk is enough for a baby to live on." : milk == 1 ? "Their milk tops up a baby's food." : milk == 0 ? "They nurse little." : "As any creature: some have it, most have not.");
	label("Babies eat");
	for (bool only : {false, true}) {
		if (Choice(only ? "Milk only" : "Any food", s_proj.milkOnly == only) && s_proj.milkOnly != only) {
			Change();
			s_proj.milkOnly = only;
			if (only)
				t.founders["richmilk"] = 1; // (or none of them could be raised)
			ChangedText();
		}
		ImGui::SameLine(0, 4);
	}
	ImGui::NewLine();
	note(s_proj.milkOnly ? "As Kai norns: a baby lives on the milk of its own breed, or the Baby's Milk vendor, until they are a child." : "Babies eat what they find, as most do.");
	// the Milk-seeking gene (owner, 2026-12-30): two copies or none; not set,
	// those who digest milk have it (Heredity.cpp, founderPair)
	label("When hungry");
	const auto seek = t.founders.find("milkseeking");
	const int seeks = seek == t.founders.end() ? -1 : seek->second > 0 ? 1 : 0;
	static const char* seeking[] = {"As their food asks", "Do not look for milk", "Look for milk"};
	ImGui::SetNextItemWidth(std::min(190.f, ImGui::GetContentRegionAvail().x));
	if (ImGui::BeginCombo("##seekmilk", seeking[seeks + 1])) {
		for (int k = -1; k <= 1; k++)
			if (ImGui::Selectable(seeking[k + 1], k == seeks) && k != seeks) {
				Change();
				if (k < 0)
					t.founders.erase("milkseeking");
				else
					t.founders["milkseeking"] = (float)k;
				ChangedText();
			}
		ImGui::EndCombo();
	}
	note(seeks == 1 ? "A hungry baby goes to find a parent who can feed them, a bottle, or the Baby's Milk vendor." : seeks == 0 ? "They drink only the milk they come across." : "Babies who live on milk go to find it, as Kai norns' do. Others do not.");
}

void GiftsPanel() {
	BreedTraits::Traits& t = s_proj.traits;
	Heading("Gifts, and what they cost");
	Hint("The same changes lightning and the Cryolab make, with the same costs. They hatch with them, for life, and pass them down.");
	BeginPanel("giftlist", ImVec2(0, -178));
	// (those chosen first)
	std::vector<const Lightning::EffectInfo*> list;
	for (int pass = 0; pass < 2; pass++)
		for (auto kind : {Lightning::Kind::POWER, Lightning::Kind::TIMED})
			for (auto& e : Lightning::catalogue())
				if (e.kind == kind && (GiftOf(e.key) != nullptr) == (pass == 0))
					list.push_back(&e);
	static std::vector<std::string> order; // (kept while the page is up, so a tick does not move the list under the mouse)
	static double seen = -10;
	if (ImGui::GetTime() - seen > 0.5 || order.size() != list.size()) {
		order.clear();
		for (auto* e : list)
			order.push_back(e->key);
	}
	seen = ImGui::GetTime();
	for (auto& key : order) {
		const Lightning::EffectInfo* e = Lightning::findEffect(key);
		BreedTraits::Gift* g = GiftOf(key);
		bool has = g != nullptr;
		ImGui::PushID(key.c_str());
		if (ImGui::Checkbox(e->name, &has)) {
			Change();
			if (has) {
				// (a giant is not tiny too, nor squeaky croaky, nor quick dazed)
				for (auto [a, b] : {std::pair<const char*, const char*>{"giant", "tiny"}, {"squeaky", "croaky"}, {"fast", "slow"}})
					for (auto [mine, other] : {std::pair{a, b}, std::pair{b, a}})
						if (key == mine)
							std::erase_if(t.gifts, [&](auto& x) { return x.key == other; });
				t.gifts.push_back({key, "", false, 2});
			} else
				std::erase_if(t.gifts, [&](auto& x) { return x.key == key; });
			ChangedText();
			g = GiftOf(key);
		}
		if (g) {
			const float at = ImGui::GetContentRegionMax().x - 160;
			if (ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 4 <= at)
				ImGui::SameLine(at);
			else // (under a long name)
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24);
			for (bool r : {false, true}) {
				if (Choice(r ? "Recessive" : "Dominant", g->recessive == r) && g->recessive != r) {
					Change();
					g->recessive = r;
					ChangedText();
				}
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("%s", r ? "Shows only with two copies: young by another breed carry it unseen, and it can come out generations later." : "One copy is enough: every one of their young shows it.");
				ImGui::SameLine(0, 4);
			}
			ImGui::NewLine();
		}
		ImGui::Indent(24);
		ImGui::PushTextWrapPos(0);
		ImGui::TextColored(g ? ImVec4(0.9f, 0.9f, 0.9f, 1) : ImVec4(0.58f, 0.58f, 0.62f, 1), "%s", e->description);
		if (key == "ageless")
			ImGui::TextColored(ImColor(RED), "Not for a breed that must breed: they can have no young.");
		ImGui::PopTextWrapPos();
		ImGui::Unindent(24);
		ImGui::PopID();
	}
	ImGui::EndChild();
	ImGui::Separator();
	{
		std::string word = SpeciesWord(s_proj.species);
		word[0] = (char)std::tolower(word[0]);
		Heading(fmt::format("All together, against an ordinary {}", word).c_str());
		Lightning::DriveCosts c;
		for (auto& g : t.gifts)
			c.add(g.key);
		const float fast = 1 + 0.4f * DialValue("metabolism");
		Bar("Food needed", c.up[3] / c.down[3] * fast, "less", "more");
		Bar("Feels the cold", c.up[4] * std::exp(s_gains[3]), "less", "more");
		Bar("Thirst", c.up[16] * std::exp(s_gains[15]), "less", "more");
		Bar("Sleepiness", c.up[7] * std::exp(s_gains[6]), "less", "more");
		Bar("Tires", c.up[6] * std::exp(s_gains[5]), "less", "more");
	}
}

void YoungPanel() {
	const BreedTraits::Traits& t = s_proj.traits;
	const int breathes = Breathes();
	Heading("Their young");
	static int other = 0;
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("One of them, and");
	Along(ButtonWidth("one from another breed") + ImGui::GetFrameHeight());
	ImGui::SetNextItemWidth(-1);
	const char* others[] = {"one from the same breed", "one from another breed"};
	static bool chosen = false;
	if (!chosen)
		other = 1, chosen = true;
	ImGui::Combo("##other", &other, others, 2);
	ImGui::Spacing();
	ImGui::TextColored(ImColor(GOLD), "Each of their babies");
	// (the chance each parent passes a copy on; the other breed has none)
	auto odds = [&](float mine, bool twoNeeded) {
		const float theirs = other == 0 ? mine : 0;
		const float two = mine * theirs, any = mine + theirs - two;
		return std::pair{twoNeeded ? two : any, twoNeeded ? any - two : 0.0f}; // shows, carries unseen
	};
	auto unseen = [](float c) { return c > 0.999f ? std::string("all carry it unseen") : c > 0.001f ? fmt::format("{:.0f} in 100 carry it unseen", c * 100) : std::string(); };
	if (t.flight) {
		auto [s, c] = odds(t.flightCopies / 2.0f, false);
		Odds("Flight", s, other == 1 ? "weak fliers: one copy" : "");
	}
	if (t.hops) {
		auto [s, c] = odds(t.hopCopies / 2.0f, false);
		Odds("Hopping", s, other == 1 ? "weak hoppers: one copy" : "");
	}
	if (breathes)
		Odds(breathes == 1 ? "Breathe both" : "Breathe water", other == 0 ? 1.f : 0.5f, other == 1 ? "by which parent's lungs they get" : "");
	for (auto& g : t.gifts) {
		auto [s, c] = odds(g.copies / 2.0f, g.recessive);
		const Lightning::EffectInfo* e = Lightning::findEffect(g.key);
		if (e)
			Odds(e->name, s, g.recessive ? unseen(c) : "one copy is enough");
	}
	for (auto& [key, share] : t.founders)
		if (const Heredity::Locus* l = Heredity::findLocus(key); l && share > 0) {
			auto [s, c] = odds(share, l->dominance == Heredity::RECESSIVE);
			Odds(l->name, s, l->dominance == Heredity::RECESSIVE ? unseen(c) : l->dominance == Heredity::PARTIAL ? "more with two copies" : "");
		}
	if (!t.flight && !t.hops && !breathes && t.gifts.empty() && !BreedTraits::foundersSet(t))
		Hint("Choose a gift, a way to fly or hop, or a colour morph (Colour tab), and this shows who gets them.");
	ImGui::Spacing();
	bool recessive = false;
	for (auto& g : t.gifts)
		recessive |= g.recessive;
	if (recessive) {
		ImGui::TextColored(ImColor(GOLD), "A gift can skip a generation");
		Hint("Two creatures who each carry one copy of a recessive gift show nothing of it. Of their babies, one in four shows it, two carry it unseen, and one has none.");
		const ImVec2 p = ImGui::GetCursorScreenPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		static const char* who[] = {"shows it", "carries it", "carries it", "neither"};
		const int across = ImGui::GetContentRegionAvail().x / 4 - 4 < 72 ? 2 : 4; // (room for the words under each)
		const float w = std::floor(std::min(84.f, ImGui::GetContentRegionAvail().x / across - 4));
		static int gen = 0, was = -1;
		if (was != s_gen)
			was = s_gen, gen++;
		const Tex& tex = TexOf("genome/baby", was == s_gen && gen ? Compose(0, true, WalkPoses(0, true)[0]) : Pic(), gen);
		for (int i = 0; i < 4; i++) {
			const ImVec2 a = p + ImVec2(i % across * (w + 4), i / across * 96), b = a + ImVec2(w, 92);
			dl->AddRectFilled(a, b, IM_COL32(34, 36, 44, 255));
			if (i == 0)
				dl->AddRect(a, b, GOLD);
			ImVec2 corner;
			FitPic(dl, tex, a + ImVec2(4, 4), b - ImVec2(4, 20), 2, corner);
			const ImVec2 ts = ImGui::CalcTextSize(who[i]);
			dl->AddText(ImVec2(a.x + (w - ts.x) / 2, b.y - 17), i == 0 ? GOLD : IM_COL32(150, 150, 156, 255), who[i]);
		}
		ImGui::Dummy(ImVec2(0, 96 * (4 / across)));
	}
}

void BodyPage() {
	MakeGenes();
	const float full = ImGui::GetContentRegionAvail().x;
	const bool narrow = full < 1040; // (two columns: their young under their abilities)
	BeginPanel("about", ImVec2(narrow ? std::max(290.f, full * 0.42f) : full * 0.30f, 0), ImGuiChildFlags_Borders);
	AbilitiesPanel();
	if (narrow) {
		ImGui::Spacing();
		ImGui::Separator();
		YoungPanel();
	}
	ImGui::EndChild();
	ImGui::SameLine();
	BeginPanel("gifts", ImVec2(narrow ? 0 : full * 0.40f, 0), ImGuiChildFlags_Borders);
	GiftsPanel();
	ImGui::EndChild();
	if (narrow)
		return;
	ImGui::SameLine();
	BeginPanel("young", ImVec2(0, 0), ImGuiChildFlags_Borders);
	YoungPanel();
	ImGui::EndChild();
}

// ---- Habits and family -------------------------------------------------------------------

void HabitsPage() {
	MakeGenes();
	BreedTraits::Traits& t = s_proj.traits;
	const float full = ImGui::GetContentRegionAvail().x;
	const bool narrow = full < 1040;
	const float wide = narrow ? full - ImGui::GetStyle().ScrollbarSize : std::floor(full * 0.54f), top = ImGui::GetCursorPosY();
	const int own = HabitsOfKind(), now = HabitsNow();
	static const char* const whose[] = {"None, as norns", "Bulbous grendels'", "Boney grendels'", "Grouchy grendels'", "Ettins'"};
	BeginPanel("habits", ImVec2(narrow ? 0 : wide - 8, 0));
	s_dialWide = std::clamp(wide - 8 - 286 - 24 - 150, 150.f, 260.f);
	const float words = wide - 8 - 286 - s_dialWide - 24;
	Heading("Habits");
	Hint("What grendels and ettins do by nature, each a gene. Any breed can have any of them, as strong as you like. Their young by a creature without a habit have it about half as strong.");
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("All of them at once");
	ImGui::SameLine(160);
	ImGui::SetNextItemWidth(190);
	if (ImGui::BeginCombo("##whose", now < 0 ? "a mixture" : whose[now])) {
		for (int k = 0; k < 5; k++)
			if (ImGui::Selectable(fmt::format("{}{}", whose[k], k == own ? " (their own)" : "").c_str(), k == now) && k != now)
				BeHabits(k);
		ImGui::EndCombo();
	}
	for (int w = 0; w < ::Nature::WAYS; w++) {
		// (a heading for each group of kinds whose usual habits they are)
		std::string of;
		static const char* const kinds[] = {"norns", "bulbous grendels", "Boney grendels", "Grouchy grendels", "ettins"};
		auto group = [](int way) {
			int g = 0;
			for (int k = 0; k < 5; k++)
				g |= (way >= 0 && ::Nature::usual((::Nature::Kind)k, way) > 0) << k;
			return g;
		};
		if (const int g = group(w); g != group(w - 1)) {
			if (g == 31)
				of = "Usual in every kind";
			for (int k = 0; k < 5 && g != 31; k++)
				if (g >> k & 1)
					of += (of.empty() ? "Usual in " : g >> (k + 1) ? ", " : " and ") + std::string(kinds[k]);
			ImGui::Spacing();
			ImGui::TextColored(ImColor(GOLD), "%s", of.c_str());
		}
		const float usual = ::Nature::usual((::Nature::Kind)own, w);
		float v = HabitNow(w);
		const Words says{v < 0.1f ? "Never." : v < 0.7f ? "A little." : v <= 1.3f ? "Yes." : "Strongly.", std::fabs(v - usual) > 0.3f};
		ImGui::PushID(w);
		if (Row(::Nature::wayName(w), "Never", "Strongly", v, 0, 2, usual, nullptr, says, ::Nature::waySays(w), words)) {
			SetHabit(w, v < 0.1f ? 0 : v);
			ChangedText(!ImGui::IsMouseDown(ImGuiMouseButton_Left));
		}
		ImGui::PopID();
	}
	ImGui::Spacing();
	if (!narrow) {
		ImGui::EndChild();
		ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + wide, top));
		BeginPanel("family", ImVec2(0, 0));
		s_dialWide = std::clamp(full - wide - 286 - 24 - 90, 90.f, 176.f);
	}
	const float beside = narrow ? words : std::max(80.f, full - wide - 286 - s_dialWide - 24);
	Heading("Growing up");
	auto grow = [&](const char* name, const char* low, const char* high, BreedTraits::Draw& d, const char* lowWord, const char* highWord, const char* about) {
		Row(name, low, high, d.middle, -2, 2, 0, &d.spread, HowMuch(d.middle, lowWord, highWord), about, beside);
	};
	grow("Ageing", "Early", "Late", t.ageing, "early", "late", "How soon they age, beside others with the same lifespan: up to a twelfth sooner or later. Lifespan, on the Nature page, changes much more.");
	grow("Young brain", "Small", "Grown", t.brainGrowth, "less grown", "more grown", "How far their brain has grown when they hatch. It goes on growing as they learn and play.");
	grow("Resilience", "Fragile", "Hardy", t.brainResilience, "fragile", "hardy", "How well their brain stands up to illness, injury, and old age.");
	ImGui::Spacing();
	Heading("Founding stock");
	for (auto [name, n] : {std::pair<const char*, int>{"Unrelated", 0}, {"A small herd", 8}, {"One family", 4}}) {
		if (n)
			Along(ButtonWidth(name));
		if (Choice(name, t.stock == n) && t.stock != n) {
			Change();
			t.stock = n;
			ChangedText();
		}
	}
	Hint(t.stock == 0 ? "The creatures who hatch from the breed's eggs are no kin. Their young are healthy unless you breed close relatives." : t.stock > 4 ? "They come from eight ancestors, as a rare breed might: any two are kin, as cousins are. Bring in others now and then." : "They come from four ancestors: any two are as brother and sister. Bred only with each other, the line weakens within a few generations.");
	ImGui::Spacing();
	Heading("Hidden weaknesses");
	Hint("Harmful genes, carried unseen: only a creature with two copies is ill from one. They come out when close relatives breed.");
	static const std::vector<std::pair<const char*, float>> carried = {{"By chance, as any", -1}, {"None carry it", 0}, {"Half carry it", 0.25f}, {"All carry it", 0.5f}};
	for (auto& l : Heredity::loci()) {
		if (!HealthGene(l.key))
			continue;
		auto it = t.founders.find(l.key);
		int is = 0;
		for (size_t k = 1; k < carried.size(); k++)
			if (it != t.founders.end() && std::fabs(it->second - carried[k].second) < 0.01f)
				is = (int)k;
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(l.name);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", l.description);
		ImGui::SameLine(150);
		ImGui::SetNextItemWidth(std::min(190.f, ImGui::GetContentRegionAvail().x));
		if (ImGui::BeginCombo(fmt::format("##{}", l.key).c_str(), carried[is].first)) {
			for (size_t k = 0; k < carried.size(); k++)
				if (ImGui::Selectable(carried[k].first, (int)k == is) && (int)k != is) {
					Change();
					if (k == 0)
						t.founders.erase(l.key);
					else
						t.founders[l.key] = carried[k].second;
					ChangedText();
				}
			ImGui::EndCombo();
		}
	}
	ImGui::EndChild();
}

// ---- Quirks ----------------------------------------------------------------------------------

// (Quirks.h: a hundred of them, each as usual, never, for some, or for all)
void QuirksPage() {
	BreedTraits::Traits& t = s_proj.traits;
	static char find[48] = "";
	static bool onlySet = false;
	Hint("Small ways to be different from the rest. Creatures come by a few of their own; here you say which this breed never has, and which it always has. What you set is in their genes, and passed on.");
	ImGui::SetNextItemWidth(220);
	ImGui::InputTextWithHint("##find", "Find", find, sizeof find);
	ImGui::SameLine(0, 12);
	ImGui::Checkbox("Only those I have set", &onlySet);
	if (!t.quirks.empty()) {
		ImGui::SameLine(0, 12);
		if (ImGui::Button("All as usual")) {
			Change();
			t.quirks.clear();
			ChangedText();
		}
	}
	ImGui::Spacing();
	auto lower = [](const std::string& s) { return UiLanguage::forSearch(s); };
	const std::string want = lower(find);
	BeginPanel("quirks", ImVec2(0, 0));
	static const char* const how[] = {"Runs in families: a parent with it gives it to about half their young.", "Partly inherited: likelier with a parent who has it.", "Pure chance: a baby has it or not, whatever their parents. Set here, it is passed on.", "Learned: something they live through teaches it. Set to From birth, they need no lesson."};
	bool any = false;
	for (int o = 0; o < 4; o++) {
		std::vector<int> of;
		for (int q = 0; q < Quirks::QUIRKS; q++)
			if (Quirks::origin(q) == o && Quirks::fits(q, s_proj.species + 1) && (!onlySet || t.quirks.count(Quirks::key(q))) && (want.empty() || lower(UiLanguage::searched(Quirks::name(q)) + " " + UiLanguage::searched(Quirks::says(q))).find(want) != std::string::npos))
				of.push_back(q);
		if (of.empty())
			continue;
		any = true;
		std::sort(of.begin(), of.end(), [](int a, int b) { return std::string(Quirks::name(a)) < Quirks::name(b); });
		Heading(Quirks::originName((Quirks::Origin)o));
		Hint(how[o]);
		if (!ImGui::BeginTable(fmt::format("quirks{}", o).c_str(), 3, ImGuiTableFlags_RowBg))
			continue;
		ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, 170);
		ImGui::TableSetupColumn("set", ImGuiTableColumnFlags_WidthFixed, 150);
		ImGui::TableSetupColumn("says", ImGuiTableColumnFlags_WidthStretch);
		// (in the order of BreedTraits::QuirkSetting, but for "as usual")
		const bool learned = o == Quirks::LEARNED;
		const std::vector<std::pair<const char*, int>> choices = learned ? std::vector<std::pair<const char*, int>>{{"As usual", -1}, {"Never", BreedTraits::QUIRK_NEVER}, {"Easily", BreedTraits::QUIRK_EASILY}, {"From birth", BreedTraits::QUIRK_ALWAYS}}
																		 : std::vector<std::pair<const char*, int>>{{"As usual", -1}, {"Never", BreedTraits::QUIRK_NEVER}, {"Half of them", BreedTraits::QUIRK_SOMETIMES}, {"All of them", BreedTraits::QUIRK_ALWAYS}};
		for (int q : of) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			auto it = t.quirks.find(Quirks::key(q));
			const int now = it == t.quirks.end() ? -1 : it->second;
			ImGui::AlignTextToFramePadding();
			if (now >= 0)
				ImGui::TextColored(ImColor(GOLD), "%s", Quirks::name(q));
			else
				ImGui::TextUnformatted(Quirks::name(q));
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-1);
			const char* is = "As usual";
			for (auto& [word, v] : choices)
				if (v == now)
					is = word;
			if (ImGui::BeginCombo(fmt::format("##{}", Quirks::key(q)).c_str(), is)) {
				for (auto& [word, v] : choices)
					if (ImGui::Selectable(word, v == now) && v != now)
						SetQuirk(q, v);
				ImGui::EndCombo();
			}
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::PushTextWrapPos(0);
			ImGui::TextUnformatted(Quirks::says(q));
			ImGui::PopTextWrapPos();
		}
		ImGui::EndTable();
		ImGui::Spacing();
	}
	if (!any)
		ImGui::TextDisabled(want.empty() ? "None set: they come by quirks as any creature does." : "No quirk by that name.");
	ImGui::EndChild();
}

// ---- Every gene --------------------------------------------------------------------------

const char* KindOf(const RawGene& g) {
	static const char* brain[] = {"Brain lobe", "Brain organ"};
	static const char* chemistry[] = {"Receptor", "Emitter", "Reaction", "Half-lives", "Starting amount"};
	static const char* creature[] = {"Stimulus", "Genus", "Appearance", "Pose", "Gait", "Instinct", "Pigment", "Pigment bleed"};
	const int s = g.b[1];
	switch (g.b[0]) {
		case 0: return s < 2 ? brain[s] : "Brain";
		case 1: return s < 5 ? chemistry[s] : "Chemistry";
		case 2: return s < 8 ? creature[s] : "Creature";
		case 3: return "Organ";
	}
	return "Unknown";
}

// the names of a gene's own bytes ("" from where they have none)
std::vector<std::string> ByteNames(const RawGene& g) {
	const int t = g.b[0], s = g.b[1];
	if (t == 1 && s == 0)
		return {"Organ", "Tissue", "Place", "Chemical", "Threshold", "Nominal", "Gain", "Flags"};
	if (t == 1 && s == 1)
		return {"Organ", "Tissue", "Place", "Chemical", "Threshold", "Rate", "Gain", "Flags"};
	if (t == 1 && s == 2)
		return {"Takes: amount", "Takes: chemical", "And: amount", "And: chemical", "Makes: amount", "Makes: chemical", "And: amount ", "And: chemical ", "Rate"};
	if (t == 1 && s == 4)
		return {"Chemical", "Amount"};
	if (t == 1 && s == 3) {
		std::vector<std::string> n;
		auto& names = KitChemicalNames();
		for (int i = 0; i < 256; i++)
			n.push_back(i < (int)names.size() && names[i].size() > 1 ? names[i] : fmt::format("Chemical {}", i));
		return n;
	}
	if (t == 2 && s == 0)
		return {"Stimulus", "Significance", "Sense", "Intensity", "Flags", "Chemical 1", "Amount 1", "Chemical 2", "Amount 2", "Chemical 3", "Amount 3", "Chemical 4", "Amount 4"};
	if (t == 2 && s == 1)
		return {"Kind"};
	if (t == 2 && s == 2)
		return {"Part", "Breed", "Kind"};
	if (t == 2 && s == 5)
		return {"Lobe 1", "Cell 1", "Lobe 2", "Cell 2", "Lobe 3", "Cell 3", "Action", "Drive", "Strength"};
	if (t == 2 && s == 6)
		return {"Colour (0 red, 1 green, 2 blue)", "Amount"};
	if (t == 2 && s == 7)
		return {"Turn", "Red-blue swap"};
	if (t == 3)
		return {"Clock rate", "Damage rate", "Life force", "Starts at", "Harm without energy"};
	return {};
}

// in words, for the kinds the Science Kit says nothing of
std::string AlsoSays(const RawGene& g) {
	const uint8_t* d = g.b.data() + DATA;
	const size_t n = g.b.size() - DATA;
	if (g.b[0] == 2)
		switch (g.b[1]) {
			case 1: return n ? SpeciesWord(d[0]) : "";
			case 2: {
				static const char* parts[] = {"Head", "Body", "Legs", "Arms", "Tail"};
				uint8_t part = n >= 3 ? d[0] : 255;
				uint16_t species = n >= 3 ? d[2] : 0;
				creatureAppearanceGene::readFar(g.b[5], part, species); // (a slot of four letters)
				return part < 5 ? fmt::format("{} of {} breed {}", parts[part], SpeciesWord(geneBreedSpecies(species)), breedSlotName(geneBreedSlot(species, d[1]))) : "";
			}
			case 3: return n > 1 ? fmt::format("pose {}: {}", d[0], std::string(d + 1, d + n)) : "";
			case 4: {
				if (n < 2)
					return "";
				std::string s = d[0] == 0 ? "usual gait: poses" : d[0] <= NUM_DRIVES ? fmt::format("gait for {}: poses", DRIVES[d[0] - 1].name) : fmt::format("gait {}: poses", d[0]);
				for (size_t i = 1; i < n && d[i]; i++)
					s += fmt::format(" {}", d[i]);
				return s;
			}
			case 6: return n >= 2 ? fmt::format("{} {}", d[0] == 0 ? "red" : d[0] == 1 ? "green" : "blue", d[1]) : "";
			case 7: return n >= 2 ? fmt::format("hue turn {}, red-blue swap {}", d[0], d[1]) : "";
		}
	if (IsHalfLives(g))
		return "how fast every chemical fades";
	return "";
}

void SetGeneByte(const RawGene& g, int at, int v) {
	Change();
	if (g.added >= 0)
		s_proj.addedGenes[g.added][at] = (uint8_t)v;
	else
		s_proj.geneBytes[{g.from, at}] = v;
	ChangedText();
}

void EveryGene() {
	MakeGenes();
	static char filter[64] = "";
	static int kind = 0, picked = -1;
	static bool changedOnly = false;
	ImGui::SetNextItemWidth(220);
	ImGui::InputTextWithHint("##find", "find (a chemical, a part ...)", filter, sizeof(filter));
	ImGui::SameLine();
	static const char* kinds[] = {"Every kind", "Brain", "Chemistry", "Creature", "Organs"};
	ImGui::SetNextItemWidth(130);
	ImGui::Combo("##kind", &kind, kinds, 5);
	Along(CheckWidth("Only those changed"));
	ImGui::Checkbox("Only those changed", &changedOnly);
	// what each does, in words (the Science Kit's), for the genes in force
	static std::vector<std::string> says;
	static int saysFor = -1;
	if (saysFor != s_textGen || says.size() != s_genes.size()) {
		saysFor = s_textGen;
		says.assign(s_genes.size(), "");
		size_t k = 0;
		for (size_t i = 0; i < s_genes.size(); i++)
			if (!s_genes[i].cut && s_read && k < s_read->genes.size())
				says[i] = KitGeneSummary(s_read->genes[k++].get());
		for (size_t i = 0; i < s_genes.size(); i++)
			if (const std::string s = AlsoSays(s_genes[i]); !s.empty())
				says[i] = s;
	}
	std::vector<int> show;
	const std::string want = UiLanguage::forSearch(filter);
	int inForce = 0;
	for (size_t i = 0; i < s_genes.size(); i++) {
		const RawGene& g = s_genes[i];
		inForce += !g.cut;
		if ((kind && g.b[0] != kind - 1) || (changedOnly && !g.byHand && g.why.empty()))
			continue;
		if (!want.empty()) {
			const std::string text = UiLanguage::searched(KindOf(g)) + " " + UiLanguage::searched(says[i]);
			if (text.find(want) == std::string::npos)
				continue;
		}
		show.push_back((int)i);
	}
	const std::string count = fmt::format("{} genes, {} shown", inForce, show.size());
	Along(TextWidth(count.c_str()));
	ImGui::TextDisabled("%s", count.c_str());
	const float w = ImGui::GetContentRegionAvail().x;
	const bool stacked = w < 760; // (the gene chosen under the list, not beside it)
	if (ImGui::BeginTable("genes", 6, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable, stacked ? ImVec2(0, std::floor(ImGui::GetContentRegionAvail().y * 0.5f)) : ImVec2(w * 0.64f, 0))) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("No.", ImGuiTableColumnFlags_WidthFixed, 40);
		ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, 100);
		ImGui::TableSetupColumn("What it does", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthFixed, UiLanguage::room(74, AGES, 4));
		ImGui::TableSetupColumn("In", ImGuiTableColumnFlags_WidthFixed, 56);
		ImGui::TableSetupColumn("Changed by", ImGuiTableColumnFlags_WidthFixed, 92);
		ImGui::TableHeadersRow();
		ImGui::PushTextWrapPos(0); // (a table that scrolls is a window of its own)
		// (rows as tall as their longest text wrapped, so no list clipper, which
		// needs them all alike; the columns' widths are the last frame's)
		static float wide[6] = {};
		for (int i : show) {
			const RawGene& g = s_genes[i];
			const std::string what = g.cut ? "taken out" : says[i], by = g.added >= 0 ? "added" : g.byHand ? "you" : g.why;
			float high = ImGui::GetTextLineHeight();
			if (wide[2] > 0)
				high = std::max({high, ImGui::CalcTextSize(what.c_str(), nullptr, false, wide[2]).y, ImGui::CalcTextSize(KindOf(g), nullptr, false, wide[1]).y, ImGui::CalcTextSize(by.c_str(), nullptr, false, wide[5]).y});
			ImGui::TableNextRow();
			auto next = [&, c = 0]() mutable {
				ImGui::TableNextColumn();
				wide[c++] = ImGui::GetContentRegionAvail().x;
			};
			next();
			if (ImGui::Selectable(fmt::format("{}##g{}", i + 1, i).c_str(), picked == i, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, high)))
				picked = i;
			next();
			if (g.cut)
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1));
			ImGui::TextUnformatted(KindOf(g));
			next();
			ImGui::TextUnformatted(what.c_str());
			next();
			ImGui::TextUnformatted(g.b[4] < 7 ? AGES[g.b[4]] : "?");
			next();
			ImGui::TextUnformatted((g.b[5] & 32) ? "off" : (g.b[5] & 24) == 8 ? "males" : (g.b[5] & 24) == 16 ? "females" : "both");
			if (g.cut)
				ImGui::PopStyleColor();
			next();
			ImGui::TextColored(ImColor(g.byHand ? GOLD : BLUE), "%s", by.c_str());
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTable();
	}
	if (!stacked)
		ImGui::SameLine();
	BeginPanel("gene", ImVec2(0, 0), ImGuiChildFlags_Borders);
	if (picked < 0 || picked >= (int)s_genes.size()) {
		Heading("One gene");
		Hint("Choose a gene to see its values and change them. The sliders and the Colour tab come first, and a change made here goes over theirs.");
		ImGui::EndChild();
		return;
	}
	const RawGene g = s_genes[picked]; // (a copy: a change makes them all again)
	Heading(fmt::format("Gene {}: {}", picked + 1, KindOf(g)).c_str());
	ImGui::PushTextWrapPos(0);
	if (!says[picked].empty())
		ImGui::TextUnformatted(says[picked].c_str());
	if (!g.why.empty())
		ImGui::TextColored(ImColor(BLUE), "Changed by: %s", g.why.c_str());
	if (g.b[0] == 0)
		ImGui::TextDisabled("Zeetures's mind does not run brain genes, but reads what a lobe is for. They are passed on.");
	ImGui::PopTextWrapPos();
	const bool ours = g.from >= 0 || g.added >= 0; // (not one the Colour tab made)
	if (!ours)
		Hint("The Colour tab made this one: change it there.");
	else {
		if (g.added < 0) {
			if (ImGui::Button(g.cut && g.byHand ? "Put it back" : "Take it out")) {
				Change();
				if (!s_proj.cutGenes.erase(g.from))
					s_proj.cutGenes.insert(g.from);
				ChangedText();
			}
		} else if (ImGui::Button("Take it out")) {
			Change();
			s_proj.addedGenes.erase(s_proj.addedGenes.begin() + g.added);
			ChangedText();
			picked = -1;
			ImGui::EndChild();
			return;
		}
		Along(ButtonWidth("Add another like it"));
		if (ImGui::Button("Add another like it")) {
			Change();
			s_proj.addedGenes.push_back(g.b);
			ChangedText();
			picked = (int)ProjectGenes().size() - 1;
		}
		bool edited = false;
		for (auto& [at, v] : s_proj.geneBytes)
			edited |= g.from >= 0 && at.first == g.from;
		if (edited) {
			Along(ButtonWidth("Undo changes"));
			if (ImGui::Button("Undo changes")) {
				Change();
				std::erase_if(s_proj.geneBytes, [&](auto& e) { return e.first.first == g.from; });
				ChangedText();
			}
		}
	}
	ImGui::Separator();
	ImGui::BeginDisabled(!ours || g.cut);
	ImGui::SetNextItemWidth(130);
	int when = std::min<int>(g.b[4], 6);
	if (ImGui::Combo("Works from", &when, AGES, 7))
		SetGeneByte(g, 4, when);
	int who = (g.b[5] & 24) == 8 ? 1 : (g.b[5] & 24) == 16 ? 2 : 0;
	ImGui::SetNextItemWidth(130);
	if (ImGui::Combo("In", &who, "Both sexes\0Males\0Females\0"))
		SetGeneByte(g, 5, (g.b[5] & ~24) | (who == 1 ? 8 : who == 2 ? 16 : 0));
	for (auto [bit, text] : {std::pair<int, const char*>{1, "Can mutate"}, {2, "Can be doubled"}, {4, "Can be lost"}, {32, "Switched off"}}) {
		bool on = (g.b[5] & bit) != 0;
		if (ImGui::Checkbox(text, &on))
			SetGeneByte(g, 5, g.b[5] ^ bit);
		if (bit == 1 || bit == 4)
			Along(CheckWidth(bit == 1 ? "Can be doubled" : "Switched off"));
	}
	ImGui::Separator();
	auto names = ByteNames(g);
	auto& chemicals = KitChemicalNames();
	if (g.b[0] == 2 && (g.b[1] == 3 || g.b[1] == 4) && g.b.size() > DATA + 1) {
		// a pose is typed as it is written, a gait is a row of poses
		int no = g.b[DATA];
		ImGui::SetNextItemWidth(80);
		if (ImGui::InputInt(g.b[1] == 3 ? "Pose" : "Gait", &no, 1, 10))
			SetGeneByte(g, DATA, std::clamp(no, 0, 255));
		if (g.b[1] == 3) {
			std::string pose(g.b.begin() + DATA + 1, g.b.end());
			char text[64] = "";
			std::snprintf(text, sizeof(text), "%s", pose.c_str());
			if (ImGui::InputText("Letters", text, sizeof(text), ImGuiInputTextFlags_EnterReturnsTrue) && std::strlen(text) == pose.size()) {
				Change();
				for (size_t i = 0; i < pose.size(); i++)
					if (g.added >= 0)
						s_proj.addedGenes[g.added][DATA + 1 + i] = (uint8_t)text[i];
					else if (text[i] != pose[i])
						s_proj.geneBytes[{g.from, (int)(DATA + 1 + i)}] = (uint8_t)text[i];
				ChangedText();
			}
			Hint("Direction, then each part's picture (0-3, X as it is, ? towards, ! away). Press Enter.");
		} else
			for (size_t i = 0; i + DATA + 1 < g.b.size() && i < 8; i++) {
				ImGui::PushID((int)i);
				int v = g.b[DATA + 1 + i];
				ImGui::SetNextItemWidth(60);
				if (ImGui::InputInt("##step", &v, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue))
					SetGeneByte(g, DATA + 1 + (int)i, std::clamp(v, 0, 255));
				ImGui::PopID();
				if (i % 4 != 3)
					Along(60);
			}
	} else {
		for (size_t i = 0; i < names.size() && DATA + i < g.b.size(); i++) {
			ImGui::PushID((int)i);
			// (a part whose breed's slot has four letters: its own three bits,
			// and the slot's five kept as they are)
			const int slotBits = i == 0 && g.b[0] == 2 && g.b[1] == 2 && (g.b[5] & creatureAppearanceGene::FAR_SLOT) ? g.b[DATA] & 248 : 0;
			const int was = g.b[DATA + i] - slotBits;
			int v = was;
			const bool chemical = names[i].find("hemical") != std::string::npos && !(g.b[0] == 1 && g.b[1] == 3);
			const float wide = chemical ? 200 : 100;
			const char* label = names[i].c_str();
			if (ImGui::GetContentRegionAvail().x < wide + ImGui::GetStyle().ItemInnerSpacing.x + TextWidth(label)) // (its name over it)
				ImGui::TextUnformatted(label), label = "##value";
			ImGui::SetNextItemWidth(wide);
			if (chemical) {
				const std::string now = v < (int)chemicals.size() && chemicals[v].size() > 1 ? fmt::format("{} {}", v, chemicals[v]) : fmt::format("{}", v);
				if (ImGui::BeginCombo(label, v == 0 ? "none" : now.c_str())) {
					for (int c = 0; c < 256; c++)
						if (ImGui::Selectable(c == 0 ? "none" : fmt::format("{} {}", c, c < (int)chemicals.size() ? chemicals[c] : "").c_str(), c == v) && c != v)
							SetGeneByte(g, DATA + (int)i, c);
					ImGui::EndCombo();
				}
			} else {
				ImGui::InputInt(label, &v, 1, 16);
				if (ImGui::IsItemDeactivatedAfterEdit() || (v != was && !ImGui::IsItemActive()))
					SetGeneByte(g, DATA + (int)i, slotBits + std::clamp(v, 0, slotBits ? 7 : 255));
			}
			ImGui::PopID();
		}
		if (names.empty())
			Hint(fmt::format("{} bytes, kept as they are.", g.b.size() - DATA).c_str());
	}
	ImGui::EndDisabled();
	ImGui::EndChild();
}

} // namespace

void GenomeTab() {
	static int page = 0;
	ImGui::Spacing();
	static const char* pages[] = {"Nature", "Habits and family", "Quirks", "Body and gifts", "Every gene"};
	static const char* about[] = {"What they are like, and how strongly they feel each need.", "What they do by nature, how they grow up, and how closely the first of them are related.", "Small ways to be different, and who has them.", "What the breed can do, what that costs them, and what their young get.", "The genome itself, gene by gene."};
	for (int i = 0; i < 5; i++) {
		if (Choice(pages[i], page == i) || s_goPage == pages[i])
			page = i, s_goPage.clear();
		ImGui::SameLine(0, 4);
	}
	ImGui::SameLine(0, 14);
	ImGui::TextDisabled("%s", about[page]);
	ImGui::Spacing();
	if (page == 0)
		NaturePage();
	else if (page == 1)
		HabitsPage();
	else if (page == 2)
		QuirksPage();
	else if (page == 3)
		BodyPage();
	else
		EveryGene();
}

} // namespace Openc2eImgui::Builder
