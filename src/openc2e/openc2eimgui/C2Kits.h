#pragma once

// The Creatures 2 kits (Health Kit, Science Kit and the rest), drawn inside
// the game window. Each kit is a floating panel with a minimize button in its
// title bar; a minimized kit becomes a labeled chip on the status bar, and
// clicking the chip brings it back where it was. Which kits are open or
// minimized, and where they sit, is kept between sessions (kits.ini in the
// user data folder).

#include "common/backend/BackendTexture.h"

#include <memory>
#include <string>
#include <vector>

class Agent;

namespace Openc2eImgui {

// the name a creature was given in the Owner's Kit, or empty
std::string KitGivenName(Agent* a);
void BagShow(const std::string& view, const std::string& sort, const std::string& group, const std::string& find); // how the bag's things are shown, for a test: tiles|small|list, own|name|newest|most, nothing|pocket|kind|add-on (BagKit.cpp)
std::string KitObjectName(Agent* a); // an object's, as the Ecology Kit calls it (EcologyKit.cpp)

// Kit ids: "health", "science", "breeders", "owners", "observation".
bool IsC2KitAvailable(const char* id);
bool IsC2KitOpen(const char* id); // (minimized too)
// The Cryolab's: whether it is unlocked in this world (its toolbar button
// and menu item show), and its snowflake (our own art, data/toolbar)
bool IsCryolabUnlocked();
Texture CryolabIcon();
Texture BagIcon(); // (the Bag of Holding's sack)
bool BagPutHeld(); // what the hand holds into the Bag of Holding (BagKit.cpp)
Texture AchievementsIcon(); // (its own medal: the Achievements Kit's button)
// the Cryolab's toolbar button asks for a highlight once it is unlocked
// (until clicked, or for two minutes)
bool CryolabHighlighted();
void CryolabHighlightSeen();
void OpenC2Kit(const char* id);
void ToggleC2Kit(const char* id); // the toolbar's: closes a kit open and showing
// closes every kit (the trailer director)
void CloseC2Kits();
// opens a kit at one of its pages ("Registration", "Reproductive")
void OpenC2KitAt(const char* id, const char* page);
// (developer aid, the director's "kitpos": the kit's window to X, Y on
// the desktop, or in the game window without own windows)
void MoveC2KitTo(const char* id, float x, float y);

// Births, deaths and pregnancies as small notices on the right of the status
// bar (in its horizontal row). Clicking one selects the creature, moves the
// camera to it and opens the Owner's Kit (birth, death) or the Breeder's Kit
// (pregnancy); right-click dismisses it. As many of the newest as fit in
// room (pixels), the rest behind a "+N" that opens the life log.
void DrawLifeNotices(float room);

// Creatures' eggs in the world (C2: 2 5 2, laid or taken from the Hatchery;
// not the world's own grendel and ettin eggs) that have not hatched, in the
// world's order. An egg holds its baby's genome name (OBV0, four letters);
// KitEggOf finds the unhatched egg with that genome, KitHatchedFrom the
// creature that hatched from it. Also a few words on whether and why an egg
// is waiting ("in water: it hatches once it is on dry land"), and moving
// the camera to an agent without selecting it.
std::vector<std::shared_ptr<Agent>> KitUnhatchedEggs();
std::string KitEggGenome(Agent* egg);
std::shared_ptr<Agent> KitEggOf(const std::string& genome);
std::shared_ptr<Agent> KitHatchedFrom(const std::string& genome);
std::string KitEggState(Agent* egg);
void KitLookAt(const std::shared_ptr<Agent>& a);

// Draws every open kit (call once a frame, C2 only).
void DrawC2Kits();
// Preferences > Notices: which happenings show on the status bar
void KitAllNoticeSwitches();

// Draws the chips for minimized kits, in the status bar's horizontal row
// (and the Hatchery's, when it is minimized).
void DrawC2KitChips();

// The kits' minimize button, for other windows (the Hatchery): call just
// after Begin; true when pressed.
bool KitTitleMinimizeButton();
// a minimized window's chip on the status bar, with its icon from the
// game's applet toolbar strip; true when clicked
bool KitChipButton(const char* label, int icon, const char* tooltip);

// Celsius or Fahrenheit for every temperature shown (status bar and kits);
// clicking a temperature switches it.
// A Custom mixture in the Science Kit's Syringe holds 255 cc in all
// (File > Preferences > Creatures; on unless unticked; this computer's)
bool MixturesCapped();
void SetMixturesCapped(bool on);
bool KitFahrenheit();
void KitToggleFahrenheit();

} // namespace Openc2eImgui
