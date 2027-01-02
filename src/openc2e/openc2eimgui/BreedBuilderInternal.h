#pragma once

// What the Breed Builder's own source files share (BreedBuilder.h is what the
// rest of the game sees): its projects, pictures and drawing helpers. Each
// tab is a file of its own (BreedBuilder*.cpp).

#include "CreatureFacing.h"
#include "common/Image.h"
#include "common/backend/BackendTexture.h"
#include "creatures/BreedTraits.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <imgui.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

class genomeFile;

namespace Openc2eImgui::Builder {

// the engine's order (SkeletalCreature): letter, parent, the parent's joint it hangs from
struct PartDef {
	char letter;
	int parent;
	int order;
	const char* name;
	std::array<const char*, 6> joints;
};
inline const PartDef PARTS[14] = {
	{'b', -1, -1, "Body", {"neck", "far thigh", "near thigh", "far arm", "near arm", "tail"}},
	{'a', 0, 0, "Head", {"neck", "chin"}},
	{'c', 0, 1, "Thigh, far", {"hip", "knee"}},
	{'f', 0, 2, "Thigh, near", {"hip", "knee"}},
	{'i', 0, 3, "Upper arm, far", {"shoulder", "elbow"}},
	{'k', 0, 4, "Upper arm, near", {"shoulder", "elbow"}},
	{'m', 0, 5, "Tail root", {"base", "joint"}},
	{'d', 2, 1, "Shin, far", {"knee", "ankle"}},
	{'g', 3, 1, "Shin, near", {"knee", "ankle"}},
	{'j', 4, 1, "Lower arm, far", {"elbow", "wrist"}},
	{'l', 5, 1, "Lower arm, near", {"elbow", "wrist"}},
	{'e', 7, 1, "Foot, far", {"ankle", "toe"}},
	{'h', 8, 1, "Foot, near", {"ankle", "toe"}},
	{'n', 6, 1, "Tail tip", {"joint", "end"}},
};
// the same limb on the other side, or -1 (parts by PARTS)
inline int PartnerOf(int part) {
	return part == 2 || part == 4 || part == 7 || part == 9 || part == 11 ? part + 1 : part == 3 || part == 5 || part == 8 || part == 10 || part == 12 ? part - 1 : -1;
}
// the list's order: head, body, the near leg, the far leg, the arms, the tail
inline const int LIST[14] = {1, 0, 3, 8, 12, 2, 7, 11, 5, 10, 4, 9, 6, 13};
// pose string position -> part
inline const int LOOKUP[14] = {1, 0, 2, 7, 11, 3, 8, 12, 4, 9, 5, 10, 6, 13};
inline const char* const AGES[7] = {"Baby", "Child", "Adolescent", "Youth", "Adult", "Old", "Senile"};

struct Pt {
	float x = -1, y = -1;
	bool set() const { return x != -1 || y != -1; } // (a joint can be off its picture: a neck past the edge of a body whose wings reach back)
};

struct Pic {
	int w = 0, h = 0;
	std::vector<uint8_t> px; // RGBA
	bool empty() const { return w <= 0 || h <= 0; }
	uint8_t* at(int x, int y) { return &px[(size_t(y) * w + x) * 4]; }
	const uint8_t* at(int x, int y) const { return &px[(size_t(y) * w + x) * 4]; }
};

struct View {
	std::string file; // in the project's pictures folder
	std::vector<Pt> joints;
	bool cut = false; // background removed
};
const int FLYING = 200; // (added to a picture's number: with the wings open, Part::flight; and 10 more for each further position of them)
// a picture's number without them: the view, 0-9
inline int ViewOf(int key) {
	return key >= FLYING ? (key - FLYING) % 10 : key;
}
// (Part::from: not taken from one of the game's breeds; and left out altogether)
const int NOT_TAKEN = -1, LEFT_OUT = -2;
// ... and one of another kind of creature (late, 2027-01-02: "parts from
// grendels and ettins too"): its slot, and this many times its species and 1
// more. Whatever takes a species and a slot takes such a one too, and goes by
// the species in it
const int OTHER_KIND = 1 << 20;
inline int FromOf(int species, int slot, int own) {
	return species == own || slot < 0 ? slot : slot + OTHER_KIND * (species + 1);
}
inline void Settle(int& species, int& slot) {
	if (slot >= OTHER_KIND)
		species = slot / OTHER_KIND - 1, slot %= OTHER_KIND;
}
inline int KindOf(int from, int own) { // (its species)
	return from >= OTHER_KIND ? from / OTHER_KIND - 1 : own;
}
struct Part {
	int from = NOT_TAKEN; // the breed (its slot, or FromOf) it is taken from while it is not drawn
	bool drawEach = false;
	bool autoSize = true;
	float percent = 100;
	bool mirror = true;
	// life stage -> picture (frame number 0-9; a head's 0-119: view + 10 eyes
	// shut + 20 x expression, as the game numbers them) -> view
	std::map<int, std::map<int, View>> ages;
	// a body's with its wings open, shown only while they fly on wings on
	// their body: the same, by FLYING + picture. Never needed, and nothing
	// that asks whether the part is drawn counts them
	std::map<int, std::map<int, View>> flight;
	bool drawn() const {
		for (auto& [a, vs] : ages)
			if (!vs.empty())
				return true;
		return false;
	}
	bool drawnAt(int age) const {
		auto it = ages.find(age);
		return it != ages.end() && !it->second.empty();
	}
};
// what the females have of their own in a part. All else of theirs is the
// males', so there is only ever a male or a female to work on (owner,
// 2026-12-24: "all you'll need is a toggle that goes from male to female for
// all sections")
struct Hers {
	bool taken = false; // whose part it is: `from`, whatever the males have
	int from = NOT_TAKEN;
	bool sized = false; // its size
	bool autoSize = true;
	float percent = 100;
	std::map<int, std::map<int, View>> ages; // her drawings: each in place of the males' of that age and view
	std::map<int, std::map<int, View>> flight; // ... and of her body with its wings open
	bool drawn() const {
		return std::any_of(ages.begin(), ages.end(), [](auto& a) { return !a.second.empty(); });
	}
	bool any() const { return taken || sized || drawn() || !flight.empty(); }
};
// a colour painted into the pictures (Colour tab), for a part
struct Paint {
	std::array<uint8_t, 3> rgb{128, 128, 128};
	int percent = 0; // 0 none
	bool mouth = false; // the colour of their mouth, whatever that comes to be (rgb: what it was when last known)
	bool operator==(const Paint&) const = default;
};
// ... and a pattern over it, in a colour of its own
struct Pattern {
	enum Kind { NONE,
		STARS,
		LIGHTNING,
		SPOTS,
		STRIPES };
	int kind = NONE;
	std::array<uint8_t, 3> rgb{128, 128, 128};
	int percent = 75; // how much of what is under it it hides
	int size = 40; // 0 to 100
	bool operator==(const Pattern&) const = default;
};
// (the hands have colours and patterns of their own, though each is in the
// picture of its lower arm: two more, after the 14 parts)
const int FAR_HAND = 14, NEAR_HAND = 15, PAINTED_PARTS = 16;
// which sex a colour is for. The toggle sets BOTH (the males', which the
// females follow) or FEMALES; a project from before it can have MALES too
enum Who { BOTH, MALES, FEMALES };
// the tint in the pigment genes (Colour tab): red, green, blue, turn, swap
struct TintGenes {
	bool on = false; // else as the genome has them (a sex: as both)
	std::array<int, 5> v{134, 78, 166, 96, 80};
	bool operator==(const TintGenes&) const = default;
};
enum Way { MIXED, // from pieces of the game's own breeds
	DRAWN }; // the player's drawings
// an installed breed some part is taken from, to find it again by
struct Source {
	std::string name, file; // (the file it was installed from)
};
struct Project {
	std::string name;
	int species = 0;
	int slot = -1; // given when first installed
	int refSlot = -1;
	Way way = MIXED; // (step by step: how their pictures are made)
	int step = 0; // ... and the furthest step reached, 1-7 (0: never opened there)
	Part parts[14]; // the males', and the females' but for hers
	Hers hers[14];
	std::map<int, Source> sources; // by slot: those parts are from that are not the game's own
	std::array<std::map<int, Paint>, 3> paint; // [Who][part]: a sex's own, else BOTH's
	std::array<std::map<int, Pattern>, 3> pattern; // likewise
	bool paintEyes = false; // (else a painted head keeps its eyes)
	// the genome: one to start from ("" the species' ordinary one, else a
	// file in the project's folder), the changes the sliders make to it
	// ("hunger" -100 to 100, 0 as it came), then those made gene by gene
	// (BreedBuilderGenome.cpp)
	std::string genomeFile, genomeLabel;
	std::string character; // the one last chosen for the sliders ("Explorer"), or ""
	std::map<std::string, int> dials;
	std::map<std::pair<int, int>, int> geneBytes; // {gene, byte from its type} -> value
	std::set<int> cutGenes;
	std::vector<std::vector<uint8_t>> addedGenes; // (from "type" on)
	std::array<TintGenes, 3> tint; // [Who]
	bool milkOnly = false; // its babies live on milk alone, as Kai norns' do
	// what the breed has beside its pictures and genome (BreedTraits.h)
	BreedTraits::Traits traits;
	std::string tried; // when it was last tested in the game
	std::string installed; // when it was last installed
};

struct PartSet {
	std::vector<Pic> frames;
	std::vector<std::vector<Pt>> joints; // 10 lines
	std::string stem; // the file it came from, "" if none
	int age = 0; // ... and the age and sex that file is for
	bool female = false;
	bool ok() const { return !frames.empty() && joints.size() >= 10; }
};

struct Made {
	std::vector<Pic> frames;
	std::vector<std::vector<Pt>> joints;
	std::string error;
	std::array<bool, 10> own{}; // a picture made from its own drawing
};

inline const char* const EXPRESSIONS[6] = {"Neutral", "Happy", "Sad", "Angry", "Scared", "Tired"}; // the game's order

// a part as it stands in a pose: its picture and where its corner is, and
// the joint it hangs from, in the same measure
struct Placed {
	int part = -1, frame = 0;
	const Pic* pic = nullptr;
	int x = 0, y = 0, jx = 0, jy = 0;
};

struct Tex {
	Texture t;
	int gen = -1;
	int w = 0, h = 0;
};

inline const ImU32 CheckA = IM_COL32(58, 60, 68, 255), CheckB = IM_COL32(72, 74, 84, 255);
inline const ImU32 GOLD = IM_COL32(255, 224, 140, 255), BLUE = IM_COL32(110, 170, 240, 255), GREEN = IM_COL32(110, 200, 120, 255),
			RED = IM_COL32(230, 110, 100, 255);

// ---- shared by the tabs (BreedBuilder.cpp unless said) ----
extern Project s_proj;
extern bool s_haveProject;
extern std::filesystem::path s_dir;
extern int s_gen; // raised on every change
extern std::string s_message;
extern int s_part, s_age, s_key, s_face, s_shut, s_joint;

int JointCount(int pi);
bool IsFoot(int pi);
int PartIndex(char letter);
Pic NewPic(int w, int h);
Pic FromImage(const ::Image& im);
::Image ToImage(const Pic& p);
Pic LoadPic(const std::filesystem::path& path);
Pic ScalePic(const Pic& src, float k);
bool Direction(int pi, const std::vector<Pt>& j, float& angle, float& length); // which way a part points by its joints, and how far; false: no telling
Pic FlipPic(const Pic& src);
Pic RotatePic(const Pic& src, float a, Pt pivot, std::vector<Pt>& joints);
Pic CropPic(const Pic& src, std::vector<Pt>& joints);
Pic RoomForJoints(const Pic& src, std::vector<Pt>& joints); // widened to the left and above, so that no joint is off it there
std::filesystem::path ProjectsRoot();
std::string ReadText(const std::filesystem::path& p);
void Change(); // before every change (keeps the state for Undo)
struct OneChange { // several made while this lives count as one, saved at the end
	OneChange();
	~OneChange();
	OneChange(const OneChange&) = delete;
};
void Changed(); // after it (saved; pictures made again)
void ChangedText(bool save = true); // after one that leaves the pictures alone (save: not while a slider still moves)
extern int s_textGen; // raised on every change of either kind
// a part as a sex has it: the females' own over the males', and what only the
// females have for both
Part PartOf(const Project& p, int pi, bool female);
Part PartOf(int pi, bool female); // (the open project's)
// changes to one sex's (Change() first, Changed() after)
void SetFrom(int pi, bool female, int from);
void SetFromBoth(int pi, int from);
void SetSize(int pi, bool female, bool autoSize, float percent);
View& OwnView(int pi, bool female, int age, int key); // to change: the females' is made theirs first
void DropView(int pi, bool female, int age, int key);
bool SexesDiffer(); // in their looks
// Male or Female, at the head of every section
enum Section { LOOKS, COLOURS, VOICES, ALIKE }; // (what the females can have of their own there)
void SexToggle(Section what);
const Pic& ViewPic(const View& v);
const View* FindView(const Part& pt, int age, int key); // null: not drawn
bool ViewReady(int pi, const View* v);
float SizeScale(int pi, int age, bool female, float* autoPercent = nullptr);
int SourceAge(const Part& pt, int age);
// the body with its wings open, where the breed flies on wings on its body
// and has a drawing of that ready (error: why there are none to show)
const Made& MadeFlight(int age, bool female, int position = 0); // (the wings' position, 0 to WING_POSITIONS - 1)
std::vector<int> WingPositions(int age, bool female); // those with pictures
int FlightAge(const Part& pt, int age, int position = 0); // the stage whose drawings of it stand in for `age`, or -1
bool FlightDrawn(); // there is any drawing of it, ready or not
extern bool s_inFlight; // ... are the body's that are worked on
extern int s_wings; // ... in this position (0-3)
bool ShownPart(int pi, int age, bool female, const std::vector<Pic>*& frames, const std::vector<std::vector<Pt>>*& joints);
std::vector<Pt> GuessJoints(int pi, const Pic& p, int key);
int FaceBase(int expr, int shut);
const Tex& TexOf(const std::string& key, const Pic& p, int gen);
float FitPic(ImDrawList* dl, const Tex& t, ImVec2 a, ImVec2 b, float maxZoom, ImVec2& corner);
void Checker(ImDrawList* dl, ImVec2 a, ImVec2 b, float s = 8);

// text painted on a picture, wrapped to the width given
inline void PaintText(ImDrawList* dl, ImVec2 at, ImU32 colour, const char* text, float width) {
	dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), at, colour, text, nullptr, std::max(width, 40.f));
}

