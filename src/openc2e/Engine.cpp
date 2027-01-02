/*
 *  Engine.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Tue Nov 28 2006.
 *  Copyright (c) 2006-2008 Alyssa Milburn. All rights reserved.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#include "creatures/BreedTraits.h"
#include "C1Layer.h"
#include "Bag.h"
#include "HandMovable.h"
#include "ObjectLocks.h"
#include "Profile.h"
#include "common/UiPointer.h"
#include "common/hangphase.h"
#include "common/devenv.h"
#include "creatures/Collective.h"
#include "creatures/HiveQueen.h"
#include "creatures/NewVerbs.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Interbreeding.h"
#include <chrono>
#include "Engine.h"
#include "creatures/GenomeTraits.h"
#include <ctime>

#include "Additions.h"
#include "GameFolder.h"
#include "DataFolder.h"
#include "BirthPortrait.h"
#include "openc2eimgui/Breeds.h"
#include "openc2eimgui/FilesPreferences.h"
#include "AgentHelpers.h"
#include "madeart/MadeArt.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_video.h>

#include "Blackboard.h"
#include "creatures/Achievements.h"
#include "creatures/Experiments.h"
#include "creatures/BreedSlots.h"
#include "creatures/Flight.h"
#include "creatures/HiveSign.h"
#include "creatures/HandHolding.h"
#include "creatures/DanceSteps.h"
#include "creatures/Dancing.h"
#include "creatures/Hopping.h"
#include "creatures/Heredity.h"
#include "creatures/Nature.h"
#include "creatures/Quirks.h"
#include "creatures/CoatEffects.h"
#include "creatures/Inbreeding.h"
#include "creatures/Nursing.h"
#include "creatures/Starfreckle.h"
#include "creatures/Hive.h"
#include "creatures/Assimilation.h"
#include "creatures/Recipes.h"
#include "creatures/Pheromones.h"
#include "creatures/Disease.h"
#include "creatures/BrainOrgan.h"
#include "creatures/Exposure.h"
#include "historyManager.h"
#include "creatures/Breeding.h"

#include <climits>
#ifdef __GLIBC__
#include <malloc.h> // malloc_trim
#endif
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "creatures/oldBrain.h"
#include "creatures/Creature.h"
#include "CobManager.h"

#include "Bubble.h"
#include "PixelText.h"
#include "WordLists.h"
#include "Camera.h"
#include "ClipRecorder.h"
#include "CompoundAgent.h"
#include "DullPart.h"
#include "Map.h"
#include "MetaRoom.h"
#include "MusicManager.h"
#include "NetBackend.h"
#include "PathResolver.h"
#include "PointerAgent.h"
#include "creatures/HandWave.h"
#include "ChemicalUses.h"
#include "Climate.h"
#include "Room.h"
#include "SFCFile.h"
#include "SoundManager.h"
#include "SpritePart.h"
#include "MapEdits.h"
#include "World.h"
#include "Yoyo.h"
#include "creatures/LookAhead.h"
#include "caosScript.h" // for executeNetwork()
#include "caosVM.h"
#include "common/Ranges.h"
#include "common/audio/NullAudioBackend.h"
#include "common/backend/Keycodes.h"
#include "common/backend/NullBackend.h"
#include "common/case_insensitive_filesystem.h"
#include "common/encoding.h"
#include "common/io/FileWriter.h"
#include "common/io/StringWriter.h"
#include "common/io/WriterFmt.h"
#include "common/userlocale.h"
#include "fileformats/cfgFile.h"
#include "fileformats/peFile.h"
#include "imageManager.h"
#include "openc2eimgui/ImGuiUtils.h"
#include <imgui.h>
#include <imgui_internal.h>
#include "openc2eimgui/Openc2eImGui.h"
#include "openc2eimgui/C2Kits.h"
#include "openc2eimgui/AgentInjector.h"
#include "openc2eimgui/C2ToolBar.h"
#include "openc2eimgui/ClipWindow.h"
#include "openc2eimgui/HelpWindow.h"
#include "openc2eimgui/LanguageWindow.h"
#include "UiLanguage.h"
#include "Scriptorium.h"
#include "WorldSave.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Language.h"
#include "creatures/Lightning.h"
#include "PictureEffects.h"
#include "Weather.h"
#include "creatures/Kinds.h"
#include "openc2eimgui/WorldChooser.h"
#include "creatures/CreatureMind.h"
#include "creatures/Generations.h"
#include "creatures/Warmth.h"
#include "prayManager.h"

#ifdef _WIN32
#include "common/ComPtr.h"
#endif

#include <cassert>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#define CXXOPTS_VECTOR_DELIMITER '\0'
#include <cxxopts.hpp>
#include <cstring>
#include <fmt/core.h>
#include <memory>
#include <cstdio>
#include <tuple>
#include <optional>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#include <shlobj.h>
#include <windows.h>
#else
#include <pwd.h> // getpwuid
#include <sys/types.h> // passwd*
#endif

namespace fs = std::filesystem;

void SettleWhereLetGo(Agent* held); // (PointerAgent.cpp)

Engine engine;

Engine::Engine() {
	done = false;
	dorendering = true;
	fastticks = false;
	refreshdisplay = false;

	bmprenderer = false;

	std::vector<std::string> languages = get_preferred_languages();
	if (!languages.empty()) {
		language = languages.front();
	} else {
		language = "en";
	}

	tickdata = 0;
	for (unsigned int& ticktime : ticktimes)
		ticktime = 0;
	ticktimeptr = 0;
	version = 0; // TODO: something something

	cmdline_enable_sound = true;
	cmdline_norun = false;

	exefile = 0;

	addPossibleBackend("null", NullBackend::get_instance());
	addPossibleAudioBackend("null", NullAudioBackend::get_instance());

	camera.reset(new MainCamera);
}

Engine::~Engine() {
}

void Engine::addPossibleBackend(std::string s, Backend* b) {
	assert(!get_backend());
	assert(b);
	preferred_backend = s;
	possible_backends[s] = b;
}

void Engine::addPossibleAudioBackend(std::string s, AudioBackend* b) {
	assert(b);
	preferred_audiobackend = s;
	possible_audiobackends[s] = b;
}

void Engine::setBackend(Backend* b) {
	set_backend(b);
	lasttimestamp = get_ticks_msec();
}

static std::vector<std::string> read_wordlist(peFile* exefile, PeLanguage lang) {
	std::optional<resourceInfo> r = exefile->findResource(PE_RESOURCETYPE_STRING, lang, 14);
	if (!r) {
		fmt::print("Warning: Couldn't load word list (couldn't find resource)!\n");
		return {};
	}

	std::vector<std::string> strings = exefile->getResourceStrings(*r);
	if (strings.size() < 6) {
		fmt::print("Warning: Couldn't load word list (string table too small)!\n");
		return {};
	}

	// (kept in UTF-8: any language's letters, PixelText)
	std::string wordlistdata = strings[5];
	std::vector<std::string> wordlist;
	std::string s;
	for (char i : wordlistdata) {
		if (i == '|') {
			wordlist.push_back(s);
			s.clear();
		} else
			s += i;
	}

	return wordlist;
}

void Engine::loadGameData() {
	// load word list translations for C1
	// C1 does not keep translations for all languages, so we embed them
	if (gametype == "c1") {
		if (language == "de") {
			wordlist_translations = std::map<std::string, std::string>{
				{"come", "komm"},
				{"drop", "lass"},
				{"get", "hol"},
				{"left", "links"},
				{"look", "guck"},
				{"no", "nein"},
				{"pull", "zieh"},
				{"push", "druck"},
				{"right", "rechts"},
				{"run", "lauf"},
				{"sleep", "raste"},
				{"stop", "halt"},
				{"what", "was"},
				{"yes", "ja"}};
		} else if (language == "fr") {
			wordlist_translations = std::map<std::string, std::string>{
				{"come", "venir"},
				{"drop", "lacher"},
				{"get", "prendre"},
				{"left", "gauche"},
				{"look", "regarder"},
				{"no", "non"},
				{"pull", "tirer"},
				{"push", "pousser"},
				{"right", "droite"},
				{"run", "courir"},
				{"sleep", "se-reposer"},
				{"stop", "arreter"},
				{"what", "quoi"},
				{"yes", "oui"}};
		} else if (language == "it") {
			wordlist_translations = std::map<std::string, std::string>{
				{"come", "vieni"},
				{"drop", "molla"},
				{"get", "prendi"},
				{"left", "sinistra"},
				{"look", "guarda"},
				{"no", "no"},
				{"pull", "tira"},
				{"push", "premi"},
				{"right", "destra"},
				{"run", "corri"},
				{"sleep", "riposa"},
				{"stop", "stop"},
				{"what", "cosa"},
				{"yes", "si"}};
		} else if (language == "nl") {
			wordlist_translations = std::map<std::string, std::string>{
				{"come", "komen"},
				{"drop", "latenvallen"},
				{"get", "pakken"},
				{"left", "links"},
				{"look", "kijken"},
				{"no", "nee"},
				{"pull", "trekken"},
				{"push", "duwen"},
				{"right", "rechts"},
				{"run", "rennen"},
				{"sleep", "rusten"},
				{"stop", "stoppen"},
				{"what", "wat"},
				{"yes", "ja"}};
		} else if (language == "es") {
			wordlist_translations = std::map<std::string, std::string>{
				{"come", "venir"},
				{"drop", "soltar"},
				{"get", "coger"},
				{"left", "izquierda"},
				{"look", "mirar"},
				{"no", "no"},
				{"pull", "tirar"},
				{"push", "empujar"},
				{"right", "derecha"},
				{"run", "correr"},
				{"sleep", "descansar"},
				{"stop", "parar"},
				{"what", "que"},
				{"yes", "si"}};
		}
	}

	// load word list for C2
	if (gametype == "c2") {
		fs::path exepath(findMainDirectoryFile("Creatures2.exe"));
		if (fs::exists(exepath) && !fs::is_directory(exepath)) {
			try {
				exefile = new peFile(exepath);
			} catch (Exception& e) {
				fmt::print("Warning: Couldn't load word list ({})!\n", e.what());
			}
		} else
			fmt::print("Warning: Couldn't load word list (couldn't find Creatures2.exe)!\n");

		if (exefile) {
			auto english_wordlist = read_wordlist(exefile, PE_LANGUAGE_ENGLISH);

			wordlist.clear();
			wordlist_translations.clear();
			if (language == "de") {
				wordlist = read_wordlist(exefile, PE_LANGUAGE_GERMAN);
			} else if (language == "fr") {
				wordlist = read_wordlist(exefile, PE_LANGUAGE_FRENCH);
			} else if (language == "it") {
				wordlist = read_wordlist(exefile, PE_LANGUAGE_ITALIAN);
			} else if (language == "nl") {
				wordlist = read_wordlist(exefile, PE_LANGUAGE_DUTCH);
			} else if (language == "es") {
				wordlist = read_wordlist(exefile, PE_LANGUAGE_SPANISH);
			}

			if (wordlist.empty()) {
				wordlist = english_wordlist;
			} else {
				for (size_t i = 0; i < english_wordlist.size() && i < wordlist.size(); ++i) {
					wordlist_translations[english_wordlist[i]] = wordlist[i];
				}
			}
		}
		// developer aid: OPENC2E_PRINT_WORDS prints the word list (C2: nouns,
		// the names of object categories, are words 16-55)
		if (devenv("OPENC2E_PRINT_WORDS"))
			for (size_t i = 0; i < wordlist.size(); i++)
				fmt::print("* WORD {} {}\n", i, wordlist[i]);
	}
}

std::vector<std::string> Engine::gameWordList(const std::string& lang) {
	if (!exefile)
		return {};
	static const std::map<std::string, PeLanguage> codes = {{"en", PE_LANGUAGE_ENGLISH}, {"de", PE_LANGUAGE_GERMAN}, {"fr", PE_LANGUAGE_FRENCH},
		{"it", PE_LANGUAGE_ITALIAN}, {"nl", PE_LANGUAGE_DUTCH}, {"es", PE_LANGUAGE_SPANISH}};
	auto it = codes.find(lang);
	return it == codes.end() ? std::vector<std::string>() : read_wordlist(exefile, it->second);
}

std::string Engine::translateWordlistWord(const std::string& s) {
	auto it = wordlist_translations.find(s);
	if (it == wordlist_translations.end()) {
		return s;
	} else {
		return it->second;
	}
}

std::string Engine::executeNetwork(std::string in) {
	// now parse and execute the CAOS we obtained
	// (C1/C2: OWNR, and so TARG at the start, is the selected creature in a
	// script injected for immediate execution, as a COB's install script:
	// C2 CAOS guide. BunchaStuff's "Get Target!" is just INST, EDIT: the
	// hand picks up the selected creature)
	AgentRef owner;
	if (version < 3)
		owner = world.selectedcreature;
	caosVM vm(owner); // needs to be outside 'try' so we can reset outputstream on exception
	try {
		caosScript script(gametype, "<network>"); // XXX
		script.parse(in);
		script.installScripts();
		StringWriter o;
		vm.outputstream = &o;
		vm.runEntirely(script.installer);
		vm.outputstream = 0; // otherwise would point to dead stack
		return o.string();
	} catch (Exception& e) {
		vm.outputstream = 0; // otherwise would point to dead stack
		return std::string("### EXCEPTION: ") + e.what();
	}
}

unsigned int Engine::tickInterval() const {
	unsigned int t = (unsigned int)std::lround(world.ticktime / std::clamp(speed, 0.1f, 100.0f));
	return std::max(1u, t);
}

unsigned int Engine::msUntilTick() {
	if (fastticks)
		return 0;
	if (world.paused)
		return world.ticktime; // TODO: correct?

	int ival = (tickdata + tickInterval()) - get_ticks_msec();
	return (ival < 0) ? 0 : ival;
}

// The hand's x from the view's left edge, in world pixels, the short way
// round a world that wraps: across Albia's seam (east end joined to west)
// the view can start near x 8300 while the hand is at x 600, which is
// 650 px into the view, not 7700 px left of it (owner, 2026-11-12: the hand
// vanished while panning across the seam at any zoom but 100%, whose world
// drawing already wraps)
static int handViewX(Camera* cam, PointerAgent* hand) {
	int dx = hand->pointerX() - (int)cam->getX();
	MetaRoom* m = cam->getMetaRoom();
	// (the window's, which may show more than the whole world)
	const int view = (int)std::ceil(get_backend()->getMainRenderTarget()->getWidth() / engine.zoom);
	if (m && m->wraparound() && m->width() > 0 && (dx < 0 || dx >= view)) {
		int w = (int)m->width();
		dx = ((dx % w) + w) % w;
		// (out past the nearer edge of the view, not of half a world: zoomed
		// out to more than half of it, the hand was drawn off the left side
		// whenever it was in the view's right part; a playtester, 2026-12-29:
		// "the hand disappears when moved into the right hand side")
		if (dx > (w + view) / 2)
			dx -= w;
	}
	return dx;
}

// developer aid: OPENC2E_FRAMETIMES=s prints, every s seconds, the gaps
// between drawn frames (ms): how long the picture stood still. For work on
// saving, drawing, and thinking side by side (2026-12-28).
namespace FrameGaps {
static void frame() {
	static const int every = devenv("OPENC2E_FRAMETIMES") ? std::max(1, atoi(devenv("OPENC2E_FRAMETIMES"))) : 0;
	if (!every)
		return;
	using clock = std::chrono::steady_clock;
	static clock::time_point last = clock::now(), since = last;
	static std::vector<float> gaps;
	const auto now = clock::now();
	gaps.push_back(std::chrono::duration<float, std::milli>(now - last).count());
	last = now;
	const double secs = std::chrono::duration<double>(now - since).count();
	if (secs < every)
		return;
	std::sort(gaps.begin(), gaps.end());
	auto at = [&](double q) { return gaps[std::min(gaps.size() - 1, (size_t)(q * gaps.size()))]; };
	const long over = std::count_if(gaps.begin(), gaps.end(), [](float g) { return g > 34.0f; });
	fmt::print("* FRAMES {:.1f} a second; gaps: middle {:.1f} ms, 95% under {:.1f}, 99% under {:.1f}, longest {:.1f}; over 34 ms: {:.1f} a second\n",
		gaps.size() / secs, at(0.5), at(0.95), at(0.99), gaps.back(), over / secs);
	gaps.clear();
	since = now;
}
} // namespace FrameGaps

void Engine::drawWorld() {
	// -k null: no window to draw in (the null backend's render targets draw
	// nothing, and the world's drawing asserted on its missing surface)
	if (get_backend() == NullBackend::get_instance())
		return;
	FrameGaps::frame();
	PROFILE_SCOPE("draw: world and interface (per tick)");
	if (Profile::enabled())
		Profile::totals()["frames drawn (count, per tick)"] += 1.0;
	// draw the world

	// developer aid: OPENC2E_TEST_PAN="dx,dy" starts a smooth pan that far
	// from the view at world tick 30 and prints the camera's place each
	// frame while it glides
	if (const char* tp = devenv("OPENC2E_TEST_PAN")) {
		static bool started = false;
		int dx = 0, dy = 0;
		if (!started && world.tickcount >= 30 && sscanf(tp, "%d,%d", &dx, &dy) == 2) {
			started = true;
			fmt::print("* TEST PAN from {},{} by {},{}\n", camera->getX(), camera->getY(), dx, dy);
			camera->moveTo((int)camera->getX() + dx, (int)camera->getY() + dy, smoothscroll);
		}
		if (camera->isPanning())
			fmt::print("* TEST PAN t{} at {},{}\n", get_ticks_msec(), camera->getX(), camera->getY());
	}
	// developer aid: OPENC2E_TEST_HANG=N spins the main loop for N seconds
	// at world tick 50 (to test the hang reports, common/backtrace.h)
	if (const char* th = devenv("OPENC2E_TEST_HANG")) {
		static bool hung = false;
		if (!hung && world.tickcount >= 50) {
			hung = true;
			unsigned int until = get_ticks_msec() + 1000u * (unsigned int)atoi(th);
			volatile unsigned long spin = 0;
			while (get_ticks_msec() < until)
				spin = spin + 1;
		}
	}
	camera->stepPan(); // smooth scrolling, frame by frame
	Openc2eImGui::Update();
	// C1/C2: following goes with the selection (owner, 2026-11-22): while the
	// view follows the creature selected, choosing another, by whatever
	// button, kit or key, goes on to follow that one
	if (version <= 2) {
		static AgentRef lastSelected;
		static bool following = false;
		AgentRef selected(world.selectedcreature);
		if (selected) {
			if (selected != lastSelected && following)
				camera->trackAgent(selected, 0, 0, flexible, none);
			lastSelected = selected;
			following = camera->trackedAgent() == selected;
		}
	}
	get_backend()->getMainRenderTarget()->setViewportOffsetTop(Openc2eImGui::GetViewportOffsetTop());
	get_backend()->getMainRenderTarget()->setViewportOffsetBottom(Openc2eImGui::GetViewportOffsetBottom());
	get_backend()->getMainRenderTarget()->setViewportOffsetRight(Openc2eImGui::GetViewportOffsetRight());

	if (dorendering || refreshdisplay) {
		refreshdisplay = false;
		RenderTarget* main = get_backend()->getMainRenderTarget();
		// The view drawn on whole screen pixels (owner, 2026-12-07: the snow
		// haze over the inside of the volcano's top flickered while the view
		// was dragged, wheeled or scrolled by its bars, at every zoom, but not
		// by the scroll bars' arrows). The world is drawn in the window's own
		// pixels and the system scales those to the screen's (1.5 times at
		// 150%), each to one or two of the screen's: a view moved by one pixel
		// moved the world by one and a half, and which of its pixels came out
		// doubled changed, so fine checkers (the haze, dark under it there)
		// shimmered. Each frame is drawn with the view at the nearest step
		// behind it that moves the world by whole screen pixels, at this zoom
		// (2 world px at 100% on a 150% screen, 4 at 50%; 1, as before, on a
		// screen of whole steps), from the map's corner, and put back after.
		const int camWasX = (int)camera->getX(), camWasY = (int)camera->getY();
		{
			const float fb = std::max(0.01f, ImGui::GetIO().DisplayFramebufferScale.x);
			auto whole = [](float v) { return std::fabs(v - std::round(v)) < 0.01f; };
			int step = 1;
			for (int k = 1; k <= 8; k++)
				if (whole(k * zoom) && whole(k * zoom * fb)) {
					step = k;
					break;
				}
			MetaRoom* mr = camera->getMetaRoom();
			if (step > 1 && mr) {
				auto snap = [&](int v, int origin) { return v - (((v - origin) % step) + step) % step; };
				camera->setDrawnPosition(snap(camWasX, (int)mr->x()), snap(camWasY, (int)mr->y()));
			}
		}
		struct PutBack {
			Camera* c;
			int x, y;
			~PutBack() { c->setDrawnPosition(x, y); }
		} putBack{camera.get(), camWasX, camWasY};
		// while the mouse is over a kit, the toolbar or any other window, the
		// hand is not drawn: it went on moving behind the kit (owner,
		// 2026-11-11). The system pointer shows there instead, by the same
		// test (UiPointer.h), also while a button pressed over the world is
		// held (dragging a creature over a kit hid both: a player, 2026-11-30)
		const bool overWindow = UiPointer::overInterface();
		const int zw = (int)std::ceil(main->getWidth() / zoom), zh = (int)std::ceil(main->getHeight() / zoom);
		const bool hotAir = Weather::shimmering((int)camera->getX(), (int)camera->getY(), zw, zh);
		PictureEffects::frame(camera->getMetaRoom(), (int)camera->getX(), (int)camera->getY(), zw, zh, zoom);
		if (g_unseenFrames)
			; // (a test run's: Backend.h)
		else if (zoom == 1.0f && !hotAir && g_effects.water <= 0 && g_effects.glow <= 0) {
			world.drawWorld(camera.get(), main, overWindow);
		} else {
			// draw the world at 1:1 into a texture the size of the view in
			// world pixels, scale that onto the window, then draw the hand on
			// top at its usual size
			if (!zoomtarget || zoomtarget->getWidth() != zw || zoomtarget->getHeight() != zh)
				zoomtarget = get_backend()->newRenderTarget(zw, zh);
			world.drawWorld(camera.get(), zoomtarget.get(), true);
			main->renderClear();
			// (the shimmer of hot air copies it on in wavering rows: Weather.h)
			if (hotAir && (g_effects.water > 0 || g_effects.glow > 0 || g_effects.sharp)) {
				static std::shared_ptr<RenderTarget> wavering;
				if (!wavering || wavering->getWidth() != zoomtarget->getWidth() || wavering->getHeight() != zoomtarget->getHeight())
					wavering = get_backend()->newRenderTarget(zw, zh);
				Weather::shimmer(wavering.get(), zoomtarget.get(), 1.0f, (int)camera->getX(), (int)camera->getY());
				main->blitFinished(wavering.get(), Rect2f(0, 0, zw * zoom, zh * zoom));
			} else if (hotAir)
				Weather::shimmer(main, zoomtarget.get(), zoom, (int)camera->getX(), (int)camera->getY());
			else
				main->blitFinished(zoomtarget.get(), Rect2f(0, 0, zw * zoom, zh * zoom));
			PointerAgent* hand = world.hand();
			if (hand && hand->visible && !overWindow) {
				// (what hangs from it, the yo-yo's string, too: it showed at
				// no zoom but 100%; owner, 2026-12-29)
				Yoyo::drawStringZoomed(main, (float)handViewX(camera.get(), hand), (float)(hand->pointerY() - (int)camera->getY()), zoom, 1.0f - tickFraction());
				int mx = (int)std::lround(handViewX(camera.get(), hand) * zoom);
				int my = (int)std::lround((hand->pointerY() - (int)camera->getY()) * zoom);
				if (CompoundPart* p = hand->part(0))
					p->render(main, mx - hand->pointerX(), my - hand->pointerY());
				// and what it shows with it: the angel (pet), the devil
				// (spank), the push hand's arrows (owner, 2026-11-15: none
				// of them showed at any zoom but 100%)
				if (CompoundPart* o = (CompoundPart*)hand->overlayPart())
					o->render(main, mx - hand->pointerX(), my - hand->pointerY());
			}
		}
	}
}

static const float zoom_levels[] = {0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f};

void Engine::setZoom(float z, int anchorx, int anchory) {
	if (version > 2 || z == zoom)
		return;
	RenderTarget* main = get_backend()->getMainRenderTarget();
	// keep the world point under the anchor (window pixels; default the
	// view's centre) where it is
	if (anchorx < 0 || anchory < 0) {
		anchorx = main->getWidth() / 2;
		anchory = main->getHeight() / 2;
	}
	float wx = camera->getX() + anchorx / zoom, wy = camera->getY() + anchory / zoom;
	const float oldzoom = zoom;
	zoom = z;
	if (camera->trackedAgent() && Camera::followStyle() == followcenter) {
		// following a creature: it stays followed, and the view centres on it
		// at the new zoom (owner, 2026-11-27: zooming stopped the tracking);
		// the hand keeps its place in the window
		float hx = 0, hy = 0;
		if (world.hand()) {
			hx = (world.hand()->pointerX() - (float)camera->getX()) * oldzoom;
			hy = (world.hand()->pointerY() - (float)camera->getY()) * oldzoom;
		}
		camera->updateTracking();
		if (world.hand())
			world.hand()->moveTo((int)std::lround(camera->getX() + hx / zoom) - (world.hand()->pointerX() - (int)world.hand()->x),
				(int)std::lround(camera->getY() + hy / zoom) - (world.hand()->pointerY() - (int)world.hand()->y));
		refreshdisplay = true;
		return;
	}
	camera->moveTo((int)std::lround(wx - anchorx / zoom), (int)std::lround(wy - anchory / zoom), jump);
	if (world.hand())
		world.hand()->moveTo((int)std::lround(wx) - (world.hand()->pointerX() - (int)world.hand()->x), (int)std::lround(wy) - (world.hand()->pointerY() - (int)world.hand()->y));
	// following a creature by the view's edge: the zoom goes about the
	// pointer as usual, then the view moves if the creature is now too near
	// an edge or out of view (the hand keeps its place in the window)
	if (camera->trackedAgent())
		camera->updateTracking();
	refreshdisplay = true;
}

void Engine::zoomStep(int steps, int anchorx, int anchory) {
	int n = sizeof(zoom_levels) / sizeof(zoom_levels[0]);
	int i = 0;
	while (i < n - 1 && zoom_levels[i] < zoom - 0.001f)
		i++;
	i = std::max(0, std::min(n - 1, i + steps));
	setZoom(zoom_levels[i], anchorx, anchory);
}

float Engine::tickFraction() const {
	if (world.paused || world.ticktime == 0)
		return 1.0f;
	float f = (float)(get_ticks_msec() - tickdata) / (float)tickInterval();
	return f < 0 ? 0.0f : (f > 1 ? 1.0f : f);
}

static std::chrono::steady_clock::time_point program_started = std::chrono::steady_clock::now();
uint32_t Engine::get_ticks_msec() const {
	// TODO: this will wrap every ~49 days, not good. Use a 64-bit result or handle this differently
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - program_started).count();
}

// developer aid: OPENC2E_DUMP_AGENT="family,genus,species" prints each
// matching agent's position and its parts (sprite, frames, offsets, depth)
// on every snapshot (and every world tick with OPENC2E_DUMP_AGENT_EVERY_TICK),
// so part changes can be compared frame by frame
// developer aid: OPENC2E_DUMP_RENDERS="x0,x1" prints, on every snapshot, the
// draw order (bottom to top) of the agent parts whose agents lie between x0
// and x1, with their planes, to check what is drawn over what
static void dumpRenders() {
	// developer aid: OPENC2E_DUMP_CREATURE_PARTS lists every creature's part
	// pictures, frames and growth scales at each snapshot
	if (devenv("OPENC2E_DUMP_CREATURE_PARTS"))
		for (auto& a : world.agents)
			if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get()))
				fmt::print("* PARTS unid {} at {:.0f},{:.0f}: {}\n", a->getUNID(), a->x, a->y, sc->describeParts());
	int x0, x1;
	const char* s = devenv("OPENC2E_DUMP_RENDERS");
	if (!s || sscanf(s, "%d,%d", &x0, &x1) != 2)
		return;
	int i = 0;
	for (auto* r : world.renders) {
		i++;
		auto* p = dynamic_cast<CompoundPart*>(r);
		if (!p)
			continue;
		Agent* a = p->getParent();
		if ((a->x < x0 || a->x > x1) && a->family != 4)
			continue;
		auto* sp = dynamic_cast<SpritePart*>(p);
		fmt::print("  render #{} {} part {} z {} at {:.0f},{:.0f} sprite {} frame {}\n", i, a->identify(), p->id, p->getZOrder(), a->x + p->x, a->y + p->y,
			sp && sp->getSprite() ? sp->getSprite()->getName() : "-", sp ? (int)sp->getCurrentSprite() : -1);
	}
}

static void dumpAgents() {
	int f, g, sp;
	const char* s = devenv("OPENC2E_DUMP_AGENT");
	if (!s || sscanf(s, "%d,%d,%d", &f, &g, &sp) != 3)
		return;
	for (auto& a : world.agents) {
		if (!a || a->family != f || a->genus != g || a->species != sp)
			continue;
		fmt::print("* Agent {} {} {} at ({}, {}) zorder {} ov {} {} {}\n", f, g, sp, a->x, a->y, a->getZOrder(), a->var[0].dump(), a->var[1].dump(), a->var[2].dump());
		// every part, of simple agents too (their one part is part 0)
		auto* c = dynamic_cast<CompoundAgent*>(a.get());
		unsigned int parts = c ? c->partCount() : (a->part(0) ? 1 : 0);
		for (unsigned int i = 0; i < parts; i++) {
			CompoundPart* cp = c ? c->part(i) : a->part(0);
			auto* p = dynamic_cast<SpritePart*>(cp);
			if (!p)
				continue;
			fmt::print("    part {} at ({}, {}) z {} sprite {} first {} base {} pose {} frame {} size {}x{} transparent {}\n",
				p->id, p->x, p->y, p->getZOrder(), p->getSprite() ? p->getSprite()->getName() : "-", p->getFirstImg(),
				p->getBase(), p->getPose(), p->getCurrentSprite(), p->getWidth(), p->getHeight(), p->is_transparent);
		}
	}
}


void Engine::update() {
	// Loading's working memory given back to the system, once the last of it
	// has been let go of a little way into play (performance, 2026-12-24:
	// 135 MB of 800 in a busy world; glibc keeps it otherwise).
	if (trimSoon > 0 && --trimSoon == 0) {
#ifdef __GLIBC__
		malloc_trim(0); // (10 ms, once)
#endif
	}
	tickdata = get_ticks_msec();

	// tick the world
	// developer aid: OPENC2E_TICKRATE=s prints, every s seconds, how many
	// world ticks ran and the average time one took (ms), with the number of
	// creatures (for performance work)
	static const int tickrate = devenv("OPENC2E_TICKRATE") ? std::max(1, atoi(devenv("OPENC2E_TICKRATE"))) : 0;
	auto t0 = std::chrono::steady_clock::now();
	hangphase::set("world tick");
	world.tick();
	devWorldTick = world.tickcount;
	hangphase::set("engine update after the world tick");
	// the pace reached, measured over about two seconds of real time, for
	// the toolbar's speed control (a busy world may not keep up)
	{
		unsigned int now = get_ticks_msec();
		if (!measureStart)
			measureStart = now;
		measureTicks++;
		if (now - measureStart >= 2000) {
			measuredSpeed = measureTicks * (float)world.ticktime / (float)(now - measureStart);
			measureStart = now;
			measureTicks = 0;
		}
	}
	if (tickrate) {
		static double spent = 0;
		static int ticks = 0;
		static auto since = t0;
		spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		ticks++;
		double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
		if (secs >= tickrate) {
			int creatures = 0;
			for (auto& a : world.agents)
				if (a && a->family == 4)
					creatures++;
			fmt::print("* TICKRATE {:.1f} ticks/s, {:.2f} ms a tick, {} creatures, {} agents\n", ticks / secs, spent / ticks, creatures, world.agents.size());
			// (with OPENC2E_CENSUS: the most numerous kinds of object, to see
			// what builds up over a long session)
			if (devenv("OPENC2E_CENSUS")) {
				std::map<std::tuple<int, int, int>, int> kinds;
				for (auto& a : world.agents)
					if (a)
						kinds[{(int)a->family, (int)a->genus, (int)a->species}]++;
				std::vector<std::pair<int, std::tuple<int, int, int>>> top;
				for (auto& [k, n] : kinds)
					top.push_back({n, k});
				std::sort(top.rbegin(), top.rend());
				std::string line;
				for (size_t i = 0; i < top.size() && i < 12; i++)
					line += fmt::format(" {} {} {}:{}", std::get<0>(top[i].second), std::get<1>(top[i].second), std::get<2>(top[i].second), top[i].first);
				fmt::print("* CENSUS tick {} kinds {}:{}\n", world.tickcount, kinds.size(), line);
			}
			std::vector<std::pair<double, std::string>> parts;
			for (auto& [name, ms] : Profile::totals())
				parts.push_back({ms / ticks, name});
			std::sort(parts.rbegin(), parts.rend());
			for (auto& [ms, name] : parts)
				fmt::print("*   {:7.2f} ms  {}\n", ms, name);
			Profile::totals().clear();
			spent = 0;
			ticks = 0;
			since = std::chrono::steady_clock::now();
		}
	}

	// C1/C2: save the open world every few minutes of play (File > Autosave;
	// 5 by default, owner 2026-11-11: a crash had lost an hour). Not with
	// --no-autosave (test runs).
	if (version < 3 && worldready && autosave && !currentworlddir.empty()) {
		static unsigned int s_last_autosave = tickdata;
		int minutes = autosaveMinutes();
		// (developer aid: OPENC2E_AUTOSAVE_SECONDS=s, to time saves)
		static const int testSeconds = devenv("OPENC2E_AUTOSAVE_SECONDS") ? std::max(1, atoi(devenv("OPENC2E_AUTOSAVE_SECONDS"))) : 0;
		const unsigned int due = testSeconds ? (unsigned int)testSeconds * 1000u : (unsigned int)minutes * 60000u;
		if (minutes > 0 && tickdata - s_last_autosave >= due) {
			s_last_autosave = tickdata;
			std::string err;
			hangphase::set("autosave");
			// (the files are written while the game goes on; how it went is
			// told below)
			bool started = WorldSave::SaveWorldStateInBackground(currentworlddir, err);
			hangphase::set("engine update after the world tick");
			if (!started)
				fmt::print(stderr, "Autosave failed: {}\n", err);
		}
		bool saved = false;
		if (std::string err; WorldSave::BackgroundSaveResult(saved, err)) {
			if (saved)
				fmt::print("* Autosaved world '{}' (every {} min)\n", currentworld, minutes);
			else
				fmt::print(stderr, "Autosave failed: {}\n", err);
		}
	}
	// developer aid: OPENC2E_WATCH_SHEE prints every 10 s how many creatures
	// are in the Shee statue's cave and how many look at the statue (its
	// body, 2 19 8: additions/throne-statue.cos), with what they do
	if (static const bool watchShee = devenv("OPENC2E_WATCH_SHEE") != nullptr; watchShee && worldready && world.tickcount % 100 == 0) {
		int inCave = 0, looking = 0;
		std::map<int, int> doing;
		for (auto& a : world.agents) {
			auto* ca = dynamic_cast<CreatureAgent*>(a.get());
			if (!ca || a->isDying() || !ca->getCreature() || !ca->getCreature()->isAlive())
				continue;
			const float cx = a->x + a->getWidth() / 2.0f, cy = a->y + a->getHeight() / 2.0f;
			if (cx > 900 && cx < 1700 && cy > 1900 && cy < 2330)
				inCave++;
			Agent* f = ca->getCreature()->getAttentionFocus().get();
			if (f && f->family == 2 && f->genus == 19 && f->species == 8) {
				looking++;
				doing[ca->getCreature()->getDecisionId()]++;
			}
		}
		std::string d;
		for (auto& [k, n] : doing)
			d += fmt::format(" {}:{}", k, n);
		fmt::print("* SHEE tick {}: {} in the cave, {} looking at the statue (decisions{})\n", world.tickcount, inCave, looking, d);
	}
	// developer aid: OPENC2E_TEST_KILL=N kills the selected creature at world
	// tick N, or "+N" N ticks into the session (headless; OPENC2E_TEST_DEATH
	// needs the Owner's Kit drawn)
	static unsigned int killAt = [] {
		const char* k = devenv("OPENC2E_TEST_KILL");
		return !k ? 0u : k[0] == '+' ? world.tickcount + (unsigned int)atoi(k + 1) : (unsigned int)atoi(k);
	}();
	if (killAt && world.tickcount == killAt && world.selectedcreature)
		if (auto* ca = dynamic_cast<CreatureAgent*>(world.selectedcreature.get()))
			if (ca->getCreature()->isAlive())
				ca->getCreature()->die();
	// developer aid: OPENC2E_TEST_CLICK="N,X,Y" clicks the hand's left
	// button at world position X,Y at world tick N, through the hand's own
	// event handling (a mouse move there, then the button down and up);
	// "N,X,Y,right" clicks the right button (pick up or drop)
	// developer aid: OPENC2E_TEST_HITGRID="N,x0,y0,x1,y1,step" at tick N
	// prints what a click (C) and a pickup (P) would land on at each point:
	// the first letter of its genus's place in the alphabet of agents seen,
	// listed after the grid ('.' nothing)
	if (static const char* k = devenv("OPENC2E_TEST_HITGRID"); k) {
		int n = 0, x0, y0, x1, y1, st = 4;
		if (sscanf(k, "%d,%d,%d,%d,%d,%d", &n, &x0, &y0, &x1, &y1, &st) >= 5 && world.tickcount == (unsigned int)n) {
			std::vector<Agent*> seen;
			auto key = [&](CompoundPart* p) {
				if (!p)
					return '.';
				Agent* a = p->getParent();
				auto it = std::find(seen.begin(), seen.end(), a);
				if (it == seen.end()) {
					seen.push_back(a);
					it = seen.end() - 1;
				}
				return (char)('a' + (it - seen.begin()) % 26);
			};
			for (const char* what : {"click", "pickup"}) {
				fmt::print("* HITGRID {} ({},{} to {},{} every {}):\n", what, x0, y0, x1, y1, st);
				// (capitals: what the box alone would have hit differs,
				// World::clickByBoxes; "changed" counts them)
				int changed = 0;
				for (int y = y0; y <= y1; y += st) {
					std::string row;
					for (int x = x0; x <= x1; x += st) {
						auto hit = [&] { return std::string(what) == "click" ? world.partAt(x, y, true, false, true) : world.partAt(x, y, true, true, false); };
						CompoundPart* now = hit();
						world.clickByBoxes = true;
						CompoundPart* was = hit();
						world.clickByBoxes = false;
						char c = key(now);
						if ((now ? now->getParent() : nullptr) != (was ? was->getParent() : nullptr)) {
							changed++;
							key(was);
							c = (char)std::toupper(c == '.' ? '*' : c);
						}
						row += c;
					}
					fmt::print("*   {:5} {}\n", y, row);
				}
				fmt::print("* HITGRID {} changed: {}\n", what, changed);
			}
			for (size_t i = 0; i < seen.size(); i++)
				fmt::print("* HITGRID {} = {} {} {} attr {} at {:.0f},{:.0f} {}x{}\n", (char)('a' + i % 26), (int)seen[i]->family, (int)seen[i]->genus, seen[i]->species, (int)seen[i]->attr, seen[i]->x, seen[i]->y, seen[i]->getWidth(), seen[i]->getHeight());
		}
	}
	// developer aid: OPENC2E_TEST_CTRL_KEY="N,L[;N,L...]" presses Ctrl and
	// letter L at world tick N, as the keyboard would (Ctrl+S, Ctrl+R)
	if (static const char* k = devenv("OPENC2E_TEST_CTRL_KEY"); k) {
		for (const char* p = k; p && *p; p = strchr(p, ';') ? strchr(p, ';') + 1 : nullptr) {
			unsigned int n = 0;
			char l = 0;
			if (sscanf(p, "%u,%c", &n, &l) == 2 && world.tickcount == n && l >= 'A' && l <= 'Z') {
				bool done = ctrlShortcut(OPENC2E_KEY_A + (l - 'A'));
				fmt::print("* TEST CTRL KEY Ctrl+{} at tick {}: {}\n", l, n, done ? "a shortcut" : "nothing");
			}
		}
	}
	// ("+N,x,y": N ticks after the world loaded, as OPENC2E_TEST_KILL=+N;
	// several clicks: "+N,x,y;+M,x,y", e.g. one to pick up, one to put down;
	// ",right" after a click's place makes it a right click)
	if (static const char* k0 = devenv("OPENC2E_TEST_CLICK"); k0 && world.hand()) {
		static unsigned int clickBase = world.tickcount;
		for (const char* k = k0; k && *k; k = strchr(k, ';') ? strchr(k, ';') + 1 : nullptr) {
			int n = 0, cx = 0, cy = 0;
			if (k[0] == '+' && sscanf(k + 1, "%d,%d,%d", &n, &cx, &cy) == 3)
				n += (int)clickBase;
			else if (sscanf(k, "%d,%d,%d", &n, &cx, &cy) != 3)
				n = 0;
			const std::string seg(k, strcspn(k, ";"));
			if (n && world.tickcount == (unsigned int)n) {
				// (",creature": at the middle of the first creature, wherever it
				// has walked to)
				// (",agent:F:G:S": at the middle of the first such agent;
				// ",agent:F:G:S@DX:DY": DX, DY from its top left, for a
				// button on a vehicle that is moving)
				int af = 4, ag = -1, as = -1, odx = -1, ody = -1;
				bool aimed = seg.find("creature") != std::string::npos;
				if (size_t at = seg.find("agent:"); at != std::string::npos) {
					aimed = sscanf(seg.c_str() + at, "agent:%d:%d:%d", &af, &ag, &as) == 3;
					if (size_t o = seg.find('@', at); o != std::string::npos && sscanf(seg.c_str() + o, "@%d:%d", &odx, &ody) != 2)
						odx = ody = -1;
				}
				if (aimed)
					for (auto& a : world.agents)
						if (a && a->family == af && (ag < 0 || a->genus == ag) && (as < 0 || a->species == as) && !a->carriedby) {
							cx = (int)(a->x + (odx >= 0 ? odx : a->getWidth() / 2));
							cy = (int)(a->y + (ody >= 0 ? ody : a->getHeight() / 2));
							break;
						}
				int prevsel = world.selectedcreature ? (int)world.selectedcreature->genus : -1;
				if (CompoundPart* hit = world.partAt(cx, cy, true, false, true))
					fmt::print("* TEST CLICK hits {} {} {} plane {}{}\n", (int)hit->getParent()->family, (int)hit->getParent()->genus, hit->getParent()->species, hit->getParent()->getZOrder(),
						// (on a creature: 1 pet, 0 spank, -1 only selects)
						hit->getParent()->family == 4 ? fmt::format(" click {}", hit->handleClick(cx - hit->x - hit->getParent()->x, cy - hit->y - hit->getParent()->y)) : std::string());
				else
					fmt::print("* TEST CLICK hits nothing\n");
				for (auto& a : world.agents)
					if (a && a->family == 4)
						fmt::print("* TEST CLICK creature genus {} at {:.0f},{:.0f} {}x{}\n", (int)a->genus, a->x, a->y, a->getWidth(), a->getHeight());
				auto* hand = dynamic_cast<PointerAgent*>(world.hand());
				// (what the hand held before this click: a pick-up or put-down
				// takes effect a few ticks after its click)
				if (auto* held = hand->carrying.get())
					fmt::print("* TEST CLICK the hand holds {} {} {} at {:.0f},{:.0f}\n", (int)held->family, (int)held->genus, held->species, held->x, held->y);
				else
					fmt::print("* TEST CLICK the hand holds nothing\n");
				BackendEvent e{};
				hand->moveTo(cx - (hand->pointerX() - hand->x), cy - (hand->pointerY() - hand->y));
				if (Agent* under = world.agentAt(hand->pointerX(), hand->pointerY(), false, true))
					fmt::print("* TEST CLICK the hand is over {} {} {} (pointer {},{})\n", (int)under->family, (int)under->genus, under->species, hand->pointerX(), hand->pointerY());
				else
					fmt::print("* TEST CLICK the hand is over nothing it can pick up (pointer {},{})\n", hand->pointerX(), hand->pointerY());
				e.type = eventmousebuttondown;
				e.button = seg.find("right") != std::string::npos ? buttonright : buttonleft;
				hand->handleEvent(e);
				e.type = eventmousebuttonup;
				hand->handleEvent(e);
				// a right click reaches the interface too, as a real one does
				// (it closes open popups: the word list must survive it)
				if (e.button == buttonright && camera) {
					ImGuiIO& io = ImGui::GetIO();
					io.AddMousePosEvent(ImGuiUtils::WindowX((cx - camera->getX()) * zoom), (cy - camera->getY()) * zoom + Openc2eImGui::GetViewportOffsetTop());
					io.AddMouseButtonEvent(1, true);
					io.AddMouseButtonEvent(1, false);
				}
				std::string before = fmt::format("{}", prevsel);
				fmt::print("* TEST CLICK at {},{}: selected genus {} (before: genus {})\n", cx, cy, world.selectedcreature ? (int)world.selectedcreature->genus : -1, before);
			}
		}
	}
	// developer aid: OPENC2E_TEST_HAND_SAYS="N,text[;N,text...]": at tick N
	// the hand says the text as it is (UTF-8 intact: TEST_TYPE types it a
	// byte at a time, which mangles letters outside plain English)
	if (static const char* k = devenv("OPENC2E_TEST_HAND_SAYS"); k && version == 2) {
		static std::vector<std::pair<unsigned int, std::string>> lines = [&] {
			std::vector<std::pair<unsigned int, std::string>> v;
			std::string all = k;
			for (size_t pos = 0; pos < all.size();) {
				size_t semi = all.find(';', pos);
				std::string one = all.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
				if (size_t comma = one.find(','); comma != std::string::npos)
					v.push_back({(unsigned int)atoi(one.c_str()), one.substr(comma + 1)});
				pos = semi == std::string::npos ? all.size() : semi + 1;
			}
			return v;
		}();
		static size_t next = 0;
		while (next < lines.size() && world.tickcount >= lines[next].first) {
			fmt::print("* TEST HAND SAYS t{} at {},{}: {}\n", world.tickcount, world.hand()->pointerX(), world.hand()->pointerY(), lines[next].second);
			handSays(lines[next].second);
			next++;
		}
	}
	// developer aid: OPENC2E_TEST_WAVE="start,end,count[,away[,unid]]" waves
	// the hand (creatures/HandWave.h): at tick `start` it picks the youngest
	// awake creature with count-1 others within 250 px on its floor (or the creature
	// `unid`), then from `start` to `end` goes back and forth over their
	// heads, each move sampled as the pointer's are; after that it rests where
	// the first one's head was, and at tick `away` (if given) goes 500 px up
	if (static const char* k = devenv("OPENC2E_TEST_WAVE"); k && version == 2 && world.hand()) {
		static unsigned int start = 0, end = 0, away = 0;
		static int count = 1, unid = 0;
		static bool parsed = false, chosen = false;
		static std::vector<AgentRef> group;
		if (!parsed) {
			parsed = true;
			sscanf(k, "%u,%u,%d,%u,%d", &start, &end, &count, &away, &unid);
		}
		auto head = [](Agent* a, float& x, float& y) {
			x = a->x + a->getWidth() / 2.0f, y = a->y + a->getHeight() / 4.0f;
			if (auto* sk = dynamic_cast<SkeletalCreature*>(a))
				x = sk->x + sk->attachmentX(1, 0), y = sk->y + sk->attachmentY(1, 0);
		};
		auto creatureIn = [](Agent* a) -> oldCreature* {
			auto* ca = dynamic_cast<CreatureAgent*>(a);
			return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		};
		if (!chosen && world.tickcount >= start) {
			chosen = true;
			if (world.handInvisible)
				fmt::print("* TEST WAVE: the hand was invisible (Pointer toolbar), now shown\n");
			world.handInvisible = false; // (creatures do not see an invisible hand)
			std::vector<Agent*> awake;
			for (auto& a : world.agents)
				if (oldCreature* c = a && !a->isDying() ? creatureIn(a.get()) : nullptr; c && c->isAlive() && !c->isAsleep() && !c->isUnconscious() && c->getDrive(5) < 100 && c->getDrive(6) < 100)
					awake.push_back(a.get());
			Agent* first = nullptr;
			int bestStage = 99;
			for (Agent* a : awake) {
				int nearby = 0; // (not "near": a macro on Windows)
				for (Agent* b : awake)
					nearby += b != a && std::fabs(b->x - a->x) < 250 && std::fabs(b->y - a->y) < 60;
				const int stage = (int)creatureIn(a)->getStage();
				if ((unid ? a->getUNID() == unid : nearby >= count - 1 && stage < bestStage))
					first = a, bestStage = stage;
			}
			if (first) {
				group.push_back(AgentRef(first));
				std::vector<std::pair<float, Agent*>> others;
				for (Agent* b : awake)
					if (b != first && std::fabs(b->y - first->y) < 60)
						others.push_back({std::hypot(b->x - first->x, b->y - first->y), b});
				std::sort(others.begin(), others.end(), [](auto& a, auto& b) { return a.first < b.first; });
				for (size_t i = 0; i + 1 < (size_t)count && i < others.size(); i++)
					group.push_back(AgentRef(others[i].second));
			}
			for (auto& g : group)
				fmt::print("* TEST WAVE t{}: over unid {} stage {} at {:.0f},{:.0f}\n", world.tickcount, g->getUNID(), (int)creatureIn(g.get())->getStage(), g->x, g->y);
			// OPENC2E_TEST_WAVE_HOLD="F G S": the hand waves holding the
			// nearest object of that kind to the first one (0 any)
			if (const char* h = devenv("OPENC2E_TEST_WAVE_HOLD"); h && !group.empty()) {
				int f = 0, g = 0, sp = 0;
				sscanf(h, "%d %d %d", &f, &g, &sp);
				Agent* best = nullptr;
				float bestD = 1e9f;
				for (auto& a : world.agents)
					if (a && !a->isDying() && !creatureIn(a.get()) && a.get() != (Agent*)world.hand() && !a->carriedby && (!f || a->family == f) && (!g || a->genus == g) && (!sp || a->species == sp))
						if (float d = std::hypot(a->x - group[0]->x, a->y - group[0]->y); d < bestD)
							best = a.get(), bestD = d;
				if (best) {
					world.hand()->addCarried(AgentRef(best));
					fmt::print("* TEST WAVE t{}: the hand holds {} (category {}), {:.0f} px away\n", world.tickcount, best->identify(), best->category, bestD);
				}
			}
		}
		PointerAgent* hand = world.hand();
		auto putHand = [&](float px, float py) {
			hand->moveTo(px - (hand->pointerX() - hand->x), py - (hand->pointerY() - hand->y));
			HandWave::sample((float)hand->pointerX(), (float)hand->pointerY());
		};
		if (!group.empty() && group[0]) {
			const unsigned int t = world.tickcount;
			float x, y;
			if (away && t >= away) {
				if (t == away) {
					head(group[0].get(), x, y);
					putHand(x, y - 500);
					fmt::print("* TEST WAVE t{}: the hand goes away\n", t);
				}
			} else if (t >= start && t < end) {
				// (several moves a tick, as a real hand's come between ticks)
				for (int m = 0; m < 3; m++) {
					Agent* g = group[(t * 3 + m) % group.size()].get();
					if (!g)
						continue;
					head(g, x, y);
					const int phase = (int)((t * 3 + m) % 4);
					putHand(x + (phase < 2 ? -25.0f : 25.0f), y + (phase % 2 ? -15.0f : 15.0f));
				}
			} else if (t >= end) {
				// (resting where the waving was, by the first one's head then,
				// as a player's hand stays where they leave it)
				static float restX = 0, restY = 0;
				if (restX == 0 && restY == 0)
					head(group[0].get(), restX, restY), restX += 15, restY -= 5;
				if (std::hypot(hand->pointerX() - restX, hand->pointerY() - restY) > 2)
					hand->moveTo(restX - (hand->pointerX() - hand->x), restY - (hand->pointerY() - hand->y));
			}
		}
	}
	testThenAnswers(); // developer aid: OPENC2E_TEST_THEN (CreatureSpeech.cpp)
	// developer aid: OPENC2E_TEST_LEARN="start,gap,reps,scenario[;scenario]"
	// measures how many hearings each life stage needs to learn a word,
	// through the real learning code (hearWord, and Language::heard under the
	// experimental system). Up to three norns of each stage 0-4 that
	// have hardly heard the word (under 16); every `gap` ticks each hears it once, looking
	// at what it names. Scenarios: mama (the hand's word, looking at the
	// hand), look (looking at the hand), food (the food word, looking at
	// food), push (a teaching machine's verb, looking at the machine),
	// foodturn (the food word: looking at food the first time, then at the
	// hand, as the hand's typing turns it round each time: a playtester's
	// babies, 2026-12-03; prints what it takes the word to mean), firstfood
	// (the same, with babies made to forget every word first: a baby's
	// first words).
	if (static const char* k = devenv("OPENC2E_TEST_LEARN"); k && version == 2) {
		struct Subject {
			std::string scenario;
			AgentRef agent;
			int stage, word, reps = 0, knownAt = -1;
		};
		static std::vector<Subject> subjects;
		static bool picked = false;
		static int start = 0, gap = 100, reps = 10, done = 0;
		static unsigned int nextAt = 0;
		static std::vector<std::string> scenarios;
		if (!picked && scenarios.empty()) {
			std::string spec = k;
			std::vector<std::string> parts;
			size_t pos;
			while ((pos = spec.find(',')) != std::string::npos && parts.size() < 3) {
				parts.push_back(spec.substr(0, pos));
				spec = spec.substr(pos + 1);
			}
			if (parts.size() == 3) {
				start = atoi(parts[0].c_str()), gap = std::max(1, atoi(parts[1].c_str())), reps = atoi(parts[2].c_str());
				while ((pos = spec.find(';')) != std::string::npos) {
					scenarios.push_back(spec.substr(0, pos));
					spec = spec.substr(pos + 1);
				}
				scenarios.push_back(spec);
			}
			nextAt = (unsigned int)start;
		}
		auto wordOf = [](const std::string& s) { return s == "mama" ? 17 : s == "look" ? 75 : s == "food" || s == "foodturn" || s == "firstfood" ? 22 : s == "push" ? 1 : -1; };
		auto findAgent = [](int family, int genus, int species, int category) -> Agent* {
			for (auto& a : world.agents)
				if (a && !a->isDying() && (family < 0 || (int)a->family == family) && (genus < 0 || (int)a->genus == genus) && (species < 0 || (int)a->species == species) &&
					(category < 0 || a->category == category))
					return a.get();
			return nullptr;
		};
		if (!picked && world.tickcount >= nextAt && !scenarios.empty()) {
			picked = true;
			int byStage[7] = {0};
			for (auto& sc : scenarios) {
				int word = wordOf(sc);
				int have[5] = {0};
				for (auto& a : world.agents) {
					auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
					auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
					if (!oc || a->genus != 1 || !oc->isAlive())
						continue;
					int st = (int)oc->getStage();
					if (&sc == &scenarios.front() && st >= 0 && st < 7)
						byStage[st]++;
					// (foodturn: the word forgotten first, as everyone knows "food";
					// firstfood: a baby that has every word forgotten, to try a
					// baby's first words)
					if (sc == "firstfood" && st == 0 && have[0] < 3) {
						std::fill(oc->vocab.begin(), oc->vocab.end(), 0);
						for (auto& w : oc->lang.words)
							w = decltype(oc->lang.words)::value_type{};
					}
					if ((sc == "foodturn" || sc == "firstfood") && st >= 0 && st <= 4 && have[st] < 3 && (size_t)word < oc->vocab.size()) {
						oc->vocab[word] = 0;
						if ((size_t)word < oc->lang.words.size())
							oc->lang.words[word] = decltype(oc->lang.words)::value_type{};
					}
					if (st < 0 || st > 4 || have[st] >= 3 || word < 0 || ((size_t)word < oc->vocab.size() && oc->vocab[word] >= 16))
						continue;
					have[st]++;
					Subject s;
					s.scenario = sc, s.agent = AgentRef(a), s.stage = st, s.word = word;
					subjects.push_back(s);
				}
			}
			fmt::print("* TEST LEARN norns by stage: {} {} {} {} {} {} {}; {} subjects\n", byStage[0], byStage[1], byStage[2], byStage[3], byStage[4], byStage[5],
				byStage[6], subjects.size());
		}
		if (picked && done < reps && world.tickcount >= nextAt) {
			done++;
			nextAt = world.tickcount + gap;
			Agent* machine = findAgent(3, 3, 1, -1);
			Agent* food = findAgent(-1, -1, -1, 6);
			for (auto& s : subjects) {
				Agent* a = s.agent.get();
				auto* ca = a ? dynamic_cast<CreatureAgent*>(a) : nullptr;
				auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
				if (!oc || !oc->isAlive())
					continue;
				if (oc->isAsleep()) {
					fmt::print("* TEST LEARN {} stage {} unid {} rep {}: asleep\n", s.scenario, s.stage, a->getUNID(), done);
					continue;
				}
				int before = (size_t)s.word < oc->vocab.size() ? oc->vocab[s.word] : 0;
				Language::Hearing h;
				Agent* look = nullptr;
				int amount = HEAR_HAND;
				if (s.scenario == "push") {
					h.speaker = machine, h.source = Language::FROM_MACHINE, amount = HEAR_MACHINE, look = machine;
				} else {
					h.speaker = (Agent*)world.hand(), h.source = Language::FROM_HAND, h.directed = true;
					look = s.scenario == "food" || ((s.scenario == "foodturn" || s.scenario == "firstfood") && s.reps == 0) ? food : (Agent*)world.hand();
					h.about = s.scenario == "food" ? food : nullptr;
				}
				// (foodturn: the food set beside the baby the first time, as a
				// player shows it food to name; one food, so beside a baby only)
				if ((s.scenario == "foodturn" || s.scenario == "firstfood") && s.reps == 0 && s.stage == 0 && food)
					food->moveTo(a->x + a->getWidth() + 20, a->y + a->getHeight() - food->getHeight());
				AgentRef was = oc->getAttentionFocus();
				oc->setAttentionFocus(AgentRef(look));
				hearWord(oc, s.word, amount, h);
				if ((s.scenario == "foodturn" || s.scenario == "firstfood") && s.stage == 0)
					oc->callTo(1); // (spoken to, a baby turns round to the hand: answerHand)
				oc->setAttentionFocus(was);
				int after = (size_t)s.word < oc->vocab.size() ? oc->vocab[s.word] : 0;
				s.reps++;
				if (s.knownAt < 0 && after >= WORD_KNOWN)
					s.knownAt = s.reps;
				fmt::print("* TEST LEARN {} stage {} unid {} rep {} tick {}: {} -> {}{}{}\n", s.scenario, s.stage, a->getUNID(), s.reps, world.tickcount, before, after,
					after >= WORD_KNOWN ? " known" : "",
					(size_t)s.word < oc->lang.words.size() ? fmt::format(" (taken for kind {}, sure {})", (int)oc->lang.words[s.word].guess, (int)oc->lang.words[s.word].sure) : std::string());
			}
			if (done == reps)
				for (auto& s : subjects)
					fmt::print("* TEST LEARN RESULT {} stage {} unid {}: known after {} of {} hearings; now {}\n", s.scenario, s.stage, s.agent ? s.agent->getUNID() : 0,
						s.knownAt, s.reps, [&]() { auto* ca = s.agent ? dynamic_cast<CreatureAgent*>(s.agent.get()) : nullptr; auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr; return oc && (size_t)s.word < oc->vocab.size() ? (int)oc->vocab[s.word] : -1; }());
		}
	}

	// developer aid: OPENC2E_TEST_COMPUTER_PULL="N": at tick 60, up to N awake
	// children and adolescents (norns) are set down beside the verb computer
	// (3 3 1); then the presses the computer gets (its word changing) are
	// counted, and at the quit tick each one's words of the computer's
	// known before and after (the pull of words still to learn there)
	if (static const char* k = devenv("OPENC2E_TEST_COMPUTER_PULL"); k && version == 2) {
		static std::vector<std::pair<AgentRef, int>> moved; // and words of the computer known at the start
		static bool done = false;
		static int presses = 0, lastWord = -99;
		auto* computer = [&]() -> Blackboard* {
			for (auto& a : world.agents)
				if (a && a->family == 3 && a->genus == 3 && a->species == 1)
					return dynamic_cast<Blackboard*>(a.get());
			return nullptr;
		}();
		auto knownOfComputer = [&](oldCreature* oc) {
			int n = 0;
			for (size_t i = 0; computer && i < computer->wordCount(); i++)
				if (knowsWord(oc, (int)computer->wordIdAt(i)))
					n++;
			return n;
		};
		auto creatureOfAgent = [](Agent* a) -> oldCreature* {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a) : nullptr;
			return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		};
		if (!done && computer && world.tickcount >= 60) {
			done = true;
			const int want = std::max(1, atoi(k));
			int i = 0;
			for (auto& a : world.agents) {
				oldCreature* oc = creatureOfAgent(a.get());
				if (!oc || a->genus != 1 || !oc->isAlive() || oc->isAsleep() || ((int)oc->getStage() != 1 && (int)oc->getStage() != 2))
					continue;
				float x = computer->x - 60 + 70 * i, y = computer->y + computer->getHeight() - a->getHeight() - 2;
				a->moveTo(x, y);
				moved.push_back({AgentRef(a), knownOfComputer(oc)});
				fmt::print("* COMPUTER PULL set down unid {} stage {} at {:.0f},{:.0f}; knows {} of its {} words\n", a->getUNID(), (int)oc->getStage(), x, y,
					moved.back().second, computer->wordCount());
				if (++i >= want)
					break;
			}
		}
		if (computer && computer->var[0].hasInt()) {
			int w = computer->var[0].getInt();
			if (lastWord != -99 && w != lastWord)
				presses++;
			lastWord = w;
		}
		if (const char* q = devenv("OPENC2E_TEST_QUIT_AFTER_TICKS"); q && done && world.tickcount + 1 == (unsigned int)atoi(q)) {
			fmt::print("* COMPUTER PULL {} presses in {} ticks\n", presses, world.tickcount - 60);
			for (auto& [ref, before] : moved)
				if (oldCreature* oc = creatureOfAgent(ref.get()))
					fmt::print("* COMPUTER PULL unid {} stage {}: knew {}, now knows {} of its words; at {:.0f}\n", ref->getUNID(), (int)oc->getStage(), before, knownOfComputer(oc), ref->x);
		}
	}

	// developer aid: OPENC2E_TEST_TYPE="N,words": at tick N the hand goes beside
	// the selected creature (or the first creature) and the words are typed
	// through the engine's own key handlers, then Enter: the hand's speech
	// bubble opens, fills and is spoken, as when the player types (tests the
	// hand teaching creatures words)
	if (static const char* k = devenv("OPENC2E_TEST_TYPE"); k && version == 2) {
		// (OPENC2E_TEST_TYPE_REPEAT=R types it R times, 30 ticks apart)
		static int times = 0;
		static const int repeat = devenv("OPENC2E_TEST_TYPE_REPEAT") ? std::max(1, atoi(devenv("OPENC2E_TEST_TYPE_REPEAT"))) : 1;
		static unsigned int nextAt = (unsigned int)atoi(k);
		const char* words = strchr(k, ',');
		if (times < repeat && words && world.tickcount >= nextAt) {
			times++;
			nextAt = world.tickcount + 30;
			// (OPENC2E_TEST_TYPE_TO=young: to the youngest living norn, the
			// one knowing fewest words among those; chosen at the first
			// typing, and its words not known yet listed)
			static bool youngPicked = false;
			if (const char* to = devenv("OPENC2E_TEST_TYPE_TO"); to && std::string(to) == "young" && !youngPicked) {
				youngPicked = true;
				std::shared_ptr<Agent> best;
				int bestStage = 99, bestKnown = 1 << 30;
				for (auto& a : world.agents) {
					auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
					auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
					if (!oc || a->genus != 1 || !oc->isAlive())
						continue;
					int stage = (int)oc->getStage(), known = wordsKnown(oc);
					if (stage < bestStage || (stage == bestStage && known < bestKnown)) {
						best = a;
						bestStage = stage;
						bestKnown = known;
					}
				}
				if (best) {
					world.selectedcreature = best;
					std::string unknown;
					auto* oc = dynamic_cast<oldCreature*>(dynamic_cast<CreatureAgent*>(best.get())->getCreature());
					for (size_t w = 0; w < wordlist.size(); w++)
						if (!knowsWord(oc, (int)w))
							unknown += " " + wordlist[w];
					fmt::print("* TEST TYPE TO young: unid {} stage {} knows {} words; not yet:{}\n", best->getUNID(), bestStage, bestKnown, unknown);
				}
			}
			Agent* c = world.selectedcreature.get();
			if (!c)
				for (auto& a : world.agents)
					if (a && dynamic_cast<CreatureAgent*>(a.get())) {
						c = a.get();
						break;
					}
			if (c && world.hand()) {
				world.hand()->moveTo(c->x + c->getWidth() + 10, c->y - 20);
				for (const char* ch = words + 1; *ch; ch++) {
					BackendEvent e;
					e.type = eventtextinput;
					e.text = std::string(1, *ch);
					handleTextInput(e);
				}
				BackendEvent ret;
				ret.type = eventrawkeydown;
				ret.key = OPENC2E_KEY_RETURN;
				handleRawKeyDown(ret);
				// how well it knows each typed word now (0-255; known from WORD_KNOWN)
				std::string known;
				if (auto* ca = dynamic_cast<CreatureAgent*>(c))
					if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()))
						for (size_t w = 0; w < wordlist.size(); w++) {
							std::string word = wordlist[w];
							while (!word.empty() && word.back() == ' ')
								word.pop_back();
							std::string t = std::string(" ") + (words + 1) + " ";
							if (!word.empty() && t.find(" " + word + " ") != std::string::npos)
								known += fmt::format(" {}={}", word, w < oc->vocab.size() ? (int)oc->vocab[w] : 0);
						}
				fmt::print("* TEST TYPE tick {} ({} of {}): typed \"{}\" beside creature {} at {:.0f},{:.0f}{}; vocabulary:{}\n", world.tickcount, times, repeat,
					words + 1, c->getUNID(), c->x, c->y, c->isDying() ? " (dying)" : "", known);
			}
		}
	}

	// developer aid: OPENC2E_TEST_MIDDLE_DRAG=N: from tick N, a middle-button
	// drag across the view sent as the system's own mouse events (through the
	// backend and the interface, as a real one comes): the button down, a
	// move each tick for 40 ticks, then the button up
	// ("N,ZOOM,FILE" sets that zoom first and saves pictures mid-drag and
	// after it, FILE-during.bmp and FILE-after.bmp)
	if (static const char* k = devenv("OPENC2E_TEST_MIDDLE_DRAG"); k) {
		static unsigned int last = 0;
		unsigned int n = (unsigned int)atoi(k), t = world.tickcount;
		float z = 0;
		char shot[400] = "";
		sscanf(k, "%*d,%f,%399s", &z, shot);
		if (t == n && z > 0)
			setZoom(z);
		if (shot[0] && t != last && (t == n + 20 || t == n + 50))
			get_backend()->requestScreenshot(fmt::format("{}-{}.bmp", shot, t == n + 20 ? "during" : "after"));
		if (t != last && t >= n && t <= n + 41) {
			last = t;
			float x = 500.0f + (t - n) * 6, y = 380.0f + (t - n) * 2;
			SDL_Event ev{};
			if (t == n || t == n + 41) {
				ev.type = t == n ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
				ev.button.button = SDL_BUTTON_MIDDLE;
				ev.button.down = t == n;
				ev.button.x = x;
				ev.button.y = y;
			} else {
				ev.type = SDL_EVENT_MOUSE_MOTION;
				ev.motion.state = SDL_BUTTON_MASK(SDL_BUTTON_MIDDLE);
				ev.motion.x = x;
				ev.motion.y = y;
				ev.motion.xrel = 6;
				ev.motion.yrel = 2;
			}
			SDL_PushEvent(&ev);
			fmt::print("* TEST MIDDLE DRAG tick {}: pointer {},{} camera {},{} zoom {}\n", t, world.hand()->pointerX(), world.hand()->pointerY(), camera->getX(), camera->getY(), zoom);
		}
	}
	// developer aid: OPENC2E_TEST_BLACKBOARDS=N, at world tick N, lists the
	// world's blackboards (teaching machines): classifier, place, attributes
	if (static const char* k = devenv("OPENC2E_TEST_BLACKBOARDS"); k && world.tickcount == (unsigned int)atoi(k))
		for (auto& a : world.agents)
			if (a && dynamic_cast<Blackboard*>(a.get()))
				fmt::print("* BLACKBOARD {} {} {} at {:.0f},{:.0f} size {}x{} attr {}\n", (int)a->family, (int)a->genus, a->species, a->x, a->y,
					a->getWidth(), a->getHeight(), (int)a->attr);

	// developer aid: OPENC2E_TEST_KIN=N, at world tick N, prints for each
	// pair of living creatures whether they are close kin and barred as mates
	if (static const char* k = devenv("OPENC2E_TEST_KIN"); k && world.tickcount == (unsigned int)atoi(k)) {
		std::vector<CreatureAgent*> all;
		for (auto& a : world.agents)
			if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr; ca && ca->getCreature()->isAlive())
				all.push_back(ca);
		for (size_t i = 0; i < all.size(); i++)
			for (size_t j = i + 1; j < all.size(); j++) {
				std::string mi = world.history->findMoniker(all[i]->getCreature()->getGenome());
				std::string mj = world.history->findMoniker(all[j]->getCreature()->getGenome());
				fmt::print("* TEST KIN {} {} and {} {}: kin {} barred {}\n", mi, all[i]->getCreature()->isFemale() ? "F" : "M", mj,
					all[j]->getCreature()->isFemale() ? "F" : "M", closeKin(mi, mj) ? 1 : 0, kinBarred(all[i], all[j]) ? 1 : 0);
			}
	}

	// developer aid: OPENC2E_WATCH_C1POP=N, every N world ticks: how many
	// living creatures of each kind are in Old Albia (below C2's map foot)
	// and above, how many went down or came up since, their mean hunger and
	// boredom down there and above, and the objects down there by category
	if (static const char* const k = devenv("OPENC2E_WATCH_C1POP"); k && atoi(k) > 0 && world.tickcount % (unsigned)atoi(k) == 0) {
		static std::map<int, bool> below; // creature UNID: below last time
		static int downs = 0, ups = 0;
		int n[3][2] = {}, stages[7][2] = {};
		float hunger[2] = {}, bored[2] = {}, cnt[2] = {};
		std::map<int, int> things;
		for (auto& a : world.agents) {
			if (!a || a->isDying())
				continue;
			const bool low = a->y + a->getHeight() / 2.0f >= C1Layer::MAP_FOOT;
			if (auto* ca = dynamic_cast<CreatureAgent*>(a.get())) {
				Creature* c = ca->getCreature();
				if (!c->isAlive() || a->genus < 1 || a->genus > 3)
					continue;
				n[a->genus - 1][low]++;
				if (auto* oc = dynamic_cast<oldCreature*>(c); oc && a->genus == 1) {
					stages[std::min(6, (int)c->getStage())][low]++;
					hunger[low] += oc->getDrive(2), bored[low] += oc->getDrive(10), cnt[low]++;
				}
				auto it = below.find(a->getUNID());
				if (it != below.end() && it->second != low)
					(low ? downs : ups)++;
				below[a->getUNID()] = low;
			} else if (low && a->category >= 0)
				things[a->category]++;
		}
		std::string th;
		for (auto& [cat, m] : things) {
			std::string w = (size_t)Language::wordOfKind(cat) < wordlist.size() ? wordlist[Language::wordOfKind(cat)] : std::string("?");
			while (!w.empty() && (w.back() == ' ' || w.back() == '\r'))
				w.pop_back();
			th += fmt::format(" {}({}):{}", cat, w, m);
		}
		fmt::print("* C1POP t{} norns {}/{} grendels {}/{} ettins {}/{} (Old Albia/above); norn stages below {} {} {} {} {} {} {}; went down {} came up {}; norn hunger {:.2f}/{:.2f} boredom {:.2f}/{:.2f}; things below by category:{}\n",
			world.tickcount, n[0][1], n[0][0], n[1][1], n[1][0], n[2][1], n[2][0], stages[0][1], stages[1][1], stages[2][1], stages[3][1], stages[4][1], stages[5][1], stages[6][1], downs, ups,
			cnt[1] ? hunger[1] / cnt[1] / 255.0f : 0.0f, cnt[0] ? hunger[0] / cnt[0] / 255.0f : 0.0f, cnt[1] ? bored[1] / cnt[1] / 255.0f : 0.0f, cnt[0] ? bored[0] / cnt[0] / 255.0f : 0.0f, th);
	}

	// developer aid: OPENC2E_TEST_C1MOVE=n: at world tick 20, the first n
	// living norns past babyhood are moved into Old Albia, by the foot of
	// the way down (to see how they fare there, however they got there)
	if (static const char* const k = devenv("OPENC2E_TEST_C1MOVE"); k && world.tickcount == 20) {
		int left = atoi(k), i = 0;
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			if (!ca || a->genus != 1 || !ca->getCreature()->isAlive() || ca->getCreature()->getStage() < 1 || left <= 0)
				continue;
			a->moveTo(4300 + 25 * (i++ % 8), 2860 - a->getHeight(), true);
			left--;
			fmt::print("* TEST C1MOVE {} into Old Albia at ({:.0f}, {:.0f})\n", world.history->findMoniker(ca->getCreature()->getGenome()), a->x, a->y);
		}
	}

	// developer aid: OPENC2E_TEST_C1LINE=N[,press]: at world tick N, prints
	// each living norn's head breed and whether it is of a C1 norn line
	// (c1NornLine); with press, a norn not of one presses the way down's
	// nub (2 21 150) at N, and one of a C1 line at N + 30; with make (N,
	// press,make or N,,make), at N - 5 a living norn with a child alive has
	// its genes' looks made Purple Mountain's (in memory, not saved)
	if (static const char* const k = devenv("OPENC2E_TEST_C1LINE"); k) {
		static const unsigned int at = (unsigned int)atoi(k);
		static const bool press = strstr(k, ",press") != nullptr;
		static const bool make = strstr(k, "make") != nullptr;
		if (make && world.tickcount + 5 == at) {
			for (auto& a : world.agents) {
				auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
				if (!ca || a->genus != 1 || !ca->getCreature()->isAlive())
					continue;
				std::string m = world.history->findMoniker(ca->getCreature()->getGenome());
				monikerData& d = world.history->getMoniker(m);
				std::shared_ptr<genomeFile> pg;
				std::string parent;
				for (const std::string* p : {&d.mother, &d.father})
					if (!p->empty() && world.history->hasMoniker(*p) && (pg = world.history->getMoniker(*p).genome.lock())) {
						parent = *p;
						break;
					}
				if (!pg)
					continue;
				for (auto& gn : pg->genes)
					if (auto* ag = dynamic_cast<creatureAppearanceGene*>(gn.get()))
						ag->species = 0, ag->variant = 4;
				fmt::print("* TEST C1LINE made {} (a parent of {}) Purple Mountain\n", parent, m);
				break;
			}
		}
		if (world.tickcount == at || (press && (world.tickcount == at + 25 || world.tickcount == at + 330)))
			fmt::print("* TEST C1LINE tick {}: Old Albia state {}\n", world.tickcount, C1Layer::state());
		if (world.tickcount == at || (press && world.tickcount == at + 30)) {
			CreatureAgent* pick = nullptr;
			for (auto& a : world.agents) {
				auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
				if (!ca || a->genus != 1 || !ca->getCreature()->isAlive())
					continue;
				bool line = c1NornLine(ca);
				if (world.tickcount == at)
				{
					std::string looks;
					for (auto& gn : ca->getCreature()->getGenome()->genes)
						if (auto* ag = dynamic_cast<creatureAppearanceGene*>(gn.get()))
							looks += fmt::format(" {}:{}/{}", (int)ag->part, (int)ag->species, (int)ag->variant);
					fmt::print("* TEST C1LINE {} line {} looks{}\n", world.history->findMoniker(ca->getCreature()->getGenome()), line ? 1 : 0, looks);
				}
				if (!pick && line == (world.tickcount != at))
					pick = ca;
			}
			if (press && pick)
				for (auto& a : world.agents)
					if (a && a->family == 2 && a->genus == 21 && a->species == 150) {
						fmt::print("* TEST C1LINE {} (line {}) presses the nub\n", world.history->findMoniker(pick->getCreature()->getGenome()), c1NornLine(pick) ? 1 : 0);
						a->queueScript(1, AgentRef(dynamic_cast<Agent*>(pick)));
					}
		}
	}

	// developer aid: OPENC2E_TEST_MATE=N, at world tick N, has the first
	// grown female and male of a genus mate (MATE's path: tryConceive)
	if (static const char* k = devenv("OPENC2E_TEST_MATE"); k && world.tickcount == (unsigned int)atoi(k)) {
		CreatureAgent *she = nullptr, *he = nullptr;
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			if (!ca || !ca->getCreature()->isAlive() || ca->getCreature()->getStage() < 2)
				continue;
			if (ca->getCreature()->isFemale() && !she)
				she = ca;
			else if (!ca->getCreature()->isFemale() && !he && (!she || dynamic_cast<Agent*>(she)->genus == a->genus))
				he = ca;
		}
		fmt::print("* TEST MATE: {}\n", tryConceive(she, he) ? "conceived" : "no");
	}
	// developer aid: OPENC2E_TEST_WHEEL_PAN="N,ZOOM,FILE": at tick N the zoom
	// is set and the pointer put at 500,380; then 20 ticks of scrolling (as a
	// TrackPoint's middle button + stick sends, or a wheel), the pointer not
	// moving; FILE.bmp is the picture after
	if (static const char* k = devenv("OPENC2E_TEST_WHEEL_PAN"); k) {
		static unsigned int last = 0;
		unsigned int n = (unsigned int)atoi(k), t = world.tickcount;
		float z = 1;
		char shot[400] = "";
		sscanf(k, "%*d,%f,%399s", &z, shot);
		if (t != last && t >= n && t <= n + 22) {
			last = t;
			SDL_Event ev{};
			if (t == n) {
				setZoom(z);
				ev.type = SDL_EVENT_MOUSE_MOTION;
				ev.motion.x = 500;
				ev.motion.y = 380;
			} else if (t <= n + 20) {
				ev.type = SDL_EVENT_MOUSE_WHEEL;
				ev.wheel.x = 0.5f;
				ev.wheel.y = -0.3f;
				// (OPENC2E_TEST_WHEEL_XY="X,Y": other amounts per tick)
				if (const char* xy = devenv("OPENC2E_TEST_WHEEL_XY"))
					sscanf(xy, "%f,%f", &ev.wheel.x, &ev.wheel.y);
				// (OPENC2E_TEST_WHEEL_MOD=shift|ctrl|alt: as if that key were held)
				if (const char* m = devenv("OPENC2E_TEST_WHEEL_MOD"))
					SDL_SetModState(!strcmp(m, "shift") ? SDL_KMOD_LSHIFT : !strcmp(m, "ctrl") ? SDL_KMOD_LCTRL : !strcmp(m, "alt") ? SDL_KMOD_LALT : SDL_KMOD_NONE);
				ev.wheel.mouse_x = 500;
				ev.wheel.mouse_y = 380;
			}
			if (ev.type)
				SDL_PushEvent(&ev);
			if (t == n + 22 && shot[0])
				get_backend()->requestScreenshot(fmt::format("{}.bmp", shot));
			fmt::print("* TEST WHEEL PAN tick {}: hand {},{} camera {},{}\n", t, world.hand()->pointerX(), world.hand()->pointerY(), camera->getX(), camera->getY());
		}
	}
	// developer aid: OPENC2E_TEST_CREATURE_ZONES=N prints, at tick N, the
	// selected creature as the hand finds it, every 2 px: P pet, S spank,
	// B the rest of the body and legs (push), a letter for any other part,
	// '.' see-through
	if (static const char* k = devenv("OPENC2E_TEST_CREATURE_ZONES"); k && world.tickcount == (unsigned int)atoi(k)) {
		if (auto* sk = dynamic_cast<SkeletalCreature*>(world.selectedcreature.get())) {
			fmt::print("* ZONES creature at {:.0f},{:.0f} {}x{}\n", sk->x, sk->y, sk->getWidth(), sk->getHeight());
			for (int yy = -4; yy < (int)sk->getHeight() + 4; yy += 2) {
				std::string row;
				for (int xx = -4; xx < (int)sk->getWidth() + 4; xx += 2) {
					float wx = sk->x + xx, wy = sk->y + yy;
					int act = sk->handleClick(wx, wy), p = sk->partUnder(wx, wy);
					row += act == 1 ? 'P' : act == 0 ? 'S' : SkeletalCreature::bodyOrLeg(p) ? 'B' : p < 0 ? '.' : (char)('a' + p);
				}
				fmt::print("*   {}\n", row);
			}
		}
	}
	// developer aid: OPENC2E_TEST_ZONE_CLICK="N,Z[,push]": at tick N, clicks
	// the selected creature with the hand at the middle of its zone Z (P pet,
	// S spank, B the rest of the body and legs; ",push" with the push hand
	// on, ",hover" to leave the hand there without clicking), printing what
	// happened
	if (static const char* k = devenv("OPENC2E_TEST_ZONE_CLICK"); k && world.hand()) {
		int n = 0;
		char z = 0;
		// (the selected creature, or, when it is riding or carried, hidden
		// from the view, the first creature that is not; kept for later ticks)
		// (",@X,Y" anywhere in it: the free creature nearest that point)
		static AgentRef zoneTarget;
		if (!zoneTarget && sscanf(k, "%d", &n) == 1 && world.tickcount >= (unsigned int)n) {
			Agent* sel = world.selectedcreature.get();
			float ax = 0, ay = 0;
			const char* at = strchr(k, '@');
			if (at && sscanf(at + 1, "%f,%f", &ax, &ay) == 2) {
				float best = 1e18f;
				for (auto& a : world.agents)
					if (a && dynamic_cast<SkeletalCreature*>(a.get()) && !a->invehicle && !a->carriedby) {
						float d = (a->x - ax) * (a->x - ax) + (a->y - ay) * (a->y - ay);
						if (d < best)
							best = d, zoneTarget = AgentRef(a);
					}
			} else if (sel && !sel->invehicle && !sel->carriedby)
				zoneTarget = AgentRef(sel);
			else
				for (auto& a : world.agents)
					if (a && dynamic_cast<SkeletalCreature*>(a.get()) && !a->invehicle && !a->carriedby && a->family == 4) {
						zoneTarget = AgentRef(a);
						break;
					}
		}
		if (sscanf(k, "%d,%c", &n, &z) == 2 && (world.tickcount == (unsigned int)n || (strstr(k, "hover") && world.tickcount > (unsigned int)n)))
			if (auto* sk = dynamic_cast<SkeletalCreature*>(zoneTarget.get())) {
				float sx = 0, sy = 0;
				int cnt = 0;
				for (int yy = 0; yy < (int)sk->getHeight(); yy++)
					for (int xx = 0; xx < (int)sk->getWidth(); xx++) {
						float wx = sk->x + xx + 0.5f, wy = sk->y + yy + 0.5f;
						int act = sk->handleClick(wx, wy), p = sk->partUnder(wx, wy);
						char c = act == 1 ? 'P' : act == 0 ? 'S' : SkeletalCreature::bodyOrLeg(p) ? 'B' : '.';
						if (c == z)
							sx += wx, sy += wy, cnt++;
					}
				if (cnt) {
					sx /= cnt, sy /= cnt;
					bool push = strstr(k, "push") != nullptr;
					world.handPush = push;
					float vx0 = sk->x;
					auto* hand = dynamic_cast<PointerAgent*>(world.hand());
					hand->moveTo(sx - (hand->pointerX() - hand->x), sy - (hand->pointerY() - hand->y));
					// ",hover": the creature kept in the middle of the view
					// and the hand over the zone, no click (for snapshots of
					// what the hand shows there)
					if (strstr(k, "hover")) { // (every tick from N on: the view and hand follow the creature)
						camera->moveTo((int)(sx - camera->getWidth() / 2), (int)(sy - camera->getHeight() / 2), jump);
						hand->moveTo(sx - (hand->pointerX() - hand->x), sy - (hand->pointerY() - hand->y));
						CompoundPart* under = world.partAt(sx, sy);
						fmt::print("* ZONE HOVER {} at {:.0f},{:.0f} (zoom {:.2f}): overlay {}, part under hand {}\n", z, sx, sy, zoom,
							hand->overlayPart() ? "shown" : "none", under ? under->getParent()->identify() : std::string("nothing"));
					} else {
						BackendEvent e{};
						e.type = eventmousebuttondown;
						e.button = buttonleft;
						hand->handleEvent(e);
						e.type = eventmousebuttonup;
						hand->handleEvent(e);
						auto* hp = dynamic_cast<SpritePart*>(hand->part(0));
						unsigned int hpose = hp ? hp->getPose() : 0;
						fmt::print("* ZONE CLICK {} at {:.0f},{:.0f} ({} px of it): handleClick {} part {}{}\n", z, sx, sy, cnt, sk->handleClick(sx, sy), sk->partUnder(sx, sy),
							push ? fmt::format(", push hand: {} (hand pose {})", hpose == 8 || hpose == 10 ? "shoved" : "not shoved", hpose) : std::string());
					}
					(void)vx0;
				} else
					fmt::print("* ZONE CLICK {}: none on this creature\n", z);
			}
	}
	// developer aid: OPENC2E_FOOD_CENSUS=N: at session tick N, every object
	// that smells of food (its eat script nourishes), by classifier: how
	// many, how many edible as they are now (edibleNow), how many carried,
	// and where (for "why is food left uneaten", 2026-11-16)
	if (static const char* k = devenv("OPENC2E_FOOD_CENSUS"); k && world.tickcount == (unsigned int)atoi(k)) {
		struct Tally {
			int n = 0, edible = 0, carried = 0;
			std::string where;
		};
		std::map<std::tuple<int, int, int>, Tally> t;
		for (auto& a : world.agents) {
			if (!a || a->isDying() || a->family == 4 || edibleScent(a.get()) <= 0)
				continue;
			auto& e = t[{(int)a->family, (int)a->genus, a->species}];
			e.n++;
			if (edibleNow(a.get()) > 0)
				e.edible++;
			if (a->carriedby)
				e.carried++;
			if (e.n <= 4)
				e.where += fmt::format(" {:.0f},{:.0f}", a->x, a->y + a->getHeight());
		}
		for (auto& [c, e] : t)
			fmt::print("* FOOD CENSUS {} {} {}: {} ({} edible now, {} carried) at{}\n", std::get<0>(c), std::get<1>(c), std::get<2>(c), e.n, e.edible, e.carried, e.where);
	}
	// C2: a census of the creatures and their food (owner, 2026-11-16: "add a
	// logger", to see hunger across seasons and overnight; a single sample
	// misled, as the hungry share swings widely in minutes). Every
	// OPENC2E_CENSUS_EVERY ticks (3000, about 5 minutes at 10 a second) a
	// row is added to census.csv in the world's folder and a line printed:
	// season, creatures, how many hungry (Hunger 150+) and starving (216+,
	// what counts as starvation at death), by life stage (adults: stage 4),
	// eggs, edible food lying within reach of the floor, and deaths by
	// cause since the last row. OPENC2E_CENSUS_EVERY=0 turns it off.
	if (version == 2 && world.map && !currentworlddir.empty()) {
		static const long every = devenv("OPENC2E_CENSUS_EVERY") ? atol(devenv("OPENC2E_CENSUS_EVERY")) : 3000;
		static unsigned int lastCensus = 0;
		if (every > 0 && world.tickcount >= lastCensus + (unsigned int)every) {
			lastCensus = world.tickcount;
			int creatures = 0, hungry = 0, starving = 0, adults = 0, adultsHungry = 0, eggs = 0, food = 0;
			// the population's mind genes and gene-given temperament, on
			// average (genes.csv: to watch them drift over generations)
			std::array<double, NUM_MIND_GENES> mindSum{};
			std::array<double, 6> shiftSum{};
			for (auto& a : world.agents) {
				if (!a || a->isDying())
					continue;
				if (a->family == 2 && a->genus == 5 && (a->species == 2 || a->species == 3)) {
					eggs++;
					continue;
				}
				if (auto* ca = dynamic_cast<CreatureAgent*>(a.get())) {
					auto* c = dynamic_cast<oldCreature*>(ca->getCreature());
					if (!c || !c->isAlive())
						continue;
					creatures++;
					for (int i = 0; i < NUM_MIND_GENES; i++)
						mindSum[i] += c->mindGenes.z[i];
					for (int i = 0; i < 6; i++)
						shiftSum[i] += c->geneShift[i];
					int h = c->getDrive(2);
					bool adult = (int)c->getStage() == 4;
					adults += adult;
					if (h >= 150) {
						hungry++;
						adultsHungry += adult;
					}
					if (h >= 216)
						starving++;
					continue;
				}
				if (a->family != 2 || a->carriedby || edibleNow(a.get()) <= 0.0f)
					continue;
				auto r = world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f);
				if (r && r->floorYatX(a->x + a->getWidth() / 2.0f) - (a->y + a->getHeight()) <= 60.0f)
					food++;
			}
			auto& deaths = censusDeaths();
			auto take = [&](const char* k) {
				int n = deaths.count(k) ? deaths[k] : 0;
				return n;
			};
			int dStarve = take("starvation"), dDrown = take("drowning"), dOld = take("old age"), dOther = 0;
			for (auto& [k, n] : deaths)
				if (k != "starvation" && k != "drowning" && k != "old age")
					dOther += n;
			deaths.clear();
			std::filesystem::path csv = currentworlddir / "census.csv";
			std::error_code ec;
			bool fresh = !std::filesystem::exists(csv, ec);
			std::ofstream out(csv, std::ios::app | std::ios::binary);
			if (fresh)
				out << "time,world tick,season,year,creatures,hungry,starving,adults,adults hungry,eggs,food in reach,died starving,died drowning,died old,died other\n";
			std::time_t now = std::time(nullptr);
			char stamp[32];
			std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", std::localtime(&now));
			out << fmt::format("{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\n", stamp, world.worldtickcount, world.season, world.year, creatures, hungry, starving,
				adults, adultsHungry, eggs, food, dStarve, dDrown, dOld, dOther);
			{
				std::filesystem::path gcsv = currentworlddir / "genes.csv";
				bool gfresh = !std::filesystem::exists(gcsv, ec);
				std::ofstream gout(gcsv, std::ios::app | std::ios::binary);
				if (gfresh) {
					gout << "time,world tick,season,year,creatures";
					for (int i = 0; i < NUM_MIND_GENES; i++)
						gout << "," << MindGeneSet::name(i);
					for (int i = 0; i < 6; i++)
						gout << ",genes: " << Temperaments::traitName(i);
					gout << "\n";
				}
				gout << stamp << "," << world.worldtickcount << "," << world.season << "," << world.year << "," << creatures;
				for (int i = 0; i < NUM_MIND_GENES; i++)
					gout << fmt::format(",{:.3f}", creatures ? mindSum[i] / creatures : 0.0);
				for (int i = 0; i < 6; i++)
					gout << fmt::format(",{:.3f}", creatures ? shiftSum[i] / creatures : 0.0);
				gout << "\n";
			}
			fmt::print("* CENSUS season {} year {}: {} creatures, {} hungry ({:.0f}%), {} starving; adults {} ({} hungry); {} eggs; {} food in reach; died: {} starving, {} drowning, {} old, {} other\n",
				world.season, world.year, creatures, hungry, creatures ? 100.0 * hungry / creatures : 0.0, starving, adults, adultsHungry, eggs, food, dStarve, dDrown, dOld, dOther);
		}
	}
	// developer aid: OPENC2E_TEST_PINCH="N,scale,count": from tick N, one SDL
	// pinch update of that scale each tick, count of them, printing the zoom
	if (static const char* k = devenv("OPENC2E_TEST_PINCH"); k) {
		static unsigned int last = 0;
		int n = 0, count = 0;
		float sc = 1;
		if (sscanf(k, "%d,%f,%d", &n, &sc, &count) == 3 && world.tickcount != last && world.tickcount >= (unsigned int)n &&
			world.tickcount <= (unsigned int)(n + count)) {
			last = world.tickcount;
			fmt::print("* TEST PINCH tick {}: zoom {:.2f} camera {},{}\n", world.tickcount, zoom, camera->getX(), camera->getY());
			if (world.tickcount < (unsigned int)(n + count)) {
				SDL_Event ev{};
				ev.type = SDL_EVENT_PINCH_UPDATE;
				ev.pinch.scale = sc;
				SDL_PushEvent(&ev);
			}
		}
	}
	// developer aid: OPENC2E_TEST_EGG_DROP=N: at session tick N a creature
	// egg (2 5 2, no genome) appears by the incubator, and 10 ticks later it
	// gets the dropped event (5) from the hand, as when the hand puts it down
	if (static const char* k = devenv("OPENC2E_TEST_EGG_DROP"); k) {
		unsigned int n = (unsigned int)atoi(k);
		if (world.tickcount == n) {
			std::string err = executeNetwork("new: simp eggs 8 0 2000 0\nsetv cls2 2 5 2\nsetv attr 195\nmvto 5100 750\nsetv grav 1\n");
			fmt::print("* TEST EGG DROP: egg made{}\n", err.empty() ? "" : ": " + err);
		} else if (world.tickcount == n + 10) {
			for (auto& a : world.agents)
				if (a && a->family == 2 && a->genus == 5 && a->species == 2) {
					fmt::print("* TEST EGG DROP: dropped event: {}\n", a->queueScript(5, world.hand()) ? "ran" : "no script");
					break;
				}
		}
	}
	// developer aid: OPENC2E_TEST_LAY=N, at world tick N, has the first
	// pregnant creature lay her egg now (the world's egg-laying involuntary
	// action, creature event 65)
	if (static const char* k = devenv("OPENC2E_TEST_LAY"); k && world.tickcount == (unsigned int)atoi(k)) {
		bool laid = false;
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			if (!ca || !ca->getCreature()->isAlive() || a->babymoniker == 0)
				continue;
			laid = a->queueScript(65);
			fmt::print("* TEST LAY: {} at {:.0f},{:.0f}: {}\n", world.history->findMoniker(ca->getCreature()->getGenome()), a->x, a->y, laid ? "laying" : "no script");
			break;
		}
		if (!laid)
			fmt::print("* TEST LAY: no pregnant creature\n");
	}
	// What the hand or a creature holds is set at its grip again each tick,
	// after the scripts: an object's own script can turn it to another
	// picture with its grip elsewhere (the toy gun turns to face the way it
	// is carried), and it was set by the new picture's grip only when its
	// carrier next moved; until then it hung up to 70 px off (owner's
	// screencast, 2026-11-27)
	if (engine.version == 2)
		for (auto& a : world.agents)
			if (a && a->carrying && (a.get() == world.hand() || dynamic_cast<CreatureAgent*>(a.get())))
				a->reattachCarried();
	if (devenv("OPENC2E_DUMP_AGENT_EVERY_TICK")) {
		fmt::print("* Tick {}\n", world.tickcount);
		dumpAgents();
	}

	// keep the camera on a followed agent (View > Track Norn, the toolbar's
	// follow button, CAOS camera tracking); before, it only centred once
	camera->tick();

	// update sounds
	soundmanager.tick();

	// play C1 background wavs and MNG and MIDI music
	musicmanager->tick();

	// update our data for things like pace, race, ticktime, etc
	ticktimes[ticktimeptr] = get_ticks_msec() - tickdata;
	ticktimeptr++;
	if (ticktimeptr == 10)
		ticktimeptr = 0;
	float avgtime = 0;
	for (unsigned int ticktime : ticktimes)
		avgtime += ((float)ticktime / world.ticktime);
	world.pace = avgtime / 10;

	world.race = get_ticks_msec() - lasttimestamp;
	lasttimestamp = get_ticks_msec();
}

// developer aid (the trailer, owner 2026-11-21): OPENC2E_DIRECTOR=FILE, a
// list of timed instructions, one a line, "SECONDS INSTRUCTION ...", the time
// in seconds of real time from the end of startup ('#' starts a comment):
//   zoom Z            the view's zoom (keeps the middle where it is)
//   cam X Y           the view's middle jumps to world X, Y
//   pan X Y           the view's middle glides to world X, Y
//   follow MONIKER    the view follows that creature, by moniker or name, or
//                     "marked", the creature a caos cue marked with OV97 = 1
//                     ("follow off" stops)
//   followkind F G S  the view follows the first object of that kind (a
//                     lift, say), once there is one
//   followstyle S     how the view follows: edge or center (saved, as in
//                     Preferences > Display)
//   select MONIKER    that creature is the one chosen (for the kits); "select
//                     pregnant": the first carrying an egg
//   bars off|on       the toolbar, status bar and scroll bars hidden or shown
//   kit ID [PAGE]     opens a kit (health, breeders, owners, ecology...) at a page
//   kits off          closes the kits
//   help TOPIC[|WORDS] the Help opened at a topic, the search box filled in
//                     with WORDS; "help off" closes it
//   kitpos ID X Y     the kit's window to X, Y (in the game window, or on the
//                     desktop with kits in their own windows)
//   say X Y TEXT      the hand goes to world X, Y and says it
//   caos TEXT         runs CAOS (as the world's additions run)
//   interbreed WHICH  Preferences' "Species that interbreed": none, all,
//                     norns-grendels, norns-ettins, ettins-grendels
//   hatchcross A B N X Y  N babies of two genome files, each crossed afresh
//   lightning KEY [DURATION] [inherit]  a lightning effect or gift from the
//                     catalogue (Lightning.h: "giant", "polyglot") given to
//                     the creature chosen, for a duration ("hour", "day",
//                     "forever"...; nature's if none); "lightning undo KEY",
//                     "lightning bolt" (nature's odds), "lightning raise"
//                     (the chosen body), "lightning list" (what it has),
//                     "lightning scale F" (its clocks' rate)
//   experiment splices N | unlock | status   the Cryolab's unlock
//                     (Experiments.h): the splice count set, unlocked now,
//                     or printed; and the cryo cabinet: "experiment put
//                     [WHO]" (the chosen creature, or WHO, a moniker or a
//                     name, let go by the hand in it), "bring WHO [X [Y]]"
//                     (set on the lab floor, or the floor at Y), "close" (a click on it), "add KEY [DURATION]
//                     [inherit]", "zap", "raise", "repair", "undo KEY" (a
//                     change waiting), "thaw quick|slow"; recipes (Recipes.h):
//                     "recipe KEY [OPTION=CHOICE ...] [DURATION] [inherit]"
//                     (waiting for the frozen one), "unrecipe KEY", "give
//                     WHO KEY [...]" (at once, anywhere), "take WHO KEY",
//                     "recipes [WHO]" (printed); "lay WHO" (she lays her egg now);
//                     "hurt VICTIM BY" (a blow from BY: pain and punishment);
//                     "kiss A B" (A kisses B: a hive may take one in, Hive.h);
//                     Assimilation (Assimilation.h): "infect WHO FROM" (WHO
//                     catches FROM's germ now), "turn WHO" (its next part
//                     turns now), "cure WHO" (cured now, as the Cryolab's
//                     undo), "assim [WHO]" (each one turning, printed),
//                     "unturn" (the frozen one's cure waiting for the thaw)
//   inject NAME       the Agent Injector's Add to world (by its name in the list);
//                     "uninject NAME": its Remove from world
//   event WHO N [FOCUS]  that creature runs its script for event N now (3 a
//                     slap, 2 a tickle, 64 a flinch, 66 a sneeze, 67 a
//                     cough), its attention first put on FOCUS, another
//                     creature (17 then kisses them); with
//                     OPENC2E_WATCH_KIND_SOUNDS, to hear each kind's own
//                     sounds (KindSounds.h)
//   chem WHO N AMOUNT a chemical raised (negative: lowered) in that creature
//                     (a moniker or a name; "all": every creature; "marked":
//                     see follow); AMOUNT 0 prints its level
//   mind WHO LINE     a line of saved mind state added to that creature's mind (NOW: its mind's tick, HEREX
//                     and HEREY where it is; WHO may be "selected")
//   c1open 0|1        Preferences' Old Albia box unticked or ticked
//   die [oldage]      the creature chosen dies (of old age)
//   find F G S        prints where each object of that kind is (0: any)
//   dumprooms X0,Y0,X1,Y1  prints the rooms over that area, as
//                     OPENC2E_DUMP_ROOMS does at the first tick
//   quit              ends the run (saved only as quitting saves: not with
//                     --no-autosave)
//   click X Y         the hand's left button at world X, Y (rclick: right);
//                     "click on F G S" at the middle of an object of that kind,
//                     "click followed" on the creature followed, "click here"
//                     where the hand is
//   hold WHO F G S    that creature picks up the nearest object of that kind
//                     (its pickup, as the creature's "get" runs it)
//   eat WHO F G S     that creature eats the nearest object of that kind (its
//                     eat script, as the creature's "eat" sends it); "push
//                     WHO F G S" pushes it (its activate 1 script)
//   hand WHO DX DY    the hand's pointer DX, DY from the middle of that
//                     creature (a moniker or a name), without a click
//                     (then "type" speaks there)
//   rename MONIKER NAME that creature's name
//   hover X Y         the hand at world X, Y ("hover view X Y": at the
//                     window's X, Y), without a click
//   clip WHAT         Help > Record a Clip: start, stop, last (save the last
//                     thirty seconds), keep on|off, window (opens it), or
//                     memory (prints what its pictures take)
//   windowsize W H    the game window made that size
//   fkey N            the function key N pressed on the world, as the Keys tab
//                     has it
//   smooth on|off     smooth movement on or off
//   rate N            View > Creature Frame Rate set to N (saved)
//   steps K           creatures drawn K steps a tick (0: every frame)
//   shot FILE         a picture of the window (BMP)
//   font F            the world's letters: original, 12, 10 or 8 (saved)
//   type TEXT         the letters typed on the keyboard, then Return
//   letters TEXT      letters typed on the keyboard, without Return ("type"
//                     adds Return)
//   uitype TEXT       the letters typed into the kits and menus (the text box
//                     clicked with uiclick), without Return
//   savewords NAME    the words in use saved as a custom list
//   datafolder PATH   as if Preferences > Files > Change... chose PATH (the
//                     move dialog opens; "usual": Move back there);
//                     "backupsfolder PATH" the same for world backups
//                     ("usual": back in the folder above)
//   datamove B        a press of the move dialog's button: move, asis,
//                     cancel or ok
//   teachwords        every creature learns every word (to test speech)
//   hearall N         every creature hears the hand say word N to it (to
//                     compare how creatures learn)
//   wordsall          prints each creature's words known and temperament
// For recording scripted shots with OPENC2E_RECORD.
// a key held down now; the director's "holdkey" holds one too
static std::map<int, uint64_t> s_heldForTest; // key -> until (ms)
static bool keyHeld(int key) {
	if (auto it = s_heldForTest.find(key); it != s_heldForTest.end() && engine.get_ticks_msec() < it->second)
		return true;
	return get_backend()->keyDown((Openc2eKeycode)key);
}

static void dumpRooms(int x0, int y0, int x1, int y1); // (below)

static void runDirector() {
	static const char* file = devenv("OPENC2E_DIRECTOR");
	if (!file || !engine.worldready || !engine.camera)
		return;
	struct Cue {
		double at;
		std::string what;
	};
	static std::vector<Cue> cues;
	static size_t next = 0;
	static uint64_t startMs = 0;
	if (startMs == 0) {
		startMs = engine.get_ticks_msec();
		std::ifstream in(file);
		std::string line;
		while (std::getline(in, line)) {
			// ('#' starts a comment, alone; STM# is CAOS)
			if (auto h = !line.empty() && line[0] == '#' ? 0 : line.find(" # "); h != std::string::npos)
				line = line.substr(0, h);
			std::istringstream l(line);
			Cue c;
			if (l >> c.at) {
				std::getline(l, c.what);
				c.what.erase(0, c.what.find_first_not_of(" \t"));
				if (!c.what.empty())
					cues.push_back(c);
			}
		}
		std::stable_sort(cues.begin(), cues.end(), [](const Cue& a, const Cue& b) { return a.at < b.at; });
		fmt::print("* Director: {} cues from {}\n", cues.size(), file);
	}
	double t = (engine.get_ticks_msec() - startMs) / 1000.0;
	auto creature = [](const std::string& mon) -> AgentRef {
		if (!world.history)
			return AgentRef();
		if (world.history->hasMoniker(mon))
			return world.history->getMoniker(mon).owner;
		// "marked": the creature a caos cue marked with OV97 = 1 (one it made)
		if (mon == "marked") {
			for (auto& a : world.agents)
				if (a && dynamic_cast<CreatureAgent*>(a.get()) && a->var[97].hasInt() && a->var[97].getInt() == 1)
					return AgentRef(a.get());
			return AgentRef();
		}
		// or by its name (an imported creature's moniker is new each run)
		for (auto& a : world.agents)
			if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr)
				if (ca->getCreature()) {
					const std::string m = world.history->findMoniker(ca->getCreature()->getGenome());
					if (world.history->hasMoniker(m) && world.history->getMoniker(m).name == mon)
						return AgentRef(a.get());
				}
		return AgentRef();
	};
	auto middleTo = [](float x, float y, panstyle style) {
		// (the camera's size is in world pixels already, zoom included: dividing
		// by the zoom again put the middle a whole view off when zoomed out)
		engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
		engine.camera->moveTo((int)(x - engine.camera->getWidth() / 2.0f), (int)(y - engine.camera->getHeight() / 2.0f), style);
	};
	while (next < cues.size() && cues[next].at <= t) {
		std::istringstream l(cues[next].what);
		std::string cmd;
		l >> cmd;
		fmt::print("* Director {:.1f}s: {}\n", t, cues[next].what);
		if (cmd == "zoom") {
			float z;
			if (l >> z)
				engine.setZoom(z);
		} else if (cmd == "cam" || cmd == "pan") {
			float x, y;
			if (l >> x >> y)
				middleTo(x, y, cmd == "cam" ? jump : smoothscroll);
		} else if (cmd == "followkind") {
			int f = 0, g = 0, sp = 0;
			if (l >> f >> g >> sp)
				for (auto& a : world.agents)
					if (a && !a->isDying() && a->family == f && a->genus == g && a->species == sp) {
						engine.camera->trackAgent(AgentRef(a), 50, 50, flexible, none);
						break;
					}
		} else if (cmd == "follow") {
			std::string who;
			l >> who;
			if (who == "off")
				engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			else if (AgentRef a = creature(who))
				engine.camera->trackAgent(a, 50, 50, flexible, none);
		} else if (cmd == "swimming") { // "swimming on|off": Preferences' "Creatures can swim"
			std::string to;
			l >> to;
			NewVerbs::setSwimming(to != "off");
		} else if (cmd == "teachwords") {
			for (auto& a : world.agents)
				if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr)
					learnAllWords(dynamic_cast<oldCreature*>(ca->getCreature()));
		} else if (cmd == "madeup") { // "madeup WHO KIND WORD": that creature made up the word for that kind (200 of 255 familiar); "madeup WHO? KIND": its names, and what it says for that kind
			std::string who, word;
			int kind = 0;
			l >> who >> kind >> word;
			const bool ask = !who.empty() && who.back() == '?';
			if (ask)
				who.pop_back();
			for (auto& [mon, m] : world.history->all()) {
				auto* ca = m.owner && !m.died && m.name == who ? dynamic_cast<CreatureAgent*>(m.owner.get()) : nullptr;
				auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
				if (!c)
					continue;
				if (!ask) {
					c->ownNames[word][kind] = 200;
					Language::noteMadeUp(word);
					continue;
				}
				const int w = Language::wordOfKind(kind);
				const Language::Naming n = Language::nameFor(m.owner.get(), c, kind, false);
				fmt::print("* NAMES of {}: \"{}\" {} known, says \"{}\"", who, engine.wordlist[w], (size_t)w < c->vocab.size() ? (int)c->vocab[w] : 0, !n.own.empty() ? n.own : n.word >= 0 ? engine.wordlist[n.word] : std::string("?"));
				for (auto& [name, for_] : c->ownNames)
					for (auto& [k, v] : for_)
						fmt::print(", {} (kind {}) {}{}", name, k, v, Language::madeUp(name) ? " made up" : "");
				fmt::print("\n");
			}
		} else if (cmd == "hearall") { // every creature hears the hand say word N to it
			int w = -1;
			if (l >> w)
				for (auto& a : world.agents)
					if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr) {
						Language::Hearing h;
						h.speaker = world.hand();
						h.source = Language::FROM_HAND;
						h.directed = true;
						hearWord(dynamic_cast<oldCreature*>(ca->getCreature()), w, HEAR_HAND, h);
					}
		} else if (cmd == "bag") {
			// bag put F G S | hold | list | hoover N | take N | dup N | sib N | pour X Y | pack NAME |
			// unpack N | send WORLD | pocket NAME | into N NAME | place N M | show VIEW
			// SORT GROUP [FIND]: the Bag of Holding (Bag.h)
			std::string what, why;
			l >> what;
			bool ok = true;
			if (what == "put" || what == "hold") {
				Agent* a = world.hand() ? world.hand()->carrying.get() : nullptr;
				if (what == "put") {
					a = nullptr;
					int f = 0, g = 0, s = 0;
					l >> f >> g >> s;
					for (auto& o : world.agents)
						// (an egg: one whose genome's file is here)
						if (!a && o && !o->isDying() && o->family == f && o->genus == g && (int)o->species == s &&
							!(f == 2 && g == 5 && (!o->var[0].hasInt() || findGeneticsFiles(genomeNameFromInt(o->var[0].getInt()) + ".gen").empty())))
							a = o.get();
				}
				ok = Bag::put(a, a ? Openc2eImgui::KitObjectName(a) : "", why);
			} else if (what == "pour") {
				float x = 0, y = 0;
				l >> x >> y;
				ok = Bag::pour({}, x, y, why) > 0;
			} else if (what == "pack" || what == "send") {
				std::string name;
				std::getline(l, name);
				name.erase(0, name.find_first_not_of(" \t"));
				ok = what == "pack" ? Bag::pack(name, {}, why) : Bag::send({}, engine.currentworlddir.parent_path() / name, why);
			} else if (what == "pocket") {
				std::string name;
				std::getline(l, name);
				ok = !Bag::addPocket(name, why).empty();
			} else if (what == "into") {
				size_t n = 0;
				std::string name;
				l >> n;
				std::getline(l, name);
				name.erase(0, name.find_first_not_of(" \t"));
				Bag::toPocket({n}, name);
			} else if (what == "place") {
				size_t n = 0, m = 0;
				l >> n >> m;
				Bag::place({n}, m, n < m, false);
			} else if (what == "show") {
				std::string view, sort, group, find;
				l >> view >> sort >> group >> find;
				Openc2eImgui::BagShow(view, sort, group, find);
			} else if (what == "hoover") {
				size_t n = 0;
				l >> n;
				fmt::print("* Director bag: {} more hoovered up\n", n < Bag::items().size() ? Bag::hoover(Bag::items()[n], Openc2eImgui::KitObjectName, why) : 0);
			} else if (what != "list") {
				size_t n = 0;
				l >> n;
				ok = what == "take" ? Bag::take(n, why) != nullptr : what == "dup" ? Bag::duplicate(n, why) : what == "sib" ? Bag::sibling(n, why) : Bag::unpack(n, why);
			}
			fmt::print("* Director bag {}: {}{}; {} in the bag, {} sets\n", what, ok ? "done" : "refused ", why, Bag::items().size(), Bag::sets().size());
			for (size_t n = 0; what == "list" && n < Bag::items().size(); n++)
				fmt::print("* Bag {}: {}{} ({} {} {}) {}\n", n, Bag::items()[n].pocket.empty() ? "" : "[" + Bag::items()[n].pocket + "] ", Bag::items()[n].name, Bag::items()[n].family, Bag::items()[n].genus, Bag::items()[n].species, Bag::items()[n].genome);
		} else if (cmd == "wordlist") { // prints the world's words with their numbers
			for (size_t w = 0; w < engine.wordlist.size(); w++)
				fmt::print("{}{} {}", w ? ", " : "* Director wordlist: ", w, engine.wordlist[w]);
			fmt::print("\n");
		} else if (cmd == "wordsall") { // prints each creature's words known and temperament
			for (auto& a : world.agents)
				if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr)
					if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()))
						fmt::print("* WORDSALL {} \"{}\" stage {} words {} temperament {}\n", world.history->findMoniker(oc->getGenome()),
							world.history->hasMoniker(world.history->findMoniker(oc->getGenome())) ? world.history->getMoniker(world.history->findMoniker(oc->getGenome())).name : std::string(), (int)oc->getStage(), wordsKnown(oc),
							Temperaments::toLine(oc->temperament));
		} else if (cmd == "select") { // a creature by moniker, or "near X Y": the one nearest world X, Y
			std::string who;
			l >> who;
			float nx, ny;
			if (who == "pregnant") { // (the first carrying an egg)
				for (auto& a : world.agents)
					if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr; ca && ca->getCreature()->isAlive() && a->babymoniker != 0 &&
						dynamic_cast<oldCreature*>(ca->getCreature()) && dynamic_cast<oldCreature*>(ca->getCreature())->getPregnant() > 0) {
						world.selectCreature(a);
						fmt::print("* Director select pregnant: {}\n", world.history->findMoniker(ca->getCreature()->getGenome()));
						break;
					}
			} else if (who == "near" && l >> nx >> ny) {
				std::shared_ptr<Agent> best;
				float bestd = 1e18f;
				for (auto& a : world.agents)
					if (a && dynamic_cast<CreatureAgent*>(a.get())) {
						float d = std::hypot(a->x + a->getWidth() / 2.0f - nx, a->y + a->getHeight() / 2.0f - ny);
						if (d < bestd)
							bestd = d, best = a;
					}
				if (best)
					world.selectCreature(best);
			} else if (AgentRef a = creature(who))
				world.selectedcreature = a;
		} else if (cmd == "bars") {
			std::string v;
			l >> v;
			Openc2eImGui::g_hideBars = v == "off";
		} else if (cmd == "kit") {
			std::string id, page;
			l >> id;
			std::getline(l, page);
			page.erase(0, page.find_first_not_of(" \t"));
			Openc2eImgui::OpenC2KitAt(id.c_str(), page.empty() ? nullptr : page.c_str());
		} else if (cmd == "kitpos") { // kitpos ID X Y: the kit's window there (on the desktop, with own windows)
			std::string id;
			float kx = 0, ky = 0;
			if (l >> id >> kx >> ky)
				Openc2eImgui::MoveC2KitTo(id.c_str(), kx, ky);
		} else if (cmd == "kits") {
			Openc2eImgui::CloseC2Kits();
		} else if (cmd == "help") {
			std::string what;
			std::getline(l, what);
			what.erase(0, what.find_first_not_of(" \t"));
			if (what == "off")
				Openc2eImgui::SetHelpOpen(false);
			else
				Openc2eImgui::OpenHelpForTest(what);
		} else if (cmd == "say") {
			float sx = 0, sy = 0;
			std::string text;
			l >> sx >> sy;
			std::getline(l, text);
			text.erase(0, text.find_first_not_of(" \t"));
			if (world.hand()) {
				world.hand()->moveTo(sx, sy);
				handSays(text);
			}
		} else if (cmd == "lightning") {
			std::string what, arg;
			l >> what;
			std::shared_ptr<Agent> who = world.selectedcreature.lock();
			auto* ca = dynamic_cast<CreatureAgent*>(who.get());
			std::string mon = ca ? world.history->findMoniker(ca->getCreature()->getGenome()) : std::string();
			std::string said;
			if (!ca)
				fmt::print("* Director lightning: no creature chosen\n");
			else if (what == "undo") {
				l >> arg;
				bool ok = Lightning::undo(who.get(), arg, &said);
				fmt::print("* Director lightning undo {} on {}: {} ({})\n", arg, mon, ok ? "done" : "refused", said);
			} else if (what == "bolt") {
				std::string key = Lightning::bolt(who, &said);
				fmt::print("* Director lightning bolt on {}: {} ({})\n", mon, key.empty() ? "the jolt only" : key, said);
			} else if (what == "raise") {
				bool ok = Lightning::raise(who, &said);
				fmt::print("* Director lightning raise {}: {} ({})\n", mon, ok ? "done" : "refused", said);
			} else if (what == "list") {
				for (auto& f : Lightning::inForce(who.get()))
					fmt::print("* Director lightning list {}: {} ({}) {}{}\n", mon, f.key, f.name, f.ticksLeft, f.inherit ? " inherit" : "");
			} else if (what == "drives") { // "lightning drives": the chosen one's drives and Life (to see what changes cost)
				auto* oc = dynamic_cast<oldCreature*>(ca->getCreature());
				std::string d;
				for (int i = 1; i <= 17 && oc; i++)
					d += fmt::format(" {}", (int)oc->getChemical((unsigned char)i));
				fmt::print("* Director lightning drives {}:{} life {} stage {} age {}\n", mon, d, oc ? (int)oc->getChemical(76) : -1, oc ? (int)oc->getStage() : -1, oc ? oc->getAge() : 0);
			} else if (what == "scale") {
				float k = 1;
				l >> k;
				Lightning::setTimeScale(mon, k);
				fmt::print("* Director lightning scale {}: {}\n", mon, Lightning::timeScale(mon));
			} else {
				long ticks = Lightning::NATURE;
				bool inherit = false;
				while (l >> arg)
					if (arg == "inherit")
						inherit = true;
					else if (!Lightning::durationNamed(arg, ticks))
						fmt::print("* Director lightning: no such duration {}\n", arg);
				bool ok = Lightning::apply(who, what, ticks, inherit, &said);
				fmt::print("* Director lightning {} ({}) on {}: {} ({})\n", what, Lightning::durationName(ticks), mon, ok ? "applied" : "refused", said);
			}
		} else if (cmd == "experiment") {
			std::string what, arg;
			l >> what;
			int n = 0;
			auto chosen = []() -> std::shared_ptr<Agent> { return world.selectedcreature.lock(); };
			auto named = [&](const std::string& who) -> std::shared_ptr<Agent> {
				if (auto a = creature(who).lock())
					return a;
				for (auto& [mon, m] : world.history->all())
					if (m.name == who)
						if (auto a = m.owner.lock())
							return a;
				return nullptr;
			};
			if (what == "splices" && l >> n)
				Experiments::setSplices(n);
			else if (what == "unlock")
				Experiments::unlock("test");
			else if (what == "bring" && l >> arg) { // that creature (moniker or name) set on the lab floor at X (or on the floor at X, Y)
				float bx = 4250, floorY = 1543;
				l >> bx >> floorY;
				if (auto who = named(arg)) {
					if (who->carriedby)
						who->carriedby->dropCarried(AgentRef(who.get()));
					if (who->invehicle)
						who->invehicle->dropCarried(AgentRef(who.get()));
					who->moveTo(bx, floorY - who->getHeight());
					who->velx = who->vely = 0;
					fmt::print("* Director experiment bring {} to {:.0f},{:.0f}\n", arg, who->x, who->y);
				}
			} else if (what == "inseminate") { // "inseminate MUM DAD" (monikers or names): she conceives by him (Breeders' Kit)
				std::string dad;
				if (l >> arg >> dad) {
					auto mum = named(arg), father = named(dad);
					auto* mc = dynamic_cast<CreatureAgent*>(mum.get());
					auto* fc = dynamic_cast<CreatureAgent*>(father.get());
					if (mc && fc) {
						InseminationDonor d;
						d.genome = fc->getCreature()->getGenome();
						d.moniker = world.history->findMoniker(d.genome);
						std::string why;
						bool ok = inseminate(mc, d, why);
						fmt::print("* Director experiment inseminate: {}{}\n", ok ? "conceived" : "not: ", why);
					}
				}
			} else if (what == "put") { // the chosen creature (or MONIKER) let go by the hand in the cryo cabinet's middle
				std::shared_ptr<Agent> who = chosen();
				if (l >> arg)
					who = named(arg);
				std::shared_ptr<Agent> cab;
				for (auto& a : world.agents)
					if (a && Experiments::isCabinet(a.get()))
						cab = a;
				if (who && cab) {
					who->moveTo(cab->x + 50 - who->getWidth() / 2.0f, cab->y + 110 - who->getHeight() / 2.0f);
					bool took = Experiments::handDropped(who.get(), (Agent*)world.hand());
					fmt::print("* Director experiment put {}: {} ({})\n", world.history->findMoniker(dynamic_cast<CreatureAgent*>(who.get())->getCreature()->getGenome()), took ? "answered" : "not taken", Experiments::podWords());
				}
			} else if (what == "close" || what == "clickcab") { // a click on the cabinet's middle
				for (auto& a : world.agents)
					if (a && Experiments::isCabinet(a.get())) {
						bool took = Experiments::handClick(a->x + 50, a->y + 110);
						fmt::print("* Director experiment click: {} ({})\n", took ? "taken" : "not taken", Experiments::podWords());
						break;
					}
			} else if (what == "add" || what == "zap" || what == "raise" || what == "repair" || what == "undo" || what == "unturn" || what == "quirk" || what == "unquirk") { // a change for the frozen creature
				Experiments::Change c;
				c.kind = what == "zap" ? Experiments::ChangeKind::ZAP : what == "raise" ? Experiments::ChangeKind::RAISE : what == "repair" ? Experiments::ChangeKind::REPAIR : what == "undo" ? Experiments::ChangeKind::UNDO : what == "unturn" ? Experiments::ChangeKind::CURE : what == "quirk" ? Experiments::ChangeKind::QUIRK : what == "unquirk" ? Experiments::ChangeKind::UNDO_QUIRK : Experiments::ChangeKind::LIGHTNING;
				if (what == "unturn")
					c.key = "assimilation";
				c.ticks = Lightning::AN_HOUR;
				if (what == "add" || what == "undo" || what == "quirk" || what == "unquirk")
					l >> c.key;
				while (l >> arg)
					if (arg == "inherit")
						c.inherit = true;
					else if (arg == "recessive") // (passed down as a recessive gene)
						c.inherit = c.recessive = true;
					else
						Lightning::durationNamed(arg, c.ticks);
				if (c.kind == Experiments::ChangeKind::ZAP)
					if (auto who = Experiments::podCreature())
						c.key = Lightning::rollBolt(who.get());
				std::string why;
				bool ok = Experiments::addChange(c, &why);
				fmt::print("* Director experiment {}: {} {}{} (strain {})\n", what, Experiments::changeName(c), ok ? "waiting" : "refused: ", why, Experiments::strain());
			} else if (what == "recipe" || what == "unrecipe" || what == "give") {
				// a recipe waiting for the frozen creature ("recipe KEY [OPTION=CHOICE ...]
				// [DURATION] [inherit]", "unrecipe KEY"), or given at once to a
				// creature anywhere ("give WHO KEY ...": developer aid)
				std::shared_ptr<Agent> who;
				if (what == "give" && l >> arg)
					who = named(arg);
				Experiments::Change c;
				c.kind = what == "unrecipe" ? Experiments::ChangeKind::UNDO_RECIPE : Experiments::ChangeKind::RECIPE;
				c.ticks = Lightning::AN_HOUR;
				l >> c.key;
				Recipes::Chosen chosen;
				while (l >> arg)
					if (arg == "inherit")
						c.inherit = true;
					else if (arg == "recessive") // (passed down as a recessive gene)
						c.inherit = c.recessive = true;
					else if (size_t eq = arg.find('='); eq != std::string::npos)
						chosen[arg.substr(0, eq)] = arg.substr(eq + 1);
					else
						Lightning::durationNamed(arg, c.ticks);
				c.options = Recipes::writeChosen(chosen);
				if (c.options == "-")
					c.options.clear();
				std::string why;
				if (what == "give") {
					std::string mon = who ? world.history->findMoniker(dynamic_cast<CreatureAgent*>(who.get())->getCreature()->getGenome()) : std::string();
					bool ok = Experiments::giveRecipe(mon, c.key, c.options, c.ticks, c.inherit, &why);
					fmt::print("* Director experiment give {} {}: {} ({})\n", mon, c.key, ok ? "given" : "refused", why);
				} else {
					bool ok = Experiments::addChange(c, &why);
					fmt::print("* Director experiment {}: {} {}{} (strain {})\n", what, Experiments::changeName(c), ok ? "waiting" : "refused: ", why, Experiments::strain());
				}
			} else if (what == "hurt") { // "hurt VICTIM BY": VICTIM feels a blow from BY (pain and punishment, as from a hit), to test defending
				std::string by;
				if (l >> arg >> by) {
					auto victim = named(arg), from = named(by);
					auto* vc = victim ? dynamic_cast<CreatureAgent*>(victim.get()) : nullptr;
					oldCreature* oc = vc ? dynamic_cast<oldCreature*>(vc->getCreature()) : nullptr;
					if (oc && from) {
						StimulusEvent s;
						s.chem = {18, 53, 0, 0};
						s.amount = {40, 30, 0, 0};
						s.source = AgentRef(from);
						s.command = "director hurt";
						oc->handleStimulus(s);
						fmt::print("* Director experiment hurt {} by {}\n", arg, by);
					}
				}
			} else if (what == "kiss") { // "kiss A B": A kisses B, as the kiss scripts do (a hive may take one in: Hive.h)
				std::string b;
				if (l >> arg >> b) {
					auto ka = named(arg), kb = named(b);
					fmt::print("* Director experiment kiss {} {}: {}\n", arg, b, ka && kb ? (Hive::kissed(ka.get(), kb.get()) ? "one joined" : "no one joined") : "no such creature");
				}
			} else if (what == "lesson") { // "lesson A B": the light of a lesson passing from A to B, alone (HiveSign.h)
				std::string b;
				if (l >> arg >> b)
					HiveSign::lesson(named(arg).get(), named(b).get());
			} else if (what == "collective") { // "collective blow|beam|cut|free WHO [BY]" (Collective.h)
				std::string b, how;
				l >> how >> arg >> b;
				auto ka = named(arg), kb = b.empty() ? nullptr : named(b);
				fmt::print("* Director experiment collective {} {} {}: {}\n", how, arg, b, Collective::director(how, ka.get(), kb.get()) ? "done" : "could not");
			} else if (what == "infect" || what == "turn" || what == "cure" || what == "assim") { // Assimilation (Assimilation.h)
				std::string b;
				l >> arg;
				auto ka = arg.empty() ? nullptr : named(arg);
				auto monOf = [](const std::shared_ptr<Agent>& a) {
					auto* ca = dynamic_cast<CreatureAgent*>(a.get());
					return ca ? world.history->findMoniker(ca->getCreature()->getGenome()) : std::string();
				};
				std::string why;
				if (what == "infect" && l >> b) {
					auto kb = named(b);
					bool ok = ka && kb && Assimilation::infect(ka.get(), kb.get(), &why);
					fmt::print("* Director experiment infect {} from {}: {}{}\n", arg, b, ok ? "caught" : "not: ", why);
				} else if (what == "turn")
					fmt::print("* Director experiment turn {}: {}\n", arg, ka && Assimilation::turnNext(monOf(ka)) ? "a part turned" : "not turning");
				else if (what == "cure") {
					bool ok = ka && Assimilation::cure(monOf(ka), &why);
					fmt::print("* Director experiment cure {}: {}{}\n", arg, ok ? "cured, " : "not: ", why);
				} else
					for (auto& [mon, m] : world.history->all())
						if (Assimilation::infoOf(mon) && (!ka || monOf(ka) == mon))
							fmt::print("* Director experiment assim {} ({}): {}\n", mon, m.name, Assimilation::describe(mon));
			} else if (what == "carry") { // "carry WHO KEY [DURATION]": they carry a change unseen (developer aid)
				std::string key, d;
				long ticks = Lightning::LIFETIME;
				if (l >> arg >> key) {
					if (l >> d)
						Lightning::durationNamed(d, ticks);
					auto who = named(arg);
					std::string mon = who ? world.history->findMoniker(dynamic_cast<CreatureAgent*>(who.get())->getCreature()->getGenome()) : "";
					fmt::print("* Director experiment carry {} {}: {}\n", mon, key, Experiments::giveCarried(mon, key, ticks) ? "carried" : "no such creature or change");
				}
			} else if (what == "carriers") { // "carriers": what each carries unseen
				for (auto& [mon, m] : world.history->all())
					for (auto& c : Experiments::carriedBy(mon))
						fmt::print("* Director experiment carriers {}: {} ({}) {}\n", mon, c.key, c.name, Lightning::durationName(c.ticksLeft));
			} else if (what == "odds") { // "odds MUM DAD|- N": the odds of passing down, tried N times
				std::string b;
				int n = 1000;
				if (l >> arg >> b) {
					l >> n;
					auto monOf = [&](const std::string& w) {
						auto a = w == "-" ? nullptr : named(w);
						auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
						return ca ? world.history->findMoniker(ca->getCreature()->getGenome()) : std::string();
					};
					std::string mum = monOf(arg), dad = b == "-" ? mum : monOf(b);
					fmt::print("* Director experiment odds {} {} x{}: {}\n", mum, dad, n, Experiments::tryOdds(mum, dad, n));
				}
			} else if (what == "conceive") { // "conceive A B": she conceives by him, as MATE does (OPENC2E_TEST_CONCEIVE skips the checks)
				std::string b;
				if (l >> arg >> b) {
					auto ka = named(arg), kb = named(b);
					auto *ca = dynamic_cast<CreatureAgent*>(ka.get()), *cb = dynamic_cast<CreatureAgent*>(kb.get());
					fmt::print("* Director experiment conceive {} {}: {}\n", arg, b, ca && cb ? (tryConceive(ca, cb) ? "conceived" : "no") : "no such creature");
				}
			} else if (what == "lay" && l >> arg) { // "lay WHO": she lays the egg she carries now (creature event 65, as OPENC2E_TEST_LAY)
				if (auto who = named(arg))
					fmt::print("* Director experiment lay {}: {}\n", arg, who->babymoniker == 0 ? "not pregnant" : who->queueScript(65) ? "laying" : "no script");
			} else if (what == "take") { // "take WHO KEY": a recipe taken away at once (developer aid)
				std::string key;
				if (l >> arg >> key)
					if (auto who = named(arg)) {
						std::string mon = world.history->findMoniker(dynamic_cast<CreatureAgent*>(who.get())->getCreature()->getGenome());
						fmt::print("* Director experiment take {} {}: {}\n", mon, key, Experiments::takeRecipe(mon, key) ? "taken" : "it had none");
					}
			} else if (what == "recipes") { // "recipes [WHO]": the recipes it has (every creature's without WHO)
				std::string only;
				if (l >> arg)
					if (auto who = named(arg))
						only = world.history->findMoniker(dynamic_cast<CreatureAgent*>(who.get())->getCreature()->getGenome());
				for (auto& [mon, m] : world.history->all()) {
					if (!only.empty() && mon != only)
						continue;
					for (auto& r : Experiments::recipesOf(mon))
						fmt::print("* Director experiment recipes {}: {} ({}) {}{}\n", mon, r.key, r.options.empty() ? "-" : r.options,
							r.ticksLeft == Lightning::LIFETIME ? std::string("for life") : r.ticksLeft == Lightning::FOREVER ? std::string("forever") : fmt::format("{} ticks left", r.ticksLeft),
							r.inherit ? ", passed down" : "");
					std::string rules;
					for (auto& o : Pheromones::ruleSetsOf(mon))
						rules += " " + o;
					if (!rules.empty())
						fmt::print("* Director experiment rules running for {}:{}\n", mon, rules);
				}
			} else if (what == "thaw") {
				l >> arg;
				bool ok = Experiments::thaw(arg == "quick");
				fmt::print("* Director experiment thaw {}: {}\n", arg, ok ? "thawing" : "nothing frozen");
			}
			if (what == "status" || what == "put" || what == "thaw" || what == "close") {
				std::shared_ptr<Agent> who = Experiments::podCreature();
				if (what == "status" && l >> arg)
					who = named(arg);
				if (!who && (what == "status" || what == "thaw"))
					who = chosen();
				auto* ca = dynamic_cast<CreatureAgent*>(who.get());
				auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
				if (oc)
					fmt::print("* Director experiment status (world tick {}): cabinet {}, frozen {} ticks, strain {}; {} {} ticks {} stage {} life {} hunger {} pain {} cold {} atp {} pregnant {} egg {} {}{}{} frost {:.1f} at {:.0f},{:.0f} paused {} in vehicle {} carried {}\n",
						world.tickcount, Experiments::podWords(), Experiments::frozenFor(), Experiments::strain(), world.history->findMoniker(oc->getGenome()), oc->isAlive() ? "alive" : "dead", oc->getTicks(),
						(int)oc->getStage(), (int)oc->getChemical(76), (int)oc->getChemical(3), (int)oc->getChemical(1), (int)oc->getChemical(4), (int)oc->getChemical(99), (int)oc->getPregnant(),
						who->babymoniker ? genomeNameFromInt(who->babymoniker) : std::string("-"), oc->isUnconscious() ? "unconscious" : "", Experiments::frozen(who.get()) ? " frozen" : "",
						oc->isAsleep() ? " asleep" : "", Experiments::frost(who.get()), who->x, who->y, who->paused ? 1 : 0, who->invehicle ? 1 : 0, who->carriedby ? 1 : 0);
				else
					fmt::print("* Director experiment status: cabinet {}\n", Experiments::podWords());
				for (auto& a : world.agents)
					if (a && a->family == 2 && a->genus == 3 && a->species == 302)
						fmt::print("* Director experiment reader: kind {} (1 norn, 2 ettin, 3 grendel), racing {}\n", a->var[0].hasInt() ? a->var[0].getInt() : -1, a->var[1].hasInt() ? a->var[1].getInt() : -1);
			}
			fmt::print("* Director experiment: {} splices, {}\n", Experiments::splices(), Experiments::unlocked() ? "unlocked" : "locked");
		} else if (cmd == "tintof") { // "tintof WHO": their water line (the tint), the walking foot's room and where they are
			std::string who;
			l >> who;
			if (auto a = creature(who).lock())
				if (auto* sk = dynamic_cast<SkeletalCreature*>(a.get())) {
					auto fr = sk->footRoom();
					fmt::print("* Director tintof {}: water line {:.0f}, middle x {:.0f}, walking foot's room {} (type {})\n", who, sk->waterLine, a->x + a->getWidth() / 2.0f, fr ? (int)fr->id : -1, fr ? (int)fr->type : -1);
				}
		} else if (cmd == "fertile") { // "fertile N G E": the World tab's Fertile boxes (1 ticked) for norns, grendels and ettins
			int n = 1, g = 1, e = 1;
			l >> n >> g >> e;
			world.fertileKinds[0] = n != 0, world.fertileKinds[1] = g != 0, world.fertileKinds[2] = e != 0;
			fmt::print("* Director fertile: norns {}, grendels {}, ettins {}\n", n, g, e);
		} else if (cmd == "interbreed") { // "interbreed WHICH": the World tab's "Species that interbreed" (none, all, norns-grendels, norns-ettins, ettins-grendels)
			std::string which;
			l >> which;
			Interbreeding::setCurrent(std::max(0, Interbreeding::settingFromKey(which)));
			fmt::print("* Director interbreed: {}\n", Interbreeding::settingName(Interbreeding::current()));
		} else if (cmd == "keeponly") { // "keeponly WHO...": every other creature removed from the world (a clear stage for close-ups)
			std::set<Agent*> keep;
			for (std::string who; l >> who;)
				if (auto a = creature(who).lock())
					keep.insert(a.get());
			int gone = 0;
			for (auto& a : world.agents)
				if (a && dynamic_cast<CreatureAgent*>(a.get()) && !keep.count(a.get()) && !a->isDying()) {
					a->kill();
					gone++;
				}
			fmt::print("* Director keeponly: {} creatures removed\n", gone);
		} else if (cmd == "putat") { // "putat WHO X Y": WHO's middle at world X, their feet at Y
			std::string who;
			float px = 0, py = 0;
			if (l >> who >> px >> py)
				if (auto a = creature(who).lock())
					a->moveTo(px - a->getWidth() / 2.0f, py - a->getHeight());
		} else if (cmd == "beside") { // "beside WHO OTHER DX": WHO put DX to the side of OTHER, at their height
			std::string who, other;
			float dx = 0;
			if (l >> who >> other >> dx)
				if (auto a = creature(who).lock())
					if (auto o = creature(other).lock())
						a->moveTo(o->x + dx, o->y + o->getHeight() - a->getHeight());
		} else if (cmd == "heredity") { // "heredity WHO LOCUS AB" (as 11): their two copies set, and redrawn; "heredity WHO": printed; "heredity coats": a coat for every creature, the next of the ten for each
			std::string who, locus, ab;
			l >> who;
			if (who == "coats" && world.history) {
				static const char* const keys[] = {"albino", "melanistic", "piebald", "erythristic", "xanthic", "leucistic", "axanthic", "speckled", "starfreckle", "albino"};
				size_t n = 0;
				for (auto& a : world.agents)
					if (auto* sk = dynamic_cast<SkeletalCreature*>(a.get()); sk && sk->getCreature()) {
						const std::string m = world.history->findMoniker(sk->getCreature()->getGenome());
						for (auto& lo : Heredity::loci())
							if (const std::string g = lo.group; g == "colour" || g == "coat" || g == "health")
								Heredity::setPair(m, lo.key, Heredity::Pair{0, 0});
						Heredity::setPair(m, keys[n++ % 10], Heredity::Pair{1, 1});
						sk->skeletonInit();
						fmt::print("* HEREDITY {}: {}\n", m, Heredity::describe(m));
					}
				who.clear();
			}
			std::string mon = who;
			if (world.history && !world.history->hasMoniker(who))
				for (auto& [m, d] : world.history->all())
					if (d.name == who)
						mon = m;
			if (l >> locus >> ab && ab.size() == 2) {
				Heredity::setPair(mon, locus, Heredity::Pair{(uint8_t)(ab[0] == '1'), (uint8_t)(ab[1] == '1')});
				if (auto a = creature(mon).lock())
					if (auto* sk = dynamic_cast<SkeletalCreature*>(a.get()))
						sk->skeletonInit();
			}
			if (!who.empty())
				fmt::print("* HEREDITY {}: {}\n", mon, Heredity::describe(mon));
		} else if (cmd == "quirk") { // "quirk WHO": theirs, printed; "quirk WHO KEY give|pass|hidden|take": as in the Cryolab; "quirk each [FROM]": every creature has one quirk and no more, the next on the list for each; "quirk all": printed for everyone
			std::string who, what, how;
			l >> who >> what >> how;
			auto print = [](const std::string& mon) {
				std::string line;
				for (auto& s : Quirks::shown(mon))
					line += fmt::format(" {} {:.2f} ({})", Quirks::key(s.quirk), s.strength, s.from);
				line += " | unseen:";
				for (auto& s : Quirks::unseen(mon))
					line += fmt::format(" {}", Quirks::key(s.quirk));
				fmt::print("* QUIRKS OF {}:{}\n", mon, line);
			};
			if (who == "at") { // "quirk at KEY F G S [DX]": the first creature who shows it is put DX px (default 120) from the first such thing with room beside it, every need met
				const int q = Quirks::fromKey(what);
				int f = atoi(how.c_str()), g = 0, sp = 0;
				float dx = 120;
				l >> g >> sp >> dx;
				Agent* it = nullptr;
				for (Agent* a : world.agentsNow())
					if (a && a->family == f && a->genus == g && (sp == 0 || a->species == sp) && !a->carriedby && !a->invehicle && !a->invisible())
						if (auto r = world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f); r && r->type != 2 && a->x + dx > r->x_left + 40.0f && a->x + dx < r->x_right - 40.0f) {
							it = a;
							break;
						}
				static std::map<std::string, int> cast; // (each has one part to play)
				auto taken = [&](oldCreature* oc) { auto c = cast.find(world.history->findMoniker(oc->getGenome())); return c != cast.end() && c->second != q; };
				if (q == Quirks::FETCHES)
					world.handInvisible = false;
				if (q >= 0 && std::none_of(world.creaturesNow().begin(), world.creaturesNow().end(), [&](Agent* a) { auto* ca = dynamic_cast<CreatureAgent*>(a); auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr; return oc && oc->isAlive() && Quirks::has(oc, q) && !taken(oc); }))
					for (Agent* a : std::vector<Agent*>(world.creaturesNow())) // (nobody has it: the first who could, and old enough)
						if (auto* ca = dynamic_cast<CreatureAgent*>(a); ca && Quirks::fits(q, a->genus))
							if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()); oc && oc->isAlive() && ((int)oc->getStage() >= 2 || a->genus != 1) && !taken(oc)) {
								Quirks::give(world.history->findMoniker(oc->getGenome()), q, false, false);
								break;
							}
				for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
					auto* ca = dynamic_cast<CreatureAgent*>(a);
					auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
					if (!oc || !oc->isAlive() || !Quirks::has(oc, q) || !it || a == it || taken(oc))
						continue;
					auto r = world.map->roomAt(it->x + it->getWidth() / 2.0f, it->y + it->getHeight() / 2.0f);
					a->moveTo(it->x + dx, r->floorYatX(it->x + dx) - a->getHeight());
					for (int c = 1; c <= 17; c++)
						oc->subChemical((unsigned char)c, 255);
					Quirks::urge(oc, q);
					cast[world.history->findMoniker(oc->getGenome())] = q;
					fmt::print("* QUIRK {} put {} by {} {} {} at {:.0f},{:.0f}\n", world.history->findMoniker(oc->getGenome()), what, f, g, it->species, it->x, it->y);
					break;
				}
			} else if (who == "moods") { // "quirk moods WHO": their needs as felt, and the chemicals they come from
				for (Agent* a : world.creaturesNow())
					if (auto* ca = dynamic_cast<CreatureAgent*>(a))
						if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()); oc && world.history->findMoniker(oc->getGenome()) == what) {
							std::string line;
							for (int i = 0; i < 12; i++)
								line += fmt::format(" {}/{}", (int)oc->getDrive(i), (int)oc->getChemical((unsigned char)(i + 1)));
							fmt::print("* QUIRK MOODS {}{}\n", what, line);
						}
			} else if (who == "each" || who == "all") {
				int next = atoi(what.c_str());
				for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
					auto* ca = dynamic_cast<CreatureAgent*>(a);
					auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
					if (!oc || !oc->isAlive() || !world.history)
						continue;
					const std::string mon = world.history->findMoniker(oc->getGenome());
					if (who == "each") {
						while (!Quirks::fits(next % Quirks::QUIRKS, a->genus))
							next++;
						const int q = next++ % Quirks::QUIRKS;
						const bool place = q == Quirks::HOMEBODY || q == Quirks::MOURNER;
						std::istringstream in(fmt::format("{} f - w {} 1 cryolab - {} 0", mon, Quirks::key(q), place ? fmt::format("{:.0f},{:.0f}", a->x, a->y) : std::string("-")));
						Quirks::readLine("quirk", in);
						oc->quirksRead = 0;
					}
					print(mon);
				}
			} else {
				std::string mon = who;
				if (world.history && !world.history->hasMoniker(who))
					for (auto& [m, d] : world.history->all())
						if (d.name == who)
							mon = m;
				if (const int q = Quirks::fromKey(what); q >= 0) {
					if (how == "take")
						Quirks::takeAway(mon, q);
					else
						Quirks::give(mon, q, how == "pass" || how == "hidden", how == "hidden");
				}
				print(mon);
			}
		} else if (cmd == "flight") { // "flight on|off": the Preferences box; "flight WHO": printed; "flight WHO STYLE": set, as by the Health Kit (none, wingless, body-wings, arm-wings); "flight WHO copies A B": their two copies; "flight WHO to X Y": sent there; "flight WHO skill F"; "flight WHO strength F"; "flight breed SPECIES SLOT STYLE": as by the Hatchery, those living too; "flight all STYLE|mixed [SKILL]": everyone
			std::string who, what;
			l >> who >> what;
			if (who == "on" || who == "off")
				Flight::setOn(who == "on");
			else if (who == "all") { // "flight all STYLE|mixed [SKILL]": every creature in the world, one of the three in turn if mixed
				float skill = -1;
				l >> skill;
				int n = 0;
				for (Agent* a : std::vector<Agent*>(world.creaturesNow()))
					if (auto* ca = dynamic_cast<CreatureAgent*>(a))
						if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()); oc && oc->getGenome() && world.history) {
							const int s = what == "mixed" ? 1 + n % 3 : std::max(0, Flight::styleFromKey(what));
							Flight::give(world.history->findMoniker(oc->getGenome()), (Flight::Style)s, Flight::BY_HAND);
							if (skill >= 0)
								oc->flySkill = skill;
							n++;
						}
				fmt::print("* FLIGHT all: {} set\n", n);
			} else if (who == "breed") {
				std::string style;
				int slot = 0;
				l >> slot >> style;
				const int s = Flight::styleFromKey(style), sp = atoi(what.c_str());
				Flight::setBreedStyle(sp, slot, s);
				fmt::print("* FLIGHT breed {} {}: {}; {} living set\n", sp, slot, Flight::styleName(s), s >= 0 ? Flight::giveToLiving(sp, slot, s) : 0);
			} else if (auto a = creature(who).lock()) {
				auto* sk = dynamic_cast<SkeletalCreature*>(a.get());
				auto* oc = sk ? dynamic_cast<oldCreature*>(sk->getCreature()) : nullptr;
				const std::string mon = oc && world.history ? world.history->findMoniker(oc->getGenome()) : std::string();
				if (oc && Flight::styleFromKey(what) >= 0)
					Flight::give(mon, (Flight::Style)Flight::styleFromKey(what), Flight::BY_HAND);
				else if (oc && what == "copies") {
					std::string x, y;
					l >> x >> y;
					Flight::Gene g = Flight::geneOf(mon);
					const Flight::Look look = Flight::lookOf(*oc->getGenome());
					g.copy = {Flight::Copy{(Flight::Style)std::max(0, Flight::styleFromKey(x)), look}, Flight::Copy{(Flight::Style)std::max(0, Flight::styleFromKey(y)), look}};
					g.shown = g.copy[0].style == Flight::NONE ? 1 : 0;
					g.source = Flight::BY_HAND;
					Flight::setGene(mon, g);
				} else if (oc && what == "to") {
					if (l >> oc->mindFlyX >> oc->mindFlyY)
						oc->mindFly = true;
				} else if (oc && what == "look") { // "flight WHO look SPECIES SLOTNAME": every part of that breed
					int sp = 0;
					std::string slot;
					if (l >> sp >> slot) {
						for (auto& gp : oc->getGenome()->genes)
							if (auto* g = dynamic_cast<creatureAppearanceGene*>(gp.get()))
								setGeneBreed(g->species, g->variant, sp, breedSlotFromName(slot));
						sk->skeletonInit();
					}
				} else if (oc && what == "skill")
					l >> oc->flySkill;
				else if (oc && what == "strength")
					l >> oc->flyEnergy;
				const char* why = "";
				const bool can = sk && sk->canFly(&why);
				fmt::print("* FLIGHT {}: {} skill {:.2f}, strength {:.2f}, {}\n", mon, Flight::describe(Flight::geneOf(mon)), oc ? oc->flySkill : 0.0f, oc ? oc->flyEnergy : 0.0f, can ? "can fly now" : why);
				if (what == "perches") { // "flight WHO perches": the floors near enough to fly to
					std::vector<FlightPerch> perches;
					sk->flightPerches(perches);
					for (auto& q : perches)
						fmt::print("* FLIGHT   room {} at {:.0f},{:.0f}, {:.0f} px\n", q.room, q.x, q.floor, q.distance);
				}
			}
		} else if (cmd == "hop") { // "hop on|off": the Preferences box; "hop WHO STYLE": set, as by the Health Kit (none, little, frog, kangaroo, mixed); "hop WHO copies A B": their two copies; "hop WHO": printed; "hop all STYLE|mix": everyone (mix: one of the four in turn); "hop breed SPECIES SLOT STYLE": as by the Hatchery, those living too
			std::string who, what;
			l >> who >> what;
			if (who == "on" || who == "off")
				Hopping::setOn(who == "on");
			else if (who == "all") {
				int n = 0;
				for (Agent* a : std::vector<Agent*>(world.creaturesNow()))
					if (auto* ca = dynamic_cast<CreatureAgent*>(a); ca && ca->getCreature() && world.history) {
						const int s = what == "mix" ? 1 + n % 4 : std::max(0, Hopping::styleFromKey(what));
						Hopping::give(world.history->findMoniker(ca->getCreature()->getGenome()), (Hopping::Style)s, Hopping::BY_HAND);
						n++;
					}
				fmt::print("* HOP all: {} set\n", n);
			} else if (who == "breed") {
				std::string style;
				int slot = 0;
				l >> slot >> style;
				const int s = Hopping::styleFromKey(style), sp = atoi(what.c_str());
				Hopping::setBreedStyle(sp, slot, s);
				fmt::print("* HOP breed {} {}: {}; {} living set\n", sp, slot, Hopping::styleName(s), s >= 0 ? Hopping::giveToLiving(sp, slot, s) : 0);
			} else if (auto a = creature(who).lock()) {
				auto* ca = dynamic_cast<CreatureAgent*>(a.get());
				const std::string mon = ca && ca->getCreature() && world.history ? world.history->findMoniker(ca->getCreature()->getGenome()) : std::string();
				if (Hopping::styleFromKey(what) >= 0)
					Hopping::give(mon, (Hopping::Style)Hopping::styleFromKey(what), Hopping::BY_HAND);
				else if (what == "copies") {
					std::string x, y;
					l >> x >> y;
					Hopping::Gene g;
					g.copy = {(Hopping::Style)std::max(0, Hopping::styleFromKey(x)), (Hopping::Style)std::max(0, Hopping::styleFromKey(y))};
					g.shown = g.copy[0] == Hopping::NONE ? 1 : 0;
					g.source = Hopping::BY_HAND;
					Hopping::setGene(mon, g);
				}
				fmt::print("* HOP {}: {}\n", mon, Hopping::describe(Hopping::geneOf(mon)));
			}
		} else if (cmd == "nurse") { // "nurse WHO": their nursing printed (Rich milk, store, nurser: Nursing.h); "nurse WHO store F": their store of milk set to F (0-1) of full; "nurse WHO hatched": as if WHO had just hatched (their mother's Oxytocin, once); "nurse BABY with NURSER [DX]": BABY put DX px (default 30) beside NURSER's middle on BABY's side, their feet level, and made hungry (Hunger 200); "nurse all": every creature in the world printed
			std::string who, what, other;
			l >> who;
			if (who == "all") { // ("nurse all": every creature in the world)
				for (Agent* a : std::vector<Agent*>(world.creaturesNow()))
					if (auto* ca = dynamic_cast<CreatureAgent*>(a))
						if (world.history && ca->getCreature())
							if (std::string m = world.history->findMoniker(ca->getCreature()->getGenome()); !m.empty())
								fmt::print("* NURSE {} genus {}: {}\n", m, (int)a->genus, Nursing::describe(m));
				who.clear();
			}
			auto monOf = [&](const std::string& w) {
				std::string mon = w;
				if (world.history && !world.history->hasMoniker(w))
					for (auto& [m, d] : world.history->all())
						if (d.name == w)
							mon = m;
				return mon;
			};
			const std::string mon = monOf(who);
			if (l >> what) {
				float f = 0;
				if (what == "store" && l >> f)
					Nursing::setStore(mon, f);
				else if (what == "hatched")
					Nursing::hatched(creature(mon).lock(), mon);
				else if (what == "with" && l >> other) {
					float dx = 30;
					l >> dx;
					if (auto b = creature(mon).lock())
						if (auto n = creature(monOf(other)).lock()) {
							const float side = b->x + b->getWidth() / 2.0f < n->x + n->getWidth() / 2.0f ? -1.0f : 1.0f;
							b->moveTo(n->x + n->getWidth() / 2.0f + side * dx - b->getWidth() / 2.0f, n->y + n->getHeight() - b->getHeight());
							if (auto* ca = dynamic_cast<CreatureAgent*>(b.get()))
								if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()))
									oc->addChemical(3, 200);
						}
				}
			}
			if (!who.empty())
				fmt::print("* NURSE {}: {}\n", mon, Nursing::describe(mon));
		} else if (cmd == "freckle") { // "freckle WHO hold F": starfreckle's surge held at F (-1: let go); "freckle eyes N": the eyes' glow (Starfreckle::EyeGlow), every creature redrawn
			std::string who, what;
			float f = 0;
			if (l >> who >> what) {
				if (who == "eyes") {
					Starfreckle::setEyeGlow(std::atoi(what.c_str()));
					for (auto& a : world.agents)
						if (auto* sk = a ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr)
							sk->skeletonInit();
				} else if (what == "hold" && l >> f) {
					if (auto a = creature(who).lock())
						if (auto* sk = dynamic_cast<SkeletalCreature*>(a.get()))
							sk->holdFreckleSurge(f);
				}
			}
		} else if (cmd == "event") { // "event WHO N [FOCUS]": see above
			std::string who, focus;
			int ev = -1;
			if (l >> who >> ev && ev >= 0 && ev < 256) {
				AgentRef a = creature(who);
				auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
				if (ca && ca->getCreature() && !a->isDying()) {
					if (l >> focus) {
						if (AgentRef f = creature(focus))
							ca->getCreature()->setAttentionFocus(f);
						else
							focus += " (not found)";
					}
					fmt::print("* Director event {} {}{}\n", who, ev, focus.empty() ? "" : " on " + focus);
					a->queueScript((unsigned short)ev);
				} else
					fmt::print("* Director event: no creature {}\n", who);
			}
		} else if (cmd == "chem") { // "chem WHO N AMOUNT": chemical N raised (or, negative, lowered) in that creature, "all" for every one
			std::string who;
			int chem = 0, amount = 0;
			if (l >> who >> chem >> amount)
				for (auto& a : world.agents) {
					auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
					auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
					if (!oc)
						continue;
					std::string mon = world.history->findMoniker(oc->getGenome());
					if (who != "all" && !(who == "marked" && creature(who).get() == a.get())) {
						if (mon != who && (!world.history->hasMoniker(mon) || world.history->getMoniker(mon).name != who))
							continue;
					}
					if (amount > 0)
						oc->addChemical((unsigned char)chem, (unsigned char)std::min(amount, 255));
					else if (amount < 0)
						oc->subChemical((unsigned char)chem, (unsigned char)std::min(-amount, 255));
					else if (who != "all") // (0: only shown)
						fmt::print("* Director chem {} {}: {}\n", mon, chem, (int)oc->getChemical((unsigned char)chem));
				}
		} else if (cmd == "hatch") { // "hatch GENOME SEX X Y NAME [MOTHER [FATHER]]": a creature made from Genetics/GENOME.gen (4 letters; SEX 1 male, 2 female) at world X, Y (its feet), named NAME, with those creatures (monikers or names, "-" none) as its parents
			std::string gen, name, mother, father;
			int sex = 0;
			float hx = 0, hy = 0;
			if (l >> gen >> sex >> hx >> hy >> name && gen.size() == 4) {
				l >> mother >> father;
				for (auto& a : world.agents)
					if (a && a->var[97].hasInt() && a->var[97].getInt() == 77)
						a->var[97].setInt(0);
				try {
					world.executeInitScriptText("director", fmt::format("new: crea tokn {} {} setv ov97 77", gen, sex));
				} catch (std::exception& e) {
					fmt::print("* Director hatch {}: {}\n", gen, e.what());
				}
				for (auto& a : world.agents) {
					auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
					if (!ca || !ca->getCreature() || !a->var[97].hasInt() || a->var[97].getInt() != 77)
						continue;
					a->var[97].setInt(0);
					a->moveTo(hx - a->getWidth() / 2.0f, hy - a->getHeight());
					std::string mon = world.history->findMoniker(ca->getCreature()->getGenome());
					monikerData& m = world.history->getMoniker(mon);
					m.name = name;
					auto parentOf = [&](const std::string& who) {
						if (who.empty() || who == "-")
							return std::string();
						if (AgentRef p = creature(who))
							if (auto* pc = dynamic_cast<CreatureAgent*>(p.get()); pc && pc->getCreature())
								return world.history->findMoniker(pc->getCreature()->getGenome());
						return who;
					};
					m.mother = parentOf(mother);
					m.father = parentOf(father);
					fmt::print("* Director hatch {}: {} \"{}\" {} at {:.0f},{:.0f}, mother {} father {}\n", gen, mon, name, sex == 2 ? "female" : "male", hx, hy,
						m.mother.empty() ? "-" : m.mother, m.father.empty() ? "-" : m.father);
				}
			}
		} else if (cmd == "importbreed") { // "importbreed FILE": a breed pack imported as the Breeder's Kit does, without the review
			std::string file, message;
			std::getline(l >> std::ws, file);
			const bool ok = Openc2eImgui::ImportBreedPackQuietly(file, fs::path(file).stem().string(), false, message, "");
			fmt::print("* Director importbreed {}: {} {}\n", file, ok ? "ok" : "FAILED", message);
		} else if (cmd == "dress") { // "dress FROM SPECIES SLOT NEW": Genetics/NEW.gen, FROM.gen with every part of its body from that picture set (0-3) and slot
			std::string from, slot, made;
			int species = 0;
			if (l >> from >> species >> slot >> made) {
				const fs::path genetics = Openc2eImgui::BreedDataSubdir(getUserDataDir(), "Genetics");
				std::ifstream in(genetics / (from + ".gen"), std::ios::binary);
				const std::vector<uint8_t> genes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				std::map<std::pair<int, int>, std::pair<int, int>> moves;
				for (auto& k : Openc2eImgui::GenomeAppearanceSlots(genes))
					moves[k] = {species, breedSlotFromName(slot)};
				const auto dressed = Openc2eImgui::GenomeWithBreedsMoved(genes, moves);
				std::ofstream(genetics / (made + ".gen"), std::ios::binary).write((const char*)dressed.data(), dressed.size());
				fmt::print("* Director dress {}: {} bytes, {} breed(s) replaced\n", made, dressed.size(), moves.size());
			}
		} else if (cmd == "portraits") { // "portraits FOLDER POSE[;POSE...]": every creature photographed in those poses
			std::string folder, all, pose;
			if (l >> folder >> all) {
				std::vector<std::string> poses;
				std::istringstream list(all);
				while (std::getline(list, pose, ';'))
					poses.push_back(pose);
				fmt::print("* Director portraits: {} made in {}\n", BirthPortrait::photographAll(folder, poses), folder);
			}
		} else if (cmd == "chems") { // "chems WHO N,N,...": prints those chemicals of that creature (a moniker or a name; "all"), with its life stage, where it is, its sense cells 16-19 and drive cell 17 (the genome bridge's)
			std::string who, list;
			if (l >> who >> list)
				for (auto& a : world.agents) {
					auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
					auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
					if (!oc)
						continue;
					std::string mon = world.history->findMoniker(oc->getGenome());
					std::string nm = world.history->hasMoniker(mon) ? world.history->getMoniker(mon).name : std::string();
					if (who != "all" && mon != who && nm != who)
						continue;
					std::string out;
					std::istringstream ls(list);
					for (std::string n; std::getline(ls, n, ',');)
						if (!n.empty())
							out += fmt::format(" {}={}", n, (int)oc->getChemical((unsigned char)std::clamp(std::atoi(n.c_str()), 0, 255)));
					std::string cells;
					if (oldBrain* b = oc->getBrain()) {
						if (oldLobe* s = b->getLobeByTissue(5))
							for (unsigned int n = 16; n < 20 && n < s->getNoNeurons(); n++)
								cells += fmt::format(" s{}={}", n, (int)s->getNeuron(n)->output);
						if (oldLobe* d = b->getLobeByTissue(1); d && d->getNoNeurons() > 17)
							cells += fmt::format(" d17={}", (int)d->getNeuron(17)->state);
					}
					fmt::print("* CHEMS t{} {} \"{}\" {} stage {} at {:.0f},{:.0f} {}:{}{}\n", world.tickcount, mon, nm, oc->isFemale() ? "F" : "M", (int)oc->getStage(),
						a->x + a->getWidth() / 2.0f, a->y + a->getHeight(), oc->isAlive() ? "alive" : "dead", out, cells);
				}
		} else if (cmd == "mind") { // "mind WHO LINE": a line of saved mind state added to that creature's mind (as a save's), NOW in it read as its mind's tick and HEREX, HEREY as its middle: "mind Pip swimlink 7137 856 7318 859 3 0"
			std::string who, rest;
			l >> who;
			std::getline(l, rest);
			for (auto& a : world.agents) {
				auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
				auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
				if (!oc || !oc->getMind())
					continue;
				std::string mon = world.history->findMoniker(oc->getGenome());
				if (who == "selected" ? world.selectedcreature.lock() != a : who != "all" && mon != who && (!world.history->hasMoniker(mon) || world.history->getMoniker(mon).name != who))
					continue;
				std::string line = rest;
				const std::pair<const char*, int> tokens[] = {{"NOW", (int)(oc->getTicks() / 4)}, {"HEREX", (int)(a->x + a->getWidth() / 2)}, {"HEREY", (int)(a->y + a->getHeight() / 2)}};
				for (auto& [token, value] : tokens)
					for (size_t at; (at = line.find(token)) != std::string::npos;)
						line.replace(at, std::string(token).size(), std::to_string(value));
				oc->getMind()->loadState(line + "\n");
				fmt::print("* Director mind {}:{}\n", who, line);
			}
		} else if (cmd == "harm") { // "harm WHO": each organ's life force and what has harmed it lately (the cause a failure would be put down to); "harm WHO N S L" first sets organ N's to S% now and L% lasting (WHO: a moniker, or "selected")
			std::string who;
			int organ = -1;
			float now = 0, lasting = 0;
			l >> who;
			if (!(l >> organ >> now >> lasting))
				organ = -1;
			for (auto& a : world.agents) {
				auto* ca = a && !a->isDying() ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
				auto* c2 = ca ? dynamic_cast<c2Creature*>(ca->getCreature()) : nullptr;
				if (!c2 || (who == "selected" ? a.get() != world.selectedcreature.get() : world.history->findMoniker(c2->getGenome()) != who))
					continue;
				const auto& organs = c2->getOrgans();
				for (size_t i = 0; i < organs.size(); i++) {
					auto& o = organs[i];
					if (o->getInitialLifeforce() <= 0)
						continue;
					if ((int)i == organ)
						o->restoreLifeforce(o->getInitialLifeforce() * now / 100, o->getInitialLifeforce() * lasting / 100);
					std::string chems;
					for (auto& [ch, lost] : o->harmByChem)
						chems += fmt::format(" {}:{:.1f}", ch, lost);
					fmt::print("* Director harm {} organ {}: long-term {:.0f}% short-term {:.0f}%; energy {:.1f} age {:.1f}{}; main {}\n", who, i,
						100 * o->getLongTermLifeforce() / o->getInitialLifeforce(), 100 * o->getShortTermLifeforce() / o->getInitialLifeforce(), o->harmEnergy, o->harmAge, chems, o->mainHarm());
				}
			}
		} else if (cmd == "savebase") { // savebase NAME: File > Save as Base World
			std::string name, err;
			std::getline(l >> std::ws, name);
			fmt::print("* Director savebase {}: {}\n", name, Openc2eImgui::SaveBaseWorld(name, err) ? "saved" : err);
		} else if (cmd == "replacebase") { // replacebase NAME: Save as Base World, then Replace
			std::string name, err;
			std::getline(l >> std::ws, name);
			fmt::print("* Director replacebase {}: {}\n", name, Openc2eImgui::SaveBaseWorld(name, err, true) ? "replaced" : err);
		} else if (cmd == "baseof") { // baseof: the base world Save as Base World offers
			fmt::print("* Director baseof: '{}'\n", Openc2eImgui::BaseWorldOf(engine.currentworlddir));
		} else if (cmd == "prefsfile") { // prefsfile save|load PATH: Preferences > Save to a file / Load from a file (load: at the next opening, no restart)
			std::string how, path, err;
			l >> how;
			std::getline(l >> std::ws, path);
			bool ok = how == "save" ? savePreferencesFile(path, err) : loadPreferencesFileAtNextOpen(path, err);
			fmt::print("* Director prefsfile {} {}: {}\n", how, path, ok ? "done" : err);
		} else if (cmd == "keys") { // keys: this world's keys, as read, and Save World's
			fmt::print("* Director keys: '{}' wheel '{}'; save is '{}'\n", readPlayerSetting("shortcuts"), readPlayerSetting("mousewheel"), Openc2eImgui::ShortcutText("save"));
		} else if (cmd == "copyprefs") { // copyprefs WORLD: Preferences > Copy to... that world
			std::string name;
			std::getline(l >> std::ws, name);
			auto w = Openc2eImgui::FindWorld(name);
			fmt::print("* Director copyprefs {}: {}\n", name, w && copySettingsToWorld(w->dir) ? "copied" : "failed");
		} else if (cmd == "newworldprefs") { // Preferences > Use for new worlds
			fmt::print("* Director newworldprefs: {}\n", keepSettingsForNewWorlds() ? "kept" : "failed");
		} else if (cmd == "removeone") { // removeone F G S: the Agent Injector's Remove one..., the first of that kind clicked
			std::string first;
			l >> first;
			int g = 0, sp = 0;
			if (first == "pick") // "removeone pick": the button pressed, the hand picking
				Openc2eImgui::DirectorRemoveOne(-1, 0, 0);
			else if (l >> g >> sp)
				Openc2eImgui::DirectorRemoveOne(atoi(first.c_str()), g, sp);
		} else if (cmd == "injecthand" || cmd == "injectadd") { // injecthand NAME: Add to world with "Into the hand" ticked; injectadd NAME: unticked
			std::string name;
			std::getline(l >> std::ws, name);
			Openc2eImgui::DirectorAddByHand(name, cmd == "injecthand");
		} else if (cmd == "inject" || cmd == "uninject") { // inject NAME / uninject NAME: the Agent Injector's Add to world / Remove from world
			std::string name;
			std::getline(l >> std::ws, name);
			CobManager cobs;
			cobs.update();
			auto it = std::find_if(cobs.objects.begin(), cobs.objects.end(), [&](auto& o) { return o.name == name; });
			if (it == cobs.objects.end())
				fmt::print("* Director {} {}: no such object\n", cmd, name);
			else {
				try {
					if (cmd == "inject")
						cobs.inject(*it, true);
					else
						if (std::string note = cobs.remove(*it, true); !note.empty())
							fmt::print("* Director {} {}: {}\n", cmd, name, note);
					fmt::print("* Director {} {}: done\n", cmd, name);
				} catch (std::exception& e) {
					fmt::print("* Director {} {}: {}\n", cmd, name, e.what());
				}
			}
		} else if (cmd == "antibodies") { // antibodies: each ill creature's or one with given antibody
			Disease::printAntibodies();
		} else if (cmd == "hatchcross") { // "hatchcross A B N X Y": N babies of two genome files (each crossed afresh, as at a mating), standing from X, 40 apart, on the floor below Y
			std::string ga, gb;
			int n = 0, x0 = 0, y0 = 0;
			if (l >> ga >> gb >> n >> x0 >> y0)
				for (int i = 0; i < n; i++) {
					auto mum = world.loadGenome(ga), dad = world.loadGenome(gb);
					if (!mum || !dad)
						break;
					auto child = i % 2 ? crossGenomes(*dad, *mum, gb, ga) : crossGenomes(*mum, *dad, ga, gb);
					const std::string name = storeGenome(*child);
					world.executeInitScriptText("director", fmt::format("inst new: crea tokn {} 0 setv var7 posb subv var7 post setv var8 {} subv var8 var7 mvto {} var8", name, y0, x0 + i * 40));
					fmt::print("* Director hatchcross {} {} {}: {} genes\n", ga, gb, name, child->genes.size());
				}
		} else if (cmd == "breed") { // "breed MUM DAD N X Y [NAME]": N young of two creatures of the world (names or monikers), conceived and hatched at once, males and females in turn, from X, 40 apart, on the floor below Y; named NAME1, NAME2 ...
			std::string mum, dad, as;
			int n = 0, x0 = 0, y0 = 0;
			if (l >> mum >> dad >> n >> x0 >> y0 && world.history) {
				l >> as;
				for (std::string* who : {&mum, &dad})
					if (!world.history->hasMoniker(*who))
						for (auto& [m, d] : world.history->all())
							if (d.name == *who) {
								*who = m;
								break;
							}
				for (int i = 0; i < n; i++) {
					auto gm = world.history->hasMoniker(mum) ? world.history->getMoniker(mum).genome.lock() : nullptr, gd = world.history->hasMoniker(dad) ? world.history->getMoniker(dad).genome.lock() : nullptr;
					if (!gm || !gd) {
						fmt::print("* Director breed: no such pair ({} and {})\n", mum, dad);
						break;
					}
					const std::string name = storeGenome(*crossGenomes(*gm, *gd, mum, dad));
					Experiments::conceived(name, mum, dad);
					std::set<std::string> before;
					for (auto& [m, d] : world.history->all())
						before.insert(m);
					world.executeInitScriptText("director", fmt::format("inst new: crea tokn {} {} setv var7 posb subv var7 post setv var8 {} subv var8 var7 mvto {} var8", name, 1 + i % 2, y0, x0 + i * 40));
					for (auto& [m, d] : world.history->all())
						if (!before.count(m) && !as.empty())
							d.name = as + std::to_string(i + 1);
				}
			}
		} else if (cmd == "caos") {
			std::string text;
			std::getline(l, text);
			world.executeInitScriptText("director", text);
		} else if (cmd == "c1open") { // c1open 0|1: Preferences' Old Albia box unticked or ticked
			int o = 0;
			if (l >> o)
				C1Layer::setOpen(o != 0);
		} else if (cmd == "near") { // prints every object inside world X0 Y0 X1 Y1
			float x0, y0, x1, y1;
			if (l >> x0 >> y0 >> x1 >> y1)
				for (auto& a : world.agents)
					if (a && a->x + a->getWidth() >= x0 && a->x <= x1 && a->y + a->getHeight() >= y0 && a->y <= y1)
						fmt::print("* Director near {} {} {} at {:.0f},{:.0f} {}x{} plane {} attr {} sprite {}\n", (int)a->family, (int)a->genus, (int)a->species, a->x, a->y,
							a->getWidth(), a->getHeight(), a->getZOrder(), (int)a->attr, [&] {
							auto* sp = dynamic_cast<SpritePart*>(a->part(0));
							std::string out = sp && sp->getSprite() ? sp->getSprite()->getName() : std::string("-");
							// (and each part's pose)
							for (unsigned int id = 0; id < 8; id++)
								if (auto* p = dynamic_cast<SpritePart*>(a->part(id)))
									out += fmt::format(" p{}:{}", id, p->getPose());
							return out; }());
		} else if (cmd == "letgo") { // letgo F G S: each such object settles as if the hand let go of it where it is
			int f, g, sp;
			if (l >> f >> g >> sp)
				for (auto& a : world.agents)
					if (a && a->family == f && a->genus == g && (int)a->species == sp) {
						a->falling = true;
						SettleWhereLetGo(a.get());
					}
		} else if (cmd == "find") { // prints where each object of a kind is
			int f, g, sp;
			if (l >> f >> g >> sp)
				for (auto& a : world.agents)
					if (a && (!f || a->family == f) && (!g || a->genus == g) && (!sp || a->species == sp)) // (0: any)
					{
						std::string pic;
						if (auto* sp = dynamic_cast<SpritePart*>(a->part(0)); sp && sp->getSprite())
							pic = fmt::format(" sprite {} first {} plane {} bhvr {} {}", sp->getSprite()->getName(), sp->getFirstImg(), sp->getZOrder(), a->clac[0], a->c2touch);
						// (a creature: its moniker, life stage and sex too)
						if (auto* ca = dynamic_cast<CreatureAgent*>(a.get()); ca && ca->getCreature())
							if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()))
								pic += fmt::format(" moniker {} stage {} {}{}", world.history->findMoniker(oc->getGenome()), (int)oc->getStage(), oc->isFemale() ? "female" : "male", oc->isAlive() ? "" : " dead");
						fmt::print("* Director find {} {} {} {} at {:.0f},{:.0f} {}x{} attr {} actv {} carried {}{}\n", (int)a->family, (int)a->genus, (int)a->species, fmt::ptr(a.get()), a->x, a->y, a->getWidth(), a->getHeight(),
							(int)a->attr, (int)a->actv, a->carriedby ? 1 : 0, pic + fmt::format(" vel {:.1f},{:.1f} timer {} ov50 {} room {}", a->velx, a->vely, a->timerrate, a->var[50].hasInt() ? a->var[50].getInt() : -999,
																   [&] { auto r = world.map->roomAt(a->x + a->getWidth() / 2.0f, a->y + a->getHeight() / 2.0f); return r ? fmt::format("{} ({}-{}, {}-{}, type {})", r->id, r->x_left, r->x_right, r->y_left_ceiling, r->y_left_floor, r->type) : std::string("none"); }())
																   // (the script it is running, if any, and whether it LOCKed)
																   + (a->vm && a->vm->currentscript ? fmt::format(" script {}{}{} va00 {} va01 {}", a->vm->currentscript->scrp, a->vm->lock ? " locked" : "", a->vm->isBlocking() ? " waiting" : "", a->vm->var[0].dump(), a->vm->var[1].dump()) : std::string())
														   // (and its first object variables)
														   + fmt::format(" ov00-03 {} {} {} {}", a->var[0].dump(), a->var[1].dump(), a->var[2].dump(), a->var[3].dump()));
					}
		} else if (cmd == "hand") { // the hand's pointer on a creature (by moniker), DX DY from its middle, without a click
			std::string who;
			float dx = 0, dy = 0;
			l >> who >> dx >> dy;
			AgentRef a = creature(who);
			if (!a && world.history) // (or by its name)
				for (auto& [mon, m] : world.history->all()) {
					std::string n = m.name, w = who;
					for (auto* t : {&n, &w})
						std::transform(t->begin(), t->end(), t->begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
					if (m.owner && !m.died && !n.empty() && n == w)
						a = m.owner;
				}
			auto* hand = dynamic_cast<PointerAgent*>(world.hand());
			if (a && hand) {
				const float hx = a->x + a->getWidth() / 2.0f + dx, hy = a->y + a->getHeight() / 2.0f + dy;
				hand->moveTo(hx - (hand->pointerX() - hand->x), hy - (hand->pointerY() - hand->y));
				auto* ca = dynamic_cast<CreatureAgent*>(a.get());
				auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
				fmt::print("* Director hand on {} (unid {}, stage {}) at {:.0f},{:.0f}\n", who, a->getUNID(), oc ? (int)oc->getStage() : -1, hx, hy);
			} else
				fmt::print("* Director hand: no creature {}\n", who);
		} else if (cmd == "walk") { // "walk WHO east|west|off": walks that way, whatever their mind would do, till told off
			std::string who, way;
			l >> who >> way;
			AgentRef a = creature(who);
			if (auto* sk = dynamic_cast<SkeletalCreature*>(a.get())) {
				a->stopScript();
				sk->directWalk(way == "east" ? 1 : way == "west" ? -1 : 0);
			}
		} else if (cmd == "lead") { // "lead A by B": creature B takes A's hand; "lead WHO?": printed (HandHolding.h)
			std::string who, how, by;
			l >> who >> how >> by;
			if (!who.empty() && who.back() == '?') {
				AgentRef a = creature(who.substr(0, who.size() - 1));
				fmt::print("* Director lead {} {}\n", who, a ? HandHolding::describe(a.get()) : std::string("no such creature"));
			} else {
				AgentRef a = creature(who), b = creature(by);
				fmt::print("* Director lead {} by {}: {}\n", who, by, a && b && HandHolding::takeHand(b.get(), a.get()) ? "taken" : "not taken");
			}
		} else if (cmd == "dance") { // "dance WHO bop|kicks|... [with WHO] [for TICKS]", "dance WHO off|like|news", "dance WHO?": printed (Dancing.h)
			std::string who, how, word, other;
			unsigned int ticks = 0;
			l >> who >> how;
			while (l >> word)
				if (word == "with")
					l >> other;
				else if (word == "for")
					l >> ticks;
			const bool ask = !who.empty() && who.back() == '?';
			if (ask)
				who.pop_back();
			AgentRef a = creature(who), b = other.empty() ? AgentRef() : creature(other);
			auto* ca = dynamic_cast<CreatureAgent*>(a.get());
			auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (!oc)
				fmt::print("* Director dance: no creature {}\n", who);
			else if (ask)
				fmt::print("* Director dance {}\n", Dancing::describe(a.get()));
			else if (how == "off")
				Dancing::stop(a.get(), "told to");
			else if (how == "news")
				Dancing::goodNews(oc, 1, "the director's");
			else
				fmt::print("* Director dance {} {}: {}\n", who, how, Dancing::make(a.get(), DanceSteps::fromKey(how), b.get(), ticks) ? "dancing" : "cannot");
		} else if (cmd == "hold") { // a creature picks up the nearest object of a kind, as its "get" does (the object's pickup, from it)
			std::string who;
			int f = 0, g = 0, sp = 0;
			l >> who >> f >> g >> sp;
			AgentRef a = creature(who);
			if (!a && world.history)
				for (auto& [mon, m] : world.history->all())
					if (m.owner && !m.died && !m.name.empty() && m.name == who)
						a = m.owner;
			Agent* best = nullptr;
			float least = 1e9f;
			for (auto& o : world.agents)
				if (a && o && o.get() != a.get() && !o->isDying() && (!f || o->family == f) && (!g || o->genus == g) && (!sp || o->species == sp) && !o->carriedby)
					if (float d = std::hypot(o->x - a->x, o->y - a->y); d < least)
						least = d, best = o.get();
			if (best && best->fireScript(4, a.get(), caosValue(), caosValue()))
				fmt::print("* Director hold: {} holds {} {} {} (category {}): {}\n", who, (int)best->family, (int)best->genus, best->species, best->category, a->carrying.get() == best ? "carried" : "not carried");
			else
				fmt::print("* Director hold: {} could not pick up {} {} {}\n", who, f, g, sp);
		} else if (cmd == "eat" || cmd == "push") { // "eat WHO F G S": that creature eats the nearest object of that kind (the object's eat script, 12, from them, as their "eat" sends it); "push WHO F G S": pushes it (its activate 1 script, 1, from them, as their "push" sends it)
			const int script = cmd == "push" ? 1 : 12;
			std::string who;
			int f = 0, g = 0, sp = 0;
			l >> who >> f >> g >> sp;
			AgentRef a = creature(who);
			if (!a && world.history)
				for (auto& [mon, m] : world.history->all())
					if (m.owner && !m.died && !m.name.empty() && m.name == who)
						a = m.owner;
			std::shared_ptr<Agent> best; // (held: its script may end with it gone)
			float least = 1e9f;
			for (auto& o : world.agents)
				if (a && o && o.get() != a.get() && !o->isDying() && (!f || o->family == f) && (!g || o->genus == g) && (!sp || o->species == sp))
					if (float d = std::hypot(o->x - a->x, o->y - a->y); d < least)
						least = d, best = o;
			if (best && best->fireScript(script, a.get(), caosValue(), caosValue()))
				fmt::print("* Director {}: {} {} {} {} {} at {:.0f},{:.0f}\n", cmd, who, script == 1 ? "pushes" : "eats from", (int)best->family, (int)best->genus, best->species, best->x, best->y);
			else
				fmt::print("* Director {}: {} could not {} {} {} {}\n", cmd, who, cmd, f, g, sp);
		} else if (cmd == "rename") { // a creature's name (by moniker), as the Owner's Kit sets it
			std::string who, name;
			l >> who;
			std::getline(l, name);
			name.erase(0, name.find_first_not_of(" \t"));
			if (who == "marked") // (the one a caos cue made: see creature)
				if (auto* ca = dynamic_cast<CreatureAgent*>(creature(who).get()); ca && ca->getCreature() && world.history)
					who = world.history->findMoniker(ca->getCreature()->getGenome());
			if (world.history && world.history->hasMoniker(who))
				world.history->getMoniker(who).name = name, fmt::print("* Director rename {} {}\n", who, name);
		} else if (cmd == "hover") { // the hand and the mouse at world X, Y, without a click
			float hx, hy;
			std::string first;
			l >> first;
			bool at = false;
			if (first == "view") { // "hover view X Y": at the window's X, Y in the world view
				float vx, vy;
				if (l >> vx >> vy) {
					hx = engine.camera->getX() + vx / engine.zoom;
					hy = engine.camera->getY() + vy / engine.zoom;
					at = true;
				}
			} else {
				hx = (float)atof(first.c_str());
				at = (bool)(l >> hy);
			}
			if (at && world.hand()) {
				auto* hand = dynamic_cast<PointerAgent*>(world.hand());
				hand->moveTo(hx - (hand->pointerX() - hand->x), hy - (hand->pointerY() - hand->y));
				float fb = std::max(0.01f, ImGui::GetIO().DisplayFramebufferScale.x);
				ImGui::GetIO().AddMousePosEvent(ImGuiUtils::WindowX((hx - engine.camera->getX()) * engine.zoom / fb), ((hy - engine.camera->getY()) * engine.zoom + Openc2eImGui::GetViewportOffsetTop()) / fb);
			}
		} else if (cmd == "clickmap") { // "clickmap X0 Y0 X1 Y1": what a left click hits over that much of the world, a character for each 2 px (C a creature, a digit an object's part, . nothing)
			int x0, y0, x1, y1;
			if (l >> x0 >> y0 >> x1 >> y1)
				for (int my = y0; my <= y1; my += 2) {
					std::string row;
					for (int mx = x0; mx <= x1; mx += 2) {
						CompoundPart* hit = world.partAt(mx, my, true, false, true);
						row += !hit ? '.' : hit->getParent()->family == 4 ? 'C' : (char)('0' + hit->id % 10);
					}
					fmt::print("* Director clickmap {} {}\n", my, row);
				}
		} else if (cmd == "click" || cmd == "rclick") { // the hand's left or right button at world X, Y
			float cx, cy;
			std::string first;
			l >> first;
			bool at = false;
			if (first == "on") { // "click on F G S [DX DY]": the middle of the first object of that kind (or DX, DY from its corner)
				int f, g, sp;
				if (l >> f >> g >> sp) {
					float dx = 0, dy = 0;
					const bool offset = (bool)(l >> dx >> dy);
					for (auto& a : world.agents)
						if (a && a->family == f && a->genus == g && a->species == sp) {
							cx = offset ? a->x + dx : a->x + a->getWidth() / 2.0f;
							cy = offset ? a->y + dy : a->y + a->getHeight() / 2.0f;
							at = true;
							break;
						}
				}
			} else if (first == "followed") { // "click followed": the middle of the creature the view follows
				if (AgentRef f = engine.camera->trackedAgent()) {
					cx = f->x + f->getWidth() / 2.0f;
					cy = f->y + f->getHeight() / 2.0f;
					// (a creature: its body as drawn; its box's middle may be bare)
					float nx, ny;
					if (auto* sc = dynamic_cast<SkeletalCreature*>(f.get()); sc && sc->drawnNeck(nx, ny))
						cx = nx, cy = ny + 20;
					at = true;
					Agent* under = world.agentAt(cx, cy, false, true);
					fmt::print("* Director click followed at {:.0f},{:.0f}: {}\n", cx, cy, under ? under->identify() : std::string("nothing"));
				}
			} else if (first == "here" && world.hand()) { // "click here": where the hand is
				cx = (float)world.hand()->pointerX();
				cy = (float)world.hand()->pointerY();
				at = true;
			} else {
				cx = (float)atof(first.c_str());
				at = (bool)(l >> cy);
			}
			if (at && world.hand()) {
				auto* hand = dynamic_cast<PointerAgent*>(world.hand());
				hand->moveTo(cx - (hand->pointerX() - hand->x), cy - (hand->pointerY() - hand->y));
				if (CompoundPart* hit = world.partAt(hand->pointerX(), hand->pointerY(), true, false, cmd == "click"))
					fmt::print("* Director {} hits {}, part {} at plane {}\n", cmd, hit->getParent()->identify(), hit->id, hit->getZOrder());
				BackendEvent e{};
				e.button = cmd == "rclick" ? buttonright : buttonleft;
				e.type = eventmousebuttondown;
				hand->handleEvent(e);
				e.type = eventmousebuttonup;
				hand->handleEvent(e);
			}
		} else if (cmd == "uiclick" || cmd == "uirclick") { // a left (or right) click on the window's own X, Y (the kits, menus and bars)
			float ux, uy;
			if (l >> ux >> uy) {
				float fb = std::max(0.01f, ImGui::GetIO().DisplayFramebufferScale.x);
				// (with kits in their own windows the pointer is in desktop
				// coordinates: the game window's own corner is added)
				const ImVec2 corner = (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) ? ImGui::GetMainViewport()->Pos : ImVec2(0, 0);
				ImGui::GetIO().AddMousePosEvent(ImGuiUtils::WindowX(corner.x + ux / fb), corner.y + uy / fb);
				const int button = cmd == "uirclick" ? 1 : 0;
				ImGui::GetIO().AddMouseButtonEvent(button, true);
				ImGui::GetIO().AddMouseButtonEvent(button, false);
				fmt::print("* Director {} {} {}: camera at {},{}\n", cmd, ux, uy, engine.camera->getX(), engine.camera->getY());
			}
		} else if (cmd == "uipress" || cmd == "uimove" || cmd == "uirelease") { // uipress X Y, uimove X Y, uirelease: the parts of a drag in the kits, each at a time of its own
			ImGuiIO& io = ImGui::GetIO();
			float ux, uy;
			if (cmd != "uirelease" && l >> ux >> uy) {
				const float fb = std::max(0.01f, io.DisplayFramebufferScale.x);
				const ImVec2 corner = (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) ? ImGui::GetMainViewport()->Pos : ImVec2(0, 0);
				io.AddMousePosEvent(ImGuiUtils::WindowX(corner.x + ux / fb), corner.y + uy / fb);
			}
			if (cmd != "uimove")
				io.AddMouseButtonEvent(0, cmd == "uipress");
		} else if (cmd == "lock" || cmd == "unlock") { // every object of kind F G S locked or disabled, or not (ObjectLocks.h)
			int f, g, sp;
			if (l >> f >> g >> sp)
				for (auto& a : std::list<std::shared_ptr<Agent>>(world.agents.begin(), world.agents.end()))
					if (a && a->family == f && a->genus == g && (int)a->species == sp)
						ObjectLocks::setLocked(a.get(), cmd == "lock");
		} else if (cmd == "clip") { // Help > Record a Clip (ClipRecorder.h)
			std::string what, on;
			l >> what >> on;
			if (what == "start")
				ClipRecorder::start();
			else if (what == "stop")
				ClipRecorder::stop();
			else if (what == "last")
				ClipRecorder::saveLast();
			else if (what == "keep")
				ClipRecorder::setKeeping(on != "off");
			else if (what == "window")
				Openc2eImgui::OpenClipWindow();
			else if (what == "memory")
				fmt::print("* Director clip: {:.1f} MB, {:.1f} s recorded, {:.1f} s kept{}\n", ClipRecorder::memoryUsed() / 1e6, ClipRecorder::recordedSeconds(), ClipRecorder::keptSeconds(), ClipRecorder::making() ? ", making one" : "");
		} else if (cmd == "windowsize") {
			int w = 0, h = 0;
			if (l >> w >> h && w > 0 && h > 0)
				SDL_SetWindowSize(ImGuiUtils::DialogParent(), w, h);
		} else if (cmd == "fkey") {
			int n = 0;
			if (l >> n && n >= 1 && n <= 12)
				fmt::print("* Director F{}: {}\n", n, Openc2eImgui::RunShortcut(OPENC2E_KEY_F1 + n - 1, false, false) ? "ran" : "nothing");
		} else if (cmd == "holdkey") { // a letter key held on the world: "holdkey W 1.5" (seconds)
			std::string k;
			double sec = 0;
			if (l >> k >> sec && k.size() == 1 && std::isalpha((unsigned char)k[0])) {
				BackendEvent e;
				e.type = eventrawkeydown;
				e.key = OPENC2E_KEY_A + (std::toupper((unsigned char)k[0]) - 'A');
				s_heldForTest[e.key] = engine.get_ticks_msec() + (uint64_t)(sec * 1000);
				engine.handleRawKeyDown(e);
				engine.handleTypedLetter((char32_t)std::tolower((unsigned char)k[0]));
				fmt::print("* Director holdkey {}: view at {},{}, typing {}\n", k, (int)engine.camera->getX(), (int)engine.camera->getY(), world.focusagent ? "yes" : "no");
			}
		} else if (cmd == "return") { // Return pressed on the world
			BackendEvent e;
			e.type = eventrawkeydown;
			e.key = OPENC2E_KEY_RETURN;
			engine.handleRawKeyDown(e);
			fmt::print("* Director return: view at {},{}, typing {}\n", (int)engine.camera->getX(), (int)engine.camera->getY(), world.focusagent ? "yes" : "no");
		} else if (cmd == "putallback") { // Preferences > Objects > Put All Back (HandMovable.h)
			HandMovable::putAllBack();
		} else if (cmd == "movable") { // "movable 0|1": Preferences > "Make all stationary objects movable"; "movable lock": Lock position clicked for the object the layer tools are shown for
			std::string w;
			l >> w;
			if (w == "lock")
				HandMovable::toggleLock();
			else
				HandMovable::setOn(w == "1");
			fmt::print("* Director movable {}: {}, {}\n", w, HandMovable::on() ? "on" : "off", HandMovable::toolsLocked() ? "locked" : "not locked");
		} else if (cmd == "ctrlkey") { // a letter pressed with Ctrl, as the Keys tab has it ("ctrlkey Z")
			std::string k;
			if (l >> k && k.size() == 1 && std::isalpha((unsigned char)k[0])) {
				bool ran = Openc2eImgui::RunShortcut(OPENC2E_KEY_A + (std::toupper((unsigned char)k[0]) - 'A'), true, false);
				fmt::print("* Director Ctrl+{}: {}\n", k, ran ? "ran" : "nothing");
			}
		} else if (cmd == "uikey") { // a key pressed in the kits and menus: "uikey Z", "uikey ctrl Z", "uikey esc"
			std::string w, k;
			bool ctrl = false;
			while (l >> w) {
				if (w == "ctrl")
					ctrl = true;
				else
					k = w;
			}
			ImGuiKey key = k == "esc" ? ImGuiKey_Escape : k.size() == 1 && std::isalpha((unsigned char)k[0]) ? (ImGuiKey)(ImGuiKey_A + (std::toupper((unsigned char)k[0]) - 'A')) : ImGuiKey_None;
			for (int i = ImGuiKey_NamedKey_BEGIN; i < ImGuiKey_NamedKey_END && key == ImGuiKey_None; i++)
				if (k == ImGui::GetKeyName((ImGuiKey)i)) // (any other by its name: "uikey Comma", "uikey F5")
					key = (ImGuiKey)i;
			if (key != ImGuiKey_None) {
				ImGuiIO& io = ImGui::GetIO();
				if (ctrl)
					io.AddKeyEvent(ImGuiMod_Ctrl, true);
				io.AddKeyEvent(key, true);
				io.AddKeyEvent(key, false);
				if (ctrl)
					io.AddKeyEvent(ImGuiMod_Ctrl, false);
				fmt::print("* Director uikey {}{}\n", ctrl ? "Ctrl+" : "", k);
			}
		} else if (cmd == "uitype") { // letters typed into the kits and menus (a search box, say), without Return
			std::string text;
			std::getline(l, text);
			text.erase(0, text.find_first_not_of(" \t"));
			ImGui::GetIO().AddInputCharactersUTF8(text.c_str());
			fmt::print("* Director uitype \"{}\": {}\n", text, ImGui::GetIO().WantTextInput ? "a text box has the keyboard" : "no text box has the keyboard");
		} else if (cmd == "datafolder" || cmd == "backupsfolder") { // datafolder PATH: as if Preferences > Files > Change... chose PATH ("usual": Move back there); backupsfolder PATH: the world backups' Somewhere else... ("usual": the folder above)
			std::string path;
			std::getline(l, path);
			path.erase(0, path.find_first_not_of(" \t"));
			Openc2eImgui::FilesTestChoose(cmd == "backupsfolder", path);
		} else if (cmd == "datamove") { // datamove move|asis|cancel|ok: a press of the move dialog's button
			std::string b;
			l >> b;
			Openc2eImgui::FilesTestAnswer(b);
		} else if (cmd == "dumprooms") { // dumprooms X0,Y0,X1,Y1: as OPENC2E_DUMP_ROOMS, now
			std::string area;
			int x0, y0, x1, y1;
			if (l >> area && sscanf(area.c_str(), "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4) {
				fmt::print("* Director dumprooms {}\n", area);
				dumpRooms(x0, y0, x1, y1);
				fmt::print("* Director dumprooms end\n");
			}
		} else if (cmd == "leafy") { // prints the objects whose leaves turn in autumn
			PictureEffects::listLeafy();
		} else if (cmd == "quit") {
			engine.done = true;
		} else if (cmd == "saveworld") { // as Save the world
			Openc2eImgui::SaveWorldNow();
		} else if (cmd == "camera") { // prints where the view is (and the creature followed)
			fmt::print("* Director camera at {},{}; selected {}\n", engine.camera->getX(), engine.camera->getY(), world.selectedcreature ? world.history->findMoniker(dynamic_cast<CreatureAgent*>(world.selectedcreature.get())->getCreature()->getGenome()) : std::string("none"));
			if (AgentRef t = engine.camera->trackedAgent())
				fmt::print("* Director following an agent at {:.0f},{:.0f}{}\n", t->x, t->y, t->carriedby ? " (carried)" : "");
		} else if (cmd == "followstyle") { // Preferences > Display: edge or center (saved)
			std::string w;
			l >> w;
			Camera::setFollowStyle(w == "center" ? followcenter : followedge);
		} else if (cmd == "smooth") { // smooth movement on or off (not saved)
			std::string w;
			l >> w;
			SkeletalCreature::setSmoothMovement(w != "off");
		} else if (cmd == "rate") { // View > Creature Frame Rate, as the player chooses it (saved)
			int r;
			if (l >> r)
				SkeletalCreature::setCreatureFrameRate(r);
		} else if (cmd == "steps") { // creatures drawn in steps (0: every frame)
			float k;
			if (l >> k)
				SkeletalCreature::setGlideSteps(k);
		} else if (cmd == "die") { // ("die oldage": as at the end of its life)
			std::string how;
			l >> how;
			auto* ca = dynamic_cast<CreatureAgent*>(world.selectedcreature.get());
			if (ca && ca->getCreature() && ca->getCreature()->isAlive()) {
				if (how == "oldage")
					ca->getCreature()->dieOfOldAge();
				else
					ca->getCreature()->die();
			}
		} else if (cmd == "shot") { // a picture of the window (BMP)
			std::string file;
			l >> file;
			get_backend()->requestScreenshot(file);
		} else if (cmd == "font") { // the world's letters: original, 12, 10 or 8 (saved)
			std::string f;
			l >> f;
			PixelText::setFace(f == "original" ? PixelText::ORIGINAL : f == "12" ? PixelText::PX12 : f == "8" ? PixelText::PX8 : PixelText::PX10);
		} else if (cmd == "savewords") { // the words in use saved as a custom list (Preferences > Words > Save as...)
			std::string name;
			std::getline(l, name);
			name.erase(0, name.find_first_not_of(" \t"));
			bool ok = WordLists::saveCustom(name);
			std::string all;
			for (auto& p : WordLists::customPresets())
				all += " [" + p.name + "]";
			fmt::print("* Director: saved words as \"{}\": {}; custom lists:{}\n", name, ok ? "yes" : "no", all);
		} else if (cmd == "letters") { // letters typed on the keyboard (UTF-8), without Return
			std::string text;
			std::getline(l, text);
			text.erase(0, text.find_first_not_of(" \t"));
			for (char32_t u : PixelText::decode(text))
				engine.handleTypedLetter(u);
		} else if (cmd == "type") { // letters typed on the keyboard (UTF-8), then Return
			std::string text;
			std::getline(l, text);
			text.erase(0, text.find_first_not_of(" \t"));
			for (char32_t u : PixelText::decode(text))
				engine.handleTypedLetter(u);
			BackendEvent e;
			e.type = eventrawkeydown;
			e.key = OPENC2E_KEY_RETURN;
			engine.handleRawKeyDown(e);
		}
		next++;
	}
}

// developer aid: the rooms overlapping an area with their floors, C2 values
// and doors (with permeability), printed (OPENC2E_DUMP_ROOMS at the first
// tick; the director's dumprooms cue at any time)
static void dumpRooms(int x0, int y0, int x1, int y1) {
	for (unsigned int i = 0; i < world.map->getMetaRoomCount(); i++) {
		MetaRoom* mr = world.map->getMetaRoom(i);
		if (mr)
			fmt::print("* MetaRoom {}: x {} y {} size {}x{} (background {}x{}) wraps {}\n", i, mr->x(), mr->y(), mr->width(), mr->height(), mr->fullwidth(), mr->fullheight(), mr->wraparound());
	}
	for (unsigned int id = 0, found = 0; found < world.map->getRoomCount() && id < 100000; id++) {
		{
			auto r = world.map->getRoom(id);
			if (!r)
				continue;
			found++;
			if ((int)r->x_right < x0 || (int)r->x_left > x1 || (int)std::max(r->y_left_floor, r->y_right_floor) < y0 || (int)std::min(r->y_left_ceiling, r->y_right_ceiling) > y1)
				continue;
			fmt::print("* Room {} type {}: x {}-{}, ceiling {}/{}, floor {}/{}, floorvalue {}, dropstatus {}, floorpoints {}, temp {} lite {} radn {} pres {} ontr {} intr {} sources heat {} light {} radiation {} pressure {} wind {},{}\n",
				r->id, r->type, r->x_left, r->x_right, r->y_left_ceiling, r->y_right_ceiling,
				r->y_left_floor, r->y_right_floor, r->floorvalue, r->dropstatus, r->floorpoints.size(),
				r->temp, r->lite, r->radn, r->pres, r->ontr, r->intr, r->hsrc, r->lsrc, r->rsrc, r->psrc, r->windx, r->windy);
			if (r->floorpoints.size()) {
				std::string fp;
				for (auto& pt : r->floorpoints)
					fp += fmt::format(" ({}, {})", pt.first, pt.second);
				fmt::print("    floorpoints (x from left wall, height above room bottom):{}\n", fp);
			}
			for (auto& d : r->getDoors())
				fmt::print("    door to room {} (x {}-{}, floor {}/{}): perm {}\n", d.first->id,
					d.first->x_left, d.first->x_right, d.first->y_left_floor, d.first->y_right_floor, d.second.perm);
		}
	}
}

bool Engine::tick() {
	runDirector();
	// developer aid: OPENC2E_QUIT_AT=N quits (saving, as quitting does) once
	// the world has run N ticks, so that worlds run for a comparison all stop
	// at the same age
	if (static const char* n = devenv("OPENC2E_QUIT_AT"); n && worldready && world.tickcount >= (unsigned int)atol(n))
		done = true;
	// developer aid: OPENC2E_SNAPSHOTS="x,y,file;x,y,file" moves the camera to
	// each (x, y) in turn and saves a screenshot there (BMP), one every 40 ticks
	// (-1,-1: where the view already is)
	static std::vector<std::tuple<int, int, std::string>> snapshots = [] {
		std::vector<std::tuple<int, int, std::string>> v;
		if (const char* s = devenv("OPENC2E_SNAPSHOTS")) {
			std::stringstream ss(s);
			std::string item;
			while (std::getline(ss, item, ';')) {
				int x, y;
				char file[512];
				if (sscanf(item.c_str(), "%d,%d,%511s", &x, &y, file) == 3)
					v.emplace_back(x, y, file);
			}
		}
		return v;
	}();
	// developer aid: OPENC2E_DUMP_ROOMS="x0,y0,x1,y1" prints the rooms overlapping
	// that area with their floors, C2 floor values and doors (with permeability);
	// OPENC2E_SHOW_ROOMS draws room outlines (as Preferences > Display does)
	static bool rooms_dumped = false;
	if (!rooms_dumped && world.map) {
		rooms_dumped = true;
		if (devenv("OPENC2E_SHOW_ROOMS"))
			world.showrooms = true;
		// OPENC2E_SHOW_SCENT=name starts with View > Scents on that scent
		if (const char* sc = devenv("OPENC2E_SHOW_SCENT"))
			for (int ch = 0; ch < Pheromones::channelCount(); ch++)
				if (Pheromones::channelName(ch) == sc)
					world.showScent = ch;
		if (devenv("OPENC2E_FAST"))
			fastticks = true; // run the world as fast as possible (headless tests)
		// developer aid: OPENC2E_SPEED=n starts at that game speed
		if (const char* sp = devenv("OPENC2E_SPEED"))
			speed = std::clamp((float)atof(sp), 0.5f, 10.0f);
		if (const char* c = devenv("OPENC2E_DUMP_CHEMICALS"))
			DumpChemicalUses(c);
		int x0, y0, x1, y1;
		if (const char* s = devenv("OPENC2E_DUMP_ROOMS"); s && sscanf(s, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4)
			dumpRooms(x0, y0, x1, y1);
	}

	static size_t snapshot_index = 0;
	static unsigned int snapshot_wait = 0;
	// OPENC2E_SNAPSHOT_EVERY=n takes the steps n frames apart (default 40),
	// for sequences of a creature moving; OPENC2E_SNAPSHOT_START=n waits n
	// frames before the first
	static const unsigned int snap_every = devenv("OPENC2E_SNAPSHOT_EVERY") ? std::max(1, atoi(devenv("OPENC2E_SNAPSHOT_EVERY"))) : 40;
	static unsigned int snap_start = devenv("OPENC2E_SNAPSHOT_START") ? atoi(devenv("OPENC2E_SNAPSHOT_START")) : 0;
	if (snap_start > 0 && snapshot_index < snapshots.size()) {
		snap_start--;
	} else if (snapshot_index < snapshots.size() && ++snapshot_wait % snap_every == 0) {
		if (devenv("OPENC2E_SNAPSHOTS_PAUSED"))
			world.paused = true; // freeze the world so captures differ only by camera
		auto& [sx, sy, sfile] = snapshots[snapshot_index];
		// OPENC2E_SNAPSHOT_ZOOM=z draws the snapshots at that zoom
		if (const char* z = devenv("OPENC2E_SNAPSHOT_ZOOM"))
			engine.zoom = (float)atof(z);
		// move the camera first whenever this snapshot is somewhere new
		static int camx = INT_MIN, camy = INT_MIN;
		// -2,-2: at a sleeping creature (found once, then stayed at)
		if (sx == -2 && sy == -2)
			for (auto& a : world.agents)
				if (auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr; ca && ca->getCreature() && ca->getCreature()->isAlive() && ca->getCreature()->isAsleep()) {
					for (auto& snap : snapshots)
						if (std::get<0>(snap) == -2)
							std::get<0>(snap) = std::max(0, (int)a->x - 375), std::get<1>(snap) = (int)a->y - 300;
					break;
				}
		if (sx == -2 && sy == -2)
			return false;
		// -3,-3: following a walking creature (OPENC2E_SNAPSHOT_GENUS=n:
		// of that genus; OPENC2E_SNAPSHOT_CARRYING=1: carrying something)
		if (sx == -3 && sy == -3) {
			const char* g = devenv("OPENC2E_SNAPSHOT_GENUS");
			for (auto& a : world.agents)
				if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get()); sc && (sc->isWalking() || sc->isApproaching()) && sc->facing() >= 2 && !sc->invehicle && (!g || a->genus == atoi(g)) && (!devenv("OPENC2E_SNAPSHOT_CARRYING") || a->carrying)) {
					world.selectCreature(AgentRef(a).lock());
					camera->trackAgent(a, 0, 0, flexible, none);
					for (auto& snap : snapshots)
						if (std::get<0>(snap) == -3)
							std::get<0>(snap) = std::get<1>(snap) = -1;
					break;
				}
			if (sx == -3)
				return false;
		}
		if (sx == -1 && sy == -1) // -1,-1: wherever the view is
			camx = sx, camy = sy;
		if (sx != camx || sy != camy) {
			camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			camera->moveToGlobal(sx, sy, jump);
			camx = sx;
			camy = sy;
		} else {
			get_backend()->requestScreenshot(sfile);
			dumpAgents();
			dumpRenders();
			snapshot_index++;
		}
	}

	// developer aid: OPENC2E_TEST_SAVE_AFTER_TICKS=N saves the world after N
	// ticks and quits (for testing world saving without the UI)
	static long test_save_after = devenv("OPENC2E_TEST_SAVE_AFTER_TICKS") ? atol(devenv("OPENC2E_TEST_SAVE_AFTER_TICKS")) : -1;
	if (test_save_after >= 0 && (long)world.tickcount >= test_save_after) {
		std::string err;
		if (!WorldSave::SaveWorldState(currentworlddir, err))
			fmt::print("* Test save failed: {}\n", err);
		test_save_after = -1;
		done = true;
	}
	// developer aid: OPENC2E_TEST_SAVE_WHEN_FILE=PATH saves the world and
	// quits as soon as PATH exists (a test picks the moment: a vehicle
	// mid-ride, say), then removes PATH
	static const char* test_save_when = devenv("OPENC2E_TEST_SAVE_WHEN_FILE");
	if (test_save_when && world.tickcount % 2 == 0 && fs::exists(test_save_when)) {
		std::string err;
		if (!WorldSave::SaveWorldState(currentworlddir, err))
			fmt::print("* Test save failed: {}\n", err);
		else
			fmt::print("* Test save at tick {}\n", world.tickcount);
		std::error_code ec;
		fs::remove(test_save_when, ec);
		test_save_when = nullptr;
		done = true;
	}
	// developer aid: OPENC2E_TEST_QUIT_AFTER_TICKS=N quits as CAOS's QUIT
	// does, saving the world (scripts/check_saves.py: the world must be
	// whole when it is saved)
	static long test_quit_after = devenv("OPENC2E_TEST_QUIT_AFTER_TICKS") ? atol(devenv("OPENC2E_TEST_QUIT_AFTER_TICKS")) : -1;
	if (test_quit_after >= 0 && (long)world.tickcount >= test_quit_after)
		world.quitting = true;
	// developer aid: OPENC2E_TEST_SWITCH_WORLD="N,NAME" switches to world
	// NAME after N ticks, as File > Switch World does (with
	// OPENC2E_TEST_SPAWN_RELAUNCH, by the Windows and macOS way)
	if (const char* sw = devenv("OPENC2E_TEST_SWITCH_WORLD")) {
		const char* comma = strchr(sw, ',');
		if (comma && currentworld != comma + 1 && world.tickcount >= (unsigned int)atoi(sw))
			Openc2eImgui::RelaunchIntoWorld(comma + 1);
	}

	assert(get_backend());

	// tick if necessary
	const unsigned int interval = tickInterval();
	bool needupdate = fastticks || !get_ticks_msec() || (get_ticks_msec() - tickdata >= (speed != 1.0f ? interval : world.ticktime - 5));
	if (needupdate && !world.paused) {
		if (!fastticks && speed > 1.0f) {
			// fast forward: ticks fall due faster than frames are drawn, so
			// run every tick that is due, keeping to the schedule, but no
			// more than about 40 ms of them before the next frame (a machine
			// that cannot keep up runs as fast as it can, and the view and
			// the hand stay responsive)
			unsigned int t0 = get_ticks_msec();
			unsigned int sched = tickdata + interval;
			for (int n = 0; n < 50; n++) {
				update(); // (sets tickdata to now)
				unsigned int now = get_ticks_msec();
				tickdata = sched; // this tick's due time: the next is due one interval on
				sched += interval;
				if (now < sched)
					break; // caught up
				if (now - sched > 4 * interval) {
					// far behind: let the schedule go rather than spiral
					tickdata = now;
					break;
				}
				if (now - t0 > 40 || world.paused || done)
					break;
			}
		} else if (fastticks) {
			using clock = std::chrono::steady_clock;
			using std::chrono::duration_cast;
			using std::chrono::milliseconds;
			auto start = clock::now();
			while (duration_cast<milliseconds>(clock::now() - start).count() < 1000 / world.ticktime) {
				update();
			}
		} else {
			update();
		}
	}

	// the frames between ticks: creatures that think on the next one look
	// about now, a few at a time, so the tick is short (creatures/LookAhead.h)
	if (world.paused)
		LookAhead::forget();
	else if (!needupdate)
		LookAhead::some(4.0f);

	processEvents();
	if (needupdate)
		handleKeyboardScrolling();

	return needupdate;
}

// W, A, S and D move the view, as the arrow keys do, unless the hand is
// typing: then they are letters like any other
bool Engine::lettersMoveView() {
	return version == 2 && !world.focusagent && Openc2eImgui::WasdMovesView();
}

void Engine::handleKeyboardScrolling() {
	// keyboard-based scrolling (not while a box in a window is typed in: its
	// arrow keys are its own)
	if (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput)
		return;
	static float accelspeed = 8, decelspeed = .5, maxspeed = 64;
	static float velx = 0;
	static float vely = 0;

	bool wasdMode = false;
	caosValue v = world.variables["engine_wasd"];
	if (v.hasInt()) {
		switch (v.getInt()) {
			case 1: // enable if CTRL is held
				wasdMode = get_backend()->keyDown(OPENC2E_KEY_CTRL);
				break;
			case 2: // enable unconditionally
				// (this needs agent support to suppress chat bubbles etc)
				wasdMode = true;
				break;
			case 0: // disable
				wasdMode = false;
				break;
			default: // disable
				fmt::print("Warning: engine_wasd_scrolling is set to unknown value {}\n", v.getInt());
				world.variables["engine_wasd_scrolling"] = caosValue(0);
				wasdMode = false;
				break;
		}
	}

	// C2: W, A, S and D too, when the player chose them (Preferences > Keys;
	// late, 2026-12-29), not with Ctrl (Ctrl+S saves). Asked of the keyboard,
	// as the arrow keys are: a key let go while a window has the keyboard
	// never reaches handleRawKeyUp.
	if (lettersMoveView() && !Openc2eImgui::CapturingShortcut() && !get_backend()->keyDown(OPENC2E_KEY_CTRL)) {
		wasdMode = true;
		w_down = keyHeld(OPENC2E_KEY_W);
		a_down = keyHeld(OPENC2E_KEY_A);
		s_down = keyHeld(OPENC2E_KEY_S);
		d_down = keyHeld(OPENC2E_KEY_D);
	}

	// check keys
	bool leftdown = get_backend()->keyDown(OPENC2E_KEY_LEFT) || (wasdMode && a_down);
	bool rightdown = get_backend()->keyDown(OPENC2E_KEY_RIGHT) || (wasdMode && d_down);
	bool updown = get_backend()->keyDown(OPENC2E_KEY_UP) || (wasdMode && w_down);
	bool downdown = get_backend()->keyDown(OPENC2E_KEY_DOWN) || (wasdMode && s_down);

	if (leftdown)
		velx -= accelspeed;
	if (rightdown)
		velx += accelspeed;
	if (!leftdown && !rightdown) {
		velx *= decelspeed;
		if (fabs(velx) < 0.1)
			velx = 0;
	}
	if (updown)
		vely -= accelspeed;
	if (downdown)
		vely += accelspeed;
	if (!updown && !downdown) {
		vely *= decelspeed;
		if (fabs(vely) < 0.1)
			vely = 0;
	}

	// enforced maximum speed
	if (velx >= maxspeed)
		velx = maxspeed;
	else if (velx <= -maxspeed)
		velx = -maxspeed;
	if (vely >= maxspeed)
		vely = maxspeed;
	else if (vely <= -maxspeed)
		vely = -maxspeed;

	// do the actual movement
	if (velx || vely) {
		// C1/C2: moving the view stops following, as the wheel does (owner,
		// 2026-11-22); not while the view only glides on after the key
		if (version <= 2 && (leftdown || rightdown || updown || downdown))
			camera->trackAgent(AgentRef(), 0, 0, brittle, none);
		int adjustx = engine.camera->getX(), adjusty = engine.camera->getY();
		int adjustbyx = (int)velx, adjustbyy = (int)vely;

		engine.camera->moveTo(adjustx + adjustbyx, adjusty + adjustbyy, jump);
	}
}

void Engine::processEvents() {
	net->handleEvents();

	BackendEvent event;
	while (get_backend()->pollEvent(event)) {
		switch (event.type) {
			case eventresizewindow:
				handleResizedWindow();
				break;

			case eventmousemove:
				handleMouseMove(event);
				break;

			case eventpinch: {
				// a two-finger pinch zooms about the hand, as Ctrl+wheel does
				// (owner, 2026-11-15): a zoom step for each half again of
				// spread (or a third of squeeze), at most one step each quarter
				// second (owner: a step per fifth "moves way too fast");
				// OPENC2E_PINCH_STEP=s sets the spread for a step (1.5)
				static float acc = 0;
				static uint32_t lastStep = 0;
				static const float step = std::log(std::max(1.05f, devenv("OPENC2E_PINCH_STEP") ? (float)atof(devenv("OPENC2E_PINCH_STEP")) : 1.5f));
				if (version <= 2 && event.pinch > 0) {
					acc += std::log(event.pinch);
					if (std::fabs(acc) >= step && get_ticks_msec() - lastStep >= 250) {
						int dir = acc > 0 ? 1 : -1;
						acc = 0; // (what was pinched beyond the step is let go)
						lastStep = get_ticks_msec();
						zoomStep(dir, (int)std::lround(handViewX(camera.get(), world.hand()) * zoom),
							(int)std::lround((world.hand()->pointerY() - (int)camera->getY()) * zoom));
					}
					acc = std::clamp(acc, -step, step);
				}
				static const bool watchPinch = devenv("OPENC2E_WATCH_PINCH") != nullptr;
				if (watchPinch)
					fmt::print("* WATCH PINCH world: scale {:.4f}, spread so far {:.3f} of {:.3f} for a step, zoom {:.2f}\n", event.pinch, acc, step, zoom);
				break;
			}
			case eventmousebuttonup:
			case eventmousebuttondown:
				handleMouseButton(event);
				break;

			case eventtextinput:
				handleTextInput(event);
				break;

			case eventrawkeydown:
				handleRawKeyDown(event);
				break;

			case eventrawkeyup:
				handleRawKeyUp(event);
				break;

			case eventquit:
				done = true;
				break;

			default:
				break;
		}
	}
}

void Engine::handleResizedWindow() {
	// notify agents
	for (auto& a : world.agents) {
		if (!a)
			continue;
		a->queueScript(123, 0); // window resized script
	}
}

void Engine::handleMouseMove(BackendEvent& event) {
	// move the cursor
	world.hand()->handleEvent(event);

	// notify agents
	for (std::list<std::shared_ptr<Agent>>::iterator i = world.agents.begin(); i != world.agents.end(); i++) {
		if (!*i)
			continue;
		if ((*i)->imsk_mouse_move) {
			caosValue x;
			x.setFloat(world.hand()->pointerX());
			caosValue y;
			y.setFloat(world.hand()->pointerY());
			(*i)->queueScript(75, 0, x, y); // Raw Mouse Move
		}
	}
}

void Engine::handleMouseButton(BackendEvent& event) {
	// C1/C2: wheel and two-finger touchpad scrolling pan the world view in any
	// direction (their scripts have no use for the wheel). Directions follow
	// the system's natural-scrolling setting, as SDL reports them.
	if (version <= 2 && event.type == eventmousebuttondown && (event.wheel_x != 0 || event.wheel_y != 0)) {
		// what the wheel does, with Shift, Ctrl or Alt held, is the player's
		// choice (Preferences > Keys; Caitlin, 2026-12-11, asked for sideways
		// scrolling): usually Shift or Alt scrolls sideways and Ctrl zooms
		// about the pointer. A touchpad's swipe or a tilting wheel (wheel_x)
		// moves the view as it moves, unless the choice is to do nothing.
		SDL_Keymod km = SDL_GetModState();
		int mod = (km & SDL_KMOD_CTRL) ? 2 : (km & SDL_KMOD_ALT) ? 3 : (km & SDL_KMOD_SHIFT) ? 1 : 0;
		Openc2eImgui::WheelAction act = Openc2eImgui::WheelActionFor(mod);
		if (act == Openc2eImgui::WHEEL_NOTHING)
			return;
		if (act == Openc2eImgui::WHEEL_ZOOM) {
			static float acc = 0;
			acc += event.wheel_y != 0 ? event.wheel_y : event.wheel_x;
			if (std::fabs(acc) >= 1.0f) {
				zoomStep(acc > 0 ? 1 : -1, (int)std::lround(handViewX(camera.get(), world.hand()) * zoom),
					(int)std::lround((world.hand()->pointerY() - (int)camera->getY()) * zoom));
				acc = 0;
			}
			return;
		}
		const float speed = 51.0f; // pixels per wheel unit (owner-tuned)
		int dx = (int)std::lround(event.wheel_x * speed);
		int dy = (int)std::lround(-event.wheel_y * speed);
		// sideways: the wheel's turn moves the view left and right (down or
		// towards the player: right). Some systems already turn a
		// Shift+wheel into sideways movement; that is kept.
		if (act == Openc2eImgui::WHEEL_SIDEWAYS && dy != 0)
			dx += dy, dy = 0;
		if (dx != 0 || dy != 0) {
			camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			camera->moveTo((int)camera->getX() + dx, (int)camera->getY() + dy);
		}
		return;
	}

	// notify agents
	for (auto& agent : world.agents) {
		if (!agent)
			continue;
		if ((event.type == eventmousebuttonup && agent->imsk_mouse_up) ||
			(event.type == eventmousebuttondown && agent->imsk_mouse_down)) {
			// set the button value as necessary
			caosValue button;
			switch (event.button) { // Backend guarantees that only one button will be set on a mousebuttondown event.
				// the values here make fuzzie suspicious that c2e combines these events
				// nornagon seems to think c2e doesn't
				case buttonleft: button.setInt(1); break;
				case buttonright: button.setInt(2); break;
				case buttonmiddle: button.setInt(4); break;
				default: break;
			}

			// if it was a mouse button we're interested in, then fire the relevant raw event
			if (button.getInt() != 0) {
				if (event.type == eventmousebuttonup)
					agent->queueScript(77, 0, button); // Raw Mouse Up
				else
					agent->queueScript(76, 0, button); // Raw Mouse Down
			}
		}
		if ((event.type == eventmousebuttondown &&
				(event.button == buttonwheelup || event.button == buttonwheeldown) &&
				agent->imsk_mouse_wheel)) {
			// fire the mouse wheel event with the relevant delta value
			caosValue delta;
			if (event.button == buttonwheeldown)
				delta.setInt(-120);
			else
				delta.setInt(120);
			agent->queueScript(78, 0, delta); // Raw Mouse Wheel
		}
	}

	world.hand()->handleEvent(event);
}

void Engine::handleTextInput(BackendEvent& event) {
	// any language's letters (owner, 2026-11-23): one event can hold several,
	// as an input method (Japanese, Chinese, Korean) sends a word at once
	for (char32_t u : PixelText::decode(event.text))
		handleTypedLetter(u);
}

void Engine::handleTypedLetter(char32_t u) {
	// only letters that print: some systems send Backspace as a character
	// too, "\b", after its key, and the hand's typing showed it as a block
	// where the letter had been (a player, 2026-11-22)
	bool prints = u >= 0x20 && u != 0x7F && !(u >= 0x80 && u < 0xA0);
	if (!prints)
		return;
	// Space that was a shortcut (pause and play), and letters while a key is
	// being chosen in Preferences, are not speech
	if (u == ' ' && swallowSpace) {
		swallowSpace = false;
		return;
	}
	if (swallowLetter) {
		swallowLetter = false;
		return;
	}
	if (Openc2eImgui::CapturingShortcut())
		return;
	// the game's scripts get the letter in Windows-1252, when it has one
	int translated_char = (int)u;
	try {
		std::string b = utf8_to_cp1252(PixelText::encode(u));
		if (b.size() == 1)
			translated_char = (unsigned char)b[0];
	} catch (std::domain_error&) {
	}

	if (version < 3 && !world.focusagent) {
		Bubble::newBubble(world.hand(), false, std::string());
	}

	// tell the agent with keyboard focus
	if (world.focusagent) {
		CompoundPart* t = world.focusagent.get()->part(world.focuspart);
		if (t && t->canGainFocus())
			t->handleTranslatedChar(u);
	}

	// notify agents
	caosValue k;
	k.setInt(translated_char);
	for (auto& agent : world.agents) {
		if (!agent)
			continue;
		if (agent->imsk_translated_char)
			agent->queueScript(79, 0, k); // translated char script
	}
}

void Engine::handleRawKeyUp(BackendEvent& event) {
	switch (event.key) {
		case OPENC2E_KEY_W:
			w_down = false;
			break;
		case OPENC2E_KEY_A:
			a_down = false;
			break;
		case OPENC2E_KEY_S:
			s_down = false;
			break;
		case OPENC2E_KEY_D:
			d_down = false;
			break;
		default:
			break;
	}
}

// a Ctrl shortcut (File > Preferences > Keys: Ctrl+S saves, Ctrl+R says
// again, unless the player chose others); true if the key was one
bool Engine::ctrlShortcut(int key) {
	if (version != 2)
		return false;
	return Openc2eImgui::RunShortcut(key, true, false);
}

void Engine::handleRawKeyDown(BackendEvent& event) {
	swallowSpace = false;
	swallowLetter = false;
	if (version == 2) {
		// the player's shortcuts (File > Preferences > Keys: Ctrl+S, Ctrl+R,
		// Ctrl+0, F1, F12 and Space to pause, unless changed); a letter or
		// number alone is never one, it is the hand's speech, nor Space while
		// the hand types a speech bubble
		bool ctrl = get_backend()->keyDown(OPENC2E_KEY_CTRL), shift = get_backend()->keyDown(OPENC2E_KEY_SHIFT);
		if (Openc2eImgui::RunShortcut(event.key, ctrl, shift)) {
			// (Space's own letter, which follows, would start a speech bubble)
			swallowSpace = event.key == OPENC2E_KEY_SPACE;
			return;
		}
		// (W, A, S and D moving the view say nothing; Return then opens an
		// empty speech bubble, for words that begin with one of them)
		if (lettersMoveView() && !ctrl) {
			if (event.key == OPENC2E_KEY_W || event.key == OPENC2E_KEY_A || event.key == OPENC2E_KEY_S || event.key == OPENC2E_KEY_D) {
				swallowLetter = true;
				return;
			}
			if (event.key == OPENC2E_KEY_RETURN) {
				Bubble::newBubble(world.hand(), false, std::string());
				return;
			}
		}
	} else {
		// C1: Ctrl+0 shows the world at its actual size; F12 switches full
		// screen on and off
		if (version <= 2 && event.key == OPENC2E_KEY_0 && get_backend()->keyDown(OPENC2E_KEY_CTRL))
			setZoom(1.0f);
		if (version <= 2 && event.key == OPENC2E_KEY_F12)
			get_backend()->setFullscreen(!get_backend()->isFullscreen());
	}
	switch (event.key) {
		case OPENC2E_KEY_W:
			w_down = true;
			break;
		case OPENC2E_KEY_A:
			a_down = true;
			break;
		case OPENC2E_KEY_S:
			s_down = true;
			break;
		case OPENC2E_KEY_D:
			d_down = true;
			break;
		default:
			break;
	}

	// handle debug keys, if they're enabled
	caosValue v = world.variables["engine_debug_keys"];
	if (v.hasInt() && v.getInt() == 1) {
		if (get_backend()->keyDown(OPENC2E_KEY_SHIFT)) {
			MetaRoom* n; // for pageup/pagedown

			switch (event.key) {
				case OPENC2E_KEY_INSERT:
					world.showrooms = !world.showrooms;
					break;

				case OPENC2E_KEY_PAUSE:
					// TODO: debug pause game
					break;

				case OPENC2E_KEY_SPACE:
					// TODO: force tick
					break;

				case OPENC2E_KEY_PAGEUP:
					// TODO: previous metaroom
					if ((world.map->getMetaRoomCount() - 1) == engine.camera->getMetaRoom()->id)
						break;
					n = world.map->getMetaRoom(engine.camera->getMetaRoom()->id + 1);
					if (n)
						engine.camera->goToMetaRoom(n->id);
					break;

				case OPENC2E_KEY_PAGEDOWN:
					// TODO: next metaroom
					if (engine.camera->getMetaRoom()->id == 0)
						break;
					n = world.map->getMetaRoom(engine.camera->getMetaRoom()->id - 1);
					if (n)
						engine.camera->goToMetaRoom(n->id);
					break;

				default: break; // to shut up warnings
			}
		}
	}

	// tell the agent with keyboard focus
	if (world.focusagent) {
		CompoundPart* t = world.focusagent.get()->part(world.focuspart);
		if (t && t->canGainFocus())
			t->handleRawKey(event.key);
	}

	// notify agents
	caosValue k;
	k.setInt(event.key);
	for (auto& agent : world.agents) {
		if (!agent)
			continue;
		if (agent->imsk_key_down)
			agent->queueScript(73, 0, k); // key down script
	}

	// certain raw keys get passed as translated chars, too, after the raw key event
	// these correspond to the CP1252/ASCII control codes
	// TODO: should this be handled in Backend instead?
	BackendEvent translatedevent;
	translatedevent.type = eventtextinput;
	switch (event.key) {
		case OPENC2E_KEY_BACKSPACE:
			translatedevent.text = "\x08";
			break;
		case OPENC2E_KEY_TAB:
			translatedevent.text = "\t";
			break;
		case OPENC2E_KEY_RETURN:
			translatedevent.text = "\n";
			break;
		case OPENC2E_KEY_ESCAPE:
			translatedevent.text = "\x1b";
			break;
		case OPENC2E_KEY_DELETE:
			translatedevent.text = "\x7f";
			break;
		default:
			break;
	}
	if (translatedevent.text.size()) {
		handleTextInput(translatedevent);
	}
}

static const char data_default[] = "./data";

static void opt_version() {
	// We already showed the primary version bit, just throw in some random legalese
	fmt::print("This is free software; see the source for copying conditions.  There is NO\n"
			   "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n"
			   "\n"
			   "...please don't sue us.\n");
}

static std::string detectGameType(fs::path directory) {
	if (case_insensitive_filesystem::exists(directory / "creatures.exe")) {
		return "c1";
	}
	if (case_insensitive_filesystem::exists(directory / "creatures2.exe")) {
		return "c2";
	}

	auto catalogue_directory = directory / "Catalogue";
	std::error_code err;
	auto machine_cfg_filename = case_insensitive_filesystem::canonical(directory / "machine.cfg", err);
	if (!err) {
		auto machine_cfg = readcfgfile(machine_cfg_filename);
		if (machine_cfg.count("Catalogue Directory")) {
			catalogue_directory = machine_cfg["Catalogue Directory"];
			if (!catalogue_directory.is_absolute()) {
				catalogue_directory = directory / catalogue_directory;
			}
		}
	}

	if (case_insensitive_filesystem::exists(catalogue_directory / "Docking Station.catalogue")) {
		return "ds";
	}
	if (case_insensitive_filesystem::exists(catalogue_directory / "Creatures 3.catalogue")) {
		return "c3";
	}
	if (case_insensitive_filesystem::exists(catalogue_directory / "Creatures Adventures.catalogue")) {
		return "cv";
	}
	if (case_insensitive_filesystem::exists(catalogue_directory / "Sea Monkeys.catalogue")) {
		return "sm";
	}
	throw_exception("Couldn't auto-detect game type from data path {:?}", directory.string());
}

static std::vector<DataDirectory> data_directories_from_machine_cfg(fs::path machine_cfg_filename) {
	auto parent_directory = machine_cfg_filename.parent_path();
	std::error_code err;
	machine_cfg_filename = case_insensitive_filesystem::canonical(machine_cfg_filename, err);
	if (err) {
		return {parent_directory};
	}

	std::vector<DataDirectory> result;
	auto normalize = [&](fs::path s) {
		if (s.empty()) {
			return s;
		}
		if (s.is_absolute()) {
			return s.lexically_normal();
		}
		return fs::absolute((parent_directory / s).lexically_normal());
	};
	auto machine_cfg = readcfgfile(machine_cfg_filename);
	if (!machine_cfg.count("Main Directory")) {
		throw Exception("machine.cfg missing \"Main Directory\"");
	}
	DataDirectory dir(normalize(machine_cfg["Main Directory"]));
	dir.backgrounds = normalize(machine_cfg["Backgrounds Directory"]);
	dir.body_data = normalize(machine_cfg["Body Data Directory"]);
	dir.bootstrap = normalize(machine_cfg["Bootstrap Directory"]);
	dir.catalogue = normalize(machine_cfg["Catalogue Directory"]);
	dir.creature_galleries = normalize(machine_cfg["Creature Galleries Directory"]);
	dir.exported_creatures = normalize(machine_cfg["Exported Creatures Directory"]);
	dir.genetics = normalize(machine_cfg["Genetics Directory"]);
	dir.images = normalize(machine_cfg["Images Directory"]);
	dir.journal = normalize(machine_cfg["Journal Directory"]);
	dir.overlay_data = normalize(machine_cfg["Overlay Data Directory"]);
	dir.agents = normalize(machine_cfg["Resource Files Directory"]);
	dir.sounds = normalize(machine_cfg["Sounds Directory"]);
	dir.users = normalize(machine_cfg["Users Directory"]);
	dir.worlds = normalize(machine_cfg["Worlds Directory"]);
	result.push_back(dir);

	for (int i = 1;; ++i) {
		std::string prefix = fmt::format("Auxiliary {} ", i);
		if (!find_if(machine_cfg, [&](auto& kv) { return kv.first.rfind(prefix) == 0; })) {
			break;
		}
		if (!machine_cfg.count(prefix + "Main Directory")) {
			throw Exception(fmt::format("machine.cfg missing \"{}Main Directory\"", prefix));
		}
		DataDirectory dir(normalize(machine_cfg[prefix + "Main Directory"]));
		dir.backgrounds = normalize(machine_cfg[prefix + "Backgrounds Directory"]);
		dir.body_data = normalize(machine_cfg[prefix + "Body Data Directory"]);
		dir.bootstrap = normalize(machine_cfg[prefix + "Bootstrap Directory"]);
		dir.catalogue = normalize(machine_cfg[prefix + "Catalogue Directory"]);
		dir.creature_galleries = normalize(machine_cfg[prefix + "Creature Galleries Directory"]);
		dir.exported_creatures = normalize(machine_cfg[prefix + "Exported Creatures Directory"]);
		dir.genetics = normalize(machine_cfg[prefix + "Genetics Directory"]);
		dir.images = normalize(machine_cfg[prefix + "Images Directory"]);
		dir.journal = normalize(machine_cfg[prefix + "Journal Directory"]);
		dir.overlay_data = normalize(machine_cfg[prefix + "Overlay Data Directory"]);
		dir.agents = normalize(machine_cfg[prefix + "Resource Files Directory"]);
		dir.sounds = normalize(machine_cfg[prefix + "Sounds Directory"]);
		dir.users = normalize(machine_cfg[prefix + "Users Directory"]);
		dir.worlds = normalize(machine_cfg[prefix + "Worlds Directory"]);
		result.push_back(dir);
	}
	return result;
}


bool Engine::parseCommandLine(int argc, char* argv[]) {
	// variables for command-line flags
	std::vector<fs::path> data_vec;

	// generate help for backend options
	std::string available_backends;
	for (auto& possible_backend : possible_backends) {
		if (available_backends.empty())
			available_backends = possible_backend.first;
		else
			available_backends += ", " + possible_backend.first;
	}
	available_backends = "Select the backend (options: " + available_backends + "); default is " + preferred_backend;

	std::string available_audiobackends;
	for (auto& possible_audiobackend : possible_audiobackends) {
		if (available_audiobackends.empty())
			available_audiobackends = possible_audiobackend.first;
		else
			available_audiobackends += ", " + possible_audiobackend.first;
	}
	available_audiobackends = "Select the audio backend (options: " + available_audiobackends + "); default is " + preferred_audiobackend;

	// parse the command-line flags
	cxxopts::Options desc("openc2e", "");
	desc.add_options()("h,help", "Display help on command-line options");
	desc.add_options()("V,version", "Display openc2e version");
	desc.add_options()("s,silent", "Disable all sounds");
	desc.add_options()("l,language", "Select the language; default is '" + language + "'", cxxopts::value<std::string>(language));
	desc.add_options()("k,backend", available_backends, cxxopts::value<std::string>(preferred_backend));
	desc.add_options()("o,audiobackend", available_audiobackends, cxxopts::value<std::string>(preferred_audiobackend));
	desc.add_options()("d,data-path", "Sets or adds a path to a data directory", cxxopts::value<std::vector<fs::path>>(data_vec));
	desc.add_options()("b,bootstrap", "Sets or adds a path or COS file to bootstrap from", cxxopts::value<std::vector<std::string>>(cmdline_bootstrap));
	desc.add_options()("m,gamename", "Set the game name", cxxopts::value<std::string>(gamename));
	desc.add_options()("n,norun", "Don't run the game, just execute scripts");
	desc.add_options()("a,autokill", "Enable autokill");
	desc.add_options()("autostop", "Enable autostop (or disable it, for CV)");
	desc.add_options()("world", "C1/C2: open the named world from the Worlds folder (skips the world chooser)", cxxopts::value<std::string>(cmdline_world));
	desc.add_options()("no-autosave", "C1/C2: don't save the world automatically on quit or when switching worlds");
	desc.add_options()("no-world-chooser", "C1/C2: don't show the world chooser; load the game's Eden.sfc as before");
	desc.add_options()("mind", "The creature mind for C1/C2 creatures (options: " + availableCreatureMinds() + ", original); default homeostat, Zeetures's own; original is openc2e's unfinished copy of the original brain", cxxopts::value<std::string>(mindname));
	for (int i = 0; i < argc; i++)
		cmdline_args.push_back(argv[i]);
	auto vm = desc.parse(argc, argv);
	cmdline_no_world_chooser = vm.count("no-world-chooser");
	autosave = !vm.count("no-autosave");
	cmdline_enable_sound = !vm.count("silent");
	cmdline_norun = vm.count("norun");

	if (vm.count("help")) {
		fmt::print("{}\n", desc.help());
		return false;
	}

	if (vm.count("version")) {
		opt_version();
		return false;
	}

	if (vm.count("autokill")) {
		world.autokill = true;
	}

	if (vm.count("autostop")) {
		world.autostop = true;
	}

	// Zeetures: its own mind unless the player asks otherwise (owner,
	// 2026-11-15: the same world as Home's on any machine)
	if (mindname.empty())
		mindname = "homeostat";
	if (mindname == "original") {
		fmt::print("* Creature mind: original brain code\n");
	} else {
		if (!createCreatureMind(mindname)) {
			fmt::print(stderr, "Unknown creature mind '{}' (options: {})\n", mindname, availableCreatureMinds());
			return false;
		}
		fmt::print("* Creature mind: {}\n", mindname);
	}

	// Zeetures (owner, 2026-11-20): no command line needed. Without -d, the
	// remembered or usual Creatures 2 folder; then ./data, as in openc2e,
	// if it holds a game; then a window asks the player
	bool data_from_cmdline = !data_vec.empty();
	if (data_vec.empty()) {
		// (the very first question, in whose answer the others are asked)
		if (preferred_backend != "null" && !Openc2eImgui::AskLanguage()) {
			fmt::print("* Quit at the first start's question\n");
			return false;
		}
		fs::path found = GameFolder::find();
		if (found.empty()) {
			fs::path d = data_default;
			for (auto* marker : {"creatures2.exe", "creatures.exe", "machine.cfg", "Catalogue"}) {
				if (case_insensitive_filesystem::exists(d / marker)) {
					fmt::print("* Using the data folder {:?}\n", data_default);
					found = d;
					break;
				}
			}
		}
		if (found.empty())
			found = GameFolder::ask();
		if (found.empty()) {
			fmt::print("No Creatures 2 folder chosen; see --help to give one with -d.\n");
			return false;
		}
		data_vec.push_back(found);
	}
	GameFolder::setCurrent(data_vec[0], data_from_cmdline);

	// check first data directory exists
	if (!fs::exists(data_vec[0])) {
		throw_exception("data path {:?} not found", data_vec[0].string());
	}

	// detect game type from first data directory
	gametype = detectGameType(data_vec[0]);
	fmt::print("* Detected game type: {}\n", gametype);

	// set engine version
	// TODO: set gamename
	if (gametype == "c1") {
		if (gamename.empty())
			gamename = "Creatures 1";
		version = 1;
	} else if (gametype == "c2") {
		if (gamename.empty())
			gamename = "Creatures 2";
		version = 2;
	} else if (gametype == "c3") {
		if (gamename.empty()) {
			gamename = "Creatures 3";
		}
		version = 3;
	} else if (gametype == "ds") {
		gametype = "c3";
		if (gamename.empty()) {
			gamename = "Docking Station";
		}
		version = 3;
	} else if (gametype == "cv") {
		if (gamename.empty())
			gamename = "Creatures Village";
		version = 3;
		world.autostop = !world.autostop;
	} else if (gametype == "sm") {
		if (gamename.empty())
			gamename = "Sea-Monkeys";
		version = 3;
		bmprenderer = true;
	} else
		throw Exception(fmt::format("unknown gametype '{}'!", gametype));

	// try to read machine.cfg
	if (!fs::exists(data_vec[0])) {
		throw_exception("data path {:?} doesn't exist", data_vec[0].string());
	}
	if (engine.version == 3) {
		data_directories = data_directories_from_machine_cfg(fs::path(data_vec[0]) / "machine.cfg");
	} else {
		data_directories.push_back(fs::path(data_vec[0]));
	}

	// add remaining data directories
	for (auto it = data_vec.begin() + 1; it != data_vec.end(); ++it) {
		if (!fs::exists(*it)) {
			throw_exception("data path {:?} doesn't exist", it->string());
		}
		if (find_if(data_directories, [&](auto d) { return fs::absolute(d.main) == fs::absolute(*it); })) {
			fmt::print("* Warning: ignoring duplicate data directory {}", it->string());
			continue;
		}
		data_directories.push_back(fs::path(*it));
	}

	// make a vague attempt at blacklisting some characters inside the gamename
	// (it's used in directory names, registry keys, etc)
	std::string invalidchars = "\\/:*?\"<>|";
	for (char invalidchar : invalidchars) {
		if (gamename.find(invalidchar) != gamename.npos)
			throw Exception(std::string("The character ") + invalidchar + " is not valid in a gamename.");
	}

	return true;
}

void Engine::injectMissingBuiltinCobs() {
	if (missingBuiltinCobs.empty())
		return;
	CobManager cobs;
	cobs.update();
	std::vector<std::string> still;
	for (auto& name : missingBuiltinCobs) {
		auto it = std::find_if(cobs.objects.begin(), cobs.objects.end(), [&](auto& o) { return o.name == name; });
		if (it == cobs.objects.end()) {
			still.push_back(name);
			continue;
		}
		try {
			cobs.inject(*it);
			fmt::print("* Built-in object \"{}\" injected (its COB arrived)\n", name);
		} catch (std::exception& e) {
			fmt::print("* Built-in object \"{}\" failed: {}\n", name, e.what());
		}
	}
	missingBuiltinCobs = still;
}

// C1/C2: patches to the world's own scripts, applied on the player's
	// machine to the player's own copy (the project ships only the recipe):
	// "script-patches.txt" in the Additions folders, in blocks of
	//   scrp <family> <genus> <species> <event>
	//   find <text in the script>
	//   replace <text to put there>
	// Lines starting with * or # are notes. A patch whose text is not found
	// (already applied, or a different game version) is reported and skipped.

// whether the open world started from the game's own world file (Eden.sfc;
// Home and worlds made from it hold a byte-for-byte copy as world.sfc)
static bool worldStartedFromEden(const fs::path& worlddir) {
	if (worlddir.empty())
		return true;
	fs::path mine = worlddir / "world.sfc";
	fs::path eden = findMainDirectoryFile("Eden.sfc");
	std::error_code ec;
	if (eden.empty() || !fs::exists(mine, ec) || !fs::exists(eden, ec))
		return true; // (nothing to compare: as before)
	if (fs::file_size(mine, ec) == fs::file_size(eden, ec)) {
		std::ifstream a(mine, std::ios::binary), b(eden, std::ios::binary);
		std::istreambuf_iterator<char> ia(a), ib(b), end;
		for (; ia != end && ib != end; ++ia, ++ib)
			if (*ia != *ib)
				break;
		if (ia == end && ib == end)
			return true;
	}
	// a world played in Creatures 2 from Eden (owner, 2026-11-26): its own
	// file differs, but its map is Eden's: the same background and rooms
	auto mapOf = [](const fs::path& f) -> std::string {
		try {
			SFCFile sfc;
			FileReader r(f);
			sfc.read(&r);
			if (!sfc.mapdata || !sfc.mapdata->background)
				return {};
			std::string sig = sfc.mapdata->background->filename;
			for (auto* room : sfc.mapdata->rooms)
				if (room)
					sig += fmt::format(";{} {} {} {} {}", room->id, room->left, room->top, room->right, room->bottom);
			return sig;
		} catch (std::exception&) {
			return {};
		}
	};
	std::string a = mapOf(mine);
	return !a.empty() && a == mapOf(eden);
}

// an addition marked "* any world" in its opening comment lines
static bool anyWorldAddition(const std::string& text) {
	size_t at = 0;
	while (at < text.size()) {
		size_t eol = text.find('\n', at);
		std::string line = text.substr(at, eol == std::string::npos ? std::string::npos : eol - at);
		size_t first = line.find_first_not_of(" \t\r");
		if (first == std::string::npos) {
			// (blank lines between comments)
		} else if (line[first] != '*')
			return false;
		else if (line.find("* any world") != std::string::npos)
			return true;
		if (eol == std::string::npos)
			break;
		at = eol + 1;
	}
	return false;
}

void Engine::applyScriptPatches(bool quiet) {
	if (version < 3) {
		// the player's own (or the built-in) one, then the world folder's
		std::vector<std::string> texts{Additions::text("script-patches.txt")};
		if (!currentworlddir.empty()) {
			std::ifstream w(fs::path(currentworlddir) / "Additions" / "script-patches.txt", std::ios::binary);
			std::ostringstream ws;
			ws << w.rdbuf();
			texts.push_back(ws.str());
		}
		for (auto& patchText : texts) {
			if (patchText.empty())
				continue;
			std::istringstream in(patchText);
			std::string line;
			int f = -1, g = -1, sp = -1, ev = -1;
			std::string find;
			while (std::getline(in, line)) {
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				if (line.empty() || line[0] == '*' || line[0] == '#')
					continue;
				std::istringstream l(line);
				std::string key;
				l >> key;
				std::string rest;
				std::getline(l >> std::ws, rest);
				if (key == "scrp") {
					std::istringstream r(rest);
					r >> f >> g >> sp >> ev;
					find.clear();
				} else if (key == "find") {
					find = rest;
				} else if (key == "replace" && f >= 0 && !find.empty()) {
					auto sc = world.scriptorium->getScript(f, g, sp, ev);
					// the script's own text: scripts parsed together (a
					// COB's, as it is added) each keep the whole text, the
					// other scripts and the install script too, so a patch
					// ran the install script again (two more Devilish
					// Critter helpers, 2026-12-13) and could change another
					// script's text. From its SCRP to the next SCRP, ISCR,
					// RSCR or ENDM.
					std::string own = sc ? sc->code : std::string();
					if (sc) {
						const std::string head = fmt::format("scrp {} {} {} {} ", f, g, sp, ev);
						const std::string padded = " " + own + " ";
						size_t h = padded.find(" " + head);
						if (h != std::string::npos) {
							size_t from = h + 1 + head.size(), to = padded.size();
							for (const char* w : {" scrp ", " iscr ", " rscr ", " endm "})
								to = std::min(to, padded.find(w, from - 1));
							own = padded.substr(from, to > from ? to - from : 0);
						}
					}
					// (already in: a replacement may hold its find text, as
					// "inst mvby ... slow" does, and was put in again at each
					// injection, a dozen times a load). A replacement that only
					// leaves words out is found in the unpatched text too: while
					// the find text is still there, and the replacement does not
					// hold it, it is not in yet (the kiss at the population
					// limit was never patched until 2026-12-19)
					if (sc && own.find(rest) != std::string::npos && (own.find(find) == std::string::npos || rest.find(find) != std::string::npos))
						continue;
					size_t at = sc ? own.find(find) : std::string::npos;
					if (at == std::string::npos) {
						// nothing to say when the patch is already in (this
						// load's COB injections apply the patches as they go;
						// a replacement never contains its find text), was
						// applied earlier this load and changed again by a
						// later patch of the same script, or is for a script
						// this world doesn't have (an add-on not installed)
						if (!sc || own.find(rest) != std::string::npos || patchesApplied.count(fmt::format("{} {} {} {}|{}", f, g, sp, ev, find)))
							continue;
						if (!quiet)
							fmt::print("* Script patch for scrp {} {} {} {}: text not found (already patched, or another version); skipped\n", f, g, sp, ev);
						continue;
					}
					std::string code = own;
					code.replace(at, find.size(), rest);
					std::string text = fmt::format("scrp {} {} {} {} {}", f, g, sp, ev, code);
					if (text.find("endm") == std::string::npos)
						text += " endm";
					try {
						caosScript patched(engine.gametype, "script-patches.txt");
						patched.parse(text);
						caosVM vm(0);
						patched.installScripts();
						vm.runEntirely(patched.installer);
						patchesApplied.insert(fmt::format("{} {} {} {}|{}", f, g, sp, ev, find));
						fmt::print("* Patched scrp {} {} {} {} ({})\n", f, g, sp, ev, "script-patches.txt");
					} catch (Exception& e) {
						fmt::print(stderr, "* Script patch for scrp {} {} {} {} failed: {}\n", f, g, sp, ev, e.prettyPrint());
					}
				}
			}
		}
	}
}

bool Engine::initialSetup() {
	assert(data_directories.size() > 0);

	// finally, add our cache directory to the end; on the first start (the
	// player's, nothing kept anywhere yet) once they have said where it goes
	// (DataFolder.h): asked in the game's window, before anything is read
	const bool welcome = version == 2 && preferred_backend != "null" && !cmdline_norun && DataFolder::welcomeWanted();
	if (!welcome)
		data_directories.push_back(storageDirectory());

	// initialize backends
	if (cmdline_norun)
		preferred_backend = "null";
	if (preferred_backend != "null")
		fmt::print("* Initialising backend {}...\n", preferred_backend);
	Backend* b = possible_backends[preferred_backend];
	if (!b)
		throw Exception("No such backend " + preferred_backend);
	// Kits in their own windows (experimental, File > Preferences > Display):
	// asked for before the window opens, as it can choose the window system
	if (version == 2 && !welcome && readPlayerSetting("kit-windows") == "1")
		b->setUiWindows(true);
	if (version == 2 && !welcome)
		PictureEffects::ask(b);
	int window_width = OPENC2E_DEFAULT_WIDTH, window_height = OPENC2E_DEFAULT_HEIGHT;
	if (const char* size = getenv("OPENC2E_WINDOW_SIZE")) // developer aid, e.g. 1200x950
		sscanf(size, "%dx%d", &window_width, &window_height);
	b->init(
		version == 2 ? std::string("Zeetures") : gamename.size() ? gamename + " - openc2e (development build)" : "openc2e (development build)",
		window_width,
		window_height);
	setBackend(b);
	possible_backends.clear();
	Openc2eImGui::Init();
	if (welcome) {
		if (!Openc2eImgui::RunWelcome()) {
			fmt::print("* Quit at the first start's question\n");
			get_backend()->shutdown();
			return false;
		}
		data_directories.push_back(storageDirectory());
	}
	UiLanguage::settled(); // (the first start's answer, now that there is a place to write it)

	// -s (silent): no audio device at all. Only muting at the start was not
	// enough: the player's own sound choices in settings.txt are loaded
	// later and win, so headless test copies (-s) played creature voices
	// and world sounds through the speakers (2026-11-16)
	if (cmdline_norun || !cmdline_enable_sound)
		preferred_audiobackend = "null";
	if (preferred_audiobackend != "null")
		fmt::print("* Initialising audio backend {}...\n", preferred_audiobackend);
	AudioBackend* a = possible_audiobackends[preferred_audiobackend];
	if (!a)
		throw Exception("No such audio backend " + preferred_audiobackend);
	try {
		a->init();
		set_audio_backend(a);
	} catch (Exception& e) {
		fmt::print("* Couldn't initialize backend {}: {}\n", preferred_audiobackend, e.what());
		fmt::print("* Continuing without sound.\n");
		set_audio_backend(NullAudioBackend::get_instance());
		get_audio_backend()->init();
	}
	possible_audiobackends.clear();

	net = std::make_shared<NetBackend>();
	int listenport = net->init();
	if (listenport != -1) {
		// inform the user of the port used, and store it in the relevant file
		fmt::print("* Listening for connections on port {}.\n", listenport);
#ifndef _WIN32
		fs::path p = homeDirectory() / ".creaturesengine";
		if (!fs::exists(p))
			fs::create_directory(p);
		if (fs::is_directory(p)) {
			FileWriter f(p / "port");
			fmt::print(f, "{}", listenport);
		}
#endif
	}

	// load palette for C1
	world.gallery->loadDefaultPalette();

	// audio
	musicmanager = std::make_unique<MusicManager>();
	// Zeetures (owner, 2026-11-15: "new compiles start with all sounds
	// on"): music, world sounds and creature speech all begin on, unless
	// sound is disabled on the command line (-s); the player's own choices
	// from File > Sound are kept in settings.txt and win (C2ToolBar's
	// LoadViewSettings). Until now they all began muted (2a793d9b).
	const bool quiet = !cmdline_enable_sound;
	soundmanager.setMuted(quiet);
	soundmanager.setVoicesMutedByPlayer(quiet);
	musicmanager->setMuted(quiet);
	musicmanager->setMIDIMuted(quiet);

	// initial setup
	if (engine.version == 3) {
		fmt::print("* Reading catalogue files...\n");
		world.initCatalogue();
	}
	fmt::print("* Initial setup...\n");
	world.init(); // just reads mouse cursor (we want this after the catalogue reading so we don't play "guess the filename")
	if (engine.version > 2) {
		fmt::print("* Reading PRAY files...\n");
		world.praymanager->update();
	}

#ifdef _WIN32
	// Here we need to set the working directory since apparently windows != clever
	char exepath[MAX_PATH] = "";
	GetModuleFileName(0, exepath, sizeof(exepath) - 1);
	char* exedir = strrchr(exepath, '\\');
	if (exedir) {
		// null terminate the string
		*exedir = 0;
		// Set working directory
		SetCurrentDirectory(exepath);
	} else // err, oops
		fmt::print(stderr, "Warning: Setting working directory to {} failed.\n", exepath);
#endif

	loadGameData();

	// developer aid: OPENC2E_TEST_LIST_TEMPLATES prints the new-world form's
	// choices of what to start from
	if (devenv("OPENC2E_TEST_LIST_TEMPLATES") && version == 2)
		for (auto& t : Openc2eImgui::ListWorldTemplates())
			fmt::print("* TEMPLATE {} ({})\n", Openc2eImgui::WorldTemplateLabel(t), t.string());

	// developer aid: OPENC2E_TEST_CREATE_WORLD="NAME" (or "NAME|world file",
	// or "NAME|world file|PREFS", PREFS "usual" or a preferences file) makes
	// world NAME as the new-world form does, from the first world Creatures 2
	// itself played (or the file given), and opens it
	if (const char* cw = devenv("OPENC2E_TEST_CREATE_WORLD"); cw && version == 2) {
		std::string nm = cw;
		fs::path tmpl;
		std::optional<fs::path> prefs;
		if (size_t bar = nm.find('|'); bar != std::string::npos) {
			tmpl = nm.substr(bar + 1);
			nm = nm.substr(0, bar);
			if (std::string t = tmpl.string(); t.find('|') != std::string::npos) {
				std::string p = t.substr(t.find('|') + 1);
				prefs = p == "usual" ? fs::path() : fs::path(p);
				tmpl = t.substr(0, t.find('|'));
			}
		} else
			for (auto& t : Openc2eImgui::ListWorldTemplates())
				if (Openc2eImgui::IsPlayedWorld(t)) {
					tmpl = t;
					break;
				}
		std::string err;
		if (!Openc2eImgui::FindWorld(nm) && !tmpl.empty() && !Openc2eImgui::CreateWorld(nm, tmpl, err, prefs))
			fmt::print("* TEST CREATE WORLD failed: {}\n", err);
		cmdline_world = nm;
	}

	// execute the initial scripts!
	// C1/C2 worlds: open the requested world, or let the player choose one
	// (unless a world file was given with -b, or the chooser is turned off)
	if (version < 3 && cmdline_bootstrap.empty() && (!cmdline_world.empty() || !cmdline_no_world_chooser)) {
		std::string name = cmdline_world.empty() ? Openc2eImgui::RunWorldChooser() : cmdline_world;
		if (name.empty()) {
			shutdown();
			return false;
		}
		auto w = Openc2eImgui::FindWorld(name);
		if (!w) {
			fmt::print(stderr, "No world named '{}' in {}\n", name, Openc2eImgui::GetWorldsDirectory().string());
			shutdown();
			return false;
		}
		currentworld = w->name;
		currentworlddir = w->dir;
		// its own preferences and layout (CreatureSpeech.h)
		if (version == 2)
			prepareWorldSettings(currentworlddir);
		// its words (WordLists: its own, every world's, or the game's)
		if (version == 2)
			WordLists::applyForWorld(currentworlddir);
		cmdline_bootstrap = {Openc2eImgui::WorldFile(w->dir).string()};
		fmt::print("* World: {}\n", currentworld);
		// (C2: this fork's name, Zeetures; owner, 2026-11-15)
		get_backend()->setWindowTitle(currentworld + " - " + (version == 1 ? "Creatures" : "Zeetures"));
	}

	MapEdits::setRecording(false); // (nothing a load does is noted: MapEdits.h)
	fmt::print("* Executing initial scripts...\n");
	if (cmdline_bootstrap.size() == 0) {
		world.executeBootstrap(false);
	} else {
		std::vector<std::string> scripts;
		std::optional<std::string> notOpened; // (why a chosen world would not open)

		if (engine.version < 3 && cmdline_bootstrap.size() != 1)
			throw Exception("multiple bootstrap files provided in C1/C2 mode");

		for (auto& bsi : cmdline_bootstrap) {
			fs::path scriptdir(bsi);
			if (engine.version > 2 || scriptdir.extension().string() == ".cos") {
				// pass it to the world to execute (it handles both files and directories)

				if (!fs::exists(scriptdir)) {
					fmt::print(stderr, "Warning: Couldn't find a specified script directory (trying {})!\n", bsi);
					continue;
				}

				world.executeBootstrap(scriptdir);
			} else {
				// in c1/c2 mode, if not a cos file, assume it's an SFC file
				if (!fs::exists(scriptdir) || fs::is_directory(scriptdir))
					throw Exception("non-existant bootstrap file provided in C1/C2 mode");
				// TODO: the default SFCFile loading code is in World, maybe this should be too..
				try {
					SFCFile sfc;
					sfc.folder = scriptdir.parent_path();
					FileReader f(scriptdir);
					sfc.read(&f);
					sfc.copyToWorld();
				} catch (std::exception& e) {
					// a world from the chooser: say so there, with the other
					// worlds to choose from, rather than close. (Nothing is
					// saved: the world is not ready yet. Scripts that give
					// --no-world-chooser, and OPENC2E_TEST_CREATE_WORLD,
					// have nobody to choose: they end with the error.)
					if (currentworlddir.empty() || cmdline_no_world_chooser || devenv("OPENC2E_TEST_CREATE_WORLD"))
						throw;
					fmt::print(stderr, "World '{}' could not be opened: {}\n", currentworld, e.what());
					notOpened = e.what();
				}
				if (notOpened) {
					Openc2eImgui::ReturnToChooser({currentworld, *notOpened});
					return false; // (not reached: the program has started again)
				}
			}
		}
	}

	// if there aren't any metarooms, we can't run a useful game, the user probably
	// wanted to execute a CAOS script or something went badly wrong.
	if (!cmdline_norun && world.map->getMetaRoomCount() == 0) {
		shutdown();
		throw Exception("No metarooms found in given bootstrap directories or files");
	}

	// C1/C2 worlds: apply the world folder's saved state, if any
	if (version < 3 && !currentworlddir.empty()) {
		Disease::reset(); // (the save, if any, then fills it)
		Exposure::reset();
		Language::reset();
		Lightning::reset();
		Experiments::reset();
		Heredity::reset();
		Nature::reset();
		Quirks::reset();
		Inbreeding::reset();
		CoatEffects::reset();
		Flight::reset();
		BreedTraits::reset();
		Hopping::reset();
		Nursing::reset();
		HandHolding::reset();
		Dancing::reset();
		Achievements::reset();
		Hive::reset();
		Collective::reset();
		HiveQueen::reset();
		Climate::reset();
		Warmth::reset();
		Generations::reset();
		Weather::reset();
		BrainOrgan::reset();
		Kinds::reset();
		C1Layer::reset();
		HandMovable::reset();
		Bag::reset();
		ObjectLocks::reset();
		// (a save that breaks the loader part way is kept aside, not
		// overwritten by the next autosave; the world goes on from what loaded)
		// (a world with no save of ours, played in Creatures 2: Welcome Back)
		Achievements::setFromCreatures2(!WorldSave::HasSavedState(currentworlddir) && world.worldtickcount > 0);
		try {
			WorldSave::LoadWorldState(currentworlddir);
			WorldSave::SetAsideIncompleteSave(currentworlddir);
		} catch (std::exception& e) {
			WorldSave::SetAsideUnreadableSave(currentworlddir, e.what());
		}
		worldready = true;
		Openc2eImgui::DefaultWorldOpened();
		trimSoon = 30;
		fflush(stdout); // (how the load went is in the log whatever follows)
	}

	// C2: the scents and their rules (pheromones.txt), read again for each world
	if (version == 2) {
		Pheromones::load();
		Recipes::reload(); // (the Cryolab's recipes, read again too; Experiments::afterLoad runs them)
	}

	// C2: objects built into every world (owner, 2026-11-09): the agents
	// named in the Additions folder's builtin-cobs.txt are injected from the
	// player's own COB files at each load (only objects added by hand from
	// the Agent Injector are saved with the world, so, like the additions
	// below, these are made anew each time), before
	// the additions, which may then adjust them. A COB the player does not
	// have is skipped.
	patchesApplied.clear(); // (script patches applied during this load)
	if (version == 2) {
		missingBuiltinCobs.clear();
		CobManager::mergeShippedBuiltins();
		CobManager::replaceInBuiltinList();
		auto names = CobManager::readNameList(CobManager::builtinListFile());
		if (!names.empty()) {
			CobManager cobs;
			cobs.update();
			for (auto& name : names) {
				auto it = std::find_if(cobs.objects.begin(), cobs.objects.end(), [&](auto& o) { return o.name == name; });
				if (it == cobs.objects.end()) {
					fmt::print("* Built-in object \"{}\": no COB for it\n", name);
					missingBuiltinCobs.push_back(name);
					continue;
				}
				// placed once in each world, then kept (CobManager.h)
				try {
					if (CobManager::placeOncePerWorld(*it))
						continue;
				} catch (std::exception& e) {
					fmt::print("* Built-in object \"{}\" failed: {}\n", name, e.what());
					continue;
				}
				// this world already has ones the player added by hand (saved
				// before it was built in): those become the built-in ones, so
				// there are not two sets (owner, 2026-11-13)
				if (int n = CobManager::adoptHandAdded(name)) {
					fmt::print("* Built-in object \"{}\": {} added by hand already here, kept as the built-in ones\n", name, n);
					continue;
				}
				// one whose install only adds (the Aubergine Plant's four
				// plants) makes its objects as the additions do, made anew at
				// each load and not saved: kept as objects made during play,
				// each load left another set (owner, 2026-12-05: "cheese is
				// auto-spawning in the incubator area"). One that kills its
				// old objects first and puts new ones in their place (the toy
				// car) is left as it was: its place is the saved object's.
				bool addsOnly = CobManager::installOnlyAdds(*it);
				try {
					creatingAdditions = addsOnly;
					cobs.inject(*it);
					creatingAdditions = false;
					fmt::print("* Built-in object \"{}\" injected{}\n", name, addsOnly ? " (made anew each load)" : "");
				} catch (std::exception& e) {
					creatingAdditions = false;
					fmt::print("* Built-in object \"{}\" failed: {}\n", name, e.what());
				}
			}
		}
	}

	// C2: a COB Zeetures has its own version of, in this world, swapped for
	// that version (CobManager.h; owner, 2026-12-16), before the additions,
	// which may build on it
	if (version == 2)
		CobManager::replaceInWorld();

	// C2: Creatures 1's map under the map, when installed and open here
	// (C1Layer.h)
	if (version == 2)
		C1Layer::afterWorldLoad(worldStartedFromEden(currentworlddir));

	// C1/C2: additions to the world, run after it has loaded (for example the
	// boats' call switches): Zeetures's built-in additions (C2) and the .cos
	// files in the user data folder's "Additions" folder (all worlds; one of
	// the same name replaces the built-in one, an empty one switches it off;
	// Additions.h), then the world folder's own.
	// Objects they create are not saved, so they are made anew at each load.
	if (version < 3) {
		// They are written for the game's own world: Eden's map, rooms and
		// objects. A world started from another world file (a custom world
		// such as The Albian Sea Bay, owner's COBs, 2026-11-20: thirteen of
		// them failed there, changing rooms it does not have) runs only
		// those marked "* any world" in their opening comment; its own
		// folder's additions (below) run anyway.
		bool edenMap = worldStartedFromEden(currentworlddir);
		Achievements::setEdenMap(edenMap);
		for (auto& s : Additions::scripts()) {
			if (s.text.find_first_not_of(" \t\r\n") == std::string::npos)
				continue;
			if (!edenMap && !anyWorldAddition(s.text)) {
				fmt::print("* World addition {} skipped: written for Eden's map, and this world is not from Eden.sfc\n", s.name);
				continue;
			}
			if (!s.missingArt.empty()) {
				fmt::print("* World addition {} (built in) skipped: its art ({}) is not installed\n", s.name, s.missingArt);
				continue;
			}
			fmt::print("* Running world addition {}{}\n", s.name, s.fromPlayer ? "" : " (built in)");
			creatingAdditions = true;
			world.executeInitScriptText(s.name, s.text);
			creatingAdditions = false;
		}
		std::vector<fs::path> dirs;
		if (!currentworlddir.empty())
			dirs.push_back(fs::path(currentworlddir) / "Additions");
		for (auto& dir : dirs) {
			if (!fs::is_directory(dir))
				continue;
			std::vector<fs::path> files;
			for (auto& f : fs::directory_iterator(dir))
				if (f.path().extension() == ".cos")
					files.push_back(f.path());
			std::sort(files.begin(), files.end());
			for (auto& f : files) {
				fmt::print("* Running world addition {}\n", f.filename().string());
				creatingAdditions = true;
				world.executeInitScript(f);
				creatingAdditions = false;
			}
		}
	}

	// the rooms as they are without what was added in play (MapEdits.h)
	if (version == 2)
		MapEdits::noteOriginals(*world.map);

	// C2: watchers that build what a world saved with them in place needs,
	// run once now rather than at their first timer tick: the Flood
	// Volcano's (2 1 171, volcano-waterlocks.cos) makes the volcano's rooms
	// water. Left to its tick, 2 s in, the volcano was dry meanwhile: its
	// water drawn late, and the creatures saved in it fell to its floor
	// (owner, 2026-12-17).
	auto runWatcherNow = [](std::array<int, 3> c) {
		std::vector<std::shared_ptr<Agent>> found;
		for (auto& a : world.agents)
			if (a && !a->isDying() && a->family == c[0] && a->genus == c[1] && a->species == c[2])
				found.push_back(a);
		for (auto& a : found) {
			std::shared_ptr<script> s = a->findScript(9);
			if (!s)
				continue;
			// (as its tick would: what it makes is saved as made in play)
			try {
				caosVM vm(a);
				vm.runEntirely(s);
			} catch (Exception& e) {
				fmt::print(stderr, "* Watcher {} {} {} at load failed: {}\n", c[0], c[1], c[2], e.prettyPrint());
			}
		}
	};
	if (version == 2)
		runWatcherNow({2, 1, 171});

	// C1/C2: the room changes the player's objects made during play (an old
	// COB's lake: MapEdits.h), put back now that the additions and the
	// watchers above have made theirs, so the rooms are as they were saved
	// whichever came first
	if (version < 3 && !MapEdits::current().empty()) {
		int n = MapEdits::current().replay(*world.map);
		fmt::print("* Put back {} room change(s) made by the world's objects during play\n", n);
	}
	// Volcano Garden's (volcano-garden.cos), after those, some of which it
	// corrects: the vents it hides were drawn for the first 2 s
	if (version == 2)
		runWatcherNow({2, 1, 173});

	// C2: the way down to Creatures 1's map, as this world's is (C1Layer.h)
	if (version == 2)
		C1Layer::afterAdditions();
	// objects the hand moved with Preferences > "Make all stationary objects
	// movable" back where it left them (HandMovable.h), the Additions' own
	// made again at their places just now
	if (version == 2)
		HandMovable::afterAdditions();
	// what other worlds have sent for this one's Bag of Holding
	if (version == 2)
		Bag::takeDeliveries();
	if (version == 2)
		ObjectLocks::afterAdditions();
	// the Cryolab's unlock: the cabinet and its counter made anew just now,
	// and a world new to it has its splices counted (Experiments.h)
	if (version == 2 && !currentworlddir.empty()) {
		Experiments::afterLoad();
		Achievements::afterLoad(); // (a world new to them: its records credited)
	}

	applyScriptPatches(false);

	// C1/C2: scripts the player's objects took away during play (SCRX in an
	// old COB: MapEdits.h), taken away again now that every script is in
	if (version < 3 && !MapEdits::current().removedScripts.empty()) {
		int n = MapEdits::current().replayScripts(*world.scriptorium);
		fmt::print("* Took away {} script(s) objects added from the injector had taken away\n", n);
	}

	// developer aid: OPENC2E_TEST_SEASON=n (0 spring, 1 summer, 2 autumn,
	// 3 winter) sets the season after loading, for testing seasonal
	// behavior in a short run (a season is 2 hours of play)
	// ("S:T" also the time of day, 0 dawn ... 4 night)
	if (const char* sea = devenv("OPENC2E_TEST_SEASON")) {
		world.season = (unsigned int)(std::atoi(sea) % 4);
		world.dayofseason = 0;
		if (const char* colon = strchr(sea, ':'))
			world.timeofday = (unsigned int)(std::atoi(colon + 1) % 5);
		fmt::print("* TEST SEASON {} time of day {}\n", world.season, world.timeofday);
	}

	if (const char* dumppath = devenv("OPENC2E_DUMP_SCRIPTS")) {
		std::ofstream dump(dumppath, std::ios::binary);
		world.scriptorium->dumpScripts(dump);
		fmt::print("* Dumped world scripts to {}\n", dumppath);
	}
	MadeArt::dumpIfAsked();
	GenomeTraits::dumpIfAsked();
	fmt::print("* Done startup.\n");

	if (cmdline_norun) {
		// TODO: see comment above about avoiding backend when norun is set
		fmt::print("Told not to run the world, so stopping now.\n");
		shutdown();
		return false;
	}

	// Let agents know the window size (makes the DS sound options panel update
	// to match actual engine state when starting muted)
	// TODO: does this happen in real c2e?
	handleResizedWindow();

	// C1/C2: the view where it was when the world was saved (objects
	// installed during startup moved it)
	if (version < 3) {
		WorldSave::ApplySavedView();
		WorldSave::ApplySavedClimate();
	}

	// from here on, room changes made by scripts are noted (MapEdits.h)
	MapEdits::setRecording(version < 3);

	return true;
}

bool Engine::saveForQuit() {
	WorldSave::FinishSaving();
	if (!(version < 3 && worldready && autosave && !currentworlddir.empty()))
		return false;
	std::string err;
	fmt::print("* Auto-saving world '{}'\n", currentworld);
	if (!WorldSave::SaveWorldState(currentworlddir, err)) {
		fmt::print(stderr, "Auto-save failed: {}\n", err);
		return false;
	}
	fmt::print("* Saved; quitting\n");
	return true;
}

void Engine::shutdown() {
	PictureEffects::survived();
	WorldSave::FinishSaving();
	// C1/C2: auto-save the open world (on quit and when switching worlds)
	if (version < 3 && worldready && autosave && !currentworlddir.empty()) {
		std::string err;
		fmt::print("* Auto-saving world '{}'\n", currentworld);
		if (!WorldSave::SaveWorldState(currentworlddir, err))
			fmt::print(stderr, "Auto-save failed: {}\n", err);
	}
	worldready = false;
	MapEdits::setRecording(false);

	// first kill all world state, then start killing backend components
	world.shutdown();

	// musicmanager might still hold audio handles, so release them before
	// (1) the audio backend gets shut down and (2) this engine object is
	// destructed which may happen after audio backend statics get destructed
	musicmanager.reset();

	// backends should be okay to kill now
	get_audio_backend()->shutdown();
	get_backend()->shutdown();
	net->shutdown();
}
