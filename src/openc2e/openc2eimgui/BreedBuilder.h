#pragma once

// The Breed Builder (Builders group on the C2 toolbar): make a new breed of
// creature in a project of its own, tab by tab. So far its Sprites tab: the
// player's own drawings of each body part (PNG, any size), with the joints
// placed on them, made into the game's pictures (.s16) and body data (.att)
// for every view and life stage, and installed in the user data folder as a
// breed in a free slot. Private work on the builders branch (owner,
// 2026-11-22): never pushed until the owner says.

#include "common/backend/BackendTexture.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Openc2eImgui {

// the Builders group's icons (our own drawing, 22 x 21): 0 Breed (an egg), 1 Object (a box)
Texture BuilderIcon(int which);

bool IsBreedBuilderEnabled();
bool IsBreedBuilderOpen();
void SetBreedBuilderOpen(bool open);
void ToggleBreedBuilder();
// whether a key is its own while it is the window in use: Ctrl+Z and Ctrl+Y
// (an OPENC2E_KEY_ code)
bool BreedBuilderHasKey(int key, bool ctrl);
void DrawBreedBuilder();

// A breed mixed from the game's own (its zip's "mix.zeetures"): the files its
// zip leaves out, made from this player's own copy of the game. note: what
// is wrong, or ""
namespace Builder {
extern const char* const MIX_FILE;
std::vector<std::pair<std::string, std::vector<uint8_t>>> FilesOfMix(const std::string& text, std::string& note);
} // namespace Builder

} // namespace Openc2eImgui
