#include <cfloat>
#include "common/devenv.h"
#include "creatures/Collective.h"
#include "creatures/CoatEffects.h"
#include "creatures/Experiments.h"
#include "C2ToolBar.h"
#include "Cues.h"
#include "C1Layer.h"
#include "HandMovable.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <array>
#include <functional>
#include <mutex>
#include <span>
#include <fstream>

#include "C2KitsInternal.h"
#include "historyManager.h"
#include "HelpWindow.h"
#include "TipOfTheDay.h"
#include "Updater.h"
#include "creatures/Breeding.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/KindSounds.h"
#include "creatures/Nursing.h"
#include "creatures/Flight.h"
#include "creatures/HeadSigns.h"
#include "creatures/HandHolding.h"
#include "creatures/Dancing.h"
#include "creatures/Hopping.h"
#include "creatures/NewVerbs.h"
#include "PathResolver.h"
#include "creatures/Disease.h"
#include "creatures/Kinds.h"
#include "creatures/Lightning.h"
#include "creatures/Language.h"
#include "creatures/Thoughts.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_dialog.h>
#include "GameFolder.h"
#include "FilesPreferences.h"

#include "AgentInjector.h"
#include "BreedBuilder.h"
#include "C2Kits.h"
#include "C2EyeView.h"
#include "PixelText.h"
#include "WordEditor.h"
#include "WorldChooser.h"
#include "SkyTint.h"
#include "PictureEffects.h"
#include "ClipWindow.h"
#include "CrashReport.h"
#include "common/backend/Backend.h"
#include "WorldSave.h"
#include "Weather.h"
#include "MusicManager.h"
#include "SoundManager.h"
#include "C2StatusBar.h"
#include "C2ScrollBars.h"
#include "creatures/CreatureAgent.h"
#include "creatures/Creature.h"
#include "creatures/oldCreature.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Quirks.h"
#include "Camera.h"
#include "Engine.h"
#include "EmbeddedFiles.h"
#include "Hatchery.h"
#include "ImportCreature.h"
#include "FileDialogs.h"
#include "ImGuiUtils.h"
#include "MainMenu.h"
#include "PointerAgent.h"
#include "SpritePart.h"
#include "World.h"
#include "Openc2eImGui.h"
#include "common/UiPointer.h"
#include "Scriptorium.h"
#include "LanguageWindow.h"
#include "UiLanguage.h"
#include "caosVM.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/peFile.h"
#include "Climate.h"
#include "openc2e/creatures/Interbreeding.h"

#include <fmt/core.h>
#include <imgui.h>
#include <vector>
#include <imgui_internal.h>

using namespace ImGuiUtils;

namespace Openc2eImgui {

static int s_last_c2toolbar_height = 0;

// View > Toolbars, as in Creatures 2
static bool s_show_standard = true;
static bool s_show_pointer = true;
static bool s_show_applets = true;
static bool s_show_favorites = true;
static bool s_show_special = true; // (the Achievements Kit's medal, then the Cryolab's snowflake once unlocked)

// the toolbar's lists show five rows at most, with a scroll bar for the rest
// (owner, 2026-12-18)
static void ToolbarListRows() {
	const ImGuiStyle& st = ImGui::GetStyle();
	const float h = (ImGui::GetFontSize() + st.ItemSpacing.y) * 5 - st.ItemSpacing.y + st.WindowPadding.y * 2;
	ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, h));
}

static bool readFlag(const char* key, bool def) {
	std::string v = readPlayerSetting(key);
	return v.empty() ? def : v != "0";
}

static void writeFlag(const char* key, bool on) {
	writePlayerSetting(key, on ? "1" : "0");
}

// Preferences > Sound: the player's level for each kind of sound, 0-100
// (Bunni, playtesting, 2026-12-18; owner: in Preferences, not the Sound menu)
static int readVolume(const char* key) {
	std::string v = readPlayerSetting(key);
	return v.empty() ? 100 : std::clamp(atoi(v.c_str()), 0, 100);
}

static void applyVolumes() {
	engine.musicmanager->setPlayerVolume(readVolume("volume-music") / 100.0f);
	soundmanager.setPlayerVolumes(readVolume("volume-world") / 100.0f, readVolume("volume-bibble") / 100.0f);
}

// Camera > Smooth Scrolling
// (on unless the player turns it off: owner, 2026-12-11)
static bool s_smooth_scrolling = true;

panstyle UiPanStyle() {
	return s_smooth_scrolling ? smoothscroll : jump;
}

// View > Toolbars > Text Labels: each toolbar button's name under it
static bool s_text_labels = false;

static bool ToolButton(TextureRect icon, bool enabled, const char* label) {
	if (!s_text_labels)
		return ImageButton(icon, enabled);
	const ImGuiStyle& st = ImGui::GetStyle();
	ImFont* font = ImGui::GetFont();
	float fs = ImGui::GetFontSize(); // (the pixel font does not scale cleanly)
	ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, UiLanguage::shown(label).c_str());
	ImVec2 p = ImGui::GetCursorScreenPos();
	float bw = icon.w + st.FramePadding.x * 2, bh = icon.h + st.FramePadding.y * 2;
	float w = std::max(bw, ts.x + 6);
	ImGui::BeginGroup();
	ImGui::SetCursorScreenPos(ImVec2(p.x + (w - bw) / 2, p.y));
	bool clicked = ImageButton(icon, enabled);
	ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh));
	ImGui::Dummy(ImVec2(w, ts.y + 1));
	ImGui::EndGroup();
	ImGui::GetWindowDrawList()->AddText(font, fs, ImVec2(p.x + (w - ts.x) / 2, p.y + bh),
		ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled), label);
	return clicked;
}

// A button that shows whether what it opens or switches is on: filled with
// the blue of a pressed button while it is, as the hand's modes always were
// (owner, 2026-12-23: "when a toolkit is open, or a norn has the halo or is
// being followed, that the button on the toolbar is highlighted--as with when
// the hand type is selected"; Play and Pause too, "rather than the one that is
// unselected being grayed out")
static bool ToggleToolButton(bool on, TextureRect icon, bool enabled, const char* label) {
	if (on)
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
	bool clicked = ToolButton(icon, enabled, label);
	if (on)
		ImGui::PopStyleColor();
	return clicked;
}

// a kit's button, lit while the kit is open (minimized too)
static bool KitToolButton(const char* id, TextureRect icon, const char* label) {
	return ToggleToolButton(IsC2KitOpen(id), icon, IsC2KitAvailable(id), label);
}

// View > ToolTips for Objects: resting the hand on a creature names it, on
// an object says what kind of thing it is (the game's own word for it, as
// creatures learn it). Creatures first, even behind something; otherwise
// what the hand would click (transparent scenery passed over). Not over the
// kits or menus, and only once the hand has rested on it a moment.
static bool s_object_tips = false;
static const char* GenusName(int genus);

static void DrawObjectToolTip() {
	static Agent* s_last = nullptr;
	static double s_since = 0;
	if (!s_object_tips || !world.hand() || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive()) {
		s_last = nullptr;
		return;
	}
	int px = world.hand()->pointerX(), py = world.hand()->pointerY();
	Agent* a = world.creatureAt(px, py);
	if (!a)
		if (CompoundPart* part = world.partAt(px, py, true, false))
			a = part->getParent();
	if (a && (a == world.hand() || a->family == 1 || a->invisible()))
		a = nullptr;
	// else the topmost thing of a kind drawn under the pointer, past scenery
	// and things of no kind: fish swim behind the sea's own pictures, which
	// hid them from this (playtester, 2026-12-04: no "critter" over fish)
	if (!a || (a->category < 0 && !dynamic_cast<CreatureAgent*>(a)))
		for (CompoundPart* p : world.zorder) {
			Agent* b = p->getParent();
			if (!b || b == world.hand() || b->isDying() || b->family == 1 || b->category < 2 || b->category > 39 || b->invisible() || b->carriedby)
				continue;
			auto* sp = dynamic_cast<SpritePart*>(p);
			const int ax = px - (int)b->x - p->x, ay = py - (int)b->y - p->y;
			if (sp && ax >= 0 && ay >= 0 && ax < (int)p->getWidth() && ay < (int)p->getHeight() && !sp->transparentAt(ax, ay)) {
				a = b;
				break;
			}
		}
	if (a != s_last) {
		s_last = a;
		s_since = ImGui::GetTime();
	}
	if (!a || ImGui::GetTime() - s_since < 0.4)
		return;
	std::string text;
	if (auto* ca = dynamic_cast<CreatureAgent*>(a); ca && ca->getCreature()) {
		std::string given = KitGivenName(a);
		std::string kind = fmt::format("{} {}", ca->getCreature()->isFemale() ? "female" : "male", GenusName(a->genus));
		for (auto& ch : kind)
			ch = (char)tolower((unsigned char)ch);
		text = given.empty() ? kind : fmt::format("{} ({})", given, kind);
		if (!ca->getCreature()->isAlive())
			text += ", dead";
	} else if (a->category >= 0) {
		text = KitCategoryNoun(a->category);
		// (what the selected creature calls this very kind of thing, if it
		// has a name for it: "Fruit (Norn 0003 calls it "mushroom")";
		// Language.h, names for particular things)
		Agent* selA = world.selectedcreature.get();
		if (selA)
			if (auto* sel = dynamic_cast<CreatureAgent*>(selA))
				if (auto* oc = dynamic_cast<oldCreature*>(sel->getCreature())) {
					bool item = false;
					std::string calls = Language::callsThing(oc, a, &item);
					if (item)
						text += fmt::format(" ({} calls it \"{}\")", KitCreatureName(selA), calls);
				}
	}
	if (!text.empty())
		ImGuiUtils::SetTooltip("%s", text.c_str());
}

// The halo over the selected creature (the toolbar's Halo button, and
// Camera > Norn Indicator, C2's name for it): the game's own system macro
// (world-file script 0 1 0 0) makes or removes the halo object (2 1 3),
// whose timer script keeps it over the creature's head.
static bool HaloShown() {
	// (the one found last time, while it is there; else looked for again)
	static AgentRef last;
	if (last && !last->isDying() && last->family == 2 && last->genus == 1 && last->species == 3)
		return true;
	static unsigned int looked = 0;
	unsigned int now = engine.get_ticks_msec();
	if (now - looked < 100)
		return false;
	looked = now;
	for (auto& a : world.agents)
		if (a && a->family == 2 && a->genus == 1 && a->species == 3) {
			last = AgentRef(a);
			return true;
		}
	return false;
}

static bool CanToggleHalo() {
	return (bool)world.selectedcreature && world.scriptorium->getScript(0, 1, 0, 0) != nullptr;
}

static void ToggleHalo() {
	std::shared_ptr<script> macro = world.scriptorium->getScript(0, 1, 0, 0);
	if (!macro)
		return;
	caosVM vm(0);
	try {
		vm.runEntirely(macro);
	} catch (std::exception& e) {
		fmt::print("* Halo macro failed: {}\n", e.what());
	}
}

int GetC2ToolBarHeight() {
	return s_last_c2toolbar_height;
}


// Moves the camera to a favorite place (stops following a creature). Places
// store the camera's top-left scroll position, like the world file's own
// starting scroll position.
static void GoToFavoritePlace(int i) {
	if (i < 0 || i >= (int)world.favoriteplaces.size())
		return;
	auto& f = world.favoriteplaces[i];
	UiLanguage::keep(f.name);
	engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
	engine.camera->moveToGlobal(f.x, f.y, UiPanStyle());
}

// Selects the next living creature after the current selection, or the one
// before it, and centers the camera on it.
static void SelectNextCreature(bool back = false) {
	std::vector<std::shared_ptr<Agent>> creatures;
	for (auto& a : world.agents) {
		if (!a)
			continue;
		CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a.get());
		if (ca && ca->getCreature() && ca->getCreature()->isAlive())
			creatures.push_back(a);
	}
	if (creatures.empty())
		return;
	size_t next = back ? creatures.size() - 1 : 0;
	std::shared_ptr<Agent> current = world.selectedcreature.lock();
	for (size_t i = 0; i < creatures.size(); i++) {
		if (creatures[i] == current)
			next = (i + (back ? creatures.size() - 1 : 1)) % creatures.size();
	}
	std::shared_ptr<Agent> c = creatures[next];
	world.selectCreature(c);
	int cx = (int)(c->x + c->getWidth() / 2.0f) - (int)engine.camera->getWidth() / 2;
	int cy = (int)(c->y + c->getHeight() / 2.0f) - (int)engine.camera->getHeight() / 2;
	engine.camera->moveToGlobal(cx, cy, UiPanStyle());
}

static const char* GenusName(int genus) {
	switch (genus) {
		case 1: return "Norn";
		case 2: return "Grendel";
		case 3: return "Ettin";
		default: return "Creature";
	}
}

// This fork's version, shown in Help > About openC2e (raise it for releases).
// 0.3.0 (2026-11-12): openc2e's last release was v0.2 (June 2020), and the
// code this fork started from already ran 825 commits past it, so the fork
// numbers on from there; still 0.x, as there is more to do before a 1.0.
// 0.4.0 (2026-11-14): food that cannot be eaten no longer counts as food,
// stalled meals, starving creatures leave, lift links, floating bodies,
// the toolbar speed control, vivid babies (version log in the project's
// NOTES.md).
// 0.5.0 (2026-11-14, night): every object kept between launches (stage 3).
// 0.6.0 (2026-11-14, night): signature scents; the hand takes things from
// creatures and keeps its mode; the gene lab's east end sealed.
#define OPENC2E_FORK_VERSION "0.113.0"

const char* ZeeturesVersion() {
	return OPENC2E_FORK_VERSION;
}

// The laptop's working copy, built from every creature-mind commit (owner,
// 2026-12-11), has zeetures-build.txt beside the program; its first line
// names the commit ("working copy e4d00ea6, 11 December 2026"), and About
// shows it in place of the build date. Other copies have no such file.
static std::string BuildNote() {
	std::string line;
	if (const char* base = SDL_GetBasePath()) {
		std::ifstream f(std::string(base) + "zeetures-build.txt");
		std::getline(f, line);
		while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
	}
	return line;
}

// CITATIONS.md, as Help > About shows it: "## " headings as separators,
// "- " entries wrapped, each Markdown link [text](url) as a small button
// that opens it; italics marks dropped
static void DrawCitations() {
	static std::vector<std::string> lines = [] {
		std::vector<std::string> v;
		auto bytes = EmbeddedFile("CITATIONS.md");
		std::string text(bytes.begin(), bytes.end());
		size_t at = 0;
		while (at <= text.size()) {
			size_t nl = text.find('\n', at);
			if (nl == std::string::npos)
				nl = text.size();
			v.push_back(text.substr(at, nl - at));
			at = nl + 1;
		}
		return v;
	}();
	if (lines.empty() || (lines.size() == 1 && lines[0].empty())) {
		ImGui::TextDisabled("(the list is missing from this build)");
		return;
	}
	// (filling its window, less a row for the Close button)
	ImGui::BeginChild("citations", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders);
	int id = 0;
	for (auto& raw : lines) {
		if (raw.rfind("# ", 0) == 0 || raw.empty())
			continue;
		if (raw.rfind("## ", 0) == 0) {
			ImGui::Spacing();
			ImGui::SeparatorText(raw.substr(3).c_str());
			continue;
		}
		bool bullet = raw.rfind("- ", 0) == 0;
		// "  - ": a line under the entry above ("Since then": newer
		// research on the same idea), indented
		bool sub = raw.rfind("  - ", 0) == 0;
		std::string line = bullet ? raw.substr(2) : sub ? raw.substr(4) : raw;
		std::string shown;
		std::vector<std::pair<std::string, std::string>> links;
		for (size_t k = 0; k < line.size(); k++) {
			if (line[k] == '[') {
				size_t close = line.find("](", k);
				size_t end = close == std::string::npos ? std::string::npos : line.find(')', close + 2);
				if (end != std::string::npos) {
					links.push_back({line.substr(k + 1, close - k - 1), line.substr(close + 2, end - close - 2)});
					k = end;
					continue;
				}
			}
			if (line[k] == '*')
				continue;
			shown += line[k];
		}
		// (a link taken out leaves two spaces)
		for (size_t sp; (sp = shown.find("  ")) != std::string::npos;)
			shown.erase(sp, 1);
		while (!shown.empty() && shown.back() == ' ')
			shown.pop_back();
		if (sub)
			ImGui::Indent();
		if (bullet)
			ImGui::Bullet();
		ImGui::TextWrapped("%s", shown.c_str());
		for (size_t n = 0; n < links.size(); n++) {
			if (n == 0)
				ImGui::Indent();
			else
				ImGui::SameLine();
			std::string label = links[n].first + "##cite" + std::to_string(id++);
			if (ImGui::SmallButton(label.c_str()))
				SDL_OpenURL(links[n].second.c_str());
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("%s", links[n].second.c_str());
			if (n + 1 == links.size())
				ImGui::Unindent();
		}
		if (sub)
			ImGui::Unindent();
	}
	ImGui::EndChild();
}
// the openc2e this fork started from (an unreleased development build)
#define OPENC2E_UPSTREAM_BASE "commit dfcd46f2, 7 October 2026 (825 commits after its v0.2 release)"
#define OPENC2E_WEB "https://openc2e.github.io/"
// this fork's name and home (owner, 2026-11-15: "let's call the game Zeetures")
#define FORK_NAME "Zeetures"
#define FORK_WEB "https://github.com/DotairZee/zeetures"
static bool s_open_about = false;
static bool s_prefs_open = false;
static void DrawPreferences();
static void ShortcutsInWindows();

// Add Favourite Place (the Camera menu or the + by Places) opens the naming
// popup on the menu bar's next draw
static bool s_open_add_place = false;

// a world has six favourite place slots
static bool HasFreePlace() {
	if (world.favoriteplaces.size() < 6)
		return true;
	for (auto& f : world.favoriteplaces)
		if (f.name.empty())
			return true;
	return false;
}

// The Creatures 2 menu bar (layout read from the game's own menu resource).
// File > Save World, and Ctrl+S: save now and say how it went
static bool s_open_save_message = false;
static std::string s_save_message;

void SaveWorldNow() {
	if (engine.currentworlddir.empty())
		return;
	std::string err;
	s_save_message = WorldSave::SaveWorldState(engine.currentworlddir, err) ? "World saved." : err;
	s_open_save_message = true;
}

// File > Preferences > Save to a file / Load from a file (CreatureSpeech.h,
// savePreferencesFile): the files the dialogs chose (from their own
// threads), the one waiting to be confirmed, and how the last went
namespace {
std::mutex s_prefsFileMutex;
std::vector<std::string> s_prefsSaveTo, s_prefsLoadFrom;
std::string s_prefsLoadAsk; // a file to load, once confirmed
std::string s_prefsFileNote;

void prefsSaveChosen(void*, const char* const* files, int) {
	if (!files || !*files)
		return;
	std::lock_guard<std::mutex> lock(s_prefsFileMutex);
	s_prefsSaveTo.push_back(*files);
}

void prefsLoadChosen(void*, const char* const* files, int) {
	if (!files || !*files)
		return;
	std::lock_guard<std::mutex> lock(s_prefsFileMutex);
	s_prefsLoadFrom.push_back(*files);
}

const SDL_DialogFileFilter kPrefsFilters[] = {{"Zeetures preferences (txt)", "txt"}, {"All files", "*"}};

void AskSavePreferencesFile() {
	std::error_code ec;
	std::filesystem::path dir = getUserDataDir() / "Preferences";
	std::filesystem::create_directories(dir, ec);
	FileDialogs::save("preferences", prefsSaveChosen, nullptr, kPrefsFilters, 2, engine.currentworld + " preferences.txt", dir);
}

void AskLoadPreferencesFile() {
	FileDialogs::open("preferences", prefsLoadChosen, nullptr, kPrefsFilters, 2, false, getUserDataDir() / "Preferences");
}

// every frame: a file chosen is saved, or asked about before it is loaded
void PreferenceFilesTick() {
	{
		std::lock_guard<std::mutex> lock(s_prefsFileMutex);
		for (std::string f : s_prefsSaveTo) {
			if (std::filesystem::path(f).extension().empty())
				f += ".txt";
			std::string err;
			s_prefsFileNote = savePreferencesFile(f, err) ? fmt::format("Saved to {}.", std::filesystem::path(f).filename().string()) : err;
		}
		s_prefsSaveTo.clear();
		for (auto& f : s_prefsLoadFrom) {
			if (isPreferencesFile(f)) {
				s_prefsLoadAsk = f;
				s_prefsFileNote.clear();
			} else
				s_prefsFileNote = fmt::format("{} isn't a Zeetures preferences file.", std::filesystem::path(f).filename().string());
		}
		s_prefsLoadFrom.clear();
	}
	if (!s_prefsLoadAsk.empty() && !ImGui::IsPopupOpen("Load preferences?"))
		ImGui::OpenPopup("Load preferences?");
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal("Load preferences?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextUnformatted(fmt::format("Give {} the preferences in \"{}\"?", engine.currentworld, std::filesystem::path(s_prefsLoadAsk).stem().string()).c_str());
		ImGui::TextDisabled("They replace this world's, keys included. The world is saved and opens again with them.");
		if (ImGui::Button("Load")) {
			std::string err;
			std::string file = s_prefsLoadAsk;
			s_prefsLoadAsk.clear();
			ImGui::CloseCurrentPopup();
			if (loadPreferencesFileAtNextOpen(file, err))
				RelaunchIntoWorld(engine.currentworld);
			else
				s_prefsFileNote = err;
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			s_prefsLoadAsk.clear();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}
} // namespace

