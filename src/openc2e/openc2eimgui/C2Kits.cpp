#include "C2Kits.h"
#include "creatures/Achievements.h"
#include "fileformats/pngImage.h"
#include "common/io/SpanReader.h"
#include "EmbeddedFiles.h"
#include "creatures/Experiments.h"
#include "ImGuiUtils.h"
#include "madeart/MadeArt.h"
#include "common/devenv.h"
#include "C2ToolBar.h"
#include "Cues.h"

#include "C2KitsInternal.h"
#include "Profile.h"
#include "HelpWindow.h"
#include "Hatchery.h"
#include "AgentInjector.h"
#include "ChemicalNamesManager.h"
#include "Engine.h"
#include "PixelText.h"
#include "PathResolver.h"
#include "Weather.h"
#include "World.h"
#include "Camera.h"
#include "creatures/Creature.h"
#include "historyManager.h"
#include "Breeds.h"
#include "creatures/BreedSlots.h"
#include "CobManager.h"
#include "PointerAgent.h"
#include "common/Ascii.h"
#include "fileformats/c2cobfile.h"
#include "common/backend/Backend.h"
#include "creatures/Breeding.h" // eggsInWater
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "creatures/Disease.h"
#include "creatures/Language.h"
#include "creatures/Medicine.h"
#include "imageManager.h"
#include "AgentHelpers.h"
#include "Scriptorium.h"
#include "caosScript.h"
#include "Room.h"
#include "MetaRoom.h"
#include "Map.h"
#include "C1Layer.h"
#include "common/creaturesImage.h"
#include "SpritePart.h"
#include "UiLanguage.h"
#include "caosValue.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <filesystem>
#include <set>
#include <fstream>
#include <tuple>

#include <cstdarg>
#include <cstring>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <map>

using namespace ImGuiUtils;

namespace Openc2eImgui {

// ---- the kits ---------------------------------------------------------------

struct KitDef {
	const char* id;
	const char* title; // window title
	const char* chip; // label on the status bar when minimized
	int icon; // picture in the game's applet toolbar strip (22 x 21 each)
	void (*draw)();
	bool resizable = false; // a list the player may size; otherwise fits its page
	ImVec2 size = ImVec2(960, 360); // (a resizable kit's size when first opened)
};

static const KitDef s_kits[] = {
	{"health", "Health Kit", "Health", 3, DrawHealthKit},
	{"science", "Science Kit", "Science", 4, DrawScienceKit},
	{"breeders", "Breeder's Kit", "Breeder's", 5, DrawBreedersKit},
	{"owners", "Owner's Kit", "Owner's", 2, DrawOwnersKit},
	{"observation", "Observation Kit", "Observation", 6, DrawObservationKit},
	{"chronicles", "Chronicles Kit", "Chronicles", 8, DrawChroniclesKit}, // (fits its page: owner, 2026-11-20)
	{"graveyard", "Graveyard Kit", "Graveyard", 9, DrawGraveyardKit},
	{"mind", "Mind Kit", "Mind", 12, DrawMindKit},
	{"ecology", "Ecology Kit", "Ecology", 1, DrawEcologyKit},
	// (its own snowflake, not one of the game's pictures: -1)
	{"cryolab", "Cryolab", "Cryolab", -1, DrawCryolabKit},
	// (its own medal: -2)
	{"achievements", "Achievements Kit", "Achievements", -2, DrawAchievementsKit, true, ImVec2(540, 400)},
	// (its own sack: -3)
	{"bag", "Bag of Holding", "Bag", -3, DrawBagKit, true, ImVec2(520, 500)},
};

struct KitState {
	bool open = false;
	bool minimized = false;
};

static std::map<std::string, KitState> s_state;
static bool s_fahrenheit = false;

bool KitFahrenheit() {
	return s_fahrenheit;
}

std::string RoomDegrees(float v) {
	const float c = v * 80.0f / 255.0f - 15.0f;
	return KitFahrenheit() ? fmt::format("{}°F", (int)std::lround(c * 9 / 5.0f + 32)) : fmt::format("{}°C", (int)std::lround(c));
}

void KitToggleFahrenheit() {
	s_fahrenheit = !s_fahrenheit;
	ImGui::MarkIniSettingsDirty();
}
static std::string s_focus_next; // kit to bring to the front on its next draw
static std::map<std::string, ImVec2> s_move_to; // MoveC2KitTo, on its next draw

void MoveC2KitTo(const char* id, float x, float y) {
	s_move_to[id] = ImVec2(x, y);
}

static const KitDef* findKit(const char* id) {
	for (auto& k : s_kits)
		if (std::strcmp(k.id, id) == 0)
			return &k;
	return nullptr;
}

// the Cryolab opens only while a creature is frozen in the cryo cabinet
// (thawing and opening included: owner, 2026-12-11)
static bool cryolabOpenable() {
	auto p = Experiments::pod();
	return Experiments::unlocked() && p != Experiments::Pod::EMPTY && p != Experiments::Pod::LOADED && p != Experiments::Pod::CLOSING;
}

bool IsC2KitAvailable(const char* id) {
	if (engine.version == 2 && std::strcmp(id, "cryolab") == 0)
		return cryolabOpenable();
	return engine.version == 2 && findKit(id) != nullptr;
}

bool IsCryolabUnlocked() {
	return engine.version == 2 && Experiments::unlocked();
}

Texture CryolabIcon() {
	static Texture t;
	static bool tried = false;
	if (!tried) {
		tried = true;
		auto bytes = EmbeddedFile("cryolab.png");
		try {
			if (!bytes.empty()) {
				SpanReader r(bytes);
				auto images = ReadPngFile(r);
				if (!images.empty())
					t = get_backend()->createTextureFromImage(images[0]);
			}
		} catch (std::exception& e) {
			fmt::print("* Cryolab: its toolbar picture: {}\n", e.what());
		}
	}
	return t;
}

Texture AchievementsIcon() {
	static Texture t;
	static bool tried = false;
	if (!tried) {
		tried = true;
		auto bytes = EmbeddedFile("achievements.png");
		try {
			if (!bytes.empty()) {
				SpanReader r(bytes);
				auto images = ReadPngFile(r);
				if (!images.empty())
					t = get_backend()->createTextureFromImage(images[0]);
			}
		} catch (std::exception& e) {
			fmt::print("* Achievements Kit: its toolbar picture: {}\n", e.what());
		}
	}
	return t;
}

Texture BagIcon() {
	static Texture t;
	static bool tried = false;
	if (!tried) {
		tried = true;
		auto bytes = EmbeddedFile("bag.png");
		try {
			if (!bytes.empty()) {
				SpanReader r(bytes);
				auto images = ReadPngFile(r);
				if (!images.empty())
					t = get_backend()->createTextureFromImage(images[0]);
			}
		} catch (std::exception& e) {
			fmt::print("* Bag of Holding: its toolbar picture: {}\n", e.what());
		}
	}
	return t;
}

// the highlight round the snowflake once the Cryolab unlocks: until it is
// clicked, or for two minutes (real time)
static uint32_t s_cryolabHighlightUntil = 0;

bool CryolabHighlighted() {
	if (Experiments::takeHighlightRequest())
		s_cryolabHighlightUntil = engine.get_ticks_msec() + 120000;
	return s_cryolabHighlightUntil && engine.get_ticks_msec() < s_cryolabHighlightUntil;
}

void CryolabHighlightSeen() {
	s_cryolabHighlightUntil = 0;
}

void CloseC2Kits() {
	for (auto& [id, st] : s_state)
		st.open = false;
}

void OpenC2Kit(const char* id) {
	if (!findKit(id) || (std::strcmp(id, "cryolab") == 0 && !cryolabOpenable()))
		return;
	auto& st = s_state[id];
	st.open = true;
	st.minimized = false;
	s_focus_next = id;
	if (std::strcmp(id, "achievements") != 0 && std::strcmp(id, "bag") != 0)
		Achievements::noteItem("every_kit", id);
	ImGui::MarkIniSettingsDirty();
}

// the toolbar's buttons (owner, 2026-11-24): a kit open and showing is
// closed; otherwise opened (or brought back from the status bar)
bool IsC2KitOpen(const char* id) {
	auto it = s_state.find(id);
	return it != s_state.end() && it->second.open;
}

void ToggleC2Kit(const char* id) {
	if (!findKit(id) || (std::strcmp(id, "cryolab") == 0 && !cryolabOpenable()))
		return;
	auto& st = s_state[id];
	if (st.open && !st.minimized) {
		st.open = false;
		ImGui::MarkIniSettingsDirty();
	} else {
		OpenC2Kit(id);
	}
}

// ---- kept between sessions -------------------------------------------------
// ImGui keeps each window's place and size in its ini file; the kits add
// whether each is open or minimized. The file is kits.ini in the user data
// folder (openc2e's own windows used no ini file before).

static int s_settings_entry; // stands for the [settings] section
static std::string s_kits_ini; // the layout file in use (the open world's)

// "Save World As": the copy's layout file from now on (it was copied with
// the world, CopyWorldExtras)
void KitLayoutFollowsWorld() {
	if (s_kits_ini.empty() || engine.currentworlddir.empty())
		return;
	s_kits_ini = (engine.currentworlddir / "kits.ini").string();
	ImGui::GetIO().IniFilename = s_kits_ini.c_str();
}

// notice kinds switched off (KitNoticeShown)
static std::set<int> s_notices_off;

bool KitNoticeShown(int kind) {
	return s_notices_off.count(kind) == 0;
}

// Preferences > Notices (owner, 2026-11-23: moved there from the kits)
void KitAllNoticeSwitches() {
	ImGui::TextUnformatted("Which happenings show as notices on the status bar.\nThe life log records them all either way.");
	ImGui::Spacing();
	struct Row {
		const char* kit;
		std::vector<std::pair<int, const char*>> kinds;
	};
	static const Row rows[] = {
		{"Breeding", {{lifeLogEntry::birth, "Births"}, {lifeLogEntry::pregnancy, "Pregnancies"}, {lifeLogEntry::eggLaid, "Eggs laid"}}},
		{"Health", {{lifeLogEntry::fellIll, "Illness"}, {lifeLogEntry::recovered, "Recovery"}, {lifeLogEntry::unconscious, "Fainting"}, {lifeLogEntry::cameRound, "Coming round"}}},
		{"Deaths", {{lifeLogEntry::death, "Deaths"}, {lifeLogEntry::together, "Grew old together"}}},
		{"Changes", {{lifeLogEntry::changed, "Changes made in the Owner's Kit"}}},
		{"The world", {{lifeLogEntry::milestone, "Something new unlocked"}, {lifeLogEntry::achievement, "Achievements"}}},
	};
	for (auto& r : rows) {
		ImGui::SeparatorText(r.kit);
		bool first = true;
		for (auto& [kind, label] : r.kinds) {
			if (!first)
				ImGui::SameLine(0, 18);
			first = false;
			bool on = KitNoticeShown(kind);
			if (ImGui::Checkbox(fmt::format("{}##notice{}", label, kind).c_str(), &on)) {
				if (on)
					s_notices_off.erase(kind);
				else
					s_notices_off.insert(kind);
				ImGui::MarkIniSettingsDirty();
			}
		}
	}
}

static void* KitsReadOpen(ImGuiContext*, ImGuiSettingsHandler*, const char* name) {
	if (std::strcmp(name, "settings") == 0)
		return &s_settings_entry;
	const KitDef* k = findKit(name);
	return k ? (void*)&s_state[k->id] : nullptr;
}

static void KitsReadLine(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
	int v;
	if (entry == &s_settings_entry) {
		if (sscanf(line, "Fahrenheit=%d", &v) == 1)
			s_fahrenheit = v != 0;
		else if (std::strncmp(line, "Alarm=", 6) == 0)
			KitAlarmsReadLine(line + 6);
		else if (sscanf(line, "NoticeOff=%d", &v) == 1)
			s_notices_off.insert(v);
		else if (std::strncmp(line, "TreeFold=", 9) == 0)
			KitTreeFoldsReadLine(line + 9);
		else if (std::strncmp(line, "BuilderAnimations=", 18) == 0)
			Builder::AnimationsReadLine(line + 18);
		return;
	}
	auto* st = (KitState*)entry;
	if (sscanf(line, "Open=%d", &v) == 1)
		st->open = v != 0;
	else if (sscanf(line, "Minimized=%d", &v) == 1)
		st->minimized = v != 0;
}

static void KitsWriteAll(ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buf) {
	buf->appendf("[%s][settings]\nFahrenheit=%d\n", handler->TypeName, s_fahrenheit ? 1 : 0);
	KitAlarmsWrite(buf);
	for (int kind : s_notices_off)
		buf->appendf("NoticeOff=%d\n", kind);
	KitTreeFoldsWrite(buf);
	Builder::AnimationsWrite(buf);
	buf->append("\n");
	for (auto& k : s_kits) {
		auto& st = s_state[k.id];
		buf->appendf("[%s][%s]\nOpen=%d\nMinimized=%d\n\n", handler->TypeName, k.id, st.open ? 1 : 0, st.minimized ? 1 : 0);
	}
}

// developer aid: OPENC2E_OPEN_KITS="health,science" selects the first norn (or other creature)
// (if none is selected)
// and opens those kits (for headless snapshots; the kits' ini file is then
// neither read nor written); OPENC2E_KIT_PAGE="Drives" picks a page
static bool s_test_kits = false;

static void OpenTestKits() {
	const char* s = devenv("OPENC2E_OPEN_KITS");
	if (!s)
		return;
	s_test_kits = true;
	// OPENC2E_TEST_SELECT=female: the first adult female norn not pregnant
	if (const char* sel = devenv("OPENC2E_TEST_SELECT"); sel && std::string(sel) == "female")
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (oc && a->genus == 1 && oc->isAlive() && oc->isFemale() && (int)oc->getStage() == 4 && oc->getPregnant() == 0 && a->babymoniker == 0) {
				world.selectedcreature = a;
				break;
			}
		}
	// OPENC2E_TEST_SELECT=ill: the first creature that is ill (Disease.h)
	if (const char* sel = devenv("OPENC2E_TEST_SELECT"); sel && std::string(sel) == "ill" && world.history)
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			if (ca && Disease::isIll(world.history->findMoniker(ca->getCreature()->getGenome()))) {
				world.selectedcreature = a;
				break;
			}
		}
	// OPENC2E_TEST_SELECT=moniker:XXXX: that creature
	if (const char* sel = devenv("OPENC2E_TEST_SELECT"); sel && std::string(sel).rfind("moniker:", 0) == 0 && world.history)
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			if (ca && world.history->findMoniker(ca->getCreature()->getGenome()) == std::string(sel).substr(8)) {
				world.selectedcreature = a;
				break;
			}
		}
	for (int pass = 0; pass < 2 && !world.selectedcreature; pass++) // a norn, or else any creature
		for (auto& a : world.agents)
			if (a && dynamic_cast<CreatureAgent*>(a.get()) && (pass == 1 || a->genus == 1)) {
				world.selectedcreature = a;
				break;
			}
	std::string list = s;
	if (list.find("hatchery") != std::string::npos)
		SetHatcheryOpen(true);
	if (list.find("injector") != std::string::npos)
		SetAgentInjectorOpen(true);
	for (auto& k : s_kits)
		if (list.find(k.id) != std::string::npos) {
			OpenC2Kit(k.id);
			if (devenv("OPENC2E_KITS_MINIMIZED"))
				s_state[k.id].minimized = true;
		}
	// OPENC2E_TEST_FAMILY_OF=XXXX: the Owner's Kit's family tree of that
	// creature, living or dead (as the Graveyard Kit's button opens it)
	if (const char* fam = devenv("OPENC2E_TEST_FAMILY_OF"); fam && world.history && world.history->hasMoniker(fam))
		OpenFamilyOf(fam);
}

