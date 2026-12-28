#pragma once

// Breed slots for Creatures 2 body parts. A body-part sprite or body-data
// file is named part letter, species/sex digit, life-stage digit, breed slot
// ("a04k.s16"). C2 had 26 slots per species, a-z. Here they go on after z
// as aa, ab ... zz, then aaa, aab ... zzz (owner, 2026-11-09), then aaaa,
// aaab ... zzzz (owner, 2026-12-28: "let's change the number of breed slots
// from two letters to four letters--but don't move any of the slots the
// current breeds are taking up"), so a stem is 4 to 7 characters.
//
// A genome's appearance gene names a body part's breed in two bytes: the
// slot (C2: 0-255, so the last slot a C2 genome could name was "iv") and the
// species (0-3). The species byte's upper six bits were always 0; they now
// carry the slot's upper bits (owner, 2026-11-12: "I want that fixed"), which
// gives a species 256 x 64 = 16384 slots, and every C2 genome reads as before.
// The slots after those ("xfe" on, so every one with four letters) have five
// bits more, kept in the gene's part byte and marked by a header flag that
// no other gene has (fileformats/genomeFile.h, creatureAppearanceGene).
// Reading a genome puts them with the species byte's, so in the engine a
// slot of any size is two numbers: a "species byte" of up to 13 bits, and
// the slot byte. A creature using a slot past "iv" cannot be taken back to
// the original game, nor one past "xfd" to a Zeetures from before those.

#include <string>

static constexpr int FOUR_LETTER_SLOT = 26 + 26 * 26 + 26 * 26 * 26; // aaaa
static constexpr int BREED_SLOTS = FOUR_LETTER_SLOT + 26 * 26 * 26 * 26; // 475254: up to zzzz

inline std::string breedSlotName(int slot) {
	if (slot < 0)
		return "?";
	if (slot < 26)
		return std::string(1, (char)('a' + slot));
	if (slot < 26 + 26 * 26) {
		int n = slot - 26;
		return std::string(1, (char)('a' + (n / 26) % 26)) + (char)('a' + n % 26);
	}
	if (slot < FOUR_LETTER_SLOT) {
		int n = slot - 26 - 26 * 26;
		return std::string(1, (char)('a' + (n / 676) % 26)) + (char)('a' + (n / 26) % 26) + (char)('a' + n % 26);
	}
	if (slot >= BREED_SLOTS) // (19 bits can name a few past zzzz)
		return "?";
	int n = slot - FOUR_LETTER_SLOT;
	return std::string(1, (char)('a' + n / 17576)) + (char)('a' + (n / 676) % 26) + (char)('a' + (n / 26) % 26) + (char)('a' + n % 26);
}

// -1 if the text is not a slot name
inline int breedSlotFromName(const std::string& s) {
	auto letter = [](char c) { return (c >= 'a' && c <= 'z') ? c - 'a' : (c >= 'A' && c <= 'Z') ? c - 'A' : -1; };
	if (s.size() == 1)
		return letter(s[0]);
	if (s.size() == 2 && letter(s[0]) >= 0 && letter(s[1]) >= 0)
		return 26 + letter(s[0]) * 26 + letter(s[1]);
	if (s.size() == 3 && letter(s[0]) >= 0 && letter(s[1]) >= 0 && letter(s[2]) >= 0)
		return 26 + 26 * 26 + letter(s[0]) * 676 + letter(s[1]) * 26 + letter(s[2]);
	if (s.size() == 4 && letter(s[0]) >= 0 && letter(s[1]) >= 0 && letter(s[2]) >= 0 && letter(s[3]) >= 0)
		return FOUR_LETTER_SLOT + letter(s[0]) * 17576 + letter(s[1]) * 676 + letter(s[2]) * 26 + letter(s[3]);
	return -1;
}

// an appearance gene's species and slot, from its species and slot bytes
inline int geneBreedSpecies(int speciesByte) {
	return speciesByte & 3;
}
inline int geneBreedSlot(int speciesByte, int slotByte) {
	return (slotByte & 255) | ((speciesByte >> 2) << 8);
}
// ... and back
template <typename S, typename B>
inline void setGeneBreed(S& speciesByte, B& slotByte, int species, int slot) {
	static_assert(sizeof(S) > 1, "a far slot's upper bits need more than a byte");
	slotByte = (B)(slot & 255);
	speciesByte = (S)((species & 3) | (((slot >> 8) & 2047) << 2));
}

// "a04k": a body-part picture's or body data's name without its extension
// (part a-q, species and sex 0-7, life stage 0-6, slot), in any case
inline bool isBreedFileStem(const std::string& stem) {
	if (stem.size() < 4 || stem.size() > 7)
		return false;
	char part = (char)(stem[0] | 0x20);
	if (part < 'a' || part > 'q' || stem[1] < '0' || stem[1] > '7' || stem[2] < '0' || stem[2] > '6')
		return false;
	int slot = breedSlotFromName(stem.substr(3));
	return slot >= 0 && slot < BREED_SLOTS;
}

// Four letters can be a word: an object's picture may be called "c01door".
// Pictures with such a name are a breed's only if something else says so:
// body data in the same slot, a genome that wears it, or the player's list
// of breeds. (Slots of up to three letters are taken as they always were.)
inline bool slotMayBeAWord(int slot) {
	return slot >= FOUR_LETTER_SLOT;
}

// Breed files changed: a breed was installed, removed or moved, or the
// folders were scanned again (Breeds.cpp, KnownBreeds(true)). Caches of
// body-part pictures, body data and breed sizes kept by file name or slot
// start again then, so a breed put in a slot another breed left shows its
// own pictures, in the kits and on creatures hatched after (a player's
// report, 2026-12-18: the Hatchery showed the removed breed's pictures).
inline unsigned& breedFilesGenerationRef() {
	static unsigned generation = 0;
	return generation;
}
inline void breedFilesChanged() {
	breedFilesGenerationRef()++;
}
// true once after each change, for a cache that keeps `seen` (start it at 0)
inline bool breedFilesChangedSince(unsigned& seen) {
	unsigned now = breedFilesGenerationRef();
	if (seen == now)
		return false;
	seen = now;
	return true;
}
