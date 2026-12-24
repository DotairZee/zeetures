#pragma once

class Agent;

namespace Openc2eImgui {

// Choosing a teaching computer's word (a player, 2026-11-30: "you have to
// cycle through all of these ... a drop down of the words"; owner: mock it
// up, then "commit them all"). A right-click on one of the world's two
// teaching computers (3 3 1, the verbs; 3 3 2, the feelings), which cannot be
// picked up, opens a list of its words with the selected creature's progress.
// Choosing one sets the computer one word before it and has the computer
// press itself: its own unchanged activate script steps on to the chosen
// word, shows it, says it, and teaches it.
//
// whether the agent is a teaching computer with words to choose from
bool WordPickerFits(Agent* a);
// opens the list for it at the pointer (from the hand's right-click)
void OpenWordPicker(Agent* a);
void DrawWordPicker();

} // namespace Openc2eImgui