static std::string s_want_page; // a page to turn to (OpenC2KitAt)
static std::string s_want_kit; // (the kit it is in)
static int s_want_frames = 0;

void OpenC2KitAt(const char* id, const char* page) {
	OpenC2Kit(id);
	s_want_page = page ? page : "";
	s_want_kit = id;
	s_want_frames = 3;
}

std::string TakeKitPage(const char* id) {
	if (s_want_page.empty() || s_want_kit != id)
		return std::string();
	std::string page = s_want_page;
	s_want_page.clear();
	return page;
}

// where the screen the kit is on ends, and how much of it a kit may take:
// its own, or the game window's between the toolbars and the status bar
static std::pair<float, float> KitScreen() {
	const ImGuiViewport* v = ImGui::GetMainViewport();
	if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
		const ImVec2 at = ImGui::GetWindowPos() + ImVec2(20, 10);
		for (const ImGuiPlatformMonitor& mon : ImGui::GetPlatformIO().Monitors)
			if (at.x >= mon.WorkPos.x && at.x < mon.WorkPos.x + mon.WorkSize.x && at.y >= mon.WorkPos.y && at.y < mon.WorkPos.y + mon.WorkSize.y)
				return {mon.WorkPos.y + mon.WorkSize.y, mon.WorkSize.y};
	}
	return {v->WorkPos.y + v->WorkSize.y, v->WorkSize.y};
}

struct KitPage {
	ImVec2 at; // where what it shows begins
	float most = 0, width = 0;
	int over = 0; // frames it has been too tall
	bool scrolls = false;
};
static std::map<ImGuiID, KitPage> s_kit_pages;
static ImGuiID s_kit_page = 0;

bool KitTab(const char* label, float lines) {
	const char* want = devenv("OPENC2E_KIT_PAGE");
	static int frames = 0;
	bool force = want && std::strcmp(want, label) == 0 && frames++ < 3;
	if (!s_want_page.empty() && s_want_page == label) {
		force = true;
		if (--s_want_frames <= 0)
			s_want_page.clear();
	}
	if (!ImGui::BeginTabItem(label, nullptr, force ? ImGuiTabItemFlags_SetSelected : 0))
		return false;
	KitPage& p = s_kit_pages[s_kit_page = ImGui::GetID(label)];
	p.at = ImGui::GetCursorScreenPos();
	const float whole = KitScreen().second - (p.at.y - ImGui::GetWindowPos().y) - ImGui::GetStyle().WindowPadding.y - 8;
	p.most = std::max(200.0f, lines > 0 ? std::min(whole, lines * ImGui::GetTextLineHeightWithSpacing()) : whole);
	if (p.scrolls) {
		ImGui::BeginChild("##page", ImVec2(p.width + ImGui::GetStyle().ScrollbarSize + 4, p.most));
		p.at = ImGui::GetCursorScreenPos();
	}
	return true;
}

// (A page that fits is drawn as it always was; only one that has been too tall
// for a few frames goes in a box that scrolls, and it comes out when it fits.)
void KitTabEnd() {
	KitPage& p = s_kit_pages[s_kit_page];
	const ImGuiWindow* w = ImGui::GetCurrentWindow();
	const float tall = ImGui::GetCursorScreenPos().y - p.at.y, wide = w->DC.CursorMaxPos.x - p.at.x;
	if (p.scrolls) {
		p.width = std::max(p.width, wide);
		ImGui::EndChild();
		if (tall <= p.most)
			p.scrolls = false, p.over = 0;
	} else if (tall > p.most + 1) {
		p.width = wide;
		p.scrolls = ++p.over > 3;
	} else
		p.over = 0;
	ImGui::EndTabItem();
}

static void SetUpKitSettings() {
	static bool done = false;
	if (done)
		return;
	done = true;
	// the {breed} of the player's naming pattern (historyManager.h)
	historyManager::breedNameOf = [](const std::string& mon) -> std::string {
		if (!world.history || !world.history->hasMoniker(mon))
			return "";
		auto g = world.history->getMoniker(mon).genome.lock();
		return g ? BreedNameOfGenome(*g) : "";
	};
	OpenTestKits();
	if (s_test_kits)
		return;
	ImGuiSettingsHandler h;
	h.TypeName = "Openc2eKit";
	h.TypeHash = ImHashStr("Openc2eKit");
	h.ReadOpenFn = KitsReadOpen;
	h.ReadLineFn = KitsReadLine;
	h.WriteAllFn = KitsWriteAll;
	ImGui::AddSettingsHandler(&h);
	std::string& path = s_kits_ini;
	try {
		// the open world's own layout (preferences live with each world:
		// CreatureSpeech.h), or the shared one with none open
		path = ((engine.currentworlddir.empty() ? getUserDataDir() : engine.currentworlddir) / "kits.ini").string();
	} catch (...) {
		return;
	}
	ImGui::LoadIniSettingsFromDisk(path.c_str());
	// Kits in their own windows (experimental): places outside the game
	// window are used only while windows may leave it, and when the player
	// keeps them (Preferences > Display, "Remember where kit windows were")
	if (!get_backend()->uiWindowsActive() || readPlayerSetting("kit-windows-remember") == "0")
		ImGuiUtils::ForgetOutsidePlaces();
	ImGui::GetIO().IniFilename = path.c_str(); // saved every few seconds when changed, and on exit
}

// ---- shared pieces -----------------------------------------------------------

Texture KitPicture(const std::string& name) {
	static std::map<std::string, Texture> cache;
	auto it = cache.find(name);
	if (it != cache.end())
		return it->second;
	Texture t;
	auto path = findMainDirectoryFile(name);
	if (!path.empty()) {
		MultiImage images = ImageUtils::ReadImage(path);
		if (!images.empty())
			t = get_backend()->createTextureFromImage(images[0]);
	}
	cache[name] = t;
	return t;
}

