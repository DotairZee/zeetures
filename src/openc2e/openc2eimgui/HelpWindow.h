#pragma once

#include <string>

namespace Openc2eImgui {

// The Help window (openc2e addition, owner 2026-11-11; in depth, with topics
// and a search, 2026-11-22): the toolbar's Help button, Help > Help Topics
// and F1.
void SetHelpOpen(bool open);
// opens it at a topic ("Health Kit"), as it is named in data/help/help-topics.md
void OpenHelpTopic(const std::string& topic);
// F1: the Help, at the topic of the kit in front, if one is
void OpenHelpHere();
// developer aid (OPENC2E_TEST_HELP, the director's "help" cue): "Topic", or
// "Topic|search words" with the search box filled in
void OpenHelpForTest(const std::string& topicAndSearch);
void DrawHelpWindow();

// A topic taken a heading at a time, for a pane of another window (the Breed
// Builder's tutorial). What comes before the first heading is not one of them.
int HelpSections(const std::string& topic);
std::string HelpSectionTitle(const std::string& topic, int section);
// its text (not the heading), wrapped to the room there is; a link opens the
// Help window
void DrawHelpSection(const std::string& topic, int section);

} // namespace Openc2eImgui
