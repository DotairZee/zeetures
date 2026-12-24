// Each kind's own voice: see KindSounds.h. The sounds are ours, made from
// scratch by art/creature_voice.py (none of the game's audio is in them) and
// shipped beside the program in zeetures-art; the names were checked against
// every sound the game has, so the game's folders, looked in first, never
// hold one of them.

#include "KindSounds.h"

#include "Agent.h"
#include "Engine.h"
#include "PathResolver.h"
#include "VoiceData.h"
#include "creatures/BreedTraits.h"
#include "World.h"
#include "caosVM.h"
#include "caosScript.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "common/Random.h"
#include "historyManager.h"

#include <fmt/core.h>
#include <algorithm>
#include <cctype>
#include <map>

namespace KindSounds {

namespace {

bool watching() {
	static const bool w = devenv("OPENC2E_WATCH_KIND_SOUNDS") != nullptr;
	return w;
}

// one of ours is there (zeetures-art); asked once per name
bool have(const std::string& name) {
	static std::map<std::string, bool> known;
	auto it = known.find(name);
	if (it == known.end())
		it = known.emplace(name, !findSoundFile(name + ".wav").empty()).first;
	return it->second;
}

bool isCreature(Agent* a) {
	return a && engine.version == 2 && dynamic_cast<CreatureAgent*>(a) != nullptr;
}

// ours in place of the asked-for sound, or "" to keep it
std::string swapFor(int genus, const std::string& name, int event) {
	const bool hurt = event == 0 || event == 3 || event == 12; // (hit, slapped, hurt: scrp 4 0 0 0/3/12)
	if (genus == 3) { // ettins: the norns' cries, borrowed until now
		if (name == "ow!1" && event == 64)
			return "eflc"; // the flinch
		if (name.size() == 4 && name.compare(0, 3, "ow!") == 0 && name[3] >= '1' && name[3] <= '3')
			return std::string("eow") + name[3];
		if (name.size() == 4 && name.compare(0, 3, "gig") == 0 && name[3] >= '1' && name[3] <= '3')
			return std::string("egl") + name[3]; // (event 2's giggles; event 1 is their own laugh)
		if (name == "snee")
			return "esne";
		if (name == "kis1")
			return "eks1";
		if (name == "kis2")
			return "eks2";
	} else if (genus == 2) { // grendels: their laugh when hurt, their shiver for a sneeze or cough
		if (name == "glaf" && hurt)
			return fmt::format("gyl{}", rand_uint32(1, 3));
		if (name == "gshv" && event == 66)
			return "gsne";
		if (name == "gshv" && event == 67)
			return "gcof";
		if (name == "kis1")
			return "gks1";
		if (name == "kis2")
			return "gks2";
	}
	return "";
}

} // namespace

int eventOf(caosVM* vm) {
	// the event of the script playing the sound when it is the target's own
	// (a creature's script for its slap or sneeze), else -1
	return vm && vm->currentscript && vm->owner && vm->owner == vm->targ ? (int)vm->currentscript->scrp : -1;
}

std::string forScript(Agent* targ, const std::string& asked, int event) {
	if (!isCreature(targ))
		return asked;
	std::string name = asked; // (sound names are matched in any case, as files are found)
	std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	// (Bless You!: a sneeze heard from each kind; this is called only for
	// sounds played on screen)
	if (event == 66 && targ->genus >= 1 && targ->genus <= 3)
		Achievements::noteItem("bless_you", targ->genus == 1 ? "norn" : targ->genus == 2 ? "grendel" : "ettin",
			world.history ? world.history->findMoniker(AgentRef(targ)) : "");
	if (const std::string own = BreedTraits::sound(targ, name, event); !own.empty())
		return own; // (a breed's own sound)
	std::string ours = swapFor(targ->genus, name, event);
	if (ours.empty())
		return asked;
	if (!have(ours)) {
		if (watching())
			fmt::print("* KIND SOUND genus {} event {} (last script {}): {} kept, {} missing\n", (int)targ->genus, event, targ->getLastScript(), asked, ours);
		return asked;
	}
	if (watching())
		fmt::print("* KIND SOUND genus {} event {} (last script {}) unid {}: {} -> {}\n", (int)targ->genus, event, targ->getLastScript(), targ->getUNID(), name, ours);
	return ours;
}

std::string yelp(int genus, int pick) {
	pick = std::clamp(pick, 0, 2);
	const std::string norns = fmt::format("ow!{}", pick + 1);
	const std::string ours = genus == 2 ? fmt::format("gyl{}", pick + 1) : genus == 3 ? fmt::format("eow{}", pick + 1) : "";
	return !ours.empty() && have(ours) ? ours : norns;
}

const char* suckle(int genus) {
	// (the stock sounds the owner chose first, 2026-12-19, are the fallback:
	// the norns' kiss, the grendels' flinch, and lapping water)
	if (genus == 2)
		return have("gsuk") ? "gsuk" : "gslp";
	if (genus == 3)
		return have("esuk") ? "esuk" : "lap1";
	return have("nsuk") ? "nsuk" : "kis1";
}

// ---- the ettin tongue ----------------------------------------------------------

bool classicEttinVoice() {
	return readPlayerSetting("classic-ettin-voice") == "1"; // (off by default)
}

std::shared_ptr<VoiceData> ettinVoice() {
	// 32 entries, as a .vce file has them: four pauses between words, seven
	// sounds that start a word, seven that end one, and fourteen for the
	// middle (seven of them again, as grendel.vce repeats some growls). Delays
	// in ticks: 2 for a syllable up to 0.26 s, 3 for a longer one.
	struct E {
		const char* name;
		unsigned int delay;
	};
	static const E table[32] = {
		{"", 2}, {"", 2}, {"", 3}, {"", 3},
		{"tokk", 2}, {"klok", 2}, {"krru", 3}, {"khuh", 3}, {"mmok", 3}, {"shuk", 2}, {"tikk", 2},
		{"oktk", 3}, {"hurr", 3}, {"hahk", 2}, {"ruhm", 3}, {"dukh", 3}, {"hmmn", 3}, {"aakh", 3},
		{"ekek", 3}, {"tktk", 2}, {"kutt", 2}, {"chik", 2}, {"nnuh", 3}, {"wukk", 2}, {"yikk", 2},
		{"tokk", 2}, {"tikk", 2}, {"klok", 2}, {"kutt", 2}, {"hurr", 3}, {"mmok", 3}, {"oktk", 3}};
	static std::shared_ptr<VoiceData> voice;
	static bool tried = false;
	if (!tried) {
		tried = true;
		for (auto& e : table)
			if (e.name[0] && !have(e.name))
				return nullptr; // (ours are missing: the game's voice)
		std::vector<VoiceEntry> entries;
		for (auto& e : table)
			entries.push_back(VoiceEntry{e.name, e.delay, e.name});
		// Every letter allows every sound of its place in the word, so the
		// letters' sum alone chooses one: a word always sounds the same.
		std::vector<uint32_t> lookup(3 * 27, 0xffffffffu);
		voice = std::make_shared<VoiceData>(std::move(entries), std::move(lookup));
	}
	return voice;
}

bool setEttinVoice(Agent* a) {
	if (!a || engine.version != 2 || a->genus != 3 || classicEttinVoice())
		return false;
	auto v = ettinVoice();
	if (!v)
		return false;
	a->voice = v;
	return true;
}

bool speaksOurTongue(Agent* a) {
	return a && a->genus == 3 && engine.version == 2 && a->voice && a->voice == ettinVoice();
}

void setClassicEttinVoice(bool on) {
	writePlayerSetting("classic-ettin-voice", on ? "1" : "0");
	for (auto& a : world.agents) {
		if (!a || a->genus != 3 || a->isDying() || !isCreature(a.get()))
			continue;
		if (!setEttinVoice(a.get())) {
			try {
				a->setVoice("ettin");
			} catch (std::exception&) {
			}
		}
	}
}

} // namespace KindSounds