// (ownKey: a creature's body-part picture, whose transparent colour is its
// file's own, black, as the world draws it; otherwise the top-left pixel's
// colour, as the kits' applet pictures have it)
static const std::vector<Texture>& kitSprites(const std::string& name, bool ownKey) {
	static std::map<std::string, std::vector<Texture>> caches[2];
	// Breed files changed (BreedSlots.h): the body-part pictures are read
	// again, so a breed put in a slot another breed left shows its own on
	// the Breeds page, not the removed one's (a player's report,
	// 2026-12-18). The old textures are kept two frames more: this frame's
	// drawing may still use them.
	static unsigned seen = 0;
	static std::vector<std::map<std::string, std::vector<Texture>>> retired;
	static int retiredFrame = 0;
	if (!retired.empty() && ImGui::GetFrameCount() > retiredFrame + 1)
		retired.clear();
	if (breedFilesChangedSince(seen)) {
		retired.push_back(std::move(caches[1]));
		caches[1].clear();
		retiredFrame = ImGui::GetFrameCount();
	}
	auto& cache = caches[ownKey ? 1 : 0];
	auto it = cache.find(name);
	if (it != cache.end())
		return it->second;
	// a picture Zeetures makes in place of the game's (MadeArt: the female
	// ettin's head, a60a), as the world shows it (owner, 2026-11-23: the
	// Breeds page showed the game's own female ettin)
	std::filesystem::path p(name);
	std::string stem = p.stem().string();
	if (p.parent_path() == "Images" && MadeArt::replacesGame(stem)) {
		if (auto img = MadeArt::make(stem)) {
			std::vector<Texture> textures(img->numframes());
			for (unsigned int i = 0; i < img->numframes(); i++)
				textures[i] = get_backend()->createTextureFromImage(img->getImageForFrame(i));
			return cache[name] = textures;
		}
	}
	// Zeetures's own pictures (the volcanic fruit's zfrt) are not in the
	// game's folders: they ship beside the program in zeetures-art, where the
	// world's image lookup (findImageFile) finds them, so ask it the same way
	// (owner, 2026-12-02: the Doctor's volcanic fruit had no picture)
	if (p.parent_path() == "Images" && findMainDirectoryFile(name).empty() && world.gallery) {
		if (auto img = world.gallery->getImage(stem, true)) {
			std::vector<Texture> textures(img->numframes());
			for (unsigned int i = 0; i < img->numframes(); i++)
				textures[i] = get_backend()->createTextureFromImage(img->getImageForFrame(i));
			return cache[name] = textures;
		}
	}
	if (ownKey) {
		std::vector<Texture> textures;
		if (auto path = findMainDirectoryFile(name); !path.empty()) {
			// (some breed packs hold an empty or cut-off file: no picture)
			try {
				MultiImage images = ImageUtils::ReadImage(path);
				for (auto& image : images)
					textures.push_back(image.width > 0 && image.height > 0 ? get_backend()->createTextureFromImage(image) : Texture());
			} catch (const std::exception& e) {
				fmt::print("Kits: {} can't be read ({})\n", name, e.what());
			}
		}
		return cache[name] = textures;
	}
	return cache[name] = LoadImageWithTransparentTopLeft(name);
}

const std::vector<Texture>& KitSprites(const std::string& name) {
	return kitSprites(name, false);
}

// A creature's body-part picture keeps its file's own transparent colour:
// the Breeds page took the top-left pixel's, and where a part's art reaches
// that corner (76 of the game's 1,184 part files at the picture facing the
// camera, most of them Ron's and Forest's) the background showed black and
// one of the art's colours showed through (owner, 2026-12-05)
const std::vector<Texture>& KitPartSprites(const std::string& name) {
	return kitSprites(name, true);
}

Agent* KitCreatureAgent() {
	return world.selectedcreature.get();
}

c2Creature* KitCreature() {
	auto* ca = dynamic_cast<CreatureAgent*>(world.selectedcreature.get());
	return ca ? dynamic_cast<c2Creature*>(ca->getCreature()) : nullptr;
}

static ChemicalNamesManager s_chemnames;

const std::vector<std::string>& KitChemicalNames() {
	return s_chemnames.getChemicalNames();
}

const std::vector<std::pair<std::string, std::vector<int>>>& KitChemicalGroups() {
	return s_chemnames.getChemicalGroups();
}

std::string KitChemicalGroupsOf(int chem) {
	std::vector<std::string> in;
	for (auto& [group, members] : KitChemicalGroups())
		if (group != "All" && std::find(members.begin(), members.end(), chem) != members.end())
			in.push_back(group);
	std::string out;
	for (size_t i = 0; i < in.size(); i++)
		out += (i == 0 ? "" : i + 1 < in.size() ? ", " : in.size() > 2 ? ", and " : " and ") + in[i];
	return out;
}

// Signposts to the Help (owner, 2026-12-02, from a player's stream: the
// Chemicals and Illness topics answered what they had looked up outside the
// game, and nothing in the kits pointed to them)
void KitHelpSign(const char* topic) {
	ImGui::SameLine();
	ImGui::PushID(topic);
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(70, 60, 36, 255));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(120, 100, 52, 255));
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 225, 140, 255));
	bool open = ImGui::SmallButton("?");
	ImGui::PopStyleColor(3);
	// developer aid: OPENC2E_WATCH_HELP_SIGNS prints where each sign is drawn
	// (whenever it moves), for OPENC2E_TEST_UI_CLICKS, and each one clicked
	if (static const bool watch = devenv("OPENC2E_WATCH_HELP_SIGNS") != nullptr; watch) {
		static std::map<std::string, std::pair<int, int>> told;
		ImVec2 mid = (ImGui::GetItemRectMin() + ImGui::GetItemRectMax()) / 2.0;
		std::pair<int, int> at((int)mid.x, (int)mid.y);
		if (told[topic] != at) {
			told[topic] = at;
			fmt::print("* HELP SIGN \"{}\" at {},{}\n", topic, at.first, at.second);
		}
		if (open)
			fmt::print("* HELP SIGN \"{}\" clicked\n", topic);
	}
	if (open)
		OpenHelpTopic(topic);
	if (ImGui::IsItemHovered()) {
		const std::string title = HelpTopicTitle(topic);
		UiLanguage::keep(title); // (in the player's language already)
		ImGuiUtils::SetTooltip("Help: %s", title.c_str());
	}
	ImGui::PopID();
}

bool KitNeedsCreature() {
	if (KitCreature())
		return true;
	ImGui::Dummy(ImVec2(360, 30));
	KitNote("No creature is selected. Pick one from the list above, or click a creature in the world.");
	ImGui::Dummy(ImVec2(360, 30));
	return false;
}

float KitLed(ImVec2 p, const std::string& text) {
	auto& led = KitSprites("Applet Data/led.s16");
	if (led.size() < 15)
		return 0;
	// a dark display plate, so unlit segments read as unlit
	{
		float w = 0;
		for (char ch : text)
			w += (ch == 'C' || ch == 'F' || ch == '.') ? led[ch == '.' ? 14 : 12].width + 1 : led[0].width + 1;
		ImGui::GetWindowDrawList()->AddRectFilled(p - ImVec2(3, 3), p + ImVec2(w + 2, 35), IM_COL32(4, 22, 6, 225), 3);
	}
	float x = 0;
	for (char ch : text) {
		int f;
		if (ch >= '0' && ch <= '9')
			f = ch - '0';
		else if (ch == '-')
			f = 11;
		else if (ch == 'C')
			f = 12;
		else if (ch == 'F')
			f = 13;
		else if (ch == '.')
			f = 14;
		else
			f = 10;
		// the small signs sit at the top of the digits, the point at the foot
		float dy = (f == 14) ? 32 - led[f].height : 0;
		DrawTexture(led[f], p + ImVec2(x, dy));
		x += led[f].width + 1;
	}
	return x;
}

// ---- the kits' own look (owner, 2026-11-12: one style everywhere, not C2's
// panel art; flat panels, bars and cards in the window's own colors) ----

ImU32 KitLevelColor(float level, bool need) {
	// green, amber, red: a need is good when low, anything else when high
	float good = need ? 1.0f - level : level;
	if (good > 0.7f)
		return Cues::fill(Cues::Good, IM_COL32(77, 204, 77, 255));
	if (good > 0.4f)
		return Cues::fill(Cues::Warn, IM_COL32(230, 179, 51, 255));
	return Cues::fill(Cues::Bad, IM_COL32(225, 72, 58, 255));
}

void KitBar(float level, const char* label, float width, bool need) {
	ImVec2 p = ImGui::GetCursorScreenPos();
	float h = ImGui::GetFrameHeight();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	level = std::clamp(level, 0.0f, 1.0f);
	dl->AddRectFilled(p, p + ImVec2(width, h), ImGui::GetColorU32(ImGuiCol_FrameBg), 2);
	if (level > 0)
		dl->AddRectFilled(p, p + ImVec2(std::max(2.0f, width * level), h), KitLevelColor(level, need), 2);
	if (Cues::on() && (need ? 1.0f - level : level) <= 0.4f) // (bad: striped)
		Cues::stripes(dl, p, p + ImVec2(width * level, h));
	if (label && *label) {
		ImVec2 ts = ImGui::CalcTextSize(label);
		ImVec2 tp = p + ImVec2(6, (h - ts.y) / 2);
		dl->AddText(tp + ImVec2(1, 1), IM_COL32(0, 0, 0, 170), label);
		dl->AddText(tp, IM_COL32(255, 255, 255, 255), label);
	}
	ImGui::Dummy(ImVec2(width, h));
}

void KitHeading(const char* text, const char* helpTopic) {
	ImGui::Spacing();
	ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1), "%s", text);
	if (helpTopic)
		KitHelpSign(helpTopic);
	ImVec2 p = ImGui::GetCursorScreenPos();
	float w = ImGui::GetContentRegionAvail().x;
	ImGui::GetWindowDrawList()->AddLine(p + ImVec2(0, -2), p + ImVec2(w, -2), IM_COL32(255, 225, 140, 60));
}

// what the player has folded, or opened, of what is otherwise the other way
static std::set<std::string>& folds() {
	static std::set<std::string> all = [] {
		std::set<std::string> v;
		std::istringstream in(readPlayerSetting("sections-folded"));
		for (std::string key; std::getline(in, key, '|');)
			if (!key.empty())
				v.insert(key);
		return v;
	}();
	return all;
}

static std::string foldKey(std::string key) {
	for (char& c : key)
		if (c == '|' || (unsigned char)c < 32)
			c = ' ';
	// (not a number that changes: "Words they know (81)")
	if (const size_t n = key.rfind(" ("); n != std::string::npos && key.back() == ')' && key.find_first_not_of("0123456789", n + 2) == key.size() - 1)
		key.resize(n);
	// (read back with no spaces at either end)
	const size_t a = key.find_first_not_of(' '), b = key.find_last_not_of(' ');
	return a == std::string::npos ? "" : key.substr(a, b - a + 1);
}

static void flipFold(const std::string& key) {
	auto& all = folds();
	if (key.empty())
		return;
	if (!all.erase(key))
		all.insert(key);
	std::string line;
	for (auto& k : all)
		line += (line.empty() ? "" : "|") + k;
	writePlayerSetting("sections-folded", line);
}

void KitFoldNext(const std::string& key, bool open) {
	ImGui::SetNextItemOpen(open != (folds().count(foldKey(key)) > 0), ImGuiCond_Always);
}

bool KitFoldKeep(const std::string& key, bool open, bool now) {
	const std::string k = foldKey(key);
	if (!ImGui::GetCurrentWindow()->SkipItems && ImGui::IsItemToggledOpen() && now == (open == (folds().count(k) > 0)))
		flipFold(k);
	return now;
}

