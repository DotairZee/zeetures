#pragma once

// Shared pieces for the kit pages (C2Kits.cpp, HealthKit.cpp, ScienceKit.cpp).

#include "ImGuiUtils.h"
#include "AgentHelpers.h"

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <filesystem>
#include <memory>

class Agent;
class MetaRoom;
class c2Creature;
class gene;
class monikerData;
struct ImGuiTextBuffer;

namespace Openc2eImgui {

// The kits' art comes from the player's own Creatures 2 ("Applet Data"),
// loaded at runtime and never shipped. Pictures are cached by name.
Texture KitPicture(const std::string& name); // a .bmp drawn as it is
Texture KitPhotoTexture(const std::filesystem::path& path); // a photo in the world folder (cached)
void KitLayoutFollowsWorld(); // C2Kits.cpp: after "Save World As", the copy's kits.ini
void RemakeC1Genome(); // BreedPacks.cpp: the C1 grendels' genome, as the world's personalities setting asks
void DrawGraveyardKit();
void DrawMindKit(); // MindKit.cpp
void DrawEcologyKit(); // EcologyKit.cpp
void DrawCryolabKit(); // CryolabKit.cpp
void DrawBagKit(); // BagKit.cpp
void DrawAchievementsKit(); // AchievementsKit.cpp
void SetUpAchievements(); // (the kit's opener and the chime: once)
void TickAchievementChime(); // each frame
void EcologyKitTick(); // records the Monitor's pinned rooms, whatever is open
void OpenGraveyardAt(const std::string& moniker); // the Graveyard Kit at that creature's stone
void OpenFamilyOf(const std::string& moniker); // the Owner's Kit's Family page for that creature, living or dead
const std::vector<Texture>& KitSprites(const std::string& name); // .s16 frames, transparent background
const std::vector<Texture>& KitPartSprites(const std::string& name); // a creature part's frames, transparent as the world draws them

// The files in a zip (stored or deflated), names without folders; false
// with a reason if it is not a zip it can read (BreedersKit.cpp).
bool KitReadZip(const std::vector<uint8_t>& zip, std::vector<std::pair<std::string, std::vector<uint8_t>>>& out, std::string& err);

// what a gene does, in a line ("Hunger < 40 -> ..."); "" if there is nothing to say
std::string KitGeneSummary(gene* g);

// A zip of these files (names with "/" for folders), deflated
std::vector<uint8_t> KitWriteZip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files);

// The files in an old add-on installer (a Windows program with its files
// appended; read, never run), as "Boney Grendels.exe" (BreedersKit.cpp).
bool KitReadInstaller(const std::vector<uint8_t>& exe, std::vector<std::pair<std::string, std::vector<uint8_t>>>& out, std::string& err);

// The selected creature, if it is a C2 creature; and its agent.
c2Creature* KitCreature();
Agent* KitCreatureAgent();

// The game's chemical names (allchemicals.str) and the Applet Data
// ChemGroups (with "All" first).
const std::vector<std::string>& KitChemicalNames();
const std::vector<std::pair<std::string, std::vector<int>>>& KitChemicalGroups();
// the groups a chemical is in, but All ("Digestive and Medicinal"), for
// finding it in the Science Kit
std::string KitChemicalGroupsOf(int chem);
// a small "?" that opens the Help at a topic ("Chemicals"), as named in
// data/help/help-topics.md; on the same line as what is before it
void KitHelpSign(const char* topic);

// For pages that need a creature: when none is selected, says so and
// returns false.
bool KitNeedsCreature();

// the page the director's "kit ID PAGE" asked a kit without tabs to show
// (the Cryolab: a change's key), taken once; "" if none
std::string TakeKitPage(const char* id);

// Draws a number in the kit's green LED digits (led.s16: 0-9, 10 blank,
// 11 minus, 12 degrees C, 13 degrees F, 14 point) from a string of digits,
// '-', '.', 'C', 'F' and spaces; returns the width drawn.
float KitLed(ImVec2 p, const std::string& text);

