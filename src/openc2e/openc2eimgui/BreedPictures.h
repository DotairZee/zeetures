#pragma once

#include <filesystem>
#include <string>

namespace Openc2eImgui {
struct BreedInfo;
}

// Every picture of a breed's body parts as a PNG of its own, see-through where
// the game's is, for drawing over in a paint program (Caitlin, 2026-12-27:
// "is there a way to export species' body parts into individual files? Like
// PNGs? Because then artists could directly trace or edit the graphics").
// The files come from the player's own copy and go where they say.
namespace BreedPictures {

// asks for a folder, then saves them there in a new folder of the breed's name
// (who: which window asks, and so is told how it goes)
enum Who { HATCHERY, BUILDER };
void ask(const Openc2eImgui::BreedInfo& breed, Who who = HATCHERY);
bool busy();
// a few files at a time, so that the game goes on; every frame, whatever is open
void tick();
// what is to be said of it, once for each change; false if nothing new
bool news(std::string& message, Who who = HATCHERY);

// (for the tests) a name that is safe as a folder's on every system
std::string folderName(const std::string& breed);
// "head-happy-shut-left-2.png": the picture's part (a-n) and its place in the file
std::string pictureName(char part, int frame);

} // namespace BreedPictures

/* vim: set noet: */