// the arrow of a section, and the whole of its name to click
static bool foldArrow(const char* text, bool all, float height) {
	const std::string key = foldKey(fmt::format("{}/{}", [] {
		const char* w = ImGui::GetCurrentWindow()->RootWindow->Name;
		const char* id = std::strstr(w, "###");
		return std::string(id ? id + 3 : w); }(),
		text));
	bool open = all || !folds().count(key);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const float fs = ImGui::GetFontSize();
	ImGui::SetNextItemAllowOverlap();
	if (ImGui::InvisibleButton(fmt::format("##fold{}", text).c_str(), ImVec2(fs + 2 + ImGui::CalcTextSize(text, nullptr, true).x + fs, height)) && !all) {
		flipFold(key);
		open = !open;
	}
	const bool hovered = ImGui::IsItemHovered();
	if (hovered) {
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.35f), 3);
	}
	ImGui::RenderArrow(ImGui::GetWindowDrawList(), ImVec2(p.x, p.y + (height - fs) / 2 + fs * 0.1f), IM_COL32(255, 225, 140, hovered ? 255 : 170), open ? ImGuiDir_Down : ImGuiDir_Right, 0.8f);
	ImGui::SetCursorScreenPos(ImVec2(p.x + fs + 2, p.y));
	return open;
}

bool KitSection(const char* text, const char* helpTopic, bool all) {
	ImGui::Spacing();
	const ImVec2 from = ImGui::GetCursorScreenPos();
	const bool open = foldArrow(text, all, ImGui::GetTextLineHeight());
	ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1), "%s", text);
	if (helpTopic)
		KitHelpSign(helpTopic);
	const ImVec2 p(from.x, ImGui::GetCursorScreenPos().y);
	ImGui::GetWindowDrawList()->AddLine(p + ImVec2(0, -2), p + ImVec2(ImGui::GetContentRegionAvail().x, -2), IM_COL32(255, 225, 140, 60));
	return open;
}

bool FoldingSeparator(const char* text) {
	const ImGuiStyle& st = ImGui::GetStyle();
	const bool open = foldArrow(text, false, ImGui::GetTextLineHeight() + st.SeparatorTextPadding.y * 2);
	ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextPadding, ImVec2(0, st.SeparatorTextPadding.y));
	ImGui::SeparatorText(text);
	ImGui::PopStyleVar();
	return open;
}

void KitStatTile(const char* id, const char* head, const std::string& big, const char* unit, const char* sub, ImU32 subColor, float width, const std::vector<float>* trend) {
	const float h = 74;
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, p + ImVec2(width, h), IM_COL32(26, 28, 34, 255), 5);
	dl->AddRect(p, p + ImVec2(width, h), IM_COL32(70, 72, 80, 255), 5);
	dl->AddText(p + ImVec2(9, 6), ImGui::GetColorU32(ImGuiCol_TextDisabled), head);
	// the reading, at twice the size
	ImFont* f = ImGui::GetFont();
	float fs = ImGui::GetFontSize() * 2;
	dl->AddText(f, fs, p + ImVec2(9, 22), IM_COL32(235, 238, 242, 255), big.c_str());
	float bw = f->CalcTextSizeA(fs, FLT_MAX, 0, UiLanguage::shown(big).c_str()).x;
	if (unit && *unit)
		dl->AddText(p + ImVec2(13 + bw, 22 + fs - ImGui::GetFontSize() - 2), ImGui::GetColorU32(ImGuiCol_TextDisabled), unit);
	if (sub && *sub) {
		// (in a longer language, only the first half of "33.8 days / 16 h 5 min")
		std::string shown = UiLanguage::shown(sub);
		if (size_t half = shown.find(" / "); UiLanguage::current() != "en" && half != std::string::npos && ImGui::CalcTextSize(sub).x > width - 14)
			shown.resize(half);
		const ImGui::TextAsIs asIs;
		dl->AddText(p + ImVec2(9, h - ImGui::GetFontSize() - 6), subColor, shown.c_str());
	}
	// a trend line at the right, newest last
	if (trend && trend->size() >= 2) {
		float lo = *std::min_element(trend->begin(), trend->end()), hi = *std::max_element(trend->begin(), trend->end());
		if (hi - lo < 1e-3f) {
			lo -= 1;
			hi += 1;
		}
		float x0 = p.x + width - 64, x1 = p.x + width - 9, y0 = p.y + h - 26, y1 = p.y + h - 8;
		std::vector<ImVec2> pts;
		for (size_t i = 0; i < trend->size(); i++)
			pts.push_back(ImVec2(x0 + (x1 - x0) * i / (trend->size() - 1), y1 - (y1 - y0) * ((*trend)[i] - lo) / (hi - lo)));
		dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(110, 160, 230, 255), 0, 2);
	}
	ImGui::PushID(id);
	ImGui::InvisibleButton("tile", ImVec2(width, h));
	ImGui::PopID();
}

void KitCreaturePhoto(Agent* a, ImVec2 size) {
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	monikerData* m = a ? KitRecordsOf(a) : nullptr;
	Texture t = m && !m->photos.empty() ? KitPhotoTexture(engine.currentworlddir / m->photos.back()) : Texture();
	if (t)
		dl->AddImage(t.as<ImTextureID>(), p, p + size);
	else {
		dl->AddRectFilled(p, p + size, IM_COL32(18, 18, 20, 255));
		const char* none = "no photo yet";
		ImVec2 ns = ImGui::CalcTextSize(none);
		dl->AddText(p + ImVec2((size.x - ns.x) / 2, (size.y - ns.y) / 2), IM_COL32(110, 110, 110, 255), none);
	}
	dl->AddRect(p - ImVec2(1, 1), p + size + ImVec2(1, 1), IM_COL32(205, 170, 95, 255));
	ImGui::Dummy(size);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", t ? "Their latest photo (Owner's Kit, Photos)" : "Take one in the Owner's Kit, Photos");
}

bool KitBeginCard(const char* id, ImVec2 size) {
	ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(28, 29, 33, 255));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(205, 170, 95, 255));
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6);
	ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 2);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
	bool open = ImGui::BeginChild(id, size, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | (size.y == 0 ? ImGuiChildFlags_AutoResizeY : 0));
	return open;
}

void KitEndCard() {
	ImGui::EndChild();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor(2);
}

// ---- creatures and their records -----------------------------------------------

std::vector<std::shared_ptr<Agent>> KitLivingCreatures() {
	std::vector<std::shared_ptr<Agent>> out;
	for (auto& a : world.agents) {
		if (!a || a->isDying())
			continue;
		auto* ca = dynamic_cast<CreatureAgent*>(a.get());
		if (ca && ca->getCreature() && ca->getCreature()->isAlive())
			out.push_back(a);
	}
	return out;
}

c2Creature* KitC2Of(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<c2Creature*>(ca->getCreature()) : nullptr;
}

monikerData* KitRecordsOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	if (!ca || !ca->getCreature() || !world.history)
		return nullptr;
	std::string m = world.history->findMoniker(ca->getCreature()->getGenome());
	if (m.empty() || !world.history->hasMoniker(m))
		return nullptr;
	return &world.history->getMoniker(m);
}

std::string KitGivenName(Agent* a) {
	monikerData* m = KitRecordsOf(a);
	return m ? m->name : std::string();
}

const char* KitSpeciesWord(Agent* a) {
	switch (a ? a->genus : 1) {
		case 2: return "grendel";
		case 3: return "ettin";
		default: return "norn";
	}
}

std::string KitCreatureName(Agent* a) {
	monikerData* m = KitRecordsOf(a);
	if (m && !m->name.empty()) {
		UiLanguage::keep(m->name);
		return m->name;
	}
	return fmt::format("Unnamed {}", KitSpeciesWord(a));
}

static constexpr unsigned int TICKS_PER_PART = 3600, PARTS_PER_DAY = 5, DAYS_PER_SEASON = 4, SEASONS_PER_YEAR = 4;

unsigned int KitAgeTicks(monikerData& m) {
	unsigned int now = m.died ? m.diedtick : world.worldtickcount; // the dead age no more
	return now >= m.borntick ? now - m.borntick : 0;
}

// (owner, 2026-12-19: "40.2 days old / 20h 6m": the world's days to a
// tenth, a part being a fifth of a day, and the time it is in play at
// normal speed, always both; was "40 days 1 part", with the minutes of play
// in some places)
std::string KitDayCount(unsigned int ticks) {
	const unsigned int tenths = ticks / (TICKS_PER_PART * PARTS_PER_DAY / 10); // (rounded down)
	if (tenths == 0)
		return "under 0.1 days";
	return fmt::format("{}.{} day{}", tenths / 10, tenths % 10, tenths == 10 ? "" : "s");
}

std::string KitPlayTime(unsigned int ticks) {
	const unsigned int minutes = ticks / 600; // C2 runs 10 world ticks a second
	if (minutes >= 60)
		return fmt::format("{}h {}m", minutes / 60, minutes % 60);
	return minutes ? fmt::format("{}m", minutes) : std::string("under 1m");
}

std::string KitAgeText(unsigned int ticks, bool old) {
	return fmt::format("{}{} / {}", KitDayCount(ticks), old ? " old" : "", KitPlayTime(ticks));
}

std::string KitDateText(unsigned int tick) {
	// counted back from today's calendar
	long long nowParts = (((long long)world.year * SEASONS_PER_YEAR + world.season) * DAYS_PER_SEASON + world.dayofseason) * PARTS_PER_DAY + world.timeofday;
	long long ago = world.worldtickcount >= tick ? (world.worldtickcount - tick) / TICKS_PER_PART : 0;
	long long p = std::max(0LL, nowParts - ago);
	long long day = p / PARTS_PER_DAY;
	int dayOfSeason = (int)(day % DAYS_PER_SEASON);
	long long season = day / DAYS_PER_SEASON;
	static const char* seasons[] = {"Spring", "Summer", "Autumn", "Winter"};
	return fmt::format("{}, day {}, year {:03d}", seasons[season % SEASONS_PER_YEAR], dayOfSeason + 1, season / SEASONS_PER_YEAR);
}

float KitOrganHealth(c2Creature* c, int* damaged, float* average, int* weakest) {
	float sum = 0, worst = 1.0f;
	int n = 0, bad = 0, worstAt = -1;
	auto& organs = c->getOrgans();
	for (size_t i = 0; i < organs.size(); i++) {
		auto& o = organs[i];
		float start = o->getInitialLifeforce();
		if (start <= 0)
			continue;
		float h = std::clamp(o->getShortTermLifeforce() / start, 0.0f, 1.0f);
		sum += h;
		n++;
		if (h < 0.75f)
			bad++;
		if (h < worst || worstAt < 0) {
			worst = h;
			worstAt = (int)i;
		}
	}
	if (damaged)
		*damaged = bad;
	if (average)
		*average = n ? sum / n : 1.0f;
	if (weakest)
		*weakest = worstAt;
	return n ? worst : 1.0f;
}

static const float ILLNESS_TAKES = 0.15f, NEED_TAKES = 0.10f;

float KitHealthSum(float organs, const std::vector<float>& illnesses, int needsAtFull) {
	float h = organs - NEED_TAKES * needsAtFull;
	for (float left : illnesses)
		h -= ILLNESS_TAKES * std::clamp(left, 0.0f, 1.0f);
	return std::clamp(h, 0.0f, 1.0f);
}

