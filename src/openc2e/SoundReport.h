#pragma once

#include <string>

// Help > Sound Report (owner, 2026-12-18: Bunni heard few of the world's
// sounds; "how we can collect data on it?"): what became of each sound
// the world asked for, kept for the last few hundred, and a report of
// them with the audio device and the sound settings, for a player to
// attach to a GitHub issue.
namespace SoundReport {

enum class Outcome {
	PLAYED, // playing (its volume and pan when it started)
	OFF_SCREEN, // SNDE or SNDC for an object off screen: not played (as the old engines do)
	NOT_HEARD, // a cough muffled by a mask (caosVM_sounds.cpp coughHeard)
	MISSING, // no such file in the game's Sounds folders
	NO_DEVICE, // no audio device: nothing plays
	NUM
};

// a sound asked for: by which command (SNDE, SNDC, SNDL, voice ...)
void note(const std::string& file, Outcome what, const char* by, float volume = -1, float pan = 0);
// the report: HEADER (the version and system), then the device, the
// settings, the totals, each file's tally, and the latest sounds
std::string text(const std::string& header);

} // namespace SoundReport
