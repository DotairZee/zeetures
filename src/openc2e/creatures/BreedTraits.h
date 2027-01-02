#pragma once

// What a breed made in Zeetures has beside its pictures and genome (the
// Breed Builder's Colour, Genome, Rules, Egg, Voice, and Description tabs):
// a text file for each installed breed, "Breed Traits/0-aa.txt" in the user
// data folder (its picture set and slot), and the pictures and sounds it
// names. The Builder writes it, a breed's zip carries it (breed.zeetures),
// and the game reads it here. A creature is of the breed its head is of.
//
// What a founder is born with (no known parents: a Hatchery egg, a test
// creature) is set here once, as they hatch; from then on it is theirs and
// passes down as everyone's does. The voice, the rules, and the egg's look
// belong to the breed, for as long as a creature wears its head.

#include "common/Image.h"
#include "creatures/Heredity.h"
#include "creatures/MindGenes.h"
#include "creatures/Temperament.h"
#include "fileformats/attFile.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class Agent;
class VoiceData;
class creaturesImage;
class genomeFile;
class oldCreature;

namespace BreedTraits {

// how a founder's trait is drawn: about `middle` (z-scores, 0 average), with
// `spread` of the usual variety (0 all alike, 1 as any creature)
struct Draw {
	float middle = 0, spread = 1;
	bool usual() const { return middle == 0 && spread == 1; }
};

struct Gift { // a Cryolab gift ("giant") or a recipe ("recipe:calming")
	std::string key, options;
	bool recessive = false;
	int copies = 2;
};

struct Egg {
	enum Kind { USUAL, // whichever of the game's eggs comes up
		STOCK, // always one of the game's eleven
		DRAWN }; // painted to this design, in the game's own outlines, with the author's picture over it if there is one
	enum Pattern { PLAIN, SPECKLED, SPOTTED, MARBLED, CHECKED, BANDED, PATTERNS };
	int kind = USUAL, stock = 0;
	std::array<uint8_t, 3> shell{222, 204, 168}, marks{140, 92, 58};
	int pattern = SPECKLED;
	float size = 0.5f, amount = 0.4f, gloss = 0.4f; // 0-1 each
	uint32_t seed = 1;
	std::string picture; // DRAWN: a PNG's file name, laid over the shell
	float x = 0, y = 0, zoom = 1; // (moved by shares of the egg's width and height)
	float clear = 0; // how see-through the picture is, 0-1
};

struct Voice {
	// "" the kind's own; "norn", "grendel", "ettin" another's; "dialect" the
	// kind's own with its sounds in another order; "own" the syllables below
	std::string tongue;
	uint32_t seed = 1; // (dialect)
	std::array<std::string, 21> syllables{}; // own: 7 that start a word, 7 that end one, 7 for the middle
	std::array<float, 7> pitch{1.4f, 1.25f, 1.1f, 1.05f, 1.0f, 0.92f, 0.88f}; // by life stage (CreatureSpeech.cpp: voicePitch)
	std::array<float, 7> pace{0.8f, 1.0f, 1.1f, 1.15f, 1.0f, 0.85f, 0.7f};
	float male = 1; // the males' pitch, times this
	std::map<std::string, std::string> sounds; // "laugh" -> a WAV's file name
	bool usualPitch() const;
};
// the sounds a breed can have of its own: key, name
const std::vector<std::pair<const char*, const char*>>& soundKinds();

// (saved as these numbers)
enum QuirkSetting { QUIRK_NEVER, QUIRK_SOMETIMES, QUIRK_ALWAYS, QUIRK_EASILY }; // (sometimes: the inborn ones; easily: the learned)

struct Traits {
	std::string name, author, version = "1.0", email, website, credits, about, care, tags;
	int sharing = 0; // index into sharingChoices()
	int flight = 0, flightCopies = 2; // Flight::Style
	int hops = 0, hopCopies = 2; // Hopping::Style
	std::map<std::string, float> founders; // a Heredity gene's key -> the chance of each of a founder's two copies (a health gene: half the chance to carry one, never two)
	std::vector<Gift> gifts;
	std::array<Draw, NUM_TRAITS> temperament;
	std::array<Draw, NUM_MIND_GENES> mind;
	Draw season;
	Draw ageing, brainGrowth, brainResilience; // (Nature.h's, as these are)
	Draw warmth; // how warm they like it (Warmth.h; Nature.h's too)
	std::map<std::string, float> ways; // a habit's key (Nature::wayKey) -> how strong, 0-2; the rest are their kind's
	std::map<std::string, int> quirks; // a quirk's key (Quirks.h) -> a QuirkSetting; the rest as usual
	std::array<int, 8> patches{-1, -1, -1, -1, -1, -1, -1, -1}; // where a piebald one is white (Heredity.cpp's patches): 1, 0 not, -1 by chance
	int stock = 0; // how many the founders descend from: 0 no kin, or a few (Inbreeding::founding)
	std::string rules; // RuleText.h's language, with the word "breed" for this breed
	Egg egg;
	Voice voice;
	// their pictures keep the colours they were drawn in, where the game would
	// make a newborn's more vivid and grey a senile creature's (owner, 2026-12-24)
	bool babiesAsDrawn = false, ancientsAsDrawn = false;
	// which of their bodies have pictures with the wings open, shown only
	// while they fly on wings on their body (FlightPictures): sex and life
	// stage ("m4"), and more positions of the wings ("m4-2" to "m4-4"),
	// which are gone through to beat them, there and back, so fast
	std::vector<std::string> flightPictures;
	int wingBeat = 1; // (wingBeats)
};
const std::vector<const char*>& sharingChoices();
const std::vector<const char*>& wingBeats(); // slow, steady, quick: as a butterfly, a bird, a bee
constexpr int WING_POSITIONS = 4; // at most

// "key=value" lines, only what is not as usual; back again (unknown keys are left out)
std::string write(const Traits& t);
bool readLine(const std::string& key, const std::string& value, Traits& t);
Traits read(const std::string& text);
// whether its colour genes are set, and whether that or its milk is set to
// more than what a breed starts with in the Breed Builder: no Rich milk
bool morphsSet(const Traits& t);
bool foundersSet(const Traits& t);

// ---- installed breeds ---------------------------------------------------------
std::filesystem::path folder(); // "Breed Traits" in the user data folder
std::string fileStem(int species, int slot); // "0-aa"
// Installed under `main` (the user data folder, or the test creatures'):
// "Breed Traits/0-aa.txt" and "0-aa-egg.png", "Sounds/breed-0-aa-laugh.wav".
// read: a picture's or sound's bytes, by the name the traits give (empty: it
// has none; one that is not a PNG or WAV is left out). What was written is
// added to `files`, relative to main.
using ReadFile = std::function<std::vector<uint8_t>(const std::string& name)>;
bool install(const Traits& t, int species, int slot, const std::filesystem::path& main, const ReadFile& read, std::vector<std::string>* files = nullptr);
// a breed moved to another slot (Breeds.cpp): its files copied under the new
// names, which are added to `files`
void moved(int species, int slot, int toSpecies, int toSlot, std::vector<std::string>& files);
// The body with its wings open: ten pictures in the order of a body's own
// (facing right, four leans; left, four; toward and away) and their joints,
// for a sex and a life stage. They are "fly-m4.s16" and "fly-m4.att" in a
// breed's zip, and "Breed Traits/0-aa-fly-m4.s16" once installed. One not
// drawn is a picture with no joints (all 0). A Zeetures from before they
// were has no use for the files or the line that lists them.
struct FlightPictures {
	std::shared_ptr<creaturesImage> pictures;
	attFile joints;
};
// one for each position of the wings; empty if it has none (kept until breed files change)
const std::vector<FlightPictures>& flightPictures(int species, int slot, bool female, int stage);
std::string flightWhich(bool female, int stage, int position = 0); // "m4", or "m4-2" for the second (1)
std::string flightFile(const std::string& which); // "m4" -> "fly-m4", without the .s16 or .att
bool isWav(const std::vector<uint8_t>& data);
bool isPng(const std::vector<uint8_t>& data);
const Traits* of(int species, int slot); // null if it has none (kept until breed files change)
const Traits* ofGenome(const genomeFile& g, std::string* key = nullptr); // by its head; key: "0-aa"
const Traits* of(oldCreature* c);
std::string keyOf(oldCreature* c); // "0-aa", or "" for a breed with no traits

// ---- in the game --------------------------------------------------------------
void reset(); // at each world load
void tick(); // each world tick: the breeds' rules, and the eggs' looks
// a founder's own share of all this (called as a creature hatches; force: a
// test creature, whoever its parents)
void hatching(oldCreature* c, const std::string& genome, bool force = false); // before Experiments::hatched
void hatched(Agent* a, oldCreature* c, const std::string& moniker);

float pitch(Agent* a, float usual, int stage); // its voice's, for the usual one
float pace(Agent* a, float usual, int stage);
bool setVoice(Agent* a); // its breed's tongue, if it has one of its own
std::shared_ptr<VoiceData> tongueOf(const Voice& v, int genus); // null: the kind's own
// the voice a creature of this kind and sex speaks with (the kind's own if the
// breed has none of its own), for hearing it in the Breed Builder
std::shared_ptr<VoiceData> voiceFor(const Voice& v, int genus, bool female);
std::string sound(Agent* a, const std::string& asked, int event); // its breed's own in place of `asked`, or ""

// the eight pictures of an egg of this design, from the player's own
// eggs.s16 (its outlines, shadows, and broken shell), 44 x 68; empty if that
// can't be read. picture: the one laid over it, as RGBA, or none
struct Rgba {
	int w = 0, h = 0;
	std::vector<uint8_t> px;
};
std::vector<Image> eggPictures(const Egg& e, const Rgba* picture = nullptr);
std::vector<Image> eggPicturesOf(int species, int slot); // (its own picture read)
// one of them (or any of the game's 565 and 555 pictures) as RGBA, black see-through
Image withClearBlack(const Image& im);
// all the syllables the game's voices and ours have, by place in the word
// (0 start, 1 end, 2 middle)
const std::vector<std::string>& syllables(int place);

} // namespace BreedTraits