KitHealth KitHealthOf(c2Creature* c) {
	KitHealth h;
	h.worst = KitOrganHealth(c, &h.damaged, &h.organs, &h.weakest);
	if (h.weakest >= 0) {
		auto& o = c->getOrgans()[h.weakest];
		h.mends = std::clamp(o->getLongTermLifeforce() / o->getInitialLifeforce(), 0.0f, 1.0f);
	}
	if (!c->isAlive()) {
		h.overall = 0;
		return h;
	}
	std::vector<float> ill;
	if (world.history)
		for (auto& i : Disease::illnessesOf(world.history->findMoniker(c->getGenome())))
			if (const Disease::Strain* s = Disease::strain(i.strain)) {
				ill.push_back(std::clamp(1 - c->getChemical((unsigned char)(240 + s->antigen)) / (float)Disease::antibodyToRecover(), 0.0f, 1.0f));
				h.illness += ILLNESS_TAKES * ill.back();
			}
	const int SEX_DRIVE = 12;
	for (int d = 0; d < 17; d++)
		if (d != SEX_DRIVE && c->getDrive(d) >= 254) // (at the full, as the Observation Kit's ailments have it)
			h.full.push_back(d);
	h.overall = KitHealthSum(h.organs, ill, (int)h.full.size());
	return h;
}

std::string KitWhere(Agent* a) {
	if (!a)
		return {};
	return KitWhereAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
}

std::string KitWhereAt(float cx, float cy) {
	const World::FavoritePlace* best = nullptr;
	float bestd = 1e30f;
	for (auto& f : world.favoriteplaces) {
		if (f.name.empty())
			continue;
		// places store the camera's top-left; their middle is about 400 x 250 in
		float dx = cx - (f.x + 400), dy = cy - (f.y + 250);
		float d = dx * dx + dy * dy;
		if (d < bestd) {
			bestd = d;
			best = &f;
		}
	}
	if (best)
		UiLanguage::keep(best->name);
	if (best && bestd < 900.0f * 900.0f)
		return fmt::format("near {}", best->name);
	// otherwise its part of the metaroom: fifths across, thirds down
	MetaRoom* m = world.map && cx >= 0 && cy >= 0 ? world.map->metaRoomAt((unsigned int)cx, (unsigned int)cy) : nullptr;
	if (m && m->width() > 0 && m->height() > 0) {
		static const char* const ACROSS[5] = {"far west", "west", "middle", "east", "far east"};
		int i = std::clamp((int)((cx - m->x()) / m->width() * 5), 0, 4), j = std::clamp((int)((cy - m->y()) / m->height() * 3), 0, 2);
		return fmt::format("{}in the {}", j == 0 ? "high up " : j == 2 ? "low down " : "", ACROSS[i]);
	}
	if (best)
		return fmt::format("far from {}", best->name);
	return fmt::format("{:.0f}, {:.0f}", cx, cy);
}

// a small picture of a metaroom's background, made once per background;
// with Old Albia open (C1Layer.h), its picture under the map's and the rock
// ceiling where they meet, so the kits' maps reach down into it too (owner,
// 2026-12-05: "when Old Albia is activated, the Map tab of the Ecology Kit
// should add the new layers to it--and so should the Places tab of the Mind
// Kit"). KitMapHeight is how much of the world it covers. Since 2026-12-07
// (owner: "with Old Albia deactivated, remove Old Albia from the maps in the
// Mind and Ecology Kits, but add a checkbox beneath both maps to show Old
// Albia: unchecked by default while deactivated, checked by default while
// activated"), only as KitMapShowsBelow() says, open or closed.
static bool s_mapBelow = false;
static int s_mapBelowFor = -1; // (the open state it was last set for)

bool KitMapShowsBelow() {
	if (!C1Layer::found())
		return false;
	const int o = C1Layer::open() ? 1 : 0;
	if (o != s_mapBelowFor) {
		s_mapBelowFor = o;
		s_mapBelow = o == 1;
	}
	return s_mapBelow;
}

void KitMapBelowCheckbox(MetaRoom* m) {
	if (!C1Layer::found() || !C1Layer::mapBackground(m))
		return;
	KitMapShowsBelow();
	ImGui::Checkbox("Show Old Albia", &s_mapBelow);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip(C1Layer::open() ? "The map reaches down into Old Albia" : "Old Albia is closed (Preferences); show it on the map anyway");
}

int KitMapHeight(MetaRoom* m, bool below) {
	if (!m)
		return 0;
	return (int)(below && C1Layer::mapBackground(m) ? m->height() + C1Layer::mapHeight() : m->height());
}

Texture KitMapPicture(MetaRoom* m, int& w, int& h, bool showBelow) {
	static std::map<std::string, std::tuple<Texture, int, int>> cache;
	auto bk = m ? m->getCurrentBackground() : nullptr;
	if (!bk || bk->images.empty())
		return {};
	auto below = showBelow ? C1Layer::mapBackground(m) : nullptr;
	int seamY = 0;
	auto seam = below ? C1Layer::mapCeiling(seamY) : nullptr;
	if (below && below->images.empty())
		below = nullptr;
	const std::string key = bk->getName() + (below ? "+below" : "");
	auto it = cache.find(key);
	if (it != cache.end()) {
		w = std::get<1>(it->second);
		h = std::get<2>(it->second);
		return std::get<0>(it->second);
	}
	::Image rgb = ImageUtils::ToRGB24(bk->images[0]);
	::Image under = below ? ImageUtils::ToRGB24(below->images[0]) : ::Image();
	const ::Image* sm = seam && !seam->images.empty() && seam->images[0].format == if_rgba32 ? &seam->images[0] : nullptr;
	const int W = rgb.width, top = rgb.height;
	const int H = below ? std::max(top, KitMapHeight(m, true)) : top;
	// one pixel of the whole: the map's own picture, the one under it, and
	// the ceiling strip over both where they meet
	auto px = [&](int xx, int yy, int out[3]) {
		const uint8_t* p = nullptr;
		if (yy < top)
			p = rgb.data.data() + (size_t(yy) * W + xx) * 3;
		else if (below && yy - top < (int)under.height && xx < (int)under.width)
			p = under.data.data() + (size_t(yy - top) * under.width + xx) * 3;
		for (int c = 0; c < 3; c++)
			out[c] = p ? p[c] : 0;
		if (sm && yy >= seamY && yy - seamY < (int)sm->height && xx < (int)sm->width) {
			const uint8_t* q = sm->data.data() + (size_t(yy - seamY) * sm->width + xx) * 4;
			for (int c = 0; c < 3; c++)
				out[c] = (out[c] * (255 - q[3]) + q[c] * q[3]) / 255;
		}
	};
	w = 660;
	h = std::max(1, (int)std::lround((double)H * w / W));
	::Image out;
	out.width = w;
	out.height = h;
	out.format = if_rgba32;
	out.data = shared_array<uint8_t>(size_t(w) * h * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int x0 = x * W / w, x1 = std::max(x0 + 1, (x + 1) * W / w), ya = y * H / h, yb = std::max(ya + 1, (y + 1) * H / h);
			int sum[3] = {0, 0, 0}, n = 0;
			for (int yy = ya; yy < yb; yy += 2)
				for (int xx = x0; xx < x1; xx += 2) {
					int p[3];
					px(xx, yy, p);
					sum[0] += p[0], sum[1] += p[1], sum[2] += p[2], n++;
				}
			uint8_t* d = out.data.data() + (size_t(y) * w + x) * 4;
			for (int c = 0; c < 3; c++)
				d[c] = (uint8_t)(sum[c] / std::max(1, n) * 45 / 100); // dimmed, so the marks stand out
			d[3] = 255;
		}
	Texture t = get_backend()->createTextureFromImage(out);
	cache[key] = {t, w, h};
	return t;
}

void KitGoTo(const std::shared_ptr<Agent>& a) {
	if (!a)
		return;
	world.selectCreature(a);
	engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
	int cx = (int)(a->x + a->getWidth() / 2.0f) - (int)engine.camera->getWidth() / 2;
	int cy = (int)(a->y + a->getHeight() / 2.0f) - (int)engine.camera->getHeight() / 2;
	engine.camera->moveToGlobal(cx, cy, UiPanStyle());
}

void KitLookAt(const std::shared_ptr<Agent>& a) {
	if (!a)
		return;
	engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
	int cx = (int)(a->x + a->getWidth() / 2.0f) - (int)engine.camera->getWidth() / 2;
	int cy = (int)(a->y + a->getHeight() / 2.0f) - (int)engine.camera->getHeight() / 2;
	engine.camera->moveToGlobal(cx, cy, UiPanStyle());
}

std::string KitCategoryNoun(int category) {
	size_t w = category >= 0 ? (size_t)Language::wordOfKind(category) : 0;
	std::string s = category >= 0 && w < engine.wordlist.size() ? engine.wordlist[w] : "";
	while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n'))
		s.pop_back();
	while (!s.empty() && s.front() == ' ')
		s.erase(s.begin());
	if (s.empty())
		return fmt::format("kind {}", category);
	s[0] = (char)toupper((unsigned char)s[0]);
	return s;
}

// ---- layout shared by the kits -----------------------------------------------------

