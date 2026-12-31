#include "LanguageWindow.h"

#include "DataFolder.h"
#include "UiFont.h"
#include "UiLanguage.h"
#include "common/devenv.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <sstream>
#include <string>

namespace Openc2eImgui {

namespace {

// the computer's language, if it is one of ours: "pt_BR" before "pt"
std::string ofComputer() {
	std::string found;
	int n = 0;
	SDL_Locale** all = SDL_GetPreferredLocales(&n);
	for (int i = 0; all && i < n && found.empty(); i++) {
		const std::string language = all[i]->language ? all[i]->language : "", full = language + "_" + (all[i]->country ? all[i]->country : "");
		for (const std::string& code : {full, language})
			for (auto& c : UiLanguage::choices())
				if (found.empty() && c.code == code)
					found = code;
	}
	SDL_free(all);
	return found.empty() ? "en" : found;
}

} // namespace

const char* LanguageNote() {
	return "The translations were made by AI and have not yet been checked by native speakers, so some wording may be wrong. Corrections are welcome.";
}

bool AskLanguage() {
	// developer aid: OPENC2E_TEST_ASK_LANGUAGE="de" or "de FILE.bmp" asks at
	// any start, chooses that, takes a picture of the window, and goes on
	std::string testAnswer, testShot;
	if (const char* e = devenv("OPENC2E_TEST_ASK_LANGUAGE"))
		std::istringstream(e) >> testAnswer >> testShot;
	if (testAnswer.empty() && !DataFolder::languageWanted())
		return true;
	if (UiLanguage::choices().size() < 2)
		return true;

	const bool started = SDL_InitSubSystem(SDL_INIT_VIDEO);
	SDL_Window* window = started ? SDL_CreateWindow("Zeetures", 440, 380, SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY) : nullptr;
	SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
	if (!renderer) { // (no window to ask in: English, and the menu in Preferences)
		fmt::print("* The language could not be asked for: {}\n", SDL_GetError());
		if (window)
			SDL_DestroyWindow(window);
		if (started)
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
		return true;
	}
	SDL_ShowWindow(window);
	SDL_SyncWindow(window);
	// (the letters are pictures: a whole number of times their size)
	const float scale = std::clamp(std::round(SDL_GetWindowDisplayScale(window)), 1.f, 4.f), size = scale / std::max(1.f, SDL_GetWindowPixelDensity(window));
	if (size != 1) {
		SDL_SetWindowSize(window, (int)(440 * size), (int)(380 * size));
		SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
	}
	SDL_RaiseWindow(window);

	ImGuiContext* before = ImGui::GetCurrentContext();
	ImGuiContext* context = ImGui::CreateContext();
	ImGui::SetCurrentContext(context);
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.Fonts->Flags |= ImFontAtlasFlags_NoBakedLines;
	io.Fonts->AddFontDefault();
	ImGui::GetStyle().FrameRounding = 0;
	ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
	ImGui_ImplSDLRenderer3_Init(renderer);
	SDL_SetRenderScale(renderer, scale, scale);

	std::string code = testAnswer.empty() ? ofComputer() : testAnswer;
	UiLanguage::chooseEarly(code);
	for (auto& c : UiLanguage::choices()) // (each name in its own letters)
		UiFontNeed(c.name);
	bool done = false, quit = false;
	for (int frame = 0; !done && !quit; frame++) {
		SDL_Event e;
		for (bool any = SDL_WaitEventTimeout(&e, 30); any; any = SDL_PollEvent(&e)) {
			SDL_ConvertEventToRenderCoordinates(renderer, &e);
			ImGui_ImplSDL3_ProcessEvent(&e);
			if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
				quit = true;
		}
		UiLanguage::tick();
		if (UiFontUpdate() || frame == 0) {
			ImGui_ImplSDLRenderer3_DestroyFontsTexture();
			ImGui_ImplSDLRenderer3_CreateFontsTexture();
			SDL_SetTextureScaleMode((SDL_Texture*)(intptr_t)io.Fonts->TexID, SDL_SCALEMODE_NEAREST);
		}
		ImGui_ImplSDLRenderer3_NewFrame();
		ImGui_ImplSDL3_NewFrame();
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::SetNextWindowSize(io.DisplaySize);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 18));
		ImGui::Begin("##language", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
		ImGui::PopStyleVar();
		ImGui::PushTextWrapPos(0);
		ImGui::TextUnformatted("Which language would you like to play in?");
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		const char* later = "You can change it later in File > Preferences > Display.";
		const float wrap = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.y;
		const float foot = ImGui::GetFrameHeight() + ImGui::CalcTextSize(LanguageNote(), nullptr, false, wrap).y + ImGui::CalcTextSize(later, nullptr, false, wrap).y + 6 * gap;
		if (ImGui::BeginListBox("##languages", ImVec2(-1, ImGui::GetContentRegionAvail().y - foot))) {
			const ImGui::TextAsIs asIs; // (each by its own name)
			for (auto& c : UiLanguage::choices()) {
				if (ImGui::Selectable((c.name + "##" + c.code).c_str(), c.code == code, ImGuiSelectableFlags_AllowDoubleClick)) {
					code = c.code;
					UiLanguage::chooseEarly(code); // (the question itself, too, at once)
					done = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
				}
				if (c.code == code && frame == 0)
					ImGui::SetItemDefaultFocus(), ImGui::SetScrollHereY();
			}
			ImGui::EndListBox();
		}
		ImGui::PushTextWrapPos(0);
		ImGui::TextUnformatted(LanguageNote());
		ImGui::Spacing();
		ImGui::TextDisabled("%s", later);
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		if (ImGui::Button("Continue", ImVec2(ImGui::CalcTextSize("Continue").x + 40, 0)))
			done = true;
		ImGui::End();
		ImGui::Render();
		SDL_SetRenderDrawColor(renderer, 15, 15, 18, 255);
		SDL_RenderClear(renderer);
		ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
		if (!testAnswer.empty() && frame == 10) {
			if (SDL_Surface* s = testShot.empty() ? nullptr : SDL_RenderReadPixels(renderer, nullptr)) {
				SDL_SaveBMP(s, testShot.c_str());
				SDL_DestroySurface(s);
			}
			done = true;
		}
		SDL_RenderPresent(renderer);
	}
	ImGui_ImplSDLRenderer3_Shutdown();
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext(context);
	ImGui::SetCurrentContext(before);
	UiFontRestart(); // (the game's window has a font of its own)
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	fmt::print("* Language: {}\n", quit ? "none, quit" : code);
	return !quit;
}

} // namespace Openc2eImgui