// a child window whose text wraps at its right edge unless told otherwise
// (owner, 2026-12-24: "I want word wrap wherever possible"); ImGui::EndChild
// ends it, wrapping and all
inline void BeginPanel(const char* id, ImVec2 size, ImGuiChildFlags child = 0, ImGuiWindowFlags window = 0) {
	ImGui::BeginChild(id, size, child, window);
	ImGui::PushTextWrapPos(0);
}
// the next item on the same line if it has room for its width there, else on the next
void Along(float width, float apart = -1);
// The tutorial, a step at a time below the work (BreedBuilderTutorial.cpp)
void TutorialButton(); // at the right of the row begun
float TutorialHeight(ImVec2 room); // what it takes of the room there is (0: it is not open)
void TutorialStrip(ImVec2 room); // (the same room)
void TutorialEnd(); // after all of the window: where the ring goes next
void OpenTutorial(int lesson = -1, int step = 0, bool all = false); // (-1: where it was left)
void TutorialFollow(int page); // the player went to that step, 1-7
bool TurnTo(int page); // the tutorial goes to that step (BreedBuilderWizard.cpp); false: it can't be left yet
int PageNow(); // the step shown, 1-7; 0 the opening screen, -1 Advanced
// The item just drawn is what a lesson's step calls `name` (what is after
// "##" left off): a gold ring goes round it while it is what to press. on: it
// is chosen or done already, and the ring goes on to what comes after it
void PointTo(const char* name, bool on = false);
void PointAt(const char* name, ImVec2 a, ImVec2 b, bool on = false);
// ... or all that is drawn while this lives, as wide as there is room
class Around {
	const char* name;
	ImVec2 a;
	float wide;