void KitCreatureHeader() {
	auto all = KitLivingCreatures();
	Agent* sel = KitCreatureAgent();
	if (all.empty() && !sel)
		return;
	std::vector<std::pair<std::string, std::shared_ptr<Agent>>> list;
	for (auto& a : all)
		list.push_back({KitCreatureName(a.get()), a});
	std::sort(list.begin(), list.end(), [](auto& x, auto& y) { return x.first < y.first; });
	int at = -1;
	for (size_t i = 0; i < list.size(); i++)
		if (list[i].second.get() == sel)
			at = (int)i;
	int n = (int)list.size();
	ImGui::BeginDisabled(n == 0 || (n == 1 && at == 0));
	if (ImGui::ArrowButton("##prevcreature", ImGuiDir_Left))
		KitGoTo(list[at < 0 ? n - 1 : (at + n - 1) % n].second);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("The previous creature");
	ImGui::SameLine(0, 2);
	if (ImGui::ArrowButton("##nextcreature", ImGuiDir_Right))
		KitGoTo(list[at < 0 ? 0 : (at + 1) % n].second);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("The next creature");
	ImGui::EndDisabled();
	ImGui::SameLine();
	auto describe = [](Agent* a) {
		c2Creature* c = KitC2Of(a);
		std::string kind = fmt::format("{} {}", c && c->isFemale() ? "female" : "male", KitSpeciesWord(a));
		if (c && !c->isAlive())
			kind += ", dead";
		return fmt::format("{}  ({})", KitCreatureName(a), kind);
	};
	std::string preview = sel ? describe(sel) : std::string("Choose a creature");
	ImGui::SetNextItemWidth(260);
	if (ImGui::BeginCombo("##creature", preview.c_str())) {
		for (auto& [name, a] : list) {
			ImGui::PushID(a.get());
			if (ImGui::Selectable(describe(a.get()).c_str(), a.get() == sel))
				KitGoTo(a);
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("The creature these pages show; choose another here or click one in the world");
}

// A note wraps at the window's width and does not count toward it, so a
// window fits its other content (a wrapped line otherwise holds a window at
// whatever width it had, after a wider page).
static void kitNoteV(const ImVec4& color, const char* fmt, va_list args) {
	ImGuiWindow* w = ImGui::GetCurrentWindow();
	float keepMax = w->DC.CursorMaxPos.x, keepIdeal = w->DC.IdealMaxPos.x;
	ImGui::PushStyleColor(ImGuiCol_Text, color);
	ImGui::PushTextWrapPos(0.0f); // the window's width
	ImGui::TextWrappedV(fmt, args);
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
	w->DC.CursorMaxPos.x = keepMax;
	w->DC.IdealMaxPos.x = keepIdeal;
}

void KitNote(const char* fmt, ...) {
	va_list args;
	va_start(args, fmt);
	kitNoteV(ImGui::GetStyle().Colors[ImGuiCol_TextDisabled], fmt, args);
	va_end(args);
}

void KitNoteColored(const ImVec4& color, const char* fmt, ...) {
	va_list args;
	va_start(args, fmt);
	kitNoteV(color, fmt, args);
	va_end(args);
}

void KitCenterNext(float width) {
	float spare = ImGui::GetContentRegionAvail().x - width;
	if (spare > 1)
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spare / 2);
}

// ---- eggs ------------------------------------------------------------------------

std::string KitEggGenome(Agent* egg) {
	if (!egg || !egg->var[0].hasInt() || egg->var[0].getInt() == 0)
		return "";
	int v = egg->var[0].getInt();
	std::string name((const char*)&v, 4);
	for (char ch : name)
		if (!std::isalnum((unsigned char)ch))
			return "";
	return name;
}

std::vector<std::shared_ptr<Agent>> KitUnhatchedEggs() {
	std::vector<std::shared_ptr<Agent>> out;
	for (auto& a : world.agents) {
		// creatures' eggs only (2 5 2: laid by a creature or taken from the
		// Hatchery); not the world's own grendel and ettin eggs (2 5 3 and
		// 2 5 4, which it makes itself; owner, 2026-11-11)
		if (!a || a->isDying() || a->family != 2 || a->genus != 5 || a->species != 2)
			continue;
		// hatched: an empty shell waiting to be removed (pose 7)
		int pose = -1;
		if (auto* sp = dynamic_cast<SpritePart*>(a->part(0)))
			pose = sp->getPose();
		if (pose == 7)
			continue;
		out.push_back(a);
	}
	return out;
}

std::shared_ptr<Agent> KitEggOf(const std::string& genome) {
	if (genome.empty())
		return nullptr;
	for (auto& a : KitUnhatchedEggs())
		if (KitEggGenome(a.get()) == genome)
			return a;
	return nullptr;
}

std::shared_ptr<Agent> KitHatchedFrom(const std::string& genome) {
	if (genome.empty())
		return nullptr;
	for (auto& [mon, m] : world.history->all()) {
		Agent* a = m.owner.get();
		if (!a || a->isDying())
			continue;
		for (auto& ev : m.events)
			if (ev.eventno == 2 && ev.monikers[1] == genome)
				return AgentRef(a).lock();
	}
	return nullptr;
}

std::string KitEggState(Agent* egg) {
	if (!egg)
		return "";
	if (egg->carriedby)
		return "being carried";
	auto room = roomContainingAgent(AgentRef(egg));
	if (room && room->type == 2 && !(eggsInWater() && egg->family == 2 && egg->genus == 5 && egg->species == 2))
		return "in water: it hatches once it is on dry land";
	if (Weather::snowedUnder(egg))
		return "under the snow: it waits for the thaw, or to be carried indoors";
	if (egg->timerrate == 0)
		return "not counting down yet";
	return "counting down to hatching";
}

// ---- shelves of COBs (Doctor, Aphrodisiacs) -------------------------------------

std::vector<std::string> KitAppletDataFiles(const std::string& sub, const std::string& ext) {
	namespace fs = std::filesystem;
	std::vector<std::string> out;
	for (auto& dir : getMainDirectories()) {
		std::error_code ec;
		for (auto& a : fs::directory_iterator(dir, ec)) {
			if (to_ascii_lowercase(a.path().filename().string()) != "applet data")
				continue;
			for (auto& b : fs::directory_iterator(a.path(), ec)) {
				if (to_ascii_lowercase(b.path().filename().string()) != to_ascii_lowercase(sub) || !b.is_directory())
					continue;
				for (auto& f : fs::directory_iterator(b.path(), ec))
					if (to_ascii_lowercase(f.path().extension().string()) == ext)
						out.push_back(f.path().string());
			}
		}
	}
	std::sort(out.begin(), out.end());
	return out;
}

struct ShelfItem {
	std::string name, description, file;
	Texture picture;
	bool volcanicFruit = false; // Zeetures's own: made by script, not a COB (see below)
	int medicine = -1; // Zeetures's own medicine (creatures/Medicine.h), made by script: 0 cough syrup, 1 fever drops, 2 painkiller
	std::vector<std::pair<int, ScriptStimulus>> readings; // what its scripts give creatures, by event
	std::tuple<int, int, int> classifier{0, 0, 0}; // what its injection script makes ("setv cls2 F G S")
};

static std::vector<ShelfItem>& shelfItems(const std::string& sub) {
	static std::map<std::string, std::vector<ShelfItem>> cache;
	auto it = cache.find(sub);
	if (it != cache.end())
		return it->second;
	auto& list = cache[sub];
	for (auto& f : KitAppletDataFiles(sub, ".cob")) {
		try {
			c2cobfile cob(f);
			for (auto b : cob.blocks) {
				if (b->type != "agnt")
					continue;
				cobAgentBlock a(b);
				ShelfItem m;
				m.name = a.name;
				m.description = a.description;
				m.file = f;
				// what it does, read from its scripts (owner, 2026-11-29)
				for (auto& r : stimuliInText(a.installscript))
					m.readings.push_back(r);
				{
					std::string t = a.installscript;
					std::replace(t.begin(), t.end(), ',', ' ');
					int f = 0, g = 0, sp = 0;
					size_t at = t.find("setv cls2 ");
					if (at != std::string::npos && sscanf(t.c_str() + at, "setv cls2 %d %d %d", &f, &g, &sp) == 3)
						m.classifier = {f, g, sp};
				}
				for (auto& text : a.scripts)
					for (auto& r : stimuliInText(text))
						m.readings.push_back(r);
				if (a.thumbnail.width > 0)
					m.picture = get_backend()->createTextureFromImage(a.thumbnail);
				list.push_back(m);
				break;
			}
		} catch (std::exception& e) {
			fmt::print("Kits: couldn't read {}: {}\n", f, e.what());
		}
	}
	// the volcanic bushes' fruit on the Doctor's shelf (owner, 2026-11-21:
	// "add a fruit from that bush to the Doctor tab ... make it clear it is
	// for heavy metals from radiation poisoning"): Zeetures's own fruit
	// (food.cos, sprite zfrt), made where it is wanted
	if (sub == "Medicine" && engine.version == 2) {
		ShelfItem m;
		m.name = "Volcanic fruit";
		m.description = "For heavy metals from radiation poisoning. The fruit of the ember-red bushes by the volcano carries "
						"EDTA, the only cure for the heavy metals that radiation (and some poisoned foods) leave in a creature, "
						"and it soothes the pain they cause at once. One ripe fruit clears about a seventh of the most a creature "
						"can carry; a badly poisoned one needs several. It is ordinary food, too.";
		m.volcanicFruit = true;
		const auto& frames = KitSprites("Images/zfrt.s16");
		int frame = (int)std::min(3u, world.season) * 6 + 2; // this season's ripe fruit
		if (frame < (int)frames.size())
			m.picture = frames[frame];
		list.push_back(m);
	}
	// Zeetures's own medicines for the symptoms of illness (owner,
	// 2026-12-02, from a player's stream: bring back Creatures 1's cough,
	// fever, and pain medicines): relief only, the illness runs its course
	// (creatures/Medicine.h; bottles 2 12 201-203, additions/medicines.cos;
	// pictures zmdb, drawn by art/medicines.py)
	if (sub == "Medicine" && engine.version == 2) {
		static const char* names[Medicine::COUNT] = {"Cough syrup", "Fever drops", "Painkiller"};
		static const char* descriptions[Medicine::COUNT] = {
			"Eases coughing for a while. Does not cure the illness. A sweet syrup that takes away the histamine B "
			"that makes a creature cough, for about three minutes; the cough comes back if the illness has not run its course.",
			"Brings a fever down for a while. Does not cure the illness. The drops take away the fever toxin that "
			"keeps an ill creature hot, for about three minutes, and cool the creature a little at once. Getting better "
			"takes just as long: the body makes its antibodies all the same.",
			"Eases pain for a while, whatever its cause. Does not cure the illness, or mend what hurts. It soothes "
			"at once and keeps pain down for about two minutes. It makes a creature a little sleepy.",
		};
		// (the bottles as they are in the world, 16 x 24: the size of the
		// game's own medicines' pictures on the shelf, about 14 x 20)
		auto pictures = world.gallery ? world.gallery->getImage("zmdb", true) : nullptr;
		for (int i = 0; i < Medicine::COUNT; i++) {
			ShelfItem m;
			m.name = names[i];
			m.description = descriptions[i];
			m.medicine = i;
			if (pictures && (unsigned int)i < pictures->numframes())
				m.picture = get_backend()->createTextureFromImage(pictures->getImageForFrame(i));
			list.push_back(m);
		}
	}
	for (auto& m : list) // (as their files name them, but for ours)
		UiLanguage::keep(m.name), UiLanguage::keep(m.description);
	return list;
}

// beside the creature the kit is showing, else the middle of the view
static bool besideCreature(float& x, float& y) {
	if (Agent* a = KitCreatureAgent()) {
		x = a->x + a->getWidth() / 2.0f + 30.0f;
		y = a->y;
	} else if (engine.camera) {
		x = (float)engine.camera->getXCentre();
		y = (float)engine.camera->getYCentre();
	} else
		return false;
	return true;
}

// a medicine beside the creature the kit is showing (else in the middle of
// the view), as the volcanic fruit is put
static void makeMedicine(int index) {
	float x, y;
	if (!besideCreature(x, y))
		return;
	world.executeInitScriptText("Health Kit: medicine", Medicine::makeScript(index, x, y));
}

// a ripe volcanic fruit beside the creature the kit is showing (else in the
// middle of the view), as the bushes make theirs (food.cos)
static void makeVolcanicFruit() {
	float x, y;
	if (!besideCreature(x, y))
		return;
	int season = (int)std::min(3u, world.season);
	world.executeInitScriptText("Health Kit: volcanic fruit",
		fmt::format("inst new: simp zfrt 6 {} 1600 0 setv cls2 2 25 {} setv ov02 2 pose 2 setv attr 195 bhvr 0 64 "
					"setv accg 3 setv rest 30 setv grav 1 tick 6000 mvto {:.0f} {:.0f} slow",
			season * 6, 141 + season, x, y));
}

// The Doctor's medicines into the hand (Caitlin, playtesting, 2026-12-12:
// they appeared by the incubator, as the injector's objects do, and the
// view went there; she wanted them "in the hand wherever the player is", to
// give to the creature at once): the first new object the hand can carry
// is picked up, as a right-click does. With the hand already full it is put
// beside the creature the kit shows instead. The words for the kit's line,
// or empty if nothing new could be carried.
static std::string intoHand(const std::set<Agent*>& before, const std::string& name) {
	PointerAgent* hand = world.hand();
	if (!hand)
		return "";
	for (auto& a : world.agents) {
		if (!a || before.count(a.get()) || a->family != 2 || !(a->attr & 2) || a->carriedby || a->invehicle)
			continue;
		if (hand->carrying) {
			float x, y;
			if (besideCreature(x, y))
				a->moveTo(x - a->getWidth() / 2.0f, y);
			if (Agent* c = KitCreatureAgent())
				return fmt::format("The hand is already holding something, so {} is beside {}.", name, KitCreatureName(c));
			return fmt::format("The hand is already holding something, so {} is in the middle of the view.", name);
		}
		a->queueScript(4, hand); // (picked up, as a right-click does)
		return fmt::format("{} is in the hand. Take it to your creature and encourage them to take it.", name);
	}
	return "";
}

void KitCobShelf(const char* subfolder, const char* hint, const char* added, bool intoHand_) {
	static std::map<std::string, int> selectedBy;
	static std::map<std::string, std::string> messageBy;
	int& selected = selectedBy.try_emplace(subfolder, -1).first->second;
	// (developer aid: OPENC2E_SHELF_SELECT=N starts with item N chosen, for pictures)
	if (static bool asked = false; !asked) {
		asked = true;
		if (const char* n = devenv("OPENC2E_SHELF_SELECT"))
			selected = atoi(n);
	}
	std::string& message = messageBy[subfolder];
	auto& items = shelfItems(subfolder);
	if (items.empty()) {
		ImGui::TextDisabled("Nothing found in Applet Data/%s.", subfolder);
		return;
	}
	// the items as tiles, four to a row: each one's own picture, its name
	const float TW = 124, TH = 92;
	const int per = 4;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	for (size_t i = 0; i < items.size(); i++) {
		auto& m = items[i];
		if (i % per)
			ImGui::SameLine();
		ImVec2 at = ImGui::GetCursorScreenPos();
		ImGui::PushID((int)i);
		if (ImGui::InvisibleButton("item", ImVec2(TW, TH)))
			selected = (int)i;
		bool hov = ImGui::IsItemHovered();
		ImGui::PopID();
		bool sel = (int)i == selected;
		dl->AddRectFilled(at, at + ImVec2(TW, TH), sel ? IM_COL32(48, 44, 30, 255) : hov ? IM_COL32(38, 40, 48, 255) : IM_COL32(26, 28, 34, 255), 5);
		dl->AddRect(at, at + ImVec2(TW, TH), sel ? IM_COL32(205, 170, 95, 255) : IM_COL32(70, 72, 80, 255), 5, 0, sel ? 2.0f : 1.0f);
		if (m.picture) {
			float w = (float)m.picture.width, h = (float)m.picture.height;
			float sc = std::min(1.0f, std::min((TW - 16) / w, (TH - 30) / h));
			ImVec2 sz(w * sc, h * sc);
			ImVec2 ip = at + ImVec2((TW - sz.x) / 2, 6 + (TH - 30 - sz.y) / 2);
			dl->AddImage(m.picture.as<ImTextureID>(), ip, ip + sz);
		}
		// the name, cut to fit
		std::string name = UiLanguage::shown(m.name);
		if (ImGui::CalcTextSize(name.c_str()).x > TW - 10) {
			while (!name.empty() && ImGui::CalcTextSize((name + "...").c_str()).x > TW - 10)
				name = PixelText::dropLast(name); // (a whole letter, however many bytes)
			name += "...";
		}
		ImVec2 ts = ImGui::CalcTextSize(name.c_str());
		dl->AddText(at + ImVec2((TW - ts.x) / 2, TH - ts.y - 6), IM_COL32(222, 224, 228, 255), name.c_str());
		if (hov)
			ImGuiUtils::SetTooltip("%s", m.name.c_str());
	}
	ImGui::Spacing();
	const float width = per * TW + (per - 1) * ImGui::GetStyle().ItemSpacing.x;
	if (selected >= 0 && selected < (int)items.size()) {
		auto& m = items[selected];
		KitBeginCard("about", ImVec2(width, 0));
		ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1), "%s", m.name.c_str());
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - 24);
		ImGui::TextDisabled("%s", m.description.c_str());
		ImGui::PopTextWrapPos();
		// what it gives a creature, from its own scripts (the volcanic
		// fruit's from the bushes' fruit script, as it is now)
		std::vector<std::pair<int, ScriptStimulus>> readings = m.readings;
		int cf = 0, cg = 0, cs = 0;
		if (m.volcanicFruit)
			cf = 2, cg = 25, cs = 141 + (int)std::min(3u, world.season);
		else if (m.medicine >= 0)
			cf = 2, cg = 12, cs = Medicine::FIRST_SPECIES + m.medicine;
		else if (readings.empty())
			// (a COB that only adds another of something the world already
			// has, as the fruit do: its kind's scripts, as installed)
			std::tie(cf, cg, cs) = m.classifier;
		if (cf > 0)
			for (int event : {12, 1, 2, 3, 4, 5, 9})
				if (auto sc = world.scriptorium->getScript((unsigned char)cf, (unsigned char)cg, (unsigned short)cs, (unsigned short)event))
					for (auto& st : stimuliOf(*sc))
						readings.push_back({event, st});
		// (in a box of their own that scrolls: the volcanic fruit's, ripe
		// and overripe, made the Health Kit taller than the screen; with
		// kits in their own windows the window system moved its window
		// where the kit no longer knew it was, and the kit seemed to
		// close; a player's report, 2026-12-03)
		if (!readings.empty()) {
			// (at most what fits above the bottom of the screen the kit is
			// on, or of the game window, leaving room for the button below)
			const float bottom = KitScreen().first;
			const float below = ImGui::GetFrameHeightWithSpacing() * 2 + ImGui::GetStyle().WindowPadding.y * 2 + 16;
			const float most = std::clamp(bottom - ImGui::GetCursorScreenPos().y - below, 90.0f, 230.0f);
			ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, most));
			if (ImGui::BeginChild("readings", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY))
				KitChemicalReadings(readings);
			ImGui::EndChild();
		}
		ImGui::Spacing();
		if (ImGui::Button(intoHand_ ? "Take one in the hand" : "Add to the world")) {
			if (std::string(subfolder) == "Aphrodisiacs")
				Achievements::note("encouragement");
			try {
				std::set<Agent*> before;
				if (intoHand_)
					for (auto& a : world.agents)
						before.insert(a.get());
				if (m.volcanicFruit)
					makeVolcanicFruit();
				else if (m.medicine >= 0)
					makeMedicine(m.medicine);
				else {
					CobManager cm;
					cm.inject(CobManager::CobFileInfo(m.name, m.file));
				}
				message = intoHand_ ? intoHand(before, m.name) : std::string();
				if (message.empty())
					message = fmt::format(fmt::runtime(added), m.name);
			} catch (std::exception& e) {
				message = fmt::format("Couldn't add {}: {}", m.name, e.what());
			}
		}
		KitEndCard();
	} else {
		KitNote("%s", hint);
	}
	if (!message.empty())
		ImGui::TextUnformatted(message.c_str());
}

