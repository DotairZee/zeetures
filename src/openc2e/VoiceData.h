/*
 *  VoiceData.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Wed 12 May 2010.
 *  Copyright (c) 2010 Alyssa Milburn. All rights reserved.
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

#ifndef _VOICEDATA_H
#define _VOICEDATA_H

#include <cstdint>
#include <string>
#include <vector>

class Reader;

struct VoiceEntry {
	std::string name;
	unsigned int delay_ticks;
	// the syllable as a speech bubble spells it; empty for the games' own
	// voices, whose bubbles use the first three letters of the name
	// (CreatureSpeech.cpp nativeWord). Zeetures's own ettin tongue spells all
	// four ("klok", "oktk"; KindSounds.cpp)
	std::string shown;
};

class VoiceData {
  public:
	VoiceData();
	VoiceData(Reader& in);
	VoiceData(std::string tagname);
	// a voice from a table in code: 32 entries (0-3 between words, 4-10 word
	// starts, 11-17 word ends, 18-31 the middle of a word) and a 3 x 27 lookup
	// table, as a .vce file holds them (Zeetures's ettin tongue)
	VoiceData(std::vector<VoiceEntry> entries, std::vector<uint32_t> lookup);
	operator bool() const;

	std::vector<VoiceEntry> GetSyllablesFor(std::string speech);
	const std::vector<VoiceEntry>& entries() const { return voices; } // (to make another voice from: BreedTraits.cpp)
	const std::vector<uint32_t>& lookup() const { return lookup_table; }

  protected:
	std::vector<unsigned int> GetSentenceFor(std::string speech);
	bool NextSyllableFor(std::vector<unsigned int>& sentence, unsigned int& pos, VoiceEntry& syllable);

	std::vector<VoiceEntry> voices;
	std::vector<uint32_t> lookup_table;
};

#endif

/* vim: set noet: */