  public:
	explicit Around(const char* n) : name(n), a(ImGui::GetCursorScreenPos()), wide(ImGui::GetContentRegionAvail().x) {}
	~Around() { PointAt(name, a, ImVec2(a.x + wide, ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y)); }
	Around(const Around&) = delete;
};
float ButtonWidth(const char* label);
float CheckWidth(const char* label); // (a checkbox or radio button)
float TextWidth(const char* text);
// before a window of the kit is begun: opened at this size and place or what fits
// in the game's window, and brought back in while that is smaller (WindowFit.h);
// a height of 0 is as tall as what is in it, always
void FitInGame(const char* name, ImVec2 size, ImVec2 at = ImVec2(60, 60));
std::vector<Placed> PlaceParts(int age, bool female, const std::string& pose, int expression = 0, bool shut = false);
Pic PaintParts(const std::vector<Placed>& parts, int* ox = nullptr, int* oy = nullptr); // (its corner, in their measure)
Pic Compose(int age, bool female, const std::string& pose, int expression = 0, bool shut = false);
// walking, as the game does it (BreedBuilderWalk.cpp)
extern const std::string STANDING; // the pose string of one standing, facing right
const std::vector<std::string>& WalkPoses(int age, bool female); // their own genome's, in turn
std::vector<std::string> WalkPosesOf(const genomeFile& g, int age, bool female, std::string* rest = nullptr); // (empty: it has no walk; rest: the pose they stand in, at rest, if it has one)
const std::string& StandPose(int age, bool female); // their own genome's, at rest
struct WalkSteps {
	std::vector<int> planted; // from each pose to the next: the foot that stays put, 0 far or 1 near
	std::vector<float> step, even; // how far that takes the body; how far off to draw it, for an even speed
	float gone = 0; // in the whole cycle
};
WalkSteps StepsOf(const std::vector<std::array<Pt, 2>>& feet); // (each pose's feet, from the neck)
// them walking or standing in the box a-b, on the ground at `ground`, at most
// `most` times the game's size; grey: what is neither drawn nor taken from a
// breed is a grey shape, and a baby or an ancient one has the game's colours
// for their age (AgeTint). False if there is nothing to show
// (at: the time to show, in seconds; -1 now. joints: where each part hangs, by part, on the screen.
// facing: 0 as above; else standing, turned that way (CreatureFacing.h) with the body where it is as they face right)
void Strewn(ImDrawList* dl, ImVec2 a, ImVec2 b, float ground, float gone, float z);
Pic Grey(Pic p);
// (kind: Hopping::Kind)
bool DrawHopper(ImDrawList* dl, ImVec2 a, ImVec2 b, float ground, int kind, int age, bool female, float most);
void PrintHops(); // (developer aid)
const char* HopWords(int style); // (Hopping::Style)
ImVec2 WalkerRoom(int age, bool female); // what DrawWalker takes at 100%, above the ground
float SameSize(ImVec2 box, const std::vector<int>& ages, float most);
void DrawPortrait(ImDrawList* dl, ImVec2 a, ImVec2 b, int age, bool female, int expression);
// (map: which of them is where, for one to be pressed: part + 1, by PARTS and
// the hands, for each pixel of the picture, whose corner is at `at`)
struct WalkerMap {
	ImVec2 at;
	float z = 0;
	int w = 0, h = 0;
	std::vector<uint8_t> parts;
};
bool DrawWalker(ImDrawList* dl, ImVec2 a, ImVec2 b, float ground, bool walk, int age, bool female, int expression, bool shut, float most, bool grey = false, double at = -1, std::vector<std::pair<int, ImVec2>>* joints = nullptr, int facing = 0, WalkerMap* map = nullptr);
void PrintWalks(); // (developer aid)
// a part of the breed's own: drawn, or taken from one of the game's
bool Mine(int part, bool female);
bool UsesDrawing(int part, bool female); // drawn, and not taken from a breed instead
float SizeDial(); // the Genome tab's Size: 1 as they come
// the breeds the game itself came with, that this copy has the pictures of
struct GameBreed {
	int slot = 0;
	std::string name;
	bool tail = true;
	bool installed = false; // (by the player: StartBreeds only)
};
const std::vector<GameBreed>& GameBreeds(int species);
const GameBreed* FindGameBreed(int species, int slot);
// ... and those the player has installed: all that a new one can start from
std::vector<GameBreed> StartBreeds(int species);
// ... and those a part can be from: of the breed's own kind, then the others',
// each with its slot as Part::from has it
std::vector<GameBreed> PartBreeds(int own);
std::string KindWord(int from); // "Grendel"
void NoteSource(Project& p, int from); // (a part is taken from it now)
bool SourceGone(const Project& p, int from); // the installed breed that was there is not
void SettleSources(Project& p); // finds those that are in another slot now
extern bool s_whole;
extern std::string s_goTab, s_goPage;
extern int s_facing; // standing still, in every preview: the way they face (CreatureFacing.h)
int FacingRound(); // turning round on the spot: the way they face now
extern bool s_previewFemale; // the toggle: which sex is worked on, shown, heard, and tested
bool Choice(const char* label, bool chosen); // a button lit while it is the one chosen
void Heading(const char* text);
void Hint(const char* text); // (greyed, wrapped)