// ---- gene notes ---------------------------------------------------------------------

// plain text from a note's RTF: font and color tables dropped, \par as a
// new line, other control words and braces removed
static std::string rtfToText(const std::string& r) {
	std::string out;
	int skipDepth = -1, depth = 0;
	for (size_t i = 0; i < r.size(); i++) {
		char ch = r[i];
		if (ch == '{') {
			depth++;
			if (skipDepth < 0 && (r.compare(i, 9, "{\\fonttbl") == 0 || r.compare(i, 10, "{\\colortbl") == 0))
				skipDepth = depth;
			continue;
		}
		if (ch == '}') {
			if (depth == skipDepth)
				skipDepth = -1;
			depth--;
			continue;
		}
		if (skipDepth >= 0)
			continue;
		if (ch == '\\') {
			size_t j = i + 1;
			while (j < r.size() && isalpha((unsigned char)r[j]))
				j++;
			std::string word = r.substr(i + 1, j - i - 1);
			while (j < r.size() && (isdigit((unsigned char)r[j]) || r[j] == '-'))
				j++;
			if (j < r.size() && r[j] == ' ')
				j++;
			if (word == "par")
				out += '\n';
			else if (word.empty() && j < r.size() && r[j] == '\'' && j + 2 < r.size()) { // \'hh, a character by number
				out += (char)std::stoi(r.substr(j + 1, 2), nullptr, 16);
				j += 3;
			} else if (word.empty() && j < r.size()) // an escaped character
				out += r[j++];
			i = j - 1;
			continue;
		}
		if (ch == '\r' || ch == '\n')
			continue;
		out += ch;
	}
	while (!out.empty() && isspace((unsigned char)out.back()))
		out.pop_back();
	while (!out.empty() && isspace((unsigned char)out.front()))
		out.erase(out.begin());
	return out;
}

// "002 HEART - Organ" -> "Heart"; words in capitals of 4 letters or more
// get ordinary capitalization ("CNS" stays)
static std::string tidyCaption(std::string c) {
	if (c.size() > 4 && isdigit((unsigned char)c[0]) && isdigit((unsigned char)c[1]) && isdigit((unsigned char)c[2]) && c[3] == ' ')
		c = c.substr(4);
	auto dash = c.rfind(" - ");
	if (dash != std::string::npos)
		c = c.substr(0, dash);
	while (!c.empty() && c.back() == ' ')
		c.pop_back();
	std::string out;
	size_t i = 0;
	while (i < c.size()) {
		size_t j = i;
		while (j < c.size() && c[j] != ' ')
			j++;
		std::string w = c.substr(i, j - i);
		int letters = 0;
		bool allcaps = true;
		for (char ch : w)
			if (isalpha((unsigned char)ch)) {
				letters++;
				if (islower((unsigned char)ch))
					allcaps = false;
			}
		if (allcaps && letters >= 4) {
			bool first = true;
			for (char& ch : w)
				if (isalpha((unsigned char)ch)) {
					ch = first ? ch : (char)tolower((unsigned char)ch);
					first = false;
				}
		}
		out += w;
		if (j < c.size())
			out += ' ';
		i = j + 1;
	}
	return out;
}

using NoteKey = std::tuple<int, int, int>; // type, subtype, number (the gene's "which", or its place among its kind from 1)

static const std::map<NoteKey, KitGeneNote>& notesFile(const std::string& name) {
	static std::map<std::string, std::map<NoteKey, KitGeneNote>> cache;
	auto it = cache.find(name);
	if (it != cache.end())
		return it->second;
	auto& notes = cache[name];
	auto path = findGeneticsFile(name);
	if (path.empty())
		return notes;
	std::ifstream in(path, std::ios::binary);
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	auto u16 = [&](size_t p) { return p + 2 <= d.size() ? (int)(d[p] | (d[p + 1] << 8)) : -1; };
	size_t p = 2; // a version number, then the count
	int count = u16(p);
	p += 2;
	for (int i = 0; i < count && p + 10 <= d.size(); i++) {
		int type = u16(p), sub = u16(p + 2);
		int which = (int)(d[p + 4] | (d[p + 5] << 8) | (d[p + 6] << 16) | ((uint32_t)d[p + 7] << 24));
		p += 8;
		int len = u16(p);
		p += 2;
		if (len < 0 || p + len > d.size())
			break;
		std::string caption(d.begin() + p, d.begin() + p + len);
		p += len;
		len = u16(p);
		p += 2;
		if (len < 0 || p + len > d.size())
			break;
		std::string comment(d.begin() + p, d.begin() + p + len);
		p += len;
		notes[{type, sub, which}] = {tidyCaption(caption), rtfToText(comment)};
		UiLanguage::keep(tidyCaption(caption));
	}
	return notes;
}