// A horizontal level bar, 0-1, with a label on it: flat, in the window's
// frame color, filled green, amber or red (KitLevelColor). A "need" bar is
// green when low and turns red as it fills; otherwise full is green.
void KitBar(float level, const char* label, float width = 192, bool need = false);
// The kits' own look (one style for every page; no C2 panel art):
// green, amber or red for a level 0-1 (a need is good when low)
ImU32 KitLevelColor(float level, bool need = false);
// a section heading: warm text with a faint rule under it, and a "?" to a
// help topic beside it if one is named
void KitHeading(const char* text, const char* helpTopic = nullptr);
// A heading that a click folds away, and opens again: what is under it is drawn
// only if this says so. Each is kept as the player left it, in every world and
// from one launch to the next (the owner, 2027-01-02). `all`: open now whatever
// was left (a search, say).
bool KitSection(const char* text, const char* helpTopic = nullptr, bool all = false);
bool FoldingSeparator(const char* text); // the same, looking as ImGui::SeparatorText does
// the same for a tree node or a collapsing header: KitFoldNext before it, and
// what it says through KitFoldKeep. `open`: how it is until the player folds it.
void KitFoldNext(const std::string& key, bool open);
bool KitFoldKeep(const std::string& key, bool open, bool now);
void CreatureQuirkSection(Agent* creature); // (HealthKit.cpp: the Health Kit's, and the Temperament page's)
// a temperament trait's bar in its own color (Owner's Kit, Temperament page)
void TraitBar(int trait, int percent, const char* label, float width);
// a reading in a small panel: heading, the value large with its unit, a
// line under it in a color, and optionally a trend line (oldest first)
void KitStatTile(const char* id, const char* head, const std::string& big, const char* unit, const char* sub, ImU32 subColor, float width, const std::vector<float>* trend = nullptr);
// a card: a gold-edged panel (as the Family page's cards); size.y 0 fits
// its contents. Always call KitEndCard.
bool KitBeginCard(const char* id, ImVec2 size);
void KitEndCard();
// the creature's latest photo (Owner's Kit), framed, at that size; a blank
// frame when it has none
void KitCreaturePhoto(Agent* a, ImVec2 size);

// Gene notes: the captions and comments C2's genetics files give each gene
// (Genetics/norn.gno, gren.gno, ettn.gno, by the creature's genus). Notes
// are matched by a gene's own number (the "which" byte of its header, kept
// through crossing and duplication), or, where that has no note, by its place
// among the genes of its kind. Caption
// "HEART", comment in plain text (from RTF). Null when there is no note.
struct KitGeneNote {
	std::string caption, comment;
};
const KitGeneNote* KitNoteFor(gene* g);

// Temperatures: Celsius or Fahrenheit (click a temperature to switch; kept
// in kits.ini)
bool KitFahrenheit();
std::string RoomDegrees(float v); // a room's temperature (0-255) in degrees, as the status bar shows it
void KitToggleFahrenheit();

// Applet Data files of one kind in a subfolder ("Medicine", ".cob")
std::vector<std::string> KitAppletDataFiles(const std::string& sub, const std::string& ext);

// The COBs of an Applet Data subfolder as tiles (each one's own picture and
// name; click one to read about it, then add it to the world). added: the
// message after adding, with {} for its name. intoHand: the new object goes
// into the hand, wherever the player is (the Doctor's medicines).
void KitCobShelf(const char* subfolder, const char* hint, const char* added, bool intoHand = false);

// ---- creatures and their records ----
// every living C1/C2 creature in the world
std::vector<std::shared_ptr<Agent>> KitLivingCreatures();
c2Creature* KitC2Of(Agent* a);
// the owner's records for a creature (name, birth, registration, photos)
monikerData* KitRecordsOf(Agent* a);
// its name, or "Unnamed norn" and so on
std::string KitCreatureName(Agent* a);
const char* KitSpeciesWord(Agent* a); // "norn", "grendel", "ettin"
// ages and dates: C2 time runs a part of the day per 3600 world ticks, 5
// parts a day, 4 days a season, 4 seasons a year
unsigned int KitAgeTicks(monikerData& m);
std::string KitAgeText(unsigned int ticks, bool old = false); // "40.2 days / 20h 6m" (old: "40.2 days old / ...")
std::string KitDayCount(unsigned int ticks); // "40.2 days"
std::string KitPlayTime(unsigned int ticks); // "20h 6m" of play at normal speed
std::string KitDateText(unsigned int worldtick); // "Summer, day 3, year 001"
// a creature's health as a whole, 0-1, in the kits and the status bar: the
// mean of all its organs, less up to 15 points for each illness (the less,
// the further its antibodies have come) and 10 for each need at the full, but
// not sex drive (Caitlin, 2027-01-02: it was the weakest organ alone, and a
// norn with a lung gone for good stood at 0% whatever else she did)
struct KitHealth {
	float overall = 1, organs = 1; // with and without what is taken off
	float illness = 0; // what illness takes off
	std::vector<int> full; // the needs at the full (0-16, as getDrive)
	int weakest = -1, damaged = 0; // its weakest organ (its place in getOrgans()), and how many are under 75%
	float worst = 1, mends = 1; // that organ's strength now, and how far it can mend (lasting harm never does)
	// it is losing strength it could still keep, and its failing would kill
	bool failing() const { return worst < 0.25f && worst < mends * 0.9f; }
};
KitHealth KitHealthOf(c2Creature* c);
// (the sum itself: each illness by how much of it is left, 0-1)
float KitHealthSum(float organs, const std::vector<float>& illnesses, int needsAtFull);
// its weakest organ's short-term life force against that organ's start, 0-1
// (what failing kills it). Optionally: how many are under 75%, the mean of
// all organs, and which is weakest (its place in getOrgans(), or -1).
float KitOrganHealth(c2Creature* c, int* damaged = nullptr, float* average = nullptr, int* weakest = nullptr);
// where an agent is: near a favorite place ("near The Incubator"), or
// else its part of the metaroom ("low down in the east")
std::string KitWhere(Agent* a);
std::string KitWhereAt(float x, float y); // the same for a point in the world
// a small picture (660 px wide, dimmed) of a metaroom's background, made
// once per background; w and h are its size
// (below: Old Albia's picture under it, once found, open or closed)
Texture KitMapPicture(MetaRoom* m, int& w, int& h, bool below);
// how far down the world KitMapPicture's picture reaches (Old Albia's too, if below)
int KitMapHeight(MetaRoom* m, bool below);
// whether the kits' maps show Old Albia: as their checkbox says, ticked
// whenever Old Albia opens and unticked whenever it closes (never once it
// has not been found)
bool KitMapShowsBelow();
// that checkbox, under a map of metaroom m (nothing unless found)
void KitMapBelowCheckbox(MetaRoom* m);
// selects a creature and moves the camera to it
void KitGoTo(const std::shared_ptr<Agent>& a);
// the game's word for a kind of thing (catalogue words 16 on: "Toy",
// "Egg"), capitalized; "kind 40" when it has none
std::string KitCategoryNoun(int category);
// the same as a heading over several: "Toys", "Food", "Other objects" (-1)
std::string KitKindHeading(int category);
// and of one: "Toy", "Harmful plant", "Object" (-1; EcologyKit.cpp)
std::string KitKindWord(int category);
// what a kind of object does to creatures, in a few words: "Food. Eases
// boredom." (EcologyKit.cpp)
std::string KitObjectEffects(int family, int genus, int species);
std::vector<std::string> KitObjectTraits(int family, int genus, int species); // one by one: "poisonous", "eases boredom"