// the Whole creature view (BreedBuilderWhole.cpp)
void WholeCreature();
void HowTheyMove(ImVec2 size, int age, bool female); // them going about, each way side by side
extern std::vector<std::string> s_animations; // those ticked there, by name
// what the joint check has found so far, for the checklist: how much of it
// is done (0-1), and each part with a gap
struct Gap {
	int part = 0; // the part that hangs loose
	int px = 0; // the widest gap, in the game's pixels
	bool flight = false; // (the drawing to mend: the body with its wings open)
	int wings = 0; // (and in which position)
	int fixPart = 0, fixJoint = 0; // the joint outside its drawing
	std::string pose; // where it is widest
	int age = 4;
	bool female = false;
};
float JointCheck(std::vector<Gap>& gaps);
void NudgeJoint(const Gap& g);
std::string SpeciesWord(int s); // "Norn"
std::string Plural(int s); // "norns"
std::vector<std::string> MissingParts();
std::string MissingText(const std::vector<std::string>& missing);


// ---- the genome (BreedBuilderGenome.cpp) ----
using Bytes = std::vector<uint8_t>;
Bytes ReadBytes(const std::filesystem::path& p);
std::shared_ptr<genomeFile> ReadGenome(const Bytes& bytes); // null if it can't be read
int GenusOf(const Bytes& bytes);
struct GenomeChoice {
	std::string label;
	Bytes bytes;
};
std::vector<GenomeChoice> GenomesToStartFrom(); // for the project's species
struct RawGene {
	Bytes b; // from its type on
	int from = -1; // its place in the genome it started from, or -1
	int added = -1; // its place in addedGenes, or -1
	std::string why; // the slider that last changed it
	bool byHand = false, cut = false;
};
// the breed's genome as it is now: its genes (those cut too), and the whole
// file, wearing the parts of `species` and `slot` if given
const std::vector<RawGene>& ProjectGenes();
const Bytes& BaseGenome();
Bytes ProjectGenome(int species = -1, int slot = -1);
std::shared_ptr<genomeFile> ProjectGenomeRead(); // (kept until a change)
void PrintDials(); // (developer aid)
void TryBodies(); // (developer aid)
std::string GenomeFileName(int slot); // "sapphire norns aa.gen"
void GenomeTab();
void SetGenome(const std::string& label, const Bytes& bytes); // to start from (empty: the ordinary one)
bool HasGenomeChanges();
// the characters, as the steps offer them: 0 an ordinary one, then the rest
struct Nature {
	const char *name, *about;
	std::array<float, 5> bars; // boldness, energy, company, temper, learning: 0-1
};
const std::vector<Nature>& Natures();
int NatureNow(); // -1: the sliders were set by hand
void BeNature(int which);
void SetQuirk(int q, int setting); // (Quirks.h; BreedTraits::QuirkSetting, or -1: as usual)
int DialNow(const std::string& key); // -100 to 100, 0 as it came
void SetDial(const std::string& key, int value, bool pictures = false);
// the habits of a kind (creatures/Nature.h), a gene each: how strong the
// breed's founders have one, 0-2 (their kind's own unless set)
float HabitNow(int way);
void SetHabit(int way, float strength); // (told by the caller: Change, ChangedText)
int HabitsNow(); // whose they are: 0 none, as norns; 1 bulbous, 2 Boney, 3 Grouchy grendels', 4 ettins'; -1 a mixture
int HabitsOfKind(); // ... and their own kind's
void BeHabits(int whose);
std::string LifeWords(); // "About 11 hours of play."
std::vector<std::string> ChangesInWords();
std::array<int, 5> TintAmounts(const genomeFile& g, bool female); // red, green, blue, turn, swap
std::array<int, 5> TintWanted(const genomeFile& base, bool female); // ... as the Colour tab has them
std::shared_ptr<genomeFile> BaseGenomeRead(); // the one it started from
// a slider with a knob, a mark (what is usual), and a green band (how widely
// the breed's creatures vary), whose ends can be dragged
bool Dial(const char* id, float width, float& v, float lo, float hi, float mark, float* spread = nullptr, const float* reach = nullptr);