// Items that openc2e can't do yet are shown grayed out, as C2 itself does.
static void DrawC2MenuBar() {
	ShortcutsInWindows();
	PreferenceFilesTick();
	static bool s_open_new_world = false;
	static bool s_open_save_as = false;
	static bool s_open_save_base = false;
	// (developer aids: OPENC2E_OPEN_KITS="newworld" or "savebase" opens that
	// window once the world is up; "savebase-replace" presses its Save too)
	if (static int frames = 0; devenv("OPENC2E_OPEN_KITS") && ++frames == 60) {
		std::string k = devenv("OPENC2E_OPEN_KITS");
		s_open_new_world |= k.find("newworld") != std::string::npos;
		s_open_save_base |= k.find("savebase") != std::string::npos;
	}
static std::string s_set_aside_error;
static bool s_set_aside_was_paused = false;

	if (ImGui::BeginMenu("File")) {
		// (developer aid: OPENC2E_WATCH_MENU says, once, whether the open
		// menu is drawn in the game window or in an OS window of its own)
		// (on its fifth frame open: its size is known from the first)
		if (static int frames = 0; devenv("OPENC2E_WATCH_MENU") && ++frames == 5) {
			int own = 0;
			for (ImGuiViewport* v : ImGui::GetPlatformIO().Viewports)
				own += v != ImGui::GetMainViewport();
			fmt::print("* MENU File open: {} ({} other OS windows)\n", ImGui::GetWindowViewport() == ImGui::GetMainViewport() ? "in the game window" : "in a window of its own", own);
		}
		// worlds (C2 used a separate World Switcher; openc2e restarts into the chosen world)
		if (ImGui::MenuItem("New World..."))
			s_open_new_world = true;
		auto worlds = ListWorlds();
		if (ImGui::BeginMenu("Open World", worlds.size() > 1 || (worlds.size() == 1 && worlds[0].name != engine.currentworld))) {
			for (auto& w : worlds) {
				bool current = w.name == engine.currentworld;
				if (const ImGui::TextAsIs asIs; ImGui::MenuItem(w.name.c_str(), nullptr, current, !current)) {
					if (WorldProtected(w.dir))
						OpenWorldPicker(w.name); // (its password first)
					else
						RelaunchIntoWorld(w.name);
				}
			}
			ImGui::EndMenu();
		}
		if (ImGui::MenuItem("Save World", ShortcutText("save").c_str(), false, !engine.currentworlddir.empty()))
			SaveWorldNow();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Saves the whole world now: creatures (bodies and minds), eggs, and objects. It also saves itself (Autosave, and when you quit).");
		if (ImGui::MenuItem("Save World As...", nullptr, false, !engine.currentworlddir.empty()))
			s_open_save_as = true;
		if (ImGui::MenuItem("Save as Base World...", nullptr, false, !engine.currentworlddir.empty()))
			s_open_save_base = true;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Keeps this world as it is now as a starting point:\nNew World offers it under \"Start from\".");
		if (ImGui::MenuItem("World Picker..."))
			OpenWorldPicker();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Every world: open one, protect it with a password or take it off, or delete it");
		ImGui::Separator();
		ExportCreatureMenuItem();
		ImportCreatureMenuItem();
		ImGui::Separator();
		if (ImGui::BeginMenu("Sound")) {
			bool music = !engine.musicmanager->isMuted();
			if (ImGui::MenuItem("Ambient Music", nullptr, music)) {
				engine.musicmanager->setMuted(music);
				engine.musicmanager->setMIDIMuted(music);
				writeFlag("ambient-music", !music);
			}
			bool world_sounds = !soundmanager.isMuted();
			if (ImGui::MenuItem("World Sounds", nullptr, world_sounds)) {
				soundmanager.setMuted(world_sounds);
				writeFlag("world-sounds", !world_sounds);
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Machines, objects, creatures' noises: every sound but music and speech");
			bool bibble = !soundmanager.areVoicesMutedByPlayer();
			if (ImGui::MenuItem("Bibble", nullptr, bibble)) {
				soundmanager.setVoicesMutedByPlayer(bibble);
				writeFlag("bibble", !bibble);
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Creatures' speech");
			ImGui::EndMenu();
		}
		ImGui::Separator();
		// the settings that were in the menus and kits, in one window (owner,
		// 2026-11-23)
		if (ImGui::MenuItem("Preferences..."))
			s_prefs_open = true;
		ImGui::Separator();
		if (ImGui::MenuItem("Exit"))
			engine.done = true; // (as the window's close button: paused too)
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("View")) {
		if (ImGui::MenuItem("Creature's View", nullptr, IsEyeViewOpen(), (bool)world.selectedcreature))
			SetEyeViewOpen(!IsEyeViewOpen());
		ImGui::Separator();
		// not in C2's menu; openc2e addition (owner, 2026-11-09)
		if (ImGui::MenuItem("Zoom In", "Ctrl+Wheel", false, engine.zoom < 3.0f))
			engine.zoomStep(1);
		if (ImGui::MenuItem("Zoom Out", "Ctrl+Wheel", false, engine.zoom > 0.25f))
			engine.zoomStep(-1);
		if (ImGui::MenuItem(fmt::format("Actual Size ({:.0f}%)###actualsize", engine.zoom * 100).c_str(), ShortcutText("actualsize").c_str(), false, engine.zoom != 1.0f))
			engine.setZoom(1.0f);
		ImGui::Separator();
		if (ImGui::BeginMenu("Toolbars")) {
			if (ImGui::MenuItem("Standard", nullptr, &s_show_standard))
				writeFlag("toolbar-standard", s_show_standard);
			if (ImGui::MenuItem("Pointer", nullptr, &s_show_pointer))
				writeFlag("toolbar-pointer", s_show_pointer);
			if (ImGui::MenuItem("Applets", nullptr, &s_show_applets))
				writeFlag("toolbar-applets", s_show_applets);
			if (ImGui::MenuItem("Favourites", nullptr, &s_show_favorites))
				writeFlag("toolbar-favourites", s_show_favorites);
			if (ImGui::MenuItem("Special", nullptr, &s_show_special))
				writeFlag("toolbar-special", s_show_special);
			ImGui::EndMenu();
		}
		// not in C2's menu; openc2e addition (owner, 2026-11-11)
		bool bubbles = speechBubblesShown();
		if (ImGui::MenuItem("Speech Bubbles", nullptr, &bubbles))
			setSpeechBubblesShown(bubbles);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Creatures' words in bubbles (their voices go on; Bibble under File > Sound)");
		// openc2e addition (owner, 2026-11-13): what creatures are thinking,
		// as pictures in thought bubbles
		if (ImGui::BeginMenu("Thought Bubbles")) {
			Thoughts::Mode tm = Thoughts::mode();
			if (ImGui::MenuItem("Every Creature", nullptr, tm == Thoughts::EVERY))
				Thoughts::setMode(Thoughts::EVERY);
			if (ImGui::MenuItem("Selected Creature Only", nullptr, tm == Thoughts::SELECTED))
				Thoughts::setMode(Thoughts::SELECTED);
			if (ImGui::MenuItem("Off", nullptr, tm == Thoughts::OFF))
				Thoughts::setMode(Thoughts::OFF);
			ImGui::EndMenu();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("What creatures are thinking, in pictures, when they set about something new");
		ImGui::Separator();
		if (ImGui::MenuItem("Full Screen", ShortcutText("fullscreen").c_str(), get_backend()->isFullscreen()))
			get_backend()->setFullscreen(!get_backend()->isFullscreen());
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Camera")) {
		bool tracking = world.selectedcreature && engine.camera->trackedAgent() == world.selectedcreature;
		if (ImGui::MenuItem("Track Norn", nullptr, tracking, (bool)world.selectedcreature)) {
			if (tracking)
				engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			else
				engine.camera->trackAgent(world.selectedcreature, 0, 0, flexible, none);
		}
		if (ImGui::MenuItem("Norn Indicator", nullptr, HaloShown(), CanToggleHalo()))
			ToggleHalo();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("A halo over the selected creature (the toolbar's Halo button)");
		ImGui::Separator();
		bool hasfree = false, hasnamed = false;
		for (auto& f : world.favoriteplaces) {
			if (f.name.empty())
				hasfree = true;
			else
				hasnamed = true;
		}
		if (world.favoriteplaces.size() < 6)
			hasfree = true;
		// (with all six named, still: a place's name moves that place)
		if (ImGui::MenuItem("Add Favourite Place...", nullptr, false, hasfree || hasnamed))
			s_open_add_place = true;
		if (ImGui::BeginMenu("Remove Favourite Place...", hasnamed)) {
			// (by slot: two places may share a name, and Dear ImGui stops
			// with an error on equal labels; a player's world had two
			// "Quarantine"s, 2026-12-02)
			for (size_t i = 0; i < world.favoriteplaces.size(); i++) {
				auto& f = world.favoriteplaces[i];
				ImGui::PushID((int)i);
				if (const ImGui::TextAsIs asIs; !f.name.empty() && ImGui::MenuItem(f.name.c_str())) {
					f.name.clear();
					f.x = f.y = 0;
				}
				ImGui::PopID();
			}
			ImGui::EndMenu();
		}
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Tools")) {
		// in the toolbar's order, with its groups (owner, 2026-11-12)
		if (ImGui::MenuItem("Hatchery", nullptr, false, IsHatcheryEnabled()))
			SetHatcheryOpen(true);
		if (ImGui::MenuItem("Owner's Kit", nullptr, false, IsC2KitAvailable("owners")))
			OpenC2Kit("owners");
		if (ImGui::MenuItem("Health Kit", nullptr, false, IsC2KitAvailable("health")))
			OpenC2Kit("health");
		if (ImGui::MenuItem("Graveyard Kit", nullptr, false, IsC2KitAvailable("graveyard")))
			OpenC2Kit("graveyard");
		ImGui::Separator();
		if (ImGui::MenuItem("Breeder's Kit", nullptr, false, IsC2KitAvailable("breeders")))
			OpenC2Kit("breeders");
		if (ImGui::MenuItem("Science Kit", nullptr, false, IsC2KitAvailable("science")))
			OpenC2Kit("science");
		if (ImGui::MenuItem("Mind Kit", nullptr, false, IsC2KitAvailable("mind")))
			OpenC2Kit("mind");
		if (ImGui::MenuItem("Observation Kit", nullptr, false, IsC2KitAvailable("observation")))
			OpenC2Kit("observation");
		ImGui::Separator();
		if (ImGui::MenuItem("Agent Injector", nullptr, false, IsAgentInjectorEnabled())) // openc2e's
			SetAgentInjectorOpen(true);
		if (ImGui::MenuItem("Chronicles Kit", nullptr, false, IsC2KitAvailable("chronicles")))
			OpenC2Kit("chronicles");
		if (ImGui::MenuItem("Ecology Kit", nullptr, false, IsC2KitAvailable("ecology")))
			OpenC2Kit("ecology");
		ImGui::Separator();
		if (ImGui::MenuItem("Bag of Holding", nullptr, false, IsC2KitAvailable("bag")))
			OpenC2Kit("bag");
		if (ImGui::MenuItem("Achievements Kit", nullptr, false, IsC2KitAvailable("achievements")))
			OpenC2Kit("achievements");
		if (IsCryolabUnlocked()) {
			if (ImGui::MenuItem("Cryolab", nullptr, false, IsC2KitAvailable("cryolab")))
				OpenC2Kit("cryolab");
		}
		ImGui::EndMenu();
	}
	// the Creatures menu stops short of the screen's foot and scrolls
	// (owner, 2026-11-13): at most 20 rows, or 60% of the window if less
	{
		float row = ImGui::GetTextLineHeightWithSpacing();
		float maxh = std::min(20 * row, ImGui::GetIO().DisplaySize.y * 0.6f) + ImGui::GetStyle().WindowPadding.y * 2;
		ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, maxh));
	}
	// developer aid: OPENC2E_TEST_MENU="Creatures" opens that menu once, for
	// a snapshot of it
	if (static const char* tm = devenv("OPENC2E_TEST_MENU"); tm && std::string(tm) == "Creatures" && world.tickcount > 0) {
		static int frames = 0;
		if (++frames == 30)
			ImGui::OpenPopup("Creatures");
		// (the world does not tick while a menu is open, so the picture is
		// taken from here: OPENC2E_TEST_MENU_SHOT=file.bmp)
		if (frames == 60)
			if (const char* shot = devenv("OPENC2E_TEST_MENU_SHOT"))
				get_backend()->requestScreenshot(shot);
	}
	if (ImGui::BeginMenu("Creatures")) {
		int n = 0;
		std::shared_ptr<Agent> current = world.selectedcreature.lock();
		for (auto& a : world.agents) {
			if (!a)
				continue;
			CreatureAgent* ca = dynamic_cast<CreatureAgent*>(a.get());
			if (!ca || !ca->getCreature() || !ca->getCreature()->isAlive())
				continue;
			n++;
			std::string given = KitGivenName(a.get());
			// the kind in the description in lower case: "(female norn)",
			// "(male grendel)" (owner, 2026-11-27); names are left as they are
			std::string kind = GenusName(a->genus);
			for (auto& ch : kind)
				ch = (char)std::tolower((unsigned char)ch);
			std::string label = given.empty() ? fmt::format("{} {} ({})", GenusName(a->genus), n, ca->getCreature()->isFemale() ? "female" : "male")
											   : fmt::format("{} ({} {})##{}", given, ca->getCreature()->isFemale() ? "female" : "male", kind, n);
			if (ImGui::MenuItem(label.c_str(), nullptr, a == current)) {
				world.selectCreature(a);
				int cx = (int)(a->x + a->getWidth() / 2.0f) - (int)engine.camera->getWidth() / 2;
				int cy = (int)(a->y + a->getHeight() / 2.0f) - (int)engine.camera->getHeight() / 2;
				engine.camera->moveToGlobal(cx, cy, UiPanStyle());
			}
		}
		if (n == 0)
			ImGui::MenuItem("None Available", nullptr, false, false);
		// (the life stage chooser is in the Owner's Kit, Registration;
		// owner, 2026-11-12)
		ImGui::EndMenu();
	}
	// Help: what the toolbar's Help and Web buttons do, in words, and About
	// (C2's items we cannot offer are left out; owner, 2026-11-12)
	if (ImGui::BeginMenu("Help")) {
		if (ImGui::MenuItem("Help Topics", "F1"))
			SetHelpOpen(true);
		if (ImGui::MenuItem("Tip of the Day"))
			OpenTipOfTheDay();
		if (ImGui::MenuItem("Report a Crash..."))
			OpenCrashReport();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Zips the crash file and logs onto your Desktop\nfor you to send on the report page.");
		if (ImGui::MenuItem("Record a Clip...", ShortcutText("clip").c_str()))
			OpenClipWindow();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Films a few seconds of play, to show the people who\nmake Zeetures what went wrong.");
		if (ImGui::MenuItem("Sound Report..."))
			OpenSoundReport();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Missing sounds? Writes what the world asked to play,\nand your sound device, to a file on your Desktop\nfor you to send on the report page.");
		if (ImGui::MenuItem(FORK_NAME " on GitHub"))
			SDL_OpenURL(FORK_WEB);
		if (ImGui::MenuItem("openC2e on the Web"))
			SDL_OpenURL(OPENC2E_WEB);
		ImGui::Separator();
		UpdaterMenuItems();
		ImGui::Separator();
		if (ImGui::MenuItem("About " FORK_NAME "..."))
			s_open_about = true;
		ImGui::EndMenu();
	}
	DrawClipDot(); // (at the bar's right end, while a clip is recorded)

	// About Zeetures (developer aid: OPENC2E_OPEN_KITS="about" opens it)
	static bool s_test_about = devenv("OPENC2E_OPEN_KITS") && strstr(devenv("OPENC2E_OPEN_KITS"), "about");
	if (s_test_about && world.worldtickcount > 5) {
		s_test_about = false;
		s_open_about = true;
	}
	if (s_open_about) {
		ImGui::OpenPopup("About " FORK_NAME);
		s_open_about = false;
	}
	// (never taller than the window: it scrolls instead)
	ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, ImGui::GetMainViewport()->WorkSize.y * 0.95f));
	if (ImGui::BeginPopupModal("About " FORK_NAME, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::SetWindowFontScale(1.6f);
		ImGui::TextUnformatted(FORK_NAME);
		ImGui::SetWindowFontScale(1.0f);
		// (said plainly under the name, with what it forks from: owner, 2026-11-15)
		ImGui::TextUnformatted("A fork of openC2e (from its commit dfcd46f2, 7 October 2026)");
		static const std::string build_note = BuildNote();
		if (build_note.empty())
			ImGui::Text("Version %s (built %s)", OPENC2E_FORK_VERSION, __DATE__);
		else
			ImGui::Text("Version %s (%s)", OPENC2E_FORK_VERSION, build_note.c_str());
		ImGui::TextUnformatted("by DotairZee, developed alongside Claude (Anthropic's AI)");
		// (owner, 2026-12-03)
		ImGui::TextUnformatted("Lead playtester: Caitlin Koi");
		// (owner, 2026-12-17 and 2026-12-31; "late" is lower-case)
		ImGui::TextUnformatted("Playtesters: Plague Bunni, late");
		// (owner, 2026-11-15: "this build is a labor of love by an old fan";
		// British spelling, as all the game's own text)
		ImGui::TextUnformatted("A labour of love by an old fan.");
		ImGui::Spacing();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420);
		ImGui::TextUnformatted("Creatures 2 with creatures that think for themselves: a mind of their own, words, temperament and "
							   "relationships, breeding, and a full set of kits.");
		ImGui::Spacing();
		ImGui::TextDisabled(FORK_NAME " is a fork of openC2e, the open-source Creatures engine, by the developers below. openC2e "
							"is free software under the GNU Lesser General Public License 2.1, and so are " FORK_NAME "'s changes to it.");
		ImGui::TextDisabled("Based on openC2e " OPENC2E_UPSTREAM_BASE ".");
		ImGui::TextDisabled("The game's art, sounds, and worlds come from your own copy of Creatures 2.");
		// (the fonts' licences, OFL 1.1, ship beside the program: font-licenses)
		ImGui::TextDisabled("The world's letters: Fusion Pixel Font by TakWolf (with Ark Pixel, Galmuri by Lee Minseo, and Cubic 11) and "
							"GNU Unifont by Roman Czyborra, Paul Hardy, and contributors, under the SIL Open Font License 1.1, and "
							"Markus Kuhn's public-domain misc-fixed fonts.");
		ImGui::Spacing();
		// openc2e's developers, from its AUTHORS file and its history up to
		// the commit this fork started from (most commits first)
		KitFoldNext("about/openc2e", false);
		if (KitFoldKeep("about/openc2e", false, ImGui::CollapsingHeader("openC2e was written by"))) {
			static const char* const devs[][2] = {
				{"Alyssa Milburn (fuzzie)", "lead developer"},
				{"Michael Maltese (ligfx)", "developer and maintainer since 2019"},
				{"Bryan Donlan (bdonlan)", "virtual machine and core developer"},
				{"Jeremy Apthorp (nornagon)", "core developer"},
				{"Eric Goodwin (muffin)", "Windows builds, documentation, and bug fixes"},
				{"Dylan William Hardison (dylan)", ""},
				{"Sven Eckelmann", ""},
				{"Bertram Bourdrez (bbz)", ""},
			};
			for (auto& d : devs) {
				ImGui::BulletText("%s", d[0]);
				if (d[1][0]) {
					ImGui::SameLine();
					ImGui::TextDisabled("%s", d[1]);
				}
			}
			ImGui::TextWrapped("with contributions from expwnent, Michael Lynch, Shreddan, pushfoo, Jelle De Loecker, and callym.");
		}
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		// the research behind Zeetures (owner, 2026-11-16: "a citations
		// list ... in the About section"): CITATIONS.md, built into the
		// program, the same file as on GitHub, in a window of its own
		// sized to the screen (inside About it made About taller than the
		// game's window; owner's screenshot)
		// (developer aid: OPENC2E_OPEN_KITS="about,citations" opens it)
		static bool s_open_citations = devenv("OPENC2E_OPEN_KITS") && strstr(devenv("OPENC2E_OPEN_KITS"), "citations");
		if (ImGui::Button("Research behind " FORK_NAME) || s_open_citations) {
			ImGui::OpenPopup("Research behind " FORK_NAME);
			s_open_citations = false;
		}
		ImGui::SameLine();
		if (ImGui::Button("openC2e on the Web"))
			SDL_OpenURL(OPENC2E_WEB);
		ImGui::SameLine();
		if (ImGui::Button("Check for Updates")) {
			CheckForUpdatesNow();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		bool researchOpen = ImGui::IsPopupOpen("Research behind " FORK_NAME);
		if (ImGui::Button("OK") || (!researchOpen && ImGui::IsKeyPressed(ImGuiKey_Escape)))
			ImGui::CloseCurrentPopup();
		{
			const ImGuiViewport* vp = ImGui::GetMainViewport();
			ImGui::SetNextWindowSize(ImVec2(std::min(560.0f, vp->WorkSize.x * 0.9f), vp->WorkSize.y * 0.8f), ImGuiCond_Appearing);
			ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			if (ImGui::BeginPopupModal("Research behind " FORK_NAME, nullptr)) {
				DrawCitations();
				if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
					ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
		ImGui::EndPopup();
	}

	DrawPreferences();
	DrawCrashReport();
	DrawSoundReport();

	// Save World As: a new world folder from the same starting world file,
	// with the current state saved into it; the session continues there
	ImportCreatureTick();
	Openc2eImgui::TakeRequestedPhotos();
	if (s_open_save_as) {
		ImGui::OpenPopup("Save World As");
		s_open_save_as = false;
	}
	if (ImGui::BeginPopupModal("Save World As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		static char s_name[64] = "";
		static std::string s_error;
		ImGui::Text("Name for the new world:");
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
			s_error.clear();
		}
		bool enter = ImGui::InputText("##saveasname", s_name, sizeof(s_name), ImGuiInputTextFlags_EnterReturnsTrue);
		if (!s_error.empty())
			ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_error.c_str());
		if (ImGui::Button("Save") || enter) {
			if (CreateWorld(s_name, WorldFile(engine.currentworlddir), s_error)) {
				auto w = FindWorld(s_name);
				if (w && CopyWorldExtras(engine.currentworlddir, w->dir, s_error) && WorldSave::SaveWorldState(w->dir, s_error)) {
					engine.currentworld = w->name;
					engine.currentworlddir = w->dir;
					KitLayoutFollowsWorld(); // (its preferences follow by themselves)
					get_backend()->setWindowTitle(w->name + " - " FORK_NAME);
					s_name[0] = 0;
					ImGui::CloseCurrentPopup();
				}
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			s_name[0] = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	// Save as Base World: the open world, as it is now, kept as a starting
	// point for new worlds (WorldChooser.h)
	if (s_open_save_base) {
		ImGui::OpenPopup("Save as Base World");
		s_open_save_base = false;
	}
	if (ImGui::BeginPopupModal("Save as Base World", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		static char s_name[64] = "";
		static std::string s_error, s_done;
		static std::string s_replacing; // a base world of the name given, asked about
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
			s_error.clear();
			s_done.clear();
			s_replacing.clear();
			// the base world this one came from, or was last saved as, offered
			// (to replace it: Caitlin, 2026-12-13; owner: "with the name
			// filled in")
			std::string base = BaseWorldOf(engine.currentworlddir);
			if (!base.empty())
				snprintf(s_name, sizeof(s_name), "%s", base.c_str());
			if (const char* k = devenv("OPENC2E_OPEN_KITS"); k && strstr(k, "savebase-replace") && !base.empty())
				s_replacing = base;
		}
		if (!s_done.empty()) {
			ImGui::TextUnformatted(s_done.c_str());
			if (ImGui::Button("OK")) {
				s_done.clear();
				ImGui::CloseCurrentPopup();
			}
		} else {
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
			ImGui::TextUnformatted("A base world is a starting point for new worlds. It keeps this world as it is now: its creatures, eggs, and objects, its preferences, and its kit layout.");
			ImGui::PopTextWrapPos();
			ImGui::Text("Name for the base world:");
			bool enter = ImGui::InputText("##basename", s_name, sizeof(s_name), ImGuiInputTextFlags_EnterReturnsTrue);
			if (ImGui::IsItemEdited())
				s_replacing.clear();
			if (!s_error.empty())
				ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_error.c_str());
			bool save = false, replace = false;
			if (s_replacing.empty()) {
				save = ImGui::Button("Save") || enter;
				// a base world of that name already: asked before it is replaced
				std::error_code ec;
				if (save && s_name[0] && std::filesystem::is_directory(BaseWorldsDirectory() / s_name, ec)) {
					s_replacing = s_name;
					s_error.clear();
					save = false;
				}
			} else {
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
				ImGui::TextUnformatted(fmt::format("There is already a base world called \"{}\". Replace it with this world as it is now? Worlds made from it are not changed.", s_replacing).c_str());
				ImGui::PopTextWrapPos();
				replace = ImGui::Button("Replace") || enter;
			}
			if (save || replace) {
				bool replaced = replace;
				if (SaveBaseWorld(s_name, s_error, replace)) {
					s_done = replaced ? fmt::format("Replaced. New World now starts \"{}\" from this world as it is now.", s_name) : fmt::format("Saved. New World now offers \"{}\" to start from.", s_name);
					s_name[0] = 0;
				}
				s_replacing.clear();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				s_name[0] = 0;
				s_replacing.clear();
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::EndPopup();
	}
	if (s_open_save_message) {
		ImGui::OpenPopup("Save World##message");
		s_open_save_message = false;
	}
	if (ImGui::BeginPopupModal("Save World##message", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextUnformatted(s_save_message.c_str());
		if (ImGui::Button("OK"))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}

	// a save this version could not read was moved aside at the load: say so
	// before anything else (owner, 2026-11-21), the world held still meanwhile
	static bool s_set_aside_told = false;
	if (WorldSave::LastSetAside().happened && !s_set_aside_told && engine.worldready) {
		s_set_aside_told = true;
		s_set_aside_error.clear();
		s_set_aside_was_paused = world.paused;
		world.paused = true;
		ImGui::OpenPopup("Saved Game Kept Safe");
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal("Saved Game Kept Safe", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		auto& aside = WorldSave::LastSetAside();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
		if (aside.missing > 0) {
			ImGui::TextWrapped("%d %s of \"%s\" could not be loaded.", aside.missing, aside.missing == 1 ? "creature" : "creatures", engine.currentworld.c_str());
			ImGui::Spacing();
			ImGui::TextWrapped("Their breed's files may be missing or damaged: a breed pack removed, perhaps. The rest of the world is here.");
		} else {
			ImGui::TextWrapped("Zeetures could not read the saved game of \"%s.\"", engine.currentworld.c_str());
			ImGui::Spacing();
			ImGui::TextWrapped("It may be damaged, or have been saved by a newer version of Zeetures. The world has started again from its original map.");
		}
		ImGui::Spacing();
		if (!aside.kept.empty()) {
			ImGui::TextWrapped("Your saved game has not been lost. It is kept in the world's folder as:");
			ImGui::TextColored(ImVec4(1, 0.85f, 0.45f, 1), "%s", aside.kept.filename().string().c_str());
		} else
			ImGui::TextWrapped("Your saved game has not been lost: it is still in place, and saving is switched off so that nothing can overwrite it.");
		if (!s_set_aside_error.empty())
			ImGui::TextColored(ImVec4(1, 0.5f, 0.45f, 1), "%s", s_set_aside_error.c_str());
		ImGui::PopTextWrapPos();
		ImGui::Separator();
		if (ImGui::Button(aside.missing > 0 ? "Quit Without Saving" : "Quit and Put It Back")) {
			if (WorldSave::PutBackSetAsideSave(s_set_aside_error)) {
				engine.autosave = false; // (nothing is written over it)
				engine.done = true;
			}
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip(aside.missing > 0 ? "Closes Zeetures without saving, so that you can\nput the breed's files back and try again." : "Closes Zeetures without saving and puts the saved game back,\nso that another version can open it.");
		ImGui::SameLine();
		if (ImGui::Button("Open World Folder"))
		{
			std::string url;
			for (char ch : aside.worlddir.generic_string())
				url += ch == ' ' ? std::string("%20") : std::string(1, ch);
			// (a Windows path starts with its drive: file:///C:/...)
			SDL_OpenURL(((url.empty() || url[0] != '/' ? "file:///" : "file://") + url).c_str());
		}
		ImGui::SameLine();
		if (ImGui::Button("Carry On")) {
			world.paused = s_set_aside_was_paused;
			ImGui::CloseCurrentPopup();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip(aside.missing > 0 ? "Plays on without them.\nThe saved game with them in it stays in the folder." : "Plays the world from its original map.\nThe old saved game stays in the folder.");
		ImGui::EndPopup();
	}

	// New World: create one, then restart into it
	DrawWorldPicker();
	if (s_open_new_world) {
		ImGui::OpenPopup("New World");
		DrawNewWorldForm(true);
		s_open_new_world = false;
	}
	if (ImGui::BeginPopupModal("New World", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		std::string created = DrawNewWorldForm(false);
		ImGui::SameLine();
		bool cancel = ImGui::Button("Cancel");
		if (!created.empty()) {
			ImGui::CloseCurrentPopup();
			RelaunchIntoWorld(created);
		} else if (cancel) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	// Add Favorite Place: name the current camera position. A name that is
	// already a place's moves that place here (a player saved a place again
	// under its name to move it, and got two, 2026-12-02); the popup says so
	// as the name is typed, and says where places are removed.
	if (s_open_add_place) {
		ImGui::OpenPopup("Add Favourite Place");
		s_open_add_place = false;
	}
	if (ImGui::BeginPopupModal("Add Favourite Place", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		static char s_name[64] = "";
		ImGui::Text("Name for this place:");
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		bool enter = ImGui::InputText("##placename", s_name, sizeof(s_name), ImGuiInputTextFlags_EnterReturnsTrue);
		// the place of that name, if any (case aside, spaces at the ends aside)
		auto trimmed = [](std::string t) {
			while (!t.empty() && t.back() == ' ')
				t.pop_back();
			while (!t.empty() && t.front() == ' ')
				t.erase(t.begin());
			return t;
		};
		auto lowered = [](std::string t) {
			for (auto& c : t)
				c = (char)std::tolower((unsigned char)c);
			return t;
		};
		const std::string name = trimmed(s_name);
		World::FavoritePlace* same = nullptr;
		for (auto& f : world.favoriteplaces)
			if (!f.name.empty() && !name.empty() && lowered(f.name) == lowered(name)) {
				same = &f;
				break;
			}
		const bool full = !same && !HasFreePlace();
		if (same)
			ImGui::TextWrapped("There is already a place called \"%s\": OK moves it here.", same->name.c_str());
		else if (full)
			ImGui::TextWrapped("All six places are named: type one's name to move it here, or remove one first.");
		ImGui::TextDisabled("To remove a place: Camera > Remove Favourite Place.");
		ImGui::BeginDisabled(full);
		bool ok = ImGui::Button("OK");
		ImGui::EndDisabled();
		if ((ok || enter) && !name.empty() && !full) {
			if (same) {
				same->x = (int)engine.camera->getX();
				same->y = (int)engine.camera->getY();
			} else {
				while (world.favoriteplaces.size() < 6)
					world.favoriteplaces.push_back({"", 0, 0});
				for (auto& f : world.favoriteplaces) {
					if (f.name.empty()) {
						f.name = name;
						f.x = (int)engine.camera->getX();
						f.y = (int)engine.camera->getY();
						break;
					}
				}
			}
			s_name[0] = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			s_name[0] = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

// The View, Camera and Sound menus' switches are kept between runs in the
// player's settings file (settings.txt in the user data folder, with Speech
// Bubbles and Autosave): read once at the first frame, written when the
// player changes one. Not read for headless tests that set their own view
// (OPENC2E_VIEW, OPENC2E_OPEN_KITS), so their pictures don't depend on it.
// ---- movable toolbars ------------------------------------------------------
// As in C2 (a Windows rebar): each toolbar is a band with a grip at its
// left; drag the grip to move the band along its row, onto another row, or
// above or below the others onto a row of its own (owner, 2026-11-12). A
// band that doesn't fit in the window wraps onto the next line. The layout
// is kept in settings.txt ("toolbar-layout", rows split by ';', bands by
// ','). Bands hidden under View > Toolbars keep their places. The Cryolab's
// snowflake is a band of its own, Special, after the Applets (owner, 2026-12-12: "part
// of its own set that is movable independent of other toolkits"; the band
// named "Special"). Since 2026-12-14 the band is always there, led by the
// Achievements Kit's medal; the snowflake joins it once the Cryolab is
// unlocked in the world.
enum { BAND_STANDARD, BAND_POINTER, BAND_APPLETS, BAND_FAVOURITES, BAND_SPECIAL, BAND_COUNT };
static const char* const BAND_KEYS[BAND_COUNT] = {"standard", "pointer", "applets", "favourites", "special"};
static const char* const BAND_NAMES[BAND_COUNT] = {"Standard", "Pointer", "Applets", "Favourites", "Special"};
static std::vector<std::vector<int>> s_band_rows = {{BAND_STANDARD, BAND_POINTER, BAND_APPLETS, BAND_SPECIAL}, {BAND_FAVOURITES}};
static ImVec2 s_band_min[BAND_COUNT], s_band_max[BAND_COUNT]; // last frame (screen)
static bool s_band_drawn[BAND_COUNT];
static float s_band_content[BAND_COUNT]; // each band's contents' height
static int s_drag_band = -1;
static const float GRIP_W = 9;

static bool BandShown(int b) {
	switch (b) {
		case BAND_STANDARD: return s_show_standard;
		case BAND_POINTER: return s_show_pointer;
		case BAND_APPLETS: return s_show_applets;
		case BAND_SPECIAL: return s_show_special;
		default: return s_show_favorites;
	}
}

static std::string BandLayoutText() {
	std::string t;
	for (auto& row : s_band_rows) {
		if (!t.empty())
			t += ";";
		for (size_t i = 0; i < row.size(); i++)
			t += (i ? "," : "") + std::string(BAND_KEYS[row[i]]);
	}
	return t;
}

// reads a layout; bands it leaves out go on the last row, unknown names and
// repeats are dropped
static void ParseBandLayout(const std::string& text) {
	if (text.empty())
		return;
	std::vector<std::vector<int>> rows(1);
	bool seen[BAND_COUNT] = {};
	std::string name;
	auto flush = [&] {
		for (int b = 0; b < BAND_COUNT; b++)
			if (name == BAND_KEYS[b] && !seen[b]) {
				seen[b] = true;
				rows.back().push_back(b);
			}
		name.clear();
	};
	for (char ch : text + ";") {
		if (ch == ',' || ch == ';') {
			flush();
			if (ch == ';' && !rows.back().empty())
				rows.emplace_back();
		} else
			name += ch;
	}
	while (!rows.empty() && rows.back().empty())
		rows.pop_back();
	for (int b = 0; b < BAND_COUNT; b++)
		if (!seen[b]) {
			// (the Special band, new to a layout saved before it: right
			// after the Applets, where its snowflake was)
			if (b == BAND_SPECIAL && seen[BAND_APPLETS]) {
				bool put = false;
				for (auto& row : rows)
					for (size_t i = 0; i < row.size() && !put; i++)
						if (row[i] == BAND_APPLETS) {
							row.insert(row.begin() + i + 1, b);
							put = true;
						}
				if (put)
					continue;
			}
			if (rows.empty())
				rows.emplace_back();
			rows.back().push_back(b);
		}
	s_band_rows = rows;
}

// where a band dropped at the mouse would go: before band `before` (in its
// row), after band `after` (at the end of its line), or on a new row first
// or last
struct BandDrop {
	int before = -1, after = -1;
	int newRow = 0; // -1 first, 1 last
	ImVec2 a, b; // the marker line (screen)
};

static BandDrop FindBandDrop(int dragged, ImVec2 m) {
	BandDrop d;
	float top = 1e9f, bottom = -1e9f, left = 1e9f, right = -1e9f;
	for (int b = 0; b < BAND_COUNT; b++)
		if (s_band_drawn[b]) {
			top = std::min(top, s_band_min[b].y);
			bottom = std::max(bottom, s_band_max[b].y);
			left = std::min(left, s_band_min[b].x);
			right = std::max(right, s_band_max[b].x);
		}
	if (top > bottom)
		return d;
	if (m.y < top + 3 || m.y > bottom + 4) { // above or below them all: a row of its own
		d.newRow = m.y < top + 3 ? -1 : 1;
		float y = d.newRow < 0 ? top - 1 : bottom + 2;
		d.a = ImVec2(left, y);
		d.b = ImVec2(right, y);
		return d;
	}
	// the line of bands nearest the mouse, by height
	int line = -1;
	float best = 1e9f;
	for (int b = 0; b < BAND_COUNT; b++) {
		if (!s_band_drawn[b])
			continue;
		float dy = m.y < s_band_min[b].y ? s_band_min[b].y - m.y : m.y > s_band_max[b].y ? m.y - s_band_max[b].y : 0;
		if (dy < best)
			best = dy, line = b;
	}
	float ly = s_band_min[line].y;
	int lastOnLine = -1;
	for (int b = 0; b < BAND_COUNT; b++) {
		if (!s_band_drawn[b] || std::fabs(s_band_min[b].y - ly) > 2)
			continue;
		if (m.x < (s_band_min[b].x + s_band_max[b].x) / 2 && (d.before < 0 || s_band_min[b].x < s_band_min[d.before].x))
			d.before = b;
		if (lastOnLine < 0 || s_band_min[b].x > s_band_min[lastOnLine].x)
			lastOnLine = b;
	}
	if (d.before >= 0) {
		float x = s_band_min[d.before].x - 2;
		d.a = ImVec2(x, s_band_min[d.before].y);
		d.b = ImVec2(x, s_band_max[d.before].y);
	} else {
		d.after = lastOnLine;
		float x = s_band_max[lastOnLine].x + 2;
		d.a = ImVec2(x, s_band_min[lastOnLine].y);
		d.b = ImVec2(x, s_band_max[lastOnLine].y);
	}
	if (d.before == dragged || d.after == dragged) // where it is already
		d.before = d.after = -1, d.newRow = 0, d.a = d.b = ImVec2(-1, -1);
	return d;
}

static void ApplyBandDrop(int dragged, const BandDrop& d) {
	if (d.before < 0 && d.after < 0 && d.newRow == 0)
		return;
	for (auto& row : s_band_rows)
		row.erase(std::remove(row.begin(), row.end(), dragged), row.end());
	if (d.newRow != 0)
		s_band_rows.insert(d.newRow < 0 ? s_band_rows.begin() : s_band_rows.end(), std::vector<int>{dragged});
	else
		for (auto& row : s_band_rows) {
			int anchor = d.before >= 0 ? d.before : d.after;
			auto it = std::find(row.begin(), row.end(), anchor);
			if (it == row.end())
				continue;
			row.insert(d.before >= 0 ? it : it + 1, dragged);
			break;
		}
	s_band_rows.erase(std::remove_if(s_band_rows.begin(), s_band_rows.end(), [](auto& r) { return r.empty(); }), s_band_rows.end());
	if (!devenv("OPENC2E_TEST_TOOLBAR_DRAG")) // (tests leave the player's settings alone)
		writePlayerSetting("toolbar-layout", BandLayoutText());
}

// the grip: two etched bars, as on C2's toolbars
static void DrawGrip(ImVec2 p, float h, bool hot) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImU32 light = hot ? IM_COL32(230, 236, 250, 255) : IM_COL32(150, 160, 180, 255);
	ImU32 dark = IM_COL32(20, 22, 28, 255);
	for (float x : {p.x + 2, p.x + 5}) {
		dl->AddLine(ImVec2(x, p.y + 3), ImVec2(x, p.y + h - 3), light);
		dl->AddLine(ImVec2(x + 1, p.y + 3), ImVec2(x + 1, p.y + h - 3), dark);
	}
}

static void DrawToolbarBands(const std::array<std::function<void()>, BAND_COUNT>& draw) {
	const float right = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
	bool anyDrawn = false;
	bool drawnNow[BAND_COUNT] = {};
	for (auto& row : s_band_rows) {
		bool onLine = false;
		for (int b : row) {
			if (!BandShown(b))
				continue;
			float w = s_band_drawn[b] ? s_band_max[b].x - s_band_min[b].x : 0;
			if (onLine) {
				ImGui::SameLine(0, 6);
				if (ImGui::GetCursorScreenPos().x + w > right) // no room: wrap
					ImGui::NewLine();
			} else if (anyDrawn)
				ImGui::NewLine();
			onLine = anyDrawn = true;
			ImGui::BeginGroup();
			ImVec2 g = ImGui::GetCursorScreenPos();
			// (the grip is as tall as what the band held last frame: its
			// contents only, so a band is no taller than they are; owner,
			// 2026-11-23)
			float h = s_band_drawn[b] && s_band_content[b] > 0 ? s_band_content[b] : ImGui::GetFrameHeight();
			ImGui::InvisibleButton(BAND_KEYS[b], ImVec2(GRIP_W, h));
			bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
			if (hovered || active)
				ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
			if (hovered && !active && s_drag_band < 0)
				ImGuiUtils::SetTooltip("%s toolbar: drag to move it", BAND_NAMES[b]);
			if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3))
				s_drag_band = b;
			DrawGrip(g, h, hovered || active);
			ImGui::BeginGroup();
			draw[b]();
			ImGui::EndGroup();
			s_band_content[b] = ImGui::GetItemRectSize().y;
			ImGui::EndGroup();
			s_band_min[b] = ImGui::GetItemRectMin();
			s_band_max[b] = ImGui::GetItemRectMax();
			drawnNow[b] = true;
		}
	}
	for (int b = 0; b < BAND_COUNT; b++)
		s_band_drawn[b] = drawnNow[b];
	// dragging: a marker where it would go; dropped: move it there
	if (s_drag_band >= 0) {
		BandDrop d = FindBandDrop(s_drag_band, ImGui::GetMousePos());
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			if (d.a.x >= 0)
				ImGui::GetForegroundDrawList()->AddLine(d.a, d.b, IM_COL32(255, 210, 90, 255), 3);
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		} else {
			ApplyBandDrop(s_drag_band, d);
			s_drag_band = -1;
		}
	}
}

static void LoadViewSettings() {
	ParseBandLayout(readPlayerSetting("toolbar-layout"));
	s_show_standard = readFlag("toolbar-standard", s_show_standard);
	s_show_pointer = readFlag("toolbar-pointer", s_show_pointer);
	s_show_applets = readFlag("toolbar-applets", s_show_applets);
	s_show_favorites = readFlag("toolbar-favourites", s_show_favorites);
	s_show_special = readFlag("toolbar-special", s_show_special);
	s_text_labels = readFlag("text-labels", s_text_labels);
	s_object_tips = readFlag("object-tooltips", s_object_tips);
	world.showrooms = readFlag("rooms-layer", devenv("OPENC2E_SHOW_ROOMS") != nullptr);
	s_smooth_scrolling = readFlag("smooth-scrolling", s_smooth_scrolling);
	SetC2StatusBarShown(readFlag("status-bar", IsC2StatusBarShown()));
	SetC2ScrollBarsShown(readFlag("scroll-bars", AreC2ScrollBarsShown()));
	bool music = readFlag("ambient-music", !engine.musicmanager->isMuted());
	engine.musicmanager->setMuted(!music);
	engine.musicmanager->setMIDIMuted(!music);
	soundmanager.setMuted(!readFlag("world-sounds", !soundmanager.isMuted()));
	soundmanager.setVoicesMutedByPlayer(!readFlag("bibble", !soundmanager.areVoicesMutedByPlayer()));
	applyVolumes();
}

void DrawC2Toolbar() {
	GameFolder::pollChooseAnother(SDL_GetKeyboardFocus());
	PollFilesPreferences();
	// developer aid: OPENC2E_VIEW="labels,tips,smooth" starts with Text
	// Labels, ToolTips for Objects and Smooth Scrolling on (headless tests)
	static bool s_view_aid = [] {
		if (!devenv("OPENC2E_VIEW") && !devenv("OPENC2E_OPEN_KITS"))
			LoadViewSettings();
		// developer aid: OPENC2E_TOOLBAR_LAYOUT="applets;standard,pointer;favourites"
		if (const char* l = devenv("OPENC2E_TOOLBAR_LAYOUT"))
			ParseBandLayout(l);
		if (const char* v = devenv("OPENC2E_VIEW")) {
			std::string s = v;
			s_text_labels = s.find("labels") != std::string::npos;
			s_object_tips = s.find("tips") != std::string::npos;
			s_smooth_scrolling = s.find("smooth") != std::string::npos;
		}
		return true;
	}();
	(void)s_view_aid;
	ImGuiIO& io = ImGui::GetIO();
	// developer aid: OPENC2E_TEST_TOOLBAR_DRAG="band,x,y" drags that band's
	// grip to (x, y) in the window with the mouse, a few seconds in, and
	// prints the layout after (headless tests of moving toolbars)
	// developer aid: OPENC2E_TEST_UI_CLICKS="frame,x,y;frame,x,y" clicks the
	// left mouse button at those screen points on those frames (headless
	// tests of the toolbar's controls); prints the game speed after each
	if (const char* tc = devenv("OPENC2E_TEST_UI_CLICKS")) {
		static int s_uiframe = 0;
		s_uiframe++;
		std::string all = tc;
		size_t pos = 0;
		while (pos <= all.size()) {
			size_t semi = all.find(';', pos);
			std::string one = all.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
			int f = 0;
			float x = 0, y = 0;
			if (sscanf(one.c_str(), "%d,%f,%f", &f, &x, &y) == 3) {
				if (s_uiframe == f)
					io.AddMousePosEvent(x, y);
				if (s_uiframe == f + 2)
					io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
				if (s_uiframe == f + 4)
					io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
				if (s_uiframe == f + 8)
					fmt::print("* TEST UI CLICK at {:.0f},{:.0f}: speed {:g}\n", x, y, engine.speed);
			}
			if (semi == std::string::npos)
				break;
			pos = semi + 1;
		}
	}
	// developer aid: OPENC2E_TEST_MOUSE="frame,x,y[,what];..." moves the
	// mouse to (x, y) in the window on that frame, as the system would (an
	// SDL event, so the interface and the hand both see it). what: r a
	// right-click there (pick up or drop), d the right button pressed and
	// held, u let go (with c: "cr"), c to the selected creature's
	// middle instead of (x, y), t follow the selected creature (Track Norn)
	if (const char* tm = devenv("OPENC2E_TEST_MOUSE")) {
		static int s_mframe = 0;
		static float s_mx = -1, s_my = -1;
		s_mframe++;
		std::string all = tm;
		size_t pos = 0;
		while (pos <= all.size()) {
			size_t semi = all.find(';', pos);
			std::string one = all.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
			int f = 0;
			float x = 0, y = 0;
			char what[8] = {};
			int n = sscanf(one.c_str(), "%d,%f,%f,%7s", &f, &x, &y, what);
			if (n >= 3 && s_mframe == f) {
				SDL_Window* win = nullptr;
				int count = 0;
				if (SDL_Window** wins = SDL_GetWindows(&count)) {
					win = count > 0 ? wins[0] : nullptr;
					SDL_free(wins);
				}
				std::string w = n == 4 ? what : "";
				if (w.find('c') != std::string::npos && world.selectedcreature) {
					Agent* c = world.selectedcreature.get();
					x = (c->x + c->getWidth() / 2.0f - engine.camera->getX()) * engine.zoom;
					y = (c->y + c->getHeight() / 2.0f - engine.camera->getY()) * engine.zoom + ::Openc2eImGui::GetViewportOffsetTop();
				}
				if (w.find('t') != std::string::npos && world.selectedcreature)
					engine.camera->trackAgent(world.selectedcreature, 0, 0, flexible, none);
				SDL_Event ev = {};
				ev.type = SDL_EVENT_MOUSE_MOTION;
				ev.motion.windowID = win ? SDL_GetWindowID(win) : 0;
				ev.motion.x = x;
				ev.motion.y = y;
				ev.motion.xrel = s_mx < 0 ? 0 : x - s_mx;
				ev.motion.yrel = s_my < 0 ? 0 : y - s_my;
				SDL_PushEvent(&ev);
				s_mx = x;
				s_my = y;
				const char btn = w.find('r') != std::string::npos ? 'r' : w.find('d') != std::string::npos ? 'd' : w.find('u') != std::string::npos ? 'u' : 0;
				if (btn) {
					SDL_Event b = {};
					b.type = btn == 'u' ? SDL_EVENT_MOUSE_BUTTON_UP : SDL_EVENT_MOUSE_BUTTON_DOWN;
					b.button.windowID = ev.motion.windowID;
					b.button.button = SDL_BUTTON_RIGHT;
					b.button.down = btn != 'u';
					b.button.clicks = 1;
					b.button.x = x;
					b.button.y = y;
					SDL_PushEvent(&b);
					if (btn == 'r') {
						b.type = SDL_EVENT_MOUSE_BUTTON_UP;
						b.button.down = false;
						SDL_PushEvent(&b);
					}
				}
				fmt::print("* TEST MOUSE frame {} to {:.0f},{:.0f}{}\n", f, x, y, w.empty() ? "" : " " + w);
			}
			if (semi == std::string::npos)
				break;
			pos = semi + 1;
		}
	}
	// developer aid: OPENC2E_WATCH_POINTER=1 prints, whenever it changes,
	// whether the player can see a pointer: the system's (shown while the
	// interface has the mouse) or the hand, and what covers the hand
	if (devenv("OPENC2E_WATCH_POINTER") && world.hand()) {
		static std::string said;
		static int s_wframe = 0;
		s_wframe++;
		PointerAgent* h = world.hand();
		float hx = (h->pointerX() - engine.camera->getX()) * engine.zoom;
		float hy = (h->pointerY() - engine.camera->getY()) * engine.zoom + ::Openc2eImGui::GetViewportOffsetTop();
		const char* hovered = GImGui->HoveredWindow ? GImGui->HoveredWindow->Name : "-";
		std::string cover = "-";
		for (ImGuiWindow* w : GImGui->Windows)
			if (w->WasActive && !w->Hidden && !(w->Flags & ImGuiWindowFlags_ChildWindow) && !(w->Flags & ImGuiWindowFlags_NoBackground) &&
				hx >= w->Pos.x && hy >= w->Pos.y && hx < w->Pos.x + w->Size.x && hy < w->Pos.y + w->Size.y)
				cover = w->Name;
		bool system = io.WantCaptureMouse || io.WantCaptureKeyboard || UiPointer::overInterface(); // (as SDLBackend's syncSystemPointer)
		bool onScreen = hx >= 0 && hy >= 0 && hx < io.DisplaySize.x && hy < io.DisplaySize.y;
		bool handSeen = onScreen && cover == "-";
		std::string now = fmt::format("mouse {:.0f},{:.0f} hovered {} system pointer {}; hand at {:.0f},{:.0f} on screen (world {},{}) covered by {}; camera {},{}{}{} => {}",
			io.MousePos.x, io.MousePos.y, hovered, system ? "shown" : "hidden", hx, hy, h->pointerX(), h->pointerY(), cover,
			engine.camera->getX(), engine.camera->getY(), engine.camera->trackedAgent() ? " following" : "", h->carrying ? " carrying" : "",
			system || handSeen ? "visible" : "NO POINTER");
		if (now != said)
			fmt::print("* POINTER f{} t{} {}\n", s_wframe, world.tickcount, now);
		if (s_wframe == 200) // (where the windows are, once)
			for (ImGuiWindow* w : GImGui->Windows)
				if (w->WasActive && !w->Hidden && !(w->Flags & ImGuiWindowFlags_ChildWindow))
					fmt::print("* POINTER window {}: {:.0f},{:.0f} to {:.0f},{:.0f}\n", w->Name, w->Pos.x, w->Pos.y, w->Pos.x + w->Size.x, w->Pos.y + w->Size.y);
		said = now;
	}
	if (const char* td = devenv("OPENC2E_TEST_TOOLBAR_DRAG")) {
		static int s_frame = 0, s_band = -1;
		static ImVec2 s_from, s_to;
		s_frame++;
		if (s_frame == 120) {
			char key[32] = {};
			float x = 0, y = 0;
			if (sscanf(td, "%31[^,],%f,%f", key, &x, &y) == 3)
				for (int b = 0; b < BAND_COUNT; b++)
					if (std::string(key) == BAND_KEYS[b] && s_band_drawn[b]) {
						s_band = b;
						s_from = ImVec2(s_band_min[b].x + GRIP_W / 2, (s_band_min[b].y + s_band_max[b].y) / 2);
						s_to = ImVec2(x, y);
					}
			fmt::print("* TEST TOOLBAR DRAG: {} from {:.0f},{:.0f} to {:.0f},{:.0f}; layout {}\n", key, s_from.x, s_from.y, x, y, BandLayoutText());
		}
		if (s_band >= 0) {
			if (s_frame == 121)
				io.AddMousePosEvent(s_from.x, s_from.y);
			if (s_frame == 123)
				io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
			if (s_frame >= 125 && s_frame <= 145) {
				float t = (s_frame - 125) / 20.0f;
				io.AddMousePosEvent(s_from.x + (s_to.x - s_from.x) * t, s_from.y + (s_to.y - s_from.y) * t);
			}
			if (s_frame == 150)
				io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
			if (s_frame == 155)
				fmt::print("* TEST TOOLBAR DRAG: layout now {}\n", BandLayoutText());
		}
	}
	ImGui::SetNextWindowPos(ImGuiUtils::GameWindowPos());
	ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, 0));
	ImGuiUtils::KeepInGameWindow();

	if (ImGui::Begin("MainMenuBar", nullptr, ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
		if (ImGui::BeginMenuBar()) {
			DrawC2MenuBar();
			ImGui::EndMenuBar();
		}

		static Texture s_stdicons_tex;
		if (!s_stdicons_tex) {
			s_stdicons_tex = GetTextureFromExeFileWithTransparentTopLeft(0xe3);
		}

		TextureRect icon_next{s_stdicons_tex, 0, 0, 22, 21};
		TextureRect icon_eyeview{s_stdicons_tex, 22, 0, 22, 21};
		TextureRect icon_track{s_stdicons_tex, 44, 0, 22, 21};
		TextureRect icon_halo{s_stdicons_tex, 66, 0, 22, 21};
		TextureRect icon_play{s_stdicons_tex, 88, 0, 22, 21};
		TextureRect icon_pause{s_stdicons_tex, 110, 0, 22, 21};
		TextureRect icon_help{s_stdicons_tex, 132, 0, 22, 21};
		TextureRect icon_web{s_stdicons_tex, 154, 0, 22, 21};

		static Texture s_handicons_tex;
		if (!s_handicons_tex) {
			s_handicons_tex = GetTextureFromExeFileWithTransparentTopLeft(0xe4);
		}

		TextureRect icon_invisible{s_handicons_tex, 0, 0, 22, 21};
		TextureRect icon_teach{s_handicons_tex, 22, 0, 22, 21};
		TextureRect icon_push{s_handicons_tex, 44, 0, 22, 21};

		ImGui::GetCurrentWindow()->DC.LayoutType = ImGuiLayoutType_Horizontal;

		// each toolbar is a band (see DrawToolbarBands)
		auto bandStandard = [&] {
		// (the same picture turned round: the arrow points the way the button
		// lies, which in a language written from right to left is the other)
		TextureRect icon_previous = icon_next;
		(ImGui::g_Mirrored ? icon_next : icon_previous).flipped = true;
		if (ToolButton(icon_previous, true, "Previous")) // (late, 2027-01-02)
			SelectNextCreature(true);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Previous Creature: select the previous creature in the world");
		if (ToolButton(icon_next, true, "Next")) {
			SelectNextCreature();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Next Creature: select the next creature in the world");
		if (ToggleToolButton(IsEyeViewOpen(), icon_eyeview, (bool)world.selectedcreature, "Eye View"))
			SetEyeViewOpen(!IsEyeViewOpen());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Creature's Eye View: see the world as the selected creature sees it");
		const bool following = world.selectedcreature && engine.camera->trackedAgent() == world.selectedcreature;
		if (ToggleToolButton(following, icon_track, (bool)world.selectedcreature, "Follow")) {
			// toggle: follow the selected creature, or stop following
			if (following)
				engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			else
				engine.camera->trackAgent(world.selectedcreature, 0, 0, flexible, none);
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip(following ? "Follow: stop following the selected creature" : "Follow: keep the view on the selected creature");
		bool halo_on = HaloShown();
		if (ToggleToolButton(halo_on, icon_halo, CanToggleHalo(), "Halo"))
			ToggleHalo();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip(halo_on ? "Halo: hide the halo" : "Halo: show a halo over the selected creature");
		ImGui::Separator();
		if (ToggleToolButton(!world.paused, icon_play, true, "Play")) {
			world.paused = false;
		};
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Play: let the world run");
		if (ToggleToolButton(world.paused, icon_pause, true, "Pause")) {
			world.paused = true;
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Pause: stop the world");
		ImGui::Separator();
		if (ToolButton(icon_help, true, "Help"))
			SetHelpOpen(true);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Help: how to play, what this version adds, and every kit (F1)");
		// (Zeetures's own page; openC2e's stays in the Help menu and About;
		// owner, 2026-12-05: "make it so the Web button in the toolbar goes to
		// the Zeetures GitHub page")
		if (ToolButton(icon_web, true, "Web"))
			SDL_OpenURL(FORK_WEB);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Web: " FORK_NAME " on GitHub (downloads, what's new, and where to report a problem)");
		};
		auto bandPointer = [&] {
		// the Pointer toolbar: an invisible hand (creatures do not see it)
		// as a switch, and the hand's two modes: teach (a click tickles or
		// slaps) and push (a click shoves a creature away from the hand)
		if (ToggleToolButton(world.handInvisible, icon_invisible, true, "Invisible")) {
			world.handInvisible = !world.handInvisible;
			// see-through at once, even while the world is paused
			if (world.hand())
				if (auto* sp = dynamic_cast<SpritePart*>(world.hand()->part(0)))
					sp->setStippled(world.handInvisible);
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip(world.handInvisible ? "Invisible Hand: creatures can't see the hand (click to show it again)" : "Invisible Hand: hide the hand from creatures");
		if (ToggleToolButton(!world.handPush, icon_teach, true, "Teach"))
			world.handPush = false;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Teach: click a creature's head to tickle them, lower down to slap them");
		if (ToggleToolButton(world.handPush, icon_push, true, "Push"))
			world.handPush = true;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Push: click a creature to shove them away from the hand");
		};

		static Texture s_appleticons_tex;
		if (!s_appleticons_tex) {
			s_appleticons_tex = GetTextureFromExeFileWithTransparentTopLeft(0xe6);
		}

		TextureRect icon_hatchery{s_appleticons_tex, 0, 0, 22, 21};
		TextureRect icon_unknown_maybe_ecologykit{s_appleticons_tex, 22, 0, 22, 21};
		TextureRect icon_ownerskit{s_appleticons_tex, 44, 0, 22, 21};
		TextureRect icon_healthkit{s_appleticons_tex, 66, 0, 22, 21};
		TextureRect icon_unknown_maybe_sciencekit{s_appleticons_tex, 88, 0, 22, 21};
		TextureRect icon_unknown_maybe_breederskit{s_appleticons_tex, 110, 0, 22, 21};
		TextureRect icon_unknown_maybe_observationkit{s_appleticons_tex, 132, 0, 22, 21};
		TextureRect icon_agent_injector{s_appleticons_tex, 154, 0, 22, 21};
		TextureRect icon_unknown_maybe_historykit{s_appleticons_tex, 176, 0, 22, 21};
		TextureRect icon_graveyard{s_appleticons_tex, 198, 0, 22, 21};
		TextureRect icon_unknown_globe{s_appleticons_tex, 220, 0, 22, 21};
		TextureRect icon_unknown_magnifyingglass{s_appleticons_tex, 242, 0, 22, 21};
		TextureRect icon_unknown_maybe_neurosciencekit{s_appleticons_tex, 264, 0, 22, 21};

		auto bandApplets = [&] {
		if (ToggleToolButton(IsHatcheryOpen(), icon_hatchery, IsHatcheryEnabled(), "Hatchery")) {
			ToggleHatchery();
		};
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Hatchery: choose eggs to hatch");
		if (KitToolButton("owners", icon_ownerskit, "Owner's"))
			ToggleC2Kit("owners");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Owner's Kit: name, photos, family, temperament, relationships, and life story");
		if (KitToolButton("health", icon_healthkit, "Health"))
			ToggleC2Kit("health");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Health Kit: fitness, mind, drives, and medicine");
		if (KitToolButton("graveyard", icon_graveyard, "Graveyard"))
			ToggleC2Kit("graveyard");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Graveyard Kit: the gravestones of the creatures that have died");
		ImGui::Separator();
		if (KitToolButton("breeders", icon_unknown_maybe_breederskit, "Breeder's"))
			ToggleC2Kit("breeders");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Breeder's Kit: fertility and pregnancy, aphrodisiacs, and breeds");
		if (KitToolButton("science", icon_unknown_maybe_sciencekit, "Science"))
			ToggleC2Kit("science");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Science Kit: body, genes, biochemistry, and the syringe");
		// (C2's Neuroscience Kit button opens our Mind Kit: our creatures
		// have no neurons to show; owner, 2026-11-11)
		if (KitToolButton("mind", icon_unknown_maybe_neurosciencekit, "Mind"))
			ToggleC2Kit("mind");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Mind Kit: what the creature feels, is weighing, has learned, and remembers");
		if (KitToolButton("observation", icon_unknown_maybe_observationkit, "Observation"))
			ToggleC2Kit("observation");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Observation Kit: every creature at a glance, and alarms");
		ImGui::Separator();
		if (ToggleToolButton(IsAgentInjectorOpen(), icon_agent_injector, IsAgentInjectorEnabled(), "Injector")) {
			ToggleAgentInjector();
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Agent Injector: add objects to the world");
		if (KitToolButton("chronicles", icon_unknown_maybe_historykit, "Chronicles"))
			ToggleC2Kit("chronicles");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Chronicles Kit: the world's history and statistics");
		if (KitToolButton("ecology", icon_unknown_maybe_ecologykit, "Ecology"))
			ToggleC2Kit("ecology");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Ecology Kit: the world's rooms (light, warmth, air, soil), watching rooms, and a census");
		};
		// the Special band: the Achievements Kit's medal (owner, 2026-12-14:
		// "the first of the kit grouping that the Cryolab, when unlocked,
		// appears on"), then, once the Cryolab is unlocked in this world, its
		// snowflake, ringed for a while when it first unlocks, and usable only
		// while a creature is frozen
		auto bandSpecial = [&] {
		// first here, the Bag of Holding (owner, 2027-01-01: "the first icon in
		// the Special toolbar"); a right click puts in what the hand holds
		{
			Texture sack = BagIcon();
			if (sack ? KitToolButton("bag", TextureRect{sack, 0, 0, 22, 21}, "Bag") : ImGui::Button("Bag"))
				ToggleC2Kit("bag");
			if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
				BagPutHeld();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGuiUtils::SetTooltip("Bag of Holding: carry objects and eggs anywhere, copy them, and send them to other worlds.\nRight-click it to put in what the hand holds.");
		}
		// then the Breed Builder (owner, 2026-12-23: "first in the Special
		// group")
		{
			static TextureRect icon_breed_builder{BuilderIcon(0), 0, 0, 22, 21};
			if (ToggleToolButton(IsBreedBuilderOpen(), icon_breed_builder, IsBreedBuilderEnabled(), "Breed"))
				ToggleBreedBuilder();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGuiUtils::SetTooltip("Breed Builder: make a breed of your own (pictures, genome, egg)");
		}
		{
			Texture medal = AchievementsIcon();
			bool clicked = medal ? KitToolButton("achievements", TextureRect{medal, 0, 0, 22, 21}, "Achievements") : ImGui::Button("Achievements");
			if (clicked)
				ToggleC2Kit("achievements");
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGuiUtils::SetTooltip("Achievements Kit: what this world, and you in every world, have achieved");
		}
		if (IsCryolabUnlocked()) {
			Texture snow = CryolabIcon();
			bool can = IsC2KitAvailable("cryolab");
			bool clicked = snow ? ToggleToolButton(IsC2KitOpen("cryolab"), TextureRect{snow, 0, 0, 22, 21}, can, "Cryolab") : ImGui::Button("Cryolab");
			ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
			if (clicked) {
				CryolabHighlightSeen();
				ToggleC2Kit("cryolab");
			}
			if (CryolabHighlighted()) {
				// (a pulsing ring of ice blue)
				float t = (float)ImGui::GetTime();
				float glow = 0.75f + 0.25f * std::sin(t * 4.0f);
				ImDrawList* dl = ImGui::GetForegroundDrawList();
				dl->AddRect(mn - ImVec2(2, 2), mx + ImVec2(2, 2), IM_COL32(120, 225, 255, (int)(255 * glow)), 4, 0, 3.0f);
				dl->AddRect(mn - ImVec2(5, 5), mx + ImVec2(5, 5), IM_COL32(120, 225, 255, (int)(150 * glow)), 6, 0, 2.0f);
				dl->AddRect(mn - ImVec2(8, 8), mx + ImVec2(8, 8), IM_COL32(120, 225, 255, (int)(70 * glow)), 8, 0, 2.0f);
			}
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
				CryolabHighlightSeen();
				auto p = Experiments::pod();
				ImGuiUtils::SetTooltip("%s", can ? "Cryolab: change the creature frozen in the cryo cabinet, then thaw them"
												 : p == Experiments::Pod::LOADED || p == Experiments::Pod::CLOSING
													 ? "Cryolab: opens once the creature in the cryo cabinet is frozen (click the cabinet)"
													 : "Cryolab: put a grown creature in the cryo cabinet in the domed lab with the hand, then click the cabinet to freeze them");
			}
		}
		};
		auto bandFavourites = [&] {

		static Texture s_favtoolbaricons_tex;
		if (!s_favtoolbaricons_tex) {
			s_favtoolbaricons_tex = GetTextureFromExeFileWithTransparentTopLeft(0xe5);
		}
		TextureRect icon_say{s_favtoolbaricons_tex, 0, 0, 22, 21};

		// ImGui::GetCurrentWindow()->DC.LayoutType = ImGuiLayoutType_Vertical;
		ImGui::AlignTextToFramePadding();
		ImGui::Text("Speech History:");
		ImGui::SetNextItemWidth(150);
		// what the hand said lately (newest first; only the hand's, as in
		// C1: a playtester, 2026-12-10). The box shows the newest, which
		// is what Say and Ctrl+R say again; picking an older line brings
		// it to the front, so that one is said next.
		const auto& hist = speechHistory();
		std::string toSay = hist.empty() ? std::string() : hist.front().text;
		std::string picked;
		ToolbarListRows();
		ImGui::g_TextAsIs++; // (what was said, as it was said)
		const bool speechOpen = ImGui::BeginCombo("##Speech History:", toSay.c_str());
		ImGui::g_TextAsIs--;
		if (speechOpen) {
			if (hist.empty())
				ImGui::TextDisabled("Nothing said yet");
			const ImGui::TextAsIs asIs;
			for (size_t i = 0; i < hist.size(); i++)
				if (ImGui::Selectable(fmt::format("{}##{}", hist[i].text, i).c_str(), i == 0))
					picked = hist[i].text;
			ImGui::EndCombo();
		}
		if (!picked.empty())
			recordSpeech((Agent*)world.hand(), picked); // (to the front: said next)
		if (ImGui::IsItemHovered()) {
			const std::string key = ShortcutText("sayagain"); // (the player's own)
			ImGuiUtils::SetTooltip("%s", key.empty() ? "Speech History: what you said lately; the line shown is the one Say says again.\nChoose an older line to make it the one said next." : fmt::format("Speech History: what you said lately; the line shown is the one Say and {} say again.\nChoose an older line to make it the one said next.", key).c_str());
		}
		// (as tall as the lists and the Places button, so the toolbar
		// is no taller than they are; owner, 2026-11-23)
		bool say = s_text_labels ? ToolButton(icon_say, !toSay.empty(), "Say") : ImageButtonFit(icon_say, !toSay.empty(), ImGui::GetFrameHeight());
		if (say)
			handSays(toSay);
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGuiUtils::SetTooltip("Say: the hand says the line shown again (creatures nearby hear it)");
		ImGui::Separator();

		ImGui::Text("Places:");
		ImGui::SetNextItemWidth(150);
		static int s_place = 0;
		std::vector<int> places; // indexes of named slots
		for (size_t i = 0; i < world.favoriteplaces.size(); i++)
			if (!world.favoriteplaces[i].name.empty())
				places.push_back((int)i), UiLanguage::keep(world.favoriteplaces[i].name);
		if (s_place >= (int)world.favoriteplaces.size() || (s_place < (int)world.favoriteplaces.size() && world.favoriteplaces[s_place].name.empty()))
			s_place = places.empty() ? 0 : places[0];
		const char* preview = places.empty() ? "" : world.favoriteplaces[s_place].name.c_str();
		ToolbarListRows();
		bool placesOpen = ImGui::BeginCombo("##Places:", preview);
		if (ImGui::IsItemHovered() && !placesOpen)
			ImGuiUtils::SetTooltip("Places: your favourite places; choose one to go there");
		if (placesOpen) {
			for (int i : places) {
				ImGui::PushID(i); // (two places may share a name)
				if (ImGui::Selectable(world.favoriteplaces[i].name.c_str(), i == s_place)) {
					s_place = i;
					GoToFavoritePlace(i);
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		// no Go button: choosing a place goes there; the star adds one, as
		// the Camera menu does (owner, 2026-11-12). A star, the usual sign
		// for keeping a place, not "+", which a player took for zoom
		// (2026-11-30; zoom is the list beside it).
		{
			// (with all six named, still open: a place's name moves that place)
			float side = ImGui::GetFrameHeight(); // square, as tall as the Places list
			if (ImGui::Button("##addplace", ImVec2(side, side)))
				s_open_add_place = true;
			{
				ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
				ImVec2 c((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f + side * 0.03f);
				float ro = side * 0.36f, ri = ro * 0.42f;
				ImVec2 pts[10];
				for (int k = 0; k < 10; k++) {
					float a = -1.5707963f + k * 0.62831853f; // from the top, a tenth of a turn a point
					float r = (k & 1) ? ri : ro;
					pts[k] = ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
				}
				ImU32 col = ImGui::GetColorU32(ImGuiCol_Text);
				ImGui::GetWindowDrawList()->AddConcavePolyFilled(pts, 10, col);
			}
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGuiUtils::SetTooltip(HasFreePlace() ? "Add Place: keep the spot the view shows now as a favourite place, with a name (a place's own name moves it here)" : "All six favourite places are named: give one's name to move it here, or remove one in the Camera menu");
		}
		// zoom, as a dropdown beside Places (owner, 2026-11-09; also
		// Ctrl+wheel and the View menu)
		ImGui::Text("Zoom:");
		ImGui::SetNextItemWidth(70);
		static const float s_zooms[] = {0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f};
		std::string zoomLabel = fmt::format("{:.0f}%", engine.zoom * 100);
		ToolbarListRows();
		if (ImGui::BeginCombo("##Zoom", zoomLabel.c_str())) {
			for (float z : s_zooms) {
				if (ImGui::Selectable(fmt::format("{:.0f}%", z * 100).c_str(), std::fabs(engine.zoom - z) < 0.01f))
					engine.setZoom(z);
				if (std::fabs(engine.zoom - z) < 0.01f)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Zoom: the size of the view (also Ctrl+wheel; Ctrl+0 for actual size)");
		// game speed, beside the zoom (owner, 2026-11-14: on the toolbar,
		// not in a menu; owner, 2026-12-18: a list of 1x to 10x, a whole
		// step each, in place of the arrows and typed number)
		{
			ImGui::Text("Speed:");
			const int now = std::clamp((int)std::lround(engine.speed), 1, 10);
			ImGui::SetNextItemWidth(56);
			ToolbarListRows();
			const bool open = ImGui::BeginCombo("##Speed", fmt::format("{}x", now).c_str());
			if (ImGui::IsItemHovered() && !open) {
				std::string tip = "Game speed: how fast the world runs (1x is normal, up to 10x).";
				if (engine.speed > 1.0f && engine.measuredSpeed < engine.speed * 0.9f)
					tip += fmt::format("\nThe world is busy and is running at about {:.1f}x.", engine.measuredSpeed);
				ImGuiUtils::SetTooltip("%s", tip.c_str());
			}
			if (open) {
				for (int v = 1; v <= 10; v++) {
					if (ImGui::Selectable(fmt::format("{}x", v).c_str(), v == now))
						engine.speed = (float)v;
					if (v == now)
						ImGui::SetItemDefaultFocus(); // (scrolled to on opening)
				}
				ImGui::EndCombo();
			}
		}
		};

		DrawToolbarBands({bandStandard, bandPointer, bandApplets, bandFavourites, bandSpecial});

		s_last_c2toolbar_height = ImGui::GetWindowSize().y;
		ImGui::End();
	}
	DrawObjectToolTip();
}


// Preferences (owner, 2026-11-23): the settings from the menus and kits in
// one window. Kept in the menus too: the toolbars, bubbles, Full Screen,
// Norn Indicator and File > Sound, flipped during play; the rest only here.
static void PrefCheck(const char* label, bool& v, const char* flag, const char* tip = nullptr) {
	if (ImGui::Checkbox(label, &v) && flag)
		writeFlag(flag, v);
	if (tip && ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("%s", tip);
}

// ---- shortcuts (File > Preferences > Keys) ----------------------------------
// Keys the player chooses for actions (a player asked for customisable
// shortcuts; owner's design, 2026-12-03). A letter or number on its own, or
// with Shift, is never a shortcut: those are the hand's speech, so they need
// Ctrl. Space on its own may be one (pause and play, by default), except
// while the hand is typing a speech bubble. Arrow keys, Return, Backspace and
// Escape keep their own jobs. Kept in settings.txt ("shortcuts",
// "Ctrl+S=save;Space=pause;..."); without it, the usual keys below.
namespace {

struct KeyDef {
	int code;
	ImGuiKey imkey;
	std::string name;
};

const std::vector<KeyDef>& keyDefs() {
	static const std::vector<KeyDef> defs = [] {
		std::vector<KeyDef> d;
		for (int i = 0; i < 26; i++)
			d.push_back({OPENC2E_KEY_A + i, (ImGuiKey)(ImGuiKey_A + i), std::string(1, (char)('A' + i))});
		for (int i = 0; i < 10; i++)
			d.push_back({OPENC2E_KEY_0 + i, (ImGuiKey)(ImGuiKey_0 + i), std::string(1, (char)('0' + i))});
		for (int i = 0; i < 12; i++)
			d.push_back({OPENC2E_KEY_F1 + i, (ImGuiKey)(ImGuiKey_F1 + i), fmt::format("F{}", i + 1)});
		d.push_back({OPENC2E_KEY_SPACE, ImGuiKey_Space, "Space"});
		d.push_back({OPENC2E_KEY_TAB, ImGuiKey_Tab, "Tab"});
		d.push_back({OPENC2E_KEY_INSERT, ImGuiKey_Insert, "Insert"});
		d.push_back({OPENC2E_KEY_DELETE, ImGuiKey_Delete, "Delete"});
		d.push_back({OPENC2E_KEY_HOME, ImGuiKey_Home, "Home"});
		d.push_back({OPENC2E_KEY_END, ImGuiKey_End, "End"});
		d.push_back({OPENC2E_KEY_PAGEUP, ImGuiKey_PageUp, "Page Up"});
		d.push_back({OPENC2E_KEY_PAGEDOWN, ImGuiKey_PageDown, "Page Down"});
		d.push_back({OPENC2E_KEY_PAUSE, ImGuiKey_Pause, "Pause"});
		return d;
	}();
	return defs;
}

const KeyDef* keyByCode(int code) {
	for (auto& k : keyDefs())
		if (k.code == code)
			return &k;
	return nullptr;
}

bool letterOrNumber(int code) {
	return (code >= OPENC2E_KEY_A && code <= OPENC2E_KEY_Z) || (code >= OPENC2E_KEY_0 && code <= OPENC2E_KEY_9);
}

struct ActionDef {
	const char* id;
	const char* group;
	const char* name;
	std::function<void()> run;
};

void openKit(const char* id) {
	if (IsC2KitAvailable(id))
		OpenC2Kit(id);
}

const std::vector<ActionDef>& actionDefs() {
	static const std::vector<ActionDef> defs = {
		{"save", "World", "Save the world", [] {
			 // (at most once a second: a key held down repeats)
			 static unsigned int saved = 0;
			 static bool any = false;
			 if (!any || world.tickcount - saved >= 10 || world.tickcount < saved) {
				 any = true;
				 saved = world.tickcount;
				 SaveWorldNow();
			 }
		 }},
		{"pause", "World", "Pause and play", [] { world.paused = !world.paused; }},
		{"faster", "World", "Faster", [] { engine.speed = (float)std::clamp((int)std::lround(engine.speed) + 1, 1, 10); }},
		{"slower", "World", "Slower", [] { engine.speed = (float)std::clamp((int)std::lround(engine.speed) - 1, 1, 10); }},
		{"clip", "World", "Record a clip, and stop", [] { ClipStartStop(); }},
		{"cliplast", "World", "Save the last 30 seconds as a clip", [] { ClipSaveLast(); }},
		{"zoomin", "View", "Zoom in", [] { engine.zoomStep(1); }},
		{"zoomout", "View", "Zoom out", [] { engine.zoomStep(-1); }},
		{"actualsize", "View", "Actual size", [] { engine.setZoom(1.0f); }},
		{"fullscreen", "View", "Full screen", [] { get_backend()->setFullscreen(!get_backend()->isFullscreen()); }},
		{"nextplace", "View", "Next favourite place", [] {
			 static int last = -1;
			 int n = (int)world.favoriteplaces.size();
			 for (int k = 1; k <= n; k++) {
				 int i = (last + k) % n;
				 if (!world.favoriteplaces[i].name.empty()) {
					 last = i;
					 GoToFavoritePlace(i);
					 return;
				 }
			 }
		 }},
		{"follow", "View", "Follow the selected creature", [] {
			 if (engine.camera->trackedAgent() == world.selectedcreature)
				 engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			 else if (world.selectedcreature)
				 engine.camera->trackAgent(world.selectedcreature, 0, 0, flexible, none);
		 }},
		{"nextcreature", "Creatures", "Select the next creature", [] { SelectNextCreature(); }},
		{"prevcreature", "Creatures", "Select the previous creature", [] { SelectNextCreature(true); }},
		// (unassigned until the player picks keys, as the kits; a playtester's
		// list, 2026-12-05: "Creature's View ... Halo ... These could be left
		// unassigned by default like the kits, but having the option would be
		// great")
		{"eyeview", "Creatures", "Creature's View", [] {
			 if (world.selectedcreature || IsEyeViewOpen())
				 SetEyeViewOpen(!IsEyeViewOpen());
		 }},
		{"halo", "Creatures", "Halo over the selected creature", [] {
			 if (CanToggleHalo())
				 ToggleHalo();
		 }},
		{"sayagain", "Hand", "Say the last thing again", [] {
			 // (at most twice a second)
			 static unsigned int said = 0;
			 if (world.tickcount - said >= 5 || world.tickcount < said) {
				 said = world.tickcount;
				 handSaysAgain();
			 }
		 }},
		// undo and redo what the hand did to objects (Preferences: "Make all
		// stationary objects movable"); Ctrl+Z and Ctrl+Y by default, kept for
		// them until they have other keys (owner, 2026-12-06)
		{"undoobj", "Hand", "Undo object change", [] { HandMovable::undo(); }},
		{"redoobj", "Hand", "Redo object change", [] { HandMovable::redo(); }},
		{"help", "Kits", "Help", [] { OpenHelpHere(); }},
		{"hatchery", "Kits", "Hatchery", [] { if (IsHatcheryEnabled()) SetHatcheryOpen(true); }},
		{"owners", "Kits", "Owner's Kit", [] { openKit("owners"); }},
		{"health", "Kits", "Health Kit", [] { openKit("health"); }},
		{"graveyard", "Kits", "Graveyard Kit", [] { openKit("graveyard"); }},
		{"breeders", "Kits", "Breeder's Kit", [] { openKit("breeders"); }},
		{"science", "Kits", "Science Kit", [] { openKit("science"); }},
		{"mind", "Kits", "Mind Kit", [] { openKit("mind"); }},
		{"observation", "Kits", "Observation Kit", [] { openKit("observation"); }},
		{"chronicles", "Kits", "Chronicles Kit", [] { openKit("chronicles"); }},
		{"ecology", "Kits", "Ecology Kit", [] { openKit("ecology"); }},
		{"cryolab", "Kits", "Cryolab", [] { openKit("cryolab"); }},
	};
	return defs;
}

const ActionDef* actionById(const std::string& id) {
	for (auto& a : actionDefs())
		if (id == a.id)
			return &a;
	return nullptr;
}

struct Binding {
	int key = -1; // -1: not chosen yet
	bool ctrl = false, shift = false;
	std::string action;
};

std::string keyText(const Binding& b) {
	const KeyDef* k = keyByCode(b.key);
	if (!k)
		return "(none)";
	return std::string(b.ctrl ? "Ctrl+" : "") + (b.shift ? "Shift+" : "") + k->name;
}

const std::vector<Binding> kUsualKeys = {
	{OPENC2E_KEY_S, true, false, "save"},
	{OPENC2E_KEY_R, true, false, "sayagain"},
	{OPENC2E_KEY_0, true, false, "actualsize"},
	{OPENC2E_KEY_F1, false, false, "help"},
	{OPENC2E_KEY_F9, false, false, "clip"},
	{OPENC2E_KEY_F10, false, false, "cliplast"},
	{OPENC2E_KEY_F12, false, false, "fullscreen"},
	{OPENC2E_KEY_SPACE, false, false, "pause"},
	{OPENC2E_KEY_Z, true, false, "undoobj"},
	{OPENC2E_KEY_Y, true, false, "redoobj"},
};

// Ctrl+Z belongs to undo and Ctrl+Y to redo until the player gives them
// other keys: no other action may take them before then (owner, 2026-12-06)
struct Reserved {
	int key;
	const char* action;
	const char* warning;
};
const Reserved kReserved[] = {
	{OPENC2E_KEY_Z, "undoobj", "REASSIGN UNDO CHANGE"},
	{OPENC2E_KEY_Y, "redoobj", "REASSIGN REDO CHANGE"},
};

int s_capturing = -1; // the row waiting for its key
std::string s_keysNote; // a refusal, or a key taken from another action
int s_noteRow = -1; // the row that is about, shown in it (-1: over the list)
int s_keysDrawn = -10; // the frame the Keys tab was last drawn in

std::vector<Binding>& bindings() {
	static std::vector<Binding> b;
	static bool loaded = false;
	static std::filesystem::path loadedFor; // (each world has its own keys: read again for another)
	if (!loaded || loadedFor != engine.currentworlddir) {
		loaded = true;
		loadedFor = engine.currentworlddir;
		b.clear();
		std::string t = readPlayerSetting("shortcuts");
		if (t.empty()) {
			b = kUsualKeys;
		} else if (t != "none") {
			size_t p = 0;
			while (p < t.size()) {
				size_t e = t.find(';', p);
				std::string item = t.substr(p, e == std::string::npos ? std::string::npos : e - p);
				p = e == std::string::npos ? t.size() : e + 1;
				size_t eq = item.find('=');
				if (eq == std::string::npos)
					continue;
				Binding nb;
				std::string spec = item.substr(0, eq);
				nb.action = item.substr(eq + 1);
				for (;;) {
					if (spec.rfind("Ctrl+", 0) == 0)
						nb.ctrl = true, spec = spec.substr(5);
					else if (spec.rfind("Shift+", 0) == 0)
						nb.shift = true, spec = spec.substr(6);
					else
						break;
				}
				for (auto& k : keyDefs())
					if (k.name == spec)
						nb.key = k.code;
				if (nb.key >= 0 && actionById(nb.action))
					b.push_back(nb);
			}
		}
		// key lists saved before undo and redo existed get Ctrl+Z and Ctrl+Y
		// for them, once (a player who removes them later keeps that); an
		// action that had one of them gives it up, as the owner's rule has it
		// ("do not let any Action use ctrl+z or ctrl+y"), and the Keys tab
		// says so
		if (!t.empty() && readPlayerSetting("shortcuts-undo") != "1") {
			for (auto& r : kReserved) {
				bool has = false;
				for (auto& o : b)
					has |= o.action == r.action;
				if (has)
					continue;
				for (size_t j = 0; j < b.size(); j++)
					if (b[j].key == r.key && b[j].ctrl && !b[j].shift) {
						const ActionDef* was = actionById(b[j].action);
						s_keysNote += fmt::format("{}{} was {}; it now does {}.", s_keysNote.empty() ? "" : " ", keyText(b[j]), was ? was->name : "?", actionById(r.action)->name);
						b.erase(b.begin() + j);
						break;
					}
				b.push_back({r.key, true, false, r.action});
			}
			writePlayerSetting("shortcuts-undo", "1");
			std::string nt;
			for (auto& o : b)
				nt += (nt.empty() ? "" : ";") + keyText(o) + "=" + o.action;
			writePlayerSetting("shortcuts", nt.empty() ? "none" : nt);
		} else if (t.empty())
			writePlayerSetting("shortcuts-undo", "1");
		// and key lists saved before clips could be recorded get their keys
		// the same way, where the player has given those keys no other work
		if (readPlayerSetting("shortcuts-clip") != "1") {
			writePlayerSetting("shortcuts-clip", "1");
			bool added = false;
			for (auto& usual : kUsualKeys) {
				if (t.empty() || t == "none" || (usual.action != "clip" && usual.action != "cliplast"))
					continue;
				if (std::any_of(b.begin(), b.end(), [&](const Binding& o) { return o.action == usual.action || (o.key == usual.key && !o.ctrl && !o.shift); }))
					continue;
				b.push_back(usual);
				added = true;
			}
			if (added) {
				std::string nt;
				for (auto& o : b)
					nt += (nt.empty() ? "" : ";") + keyText(o) + "=" + o.action;
				writePlayerSetting("shortcuts", nt);
			}
		}
	}
	return b;
}

// the warning if giving key/ctrl/shift to action (in place of row "except",
// or a new row) would take Ctrl+Z or Ctrl+Y while undo or redo has no other
// key; nullptr if it may
const char* reservedRefusal(const std::vector<Binding>& rows, int except, int key, bool ctrl, bool shift, const std::string& action) {
	if (!ctrl || shift)
		return nullptr;
	for (auto& r : kReserved) {
		if (key != r.key || action == r.action)
			continue;
		bool elsewhere = false;
		for (int j = 0; j < (int)rows.size(); j++)
			if (j != except && rows[j].action == r.action && rows[j].key >= 0 && !(rows[j].key == r.key && rows[j].ctrl && !rows[j].shift))
				elsewhere = true;
		if (!elsewhere)
			return r.warning;
	}
	return nullptr;
}

void saveBindings() {
	std::string t;
	for (auto& b : bindings())
		if (b.key >= 0)
			t += (t.empty() ? "" : ";") + keyText(b) + "=" + b.action;
	writePlayerSetting("shortcuts", t.empty() ? "none" : t);
}

// "REASSIGN UNDO CHANGE" (or REDO), in red in a row's Action column for three
// seconds after Ctrl+Z (or Ctrl+Y) was refused there
int s_reservedRow = -1;
const char* s_reservedText = nullptr;
double s_reservedUntil = 0;

} // namespace

bool ShortcutAllowed(int key, bool ctrl, bool shift) {
	if (!keyByCode(key))
		return false;
	// a letter or number alone, or with Shift, is the hand's speech
	if (letterOrNumber(key) && !ctrl)
		return false;
	(void)shift;
	return true;
}

// (Preferences closed, or another tab opened, while a row waited for its key:
// it waits no more. It went on waiting before, and no shortcut, W, A, S or D,
// or typing did anything until the tab was opened again; found 2026-12-31,
// after late's "i don't seem able to define new keys at all")
bool CapturingShortcut() {
	if (s_capturing >= 0 && ImGui::GetFrameCount() > s_keysDrawn + 2) {
		auto& rows = bindings();
		if (s_capturing < (int)rows.size() && rows[s_capturing].key < 0)
			rows.erase(rows.begin() + s_capturing);
		s_capturing = s_noteRow = -1;
		s_keysNote.clear();
	}
	return s_capturing >= 0;
}

bool RunShortcut(int key, bool ctrl, bool shift) {
	if (CapturingShortcut())
		return true; // (the key is being chosen in Preferences: nothing else)
	if (!ShortcutAllowed(key, ctrl, shift))
		return false;
	if (BreedBuilderHasKey(key, ctrl))
		return true; // (its Undo and Redo, not the hand's)
	// Space while the hand types a speech bubble is a space in the speech
	if (key == OPENC2E_KEY_SPACE && !ctrl && !shift && world.focusagent)
		return false;
	for (auto& b : bindings())
		if (b.key == key && b.ctrl == ctrl && b.shift == shift)
			if (const ActionDef* a = actionById(b.action)) {
				a->run();
				return true;
			}
	return false;
}

std::string ShortcutText(const char* action) {
	for (auto& b : bindings())
		if (b.action == action && b.key >= 0)
			return keyText(b);
	return "";
}

// shortcuts while a window has the keyboard (the engine gets no keys then):
// not Space (it presses buttons in windows); while a box is typed in, only
// the function keys (F1 opened Help from a box before)
static void ShortcutsInWindows() {
	ImGuiIO& io = ImGui::GetIO();
	if (CapturingShortcut() || !io.WantCaptureKeyboard)
		return;
	for (auto& b : bindings()) {
		const KeyDef* k = keyByCode(b.key);
		if (!k || b.key == OPENC2E_KEY_SPACE || BreedBuilderHasKey(b.key, b.ctrl))
			continue;
		if (io.WantTextInput && !(b.key >= OPENC2E_KEY_F1 && b.key <= OPENC2E_KEY_F12))
			continue;
		if (io.KeyCtrl == b.ctrl && io.KeyShift == b.shift && ImGui::IsKeyPressed(k->imkey, false))
			if (const ActionDef* a = actionById(b.action)) {
				a->run();
				return;
			}
	}
}

// the mouse wheel's actions, saved as "mousewheel" = four numbers (none,
// Shift, Ctrl, Alt), each a WheelAction
static const char* const kWheelMods[] = {"The wheel", "Shift + wheel", "Ctrl + wheel", "Alt + wheel"};
static const char* const kWheelActions[] = {"Scrolls up and down", "Scrolls sideways", "Zooms in and out", "Does nothing"};
static const WheelAction kUsualWheel[4] = {WHEEL_UPDOWN, WHEEL_SIDEWAYS, WHEEL_ZOOM, WHEEL_SIDEWAYS};
static WheelAction* wheelActions() {
	static WheelAction w[4];
	static bool loaded = false;
	static std::filesystem::path loadedFor; // (each world's own, as the keys)
	if (!loaded || loadedFor != engine.currentworlddir) {
		loaded = true;
		loadedFor = engine.currentworlddir;
		std::copy(kUsualWheel, kUsualWheel + 4, w);
		std::string t = readPlayerSetting("mousewheel");
		int v[4];
		if (sscanf(t.c_str(), "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]) == 4)
			for (int i = 0; i < 4; i++)
				if (v[i] >= WHEEL_UPDOWN && v[i] <= WHEEL_NOTHING)
					w[i] = (WheelAction)v[i];
	}
	return w;
}

WheelAction WheelActionFor(int mod) {
	return mod >= 0 && mod < 4 ? wheelActions()[mod] : WHEEL_NOTHING;
}

// the places of the choices under the keys: past the longest name before them
// (130 at least), and as wide as the longest choice (or `width`)
static float choiceAt(std::span<const char* const> names) {
	float x = 130;
	for (const char* n : names)
		x = std::max(x, ImGui::GetCursorStartPos().x + ImGui::CalcTextSize(n).x + ImGui::GetStyle().ItemSpacing.x);
	return std::ceil(x);
}

static float choiceWidth(float width, std::span<const char* const> choices) {
	for (const char* c : choices)
		width = std::max(width, ImGui::CalcTextSize(c).x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetFrameHeight());
	return std::ceil(width);
}

static void DrawWheelPreferences() {
	ImGui::SeparatorText("Mouse wheel");
	WheelAction* w = wheelActions();
	bool changed = false;
	for (int m = 0; m < 4; m++) {
		ImGui::PushID(m);
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(kWheelMods[m]);
		ImGui::SameLine(choiceAt(kWheelMods));
		ImGui::SetNextItemWidth(choiceWidth(200, kWheelActions));
		if (ImGui::BeginCombo("##wheel", kWheelActions[w[m]])) {
			for (int a = WHEEL_UPDOWN; a <= WHEEL_NOTHING; a++)
				if (ImGui::Selectable(kWheelActions[a], w[m] == a))
					w[m] = (WheelAction)a, changed = true;
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("A touchpad's two-finger swipe and a tilting wheel move the view as they are moved, whatever is chosen here.");
		ImGui::PopID();
	}
	if (ImGui::Button("Back to the usual wheel")) {
		std::copy(kUsualWheel, kUsualWheel + 4, w);
		changed = true;
	}
	if (changed)
		writePlayerSetting("mousewheel", fmt::format("{},{},{},{}", (int)w[0], (int)w[1], (int)w[2], (int)w[3]));
}

// W, A, S and D move the view as well as the arrow keys (late, 2026-12-29),
// "keys-wasd" 1; off as it comes, since a letter alone is the hand's speech
bool WasdMovesView() {
	return readPlayerSetting("keys-wasd") == "1";
}

static void DrawViewKeysPreferences() {
	ImGui::SeparatorText("Moving the view");
	static const char* const names[] = {"The arrow keys", "W, A, S, D, and the arrow keys"};
	const int now = WasdMovesView() ? 1 : 0;
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Moved by");
	ImGui::SameLine(choiceAt({{"Moved by"}}));
	ImGui::SetNextItemWidth(choiceWidth(240, names));
	if (ImGui::BeginCombo("##viewkeys", names[now])) {
		for (int k = 0; k < 2; k++)
			if (ImGui::Selectable(names[k], now == k) && k != now)
				writePlayerSetting("keys-wasd", k ? "1" : "");
		ImGui::EndCombo();
	}
	if (now)
		ImGui::TextWrapped("To say something that starts with W, A, S, or D, press Return first. Any other letter still starts speech by itself.");
}

static void DrawKeysPreferences() {
	auto& rows = bindings();
	const auto& acts = actionDefs();
	s_keysDrawn = ImGui::GetFrameCount();
	static int toRow = 0; // (frames left of scrolling to the row with something to say)
	bool pressed = false; // (a key that can be one was)
	// choosing a key: the next key pressed (Esc: keep the old one)
	if (s_capturing >= (int)rows.size())
		s_capturing = -1;
	if (s_capturing >= 0) {
		ImGuiIO& io = ImGui::GetIO();
		Binding& r = rows[s_capturing];
		if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
			if (r.key < 0)
				rows.erase(rows.begin() + s_capturing);
			s_capturing = -1;
			s_keysNote.clear();
		} else {
			for (auto& k : keyDefs()) {
				if (!ImGui::IsKeyPressed(k.imkey, false))
					continue;
				pressed = true;
				s_noteRow = s_capturing;
				toRow = 3;
				if (!ShortcutAllowed(k.code, io.KeyCtrl, io.KeyShift)) {
					s_keysNote = fmt::format("{} on its own is for the hand's speech: hold Ctrl with it.", k.name);
					break;
				}
				Binding nb = r;
				nb.key = k.code, nb.ctrl = io.KeyCtrl, nb.shift = io.KeyShift;
				s_keysNote.clear();
				// (the row keeps waiting for another key)
				if (const char* no = reservedRefusal(rows, s_capturing, nb.key, nb.ctrl, nb.shift, nb.action)) {
					s_reservedRow = s_capturing, s_reservedText = no, s_reservedUntil = ImGui::GetTime() + 3.0;
					break;
				}
				for (size_t j = 0; j < rows.size(); j++)
					if ((int)j != s_capturing && rows[j].key == nb.key && rows[j].ctrl == nb.ctrl && rows[j].shift == nb.shift) {
						const ActionDef* was = actionById(rows[j].action);
						s_keysNote = fmt::format("{} was {}; it now does {}.", keyText(nb), was ? was->name : "?", actionById(nb.action)->name);
						rows.erase(rows.begin() + j);
						if ((int)j < s_capturing)
							s_capturing--;
						break;
					}
				rows[s_capturing] = nb;
				s_noteRow = s_capturing;
				s_capturing = -1;
				saveBindings();
				break;
			}
			// any other key (a comma, an arrow, the number pad): said, not
			// passed over in silence
			for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_GamepadStart && !pressed; k++) {
				if ((k >= ImGuiKey_LeftCtrl && k <= ImGuiKey_RightSuper) || !ImGui::IsKeyPressed((ImGuiKey)k, false))
					continue;
				s_noteRow = s_capturing;
				toRow = 3;
				s_keysNote = "That key can't be a shortcut. Choose a letter or number with Ctrl, or a function key.";
				break;
			}
		}
	}
	ImGui::TextWrapped("Each key does the action beside it. Click a key to press a new one; click an action to choose another.");
	const ImVec4 noteColour(1.0f, 0.8f, 0.3f, 1.0f);
	if (!s_keysNote.empty() && (s_noteRow < 0 || s_noteRow >= (int)rows.size())) {
		ImGui::PushStyleColor(ImGuiCol_Text, noteColour);
		ImGui::TextWrapped("%s", s_keysNote.c_str());
		ImGui::PopStyleColor();
	}
	// (all of it: the tab itself scrolls, 2026-12-30)
	if (ImGui::BeginTable("keys", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit)) {
		const float key = std::max(120.0f, ImGui::CalcTextSize("Press a key...").x + ImGui::GetStyle().FramePadding.x * 2);
		ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, key);
		// (as wide as the longest action, if there is room for it)
		float action = 270;
		const float most = ImGui::GetContentRegionAvail().x - key - 22 - ImGui::GetStyle().CellPadding.x * 6 - 2;
		for (const auto& a : acts)
			action = std::max(action, ImGui::CalcTextSize(fmt::format("{}: {}", a.group, a.name).c_str()).x + ImGui::GetStyle().FramePadding.x * 2);
		ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, std::floor(std::max(270.0f, std::min(action, most))));
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 22);
		ImGui::TableHeadersRow();
		int remove = -1;
		static int choosing = -1;
		static char search[64] = "";
		for (int i = 0; i < (int)rows.size(); i++) {
			Binding& r = rows[i];
			ImGui::PushID(i);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			if (s_capturing == i) {
				ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
				ImGui::Button("Press a key...", ImVec2(-FLT_MIN, 0));
				ImGui::PopStyleColor();
			} else if (ImGui::Button(keyText(r).c_str(), ImVec2(-FLT_MIN, 0))) {
				s_capturing = i;
				toRow = 3;
				s_noteRow = -1;
				s_keysNote.clear();
			}
			ImGui::TableNextColumn();
			const ActionDef* ad = actionById(r.action);
			std::string label = ad ? fmt::format("{}: {}", ad->group, ad->name) : r.action;
			// (developer aid: OPENC2E_KEYS_CHOOSE=row opens that row's chooser,
			// for OPENC2E_KEYS_SHOT)
			static int aidFrames = 0;
			bool aidOpen = false;
			if (i == 0)
				aidFrames++;
			if (const char* c = devenv("OPENC2E_KEYS_CHOOSE"))
				aidOpen = aidFrames == 5 && atoi(c) == i;
			bool warned = s_reservedRow == i && s_reservedText && ImGui::GetTime() < s_reservedUntil;
			if (warned) {
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.25f, 0.2f, 1.0f));
				ImGui::Button(s_reservedText, ImVec2(-FLT_MIN, 0));
				ImGui::PopStyleColor();
			} else if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0)) || aidOpen) {
				choosing = i;
				search[0] = 0;
				ImGui::OpenPopup("Choose an action");
			}
			// (the chooser opens under the action it changes, and is short:
			// owner, "way less tall")
			ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y), ImGuiCond_Appearing);
			if (choosing == i && ImGui::BeginPopup("Choose an action")) {
				ImGui::SetNextItemWidth(300);
				if (ImGui::IsWindowAppearing())
					ImGui::SetKeyboardFocusHere();
				ImGui::InputTextWithHint("##search", "Search the actions...", search, sizeof(search));
				const std::string q = UiLanguage::forSearch(search);
				if (ImGui::BeginChild("actions", ImVec2(300, ImGui::GetTextLineHeightWithSpacing() * 8.5f))) {
					const char* group = "";
					for (int a = 0; a < (int)acts.size(); a++) {
						const std::string ln = UiLanguage::searched(acts[a].name);
						if (!q.empty() && ln.find(q) == std::string::npos)
							continue;
						if (strcmp(group, acts[a].group) != 0) {
							group = acts[a].group;
							ImGui::TextDisabled("%s", group);
						}
						// the keys it already has, beside it
						std::string has;
						for (auto& o : rows)
							if (o.action == acts[a].id && o.key >= 0)
								has += (has.empty() ? "" : ", ") + keyText(o);
						ImGui::PushID(a);
						if (ImGui::Selectable(fmt::format("  {}", acts[a].name).c_str(), r.action == acts[a].id, 0, ImVec2(200, 0))) {
							if (const char* no = reservedRefusal(rows, i, r.key, r.ctrl, r.shift, acts[a].id)) {
								s_reservedRow = i, s_reservedText = no, s_reservedUntil = ImGui::GetTime() + 3.0;
							} else {
								r.action = acts[a].id;
								saveBindings();
							}
							choosing = -1;
							ImGui::CloseCurrentPopup();
						}
						if (!has.empty()) {
							ImGui::SameLine(215);
							ImGui::TextDisabled("%s", has.c_str());
						}
						ImGui::PopID();
					}
				}
				ImGui::EndChild();
				ImGui::EndPopup();
			}
			// what it waits for, or why a key was not taken, or which it was
			// taken from: in the row itself (it was under the list, out of
			// sight with more than a few rows, so a refused key looked as if
			// nothing had happened; 2026-12-31)
			ImGui::PushStyleColor(ImGuiCol_Text, noteColour);
			const bool note = s_noteRow == i && !s_keysNote.empty();
			if (note)
				ImGui::TextWrapped("%s", s_keysNote.c_str());
			else if (s_capturing == i)
				ImGui::TextWrapped("Press the new key (Esc: keep the old one).");
			ImGui::PopStyleColor();
			// (all of it in sight, also in the last row)
			if ((note || s_capturing == i) && toRow > 0) {
				ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
				toRow--;
			}
			ImGui::TableNextColumn();
			if (ImGui::SmallButton("x"))
				remove = i;
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Remove this shortcut");
			ImGui::PopID();
		}
		if (remove >= 0) {
			rows.erase(rows.begin() + remove);
			s_noteRow = -1;
			s_keysNote.clear();
			if (s_capturing == remove)
				s_capturing = -1;
			else if (s_capturing > remove)
				s_capturing--;
			saveBindings();
		}
		ImGui::EndTable();
	}
	if (ImGui::Button("Add a shortcut")) {
		// the first action with no key yet
		std::string id = acts[0].id;
		for (auto& a : acts) {
			bool used = false;
			for (auto& r : rows)
				used |= r.action == a.id;
			if (!used) {
				id = a.id;
				break;
			}
		}
		rows.push_back({-1, false, false, id});
		s_capturing = (int)rows.size() - 1;
		s_noteRow = -1;
		s_keysNote.clear();
		toRow = 3;
	}
	ImGui::SameLine();
	if (ImGui::Button("Back to the usual keys")) {
		rows = kUsualKeys;
		s_capturing = -1;
		s_keysNote.clear();
		saveBindings();
		writePlayerSetting("keys-wasd", "");
	}
	DrawViewKeysPreferences();
	DrawWheelPreferences();
	// developer aid: OPENC2E_KEYS_SHOT=file.bmp takes a picture of this tab
	// after 40 frames (OPENC2E_OPEN_KITS=prefs:Keys opens it)
	if (const char* shot = devenv("OPENC2E_KEYS_SHOT")) {
		static int frames = 0;
		if (++frames == 40)
			get_backend()->requestScreenshot(shot);
	}
}

static void DrawPreferences() {
	// developer aid: OPENC2E_OPEN_KITS="prefs" (or "prefs:Words") opens it at a section
	static const char* testOpen = devenv("OPENC2E_OPEN_KITS") ? strstr(devenv("OPENC2E_OPEN_KITS"), "prefs") : nullptr;
	static std::string testTab;
	if (testOpen && world.worldtickcount > 5) {
		s_prefs_open = true;
		if (testOpen[5] == ':') {
			testTab = testOpen + 6;
			testTab = testTab.substr(0, testTab.find(','));
		}
		testOpen = nullptr;
	}
	if (!s_prefs_open)
		return;
	// each section sizes the window to what it holds (owner, 2026-11-23: no
	// unused space), up to a height past which it scrolls (owner, 2026-12-30);
	// Words, a long list that scrolls by itself, is tall and can be resized
	static std::string shownTab;
	bool words = shownTab == "Words";
	static bool wasWords = false;
	// (no narrower than its row of tabs)
	static const char* const tabNames[] = {"World", "Creatures", "Words", "Display", "Sound", "Status Bar", "Keys", "Files", "Updates"};
	const ImGuiStyle& st = ImGui::GetStyle();
	float tabsW = st.WindowPadding.x * 2;
	for (const char* n : tabNames)
		tabsW += ImGui::CalcTextSize(n).x + st.FramePadding.x * 2 + 1 + st.ItemInnerSpacing.x;
	if (words) {
		if (!wasWords)
			ImGui::SetNextWindowSize(ImVec2(std::max(tabsW, 430.0f), std::min(420.0f, ImGui::GetMainViewport()->WorkSize.y * 0.8f)));
		ImGui::SetNextWindowSizeConstraints(ImVec2(std::max(tabsW, 400.0f), 300), ImVec2(FLT_MAX, FLT_MAX));
	} else {
		ImGui::SetNextWindowSizeConstraints(ImVec2(tabsW, 0), ImVec2(FLT_MAX, FLT_MAX));
	}
	wasWords = words;
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | (words ? 0 : ImGuiWindowFlags_AlwaysAutoResize);
	if (!ImGui::Begin("Preferences", &s_prefs_open, flags)) {
		ImGui::End();
		return;
	}
	static float belowTabs = 0; // how tall the part under the tabs is
	auto tab = [&](const char* name) {
		ImGuiTabItemFlags f = testTab == name ? ImGuiTabItemFlags_SetSelected : 0;
		bool open = ImGui::BeginTabItem(name, nullptr, f);
		if (open && testTab == name)
			testTab.clear();
		if (open)
			shownTab = name;
		return open;
	};
	// a tab's scrolling part: as tall as what it holds, up to this
	auto scroll = [&](const char* name) {
		const float most = std::min(ImGui::GetFrameHeightWithSpacing() * 13, ImGui::GetMainViewport()->WorkSize.y * 0.45f);
		ImGui::SetNextWindowSizeConstraints(ImVec2(tabsW - st.WindowPadding.x * 2, 0), ImVec2(FLT_MAX, most));
		ImGui::BeginChild(name, ImVec2(0, 0), ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY);
	};
	if (ImGui::BeginTabBar("prefs")) {
		if (tab("World")) {
			scroll("World");
			if (FoldingSeparator("Saving")) {
				int cur = autosaveMinutes();
				std::string shown = cur == 0 ? "Only when quitting" : fmt::format("Every {} minute{}", cur, cur == 1 ? "" : "s");
				ImGui::SetNextItemWidth(220);
				if (ImGui::BeginCombo("Autosave", shown.c_str())) {
					for (int m : {1, 5, 10, 15, 30})
						if (ImGui::Selectable(fmt::format("Every {} minute{}", m, m == 1 ? "" : "s").c_str(), cur == m))
							setAutosaveMinutes(m);
					if (ImGui::Selectable("Only when quitting", cur == 0))
						setAutosaveMinutes(0);
					ImGui::EndCombo();
				}
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("How often the world saves itself (it always saves when you quit).");
				if (!engine.currentworlddir.empty()) {
					bool atlaunch = DefaultWorld() == engine.currentworld;
					if (ImGui::Checkbox(fmt::format("Open {} at launch", engine.currentworld).c_str(), &atlaunch))
						SetDefaultWorld(atlaunch ? engine.currentworld : "");
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Starts in this world, without asking which (also in the world chooser)");
				}
			}
			// lightning (creatures/Lightning.h; owner, 2026-11-26)
			if (FoldingSeparator("Weather")) {
				// Zeetures' own weather (Weather.h; owner, 2026-11-27: on by
				// default, a tick box to have it off)
				{
					bool newWeather = Weather::on();
					if (ImGui::Checkbox("Zeetures weather", &newWeather))
						Weather::setOn(newWeather);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Weather that changes with the seasons: clear skies, showers, thunderstorms, torrential rain, fog, snow,\na heatwave, or a wind storm, with its own clouds, rain, and lightning. Unticked, Creatures 2's own clouds,\nrain, and storms come back. See Help > Time, seasons, and weather.");
					if (newWeather) {
						ImGui::SetNextItemWidth(190);
						const int now = (int)Weather::spell();
						std::string shown = Weather::spellName(now);
						if (now == Weather::THUNDERSTORM && Weather::hail())
							shown += " (with hail)";
						if (ImGui::BeginCombo("Weather now", shown.c_str())) {
							for (int s = 0; s < Weather::SPELL_COUNT; s++)
								if (ImGui::Selectable(Weather::spellName(s), s == now))
									Weather::setSpell((Weather::Spell)s);
							ImGui::EndCombo();
						}
						if (ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("The weather now; choose another to have it at once. Each lasts about a day,\nthen the season chooses the next.");
					}
				}
				// (Climate.h; 2027-01-02: on by default, a tick box to have it off)
				{
					bool slow = Climate::on();
					if (ImGui::Checkbox("The climate changes over the years", &slow))
						Climate::setOn(slow);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, Albia has warm ages and cold ages, each years long, with mild times between them.\nCreatures inherit how warm they like it, and those whom the times suit have more young,\nso a population may change over the generations. Nobody dies of it.\nFor this world. See Help > The climate, and the Ecology Kit's Generations page.");
					if (slow) {
						ImGui::SetNextItemWidth(190);
						if (ImGui::BeginCombo("Climate now", Climate::ageName(Climate::age()))) {
							for (int a = 0; a < Climate::AGES; a++)
								if (ImGui::Selectable(Climate::ageName(a), a == Climate::age()) && a != Climate::age())
									Climate::begin((Climate::Age)a);
							ImGui::EndCombo();
						}
						if (ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("The age now; choose another to have it begin. It takes a year to come on in full.");
					}
				}
				{
					bool strange = Lightning::strange();
					if (ImGui::Checkbox("Lightning has strange effects", &strange))
						Lightning::setStrange(strange);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("A creature struck by lightning always feels the jolt. Ticked, a strike may now and then leave them changed,\nor give them a gift; and a body struck just after death may not stay dead. See Help > Time, seasons, and weather.");
				}
				// (owner, 2026-12-13: on by default, a tick box to have them off)
				{
					bool lights = SkyTint::lightsOn();
					if (ImGui::Checkbox("Lights after dark", &lights))
						SkyTint::setLightsOn(lights);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, some things give light of their own at dusk and night: glow bugs, braziers, the lab's lamps,\nthe volcano's flame, teleporters as they beam, jellyfish, mushrooms, and a creature left glowing by lightning.\nFor this world. See Help > Time, seasons, and weather.");
				}
			}
			// illness and organs (creatures/Disease.h; owner, 2026-11-26)
			if (FoldingSeparator("Illness")) {
				{
					bool harm = Disease::organHarm();
					if (ImGui::Checkbox("Illness can damage organs, as in Creatures 2", &harm))
						Disease::setOrganHarm(harm);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, an ill creature's organs wear down while they are ill, as their genes ask, at the original game's pace,\nand stay worn after. A long or severe illness, or two at once, can kill them. Unticked, illness only makes creatures feel ill.\nFor this world. See Help > Illness and medicine.");
					if (harm) {
						ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420);
						ImGui::TextColored(ImVec4(0.9f, 0.45f, 0.3f, 1.0f), "Creatures can now die of illness. Untick to go back to illness without lasting harm.");
						ImGui::PopTextWrapPos();
					}
				}
			}
			// fixed objects the hand may move (HandMovable.h; owner, 2026-12-05)
			if (FoldingSeparator("Objects")) {
				{
					bool movable = HandMovable::on();
					if (ImGui::Checkbox("Make all stationary objects movable", &movable))
						HandMovable::setOn(movable);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, the hand can pick up and put down machines, dispensers, the computers, the incubators, and other\nthings fixed in place (right click), and creatures still cannot carry them off. Vehicles, lifts, callers,\nteleporters, plants, and scenery stay put. Unticked, what was moved stays where it is. For this world.\nSee Help > The hand.");
					// everything moved back to its place (owner, 2026-12-06: "a
					// reset button next to the movable object option")
					ImGui::SameLine();
					const int moved = HandMovable::movedCount();
					const bool held = HandMovable::holding();
					ImGui::BeginDisabled(moved == 0 || held);
					if (ImGui::Button("Put All Back"))
						ImGui::OpenPopup("Put all back?");
					ImGui::EndDisabled();
					if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
						ImGuiUtils::SetTooltip(held ? "Put down what the hand is holding first." : moved == 0 ? "Nothing has been moved in this world." : "Every object the hand has moved in this world goes back to its own place.");
					if (ImGui::BeginPopupModal("Put all back?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
						ImGui::Text("Put the %d object%s the hand has moved back where %s?", moved, moved == 1 ? "" : "s", moved == 1 ? "it was" : "they were");
						{
							std::string k = ShortcutText("undoobj");
							ImGui::TextDisabled("%s", k.empty() ? "Undo object change brings them back." : fmt::format("{} (Undo object change) brings them back.", k).c_str());
						}
						ImGui::Spacing();
						if (ImGui::Button("Put All Back")) {
							HandMovable::putAllBack();
							ImGui::CloseCurrentPopup();
						}
						ImGui::SameLine();
						if (ImGui::Button("Cancel"))
							ImGui::CloseCurrentPopup();
						ImGui::EndPopup();
					}
				}
			}
			if (FoldingSeparator("Creatures in this world")) {
				// fertility by kind (owner, 2026-12-17; one "All creatures
				// fertile" until then)
				{
					ImGui::TextUnformatted("Fertile:");
					static const char* kinds[] = {"Norns", "Grendels", "Ettins"};
					for (int k = 0; k < 3; k++) {
						ImGui::SameLine(0, 12);
						ImGui::Checkbox(kinds[k], &world.fertileKinds[k]);
						if (ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("Unticked, no %s conceives or fathers young, except those set fertile in the Breeder's Kit.\nA creature's own setting there always wins.%s", k == 0 ? "norn" : k == 1 ? "grendel" : "ettin", k == 0 ? "\n(Geats, a fourth kind few packs use, follow norns.)" : "");
					}
				}
				// (Interbreeding.h; Bunni's request, owner, 2026-12-24)
				{
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Species that interbreed:");
					ImGui::SameLine(0, 12);
					ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13);
					const int which = Interbreeding::current();
					if (ImGui::BeginCombo("##interbreeding", Interbreeding::settingName(which))) {
						for (int i = 0; i < Interbreeding::SETTING_COUNT; i++)
							if (ImGui::Selectable(Interbreeding::settingName(i), which == i))
								Interbreeding::setCurrent(i);
						ImGui::EndCombo();
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Which species may have young together. None, as in Creatures 2: each species only with its own.\nA baby of two species has genes and body parts from both parents, and counts as either one's species.\nBoth species must also be ticked under Fertile, and the two creatures must like each other well enough.\nFor this world.");
				}
				// (owner, 2026-12-13; on by default since 2026-12-18)
				{
					bool wet = eggsInWater();
					if (ImGui::Checkbox("Eggs grow and hatch in water", &wet))
						setEggsInWater(wet);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, a norn egg lying in water grows and hatches where it lies, and the baby must find their way out of the water.\nUnticked, it waits for dry land before it grows, as in Creatures 2. For this world.");
				}
				// (Nursing.h; owner, 2026-12-19: on by default, and Kai-type babies
				// always nurse)
				// (a box each, as Fertile has, all unticked by default: owner,
				// 2026-12-19)
				{
					ImGui::TextUnformatted("Nursing:");
					static const char* kinds[] = {"Norns", "Grendels", "Ettins"};
					for (int k = 0; k < 3; k++) {
						ImGui::SameLine(0, 12);
						bool nurse = Nursing::kindNurses(k);
						if (ImGui::Checkbox(fmt::format("{}##nursing", kinds[k]).c_str(), &nurse))
							Nursing::setKindNurses(k, nurse);
						if (ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("Ticked, %s mothers nurse their own babies, and %s fathers nurse babies whose mother is not around.\nUnticked, only %s babies whose genes need milk, such as Kai Norns, are nursed; the others live on solid food\nand the Baby's Milk vendor, as in Creatures 2. For this world. See Help > Breeding and eggs.%s",
								k == 0 ? "norn" : k == 1 ? "grendel" : "ettin", k == 0 ? "norn" : k == 1 ? "grendel" : "ettin", k == 0 ? "norn" : k == 1 ? "grendel" : "ettin",
								k == 0 ? "\n(Geats, a fourth kind few packs use, follow norns.)" : "");
					}
				}
				// (Collective.h; owner, 2026-12-23: only for a world that has met
				// a breed that assimilates, such as Borg Norns)
				if (Collective::known()) {
					ImGui::TextUnformatted("The collective assimilates:");
					static const char* kinds[] = {"Norns", "Grendels", "Ettins"};
					for (int k = 0; k < 3; k++) {
						ImGui::SameLine(0, 12);
						bool takes = Collective::takesKind(k);
						if (ImGui::Checkbox(fmt::format("{}##collective", kinds[k]).c_str(), &takes))
							Collective::setTakesKind(k, takes);
						if (ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("Ticked, a blow from one of the collective (Borg Norns, and any creature with their genes) turns %s into one of them.\nUnticked, it is only a blow. For this world. See Help > Breeds, objects, and genomes.", k == 0 ? "a norn" : k == 1 ? "a grendel" : "an ettin");
					}
				}
				// (NewVerbs.h; owner, 2026-12-23: on by default)
				{
					bool swim = NewVerbs::swimming();
					if (ImGui::Checkbox("Creatures can swim", &swim))
						NewVerbs::setSwimming(swim);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, creatures swim in deep water, and learn to do it well, and the verb computer teaches \"swim\".\nUnticked, they sink and walk along the bottom while their breath lasts, as in Creatures 2. Breeds born to the water swim all the same.\nFor this world. See Help > What creatures need.");
				}
				// (HandHolding.h; owner, 2026-12-28)
				{
					bool hold = HandHolding::creaturesDo();
					if (ImGui::Checkbox("Creatures hold hands", &hold))
						HandHolding::setCreaturesDo(hold);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, creatures on their way somewhere may take another by the hand and bring them along: parents their young, and friends and mates each other.\nFor this world. See Help > Relationships.");
				}
				// (Dancing.h; owner, 2027-01-01)
				{
					bool dance = Dancing::on();
					if (ImGui::Checkbox("Creatures dance", &dance))
						Dancing::setOn(dance);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, creatures dance: to music, with others, at good news, in the rain, or when you say \"dance\".\nFor this world. See Help > Dancing.");
				}
				// (Quirks.h; 2026-12-30: on by default)
				{
					bool quirks = Quirks::on();
					if (ImGui::Checkbox("Creatures have quirks", &quirks))
						Quirks::setOn(quirks);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, creatures have small ways of their own: one is mad about balls, one hates getting wet, one tidies the toys away.\nSome are born to them, some have them by chance, and some learn them from what they live through.\nUnticked, nobody acts on theirs, but they stay in the genes and are passed on. For this world. See Help > Quirks.");
				}
				// (CoatEffects.h; owner, 2026-12-31: on by default)
				{
					bool coats = CoatEffects::on();
					if (ImGui::Checkbox("Coats have gifts and drawbacks", &coats))
						CoatEffects::setOn(coats);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, a coat is more than a colour: albinos get sore in strong sun and learn to find shade, melanistic creatures shake off illness, and speckled ones are hard to spot among plants.\nAll of it is mild, and nobody dies of their coat. Unticked, coats are only colours. For this world. See Help > Breeding and eggs.");
				}
				// (Experiments.h; owner, 2026-12-31: only once a world has earned it,
				// and on by default)
				if (Experiments::everEarned()) {
					bool lab = Experiments::activeEverywhere();
					if (ImGui::Checkbox("Cryolab active in every world", &lab))
						Experiments::setActiveEverywhere(lab);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("You have unlocked the Cryolab. Ticked, it is active in every world, new ones too.\nUnticked, each world has to wake it for itself, as your first did. A world that has done so keeps it.\nFor every world. See Help > The Cryolab.");
				}
				// (Flight.h; owner, 2026-12-22: off by default)
				{
					bool fly = Flight::on();
					if (ImGui::Checkbox("Creatures can fly", &fly))
						Flight::setOn(fly);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, you can choose who flies, and how: one creature at a time in the Health Kit, or a whole breed in the Hatchery.\nTheir young inherit it. Nobody flies until you choose them. The verb computer teaches \"fly\".\nUnticked, nobody flies, but the genes are kept and passed on. For this world. See Help > Flying.");
				}
				// (Hopping.h; owner, 2026-12-24: off by default, as flight)
				{
					bool hop = Hopping::on();
					if (ImGui::Checkbox("Creatures can hop", &hop))
						Hopping::setOn(hop);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, you can choose who hops instead of walking, and how: one creature at a time in the Health Kit, or a whole breed in the Hatchery.\nTheir young inherit it. Nobody hops until you choose them.\nUnticked, everybody walks, but the genes are kept and passed on. For this world. See Help > Hopping.");
				}
				// (KindSounds.h; owner, 2026-12-19: the ettin tongue by default)
				{
					bool classic = KindSounds::classicEttinVoice();
					if (ImGui::Checkbox("Ettins keep their classic voice", &classic))
						KindSounds::setClassicEttinVoice(classic);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, ettins speak as in Creatures 2: the norns' syllables in a lower voice, and their speech bubbles read like norn speech.\nUnticked, they speak their own tongue of clicks, grunts, and gravelly mutters, and their bubbles spell it (\"klok-ekek-oktk!\").\nFor this world. See Help > Talking to creatures.");
				}
				int limit = populationLimit();
				bool on = limit > 0;
				if (ImGui::Checkbox("Limit the number of creatures", &on)) {
					int creatures = 0;
					for (auto& a : world.agents)
						if (a && dynamic_cast<CreatureAgent*>(a.get()) && !a->isDying())
							creatures++;
					setPopulationLimit(on ? std::max(creatures, 16) : 0);
				}
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Counts every creature: norns, grendels, and ettins.\nAt the limit, creatures stop mating, and eggs of every kind wait to hatch until there are fewer.\nOnly the first two grendels and the first two ettins still come, so that a full world is not without them.");
				if (on) {
					ImGui::SameLine();
					ImGui::TextUnformatted("at most");
					ImGui::SameLine();
					ImGui::SetNextItemWidth(110);
					int v = limit;
					if (ImGui::InputInt("##poplimit", &v, 1, 10))
						setPopulationLimit(std::clamp(v, 2, 999));
				}
				// the grendels' and ettins' personalities (Kinds.h; owner,
				// 2026-11-27: on by default; off, stock grendels and ettins)
				bool personalities = Kinds::personalities();
				if (ImGui::Checkbox("Grendel and ettin personalities", &personalities)) {
					Kinds::setPersonalities(personalities);
					RemakeC1Genome();
				}
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Ticked, grendels and ettins each have their own ways: bulbous grendels prowl by night, Boney ones roam in packs,\n"
									  "grouchy grendels are gluttons and loners, ettins hoard gadgets and carry eggs, and they breed while a mate of their kind lives.\n"
									  "Unticked, they are as the games made them: C2's own grendels and ettins, the original Boney grendels, and C1 grendels\n"
									  "on Creatures 1's own grendel genome. Grendels already alive keep their genes. See Help > Grendel and ettin personalities.");
				// how many grendels and ettins the game's own eggs keep (Kinds.h)
				for (int genus : {2, 3}) {
					int keep = Kinds::gameKeeps(genus);
					ImGui::SetNextItemWidth(110);
					if (ImGui::InputInt(genus == 2 ? "Grendels the game hatches at a time" : "Ettins the game hatches at a time", &keep, 1, 1))
						Kinds::setGameKeeps(genus, keep);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip(genus == 2 ? "The grendels' egg pile hatches another egg while fewer than this many grendels live\n(grendels bred in the world count, too). 0: none from the pile. Usually 1."
													 : "The egg machine by the volcano lays an ettin egg while fewer than this many ettins live\n(ettins bred in the world count, too). 0: none from the machine. Usually 1.");
				}
			}
			// Creatures 1's world under this one (C1Layer.h): shown only once
			// it has been found in this world (owner, 2026-12-04)
			if (C1Layer::found() && FoldingSeparator(C1Layer::NAME)) {
				bool installed = !C1Layer::folder().empty();
				// (greyed while the way down opens or closes: owner, 2026-12-07)
				const bool changing = C1Layer::changing();
				ImGui::BeginDisabled(!installed || changing);
				bool open = C1Layer::wanted();
				if (ImGui::Checkbox("Open beneath the swamp", &open))
					C1Layer::setOpen(open);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
					ImGuiUtils::SetTooltip(!installed ? "Creatures 1 is not installed beside Creatures 2, so it cannot be shown."
								   : changing		  ? "The way down is still changing."
													  : "Ticked, Creatures 1's Albia lies under this world, the way down open.\nUnticked, the way down closes and it is out of sight; tick it again to open it as before. For this world.");
				// (the Grendel mother's checkbox: off for now, owner 2026-12-04,
				// "let's just disable it for now"; C1Layer::grendelMother)
				ImGui::EndDisabled();
			}
			ImGui::EndChild();
			// (always in sight, under the part that scrolls: owner, 2026-12-30)
			ImGui::SeparatorText("The game");
			bool packs = readPlayerSetting("breed-packs") != "off";
			if (ImGui::Checkbox("Recommended breed packs", &packs))
				writePlayerSetting("breed-packs", packs ? "on" : "off");
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Boney Grendels, Frog Norns V3, the C1-in-C2 Grendel, and Kai, Scorpio, Goat, and Midsummer Norns, fetched from the community archive the first time a world runs without them (from the next start)");
			// (the Creatures 2 folder is chosen in the Files tab: owner, 2026-12-19)
			ImGui::EndTabItem();
		}
		if (tab("Creatures")) {
			scroll("Creatures");
			if (FoldingSeparator("Bubbles")) {
				bool bubbles = speechBubblesShown();
				if (ImGui::Checkbox("Speech bubbles", &bubbles))
					setSpeechBubblesShown(bubbles);
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Creatures' words in bubbles (their voices go on; Bibble under Sound)");
				{
					Thoughts::Mode tm = Thoughts::mode();
					static const std::pair<Thoughts::Mode, const char*> modes[] = {{Thoughts::EVERY, "Every creature"}, {Thoughts::SELECTED, "Selected creature only"}, {Thoughts::OFF, "Off"}};
					const char* shown = modes[0].second;
					for (auto& [m, n] : modes)
						if (m == tm)
							shown = n;
					ImGui::SetNextItemWidth(190);
					if (ImGui::BeginCombo("Thought bubbles", shown)) {
						for (auto& [m, n] : modes)
							if (ImGui::Selectable(n, m == tm))
								Thoughts::setMode(m);
						ImGui::EndCombo();
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("What creatures are thinking, in pictures, when they set about something new");
				}
				// (HeadSigns.h: one box for all such signs, and one for each; owner, 2027-01-01)
				{
					bool all = HeadSigns::on();
					if (ImGui::Checkbox("Signs over creatures", &all))
						HeadSigns::setOn(all);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Small signs over creatures' heads. Unticked, none are shown.");
					ImGui::BeginDisabled(!all);
					ImGui::Indent();
					for (auto& k : HeadSigns::kinds()) {
						if (k.offered && !k.offered())
							continue;
						bool on = k.on();
						if (ImGui::Checkbox(k.label, &on))
							k.setOn(on);
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
							ImGuiUtils::SetTooltip("%s", k.tip);
					}
					ImGui::Unindent();
					ImGui::EndDisabled();
				}
			}
			if (FoldingSeparator("Creature's View")) {
				int b = EyeViewBlinking();
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted("The eye's lids:");
				if (ImGui::RadioButton("Blink, droop when sleepy, close in sleep", b == 0))
					SetEyeViewBlinking(0);
				if (ImGui::RadioButton("No blinking: only droop and close with sleep", b == 1))
					SetEyeViewBlinking(1);
				if (ImGui::RadioButton("Always open", b == 2))
					SetEyeViewBlinking(2);
				ImGui::Spacing();
				{
					static const std::tuple<EyeViewShow, const char*, const char*> shows[] = {
						{EYE_SHOW_SELF, "Show the creature, too", "The view is roughly what the creature sees, so it leaves the creature out unless this is ticked"},
						{EYE_SHOW_BUBBLES, "Show their speech and thought bubbles", "The selected creature's own bubbles, in their view (as the Bubbles settings above allow)"},
						{EYE_SHOW_NAME, "Their name in the window's title", "\"Creature's View: Alice\""},
					};
					for (auto& [what, label, tip] : shows) {
						bool on = EyeViewShows(what);
						if (ImGui::Checkbox(label, &on))
							SetEyeViewShows(what, on);
						if (ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("%s", tip);
					}
				}
				ImGui::Spacing();
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted("Size:");
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Or drag the Creature's View window's corner");
				for (auto [w, n] : {std::pair<int, const char*>{200, "Small"}, {320, "Normal"}, {480, "Large"}}) {
					ImGui::SameLine();
					if (ImGui::Button(n))
						SetEyeViewWidth(w);
				}
				// heads follow the hand (SkeletalCreature.h; owner, 2026-11-26;
				// "only when looking at it", Caitlin, 2026-12-09); a dropdown, as
				// the thought bubbles are, to keep the tab narrow (owner, 2026-12-11)
				{
					static const char* modes[] = {"Never", "Always", "Only when looking at the hand"};
					auto tip = [](int m) {
						return m == HEAD_ALWAYS ? "A creature with the hand near and in front of them looks at it, their head angled up or down, as in Creatures 2."
							   : m == HEAD_WHEN_LOOKING ? "Only a creature looking at the hand (attending to it, or waved at) turns their head to follow it."
														: "Heads keep to their own poses.";
					};
					int mode = headFollowsHand();
					ImGui::SetNextItemWidth(190);
					if (ImGui::BeginCombo("Creatures' heads follow the hand", modes[mode])) {
						for (int m : {HEAD_ALWAYS, HEAD_WHEN_LOOKING, HEAD_NEVER}) {
							if (ImGui::Selectable(modes[m], mode == m))
								setHeadFollowsHand(m);
							if (ImGui::IsItemHovered())
								ImGuiUtils::SetTooltip(tip(m));
						}
						ImGui::EndCombo();
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip(tip(mode));
				}
				// babies drawn more vivid (SkeletalCreature.h NewbornsVivid;
				// owner, 2026-12-12: an option, on by default)
				{
					bool vivid = NewbornsVivid();
					if (ImGui::Checkbox("Newborns have more vibrant colours", &vivid))
						SetNewbornsVivid(vivid);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Babies are drawn with richer colours, twice as saturated, until they grow into children.\nUntick to draw them in their breed's own colours.");
				}
				// (Pigment.h; owner, 2026-12-22: an option, on by default)
				{
					bool tinted = CreaturesTinted();
					if (ImGui::Checkbox("Creatures are tinted by their colour genes", &tinted))
						SetCreaturesTinted(tinted);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, a creature whose pigment genes differ from their kind's usual ones is drawn in the colours they ask for.\nUntick to draw every creature in their breed's own colours. The genes are inherited either way,\nand the Body tab of the Health Kit says what they would show. The colour morphs are not affected.");
				}
			}
			// the hand (PointerAgent.h HandTouchesSelectedOnly; a playtester,
			// 2026-12-10)
			if (FoldingSeparator("The hand")) {
				{
					bool only = HandTouchesSelectedOnly();
					if (ImGui::Checkbox("Tickle and slap only the selected creature", &only))
						SetHandTouchesSelectedOnly(only);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Clicking a creature that is not selected only selects it, so switching between creatures\nnever praises or punishes what they are doing. Click again to tickle or slap.\nThe hand shows its praise and punish signs only over the selected creature.");
				}
			}
			// babies' first words (CreatureSpeech.h babyWords; owner,
			// 2026-11-26: on and off, apart from the experimental language)
			if (FoldingSeparator("Talking")) {
				{
					bool on = babyWords();
					if (ImGui::Checkbox("Babies say their first words", &on))
						setBabyWords(on);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("A baby that has learned the word for what they want to say says that one word (\"food!\");\nother times they cry and babble, as babies do. Untick for babies who only cry and babble.");
					bool tries = wordAttempts();
					if (ImGui::Checkbox("Words come out a little wrong while being learned", &tries))
						setWordAttempts(tries);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("A word heard a few times comes out as its start run into the creature's own sounds (\"han-nah-do\"),\nthen nearly right (\"hanb,\" with W for R and Th for S, as in Creatures 1), then right once learned.\nUntick for words that stay in the creature's own sounds until learned.");
				}
			}
			// the language system (creatures/Language.h; owner, 2026-11-25,
			// an experimental option at first; 2026-12-12: the only way
			// creatures learn to talk, with forgetting kept as an option)
			if (FoldingSeparator("Language")) {
				{
					bool fade = Language::fading();
					if (ImGui::Checkbox("Words can be forgotten", &fade))
						Language::setFading(fade);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Words not heard for a while fade, unless heard again after a pause or slept on;\na settled word is kept for life, and a forgotten one comes back quickly.\nUntick, and nothing fades. See Help > Learning to talk.");
					bool ownWords = Language::ownWords();
					if (ImGui::Checkbox("Creatures make up words of their own", &ownWords))
						Language::setOwnWords(ownWords);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("With no word for a thing, creatures past childhood may make one up, and others take it up.\nTeach them the thing's proper word, and the made-up one fades.\nUnticked, they make up none, and those they have go unsaid.\nNames you taught them yourself always stay.");
				}
			}
			// names for new creatures (historyManager.h nextDefaultName;
			// owner, 2026-12-17: the player's own pattern and names, in
			// place of "Norn 0005"); settings of this world
			if (FoldingSeparator("Names for new creatures")) {
				if (world.history) {
					static std::filesystem::path forWorld;
					// (the name lists grow as long as the player likes: Bunni,
					// playtesting, 2026-12-18, pasting a long list)
					static char pattern[128];
					static std::string female, male;
					static int order = 0;
					auto toBuf = [](std::string v) {
						std::replace(v.begin(), v.end(), ',', '\n');
						for (size_t i = 0; i + 1 < v.size(); i++) // (", " between names)
							if (v[i] == '\n' && v[i + 1] == ' ')
								v.erase(i + 1, 1);
						return v;
					};
					auto lines = [](const char* id, std::string& text) {
						auto grow = [](ImGuiInputTextCallbackData* d) {
							if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
								auto* str = (std::string*)d->UserData;
								str->resize(d->BufTextLen);
								d->Buf = str->data();
							}
							return 0;
						};
						ImGui::InputTextMultiline(id, text.data(), text.capacity() + 1, ImVec2(170, ImGui::GetTextLineHeight() * 5), ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_WordWrap, grow, &text);
					};
					if (forWorld != engine.currentworlddir) {
						forWorld = engine.currentworlddir;
						std::snprintf(pattern, sizeof(pattern), "%s", readPlayerSetting("name-pattern").c_str());
						female = toBuf(readPlayerSetting("names-female"));
						male = toBuf(readPlayerSetting("names-male"));
						order = readPlayerSetting("names-order") == "in order" ? 1 : 0;
					}
					auto listSetting = [](const std::string& text) {
						std::string v;
						for (char c : text)
							if (c != '\r') // (pasted from Windows)
								v += c == '\n' ? ',' : c;
						return v;
					};
					static const std::pair<const char*, const char*> presets[] = {
						{"{kind} {number}", "Norn 0005 (as before)"},
						{"{breed} {number}", "Pixie 0005"},
						{"{name}", "Your own names"},
						{"{name} {mother}", "Your own name and their mother's"},
						{"{name} G{gen}", "Your own name and their generation"},
						{"{breed} {s}{gen}-{n}", "Pixie F3-5"},
						{"{season} {kind} {n}", "Spring Norn 5"},
					};
					ImGui::SetNextItemWidth(200);
					if (ImGui::BeginCombo("##namepreset", "Start from...")) {
						for (auto& [pat, label] : presets)
							if (ImGui::Selectable(label, std::string(pattern) == pat || (!*pattern && std::string(pat) == "{kind} {number}"))) {
								std::snprintf(pattern, sizeof(pattern), "%s", pat);
								writePlayerSetting("name-pattern", pattern);
							}
						ImGui::EndCombo();
					}
					ImGui::SameLine();
					ImGui::SetNextItemWidth(260);
					ImGui::InputTextWithHint("Pattern", "{kind} {number}", pattern, sizeof(pattern));
					if (ImGui::IsItemDeactivatedAfterEdit())
						writePlayerSetting("name-pattern", pattern);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("How a new creature is named when they hatch. Words in braces are filled in:\n%s", historyManager::namePatternHelp());
					const bool usesNames = std::string(pattern).find("{name}") != std::string::npos;
					if (usesNames) {
						ImGui::TextDisabled("Your names, one per line (or separated by commas):");
						ImGui::BeginGroup();
						ImGui::TextUnformatted("Female");
						lines("##namesf", female);
						if (ImGui::IsItemDeactivatedAfterEdit())
							writePlayerSetting("names-female", listSetting(female));
						ImGui::EndGroup();
						ImGui::SameLine(0, 12);
						ImGui::BeginGroup();
						ImGui::TextUnformatted("Male");
						lines("##namesm", male);
						if (ImGui::IsItemDeactivatedAfterEdit())
							writePlayerSetting("names-male", listSetting(male));
						ImGui::EndGroup();
						ImGui::SameLine(0, 12);
						ImGui::BeginGroup();
						ImGui::TextUnformatted("Order");
						if (ImGui::RadioButton("Any, at random", order == 0))
							order = 0, writePlayerSetting("names-order", "random");
						if (ImGui::RadioButton("Down the list", order == 1))
							order = 1, writePlayerSetting("names-order", "in order");
						ImGui::TextDisabled("(the least used name comes\nnext, so the list goes round;\na name taken gets II, III...)");
						ImGui::EndGroup();
					}
					// what a creature here would be called (the selected one, else any)
					{
						std::string mon;
						if (auto* c = world.selectedcreature.get())
							if (monikerData* m = KitRecordsOf(c))
								mon = m->getMonikerName();
						if (mon.empty())
							for (auto& a : KitLivingCreatures())
								if (monikerData* m = KitRecordsOf(a.get())) {
									mon = m->getMonikerName();
									break;
								}
						// (worked out again only when something changes, so a
						// random name does not flicker)
						static std::string lastKey, shown;
						const std::string key = mon + "|" + pattern + "|" + female + "|" + male + "|" + std::to_string(order);
						if (key != lastKey) {
							lastKey = key;
							shown = mon.empty() ? "" : world.history->previewName(mon, listSetting(pattern));
							if (!mon.empty()) {
								const monikerData& m = world.history->getMoniker(mon);
								shown = fmt::format("{}  (as {} would be named, were they hatching now)", shown, m.name.empty() ? mon : m.name);
							}
						}
						if (!shown.empty())
							ImGui::TextDisabled("Example: %s", shown.c_str());
					}
					ImGui::TextDisabled("Creatures already named keep their names.");
				}
			}
			if (FoldingSeparator("Science Kit")) {
				{
					bool capped = MixturesCapped();
					if (ImGui::Checkbox("A custom mixture holds 255 cc in all", &capped))
						SetMixturesCapped(capped);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Ticked, the Syringe's Custom mixtures share 255 cc between their chemicals, so the more\nchemicals in one, the less of each. Saved ones that hold more are scaled down to fit when used.\nUnticked, each chemical can have up to 255 cc. The game's own mixtures are as they always were.");
				}
			}
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (tab("Words")) {
			// (its list takes the room there is, over the buttons below)
			ImGui::BeginChild("Words", ImVec2(0, -(belowTabs > 0 ? belowTabs : ImGui::GetFrameHeightWithSpacing() * 2 + st.ItemSpacing.y)));
			DrawWordEditor();
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (tab("Display")) {
			scroll("Display");
			// the program's own text (owner, 2026-12-30; UiLanguage.h). Named
			// in English too, for whoever cannot read the language chosen.
			if (FoldingSeparator("Language##ui")) {
				{
					const std::string now = UiLanguage::current();
					std::string name = now;
					for (auto& c : UiLanguage::choices())
						if (c.code == now)
							name = c.name;
					const std::string head = UiLanguage::shown("Language");
					ImGui::SetNextItemWidth(250);
					bool open;
					{
						const ImGui::TextAsIs asIs; // (each language's name in itself)
						open = ImGui::BeginCombo((head == "Language" ? head + "###uilanguage" : head + " (Language)###uilanguage").c_str(), name.c_str());
						if (open) {
							for (auto& c : UiLanguage::choices())
								if (ImGui::Selectable(c.name.c_str(), c.code == now))
									UiLanguage::choose(c.code);
							ImGui::EndCombo();
						}
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("The language of the menus, kits, notices, and Help, in every world on this computer.\nThe words creatures learn and speak are chosen in the Words tab.");
					ImGui::PushTextWrapPos(0);
					ImGui::TextDisabled("%s", LanguageNote());
					ImGui::PopTextWrapPos();
				}
			}
			if (FoldingSeparator("Letters in the world")) {
				{
					// speech bubbles, the teaching computers, notices (PixelText)
					static const std::pair<PixelText::Face, const char*> faces[] = {{PixelText::PX10, "Fusion Pixel, 10 pixels"}, {PixelText::PX12, "Fusion Pixel, 12 pixels"},
						{PixelText::PX8, "Fusion Pixel, 8 pixels"}, {PixelText::ORIGINAL, "The game's own (English letters only)"}};
					PixelText::Face now = PixelText::face();
					const char* shown = faces[0].second;
					for (auto& [f, n] : faces)
						if (f == now)
							shown = n;
					ImGui::SetNextItemWidth(250);
					if (ImGui::BeginCombo("Font##worldfont", shown)) {
						for (auto& [f, n] : faces)
							if (ImGui::Selectable(n, f == now))
								PixelText::setFace(f);
						ImGui::EndCombo();
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Speech bubbles, the teaching computers' screens, and the world's notices.\nFusion Pixel has every alphabet the word lists use; the game's own font only plain English letters.");
				}
			}
			if (FoldingSeparator("Movement")) {
				if (engine.version == 2) {
					static const std::pair<int, const char*> rates[] = {{5, "5 per second (original)"}, {10, "10 per second (world pace)"}, {15, "15 per second (default)"},
						{20, "20 per second"}, {30, "30 per second"}, {60, "60 per second"}};
					const int now = SkeletalCreature::creatureFrameRate();
					std::string shown = fmt::format("{} per second", now);
					for (auto& [r, n] : rates)
						if (r == now)
							shown = n;
					const float ratesW = UiLanguage::room(190, {"10 per second (world pace)", "15 per second (default)"}, 34);
					ImGui::SetNextItemWidth(ratesW);
					if (ImGui::BeginCombo("Creature frame rate", shown.c_str())) {
						for (auto& [r, n] : rates)
							if (ImGui::Selectable(n, r == now))
								SkeletalCreature::setCreatureFrameRate(r);
						ImGui::EndCombo();
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("How often creatures move on screen: the game's own 5 poses a second, or smoothly between them.\nThe world's other objects change about 10 times a second.");
					// (owner, 2026-12-01: the weather's motion beside the creatures')
					static const std::pair<int, const char*> wrates[] = {{0, "Every frame"}, {30, "30 per second (default)"}, {20, "20 per second"},
						{15, "15 per second"}, {12, "12 per second"}, {10, "10 per second (world pace)"}};
					auto steps = [&](const char* name, int rate, void (*set)(int), const char* tip) {
						std::string rshown = fmt::format("{} per second", rate);
						for (auto& [r, n] : wrates)
							if (r == rate)
								rshown = n;
						ImGui::SetNextItemWidth(ratesW);
						if (ImGui::BeginCombo(name, rshown.c_str())) {
							for (auto& [r, n] : wrates)
								if (ImGui::Selectable(n, r == rate))
									set(r);
							ImGui::EndCombo();
						}
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
							ImGuiUtils::SetTooltip("%s", tip);
					};
					steps("Weather frame rate", Weather::frameRate(), Weather::setFrameRate,
						"How often the rain, hail, snow, dust, clouds, and the shimmer of hot air move on screen: every frame drawn,\nor in steps, held still between them, closer to how the creatures move.");
					// (owner, 2027-01-01: the same choice for the light in the water)
					ImGui::BeginDisabled(!get_backend()->effectsReady() || !PictureEffects::on(PictureEffects::WATER));
					steps("Water light frame rate", PictureEffects::frameRate(), PictureEffects::setFrameRate,
						"How often the light in the water moves on screen: every frame drawn, or in steps, held still between them,\ncloser to how the creatures move. For every world.");
					ImGui::EndDisabled();
				}
			}
			if (FoldingSeparator("Screen")) {
				PrefCheck("Smooth scrolling", s_smooth_scrolling, "smooth-scrolling", "Glide to places and creatures you choose, instead of jumping");
				{
					// how Follow moves the view (Camera.h followstyle; stream
					// feedback, 2026-11-30)
					const followstyle fs = Camera::followStyle();
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Following a creature, the view:");
					if (ImGui::RadioButton("Moves only when the creature nears the edge", fs == followedge))
						Camera::setFollowStyle(followedge);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("The view stays still while the creature moves about in it, so the rest of the world is easy to reach,\nand moves on as the creature comes near an edge. As in the first Creatures.");
					if (ImGui::RadioButton("Keeps the creature in the centre", fs == followcenter))
						Camera::setFollowStyle(followcenter);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("The view moves with every step, so the creature is always in the middle of it.");
				}
				bool scrollbars = AreC2ScrollBarsShown();
				if (ImGui::Checkbox("Scroll bars", &scrollbars)) {
					SetC2ScrollBarsShown(scrollbars);
					writeFlag("scroll-bars", scrollbars);
				}
				PrefCheck("Tooltips for objects", s_object_tips, "object-tooltips", "Name what the hand rests on: a creature, or the kind of object");
				{
					bool marks = Cues::on(); // (color-blind mode, asked for by late)
					if (ImGui::Checkbox("Colour-blind colours and marks", &marks))
						Cues::setOn(marks);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Blue and orange in place of green and red in the kits, with marks beside the colours: + and -, arrows, stripes, "
											   "broken rings, and symbols on graphs and maps. It suits every kind of colour blindness.\n"
											   "For every world. See Help > Colour-blind colours and marks.");
				}
				// (owner, 2026-12-30; it could only be turned on from the other
				// games' Debug menu, or for developers)
				PrefCheck("Rooms layer", world.showrooms, "rooms-layer",
					Cues::on() ? "Outlines the rooms the world is made of: white for the one under the hand, light blue for those joined to it, "
					"and orange for the rest. It shows where the floors and walls are, seen or not.\n"
					"Photos and the Creature's View leave it out." :
					"Outlines the rooms the world is made of: pink for the one under the hand, light blue for those joined to it, "
					"and yellow for the rest. It shows where the floors and walls are, seen or not.\n"
					"Photos and the Creature's View leave it out.");
				bool full = get_backend()->isFullscreen();
				if (ImGui::Checkbox("Full screen (F12)", &full))
					get_backend()->setFullscreen(full);
				{
					// experimental (branch kit-windows): Dear ImGui's multi-viewports
					bool own = get_backend()->uiWindows();
					if (ImGui::Checkbox("Kits in their own windows (experimental)", &own)) {
						get_backend()->setUiWindows(own);
						writeFlag("kit-windows", own);
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("Drag a kit, the Creature's View, or this window by its title bar out of the game window,\n"
										  "and it becomes a window of its own (on another monitor, say); drag it back in to return it.");
					if (own) {
						ImGui::Indent();
						if (!get_backend()->uiWindowsActive())
							ImGui::TextDisabled("Kits leave the game window once Zeetures is started again.");
						static bool remember = readFlag("kit-windows-remember", true);
						PrefCheck("Remember where kit windows were", remember, "kit-windows-remember",
							"Kits left outside the game window open there again when Zeetures starts;\n"
							"unticked, they open in the game window.\n"
							"A kit on a monitor that is no longer connected always comes back into the game window.");
						ImGui::Unindent();
					}
				}
			}
			// effects the graphics card makes (PictureEffects.h; owner, 2027-01-01)
			if (FoldingSeparator("Picture effects")) {
				{
					const bool can = get_backend()->effectsReady();
					ImGui::BeginDisabled(!can);
					auto effect = [&](const char* name, PictureEffects::Which w, const char* tip) {
						bool now = PictureEffects::on(w);
						if (ImGui::Checkbox(name, &now))
							PictureEffects::set(w, now);
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
							ImGuiUtils::SetTooltip("%s", tip);
					};
					effect("Leaves turn in autumn", PictureEffects::LEAVES,
						"The leaves of Albia turn gold, orange, and russet in the first days of autumn, stay brown through the winter,\nand grow green again in the first days of spring. Palms stay green. For every world.");
					effect("Light in the water", PictureEffects::WATER,
						"Sunlight plays over the seabed and slants down from the surface, bright near the top and fainter with depth.\nIt follows the day: rosy from the east at dawn, white at midday, amber from the west at dusk,\nand faint and silver by moonlight. Clouds hide the rays, rain patters on the surface, and wind makes the light restless.\nFor every world.");
					effect("Glow round bright things", PictureEffects::GLOW,
						"Lava, flames, and lamps spill a little of their light around them, most of all in the dark. For every world.");
					effect("Sharper when zoomed in", PictureEffects::SHARP,
						"At 150%, 200%, and 300%, the world is enlarged with crisper edges instead of a soft blur. For every world.");
					if (PictureEffects::snowMapHere())
						effect("Snow settles where it would", PictureEffects::SNOW,
							"As it snows, snow builds up on ledges, slopes, and boughs, and not under what overhangs them,\nand melts again afterwards. Unticked, it lies only along the ground. For every Creatures 2 world.");
					ImGui::EndDisabled();
					if (!can) {
						ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420);
						if (PictureEffects::gaveUp()) {
							ImGui::TextWrapped("Zeetures closed while starting these last time, so they have been left out.");
							if (ImGui::Button("Try Again Next Time"))
								PictureEffects::tryAgain();
						} else if (!PictureEffects::on(PictureEffects::LEAVES) && !PictureEffects::on(PictureEffects::WATER) && !PictureEffects::on(PictureEffects::GLOW) && !PictureEffects::on(PictureEffects::SHARP) && !(PictureEffects::snowMapHere() && PictureEffects::on(PictureEffects::SNOW))) {
							if (ImGui::Button("Turn On When Zeetures Next Starts"))
								for (auto w : {PictureEffects::LEAVES, PictureEffects::WATER, PictureEffects::GLOW, PictureEffects::SHARP, PictureEffects::SNOW})
									PictureEffects::set(w, true);
						} else
							ImGui::TextWrapped("They start with Zeetures, on graphics cards that can draw them (with Vulkan, Direct3D 12, or Metal).");
						ImGui::PopTextWrapPos();
					}
				}
			}
			if (FoldingSeparator("Toolbars")) {
				PrefCheck("Standard", s_show_standard, "toolbar-standard");
				ImGui::SameLine(0, 18);
				PrefCheck("Pointer", s_show_pointer, "toolbar-pointer");
				ImGui::SameLine(0, 18);
				PrefCheck("Applets", s_show_applets, "toolbar-applets");
				ImGui::SameLine(0, 18);
				PrefCheck("Favourites", s_show_favorites, "toolbar-favourites");
				ImGui::SameLine(0, 18);
				PrefCheck("Special", s_show_special, "toolbar-special");
				PrefCheck("Text labels under the buttons", s_text_labels, "text-labels");
			}
			// the tip of the day at launch (TipOfTheDay.h; owner, 2026-12-03)
			if (FoldingSeparator("Tips")) {
				{
					bool on = TipsAtLaunch();
					if (ImGui::Checkbox("Show a tip when Zeetures starts", &on))
						SetTipsAtLaunch(on);
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("A tip about something to try, a few seconds after a world opens.\nHelp > Tip of the Day shows one any time. For every world on this computer.");
				}
			}
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (tab("Sound")) {
			scroll("Sound");
			// each kind of sound: on or off (as File > Sound) and how loud
			struct Row {
				const char* name;
				const char* flag;
				const char* level;
				const char* tip;
			};
			static const Row rows[] = {
				{"Ambient music", "ambient-music", "volume-music", "The world's music"},
				{"World sounds", "world-sounds", "volume-world", "Machines, objects, creatures' noises: every sound but music and speech"},
				{"Bibble", "bibble", "volume-bibble", "Creatures' speech"},
			};
			// (a drag sets the level at once and saves it when let go:
			// settings.txt is written once, not every frame)
			static int levels[3];
			if (!ImGui::IsAnyItemActive())
				for (int i = 0; i < 3; i++)
					levels[i] = readVolume(rows[i].level);
			if (ImGui::BeginTable("sound", 2, ImGuiTableFlags_SizingFixedFit)) {
				for (int i = 0; i < 3; i++) {
					const Row& row = rows[i];
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					const std::string key = row.flag;
					bool on = key == "ambient-music" ? !engine.musicmanager->isMuted()
							: key == "world-sounds"  ? !soundmanager.isMuted()
													 : !soundmanager.areVoicesMutedByPlayer();
					if (ImGui::Checkbox(row.name, &on)) {
						if (key == "ambient-music") {
							engine.musicmanager->setMuted(!on);
							engine.musicmanager->setMIDIMuted(!on);
						} else if (key == "world-sounds") {
							soundmanager.setMuted(!on);
						} else {
							soundmanager.setVoicesMutedByPlayer(!on);
						}
						writeFlag(row.flag, on);
					}
					if (ImGui::IsItemHovered())
						ImGuiUtils::SetTooltip("%s", row.tip);
					ImGui::TableNextColumn();
					ImGui::BeginDisabled(!on);
					ImGui::SetNextItemWidth(200);
					if (ImGui::SliderInt(fmt::format("##{}", row.level).c_str(), &levels[i], 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
						engine.musicmanager->setPlayerVolume(levels[0] / 100.0f);
						soundmanager.setPlayerVolumes(levels[1] / 100.0f, levels[2] / 100.0f);
					}
					if (ImGui::IsItemDeactivatedAfterEdit())
						writePlayerSetting(row.level, std::to_string(levels[i]));
					ImGui::EndDisabled();
					if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
						ImGuiUtils::SetTooltip("How loud, from silent to full (also on or off under File > Sound)");
				}
				ImGui::EndTable();
			}
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (tab("Status Bar")) {
			scroll("Status Bar");
			bool statusbar = IsC2StatusBarShown();
			if (ImGui::Checkbox("Status bar", &statusbar)) {
				SetC2StatusBarShown(statusbar);
				writeFlag("status-bar", statusbar);
			}
			ImGui::SameLine();
			ImGui::TextDisabled("(unticking hides minimised kits)");
			ImGui::BeginDisabled(!statusbar);
			if (FoldingSeparator("What it shows")) {
				// by column: the left end's parts on the left, the rest on the right
				const int half = (STATUSBAR_PARTS + 1) / 2;
				for (int row = 0; row < half; row++)
					for (int col = 0; col < 2; col++) {
						int part = row + col * half;
						if (part >= STATUSBAR_PARTS)
							continue;
						if (col)
							ImGui::SameLine(170);
						bool on = StatusBarPartShown(part);
						if (ImGui::Checkbox(StatusBarPartName(part), &on))
							SetStatusBarPartShown(part, on);
						if (part == SB_KITS && ImGui::IsItemHovered())
							ImGuiUtils::SetTooltip("Hidden, a minimised kit comes back from its toolbar button, where it was and on the same page");
					}
			}
			if (FoldingSeparator("Notifications")) {
				KitAllNoticeSwitches();
				ImGui::EndDisabled();
			}
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (tab("Keys")) {
			scroll("Keys");
			DrawKeysPreferences();
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		// where everything is kept (FilesPreferences.h; owner, 2026-12-19)
		if (tab("Files")) {
			scroll("Files");
			DrawFilesPreferences();
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (tab("Updates")) {
			scroll("Updates");
			UpdaterPreferences();
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	const float tabsEnd = ImGui::GetCursorPosY();
	// (owner, 2026-12-12: new worlds can start with these preferences)
	if (!engine.currentworlddir.empty()) {
		ImGui::Separator();
		if (ImGui::Button("Use for new worlds"))
			keepSettingsForNewWorlds();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Sets current preferences and keys as default for every new world.\nBase world preferences are not changed.");
		// copy them to another world, or every other (Caitlin, playtesting,
		// 2026-12-13; owner: "sounds good")
		ImGui::SameLine();
		static std::vector<WorldEntry> s_copyWorlds;
		static std::string s_copyTo; // a world's name; "*" every other world
		static std::string s_copyNote;
		if (ImGui::Button("Copy to...")) {
			s_copyWorlds.clear();
			for (auto& w : ListWorlds())
				if (w.dir != engine.currentworlddir)
					s_copyWorlds.push_back(w);
			s_copyNote.clear();
			ImGui::OpenPopup("##copyprefs");
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Give another world, or every other world, these preferences.");
		if (ImGui::BeginPopup("##copyprefs")) {
			if (s_copyWorlds.empty())
				ImGui::TextDisabled("There are no other worlds.");
			else {
				ImGui::TextDisabled("Give these preferences to:");
				for (auto& w : s_copyWorlds)
					if (const ImGui::TextAsIs asIs; ImGui::Selectable(w.name.c_str()))
						s_copyTo = w.name;
				if (s_copyWorlds.size() > 1) {
					ImGui::Separator();
					if (ImGui::Selectable("Every other world"))
						s_copyTo = "*";
				}
			}
			ImGui::EndPopup();
		}
		if (!s_copyTo.empty()) {
			ImGui::OpenPopup("Copy preferences?");
		}
		if (ImGui::BeginPopupModal("Copy preferences?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			const bool every = s_copyTo == "*";
			ImGui::TextUnformatted(every ? fmt::format("Replace the preferences of all {} other worlds with these?", s_copyWorlds.size()).c_str()
										 : fmt::format("Replace {}'s preferences with these?", s_copyTo).c_str());
			ImGui::TextDisabled("Keys too; kit layouts are not changed.");
			if (ImGui::Button("Copy")) {
				int done = 0, failed = 0;
				for (auto& w : s_copyWorlds)
					if (every || w.name == s_copyTo)
						(copySettingsToWorld(w.dir) ? done : failed)++;
				s_copyNote = failed ? fmt::format("Couldn't copy to {} world{}.", failed, failed == 1 ? "" : "s")
									: every ? fmt::format("Copied to {} worlds.", done)
											: fmt::format("Copied to {}.", s_copyTo);
				s_copyTo.clear();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
				s_copyTo.clear();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		if (!s_copyNote.empty()) {
			ImGui::SameLine();
			ImGui::TextDisabled("%s", s_copyNote.c_str());
		}
		// saved as a file anywhere, and loaded from one (Caitlin, playtesting,
		// 2026-12-13: "Caitlin's Shortcuts", backed up on her external drive)
		if (ImGui::Button("Save to a file..."))
			AskSavePreferencesFile();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Saves current preferences and keys to a .txt file\nfor loading into any Zeetures world.");
		ImGui::SameLine();
		if (ImGui::Button("Load from a file..."))
			AskLoadPreferencesFile();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Replaces current preferences and keys using a pre-saved .txt file.");
		if (!s_prefsFileNote.empty()) {
			ImGui::SameLine();
			ImGui::TextDisabled("%s", s_prefsFileNote.c_str());
		}
		if (newWorldSettingsKept()) {
			ImGui::TextDisabled("New worlds start with your preferences.");
			ImGui::SameLine();
			if (ImGui::SmallButton("Use the defaults"))
				forgetSettingsForNewWorlds();
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("New worlds start with the game's own preferences again.");
		}
	}
	belowTabs = ImGui::GetCursorPosY() - tabsEnd;
	ImGui::End();
}

} // namespace Openc2eImgui