const KitGeneNote* KitNoteFor(gene* g) {
	c2Creature* c = KitCreature();
	Agent* a = KitCreatureAgent();
	if (!c || !a || !g)
		return nullptr;
	(void)a;
	int genus = c->getGenus(); // 0 norn, 1 grendel, 2 ettin
	const char* file = genus == 1 ? "gren.gno" : genus == 2 ? "ettn.gno" : "norn.gno";
	auto& notes = notesFile(file);
	// each gene's place among its kind, worked out once per genome
	static genomeFile* s_genome = nullptr;
	static std::map<gene*, NoteKey> s_keys;
	auto genome = c->getGenome();
	if (genome.get() != s_genome) {
		s_genome = genome.get();
		s_keys.clear();
		std::map<std::pair<int, int>, int> seen;
		if (genome)
			for (auto& gp : genome->genes) {
				int t = gp->geneType(), st = gp->geneSubtype();
				s_keys[gp.get()] = {t, st, ++seen[{t, st}]};
			}
	}
	auto k = s_keys.find(g);
	if (k == s_keys.end())
		return nullptr;
	// the notes are keyed by each gene's own number (the "which" byte of its
	// header), not its place among its kind: the stock genomes' organs are
	// not in number order, so by place the kits named the Regulator Lobe
	// Support organ "Liver" and the liver "Spleen" (found 2026-12-01). Its
	// place only for a gene whose number has no note.
	auto [t, st, place] = k->second;
	(void)place;
	auto n = notes.find({t, st, (int)g->note.which});
	if (n == notes.end())
		n = notes.find(k->second);
	return n == notes.end() ? nullptr : &n->second;
}

// ---- windows and chips ---------------------------------------------------------

static Texture appletIcons() {
	static Texture t;
	if (!t)
		t = GetTextureFromExeFileWithTransparentTopLeft(0xe6);
	return t;
}

static void drawAppletIcon(int icon, ImVec2 p, float size) {
	if (icon == -2) { // (the Achievements Kit's medal)
		if (Texture s = AchievementsIcon())
			ImGui::GetWindowDrawList()->AddImage(s.as<ImTextureID>(), p, p + ImVec2(size, size * 21 / 22));
		return;
	}
	if (icon == -3) { // (the Bag of Holding's sack)
		if (Texture s = BagIcon())
			ImGui::GetWindowDrawList()->AddImage(s.as<ImTextureID>(), p, p + ImVec2(size, size * 21 / 22));
		return;
	}
	if (icon < 0) { // (the Cryolab's snowflake)
		if (Texture s = CryolabIcon())
			ImGui::GetWindowDrawList()->AddImage(s.as<ImTextureID>(), p, p + ImVec2(size, size * 21 / 22));
		return;
	}
	Texture t = appletIcons();
	if (!t)
		return;
	float u0 = icon * 22.0f / t.width, u1 = (icon * 22.0f + 22) / t.width;
	ImGui::GetWindowDrawList()->AddImage(t.as<ImTextureID>(), p, p + ImVec2(size, size * 21 / 22), ImVec2(u0, 0), ImVec2(u1, 21.0f / t.height));
}

// a minimize button in the current window's title bar, left of its close
// button (drawn like ImGui's own title buttons)
static bool TitleMinimizeButton() {
	ImGuiContext& g = *GImGui;
	ImGuiWindow* w = ImGui::GetCurrentWindow();
	if (w->Flags & ImGuiWindowFlags_NoTitleBar)
		return false;
	ImRect tb = w->TitleBarRect();
	float sz = g.FontSize;
	ImVec2 pos(tb.Max.x - g.Style.FramePadding.x - sz * 2 - g.Style.ItemInnerSpacing.x, tb.Min.y + g.Style.FramePadding.y);
	ImRect bb(pos, pos + ImVec2(sz, sz));
	ImGuiID id = w->GetID("#MINIMIZE");
	ImGui::PushClipRect(tb.Min, tb.Max, false);
	ImGui::ItemAdd(bb, id);
	bool hovered, held;
	bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
	if (hovered || held)
		w->DrawList->AddRectFilled(bb.Min, bb.Max, ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered));
	float pad = std::max(2.0f, sz * 0.25f);
	w->DrawList->AddLine(ImVec2(bb.Min.x + pad, bb.Max.y - pad - 0.5f), ImVec2(bb.Max.x - pad, bb.Max.y - pad - 0.5f), ImGui::GetColorU32(ImGuiCol_Text), 2.0f);
	if (hovered)
		ImGuiUtils::SetTooltip("Minimise to the status bar");
	ImGui::PopClipRect();
	return pressed;
}

// Default names ("Norn 0005": the fifth norn this world has had). Births
// take the next number (Creature::born); the creatures a world already had
// when it was first loaded with this get theirs here, oldest first, named
// ones included (they keep their names but are counted).
static void GiveDefaultNames() {
	if (!world.history)
		return;
	if (world.history->namesgiven) {
		// after that, any creature still without a name gets the next number
		// (a hatchling from before births were recorded, or an imported one)
		static int frame = 0;
		if (++frame % 30 || ImGui::IsAnyItemActive()) // not while a name is being typed
			return;
		for (auto& a : KitLivingCreatures())
			if (monikerData* m = KitRecordsOf(a.get()); m && m->name.empty())
				m->name = world.history->nextDefaultName(m->getMonikerName());
		return;
	}
	world.history->namesgiven = true;
	std::vector<std::pair<monikerData*, std::string>> all;
	for (auto& a : KitLivingCreatures())
		if (monikerData* m = KitRecordsOf(a.get()))
			all.push_back({m, m->getName()});
	std::sort(all.begin(), all.end(), [](auto& x, auto& y) {
		return std::tie(x.first->borntick, x.second) < std::tie(y.first->borntick, y.second);
	});
	for (auto& [m, mon] : all) {
		if (m->name.empty())
			m->name = world.history->nextDefaultName(m->getMonikerName());
		else
			world.history->countDefaultName(m->genus);
	}
}

void DrawC2Kits() {
	if (engine.version != 2)
		return;
	GiveDefaultNames();
	SetUpKitSettings();
	KitAlarmsTick();
	EcologyKitTick();
	BreedPacksTick();
	// a click on the frozen cryo cabinet opens the Cryolab
	static bool s_opener = false;
	if (!s_opener) {
		s_opener = true;
		Experiments::setKitOpener([] { OpenC2Kit("cryolab"); });
		SetUpAchievements();
	}
	TickAchievementChime();
	for (auto& k : s_kits) {
		auto& st = s_state[k.id];
		// (the Cryolab closes when its creature is let out)
		if (st.open && std::strcmp(k.id, "cryolab") == 0 && !cryolabOpenable()) {
			st.open = false;
			ImGui::MarkIniSettingsDirty();
		}
		if (!st.open || st.minimized)
			continue;
		if (s_focus_next == k.id) {
			ImGui::SetNextWindowFocus();
			s_focus_next.clear();
		}
		if (s_test_kits)
			ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(8, 96), ImGuiCond_Always);
		else
			ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos() + ImVec2(120, 120), ImGuiCond_FirstUseEver);
		std::string title = fmt::format("{}###kit_{}", k.title, k.id);
		if (!k.resizable) {
			ImGuiUtils::KeepRightEdge(title.c_str());
			ImGuiUtils::KeepFirstPlaceInView(title.c_str());
		}
		if (auto mv = s_move_to.find(k.id); mv != s_move_to.end()) {
			ImGui::SetNextWindowPos(mv->second, ImGuiCond_Always);
			s_move_to.erase(mv);
		}
		bool open = true;
		if (k.resizable)
			ImGui::SetNextWindowSize(k.size, ImGuiCond_FirstUseEver);
		ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar;
		if (!k.resizable)
			flags |= ImGuiWindowFlags_AlwaysAutoResize;
		if (ImGui::Begin(title.c_str(), &open, flags)) {
			if (TitleMinimizeButton()) {
				st.minimized = true;
				ImGui::MarkIniSettingsDirty();
			}
			ImGui::PushID(k.id);
			{
				PROFILE_SCOPE(k.title); // (OPENC2E_TICKRATE: each kit's time)
				k.draw();
			}
			ImGui::PopID();
			// (developer aid: OPENC2E_PRINT_KIT_RECT prints each open kit's
			// place and size every frame, for cropping pictures of it)
			if (devenv("OPENC2E_PRINT_KIT_RECT"))
				fmt::print("* KITRECT {} {:.0f} {:.0f} {:.0f} {:.0f}\n", k.id, ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, ImGui::GetWindowSize().x, ImGui::GetWindowSize().y);
		}
		ImGui::End();
		if (!open) {
			st.open = false;
			ImGui::MarkIniSettingsDirty();
		}
	}
	// (developer aid: OPENC2E_WATCH_KIT_WINDOWS=1 prints each kit's state
	// when it changes: open, minimised, its own window or the game's, where)
	if (static const bool watch = devenv("OPENC2E_WATCH_KIT_WINDOWS") != nullptr; watch) {
		static std::map<std::string, std::string> told;
		for (auto& k : s_kits) {
			auto& st = s_state[k.id];
			std::string now = !st.open ? "closed" : st.minimized ? "minimised" : "open";
			if (ImGuiWindow* w = ImGui::FindWindowByName(fmt::format("{}###kit_{}", k.title, k.id).c_str()); w && st.open && !st.minimized)
				now += fmt::format(" at {:.0f},{:.0f} {:.0f}x{:.0f} in {}{}", w->Pos.x, w->Pos.y, w->Size.x, w->Size.y, w->Viewport == ImGui::GetMainViewport() ? "the game window" : "its own window",
					w->Viewport && w->Viewport != ImGui::GetMainViewport() ? fmt::format(" (window at {:.0f},{:.0f})", w->Viewport->Pos.x, w->Viewport->Pos.y) : std::string());
			if (told[k.id] != now) {
				if (!(told[k.id].empty() && now == "closed"))
					fmt::print("* KIT {} frame {}: {}\n", k.id, ImGui::GetFrameCount(), now);
				told[k.id] = now;
			}
		}
	}
}

bool KitTitleMinimizeButton() {
	return TitleMinimizeButton();
}

bool KitChipButton(const char* chip, int iconIndex, const char* tooltip) {
	float icon = ImGui::GetFontSize() + 2;
	std::string label = fmt::format("{}##chip", chip);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x + icon + 2, 1));
	bool pressed = ImGui::Button(label.c_str());
	ImGui::PopStyleVar();
	ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
	drawAppletIcon(iconIndex, ImVec2(mn.x + 4, mn.y + (mx.y - mn.y - icon * 21 / 22) / 2), icon);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", tooltip);
	return pressed;
}

void DrawC2KitChips() {
	if (engine.version != 2)
		return;
	DrawHatcheryChip();
	DrawAgentInjectorChip();
	for (auto& k : s_kits) {
		auto& st = s_state[k.id];
		if (!st.open || !st.minimized)
			continue;
		ImGui::PushID(k.id);
		std::string tip = fmt::format("Restore the {}", k.title);
		if (KitChipButton(k.chip, k.icon, tip.c_str())) {
			st.minimized = false;
			s_focus_next = k.id;
			ImGui::MarkIniSettingsDirty();
		}
		ImGui::PopID();
	}
}

} // namespace Openc2eImgui