// ---- colour (BreedBuilderColour.cpp) ----
const Paint* PaintFor(int part, bool female); // null: none
void SetPaint(int part, bool female, const Paint& p); // (none at all: percent 0)
void ClearPaint(int part, bool female); // as drawn; the females': as the males'
// (joints: a line for each picture, or for each view; keys: which picture each
// one is, if they are not all of them in order)
void PaintPictures(int part, bool female, std::vector<Pic>& frames, const std::vector<std::vector<Pt>>& joints, int age, const std::vector<int>* keys = nullptr);
struct Area { // what is coloured as one
	const char* name;
	std::vector<int> parts; // (by PARTS, and the hands)
};
const std::vector<Area>& Areas();
int ArmOf(int part); // a hand's lower arm; else the part itself
int HandOn(int part); // a lower arm's hand, or -1
char PaintLetter(int part); // (in a project's file)
int PaintIndex(char letter); // ... -1: none
const Pattern* PatternFor(int part, bool female); // null: none
void SetPattern(int part, bool female, const Pattern& p);
void ClearPattern(int part, bool female);
bool Painted(int part, bool female); // a picture that has a colour or a pattern, its hand's too
bool PaintedApart(int part); // ... the females' their own
void Unpaint(int part, bool female); // neither, and its hand
// a colour for some of them, or none (percent 0); the hands of arms coloured
// without them stay as they are
void GiveColour(const std::vector<int>& parts, bool female, const Paint& p);
bool MouthColour(bool female, std::array<uint8_t, 3>& rgb); // false: no head to see it on
bool ColourShown(int part, bool female, std::array<uint8_t, 3>& rgb); // what a part's pictures have most of
std::array<uint8_t, 3> ColourOf(const Paint& p, bool female);
float HandBegins(int arm, int age, bool female); // how far along the lower arm, 0 to 1
// (at: from the part's joint; end: how far its picture goes along it)
int AreaAt(int part, int age, bool female, const std::vector<Pt>& j, float turned, Pt at, float end);
extern const char* const PATTERNS[5]; // by Pattern::Kind
Pattern UsualPattern(int kind); // as one is when it is chosen
Pic PatternSample(const std::array<uint8_t, 3>& rgb, const Pattern& p); // on an egg of a colour
void ColourTab();

