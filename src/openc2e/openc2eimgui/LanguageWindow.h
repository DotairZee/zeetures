#pragma once

namespace Openc2eImgui {

// The very first question (owner, 2026-12-30: "first launch should ask what
// language you want the game in"): a small window of its own, before the
// game's folder is looked for, at a player's first start on a computer
// (DataFolder::languageWanted()). The computer's own language is chosen
// already if Zeetures speaks it, English otherwise. The answer is kept by
// UiLanguage::chooseEarly() until there is a place to write it. False if the
// player closed the window: quit.
bool AskLanguage();

// What is said wherever a language is chosen (owner, 2026-12-30): that nobody
// fluent has checked the translations yet
const char* LanguageNote();

} // namespace Openc2eImgui