// ---- layout shared by the kits ----
// The creature kits' header: the selected creature's name in a list of
// every living creature, with arrows for the previous and next one
void KitCreatureHeader();
// Text that wraps at the window's width rather than widening it (hints and
// notes): dim, or in a color
void KitNote(const char* fmt, ...) IM_FMTARGS(1);
void KitNoteColored(const ImVec4& color, const char* fmt, ...) IM_FMTARGS(2);
// Moves the cursor so the next item, this wide, is centered in the window
// (pictures and charts; text stays at the left)
void KitCenterNext(float width);

// ---- alarms (Observation Kit), checked every frame whatever is open ----
void KitAlarmsTick();
void BreedPacksTick(); // BreedPacks.cpp: Zeetures's recommended breed packs, fetched and imported
void KitAlarmsReadLine(const char* line);
void KitAlarmsWrite(ImGuiTextBuffer* buf);
// ---- the family tree's folded branches, per creature (Owner's Kit), kept in
// kits.ini as "TreeFold=MONIKER up:A,down:B" ----
void KitTreeFoldsReadLine(const char* line);
void KitTreeFoldsWrite(ImGuiTextBuffer* buf);

// the animations ticked in the Breed Builder (BreedBuilderWhole.cpp), kept as
// "BuilderAnimations=Walking|Diving"
namespace Builder {
void AnimationsReadLine(const char* line);
void AnimationsWrite(ImGuiTextBuffer* buf);
} // namespace Builder

// ---- which notices show on the status bar (owner, 2026-11-21: "there should
// be a checkbox in the kit that determines whether the notification should
// show in the status bar ... for all notices and respective kits") ----
// kind: a lifeLogEntry kind. A notice switched off is still written in the
// life log; it only does not appear on the status bar. Kept in kits.ini.
bool KitNoticeShown(int kind);
// a row of checkboxes at the bottom of a kit, one per kind it owns

// a page tab (ImGui::BeginTabItem; the test aid can pick one)
// A page of a kit that sizes itself to what it shows. One taller than the
// screen, or than `lines` lines of text if given, gets a scroll bar (the
// owner, 2027-01-02). Ended with KitTabEnd().
constexpr float KIT_PAGE_LINES = 22;
bool KitTab(const char* label, float lines = 0);
void KitTabEnd();
void RelationshipsPage(); // Owner's Kit (RelationshipsPage.cpp)
void PopularityPage(); // Observation Kit (RelationshipsPage.cpp)
void LifeStoryPage(); // Owner's Kit (ChroniclesKit.cpp)
void WorldHistoryPage(); // Chronicles Kit (OwnersKit.cpp)
void DrawChroniclesKit();

void DrawHealthKit();
void BreedsPage(); // BreedersKit.cpp: the Hatchery's Breeds tab
void MindGenesPage(); // OwnersKit.cpp: the Mind Kit's Genes tab
// the chemicals a script's stimuli give, by event (HealthKit.cpp)
void KitChemicalReadings(const std::vector<std::pair<int, ::ScriptStimulus>>& readings);
void DrawScienceKit();
void DrawBreedersKit();
void DrawOwnersKit();
// photos lightning asked for (Lightning::takePhotoRequest), each frame
void TakeRequestedPhotos();
void DrawObservationKit();

} // namespace Openc2eImgui
