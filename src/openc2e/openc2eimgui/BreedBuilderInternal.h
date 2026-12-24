#pragma once

// What the Breed Builder's own source files share (BreedBuilder.h is what the
// rest of the game sees): its projects, pictures and drawing helpers. Each
// tab is a file of its own (BreedBuilder*.cpp).

#include "common/Image.h"
#include "common/backend/BackendTexture.h"
#include "creatures/BreedTraits.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <imgui.h>
#include <map>
#include <memory>
#include <set>
#include <string>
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
// the list's order: head, body, the near leg, the far leg, the arms, the tail
inline const int LIST[14] = {1, 0, 3, 8, 12, 2, 7, 11, 5, 10, 4, 9, 6, 13};
// drawing order for each direction faced (right, left, toward, away)
inline const int ZORDER[4][14] = {{6, 13, 2, 7, 11, 4, 9, 0, 1, 5, 3, 8, 10, 12},
	{6, 13, 3, 8, 12, 5, 10, 0, 1, 2, 7, 11, 4, 9},
	{6, 13, 2, 4, 9, 5, 3, 7, 8, 10, 0, 11, 12, 1},
	{2, 4, 9, 1, 5, 3, 7, 8, 10, 11, 12, 0, 6, 13}};
// pose string position -> part
inline const int LOOKUP[14] = {1, 0, 2, 7, 11, 3, 8, 12, 4, 9, 5, 10, 6, 13};
inline const char* const AGES[7] = {"Baby", "Child", "Adolescent", "Youth", "Adult", "Old", "Senile"};

struct Pt {
	float x = -1, y = -1;
	bool set() const { return x >= 0 && y >= 0; }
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
struct Part {
	bool drawEach = false;
	bool autoSize = true;
	float percent = 100;
	bool mirror = true;
	// life stage -> picture (frame number 0-9; a head's 0-119: view + 10 eyes
	// shut + 20 x expression, as the game numbers them) -> view
	std::map<int, std::map<int, View>> ages;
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
// a colour painted into the pictures (Colour tab), for a part
struct Paint {
	std::array<uint8_t, 3> rgb{128, 128, 128};
	int percent = 0; // 0 none
	bool operator==(const Paint&) const = default;
};
enum Who { BOTH, MALES, FEMALES }; // (which sex a colour is for)
// the tint in the pigment genes (Colour tab): red, green, blue, turn, swap
struct TintGenes {
	bool on = false; // else as the genome has them (a sex: as both)
	std::array<int, 5> v{134, 78, 166, 96, 80};
	bool operator==(const TintGenes&) const = default;
};
struct Project {
	std::string name;
	int species = 0;
	int slot = -1; // given when first installed
	int refSlot = -1;
	Part parts[14];
	std::array<std::map<int, Paint>, 3> paint; // [Who][part]: a sex's own, else BOTH's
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
Pic FlipPic(const Pic& src);
std::filesystem::path ProjectsRoot();
std::string ReadText(const std::filesystem::path& p);
void Change(); // before every change (keeps the state for Undo)
void Changed(); // after it (saved; pictures made again)
void ChangedText(bool save = true); // after one that leaves the pictures alone (save: not while a slider still moves)
extern int s_textGen; // raised on every change of either kind
const Pic& ViewPic(const View& v);
bool ViewReady(int pi, const View* v);
float SizeScale(int pi, int age, bool female, float* autoPercent = nullptr);
int SourceAge(const Part& pt, int age);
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
std::vector<Placed> PlaceParts(int age, bool female, const std::string& pose, int expression = 0, bool shut = false);
Pic PaintParts(const std::vector<Placed>& parts, int* ox = nullptr, int* oy = nullptr); // (its corner, in their measure)
Pic Compose(int age, bool female, const std::string& pose, int expression = 0, bool shut = false);
extern const std::string WALK[4];
extern bool s_whole;
extern std::string s_goTab, s_goPage;
extern bool s_previewFemale;
bool Choice(const char* label, bool chosen); // a button lit while it is the one chosen
void Heading(const char* text);
void Hint(const char* text); // (greyed, wrapped)

// the Whole creature view (BreedBuilderWhole.cpp)
void WholeCreature();
// what the joint check has found so far, for the checklist: how much of it
// is done (0-1), and each part with a gap
struct Gap {
	int part = 0; // the part that hangs loose
	int px = 0; // the widest gap, in the game's pixels
	int fixPart = 0, fixJoint = 0; // the joint outside its drawing
	std::string pose; // where it is widest
	int age = 4;
	bool female = false;
};
float JointCheck(std::vector<Gap>& gaps);
void NudgeJoint(const Gap& g);
std::string SpeciesWord(int s);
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
std::vector<std::string> ChangesInWords();
std::array<int, 5> TintAmounts(const genomeFile& g, bool female); // red, green, blue, turn, swap
std::shared_ptr<genomeFile> BaseGenomeRead(); // the one it started from
// a slider with a knob, a mark (what is usual), and a green band (how widely
// the breed's creatures vary), whose ends can be dragged
bool Dial(const char* id, float width, float& v, float lo, float hi, float mark, float* spread = nullptr, const float* reach = nullptr);

// ---- colour (BreedBuilderColour.cpp) ----
const Paint* PaintFor(int part, bool female); // null: none
void PaintPictures(int part, bool female, std::vector<Pic>& frames);
void ColourTab();

// ---- rules, egg, voice (BreedBuilderRules.cpp, BreedBuilderEgg.cpp) ----
void RulesTab();
std::vector<std::string> RuleProblems(); // the wrong lines of the breed's own rules
void EggTab();
void VoiceTab();

// ---- what they are called, and the package (BreedBuilderExport.cpp) ----
void DescriptionTab();
void ExportWindow();
void OpenExport();
void ChecklistWindow();
void OpenChecklist();
std::pair<int, int> ChecklistCount(); // done, of
bool ExportZip(const std::filesystem::path& to, std::string& msg);
Bytes ProjectFile(const std::string& name); // a picture or sound of the breed's own, from its project
void AskForFile(const std::string& id, const char* what, const char* pattern, bool save = false, const std::string& name = "");
bool TakeFile(const std::string& id, std::filesystem::path& got); // true once, when one was picked for id

// ---- (BreedBuilder.cpp) ----
bool ReadyForGame(std::string& msg);
bool WritePictures(const std::filesystem::path& images, const std::filesystem::path& body, int slot, std::vector<std::string>& stems);
bool TestInGame(std::string& msg);
bool TestCreatureHere(); // one is in the world now
bool TestButton(const std::string& missing); // Test in Game (true: clicked), or Remove from Game; missing: why it can't be tested yet, or ""
bool Install(std::string& msg);
int DrawnCount(int pi, int age);
int DrawnOf(int pi);
std::string CleanName(const std::string& name); // for files

} // namespace Openc2eImgui::Builder