// ---- rules, egg, voice (BreedBuilderRules.cpp, BreedBuilderEgg.cpp) ----
void RulesTab();
std::vector<std::string> RuleProblems(); // the wrong lines of the breed's own rules
void EggTab();
void VoiceTab();
struct EggOffer {
	const char* name;
	const Pic* pic;
	int gen;
};
std::vector<EggOffer> EggOffers(); // any egg, then the ready-made designs
int EggNow(); // which of them (-1: another, designed in the Egg tab)
void ChooseEgg(int which);
void SetTongue(const std::string& tongue); // "" their kind's own, "dialect", "own"
void SayAloud(const std::string& text, int age, bool female);
void TickVoice(); // (called while it may be speaking)

// ---- what they are called, and the package (BreedBuilderExport.cpp) ----
void DescriptionTab();
void ExportWindow();
void AskWhereToExport(); // (and it is exported there: ExportWindow)
bool Field(const char* id, std::string& v, size_t most, ImVec2 box = ImVec2(0, 0), const char* hint = ""); // a text box for one of the project's texts
void OpenExport();
void ChecklistWindow();
void OpenChecklist();
std::pair<int, int> ChecklistCount(); // done, of
std::string MixText(int slot); // what a zip says of the parts taken from the game's breeds
bool ExportZip(const std::filesystem::path& to, std::string& msg);
Bytes ProjectFile(const std::string& name); // a picture or sound of the breed's own, from its project
// what the breed has beside its pictures, as the game is to have it: named,
// and with the list of its bodies that have pictures with the wings open;
// and a file it names, those pictures (made here) or one of the project's
BreedTraits::Traits TraitsForGame();
Bytes BreedFile(const std::string& name);
void AskForFile(const std::string& id, const char* what, const char* pattern, bool save = false, const std::string& name = "", bool many = false);
bool TakeFile(const std::string& id, std::filesystem::path& got);
bool TakeFiles(const std::string& id, std::vector<std::filesystem::path>& got); // true once, when one was picked for id

