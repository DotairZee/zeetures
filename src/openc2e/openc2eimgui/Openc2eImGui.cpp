#include "HelpWindow.h"
#include "TipOfTheDay.h"
#include "Updater.h"
#include "Openc2eImGui.h"

#include "AgentInjector.h"
#include "BreedBuilder.h"
#include "BreedPictures.h"
#include "BrainViewer.h"
#include "C1ToolBar.h"
#include "C2EyeView.h"
#include "C2Kits.h"
#include "C2ScrollBars.h"
#include "C2StatusBar.h"
#include "C2ToolBar.h"
#include "ClipWindow.h"
#include "CreatureGrapher.h"
#include "Engine.h"
#include "Hatchery.h"
#include "MainMenu.h"
#include "UiFont.h"
#include "UiLanguage.h"
#include "UiTour.h"
#include "LayerTools.h"
#include "WordPicker.h"
#include "LockMenu.h"
#include "common/backend/Backend.h"
#include "common/Exception.h"

#include <imgui.h>
#include <imgui_internal.h>

namespace Openc2eImGui {

void Init() {
	// no interface without one (the null backend, -k null, has none: it
	// crashed here at startup)
	if (!ImGui::GetCurrentContext())
		return;
	// (letters of any alphabet for the program's own windows: UiFont)
	g_beforeUiFrame = [] {
		UiLanguage::tick();
		UiTour::tick();
		return Openc2eImgui::UiFontUpdate();
	};
	UiLanguage::start(); // (the program's text in the player's language)
	{
		// {
		// 	io.Fonts->Clear();
		// 	ImFontConfig cfg;
		// 	cfg.SizePixels = 26;
		// 	io.Fonts->AddFontDefault(&cfg);
		// 	io.Fonts->Build();
		// 	io.Fonts->AddFontFromFileTTF("MS Sans Serif.ttf", 14);
		// 	io.Fonts->Build();
		// }

		ImGuiStyle& style = ImGui::GetStyle();
		style.FrameRounding = 0;
		style.WindowRounding = 0;
		// style.Colors[ImGuiCol_Text] = ImVec4(0, 0, 0, 1.0);
		// style.Colors[ImGuiCol_WindowBg] = ImVec4(198 / 255.0, 198 / 255.0, 198 / 255.0, 1.0);
		// style.Colors[ImGuiCol_PopupBg] = ImVec4(224 / 255.0, 224 / 255.0, 224 / 255.0, 1.0);

		// ImGui::GetStyle().ScaleAllSizes(2);
	}
}

bool g_hideBars = false;

void Update() {
	if (!ImGui::GetCurrentContext())
		return;
	if (engine.version == 1) {
		Openc2eImgui::DrawC1ToolBar();
	} else if (engine.version == 2) {
		if (!g_hideBars) {
			Openc2eImgui::DrawC2Toolbar();
			Openc2eImgui::DrawC2StatusBar();
			Openc2eImgui::DrawC2ScrollBars();
		}
		Openc2eImgui::DrawLayerTools(); // (under the kits and windows)
		Openc2eImgui::DrawEyeView();
		Openc2eImgui::DrawC2Kits();
		Openc2eImgui::DrawHelpWindow();
		Openc2eImgui::DrawClipWindow();
		Openc2eImgui::DrawTipOfTheDay();
		Openc2eImgui::DrawOldBorgNotice();
		Openc2eImgui::DrawWordPicker();
		Openc2eImgui::DrawLockMenu();
		Openc2eImgui::UpdaterTick();
	}
	if (ImGui::GetIO().MouseClicked[0] && ImGui::IsKeyDown(ImGuiMod_Shortcut)) {
		ImGui::OpenPopup("Menu");
	}
	if (ImGui::BeginPopup("Menu")) {
		Openc2eImgui::DrawMainMenu();
		ImGui::EndPopup();
	}
	Openc2eImgui::DrawAgentInjector();
	Openc2eImgui::DrawBrainViewer();
	Openc2eImgui::DrawCreatureGrapher();
	Openc2eImgui::DrawHatchery();
	Openc2eImgui::DrawBreedBuilder();
	BreedPictures::tick(); // (goes on with the Hatchery closed)
}

int GetViewportOffsetTop() {
	if (!ImGui::GetCurrentContext() || g_hideBars)
		return 0;
	if (engine.version == 1) {
		return Openc2eImgui::GetC1ToolBarHeight();
	} else if (engine.version == 2) {
		return Openc2eImgui::GetC2ToolBarHeight();
	} else {
		return 0;
	}
}

int GetViewportOffsetBottom() {
	if (!ImGui::GetCurrentContext() || g_hideBars)
		return 0;
	if (engine.version == 2) {
		return Openc2eImgui::GetC2StatusBarHeight() + Openc2eImgui::GetC2ScrollBarThickness();
	} else {
		return 0;
	}
}

int GetViewportOffsetRight() {
	if (!ImGui::GetCurrentContext() || g_hideBars)
		return 0;
	if (engine.version == 2) {
		return Openc2eImgui::GetC2ScrollBarThickness();
	} else {
		return 0;
	}
}

} // namespace Openc2eImGui