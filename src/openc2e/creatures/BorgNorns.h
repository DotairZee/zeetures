#pragma once

// The Borg Norns (Uncovered Projects; sprites by Kate Skinner, body data by
// Timothy Judge), mended as they are drawn. Two releases of the pack exist
// (eem.foo 7997 and a2b7) with the same pictures but for one head. Their
// faults, by comparing every picture with the one it was drawn over
// (2026-12-23):
// - two sets of body data that disagree by up to 28 pixels, and none at all
//   for some ages, so limbs came away from the body;
// - a few pictures under the wrong names (the baby girl's arms and tail as
//   the adult male's, her thigh and foot as the older girl's);
// - no grown-up limbs for the females, nor arms and tail for the males, so
//   a gray machine body had a child's coloured limbs;
// - frames cut oddly round some of the young pictures, which misled the
//   fitting of young proportions (proportionFit): a baby boy's head came out
//   1.16 times and his body 0.81 times as drawn.
//
// The mends (owner's choice, 2026-12-23: "C"), each worked out from the
// player's own files, so nothing of the pack's or the game's is shipped:
// the males are drawn over the game's norn in slot i and the females over
// the one in slot j, so each picture is lined up with the one under it and
// takes its joints from there; the misnamed pictures are left out; limbs
// kept from childhood are drawn in machine gray on a grown-up; and the young
// are drawn at the size they were made, which is their models' size.
//
// Known by the contents of three of its pictures, whatever slot it is in and
// whenever it was imported.

#include "fileformats/attFile.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class creaturesImage;
class Image;

namespace BorgNorns {

// whether the norns in this slot are this pack
bool isPack(int species, int slot);
// whether they are Johannes Dams's Borg Norns ("BorgNorn R"): another breed
// of that name, not an earlier version of this one
bool isDamsBorg(int slot);

// one of the pack's misnamed pictures, not to be drawn
bool leftOut(char part, int species, bool female, int stage, int slot);

// the right joints for one of the pack's pictures; null if there are none
// to give (not the pack, or the game's own breeds are not there)
const attFile* joints(char part, int species, bool female, int stage, int slot);

// the age whose size the pack's pictures for an age have: its adolescents'
// are drawn over a child's (the game has no pictures of its own at that age)
constexpr int sizedAs(int stage) { return stage == 2 ? 1 : stage; }

// whether a part found at one age and shown at another is a child's limb on
// a grown-up
bool childsLimb(char part, int foundStage, int stage);

// a limb in the body's machine gray: no colour, and no lighter than a little
// above the body
std::shared_ptr<creaturesImage> machineGray(const std::shared_ptr<creaturesImage>& limb, const std::shared_ptr<creaturesImage>& body);

// how far picture b must be moved (dx, dy) to lie over picture a, by shape
// first and colour second; how alike they then are (0-1) in `likeness`
void lineUp(const Image& a, const Image& b, int& dx, int& dy, float* likeness = nullptr);

// The latest release, and where it is (owner, 2026-12-23: "if players attempt
// to install an earlier version than 8.3 of the borgs, please prompt them to
// get the latest version").
constexpr int LATEST = 803; // 8.3
extern const char* const LATEST_PAGE;

// What a pack being imported is, by its files (name, contents).
struct Release {
	bool borg = false; // Borg Norns, by its texts, its genes, or its pictures
	bool latest = false; // the latest release (or a later one)
	int version = 0; // as its texts say, 100 a whole number (803: 8.3); 0 if they do not
	std::string versionName() const; // "7.1", or ""
};
Release releaseOf(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, const std::string& packName = "");
// "borgnorn565.zip", "C2 Borg": the pack's name says Borg (not "cyborg")
bool namedBorg(const std::string& name);
// "BorgNorns for Creatures 2, v8.3" -> 803; 0 if it names no such version
int versionIn(const std::string& text);

} // namespace BorgNorns