// ---- (BreedBuilder.cpp) ----
bool ReadyForGame(std::string& msg);
// (want: only those parts, of that sex)
bool WritePictures(const std::filesystem::path& images, const std::filesystem::path& body, int slot, std::vector<std::string>& stems, const std::function<bool(int, bool)>& want = {});
bool TestInGame(std::string& msg);
bool TestCreatureHere(); // one is in the world now
bool TestButton(const std::string& missing); // Test in Game (true: clicked), or Remove from Game; missing: why it can't be tested yet, or ""
bool Install(std::string& msg);
bool LayEgg(std::string& msg);
extern int s_testGenome, s_testAge;
std::string Stem(int pi, int species, bool female, int age, int slot); // a part's file: "a45ax"
std::string TakenName(int species, int slot); // "Hebe"
const PartSet& PartsOf(int slot, int pi, int age, bool female); // one of the game's breeds', as its files have them
const PartSet& PartsOf(int species, int slot, int pi, int age, bool female); // ... of any kind
bool HasTail(int species, int slot);

// ---- projects (BreedBuilder.cpp) ----
std::string Serialize(const Project& p);
bool Deserialize(const std::string& text, Project& p);
void SaveProject();
bool OpenProject(const std::filesystem::path& dir);
bool NewProject(const std::string& name, int species); // (opens the one there is)
std::vector<std::string> ProjectNames();
std::string FolderName(const std::string& name);
bool ProjectExists(const std::string& name);
bool RenameProject(const std::string& name);
bool PeekProject(const std::filesystem::path& dir, Project& p);
bool Untouched(); // nothing of it has been changed since it was opened or made
void CloseProject();
bool DuplicateProject(const std::string& folder, const std::string& name); // (to one of that name)
bool DeleteProject(const std::string& folder); // (to the Trash)
int DefaultReference(int species);
std::string BreedName(); // what they are called
// another project in place of the one open while this lives (to make a
// picture of it): everything of the open one comes back after
class Aside {
	Project proj;
	std::filesystem::path was;
	int gen, textGen;

  public:
	Aside(Project p, std::filesystem::path dir);
	~Aside();
	Aside(const Aside&) = delete;
};

