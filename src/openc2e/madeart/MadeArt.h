#pragma once

// Art made on the player's machine from their own copy of Creatures 2
// (owner, 2026-11-15: the world additions are essential in every default
// world). Some of Zeetures's additions need pictures cut from the game's
// own (a stretch of background drawn again in front of creatures, a door
// recoloured, rock shaded into a passage). Zeetures cannot ship those, so
// the engine makes them when a script first asks for one by name, from the
// game's Back.s16 and sprites: C++ ports of the Python recipes in the
// repository's art/ folder (each port says which, and keeps its numbers).
//
// A picture of the same name in the player's own folders wins (getImage
// looks there first), so a player who made them with the Python recipes
// keeps theirs.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class creaturesImage;
class Image;

namespace MadeArt {

// an RGBA picture, rows top to bottom, 4 bytes a pixel
struct Rgba {
	int w = 0, h = 0;
	std::vector<uint8_t> px;
	Rgba() = default;
	Rgba(int w_, int h_)
		: w(w_), h(h_), px(size_t(w_) * h_ * 4, 0) {}
	uint8_t* at(int x, int y) { return &px[(size_t(y) * w + x) * 4]; }
	const uint8_t* at(int x, int y) const { return &px[(size_t(y) * w + x) * 4]; }
};

// float planes, for recipes that work in floats as numpy does
struct Plane {
	int w = 0, h = 0;
	std::vector<float> v;
	Plane() = default;
	Plane(int w_, int h_, float fill = 0)
		: w(w_), h(h_), v(size_t(w_) * h_, fill) {}
	float& operator()(int x, int y) { return v[size_t(y) * w + x]; }
	float operator()(int x, int y) const { return v[size_t(y) * w + x]; }
};

// the game's background (Images/Back.s16: 58 x 16 tiles of 144 x 150,
// column by column), x0..x1 and y0..y1 exclusive, opaque; as art/
// background.py region(). Empty if the game's background can't be read.
Rgba backgroundRegion(int x0, int y0, int x1, int y1);

// a sprite of the game's own (Images/<name>.s16, the game's folder only):
// every frame, transparent where the file has 0; as art/s16.py read().
// Empty if missing.
std::vector<Rgba> gameSprite(const std::string& name);

// the same for a sprite an added object brought (a COB's, in the player's
// Images folder; the game's folder if it was put there)
std::vector<Rgba> playerSprite(const std::string& name);

// a recipe: the frames of one picture, or none if it can't be made
using Maker = std::function<std::vector<Rgba>()>;

// recipes register themselves (madeart/*.cpp: a static Register).
// replacesGame: the picture takes the place of the game's own sprite of the
// same name (as a file in the user data folder's Overrides/Images would; one
// there still wins), e.g. wfal, the waterfall without its rock
struct Register {
	Register(const std::string& name, Maker maker, bool replacesGame = false);
};

// whether a made picture takes the place of the game's own of this name
// (and the player has no Overrides/Images file for it)
bool replacesGame(const std::string& name);

// Body data made the same way (Body Data/<file>.att, text), taking the place
// of the game's file of that name: the female ettin's head (a60a.att) and
// the Golden Desert norns' head seating (a??k.att, b??k.att). The text
// goes into the user data folder's "Zeetures made/Body Data" and the
// engine reads it from there; a file of the same name in Overrides/Body
// Data still wins.
using TextMaker = std::function<std::string()>;
struct RegisterBodyData {
	RegisterBodyData(const std::string& file, TextMaker maker);
};

// The iris colour a made head was painted with (the female ettin's red,
// ettinhead.cpp), for Creature's View, which reads a creature's eye colour
// from its head's pictures but cannot find these eyes: glossy, with no dark
// pupil (2026-12-14). eyeColour is false unless the made head is in use.
struct RegisterEyeColour {
	RegisterEyeColour(const std::string& name, uint8_t r, uint8_t g, uint8_t b);
};
bool eyeColour(const std::string& name, uint8_t rgb[3]);

// the made file to read for this body-data file name ("a60a.att"), written
// on first use; empty if there is no recipe, it can't be made, or the player
// has their own in Overrides/Body Data
std::filesystem::path bodyDataFile(const std::string& file);

// whether the player has their own body data of this name in Overrides/Body
// Data (then nothing made here takes its place)
bool hasOwnBodyData(const std::string& file);

// a game file's bytes, from the game's own folder only ("Body Data",
// "a20a.att"); empty if missing
std::string gameFile(const std::string& folder, const std::string& file);

// whether the owner's new C1 norn faces are in this head picture
// ("a45e": madeart/c1_faces.cpp; false for a game whose heads differ)
bool c1FacesMade(const std::string& name);

// The owner's side faces for the Grouchy grendels (madeart/
// c1_grendel_faces.cpp), drawn into the head picture just read from the
// player's copy of the C1-in-C2 Grendel pack; any other picture is left as it
// is (drawGrendelFaces: whether it was one). mendGrendelPart: those, and the
// black that pack's pictures lost, put back; any part of theirs (whether it
// was one). mendGrendel: the same for a file by its name. grendelFacesIn: whether the
// picture last read under this name ("a10b") has them.
void mendGrendel(const std::string& name, std::vector<Image>& frames);
bool mendGrendelPart(std::vector<Image>& frames, int* hair = nullptr);
bool drawGrendelFaces(std::vector<Image>& frames, int* hair = nullptr);
bool grendelFacesIn(const std::string& name);
// that head with its hair gray, for the old; any other as it is
std::shared_ptr<creaturesImage> grayHaired(const std::shared_ptr<creaturesImage>& head);

// whether a picture of this name can be made here (C2, a recipe for it)
bool canMake(const std::string& name);

// the picture, made once and kept; null if it can't be made
std::shared_ptr<creaturesImage> make(const std::string& name);

// the frames, made fresh (tests: OPENC2E_DUMP_MADE_ART)
std::vector<Rgba> frames(const std::string& name);

// every recipe's name
std::vector<std::string> names();

// developer aid: OPENC2E_DUMP_MADE_ART=DIR writes every made picture to DIR
// as NAME.rgba (a header line "W H FRAMES" with frame 0's size, a line of
// every frame's size "WxH WxH ...", then the RGBA bytes, frames one after
// another), and every made body-data file as itself (a60a.att), for
// comparing with the Python recipes' output
void dumpIfAsked();

} // namespace MadeArt
