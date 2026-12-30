#pragma once

#include <string>
#include <vector>

namespace Openc2eImgui {

// The Help window (openc2e addition, owner 2026-11-11; in depth, with topics
// and a search, 2026-11-22): the toolbar's Help button, Help > Help Topics
// and F1.
void SetHelpOpen(bool open);
// opens it at a topic ("Health Kit"), as it is named in data/help/help-topics.md
void OpenHelpTopic(const std::string& topic);
// a topic's title in the player's language, by its English one
std::string HelpTopicTitle(const std::string& topic);
// F1: the Help, at the topic of the kit in front, if one is
void OpenHelpHere();
// developer aid (OPENC2E_TEST_HELP, the director's "help" cue): "Topic", or
// "Topic|search words" with the search box filled in
void OpenHelpForTest(const std::string& topicAndSearch);
void DrawHelpWindow();

// A topic taken a heading at a time, for a pane of another window (the Breed
// Builder's tutorial), in the player's language (to be drawn as it is:
// ImGui::TextAsIs). What comes before the first heading is not one of them.
int HelpSections(const std::string& topic);
std::string HelpSectionTitle(const std::string& topic, int section);
// its text (not the heading), wrapped to the room there is; a link opens the
// Help window
void DrawHelpSection(const std::string& topic, int section);
// ... and a step of it at a time: its numbered lines, then its bullets
struct HelpStep {
	std::string number; // "3"; a bullet's, "" beside numbered ones
	std::string name; // the bold words it begins with
	// what to press ("@show Look > Head" on the line below it: the places to
	// go through, then the control), or ""
	std::string show;
};
std::vector<HelpStep> HelpSteps(const std::string& topic, int section);
std::string HelpSectionIntro(const std::string& topic, int section); // its first paragraph
// a step's words without its name, wrapped to `width`; how high they are. A
// link opens the Help window
float HelpStepWords(const std::string& topic, int section, int step, float width, bool draw);

} // namespace Openc2eImgui