// ---- step by step (BreedBuilderWizard.cpp), and the drawing sheet (BreedBuilderSheet.cpp) ----
Way WayNow(); // how their pictures are made: by what there is of them
bool WizardShown(); // else Advanced
std::string WizardTitle();
void NameAgain(); // (the steps' name box, after an Undo)
void Wizard();
void CloseWindow(); // (the Builder's)
void OpenWizard(int page, bool fresh = false); // 0 the opening screen, 1-7 a step (fresh: of a new breed)
void OpenAdvanced(const std::string& tab = ""); // (no project: its menu opens, to make one)
extern bool s_projectMenu;
bool MainScreenButton(float width = 0, float height = 0); // at the top left of every step and tab: back to the opening screen (true: gone there)
inline const int CELLS[14] = {1, 0, 6, 13, 5, 10, 4, 9, 3, 8, 12, 2, 7, 11}; // the sheet's parts, in rows of five
struct SheetShape { // a part's shape on it, or its drawing (empty: none)
	Pic pic;
	std::vector<Pt> joints;
};
struct Sheet {
	Pic pic;
	int zoom = 1;
	std::array<std::array<int, 4>, 14> cells{}; // each part's place: x, y, width, height
	std::array<std::vector<Pt>, 14> dots; // ... and joints
};
// Which way they face on a sheet, by the picture's number in the game's files:
// 0 from the side, 8 toward you, 9 away. The side is what a breed needs; the
// other two are for those who want them (owner, 2026-12-28)
inline const int SHEET_VIEWS[3] = {0, 8, 9};
inline int SheetFrame(int view) { return view ? view : 1; } // (the grey shape: of a side, the angle they stand at)
std::string SheetPartName(int part, int view); // "Upper arm, near"; from the front or back, "Upper arm, your left"
// (most: the zoom at most, or 0; a front or back is as large as the side)
Sheet LayOutSheet(const std::array<SheetShape, 14>& shapes, const std::string& title, int view = 0, int most = 0, bool filled = false);
float SheetLikeness(const Pic& drawn, const Sheet& s); // how much of it is still as it was, 0-1
// (filled: the sheet as it was saved with a breed's pictures on it)
std::array<SheetShape, 14> CutSheet(const Pic& drawn, const Sheet& s, bool resized, const Pic* filled = nullptr);
// A sheet with a breed's own pictures on it, to paint over (owner, 2026-12-28).
// Whose they are is marked in its corner, for they need not be of the breeds
// the plain sheets come in, nor of the project's kind
struct SheetMark {
	int species = 0, slot = 0, view = 0;
	bool female = false;
	bool operator==(const SheetMark&) const = default;
};
void WriteMark(Pic& p, const SheetMark& m);
bool ReadMark(const Pic& p, SheetMark& m);
Pic FillSheet(Sheet& s, const std::array<SheetShape, 14>& shapes); // the shapes' own pictures on it; and s with nothing there
Pic MakeSheet(int species, int slot, int view = 0); // to draw on, its grey shapes that breed's
bool SaveSheet(const std::filesystem::path& to, int view = 0); // the project's, to draw on
bool SaveSheet(const std::filesystem::path& to, const SheetMark& whose); // that breed's pictures on it
// cut up into the project's parts; how many were found. (view: the one they
// say it is, and then the one it turned out to be)
int TakeSheet(const Pic& sheet, int& view, std::string& msg);
bool SideDrawn(int part, bool female); // from the side, for the adults, as the sheet has it: a front or back goes by that
extern int s_drawView; // the sheet shown in the steps
// ---- the sprite sheet (BreedBuilderSprites.cpp; laid out in BreedBuilderSheet.cpp) ----
struct SpritePlace { // a picture's place on it
	int part = -1, key = 0; // whose, and its number as the game has it (-1: only to be seen)
	bool guide = false; // a grey shape to draw over: that part is not drawn yet
	std::vector<Pt> joints; // from the picture's corner, in the game's pixels
	int x = 0, y = 0, w = 0, h = 0, ox = 0, oy = 0; // (laid out: the place, and the picture's corner)
};
struct SpriteBlock { // pictures in rows and columns, those with nothing in them left out
	std::vector<std::string> across, down; // what each column and row is
	std::vector<Pic> pics; // a row at a time
	std::vector<SpritePlace> places; // ... and what each is (none: only to be seen)
};
// What a sheet says of itself, in the strip of small squares along its foot,
// so that it can be brought back into any project, on any computer
struct SpriteSheetInfo {
	int zoom = 1, species = 0, slot = 0, age = 4; // (slot: whose size and angles the breed goes by)
	bool female = false, wings = false; // (wings: they fly on wings on their body)
	std::vector<SpritePlace> places;
};
// (labels: names, on paper; else the pictures alone, see-through round them. info: what the strip is to say; its places are filled in)
Pic LayOutSprites(const std::string& title, const std::vector<SpriteBlock>& blocks, int zoom, bool labels, SpriteSheetInfo* info = nullptr);
// (page: the sheet at the size it was saved at; resized: it had been scaled)
bool ReadSpriteStrip(const Pic& given, SpriteSheetInfo& info, Pic& page, bool& resized);
struct SpriteCut {
	Pic pic; // (empty: nothing is drawn there)
	std::vector<Pt> joints;
	int zoom = 1; // how many of its pixels go to one of the game's: 1 if it is made of whole ones
	int ox = 0, oy = 0; // where the picture that was there began on it
};
// (was: the picture that was put there, if it is known)
SpriteCut CutSprite(const Pic& page, const SpritePlace& place, int zoom, bool resized, const Pic* was = nullptr);
bool TakeSpriteSheetIn(const Pic& given, std::string& msg, int& found); // false: it is not one of those
extern bool s_spriteSheet; // the Sprite sheet view is shown, on the Sprites tab
void SpriteSheetView();
void TakeSpriteSheet(); // (saved once a file for it is chosen)
bool SaveSpriteSheet(const std::filesystem::path& to, int age, bool female, int zoom, bool labels);
int SaveSpriteSheets(const std::filesystem::path& to, bool female, int zoom, bool labels, std::string& msg); // (one for each age with pictures of its own)
void TakeSpriteSheets(const std::vector<std::filesystem::path>& files, std::string& msg);
int DrawnCount(int pi, int age);
int DrawnOf(int pi);
std::string CleanName(const std::string& name); // for files

} // namespace Openc2eImgui::Builder
