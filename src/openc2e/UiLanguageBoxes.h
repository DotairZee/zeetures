#pragma once

// The system's own boxes and file dialogs, in the player's language
// (UiLanguage.h): the same calls as SDL's, given the English.

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_messagebox.h>
#include <string>

namespace UiLanguage {

bool simpleBox(SDL_MessageBoxFlags flags, const std::string& title, const std::string& text, SDL_Window* window);
bool box(const SDL_MessageBoxData* data, int* pressed);
// the filters, for as long as the program runs (a dialog reads them later,
// on a thread of its own)
const SDL_DialogFileFilter* filters(const SDL_DialogFileFilter* english, int count);

} // namespace UiLanguage
